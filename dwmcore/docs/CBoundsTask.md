# CBoundsTask

**Base:** none (vptr at +0x00; `CBoundsTask::vftable` @ 0x7FF4E17E5F0) · **Implements:** a point/line sink used by the geometry flattener (`DoLine(const MilPoint2F &)`) · **Size:** at least 0x30 bytes (guess from the fields used)
**Source:** export/classes/CBoundsTask.c (2 functions)

## Purpose
A flattening task that accumulates the bounds of a path. The geometry flattener calls `DoLine` for each line segment
of the flattened outline; each point is optionally transformed and then folded into a CBounds accumulator. Used to
compute tight bounds of shapes for the render pass (group 8 geometry code calls it through its sink interface).

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | void* | vptr | `CBoundsTask::vftable` |
| +0x10 | CBounds* | m_bounds | accumulator updated with each point (`CBounds::UpdateWithPoint`) |
| +0x18 | const CMILMatrix* | m_transform | optional transform (NULL = identity) |
| +0x20 | GpPointR (2 doubles) | m_point | scratch point: transformed point, or the raw point widened to double |

The pseudocode reads the bounds pointer in one place at `this+16` and in the other at `this+16` through a stale
variable; both are the same field (see open question 1).

## Vtable
| Slot | Method |
|------|--------|
| 0 | scalar deleting destructor (0x7FF4E151854) |
| 1-3 | COMDAT-folded with `CFlipChain::ProcessSection` (0x7FF4E155628): ignore those entries, they belong to the sink interface of another class |

`DoLine` (0x7FF4E0D8C90, returns HRESULT 0) is the entry the flattener uses; it is not in the slots above because the
interface is a sink whose slot layout is not in this export.

## Methods
### 0x7FF4E0D8C90 DoLine(const MilPoint2F &p) -> HRESULT
Calls DoLineNoHRESULT and returns S_OK.

### 0x7FF4E0D8CB0 DoLineNoHRESULT(const MilPoint2F &p)
- If `m_transform` is non-null: `TransformPoint(m_transform, p, &m_point)` (m_point receives the transformed point as GpPointR doubles), then `CBounds::UpdateWithPoint(m_bounds, &m_point)`.
- Else: `m_point.x = (double)p.x; m_point.y = (double)p.y`; `CBounds::UpdateWithPoint(m_bounds, &m_point)`.

## Relationships
- Accumulator: CBounds (group 8). Transform: CMILMatrix (group 8). Point type: GpPointR (group 8).
- Used by the geometry bounds code (group 8 `CShapeBase`/`CScanner` family).

## Open questions
1. The pseudocode of DoLineNoHRESULT uses a stale variable (`v5`, `v6`) for the bounds pointer in the transformed branch; by symmetry it is `m_bounds` (this+0x10). Check the asm at 0x7FF4E0D8CB0 before re-implementing.
2. The vtable slots 1-3 are folded into the flip-chain sink; the real interface name and its slot count are unknown (check the vtables.txt entry for the sink interface that CBoundsTask implements).
