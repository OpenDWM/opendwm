# CMetaBitmapRenderTarget

**Base:** `CMetaRenderTarget` (meta aggregate, entries stored inline after the object) · **Implements:** `IMILRenderTarget` (primary, +0x00), `IRenderTargetCreator` (+0x08), `IMILRenderTargetBitmap` (+0x30), `IMILBitmapSource` (+0x38), `CMILCOMBase` (+0x40) · **Size:** 0x70 + 104 * count bytes (entries follow the fixed header; allocated from the process heap in `Create`)
**Source:** export/classes/CMetaBitmapRenderTarget.c (23 functions). Summary depth for `Init` (208 lines), `SetPosition` (180 lines) and `CaptureBits` (166 lines): the structure and the calls are given, the per-branch rectangle arithmetic is listed as open questions.

## Purpose
A **meta render target that is also a bitmap**: an off-screen image of a region of the desktop, made of one texture per display (a `CHwTextureRenderTarget` child per display, each sized to the part of the region that lies on that display). It is what the magnifier and the `CaptureBits` command use (`MILCMD 74`, meta-bitmap capture; `MILCMD 75` creates it, see docs/dwmcore.md) and what a client gets from `CreateRenderTargetBitmap` on the desktop when it wants a bitmap that spans all displays. Because it is a bitmap, it is also an `IMILBitmapSource`: `GetBits` reads the composed pixels back, and the sub-RT for a given display can be fetched (`GetCompatibleSubRenderTargetNoRef`) and reused between frames (`CanReuseForThisFrame`).

## Field layout
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | vptr `{for IMILRenderTarget}` | | primary |
| +0x08 | vptr `{for IRenderTargetCreator}` | | `CreateRenderTargetBitmap` |
| +0x10 | `DWORD` | m_count | number of children (displays), from the ctor argument |
| +0x18 | `DisplayEntry *` | m_entries | = this+0x70 (inline) |
| +0x28 | `CDisplaySet *` | m_pDisplaySet | AddRef'd |
| +0x30 | vptr `{for IMILRenderTargetBitmap}` | | sub-object |
| +0x38 | vptr `{for IMILBitmapSource}` | | sub-object |
| +0x40 | vptr `{for CMILCOMBase}` (refcount at +0x48) | | COM sub-object; `CMILCOMBase::CMILCOMBase` in the ctor |
| +0x68 | `QWORD` | m_pCaptureBuffer | zeroed in the ctor `(guess: system-memory copy for GetBits)` |
| +0x70 | `DisplayEntry[count]` (104 bytes each) | | inline entries (the `CMetaRenderTarget` header of this object points here) |

The constructor (`0x7FF4E0ED4B0`, `CMetaBitmapRenderTarget(UINT count, CDisplaySet *set)`) calls `CMetaRenderTarget(this, this+0x70, count, set)`, the `CMILCOMBase` constructor at +0x40, zeroes +0x68, and sets the five vptrs. The object is built in `Create` (`0x7FF4E0EDBC4`) which allocates `0x70 + 104*count` bytes, runs the constructor, then `Init` (or `UnInit` on failure).

