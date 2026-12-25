# CScanner (with nested CChain, CVertex, CChainList, CJunction, CActiveList, CIntersectionResult, CEdgeIntersection, CClassifier, CVertexPool, CChainPool, CIntersectionPool)

**Base:** `IPopulationSink` (vptr at +0x00, see the dtor tail) and `CFlatteningSink` (at +0x08, via the embedded
`CChainList`) · **Implements:** the sink interface (`StartFigure`, `AddLine`, `SetCurrentVertexSmooth`, `EndFigure`,
`SetFillMode`) · **Size:** at least 0x1FA bytes (last field written: byte +0x1F9). Constructed inline in its owner
(`COutline` at `0x7FF4E0C...` via `CScanner::CScanner(this, a3)`, and a stack copy in `CGeneralFillTessellator`).
**Source:** `export/classes/CScanner.c` (26 functions), `CScanner__CChain.c` (21), `CScanner__CVertex.c` (13),
`CScanner__CJunction.c` (6), `CScanner__CChainList.c` (6), `CScanner__CActiveList.c` (3),
`CScanner__CIntersectionResult.c` (2), `CScanner__CEdgeIntersection.c` (3), `CScanner__CClassifier.c` (1),
`CScanner__CChainPool.c` (2), `CScanner__CIntersectionPool.c` (1), `CScanner__CVertexPool.c` (4).
Total 89 functions. The heaps are documented as `CHeap<T,6>` (see CHeap.md).

## Purpose
`CScanner` is the sweep-line core of the fill and outline rasterizer. Input: sink calls describing one or more figures
(polylines of `GpPointR` in floating point). It:
1. snaps every point to an integer grid (`AddLine`), so that all later predicates are exact (see RobustIntersections.md);
2. splits each figure into **y-monotone chains** (`CChainList`), each chain a sorted list of `CVertex` nodes;
3. sweeps the chains top to bottom with a master heap (chains not yet started, ordered by their first vertex) and a
   candidate heap (active chains ordered by their next vertex), an active list (chains currently crossing the sweep,
   ordered left to right), and a junction accumulator (`CJunction`) that groups everything meeting at one vertex;
4. at each vertex it splits chains at exact intersections (`CChain::SplitAtIntersection`, `CVertex::Intersect`),
   classifies each chain's inside/outside state from the fill rule (winding or alternate), and emits the result to the
   subclass through virtual hooks (`ProcessCurrentVertex`, `ProcessTheJunction`), which is `CTessellator` (its vtable
   at `0x7FF4E179CD0` overrides slots 7 and 8).

Sweep direction: the heaps are **max-heaps** under `CVertex::CompareWith`, and that comparison orders points by `y`
then `x` with the greater value first, so the sweep runs in decreasing `(y, x)` order (the "top" of the figure is the
last event). The pseudocode's names (`MoveOn`, `Activate`, `TerminateBatch`) describe the sweep's event kinds.

Thread: the scanner is used only by the thread that builds the figure (tessellation runs synchronously during
`CComposition` batch processing). No locks.

Lifetime: constructed with `CScanner(double a2)` (a2 = 0.25 from `CGeneralFillTessellator`, the value passed by
`COutline`), fed with sink calls, `Scan()` run, then destroyed. The destructor resets the pool vptrs and destroys the
two `DynArrayImpl<1>` heap arrays and the TMemBlock pools.

## Field layout (CScanner)
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x000 | `void*` | vptr | `CScanner::vftable` @ `0x7FF4E179C80` (9 slots, see Vtable). The IPopulationSink vptr is restored in the dtor. |
| +0x008 | `CChainList` | m_chains | embedded, 0x88 bytes (+0x08..+0x8F), see the CChainList section. Its own vptr is at +0x08 (the CFlatteningSink base). |
| +0x090 | `CHeap<CMasterChain,6>` | m_masterHeap | 0x20 bytes: data ptr +0x90, inline ptr +0x98, capacity +0xA4 (DWORD), count +0xA8 (DWORD, starts at 1 = empty, element 0 is a sentinel). See CHeap.md. |
| +0x0B0 | `CChain*[7]` | m_masterInline | inline storage of the master heap (7 pointers, +0xB0..+0xE7). |
| +0x0E8 | `CActiveList` | m_active | 8-byte head pointer (`CChain* head`) + the active list methods. Leftmost active chain. |
| +0x0F0 | `CJunction` | m_junction | 0x60 bytes, see CJunction section. |
| +0x128 | `CScanner*` | (CJunction+0x38) | owner pointer (the same as `this`, written by the ctor at +0x128). |
| +0x130 | `CClassifier*` | (CJunction+0x40) | points at `m_classifier` (+0x198). |
| +0x138 | `CIntersectionPool*` | (CJunction+0x48) | points at `m_intersections` (+0x1A0). |
| +0x140 | `CHeap<CCandidateChain,6>` | m_candidateHeap | as m_masterHeap; count at +0x158 (1 = empty). |
| +0x160 | `CChain*[7]` | m_candidateInline | inline storage of the candidate heap (+0x160..+0x197). |
| +0x198 | `CClassifier` | m_classifier | vptr `CScanner::CClassifier::vftable` @ `0x7FF4E17E308`. Stateless. |
| +0x1A0 | `CIntersectionPool` | m_intersections | vptr `CScanner::CIntersectionPool::vftable` @ `0x7FF4E17E300`, then `TMemBlockBase<CLineSegmentIntersection>` at +0x1A8. |
| +0x1A8 | `TMemBlockBase<...>` | m_intersectionBlock | free list / block allocator for `CLineSegmentIntersection` (0x78 bytes each) |
| +0x1C0 | `double` | m_lastX | the last **unsnapped** point passed to `AddLine` / `StartFigure` |
| +0x1C8 | `double` | m_lastY | |
| +0x1D0 | `double` | m_tolerance | the constructor argument (`0.25` from CGeneralFillTessellator); its use is not visible in CScanner (open question 2) |
| +0x1D8 | `double` | m_centerX | workspace center x (`SetWorkspaceTransform`, default 0) |
| +0x1E0 | `double` | m_centerY | workspace center y (default 0) |
| +0x1E8 | `double` | m_scale | workspace scale = `2^26 / extent` (default 1.0) |
| +0x1F0 | `double` | m_invScale | `1 / m_scale` (default 1.0) |
| +0x1F8 | `BYTE` | m_figureOpen | (ctor sets 0; not written elsewhere in this group) |
| +0x1F9 | `BYTE` | m_done | set to 1 by `MoveOn` when both heaps are empty; `Scan` returns when set |
| +0x1A0.. | | | (see above) |

The DWORD at +0x068 is the fill mode (`SetFillMode` writes `*(this+104)`; the `CChainPool` copy at its own +0x20 is what
the chains use).

Note on the constructor: `*((_OWORD*)this + 29) = a2` stores the double argument in +0x1D0 and zeros +0x1D8 (the
decompiler shows a 16-byte store of a 64-bit value). `+0x1D8` is then reset to 0 explicitly by the ctor too.

## Vtable
`CScanner::vftable` @ `0x7FF4E179C80`:

