#!/usr/bin/env python3
"""Checks that SSO-25 runs on any x86-64 CPU (SSE2 is the only extension every x86-64 CPU has).

An instruction from a later extension (SSE3 ... SSE4.2, AVX, AVX2, FMA, BMI, F16C, AVX-512) is
allowed only in a function that the code calls after asking the CPU whether it has it (runtime
dispatch): SDL's blitters and converters, Luau's SSE4.1 math, and in the Windows binary the Visual
C++ runtime's own AVX/FMA3 paths. Those functions carry the extension in their name; anything else
fails the check, because on a CPU without that extension the host would close at once ("illegal
instruction"), which is what users with pre-2013 CPUs (no AVX2) reported.

    cpu_baseline_check.py [-v] [--baseline sse2|sse4.2] [--passed list] [--map file.map] <binary, object file or static library>...

Object files and static libraries carry their function names (static ones too); a stripped plugin
binary does not, so CI checks what it was linked from. --map (MSVC /MAP) names only public symbols,
so in a binary a static function is reported under the public one before it.
--passed keeps the checksums of the files that passed: the same file, checked by this same script, is
not read again.
Needs llvm-objdump (or GNU objdump for ELF). Exit code 1 lists the offending functions.
"""
import bisect, collections, hashlib, os, re, shutil, subprocess, sys

# Functions that may use extensions beyond SSE2 because their callers check the CPU first.
DISPATCHED = re.compile(
    r"(?i)(sse3|ssse3|sse4|sse41|sse42|sse4_1|sse4_2|avx|fma3?|f16c|bmi|lzcnt|popcnt|neon)"  # ISA in the name
    r"|^_?_?(memcpy|memmove|memset|memcmp|strlen|wcslen|strchr|strrchr|wcschr|memchr)\b"        # VC++ runtime string ops (check __isa_available)
    r"|__vcrt_|__acrt_|__isa_available|__favor|_?__libm_sse2|__libm_"                         # VC++ runtime internals
)

# A function that reads one of these checks the CPU itself before taking the faster path: MSVC's
# auto-vectorizer guards its SSE4.1 loops with __isa_available, GCC/Clang __builtin_cpu_supports
# reads __cpu_model / __cpu_features2.
CPU_FLAGS = re.compile(r"\b(__isa_available|__favor|__use_fma3_lib|__cpu_model|__cpu_features2?)\b")

BMI = set("andn bextr blsi blsmsk blsr bzhi pdep pext rorx sarx shlx shrx mulx".split())
SSE41 = re.compile(r"^(pblendw|pblendvb|blendps|blendpd|blendvps|blendvpd|ptest|roundps|roundpd|roundss|roundsd|"
                   r"pminsd|pmaxsd|pminud|pmaxud|pminsb|pmaxsb|pminuw|pmaxuw|pmulld|pmuldq|pcmpeqq|packusdw|"
                   r"pmovzx\w+|pmovsx\w+|pinsrb|pinsrd|pinsrq|pextrb|pextrd|pextrq|extractps|insertps|dpps|dppd|"
                   r"mpsadbw|phminposuw|movntdqa)$")
SSE42 = re.compile(r"^(pcmpgtq|pcmpestri|pcmpestrm|pcmpistri|pcmpistrm|crc32\w*)$")
SSSE3 = re.compile(r"^(pshufb|palignr|pabs[bwd]|phadd\w+|phsub\w+|pmaddubsw|pmulhrsw|psign[bwd])$")
# (fisttp, the SSE3 x87 store, is left out: MSVC never emits it for SSE2, and the jump tables it
# keeps inside the code of a switch disassemble as one)
SSE3 = re.compile(r"^(addsubps|addsubpd|haddps|haddpd|hsubps|hsubpd|movshdup|movsldup|movddup|lddqu|monitor|mwait)$")
AVX2_ONLY = re.compile(r"^(vpbroadcast[bwdq]|vbroadcasti128|vperm2i128|vpermd|vpermq|vpermps|vpermpd|vinserti128|"
                       r"vextracti128|vpsllv[dq]|vpsrlv[dq]|vpsrav[dq]|vpgather\w+|vgather\w+|vpmaskmov[dq]|vpblendd)$")

