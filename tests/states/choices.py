# The keying and the generator (the two halves of Organ in the menu) are saved by name, not as parameters, and the limiter and whether the drawbars count as 1 or 0. "change" writes a copy of a new project with
# the choice that is not the default in each (the same length, so nothing else in the file has to change); "check" looks for them
# in what the plugin saved after opening that copy. The copy names the keying of 0.8.5, GAK25H, which is the H25R's now.
# With an organ's name at the end (MX-1), both halves take that one.
#   python3 choices.py change <state> <copy> [organ]  |  check <state> [organ]
import sys

OTHER = {b"keying": b"GAK25H", b"generator": b"H25R", b"limiter": b"1", b"bars": b"0"}
if sys.argv[1] == "check": OTHER[b"keying"] = b"H25R"
last = 4 if sys.argv[1] == "change" else 3
if len(sys.argv) > last: OTHER[b"keying"] = OTHER[b"generator"] = sys.argv[last].encode()
DEFAULT = {b"limiter": b"0", b"bars": b"1"}

data = open(sys.argv[2], "rb").read()
bad = 0
for key, name in OTHER.items():
    was, now = key + b'="' + DEFAULT.get(key, b"Lincolnwood") + b'"', key + b'="' + name + b'"'
    if sys.argv[1] == "change":
        bad += data.count(was) == 0
        data = data.replace(was, now + b" " * (len(was) - len(now)))
    else:
        bad += data.count(now) == 0
    print(("FAIL: " if bad else "ok:   ") + sys.argv[1] + " " + now.decode())
if sys.argv[1] == "change":
    open(sys.argv[3], "wb").write(data)
sys.exit(1 if bad else 0)
