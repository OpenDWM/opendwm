# CTessellator (with nested CVertexRef and CVertexRefPool)

**Base:** `CScanner` (the sweep core, CScanner.md) · **Implements:** the scanner's sink interface through the base; emits
triangles to an `ITriangleSink` (object at `+0x200`) · **Size:** at least 0x218 bytes (CScanner base 0x1FA, then the
triangle sink at +0x200, the `CVertexRefPool` at +0x208 and its block allocator at +0x210).
**Source:** `export/classes/CTessellator.c` (9 functions), `CTessellator__CVertexRef.c` (3), `CTessellator__CVertexRefPool.c` (1).
Vtable `0x7FF4E179CD0` (CScanner slots, with slots 7 and 8 overridden).

## Purpose
`CTessellator` turns the chains produced by the sweep (CScanner.md) into **triangles**. The region swept by a
scan line is a set of **bands**: each band lies between two chains, the left boundary and the right boundary, and
every band is a monotone polygon. Inside a band, the triangulation works like the classic monotone-polygon algorithm:
each boundary keeps a list of vertex references (`CVertexRef`), a new vertex is added to one side, and triangles
are emitted while the vertices form a convex corner (the cross-product test below). Output points are converted back
from the integer grid to float with the scanner's inverse transform (`x = gx * invScale + centerX`).

The tessellator is driven from the scanner's virtual hooks:
- `ProcessCurrentVertex(chain)` (slot 8): called by `CScanner::ProcessCandidate` for every vertex of a chain as the sweep
  reaches it (not at chain ends, see flag mask 0x2200 in CScanner.md).
- `ProcessTheJunction()` (slot 7): called by `CJunction::Flush` after the chains meeting at a vertex have been split and
  classified: it resolves the band changes at that vertex.

Threading: synchronous, same thread as the scanner. Memory: `CVertexRef`s come from `CVertexRefPool`
(`TMemBlockBase`, freed back on use).

## Field layout (CTessellator-specific; offsets from the object start)
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x000 .. +0x1F9 | `CScanner` | (base) | see CScanner.md. Notably `+0x1D8` centerX, `+0x1E0` centerY, `+0x1E8` scale (`2^26/extent`), `+0x1F0` invScale; the junction at `+0xF0`; the candidate heap at `+0x140`; the intersection pool at `+0x1A0` |
| +0x200 | `ITriangleSink*` | m_sink | output: triangles are passed to `sink->vt[+0x10](sink, pts)` where `pts` points to 3 points (6 floats: x0,y0,x1,y1,x2,y2) |
| +0x208 | `CVertexRefPool` | m_refPool | pool of `CVertexRef` (vptr at +0x208, `TMemBlockBase<CVertexRef>` at +0x210) |

Observed uses of the junction fields (`CJunction` lives at `CScanner+0xF0`, so `this[30..36]` in the decompiler's
index scale): `this[31]` = end batch first, `this[32]` = end batch last, `this[33]` = sequence first, `this[34]` = sequence
first anchor, `this[35]` = left neighbour of the junction, `this[36]` = right neighbour (see CScanner.md `CJunction`).

## Vtable
`CTessellator::vftable` @ `0x7FF4E179CD0`:

| Slot | Offset | Method |
|------|--------|--------|
| 0 | +0x00 | `scalar deleting destructor` (`0x7FF4E16D2F0`) |
| 1..6 | +0x08..+0x30 | the CScanner methods (StartFigure, AddLine, SetCurrentVertexSmooth, folded no-op, EndFigure, SetFillMode) |
| 7 | +0x38 | `ProcessTheJunction()` (`0x7FF4E0D1B30`) |
| 8 | +0x40 | `ProcessCurrentVertex(CScanner::CChain *)` (`0x7FF4E0D1694`) |