def classify(mn, ops):
    if "%zmm" in ops or re.search(r"%k[0-7]\b", ops) or re.search(r"\{(%k|z\}|1to|[rs]\w-sae|sae)", ops): return "AVX-512"
    if re.match(r"^vf(n?)m(add|sub)", mn) or mn.startswith("vfmaddsub") or mn.startswith("vfmsubadd"): return "FMA"
    if mn.startswith("vcvtph2ps") or mn.startswith("vcvtps2ph"): return "F16C"
    if AVX2_ONLY.match(mn) or ("%ymm" in ops and mn.startswith("vp")): return "AVX2"
    if mn.startswith("v") and ("%xmm" in ops or "%ymm" in ops): return "AVX"
    if mn in BMI: return "BMI"
    if mn.startswith("lzcnt"): return "LZCNT"
    if mn.startswith("popcnt"): return "POPCNT"
    if mn.startswith("movbe"): return "MOVBE"
    if SSE42.match(mn): return "SSE4.2"
    if SSE41.match(mn): return "SSE4.1"
    if SSSE3.match(mn): return "SSSE3"
    if SSE3.match(mn): return "SSE3"
    # tzcnt runs as bsf on older CPUs (same result for non-zero input), so it is not counted
    return None

def objdump_tool():
    """Returns (path, is_llvm). Xcode's objdump is llvm-objdump under another name."""
    cands = [shutil.which("llvm-objdump"), r"C:\Program Files\LLVM\bin\llvm-objdump.exe",
             "/opt/homebrew/opt/llvm/bin/llvm-objdump", "/usr/local/opt/llvm/bin/llvm-objdump", shutil.which("objdump")]
    for p in cands:
        if p and os.path.exists(p):
            v = subprocess.run([p, "--version"], capture_output=True, text=True).stdout
            return p, "LLVM" in v
    sys.exit("llvm-objdump not found")

def read_map(path):
    """MSVC /MAP: returns sorted [(address, name)] of public and static symbols."""
    syms = []
    for line in open(path, errors="replace"):
        m = re.match(r"^\s*[0-9a-fA-F]{4}:[0-9a-fA-F]{8}\s+(\S+)\s+([0-9a-fA-F]{16}|[0-9a-fA-F]{8})\s", line)
        if m: syms.append((int(m.group(2), 16), m.group(1)))
    syms.sort()
    return syms

# Extensions every CPU of the baseline has. sse2: any x86-64 CPU (Windows, Linux). sse4.2: every Intel
# Mac that runs macOS 11 or later (the oldest, the 2013 Mac Pro, has SSE4.2 and AVX but no AVX2).
BASELINES = {"sse2": set(), "sse4.2": {"SSE3", "SSSE3", "SSE4.1", "SSE4.2", "POPCNT"}}
ALLOWED = set()

def check(path, tool, mapfile=None):
    tool, is_llvm = tool
    cmd = [tool, "-d", "-r", "--no-show-raw-insn"]
    if is_llvm:
        cmd += ["--x86-asm-syntax=att", "--demangle"]
        if sniff_macho_universal(path): cmd += ["--arch-name=x86_64"]
    else:
        cmd += ["-M", "att", "-C"]
    out = subprocess.run(cmd + [path], capture_output=True, text=True, errors="replace")
    if out.returncode != 0 and not out.stdout:
        print(f"{path}: skipped, not an object file ({out.stderr.strip()[:120]})")
        return collections.Counter(), (collections.Counter(), {}), {}
    mapsyms = read_map(mapfile) if mapfile else None
    mapaddrs = [a for a, _ in mapsyms] if mapsyms else None
    found = collections.defaultdict(collections.Counter); checks = set(); total = collections.Counter(); examples = {}
    func, member = "?", ""
    for line in out.stdout.splitlines():
        if CPU_FLAGS.search(line) and not mapsyms:
            checks.add((member, func))   # the function reads the CPU-feature variable itself
        if line.endswith(":") and ("file format" not in line):
            m = re.match(r"^[0-9a-fA-F]+ <(.*)>:$", line)        # ELF/COFF: "0000 <name>:"
            if not m and not line[0].isspace() and not line.startswith(path):
                m = re.match(r"^(\S.*):$", line)                 # Mach-O: "name:"
            if m:
                # MSVC's $LN<n>, GCC's .L<n> and Apple's ltmp<n>/L<x> are labels inside a function
                if not re.match(r"^(\$|\.L|ltmp\d|L[A-Za-z_]*\d)", m.group(1)): func = m.group(1)
                continue
            if line.startswith(path):
                member = line[:-1]; continue
        m = re.match(r"^\s*([0-9a-fA-F]+):\s+(.*)$", line)
        if not m: continue
        ins = m.group(2).split("#")[0].strip()
        if not ins or ins.startswith("<") or ins.startswith("("): continue
        parts = ins.split(None, 1)
        mn = parts[0]
        if mn in ("rep", "repz", "repnz", "lock", "notrack", "bnd", "data16", "cs", "ds") and len(parts) > 1:
            parts = parts[1].split(None, 1); mn = parts[0]
        ops = parts[1] if len(parts) > 1 else ""
        ops = re.sub(r"<.*>", "", ops)   # call/jump targets print their (demangled) symbol, braces and all
        cls = classify(mn, ops)
        if not cls or cls in ALLOWED: continue
        name = func
        if mapsyms:
            addr = int(m.group(1), 16)
            i = bisect.bisect_right(mapaddrs, addr) - 1
            name = mapsyms[i][1] if i >= 0 else "?"
        total[cls] += 1
        found[(member, name)][cls] += 1
        examples.setdefault((member, name), ins[:60])
    ok = collections.Counter(); bad = {}; okc = collections.defaultdict(collections.Counter)
    for key, c in found.items():
        name = key[1]
        if DISPATCHED.search(name) or key in checks: ok[name] += sum(c.values()); okc[name].update(c)
        else: bad[name] = c; c["e.g. " + examples[key]] = 0
    return total, (ok, okc), bad

