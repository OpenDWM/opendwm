# CShapeBase

**Base:** none · **Implements:** the shape interface (abstract vtable at `0x7FF4E1798B0`, slots 1..7 `_purecall`, see
Vtable) · **Size:** not determined here (no own data fields are written in this file; the subclasses define the storage).
**Source:** `export/classes/CShapeBase.c` (13 functions). Vtable `0x7FF4E1798B0` (scalar deleting dtor at `0x7FF4E149F14`).

## Purpose
The common base of the geometry shapes used by the drawing code: `CShape` (an editable list of figures, CShape.md),
`CPathGeometryData` (a view of a MIL path geometry, PathGeometryData.md), `CCompoundShapeNoRef` (a combination of shapes,
CCompoundShapeNoRef.md). The base implements every algorithm that works on "a shape made of figures": bounds (tight,
cached, loose, fill), population of the scanner (`Populate`), choice of fill tessellator (`SetupFillTessellator`), the
boolean combination of two shapes (`Combine`, through `CBoolean`/`CScanner`), clipping to a rectangle (`ClipWithRect`), and
the absolute tolerance used by the scanner.

The subclasses provide the figure list through the virtual interface below.

## Virtual interface (as used by CShapeBase; slot = offset/8)
| Slot | Offset | Method | Provided by (example) |
|------|--------|--------|------------------------|
| 0 | +0x00 | scalar deleting dtor | |
| 1 | +0x08 | `HasGaps()` | PathGeometryData: geometry flag 0x4, CShape::HasGaps |
| 2 | +0x10 | `HasHollows()` | PathGeometryData (flag 0x8), CShape::HasHollows |
| 3 | +0x18 | `IsEmpty()` | PathGeometryData, CShape::IsEmpty |
| 4 | +0x20 | `GetFigureCount()` | PathGeometryData (count at geom+0x28), CShape::GetFigureCount |
| 5 | +0x28 | `GetFigure(uint i)` returns `IFigureData*` | PathGeometryData::GetFigure, CShape::GetFigure |
| 6 | +0x30 | `GetFillMode()` returns `MilFillMode` | PathGeometryData::GetFillMode, CShape::GetFillMode |
| 7 | +0x38 | `IsAxisAlignedRectangle()` | CShape, CRectangle, CParallelogram, CCompoundShapeNoRef (Combine's rectangle fast path) |
| 8 | +0x40 | `GetCachedBoundsCore(MilRectF &)` returns bool (true if the cache is valid) | PathGeometryData, CShape::GetCachedBoundsCore |
| 9 | +0x48 | `SetCachedBounds(const MilRectF &)` | PathGeometryData, CShape::SetCachedBounds |
| 10 | +0x50 | `IsARegion()` | PathGeometryData (flag 0x10) |
| 11 | +0x58 | `GetTightBounds(MilRectF &, const CMILMatrix *m, double tol, bool exact, bool onlyFillable)` returns HRESULT | `CShapeBase::GetTightBounds` (full overload) |
| 12 | +0x60 | `GetTightBounds(MilRectF &)` returns HRESULT | `CShapeBase::GetTightBounds(rect)` (calls slot 11 with matrix 0) |

MSVC gives overloaded virtual functions their slots in **reverse declaration order**, so `src/CShapeBase.h` declares the
one-argument `GetTightBounds` first to put the five-argument overload at +0x58. The differential tests call the original's
shapes through our vtable declaration, which is how the swapped slots were found.

Slot 2 (`HasHollows`) and the `IsAxisAlignedRectangle` test of CShape (CShape.md) decide the bounds path below.

## Methods

### `0x7FF4E0B7594 GetTightBounds(MilRectF &r)` returns HRESULT
`return this->vt[11](this, &r, 0, 0, 0)` (the full overload with no matrix, see the decompiled call).

### `0x7FF4E0B945C GetTightBounds(MilRectF &r, const CMILMatrix *m, double tol, bool exact, bool onlyFillable)` returns HRESULT
```c
if ((m && !m->IsTranslateOrScale()) || this->vt[2]() /* HasHollows */) {
    hr = GetFillBounds(r, onlyFillable, m);      // exact: union of the figure bounds (CBounds), error 1070
} else {
    hr = GetCachedBounds(r);                     // cached rect of the whole shape, error 1061
    if (hr >= 0 && m) m->Transform2DBounds(r, r); // transform the rectangle corners (translate/scale only)
}
```
The `tol` and `exact` parameters are passed through `CShapeBase::GetFillBounds` in the original as the 'onlyFillable' flag
(the decompiled call passes the bool `a6`); `tol` is unused in this path (open question 2).

### `0x7FF4E0B9514 GetCachedBounds(MilRectF &r)` returns HRESULT
If the subclass has no valid cache (`vt[8]` returns false): `GetFillBounds(v, 0, null)` (error 0x492), then
`vt[9](v)` (SetCachedBounds). Then `r = v`. Returns 0 when the cache is valid.

### `0x7FF4E0C0BE8 SetupFillTessellator(const CBaseMatrix *m, CBufferDispenser *buf, CFillTessellator **out)` returns HRESULT
Chooses the fill strategy for this shape (the result object is allocated from `buf`, 0x18 bytes each, aligned 8):
1. `*out = NULL`.
2. If `vt[10]()` (`IsARegion`): `CRegionFillTessellator(this, m)` (`0x18` bytes). Error 156 on allocation failure.
3. Else scan the figures: count the fillable ones (`IFigureData::IsFillable`, slot 8) and remember the last one.
   - If there are no figures, or none fillable: return `0x08980002` (success code meaning "nothing to fill"; the caller
     skips the shape).
   - If exactly one fillable figure and it is a parallelogram (`IFigureData` slot 9 `IsAParallelogram`): `CRectFillTessellator(figure, m)`
     (error 188).
   - Otherwise: `CGeneralFillTessellator` (the object stores `m` at +0x08, `this` at +0x10, vptr `CGeneralFillTessellator::vftable`), error 196.
Returns 0 on success.

### `0x7FF4E0C7B40 GetTightBoundsNoBadNumber(MilRectF &r, const CMILMatrix *m, double tol, bool exact, bool onlyFillable)`
Calls the tight bounds (`vt[11]`). If the result is `-2003304438` (0x8898000A, a non-finite extent): returns `0` and sets
`r` to four QNaNs (so that the caller can detect "no bounds"). Other errors are reported with line 0x3FA (1018).

### `0x7FF4E0CD3B0 GetFillBounds(MilRectF &r, bool onlyFillable, const CMILMatrix *m)` returns HRESULT
`CBounds b = {+DBL_MAX, -DBL_MAX, +DBL_MAX, -DBL_MAX}` (the double constants `1.797693134862316e308`); `UpdateBounds(b,
onlyFillable, m)` (error 1105); `CBounds::SetRect(b, r)` (error 1107). Returns the error code.

### `0x7FF4E0CD430 UpdateBounds(CBounds &b, bool onlyFillable, const CMILMatrix *m)` returns HRESULT
For each figure `i` (`GetFigure(i)`, slot 5): if `!onlyFillable || fig.IsFillable()` (slot 8), `CFigureBase(fig).UpdateBounds(b, m)`
(CFigureBase.md). Error 0x472 (1138) on failure; stops at the first failure.

### `0x7FF4E0D08F0 Populate(IPopulationSink *sink, const CBaseMatrix *m)` returns HRESULT
```c
sink.SetFillMode(this.vt[6]());                     // IPopulationSink slot 6 (+0x30)
for (i = 0; i < GetFigureCount(); i++) {
    fig = GetFigure(i);
    if (fig.IsFillable())                           // only fillable figures are scanned
        CFigureBase(fig).Populate(sink, m);         // error 0xEB (235)
}
```

### `0x7FF4E0D2A18 Combine(const CShapeBase *a, const CShapeBase *b, MilCombineMode mode, CShape *result, const CMILMatrix *ma, const CMILMatrix *mb, double tol, bool)` returns HRESULT
The boolean combination of two shapes (union, intersect, xor, exclude), output into `result`:
1. Arguments checked (error 481, `E_INVALIDARG`).
2. **Fast path** (mode 1 = intersect, both `IsAxisAlignedRectangle`): `IntersectAxisAlignedRectangles(a, b, result, ...)`; if it
   produced the answer (`done`), return.
3. Tight bounds of both shapes (`vt[11]`, errors 508, 509) and their union (min/max of the four coordinates; errors none).
4. Working tolerance: `extent = max(union.width, union.height)`; `tol' = max(tol, extent * 1e-12)` (the same rule as
   `GetAbsoluteTolerance`).
5. A `COutline` built on `result` with tol' (`COutline::COutline`), its vtable replaced by `CBoolean::vftable`
   (the boolean variant of the outline scanner, see COutline.md), its classifier `CBoolean::CBooleanClassifier(mode)`.
6. `SetWorkspaceTransform(scanner, union)` (error 530). If the union is non-empty:
   `Populate(a, scanner, null)` (error 535) → `CChainPool::SetNext()` on the scanner's pool (marks the start of the second
   operand; error 538) → `Populate(b, scanner, mb)` (error 539) → `Scan()`.
