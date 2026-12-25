# CDWMSwapChain

**Base:** `CSwapChainBase` (-> `CD3DResource`) · **Implements:** the swap-chain slots of `CSwapChainBase`, backed by the DWM-private `IDXGISwapChainDWM` · **Size:** 0xE0 (224) bytes (allocated from the process heap in `Create`)
**Source:** export/classes/CDWMSwapChain.c (6 functions)

## Purpose
Swap chain for the DWM path: wraps the `IDXGISwapChainDWM` that the DWM-specific DXGI factory (`CDXGIEnumeration::m_pFactoryDWM`) creates for windows that are composed by dwmcore. Compared with `CStandardSwapChain` it stores the adapter LUID and three creation-time values from the DWM creation call, and its buffer and statistics calls use the DWM interface's vtable layout. `Present` and `ReleaseD3DResourcesInternal` are inherited from `CStandardSwapChain` (same slot, same DXGI present call).

## Field layout
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00..+0xB7 | `CSwapChainBase` | | see CSwapChainBase |
| +0xB8 | `IDXGISwapChainDWM *` | m_pSwapChain | AddRef'd in the ctor, released in `ReleaseD3DResourcesInternal` and the destructor |
| +0xC0 | `LUID` (8 bytes) | m_adapterLuid | `_LUID` argument of `Create`; the adapter the swap chain belongs to |
| +0xC8 | `DWORD` | m_arg5 | ctor argument 5 (`uint`); purpose not confirmed `(guess: buffer or present-queue depth)` |
| +0xCC | `DWORD` | m_arg6 | ctor argument 6 (`ulong`) `(guess)` |
| +0xD0 | `DWORD` | m_arg7 | ctor argument 7 (`ulong`) `(guess)` |

`Create` receives eight arguments: manager, DWM swap chain, `uint`, out pointer, LUID, and three more integers (`a6`, `a7`, `a8`); the constructor receives `(sc, desc, LUID, a5, a6, a7)`. The mapping of the last one is not confirmed (it is not stored).

## Vtable
`CDWMSwapChain::vftable` (0x7FF4E175B40):

| Slot | Method | Address |
|---|---|---|
| +00 | `CMILRefCountBase::AddRef` | 0x7FF4E0B103C |
| +08 | `CMILPoolResource::Release` | 0x7FF4E0B4710 |
| +10 | scalar deleting destructor | 0x7FF4E0FDB40 |
| +18 | `CD3DResource::IsValid` | 0x7FF4E0BB4B0 |
| +20 | `ShouldComputeClipPlanes` (false) | 0x7FF4E0B441C |
| +28 | `CSwapChainBase::ReleaseD3DResources` | 0x7FF4E0FDA80 |
| +30 | `UpdatePresentProperties` (no-op) | 0x7FF4E0B44CC |
| +38 | `CSwapChainBase::Init` | 0x7FF4E0FCE14 |
| +40 | `CDWMSwapChain::GetBuffer(UINT, UINT *, ID3D10Texture2D **)` | 0x7FF4E0FCC88 |
| +48 | `CStandardSwapChain::PresentInternal` (shared) | 0x7FF4E0B3D10 |
| +50 | `CStandardSwapChain::ReleaseD3DResourcesInternal` (shared) | 0x7FF4E0FDAFC |
| +58 | `CDWMSwapChain::GetFrameStatisticsInternal` | 0x7FF4E0B3ED8 |
| +60 | `CDWMSwapChain::GetLastPresentCountInternal` | 0x7FF4E0C3304 |

## Methods

### 0x7FF4E0FCF40 `static Create(CD3DResourceManager *mgr, IDXGISwapChainDWM *sc, UINT a3, CDWMSwapChain **out, LUID luid, UINT a6, ULONG a7, ULONG a8)`
1. `sc->GetDesc(&desc)` (DWM interface slot 10, vtable +80; failure line 627).
2. `ProcessHeap->Alloc(224)`; constructor (failure: `E_OUTOFMEMORY` line 640).
3. `Init(mgr)` through vtable +38 (`CSwapChainBase::Init`); failure line 647. On failure the object is released.

### 0x7FF4E0FD01C `CDWMSwapChain(IDXGISwapChainDWM *sc, DXGI_SWAP_CHAIN_DESC &desc, LUID luid, UINT a5, ULONG a6, ULONG a7)`
`CSwapChainBase(desc)`; `m_adapterLuid = luid` (+0xC0); vptr; `m_arg5 = a5` (+0xC8); `m_pSwapChain = sc` (+0xB8); `m_arg6 = a6` (+0xCC); `m_arg7 = a7` (+0xD0); `sc->AddRef()` (DWM interface slot 1, vtable +8).

### 0x7FF4E0FDB80 `~CDWMSwapChain(void)`
vptr; releases `m_pSwapChain` (vtable +16); `~CSwapChainBase`.

