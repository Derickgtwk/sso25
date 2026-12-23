#!/usr/bin/env python3
"""The web version in the real Safari: on the Mac, and on an iPhone and an iPad simulator.

    python3 web_safari.py <page folder> <pictures folder> [mac] [iphone] [ipad]

Serves the page as GitHub Pages does (no isolation headers: mini-coi.js has to provide them), opens it
through safaridriver, taps the organ and checks that it starts, turns its sound on and draws a picture.
Needs Pillow. On a Mac with "Allow remote automation" (sudo safaridriver --enable). Where safaridriver
cannot take hold of Safari (GitHub's slow Macs), Safari is only told to open the page: the page reports
its own state and the screen is photographed, but nothing is tapped, so the sound is not checked.
"""
import base64, functools, http.server, io, json, os, subprocess, sys, threading, time, traceback, urllib.error, urllib.request
from PIL import Image

PAGE, OUT, WANTED = sys.argv[1], sys.argv[2], sys.argv[3:] or ["mac", "iphone", "ipad"]
PORT, DRIVER = 8130, 4450
os.makedirs(OUT, exist_ok=True)


reports = []   # what the open page says of itself, newest last

REPORTER = """<script>setInterval(function () { try { var s = (function () { %s })();
fetch('/report', { method: 'POST', body: JSON.stringify(s) }); } catch (e) {} }, 2000);</script>"""


class Quiet(http.server.SimpleHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def do_GET(self):
        if self.path.split("?")[0] not in ("/", "/index.html"):
            return super().do_GET()
        with open(os.path.join(PAGE, "index.html"), "rb") as file:
            page = file.read() + (REPORTER % STATE).encode()
        self.send_response(200)
        self.send_header("Content-Type", "text/html; charset=utf-8")
        self.send_header("Content-Length", str(len(page)))
        self.end_headers()
        self.wfile.write(page)

    def do_POST(self):
        reports.append(json.loads(self.rfile.read(int(self.headers["Content-Length"]))))
        self.send_response(204)
        self.end_headers()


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
    if not os.path.exists(path):
        return -1.0
    small, packed = Image.open(path).convert("RGB"), io.BytesIO()
    small.thumbnail((640, 640))
    small.save(packed, "JPEG", quality=60)
    print(f"picture {name} {base64.b64encode(packed.getvalue()).decode()}", flush=True)   # to be seen from the log
    return spread(open(path, "rb").read())


def start(wants):
    """A session, or None: a slow Mac needs more than one try to have Safari ready."""
    for attempt in range(3):
        try:
            return call("POST", "/session", {"capabilities": {"alwaysMatch": {"browserName": "safari", **wants}}})["sessionId"]
        except (RuntimeError, OSError) as error:
            print(f"no session yet ({attempt + 1}):", str(error)[:300], flush=True)
    return None


def look(name, query):
    """Without safaridriver: open the page, wait for what it reports, photograph the screen."""
    url = f"http://localhost:{PORT}/index.html{query}"
    subprocess.run(["open", "-a", "Safari", url] if name.startswith("mac") else ["xcrun", "simctl", "openurl", "booted", url], check=True, timeout=180)
    reports.clear()
    end = time.time() + 240
    while time.time() < end and not (reports and (reports[-1]["running"] or reports[-1]["error"])):
        time.sleep(2)
    time.sleep(15)
    state, seen = reports[-1] if reports else {}, screen(name)
    good = bool(state.get("running") and state.get("isolated") and seen > 15)
    print(f"{'pass' if good else 'FAIL'} {name} (nothing tapped, sound not checked): screen {seen:.1f}, {json.dumps(state)}", flush=True)
    return good


def check(name, wants, query=""):
    session = start(wants)
    if session is None:
        return look(name, query)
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
subprocess.run(["open", "-g", "-a", "Safari"])   # its first start on a new Mac takes long
time.sleep(30)
subprocess.run(["osascript", "-e", 'quit app "Safari"'], timeout=60, capture_output=True)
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
