#!/bin/bash
# mac-deep-once.sh asan|tsan|long: what the ordinary Mac round does not do. Not kept in the repository.
kind=$1; out=$PWD/out; mkdir -p "$out"; : > "$out/results.txt"
say() { echo "$@" | tee -a "$out/results.txt"; }
sw_vers; uname -m; sysctl -n machdep.cpu.brand_string hw.ncpu
brew install ninja > /dev/null 2>&1

if [[ $kind != long ]]; then
    f="-fsanitize=address,undefined -fno-sanitize=vptr,function"; [[ $kind == tsan ]] && f="-fsanitize=thread"
    # the sanitizers make the comparisons of the balloon texts non-constant: only this copy goes without them
    python3 - <<'P'
import re
p='Source/HelpTexts.h'; s=open(p).read(); n=re.sub(r'static_assert\s*\((?:[^()"]|"(?:[^"\\]|\\.)*"|\((?:[^()]|\([^()]*\))*\))*\)\s*;','',s); open(p,'w').write(n); print('asserts left out:', s.count('static_assert')-n.count('static_assert'))
P
    cmake -B b -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_{C,CXX,OBJC,OBJCXX}_FLAGS="$f -fno-omit-frame-pointer -g1" > conf.txt 2>&1 || { tail -30 conf.txt; exit 1; }
    sed -i '' -E 's# -Wl,-s ##g; s#-Wl,-x ##g; s#&& [^ ]*/strip [^&]*#\&\& true #g' b/build.ninja
    cmake --build b --parallel --target sso25_vst3_plugin sso25_clap_plugin sso25_au_plugin sso25_standalone_plugin Vst3Host ClapHost Vst3Zoo ClapZoo AuZoo > build.txt 2>&1 || { grep -E "error|FAILED" build.txt | head -20; tail -20 build.txt; exit 1; }
    pick() { find b -path b/_deps -prune -o "$@" -print | grep -v -E '/_deps/|\.(vst3|clap|component|app)/' | head -1; }
    mkdir -p hosts plug; for h in Vst3Host ClapHost Vst3Zoo ClapZoo AuZoo; do cp "$(pick -name $h -type f)" hosts/; done
    for x in SSO-25.vst3 SSO-25.clap SSO-25.component SSO-25.app; do cp -R "$(pick -name $x -type d)" plug/; done
    export ASAN_OPTIONS=detect_leaks=0:halt_on_error=0:abort_on_error=0 UBSAN_OPTIONS=print_stacktrace=1 TSAN_OPTIONS=halt_on_error=0:second_deadlock_stack=1:exitcode=0
    bash tests/mac_hosts.sh hosts plug "$out/hosts" 3 > "$out/hosts.txt" 2>&1; grep -E "^RESULT|FAIL in" "$out/hosts.txt"
    plug/SSO-25.app/Contents/MacOS/SSO-25 > "$out/hosts/standalone.txt" 2>&1 & p=$!; sleep 60; kill -0 $p && say "RESULT $kind-standalone runs"; kill -TERM $p; wait $p
    say "== what the checker said, by place"
    cat "$out"/hosts/*.txt | grep -a -E "SUMMARY: |runtime error" | sed -E 's/0x[0-9a-f]+/N/g; s#/Users/runner/work/sso25/sso25/##g' | sort | uniq -c | sort -rn | head -60 | tee -a "$out/results.txt"
    for w in "ERROR: AddressSanitizer" "WARNING: ThreadSanitizer" "runtime error"; do
        for t in "$out"/hosts/*.txt; do grep -a -A34 "$w" "$t" | head -150 | sed "s#^#$(basename "$t"): #" | cut -c1-260; done | head -500
    done
    exit 0
fi

if [[ $kind == carla ]]; then   # a second real DAW-like host, whose VST3, CLAP and AU code is its own
    cmake -B b -G Ninja -DCMAKE_BUILD_TYPE=Release > conf.txt 2>&1 || { tail -30 conf.txt; exit 1; }
    cmake --build b --parallel --target sso25_vst3_plugin sso25_clap_plugin sso25_au_plugin > build.txt 2>&1 || { tail -30 build.txt; exit 1; }
    pick() { find b -path b/_deps -prune -o "$@" -print | grep -v -E '/_deps/|\.(vst3|clap|component|app)/' | head -1; }
    P=~/Library/Audio/Plug-Ins; mkdir -p $P/VST3 $P/CLAP $P/Components
    cp -R "$(pick -name SSO-25.vst3 -type d)" $P/VST3/; cp -R "$(pick -name SSO-25.clap -type d)" $P/CLAP/; cp -R "$(pick -name SSO-25.component -type d)" $P/Components/; killall -9 AudioComponentRegistrar 2>/dev/null; auval -a 2>/dev/null | grep -i lwry
    for v in 2.5.10 2.5.9 2.5.8 2.5.7; do for n in macOS-universal macos-universal macOS; do curl -sSLf -o c.dmg "https://github.com/falkTX/Carla/releases/download/v$v/Carla-$v-$n.dmg" 2>/dev/null && { echo "Carla $v $n"; break 2; }; done; done
    [[ -f c.dmg ]] || { echo "no Carla to download"; exit 1; }
    hdiutil attach c.dmg -nobrowse -mountpoint /tmp/cm > /dev/null; ls /tmp/cm; mkdir -p carla; cp -R /tmp/cm/*.app carla/; hdiutil detach /tmp/cm > /dev/null; xattr -dr com.apple.quarantine carla; find carla -name "libcarla_*" | head
    clang++ -O1 -std=c++17 -fobjc-arc -Itests .github/mac-deep-carla.mm tests/host_window_mac.mm -framework Cocoa -o carlatest || exit 1
    for k in vst3:$P/VST3/SSO-25.vst3 clap:$P/CLAP/SSO-25.clap au:$P/Components/SSO-25.component; do
        echo "== ${k%%:*}"; perl -e 'alarm 200; exec @ARGV' ./carlatest "$PWD/carla/Carla.app" ${k%%:*} "${k#*:}" "$out" 2>&1 | tail -40; say "RESULT carla-${k%%:*} exit ${PIPESTATUS[0]}"
        sleep 3; for f in $(find ~/Library/Logs/DiagnosticReports -name 'carlatest*.ips' 2>/dev/null); do python3 tests/mac_crash.py "$f"; rm -f "$f"; done
    done
    exit 0
fi

# ---- long: a normal build, used for a long time, with a real sound device, screens that change, and Apple's own leak finder
cmake -B b -G Ninja -DCMAKE_BUILD_TYPE=Release > conf.txt 2>&1 || { tail -30 conf.txt; exit 1; }
sed -i '' -E 's# -Wl,-s ##g; s#-Wl,-x ##g; s#&& [^ ]*/strip [^&]*#\&\& true #g' b/build.ninja
cmake --build b --parallel --target sso25_standalone_plugin sso25_au_plugin sso25_vst3_plugin AuZoo Vst3Zoo Vst3Host > build.txt 2>&1 || { tail -30 build.txt; exit 1; }
pick() { find b -path b/_deps -prune -o "$@" -print | grep -v -E '/_deps/|\.(vst3|clap|component|app)/' | head -1; }
app=$(pick -name SSO-25.app -type d); au=$(pick -name SSO-25.component -type d); vst=$(pick -name SSO-25.vst3 -type d)
swiftc -O tests/mac_windows.swift -o macwin; swiftc -O .github/mac-deep-midi.swift -o midi; swiftc -O .github/mac-deep-screen.swift -o screen
brew install --cask blackhole-2ch > /dev/null 2>&1; sudo killall coreaudiod; sleep 5; system_profiler SPAudioDataType | grep -E "^ {8}[A-Z]|Default|Rate" | head
cpu() { ps -o time= -p $1 | awk -F'[:.]' '{ n = NF; s = $n / 100 + $(n-1) + 60 * $(n-2) + (n > 3 ? 3600 * $(n-3) : 0); print s }'; }
mb() { footprint -p $1 2>/dev/null | awk '/phys_footprint:/ {print $2 $3; exit} /Footprint:/ {for (i = 1; i <= NF; ++i) if ($i == "Footprint:") {print $(i+1) $(i+2); exit}}'; }
spell() { local a b; a=$(cpu $1); sleep $2; b=$(cpu $1); echo "scale=1; ($b - $a) * 100 / $2" | bc; }   # percent of one core over so many seconds
seen() {   # is the panel drawn, and where
    local id x y w h; read -r id x y w h <<< "$(./macwin $1 | sort -k4 -n -r | head -1)"; [[ -n $id ]] || { echo "no window"; return; }
    screencapture -x -o -l $id "$out/$2.png"; sips -s format bmp "$out/$2.png" --out t.bmp > /dev/null 2>&1; echo "${w}x$h at $x,$y spread $(python3 tests/image_spread.py t.bmp)"
}
alive() { kill -0 $1 2>/dev/null && echo alive || echo "GONE"; }

