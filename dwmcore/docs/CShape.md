# CShape

**Base:** `CShapeBase` (CShapeBase.md) · **Implements:** the shape interface and the `IFigureBuilder` helpers (`AddNewFigure`)
· **Size:** at least 0x122 bytes (cache flags WORD at +0x120); the embedded first figure makes it about 0x130.
**Source:** `export/classes/CShape.c` (21 functions). Vtable `CShape::vftable` (CShapeBase slots; see below). Dtor `0x7FF4E0BA534`, ctor `0x7FF4E0BA9E0`.

## Purpose
An **editable list of figures**: the shape that drawing code builds up (`AddRect`, `AddRectangle`, `AddNewFigure`,
`AddFigure`, `AddShapeData`) and then fills, strokes, clips or combines. Each figure is a `CFigureData` (CFigureData.md).
The first figure is stored inside the shape (to avoid an allocation for the common single-figure case); further figures
are allocated from the process heap (`WPF::g_pProcessHeap`, 208 bytes each, the `CFigureData` size). The cached bounds
and the fill mode live in the shape too.

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | `void*` | vptr | `CShape::vftable` (CShapeBase's interface, see CShapeBase.md) |
| +0x08 | `CFigureData*[]` | m_figures | dyn array of figure pointers: data ptr +0x08, inline ptr +0x10, inline capacity +0x18 (DWORD, 2), capacity +0x1C (DWORD), count +0x20 (DWORD). Inline storage: 2 pointers at +0x28..+0x37. |
| +0x38 | `DWORD` | m_fillMode | `MilFillMode` returned by `GetFillMode` (default 1 = winding, set in the ctor) |
| +0x3C | `BYTE` | m_defaultFillable | value given to `IFigureBuilder::SetFillable` for every newly added figure (default 1) |
| +0x40 | `CFigureData` | m_firstFigure | the embedded first figure (0xD0 bytes, +0x40..+0x10F). Used when the list is empty (`AddFigure`); a heap figure is used for later additions. |
| +0x110 | `MilRectF` | m_cachedBounds | cached bounding box (left, top, right, bottom floats), valid when bit 0 of the WORD at +0x120 is set |
| +0x120 | `WORD` | m_cacheFlags | bit 0: cached bounds valid. `InvalidateCache` clears the word; `SetCachedBounds` sets bit 0 |

Notes on the offsets: the dtor destroys the embedded first figure's two dyn arrays directly, at +0x50 (its points array,
CFigureData +0x10) and +0xD8 (its segment-type array, CFigureData +0x98), without calling the figure's destructor. Heap
figures are deleted through their own vtable (`vt[0](1)`).

