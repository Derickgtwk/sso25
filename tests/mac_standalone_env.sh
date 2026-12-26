#!/bin/bash
# One run of the macOS Standalone in a given environment (.github/workflows/mac-env.yml):
#   tests/mac_standalone_env.sh <label> <SSO-25.app> <results folder>
# Starts the app, waits for its window, takes a picture of it and checks that something was drawn
# (a window that was never drawn is one flat colour), then quits it the way Cmd-Q does and expects
# it to close by itself with exit code 0. Prints "RESULT <label> PASS|FAIL <details>".
# SSO25_ARCH=x86_64 runs the Intel half (Rosetta on Apple silicon). MACWIN = tests/mac_windows.swift built.
label=$1; app=$2; out=$3
mkdir -p "$out"
exe="$app/Contents/MacOS/SSO-25"
log="$out/$label.log"
here=$(cd "$(dirname "$0")" && pwd)
tmo() { perl -e 'alarm shift; exec @ARGV' "$@"; }   # macOS has no timeout(1)
bundle_id=$(plutil -extract CFBundleIdentifier raw "$app/Contents/Info.plist")

if [[ -n "$SSO25_ARCH" ]]; then arch "-$SSO25_ARCH" "$exe" > "$log" 2>&1 &
else "$exe" > "$log" 2>&1 & fi
pid=$!

win=""
for _ in $(seq 1 60); do
    sleep 0.5
    kill -0 $pid 2>/dev/null || break
    win=$("$MACWIN" $pid | sort -k4 -n -r | head -1)
    [[ -n "$win" ]] && break
done
detail=""; ok=1; settled=""
if [[ -z "$win" ]]; then
    ok=0; detail="no window"
else
    sleep 3   # first frames
    read -r id x y w h <<< "$win"
    detail="window ${w}x${h} at $x,$y"
    spread=-1
    for try in 1 2 3 4 5; do   # the first start of a slow machine can take a few seconds to draw
        screencapture -x -o -l "$id" "$out/$label.png" 2>> "$log"
        [[ -s "$out/$label.png" ]] || break
        sips -s format bmp "$out/$label.png" --out "$out/$label.bmp" > /dev/null 2>&1
        spread=$(python3 "$here/image_spread.py" "$out/$label.bmp" 2>/dev/null || echo 0)
        rm -f "$out/$label.bmp"
        (( spread >= 5 )) && break
        sleep 2
    done
    # the picture kept is the settled one: a Metal seen for the first time still compiles shaders, and the wood and
    # metal textures arrive after the first frame. Three alike in a row, 2 s apart (the display's cursor may blink).
    # The textures take over 7 s on a busy machine: the pictures compared with each other wait for them longer.
    case "$label" in default-again|old-metal|oldest-metal) least=14 ;; *) least=0 ;; esac
    if (( spread >= 5 )); then
        alike=0; waited=0
        cp "$out/$label.png" "$out/$label-early.png"
        sips -s format bmp "$out/$label.png" --out "$out/$label-last.bmp" > /dev/null 2>&1
        while (( (alike < 2 || waited < least) && waited < 30 )); do
            sleep 2; waited=$((waited + 2))
            screencapture -x -o -l "$id" "$out/$label.png" 2>> "$log"
            sips -s format bmp "$out/$label.png" --out "$out/$label-now.bmp" > /dev/null 2>&1
            seen=$(python3 "$here/same_picture.py" "$out/$label-last.bmp" "$out/$label-now.bmp")
            if [[ "$seen" == *PASS* ]]; then alike=$((alike + 1)); else alike=0; echo "$label at $waited s: $seen"; fi
            mv "$out/$label-now.bmp" "$out/$label-last.bmp"
        done
        rm -f "$out/$label-last.bmp"
        if (( alike >= 2 )); then settled=", settled within $waited s"; else ok=0; settled=", never settled"; fi
    fi
    if (( spread >= 0 )); then
        detail="$detail, spread $spread"
        (( try > 1 )) && detail="$detail (after $(( (try - 1) * 2 )) s more)"
        detail="$detail$settled"
        (( spread >= 5 )) || { ok=0; detail="$detail (not drawn)"; }
    else
        detail="$detail, no picture (screen recording not allowed?)"
    fi
fi

# Quit: an Apple "quit" event is what Cmd-Q and the Dock send; SIGTERM if that is not allowed here
how="quit event"
if kill -0 $pid 2>/dev/null; then
    tmo 10 osascript -e "tell application \"System Events\" to set p to first process whose unix id is $pid" \
        -e 'tell p to set frontmost to true' > /dev/null 2>&1
    if [[ "$SSO25_QUIT" == close ]]; then
        # the red close button, through the accessibility interface (if this runner allows it)
        how="close button"
        tmo 10 osascript -e "tell application \"System Events\" to tell (first process whose unix id is $pid)" \
            -e 'click (first button of window 1 whose subrole is "AXCloseButton")' -e 'end tell' \
            >> "$log" 2>&1 || { how="SIGTERM (close button not reachable)"; kill -TERM $pid; }
    else
        # (the answer can be an error, -128, when the app turns the quit into its own, later, quit)
        tmo 10 osascript -e "tell application id \"$bundle_id\" to quit" >> "$log" 2>&1 || how="quit event (answered $?)"
    fi
    waited=0
    while kill -0 $pid 2>/dev/null && (( waited < 60 )); do sleep 1; waited=$((waited + 1)); done
    how="$how, closed in ${waited} s"
    if kill -0 $pid 2>/dev/null && [[ $how != SIGTERM* ]]; then how="$how, SIGTERM"; kill -TERM $pid
        for _ in $(seq 1 30); do kill -0 $pid 2>/dev/null || break; sleep 0.5; done; fi
    if kill -0 $pid 2>/dev/null; then kill -9 $pid; ok=0; detail="$detail, did not quit ($how)"; fi
else
    ok=0; detail="$detail, closed by itself"
fi
wait $pid; rc=$?
detail="$detail, exit $rc after $how"
[[ $rc == 0 ]] || ok=0
if (( ok )); then echo "RESULT $label PASS $detail"; else echo "RESULT $label FAIL $detail"; tail -20 "$log"; fi
echo "RESULT $label $( ((ok)) && echo PASS || echo FAIL ) $detail" >> "$out/results.txt"
