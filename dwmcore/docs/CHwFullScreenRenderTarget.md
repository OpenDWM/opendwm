# CHwFullScreenRenderTarget

**Base:** `CHwDisplayRenderTarget` (-> `CHwSurfaceRenderTarget` -> `CBaseSurfaceRenderTarget` -> `CBaseRenderTarget`) · **Implements:** `IMILRenderTarget` (primary), `IRenderTargetCreator` (+0x08), `IRenderTargetHWNDInternal` (sub-object +0x570), `CMILCOMBase` sub-object (+0x538) · **Size:** 1528 bytes (0x5F8), allocated by `CHwDisplayRenderTarget::Create` (no own constructor: `Create` runs the `CHwDisplayRenderTarget` constructor and then installs this class's vtables)
**Source:** export/classes/CHwFullScreenRenderTarget.c (5 functions)

## Purpose
The **exclusive full-screen** per-display render target. Created by `CHwDisplayRenderTarget::Create` when the desktop flags include `0x10` (full screen). Its swap chain is created for the display itself (`CreateSwapChain(device, &desc, display, &sc)`, the display is passed as the output selector), so the chain can take the monitor into full-screen mode. Its back buffer is the presented surface; size comes from the back buffer's descriptor, not from a window. It also records whether the display is the primary one and whether the last present or statistics call hit a device-lost state.

## Field layout
Object offsets (the sub-object at +0x570 is used by most methods, see the vtable):

| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x568 | `CD3DSurface *` | m_pBackBuffer | `GetBackBuffer(sc, 0)` in Init |
| +0x580 | `CSwapChainBase *` | m_pSwapChain | `CreateSwapChain` result (full-screen chain) |
| +0x588 | `DXGI_SWAP_CHAIN_DESC` | m_desc | copy of the create descriptor |
| +0x578 | `DWORD` | m_valid | sub-object view (+0x8): 1 when the chain is usable |
| +0x5DC | `DWORD` | m_lastError | sub-object view (+0x6C): DEVICE_LOST-class error or the last status (`GetLastPresentCount` stores `0x88980006`/`0x8898008D` here) |
| +0x5F0 | `BYTE` | m_isPrimary | set in `Init` from the display's `StateFlags & 4` (`DISPLAY_DEVICE_PRIMARY_DEVICE`); returned by `IsPrimary` (sub-object +0x80: `*(this+128) != 0`) |

## Vtable
Primary `CHwFullScreenRenderTarget::vftable{for IMILRenderTarget}` at 0x7FF4E17A1F0 (same slot layout as the other HW display targets; `Init` at +0x120 is `CHwFullScreenRenderTarget::Init` 0x7FF4E0FC678). Sub-object `CHwFullScreenRenderTarget::vftable{for IRenderTargetHWNDInternal}` at 0x7FF4E1766F0:

| Slot | Method |
|---|---|
| +00, +08 | `UpdatePresentProperties` (no-op) |
| +10 | `CHwDisplayRenderTarget::Present` (0x7FF4E0C2BF4) |
| +18 | `CopyFrontToBackBuffer(UINT count, RECT const *)` (0x7FF4E0C7318) |
| +20 | `CHwDisplayRenderTarget::InvalidateRect` |
| +28 | `CHwDisplayRenderTarget::ClearInvalidatedRects` |
| +30 | `CHwDisplayRenderTarget::CheckPresentationState` |
| +38 | `CDesktopFullScreenRenderTarget::GetInvalidRegions` stub |
| +40 | `CHwDisplayRenderTarget::GetBitmapSharedHandleInternal` |
| +48 | `CHwDisplayRenderTarget::AdvanceFrame` |
| +50 | `CHwDisplayRenderTarget::WaitForVBlank` |
| +58 | `GetLastPresentCount(UINT *)` (0x7FF4E0C36E4) |
| +60 | `GetPresentStatistics(DXGI_FRAME_STATISTICS *)` (0x7FF4E0B3FA8) |
| +68 | `IsPrimary()` (0x7FF4E110010) |
| +70 | `[thunk] CHwDisplayRenderTarget::ReadTexture` (adjustor 1392) |

## Methods

### 0x7FF4E0FC678 `Init(GUID const &, HWND, CDisplay const *display, flags)`
1. `m_isPrimary = (display->StateFlags & 4) != 0` (`CDisplay+0x70` is the `DISPLAY_DEVICE` state flags; see CDisplay).
2. `CHwDisplayRenderTarget::Init` (line 43 on error).
3. `Enter` the device; `CreateSwapChain(device, &desc, display, &sc)` (line 55 on error).
4. `CSwapChainBase::GetBackBuffer(sc, 0, &surface)` (line 57 on error); the surface's descriptor gives the size: `width = surface.+100`, `height = surface.+104` (the `CD3DSurface` size fields) are copied into the object size (`this[4]`, `this[5]`), and the rectangles are reset (`this[22..25]`).
5. `CBaseRenderTarget::Init` (line 68 on error). `Leave`.

### 0x7FF4E0C7318 `CopyFrontToBackBuffer(UINT count, RECT const *rects)` (IRenderTargetHWNDInternal +0x18)
1. `GetFrontBuffer(sc, &front)` (line 109 on error).
2. If the debug global `g_LockAndReadCopyOfSwapChainBuffers` is set, `CD3DDeviceLevel1::ReadTexture` on the front texture before and after.
3. For each of the `count` rectangles: `CD3DDeviceLevel1::CopySurfaceRect(device, front, &rect, back buffer, &point)` (the rectangle is both source and destination offset; the point is `rect.left/top`).
4. Releases the front reference. Returns the GetFrontBuffer status.

### 0x7FF4E0C36E4 `GetLastPresentCount(UINT *count)`
If the object's last error is negative, return it (`DoStackCapture(hr, 239)`). If `m_valid == 0` or no swap chain: `0x88980085` (line 243). Else `CSwapChainBase::GetLastPresentCount(sc, count)` (line 246). Then `TranslateDXGIorD3DErrorInContext(hr, 0, &x)`; if the result is `0x88980006` or `0x8898008D` it sets `m_valid = 0` and `m_lastError = result`.

### 0x7FF4E0B3FA8 `GetPresentStatistics(DXGI_FRAME_STATISTICS *stats)`
Same pattern: last error (line 213), no valid chain -> `0x88980085` (line 216), then `CSwapChainBase::GetFrameStatistics(sc, stats)` (sub-object +0x58 of the swap chain; line 219).

### 0x7FF4E110010 `IsPrimary()`
Returns `m_isPrimary`.

## Constants
| Value | Meaning |
|---|---|
| 1528 (0x5F8) | object size |
| 0x10 (desktop flag) | full screen, selects this class in `CHwDisplayRenderTarget::Create` |
| 4 (`DISPLAY_DEVICE` state) | `DISPLAY_DEVICE_PRIMARY_DEVICE` |
| 0x88980085 | "no valid swap chain" status (`WGXERR_*`, name not recovered) |
| 0x88980006 / 0x8898008D | DEVICE_LOST-class errors kept in `m_lastError` |
| 43, 55, 57, 68, 109, 213, 216, 219, 239, 243, 246 | stack-capture lines |
| `g_LockAndReadCopyOfSwapChainBuffers` | debug switch: read back swap-chain textures around the copy |

## Relationships
- Base: `CHwDisplayRenderTarget`. Created by `CHwDisplayRenderTarget::Create` (flag 0x10). Owned by `CDesktopFullScreenRenderTarget` (one per display, the desktop full-screen case).
- Uses: `CD3DDeviceLevel1` (`CreateSwapChain`, `CopySurfaceRect`, `ReadTexture`, `Enter/Leave`), `CSwapChainBase` (`GetBackBuffer`, `GetFrontBuffer`, `GetLastPresentCount`, `GetFrameStatistics`), `CDisplay` (`StateFlags`, rectangle).
- Used by: `CDesktopFullScreenRenderTarget::CheckPresentationStateInternal` (through the `IRenderTargetHWNDInternal` slots +0x30 and +0x60) and `InvalidateOccludedRTs`.

## Open questions
1. The `CreateSwapChain` call passes the `CDisplay` pointer (`a4`) as the 3rd argument. The device layer must use it to select the output for full-screen mode; confirm in `CD3DDeviceLevel1::CreateSwapChain` (other group).
2. `Init` derives the object size from the back-buffer surface (`surface+100/+104`). Confirm these are the `CD3DSurface` width and height fields.
3. `m_valid` is written from DEVICE_LOST-class results in `GetLastPresentCount` only; the writer in `Present` path is `CHwDisplayRenderTarget::Present` (sets `*(this+8) = 0` on those errors). Consistent, but the `0x88980085` value name is `(guess)`.

## OpenDWM: Desktop Duplication (`../../docs/win10-plan.md` §6, 2026-11-25)

Not in the original. After `CBaseRenderTarget::Init` succeeds, `Init` makes the display's output's duplication (`DesktopDuplication::Create(display->GetOutputNoRef())`, `src/platform/Duplication.h`) into `CHwDisplayRenderTarget::m_pDuplication`: on 10240 a duplication, elsewhere nullptr. Its own field `m_isPrimary` is at +0x5F8 in ours (the base grew by `m_pDuplication`).
