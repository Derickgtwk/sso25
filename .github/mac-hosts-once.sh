#!/bin/bash
sw_vers; uname -m; mkdir -p bin plug sdk out
gh run download $RUN -n SSO-25-macos -D dl && (cd plug && for z in ../dl/*.zip; do unzip -qo "$z"; done)
(cd sdk && git clone -q --depth 1 -b v3.7.9_build_61 https://github.com/steinbergmedia/vst3_pluginterfaces.git pluginterfaces; git clone -q --depth 1 https://github.com/free-audio/clap.git)
vst=$(find plug -name SSO-25.vst3 -type d | head -1)/Contents/MacOS/SSO-25; clap=$(find plug -name SSO-25.clap -type d | head -1); echo "$vst | $clap"
xattr -dr com.apple.quarantine plug; codesign -v "$clap" && echo signed
clang++ -c -O1 -std=c++17 -fobjc-arc -Itests tests/host_window_mac.mm -o bin/hw.o || exit 1
cc() { clang++ -O1 -std=c++17 -Isdk -Isdk/clap/include -Itests "$@" bin/hw.o -framework Cocoa || touch bin/failed; }
cc tests/Vst3Host.cpp sdk/pluginterfaces/base/funknown.cpp -o bin/Vst3Host & cc tests/Vst3Zoo.cpp sdk/pluginterfaces/base/funknown.cpp -o bin/Vst3Zoo &
cc tests/ClapHost.cpp -o bin/ClapHost & cc tests/ClapZoo.cpp -o bin/ClapZoo & wait
cc -fobjc-arc tests/AuZoo.mm -framework AudioToolbox -framework CoreAudio -o bin/AuZoo
[[ -f bin/failed ]] && exit 1
au=$(find plug -name SSO-25.component -type d | head -1); mkdir -p ~/Library/Audio/Plug-Ins/Components; cp -R "$au" ~/Library/Audio/Plug-Ins/Components/; killall -9 AudioComponentRegistrar 2>/dev/null; auval -a 2>/dev/null | grep -i lwry
touch stamp; bad=0
run() { label=$1; shift; echo "== $label"; perl -e 'alarm 600; exec @ARGV' "$@" > out/$label.txt 2>&1; rc=$?; tail -n ${TAIL:-3} out/$label.txt | cut -c1-300; echo "RESULT $label $([[ $rc == 0 ]] && echo PASS || echo "FAIL exit $rc")"; [[ $rc == 0 ]] || { bad=$((bad+1)); grep -a "FAIL" out/$label.txt | head -20; }; }
for m in buses load play change state stress midi quiet hostbuses hostfuzz; do run vst3-$m bin/Vst3Host "$vst" $m; done
run vst3-stressall bin/Vst3Host "$vst" stressall 30
for st in tests/states/*.vst3state; do n=$(basename "$st" .vst3state); run project-$n bin/Vst3Host "$vst" loadstate "$st"; python3 tests/states/compare.py tests/states/$n.expected out/project-$n.txt || { echo "RESULT values-$n FAIL"; bad=$((bad+1)); }; done
run clap-midi bin/ClapHost "$clap"; run clap-hostfuzz bin/ClapHost "$clap" hostfuzz; run clap-gui bin/ClapHost "$clap" gui
TAIL=400 run vst3-zoo bin/Vst3Zoo "$vst" all 2
TAIL=400 run clap-zoo bin/ClapZoo "$clap" all 2
TAIL=400 run au-zoo bin/AuZoo "$au" all 2
# AU projects of the released versions
for v in v0.8.2 v0.8.4 v0.8.4.9; do
    mkdir -p old/$v; gh release download $v -D old/$v > /dev/null 2>&1; (cd old/$v; for z in *.zip; do unzip -qo "$z"; done; for z in $(find . -name '*mac*.zip'); do unzip -qo "$z"; done)
    c=$(find old/$v -name SSO-25.component -type d | head -1); [[ -n "$c" ]] || { echo "INFO $v: no component"; continue; }
    xattr -dr com.apple.quarantine "$c"
    bin/AuZoo "$c" savestate $PWD/out/au-$v.plist > out/au-$v.saved 2>&1; echo "saved $v rc $?"; run au-open-$v bin/AuZoo "$au" loadstate $PWD/out/au-$v.plist
    python3 tests/states/compare.py out/au-$v.saved out/au-open-$v.txt | tail -25
done
for f in $(find ~/Library/Logs/DiagnosticReports -name '*.ips' -newer stamp 2>/dev/null | head -8); do echo "== crash $f"; python3 - "$f" <<'P'
import json,sys
t=open(sys.argv[1]).read().split('\n',1); d=json.loads(t[1]); print(d.get('procName'),d.get('exception'),d.get('termination',{}).get('indicator'),d.get('asi'))
im=d['usedImages']; th=d['threads'][d.get('faultingThread',0)]; print('thread',th.get('name'),th.get('queue'))
for fr in th['frames'][:28]: print('  ',im[fr['imageIndex']].get('name'),fr.get('symbol',hex(fr['imageOffset'])),fr.get('symbolLocation',''))
P
done
echo "bad $bad"; [[ $bad == 0 ]]