## Vtable
- `CMetaBitmapRenderTarget::vftable{for IMILRenderTarget}` at 0x7FF4E17A470 (primary): QI (`CMetaBitmapRenderTarget::QueryInterface`, 0x7FF4E0E97E4), AddRef (0x7FF4E0E9800), Release (0x7FF4E0E6020), GetPixelFormat (0x7FF4E0E5B24), HasPremultipliedAlpha (`CDesktopRenderTarget::HasPremultipliedAlpha`, 0x7FF4E160064), `SendGeometryModifiers` stub, GetColorSpace (0x7FF4E160070), `CFlipChain::ProcessSection` stub, GetBounds (0x7FF4E0E985C), Clear (0x7FF4E0BDD90), Begin3D (`CDesktopRenderTarget::Begin3D`, 0x7FF4E0EADB8), End3D (0x7FF4E0EAF10), GetDeviceTransform (`CMetaRenderTarget`, 0x7FF4E161990), DrawBitmap, DrawMesh3D, DrawPath, DrawInfinitePath, BlurShapes, DrawMesh2D, DrawGlyphs (the `CMetaRenderTarget` replays), ColorKey, BeginLayer, EndLayer, EndAndIgnoreAllLayers, GetBits (0x7FF4E160160), GetType (1024), GetRealizationCacheIndex (-1), GetNumQueuedPresents, `TMemBlock` junk, GetDisplayId (`CDummyRenderTarget`), ReadTexture, deleting destructor (0x7FF4E0E92A0), `CaptureBits(...)` (0x7FF4E16019C) at +0x108.
- `CMetaBitmapRenderTarget::vftable{for IMILRenderTargetBitmap}` at 0x7FF4E17EF70 (adjustor 48): QI, AddRef, Release, GetPixelFormat, HasPremultipliedAlpha, `CUnknownNoRefWrapper<CSourceBitmap>::AddRef`, GetColorSpace, GetCustomColorSpaceInfo, GetBounds, Clear, Begin3D, End3D, `GetBitmapSource` (0x7FF4E0E9698), `GetCacheableBitmapSource` (0x7FF4E16016C), `CFlipChain::ProcessSection` (stub), GetNumQueuedPresents, `CanReuseForThisFrame(bool, IRenderTargetInternal *)` (0x7FF4E0E96D0), `SetPosition(MilRectF const *)` (0x7FF4E160460).
- `CMetaBitmapRenderTarget::vftable{for IMILBitmapSource}` at 0x7FF4E17F000 (adjustor 56): QI, AddRef, Release, `GetSize` (0x7FF4E160188), `GetBits` (0x7FF4E160160, four slots), `GetCBitmapNoRef` (`CMILBitmapSourceFromWic`, 0x7FF4E14B340).
- `CMetaBitmapRenderTarget::vftable{for CMILCOMBase}` at 0x7FF4E17F048 (adjustor 64): QI, AddRef, Release, deleting destructor (0x7FF4E0E9294), `HrFindInterface` (0x7FF4E0E9600).
- `CMetaRenderTarget::vftable{for IRenderTargetCreator}` (0x7FF4E17EE48) is shared with the base class.

## Methods

### 0x7FF4E0EDBC4 `static Create(UINT w, UINT h, UINT count, MetaData *md, CDisplaySet *set, IntermediateRTUsage, flags, DXGI_FORMAT, bool alpha, ColorSpace, ..., IMILRenderTargetBitmap **out)`
Allocates `0x70 + 104*count`, constructs (`CMetaBitmapRenderTarget(count, set)`), calls `Init(w, h, usage, flags, format, alpha, colour space, ...)`; on failure `UnInit()` and release. Returns the object as `IMILRenderTargetBitmap`. Used by `CMetaRenderTarget::CreateRenderTargetBitmap` (line 1121).

### 0x7FF4E0EDD0C `Init(w, h, usage, flags, DXGI_FORMAT, alpha, ColorSpace, ...)` (208 lines)
For each display `i` of the set (`CDisplaySet::Display(i)`), computes the part of the `w x h` region that lies on that display (the region is given in desktop coordinates: `CDisplaySet::GetDisplayIndexFromDisplayId` maps the request's display), creates a `CHwTextureRenderTarget` child with `CHwTextureRenderTarget::Create` (the texture on that display's device, see CHwTextureRenderTarget), and stores it in the entry (+0x00), sets the entry's active byte and the child's offset (the translation applied by the replay). Error-capture lines are in the listing (not all named here).

### 0x7FF4E1600B8 `UnInit()` (44 lines)
Releases every child and the display set reference; zeroes the entries.

### 0x7FF4E0E9AA8 `GetCompatibleSubRenderTargetNoRefInternal(UINT index, DisplayId, CMILMatrix *offset)` (66 lines) and 0x7FF4E0E9C74 `GetCompatibleSubRenderTargetNoRef(UINT, DisplayId, IMILRenderTargetBitmap **, CMILMatrix &)`
Returns, without AddRef, the child for the display `DisplayId` (or the child at index) and writes the translation `CBaseMatrix::SetTranslation` (`-display origin`) so that the caller can draw into the child in its own space. This is how the composition draws a window's content into the magnifier bitmap per display.

### 0x7FF4E0E96D0 `CanReuseForThisFrame(bool forceNew, IRenderTargetInternal *target)` (97 lines)
Returns true when the existing children can be reused this frame: the requested display's compatible sub-RT exists (`GetCompatibleSubRenderTargetNoRefInternal`) and `CMetaRenderTarget::HasEnabledDeviceIndex` matches the target's device index.

### 0x7FF4E160460 `SetPosition(MilRectF const *rect)` (180 lines)
Moves the bitmap to a new screen position: recomputes each child's display intersection (`CDisplaySet::Display`, `GetDisplayIndexFromDisplayId`), updates the entries' offsets and active bytes, and recreates a child when the display changes. Not fully traced here.

