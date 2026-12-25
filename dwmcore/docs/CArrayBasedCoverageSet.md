# CArrayBasedCoverageSet

**Base:** `CMILCOMBase` (COM base at +0x08) · **Implements:** `ICoverageSet` (primary vtable at +0x00) · **Size:** 256 bytes
(from `Create`: `g_pProcessHeap->AllocClear(256)`, vtable slot +0x10, at `0x7FF4E0F6D18`).
**Source:** `export/classes/CArrayBasedCoverageSet.c` (9 functions). Vtables: `CArrayBasedCoverageSet::vftable{for ICoverageSet}`
and `{for CMILCOMBase}`.

## Purpose
The **coverage set** used by the window occlusion and visibility code (the render walkers and `CComposition`'s occlusion
pass). It remembers, in drawing order, the rectangles already painted over the desktop, and answers three questions for a new
rectangle: is it fully covered (`IsFullyCovered`), touched at all (`IsPartiallyCovered`, `IsCovered(..., false)`), and which part of
it is still visible (`ComputeVisibleRegion`, `ComputeVisibleGlassRegion`). The representation is an array of entries, not a tree:
a linear scan is enough for the small number of windows involved (the inline capacity is 10 entries).

## Representation
One entry per painted rectangle, 20 bytes:

| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | float | left | |
| +0x04 | float | top | |
| +0x08 | float | right | |
| +0x0C | float | bottom | |
| +0x10 | int | order | drawing order number; entries added later have larger values |