7. The scanner's junction hooks write the result figures into `result`. Destroy the scanner (`~CScanner`).

The classifier decides for each boundary whether it belongs to the result: this is where the mode (union/intersect/...)
is applied (see CBoolean__CBooleanClassifier.c, and CBoolean in the notes).

### `0x7FF4E16C5F0 ClipWithRect(const CShapeBase *a, const CRectF<DeviceHPC> *rect, CShape *result, const CMatrix<LocalRenderingHPC, DeviceHPC> *m, double tol, bool)` returns HRESULT
Clips the shape to a rectangle: the rectangle is converted to a shape (`CShape`) and combined with `a` in intersect mode
through `Combine` (or the axis-aligned fast path). Uses the same tolerance rule. (Not fully read in this pass.)

### `0x7FF4E16C83C IntersectAxisAlignedRectangles(const CShapeBase &a, const CShapeBase &b, CShape *result, const CMILMatrix *ma, const CMILMatrix *mb, int *done)` returns HRESULT
Intersects two axis-aligned rectangles directly (no scanner): the intersection rectangle is written as one figure of `result`
(`CShape::AddRect`), `done = 1`. If the rectangles do not overlap, `result` is empty and `done = 1`. Otherwise `done = 0` for
the scanner path. (Summary of the branches; the arithmetic is min/max of the corner coordinates.)

