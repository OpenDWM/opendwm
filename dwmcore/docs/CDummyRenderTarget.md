# CDummyRenderTarget

**Base:** none · **Implements:** `IMILRenderTarget` (instance `CDummyRenderTargetInstance{for IMILRenderTarget}`), `IRenderTargetCreator`, `IMILRenderTargetBitmap` (the `CDummyRenderTarget` vtable itself), `IMILRenderTargetHWND`, `IMILBitmapSource` · **Size:** a process-wide static object: vtable pointers at 0x7FF4E1892E0..0x7FF4E189300, identity matrix at 0x7FF4E189308, DPI at 0x7FF4E18931C (no heap allocation)
**Source:** export/classes/CDummyRenderTarget.c (15 functions)

## Purpose
A **null render target**: a valid object that implements every render-target interface and does nothing. Code that needs a render target and cannot get one returns a pointer to it instead of NULL, so callers never have to test for NULL. The main case: `CHwSurfaceRenderTarget::CreateRenderTargetBitmap` returns `&qword_7FF4E1892F0` (the `IMILRenderTargetBitmap` view) with `S_OK` when the device cannot create the requested texture (`CheckRenderTargetFormat`-style check fails). Its own `GetDisplayId` is also the shared `DisplayId::None` answer used by the meta vtables (`CMetaRenderTarget` +0xF0).

It is created once at static initialisation (`CDummyRenderTarget::CDummyRenderTarget`, 0x7FF4E10B4C4) and never freed. Thread-safe by being immutable.

## Field layout (static data)
| Address | Content |
|---|---|
| 0x7FF4E1892E0 | vptr `CDummyRenderTargetInstance::vftable{for IMILRenderTarget}` (the `IMILRenderTarget` view) |
| 0x7FF4E1892E8 | vptr `CDummyRenderTargetInstance::vftable{for IRenderTargetCreator}` |
| 0x7FF4E1892F0 | vptr `CDummyRenderTarget::vftable{for IMILRenderTargetBitmap}` (the `IMILRenderTargetBitmap` view returned to callers) |
| 0x7FF4E1892F8 | vptr `CDummyRenderTargetInstance::vftable{for IMILRenderTargetHWND}` |
| 0x7FF4E189300 | vptr `CDummyRenderTargetInstance::vftable{for IMILBitmapSource}` |
| 0x7FF4E189308 | `CBaseMatrix` (identity, scale 96 in the diagonal `(guess)` from the constructor) |
| 0x7FF4E18931C | `float` 96.0 (`FLOAT_96_0`, the DPI) |

Each sub-object vptr points at the same method bodies through thunks (adjustor 16, 32, 48, 56 for the views); the object's `this` is the address of the first vptr.

## Vtable
`CDummyRenderTarget::vftable{for IMILRenderTargetBitmap}` (0x7FF4E179490): QI (thunk, adjust 16, 0x7FF4E160AFC), AddRef (0x7FF4E160B7C), `HasPremultipliedAlpha` (0x7FF4E164554), `GetNumQueuedPresents` (0x7FF4E160B5C), `GetCustomColorSpaceInfo` (0x7FF4E160AEC), `GetBounds` (0x7FF4E160B0C), `GetBitmapSource` (0x7FF4E160A54), `GetCacheableBitmapSource` (0x7FF4E160A74), `CFlipChain::ProcessSection` stub (E_NOTIMPL), `GetNumQueuedPresents` (thunk), `CMilMatrixCameraDuce::ShouldComputeClipPlanes` (false), `CFillTessellator::SendGeometryModifiers` (no-op). Other views (`IMILRenderTarget` at 0x7FF4E1892E0 and the `IMILRenderTargetHWND` view) use the same method bodies. `CDummyRenderTargetInstance::vftable{for IRenderTargetCreator}` at 0x7FF4E1809F8: `CreateRenderTargetBitmap` (0x7FF4E160A00).