def sniff_macho_universal(path):
    with open(path, "rb") as f: head = f.read(4)
    return head in (b"\xca\xfe\xba\xbe", b"\xbe\xba\xfe\xca")

VERBOSE = False

def sha(path):
    with open(path, "rb") as f: return hashlib.file_digest(f, "sha256").hexdigest() if hasattr(hashlib, "file_digest") else hashlib.sha256(f.read()).hexdigest()

def start_worker(allowed): ALLOWED.update(allowed)
def check_one(job): return (job[0],) + check(*job)

def main():
    global VERBOSE
    args = sys.argv[1:]; mapfile = None; failed = False; listfile = None
    while args and args[0] in ("-v", "--baseline", "--passed"):
        if args[0] == "-v": VERBOSE = True; args = args[1:]
        elif args[0] == "--passed": listfile = args[1]; args = args[2:]
        else: ALLOWED.update(BASELINES[args[1]]); args = args[2:]
    if len(args) >= 2 and args[0] == "--map": mapfile = args[1]; args = args[2:]
    if not args: sys.exit(__doc__)
    tool = objdump_tool()
    quiet = len(args) > 3
    sums = {}; passed = set()
    if listfile:
        # a list made by another version of this script, objdump or baseline starts over
        version = subprocess.run([tool[0], "--version"], capture_output=True, text=True).stdout
        head = hashlib.sha256((sha(__file__) + version + repr(sorted(ALLOWED))).encode()).hexdigest()
        lines = open(listfile).read().split() if os.path.exists(listfile) else []
        if lines and lines[0] == head: passed = set(lines[1:])
        sums = {p: sha(p) for p in args}
        todo = [p for p in args if sums[p] not in passed]
        print(f"{len(args)} files, {len(args) - len(todo)} of them the same as when they passed")
        args = todo
    # processes, not threads: the time goes into reading the disassembly here, in Python; the largest first
    from concurrent.futures import ProcessPoolExecutor
    args.sort(key=os.path.getsize, reverse=True)
    with ProcessPoolExecutor(max_workers=os.cpu_count() or 2, initializer=start_worker, initargs=(set(ALLOWED),)) as pool:
        results = list(pool.map(check_one, [(p, tool, mapfile) for p in args]))
    if listfile:
        passed |= {sums[r[0]] for r in results if not r[3]}
        os.makedirs(os.path.dirname(listfile) or ".", exist_ok=True)
        with open(listfile, "w") as f: f.write("\n".join([head] + sorted(passed)) + "\n")
    allok = collections.Counter(); alltotal = collections.Counter()
    for path, total, (ok, okc), bad in results:
        allok.update(ok); alltotal.update(total)
        if quiet and not bad and not (VERBOSE and ok): continue
        print(f"{path}: beyond-baseline instructions {dict(total) or 'none'}")
        if ok and VERBOSE:
            print(f"  in CPU-dispatched functions ({len(ok)}):")
            for name in sorted(ok): print(f"    {dict(okc[name])}  {name[:200]}")
        elif ok: print(f"  in CPU-dispatched functions: {len(ok)} ({', '.join(sorted(ok)[:12])}{' ...' if len(ok) > 12 else ''})")
        if bad:
            failed = True
            print(f"  FAIL: {len(bad)} functions would crash a CPU without these extensions:")
            for name, c in sorted(bad.items(), key=lambda kv: -sum(kv[1].values()))[:60]:
                print(f"    {dict(c)}  {name[:200]}".replace(": 0", ""))
    if quiet:
        print(f"{len(args)} files: beyond-SSE2 instructions {dict(alltotal) or 'none'}; all in CPU-dispatched functions: "
              f"{', '.join(sorted(allok)[:20])}{' ...' if len(allok) > 20 else ''}" if not failed else f"{len(args)} files checked")
    sys.exit(1 if failed else 0)

if __name__ == "__main__":
    main()