### `0x7FF4E16C994 GetLooseBounds(MilRectF &r, const CBaseMatrix *m)` returns HRESULT
`GetCachedBounds(r)` (error 0x3AF on failure: line 943); if `r` is non-empty (`r.left < r.right && r.top < r.bottom`) and `m`,
`m->Transform2DBounds(r, r)`. The "loose" bounds are the cached bounds (no exact fill bounds).

### `0x7FF4E16CA40 GetAbsoluteTolerance(double tol, bool, const CBaseMatrix *m, double &out)` returns HRESULT
```c
hr = GetLooseBounds(loose, m);                   // error 1210
w = loose.right - loose.left;  h = loose.bottom - loose.top;
if (isnan(w) || isnan(h)) return 0x8898000A;     // error 1218
extent = max(w, h);
floor = extent * 1e-12;
out = (tol <= floor) ? floor : tol;
```

## Constants
| Value | Meaning |
|-------|---------|
| `1.797693134862316e308` (DBL_MAX) | initial bounds for `GetFillBounds` |
| `1e-12` | relative tolerance: `tol >= extent * 1e-12` |
| `0x08980002` (144179202) | success code: nothing to fill (`SetupFillTessellator`) |
| `0x8898000A` (-2003304438) | non-finite bounds (`GetTightBoundsNoBadNumber`, `GetAbsoluteTolerance`) |
| `-2147024809` (0x80070057) | E_INVALIDARG (null arguments to `Combine`) |
| `FLOAT_QNAN` | "no bounds" marker (`GetTightBoundsNoBadNumber`) |
| line numbers | `DoStackCapture` sites: 156, 188, 196, 235, 481, 497, 508, 509, 530, 535, 538, 539, 1018, 1061, 1070, 1105, 1107, 1138, 1210, 1218 |

## Relationships
- Subclasses: CShape (CShape.md), CPathGeometryData (PathGeometryData.md), CCompoundShapeNoRef (CCompoundShapeNoRef.md).
- Uses `CFigureBase` (CFigureBase.md), `CBounds` (CBounds.md), `CBufferDispenser` (CBufferDispenser.md), the fill
  tessellators (CFillTessellator.md family), `COutline` and `CBoolean` (COutline.md), `CScanner` (CScanner.md),
  `CBaseMatrix` (CBaseMatrix.md) for `Transform2DBounds` and `IsTranslateOrScale`.

## Open questions
All four first-pass questions were settled by the layer 2 re-implementation (`src/CShapeBase.cpp`), which the differential
tests (`Diff_CShape_Build`, `Diff_CShapeBase_Combine`, `Diff_CShapeBase_ClipWithRect`, `Diff_CShapeBase_FillTessellator`)
compare bit for bit with the original:
1. Resolved: the bounds cache is the subclass's (CShape +0x110 with the valid bit in +0x120; CCompoundShapeNoRef precomputes;
   CRectangle/CParallelogram compute on demand; PathGeometryData uses the header bounds).
2. Resolved: `tol` and `fRelative` go to `GetAbsoluteTolerance` (all in double); `fFillableOnly` selects the figures.
3. `0x08980002` has no name in the SDK's `winerror.h`; `/src` calls it `S_NOTHING_TO_FILL` (a success code).
4. Resolved: `ClipWithRect` (CPopulationSinkAdapter, then a vertical and a horizontal CAxisAlignedStripClipper, into a
   CShape) and `IntersectAxisAlignedRectangles` are implemented from the asm and tested.

