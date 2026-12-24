#!/bin/bash
# run.sh <linux|windows|macos>: SSO-25 (unpacked in ./plug) in the real REAPER, evaluated for this test only
os=$1; here=$(cd "$(dirname "$0")" && pwd); out=$PWD/out; mkdir -p "$out" reaper; V=786
find plug -maxdepth 4 | head -20
case $os in
  linux)
    curl -sSLo r.tar.xz https://www.reaper.fm/files/7.x/reaper${V}_linux_x86_64.tar.xz && tar xf r.tar.xz
    R=$PWD/reaper_linux_x86_64/REAPER; ini=$R/reaper.ini; bin=$R/reaper; formats=VST3,CLAP
    mkdir -p ~/.vst3 ~/.clap; cp -r "$(find plug -name SSO-25.vst3 -type d | head -1)" ~/.vst3/; cp "$(find plug -name SSO-25.clap | head -1)" ~/.clap/
    shot() { import -window root "$1"; } ;;
  windows)
    curl -sSLo r.exe https://www.reaper.fm/files/7.x/reaper${V}_x64-install.exe
    cmd //c "r.exe /S /PORTABLE /D=C:\\reaper"; for i in $(seq 30); do [[ -f /c/reaper/reaper.exe ]] && break; sleep 1; done
    R=/c/reaper; ini=$R/reaper.ini; bin=$R/reaper.exe; formats=VST3,CLAP; ls $R | head -5
    mkdir -p "/c/Program Files/Common Files/VST3" "/c/Program Files/Common Files/CLAP"
    cp -r "$(find plug -name SSO-25.vst3 | head -1)" "/c/Program Files/Common Files/VST3/"; cp "$(find plug -name SSO-25.clap | head -1)" "/c/Program Files/Common Files/CLAP/"
    shot() { powershell -NoProfile -Command "Add-Type -AssemblyName System.Windows.Forms,System.Drawing; \$b=[Windows.Forms.SystemInformation]::VirtualScreen; \$m=New-Object Drawing.Bitmap \$b.Width,\$b.Height; \$g=[Drawing.Graphics]::FromImage(\$m); \$g.CopyFromScreen(\$b.Location,[Drawing.Point]::Empty,\$b.Size); \$m.Save('$(cygpath -w "$1")')"; }
    ;;
  macos)
    curl -sSLo r.dmg https://www.reaper.fm/files/7.x/reaper${V}_universal.dmg; yes | hdiutil attach r.dmg -nobrowse -mountpoint /tmp/rm > /dev/null; cp -R /tmp/rm/REAPER.app reaper/; hdiutil detach /tmp/rm > /dev/null
    ini=$PWD/reaper/reaper.ini; bin=$PWD/reaper/REAPER.app/Contents/MacOS/REAPER; formats=VST3,CLAP,AU
    P=~/Library/Audio/Plug-Ins; mkdir -p $P/VST3 $P/CLAP $P/Components
    cp -R "$(find plug -name SSO-25.vst3 -type d | head -1)" $P/VST3/; cp -R "$(find plug -name SSO-25.clap | head -1)" $P/CLAP/; cp -R "$(find plug -name SSO-25.component | head -1)" $P/Components/
    xattr -dr com.apple.quarantine $P reaper 2>/dev/null; killall -9 AudioComponentRegistrar 2>/dev/null; auval -v aumu "$(plutil -extract AudioComponents.0.subtype raw $P/Components/SSO-25.component/Contents/Info.plist)" "$(plutil -extract AudioComponents.0.manufacturer raw $P/Components/SSO-25.component/Contents/Info.plist)" 2>&1 | tail -3
    shot() { screencapture -x "$1"; } ;;
