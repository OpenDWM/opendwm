# CMilRedirectedGDISurface

**Base:** `CMILCOMBase` (refcount + vptr) · **Implements:** `IMilRedirectedGDISurface` (`GetInformation`, `SetInformation`) · **Size:** not recovered (ctor 0x7FF4E0E2A48, dtor 0x7FF4E0F08E0; the handle is at +0x18)
**Source:** export/classes/CMilRedirectedGDISurface.c (4 functions). Created by `CMilSurfaceManager::GetRedirSurface` (`CMilSurfaceManager.md`).

## Purpose
A handle wrapper for one **redirected GDI surface** (`HLSURF`, owned by the DWM's GDI redirection in win32k): the surface whose contents dwmredir draws with GDI for a window that is not a DX window. The object forwards the information calls (dirty region, redirection style, surface attributes) to the kernel through `DwmHLSurf*` / `DwmGetRedirectionStyle`, and is the object that `CMilGdiSpriteBitmap` (the sprite bitmap of a window node) is associated with.

## Field layout
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | vptr | | `IMilRedirectedGDISurface` vtable (primary) |
| +0x08 | `CMILCOMBase` | | refcount and base |
| +0x18 | `HLSURF` | m_hls | the redirected surface handle (`*(a1+24)` in `GetInformation`) |
| +0x20 | `CMilSurfaceManager*` | m_pManager | the owning manager (ctor argument, not AddRef'd) |

## Methods
### 0x7FF4E0E2A48 `CMilRedirectedGDISurface(HLSURF hls, CMilSurfaceManager *mgr)`
`CMILCOMBase` ctor on +0x08; primary vptr; `m_hls = hls`; `m_pManager = mgr`.

### 0x7FF4E0B4E04 `GetInformation(RedirectGDISurfaceInformationClass cls, ULONG *pcb, void *buffer)`
- Class 0: the dirty region. If `*pcb < 0x20` (or `buffer` is NULL): `*pcb = 32` and return the required size (`ERROR_INSUFFICIENT_BUFFER`-style). Else `DwmHLSurfGetDirtyRgn(m_hls, buffer, …)` (a 32-byte RECT list); failures mapped with `HRESULT_FROM_WIN32(GetLastError())`, `0x88980003` fallback (the usual `Win32ToHR` rule), `DoStackCapture`.
- Class 1 (and 2 is handled by the same branch): the redirection style. Size 32; `DwmGetRedirectionStyle(m_hls, &style)`; failures as above.
- Other classes: `E_INVALIDARG`.

### 0x7FF4E0DC6C0 `SetInformation(RedirectGDISurfaceInformationClass cls, ULONG cb, void *buffer)`: forwards the setter classes to the kernel (`DwmHLSurfSetInformation` and the DX redirection setters); the classes and sizes mirror `GetInformation`. Body only summarised.

### 0x7FF4E0F08E0 `~CMilRedirectedGDISurface()`: releases the handle (`DwmHLSurfRelease`-style, through the kernel) and the base refcount.

## Constants
- `_RedirectGDISurfaceInformationClass`: 0 = dirty region (32-byte RECT array), 1/2 = redirection style (32 bytes, `DwmGetRedirectionStyle`).
- Errors: `E_INVALIDARG` 0x80070057, `0x88980003` fallback when a Win32 call fails without an error code (`Win32ToHR` rule, `ResourceHelper.md`), `DoStackCapture`.

## Relationships
- Created by: `CMilSurfaceManager::GetRedirSurface`.
- Used by: dwmredir (through `IMilRedirectedGDISurface`), `CMilGdiSpriteBitmap` and `CWindowNode` (sprite content).
- Kernel: `DwmHLSurf*`, `DwmGetRedirectionStyle` (win32k exports, not dwmcore code).

## Open questions
1. Class numbers and the exact size checks of `SetInformation` were not transcribed.
2. Whether the object holds a reference to the manager (the ctor argument is stored without AddRef in the read code).

## Re-implementation (layer 10)

`src/CMilRedirectedGDISurface.{h,cpp}`, interface and structures in `src/IMilRedirectedGDISurface.h`. `GetInformation` classes: 0 dirty region, 2 data
(`REDIRECT_SURFACE_DATA`, 0x138 bytes), 3 style. `SetInformation` classes: 1, 4, 5, 6.

`SetInformation` reports `C026200B` at line 709 from `DwmHLSurfCloseCompositorRef` when a sprite is destroyed while composition is being turned off (seen about once per
sprite per switch to Basic; `DwmHLSurfOpenCompositorRef` at line 698 and the ignored failure at line 602 report the same code). The sprite's destructor ignores it and nothing leaks: the handle counts match the original's.
Whether the original fails the same way was not observed, because its checks are not logged.
