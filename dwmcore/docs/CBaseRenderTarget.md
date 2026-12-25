# CBaseRenderTarget

**Base:** none (plain C++ base; COM-style `QueryInterface` implemented by the concrete classes) · **Implements:** `IMILRenderTarget` (primary vtable) and `IRenderTargetCreator` (sub-object at +0x08, see Vtable) · **Size:** not allocated directly (abstract; the first concrete size is `CBaseSurfaceRenderTarget<CHwRenderTargetLayerData>` plus `CHwSurfaceRenderTarget` = 0x570, see that doc)
**Source:** export/classes/CBaseRenderTarget.c (11 functions)

## Purpose
Common state and default behaviour for every client-side (device-side, "Duce") render target: the surface size, the device transform (a DPI-scaled `CBaseMatrix`), the current clip rectangle in device pixels, and the invalidated-region list that decides whether a present is needed. It also defines the **`IMILRenderTarget` slot table** shared by all render target implementations (section "Interface: IMILRenderTarget" below). Most virtual methods of the interface are pure in this class; the concrete subclasses supply them.

Lifetime: the object is created on the render thread by the render-target factory paths (`CDesktopRenderTarget::Create`, `CHwDisplayRenderTarget::Create`, `CHwSurfaceRenderTarget::CreateRenderTargetBitmap`, `CMetaRenderTarget`, ...). The object is COM-refcounted through its concrete class (`CMILCOMBase`, refcount at +0x08 of the `CMILCOMBase` sub-object).

## Field layout
Offsets are from the start of the object (primary `IMILRenderTarget` vptr).

| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | vptr | | `CBaseRenderTarget::vftable{for IMILRenderTarget}` |
| +0x08 | vptr | | `IRenderTargetCreator` sub-object; points to `CBaseSurfaceRenderTarget<CHwRenderTargetLayerData>::vftable{for IRenderTargetCreator}` (0x7FF4E17E7C0, its only slot is `_purecall`) |
| +0x10 | `int` | m_width | Surface width in device pixels. `GetBounds` returns it as float (+0x10). Set by subclasses. Init 0. |
| +0x14 | `int` | m_height | Surface height in device pixels (float at `GetBounds`). |
| +0x18 | `CBaseMatrix` (64 bytes, 4x4 floats, `(guess)` from span to +0x58) | m_deviceTransform | Returned by `GetDeviceTransform`. Set to identity in the ctor; `CHwSurfaceRenderTarget` scales it by the desktop DPI (`CBaseMatrix::Scale(this+0x18, g_DesktopDpiX, g_DesktopDpiY)`). |
| +0x58 | `int[4]` (L,T,R,B) | m_surfaceRect | Current drawing rectangle in device pixels: initialised to (0,0,width,height) by `Init`. Layers narrow it (`BeginLayer` saves the previous value in the layer record and writes the intersection). `UpdateCurrentClip` intersects against it. |
| +0x68 | `int[4]` (L,T,R,B) | m_currentClipRect | Output of `UpdateCurrentClip`: the intersection of the aliased clip with +0x58. Used by `EnsureClip` (`CD3DDeviceLevel1::SetClipRect(this+0x68)`) in the HW subclasses (the subclass code passes `this+0x68`; see `CHwSurfaceRenderTarget`). |
| +0x78 | `float` | m_layerOpacityCutoff | Layers whose opacity is below this threshold are dropped by `BeginLayer` (`(float)(m_cutoff) > opacity` test). Set by `Init` from the colour space: see Methods/Init. |
| +0x7C | `UINT` | m_invalidCapacity | Capacity (rect slots) of the invalid-region block at +0x80. Initial value 8. |
| +0x80 | `void *` | m_pInvalidBlock | Heap block (process heap, `WPF::g_pProcessHeap`) for the invalid list: header (32 bytes) + `RECT[m_invalidCapacity]` (16 bytes each). Header: `+0x00` header size (32), `+0x04` `1` (version/stride, `(guess)`), `+0x08` rect count, `+0x10..+0x1C` bounding box `(minX, minY, maxX, maxY)`. Initialised empty: min `0x7FFFFFFF`, max `0x80000000`. |
| +0x88 | `BYTE` | m_invalidAllFlag | Set to 1 when `InvalidateRect` receives an empty rect; cleared by `ClearInvalidatedRects`. See `ShouldPresent`. |

