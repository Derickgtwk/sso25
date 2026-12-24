#!/usr/bin/env bash
# The Standalone window keeps its size when the on-screen keyboard and the Symphonizer plate come and go, on a screen
# where it opens below 100 % (Linux, under X):
#   tests/standalone_window_size.sh <path of the SSO-25 app> <sendclose tool>
# Needs DISPLAY (xvfb-run -s "-screen 0 1366x768x24 -noreset") and xdotool.
set -u
app="$1"; sendclose="$2"
fail=0
export HOME; HOME=$(mktemp -d)

open_app() {
    "$app" > "$HOME/log.txt" 2>&1 &
    pid=$!
    win=""
    for _ in $(seq 100); do
        win=$(xdotool search --pid "$pid" 2>/dev/null | head -1)
        [[ -n "$win" ]] && break
        sleep 0.2
    done
    [[ -n "$win" ]] || { echo "FAIL: no window"; tail -20 "$HOME/log.txt"; exit 1; }
    sleep 4
    xdotool windowfocus "$win" 2>/dev/null   # there is no window manager to do it
    size
}
size() { eval "$(xdotool getwindowgeometry --shell "$win")"; }
same() {   # same <width> <height> <when>: to the point, or the loss adds up
    size
    if [[ $WIDTH == "$1" && $HEIGHT == "$2" ]]; then echo "ok   $3: ${WIDTH}x$HEIGHT"
    else echo "FAIL $3: ${WIDTH}x$HEIGHT instead of $1x$2"; fail=1; fi
}

open_app
w=$WIDTH; h=$HEIGHT; echo "opened at ${w}x$h"
(( w < 1280 )) || { echo "FAIL: it opened at 100 %, where nothing can be seen: use a smaller screen"; exit 1; }

for i in 1 2 3 4; do
    xdotool mousemove --window "$win" $((w - 145)) 14 click 1; sleep 1.5
    same "$w" $((h + 80)) "keyboard opened, $i"
    xdotool mousemove --window "$win" $((w - 145)) 14 click 1; sleep 1.5
    same "$w" "$h" "keyboard closed, $i"
done

# once through the factory presets: a few of them open the plate, the ones after them close it
seen=0
for i in $(seq 110); do
    xdotool key Right; sleep 0.2
    size
    if (( HEIGHT > h + 60 )); then
        (( seen )) || sleep 1.5   # long enough for the change to be over
        size; seen=1
        [[ $WIDTH == "$w" ]] || { echo "FAIL plate open, preset $i: $WIDTH points wide instead of $w"; fail=1; }
    fi
done
(( seen )) && echo "ok   the plate was seen open" || { echo "FAIL: no preset opened the plate"; fail=1; }
sleep 2
size; (( HEIGHT > h + 60 )) && { echo "FAIL: the plate is still open after the last preset"; fail=1; }
same "$w" "$h" "after 110 presets"

for i in 1 2; do
    "$sendclose" "$win" > /dev/null
    for _ in $(seq 50); do kill -0 "$pid" 2>/dev/null || break; sleep 0.2; done
    wait "$pid" 2>/dev/null
    open_app
    same "$w" "$h" "opened again, $i"
done
kill "$pid"; wait "$pid" 2>/dev/null

# Windows and the Mac change the window at once, before the call returns; SDL can be told to do so here too
export SDL_VIDEO_SYNC_WINDOW_OPERATIONS=1
open_app
same "$w" "$h" "changed at once: opened"
for i in 1 2 3; do
    xdotool mousemove --window "$win" $((w - 145)) 14 click 1; sleep 1.5
    same "$w" $((h + 80)) "changed at once: keyboard opened, $i"
    xdotool mousemove --window "$win" $((w - 145)) 14 click 1; sleep 1.5
    same "$w" "$h" "changed at once: keyboard closed, $i"
done
kill "$pid"; wait "$pid" 2>/dev/null

rm -rf "$HOME"
(( fail )) && { echo "FAILED"; exit 1; }
echo "PASS"