./midi 1500 > "$out/midi.txt" 2>&1 & mp=$!; sleep 1   # its source is there when the app starts: silent for 100 s, plays for 900 s, then silent
MallocStackLogging=lite "$app/Contents/MacOS/SSO-25" > "$out/app.txt" 2>&1 & p=$!; sleep 25
say "window: $(seen $p start), memory $(mb $p)"
say "idle, window open: $(spell $p 50) % of a core"
sleep 60; say "playing: $(spell $p 60) % of a core, memory $(mb $p)"
for m in 4 8 12; do sleep 200; say "after $m min: $(alive $p), memory $(mb $p), $(spell $p 30) % of a core"; done
say "window: $(seen $p after-playing)"
sleep 60
say "silent again: $(spell $p 40) % of a core, memory $(mb $p)"
osascript -e 'tell application "System Events" to set visible of (first process whose name is "SSO-25") to false' 2>&1 | head -1
sleep 5; say "hidden (Cmd-H): $(spell $p 40) % of a core"
osascript -e 'tell application "System Events" to set visible of (first process whose name is "SSO-25") to true' 2>&1 | head -1; sleep 4
say "shown again: $(seen $p shown-again)"
for i in 1 2 3 4 5 6; do m=$(./screen $i); sleep 6; say "screen changed to $m: $(alive $p), $(seen $p screen-$i)"; done
./screen 0 > /dev/null; sleep 4
leaks $p > "$out/leaks-app.txt" 2>&1; say "leaks, Standalone: $(grep -E "leaks for" "$out/leaks-app.txt" | head -1)"
grep -E "ROOT LEAK|STACK OF" "$out/leaks-app.txt" | sed -E 's/0x[0-9a-f]+/N/g' | sort | uniq -c | sort -rn | head -20
osascript -e 'tell application "SSO-25" to quit' 2>&1 | head -1; sleep 5; say "after quit: $(alive $p)"; kill -9 $p $mp 2>/dev/null
grep -v "^$" "$out/app.txt" | tail -5