esac
[[ -f $bin ]] || { echo "REAPER did not install"; exit 1; }
# no questions at the first start: dummy audio, no version check, no warning about a missing device
printf '[audioconfig]\nmode=4\ndummy_blocksize=512\ndummy_srate=48000\n[REAPER]\nlinux_audio_mode=2\naudiocloseinactive=0\nerrnowarn=2047\nnewprojdo=0\nautosaveonrender=0\nrenderclosewhendone=1\nsplash=0\nwarnmaxram64=0\n[verchk]\nverchk=0\nautoupdate=0\n' > "$ini"
export SSO_FORMATS=$formats SSO_OUT="$out"; lua=$here/run.lua
[[ $os == windows ]] && { export SSO_OUT="$(cygpath -m "$out")"; lua=$(cygpath -w "$lua"); }
if [[ $os == windows ]]; then   # which number is REAPER's dummy sound device here
  cat > probe.lua <<'L'
local _, m = reaper.GetAudioDeviceInfo ("MODE", ""); local f = io.open (os.getenv ("SSO_OUT") .. "/probe.txt", "a")
f:write (os.getenv ("PM") .. " " .. tostring (m) .. " running " .. reaper.Audio_IsRunning() .. "\n"); f:close(); reaper.Main_OnCommand (40004, 0)
L
  for m in 0 1 2 3 5 6 7; do
    sed -i "s/^mode=.*/mode=$m/" "$ini"; PM=$m "$bin" -new -nosplash "$(cygpath -w "$PWD/probe.lua")" > /dev/null 2>&1 & p=$!
    for i in $(seq 14); do sleep 1; grep -q "^$m " "$out/probe.txt" 2>/dev/null && break   # "select a sound device now?" holds the script: no
      (( i % 3 == 0 )) && powershell -NoProfile -Command "\$s=New-Object -ComObject WScript.Shell; [void]\$s.AppActivate('REAPER'); \$s.SendKeys('{ESC}')"; done; sleep 1; taskkill //F //IM reaper.exe > /dev/null 2>&1; sleep 1
    grep -qi "^$m .*running 1" "$out/probe.txt" 2>/dev/null && break
  done; cat "$out/probe.txt" 2>/dev/null || echo "no sound device was found"; grep -n "mode" "$ini"
fi
"$bin" -new -nosplash "$lua" > "$out/stdout.txt" 2>&1 & pid=$!
start=$SECONDS; limit=${LIMIT:-720}; first=0
while (( SECONDS - start < limit )); do
  sleep 1; t=$((SECONDS - start))
  if (( t >= 12 && first == 0 )); then first=1; shot "$out/start.png"; fi
  # a question at the first start holds the script: answer it as Enter does, a few times
  if [[ ! -f $out/result.txt ]] && (( t > 12 && t % 6 == 0 && t < 60 )); then
    case $os in
      linux) xdotool key Return ;;
      windows) powershell -NoProfile -Command "\$s=New-Object -ComObject WScript.Shell; [void]\$s.AppActivate('REAPER'); \$s.SendKeys('{ENTER}')" ;;
      macos) # REAPER asks for an administrator's password at its first start: that is declined; Enter for the rest
        osascript -e 'tell application "System Events" to if exists process "SecurityAgent" then click button "Cancel" of window 1 of process "SecurityAgent"' 2>&1 | head -1
        if (( t < 24 )); then pgrep -x SecurityAgent > /dev/null && osascript -e 'tell application "System Events" to key code 53' 2>&1 | head -1
        else  # its own questions (scan the system's plug-in folders? yes) wait behind the Finder: bring REAPER to the front, press Yes, then Enter
          osascript -e 'tell application "System Events" to set frontmost of process "REAPER" to true' 2>&1 | head -1; sleep 0.5
          osascript -e 'tell application "System Events" to tell process "REAPER" to click button "Yes" of window 1' 2>&1 | head -1
          osascript -e 'tell application "System Events" to key code 36' 2>&1 | head -1
        fi
        osascript -e 'tell application "System Events" to get name of every window of (every process whose visible is true)' 2>&1 | head -1 ;;
    esac; shot "$out/asked_$t.png"
  fi
  for f in "$out"/shot_*.ready; do [[ -f $f ]] || continue; n=${f%.ready}; [[ -f $n.done ]] && continue; shot "$n.png"; touch "$n.done"; done
  [[ -f $out/finished ]] && break
  kill -0 $pid 2>/dev/null || { echo "REAPER ended by itself (crash?)" | tee -a "$out/result.txt"; break; }
