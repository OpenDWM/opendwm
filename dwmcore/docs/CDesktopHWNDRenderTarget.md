# CDesktopHWNDRenderTarget

**Base:** `CDesktopRenderTarget` (-> `CMetaRenderTarget`) · **Implements:** `IMILRenderTargetHWND` (sub-object at +0x40 of the desktop object, vtable 0x7FF4E178450), `IMILRenderTarget` and `IMILRenderTargetHWND` through the desktop base · **Size:** 160 bytes (`CDesktopHWNDRenderTarget::operator new(160)` in `CDesktopRenderTarget::Create`)
**Source:** export/classes/CDesktopHWNDRenderTarget.c (9 functions). Summary depth for `GetInvalidRegions` (175 lines), `SetPosition` (151 lines) and `ResizeSubRT` (72 lines): the rules are listed; per-branch arithmetic is an open question.

## Purpose
The **windowed desktop render target**: the desktop composed into one layered or normal window (the HWND, typically the desktop-sized window that dwmcore manages for windowed presentation). It fans out to the per-display `CHwDisplayRenderTarget`s like the base desktop, and adds:
- **position and size**: `SetPosition(MilRectF)` snaps the rectangle to 1/16 pixel and rounds it to whole pixels, then resizes the children (`ResizeSubRT`) and the swap chains (`CHwHWNDRenderTarget::Resize`);
- **window properties**: `UpdatePresentProperties` applies the window's opacity and colour key with `SetLayeredWindowAttributes` (single-display case), so the window can be translucent or colour-keyed;
- **invalid regions**: `GetInvalidRegions` reports the parts of the window that must be repainted (the window's dirty rectangles, from the children's invalid lists);
- **present status**: `Present` (a wrapper over `CDesktopRenderTarget::Present`) turns device-lost codes into an empty position (`SetPosition(sc_rcEmpty)`) and a fatal code for the layered-window failure.

Created by `CDesktopRenderTarget::Create` when the desktop flags do not include full screen (`0x10`) and by `CMILFactory::CreateDesktopRenderTarget` for the window case (the `CSlaveHWndRenderTarget` owner, see that doc).

## Field layout (desktop object offsets; the sub-object is at +0x40, the fields below are read through `this` = sub-object)
| Offset (sub-object view) | Object offset | Type | Name | Notes |
|---|---|---|---|---|
| +0x08 | +0x48 | `HWND` | m_hwnd | the window (`UpdatePresentProperties` passes it to `SetLayeredWindowAttributes`) |
| +0x10..+0x1F | +0x50..+0x5F | `RECT`-like (MilRect) | m_position | window rectangle; `SetPosition` compares it with the snapped new value (`IsEquivalentTo(this+0x28)` (object +0x68)) `(guess: the stored snapped rect at +0x28)` |
| +0x20 | +0x60 | `DWORD` | m_flags | MilRTInitialization flags of the desktop |
| +0x24 | +0x64 | `DWORD` | m_state | 4 = display lost; the `Present` path sets it to 4 on device-lost codes (see CDesktopRenderTarget) |
| +0x40 | +0x80 | `DWORD` | m_layerCount (`this[16]`) | 1 = single display (layered-window attributes apply); other values use the per-display loop |
| +0x50 | +0x90 | `DWORD` | m_transparencyFlags | `TMILFlags<MilTransparency>` written by `UpdatePresentProperties` (`this[20]`) |
| +0x54 | +0x94 | `BYTE` | m_alpha | `round(clamp(opacity) * 255)` (computed as `(v*255 + 6291456.25)` bits) |
| +0x58 | +0x98 | `DWORD` | m_colorKey (`this+88`) | `Convert_MilColorF_scRGB_To_Premultiplied_MilColorB_sRGB` of the colour, packed as 0x00RRGGBB |

The `this-8`/`this-3` entry access of the desktop base is unchanged here (display count and entries at object +0x20/+0x28).

## Vtable
`CDesktopHWNDRenderTarget::vftable{for IMILRenderTargetHWND}` at 0x7FF4E178450 (sub-object adjustor 64): QI, AddRef, Release (desktop thunks), GetPixelFormat, HasPremultipliedAlpha, `CUnknownNoRefWrapper` AddRef, GetColorSpace, GetCustomColorSpaceInfo, GetBounds, Clear, Begin3D, End3D, then the HWND-specific slots: `SetPosition` (+0x60, 0x7FF4E160F48), `GetInvalidRegions` (+0x68, 0x7FF4E16124C), `UpdatePresentProperties(TMILFlags<Transparency>, float, D3DCOLORVALUE const &)` (+0x70, 0x7FF4E161628), `Present(RECT const *)` (+0x78, 0x7FF4E161778), `TryReleaseNonResidentVideoMemoryResources` / `DestroyReleasedVideoMemoryResources` (desktop), `GetInvalidRegions` (+0x90, the full-screen stub), `Invalidate` (desktop), `CheckPresentationState` (+0xA0, 0x7FF4E1617F0), `GetBitmapSharedHandle` (desktop), `GetIntersectionWithDisplay` (+0xB0, 0x7FF4E161574), `WaitForVBlank`, `AdvanceFrame`, `GetNumQueuedPresents`, `GetLastPresentCount`, `GetPresentStatistics`, `GetNumberOfDisplays`, `KeepOnlyFullValidRealizations` (desktop).

## Methods