mkdir -p ~/Library/Audio/Plug-Ins/Components; cp -R "$au" ~/Library/Audio/Plug-Ins/Components/; killall -9 AudioComponentRegistrar 2>/dev/null; auval -a 2>/dev/null | grep -i lwry
A=$(pick -name AuZoo -type f); V=$(pick -name Vst3Zoo -type f); vb=$vst/Contents/MacOS/SSO-25
for h in au-instance-churn au-editor au-project au-two-windows au-factory-presets; do
    MallocStackLogging=lite leaks --atExit -- "$A" "$au" $h 6 > "$out/leaks-$h.txt" 2>&1; say "leaks, $h: $(grep -E "leaks for" "$out/leaks-$h.txt" | tail -1)"
    grep -E "ROOT LEAK" "$out/leaks-$h.txt" | sed -E 's/0x[0-9a-f]+/N/g' | sort | uniq -c | sort -rn | head -8
done
for h in instance-churn editor teardown-orders; do
    MallocStackLogging=lite leaks --atExit -- "$V" "$vb" $h 6 > "$out/leaks-$h.txt" 2>&1; say "leaks, vst3 $h: $(grep -E "leaks for" "$out/leaks-$h.txt" | tail -1)"
    grep -E "ROOT LEAK" "$out/leaks-$h.txt" | sed -E 's/0x[0-9a-f]+/N/g' | sort | uniq -c | sort -rn | head -8
done
# Guard Malloc puts every block next to a page that cannot be touched
for h in au-project au-midi-flood au-parameters au-broken-project; do DYLD_INSERT_LIBRARIES=/usr/lib/libgmalloc.dylib "$A" "$au" $h 5 > "$out/guard-$h.txt" 2>&1; say "Guard Malloc, $h: exit $? $(grep -E '^(PASS|FAIL)' "$out/guard-$h.txt" | tail -1)"; done
# ten minutes of a DAW with the window open, and of a DAW that keeps changing every control
"$A" "$au" au-editor-playing 200 2>&1 | tail -4 | tee -a "$out/results.txt"
"$(pick -name Vst3Host -type f)" "$vb" stressall 600 2>&1 | tail -2 | tee -a "$out/results.txt"
echo ================; cat "$out/results.txt"
