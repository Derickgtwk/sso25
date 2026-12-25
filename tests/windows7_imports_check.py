#!/usr/bin/env python3
"""Checks that Windows 7 can load the plugin files.

Windows loads a program or plugin only when every library and function in its import list exists on
that Windows, so one newer function (it was CreateFile2, from Microsoft's C++ library) makes the
plugin disappear from the DAW. For each file this lists the imports and fails on
  - a library Windows 7 SP1 does not have (the shader compiler may be there only as a delayed import);
  - a function that the Windows headers declare for Windows 10 but not for Windows 7;
  - a file marked for a newer Windows.

    python tests/windows7_imports_check.py SSO-25.exe SSO-25.vst3 SSO-25.clap

On Windows it asks Microsoft's own headers, through Visual C++. Elsewhere it uses MinGW-w64
(Ubuntu: gcc-mingw-w64-x86-64), whose headers do not know the age of every function: a quick look
only, the check that counts is the one on Windows.
"""
import os
import re
import struct
import subprocess
import sys
import tempfile

LIBRARIES = {name + ".dll" for name in """
advapi32 avrt bcrypt comctl32 comdlg32 crypt32 d3d11 dsound dwmapi dxgi gdi32 hid imm32 iphlpapi
kernel32 mmdevapi msimg32 msvcrt netapi32 ntdll ole32 oleaut32 opengl32 powrprof propsys psapi
rpcrt4 setupapi shell32 shlwapi user32 userenv uxtheme version winhttp wininet winmm wintrust ws2_32
""".split()}
DELAYED = {"d3dcompiler_47.dll"}  # Windows 7 gets it with the update KB4019990; the plugin draws without it

HEADERS = """windows.h winternl.h mmsystem.h imm.h shellapi.h shlobj.h shlwapi.h setupapi.h objbase.h
ole2.h propidl.h bcrypt.h d3d11.h dxgi.h d3dcompiler.h dwmapi.h avrt.h uxtheme.h psapi.h""".split()


def read_pe(path):
    """(subsystem version, [(library, function or None, delayed)])"""
    d = open(path, "rb").read()
    pe = struct.unpack_from("<I", d, 0x3C)[0]
    assert d[:2] == b"MZ" and d[pe:pe + 4] == b"PE\0\0", f"{path}: not a Windows program"
    sections, optional_size = struct.unpack_from("<H", d, pe + 6)[0], struct.unpack_from("<H", d, pe + 20)[0]
    opt = pe + 24
    assert struct.unpack_from("<H", d, opt)[0] == 0x20B, f"{path}: not 64-bit"
    version = struct.unpack_from("<HH", d, opt + 48)
    table = []
    for i in range(sections):
        size, address, raw_size, raw = struct.unpack_from("<IIII", d, opt + optional_size + 40 * i + 8)
        table.append((address, max(size, raw_size), raw))

    def at(rva):
        for address, size, raw in table:
            if address <= rva < address + size:
                return rva - address + raw
        raise ValueError(f"{path}: address {rva:#x} is in no section")

    def text(rva):
        start = at(rva)
        return d[start:d.index(b"\0", start)].decode("latin-1")

    found = []

    def functions(library, thunks, delayed):
        pos = at(thunks)
        while (entry := struct.unpack_from("<Q", d, pos)[0]) != 0:
            found.append((library, None if entry >> 63 else text((entry & 0x7FFFFFFF) + 2), delayed))
            pos += 8

    imports, delay = (struct.unpack_from("<I", d, opt + 112 + 8 * i)[0] for i in (1, 13))
    if imports:
        pos = at(imports)
        while (row := struct.unpack_from("<5I", d, pos))[3] != 0:
            functions(text(row[3]).lower(), row[0] or row[4], False)
            pos += 20
    if delay:
        pos = at(delay)
        while (row := struct.unpack_from("<8I", d, pos))[1] != 0:
            functions(text(row[1]).lower(), row[4], True)
            pos += 32
    return version, found


