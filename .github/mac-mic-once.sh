#!/bin/bash
# When does the Mac ask for the microphone? Not kept in the repository.
sw_vers; uname -m; mkdir -p out
brew install --cask blackhole-2ch > /dev/null 2>&1; sudo killall coreaudiod; sleep 5
swiftc -O .github/mac-sound-once.swift -o tool || exit 1
./tool default "BlackHole 2ch"; sleep 1; ./tool devices
clang++ -std=c++17 -O1 -fobjc-arc .github/mac-mic-once.mm -framework Cocoa -framework CoreAudio -framework AudioUnit -framework AudioToolbox -o mic || exit 1
cat > dialogs.swift <<'S'
import CoreGraphics
let list = CGWindowListCopyWindowInfo([.optionOnScreenOnly, .excludeDesktopElements], kCGNullWindowID) as? [[String: Any]] ?? []
print(list.filter { ($0[kCGWindowOwnerName as String] as? String ?? "") == "UserNotificationCenter" }.count)
S
swiftc -O dialogs.swift -o dialogs || exit 1
for kind in plain usage auhal aggregate; do for sign in adhoc runtime notext; do
    id=org.example.mic.$kind.$sign; app=out/$kind-$sign.app; mkdir -p $app/Contents/MacOS; cp mic $app/Contents/MacOS/mic
    text="<key>NSMicrophoneUsageDescription</key><string>test</string>"; [[ $sign == notext ]] && text=""
    echo "<?xml version=\"1.0\"?><plist version=\"1.0\"><dict><key>CFBundleExecutable</key><string>mic</string><key>CFBundleIdentifier</key><string>$id</string><key>CFBundleName</key><string>$kind-$sign</string><key>CFBundlePackageType</key><string>APPL</string><key>Kind</key><string>$kind</string>$text</dict></plist>" > $app/Contents/Info.plist
    o=""; [[ $sign == runtime ]] && o="--options runtime"; codesign --force $o -s - $app 2>/dev/null
    open -n $app; sleep 5; d=$(./dialogs); screencapture -x out/$kind-$sign.png; sleep 6
    echo "RESULT $kind $sign: asks for the microphone: $d; $(cat /tmp/mic-$id.txt 2>/dev/null)" | tee -a out/results.txt
    pkill -x mic; pkill -x UserNotificationCenter; sleep 1
done; done
echo ====; cat out/results.txt; ls ~/Library/Logs/DiagnosticReports 2>/dev/null
