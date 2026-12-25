# CMetaRenderTarget

**Base:** none (the "meta" aggregate; abstract base of `CDesktopRenderTarget` and of `CMetaBitmapRenderTarget`) · **Implements:** `IMILRenderTarget` (primary vtable, offset 0), `IRenderTargetCreator` (+0x08) · **Size:** 0x30 bytes for the base part (`CMetaRenderTarget(MetaData *, count, CDisplaySet *)`), the display entries (104 bytes each) are owned by the `MetaData` buffer passed in · **Source:** export/classes/CMetaRenderTarget.c (28 functions). Summary depth for the replay methods (`Clear`, `DrawPath`, `DrawBitmap`, `BeginLayer`, `GetBits`, ...): the iteration pattern is described once and the per-method differences are listed.
**Vtables:** `CMetaRenderTarget::vftable{for IMILRenderTarget}` at 0x7FF4E179FB0, `CMetaRenderTarget::vftable{for IRenderTargetCreator}` at 0x7FF4E17EE48, primary `CMetaRenderTarget::vftable` at 0x7FF4E17B...(not in the group dump; sub-object only).

## Purpose
A **meta render target** holds an array of child render targets, one per display (or one per instance), and presents the **same interface** to its client. Every drawing call is replayed on each child, with the child's offset and clip: the client draws once in desktop coordinates, the meta target calls `DrawPath`, `DrawBitmap`, `Clear` and the rest on each display RT in turn (`CMetaIterator` produces the per-display offset and clipped rectangle). Queries (`GetPixelFormat`, `GetColorSpace`, `HasPremultipliedAlpha`, `GetNumQueuedPresents`) answer from the first enabled child.

It is the base of:
- `CDesktopRenderTarget` (desktop: children are `CHwDisplayRenderTarget`; see that doc), and
- `CMetaBitmapRenderTarget` (a meta target that is also an off-screen bitmap, used by magnifier capture; see that doc).

## Field layout (base part, offsets from the start of the CMetaRenderTarget sub-object)
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | vptr `{for IMILRenderTarget}` | | primary |
| +0x08 | vptr `{for IRenderTargetCreator}` | | `CreateRenderTargetBitmap` |
| +0x10 | `DWORD` | m_count | number of entries (displays or instances). Read by every replay loop. In the desktop object this is at desktop +0x20. |
| +0x18 | `DisplayEntry *` | m_entries | array of 104-byte entries (`MetaData` memory, zeroed by the ctor: `memset(m_entries, 0, 104 * m_count)`) |
| +0x20 | `BYTE` | m_flag20 | 0 in ctor; set by `CMetaIterator` paths and `UpdateValidContentBounds` `(guess: valid-content flag)` |
| +0x21 | `BYTE` | m_flag21 | 0 in ctor `(guess)` |
| +0x28 | `CDisplaySet *` | m_pDisplaySet | AddRef'd in the ctor (`_InterlockedAdd`), released in the destructor |

Entry (104 bytes; the same layout as in `CDesktopRenderTarget`): +0x00 child `IMILRenderTarget *` (AddRef'd by the owner), +0x08 active byte, +0x0C/+0x10 display origin (x, y), +0x14..+0x24 display rectangle, +0x38 `IRenderTargetHWNDInternal *` (child+0x570 for HW display children), +0x40 transient create output, +0x48 clip rectangle (see CDesktopRenderTarget for the desktop's use). `CMetaIterator` reads the origin and the rectangle as described.

