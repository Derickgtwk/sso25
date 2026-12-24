# The crash of a test host in a few lines: python3 mac_crash.py <report.ips> (macOS writes them to ~/Library/Logs/DiagnosticReports)
import json, sys

head, body = open(sys.argv[1], encoding="utf-8", errors="replace").read().split("\n", 1)
d = json.loads(body)
print("crash of", d.get("procName"), "|", (d.get("exception") or {}).get("type"), (d.get("exception") or {}).get("subtype", ""),
      "|", (d.get("termination") or {}).get("indicator", ""), "|", json.dumps(d.get("asi", ""))[:400])
images = d["usedImages"]
thread = d["threads"][d.get("faultingThread", 0)]
print("  thread:", thread.get("name"), thread.get("queue"))
for f in d.get("lastExceptionBacktrace", [])[:16] + thread["frames"][:26]:
    print("   ", images[f["imageIndex"]].get("name"), f.get("symbol", hex(f["imageOffset"])), "+", f.get("symbolLocation", ""))
