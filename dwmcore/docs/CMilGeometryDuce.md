# CMilGeometryDuce

**Base:** `CMilSlaveResource` · **Implements:** none · **Size:** abstract base (concrete: rectangle 0x58, combined 0x180, path 0x150, mesh 2D 0x98, 2D group 0x88, mesh 3D 0x68; see `CResourceFactory.md`)
**Source:** export/classes/CMilGeometryDuce.c (4 functions: `GetShapeData`, `OnChanged`, `IsOfType`, `GetBoundsSafe`). Vtable prefix in `CMilBrushDuce`/transform style; the geometry vtable for each concrete class starts with this base.

## Purpose
Base class of the 2D geometry resources (types 0x2C rectangle, 0x2D combined, 0x2E path, and the mesh/group geometries that derive from `CMilGeometry2DDuce`). A geometry resource is referenced by clips (`CMilVisual` +0x68, `SetClip`, opcode 30), by drawing instructions (`DrawGeometry`, instruction 111) and by window nodes (sprite clip, DX clip, `CWindowNode.md`). The base owns a **shape cache** (`CShapeBase*` at +0x20) that is rebuilt lazily whenever the geometry's inputs change.

## Field layout (base)
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00..+0x1F | `CMilSlaveResource` | base | flags +0x18: bit0 = **shape cache dirty** (set by `OnChanged`), bits 1-2 notifier counter |
| +0x20 | `CShapeBase*` | m_pShape | cached shape (non-owning alias in the rectangle case, owning in others; see the concrete docs). NULL = not built. |

## Vtable (base slots as inherited)
| Slot | Offset | Method |
|---|---|---|
| 3 | +0x18 | vector deleting destructor (concrete) |
| 6 | +0x30 | `IsOfType(t)`: `t == 43` (0x2B, the geometry category) |
| 8 | +0x40 | `OnChanged(flags)`: `CMilGeometryDuce::OnChanged` (0x7FF4E0D7290) |
| 9 | +0x48 | `GetShapeDataCore(CShapeBase **)` (virtual, per class; builds the shape; called with the `this` and the cache address by `GetShapeData`). |

## Methods
### 0x7FF4E0B792C `GetShapeData(CShapeBase **out)`
1. `*out = NULL`.
2. If `flags & 1` (dirty): `m_pShape = NULL`; `hr = vtable[+0x48](this, &m_pShape)` (build). Failure → `DoStackCapture(hr, 0x5D)`, return `hr`. On success clear bit0.
3. `*out = m_pShape`; return 0.

### 0x7FF4E0D7290 `OnChanged(flags)` (slot 8)
`flags |= 1` (cache dirty); return 1 (propagate to dependents). This is the mechanism by which a changed input (animation, child, mesh) invalidates the cache.

### 0x7FF4E14AD28 `IsOfType(t)` → `t == 43`.

### 0x7FF4E1517A8 `GetBoundsSafe(MilRectF *out)`
1. `hr = GetShapeData(&shape)`; failure → `DoStackCapture(hr, 56)`.
2. `hr = shape->vtable[+0x60](shape, out)` (the shape's bounds getter, slot 12); failure → `DoStackCapture(hr, 59)`.
3. If `hr == 0x8898000A` (`WGXERR_*` "unbounded"/infinite geometry): `hr = 0`, `*out = TMilRect::sc_rcInfinite` (the infinite rectangle).
4. Return `hr`.

## Constants
- Type 43 (0x2B): geometry category. Exact types: 44 (rectangle), 45 (combined, category and exact), 46 (path), 11 (mesh 2D category, `CMilGeometry2DDuce`), 13 (2D group).
- Flag bit0 of +0x18: shape cache dirty.
- `0x8898000A` (-2003304438): "no bounds / infinite" from the shape bounds getter.
- Lines: 0x5D (GetShapeData), 56, 59 (GetBoundsSafe).

## Relationships
- Subclasses: `CMilRectangleGeometryDuce`, `CMilCombinedGeometryDuce`, `CMilPathGeometryDuce`, `CMilGeometry2DDuce` (→ `CMilMeshGeometry2DDuce`, `CMilGeometry2DGroupDuce`), `CMilMeshGeometry3DDuce` (3D mesh; separate hierarchy).
- Uses: `CShapeBase` family (`CShape`, `CRectangle`), `TMilRect::sc_rcInfinite`.
- Consumers: `CMilVisual::SetClip`, `CDrawingContext::PushClip`/`DrawGeometry`, `CWindowNode` (`GetSpriteClipShape`, `GetDxClipShape`), `CScanner`-based clipping.

## Open questions
1. `GetShapeData` passes `(this, &m_pShape)` to the virtual slot 9 (the Hex-Rays output shows no arguments). The concrete classes write the cache, so `m_pShape` is the non-owning alias; rectangle keeps the owned shape at +0x28 (see `CMilRectangleGeometryDuce.md`). Verify the argument list in the asm.
2. The bounds getter is slot 12 (`+0x60`) of the shape (`CShapeBase::GetBounds`-like); confirm with the shape class docs.
