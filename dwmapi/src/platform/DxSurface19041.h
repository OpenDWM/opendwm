#pragma once

// PORT10: DwmpDxGetWindowSharedSurface (#100) on 19041-19045 (docs/Globals.md section 9.1.1).

#include <windows.h>

struct DWM_DX_SHARED_SURFACE_REPLY;

namespace Platform
{
// The texture a window's presents go through when the caller cannot use win32k's surface. One per window, owned by the
// window's CDwmHwndData element (m_pProxySurface).
struct ProxySurface;
void DestroyProxySurface(ProxySurface *pProxy);

// Whether #100 answers without the DWM on this build, with GetSharedSurface19041.
bool IsDxSurfaceLocal();

// One attempt: the surface, its format and the present's handle in *pReply. S_OK, 0x00263005 or 0x00263008 as Windows
// 10 answers; 0x88980095 when win32k has no surface yet (the caller waits and asks again); else a failure.
HRESULT GetSharedSurface19041(HWND hwnd, ULONGLONG luidAdapter, DWORD dwFlags, DWM_DX_SHARED_SURFACE_REPLY *pReply);
}
