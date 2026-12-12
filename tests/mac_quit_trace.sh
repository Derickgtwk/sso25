#!/bin/bash
# Diagnostic (mac-env.yml): which code a quit Apple event reaches in the Standalone.
#   tests/mac_quit_trace.sh <SSO-25.app>
app=$1
tmo() { perl -e 'alarm shift; exec @ARGV' "$@"; }
"$app/Contents/MacOS/SSO-25" > /tmp/quit-trace-app.log 2>&1 & pid=$!
sleep 8
cat > /tmp/quit-trace.lldb <<LLDB
process attach --pid $pid
expr -l objc -O -- (id)[(id)NSApp class]
expr -l objc -O -- (id)[(id)NSApp delegate]
breakpoint set -n "-[NSApplication terminate:]" -G true -C "bt 8"
breakpoint set -n "-[SDL3Application terminate:]" -G true -C "bt 8"
breakpoint set -r "applicationShouldTerminate" -G true -C "bt 8"
breakpoint set -r "handleQuitEvent" -G true -C "bt 8"
breakpoint set -n SDL_SendQuit -G true -C "bt 8"
breakpoint set -r "systemRequestedQuit" -G true -C "bt 8"
breakpoint set -r "MessageManager::stopDispatchLoop" -G true -C "bt 8"
continue
LLDB
( sleep 12; bundle_id=$(plutil -extract CFBundleIdentifier raw "$app/Contents/Info.plist")
  tmo 10 osascript -e "tell application id \"$bundle_id\" to quit"; echo "osascript: $?"
  sleep 40; kill -0 $pid 2>/dev/null && echo "still running 40 s after the quit event" || echo "quit" ) &
tmo 90 lldb --batch -s /tmp/quit-trace.lldb 2>&1 | tail -150
kill -9 $pid 2>/dev/null; wait
cat /tmp/quit-trace-app.log | tail -20
