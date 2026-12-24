#!/bin/bash
# What grows each time the AU's window is opened? Not kept in the repository.
sw_vers; uname -m; mkdir -p app && (cd app && unzip -q ../dl/mac-build.zip); mkdir -p g
clang++ -std=c++17 -O1 -fobjc-arc .github/mem-once/metal.mm -framework AppKit -framework Metal -framework QuartzCore -o metal && { ./metal; ./metal one; }
python3 - <<'P'
s = open('tests/AuZoo.mm').read()
a = '        if (n % 6 == 0) printf ("  %d openings: %.1f MB\\n", n, memoryMB());\n'
assert s.count(a) == 1
s = s.replace(a, r'''        static id<MTLDevice> gpu = MTLCreateSystemDefaultDevice();
        if (n % 6 == 0) { printf ("  %d openings: %.1f MB, GPU objects %.1f MB, %d windows\n", n, memoryMB(), gpu.currentAllocatedSize / 1048576.0, (int) [[NSApp windows] count]); fflush (stdout); }
        if ((n == 18 || n == 42) && getenv ("GRAPHS")) (void) system (("d=" + std::string (getenv ("GRAPHS")) + "; p=" + std::to_string (getpid()) + "; n=" + std::to_string (n)
            + "; footprint $p > $d/$n.fp 2>&1; vmmap -summary $p > $d/$n.vm 2>&1; leaks --outputGraph=$d/$n.memgraph $p > $d/$n.leaks 2>&1").c_str());
''')
b = 'while (ms (t0, Clock::now()) < gSecs * 3000 || n < 12)'
assert s.count(b) == 1
s = s.replace(b, 'while (n < 43)').replace('if (grew >= 60)', 'if (false)').replace('#import <', '#import <Metal/Metal.h>\n#import <', 1)
open('tests/AuZooMem.mm', 'w').write(s)
P
clang++ -std=c++17 -O1 -fobjc-arc -Itests -c tests/host_window_mac.mm -o hw.o || exit 1
clang++ -std=c++17 -O1 -g -fobjc-arc -Itests tests/AuZooMem.mm hw.o -framework Cocoa -framework Metal -framework QuartzCore -framework AudioToolbox -framework CoreAudio -framework Carbon -o zoo || exit 1
au=app/SSO-25.component
echo "=== plain"; ./zoo $au au-editor 20 | grep -v "^objc"
echo "=== with graphs"; mkdir -p g/a; GRAPHS=g/a MallocStackLogging=lite ./zoo $au au-editor 20 2>&1 | grep -v "^objc"
echo "=== footprint, 18 then 42 openings"
for n in 18 42; do sed -n '/Dirty/,/TOTAL/p' g/a/$n.fp | head -40; done
echo "=== vmmap, the regions that changed"
for n in 18 42; do sed -n '/REGION TYPE/,$p' g/a/$n.vm > g/$n.v; done; diff g/18.v g/42.v | cut -c1-150 | head -90
echo "=== heap, objects that grew"
heap g/a/42.memgraph -s -diffFrom=g/a/18.memgraph 2>&1 | head -70 | cut -c1-170
for n in 18 42; do heap g/a/$n.memgraph 2>/dev/null | awk '$1 ~ /^[0-9]+$/ && NF >= 4 { c = $1; b = $2; $1 = $2 = $3 = ""; print c "\t" b "\t" $0 }' | sort -t$'\t' -k3 > g/$n.h; done
join -t $'\t' -1 3 -2 3 g/18.h g/42.h | awk -F'\t' '$4 - $2 >= 12 { print $4 - $2 "\t" $5 - $3 "\t" $1 }' | sort -t$'\t' -k1,1nr > g/grew.txt; head -80 g/grew.txt | cut -c1-140
echo "=== who holds them"
grep -E "Window|Layer|Texture|Queue|Device|Drawable|Surface|View|Buffer|Heap|Pipeline|Library" g/grew.txt | cut -f3 | sed 's/^ *//; s/ .*//' | sort -u | head -14 | while read -r c; do
    a=$(heap g/a/42.memgraph -addresses="$c" 2>/dev/null | grep -oE "0x[0-9a-f]+" | sed -n '4p'); [[ -n $a ]] || continue
    echo "--- $c $a"; leaks g/a/42.memgraph -traceTree=$a 2>/dev/null | grep -v "^$" | sed -n '4,22p' | cut -c1-170; malloc_history g/a/42.memgraph $a 2>/dev/null | tail -n +3 | tr '|' '\n' | tail -22 | cut -c1-140
done
