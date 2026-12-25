# CSwapChainBase

**Base:** `CD3DResource` (D3D resource base, see the D3D device docs) · **Implements:** the `CD3DResource` virtuals plus the swap-chain interface below (no COM interface of its own) · **Size:** 0xB8 bytes for the base part (desc at +0x50, surface array at +0x98); concrete classes add: `CStandardSwapChain` 0xC0 (192), `CDWMSwapChain` 0xE0 (224)
**Source:** export/classes/CSwapChainBase.c (10 functions)

## Purpose
Common part of dwmcore's swap chains. A swap chain is the back-buffer set that a `CHwDisplayRenderTarget` (window or full screen target) presents to the screen. The base keeps a copy of the `DXGI_SWAP_CHAIN_DESC` the swap chain was created with, an array of `CD3DSurface` wrappers for the back buffers (one per `BufferCount`), and gives uniform `Present`, `GetFrontBuffer`, `GetBackBuffer`, `GetFrameStatistics` and `GetLastPresentCount` entry points. Concrete classes wrap an `IDXGISwapChain` (`CStandardSwapChain`) or the DWM-private `IDXGISwapChainDWM` (`CDWMSwapChain`) and implement the abstract slots.

The swap chain is created by `CD3DDeviceLevel1` (device layer, other group) and stored at `CHwDisplayRenderTarget+0x580` (`*(rt+1408)`), which `CD3DDeviceLevel1::Present` takes as its swap-chain argument.

## Field layout
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00..+0x4F | `CD3DResource` | | base (vptr at +0x00 is replaced by `CSwapChainBase::vftable`) |
| +0x50 | `DXGI_SWAP_CHAIN_DESC` (72 bytes) | m_desc | copy of the desc passed to the ctor (`memcpy` from arg). Fields used: `BufferDesc.Width` +0x50, `Height` +0x54, `BufferCount` +0x78 (= `this[30]`), `OutputWindow` +0x80, `Windowed` +0x88, `SwapEffect` +0x8C (= `this[35]`) |
| +0x98 | `DynArrayImpl<0>` (0x20 bytes) | m_surfaces | `CD3DSurface *` array of the back buffers: data +0x98, inline +0xA0, inline capacity +0xA8, capacity +0xAC, count +0xB0 (`this[44]`) |

Note on the DXGI desc copy: it is at +0x50, so `desc.BufferCount` (desc+40) is at +0x78, `desc.SwapEffect` (desc+60) at +0x8C, `desc.OutputWindow` (desc+48) at +0x80, `desc.Windowed` (desc+56) at +0x88.

## Vtable
`CSwapChainBase::vftable` (0x7FF4E175A60):

