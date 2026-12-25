# CMetaIterator

**Base:** none · **Implements:** none (stack helper; no vtable) · **Size:** not recovered (the fields used reach +0xC4); constructed on the caller's stack by every meta replay method
**Source:** export/classes/CMetaIterator.c (4 functions; the constructor and `SetupForNextInternalRT` were read in this pass, the destructor is a plain release)

## Purpose
The per-display iterator used by the meta render targets (`CMetaRenderTarget`, `CDesktopRenderTarget`, `CMetaBitmapRenderTarget`) to replay one drawing call on every display. Each iteration yields:
- the child render target of the next display (`IRenderTargetInternal`),
- the transform that moves the content from the meta (desktop) coordinates to that display (`-entry.x, -entry.y`),
- the clip, intersected with the display's rectangle.

The caller writes the usual loop:
```
CMetaIterator it(metaData, ..., clip, rect, ...);   // constructor
it.PrepareForIteration();                          // checks the bitmap case
while (it.SetupForNextInternalRT(&child)) child->Draw...(...);
```
The iterator lives on the stack; it is not a COM object.

## Field layout (partly recovered; offsets from the iterator, byte values from the pseudocode's `this[n]` forms)
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x18 | `BYTE` | m_hasSet | 1 when `PrepareForIteration` found a display set |
| +0x20 | `CDisplaySet const *` | m_pSet | the display set of the meta target (`this[4]`) |
| +0x28 | `DWORD` | m_count | display count (`set+48`, copied in `PrepareForIteration`) |
| +0x2C | `DWORD` | m_countBis | `set+52` `(guess: second count, e.g. modes)` |
| +0x30 | `BYTE` | m_useRect | the request rectangle is valid |
| +0x34 .. +0x43 | `float[4]` (L,T,R,B) | m_rect | request rectangle copy (`sc_rcEmpty` when not used) |
| +0x58 | `BYTE` | m_rectCopied | set when the rectangle is copied in `PrepareForIteration` |
| +0x68 .. +0x7B | `float[5]` | m_rectCopy | copy of the caller's 20-byte rectangle (`memcpy 0x14`) |
| +0x98 | `QWORD` | m_pChild | current child (`IRenderTargetInternal *`, AddRef'd by `SetupForNextInternalRT`, released by the destructor) |
| +0xA0 | `BYTE` | m_isBitmap_copy | copy of +0x30 `(guess)` |
| +0xB0 | `QWORD` | m_pResult | per-iterator result record; its first byte is set to 1 when the child is a `CMetaBitmapRenderTarget` `(guess)` |
| +0xB8 | `DisplayEntry *` | m_entries | the meta target's entry array (104 bytes each); `SetupForNextInternalRT` reads the display origin at entry +0x0C/+0x10 and the rectangle at +0x14..+0x24 |
| +0xC4 | `DWORD` | m_index | current display index (`this[49]`), initialised to 1 in the constructor `(guess)` |

Fields not listed here are the clip copy and the intersection results; their offsets are not fully recovered.

## Methods

### 0x7FF4E0BBA78 `CMetaIterator(MetaData *md, UINT count, UINT index, bool useClip, CDisplaySet const *set, CAliasedClip *clip, MilRectF const **rect, CMultiOutSpaceMatrix *xform, ...)`
1. Chooses the display list: when `useClip` is set and an explicit entries pointer is not given, `entries = a10 + 256` (or `+360` when `a10+321` is 0): the layout of the meta target's inline state, `(guess)`.
2. Copies the request rectangle (`*rect`, when non-empty) into +0x34..+0x44 and sets `m_useRect`; otherwise the empty rectangle. When `m_useRect` is set, the caller's pointer is redirected to the iterator's own rectangle (`*rect = this+0x44`).
3. `m_index = 1`, `m_clip = clip`; `m_pTargetInfo = a7 + 332` (when `a10` is given) (guess).

### 0x7FF4E0BBB94 `PrepareForIteration()`
1. If the display-set pointer is set: copies `count` and the second count from `set+48`/`set+52`, sets `m_hasChild = 1`; else clears the entry pointer.
2. Copies the request rectangle into the iterator rectangle if it is valid (non-empty and `left < right`, `top < bottom`).
3. QueryInterface of the child for `IID_CMetaBitmapRenderTarget` (`child->QI`): when it succeeds, `m_isBitmap = 1`; `E_NOINTERFACE` (-2147467262 = 0x80004002) is not an error (sets `hr = 0`). Errors are stack-captured (lines 0x81 = 129, 0x97 = 151, 0xAE = 174).

### 0x7FF4E0C0E5C `SetupForNextInternalRT(IRenderTargetInternal **child)` (119 lines)
Advances to the next display (`m_index` from 0 upward) and produces the child:
1. For the current entry: the translation is `(display.x, display.y)` (entry +0x0C/+0x10) subtracted from the iterator's origin, written into the child's transform `(*(child+8)+48, +52)` (the child's `CMILMatrix` translation).
2. If `m_useRect`: `layerRect = rect ∩ displayRect` (`TMilRect<float>::Intersect`, display rectangle at entry +0x14..+0x24); the clip is then intersected with it.
3. If the intersection is empty, the function moves on to the next display (the loop in the function); otherwise it returns the child (`IRenderTargetInternal *`) through `child` and `S_OK`.
4. Returns `S_FALSE`-class (`1`) when no more displays (`(guess)`).
5. Settings: `CDisplaySet::GetDisplaySettings(index)` is called only when the caller asked for the gamma/colour path (not in the common case).

### 0x7FF4E0BDEF4 `~CMetaIterator()` (32 lines)
Releases the child reference it AddRef'd during `SetupForNextInternalRT` (if any) and restores the caller's clip state.

## Constants
| Value | Meaning |
|---|---|
| 104 (0x68) | display entry stride used by `SetupForNextInternalRT` |
| 332 (0x14C), 360 (0x168), 256 (0x100), 321 (0x141) | offsets inside the meta target's inline state (the `CMetaRenderTarget` / `CDesktopRenderTarget` layout, see those docs) |
| 0x80004002 | `E_NOINTERFACE` (QI for `IID_CMetaBitmapRenderTarget` on a plain child), not an error |
| 129, 151, 174 | `PrepareForIteration` stack-capture lines |

## Relationships
- Used by: `CMetaRenderTarget` (Clear, DrawPath, DrawBitmap, DrawMesh2D, DrawMesh3D, DrawGlyphs, DrawInfinitePath, BlurShapes, ColorKey, BeginLayer, Begin3D: each builds one iterator), `CDesktopRenderTarget` (through `CMetaRenderTarget`), `CMetaBitmapRenderTarget`.
- Uses: `CDisplaySet` (`GetDisplaySettings`), `TMilRect` intersection helpers, the entry arrays of the meta target.

## Open questions
1. The constructor's eleven arguments are only partly named (`MetaData *`, count, index, bool, `CDisplaySet const *`, `CAliasedClip *`, rectangle pointer, transform/`CMultiOutSpaceMatrix`, plus two pointers used for the layer state). Name them from the callers in `CMetaRenderTarget::DrawPath` (0x7FF4E0C0D0C).
2. The exact `SetupForNextInternalRT` return convention (child pointer vs. `1` for done) and the `Intersect` result test: read the loop in the asm of 0x7FF4E0C0E5C.
3. `m_index` (+0xC4) starts at 1 in the constructor and `SetupForNextInternalRT` reads it: confirm the increment point.
