#!/bin/bash
# Does the memory keep growing when the AU's window is opened again and again, and what grows? Not kept in the repository.
sw_vers; uname -m; brew install ninja > /dev/null 2>&1
cmake -B b -G Ninja -DCMAKE_BUILD_TYPE=Release > conf.txt 2>&1 || { tail -30 conf.txt; exit 1; }
sed -i '' -E 's# -Wl,-s ##g; s#-Wl,-x ##g; s#&& [^ ]*/strip [^&]*#\&\& true #g' b/build.ninja
cmake --build b --parallel --target sso25_au_plugin sso25_clap_plugin AuZoo ClapZoo > build.txt 2>&1 || { grep -E "error|FAILED" build.txt | head; tail -30 build.txt; exit 1; }
pick() { find b -path b/_deps -prune -o "$@" -print | grep -v -E '/_deps/|\.(vst3|clap|component|app)/' | head -1; }
au=$(pick -name SSO-25.component -type d); A=$(pick -name AuZoo -type f)
look() { footprint "$1" 2>/dev/null | sed -n '/Dirty/,/TOTAL/p' | awk 'NF > 5' | head -14; }
once() {   # once <label> <env...>
    label=$1; shift; echo "== $label"
    env "$@" "$A" "$au" au-editor 60 > "$label.txt" 2>&1 & p=$!
    sleep 25; echo "-- after 25 s"; look $p; sleep 130; echo "-- after 155 s"; look $p
    wait $p; echo "exit $?"; grep -E "openings|opened|PASS|FAIL" "$label.txt" | awk 'NR % 3 == 1 || !/openings/'
}
once plain A=1
once logged MallocStackLogging=lite
MallocStackLogging=lite "$A" "$au" au-editor 40 > heap.txt 2>&1 & p=$!; sleep 90
heap -s "$p" 2>/dev/null | sed -n '1,45p' | cut -c1-150; leaks $p 2>/dev/null | grep -E "leaks for|ROOT" | head
malloc_history $p -callTree -consolidateAllBySymbol 2>/dev/null | head -5 | cut -c1-200; vmmap -summary $p 2>/dev/null | sed -n '/REGION TYPE/,$p' | head -60
kill $p