def visual_c():
    """The batch file that sets up Visual C++, or None."""
    vswhere = os.path.join(os.environ.get("ProgramFiles(x86)", ""), "Microsoft Visual Studio", "Installer", "vswhere.exe")
    if not os.path.exists(vswhere):
        return None
    folder = subprocess.run([vswhere, "-latest", "-products", "*", "-property", "installationPath"],
                            capture_output=True, text=True).stdout.strip()
    batch = os.path.join(folder, "VC", "Auxiliary", "Build", "vcvars64.bat")
    return batch if folder and os.path.exists(batch) else None


def undeclared(names, windows):
    """The functions the headers do not declare for this Windows version."""
    source = f"#define WINVER {windows}\n#define _WIN32_WINNT {windows}\n#define NTDDI_VERSION {windows}0000\n"
    source += "".join(f"#include <{h}>\n" for h in HEADERS)
    source += "void *p;\nvoid use(void)\n{\n" + "".join(f"p = (void *) &{n};\n" for n in names) + "}\n"
    batch = visual_c() if os.name == "nt" else None
    with tempfile.TemporaryDirectory() as folder:
        with open(os.path.join(folder, "t.c"), "w") as f:
            f.write(source)
        if batch:
            with open(os.path.join(folder, "t.bat"), "w") as f:
                f.write(f'@call "{batch}" > nul\n@set VSLANG=1033\n@cl /nologo /w /Zs t.c\n')
            run = subprocess.run(["cmd", "/c", "t.bat"], cwd=folder, capture_output=True, text=True)
            error, missing = r"error C\d+", r"error C2065: '(\w+)': undeclared"
        else:
            run = subprocess.run(["x86_64-w64-mingw32-gcc", "-w", "-fsyntax-only", "-fmax-errors=0", "t.c"], cwd=folder,
                                 capture_output=True, text=True, env={**os.environ, "LC_ALL": "C"})
            error, missing = r"error:", r"error: '(\w+)' undeclared"
    lines = (run.stdout + run.stderr).splitlines()
    result = {m.group(1) for line in lines if (m := re.search(missing, line))}
    other = [line for line in lines if re.search(error, line) and not re.search(missing, line)]
    assert not other and (result or run.returncode == 0), "the headers did not compile:\n" + "\n".join((other or lines)[:8])
    return result


def main(files):
    # the check itself: newer functions must be noticed, those of Windows 7 must not
    newer = {"CreateFile2", "GetDpiForWindow"} | ({"GetSystemTimePreciseAsFileTime"} if os.name == "nt" else set())
    probe = sorted(newer | {"CreateFileW", "AcquireSRWLockExclusive", "CreateDXGIFactory1"})
    assert undeclared(probe, "0x0601") == newer, "the headers cannot tell the Windows versions apart"
    assert not undeclared(probe, "0x0A00"), "the headers do not know Windows 10"

    failures = 0
    for path in files:
        version, found = read_pe(path)
        problems = []
        if version > (6, 1):
            problems.append(f"marked for Windows {version[0]}.{version[1]} or later")
        for library in sorted({entry[0] for entry in found}):
            delayed = all(entry[2] for entry in found if entry[0] == library)
            if library not in LIBRARIES and not (library in DELAYED and delayed):
                problems.append(f"needs {library}" + (" when it is loaded, not only when it is used" if library in DELAYED else ""))
        names = sorted({name for _, name, delayed in found if name and not delayed})
        unknown = undeclared(names, "0x0A00")
        newer = undeclared(names, "0x0601") - unknown
        problems += [f"needs {name}, which is newer than Windows 7" for name in sorted(newer)]
        print(f"{'FAIL' if problems else 'PASS'} {os.path.basename(path)}: {len(names)} functions"
              + (f"; not in these headers, check by hand: {', '.join(sorted(unknown))}" if unknown else ""))
        for problem in problems:
            print("  " + problem)
        failures += bool(problems)
    return 1 if failures or not files else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
