# CBoolean (with nested CBooleanClassifier)

**Base:** the CScanner/COutline sweep (CScanner.md, COutline.md); CBoolean has no methods of its own in this export (only a vtable
at 0x7FF4E17ABB0). The class is the boolean-operation scanner: `CShapeBase::Combine` builds a COutline and then swaps its
vtable to CBoolean's (CShapeBase.md). **Source:** the boolean behaviour is in `export/classes/CBoolean__CBooleanClassifier.c`
(3 functions). The vtable is listed in `vtables.txt` as `CBoolean::vftable` (0x7FF4E17ABB0).

## What CBoolean is
A scanner over **two operands**. Operand A is populated first; `CChainPool::SetNext()` then flips the pool flag so every chain
of operand B gets bit 0 set in its flags word (CScanner.md: the chain initial flags come from the pool, `+0x24`). So **chain flag
bit 0 = operand index** (0 = A, 1 = B). The scanner's sweep is the same as COutline's; the difference is the classifier, which
decides for each boundary chain whether it survives the boolean operation.

CBoolean's vtable: slot 0 dtor, slots 1..6 CScanner methods, slot 7 `COutline::ProcessTheJunction` (shared COMDAT body), slot 8
the no-op `return 0` (no per-vertex work). The junction output goes into the result shape through COutline's output object.

## Mode numbers (MilCombineMode, from udwm src/milcore.h)
`0 = Union`, `1 = Intersect`, `2 = Xor`, `3 = Exclude` (A minus B). The value is stored in the classifier at +0x08.

---

## CBoolean::CBooleanClassifier (the classifier; vtable 0x7FF4E17E3A0)

### Layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | void* | vptr | `CBoolean::CBooleanClassifier::vftable` |
| +0x08 | DWORD | m_mode | MilCombineMode (0..3) |
| +0x10 | CChain* | m_pendingA | first operand-A chain at or right of the left neighbour (cleared after use) |
| +0x18 | CChain* | m_pendingB | first operand-B chain at or right of the left neighbour |
| +0x20 | CChain* | m_lastA | last operand-A chain classified (the previous A boundary) |
| +0x28 | CChain* | m_lastB | last operand-B chain classified |
| +0x30 | BYTE | m_insideA | operand A is inside at the current position (from the last A chain) |
| +0x31 | BYTE | m_insideB | operand B is inside at the current position |

(The pending and last slots are indexed by the chain's operand bit: `this[2 + op]` for pending, `this[4 + op]` for last, and
`this[48 + op]` for the inside byte, in the decompiler's byte indexing.)

Constructor `CBooleanClassifier(MilCombineMode mode)` (0x7FF4E0D23DC): vptr; `m_mode = mode`; all pointers and both inside bytes = 0.

### Classify(CChain *left, CChain *first, CChain *right) (0x7FF4E0D240C) — the CScanner::CClassifier entry
Called by `CJunction::Classify` (CScanner.md) with the junction's left neighbour, the first chain of the batch and the right neighbour.
1. Pending slots: from `left`, walk right while the chain is operand B; `m_pendingA` = the first A chain (flag bit 0 = 0) found;
   the same walk with the other condition gives `m_pendingB`, the first B chain. (The walks follow the chain's `+0x18` right link.)
2. Last slots: from `right`, walk left (`+0x20`) to the nearest A chain (`m_lastA`) and the nearest B chain (`m_lastB`).
3. Inside-left flags: `m_insideA = (m_lastA != NULL) && !(m_lastA.flags & 0x100)`; `m_insideB` likewise from `m_lastB`.
   (The byte is bit 8 of the flags word, the CScanner winding result: 0x100 set = outside.)
4. For each chain `c` of the batch (from `first` following `+0x18`): `ClassifyChain(c)`.

### ClassifyChain(CChain *c) (0x7FF4E0D25F0)
```c
op = c.flags & 1;                       // operand of this boundary
if (m_pending[op]) {                    // continuing a run of the same operand
    c.ContinueFn(c);                    // +0x58: inherit winding and inside bits from the left neighbour of this operand
    m_pending[op] = NULL;
} else {
    c.ClassifyFn(c, m_last[op]);        // +0x50: ClassifyWinding / ClassifyAlternate against the previous chain of this operand
}
m_inside[op] = !(c.flags & 0x100);      // this operand's inside state after c
m_last[op]  = c;
if (c.flags & 0x200) return;            // already decided by the winding pass
other = 1 - op;
switch (m_mode) {
  case 0 /* Union */:     return;                          // no change; the winding flags decide
  case 1 /* Intersect */: if (m_inside[other]) return;       // keep
                          c.flags |= 0x2000; return;        // drop: the other operand is outside
  case 2 /* Xor */:       if (!m_inside[other]) return;      // keep unchanged
                          c.flags ^= 0x1000; return;         // flip the side bit
  case 3 /* Exclude */:   if (op == 0) {                     // A boundary: keep only if B is outside
                              if (m_inside[1]) c.flags |= 0x2000;   // B inside: drop
                              return;
                          }
                          if (m_inside[0]) { c.flags ^= 0x1000; return; }   // B boundary inside A: flip
                          c.flags |= 0x2000; return;                           // B boundary outside A: drop
}
```
The side bit `0x1000` is the one the tessellator reads (CTessellator.md: `IsRightSide = bit8 ^ bit12`) and `0x2000` is the mask
that the junction walks skip (`0x2200` / `0x2600`, CScanner.md). Thus the classifier produces, per chain, "drop" (0x2000) or "flip the
side" (0x1000), and the tessellator and the outline emit only what remains.

Note the decompiled structure of the Exclude case (mode 3, operand B) falls through to the drop label when A is outside; the
switch above restates the same decisions.

## Notes
- The boolean result of a pair of operands is therefore determined by: the winding/alternate classification of each operand separately
  (CScanner), then the mode rule above.
- Chains already tagged 0x200 by the winding pass are not reconsidered (`if (flags & 0x200) return;`).

## Relationships
- CScanner (CScanner.md) provides the chain structure and `ClassifyWinding` / `ContinueWinding` used through the chain function pointers.
- COutline (COutline.md) supplies the output; CShapeBase::Combine (CShapeBase.md) builds the classifier with the mode and runs the scan.
- CTessellator (CTessellator.md) reads the flags this classifier writes.

## Open questions
Settled from the asm (`src/CBoolean.cpp`, `Diff_CShapeBase_Combine`):
1. Resolved: `MilCombineMode` is Union 0, Intersect 1, Xor 2, Exclude 3 (`src/milcore.h`). Per starting chain of operand
   `op` that is not redundant, with `inside` = the other operand is inside on the chain's right:
   Union: drop (0x2000) if inside. Intersect: drop if not inside. Xor: flip (0x1000) if inside. Exclude: operand A drops if
   inside B; operand B flips if inside A, else drops.
2. Resolved: the continuation call passes the pending (first ending) chain of the same operand (`rdx = m_pending[op]`).
3. Resolved: `Classify` walks the ending chains rightwards from the left neighbour for each operand's first ending chain, and
   leftwards from the chain left of the junction for each operand's last chain; `inside[op]` = that chain exists and does
   not have 0x100.
- CBoolean is built inline by `CShapeBase::Combine` (0x280 bytes on the stack): COutline, then the classifier at +0x248;
  the junction's classifier pointer is redirected to it.

