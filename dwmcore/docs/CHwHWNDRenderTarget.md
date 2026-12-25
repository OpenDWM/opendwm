# CHwHWNDRenderTarget

**Base:** `CHwDisplayRenderTarget` (-> `CHwSurfaceRenderTarget` -> `CBaseSurfaceRenderTarget` -> `CBaseRenderTarget`) · **Implements:** `IMILRenderTarget` (primary, vptr at +0), `IRenderTargetCreator` (+0x08), `IRenderTargetHWNDInternal` (sub-object at +0x570), the `CMILCOMBase` sub-object at +0x538 · **Size:** 1528 bytes (0x5F8), allocated by `CHwDisplayRenderTarget::Create` from the process heap
**Source:** export/classes/CHwHWNDRenderTarget.c (5 functions)

## Purpose
The **windowed** per-display render target: a `CHwDisplayRenderTarget` that presents into a window (the HWND of the desktop window, `CDesktopHWNDRenderTarget`) through a DXGI swap chain whose back buffers are created at the window's size. `CHwDisplayRenderTarget::Create` builds it when the display RT is not full screen (`flags & 0x10 == 0`). Its job beyond the base class is the swap chain lifecycle: create the chain at a size (`UpdateFlippingChain`), keep the front buffer surface for presentation, and report resize/present errors.

Compared with `CHwFullScreenRenderTarget` it has no exclusive mode and its `UpdatePresentProperties` (IRenderTargetHWNDInternal +0x00/+0x08) is a no-op (transparency and alpha for layered windows are done by the window, not here).

## Field layout
Offsets are object offsets. The sub-object `IRenderTargetHWNDInternal` is at +0x570, so methods that run on it see `this - 0x570` in the object.

| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x000..+0x56F | `CHwSurfaceRenderTarget` + `CHwDisplayRenderTarget` fields | | see CHwSurfaceRenderTarget and CHwDisplayRenderTarget |
| +0x568 | `CD3DSurface *` | m_pSurface | the front buffer of the swap chain (`GetFrontBuffer`, set by `UpdateFlippingChain`); released there on the next call |
| +0x580 | `CSwapChainBase *` | m_pSwapChain | created by `CD3DDeviceLevel1::CreateSwapChain(device, &desc, 0, &sc)`; released by `UpdateFlippingChain` |
| +0x588 | `DXGI_SWAP_CHAIN_DESC` (72 bytes) | m_desc | copied in `CHwDisplayRenderTarget` ctor; `BufferDesc.Width` at +0x588, `Height` at +0x58C are written by `UpdateFlippingChain` |
| +0x5D0 | `BYTE` | m_premultiplied | `HasPremultipliedAlpha` |
| +0x5E0 | `HWND` | m_hwnd | written by `CHwDisplayRenderTarget::Init` (argument 2 of the display Init) |
| +0x5E8 | `DWORD` | m_flags | `MilRTInitialization` flags written by `CHwDisplayRenderTarget::Init` |
| +0x5DC | `DWORD` | m_lastError | `UpdateFlippingChain` stores DEVICE_LOST-class errors here (`0x88980006`, `0x8898008D`) |
| +0x5F0 | `DWORD` | m_layerType | constructor argument 8 (`MilWindowLayerType::Enum`) |

Sub-object `IRenderTargetHWNDInternal` (+0x570): `+0x578` = valid flag (1 after a successful create), `+0x580` = swap chain, `+0x5DC` = last error (the same fields as above, viewed from the sub-object).

## Vtable
Primary `CHwHWNDRenderTarget::vftable{for IMILRenderTarget}` at 0x7FF4E17A320 (same slot layout as the other HW display targets; `Init` at +0x120 is `CHwHWNDRenderTarget::Init` 0x7FF4E174374). Sub-object `CHwHWNDRenderTarget::vftable{for IRenderTargetHWNDInternal}` at 0x7FF4E176670:

