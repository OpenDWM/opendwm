#pragma once

// PORT10: dwmredir's OS-dependent calls (docs/win10-plan.md, Phase 3). Which build runs is Platform.h's (the host
// tests pin Windows 7 there, to compare with the original's Windows 7 behaviour on Windows 10).

#include <windows.h>

struct ACCENT_POLICY;

namespace Os
{
// user32 GetWindowCompositionInfo keeps its name on 10240 but not its size. Windows 7's NtUserGetWindowCompositionInfo
// (win32k 0xFFFFF97FFF0ED65C) writes 12 bytes: the flags, the NC rendering policy and the Flip3D policy. 10240's
// (win32kfull 0x1C021EE80) writes 40, a WINDOWCOMPOSITIONINFO that keeps the first two: +0 bit 0 is still "NC
// rendering exiled" and +4 the DWMNCRENDERINGPOLICY (10240 NtUserGetWindowCompositionAttribute 0x1C0061EC0 reads them
// so). +8..+0x17 is the window's ACCENT_POLICY (win32kfull SetWindowCompositionAccentPolicy 0x1C00EF258), not a Flip3D
// policy, which 10240 has none of (docs/flip3d-policy-10240.md §3). CMilWindowContext::m_compositionInfo is 24 bytes at
// +0x190 of a 456-byte context: 10240 would write over +0x1A8..+0x1B7. On 10240 this passes a 40-byte buffer, copies
// back the 8 bytes both builds share and writes the default Flip3D policy (our dwmapi's property gives the window its
// policy: CMilWindowContext::GetFlip3DWindowPolicy). On Windows 7 it is the original call, through the same import.
// 10240's flags say whether the window is cloaked (0x400 by its application, 0x800 by the shell: win32kfull
// zzzSetWindowCompositionCloak 0x1C00476E8), which Windows 7 has no word for, and its +8..+0x17 is the accent policy
// (docs/accent-plan.md section 5 decision 3). 19041-19045's info is 10240's, with more flags but the same two
// (docs/win10-19041-plan.md §7 Q7). *pfCloaked is either cloak flag and *pAccent the policy, on the builds whose
// layout Os.cpp lists; both are left alone on every other build and when the call fails.
BOOL GetWindowCompositionInfoWin7(HWND hwnd, void *pInfo, bool *pfCloaked, ACCENT_POLICY *pAccent);

// gdi32 #1007 DwmHLSurfGetDirtyRgn keeps its ordinal and PDB name on 10240 but takes nine arguments instead of five
// (docs/win10-plan.md §6, Phase 4): (surface, id, &dirty, &visible, &move, &moveVisible, &moveOffset, &flag,
// &moveState), against Windows 7's (surface, id, &dirty, &visible, &flag). Without the move regions 10240 does what
// Windows 7 did. On Windows 7 it is the original's static import; on 10240 and 19041-19045 (which take the same nine)
// the same ordinal with the nine-argument prototype, through a binding (Bindings.inl) that no unaudited build gets:
// there it fails with ERROR_PROC_NOT_FOUND.
BOOL HLSurfGetDirtyRgn(HLSURF hSurface, unsigned __int64 token, HRGN *phrgnDirty, HRGN *phrgnVisible, int *pfFlag);

// The window's rectangle or its client area on the screen, as GetWindowRect and MapWindowPoints give it to a thread of the
// window's own DPI awareness (19041 dwmredir's GetChildOffset 0x180008520 reads them so), and *pDpi the DPI they are in.
// *pDpi is 0 before 1607, which has no context for a thread: the rectangle is then the one this process sees, in pixels.
// (On 19041 this process does not see a child window of another awareness than its parent's in pixels.)
BOOL ReadWindowRect(HWND hwnd, bool fClient, RECT *prc, UINT *pDpi);
}
