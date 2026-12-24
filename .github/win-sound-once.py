"""SSO-25's Windows app and a real sound device (a virtual cable): what comes out is recorded at the cable's other end.
   python win-sound-once.py <SSO-25.exe> <folder for the results>"""
import ctypes, os, re, subprocess, sys, time, glob
import threading, warnings
import numpy as np, soundcard as sc
from PIL import ImageGrab
exe, out = sys.argv[1], sys.argv[2]
u = ctypes.windll.user32
prefs = os.path.join (os.environ["APPDATA"], "derickgtwk", "SSO-25", "standalone.xml")
bad = 0
def say (ok, s):
    global bad; bad += ok is False
    print ({ True: "PASS", False: "FAIL", None: "INFO" }[ok], s, flush=True)
def shot (n): ImageGrab.grab().save (os.path.join (out, n + ".png"))
def ps (c): return subprocess.run (["powershell", "-NoProfile", "-Command", c], capture_output=True, text=True).stdout.strip()

def window (pid):
    found = []
    @ctypes.WINFUNCTYPE (ctypes.c_bool, ctypes.c_void_p, ctypes.c_void_p)
    def cb (h, _):
        p = ctypes.c_ulong(); u.GetWindowThreadProcessId (ctypes.c_void_p (h), ctypes.byref (p))
        if p.value == pid and u.IsWindowVisible (ctypes.c_void_p (h)): found.append (h)
        return True
    u.EnumWindows (cb, None); return found[0] if found else None
def front (pid):
    h = ctypes.c_void_p (window (pid)); u.keybd_event (0x12, 0, 0, 0); u.SetForegroundWindow (h); u.keybd_event (0x12, 0, 2, 0); time.sleep (0.4)
def key (c, down):
    v = ord (c.upper()); u.keybd_event (v, u.MapVirtualKeyW (v, 0), 0 if down else 2, 0)

class Rec:   # what the sound device is given, as Windows mixes it (WASAPI loopback)
    def __init__ (s, exclusive=False):   # with the device taken whole there is no mix: the cable's other end
        s.far = exclusive; s.sr = 48000; s.b = []; s.lost = 0; s.go = True; s.err = None; s.t = threading.Thread (target=s.run); s.t.start()
    def run (s):
        try:
            with warnings.catch_warnings (record=True) as w:
                warnings.simplefilter ("always")
                mic = [m for m in sc.all_microphones() if "VB-Audio" in m.name][0] if s.far else sc.get_microphone (str (sc.default_speaker().id), include_loopback=True)
                with mic.recorder (s.sr, channels=2, blocksize=4800) as r:
                    while s.go: s.b.append (r.record (4800))
                s.lost = len (w)
        except Exception as e: s.err = e
    def end (s): 
        s.go = False; s.t.join()
        if s.err: print ("    recorder:", repr (s.err))
        return np.concatenate (s.b).astype ("f4") if s.b else np.zeros ((48000, 2), "f4")
def rms (x, sr, ms=10):
    w = sr * ms // 1000; n = len (x) // w; return 20 * np.log10 (np.sqrt ((x[:n * w].reshape (n, -1) ** 2).mean (1)) + 1e-9)

def put (saved, setup):   # the saved settings with this device in them
    if "<DEVICESETUP" in saved: return re.sub (r"<DEVICESETUP[^>]*/>", lambda m: setup, saved)
    if re.search (r"<STANDALONE_STATE[^>]*/>", saved): return re.sub (r"(<STANDALONE_STATE[^>]*?)/>", lambda m: m.group (1) + ">" + setup + "</STANDALONE_STATE>", saved, count=1)
    return re.sub (r"(<STANDALONE_STATE[^>]*>)", lambda m: m.group (1) + setup, saved, count=1)
def start(): 
    p = subprocess.Popen ([exe]); t = time.time()
    while not window (p.pid) and time.time() - t < 25: time.sleep (0.1)
    time.sleep (5); front (p.pid); return p
def quit (p, what):
    u.PostMessageW (ctypes.c_void_p (window (p.pid)), 0x10, 0, 0)
    try: say (p.wait (15) == 0, "%s: closed by its window, exit code %s" % (what, p.returncode))
    except subprocess.TimeoutExpired: say (False, what + ": did not quit"); p.kill()