Constructor (`0x7FF4E0EF7A4`) writes: vptr (primary), `m_width = m_height = 0`, +0x08 creator vptr, identity matrix at +0x18, +0x58..+0x67 zeroed (the surface rectangle), +0x7C = 0, +0x80 = 0, +0x88 = 0. The clip result at +0x68 and the cutoff at +0x78 are not written by the constructor (`Init` sets the cutoff). Every product target runs `Init`. A test's target must too: one that did not (`Blur_WindowBackdrop`, fixed 2026-12-24) failed at random, because `BeginLayer` dropped its layer whenever the memory held a value above 1.

## Interface: IMILRenderTarget
This is the primary vtable of every concrete render target. Slot offsets are identical in all implementations; a subclass that does not support a method puts `_purecall_0` (0x7FF4E174594) or the generic stub in that slot. Vtable of this base: `CBaseRenderTarget::vftable{for IMILRenderTarget}` at 0x7FF4E17B270. The first 8 slots of this base are pure because QI/AddRef/Release come from the concrete object's `CMILCOMBase`-derived sub-object.

| Slot | Method (signature) | Implemented by (examples) |
|---|---|---|
| +00 | `QueryInterface(GUID const&, void**)` | concrete classes; HW ones use `CHwTextureRenderTarget::QueryInterface` (0x7FF4E0ED5E4) |
| +08 | `AddRef()` | `CHwDisplayRenderTarget::AddRef` (0x7FF4E0EF5E8); `CMetaBitmapRenderTarget::AddRef` |
| +10 | `Release()` | `CHwDisplayRenderTarget::Release` (0x7FF4E0EF960) |
| +18 | `GetPixelFormat(DXGI_FORMAT *)` | `CHwDisplayRenderTarget` (+0x598), `CHwTextureRenderTarget`, `CMetaRenderTarget` (via `CDesktopRenderTarget`) |
| +20 | `HasPremultipliedAlpha() -> BOOL` | HW display: byte at +0x5D0; `CMetaRenderTarget`: 0 (`(guess)`) |
| +28 | (unnamed; returns 0 in every implementation) | folded stub `CFillTessellator::SendGeometryModifiers` (0x7FF4E0B44A8). Not a named public method. |
| +30 | `GetColorSpace() -> ColorSpace` | HW display: +0x5D4; `CBaseRenderTarget::Init` calls it |
| +38 | `GetCustomColorSpaceInfo(HCOLORSPACE__ **)` `(guess)` | `CFlipChain::ProcessSection` stub = E_NOTIMPL (0x80004001) in every IMILRenderTarget that does not support custom profiles |
| +40 | `GetBounds(MilRectF *)` | `CBaseRenderTarget::GetBounds` (0x7FF4E0E9820) |
| +48 | `Clear(_D3DCOLORVALUE const *, CAliasedClip const *)` | `CHwSurfaceRenderTarget::Clear` (0x7FF4E0C1104) |
| +50 | `Begin3D(MilRectF const &, bool, float)` | `CHwSurfaceRenderTarget::Begin3D` (0x7FF4E0EBCC0) |
| +58 | `End3D()` | `CHwSurfaceRenderTarget::End3D` (0x7FF4E0EBE00) |
| +60 | `GetDeviceTransform() -> CMILMatrix const *` | `CBaseRenderTarget::GetDeviceTransform` (0x7FF4E174210), returns this+0x18 |
| +68 | `DrawBitmap(CContextState *, IMILBitmapSource *, IMILEffectList *)` | `CHwSurfaceRenderTarget::DrawBitmap` (0x7FF4E15EE80) |
| +70 | `DrawMesh3D(CContextState *, BrushContext *, CMILMesh3D *, CBrushRealizer *, IMILEffectList *)` | `CHwSurfaceRenderTarget::DrawMesh3D` (0x7FF4E0EA564) |
| +78 | `DrawPath(CContextState *, BrushContext *, CShapeBase *, CBrushRealizer *, CBrushRealizer *)` | `CHwSurfaceRenderTarget::DrawPath` (0x7FF4E0BC330) |
| +80 | `DrawInfinitePath(CContextState *, BrushContext *, CBrushRealizer *)` | `CHwSurfaceRenderTarget::DrawInfinitePath` (0x7FF4E15F18C) |
| +88 | `BlurShapes(CContextState *, CShapeBase *x4, CCapturedGlassColorizationParameters const *)` | `CHwSurfaceRenderTarget::BlurShapes` (0x7FF4E0CB260) |
| +90 | `DrawMesh2D(CContextState *, CMilGeometry2DDuce *, IMILBitmapSource *)` | `CHwSurfaceRenderTarget::DrawMesh2D` (0x7FF4E0D4770) |
| +98 | `DrawGlyphs(DrawGlyphsParameters &)` | `CHwSurfaceRenderTarget::DrawGlyphs` (0x7FF4E0D58A0) |
| +A0 | `DrawVideo(CContextState *, IAVSurfaceRenderer *, IMILBitmapSource *, IMILEffectList *)` | only `CHwDisplayRenderTarget` family (0x7FF4E17428C); stub `CFlipChain::ProcessSection` (E_NOTIMPL) elsewhere |
| +A8 | `ColorKey(IMILBitmapSource *, CColorKey const *, MilRectF const *)` | `CHwSurfaceRenderTarget::ColorKey` (0x7FF4E15F230) |
| +B0 | `BeginLayer(MilRectF const &, CShapeBase const *, CMultiOutSpaceMatrix<LocalRenderingHPC> const *, float opacity, CBrushRealizer *, UINT flags)` | `CBaseSurfaceRenderTarget<CHwRenderTargetLayerData>::BeginLayer` (0x7FF4E0CD91C); `CMetaRenderTarget::BeginLayer` (0x7FF4E0CD760) |
| +B8 | `EndLayer()` | `CBaseSurfaceRenderTarget::EndLayer` (0x7FF4E0CDB80); `CMetaRenderTarget::EndLayer` (0x7FF4E0CD4E4) |
| +C0 | `EndAndIgnoreAllLayers()` | `CBaseSurfaceRenderTarget::EndAndIgnoreAllLayers` (0x7FF4E0B6530) |
| +C8 | `GetBits(tagRECT *, IMILBitmap *, int, int)` | `CHwSurfaceRenderTarget::GetBits` (0x7FF4E10C9DC) |
| +D0 | `GetType() -> DWORD` | `CBaseRenderTarget::GetType` = **1024** (0x400) for all concrete RTs (0x7FF4E0B6524) |
| +D8 | `GetRealizationCacheIndex() -> UINT` | `CHwSurfaceRenderTarget` returns the device's index `*(device+0x18)` (0x7FF4E0E3370); used by `CHwDisplayRenderTarget::Init` to test whether all children share a device |
| +E0 | `GetNumQueuedPresents(UINT *)` | HW surface returns 0 |
| +E8 | (unused) | no meaningful implementation; `TMemBlock` ctor junk in Meta/Desktop tables |
| +F0 | `GetDisplayId(DisplayId *)` | `CHwSurfaceRenderTarget::GetDisplayId` (0x7FF4E15F740) returns `m_displayId` (+0x530) |
| +F8 | `ReadTexture()` | `CHwTextureRenderTarget::ReadTexture` / `CMetaRenderTarget::ReadTexture` |
| +100 | scalar/vector deleting destructor | |
| +108 | `BeginLayerInternal(CRenderTargetLayer<...> *)` | HW surface family (0x7FF4E0CD580). In `CMetaBitmapRenderTarget` slot +108 is `CaptureBits` instead |
| +110 | `EndLayerInternal()` | HW surface family (0x7FF4E0CE36C) |
| +118 | `IsValid() -> BOOL` | HW texture/display family (the swap chain is valid) |
| +120 | `Init(GUID const &, HWND, CDisplay const *, flags)` | `CHwFullScreenRenderTarget`, `CHwHWNDRenderTarget`; called by `CHwDisplayRenderTarget::Create` via vtable offset 0x120 |

