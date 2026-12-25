#pragma once

// Each build's facts about the remote display (docs/rdsdwmdr.md §3, ../docs/rdp-plan.md D4). The remote path itself is
// the same on every build; what differs is only whether the build's remote display driver takes the frame escapes and
// how the DWM opens the display's DC.

#include <windows.h>

namespace Platform
{
// Whether the build's remote display driver takes rdsdwmdr's frame escapes (0x101C) and win32k wants gdi32's
// DwmCreatedBitmapRemotingOutput: 10240's and 19041-19045's RDPUDD. Windows 7's RDPDD has no such protocol (guess,
// ../docs/rdp-plan.md §4.1). A later build gets them after its audit (../docs/rdp-plan.md step 7).
bool HasFrameEscapes();

// A DC on the remote display device pszDevice (\\.\DISPLAYn) itself, to draw the composed desktop into: not the
// desktop window's DC that a plain display DC is, which the DWM redirects. 10240 and 19041-19045: gdi32's
// CreateDCExW(L"DISPLAY", device, NULL, NULL, 1). Windows 7: CreateICW(device, device, NULL, NULL), which win32k makes a direct DC on the device
// (Remote.cpp). Elsewhere: CreateDCW(device, device, NULL, NULL).
HDC CreateRemoteDisplayDC(PCWSTR pszDevice);

// gdi32's DwmCreatedBitmapRemotingOutput on the builds with frame escapes; nothing elsewhere.
void NotifyRemotingOutputCreated();

// Whether the session's display shows the desktop the DWM composes. Windows 7 composes only the DWM's own desktop:
// while another one is the input desktop (a UAC prompt's secure desktop, Winlogon's, the screen saver's, a
// disconnected session's), win32k draws that desktop on the display itself, and a copy of the composed desktop would
// cover it. So: whether the input desktop opens and has the name of the calling thread's. Later builds compose every
// desktop: always true.
bool ShowsComposedDesktop();
}
