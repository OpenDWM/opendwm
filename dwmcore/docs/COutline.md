# COutline (with nested CPreFigure and CPreFigurePool)

**Base:** `CScanner` (CScanner.md) · **Size:** at least 0x242 bytes (scanner base 0x1FA, then the pre-figure pool at +0x210,
the chain block at +0x218, the shape at +0x230, the output object at +0x238, two flag bytes at +0x240/+0x241).
Constructed by `COutline(CShape *shape, double tolerance)`, i.e. the shape being outlined and the scanner tolerance.
**Source:** `export/classes/COutline.c` (15 functions), `COutline__CPreFigure.c` (3), `COutline__CPreFigurePool.c` (1).
Vtable `0x7FF4E17AB60`.

## Purpose
`COutline` is a scanner whose output is not triangles but **outline figures**: it sweeps the input figures (CScanner
chains) and, at the junctions, pairs up the chains that bound the swept region. Each resulting **pre-figure** is one
boundary loop (a left chain and a right chain joined at their ends). When a pre-figure is complete it is added to the
shape (`CShape`) as a new figure, via `CShape`'s slot 13 (`AddOutlineFigure`, see CShape.md), and its vertices are sent to
the shape's figure builder with the callbacks stored in the object. In other words: the outline of the union of the
input figures, as a new shape. The stroker and the shape code use it to turn a filled region into a path.

Thread: synchronous, on the thread that builds the shape. Lifetime: created on the stack or in the outline path,
destroyed after `Scan()` (the CScanner destructor runs).

## Field layout (COutline-specific; the CScanner base is at 0x000..0x1F9, see CScanner.md)
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x200 | `fn*` | m_addVertex | `void (COutline::*)(CVertex*, bool, bool)`-style callback. Set to `COutline::AddVertexSimple` (`0x7FF4E0D237C`) in the ctor. Called by `AddChainToFigure` for every vertex of an output chain. |
| +0x208 | `fn*` | m_closeFigure | set to `COutline::CloseFigureSimple` (`0x7FF4E0D2DAC`) in the ctor; called after the last chain of a pre-figure |
| +0x210 | `CPreFigurePool` | m_preFigures | vptr (CIntersectionPool-style) at +0x210, `TMemBlockBase<CPreFigure>` at +0x218 (the ctor constructs the block at +0x218) |
| +0x230 | `CShape*` | m_shape | the shape being outlined; its vtable slot 13 (+0x68) is `AddOutlineFigure` (see CShape.md) |
| +0x238 | `IOutlineSink*` | m_output | the object receiving the figure builder calls: `vt[0]` begin figure (`StartFigure`), `vt[1]` add vertex (`(vertex, flagA, flagB)`), `vt[3]` close figure. Set by the shape before `Scan()`; 0 in the ctor (`COutline::AddOutlineFigure` passes `this+0x238` to the shape). |
| +0x240 | `BYTE` | m_reverse | set by `AddChainToFigure`: `(chain.flags & 0x10) == 0` (the output runs the chain in reverse) |
| +0x241 | `BYTE` | m_chainSide | set by `AddChainToFigure`: 1 for an "inside" chain (flag test of the tessellator), 0 otherwise; passed along with the vertex |

Note: the decompiled `this+568` (0x238) is passed to `CShape::vt[13]`; it is the address of the output slot inside
`COutline`, not the sink object itself.

## Vtable
`COutline::vftable` @ `0x7FF4E17AB60`:

| Slot | Offset | Method |
|------|--------|--------|
| 0 | +0x00 | scalar deleting destructor |
| 1..6 | +0x08..+0x30 | the CScanner methods (StartFigure, AddLine, SetCurrentVertexSmooth, folded no-op, EndFigure, SetFillMode) |
| 7 | +0x38 | `COutline::ProcessTheJunction()` (`0x7FF4E0D2730`) |
| 8 | +0x40 | folded `CFillTessellator::SendGeometryModifiers` body (`return 0`): COutline does no per-vertex work; `ProcessCurrentVertex` is a no-op |

The same CScanner junction body is shared by `CBoolean` (vtable `0x7FF4E17ABB0`): its slot 7 is also
`COutline::ProcessTheJunction` (folded COMDAT), its slot 8 the no-op.

## Methods

