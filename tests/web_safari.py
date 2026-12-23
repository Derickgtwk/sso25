#!/usr/bin/env python3
"""The web version in the real Safari: on the Mac, and on an iPhone and an iPad simulator.

    python3 web_safari.py <page folder> <pictures folder> [mac] [iphone] [ipad]

Serves the page as GitHub Pages does (no isolation headers: mini-coi.js has to provide them), opens it
through safaridriver, taps the organ and checks that it starts, turns its sound on and draws a picture.
Needs Pillow. On a Mac with "Allow remote automation" (sudo safaridriver --enable).
"""
import base64, functools, http.server, io, json, os, subprocess, sys, threading, time, traceback, urllib.error, urllib.request
from PIL import Image

PAGE, OUT, WANTED = sys.argv[1], sys.argv[2], sys.argv[3:] or ["mac", "iphone", "ipad"]
PORT, DRIVER = 8130, 4450
os.makedirs(OUT, exist_ok=True)


class Quiet(http.server.SimpleHTTPRequestHandler):
    def log_message(self, *args):
        pass


def call(method, path, body=None):
    request = urllib.request.Request(f"http://127.0.0.1:{DRIVER}{path}", method=method,
                                     data=None if body is None else json.dumps(body).encode(),
                                     headers={"Content-Type": "application/json"})
    try:
        with urllib.request.urlopen(request, timeout=240) as answer:
            return json.load(answer)["value"]
    except urllib.error.HTTPError as error:
        raise RuntimeError(f"{method} {path}: {error.read().decode()[:400]}") from None


STATE = """
var c = document.getElementById('canvas');
return { running: document.body.classList.contains('is-running'), error: document.body.classList.contains('has-error'),
         status: document.getElementById('status').textContent, isolated: self.crossOriginIsolated === true,
         audio: document.getElementById('chip-audio').textContent, webgpu: !!navigator.gpu,
         drawsWith: window.Module && Module.preinitializedWebGPUDevice ? 'WebGPU' : 'WebGL2',
         canvas: [c.width, c.height], agent: navigator.userAgent };
"""


def spread(png):
    """How much the middle of the picture varies: a black, white or one-colour panel gives about 0."""
    image = Image.open(io.BytesIO(png)).convert("L")
    w, h = image.size
    values = list(image.crop((w // 4, h // 4, w * 3 // 4, h * 3 // 4)).resize((96, 96)).getdata())
    mean = sum(values) / len(values)
    return (sum((v - mean) ** 2 for v in values) / len(values)) ** 0.5


def screen(name):
    path = os.path.join(OUT, name + "-screen.png")
    grab = ["screencapture", "-x", path] if name.startswith("mac") else ["xcrun", "simctl", "io", "booted", "screenshot", path]
    subprocess.run(grab, timeout=120, capture_output=True)
    return spread(open(path, "rb").read()) if os.path.exists(path) else -1.0


def check(name, wants, query=""):
    session = call("POST", "/session", {"capabilities": {"alwaysMatch": {"browserName": "safari", **wants}}})["sessionId"]
    base = f"/session/{session}"
    try:
        if name.startswith("mac"):
            call("POST", base + "/window/rect", {"x": 0, "y": 0, "width": 1400, "height": 1000})
        call("POST", base + "/url", {"url": f"http://localhost:{PORT}/index.html{query}"})
        state, end = {}, time.time() + 150
        while time.time() < end and not state.get("running") and not state.get("error"):
            time.sleep(2)
            state = call("POST", base + "/execute/sync", {"script": STATE, "args": []})
        time.sleep(6)
        kind = "mouse" if name.startswith("mac") else "touch"
        for _ in range(2):   # the first tap turns the sound on, the second one is a key or a tab
            call("POST", base + "/actions", {"actions": [{"type": "pointer", "id": "p", "parameters": {"pointerType": kind}, "actions": [
                {"type": "pointerMove", "duration": 0, "x": 200, "y": 250}, {"type": "pointerDown", "button": 0},
                {"type": "pause", "duration": 120}, {"type": "pointerUp", "button": 0}]}]})
            time.sleep(4)
        state = call("POST", base + "/execute/sync", {"script": STATE, "args": []})
        page = base64.b64decode(call("GET", base + "/screenshot"))
        open(os.path.join(OUT, name + "-page.png"), "wb").write(page)
        drawn, seen = spread(page), screen(name)
        # Safari's own page picture can leave a GPU canvas out: the screen counts as well
        good = state["running"] and state["isolated"] and state["audio"] == "audio on" and max(drawn, seen) > 15
        print(f"{'pass' if good else 'FAIL'} {name}: page picture {drawn:.1f}, screen {seen:.1f}, {json.dumps(state)}", flush=True)
        return good
    finally:
        try:
            call("DELETE", base)
        except Exception:
            pass


def simulator(prefix):
    devices = json.loads(subprocess.run(["xcrun", "simctl", "list", "devices", "available", "-j"], capture_output=True, check=True).stdout)["devices"]
    for runtime in sorted((r for r in devices if ".iOS-" in r), key=lambda r: [int(n) for n in r.split(".iOS-")[1].split("-")], reverse=True):
        for device in devices[runtime]:
            if device["name"].startswith(prefix):
                print("simulator:", device["name"], runtime.split(".")[-1], flush=True)
                subprocess.run(["xcrun", "simctl", "shutdown", "all"], capture_output=True)
                subprocess.run(["xcrun", "simctl", "boot", device["udid"]], check=True)
                subprocess.run(["xcrun", "simctl", "bootstatus", device["udid"]], timeout=600, capture_output=True)
                return {"platformName": "iOS", "safari:useSimulator": True, "safari:deviceUDID": device["udid"]}
    raise RuntimeError(f"no {prefix} simulator here")


server = http.server.ThreadingHTTPServer(("", PORT), functools.partial(Quiet, directory=PAGE))
threading.Thread(target=server.serve_forever, daemon=True).start()
driver = subprocess.Popen(["safaridriver", "-p", str(DRIVER)])
time.sleep(3)
runs = {"mac": [("mac", lambda: {}, ""), ("mac-webgl", lambda: {}, "?gpu=webgl")],
        "iphone": [("iphone", lambda: simulator("iPhone"), "")], "ipad": [("ipad", lambda: simulator("iPad"), "")]}
failed = 0
for wanted in WANTED:
    for name, wants, query in runs[wanted]:
        try:
            failed += not check(name, wants(), query)
        except Exception:
            failed += 1
            print(f"FAIL {name}:", traceback.format_exc()[-900:], flush=True)
driver.terminate()
sys.exit(1 if failed else 0)