### 0x7FF4E160D4C `CDesktopHWNDRenderTarget(UINT count, CDisplaySet *set, MilWindowLayerType::Enum layer)` and 0x7FF4E160BD8 `EditMetaData()` (93 lines)
Constructor: `CDesktopRenderTarget(metaData, count, set)`; stores the layer type (window z-order). `EditMetaData` lets the caller edit the per-display entries (under the desktop's lock): it calls `CDisplaySet::Display` for each entry and updates the entry rectangles.

### 0x7FF4E160E00 `ResizeSubRT(UINT width, UINT height, UINT flags)` (72 lines)
For every active display child: `child->Resize(width_i, height_i)` (IRenderTargetHWNDInternal +0x38; `CHwHWNDRenderTarget::Resize`), where the size of each child is the part of the window that lies on its display (from the entry rectangles). The first error is returned.

### 0x7FF4E160F48 `SetPosition(MilRectF const *rect)` (151 lines)
1. If the state is 4 (`m_state == 4`, display lost): `DoStackCapture(0x88980006, 405)` and the rectangle is treated as empty.
2. Otherwise the rectangle is snapped: `x_px = (floor(16*x + 0.5) + 7) >> 4` for left/top and the same for right/bottom (so the window covers whole pixels at 1/16 precision), giving an integer rectangle.
3. If it equals the stored rectangle: nothing changes (`IsEquivalentTo`).
4. Otherwise the size change is computed (`w = R - L`, `h = B - T` compared with the old size); when the size changed, `ResizeSubRT` is called for the children (`ResizeSubRT(w, h, flags)`) and the stored rectangle is updated; the entries' offsets are recomputed (`CDisplaySet::Display` for each entry).

### 0x7FF4E16124C `GetInvalidRegions(MilRectF const * *regions, UINT *count)` (175 lines)
Collects the invalid rectangles of every active child (`child->GetInvalidRegions`, IRenderTargetHWNDInternal +0x18/+0x38 forwarding), offsets them by the entry origin, and returns them as an array of `MilRectF` (the window's dirty list). The internal buffer is owned by the desktop.

### 0x7FF4E161574 `GetIntersectionWithDisplay(UINT display, RECT *out)` (43 lines)
`out = window rectangle ∩ display rectangle` (for the child with index `display`); used by the composition to decide which part of a window is on which monitor.

### 0x7FF4E161628 `UpdatePresentProperties(TMILFlags<MilTransparency> flags, float opacity, D3DCOLORVALUE const &colour)` (78 lines)
1. Stores the flags (`m_transparencyFlags`), the alpha (`round(clamp(opacity,0,1)*255)`), and the colour key (`colour` converted with `Convert_MilColorF_scRGB_To_Premultiplied_MilColorB_sRGB` and packed `0x00RRGGBB`).
2. Single-display case (`m_layerCount == 1`): `SetLayeredWindowAttributes(hwnd, colourKey, alpha, bits)` with `bits = 2 (LWA_ALPHA)` when flag bit 1 is set and `1 (LWA_COLORKEY)` when flag bit 2 is set. Failure: `hr = 0x80070000 | GetLastError()` (or `WGXERR_WIN32ERROR` 0x88980003 `-2003304445` when the Win32 error is 0) with `DoStackCapture(hr, 896)`.
3. Multi-display case: forwards `UpdatePresentProperties` to each child (IRenderTargetHWNDInternal +0x00 on the `CHwHWNDRenderTarget` children, which is a no-op).

### 0x7FF4E161778 `Present(RECT const *dirty)`
Calls `CDesktopRenderTarget::Present(dirty)`; on `0x88980006`/`0x8898008D` calls `SetPosition(&sc_rcEmpty)` (vtable +0x60) so the window is emptied until the display state recovers; on `-2147023434` (0x800705B6, a Win32 window error) sets `m_state = 0x80000003` (fatal). The error is returned after `DoStackCapture(hr, 952)`/`(hr, 982)`.

### 0x7FF4E1617F0 `CheckPresentationState()`
Returns `0x80004001` (E_NOTIMPL): the HWND target does not need a presentation-state check (the full-screen target has one).

## Constants
| Value | Meaning |
|---|---|
| 160 | object size |
| 1/16 | snapping unit for `SetPosition` |
| 0x88980006 | display lost: `SetPosition` empty (and `m_state = 4`) |
| 0x800705B6 | Win32 window error: fatal state `0x80000003` |
| 0x80000003 | fatal state written to `m_state` |
| 0x80070000 | HRESULT_FROM_WIN32 base |
| 0x88980003 (`WGXERR_WIN32ERROR`) | Win32 failure with no code (name from udwm `Globals.h`) |
| LWA_ALPHA (2), LWA_COLORKEY (1) | `SetLayeredWindowAttributes` flags |
| 405, 896, 952, 982 | stack-capture lines |

## Relationships
- Base: `CDesktopRenderTarget`. Created by `CDesktopRenderTarget::Create`. Owned by the window target (`CSlaveHWndRenderTarget`, `m_pDesktopRT`).
- Uses: `CHwHWNDRenderTarget` children (`Resize`, `Present`, `GetInvalidRegions`), `CDisplaySet::Display`, USER32 `SetLayeredWindowAttributes`, `GetLastError`, `SetLastError`, `GetIntersectionWithDisplay`.
- Commands: `MILCMD 66` creates it (via the window target), `MILCMD 67/69/70/71` configure the window (see docs/dwmcore.md).

## Open questions
1. The field layout (+0x10 rectangle, +0x28 stored rectangle) and the `this[16]`/`this[20]` indices are read from the sub-object view; confirm with `CDesktopHWNDRenderTarget::SetPosition` (151 lines) and `CDesktopRenderTarget::Init`.
2. `SetPosition` rounding (`(floor(16*v + 0.5) + 7) >> 4`): this is ceil-to-pixel of the 1/16 snapped coordinate. Confirm the right edge uses the same expression (the listing shows the same form for R and B).
3. `GetInvalidRegions` (175 lines): the coalescing of child rectangles is not analysed here.
4. `ResizeSubRT` flags argument is passed to the children unchanged (`(guess)`).
