#pragma once

// PORT10: dwmcore's log for a 10240 takeover (docs/win10-plan.md, Phase 4): <LogDir>\dwmcore.log when
// HKLM\SOFTWARE\OpenDWM LogDir is set, as dwm.exe's and udwm's logs. Nothing on Windows 7, and nothing when LogDir is
// not set.

namespace PlatformLog
{
// printf-style (msvcrt's _vsnwprintf, the original's import), one line, ASCII in the file.
void Write(const wchar_t *pszFormat, ...);
}