done
[[ -f $out/finished ]] || { echo "FAIL not finished after $((SECONDS - start)) s" | tee -a "$out/result.txt"; shot "$out/stuck.png"; }
sleep 5; kill -0 $pid 2>/dev/null && echo "still open 5 s after quitting" && shot "$out/quit.png"; kill -9 $pid 2>/dev/null
[[ $os == windows ]] && { taskkill //F //IM reaper.exe 2>/dev/null; cp "$LOCALAPPDATA/SSO-25/SSO-25-log.txt" "$out/" 2>/dev/null; }
[[ $os == macos ]] && cp ~/Library/Logs/DiagnosticReports/REAPER* "$out/" 2>/dev/null
echo "================ $os"; cat "$out/result.txt"; echo "---- output"; tail -20 "$out/stdout.txt"
python3 - "$out" <<'P' || true
import sys,glob,os,struct
for f in sorted(glob.glob(sys.argv[1]+'/render_*.wav')):
    d=open(f,'rb').read(); i=d.find(b'fmt '); ch,sr=struct.unpack('<HI',d[i+10:i+16]); bits=struct.unpack('<H',d[i+22:i+24])[0]; j=d.find(b'data'); n=struct.unpack('<I',d[j+4:j+8])[0]; b=d[j+8:j+8+n]
    k=bits//8; m=max((abs(int.from_bytes(b[p:p+k],'little',signed=True)) for p in range(0,len(b)-k,k*7)),default=0)/2**(bits-1)
    print(os.path.basename(f),ch,'ch',sr,'Hz',bits,'bit %.2f s peak %.4f'%(n/(k*ch*sr),m),'PASS' if m>.001 else 'FAIL silent')
P
# where each keyboard came out (Swell at 0 s, Great at 3 s, pedal at 6 s): the level of the six channels while it holds its notes
python3 - "$out" <<'P' | tee -a "$out/result.txt" || true
import sys,glob,os,struct,math
want={'line':((1,1,0,0,0,0),(0,0,1,1,0,0),(0,0,0,0,1,1)),'external':((1,0,0,0,0,0),(0,1,0,0,0,0),(1,1,0,0,0,0)),'internal':((1,1,0,0,0,0),)*3}
files=sorted(glob.glob(sys.argv[1]+'/places_*.wav'))
if not files: print('FAIL no renders of the three places')
for f in files:
    d=open(f,'rb').read(); i=d.find(b'fmt '); ch,sr=struct.unpack('<HI',d[i+10:i+16]); bits=struct.unpack('<H',d[i+22:i+24])[0]; j=d.find(b'data'); b=d[j+8:]; k=bits//8; w=k*ch
    for part,name in enumerate(('Swell','Great','Pedal')):
        lv=[]
        for c in range(ch):
            x=[int.from_bytes(b[p:p+k],'little',signed=True)/2**(bits-1) for p in range(int((3*part+1.0)*sr)*w+c*k,int((3*part+1.8)*sr)*w,w*5)]
            lv.append(10*math.log10(sum(v*v for v in x)/max(1,len(x))+1e-12))
        top=max(lv); on=tuple(int(v>top-40) for v in lv); exp=want[f.rsplit('_',1)[1][:-4]][part][:ch]
        print('PASS' if top>-60 and on==exp else 'FAIL',os.path.basename(f)[7:-4],name,' '.join('%.0f'%v for v in lv),'dB')
P
rm -f "$out"/*.ready "$out"/*.done
