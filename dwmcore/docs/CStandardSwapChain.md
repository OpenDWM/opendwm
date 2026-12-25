# CStandardSwapChain

**Base:** `CSwapChainBase` (-> `CD3DResource`) · **Implements:** the swap-chain slots of `CSwapChainBase`, backed by `IDXGISwapChain` · **Size:** 0xC0 (192) bytes (allocated from the process heap in `Create`)
**Source:** export/classes/CStandardSwapChain.c (8 functions)

## Purpose
Swap chain for the standard DXGI path: wraps a plain `IDXGISwapChain` (created by the device layer with `CreateSwapChain` for windowed or full-screen targets). Present, buffer access, frame statistics and the last present count are forwarded to the wrapped object. It is the base of `CDWMSwapChain`, which overrides the buffer and statistics slots for the DWM-private interface.

## Field layout
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00..+0xB7 | `CSwapChainBase` | | see CSwapChainBase (desc at +0x50, surfaces at +0x98) |
| +0xB8 | `IDXGISwapChain *` | m_pSwapChain | AddRef'd in the ctor, Released in `ReleaseD3DResourcesInternal` and the destructor |

## Vtable
`CStandardSwapChain::vftable` (0x7FF4E175AD0):

| Slot | Method | Address |
|---|---|---|
| +00 | `CMILRefCountBase::AddRef` | 0x7FF4E0B103C |
| +08 | `CMILPoolResource::Release` | 0x7FF4E0B4710 |
| +10 | vector deleting destructor | 0x7FF4E157DCC |
| +18 | `CD3DResource::IsValid` | 0x7FF4E0BB4B0 |
| +20 | `ShouldComputeClipPlanes` (false) | 0x7FF4E0B441C |
| +28 | `CSwapChainBase::ReleaseD3DResources` | 0x7FF4E0FDA80 |
| +30 | `UpdatePresentProperties` (no-op) | 0x7FF4E0B44CC |
| +38 | `CSwapChainBase::Init` | 0x7FF4E0FCE14 |
| +40 | `GetBuffer(UINT, UINT *, ID3D10Texture2D **)` | 0x7FF4E157E44 |
| +48 | `PresentInternal(UINT, UINT)` | 0x7FF4E0B3D10 |
| +50 | `ReleaseD3DResourcesInternal` | 0x7FF4E0FDAFC |
| +58 | `GetFrameStatisticsInternal` | 0x7FF4E157F00 |
| +60 | `GetLastPresentCountInternal` | 0x7FF4E157F18 |

## Methods

### 0x7FF4E157CB0 `static Create(CD3DResourceManager *mgr, IDXGISwapChain *sc, UINT flags, CStandardSwapChain **out)`
1. `sc->GetDesc(&desc)` (IDXGISwapChain slot 12, +96; failure line 346).
2. `ProcessHeap->Alloc(192)` (failure: `E_OUTOFMEMORY` line 355), constructor with `(sc, &desc)`.
3. `Init(mgr)` through the vtable slot +38 (`CSwapChainBase::Init`, which creates the surface wrappers); failure line 362. On error the object is released.

### 0x7FF4E157D84 `CStandardSwapChain(IDXGISwapChain *sc, DXGI_SWAP_CHAIN_DESC &desc)`
`CSwapChainBase(desc)`; `m_pSwapChain = sc`; vptr; `sc->AddRef()`.

### 0x7FF4E157E0C `~CStandardSwapChain(void)`
vptr; `m_pSwapChain->Release()` (vtable +16); `~CSwapChainBase`.

### 0x7FF4E0B3D10 `PresentInternal(UINT syncInterval, UINT flags)`
`m_pSwapChain->Present(syncInterval, flags)` (IDXGISwapChain slot 8, vtable +64). The arguments are forwarded in registers (the pseudocode shows none).

### 0x7FF4E0FDAFC `ReleaseD3DResourcesInternal(void)`
If `m_pSwapChain` is set: `Release()` (vtable +16) and clear it. This releases the DXGI swap chain while the wrapper stays alive.

### 0x7FF4E157E44 `GetBuffer(UINT index, UINT *usage, ID3D10Texture2D **out)`
1. `m_pSwapChain->GetBuffer(index, IID_ID3D10Texture2D, out)` (slot 9, vtable +72). IID `9b7e4c04-342c-4106-a19f-4f2704f689f0` (`ID3D10Texture2D`). Failure line 449.
2. `QueryInterface(texture, IID_IDXGIResource, &res)` with IID `035f3ab4-482e-4e50-b41f-8a7f8bd8960b` (`IDXGIResource`). Failure line 455.
3. `res->GetUsage(usage)` (IDXGIResource slot 9, vtable +72; the name is by slot, `(guess)`). Failure line 459.
4. Release `res`. The texture reference from step 1 is returned to the caller.

### 0x7FF4E157F00 `GetFrameStatisticsInternal(DXGI_FRAME_STATISTICS *)`
`m_pSwapChain->GetFrameStatistics(stats)` (IDXGISwapChain slot 16, vtable +128).

### 0x7FF4E157F18 `GetLastPresentCountInternal(UINT *)`
`m_pSwapChain->GetLastPresentCount(count)` (IDXGISwapChain slot 17, vtable +136).

## Constants
| Value | Meaning |
|---|---|
| 192 (0xC0) | object size |
| `9b7e4c04-342c-4106-a19f-4f2704f689f0` | `IID_ID3D10Texture2D` |
| `035f3ab4-482e-4e50-b41f-8a7f8bd8960b` | `IID_IDXGIResource` |
| 346, 355, 362, 449, 455, 459 | stack-capture lines in `Create` and `GetBuffer` |

## Relationships
- Base: `CSwapChainBase`. Subclass: `CDWMSwapChain` (same structure, DWM-private interface, larger object).
- Created by the device layer (`CD3DDeviceLevel1`), held by `CHwDisplayRenderTarget` (+0x580) through the `CSwapChainBase` pointer.
- Called from `CHwDisplayRenderTarget::PresentInternal` via `CD3DDeviceLevel1::Present`.

## Open questions
1. The `usage` out-parameter of `GetBuffer` is written from the IDXGIResource slot 9 call; slot naming is inferred from the DXGI 1.0 interface order (GetUsage). Confirm by checking the DXGI header order in the Windows 7 SDK.
2. `Create`'s flags argument (the third argument, `a3`) is not used in the body (`(guess)` reserved).

## Re-implementation (layer 8)

Authoritative over the first-pass text above.

Size 0xC0; the chain is the base's `m_pSwapChainObject`. Presents on the host tests through a real window.
