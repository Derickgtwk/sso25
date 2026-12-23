#!/usr/bin/env bash
# The Standalone app as people use it (Linux, under X): start it, play the computer keyboard,
# resize the window to odd sizes, minimize and restore it, start a second copy at the same time,
# then close each with the window's close button. Every copy must keep running until it is closed,
# and then quit by itself, without a crash, within a few seconds.
#   tests/standalone_stress.sh <path of the SSO-25 app> <sendclose tool>
# Needs DISPLAY (xvfb-run, with -noreset) and xdotool. sendclose: tests/sendclose.c (WM_DELETE_WINDOW to a window).
set -u
app="$1"; sendclose="$2"
fail=0
home=$(mktemp -d); export HOME="$home"   # its own settings and preset folders
start() {
    "$app" > "$home/log$1.txt" 2>&1 &
    pids[$1]=$!
    for _ in $(seq 50); do
        win=$(xdotool search --pid "${pids[$1]}" 2>/dev/null | head -1)
        [[ -n "$win" ]] && break
        sleep 0.2
    done
    wins[$1]="$win"
    [[ -n "$win" ]] || { echo "FAIL: copy $1 opened no window"; fail=1; }
}
alive() { kill -0 "${pids[$1]}" 2>/dev/null; }

start 1
sleep 2
w="${wins[1]:-}"
if [[ -n "$w" ]]; then
    # play: the computer keyboard plays the manuals
    xdotool windowfocus --sync "$w" 2>/dev/null
    for k in a s d f g h j k a d g; do xdotool keydown --window "$w" "$k"; sleep 0.03; done
    sleep 0.5
    for k in a s d f g h j k; do xdotool keyup --window "$w" "$k"; done
    # sizes no one should ask for, then back
    for size in "1 1" "50 3000" "4000 4000" "300 200" "1280 800"; do xdotool windowsize "$w" $size; sleep 0.3; done
    xdotool windowminimize "$w" 2>/dev/null; sleep 0.3; xdotool windowmap "$w" 2>/dev/null; sleep 0.3
fi
alive 1 || { echo "FAIL: the app quit while being used"; fail=1; }
# a second copy at the same time (same settings file and preset folder)
start 2
sleep 2
alive 2 || { echo "FAIL: a second copy did not keep running"; fail=1; }
for i in 2 1; do
    [[ -n "${wins[$i]:-}" ]] || continue
    "$sendclose" "${wins[$i]}" > /dev/null
    for _ in $(seq 50); do alive "$i" || break; sleep 0.1; done
    if alive "$i"; then echo "FAIL: copy $i did not quit after its window was closed"; kill -9 "${pids[$i]}"; fail=1
    else
        wait "${pids[$i]}"; rc=$?
        echo "copy $i closed, exit code $rc"
        [[ $rc == 0 ]] || { echo "FAIL: copy $i exit code $rc"; tail -5 "$home/log$i.txt"; fail=1; }
    fi
done
rm -rf "$home"
[[ $fail == 0 ]] && echo "PASS standalone" || echo "FAIL standalone"
exit $fail
