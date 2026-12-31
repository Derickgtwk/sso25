#!/usr/bin/env bash
# The Standalone app played on the computer keyboard, and started with and without a sound device (Linux, under X):
#   1. A plays from the moment the app opens, after clicks on the panel, the top bar and the on-screen keyboard, and
#      after the Settings close; it stops when the key is let go
#   2. the arrows step through the presets, Ctrl and + or - change the size of the window
#   3. opened once with no sound device and a MIDI controller plugged in, it still plays the next time, with one
#   4. the sound server restarted under it: it plays again by itself
#   5. what each MIDI controller plays (the PLAYS lines of midi-inputs.xml, set on the MIDI button): a keyboard
#      that sends its zones on two channels plays the Swell alone, a key it sends twice is one key, two keyboards on
#      one channel play a manual each, an organ goes by its channels, and "all notes off" ends only the notes of the
#      keyboard that sends it
#   6. "no sound" chosen in Settings (audioDeviceOff in standalone.xml) is kept
#   tests/standalone_keys_sound.sh <path of the SSO-25 app> <fake_alsa_seq.so> <sendclose tool>
# The sound device is a JACK server without a sound card. Playing is seen on the panel's level meters.
# Needs DISPLAY (xvfb-run -s "-screen 0 1600x1100x24 -noreset"), xdotool, imagemagick and jackd2.
set -u
app="$1"; fake="$2"; sendclose="$3"
fail=0
home=$(mktemp -d); export HOME="$home" JACK_NO_AUDIO_RESERVATION=1 JACK_NO_START_SERVER=1
conf="$home/.config/derickgtwk/SSO-25"; mkdir -p "$conf"
jack=""

ok()  { echo "ok   $1"; }
bad() { echo "FAIL $1"; fail=1; import -window root "$PWD/keys-fail-$fail.png" 2>/dev/null; }

sound_on() {
    jackd --no-realtime -d dummy -r 48000 -p 512 > "$home/jack.txt" 2>&1 &
    jack=$!
    sleep 2
    kill -0 "$jack" 2>/dev/null || { echo "FAIL: the JACK server did not start"; cat "$home/jack.txt"; exit 1; }
}
sound_off() { [[ -n "$jack" ]] && kill "$jack" 2>/dev/null && wait "$jack" 2>/dev/null; jack=""; }

plugged="20 0 Keyboard A"
open_app() {   # with a MIDI controller plugged in
    rm -f "$home/ctl"; mkfifo "$home/ctl"
    FAKEMIDI_CTL="$home/ctl" FAKEMIDI_INIT="$plugged" LD_PRELOAD="$fake" "$app" > "$home/log.txt" 2>&1 &
    pid=$!
    win=""
    for _ in $(seq 100); do
        win=$(xdotool search --pid "$pid" 2>/dev/null | head -1)
        [[ -n "$win" ]] && break
        sleep 0.2
    done
    [[ -n "$win" ]] || { echo "FAIL: no window"; tail -20 "$home/log.txt"; exit 1; }
    sleep 4
    xdotool windowfocus "$win" 2>/dev/null   # there is no window manager to do it
    sleep 0.5
    size
}
close_app() {
    "$sendclose" "$win" > /dev/null
    for _ in $(seq 50); do kill -0 "$pid" 2>/dev/null || break; sleep 0.2; done
    kill -0 "$pid" 2>/dev/null && { bad "still running after its window was closed"; kill -9 "$pid"; }
    wait "$pid" 2>/dev/null || { bad "exit code $?"; tail -20 "$home/log.txt"; }
}
size() { eval "$(xdotool getwindowgeometry --shell "$win")"; }
click() { xdotool mousemove $((X + WIDTH * $1 / 1000)) $((Y + $2)) click 1; sleep 0.8; }

panel=0   # the height of the panel and the top bar, without the on-screen keyboard
lit() {   # lit [low]: how much of the UPPER (or LOWER) meter, on the wood, is lit (bright green pixels)
    local up=491; [[ "${1:-}" == low ]] && up=480   # over the panel's foot, in thousandths of the width
    import -window root -crop $((WIDTH * 45 / 1000))x$((WIDTH * 6 / 1000))+$((X + WIDTH * 447 / 1000))+$((Y + panel - WIDTH * up / 1000)) +repage "$home/m.png"
    convert "$home/m.png" -channel G -separate +channel -threshold 45% -format '%[fx:int(mean*w*h+0.5)]' info:
}
plays() {   # plays <yes|no> <when>: A held lights the meter, and it goes dark after
    local n got=no
    xdotool keydown a
    for _ in $(seq 20); do n=$(lit); (( n > 30 )) && { got=yes; break; }; sleep 0.1; done
    xdotool keyup a
    if [[ "$got" == "$1" ]]; then ok "A plays: $got ($2)"; else bad "A plays: $got, expected $1 ($2)"; fi
    for _ in $(seq 40); do n=$(lit); (( n <= 30 )) && return; sleep 0.1; done
    bad "still sounding after the key was let go ($2)"
}
note() {   # note <client> <key> <velocity> <channel>, from a fake controller
    timeout 5 bash -c 'echo "$1" > "$2"' _ "note $1 0 $2 $3 $4" "$home/ctl" || bad "the app is not reading MIDI"
    sleep 0.15
}
control() {   # control <client> <controller> <value> <channel>
    timeout 5 bash -c 'echo "$1" > "$2"' _ "cc $1 0 $2 $3 $4" "$home/ctl" || bad "the app is not reading MIDI"
    sleep 0.15
}
meters() {   # meters <upper yes|no> <lower yes|no> <when>
    local u l
    for _ in $(seq 20); do
        u=no; l=no; (( $(lit) > 30 )) && u=yes; (( $(lit low) > 30 )) && l=yes
        [[ "$u$l" == "$1$2" ]] && { sleep 0.3; u=no; l=no; (( $(lit) > 30 )) && u=yes; (( $(lit low) > 30 )) && l=yes; }
        [[ "$u$l" == "$1$2" ]] && { ok "upper $u, lower $l ($3)"; return; }
        sleep 0.1
    done
    bad "upper $u, lower $l, expected $1 and $2 ($3)"
}
changes() {   # changes <key> <what>: the key changes the picture of the preset's name
    import -window root -crop $((WIDTH * 30 / 100))x$((panel * 4 / 100))+$((X + WIDTH * 51 / 100))+$((Y + panel * 55 / 1000)) +repage "$home/before.png"
    xdotool key "$1"; sleep 1.5
    import -window root -crop $((WIDTH * 30 / 100))x$((panel * 4 / 100))+$((X + WIDTH * 51 / 100))+$((Y + panel * 55 / 1000)) +repage "$home/after.png"
    local d; d=$(compare -metric AE -fuzz 20% "$home/before.png" "$home/after.png" null: 2>&1)
    if (( ${d%%[. ]*} > 100 )); then ok "$2"; else bad "$2: nothing changed"; fi
}