## Flag tests used by the tessellator
Chain flags are the CScanner `CChain` flags (`CScanner.md`, field `+0x48`). Two derived bits:
- `IsRightSide(c) = ((c.flags >> 8) ^ (c.flags >> 12)) & 1` (written in the pseudocode as
  `((~HIBYTE(f) ^ ~(f >> 12)) & 1) != 0`): bit 8 (0x100) XOR bit 12 (0x1000). When true, the chain is a **right**
  boundary of its band (`ProcessAsRight`), otherwise a **left** boundary (`ProcessAsLeft`). (Interpretation: the
  inside/outside classification of CScanner.md toggled by the tessellator's own bit 0x1000 (guess for the meaning).)
- `IsInterior(c) = ((c.flags & 0x2600) != 0)`: mask used by `GoLeftWhileRedundant` / `GoRightWhileRedundant` to skip chains
  that are not part of a band (0x2000 and 0x200 from CScanner, 0x400 coincident, both used by `CJunction`).

## Methods

### `0x7FF4E0D1694 ProcessCurrentVertex(CChain *c)` (slot 8) returns HRESULT
```c
ref = refPool.AllocateVertexRef(c.cursor);       // CVertexRef{vertex = cursor}; error 0x28B (651)
if (!ref) return E_OUTOFMEMORY;
if (IsRightSide(c)) return ProcessAsRight(c, ref);
else                return ProcessAsLeft(c, ref);
```

### `0x7FF4E0D1700 ProcessAsRight(CChain *c, CVertexRef *ref)` returns HRESULT
The new vertex `N = ref.vertex` is on the right boundary of the band of chain `c`. `c.refs` (`c+0x38`) is the last
reference on this boundary.
```c
last = c.refs;                                   // c+0x38
if (!last) { return error -2003304444 at line 693; }
LinkTo(last, ref);                               // last.next = ref; ref.prev = last
c.refs = ref;                                    // c+0x38
// walk backwards over the boundary (ref.prev chain) while the corner is convex
for (A = ref.prev; A; ) {
    B = A.prev;                                   // the vertex before A
    if (!B) break;
    if (cross(A - B, N - A) > 0.0) break;         // "reflex": stop (exact formula below)
    // emit triangle (N, A, B) in the scanner's float coordinates
    emit(sink, toFloat(N), toFloat(A), toFloat(B));       // ITriangleSink slot +0x10; error 706 on failure
    LinkTo(B, ref);                               // B.next = ref; ref.prev = B   (A is removed)
    refPool.Free(A);                              // TMemBlockBase Free(this+0x210, A)
    A = B;
}
return 0;
```
The break test, with `A = (A.x, A.y)` etc. on integer grid coordinates:
`(A.x - B.x) * (N.y - A.y) - (N.x - A.x) * (A.y - B.y) > 0.0` (double arithmetic; see Notes).

### `0x7FF4E0D1A10 ProcessAsLeft(CChain *c, CVertexRef *ref)` returns HRESULT
Mirror image for the left boundary, walking **forward** (`ref.next`, offset +0x10):
```c
last = c.refs;                                   // c+0x38; error 741 if NULL
LinkTo(ref, last);                               // ref.next = last; last.prev = ref  (the new ref goes before the old head)
c.refs = ref;
for (A = ref.next; A; ) {
    B = A.next;
    if (!B) break;
    if (cross(A - N, B - A) > 0.0) break;         // exact formula below
    emit(sink, toFloat(N), toFloat(A), toFloat(B));       // error 754 on failure
    LinkTo(ref, B);                               // ref.next = B; B.prev = ref
    refPool.Free(A);
    A = B;
}
```
Break test: `(A.x - N.x) * (B.y - A.y) - (B.x - A.x) * (A.y - N.y) > 0.0`.

Both functions have the same output convention: triangle points are converted with `toFloat(v) = (float)(v.gx * invScale + centerX, v.gy * invScale + centerY)`
(`centerX = +0x1D8`, `centerY = +0x1E0`, `invScale = +0x1F0`, from CScanner).

### `0x7FF4E0D1B30 ProcessTheJunction()` (slot 7) returns HRESULT
Called once per junction after `CJunction::Flush` has split and classified the chains. It reads the junction's batch
and neighbour chains, skipping redundant chains (`GoRightWhileRedundant` / `GoLeftWhileRedundant` with mask 0x2600):
```c
r1 = GoRightWhileRedundant(j.seqFirst, 0x2600);            // this[33]
l1 = GoLeftWhileRedundant(j.seqAnchor, 0x2600);            // this[34]
r2 = GoRightWhileRedundant(j.endFirst, 0x2600);            // this[31]
l2 = GoLeftWhileRedundant(j.endLast, 0x2600);              // this[32]
if (r1) {                                                  // band changes start at the junction
    if (!l2) return error -2003304444 at line 228;
    ProcessAllTails(r2, l2) if r2 (error 231)
    if (r1) {
        if (IsRightSide(r1) == 0) { CreateBands(r1, l1) (error 280) }     // a new band opens
        else if (r2) { r1.refs = r2.refs; r2.refs = 0;  if (r1 == l1) return; r1 = GoRightWhileRedundant(r1.right); CreateBands...; }
        else SplitTheBand(r1, l1) (error 264)                             // a band is split at the vertex
    }
} else if (IsRightSide(r2)) {
    MergeTheBands(r2, l2) (error 288)                                    // two bands merge at the vertex
}
```
The pseudocode branches are compressed; the structure above is the decision tree (which band operation happens for
which combination of "right side" bits of the neighbours). The error numbers are from the original source lines.

### `0x7FF4E0D1C3C CreateBands(CChain *first, CChain *last)` returns HRESULT
Opens bands between consecutive chains from `first` to `last`. The pairs must alternate: the left chain of each pair must
have `IsRightSide == 0` (error 378), the right chain must have `IsRightSide == 1` (error 383). For each pair `(c, r)`:
`ref = refPool.AllocateVertexRef(c.first)` (error 387), and `c.refs = ref; r.refs = ref;`. Stops when the right chain
equals `last`. At the end, `left = GoLeftWhileRedundant(j.endLast...)`: `last.refs = left.refs; left.refs = 0`.
Returns 0 or error -2003304444 (lines 406, 378, 383, 387).

### `0x7FF4E0D1D60 ProcessAllTails(CChain *first, CChain *last)` returns HRESULT
For each chain from `first` to `last` (following the right links, mask 0x2600): allocate `ref = AllocateVertexRef(c.last)`
(the chain's last vertex; `c+0x10`), then `ProcessAsRight` or `ProcessAsLeft` on it by `IsRightSide(c)`. Error 0x149 (329)
on allocation failure. Returns the last callee result.

### `0x7FF4E0D3250 MergeTheBands(CChain *a, CChain *b)` returns HRESULT
Joins the band of `a` (left) and the band of `b` (right) at the junction: `va = a.refs`, `vb = b.refs` (both must be
non-NULL, errors 445, 452). If `va.next` exists: `LinkTo(va.next, vb)` and free `va.next`'s slot. Otherwise the left
neighbour `GoLeftWhileRedundant(j.leftNeighbour, 0x2600)` takes `vb` as its reference and `vb.prev = 0`.

### `0x7FF4E0D34F4 SplitTheBand(CChain *a, CChain *b)` returns HRESULT
Splits one band into two at the junction: the left neighbour's reference list (`GoLeftWhileRedundant(j.left...)`'s
`refs`) is walked forward while the vertices are below the new vertex (comparison on `y`, then `x`, errors 518, 525).
The list is split there (`CVertexRef::Split`, a new reference takes the tail; error 536), the head part is connected
to chain `a` (`Connect`, error 551) and the tail part to chain `b` (`Connect`, error 554). Then new bands are created for
the chains between `a` and `b` (`CreateBands`, error 565). Errors 544, 558, 563.

### `0x7FF4E0D362C Connect(const CVertex *v, CVertexRef *ref)` returns HRESULT
Allocates a new `CVertexRef` for `v` (`AllocateVertexRef(v)`, `CTessellator+0x208`), and connects it to `ref` (the
`CVertexRef` list), error lines 609 onward. Used by `SplitTheBand` to attach the split halves.

## Nested classes

### CTessellator::CVertexRef (0x18 bytes, from CVertexRefPool)
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | `CScanner::CVertex*` | m_vertex | the point |
| +0x08 | `CVertexRef*` | m_prev | previous reference on the boundary (set by `LinkTo` of the predecessor) |
| +0x10 | `CVertexRef*` | m_next | next reference on the boundary |

- `0x7FF4E0D1AA8 LinkTo(CVertexRef *next)`: `this.next = next; if (next) next.prev = this`.
- `0x7FF4E0D1D44 Initialize(const CVertex *v)`: `vertex = v; prev = next = NULL`.
- `0x7FF4E0D3458 Split(CVertexRefPool &pool)` returns the new reference: allocate `n` (error 0xA1 on failure), `n.vertex = this.vertex`,
  `LinkTo(n, this.next)`, `n.prev = NULL`, `this.next = NULL`. So the list splits after `this`; `this` keeps the head part,
  `n` owns the tail.

### CTessellator::CVertexRefPool (at CTessellator+0x208)
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | `void*` | vptr | (the decompiler shows `CVertexRefPool`) |
| +0x08 | `TMemBlockBase<CVertexRef>` | m_block | allocator (TMemBlockBase.md) |

- `0x7FF4E0D1D00 AllocateVertexRef(const CVertex *v)` returns `CVertexRef*`: `TMemBlockBase<CVertexRef>::Allocate(this+8, &r)`
  (error 0x82 on failure), then `CVertexRef::Initialize(r, v)`. Returns NULL on failure.
- Free: `TMemBlockBase<CVertexRef>::Free(this+8, ref)` (used inline by the tessellator as `Free(this+0x210, ...)`).

## Constants
| Value | Meaning |
|-------|---------|
| 0x2600 | chain flag mask for "redundant" chains in the junction walks (0x2000 | 0x400 | 0x200) |
| 0x100 / 0x1000 | flag bits 8 and 12 (IsRightSide) |
| error lines 228, 231, 264, 280, 288 (junction), 378, 383, 387, 406 (CreateBands), 445, 452 (MergeTheBands), 518..565 (SplitTheBand), 609 (Connect), 651/`0x28B` (ProcessCurrentVertex), 693, 706, 741, 754 (ProcessAs*) | error sites |
| -2003304444 (0x88980004) | `MILERR_SCANNER_FAILED`: no band/reference |
| E_OUTOFMEMORY (0x8007000E) | pool allocation failure |

## Relationships
- Base `CScanner` (CScanner.md); uses `CScanner::CChain` (flags, cursor, refs at +0x38), `CScanner::CVertex`, the junction
  (`CJunction` at `CScanner+0xF0`), and `GoLeftWhileRedundant` / `GoRightWhileRedundant`.
- Output: `ITriangleSink` at `+0x200`; the same triangle-sink family as `CHwTVertexBuffer` (its `ITriangleSink<PointXYA>`
  vtable at `0x7FF4E17E2E8`, slot `AddTriangle`). The triangles go to the hardware vertex buffer path of `CHwTVertexBuffer`.
- `TMemBlockBase` (TMemBlockBase.md) for the reference pool.

## Notes (numerics)
- The break tests (`cross > 0.0`) use plain double arithmetic on integer grid coordinates. Grid coordinates are within
  +-2^26, so differences are up to 2^27 and the products up to 2^54; products above 2^53 may round. A near-collinear
  corner can then be classified wrongly. The binary does this (no exact fallback here), so a re-implementation should
  reproduce the same test for bit-exact results, or use `ComputeDeterminantExactSign` from RobustIntersections.md
  for the safer variant (a deliberate difference).

## Open questions
Settled by the layer 2 re-implementation (`src/CTessellator.h/.cpp`, `Diff_CTessellator`: 382,400 triangles identical):
1. Resolved: 0x1000 is CBoolean's "flipped" bit (CBooleanClassifier); it is never set in a plain fill scan.
2, 3. Resolved: `ProcessTheJunction`, `SplitTheBand` and `Connect` are transcribed from the asm.
4. Resolved: the tessellator's sink is `IGeometrySink` (+0x200), slot +0x10 `AddTriangle(MilPoint2F[3])`, with each point
   converted back as `(float)(invScale * x + centre)` in double. `ITriangleSink<PointXYA>` is TriangleWaffler's interface.