## Vtable
`CShape::vftable`: the CShapeBase interface (CShapeBase.md) with CShape's own overrides: `GetFigureCount`, `GetFigure`,
`AddFigure` (not virtual in the callers' view; through `IFigureBuilder`), `GetFillMode`, `HasHollows`, `IsEmpty`,
`GetCachedBoundsCore`, `SetCachedBounds`, `IsAxisAlignedRectangle`, `Transform`, and the `CShapeBase` tight-bounds entries.

## Methods
- `0x7FF4E0BA9E0 CShape()`: vptr; figures array with inline capacity 2; `m_fillMode = 1`; `m_defaultFillable = 1`;
  `CFigureData(&m_firstFigure)`; `m_cacheFlags = 1`; the cached rect zeroed. (The WORD at +0x120 is set to 1 in the
  ctor, meaning "valid" with a zero rectangle until the first `InvalidateCache`.)
- `0x7FF4E0BA534 ~CShape()`: deletes every heap figure (vector deleting call with `1` on each entry that is not the
  embedded one), then destroys the dyn arrays and restores the vptrs.
- `0x7FF4E0C7654 GetFigureCount()`: `m_figures.count`.
- `0x7FF4E0CCB30 GetFigure(uint i)`: `m_figures[i]` as `IFigureData*` (no bounds check).
- `0x7FF4E0CCC10 AddFigure(CFigureData *&out)` returns HRESULT:
  ```c
  if (count != 0) {                                    // not the first figure: heap-allocate
      f = g_pProcessHeap->Alloc(208); if (!f) hr = E_OUTOFMEMORY, error 160;  CFigureData(f);
  } else {
      f = &m_firstFigure;                               // reuse the embedded figure
      CShape+0x100 (WORD) = 0;                          // its m_flags
      CShape+0x68 (DWORD) = 0;                          // its points count (CFigureData +0x28)
      CShape+0xF0 (DWORD) = 0;                          // its segment-type count (CFigureData +0xB0)
  }
  append f to m_figures (DynArrayImpl::AddMultipleAndSet on growth; error 0xB0 / 0xBB, 163)
  InvalidateCache();
  f.SetFillable(m_defaultFillable);                    // IFigureBuilder slot 4 (+0x20) with byte +0x3C
  out = f; (on failure: the heap figure is released)
  ```
  The embedded figure is reused, so the first figure's flags are reset (the `WORD` at its +0xC0 = CShape +0x100).
- `0x7FF4E0CCCD0 InvalidateCache()`: `m_cacheFlags = 0`.
- `0x7FF4E0CCCE0 AddRect(const MilRectF &r, const CMILMatrix *m)` returns HRESULT: `AddFigure` (error 0x340), then
  `CFigureData::InitAsRectangle(fig, {left, top, right, bottom})` (error 0x343), then `fig.Transform(m)` if `m` is non-null.
  On failure the new figure is removed (`Abort`).
- `0x7FF4E0CCEA0 HasHollows()`: true iff some figure is **not** fillable (a hole): the loop returns 1 at the first figure
  with `IsFillable() == false`, and 0 when all figures are fillable or there are none.
- `0x7FF4E0CCF04 GetCachedBoundsCore(MilRectF &r)`: `valid = m_cacheFlags & 1`; if valid `r = m_cachedBounds`; returns `valid`.
- `0x7FF4E0CCF1C GetFillMode()`: `m_fillMode`.
- `0x7FF4E0CCFE0 SetCachedBounds(const MilRectF &r)`: `m_cachedBounds = r; m_cacheFlags |= 1`.
- `0x7FF4E0CDE40 IsAxisAlignedRectangle()`: true iff there is exactly one figure and it is an axis-aligned rectangle
  (its slot 10, `IFigureData::IsAxisAlignedRectangle`).
- `0x7FF4E0CE09C AddShapeData(const CShapeBase &src, const CBaseMatrix *m)` returns HRESULT: for each figure of `src`:
  `AddFigure` (error 1164) and `CFigureData::SetFrom(newFig, srcFig, m)` (error 1168). Copies a whole shape (with an
  optional transform) into this shape.
- `0x7FF4E0D20AC AddNewFigure(IFigureBuilder *&out)` returns HRESULT: `AddFigure(f)` (error 0xC9), then
  `out = (IFigureBuilder*)(f + 8)` (the builder interface of the new figure, which is at `CFigureData+8`).
- `0x7FF4E0D3020 Reset(bool releaseMemory)`: resets the fill mode to 1 (`m_fillMode`), the embedded figure's counts and
  flags, deletes the heap figures, sets the count to 0; if `releaseMemory`, shrinks the arrays to their inline size
  (`ShrinkToSize`, 8-byte and 1-byte elements). Invalidates the cache.
- `0x7FF4E115A30 HasGaps()`: true iff some figure has gaps (its slot 6 `HasGaps`).
- `0x7FF4E11DC98 IsEmpty()`: true iff every figure is empty (the loop stops at the first figure with segments).
- `0x7FF4E16CFE4 GetModifyFigure(uint i)`: `InvalidateCache()` and returns the figure `i` (so callers that modify a figure
  invalidate the cache).
- `0x7FF4E16D004 Transform(const CBaseMatrix *m)`: if `m` and not identity, and the shape has figures: `GetModifyFigure(i).Transform(m)`
  for every figure.
- `0x7FF4E16D074 Abort()`: deletes the last figure (vector deleting call, unless it is the embedded one), then `count--`.
- `0x7FF4E16D0BC AddRectangle(float x, float y, float w, float h)`: rectangle `{x, y, x+w, y+h}` passed to the virtual
  `AddRect` (slot 14, `+0x70`... the decompiled slot `+112` = offset 0x70 in the vtable) with a null matrix.

## Constants
| Value | Meaning |
|-------|---------|
| 208 | size of a heap-allocated `CFigureData` |
| default fill mode 1 | winding |
| default fillable 1 | new figures are fillable |
| cache flag bit 0 | cached bounds valid |
| error lines 160, 163, 0x340 (832), 0x343 (835), 0xC9 (201), 1164, 1168 | original source lines |

## Relationships
- Base `CShapeBase` (CShapeBase.md); figures `CFigureData` (CFigureData.md); figure construction through `IFigureBuilder`.
- `WPF::g_pProcessHeap` (the process heap wrapper; see WPF.md) for figures beyond the first.
- The subclass `CShapeBase::Combine`/`ClipWithRect` produce new CShape results (CShapeBase.md).

## Open questions
1. The 0x20-byte dyn array at CShape+0x128 (or the embedded-figure arrays, see the layout note): confirm which dyn arrays
   the dtor destroys at +0xD8 and +0x50 in the decompiler's index scale (embedded figure vs shape-level arrays).
2. `AddFigure`: the embedded-figure reset writes the WORD at +0x100 (CFigureData flags) and the two counts; confirm the
   exact set of fields that the reuse path must clear against the `CFigureData` layout (CFigureData.md).
3. Whether `Reset(true)` releases the heap figures in the same order as the dtor (the same loop in both).