Each implementation's vtable is listed in its own doc; this table is the contract. `CBaseRenderTarget::Init` (0x7FF4E0EF804) calls `GetColorSpace` via slot +30 (the `(*(vtbl)+48)` call).

## Interface: IRenderTargetCreator (sub-object +0x08)
Single slot `CreateRenderTargetBitmap(UINT w, UINT h, IntermediateRTUsage, TMILFlags<MilRTInitialization>, DXGI_FORMAT *, bool alpha, ColorSpace, void **sharedHandle, IMILRenderTargetBitmap **out)`:
- `CHwSurfaceRenderTarget::CreateRenderTargetBitmap` (0x7FF4E0ED5F8): creates a `CHwTextureRenderTarget`.
- `CDesktopRenderTarget::CreateRenderTargetBitmap` (0x7FF4E0EDA60) and `CMetaRenderTarget::CreateRenderTargetBitmap` (0x7FF4E0EDB00).
- `CDummyRenderTarget::CreateRenderTargetBitmap` (0x7FF4E160A00).

## Methods

### 0x7FF4E0EF7A4 `CBaseRenderTarget::CBaseRenderTarget(void)`
Writes the vptrs, zeroes width/height and the rectangles (see Field layout), sets the matrix to identity.

### 0x7FF4E0EFAB0 `CBaseRenderTarget::~CBaseRenderTarget(void)`
Resets the vptrs and frees the invalid-region block through the process heap (`WPF::g_pProcessHeap`, vtable slot +0x20 = `Free`).

