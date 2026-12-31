#!/bin/bash
# The Mac app as someone plays it, the Mac's half of tests/standalone_keys_sound.sh and standalone_window_size.sh: the
# computer keyboard from the start and after clicks and menus, Cmd + and -, the window's size with the on-screen
# keyboard, Ctrl and click, and sound devices that change, go away and come back, also with the sound service restarted.
# "Plays" is read from the green lights of the panel while a key is down.
#   mac_standalone_sound.sh <SSO-25.app> <results dir> <mac_windows> <mac_input>
# Needs two virtual sound devices (brew install --cask blackhole-2ch blackhole-16ch) and sudo, so it is for a CI machine.
app=$1; out=$2/sound; windows=$3; input=$4
mkdir -p "$out"; : > "$out/results.txt"
say() { echo "$@" | tee -a "$out/results.txt"; }
n=0
shot() { n=$((n + 1)); screencapture -x "$out/$(printf %02d $n)-$1.png"; }
# X Y W H: the window; PX PW: the panel in it (1348 x 651, below the title and the top bar, 28 each). On a small screen the
# system stops the window at the screen's width, wider than the panel, which then has a margin on each side.
place() {
    read -r id X Y W H <<< "$("$windows" $p | sort -k4 -n -r | head -1)"
    PW=$(( (H - 56) * 1348 / 651 )); (( PW > W )) && PW=$W; PX=$((X + (W - PW) / 2))
}
open_app() { open -n "$app"; sleep 9; p=$(pgrep -n -x SSO-25); place; echo "app $p window $W x $H at $X,$Y"; }
quit_app() { osascript -e 'tell application "SSO-25" to quit' > /dev/null 2>&1; for _ in 1 2 3 4 5 6 7 8 9 10; do kill -0 $p 2>/dev/null || return; sleep 1; done; say "FAIL did not quit"; kill -9 $p; }
# the green lights of the UPPER meter, on the wood, measured from the panel's foot (as in standalone_keys_sound.sh)
lit() { "$input" green $((PX + PW * 472 / 1000)) $((Y + H - PW * 473 / 1000)) $((PW * 43 / 1000)) $((PW * 6 / 1000)) "$out/part.png"; }
plays() {   # plays <yes|no> <when>
    local before now got=no need=$((W * 2 / 100)); before=$(lit);   # a smaller window has fewer lights to count
    "$input" key 0 down
    for _ in 1 2 3 4 5 6 7 8; do now=$(lit); (( now > before + need )) && { got=yes; break; }; sleep 0.2; done
    shot "$got"; "$input" key 0 up; local after
    for _ in 1 2 3 4 5 6 7 8 9 10; do sleep 0.5; after=$(lit); (( after <= before + 20 )) && break; done   # the last light of the meter falls slowly
    [[ $got == "$1" ]] && r=PASS || r=FAIL; (( after > before + 20 )) && r="FAIL (still sounding)"
    say "$r A plays: $got ($2; green $before, $now, $after); $("$input" devices | tr '\n' ';')"
}
hide() { sudo mkdir -p /tmp/hal; sudo mv /Library/Audio/Plug-Ins/HAL/BlackHole*.driver /tmp/hal/; sudo killall coreaudiod; sleep 8; }
back() { sudo mv /tmp/hal/*.driver /Library/Audio/Plug-Ins/HAL/; sudo killall coreaudiod; sleep 8; }

"$input" default "BlackHole 2ch"; sleep 1
open_app; shot open
[[ -n $W ]] && r=PASS || r=FAIL; say "$r opens without asking for the microphone"
plays yes "as soon as the app opens"
"$input" click $((X + W / 2)) $((Y + H - 8)); plays yes "after a click on the wood"
bar=$((Y + H - W * 679 / 1348 + 14)); "$input" click $((X + W * 966 / 1000)) $bar; sleep 2; shot settings; "$input" key 53 tap; sleep 1; plays yes "after the Settings"
w0=$W; "$input" key 27 tap cmd; sleep 2; place; w1=$W; "$input" key 24 tap cmd; sleep 2; place; (( w1 < w0 && W > w1 )) && r=PASS || r=FAIL; say "$r Cmd - and +: $w0, $w1, $W wide"
for _ in 1 2 3; do "$input" key 27 tap cmd; sleep 1; done; sizes=""; place; first="${W}x$H"   # below 100 %, where the window used to lose size
for i in 0 1 2 3 4 5 6; do place; sizes="$sizes ${W}x$H"; (( i < 6 )) && { "$input" click $((X + W - 145)) $((Y + 28 + 14)); sleep 2; }; done
[[ "${W}x$H" == "$first" && $(tr ' ' '\n' <<< "$sizes" | grep . | sort -u | wc -l) -eq 2 ]] && r=PASS || r=FAIL; say "$r keeps its size with the on-screen keyboard opened and closed:$sizes"
for _ in 1 2 3; do "$input" key 24 tap cmd; sleep 1; done; place
# the menu opens under the tab, as large in a small window as in a large one: how much of the picture there changes
under() { screencapture -x -R$((PX + PW * 81 / 1348 + 10)),$((Y + H - PW * 465 / 1348 + 2)),235,40 "$out/under-$1.png"; }
under before; "$input" click $((PX + PW * 103 / 1348)) $((Y + H - PW * 526 / 1348)) ctrl; sleep 2; under open; shot ctrl-click; "$input" click $((X + W / 2)) $((Y + 8)); sleep 1; under closed
o=$("$input" differ "$out/under-before.png" "$out/under-open.png"); c=$("$input" differ "$out/under-before.png" "$out/under-closed.png"); (( o >= 40 && c >= 0 && c < 10 )) && r=PASS || r=FAIL; say "$r Ctrl and click opens the menu, a click on the title closes it: $o, then $c of 1000 pixels under the tab changed"

# the system's output changes: the app follows it (nothing was chosen in Settings)
"$input" default "BlackHole 16ch"; sleep 4; d=$("$input" devices); grep -q "BlackHole 16ch \* running" <<< "$d" && r=PASS || r=FAIL; say "$r follows the system to another output: $(tr '\n' ';' <<< "$d")"
plays yes "on the other output"
sudo killall coreaudiod; sleep 8; plays yes "the sound service was restarted"
hide; plays "$( (( $("$input" devices | wc -l) > 0 )) && echo yes || echo no )" "both devices gone"
back; "$input" default "BlackHole 2ch"; sleep 4; plays yes "the devices came back"
quit_app
f=$(find ~/Library -name standalone.xml -path "*SSO-25*" 2>/dev/null | head -1); echo "$f"; grep -o '<DEVICESETUP[^>]*>' "$f" || echo "no device saved"

hide; "$input" devices; open_app; plays "$( (( $("$input" devices | wc -l) > 0 )) && echo yes || echo no )" "opened with the devices away"
back; "$input" default "BlackHole 2ch"; sleep 4; plays yes "plugged in after the app was opened"
quit_app
! grep -q FAIL "$out/results.txt"