### 0x7FF4E16019C `CaptureBits(UINT, MAGN_ADAPTERTEXTURE_OFFSET *, UINT, UINT, UINT, DXGI_FORMAT, bool, ColorSpace, UCHAR *dest)` (166 lines)
The magnifier/capture path (`MILCMD 74`): creates a `CClientMemoryBitmap` (`CClientMemoryBitmap::HrInit`) for the requested rectangle, finds the desktop target (`CComposition::GetDesktopTargetNoAddRef`) and the window target for the capture (`CSlaveHWndRenderTarget`), and copies each display's texture region into the destination through the adapter offsets (`MAGN_ADAPTERTEXTURE_OFFSET`: per-adapter texture offset list). Its results go to a `CaptureMetaRTBitsResponse` (see CComposition).

### 0x7FF4E160160 `GetBits(tagRECT *, IMILBitmap *, int, int)` (IMILBitmapSource slots) and 0x7FF4E160188 `GetSize(UINT *, UINT *)`
`GetSize` returns the bitmap's `w x h` (the rectangle of the object, from the children's union). `GetBits` returns `E_NOTIMPL`-class error in the IMILBitmap path (the 10-line body returns 0x80070005-class code, `(guess)`; the real read-back is done by `CaptureBits`).

### 0x7FF4E0E9698 `GetBitmapSource(IMILBitmapSource **)` returns 0; `GetCacheableBitmapSource` returns E_NOTIMPL (0x80004001).

### 0x7FF4E0E9600 `HrFindInterface(GUID const &, void **)` (74 lines)
Accepts the `IMILRenderTargetBitmap`, `IMILBitmapSource`, `IRenderTargetInternal` IIDs (see CBaseRenderTarget for the three base IIDs) and returns the matching sub-object; otherwise forwards to `CMetaRenderTarget::HrFindInterface`.

## Constants
| Value | Meaning |
|---|---|
| 0x70 (112) | header size before the entries |
| 104 (0x68) | entry size |
| 1024 | `GetType` |
| 0x80004001 | `E_NOTIMPL` (`GetCacheableBitmapSource`, `ProcessSection` stubs) |
| 0x80070005-class | `E_ACCESSDENIED`-class for `GetBits` (`(guess)`) |
| 0x461 (1121) | `CMetaRenderTarget::CreateRenderTargetBitmap` stack-capture line |
| `MAGN_ADAPTERTEXTURE_OFFSET` | magnifier per-adapter texture offset structure (other group) |
| `CaptureMetaRTBitsResponse` | response object created by CComposition for `CaptureBits` |

## Relationships
- Base: `CMetaRenderTarget`. Children: `CHwTextureRenderTarget` (one per display, see that doc).
- Created by: `CMetaRenderTarget::CreateRenderTargetBitmap` (the desktop's bitmap client) and `CComposition` (`MILCMD 75`, meta-bitmap create).
- Uses: `CDisplaySet` (display list), `CHwTextureRenderTarget::Create`, `CClientMemoryBitmap`, `CComposition::GetDesktopTargetNoAddRef`, `CSlaveHWndRenderTarget`, `CaptureBits` response plumbing.

## Open questions
1. `Init` (208 lines) and `SetPosition` (180 lines): the rectangle intersection rules per display and the child re-creation conditions need a line pass (0x7FF4E0EDD0C, 0x7FF4E160460).
2. `CaptureBits` (166 lines): the exact copy order and the `MAGN_ADAPTERTEXTURE_OFFSET` layout (other group) are not documented here.
3. The `GetBits` error code (`0x80070005`-class, 10-line body) needs the asm to confirm the value.
4. `+0x68` (m_pCaptureBuffer): writers not identified.

## Re-implementation (layer 8)

Authoritative over the first-pass text above.

`Init` and `UnInit` are public: `CSlaveOffScreenRenderTarget::ProcessUpdate` rebuilds in place. `GetBitmapSource` paths through `CBitmapOfDeviceBitmaps` fail until layer 10.

## OpenDWM: SliceFrom (PORT10)

`SliceFrom(const CMetaRenderTarget *pDesktop, const RECT &rcSource, POINT ptDest)`, for the magnifier's slicer
(`../../docs/magnifier-plan.md` §8; 10240 `CMagnifierRenderTarget::SliceRect` 0x1800EE260). This target is built from
the desktop target's entries, one per display, so entry i's texture is on display i's device. For each enabled entry that
holds its own sub-target, the part of `rcSource` (desktop coordinates) that display shows is copied into the texture at
`ptDest` moved by the part's place within `rcSource`, cut to the texture: `display.pDisplayRT->CopyRectTo` into the
sub-target found with `IID_CHwTextureRenderTarget` (a lost device's dummy has none and is skipped). Stops at the first
failed copy (line 1240).