| Slot | Offset | Address | Method |
|------|--------|---------|--------|
| 0 | +0x00 | `0x7FF4E16CCDC` | `~CScanner` (vector deleting) |
| 1 | +0x08 | `0x7FF4E0D0D04` | `virtual HRESULT StartFigure(const GpPointR&)` |
| 2 | +0x10 | `0x7FF4E0CFE58` | `virtual HRESULT AddLine(const GpPointR&)` |
| 3 | +0x18 | `0x7FF4E0CE89C` | `virtual void SetCurrentVertexSmooth(bool)` |
| 4 | +0x20 | `0x7FF4E0B44CC` | folded COMDAT body (a `ret`); not a CScanner method. Treat as unused. |
| 5 | +0x28 | `0x7FF4E0D0590` | `virtual HRESULT EndFigure(bool closed)` |
| 6 | +0x30 | `0x7FF4E0CE8B0` | `virtual void SetFillMode(MilFillMode::Enum)` |
| 7 | +0x38 | `_purecall` | `ProcessTheJunction()`: pure in CScanner, overridden by CTessellator (`0x7FF4E0D1B30`) |
| 8 | +0x40 | `_purecall` | `ProcessCurrentVertex(CChain*)`: pure in CScanner, overridden by CTessellator (`0x7FF4E0D1694`) |

`CScanner::CClassifier::vftable` @ `0x7FF4E17E308`: slot 1 (+0x08) `Classify(chain, chain, chain)`.
`CScanner::CChainList::vftable` @ `0x7FF4E17E318`. `CScanner::CIntersectionPool::vftable` @ `0x7FF4E17E300`.

Subclass rule: `CScanner::MoveOn` calls slot 8 (`ProcessCurrentVertex(candidate)`), `CJunction::Flush` calls slot 7
(`ProcessTheJunction`). Anything that derives from CScanner must provide both.

## Methods (CScanner)

### 0x7FF4E0CE89C `SetCurrentVertexSmooth(bool smooth)`
`m_chains.m_pCurrent->m_pCursor->+0x18 = smooth` (byte). The "current" chain is the one being built by
`CChainList::AddVertex`; its cursor vertex is the last vertex added. Sets the per-vertex smooth flag (+0x18 of CVertex).

