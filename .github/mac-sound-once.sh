#!/bin/bash
# The Mac app on the computer keyboard, and sound devices that come and go. Not kept in the repository.
out=$PWD/out; mkdir -p "$out"; : > "$out/results.txt"
say() { echo "$@" | tee -a "$out/results.txt"; }
sw_vers; uname -m
brew install ninja > /dev/null 2>&1
brew install --cask blackhole-2ch > /dev/null 2>&1; brew install --cask blackhole-16ch > /dev/null 2>&1; sudo killall coreaudiod; sleep 5
swiftc -O tests/mac_windows.swift -o macwin && swiftc -O .github/mac-sound-once.swift -o tool || exit 1
./tool devices
cmake -B b -G Ninja -DCMAKE_BUILD_TYPE=Release > conf.txt 2>&1 || { tail -30 conf.txt; exit 1; }
cmake --build b --parallel --target sso25_standalone_plugin > build.txt 2>&1 || { grep -E "error|FAILED" build.txt | head; tail -30 build.txt; exit 1; }
app=$(find b -name SSO-25.app -type d | grep -v _deps | head -1); xattr -dr com.apple.quarantine "$app"; codesign --force --deep -s - "$app"
conf=$(find ~/Library -maxdepth 4 -type d -name "SSO-25" 2>/dev/null); echo "settings before: $conf"
n=0
shot() { n=$((n + 1)); screencapture -x "$out/$(printf %02d $n)-$1.png"; }
place() { read -r id X Y W H <<< "$(./macwin $p | sort -k4 -n -r | head -1)"; }
open_app() { open -n "$app"; sleep 9; p=$(pgrep -n -x SSO-25); place; echo "app $p window $W x $H at $X,$Y"; }
quit_app() { osascript -e 'tell application "SSO-25" to quit' > /dev/null 2>&1; for _ in 1 2 3 4 5 6 7 8 9 10; do kill -0 $p 2>/dev/null || return; sleep 1; done; say "FAIL did not quit"; kill -9 $p; }
lit() { ./tool green $((X + W * 54 / 100)) $((Y + H * 35 / 100)) $((W * 12 / 100)) $((H * 11 / 100)) m.png; }
plays() {   # plays <yes|no> <when>
    local before now got=no; before=$(lit); ./tool key 0 down
    for _ in 1 2 3 4 5 6 7 8; do now=$(lit); (( now > before + 60 )) && { got=yes; break; }; sleep 0.2; done
    shot "$got"; ./tool key 0 up; sleep 2; local after; after=$(lit)
    [[ $got == "$1" ]] && r=PASS || r=FAIL; (( after > before + 60 )) && r="FAIL (still sounding)"
    say "$r A plays: $got ($2; green $before, $now, $after); $(./tool devices | tr '\n' ';')"
}
hide() { sudo mkdir -p /tmp/hal; sudo mv /Library/Audio/Plug-Ins/HAL/BlackHole*.driver /tmp/hal/; sudo killall coreaudiod; sleep 8; }
back() { sudo mv /tmp/hal/*.driver /Library/Audio/Plug-Ins/HAL/; sudo killall coreaudiod; sleep 8; }

./tool default "BlackHole 2ch"; sleep 1
open_app; shot open
[[ -n $W ]] && r=PASS || r=FAIL; say "$r opens without asking for the microphone"
plays yes "as soon as the app opens"
./tool click $((X + W / 2)) $((Y + H - 8)); plays yes "after a click on the wood"
bar=$((Y + H - W * 739 / 1280 + 14)); ./tool click $((X + W * 965 / 1000)) $bar; sleep 2; shot settings; ./tool key 53 tap; sleep 1; plays yes "after the Settings"
w0=$W; ./tool key 27 tap cmd; sleep 2; place; w1=$W; ./tool key 24 tap cmd; sleep 2; place; (( w1 < w0 && W > w1 )) && r=PASS || r=FAIL; say "$r Cmd - and +: $w0, $w1, $W wide"
for _ in 1 2 3; do ./tool key 27 tap cmd; sleep 1; done; sizes=""; place; first="${W}x$H"   # below 100 %, where the window used to lose size
for i in 0 1 2 3 4 5 6; do place; sizes="$sizes ${W}x$H"; (( i < 6 )) && { ./tool click $((X + W - 145)) $((Y + 28 + 14)); sleep 2; }; done
[[ "${W}x$H" == "$first" && $(tr ' ' '\n' <<< "$sizes" | grep . | sort -u | wc -l) == 2 ]] && r=PASS || r=FAIL; say "$r keeps its size with the on-screen keyboard opened and closed:$sizes"
for _ in 1 2 3; do ./tool key 24 tap cmd; sleep 1; done; place
under() { ./tool bright $((X + W * 199 / 1280)) $((Y + H - W * 432 / 1280)) $((W * 255 / 1280)) $((W * 32 / 1280)) m2.png; }   # white tabs that the dark menu covers
k0=$(under); ./tool click $((X + W * 104 / 1280)) $((Y + H - W * 540 / 1280)) ctrl; sleep 2; k1=$(under); shot ctrl-click; ./tool click $((X + W / 2)) $((Y + 8)); sleep 1; k2=$(under)
(( k0 > 500 && k1 < k0 / 2 && k2 > k0 * 9 / 10 )) && r=PASS || r=FAIL; say "$r Ctrl and click opens the menu, a click on the title closes it: bright pixels $k0, $k1, then $k2"

# the system's output changes: the app follows it (nothing was chosen in Settings)
./tool default "BlackHole 16ch"; sleep 4; d=$(./tool devices); grep -q "BlackHole 16ch \* running" <<< "$d" && r=PASS || r=FAIL; say "$r follows the system to another output: $(tr '\n' ';' <<< "$d")"
plays yes "on the other output"
sudo killall coreaudiod; sleep 8; plays yes "the sound service was restarted"
hide; plays "$( (( $(./tool devices | wc -l) > 0 )) && echo yes || echo no )" "both devices gone"
back; ./tool default "BlackHole 2ch"; sleep 4; plays yes "the devices came back"
quit_app
f=$(find ~/Library -name standalone.xml -path "*SSO-25*" 2>/dev/null | head -1); echo "$f"; grep -o '<DEVICESETUP[^>]*>' "$f" || echo "no device saved"

hide; ./tool devices; open_app; plays "$( (( $(./tool devices | wc -l) > 0 )) && echo yes || echo no )" "opened with the devices away"
back; ./tool default "BlackHole 2ch"; sleep 4; plays yes "plugged in after the app was opened"
quit_app
echo =======; cat "$out/results.txt"; ls ~/Library/Logs/DiagnosticReports 2>/dev/null | grep -i sso
! grep -q FAIL "$out/results.txt"
# microphone text removed, 2026-12-24
