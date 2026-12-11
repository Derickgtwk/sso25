#pragma once

// SSO-25 diagnostic log on Windows (%LOCALAPPDATA%\SSO-25\SSO-25-log.txt), see
// cmake/sso25_diag_log.h. Does nothing on other systems.
namespace lowrey
{
void diagLog (const char* fmt, ...);
// one line naming the plugin version and format, the program that loaded it and the Windows build
void diagLogStart (const char* version, const char* format);
} // namespace lowrey