### 0x7FF4E0EF804 `CBaseRenderTarget::Init(void)` (protected)
1. `m_surfaceRect = (0, 0, m_width, m_height)` (writes +0x58..+0x64).
2. `cs = GetColorSpace()` (slot +30, the call is `vtbl[+0x30]`). `cs - 1` selects the cutoff `m_layerOpacityCutoff` (+0x78):
   - `cs == 1` → `0x391C5136` (float `1.4907572e-4`);
   - `cs == 2` → `0x00800000` (float `1.1754944e-38`, FLT_MIN);
   - otherwise unchanged (the ctor left it 0). (`(guess)`: the cutoff is the smallest layer opacity the colour space can represent.)
   Also writes `+0x7C = 8` (invalid-rect capacity).
3. Allocates the invalid block with `ProcessHeap->ReAlloc(&m_pInvalidBlock, 160)` (`160 = 32 + 8*16`), on failure `DoStackCapture(hr, 193)`. Initialises the header as in Field layout (count 0, bounding box empty).
Returns the HRESULT.

### 0x7FF4E0E9820 `CBaseRenderTarget::GetBounds(MilRectF *)`
`(0, 0, (float)m_width, (float)m_height)`. Used by `IMILRenderTarget` slot +40.

### 0x7FF4E0B6524 `CBaseRenderTarget::GetType(void)` → 1024.

### 0x7FF4E174210 `CBaseRenderTarget::GetDeviceTransform(void)` → `&this->m_deviceTransform` (+0x18).

### 0x7FF4E0BCA2C `CBaseRenderTarget::UpdateCurrentClip(CAliasedClip const &)` (protected)
`return IntersectCAliasedClipWithSurfaceRect(clip, &m_surfaceRect, &m_currentClipRect);` Returns true when the intersection is non-empty.

### 0x7FF4E0C2898 `CBaseRenderTarget::ShouldPresent(POINT const *offset, RECT const *dirty, CMilRectL *inOutRect, bool forced, MilRect *outDirty, MilRect *outDirtyOffset)` (protected)
Decides whether a present is needed and computes the rectangle to present:
1. `*outDirty = *inOutRect` (copies 4 ints) and `inOutRect2 = (dirty.L + width - inOut.L..)` (the rect is re-expressed relative to the offset).
2. `r = (offset.x, offset.y, ...)` clipped with the invalid bounding box at `m_pInvalidBlock + 16..+31` when the rect count is non-zero: `max` on L/T, `min` on R/B; an empty result zeroes the rectangle.
3. If the list has rects: `present = (intersection non-empty)`. If the list is empty: `present = (m_invalidAllFlag == 0)`.
4. Result: `forced | present` (`forced` is the 4th argument, `a5`); the out rectangles are shifted by the offset.

The exact flag semantics (empty list + flag clear means present) are an open question (see below).

