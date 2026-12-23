#include "DiagLog.h"
#include "../cmake/sso25_diag_log.h"

namespace lowrey
{
void diagLog (const char* fmt, ...)
{
#if defined(_WIN32)
    va_list args;
    va_start (args, fmt);
    sso25_diag_vlog (fmt, args);
    va_end (args);
#else
    (void) fmt;
#endif
}

void diagLogStart (const char* version, const char* format)
{
#if defined(_WIN32)
    wchar_t exe[MAX_PATH] = {};
    GetModuleFileNameW (nullptr, exe, MAX_PATH);

    // GetVersionEx reports an old Windows to programs without a manifest: ask ntdll
    unsigned major = 0, minor = 0, build = 0;
    using RtlGetVersionFn = LONG (WINAPI*) (OSVERSIONINFOW*);
    if (auto ntdll = GetModuleHandleW (L"ntdll.dll"))
        if (auto fn = reinterpret_cast<RtlGetVersionFn> (reinterpret_cast<void*> (GetProcAddress (ntdll, "RtlGetVersion"))))
        {
            OSVERSIONINFOW vi {};
            vi.dwOSVersionInfoSize = sizeof vi;
            if (fn (&vi) == 0)
            {
                major = vi.dwMajorVersion; minor = vi.dwMinorVersion; build = vi.dwBuildNumber;
            }
        }

    sso25_diag_log ("SSO-25 %s %s loaded by %s (Windows %u.%u build %u)", version, format, sso25_utf8 (exe).c_str(), major, minor, build);
#else
    (void) version; (void) format;
#endif
}
} // namespace lowrey
