# The keying and the generator (the two halves of Organ in the menu) are saved by name, not as parameters. "change" writes a copy of a new project with
# the choice that is not the default in each (the same length, so nothing else in the file has to change); "check" looks for them
# in what the plugin saved after opening that copy. The copy names the keying of 0.8.5, GAK25H, which is the H25R's now.
#   python3 choices.py change <state> <copy>  |  check <state>
import sys

OTHER = {b"keying": b"GAK25H", b"generator": b"H25R"}
if sys.argv[1] == "check": OTHER[b"keying"] = b"H25R"
DEFAULT = b"Lincolnwood"

data = open(sys.argv[2], "rb").read()
bad = 0
for key, name in OTHER.items():
    was, now = key + b'="' + DEFAULT + b'"', key + b'="' + name + b'"'
    if sys.argv[1] == "change":
        bad += data.count(was) == 0
        data = data.replace(was, now + b" " * (len(was) - len(now)))
    else:
        bad += data.count(now) == 0
    print(("FAIL: " if bad else "ok:   ") + sys.argv[1] + " " + now.decode())
if sys.argv[1] == "change":
    open(sys.argv[3], "wb").write(data)
sys.exit(1 if bad else 0)
