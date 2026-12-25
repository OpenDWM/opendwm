#pragma once

// PORT10: the sizes a window frame is drawn with, for the DPI of its window (docs/dpi-plan.md section 4). Windows 7 has
// one DPI for the session; from Windows 8.1 on each window's frame has its own (WINDOW_DPI::dpiFrame). DPI 0 is the
// session's: CDesktopManager's non-client metrics and GetSystemMetrics, as Windows 7's udwm reads them.
//
// For another DPI: user32's *ForDpi functions where it has them (1607 on), else the session's values scaled, as 10240's
// udwm does (CWindowData::GetSystemMetrics 0x180017AC0, UpdateNonClientMetrics 0x1800180A0).

#include <windows.h>

namespace FrameMetrics
{
// The caption heights and the title font. The reference holds until the next call.
const NONCLIENTMETRICSW &NonClient(UINT dpi);

// GetSystemMetrics, for the frame's DPI.
int SystemMetric(int index, UINT dpi);

// AdjustWindowRectEx, without a menu.
void AdjustWindowRect(RECT *prc, DWORD dwStyle, DWORD dwExStyle, UINT dpi);

// The scale of what is drawn on a monitor without a window of its own (the Aero Snap sheet, ripples, popup offsets): the
// monitor's DPI from 10240 on, the session's before and without a monitor.
double MonitorScale(HMONITOR hMonitor);

// Which of the theme's four glyph sizes the caption buttons of this DPI use; -1 until CTopLevelWindow has picked one.
int &GlyphSet(UINT dpi);

// The metrics changed: forget what was read.
void Reset();
}
