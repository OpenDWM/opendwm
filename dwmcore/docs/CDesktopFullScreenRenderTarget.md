# CDesktopFullScreenRenderTarget

**Base:** `CDesktopRenderTarget` (-> `CMetaRenderTarget`) · **Implements:** `IMILRenderTargetHWND` (sub-object +0x40, vtable 0x7FF4E178360), `IMILRenderTarget` (through the base), `IRenderTargetCreator` (0x7FF4E17EE50), and a full-screen sub-object at +0x80 (vtable 0x7FF4E1781C0, adjustor 128) · **Size:** 136 bytes (`CDesktopFullScreenRenderTarget::operator new(136)` in `CDesktopRenderTarget::Create`)
**Source:** export/classes/CDesktopFullScreenRenderTarget.c (11 functions). Summary depth for `CopyFrontToBackBuffer` (110 lines) and `EditMetaData`.

## Purpose
The **exclusive full-screen desktop**: the desktop when a full-screen application or the full-screen DWM mode owns the displays. It is the same fan-out as the base desktop (one `CHwFullScreenRenderTarget` per display, see that doc), with the full-screen specifics:
- **occlusion tracking** per display: a display whose swap chain reports `DXGI_STATUS_OCCLUDED` (0x087A0001) is marked occluded, and the window content of that display is invalidated when it becomes visible again (`CheckPresentationStateInternal`, `InvalidateOccludedRTs`);
- **copy to back buffer**: `CopyFrontToBackBuffer` copies the rectangles of the front buffer into the back buffer of each display (used to keep the back buffer valid after a mode change or occlusion);
- **resource release on display change**: `ReleaseResourcesForDisplayChange` tells every display target to drop its released video memory.

Created by `CDesktopRenderTarget::Create` when the desktop flags include `0x10`.

## Field layout
The base desktop layout applies (see CDesktopRenderTarget: display count at object +0x20, entries at +0x28, IMILRenderTargetHWND at +0x40). The full-screen sub-object at +0x80 holds the occlusion callbacks; the constructor is `CDesktopFullScreenRenderTarget(UINT count, CDisplaySet *set)`.

Display entry flags used here (entry layout as in CDesktopRenderTarget):
| Entry offset | Name | Notes |
|---|---|---|
| +0x08 | active | only active entries take part |
| +0x09 | occluded | 1 after a `DXGI_STATUS_OCCLUDED` present or check; cleared when the display is presentable again |
| +0x24 | display rectangle (16 bytes) | invalidation rectangle for the occlusion repaint |

## Vtable
- `CDesktopFullScreenRenderTarget::vftable{for IMILRenderTargetHWND}` at 0x7FF4E178360 (adjustor 64): the base desktop slots, with these full-screen entries: `GetInvalidRegions` (+0x60, +0x68, +0x70, +0x90 slots: the stub `CDesktopFullScreenRenderTarget::GetInvalidRegions` 0x7FF4E1742F4), `CopyFrontToBackBuffer(UINT, RECT const *)` (+0x90, 0x7FF4E0C7160), `CheckPresentationState()` (+0xA0, 0x7FF4E160BC4), `GetIntersectionWithDisplay(UINT, RECT *)` (+0xB0, 0x7FF4E160B8C).
- `CDesktopFullScreenRenderTarget::vftable` at 0x7FF4E1781C0 (sub-object +0x80, adjustor 128): QI, AddRef, Release (thunks), `CheckPresentationState(CSlaveHWndRenderTarget *)` (+0x18, 0x7FF4E0B3BC8), `ReleaseResourcesForDisplayChange()` (+0x20, 0x7FF4E0FDC58), `InvalidateOccludedRTs(CSlaveHWndRenderTarget *)` (+0x28, 0x7FF4E0F7068).
- `CDesktopFullScreenRenderTarget::vftable{for CMILCOMBase}` at 0x7FF4E177F58: QI, AddRef, Release, deleting destructor (0x7FF4E0FDE48), `HrFindInterface` (desktop, 0x7FF4E0B58E4), `EditMetaData()` (+0x28, 0x7FF4E0FCD60).
- `CDesktopFullScreenRenderTarget::vftable{for IRenderTargetCreator}` at 0x7FF4E17EE50 (the desktop `CreateRenderTargetBitmap`, 0x7FF4E0EDA60).

## Methods

### 0x7FF4E0FD460 `CDesktopFullScreenRenderTarget(UINT count, CDisplaySet *set)`
Calls `CDesktopRenderTarget(metaData, count, set)` and installs the full-screen vtables.

