#!/usr/bin/env bash
# The Standalone app's choice of MIDI controllers (cmake/sso25_standalone_midi.inl), on Linux with
# fake controllers (tests/fake_alsa_seq.c, so no MIDI hardware or /dev/snd/seq is needed):
#   1. first start: every controller plays, also one plugged in later or plugged in again
#   2. a kept choice: only the chosen controller plays; unplugged and plugged in again under
#      another ALSA number it plays again (found by its name); a new controller does not play
#   3. a choice made in Settings by an older version (standalone.xml) is kept
#   tests/standalone_midi.sh <path of the SSO-25 app> <fake_alsa_seq.so> <sendclose tool>
# Needs DISPLAY (xvfb-run -s "... -noreset": a virtual screen that resets when its last window closes can refuse the
# next start) and xdotool. sendclose: tests/sendclose.c.
set -u
app="$1"; fake="$2"; sendclose="$3"
fail=0
note=40

run() {   # run <name> <controllers plugged in at the start>
    name="$1"
    home=$(mktemp -d); export HOME="$home"
    conf="$home/.config/derickgtwk/SSO-25"; mkdir -p "$conf"
    ctl="$home/ctl"; mkfifo "$ctl"
    log="$home/log.txt"
    [[ -n "${prepare:-}" ]] && eval "$prepare"
    FAKEMIDI_CTL="$ctl" FAKEMIDI_INIT="$2" LD_PRELOAD="$fake" "$app" > "$log" 2>&1 &
    pid=$!
    win=""
    for _ in $(seq 50); do
        win=$(xdotool search --pid "$pid" 2>/dev/null | head -1)
        [[ -n "$win" ]] && break
        sleep 0.2
    done
    if [[ -z "$win" ]]; then
        echo "FAIL ($name): no window"; tail -20 "$log"; fail=1
    fi
    sleep 2
}

# The app reads the pipe: without it (it has quit) a plain write would wait for ever
say() { timeout 5 bash -c 'echo "$1" > "$2"' _ "$1" "$ctl" || echo "  ($name) the app is not reading: $1"; sleep 1; }

plays() {   # plays <client> <port> yes|no: a note from that controller reaches the organ or not
    note=$((note + 1))
    say "note $1 $2 $note 100"
    if grep -q "note $note from $1:$2 delivered" "$log"; then got=yes; else got=no; fi
    if [[ "$got" == "$3" ]]; then echo "ok   ($name) $1:$2 plays: $got"
    else echo "FAIL ($name) $1:$2 plays: $got, expected $3"; fail=1; fi
}

kept() {   # kept <text>: midi-inputs.xml holds it
    if grep -q "$1" "$conf/midi-inputs.xml" 2>/dev/null; then echo "ok   ($name) midi-inputs.xml has $1"
    else echo "FAIL ($name) midi-inputs.xml lacks $1:"; cat "$conf/midi-inputs.xml" 2>/dev/null; fail=1; fi
}

finish() {
    [[ -n "$win" ]] && "$sendclose" "$win" > /dev/null
    for _ in $(seq 50); do kill -0 "$pid" 2>/dev/null || break; sleep 0.2; done
    if kill -0 "$pid" 2>/dev/null; then echo "FAIL ($name): still running after close"; kill -9 "$pid"; fail=1; fi
    wait "$pid" 2>/dev/null; code=$?
    [[ "$code" == 0 ]] || { echo "FAIL ($name): exit code $code"; tail -20 "$log"; fail=1; }
    prepare=""
}

# 1. first start
run "first start" "20 0 Keyboard A;24 0 Keyboard B"
plays 20 0 yes; plays 24 0 yes
kept 'mode="all"'
say "add 30 0 Pedalboard C"; plays 30 0 yes
say "remove 20 0"; say "add 21 0 Keyboard A"; plays 21 0 yes
finish

# 2. a kept choice
prepare='printf "%s\n" "<SSO25_MIDI_INPUTS mode=\"chosen\"><INPUT name=\"Keyboard A\" identifier=\"20-0\"/></SSO25_MIDI_INPUTS>" > "$conf/midi-inputs.xml"'
run "kept choice" "20 0 Keyboard A;24 0 Keyboard B"
plays 20 0 yes; plays 24 0 no
say "remove 20 0"; say "add 22 0 Keyboard A"; plays 22 0 yes
kept 'identifier="22-0"'
say "add 40 0 Keyboard D"; plays 40 0 no
finish

# 3. the choice of an older version, in standalone.xml
prepare='printf "%s\n" "<STANDALONE_STATE version=\"1\"><DEVICESETUP deviceType=\"ALSA\"><MIDIINPUT name=\"Keyboard B\" identifier=\"24-0\" protocol=\"midi1\"/></DEVICESETUP></STANDALONE_STATE>" > "$conf/standalone.xml"'
run "older choice" "20 0 Keyboard A;24 0 Keyboard B"
plays 24 0 yes; plays 20 0 no
kept 'mode="chosen"'; kept 'Keyboard B'
finish

[[ "$fail" == 0 ]] && echo "Standalone MIDI choice: all passed"
exit "$fail"
