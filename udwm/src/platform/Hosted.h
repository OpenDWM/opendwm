#pragma once

// PORT10: hosted mode, udwm's side (docs/win10-plan.md, Phase 3; dwm.exe's side is dwm/src/platform/Hosted.cpp).
// `dwm.exe --hosted` composes into a host window it creates (class OpenDwmHostedDesktop, in this process) instead of
// onto the screen. udwm then creates the desktop render target for that window (HwndTarget without the full-screen
// flag 0x10, so dwmcore builds a CDesktopHWNDRenderTarget) and tells dwmcore to follow its client rectangle.

#include <windows.h>

namespace Hosted
{
// "--hosted" on the process's command line.
bool IsHosted();

// The host window when this process runs hosted and the window exists, else null.
HWND GetHostWindow();

// Hosted mode: every instrumentation check goes to C:\opendwm\udwm.log (hr, the original line, the caller).
void LogCheck(LONG hr, UINT line, void *pvCaller);
}