### `0x7FF4E0D2D30 COutline(CShape *shape, double tolerance)`
`CScanner(tolerance)`; vptr; `TMemBlockBase<CChain>` at +0x218 constructed; the pool vptr at +0x210; `m_output = 0`;
`m_addVertex = AddVertexSimple`; `m_shape = shape`; `m_closeFigure = CloseFigureSimple`.

### `0x7FF4E0D2298 AddOutlineFigure()` returns HRESULT
`return m_shape->vt[13](m_shape, &m_output)`: asks the shape to start a new figure in its outline and gives it the output
slot (`CShape` slot 13, `+0x68`, see CShape.md).

### `0x7FF4E0D22FC StartFigure(const CChain *c)` returns HRESULT
`hr = m_output->vt[0]()` (begin a figure in the output; the `***` in the pseudocode is `output->vt[0]`). Error 0x2CF (719).

### `0x7FF4E0D237C AddVertexSimple(const CVertex *v, bool a, bool b)` returns HRESULT
`hr = m_output->vt[1](v, a, b)` where `a = v.smooth (byte +0x18)`; error 0x2EA (746). The default vertex callback.

### `0x7FF4E0D2DAC CloseFigureSimple()` returns HRESULT
`hr = m_output->vt[3]()` (close the output figure); on success `m_output = 0`. Error 0x2FE (766).

