# CCompoundShapeNoRef

**Base:** `CShapeBase` (CShapeBase.md) · **Implements:** the shape interface; a **non-owning** list of child shapes whose
figures are presented as one concatenated figure sequence · **Size:** at least 0x6A bytes (last precomputed flag at +0x69;
the bounds rectangle at +0x50).
**Source:** `export/classes/CCompoundShapeNoRef.c` (17 functions). Its vtable is the CShapeBase interface with CCompoundShapeNoRef
overrides (see Vtable).

## Purpose
A compound shape is a **view**: it holds pointers to several child shapes (`CShapeBase*`), and does not own or reference-count
them ("NoRef": the children must outlive the compound). Its figures are the children's figures, in order: figure `i` of
the compound is the `i - offset`-th figure of the child that owns that index. Used for a drawing that is a set of
geometries drawn with one brush or one clip.

On construction (`SetShapeDatasNoRef`) the properties needed by the shape interface are **precomputed** once
(`WalkShapesAndPrecomputeProperties`): figure count, gaps, holes, emptiness, axis-aligned rectangle, region, and the union of
the children's fill bounds. Later calls (`HasHollows`, `IsEmpty`, ...) return the precomputed values, so the children must
not change while the compound is in use.

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | `void*` | vptr | `CCompoundShapeNoRef::vftable` (CShapeBase interface) |
| +0x08 | `CShapeBase*[]` | m_children | dyn array of child shape pointers, non-owning: data +0x08, inline ptr +0x10, inline capacity +0x18 (DWORD), capacity +0x1C (DWORD), count +0x20 (DWORD). Inline storage at +0x28. |
| +0x50 | `MilRectF` | m_fillBounds | union of the children's fill bounds (left, top, right, bottom floats), written by `WalkShapesAndPrecomputeProperties`; also returned by `GetCachedBoundsCore` (the cache *is* the fill bounds) |
| +0x60 | `DWORD` | m_figureCount | precomputed total figure count (`GetFigureCountInternal`) |
| +0x64 | `BYTE` | m_hasGaps | precomputed `HasGapsInternal` |
| +0x65 | `BYTE` | m_hasHollows | precomputed `HasHollowsInternal` |
| +0x66 | `BYTE` | m_isEmpty | precomputed `IsEmptyInternal` |
| +0x67 | `BYTE` | m_isAxisAligned | precomputed `IsAxisAlignedRectangleInternal` |
| +0x68 | `BYTE` | m_isRegion | precomputed `IsARegionInternal` |
| +0x69 | `BYTE` | m_precomputed | 1 once `WalkShapesAndPrecomputeProperties` succeeded |

Size: at least 0x6A bytes.

## Vtable
`CCompoundShapeNoRef::vftable` (CShapeBase interface, slot = offset/8): `HasHollows` (`0x7FF4E0C7764`), `GetCachedBoundsCore`
(`0x7FF4E0C7770`), `GetFigureCount` (`0x7FF4E0CC688`), `IsARegion` (`0x7FF4E0CC6A0`), `GetFigure` (`0x7FF4E0CC6AC`), `HasGaps`
(`0x7FF4E0D3870`), `IsEmpty` (`0x7FF4E0D387C`), `IsAxisAlignedRectangle` (`0x7FF4E10B810`); the rest are CShapeBase's.

## Methods
- `HasHollows()`, `IsARegion()`, `HasGaps()`, `IsEmpty()`, `IsAxisAlignedRectangle()`, `GetFigureCount()`: return the
  precomputed flags/count (`+0x65`, `+0x68`, `+0x64`, `+0x66`, `+0x67`, `+0x60`).
- `0x7FF4E0C7770 GetCachedBoundsCore(MilRectF &r)` returns 1: `r = m_fillBounds` (the precomputed fill bounds; the compound is
  always "cached").
- `0x7FF4E0CC6AC GetFigure(uint i)` returns `IFigureData*`: walks the children: `n = child.GetFigureCount()` (slot 4);
  while `n <= i` subtract and go to the next child; then `child.GetFigure(i)` (slot 5) with the remaining index. No bounds check.
- `0x7FF4E0CC714 GetFigureCountInternal()`: sum over children of `GetFigureCount()` (slot 4).
- `0x7FF4E0CC770 HasGapsInternal()`: true iff some child has gaps (`child.vt[+0x08]`, slot 1 `HasGaps`/`IsClosed` by the table;
  the walk uses the child's `+0x08` slot as the gaps query, see open question 1).
- `0x7FF4E0CC7D4 HasHollowsInternal()`: true iff some child `HasHollows` (slot 2).
- `0x7FF4E0CC838 IsEmptyInternal()`: true iff every child `IsEmpty` (slot 3); true for zero children.
- `0x7FF4E0CC898 IsARegionInternal()`: true iff every child `IsARegion` (slot 10); true for zero children.
- `0x7FF4E0CC900 IsAxisAlignedRectangleInternal()`: true iff exactly one child and that child's slot 7 (`+0x38`) is true
  (the child's "axis-aligned" query in this table; see open question 2).
- `0x7FF4E0CC930 SetShapeDatasNoRef(CShapeBase **shapes, uint n)` returns HRESULT: appends the non-null shapes to
  `m_children` (growth through `DynArrayImpl::AddMultipleAndSet`, error 187 / 176), then `WalkShapesAndPrecomputeProperties()`
  (error 392). Null entries are skipped; the children are not copied.
- `0x7FF4E0CC9E0 WalkShapesAndPrecomputeProperties()` returns HRESULT: computes the count, gaps, hollows, empty, axis-aligned,
  region flags (the six functions above) and `GetFillBoundsInternal(m_fillBounds)` (error 0x1A6 = 422 on failure); sets
  `m_precomputed = 1` on success.
- `0x7FF4E0CCA5C GetFillBoundsInternal(MilRectF *out)` returns HRESULT: `out = TMilRect::sc_rcEmpty`; for each child:
  `child.GetFillBounds`... (slot 12 `GetTightBounds(rect)` through the decompiled slot `+0x60`); each child's rectangle
  is united into `out` (`TMilRect::Union`). Error 0x1E5 (485) on a child failure.

## Constants
| Value | Meaning |
|-------|---------|
| `TMilRect::sc_rcEmpty` | the empty rectangle used as the union seed |
| error 0x1A6 (422), 0x1E5 (485), 187, 176, 388, 392 | original source lines |

## Relationships
- Base `CShapeBase` (CShapeBase.md). Children: any `CShapeBase` (CShape, CPathGeometryData, another compound).
- `TMilRect::Union` (TMilRect.md), `DynArrayImpl<0>` (DynArrayImpl.md).

## Open questions
1. The byte-flag slots of the child used in `HasGapsInternal` (`+0x08`, slot 1) and `IsAxisAlignedRectangleInternal`
   (`+0x38`, slot 7): the CShapeBase interface names these as `IsClosed` (slot 1) and folded/unused (slot 7). Verify the
   names in the child implementations: the walk may be calling a different interface slot than the name suggests. Check
   the asm of `0x7FF4E0CC770` and `0x7FF4E0CC900`.
2. Whether the precomputed flags are invalidated when a child changes (no invalidation exists here; the children are
   assumed immutable while the compound is used).
3. The `GetFillBoundsInternal` child call slot (`+0x60`, slot 12 `GetTightBounds(rect)`): confirm the arguments.
