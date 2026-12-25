# CMilTransformDuce

**Base:** `CMilSlaveResource` · **Implements:** none · **Size:** n/a (abstract; concrete sizes: `CMilTransformGroupDuce` 136, `CMilTranslateTransformDuce` 128, `CMilScaleTransformDuce` 160, `CMilMatrixTransformDuce` 152, `CResourceFactory.md`)
**Source:** export/classes/CMilTransformDuce.c (2 functions: `GetMatrix`, `IsOfType`). Vtable `CMilTransformDuce::vftable` 0x7FF4E176FD0.

## Purpose
Abstract 2D transform resource. A transform resource is referenced by visuals (`CMilVisual` +0x60, `SetTransform`, opcode 29) and by transform children (`CMilTransformGroupDuce`), and by brushes (`CMilBrushDuce` relative/absolute transforms), image brushes and the render path (`CDrawingContext::PushTransform`, instruction 119). The base owns the **cached matrix** and the dirty protocol; each concrete class computes its matrix in `GetMatrixCore` (vtable slot 9).

## Field layout (base part)
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00..+0x1F | `CMilSlaveResource` | base | refcount, vptr, notifier list, flags |
| +0x18 | `DWORD` | m_flags | bit0 = **matrix cache dirty**: set by `CMilGeometryDuce::OnChanged` (the vtable +0x40 override used by transforms too) when a dependency changes; the factory also sets it for `CMilMatrixTransformDuce` and `CMilTransformGroupDuce` (`CResourceFactory.md`). bits 1-2 = notifier re-entrancy counter. |
| +0x20 | `CMILMatrix` (4×4 float, 0x40 B) | m_cachedMatrix | the cached matrix returned by `GetMatrix` (+0x20..+0x60; the first pass read 6 doubles). Subclasses keep their own data from +0x60 (see each class). |

Concrete layouts (for `this` = the object): see the concrete docs. The base has no data past +0x50.

## Vtable (base)
| Slot | Offset | Address | Method |
|---|---|---|---|
| 0-2 | +0x00..+0x10 | thunks | QueryInterface, AddRef, Release |
| 3 | +0x18 | (per class) | vector deleting destructor |
| 4 | +0x20 | 0x7FF4E155628 | ProcessSection (base, `E_NOTIMPL`) |
| 5 | +0x28 | 0x7FF4E0B44A8 | base, returns 0 |
| 6 | +0x30 | 0x7FF4E14AE38 | `IsOfType(t)`: `t == 38` (0x26) |
| 7 | +0x38 | per class | `UnRegisterNotifiers()` (base no-op) |
| 8 | +0x40 | 0x7FF4E0D7290 | `OnChanged(flags)`: `CMilGeometryDuce::OnChanged` (sets bit0 of +0x18, returns 1) |
| 9 | +0x48 | (pure) | `GetMatrixCore(CMILMatrix *out)` (pure in the base) |

## Methods

### 0x7FF4E10F808 `HRESULT GetMatrix(const CMILMatrix **out)` (`CMilTransformDuce::GetMatrix`)
1. `*out = NULL`.
2. If `flags & 1` (dirty): `hr = vtable[+0x48](this, &this->m_cachedMatrix)` (`GetMatrixCore`); failure → `DoStackCapture(hr, 0x27)`, return `hr` (out stays NULL). On success clear bit0.
3. `*out = &m_cachedMatrix`; return 0.
Used by `GetMatrixCurrentValue` (`_global.c`, 0x7FF4E0EE930), which captures failures at line 0x2B.

### 0x7FF4E14AE38 `IsOfType(t)` → `t == 38`
All transforms answer 38 (the "transform" category). Concrete classes also accept their own exact type (translate 40, scale 41, matrix 42, transform group 39, matrix 3D 16/14, see the concrete docs).

## Constants
- Type 38 (0x26): transform category (not creatable, `CResourceFactory.md`).
- Flag bit0 of +0x18: matrix cache dirty.
- Error line 0x27 (GetMatrix), 0x2B (GetMatrixCurrentValue caller).

## Relationships
- Subclasses: `CMilTransformGroupDuce`, `CMilTranslateTransformDuce`, `CMilScaleTransformDuce`, `CMilMatrixTransformDuce` (and `CMilRotateTransformDuce`, not in this binary's group list).
- Consumers: `CMilVisual` (+0x60), `CDrawingContext::PushTransform` (vtable +0x68), `CMilLinearGradientBrushDuce` (`GetMatrixCurrentValue` on the brush transforms), `CMilImageBrushDuce`, `CMilTileBrushDuce`.

## Open questions
1. The base `GetMatrixCore` slot is pure: the concrete `UnRegisterNotifiers` (slot 7) and `GetMatrixCore` (slot 9) must be reproduced in each subclass.
2. The factory sets bit0 only for matrix transform (0x2A) and transform group (0x27); translate/scale are dirty only after their first notification (`OnChanged`, which `ProcessUpdate` triggers through `NotifyOnChanged`). This works, but it depends on that ordering: check `GetMatrix` on a freshly created translate before first ProcessUpdate (not reachable in practice).
