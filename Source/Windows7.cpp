// Windows 7: the one Windows function the plugin files asked for that Windows 7 does not have.
//
// Microsoft's C++ library (2026 compilers, "MSVC 14.50 and later") opens files with CreateFile2,
// which came with Windows 8. The library is linked into the plugin, so Windows 7 refused to load the
// file at all: the plugin was missing in the DAW and the Standalone stopped with "entry point not
// found". This is the same function made from CreateFileW, which every Windows has. The linker takes
// this one instead of Windows' own, so the name is no longer in the list Windows checks when it loads
// the file. Linked straight into each plugin file (CMakeLists.txt); tests/windows7_imports_check.py
// checks in CI that nothing else newer than Windows 7 gets in.
#if defined(_WIN32)

#undef WINVER
#undef _WIN32_WINNT
#undef NTDDI_VERSION
#define WINVER 0x0601   // Windows 7: windows.h then does not declare CreateFile2 itself
#define _WIN32_WINNT 0x0601
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

extern "C"
{
// CREATEFILE2_EXTENDED_PARAMETERS
struct Sso25CreateFile2Parameters
{
    DWORD size, attributes, flags, securityQosFlags;
    LPSECURITY_ATTRIBUTES securityAttributes;
    HANDLE templateFile;
};

HANDLE WINAPI CreateFile2 (LPCWSTR name, DWORD access, DWORD share, DWORD disposition, const Sso25CreateFile2Parameters* extra)
{
    if (extra == nullptr)
        return CreateFileW (name, access, share, nullptr, disposition, FILE_ATTRIBUTE_NORMAL, nullptr);

    return CreateFileW (name, access, share, extra->securityAttributes, disposition,
                        extra->attributes | extra->flags | extra->securityQosFlags, extra->templateFile);
}

// What code compiled against Windows' own CreateFile2 calls through
extern const decltype (&CreateFile2) __imp_CreateFile2;
const decltype (&CreateFile2) __imp_CreateFile2 = &CreateFile2;
}

#endif
