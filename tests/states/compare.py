# Old projects must open as they were saved.
#   python3 compare.py <expected> <Vst3Host loadstate output>
# <expected>: what the build that saved the state (SSO-25 1.0.0 on JUCE, 0.8.1) read back from it,
# "host-id value title" per parameter (Vst3Host loadstate, with that build). The current build must
# read the same value for every one of those host IDs; parameters added since get their defaults.
# In sso25-0.8.4.9.expected the brass and first strings are written by hand: the current build plays them on the
# synthesizer (its mixer) and the Freeman strings, so they read off and those read on. The .auproject and
# .auexpected files are the same for the Audio Unit (AuZoo savestate with the released versions), and so are the
# brass and strings in 0.8.4.9's (its Wow Wow was off, on Full: it reads off).
import sys

def read(path):
    out = {}
    with open(path, encoding="utf-8", errors="replace") as f:
        for line in f:
            p = line.rstrip("\r\n").split(" ", 2)
            if len(p) == 3 and p[0].isdigit():
                out[p[0]] = (float(p[1]), p[2])
    return out

want, got = read(sys.argv[1]), read(sys.argv[2])
bad = 0
for pid, (v, title) in want.items():
    if pid not in got:
        print(f"FAIL: {title} (id {pid}) is gone"); bad += 1
    elif abs(got[pid][0] - v) > 0.002:
        print(f"FAIL: {title} (id {pid}) was {v:.3f}, now reads {got[pid][0]:.3f}"); bad += 1
print(f"{len(want)} parameters checked, {bad} wrong; new since: " + ", ".join(t for k, (_, t) in got.items() if k not in want))
sys.exit(1 if bad or not want else 0)