### 0x7FF4E0FCC88 `GetBuffer(UINT index, UINT *usage, ID3D10Texture2D **out)`
Same sequence as `CStandardSwapChain::GetBuffer`, through the DWM interface:
1. `m_pSwapChain->GetBuffer(index, IID_ID3D10Texture2D, out)` (vtable +72, slot 9; failure line 743).
2. `QueryInterface(texture, IID_IDXGIResource, &res)` (failure line 749).
3. `res->GetUsage(usage)` (vtable +72 on the resource; failure line 753). Release `res`.

### 0x7FF4E0B3ED8 `GetFrameStatisticsInternal(DXGI_FRAME_STATISTICS *)`
`m_pSwapChain->GetFrameStatistics(stats)` (DWM interface slot 14, vtable +112). If it returns `0x887A0001` (`DXGI_ERROR_INVALID_CALL`, shown in the code as `-2005270527`), the function returns **`0x087A0001`** (`DXGI_STATUS_OCCLUDED`) instead: a swap chain that has not presented yet reports "occluded", which callers treat as "no statistics yet".

### 0x7FF4E0C3304 `GetLastPresentCountInternal(UINT *)`
`m_pSwapChain->GetLastPresentCount(count)` (DWM interface slot 15, vtable +120).

## Constants
| Value | Meaning |
|---|---|
| 224 (0xE0) | object size |
| 0x887A0001 (-2005270527) | `DXGI_ERROR_INVALID_CALL` from the DWM interface (before the first present) |
| 0x087A0001 (142213121) | `DXGI_STATUS_OCCLUDED`, returned instead by `GetFrameStatisticsInternal` |
| `9b7e4c04-342c-4106-a19f-4f2704f689f0` | `IID_ID3D10Texture2D` |
| `035f3ab4-482e-4e50-b41f-8a7f8bd8960b` | `IID_IDXGIResource` |
| 627, 640, 647, 743, 749, 753 | stack-capture lines |

## Relationships
- Base: `CSwapChainBase`; shares `PresentInternal` and `ReleaseD3DResourcesInternal` with `CStandardSwapChain`.
- Created from the DWM factory (`CDXGIEnumeration +0x18`, `IDXGIFactoryDWM`-style), with the adapter LUID of the display it is for.
- Callers: `CD3DDeviceLevel1::Present` (through `CSwapChainBase`), `CHwDisplayRenderTarget::PresentInternal` (`+0x580`), the composition code that asks for frame statistics (`CComposition` through `CDesktopRenderTarget::GetPresentStatistics`).

## Open questions
1. The three creation values (`m_arg5..7`) and the extra `Create` argument `a8` are unnamed. They come from the caller in `CD3DDeviceLevel1`/the DWM create path (other group). Check the call that passes `LUID` and `uint`s (search for `CDWMSwapChain::Create`).
2. The DWM interface's slot numbering (GetDesc at 10, GetBuffer at 9, GetFrameStatistics at 14, GetLastPresentCount at 15) is taken from the calls; the interface is not in the public SDK, so names are `(guess)`.

## Re-implementation (layer 8)

Authoritative over the first-pass text above.

Size 0xE0 in the binary. `IDXGISwapChainDWM` slots +0x58..+0x68 are guesses. Never run on Windows 7: it needs the
Windows 7 VM.

### OpenDWM: an indirect display on 19041-19045 (PORT10)

On 19041-19045 an indirect display's chain presents with the frame's changed rectangles, because the display's driver
sends on only those. RdpIdd sends nothing after a swapchain's first frame for a frame without rectangles
(`../../docs/rdp-plan.md` §8.8, 2026-12-22). Ours is 0x110 bytes (16-byte aligned):

| Offset | Type | Name | Notes |
|---|---|---|---|
| +0xD8 | `Platform::IDXGISwapChainDWM1 *` | m_pIndirectPresenter | 19041 dxgi's `IDXGISwapChainDWM1` of the same chain. `UseIndirectPresent` asks for it when `CD3DDeviceLevel1::CreateSwapChain` says the display is indirect (`src/platform/IndirectPresent.h`); nullptr elsewhere. Released with the chain's D3D objects |
| +0xE0 | `DynArray<RECT>` | m_rgDirty | `SetDirtyRects`'s rectangles, until the next present |
| +0x100 | `bool` | m_fWholeFrame | the rectangles could not be kept, so the next present sends the whole buffer |

- `SetDirtyRects` (+0x68, a no-op in `CSwapChainBase`) keeps the rectangles when there is a presenter.
- `PresentInternal` with a presenter calls `PresentDWM` (+0x80) with the rectangles clipped to the buffer. It passes
  none for `DXGI_PRESENT_DO_NOT_SEQUENCE` (nothing changed), and the whole buffer when `m_fWholeFrame` is set. A
  `DXGI_PRESENT_TEST` goes through Windows 7's `Present` and keeps the rectangles.

Host test `Indirect_PresentsWithDirtyRects`.