### `0x7FF4E0D26A0 AddChainToFigure(CChain *c)` returns HRESULT
Emits one chain (the side of a boundary) into the current output figure:
```c
if (IsRightSide(c)) {                   // the 0x100 ^ 0x1000 test, see CTessellator.md
    m_chainSide = 0; m_reverse = (c.flags & 0x10) == 0;
    for (v = c.last.prev-chain-walk...; v; v = v.next[+0x28 or +0x20]) hr = m_addVertex(this, v); // error 672
} else {
    m_chainSide = 1; m_reverse = (c.flags & 0x10) != 0;
    for (v = c.first.next...; v; v = v.next) hr = m_addVertex(this, v);          // error 683
}
```
The vertex walk uses `CVertex +0x20` (next) in the forward case and `+0x28` (prev) in the reverse case
(the chain's vertex list in both directions). Each vertex is passed to the callback stored at `+0x200`.

### `0x7FF4E0D2730 ProcessTheJunction()` (slot 7) returns HRESULT
The same junction decision tree as CTessellator's (CTessellator.md), with the outline actions in each leaf:
- `AppendTails(l, r)` (error 263): join tails of two pre-figures (see below).
- `ResetBoth` (error 265): recompute the junction's pair of chains after a join.
- `AppendTailPairs` (errors 270/271/277/278): append pairs of chains at the tail of the junction (the `bool&` out is
  "more to do").
- `AppendPairs(a, b, c, d)` (line 212 path): append pairs when the junction has a head and a tail.
The decision tree uses the same chain flags and walks (`GoRightWhileRedundant` / `GoLeftWhileRedundant` with mask 0x2600).

### `0x7FF4E0D2838 AppendTailPairs(CChain *a, CChain *b, bool &more)` returns HRESULT
Pairs the tail vertices of chains `a` and `b`; `more` is set when another pair is pending. Uses the pre-figure of each chain
(`chain+0x38`).

### `0x7FF4E0D2904 AppendTails(CChain *a, CChain *b)` returns HRESULT
```c
pa = a.prefig (chain+0x38);  pb = b.prefig (chain+0x38);       // errors 570 if either is NULL
if (pb != pa) {                                                // two different pre-figures: join them
    a.next(+0x40) = b;  pa.Assume(pb);                         // CPreFigure::Assume: pa takes pb's right chain
} else {                                                       // the same pre-figure closes into a loop
    pa.AddToShape(this)  (error 575);                          // emit the completed figure
    m_closeFigure(this)  (error 576);
}
pool.Free(pb);
```

### `0x7FF4E0D2DEC AppendPairs(CChain *a, CChain *b, CChain *c, CChain *d)` returns HRESULT
Appends two pairs: `AppendHeadPairs(a, b, &more)` then the tail pairs `(c, d)` (when `more`). Used when the junction has pairs
at both ends.

### `0x7FF4E0D2E78 AppendHeadPairs(CChain *a, CChain *b, bool &more)` returns HRESULT
The head counterpart of `AppendTailPairs`: joins the head of pre-figures.

### `0x7FF4E0D2F48 StartPreFigure(CChain *a, CChain *b)` returns HRESULT
`if (a == b)` error 382 (-2003304444). Else `CPreFigurePool::AllocatePreFigure(pool, a, b)` (error 384 on NULL), then
`a.+0x40 = b` (`a.next = b`, the chain that continues the figure).

### `0x7FF4E0D315C ResetBoth(CChain *&a, CChain *&b)` returns HRESULT
`na = GoRightWhileRedundant(a.right, 0x2600)`; if `na == b.prev` or `na == NULL`: both pointers become NULL; else
`a = na` and `b = GoLeftWhileRedundant(b.left...)` (error 342 / line 0x156 = 342 if NULL).

### `0x7FF4E0D8F0C Append(CChain *a, CChain *b, bool before)`
Links chain `a` to chain `b`: if `before`: `b.next = a; a.prefig = b.prefig; a.prefig.next = a` (the new chain goes in front);
else `a.next = b (+0x40 of a = b); a.prefig = b.prefig; b.prefig.first = a`. (The fields are the chain's +0x38 and +0x40 that
CScanner leaves zeroed; this class uses them as the pre-figure and continuation links.)

### `0x7FF4E10BD90 ResetLeft(CChain *&a, CChain *&b)` returns HRESULT
The left-side counterpart of `ResetBoth`.

## Nested classes

### COutline::CPreFigure (0x10 bytes, from CPreFigurePool)
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | `CChain*` | m_first | the first chain of the boundary loop (its `+0x38` points back to this pre-figure) |
| +0x08 | `CChain*` | m_last | the last chain (its `+0x38` points back to this pre-figure) |

- `0x7FF4E0D2FF0 Initialize(CChain *a, CChain *b)`: `a.prefig = this; this.first = a; b.prefig = this; this.last = b`.
- `0x7FF4E0D8D30 Assume(CPreFigure *other)`: takes over `other.last`: `other.last.prefig = this; this.last = other.last;
  other.last = other.first = NULL`.
- `0x7FF4E0D298C AddToShape(COutline &o)` returns HRESULT: `o.AddOutlineFigure()` (error 96); `o.StartFigure(this.first)`
  (error 97); for each chain `i` from `m_first` following `i.next` (+0x40): `o.AddChainToFigure(i)` (error 102). Then
  `m_first = m_last = NULL`.

### COutline::CPreFigurePool (at COutline+0x210)
`TMemBlockBase<CPreFigure>` at +0x08.
- `0x7FF4E0D2F9C AllocatePreFigure(CChain *a, CChain *b)` returns `CPreFigure*`: allocate (error 0x87 on failure), then
  `CPreFigure::Initialize(p, a, b)`.

## Constants
| Value | Meaning |
|-------|---------|
| 0x2600 | chain mask for redundant chains (CScanner / CTessellator) |
| 0x100 ^ 0x1000 | `IsRightSide` test (CTessellator.md) |
| chain flag 0x10 | direction (output reversal) |
| error lines 96..102, 212, 263..278, 342, 382..384, 570..576, 672, 683, 719, 746, 766 | original source lines |

## Relationships
- `CScanner` (CScanner.md) for the sweep; `CShape` (CShape.md) receives the figures through its slot 13
  (`AddOutlineFigure`) and the output object at `+0x238`.
- Same junction walk and chain flags as `CTessellator` (CTessellator.md); the difference is the leaf action (pairing boundary
  chains and emitting outline figures, instead of triangles).
- `CBoolean` (vtable `0x7FF4E17ABB0`) reuses the same `ProcessTheJunction` body (folded), so boolean operations use the
  same boundary logic (see CBoolean.md, not yet written in this pass).

## Open questions
Settled from the asm (`src/COutline.cpp`, tested through `Diff_CShapeBase_Combine`):
1. Resolved: +0x238 is the `IFigureBuilder` of the figure being written (from `CShape::AddNewFigure`, slot +0x68):
   `StartAt`, `LineTo(x, y, smooth)`, `Close`.
2. Only the constructor installs `AddVertexSimple` / `CloseFigureSimple`; no other assignments exist in the binary.
3. Resolved: a right boundary is walked from its last vertex's predecessor backwards, a left one from its first vertex's
   successor forwards (`m_fForward`, +0x241; `m_fChainGoesUp`, +0x240, is written but not read).
4. Resolved: CTessellator and COutline use chain +0x38 for different owner data; they never share chains.

