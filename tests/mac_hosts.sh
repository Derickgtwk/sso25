#!/bin/bash
# The plugin in the test hosts on the Mac, as windows-env.yml and build.yml do on the other systems:
#   tests/mac_hosts.sh <folder of the hosts> <folder with SSO-25.vst3, .clap and .component> <results folder> [seconds per generated DAW]
# The hosts: Vst3Host, ClapHost, Vst3Zoo, ClapZoo, AuZoo (CMake builds them). Prints "RESULT <what> PASS|FAIL"
# and, for a host that crashed, where. SSO25_ARCH=x86_64: the Intel half (Rosetta on Apple silicon).
# SSO25_HOSTS_ONLY="au zoo": only the results whose names have one of these words.
set -o pipefail
bin=$1; plug=$2; r=$3; secs=${4:-4}; mkdir -p "$r"
here=$(cd "$(dirname "$0")" && pwd); tag=${SSO25_ARCH:+-$SSO25_ARCH}; go=(); [[ -n "$SSO25_ARCH" ]] && go=(arch "-$SSO25_ARCH")
vst=$plug/SSO-25.vst3/Contents/MacOS/SSO-25; clap=$plug/SSO-25.clap; au=$plug/SSO-25.component
stamp=$(mktemp); bad=0
crashes() {   # what macOS wrote about the hosts that crashed since the last time
    sleep 3
    for f in $(find ~/Library/Logs/DiagnosticReports -name '*.ips' -newer "$stamp" 2>/dev/null | head -6); do python3 "$here/mac_crash.py" "$f"; done
    touch "$stamp"
}
run() {   # run <name> <lines of the log to show> <command...>
    local name=$1$tag show=$2 rc; shift 2
    if [[ -n "$SSO25_HOSTS_ONLY" ]]; then local w yes=; for w in $SSO25_HOSTS_ONLY; do [[ $name == *$w* ]] && yes=1; done; [[ -n $yes ]] || return; fi
    echo "== $name"
    perl -e 'alarm 1500; exec @ARGV' "${go[@]}" "$@" > "$r/$name.txt" 2>&1; rc=$?
    grep -v "^objc\[" "$r/$name.txt" | tail -n "$show" | cut -c1-260
    echo "RESULT $name $([[ $rc == 0 ]] && echo PASS || echo "FAIL exit $rc")" | tee -a "$r/results.txt"
    if [[ $rc != 0 ]]; then bad=$((bad + 1)); grep -a "FAIL" "$r/$name.txt" | head -20 | cut -c1-300; crashes; fi
}
for m in load play change state stress midi quiet hostbuses hostfuzz; do run vst3-$m 2 "$bin/Vst3Host" "$vst" $m; done
run vst3-stressall 1 "$bin/Vst3Host" "$vst" stressall $((secs * 15))
for st in "$here"/states/*.vst3state; do
    n=$(basename "$st" .vst3state); run "project-$n" 0 "$bin/Vst3Host" "$vst" loadstate "$st"
    [[ -f "$r/project-$n$tag.txt" ]] && { python3 "$here/states/compare.py" "$here/states/$n.expected" "$r/project-$n$tag.txt" | cut -c1-120 || { echo "RESULT project-$n-values$tag FAIL" | tee -a "$r/results.txt"; bad=$((bad + 1)); }; }
done
run clap-midi 2 "$bin/ClapHost" "$clap"; run clap-hostfuzz 1 "$bin/ClapHost" "$clap" hostfuzz; run clap-gui 2 "$bin/ClapHost" "$clap" gui
run vst3-zoo 400 "$bin/Vst3Zoo" "$vst" all "$secs"
run clap-zoo 400 "$bin/ClapZoo" "$clap" all "$secs"
run au-zoo 400 "$bin/AuZoo" "$au" all "$secs"
for st in "$here"/states/*.auproject; do
    [[ -f "$st" ]] || continue
    n=$(basename "$st" .auproject); run "au-project-$n" 0 "$bin/AuZoo" "$au" loadstate "$st"
    [[ -f "$r/au-project-$n$tag.txt" ]] && { python3 "$here/states/compare.py" "$here/states/$n.auexpected" "$r/au-project-$n$tag.txt" | cut -c1-120 || { echo "RESULT au-project-$n-values$tag FAIL" | tee -a "$r/results.txt"; bad=$((bad + 1)); }; }
done
echo "$bad failed"; [[ $bad == 0 ]]