### 0x7FF4E0CE8B0 `SetFillMode(MilFillMode::Enum mode)`
`*(DWORD*)(this+0x68) = mode`. Winding = 1, alternate = 0 (MilFillMode values). Read by `CChainPool::AllocateChain`
(which copies it into `CChain::Initialize`'s `a4`: the classification function pointers depend on it, see CChain).

### 0x7FF4E0CEA48 `SetWorkspaceTransform(const TMilRect_<float,...>& rc, bool& isEmpty)` returns HRESULT
Parameters: `rc = {left, top, right, bottom}` as floats (MilRectF).
```c
extent = max(rc.right - rc.left, rc.bottom - rc.top);   // computed in double
if (!_finite(extent)) return 0x88980004 ... (see below), DoStackCapture(0x88980004 /* -2003304438 */, 0xB0D);
isEmpty = extent < FLT_MIN;                 // 1.175494350822288e-38
if (extent >= FLT_MIN) {
    m_scale    = 67108864.0 / extent;        // 2^26 / extent
    m_invScale = 1.0 / m_scale;
    m_centerX  = (rc.left + rc.right) * 0.5;
    m_centerY  = (rc.top + rc.bottom) * 0.5;
}
return 0;
```
Error code on non-finite extent: `-2003304438` = `0x8898000A` (WGXERR-range, name not known; see open questions).
This is the only place the workspace is set. The workspace maps the rectangle's larger side to `[-2^26, 2^26]`
(the `2^26` bound of the exact predicates).

### 0x7FF4E0CEB5C `Scan()` returns HRESULT
```c
m_done = 0;
for (;;) {
    hr = MoveOn();
    if (hr < 0) break;                     // error: DoStackCapture(hr, 0xB38)
    if (m_done) return hr;                 // == 0
}
DoStackCapture(hr, 0xB38);
return hr;
```

### 0x7FF4E0CF3A4 `MoveOn()` (protected) returns HRESULT: one sweep event
Let `M` = top of the master heap (or NULL if the heap is empty, `count == 1`) and `C` = top of the candidate heap.
```c
if (M && C) {
    cmp = CompareWith(C->cursor->next, M->head);     // key of C = C.cursor.next, key of M = M.head
    if (cmp == 1)                                    // candidate event is later (greater) in sweep order
        return ProcessCandidate(C);
    if (cmp == 0 && C.cursor->next == C.last)        // tie at the chain's end: candidate first
        return ProcessCandidate(C);
    MasterHeap.Pop(); return Activate(M);            // otherwise the master chain starts first
} else if (M)  { MasterHeap.Pop(); return Activate(M); }
else if (C)    { return ProcessCandidate(C); }
else           { m_done = 1; return 0; }
```
Error lines: 3036, 3043, 3049, 3056, 3062.
Note the key convention: master chains are keyed by their head vertex (`CChain+0x00`), candidate chains by the
vertex after their cursor (`cursor->+0x20`, the next vertex; see CHeap.md).

### 0x7FF4E0CF480 `Activate(CChain *c)` returns HRESULT
```c
bool onExisting = m_active.Locate(c, &prev, &next);     // walks the active list with CVertex::LocateVertex
return m_junction.ProcessAtHead(c, prev, next, onExisting);
```
(The `this+232` / `this+240` addresses are `m_active` and `m_junction`.) `Activate` starts a chain at its head
vertex: the new chain joins the active list at the position found by `Locate`, and the junction processes all chains
that start at the same vertex.

### 0x7FF4E0CFA30 `TerminateBatch(CChain *first, CChain *last)`
`m_active.Remove(first, last)` unlinks the range `[first..last]` from the active list (`CActiveList::Remove`), then for
each chain from `first` to `last` (following `+0x18`, the right neighbour) removes it from the candidate heap
(`CHeap<CCandidateChain>::Remove`, uses the heap index at chain+0x4C).

### 0x7FF4E0CFA8C `ActivateBatch(CChain *left_nb, CChain *first, CChain *last, CChain *right_nb)`
`m_active.Insert(first, last, left_nb, right_nb)` links the batch between the neighbours (`LinkLeftRight`), then for each
chain in `[first..last]` calls `InsertCandidate` (pushes it onto the candidate heap).

### 0x7FF4E0CFAF0 `SplitAtIntersections(CChain *a2, CChain *a3, CChain *a4, CChain *a5)` returns HRESULT
Splits a batch of crossing chains at all their intersections with neighbours. `a2..a3` is the batch of chains that
meet at the junction (in order), `a4` is the chain just left of the batch and `a5` the chain just right of it.
1. `SplitNeighbor(a2, a4, &flag)`: split `a2` against its left neighbour `a4`; if `flag` set (coincident chains) call
   `SplitCoincidentChainsLeftOf(a4)`. Errors 3508, 3511.
2. Same for `a3` vs `a5` (`SplitCoincidentChainsRightOf(a5)`). Errors 3515, 3518.
3. For each chain in `[a2..a3)`: `SplitAtCoincidentIntersection(chain)`. Error 3524.

### 0x7FF4E0CFBAC `ProcessCandidate(CChain *c)` returns HRESULT
A candidate chain `c` (top of the candidate heap) reaches its next vertex.
```c
if (c.cursor.next == c.last) {                       // chain ends here
    return m_junction.ProcessAtTail(c, c.left, c.right);   // CJunction::ProcessAtTail(chain, left = +0x20, right = +0x18)
} else {
    m_candidateHeap.Pop();                           // remove top
    c.MoveOn();                                      // cursor = cursor.next
    SplitNeighbor(c, c.left);  if flag: SplitCoincidentChainsLeftOf(c.left)   // errors 2914, 2917
    SplitNeighbor(c, c.right); if flag: SplitCoincidentChainsRightOf(c.right) // errors 2921, 2924
    if ((c.flags & 0x2200) == 0) hr = this->vt[8](c);   // ProcessCurrentVertex (virtual). error 2930
    InsertCandidate(c);
}
```
The `0x2200` mask: bit 0x2000 and bit 0x200. A chain with either bit set is not reported on every vertex.

### 0x7FF4E0CFE04 `SplitPairAtIntersection(CChain *a, CChain *b)` returns HRESULT
Splits two chains `a` and `b` that cross between their current vertices. Allocates a `CLineSegmentIntersection` from
`m_intersections` (error 3429), calls `CVertex::Intersect(a.cursor, b.cursor, &flag, &resA, &resB)` (error 3434). If
`flag`: unless `a`'s cursor is at the tail (`a.cursor.kind == 2 && a.cursor.next == a.last` case), `SplitCandidate(a, resA)` and
`SplitCoincidentChainsLeftOf(a)` (errors 3443/3444); same for `b` with `resB` (3450/3451). The intersection record is
freed to the pool when both sides were split with `CVertex::Intersect` results used by the vertices (error paths
show `TMemBlockBase::Free`).

### 0x7FF4E0CFE58 `AddLine(const GpPointR& p)` (virtual, slot 2) returns HRESULT
```c
ix = floor((p.x - m_centerX) * m_scale + 0.5);   // integer grid
iy = floor((p.y - m_centerY) * m_scale + 0.5);
hr = m_chains.AddVertex({ix, iy});                // error 0x71A (1818 in the original)
if (hr >= 0) { m_lastX = p.x; m_lastY = p.y; }    // +0x1C0 / +0x1C8
```
Snapping by `floor(v + 0.5)` = round half up, on the scaled coordinate. This is the only place where float points
become integers. `m_scale` and the centre come from `SetWorkspaceTransform`.

### 0x7FF4E0D03F8 `SplitNeighbor(CChain *c, CChain *nb, bool &coincident)` returns HRESULT
Tests whether `c`'s cursor vertex and `nb`'s cursor vertex intersect, or coincide, and splits them as needed.
`coincident = 0` on entry. Allocates an intersection (error 3302), calls `CVertex::Intersect(nb.cursor, c.cursor, &hit,
resA, resB)` (error 3307). If `hit`: `SplitChainAtIntersection(c, resA)` (error 3313) unless `c` is at its last vertex
with `kind == 2`, then `coincident = !(nb is at its tail)` and `SplitCandidate(nb, resB)` if the neighbour is not at its
tail; the intersection record is freed when not used. Returns the first error.

### 0x7FF4E0D0590 `EndFigure(bool closed)` (virtual, slot 5)
`m_chains.EndFigure(m_startPoint?, closed)` (CChainList::EndFigure, see section).

### 0x7FF4E0D068C `GrabInactiveCoincidentChain(const CVertex *v)` returns CChain*
`top = candidate heap top` (if any); if `CompareWith(v, top.head) == 0`: remove the master top and return the chain; else
return NULL. Used by `CJunction::ProcessAtHead/AtTail` to pull in master chains that start at the same vertex.

### 0x7FF4E0D0D04 `StartFigure(const GpPointR& p)` (virtual, slot 1) returns HRESULT
Same snapping as `AddLine` (`ix`, `iy`), then `m_chains.StartFigure({ix,iy})` (error 0x70A = 1802), then stores
`m_lastX/Y = p`.

### 0x7FF4E0D10E4 `CScanner(double tolerance)`
```c
vptr = CScanner::vftable;
CChainList::CChainList(&m_chains);
m_chains.+0x80.. (zero-init by its ctor)
CJunction::Initialize(&m_junction);  m_junction.classifier = &m_classifier; m_junction.intersections = &m_intersections;
DynArrayImpl<0>::DynArrayImpl(&m_candidateHeap, m_candidateInline, 7);
m_candidateHeap.count = 1;                               // empty
m_classifier.vptr = CClassifier::vftable;
TMemBlockBase<CChain>::TMemBlockBase(&m_intersectionBlock);
m_intersections.vptr = CIntersectionPool::vftable;
m_tolerance = tolerance;
m_lastX = m_lastY = 0.0;  m_centerX = m_centerY = 0.0;
m_scale = m_invScale = 1.0;
m_figureOpen = 0;  m_done = 0;
m_owner = this;                                          // +0x128
```

### 0x7FF4E0D1218 `InsertCandidate(CChain *c)`
`CHeap<CCandidateChain>::InsertElement(&m_candidateHeap, c)`; if that fails (returns < 0), `CActiveList::Remove(c, c)`
(drop the chain from the active list so the error does not leave a dangling entry).

### 0x7FF4E0D2C88 `~CScanner()`
Restores the base vptrs, `TMemBlockBase<CChain>::~TMemBlockBase` on the two pools (+0x1A8, +0x50, +0x28 in the nested
pools inside the embedded lists), `DynArrayImpl<1>::~DynArrayImpl` on both heaps (+0x140 and +0x90 in the decompiler's
index scale), then `IPopulationSink` / `CFlatteningSink` vptrs.

### 0x7FF4E0D8964 `SplitChainAtCurrentEdgeTip(CChain *c)` returns HRESULT
`CChain::SplitAtVertex(c, c.cursor.next, &newChain)` splits `c` at the vertex after its cursor (the tip of the current
edge). If a new chain was produced, `m_chains.Insert(newChain)` (master heap). Errors 3154, 3158.

### 0x7FF4E0D8D90 `SplitChainAtIncidentVertex(CChain *c, const CVertex *v)` returns HRESULT
`CChain::SplitAtIncidentVertex(c, v, &m_intersections, &newChain)` then `m_chains.Insert(newChain)`. Errors 3189, 3193.

### 0x7FF4E10B840 `SplitChainAtIntersection(CChain *c, const CIntersectionResult& r)` returns HRESULT
`CChain::SplitAtIntersection(c, r, &newChain)` then `m_chains.Insert(newChain)`. Errors 3125, 3129.

### 0x7FF4E10B98C `SplitCoincidentChainsLeftOf(CChain *c)` returns HRESULT
While the left neighbour `c.left` has flag `0x20` (coincident with its successor), remove it from the candidate heap,
split it at the incident vertex `c.cursor` (`SplitChainAtIncidentVertex`), re-insert it as a candidate, and continue
with its own left neighbour. Error 0xD1E (3358).

### 0x7FF4E10B9F0 `SplitCandidate(CChain *c, const CIntersectionResult& r)` returns HRESULT
`CandidateHeap.Remove(c)`; `SplitChainAtIntersection(c, r)`; `InsertCandidate(c)`. Error 0xCBC.

### 0x7FF4E16D728 `SplitCoincidentChainsRightOf(CChain *c)` returns HRESULT
Mirror of the left version: while `c` has flag `0x20`, the right neighbour is removed from the candidate heap, split at
`c.last` (or the cursor's partner), re-inserted; loop stops when a chain without `0x20` is reached. Error 0xD42 (3394).

### Remaining (the `SplitAtCoincidentIntersection` at 0x7FF4E0CEBAC, `CScanner::CVertex`-driven helpers)
`SplitAtCoincidentIntersection(CChain *c)` (protected, error lines 3633..3660): if `c` has a right neighbour `r`
whose cursor is at a point on `c`'s edge (`LocatePointRelativeToLine(c.edge, r.edge)` returns 0 = collinear), it
compares the two cursor vertices and calls `SplitChainAtCurrentEdgeTip` / `SplitChainAtIncidentVertex` on the
appropriate chains so that the coincident portion becomes one chain; the chain gets flag `0x20`.

---

## Nested classes

### CScanner::CChain (size 0x60, allocated from CChainPool)
A y-monotone run of vertices. Chains form a doubly linked sequence sorted left to right in the active list.

| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | `CVertex*` | m_first | first vertex (the chain's start). `Initialize` zeroes it; `StartWithCopyOf`/`StartWith` set it |
| +0x08 | `CVertex*` | m_cursor | the cursor: the vertex the sweep is currently at on this chain. `MoveOn` sets `cursor = cursor->+0x20` |
| +0x10 | `CVertex*` | m_last | last vertex (tail of the list, `CVertex::InsertAsTail/Head` maintain it) |
| +0x18 | `CChain*` | m_right | right neighbour in the active list (`LinkLeftRight`/`InsertBetween`); `GoRightWhileRedundant` follows it |
| +0x20 | `CChain*` | m_left | left neighbour; also the `+0x20` link in `CActiveList::Remove`/`Insert` |
| +0x28 | `CVertexPool*` | m_vertexPool | the pool that allocates this chain's vertices (`this[5]`) |
| +0x30 | `CChainPool*` | m_chainPool | the pool that allocated this chain (`this[6]`) |
| +0x38 | `QWORD` | (unknown) | zeroed by `Initialize` and `Reset`; not read in this group (guess: next pointer for batch lists) |
| +0x40 | `QWORD` | (unknown) | zeroed by `Initialize`; (guess: unused) |
| +0x48 | `WORD` | m_flags | bit flags, see below. `Initialize` writes the initial value passed as `a5` |
| +0x4A | `WORD` | m_winding | signed winding number of the region below/above this chain (`ClassifyWinding`, `ContinueWinding`) |
| +0x4C | `DWORD` | m_heapIndex | the element's index in the candidate heap (`CHeap::Remove` uses it) |
| +0x50 | `fnptr` | m_classify | `ClassifyWinding` (fill mode winding) or `ClassifyAlternate` (alternate), chosen by `Initialize` (`a4 == 1` means winding) |
| +0x58 | `fnptr` | m_continue | `ContinueWinding` or `ContinueAlternate` |

Flags (`m_flags`, WORD at +0x48):
| Bit | Mask | Meaning |
|-----|------|---------|
| 4 | 0x0010 | direction: 1 = the chain's next vertex is above the cursor (`y` greater; see `TryAdd`) |
| 5 | 0x0020 | coincident with the chain to its right (set by SplitAtCoincidentIntersection and `CJunction::Classify` pairs) |
| 8 | 0x0100 | inside/outside bit (low): set by `ClassifyWinding` when winding goes to 0 from non-zero; `ClassifyAlternate` sets it when the left chain's 0x100 is clear |
| 9 | 0x0200 | inside/outside bit (high): set by `ClassifyWinding` when winding is non-zero, and when both are zero |
| 10 | 0x0400 | set on coincident pairs by `CJunction::Classify` |
| 13 | 0x2000 | (used with 0x200 in ProcessCandidate: chain is not reported) |
| various | 0x0011 | mask used when a chain is split (`SplitAtVertex` copies `this[9] & 0x11`) |

Mask `0x2200` (bits 9 and 13) is tested in `CJunction::Classify` (`GoRightWhileRedundant(c, 0x2200)`). `0x300` (both
inside bits) is copied by `ContinueWinding` / `ContinueAlternate`.

Methods:
- `0x7FF4E0CE9B8 MoveOn()`: `cursor = cursor->+0x20`.
- `0x7FF4E0CE9CC GoLeftWhileRedundant(mask)`: walk `m_left` while `(flags & mask) != 0`, return the first chain that
  is not redundant (or NULL).
- `0x7FF4E0CE9F0 CoincidesWith(const CChain *o)`: true iff both chains have exactly two vertices (`first.next == last`)
  and `CompareWith(this.last, o.last) == 0`.
- `0x7FF4E0CEFA8 TryAdd(const GpPointR& p, bool &dirAbove, bool &accepted)` returns HRESULT:
  ```c
  dirAbove = p.y > cursor.y || (p.y == cursor.y && p.x > cursor.x);
  if (cursor.next == 0) {                  // one-vertex chain: set direction, append
      flags = dirAbove ? flags|0x10 : flags&~0x10;
      InsertVertexAt(p); accepted = 1;
  } else if (dirAbove != ((flags & 0x10) != 0)) {
      accepted = 0;                        // direction reverses: caller starts a new chain
  } else { InsertVertexAt(p); accepted = 1; }
  ```
  Error lines 1281, 1293.
- `0x7FF4E0CF050 InsertVertexAt(const GpPointR& p)`: `CVertexPool::AllocateVertexAtPoint(pool, p, 1, &v)`, then
  inserts `v` at the head if flags & 0x10, else at the tail (`CVertex::InsertAsHead` / `InsertAsTail`). Error 0x4CD.
- `0x7FF4E0D0010 StartWithCopyOf(const CVertex *v)`: `CVertexPool::CopyVertex(pool, v, &m_first)`; `m_last = m_first`;
  cursor = first. Error 0x4AF.
- `0x7FF4E0D0670 Reset()`: `cursor = first; m_left = m_right = 0; m_heapIndex = 0`.
- `0x7FF4E0D0C38 LinkLeftRight(CChain *l, CChain *r)` static: `if l: l.+0x18 = r; if r: r.+0x20 = l`.
- `0x7FF4E0CE9CC` / `0x7FF4E0D0CE0 GoRightWhileRedundant(mask)`: same walking `m_right`.
- `0x7FF4E0D0E38 StartWith(const GpPointR& p)`: allocate a vertex at `p` (pool), `m_first = m_last = cursor = v`. Error 0x495.
- `0x7FF4E0D0FD0 Initialize(CVertexPool *vp, CChainPool *cp, MilFillMode fill, WORD flags)`:
  ```c
  vertexPool = vp; chainPool = cp; m_left = m_right = 0;
  m_flags = flags; m_first = m_cursor = m_last = 0; m_winding = 0; m_heapIndex = 0;
  m_zero38 = m_zero40 = 0;
  if (fill == 1) { m_classify = ClassifyWinding; m_continue = ContinueWinding; }
  else           { m_classify = ClassifyAlternate; m_continue = ContinueAlternate; }
  ```
- `0x7FF4E0D10C0 InsertBetween(CChain *self, CChain *l, CChain *r)`: `self.left = l; self.right = r; if l: l.right = self; if r: r.left = self`.
- `0x7FF4E0D2570 ClassifyWinding(const CChain *left)`: fill rule nonzero.
  ```c
  w_left = left ? left.winding : 0;
  w = w_left + ((flags & 0x10) ? -1 : +1);   // crossing direction
  winding = w;
  if (w_left != 0) { if (w == 0) flags |= 0x100; else flags |= 0x200; }
  else if (w == 0) flags |= 0x200;
  ```
- `0x7FF4E0D8B10 ContinueWinding(const CChain *left)`: if directions equal:
  `winding = left.winding; flags |= left.flags & 0x300`; otherwise
  `winding = left.winding + (dir_this ? -2 : +2)` and the 0x100/0x200 bits from `left` are merged the same way (0x200 if
  `winding != 0`, else 0x100 when `left` had 0x100 or 0x200 set).
- `0x7FF4E0D89D0 SplitAtVertex(CVertex *v, CChain *&newChain)` returns HRESULT: if `v` is not the first vertex and has
  a next, `CopyVertex(v)` (copy `*v` into a new vertex), allocate a new chain (`CChainPool::AllocateChain`), set its
  flags from `this[9] & 0x11`, `first = cursor = copy`, `copy.LinkEdgeTo(v.next)` and `v.LinkEdgeTo(0)`, and make
  `this.last = v`. Errors 1476, 1485.
- `0x7FF4E0D8E00 SplitAtIncidentVertex(const CVertex *v, CIntersectionPool &pool, CChain *&newChain)`: if `v` is a
  kind-0/2 point, `SplitAtExactPoint(&v.point, &newChain)`; else allocates an intersection record, calls
  `CVertex::IntersectWithSegment(this.cursor, v.partner, &hit, &res)`; if `hit`, `SplitAtIntersection(res)`. Error 1857..1880.
- `0x7FF4E0D8E5C SplitAtExactPoint(const GpPointR& p, CChain *&newChain)`: `v = AllocateVertexAtPoint(pool, p, 0)`;
  if `cursor.next` exists and `CompareWith(v, cursor.next) != 0` link `v` into the chain between cursor and its next,
  else free `v` and return (no split) unless `cursor.next == last`. Then `SplitAtVertex(v)`. Errors 1601, 1631.
- `0x7FF4E10B8A0 SplitAtIntersection(const CIntersectionResult& r, CChain *&newChain)`: if `r.kind != 2`
  (intersection on the cursor's own edge) and `cursor.next != last`: `SplitAtVertex(next)`; else allocates a vertex
  at the intersection point: exact point (`r.exact` = 1, point `r.x, r.y`) via `AllocateVertexAtPoint(...,0)`, or
  approximate via `CVertex::EvalIntersectApproxCoordinates(r)` and `AllocateVertexAtIntersection`; links it, then
  `SplitAtVertex`. Errors 1535, 1547, 1552, 1564.
- `0x7FF4E11D994 ClassifyAlternate(const CChain *left)`: `if (left && !(left.flags & 0x100)) flags |= 0x100`. (Alternate fill:
  every chain toggles.)
- `0x7FF4E11D9C8 ContinueAlternate(const CChain *left)`: `flags |= left.flags & 0x300`.
- `0x7FF4E16D5D0 Append(CChain *other)`: `CVertex::Attach(this.last, other.first)`; free `other`'s first vertex to its
  pool; `this.last = other.last`.

### CScanner::CVertex (size 0x50, VertexPool)
A point or intersection on a chain. `kind` (+0x00) selects the representation:
- kind 0: a grid point with exact integer coordinates `(+0x08, +0x10)`.
- kind 1: an intersection on an edge: the coordinates at +0x08/+0x10 are the approximate point
  (`EvalIntersectApproxCoordinates`), the exact location is the `CLineSegmentIntersection` at +0x48 with `which` at +0x38
  and `loc` at +0x3C.
- kind 2: a grid point created as a split point (`AllocateVertexAtPoint(..., 0)`), flagged `loc = 3`.

| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | `DWORD` | m_kind | 0, 1 or 2, see above |
| +0x08 | `double` | m_x | (grid) x |
| +0x10 | `double` | m_y | (grid) y |
| +0x18 | `BYTE` | m_smooth | smooth flag (`SetCurrentVertexSmooth`); copied by `InitializeAsCopy` |
| +0x20 | `CVertex*` | m_next | next vertex in the chain (also used as the coincidence list link) |
| +0x28 | `CVertex*` | m_prev | previous vertex (set by `InsertAsTail`/`InsertAsHead`) |
| +0x30 | `CVertex*` | m_partner | for kind 0: tail pointer when this is a list head (`InsertAsTail` sets it); for kind 1/2: the kind-0 vertex that owns the position (`Intersect` and `CompareWith` follow it) |
| +0x38 | `CEdgeIntersection` | m_edge | 0x18 bytes: `which` (DWORD, 0 = AB side / 1 = CD side), `loc` (DWORD, LOCATION, 3 = not set), +0x40 (QWORD, copy of the other vertex), +0x48 (`CLineSegmentIntersection*`) |
| +0x48 | `CLineSegmentIntersection*` | m_segment | the intersection record for kind 1; for kind 0/2 it is the segment record of the edge (`CompareWith` uses it) |

Methods:
- `0x7FF4E0CE934 InsertAsTail(CVertex *&head)`: `head.+0x20 = this`, `head.+0x30 = this`, `this.+0x20 = 0`,
  `this.+0x30 = 0`, `this.+0x28 = head`, `head = this`.
- `0x7FF4E0CF0B8 InsertAsHead(CVertex *&head)`: `this.+0x20 = head; this.+0x30 = head; head.+0x28 = this; head = this`.
- `0x7FF4E0CEE18 CompareWith(const CVertex *o)` returns COMPARISON (1 = this is later in sweep order):
  - if `this` is kind 0 or 2 (a point) and `o` is kind 0/2: `(this.y, this.x)` vs `(o.y, o.x)`, lexicographic.
  - if `this` is a point and `o` is kind 1: `-YXSortTransverseIntersectionAndPoint(o.segment, this.point)`.
  - if `this` is kind 1: `YXSortTransverseIntersectionAndPoint(this.segment, o.point)` when `o` is a point, else
    `YXSortTransverseIntersectionPair(this.segment, o.segment)` when the segments differ (`0` when equal).
- `0x7FF4E0CF220 LocateVertex(const CVertex *o)` returns SIDEINDICATOR: `LocatePointRelativeToLine` of `o` against the edge
  (this.partner.point, next.point) when `o` is a point, otherwise `LocateTransverseIntersectionRelativeToLine(o.segment, edge)`.
  Used by `CActiveList::Locate` and `CJunction::InsertHead`.
- `0x7FF4E0D00C0 InitializeAsCopy(const CVertex &o)`: copies kind, x, y, smooth, the 0x20..0x48 links (with `next`,
  `prev` cleared, `partner` copied), and the segment pointer.
- `0x7FF4E0D02E8 Intersect(const CVertex *o, bool &hit, CIntersectionResult &rA, CIntersectionResult &rB)` returns HRESULT:
  edges `A = (this.edge start, this.edge end)` and `B = (o...)` are passed to `CIntersectionResult::IntersectSegments`
  (`PairwiseIntersect` underneath). If hit: `FormDualIntersectionOnCD(rB, rA, ...)` then
  `QueryAndSetEdgeIntersection(this, loc_A, rA)` and `QueryAndSetEdgeIntersection(o, loc_B, rB)`. Returns
  `-2003304444` (0x88980004) with `DoStackCapture(..., 0x29F)` when a segment has no next vertex.
- `0x7FF4E0D0EE4 InitializeAtPoint(const GpPointR& p, bool isGridPoint)`: `x,y = p`; `edge = 0`; `partner = 0`;
  `next = prev = 0`; `smooth = 0`; `kind = isGridPoint ? 0 : 2` and, when kind 2, `edge.loc = 3`.
- `0x7FF4E0D88CC LinkEdgeTo(CVertex *o)`: `this.next = o; if o: o.prev = this;` then for all vertices reached through
  `next` from this (until a kind-0 vertex): their `partner` is set to this (or to this's partner if this is kind != 0),
  and the list tail pointer is updated.
- `0x7FF4E16D3E8 InitializeAtIntersection(const CEdgeIntersection &e, const GpPointR &approx)`: `kind = 1`;
  `m_edge = copy of e`; `m_edge.loc = 3`; `x,y = approx`; `next = prev = partner = 0`; `smooth = 0`.
- `0x7FF4E16D440 Attach(CVertex *o)`: `this.next = o.next; this.partner = o.partner; if (this.next) this.next.prev = this;`
  then sets `partner` of the following nodes to `this` (loop stops at the first kind-0 vertex).
- `0x7FF4E16D480 IntersectWithSegment(const CVertex *seg, bool &hit, CIntersectionResult &r)`: `IntersectSegments(this
  (or partner), seg, ...)`; if hit, `QueryAndSetEdgeIntersection(this, loc, r)`, error `-2003304444` if the query fails.
- `0x7FF4E16D4FC EvalIntersectApproxCoordinates(const CEdgeIntersection &e)` returns the approximate point:
  `t = e.GetParameterAlongSegment()` (ParameterAlongAB or CD of `e.rec`); `P = A + t*(B - A)` on the edge
  owning vertex (`this` or its partner, then `next`); written to the output `GpPointR`.
- `0x7FF4E0CEF... QueryAndSetEdgeIntersection(LOCATION loc, CIntersectionResult &r)` (static-like, returns bool): decides
  whether the new intersection `r` is before/after/equal to this vertex's existing edge intersection, and records the
  LOCATION in `r.loc` (+4): returns false when the intersection lies beyond the segment ends. The comparison uses
  `YXSortTransverseIntersectionAndPoint` when either side is a point, and `CompareWithSameSegmentIntersection` when both
  have intersections on the same segment.

### CScanner::CChainList (embedded at CScanner+0x08; 0x88 bytes)
The chain builder: converts integer points into chains, starts and ends figures, and inserts finished chains into the
master heap.

| Offset (from CChainList) | Type | Name | Notes |
|---|---|---|---|
| +0x00 | `void*` | vptr | `CScanner::CChainList::vftable` @ `0x7FF4E17E318` (CFlatteningSink-derived) |
| +0x08 | `CChain*` | m_current | chain being built (`this[1]`) |
| +0x10 | `CChain*` | m_lastChain | the chain before the current one (`this[2]`) |
| +0x18 | `CVertexPool` | m_vertexPool | embedded pool, passed as `this+24` to `AllocateChain` |
| +0x20 | `TMemBlockBase<CChain>` | (block) | |
| +0x38 | `DWORD` | (zero-init) | |
| +0x40 | `CChainPool` | m_chainPool | vptr (CIntersectionPool-style at +0x40), `TMemBlockBase<CChain>` at +0x48, fill mode DWORD at +0x60 (set to 1 in the ctor), flags WORD at +0x64 (0) |
| +0x68 | `GpPointR` | m_startPoint | integer start point of the current figure (x at +0x68, y at +0x70) |
| +0x78 | `GpPointR` | m_lastPoint | integer last point added (duplicate suppression, x at +0x78, y at +0x80) |
| +0x88 | `CHeap<CMasterChain,6>` | m_masterHeap | 0x20 bytes: the master heap (the same heap as `CScanner+0x90`) |
| +0xA8 | `DynArrayImpl` inline | | inline storage of the heap (7 pointers) |
| +0xA0 (DWORD) | | | heap count (1 = empty) |

Methods:
- `0x7FF4E0CFF1C AddVertex(const GpPointR &p)` (integer point) returns HRESULT:
  ```c
  if (p == m_lastPoint) goto done;                        // duplicate of last point
  hr = m_current.TryAdd(p, &dirAbove, &accepted);         // error 2059
  if (!accepted) {                                        // direction reversed: turning point
      v = m_current.cursor;                              // (the chain's current vertex)
      if (m_current != m_lastChain) Insert(m_current);    // master heap (error 2068)
      m_current = AllocateChain(pool, chainPool);         // error 2072
      m_current.StartWithCopyOf(v);                        // error 2073
      flags(m_current) = dirAbove ? |0x10 : &~0x10;
      m_current.InsertVertexAt(p);                         // error 2077
  }
  done: m_lastPoint = p;
  ```
- `0x7FF4E0D05A8 EndFigure(const GpPointR &p, bool closed)` returns HRESULT: if not `closed`, `AddVertex(m_startPoint)`
  (error 2139), then merges or re-inserts the pair `(m_lastChain, m_current)`: if both have the same direction bit, the
  second is `Append`ed onto the first and inserted (`Insert`, errors 2153/2159), and the freed chain goes back to its pool
  (`TMemBlockBase::Free(this+72)`); otherwise both are `Insert`ed (errors 2166/2167). Sets m_current = m_lastChain = 0.
- `0x7FF4E0D0630 Insert(CChain *c)`: `CHeap<CMasterChain>::InsertElement(&m_masterHeap, c)` (error 0x898), then
  `CChain::Reset(c)`.
- `0x7FF4E0D0B54 CChainList()`: vptr; `m_current = m_lastChain = 0`; the TMemBlock pools; `m_masterHeap` with inline
  storage at `this+0xA8` (7); count = 1; fill mode/flags zero.
- `0x7FF4E0D0DC8 StartFigure(const GpPointR &p)` returns HRESULT: `m_startPoint = m_lastPoint = p`; allocates a new chain
  (`AllocateChain(chainPool, vertexPool)`), `m_current = m_lastChain = chain`, `StartWith(chain, &m_startPoint)` (error
  0x7E3). (Note: the vertex is created at `m_startPoint`, i.e. `p`.)
- `0x7FF4E16D68C AcceptPoint(const GpPointR &p, double tolerance, bool &accepted)` (virtual): rounds `p` to the integer grid
  with `floor(v + 0.5)` (the same as `AddLine` but without the scale), `accepted = 0`, then `AddVertex` (error 0x83E).

### CScanner::CJunction (0x60 bytes at CScanner+0xF0)
The accumulator of all chains that begin, end or cross at the current sweep vertex. Its fields are reset by
`Initialize` and set by `ProcessAtHead` / `ProcessAtTail`.

| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | `CVertex*` | m_point | the junction vertex (`*this` = the head's vertex, or the chain's last vertex) |
| +0x08 | `CChain*` | m_endBatchFirst | first chain of the batch that ends here (`this[1]`); set to `a4` in the head case |
| +0x10 | `CChain*` | m_endBatchLast | last chain of that batch (`this[2]`) |
| +0x18 | `CChain*` | m_seqFirst | first chain of the sorted sequence through the junction (`this[3]`) |
| +0x20 | `CChain*` | m_seqFirstAnchor | `this[4]`: the chain a split starts from (`SplitAtIntersections`'s a2 via `this[4]`) |
| +0x28 | `CChain*` | m_leftNeighbour | `this[5]`: left neighbour of the batch (`a3` of ProcessAtHead/AtTail) |
| +0x30 | `CChain*` | m_rightNeighbour | `this[6]`: right neighbour of the batch |
| +0x38 | `CScanner*` | m_owner | `this[7]`: the owning scanner |
| +0x40 | `CClassifier*` | m_classifier | `this[8]`: the classifier (`CScanner+0x198`) |
| +0x48 | `CIntersectionPool*` | m_pool | `this[9]`: the intersection pool (`CScanner+0x1A0`) |

Methods:
- `0x7FF4E0CF4E0 ProcessAtHead(CChain *c, CChain *left, CChain *right, bool existingAtLeft)` returns HRESULT: sets the
  junction to `c` as both batch ends, `this[5] = left`, `this[6] = right`. If `existingAtLeft` (a chain already on the
  active list at this point): `this[1] = this[2] = right`; while the current head chain has flag 0x20 (coincident),
  `SplitAtIncidentVertex(this[2], c.first, pool, &newChain)` (errors 2534, 2543), `InsertHead(newChain)`, and walk right
  through the 0x20-chain. Then pulls all master chains starting at the same vertex with `GrabInactiveCoincidentChain` and
  `InsertHead`, and finishes with `Flush()`.
- `0x7FF4E0CFCA8 ProcessAtTail(CChain *c, CChain *l, CChain *r)` returns HRESULT: `this[2]=this[1]=c`; `this[5] = l`.
  Walks the left chain list (`this[5]` onward, `CompareWith(next.point, c.first)`) to find the last chain ending at or
  before `c.first`, sets `this[1]` to it; likewise walks `this[6]` rightward to find `this[2]`. Then pulls coincident
  master chains and `Flush()`s.
- `0x7FF4E0D0D40 Flush()` returns HRESULT: if `this[1]` (end batch) is set, `TerminateBatch(this[7], this[1], this[2])`;
  then if `this[3]` (sequence) is set: `SplitAtIntersections(scanner, this[3], this[4], this[5], this[6])` (errors 2389),
  `Classify()`; else `SplitPairAtIntersection(scanner, this[5], this[6])` (error 2398). Then the scanner's virtual
  `ProcessTheJunction()` (slot 7, error 2402). Then if `this[3]`: `ActivateBatch(scanner, this[3], this[4], this[5], this[6])`.
  Finally `Initialize()`.
- `0x7FF4E0D0C54 Classify()`: calls `classifier->Classify(this[1], this[3], this[5])` (CClassifier::Classify, vtable slot 1).
  Then walks the sequence from `GoRightWhileRedundant(this[3], 0x2200)`: while there is a right chain `v` that does not
  stop the walk, if `CoincidesWith(prev, v)` then both get flag `0x400` and the walk skips them; otherwise it moves on.
- `0x7FF4E0D1030 InsertHead(CChain *c)`: inserts `c` into the sequence `this[3]..this[4]`. If the sequence is empty, `c`
  becomes both ends. Otherwise, while the sequence's chain `v` satisfies `LocateVertex(v.cursor, c.next) == 1` (c is
  right of v), advance; then `CChain::InsertBetween(c, prev, next)` and update `this[3]` (head) or `this[4]` (tail).
- `0x7FF4E0D11F4 Initialize()`: zeroes all eight QWORDs (+0x00..+0x38).

### CScanner::CActiveList (8 bytes, at CScanner+0xE8)
`CChain *head` at +0x00 (leftmost active chain), links through `CChain +0x18 (right)` and `+0x20 (left)`.
- `0x7FF4E0CEA18 Remove(CChain *first, CChain *last)`: unlinks `[first..last]`: `left = first.left; right = last.right;`
  `if left: left.right = right else head = right; if right: right.left = left; first.left = 0; last.right = 0`.
- `0x7FF4E0D0708 Locate(CChain *c, CChain *&before, CChain *&after)` returns bool: walks from `head`, with
  `CVertex::LocateVertex(cur.cursor, c.first)` (cur.cursor is `cur+8`'s vertex, `c.first` is `c+0`); while it returns 1
  (`c.first` is right of cur) it advances (`before = cur`); stops at the first chain for which the result is not 1; returns
  `result == 0` (true = the new chain's first vertex coincides with that chain's edge).
- `0x7FF4E0D0C04 Insert(CChain *first, CChain *last, CChain *left, CChain *right)`: `LinkLeftRight(left, first)`,
  `LinkLeftRight(last, right)`; if `left == NULL`, `head = first`.

### CScanner::CClassifier (0 data bytes, vptr only, at CScanner+0x198)
- `0x7FF4E0D1AC0 Classify(CChain *leftNb, CChain *first, CChain *lastOrRight)` (virtual slot 1): if `leftNb` is non-null,
  `first`'s continue function is called with `leftNb` (`ContinueWinding` or `ContinueAlternate`), then every following
  chain gets its classify function (`ClassifyWinding` or `ClassifyAlternate`) with the previous chain as left neighbour.
  If `leftNb` is null, every chain from `first` gets `classify` directly.

### CScanner::CIntersectionResult (0x30 bytes)
Result of testing two segments: where the crossing lies on each segment.

| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | `DWORD` | m_kind | 0 normal, 1 "dual" (set by `FormDualIntersectionOnCD`) |
| +0x04 | `DWORD` | m_loc | LOCATION of the crossing on this segment (0 start, 1 interior, 2 end) |
| +0x08 | `CVertex*` | m_vertex | the vertex of the other segment (set to `a3` in `IntersectSegments`) |
| +0x10 | `CLineSegmentIntersection*` | m_rec | the record used by `PairwiseIntersect` |
| +0x18 | `BYTE` | m_exact | 1 when the crossing is exactly at a vertex (`loc == 2` case) and `m_x, m_y` are valid |
| +0x20 | `double` | m_x | exact crossing x (valid when m_exact) |
| +0x28 | `double` | m_y | exact crossing y |

Methods:
- `0x7FF4E0CE8F4 FormDualIntersectionOnCD(const CIntersectionResult &src, const CVertex *v)`: copies `src` (all fields),
  sets `m_kind = 1` and `m_vertex = v`.
- `0x7FF4E0D0170 IntersectSegments(const CVertex *a, const CVertex *b, LOCATION &locA, LOCATION &locB)` returns bool:
  builds the two segments `A = (p0, p1)` and `B = (q0, q1)` from the point-kind vertices along `a`/`b` (through the
  `partner` links, using `CVertex+0x30` when kind != 0), calls `PairwiseIntersect(m_rec, A, B, &locA, &locB)`, and
  returns `KIND == 2 && locA != 0 && locB != 0`. On success `m_kind = 0`, `m_vertex = b`; if `locA == 2` the exact point
  is the end of `A` (`m_exact = 1`, `m_x, m_y` = that vertex's point); if `locB == 2` the same for `B`; otherwise
  `m_exact = 0`.

### CScanner::CEdgeIntersection (0x18 bytes, embedded at CVertex+0x38)
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | `DWORD` | m_which | 0: the record's AB parameter applies; nonzero: CD |
| +0x04 | `DWORD` | m_loc | LOCATION (3 = not set) |
| +0x08 | `QWORD` | m_other | copy of the other side's word (unknown, see open questions) |
| +0x10 | `CLineSegmentIntersection*` | m_rec | |

- `0x7FF4E16D360 Copy(const CEdgeIntersection &o)`: copies the four fields.
- `0x7FF4E16D384 GetParameterAlongSegment()` returns double: `m_which == 0 ? rec.ParameterAlongAB() : rec.ParameterAlongCD()`.
- `0x7FF4E16D3A8 CompareWithSameSegmentIntersection(const CEdgeIntersection &o)` returns COMPARISON: `pairing = (m_which != 0) ? 2 + (o.loc != 0) : (o.loc != 0)`;
  returns `-SortTransverseIntersectionsAlongCommonLineSegment(m_rec, o.rec, pairing)`.

### CScanner::CVertexPool (embedded in CChainList, pool of CVertex)
`TMemBlockBase<CVertex>` at +0x08, count (DWORD) at +0x20. Hard limit: count `>= 65534` returns `E_FAIL` (0x80004005).
- `0x7FF4E0D005C CopyVertex(const CVertex &v, CVertex *&out)`: allocate and `InitializeAsCopy`. Error 0x42D.
- `0x7FF4E0D0780 AllocateVertex(CVertex *&out)`: allocate only. Error 0x3D7.
- `0x7FF4E0D0E88 AllocateVertexAtPoint(const GpPointR &p, bool isGrid, CVertex *&out)`: allocate and `InitializeAtPoint`. Error 0x3F6.
- `0x7FF4E16D564 AllocateVertexAtIntersection(const CEdgeIntersection &e, const GpPointR &approx, CVertex *&out)`:
  allocate and `InitializeAtIntersection`. Error 0x412.

### CScanner::CChainPool (embedded in CChainList and CScanner, pool of CChain)
`TMemBlockBase<CChain>` at +0x08; fill mode DWORD at +0x20 (copied from the scanner); flags WORD at +0x24.
- `0x7FF4E0D0F6C AllocateChain(CVertexPool &vp)` returns CChain*: allocate from the block, then
  `CChain::Initialize(c, vp, this, fill(+0x20), flags(+0x24))`. Error 0x799 on allocation failure.
- `0x7FF4E0D2550 SetNext()`: `if (flags != 0) return 0x8000FFFF (E_UNEXPECTED); flags = 1; return 0`.

### CScanner::CIntersectionPool (vptr + TMemBlockBase<CLineSegmentIntersection> at +0x08)
- `0x7FF4E0D0F18 AllocateIntersection(CLineSegmentIntersection *&out)`: allocate from the block, then
  `CLineSegmentIntersection::Initialize`. Error 0x48.

## Constants
| Value | Meaning |
|-------|---------|
| `2^26` = 67108864.0 | workspace half-extent (`SetWorkspaceTransform`) |
| `FLT_MIN` = 1.175494350822288e-38 | "empty figure" threshold |
| `0.5` | snapping: `floor(v + 0.5)` (round half up) |
| `65534` | vertex pool count limit |
| `0x80004005` (E_FAIL) | vertex pool full |
| `0x80070057` (E_INVALIDARG) | heap index out of range (RemoveByIndex) |
| `0x80070216` | heap count overflow, HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW) (InsertElement) |
| `0x8007000E` (E_OUTOFMEMORY) | chain pool allocation failure (CChainList) |
| `0x88980004` (-2003304444) | `MILERR_SCANNER_FAILED`: no intersection located (CVertex::Intersect, IntersectWithSegment, SplitAtIncidentVertex), and the junction consistency checks of COutline |
| `0x8898000A` (-2003304438) | non-finite workspace extent (SetWorkspaceTransform) |
| `0x8000FFFF` | E_UNEXPECTED: CChainPool::SetNext on an already-set pool |
| CChain flags | see the CChain table |
| LOCATION | 0 start, 1 interior, 2 end, 3 not set |
| KIND | 0 none, 1 collinear/overlap (guess), 2 transverse point (see RobustIntersections.md) |
| PAIRING | 0 AB, 1 AB swapped, 2 CD swapped, 3 CD (see RobustIntersections.md) |
| MilFillMode | 0 alternate, 1 winding |

Error line numbers (`DoStackCapture(hr, line)`) are in the pseudocode: they identify each check.

## Relationships
- Uses `RobustIntersections::CLineSegmentIntersection` (PairwiseIntersect, Initialize, ParameterAlongAB/CD,
  LocateTransverseIntersectionRelativeToLine, YXSort*, SortTransverseIntersectionsAlongCommonLineSegment,
  SetToSwappedTransverseIntersection) for every geometric decision.
- Uses `CHeap<CMasterChain,6>` and `CHeap<CCandidateChain,6>` (CHeap.md), `DynArrayImpl<0>` (inline heap storage),
  `TMemBlockBase<CChain>`, `TMemBlockBase<CVertex>`, `TMemBlockBase<CLineSegmentIntersection>` (TMemBlockBase.md),
  `_global.c` helpers (`LocatePointRelativeToLine`, `YXComparePoints`).
- Subclasses: `CTessellator` (vtable `0x7FF4E179CD0`, slots 7/8 overridden: `ProcessTheJunction` `0x7FF4E0D1B30`,
  `ProcessCurrentVertex` `0x7FF4E0D1694`). The tessellator turns the swept chains into triangles (see CTessellator.md).
- Owners: `COutline` (outline builder) and `CGeneralFillTessellator` (fill path). They call the sink methods, then
  `Scan()`.
- `CChainList` implements the figure-to-chain step (monotone decomposition, turning points start new chains).

## Open questions
Settled by the layer 2 re-implementation (`src/CScanner.h/.cpp`, layouts in `static_assert`s). `Diff_CTessellator` (20,000
random figure sets: grids with coincident and collinear points, stars, shared-edge rectangles, random floats, both fill
modes, three scales) and `Diff_CShapeBase_Combine` (6,000 pairs, all four modes) match the original bit for bit, including
the failed scans and the inputs that crash both (an access violation on some degenerate grids, kept as is).
1. Resolved: chain +0x38 is `m_pOwnerData` (CTessellator's `CVertexRef`, COutline's `CPreFigure`) and +0x40 is
   `m_pNextInFigure` (COutline's run of chains).
2. Resolved: the tolerance at +0x1D0 has no reader in CScanner, CTessellator, COutline or CBoolean.
3, 4, 7. Resolved: `SplitNeighbor`, `SplitPairAtIntersection`, `QueryAndSetEdgeIntersection` and
   `SplitAtCoincidentIntersection` are transcribed from the asm; `src/CScanner.cpp` is the reference for their decision trees.
6. Resolved: the inline CHeap layout (DynArray + 7 inline elements) is confirmed.
- `SetWorkspaceTransform` computes the extent, the centre and the scale in **double** (Hex-Rays hides the conversions); the
  float version gives different grid points.
- `GoLeftWhileRedundant` / `GoRightWhileRedundant` are called on NULL chains (the walk then returns NULL); `/src` makes them
  static.
- The scan expects every closed figure to end with an explicit line back to its start (`CFigureData::Close` adds it;
  `EndFigure(true)` does not).

