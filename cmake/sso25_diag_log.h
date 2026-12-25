// SSO-25 on Windows: its folder, the setting the graphics tests use, and a short diagnostic log,
// %LOCALAPPDATA%\SSO-25\SSO-25-log.txt
//
// Inside a DAW nobody sees what the plugin prints, and when the DAW closes the user has nothing to
// send. This log keeps one line for each step that matters when a DAW crashes on Windows: which
// host loaded which format, the sample rate, the plugin window opening and closing, the graphics
// card and Direct3D level it got, and every Direct3D error (rive stops the process on most of
// them). Each line is written and the file closed at once, so the last line is still there after
// a crash. The file is moved to SSO-25-log.old.txt when it passes 512 KB, and a process writes at
// most 400 lines, so a fault repeated on every frame cannot fill the disk.
//
// Header only: it is included by rive's and YUP's Direct3D code (where windows.h is already
// included) and by Source/DiagLog.cpp.
#pragma once

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

// A path or a name for the log. Not %ls: in the C locale it cannot write letters beyond Latin-1, and the
// whole line was then lost (a DAW or an app in a folder with a Japanese or Russian name).
inline std::string sso25_utf8(const wchar_t* text)
{
  const int n = WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr);
  if (n <= 1)
    return {};
  std::string out((size_t)n, '\0');
  WideCharToMultiByte(CP_UTF8, 0, text, -1, &out[0], n, nullptr, nullptr);
  out.resize((size_t)n - 1);
  return out;
}

// %LOCALAPPDATA%\SSO-25, where the log and the compiled shaders are kept; empty if Windows does not say
inline std::wstring sso25_local_folder()
{
  wchar_t base[MAX_PATH];
  const DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", base, MAX_PATH);
  return n == 0 || n >= MAX_PATH ? std::wstring() : std::wstring(base) + L"\\SSO-25";
}

// SSO25_D3D, for the tests: draws as on a computer that lacks something. "warp": no graphics card;
// "warp11_0": also only Direct3D 11.0; "warp7": also the older swap chain, as Windows 7 without its
// updates; "nocompiler": that, and without the shader compiler either.
struct sso25_d3d_test
{
  bool warp = false, only11_0 = false, windows7 = false, noCompiler = false;

  static sso25_d3d_test get()
  {
    const char* v = std::getenv("SSO25_D3D");
    sso25_d3d_test t;
    if (v == nullptr)
      return t;
    t.noCompiler = std::strcmp(v, "nocompiler") == 0;
    t.windows7 = t.noCompiler || std::strcmp(v, "warp7") == 0;
    t.only11_0 = t.windows7 || std::strcmp(v, "warp11_0") == 0;
    t.warp = t.noCompiler || std::strncmp(v, "warp", 4) == 0;
    return t;
  }
};

// Microsoft's shader compiler. Windows 8.1 and later have it, Windows 7 only with the update KB4019990;
// without it the panel is drawn with the shaders compiled at build time (cmake/sso25_shader_pack.cpp).
// It stays loaded, so that the late loading (/DELAYLOAD, CMakeLists.txt) finds it.
inline bool sso25_has_shader_compiler()
{
  static const bool has = !sso25_d3d_test::get().noCompiler && LoadLibraryW(L"D3DCOMPILER_47.dll") != nullptr;
  return has;
}

inline void sso25_diag_vlog(const char* fmt, va_list args)
{
  static std::atomic<int> lines{0};
  if (lines.fetch_add(1) >= 400)
    return;

  const std::wstring dir = sso25_local_folder();
  if (dir.empty())
    return;
  CreateDirectoryW(dir.c_str(), nullptr);
  const std::wstring path = dir + L"\\SSO-25-log.txt";

  WIN32_FILE_ATTRIBUTE_DATA fa{};
  if (GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &fa) &&
      (fa.nFileSizeHigh != 0 || fa.nFileSizeLow > 512u * 1024u))
    MoveFileExW(path.c_str(), (dir + L"\\SSO-25-log.old.txt").c_str(), MOVEFILE_REPLACE_EXISTING);

  char line[1200];
  SYSTEMTIME st;
  GetLocalTime(&st);
  int len = std::snprintf(line, sizeof line, "%04u-%02u-%02u %02u:%02u:%02u.%03u [%lu:%lu] ",
                          st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond,
                          st.wMilliseconds, GetCurrentProcessId(), GetCurrentThreadId());
  if (len < 0)
    return;
  const int body = std::vsnprintf(line + len, sizeof line - (size_t)len - 3, fmt, args);
  if (body > 0)
    len += body < (int)(sizeof line - (size_t)len - 3) ? body : (int)(sizeof line - (size_t)len - 4);
  while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r'))
    --len;
  line[len++] = '\r';
  line[len++] = '\n';

  const HANDLE h = CreateFileW(path.c_str(), FILE_APPEND_DATA,
                               FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                               OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (h == INVALID_HANDLE_VALUE)
    return;
  DWORD written = 0;
  WriteFile(h, line, (DWORD)len, &written, nullptr);
  CloseHandle(h);
}

inline void sso25_diag_log(const char* fmt, ...)
{
  va_list args;
  va_start(args, fmt);
  sso25_diag_vlog(fmt, args);
  va_end(args);
}
#else
inline void sso25_diag_log(const char*, ...) {}
#endif