| Slot | Method |
|---|---|
| +00, +08 | `UpdatePresentProperties` (no-op, 0x7FF4E0B44CC) |
| +10 | `CHwDisplayRenderTarget::Present` (0x7FF4E0C2BF4) |
| +18 | `CDesktopFullScreenRenderTarget::GetInvalidRegions` stub (returns 0x88980085-class code) |
| +20 | `CHwDisplayRenderTarget::InvalidateRect` |
| +28 | `CHwDisplayRenderTarget::ClearInvalidatedRects` |
| +30 | `CHwDisplayRenderTarget::CheckPresentationState` |
| +38 | `CHwHWNDRenderTarget::Resize(UINT w, UINT h)` (0x7FF4E1743E0) |
| +40 | `CHwDisplayRenderTarget::GetBitmapSharedHandleInternal` |
| +48 | `CHwDisplayRenderTarget::AdvanceFrame` |
| +50 | `CHwDisplayRenderTarget::WaitForVBlank` |
| +58, +60 | `CDesktopFullScreenRenderTarget::GetInvalidRegions` stub (no-op) |
| +68 | `CFillTessellator::SendGeometryModifiers` stub (no-op) |
| +70 | `[thunk] CHwDisplayRenderTarget::ReadTexture` (adjustor 1392) |

## Methods

### 0x7FF4E174300 `CHwHWNDRenderTarget(CD3DDeviceLevel1 *, DXGI_SWAP_CHAIN_DESC const *, bool alpha, ColorSpace, UINT qa, DisplayId, MilWindowLayerType::Enum)`
Calls the `CHwDisplayRenderTarget` constructor, then sets the vptrs (primary `CHwHWNDRenderTarget{IMILRenderTarget}`, sub-object `CHwHWNDRenderTarget{IRenderTargetHWNDInternal}`, creator `CHwTextureRenderTarget{IRenderTargetCreator}`, CMILCOMBase `CHwFullScreenRenderTarget{CHwSurfaceRenderTarget}` (the same surface vtable is shared by the three display classes)) and stores the layer type at +0x5F0.

### 0x7FF4E174374 `Init(GUID const &, HWND, CDisplay const *, flags)`
1. `CHwDisplayRenderTarget::Init` (stores the HWND/flags, error line 91).
2. `UpdateFlippingChain(0, 0)`: no size yet, so this only releases any old chain (line 97 on error).
3. `CBaseRenderTarget::Init` (sets the colour-space cutoff and the rectangles, line 100).

### 0x7FF4E1743E0 `Resize(UINT width, UINT height)` (IRenderTargetHWNDInternal +0x38)
Under the device lock (`CD3DDeviceLevel1::Enter`): `UpdateFlippingChain(width, height)`; error line 213 (0xD5).

### 0x7FF4E174458 `UpdateFlippingChain(UINT width, UINT height)` (private)
1. Release the back buffer (+0x568) and the swap chain (+0x580) if they exist.
2. If `width == 0` or `height == 0`: `valid = 0` (+0x578), return S_OK.
3. Store `width`/`height` into `desc.BufferDesc.Width/Height` (+0x588/+0x58C) and into the object's size (`this[4]`, `this[5]` = +0x10/+0x14 of the object: the `CBaseRenderTarget` size).
4. `CD3DDeviceLevel1::CreateSwapChain(device, &desc, 0, &sc)` (error line 274).
5. `sc->GetFrontBuffer(&back buffer)` (`CSwapChainBase::GetFrontBuffer`, line 288).
6. Clear the invalid rectangles (sub-object vtable +0x28 = `ClearInvalidatedRects`).
7. On success `valid = 1`; on `0x88980006` / `0x8898008D` store the code in `m_lastError` and set `valid = 0`.

## Constants
| Value | Meaning |
|---|---|
| 1528 (0x5F8) | object size |
| 0x88980006 / 0x8898008D | DEVICE_LOST-class errors; recorded in `m_lastError` |
| 91, 97, 100, 213, 274, 288 | stack-capture lines (Init, Resize, UpdateFlippingChain) |

## Relationships
- Base: `CHwDisplayRenderTarget` (see that doc).
- Created by: `CHwDisplayRenderTarget::Create` (windowed path), owned by `CDesktopHWNDRenderTarget` as one entry of the per-display array.
- Uses: `CD3DDeviceLevel1` (`CreateSwapChain`, `Enter`/`Leave`, `CopySurfaceRect`), `CSwapChainBase` (`GetFrontBuffer`, `Present`), `CDesktopHWNDRenderTarget::SetPosition` drives `Resize`.

## Open questions
1. The `CreateSwapChain` 3rd argument is 0 here, while the full-screen path passes the display; confirm what NULL means in `CD3DDeviceLevel1::CreateSwapChain` (device layer).
2. The stored `width/height` in `UpdateFlippingChain` write `this[4]`/`this[5]` of the sub-object (object +0x10/+0x14); verify that these are the `CBaseRenderTarget` size fields.
3. `m_layerType` (+0x5F0) use: read by `CDesktopHWNDRenderTarget` (the window layer order); not traced in this pass.