# opened once without a sound device
open_app; panel=$HEIGHT
plays no "no sound device"
close_app
grep -q MIDIINPUT "$conf/standalone.xml" || bad "the MIDI controller is not in standalone.xml: this test no longer tests it"

sound_on
open_app; panel=$HEIGHT
plays yes "as soon as the app opens, the first time with a sound device"
click 500 $((HEIGHT - 6));  plays yes "after a click on the wood"
click 480 14;               plays yes "after a click on the top bar"
click 965 14; sleep 1; xdotool key Escape; sleep 1; plays yes "after the Settings"
click 890 14; sleep 0.5; size; plays yes "with the on-screen keyboard open"
click 500 $((HEIGHT - 12)); plays yes "after a click on the on-screen keyboard"
click 890 14; sleep 0.5; size
changes Right "the right arrow: the next preset"
before=$WIDTH; xdotool key ctrl+minus; sleep 1; size; small=$WIDTH
if (( small < before )); then ok "Ctrl and -: $before to $small"; else bad "Ctrl and -: still $small wide"; fi
xdotool key ctrl+equal; sleep 1; size; panel=$HEIGHT   # on a small screen not the size it had
if (( WIDTH > small )); then ok "Ctrl and +: $small to $WIDTH"; else bad "Ctrl and +: still $WIDTH wide"; fi
sound_off; sleep 5; sound_on; sleep 5
plays yes "after the sound server was stopped for a while and started again"
close_app
sound_off

# what each controller plays, on the panel as it is at the first start
rm -rf "$conf"; mkdir -p "$conf"
printf '%s\n' '<SSO25_MIDI_INPUTS mode="all"><PLAYS name="Zones" identifier="20-0" part="Swell"/><PLAYS name="Low" identifier="99-0" part="Great"/></SSO25_MIDI_INPUTS>' > "$conf/midi-inputs.xml"
sound_on
plugged="20 0 Zones;24 0 Low;28 0 Organ"
open_app; panel=$HEIGHT
note 20 60 100 1; meters yes no "a keyboard for the Swell, its zone on channel 1"
note 20 60 100 2; note 20 60 0 1; meters yes no "the same key on channel 2 too, let go on channel 1 only"
note 20 60 0 2;   meters no no "let go on both"
note 20 48 100 2; meters yes no "its zone on channel 2"
note 20 48 0 2;   meters no no "let go"
note 24 60 100 1; meters no yes "a keyboard for the Great, found by its name, on channel 1"
note 24 60 0 1;   meters no no "let go"
note 28 60 100 1; meters yes no "an organ, by channel: channel 1"
note 28 60 0 1;   meters no no "let go"
note 28 60 100 2; meters no yes "an organ, by channel: channel 2"
note 28 60 0 2;   meters no no "let go"
note 24 60 100 1; note 28 64 100 2; note 20 60 100 1; control 20 123 0 1; meters no yes "all notes off from the Swell's keyboard: the Great goes on"
control 24 123 0 1; meters no yes "and from one of the two that play the Great: the other's note goes on"
control 28 123 0 2; meters no no "and from the other"
note 24 60 100 1; control 28 120 0 1; meters no no "all sound off stops the whole organ"
close_app
(( $(grep -oE '<PLAYS name="(Zones|Low)"[^>]*part="(Swell|Great)"' "$conf/midi-inputs.xml" | wc -l) == 2 )) && ok "what they play is kept" || { bad "what they play was lost"; cat "$conf/midi-inputs.xml"; }
sound_off
rm -f "$conf/midi-inputs.xml"
plugged="20 0 Keyboard A"

# no sound, chosen in Settings
mkdir -p "$conf"
printf '%s\n' '<STANDALONE_STATE version="1"><DEVICESETUP deviceType="JACK" audioOutputDeviceName="" audioInputDeviceName="" audioDeviceOff="1"/></STANDALONE_STATE>' > "$conf/standalone.xml"
sound_on
open_app; panel=$HEIGHT
plays no "no sound was chosen in Settings"
close_app
grep -q 'audioDeviceOff="1"' "$conf/standalone.xml" && ok "the choice of no sound is kept" || bad "the choice of no sound was lost"
sound_off

rm -rf "$home"
[[ "$fail" == 0 ]] && echo "PASS standalone keys and sound device" || echo "FAIL standalone keys and sound device"
exit "$fail"