def plays (what, seconds=2.0, keys="adg"):
    r = Rec ("Exclusive" in what); time.sleep (0.7)
    for k in keys: key (k, True)
    time.sleep (seconds)
    for k in keys: key (k, False)
    time.sleep (1.5); x = r.end(); lv = rms (x, r.sr); on = lv > -60
    first = int (np.argmax (on)) * 10 if on.any() else -1; hold = lv[first // 10 + 10 : first // 10 + int (seconds * 100) - 20] if on.any() else np.zeros (0) - 99
    ok = on.any() and len (hold) > 0
    gaps = int ((hold < np.median (hold) - 25).sum()) if ok else -1
    say (bool (ok and gaps == 0 and lv[-20:].max() < -60), "%s: loudest %.1f dB, %d of %d parts of 10 ms fell silent while held, %.1f dB after the keys, recorder overruns %d" % (what, lv.max(), gaps, len (hold), lv[-20:].max(), r.lost))
    return x, r.sr

for root in ("HKCU", "HKLM"):   # programs may listen to the cable's other end
    for sub in ("", "\\NonPackaged"): subprocess.run (["reg", "add", root + "\\Software\\Microsoft\\Windows\\CurrentVersion\\CapabilityAccessManager\\ConsentStore\\microphone" + sub, "/v", "Value", "/t", "REG_SZ", "/d", "Allow", "/f"], capture_output=True)
print (ps ("Get-CimInstance Win32_SoundDevice | Format-List Name,Status")); print (sc.all_speakers(), sc.default_speaker(), sc.all_microphones())
p = start(); shot ("started"); x, sr = plays ("first start, default driver")
np.save (os.path.join (out, "first.npy"), x[: sr * 5].astype ("f4"))
plays ("a chord held for a minute", 60)
quit (p, "first start"); saved = open (prefs, encoding="utf-8").read() if os.path.exists (prefs) else ""
print (re.findall (r"<DEVICESETUP[^>]*>", saved) or saved[:600])

# every driver the Settings offer, chosen in the saved settings
for t in ("Windows Audio", "Windows Audio (Low Latency Mode)", "Windows Audio (Exclusive Mode)", "DirectSound"):
    name = "Primary Sound Driver" if t == "DirectSound" else sc.default_speaker().name
    for rate in ("48000.0", "44100.0"):
        setup = '<DEVICESETUP deviceType="%s" audioOutputDeviceName="%s" audioInputDeviceName="" audioDeviceRate="%s"/>' % (t, name, rate)
        s = put (saved, setup)
        if s == saved: say (None, "no sound settings were saved: " + saved[:200]); break
        open (prefs, "w", encoding="utf-8").write (s); p = start(); plays ("%s at %s" % (t, rate)); shot ("driver-" + re.sub (r"\W+", "-", t)); quit (p, t)
        after = open (prefs, encoding="utf-8").read(); print ("   ", re.findall (r"<DEVICESETUP[^>]*>", after))
if saved: open (prefs, "w", encoding="utf-8").write (saved)

# the interface is pulled out while a chord sounds, and put back
p = start(); dev = ps ("(Get-PnpDevice -Class MEDIA -Status OK | Where-Object FriendlyName -like '*VB-Audio*' | Select-Object -First 1).InstanceId"); print (dev)
for i in range (3):
    for k in "adg": key (k, True)
    time.sleep (1); ps ("Disable-PnpDevice -InstanceId '%s' -Confirm:$false" % dev); time.sleep (4)
    for k in "adg": key (k, False)
    say (p.poll() is None, "device pulled out while playing (%d): still running" % (i + 1)); shot ("pulled-%d" % i)
    ps ("Enable-PnpDevice -InstanceId '%s' -Confirm:$false" % dev); time.sleep (6); front (p.pid)
    try: plays ("device back (%d), nothing touched" % (i + 1))
    except Exception as e: say (None, "recorder after the device came back: %r" % (e,))
shot ("back"); quit (p, "after the device came and went")

# started with no device at all, which then appears
ps ("Disable-PnpDevice -InstanceId '%s' -Confirm:$false" % dev); time.sleep (3); p = start(); shot ("no-device"); say (p.poll() is None, "started with no sound device")
ps ("Enable-PnpDevice -InstanceId '%s' -Confirm:$false" % dev); time.sleep (6); front (p.pid); plays ("device plugged in after the start"); shot ("plugged-later"); quit (p, "started without a device")

# the sound service restarted under it, and two copies at once
p = start()
def busy(): return ps ("$a=(Get-Process -Id %d).CPU; Start-Sleep 3; [math]::Round(((Get-Process -Id %d).CPU-$a)/3*100)" % (p.pid, p.pid))
print ("    CPU before, % of a core:", busy())
for i in range (3):
    ps ("Restart-Service audiosrv -Force"); print ("    CPU just after:", busy()); time.sleep (5); front (p.pid); plays ("the sound service was restarted (%d)" % (i + 1)); print ("    CPU:", busy())
ps ("Disable-PnpDevice -InstanceId '%s' -Confirm:$false" % dev); time.sleep (4); ps ("Enable-PnpDevice -InstanceId '%s' -Confirm:$false" % dev); time.sleep (6); front (p.pid); plays ("then the device pulled out and put back")
ps ("Stop-Service audiosrv -Force"); time.sleep (12); ps ("Start-Service audiosrv"); time.sleep (8); front (p.pid); plays ("the sound service stopped for 12 seconds and started again")
q = start(); front (q.pid); plays ("a second copy open"); front (p.pid); plays ("the first copy again"); quit (q, "second copy"); quit (p, "first copy")

# the same quick restart with the other drivers
for t in ("Windows Audio (Low Latency Mode)", "DirectSound", "Windows Audio (Exclusive Mode)"):
    if not saved: break
    name = "Primary Sound Driver" if t == "DirectSound" else sc.default_speaker().name
    open (prefs, "w", encoding="utf-8").write (put (saved, '<DEVICESETUP deviceType="%s" audioOutputDeviceName="%s" audioInputDeviceName="" audioDeviceRate="48000.0"/>' % (t, name))); p = start()
    ps ("Restart-Service audiosrv -Force"); print ("    CPU just after:", busy()); time.sleep (7); front (p.pid); plays (t + ", the sound service was restarted"); print ("    CPU:", busy()); quit (p, t)

# the choice of no sound is kept
if saved:
    setup = '<DEVICESETUP deviceType="Windows Audio" audioOutputDeviceName="" audioInputDeviceName="" audioDeviceOff="1"/>'
    s = put (saved, setup)
    open (prefs, "w", encoding="utf-8").write (s); p = start(); r = Rec(); time.sleep (0.5); key ("a", True); time.sleep (1); key ("a", False); lv = rms (r.end(), r.sr)
    quit (p, "no sound chosen"); after = open (prefs, encoding="utf-8").read(); say (lv.max() < -60 and 'audioDeviceOff="1"' in after, "no sound chosen: %.1f dB, kept: %s" % (lv.max(), re.findall (r"<DEVICESETUP[^>]*>", after)))
print ("END, %d failed" % bad); sys.exit (0)