## Methods (all trivial)
| Method | Address | Result |
|---|---|---|
| `GetDisplayId(DisplayId *out)` | 0x7FF4E155634 | `*out = DisplayId::None`; S_OK |
| `QueryInterface(GUID const &, void **out)` | 0x7FF4E160874 | `*out = NULL` and `E_INVALIDARG` if `out` is NULL; otherwise returns the matching view for the IIDs `IUnknown`, `GUID_4d36818f...`, `IRenderTargetInternal`, `GUID_fbdbef76...`, `IMILRenderTargetHWND` (`GUID_a375e713`), `IMILBitmapSource`; `E_NOINTERFACE` otherwise |
| `GetBounds(MilRectF *)` | 0x7FF4E1609E0 (`(7 lines)`) | returns the empty rectangle (`(guess)`) |
| `GetDeviceTransform()` | 0x7FF4E1609F4 | returns the static identity matrix at 0x7FF4E189308 |
| `CreateRenderTargetBitmap(...)` | 0x7FF4E160A00 | `*out = NULL`, S_OK (`(guess)`: the caller tests the output) |
| `GetBits(RECT *, IMILBitmap *, int, int)` | 0x7FF4E160A24 | returns `E_NOTIMPL` (0x80004001) |
| `GetType()` | 0x7FF4E160A48 | returns **512** (0x200): distinct from the 1024 of all real targets |
| `GetBitmapSource(IMILBitmapSource **)` | 0x7FF4E160A54 | returns the dummy's own bitmap-source view (S_OK) |
| `GetCacheableBitmapSource(IMILBitmapSource **)` | 0x7FF4E160A74 | returns E_NOTIMPL (0x80004001) |
| `GetSize(UINT *, UINT *)` | 0x7FF4E160A84 | writes nothing; S_OK (`(guess: 0x0)`) |
| `GetInvalidRegions(MilRectF const * *, UINT *)` | 0x7FF4E160A98 | `*count = 0`; S_OK |
| `GetIntersectionWithDisplay(UINT, RECT *)` | 0x7FF4E160AAC | S_OK, rectangle unchanged (`(guess)`) |
| `WaitForVBlank()` | 0x7FF4E160AC0 | returns **0x8898008D** (`DXGI`-style "not presentable"): the caller treats it as a display-state error and does not wait |
| `GetPresentStatistics(UINT *, DXGI_FRAME_STATISTICS *)` | 0x7FF4E160ACC | returns 0x8898008D |
| `GetNumQueuedPresents(UINT *)` | (thunk) | writes 0 |
| `HasPremultipliedAlpha()` | 0x7FF4E164554 | 0 |
| `GetCustomColorSpaceInfo(HCOLORSPACE **)` | 0x7FF4E160AEC | `*out = NULL`, S_OK `(guess)` |

## Constants
| Value | Meaning |
|---|---|
| 512 (0x200) | `GetType` of the dummy (real RTs: 1024) |
| 0x8898008D (-2003304307) | `WaitForVBlank` / `GetPresentStatistics` result |
| 0x80004001 | `E_NOTIMPL` |
| 0x80004002 | `E_NOINTERFACE` |
| `DisplayId::None` | returned by `GetDisplayId` |
| 96.0 | DPI stored at 0x7FF4E18931C |

## Relationships
- Used by: `CHwSurfaceRenderTarget::CreateRenderTargetBitmap` (returns `&qword_7FF4E1892F0` when the device check fails), `CMetaRenderTarget` and `CMetaBitmapRenderTarget` (`GetDisplayId` slot, `CFlipChain::ProcessSection` stub), `CMetaIterator` callers (when no display exists).
- Its `IRenderTargetCreator` view is the creator of the empty bitmap.

## Open questions
1. Exact `GetBounds` and `GetCustomColorSpaceInfo` results (7-line bodies): confirm with `fn.py` on 0x7FF4E1609E0 and 0x7FF4E160AEC.
2. The identity matrix at 0x7FF4E189308 is built in the constructor with `SetToIdentity` and then the diagonal set to 96 (`dword_7FF4E18931C`): confirm the matrix layout from `CBaseMatrix::SetToIdentity` (the 96 DPI scale is applied to the diagonal `(guess)`).
3. The `QueryInterface` ordering of IIDs (`GUID_fbdbef76...` name not recovered).