### 0x7FF4E0C2F74 `CBaseRenderTarget::InvalidateRect(MilRect const *r)` (protected)
1. If `r` is empty (`r.R <= r.L || r.B <= r.T`): `m_invalidAllFlag = 1` and return S_OK.
2. If `m_pInvalidBlock->count == m_invalidCapacity`: if capacity already at 64 (0x40) fail with `E_OUTOFMEMORY`-type HRESULT `0x8007000E` (`DoStackCapture(hr, 341)`). Otherwise grow to `min(2*capacity, 64)` via `ReAlloc(&block, 16*(newCap+2))` (`DoStackCapture(hr, 355)` on failure).
3. Compare the rect with each existing rect; if the new rect is wholly inside an existing one (`newL < r.R && newR > r.L && newT < r.B && newB > r.T` cases) the function sets `hr = S_OK`. (It only records a result; the pseudocode's `v4 = 0` path.)
4. Appends `r` at `block + 32 + 16*count`, `count++`, and widens the bounding box: `minX = min(minX, r.L)`, `minY = min(minY, r.T)`, `maxX = max(maxX, r.R)`, `maxY = max(maxY, r.B)`.

### 0x7FF4E0C3430 `CBaseRenderTarget::ClearInvalidatedRects(void)` (protected)
Resets the block (count 0, bounding box empty) and `m_invalidAllFlag = 0`.

### 0x7FF4E0ED56C `CBaseRenderTarget::HrFindInterface(GUID const &, void **)` (protected)
Accepts three IIDs and returns `this` (S_OK) for each: `IID_IRenderTargetInternal` (0x7FF4E17B3A8), `GUID_4d36818f_9cea_40f4_8636_96a068566869` (0x7FF4E17B378, name not recovered) and `GUID_18a0a88e_19aa_4455_b0cf_98cbea89863b` (0x7FF4E17AD70). Any other IID returns `E_NOINTERFACE` (0x80004002) with `*out` untouched. The concrete classes wrap this and add their own interfaces (`CHwSurfaceRenderTarget::HrFindInterface` 0x7FF4E0ED55C forwards to it with `this - 1336`, the CMILCOMBase sub-object).

## Constants
| Value | Name / meaning |
|---|---|
| 1024 (0x400) | `GetType` value of every render target |
| 0x391C5136 | float 1.4907572e-4: opacity cutoff when colour space 1 (`(guess)` name) |
| 0x00800000 | float FLT_MIN: opacity cutoff when colour space 2 |
| 8 | initial invalid-rect capacity |
| 64 (0x40) | maximum invalid-rect capacity |
| 0x7FFFFFFF / 0x80000000 | empty bounding box (min / max) |
| 0x80004002 | `E_NOINTERFACE` |
| 0x8007000E | `E_OUTOFMEMORY` |
| Stack-capture lines | Init 0xC1 (193), InvalidateRect 0x155 (341), 0x163 (355) |

## Relationships
- Subclasses: `CBaseSurfaceRenderTarget<CHwRenderTargetLayerData>` (adds the layer stack at +0x90), `CDummyRenderTarget`, `CMetaRenderTarget` / `CMetaBitmapRenderTarget` (via `CMetaRenderTarget`), `CDesktopRenderTarget`, `CHwSurfaceRenderTarget` (-> `CHwTextureRenderTarget`, `CHwDisplayRenderTarget` -> `CHwHWNDRenderTarget`, `CHwFullScreenRenderTarget`).
- Uses: `CAliasedClip`, `CMILMatrix`/`CBaseMatrix`, `WPF::g_pProcessHeap`, `g_DesktopDpiX/Y` (via the subclass constructor).
- Used by: every composition path that draws into a render target (`CDrawingContext`, the walkers in `docs/dwmcore.md`).

## Open questions
1. **Present decision (+0x88 and count 0).** `ShouldPresent` presents when the list is empty and `m_invalidAllFlag == 0`, and `ClearInvalidatedRects` sets the flag back to 0. So after a clear, an empty list still presents. Need the callers (`CHwDisplayRenderTarget::Present`, `CDesktopRenderTarget::Present`) and the invalidation producers to confirm which state means "nothing to present". Addresses: `ShouldPresent` 0x7FF4E0C2898, `ClearInvalidatedRects` 0x7FF4E0C3430.
2. The threshold written by `Init` (`0x391C5136` for ColorSpace 1, `0x800000` for ColorSpace 2): the enum names of `ColorSpace` (1, 2) are not known from this class. Constants come from `peek.py`-readable code; the names are the open part.
3. `GetCustomColorSpaceInfo` at IMILRenderTarget +0x38 is `(guess)`; the slot is E_NOTIMPL in every class that has it in the IMILRenderTarget table. Confirm against `IMILRenderTargetHWND`'s version (`CDesktopRenderTarget::GetCustomColorSpaceInfo`, 0x7FF4E160854).
4. Unnamed slot +28 and unused slot +E8: no class gives them a real body. Check the `IMILRenderTarget` declaration in the original (WPF `IMILRenderTarget`) if available.
5. The size of the 64-byte matrix at +0x18 is inferred from the span to +0x58; confirm from `CBaseMatrix::SetToIdentity` (0x7FF4E0B5...?) and from `CMILMatrix` layout.
