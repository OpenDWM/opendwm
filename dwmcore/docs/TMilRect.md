# TMilRect<T, R, U> (template family)

**Base:** none (value type) · **Instantiations in this export:** `TMilRect<float, MilRectF>` (`RectUniqueness::NotNeeded`),
`TMilRect<uint, MilRectU>`, `TMilRect<int, tagRECT>` (`_CMILSurfaceRect_` uniqueness) · **Size:** 16 bytes (four 4-byte
elements; `{left, top, right, bottom}`).
**Source:** `export/classes/TMilRect.c` (8 functions). The `CMilRect`-family aliases (`MilRectF`, `MilRectU`, `tagRECT`) are the
element structs.

## Purpose
The rectangle type used throughout the geometry code. Layout is `{left, top, right, bottom}` (not left/top/width/height).
A rectangle is **empty** when `right <= left` or `bottom <= top` (the test is written `left >= right || top >= bottom`).
The template methods are the set operations: union, intersection, subtraction into up to four pieces, and an equivalence test
that treats all empty rectangles alike and understands an "infinite" sentinel.

## Layout
| Offset | Element | Name |
|--------|---------|------|
| +0x00 | T | left |
| +0x04 | T | top |
| +0x08 | T | right |
| +0x0C | T | bottom |

## Methods (float instantiation unless noted)
- `Union(TMilRect &a, const TMilRect &b)` returns bool (`0x7FF4E0B4148`):
  ```c
  aEmpty = a.empty(); bEmpty = b.empty();
  if (!aEmpty) {
      if (!bEmpty) { a.left = min(a.left, b.left); a.top = min(a.top, b.top);
                     a.right = max(a.right, b.right); a.bottom = max(a.bottom, b.bottom); }
      return true;                           // a non-empty, b empty: a unchanged
  }
  if (!bEmpty && b has no NaN coordinate) { a = b; return true; }    // a empty, b non-empty: take b
  a = {0, 0, 0, 0}; return false;             // both empty (or b has a NaN): zero rectangle, "false"
  ```
  The emptiness tests are `left >= right || top >= bottom` (false for NaN: a rectangle with a NaN is not empty). The NaN test
  on `b` (`ucomiss x, x; jp` on its four coordinates, float version only) is missing from the pseudocode. The `uint` and
  `tagRECT` versions (`0x7FF4E10BC94`, `0x7FF4E0C7A9C`) are the same algorithm without the NaN test.
- `Intersect(TMilRect &a, const TMilRect &b)` returns bool (`0x7FF4E0B7C40`): `a.left = max(a.left, b.left)`,
  `a.top = max(a.top, b.top)`, `a.right = min(a.right, b.right)`, `a.bottom = min(a.bottom, b.bottom)`; then if the result is
  empty, `a = {0,0,0,0}`. Returns true iff the result is non-empty.
- `CalculateSubtractionRectangles(const TMilRect &a, const TMilRect &b, TMilRect *out, uint maxOut)` returns the count
  (`0x7FF4E0C663C` uint, `0x7FF4E0C7BE0` float). Computes `a \ b` as up to four disjoint rectangles, in this order (each piece
  is written only if fewer than `maxOut` have been written; the count still increments):
  1. top band: if `b.top > a.top`: `(a.left, a.top, a.right, b.top)`;
  2. left band: if `b.left > a.left`: `(a.left, b.top, b.left, b.bottom)`;
  3. right band: if `a.right > b.right`: `(b.right, b.top, a.right, b.bottom)`;
  4. bottom band: if `a.bottom > b.bottom`: `(a.left, b.bottom, a.right, a.bottom)`.
  (The uint version uses exactly these conditions; the float version has the same structure.)
- `IsEquivalentTo(const TMilRect &a, const TMilRect &b)` returns bool (`0x7FF4E0D7604` float, `0x7FF4E0E33B8` int): true when
  (1) the coordinates are equal, or (2) both are empty, or (3) one of them is "infinite" as tested against the sentinel
  `sc_rcInfinite` (a rectangle covering everything in the directions where the sentinel's coordinates are the extreme values).
  The disjunction in the pseudocode is exactly those three cases; both arguments are tested symmetrically.

## Constants
| Name | Address | Value |
|------|---------|-------|
| `TMilRect<float, MilRectF>::sc_rcInfinite` | `0x7FF4E18CE10` | `{-FLT_MAX, -FLT_MAX, FLT_MAX, FLT_MAX}` |
| `TMilRect<int, tagRECT>::sc_rcInfinite` | `0x7FF4E18CF08` | `{-2^24, -2^24, 2^24, 2^24}` (the integers a float holds exactly) |

`IsEquivalentTo`'s case (3) is "both cover `sc_rcInfinite` horizontally or vertically": `(inf.left >= left && right >= inf.right)
|| (inf.top >= top && bottom >= inf.bottom)`, tested for both rectangles.

## Relationships
- `CShapeBase` and `CCompoundShapeNoRef` (union of child bounds, CCompoundShapeNoRef.md), `CBounds` (CBounds.md),
  `CMilRectangleGeometryDuce` and the surface code (`tagRECT`).
- Element types: `MilRectF` (float), `MilRectU` (uint), `tagRECT` (int, Win32).

## Open questions
None. The float `CalculateSubtractionRectangles` is specialized for `maxOut == 4` (its callers' value). Every method is
checked against the original by `Diff_TMilRect` (layer 1 host tests).