| Slot | Method | Notes |
|---|---|---|
| +00 | `CMILRefCountBase::AddRef` (0x7FF4E0B103C) | |
| +08 | `CMILPoolResource::Release` (0x7FF4E0B4710) | pool-resource release |
| +10 | scalar deleting destructor (0x7FF4E157C70) | |
| +18 | `CD3DResource::IsValid` (0x7FF4E0BB4B0) | |
| +20 | `CMilMatrixCameraDuce::ShouldComputeClipPlanes` (0x7FF4E0B441C) | returns false (stub) |
| +28 | `ReleaseD3DResources` (0x7FF4E0FDA80) | calls `ReleaseD3DResourcesInternal`, releases the surfaces, `InvalidateRect(0,0,1)` |
| +30 | `UpdatePresentProperties` (0x7FF4E0B44CC) | no-op stub |
| +38 | `Init(CD3DResourceManager *)` (0x7FF4E0FCE14) | creates the surface wrappers |
| +40 | `GetBuffer(UINT, UINT *, ID3D10Texture2D **)` | pure here; `CStandardSwapChain` 0x7FF4E157E44, `CDWMSwapChain` 0x7FF4E0FCC88 |
| +48 | `PresentInternal(UINT sync, UINT flags)` | pure here; `CStandardSwapChain` 0x7FF4E0B3D10 (also used by `CDWMSwapChain`) |
| +50 | `ReleaseD3DResourcesInternal()` | `CStandardSwapChain` 0x7FF4E0FDAFC |
| +58 | `GetFrameStatisticsInternal(DXGI_FRAME_STATISTICS *)` | `CStandardSwapChain` 0x7FF4E157F00, `CDWMSwapChain` 0x7FF4E0B3ED8 |
| +60 | `GetLastPresentCountInternal(UINT *)` | `CStandardSwapChain` 0x7FF4E157F18, `CDWMSwapChain` 0x7FF4E0C3304 |
| +68 | `SetDirtyRects(const RECT *, UINT)` | OpenDWM's: the frame's changed rectangles before its present; a no-op here; `CDWMOffScreenSwapChain` keeps them, and so does `CDWMSwapChain` for an indirect display on 19041-19045 |
| +70 | `WaitForVBlank()` | OpenDWM's: the chain's own vertical blank; `S_FALSE` here (the output's counts), `CDWMOffScreenSwapChain` waits on rdsdwmdr's tick |

Slots +40..+60 are the interface that each concrete swap chain fills. `CSwapChainBase`'s own methods call them through the vtable.

## Methods

### 0x7FF4E0FD094 `CSwapChainBase(DXGI_SWAP_CHAIN_DESC &desc)`
`CD3DResource::CD3DResource`; vptr; copies 72 bytes of `desc` to +0x50; empty surface array (`DynArrayImpl<0>(this+0x98, NULL, 0)`).

### 0x7FF4E0FDBB4 `~CSwapChainBase(void)`
Sets the vptr, releases every surface in m_surfaces, `DynArrayImpl<1>::~`, `CD3DResource::~CD3DResource`.

### 0x7FF4E0FCE14 `Init(CD3DResourceManager *mgr)`
1. `CD3DResource::Init(this, mgr, 0)`.
2. For `i = 0 .. BufferCount-1`: `GetBuffer(i, &usage, &tex)` (the virtual at this vtable slot +0x40; failure line 86 = 0x56), `CD3DSurface::Create(mgr, tex, &usage, 0, &surface)` (failure line 92 = 0x5C), append to m_surfaces (`AddMultipleAndSet` overflow lines 176/187; failure line 94 = 0x5E). Release `tex`.
3. On error: release the partially filled objects and return the HRESULT.

### 0x7FF4E0B3CFC `CheckPresentState(void)`
`PresentInternal(0, 1)`: `DXGI_PRESENT_TEST` (flag 1, sync 0). Returns the DXGI result (used to test whether the swap chain can present without presenting).

### 0x7FF4E0C2F24 `Present(UINT syncInterval, UINT flags)`
`PresentInternal(sync, flags)` (vtable slot +48). The swap-chain present itself is done by the concrete class.

### 0x7FF4E0B3FF0 `GetFrameStatistics(DXGI_FRAME_STATISTICS *)`
`GetFrameStatisticsInternal` (slot +58).

### 0x7FF4E0C3770 `GetLastPresentCount(UINT *)`
`GetLastPresentCountInternal` (slot +60); error line 287 (0x11F) on failure.

### 0x7FF4E0C73E8 `GetFrontBuffer(CD3DSurface **out)`
Returns `m_surfaces[count-1]` (AddRef'd): the most recently presented back buffer.

### 0x7FF4E0FCC48 `GetBackBuffer(UINT index, CD3DSurface **out)` (const)
`n = count`; if `m_swapEffect == 1` (SEQUENTIAL) `n--`. If `n != 0` returns `m_surfaces[0]` (AddRef'd), ignoring `index`. Otherwise `E_INVALIDARG` (0x80070057, line 176 = 0xB0).

### 0x7FF4E0FDA80 `ReleaseD3DResources(void)`
`ReleaseD3DResourcesInternal()` (slot +50); then for each surface: `Release()` and clear the entry; then `InvalidateRect(NULL, NULL, TRUE)` (the call with a null handle, no effect on a window).

## Constants
| Value | Meaning |
|---|---|
| 1 (`DXGI_PRESENT_TEST`) | `CheckPresentState` |
| 72 (0x48) | `DXGI_SWAP_CHAIN_DESC` size |
| 0x80070057 | `E_INVALIDARG` (GetBackBuffer with no surfaces) |
| 1 (SwapEffect) | `DXGI_SWAP_EFFECT_SEQUENTIAL` (GetBackBuffer index adjust) |
| Stack-capture lines | 86, 92, 94, 176, 187, 287 (0x11F), 0xB0 (176) |

## Relationships
- Base: `CD3DResource`. Subclasses: `CStandardSwapChain` (IDXGISwapChain), `CDWMSwapChain` (IDXGISwapChainDWM).
- Owned by: `CHwDisplayRenderTarget` (+0x580) and the window/desktop targets (`CDesktopHWNDRenderTarget` and others through the display RT).
- Surfaces are `CD3DSurface` (D3D device layer); `CD3DSurface::Create` wraps each back-buffer texture.
- Used by `CD3DDeviceLevel1::Present`, `CD3DDeviceLevel1::CheckDeviceState`, `CHwDisplayRenderTarget::CheckPresentationState`, `CDesktopFullScreenRenderTarget`.

## Open questions
1. `m_desc` field offsets for `OutputWindow`, `Windowed` and the `BufferDesc` values inside the base copy: only the three fields named above were confirmed by use; re-check against `DXGI_SWAP_CHAIN_DESC` layout in a consumer like `CDisplay::CalcSwapChainParameters`.
2. `GetBackBuffer` ignores the `index` argument in this binary (always returns `m_surfaces[0]`): confirm with the caller (`CD3DDeviceLevel1`).
3. `ReleaseD3DResources` calls `InvalidateRect(NULL, NULL, TRUE)`: the first argument is a null handle; check whether this is `CD3DResource::InvalidateRect` (internal) or `USER32!InvalidateRect` (no effect).

## Re-implementation (layer 8)

Authoritative over the first-pass text above.

The concrete chain interface is declared here as `m_pSwapChainObject` (+0xB8) because the 16-byte alignment of the SLIST base makes current MSVC end this class at 0xC0, where the original put the derived field in the tail padding. Size 0xC0.