The entries are stored in a `DynArrayImpl<0>` (DynArrayImpl.md) at +0x18 with inline storage of 10 entries at +0x38 (so the
object's 256 bytes are all used by the default configuration).

| Object offset | Name |
|---------------|------|
| +0x00 | vptr (ICoverageSet) |
| +0x08 | COM base (CMILCOMBase) |
| +0x18 | DynArrayImpl<0>: data +0x18, inline ptr +0x20, inline capacity +0x28 (10), capacity +0x2C, count +0x30 |
| +0x38 | inline entries (10 x 20 bytes) |

## Methods
- Add(const MilRectF *r, int order) (0x7FF4E0B7698) returns HRESULT: appends one entry (grows the dyn array, errors 176, 187,
  68). Entries are kept in insertion order, so the count equals the number of paintings.
- Clear() (0x7FF4E0B7730): count = 0; ShrinkToSize(20) (back to the inline storage when small).
- IsCovered(const MilRectF *q, int order, bool fullOnly) (0x7FF4E0B83E0): scan the entries from the **last** (newest) to the
  first; an entry is considered only if `entry.order < order` (the query is drawn after the entry it is compared to; newer
  entries do not cover older queries). Result:
  - `fullOnly == true`: return 1 if the query is empty (horizontally or vertically) or if a **single** considered entry
    contains the query (`entry.left <= q.left && entry.top <= q.top && entry.right >= q.right && entry.bottom >= q.bottom`);
    otherwise keep scanning. Return 0 at the end.
  - `fullOnly == false`: return 1 as soon as a considered entry overlaps the query with a positive area
    (`max(left) < min(right) && max(top) < min(bottom)`, the empty-entry test first); return 0 at the end.
- IsFullyCovered(q, order) (0x7FF4E0B83D4): `IsCovered(q, order, true)`.
- IsPartiallyCovered(q, order) (0x7FF4E0C20D4): `IsCovered(q, order, false)`.
- IsIntersectionOccluded(const MilRectF *q, ICoverageSet *other, float tol) (0x7FF4E0C22E0): for the entries (newest first):
  copy the entry; if `tol > 0` shrink it by `tol` on each side (empty results are zeroed); if it intersects `q` and
  `other->IsFullyCovered(intersection, entry.order)` (slot +0x28) is false, return 0. Return 1 when the loop ends (every
  intersection is covered by `other`), and 1 when the set is empty.
- ComputeVisibleRegion(const MilRectF *q, int order, float tol, bool *reduced, CParallelogram **out, uint *count)
  (0x7FF4E0C400C): the visible part of q after the entries older than order:
  ```c
  if (q empty) { reduced = 0; count = 0; return; }
  best = 0; bestEntry = none; area(q) = (q.bottom - q.top) * (q.right - q.left);
  limit = area(q) * 0.7;                       // "large enough": stop early
  for entries e (newest first) with e.order < order:
      e' = inset(e, tol); if empty(e') e' = 0;
      ov = intersect(e', q); a = area(ov);
      if (ov non-empty && a > best) { best = a; bestEntry = e;  if (a > limit) break; }
  if (best <= area(q) * 0.1) { reduced = 0; count = 0; return; }   // less than 10 percent covered: nothing to do
  occ = snap_inward(intersect(inset(bestEntry, tol), q));   // ceil(left), ceil(top), floor(right), floor(bottom)
  if (occ non-empty) {
      pieces = CalculateSubtractionRectangles(q, occ, 4 slots);      // up to 4 rectangles
      for each piece p: grow p by tol on each side;
          if (!entriesCover(p, order))  keep p -> out[n++] = CParallelogram(p);   // pieces still visible
      reduced = 1; count = n;
  } else { reduced = 0; count = 0; }
  ```
  The 0.7 and 0.1 thresholds and the 2^23 float-to-int guard (values below 8388608.0 are snapped, larger ones are left as they are)
  are the binary's constants. The snapped rectangle is the integer pixel area the best occluder fully covers.
- ComputeVisibleGlassRegion(const CShapeBase *shape, uint cMaxFigures, const CMILMatrix *m, int order, float tol,
  CParallelogram **out, uint *count, bool *reduced) (0x7FF4E0C9528), from the asm:
  ```c
  *count = 0; *reduced = 1;
  hr = shape->GetTightBounds(&rc) (slot +0x60), error line 303; b = m->Transform2DBounds(rc);
  if (!order || b empty) { *reduced = 0; return hr; }
  limit = area(b) * 0.7; best = 0; spansW = spansH = 0;
  for entries e, OLDEST first, while e.order < order:              // (ComputeVisibleRegion goes newest first)
      e' = inset(e, tol); ov = b; if (!ov.Intersect(e')) continue;
      w = b.left > e'.left && e'.right > b.right;                    // e' spans the width of b
      h = b.top > e'.top && e'.bottom > b.bottom;                    // e' spans the height
      if (!w && !h) continue;
      if (area(ov) > best) { best = area(ov); bestEntry = e; spansW = w; spansH = h; if (best > limit) break; }
  if (spansW && spansH) { out[0]->Set(sc_rcEmpty); *count = 0; return hr; }   // hidden entirely
  for each figure i < GetFigureCount():
      if (i >= cMaxFigures) return hr;
      if (!fig.IsAxisAlignedRectangle()) { *count = 0; *reduced = 0; return hr; }
      r = m->Transform2DBounds(fig.GetAsWellOrderedRectangle());
      if (spansW || spansH) {
          c = snap_inward(inset(bestEntry, tol) ∩ r);
          if (c non-empty) {
              spansW: emit {r.l, r.t, r.r, c.t} if c.t > r.t, {r.l, c.b, r.r, r.b} if r.b > c.b   // above, below the band
              else:   emit {r.l, r.t, c.l, r.b} if c.l > r.l, {c.r, r.t, r.r, r.b} if r.r > c.r   // left, right of it
              continue;
          }
      }
      emit r;
  ```
- Create(ICoverageSet **out) (0x7FF4E0F6D18) returns HRESULT: `p = g_pProcessHeap->AllocClear(256)` (vt+0x10); on success
  constructs the COM base at +0x08, sets the two vptrs, and the dyn array with inline capacity 10 at +0x38. Error on allocation failure.

## Constants
| Value | Meaning |
|-------|---------|
| 0.7 | early-exit fraction of the query area |
| 0.1 | minimum covered fraction below which the query is treated as visible |
| 8388608.0 (2^23) | float exactness guard in the snapping code |
| 20 | entry size in bytes |
| 10 | inline entry capacity |
| 256 | object size |

## Relationships
- DynArrayImpl<0> (DynArrayImpl.md); CMILCOMBase (COM base, not in this group); CParallelogram / CParallelogramFigure
  (CParallelogram.md, CParallelogramFigure.md) for the output pieces; TMilRect functions (TMilRect.md: Intersect,
  CalculateSubtractionRectangles); CShapeBase (CShapeBase.md) for the glass variant.
- Used by the occlusion pass of the render walkers and CComposition (outside this group).

## Open questions
Settled by the layer 2 re-implementation (`src/CArrayBasedCoverageSet.h/.cpp`, `Diff_CArrayBasedCoverageSet`: 20,000 random
sets with all queries, bit-exact):
1. `*reduced` means "the pieces replace the rectangle": 1 only when the occluder's snapped rectangle is non-empty (even if no
   piece is left); 0 means draw the rectangle unchanged.
2. Resolved: `ICoverageSet` is `IUnknown` + Add (+0x18), Clear, IsFullyCovered, IsPartiallyCovered, IsIntersectionOccluded,
   ComputeVisibleRegion, ComputeVisibleGlassRegion (+0x48). `CMILCOMBase` is the second base at +0x08; its
   `HrFindInterface` is the folded `E_NOTIMPL`.
3. Resolved: see ComputeVisibleGlassRegion above.
- The comparisons are written so NaN goes the binary's way (`!(a < b)` for the empty tests, `jb`-style containment).