### 0x7FF4E0B3BC8 `CheckPresentationState(CSlaveHWndRenderTarget *window)` and 0x7FF4E0B3BD4 `CheckPresentationStateInternal(CSlaveHWndRenderTarget *window)` (78 lines)
For each active display `d`, in order:
1. `status = d.child->CheckPresentationState()` (IRenderTargetHWNDInternal +0x30, `CHwDisplayRenderTarget::CheckPresentationState`: `CD3DDeviceLevel1::CheckDeviceState(device, swapChain)`). An error stops the loop (`DoStackCapture(hr, 349)`).
2. `status == DXGI_STATUS_OCCLUDED` (0x087A0001): `occluded++` and `d.occluded = 1`.
3. `status == 0x087A0009` (`DXGI_STATUS_...`, the mode-change status, name `(guess)`): when a window is given, `window->InvalidateRect(d.rect)` (CSlaveHWndRenderTarget +0x88).
4. Otherwise (OK): if `d.occluded` was set, clear it and, when a window is given, `window->InvalidateRect(d.rect)` (the display came back, repaint it).
Returns the occluded count (for `status == OCCLUDED` the function returns `0x087A0001` when no other error occurred).

### 0x7FF4E160BC4 `CheckPresentationState()` (no window)
Calls `CheckPresentationStateInternal(NULL)`: same status logic, without the repaint.

### 0x7FF4E0F7068 `InvalidateOccludedRTs(CSlaveHWndRenderTarget *window)` (44 lines)
Result starts at `0x087A0001`. For each active display: if `d.occluded` is set, `window->InvalidateRect(d.rect)`; otherwise the result is set to S_OK (0). Returns the result: `OCCLUDED` only when every display is still occluded (the window shows nothing yet).

### 0x7FF4E0FDC58 `ReleaseResourcesForDisplayChange()` (29 lines)
For each active display: `child->ReleaseResourcesForDisplayChange()` (IRenderTargetHWNDInternal +0x20 on `CHwDisplayRenderTarget`: `CD3DDeviceLevel1::DestroyReleasedVideoMemoryResources` and the device-state reset). Errors are not propagated.

### 0x7FF4E0C7160 `CopyFrontToBackBuffer(UINT count, RECT const *rects)` (110 lines)
For each active display (`child->CopyFrontToBackBuffer(count, rects)`, IRenderTargetHWNDInternal +0x18, `CHwFullScreenRenderTarget::CopyFrontToBackBuffer` 0x7FF4E0C7318): the rectangles are copied from the front buffer to the back buffer (`CD3DDeviceLevel1::CopySurfaceRect`) and the first error is returned.

### 0x7FF4E1742F4 `GetInvalidRegions(MilRectF const **, UINT *)` (stub)
Returns `0x88980085` (`WGXERR_*`, "not supported on the full-screen target"); the windowed desktop's version (0x7FF4E16124C) is the real one.

### 0x7FF4E160B8C `GetIntersectionWithDisplay(UINT display, RECT *out)` (10 lines)
`out = display rectangle` of the given entry (full screen covers the display).

### 0x7FF4E0FCD60 `EditMetaData()` (28 lines)
Returns 0. Entry editing is a no-op for the full-screen target (the entries are fixed to the displays).

## Constants
| Value | Meaning |
|---|---|
| 136 | object size |
| 0x087A0001 | `DXGI_STATUS_OCCLUDED` (occluded display; combined result of `InvalidateOccludedRTs`) |
| 0x087A0009 | a second DXGI status code (mode change, name `(guess)`) |
| 0x88980085 | "not supported" returned by the `GetInvalidRegions` stub |
| 349 | stack-capture line in `CheckPresentationStateInternal` |

## Relationships
- Base: `CDesktopRenderTarget`. Children: `CHwFullScreenRenderTarget` per display (see that doc).
- Called by: `CSlaveHWndRenderTarget::InvalidateOccludedRTs` (window side), `CRenderTargetManager` (display change), `CComposition` (presentation state checks).
- Uses: `CSlaveHWndRenderTarget::InvalidateRect` (repaint), `CD3DDeviceLevel1::CheckDeviceState`, `CopySurfaceRect`.

## Open questions
1. The second status 0x087A0009 (name and meaning): confirm from the DXGI header of the device layer's `Present` results.
2. `CopyFrontToBackBuffer`'s rectangle handling (110 lines): the loop copies each rectangle from the front to the back buffer; the exact offset rule between the window and display coordinates needs the listing.
3. The occlusion flag +0x09 is written by this class only; the reset path is `CheckPresentationStateInternal` step 4.