## Vtable
`CMetaRenderTarget::vftable{for IMILRenderTarget}` (0x7FF4E179FB0): +00/+08/+10 `_purecall` (QI/AddRef/Release supplied by the concrete class), +18 `GetPixelFormat` (0x7FF4E0E5B2C), +20 `HasPremultipliedAlpha` (0x7FF4E161C80), +28 no-op stub, +30 `GetColorSpace` (0x7FF4E161CD0), +38 `CFlipChain::ProcessSection` (E_NOTIMPL stub), +40 `_purecall` (GetBounds, implemented by the subclass), +48 `Clear` (0x7FF4E0BDD98), +50 `Begin3D` (0x7FF4E0EADC0), +58 `End3D` (0x7FF4E0EAF18), +60 `GetDeviceTransform` (0x7FF4E161990), +68 `DrawBitmap` (0x7FF4E1619E4), +70 `DrawMesh3D` (0x7FF4E0EA184), +78 `DrawPath` (0x7FF4E0C0D0C), +80 `DrawInfinitePath` (0x7FF4E161B30), +88 `BlurShapes` (0x7FF4E0C9EF0), +90 `DrawMesh2D` (0x7FF4E0D4300), +98 `DrawGlyphs` (0x7FF4E0D54F0), +A0 `CFlipChain::ProcessSection` stub (`DrawVideo`), +A8 `ColorKey` (0x7FF4E161D28), +B0 `BeginLayer` (0x7FF4E0CD760), +B8 `EndLayer` (0x7FF4E0CD4E4), +C0 `EndAndIgnoreAllLayers` (0x7FF4E0B64CC), +C8 `GetBits` (CMetaBitmapRenderTarget's for the bitmap subtype; CMetaRenderTarget 0x7FF4E10C384), +D0 `GetType` (1024, inherited), +D8 `GetRealizationCacheIndex` (0x7FF4E161D1C, returns `0xFFFFFFFF`: no single cache), +E0 `GetNumQueuedPresents` (0x7FF4E161E7C), +E8 `TMemBlock` ctor (junk), +F0 `CDummyRenderTarget::GetDisplayId` (stub: DisplayId::None), +F8 `ReadTexture` (0x7FF4E161F24), +100 scalar deleting destructor (0x7FF4E1618C0), +108 `CFlipChain::ProcessSection` stub (`BeginLayerInternal` is not supported on the meta level).

`CMetaRenderTarget::vftable{for IRenderTargetCreator}` (0x7FF4E17EE48): `CreateRenderTargetBitmap` (0x7FF4E0EDB00).

## Methods

### Replay pattern (Clear, DrawPath, DrawBitmap, DrawMesh2D, DrawMesh3D, DrawGlyphs, DrawInfinitePath, BlurShapes, ColorKey, BeginLayer, Begin3D)
```
CMetaIterator it(metaData, ...);     // one per call
it.PrepareForIteration();            // checks whether the target is a CMetaBitmapRenderTarget
while (it.SetupForNextInternalRT(&rt)) {   // next child, with offset and clip applied
    rt-><same method>(args...);      // e.g. DrawPath(state, brush, shape, realizer, realizer)
}
~it;
```
`SetupForNextInternalRT` advances the iterator: it returns the child RT for the next display whose rectangle intersects the request, translates the content by `(entry.x, entry.y)` (the `(-entry+12/+16)` offsets in the desktop coordinate system), and intersects the clip with the display rectangle (`TMilRect::Intersect`). Each replay call returns the first error it sees (`v10` etc.); the replay loop stops on the first failure.

Per method: `Clear` also calls `UpdateValidContentBounds(metaData, clip)` (0x7FF4E161900). `DrawPath` and `BlurShapes` run the replay with the realizer already prepared for the first display. `BeginLayer` (156 lines) sets the layer on every child with `CBaseMatrix::SetToIdentity` for the layer transform, and `EndLayer` (0x7FF4E0CD4E4) and `EndAndIgnoreAllLayers` (0x7FF4E0B64CC) forward to the children. `Begin3D`/`End3D` forward to the children and track the active state.

### 0x7FF4E0EF8B8 `CMetaRenderTarget(MetaData *md, UINT count, CDisplaySet *set)`
Sets `m_count`, the two vptrs, `m_entries = md`, `m_pDisplaySet = set` (AddRef), flags 0, zeroes `104*count` bytes of entries.

### 0x7FF4E0EF974 `~CMetaRenderTarget()`
Releases `m_pDisplaySet` (`CDisplaySet::Release`).

### 0x7FF4E0E5B2C `GetPixelFormat(DXGI_FORMAT *out)`
`*out = DXGI_FORMAT_UNKNOWN` (0); finds the first entry with the active byte set and returns `child->GetPixelFormat(out)` (vtable +0x18). No active entry -> S_OK with unknown format.

### 0x7FF4E161C80 `HasPremultipliedAlpha()`, 0x7FF4E161CD0 `GetColorSpace()`
Both return the first active child's answer (`child->+0x20` and `child->+0x30`). No active child -> 0 (not premultiplied; colour space 0).

### 0x7FF4E0E9B60 `HasEnabledDeviceIndex(UINT index)`
True when some active entry's child has `GetRealizationCacheIndex() == index` (`child->+0xD8`); used by the device-indexed bitmap caches.

### 0x7FF4E0EDB00 `CreateRenderTargetBitmap(w, h, usage, flags, DXGI_FORMAT *fmt, alpha, colourSpace, void **sharedHandle, IMILRenderTargetBitmap **out)`
Creates a `CMetaBitmapRenderTarget` (`CMetaBitmapRenderTarget::Create(w, h, this->count, this->entries, this->set, ...)`, error line 1121 = 0x461) and returns it through `out`. This is how the magnifier gets an off-screen copy of the desktop.

### 0x7FF4E10C384 `GetBits(RECT *, IMILBitmap *, int, int)` (137 lines)
Copies the desktop contents of the rectangle into the caller's bitmap: for each display, `child->GetBits` with the rectangle clipped to that display and offset by the display origin; the results are combined and the first error returned.

### 0x7FF4E161900 `UpdateValidContentBounds(MetaData &, CAliasedClip const &)`
Updates the bounding box of valid content for the meta target (used by the next present decision), from the clip and each child's bounds.

### 0x7FF4E161990 `GetDeviceTransform()`
Returns the device transform of the first child (a `CMILMatrix *`; the meta target has no transform of its own).

### 0x7FF4E161F24 `ReadTexture()`
Forwards to each child (`CHwDisplayRenderTarget::ReadTexture`) for debugging read-back.

### 0x7FF4E161E7C `GetNumQueuedPresents(UINT *)`
Sums the children's queued presents (`child->+0xE0`) or returns the first (`(guess)`: read the loop).

### 0x7FF4E0B5970 `HrFindInterface(GUID const &, void **)` (62 lines)
Interface query for the meta level: accepts `IMILRenderTarget`/`IRenderTargetInternal`-style IIDs (see CBaseRenderTarget for the three accepted IIDs) and returns the object.

## Constants
| Value | Meaning |
|---|---|
| 104 (0x68) | entry size |
| 0x30 | base object size (`CMetaRenderTarget` fields up to +0x28) |
| 1024 | `GetType` (inherited) |
| 0xFFFFFFFF | `GetRealizationCacheIndex`: no single cache index |
| 0x461 (1121) | stack-capture line in `CreateRenderTargetBitmap` |
| 0x80004001 | `E_NOTIMPL` (`CFlipChain::ProcessSection` stub in `BeginLayerInternal` / `DrawVideo` slots) |

## Relationships
- Subclasses: `CDesktopRenderTarget` (see its doc, which owns the entries and the display set), `CMetaBitmapRenderTarget` (magnifier bitmap, see its doc).
- Uses: `CMetaIterator` (per-display replay, see its doc), `CMetaBitmapRenderTarget::Create`, `CDisplaySet::Release`.
- Children: `CHwDisplayRenderTarget` on the desktop, `CDummyRenderTarget` as the empty child (its `GetDisplayId` is shared with this class's vtable slot +0xF0).

## Open questions
1. The exact primary vtable address (the group dump lists only the `{for IMILRenderTarget}` and `{for IRenderTargetCreator}` sub-objects): search `vtables.txt` for `CMetaRenderTarget::`vftable'` without annotation.
2. `m_flag20` / `m_flag21`: writers in `UpdateValidContentBounds` and `CMetaIterator::PrepareForIteration` not traced in full.
3. `GetNumQueuedPresents` aggregation rule (sum vs first): read 0x7FF4E161E7C.
4. The 137-line `GetBits` combination rule for overlapping displays: read 0x7FF4E10C384.

## Re-implementation (layer 8)

Authoritative over the first-pass text above.

`MetaData` is 104 bytes: +0 internal RT, +8 enabled, +9 occluded, +0xC origin, +0x14 local rect, +0x24 virtual rect, +0x38 HWND interface or bitmap, +0x40 display RT or indices, +0x48 display rect, +0x58 valid content. `MAGN_ADAPTERTEXTURES` +0x08/+0x0C are the width and height.

## OpenDWM's filter-effect passes (`FilterEffects.md`, D7d)

Not in the original. `DrawFilterEffectPass(pass)` (non-virtual, reached through the free `DrawFilterEffectPass`, which
takes `GetMetaRenderTarget`): the pass on each enabled sub-target, moved into its coordinates (its origin, when
`m_fTranslate`), through the free function again (line 42321). A sub-target sees only its own part of the inputs, so an
effect that reads across displays is cut at a display's edge.

## OpenDWM's primitive meshes (`PrimitiveMesh.md`, D7c-edges)

Not in the original. `FillPrimitiveMesh(context state, mesh, fill)` (non-virtual, reached through the free
`FillPrimitiveMesh`): the mesh on each enabled sub-target, as `DrawPath` replays a path (`CMetaIterator` moves the
context state's world into the sub-target's coordinates), through the free function again (lines 42521-42523); then the
fill's meta intermediates are restored (`RestoreMetaIntermediates`).
