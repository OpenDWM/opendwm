# CMilTransformGroupDuce

**Base:** `CMilTransformDuce` (primary, +0x00) and `CMilCyclicResourceListEntry` (secondary, at +0x60) · **Implements:** none · **Size:** 0x88 bytes (136) (factory type 0x27, `AllocClear(136)`; the factory builds the cyclic entry with the handle table; dtor 0x7FF4E151A2C)
**Source:** export/classes/CMilTransformGroupDuce.c (7 functions). Vtable `CMilTransformGroupDuce::vftable{for CMilTransformDuce}` 0x7FF4E177180 (secondary `{for CMilCyclicResourceListEntry}` at +0x60).

## Purpose
A composite transform: the product of an ordered list of child transforms (type 38 category). Opcode 132 (`MILCMD_TRANSFORMGROUP`, variable length: header then a DWORD array of handles). Children are notifier sources of the group, so their changes propagate up.

## Field layout
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00..+0x4F | base | | `CMilTransformDuce` (flags +0x18: bit0 cache dirty, bits 1-2 re-entrancy counter used by `GetMatrixCore`) |
| +0x60 | `CMilCyclicResourceListEntry` (secondary) | | cyclic-list membership (`CMilCyclicResourceListEntry`, not in this group); `GetResource` (0x7FF4E14E970) returns `this - 0x60` |
| +0x78 | `DWORD` | m_childCount | number of children |
| +0x80 | `CMilSlaveResource**` | m_children | heap block of child pointers, filled by `UnmarshalResourceArray` |

## Vtable
Primary (`{for CMilTransformDuce}`): slot 3 dtor 0x7FF4E14ADF8, slot 6 `IsOfType` 0x7FF4E14AE48, slot 7 `UnRegisterNotifiers` 0x7FF4E14E920, slot 8 `OnChanged` (`CMilGeometryDuce::OnChanged`), slot 9 `GetMatrixCore` 0x7FF4E151A80.

## Methods
### 0x7FF4E14E808 `ProcessUpdate(handles, cmd, data, cbData)` (opcode 132)
`cmd` = `{UINT Type; HANDLE Handle; UINT cbChildren (cmd+8)}`; `data` = `cmd+12`: `cbChildren` bytes of DWORD handles (a
byte size, the `cbArray` of `UnmarshalResourceArray`, not a count).
1. `cbChildren = cmd+8`; `UnRegisterNotifiers()` (vtable +0x38).
2. `UnmarshalResourceArray(&data, &cbData, cChildren, 0x26, NULL, &m_childCount, &m_children, handles, 0)`: resolves the handles into `m_children`, type 0x26 (transform category). Failure → `DoStackCapture(hr, 1499)`, `UnRegisterNotifiers`, return.
3. `RegisterNotifiers(handles)` → `CMilSlaveResource::RegisterNNotifiersInternal(this, m_children, m_childCount)` (failure → line 1502).
4. `NotifyOnChanged(this, 0)`.

### 0x7FF4E14E8E8 `RegisterNotifiers(handles)`: `RegisterNNotifiersInternal`; failure → `DoStackCapture(hr, 0x5F6)`.
### 0x7FF4E14E920 `UnRegisterNotifiers()`
If `m_children`: `UnRegisterNNotifiersInternal(this, m_children, m_childCount)` (drops each child's notifier entry and reference), free the array (`g_pProcessHeap->Free`), `m_children = NULL`. Always `m_childCount = 0`.
### 0x7FF4E14E970 `GetResource()`: returns `this - 0x60` (the owner of the cyclic entry).
### 0x7FF4E151A80 `GetMatrixCore(CMILMatrix *out)` (slot 9)
1. `CBaseMatrix::SetToIdentity(out)`.
2. Re-entrancy guard: bump the counter in bits 1-2 of +0x18 (the same protocol as `NotifyOnChanged`). If the new counter is not 1, skip the loop (out = identity, return 0).
3. For `i` in `0..m_childCount-1`: `child = m_children[i]` (NULL → `DoStackCapture(E_INVALIDARG, 61)`); `hr = GetMatrixCurrentValue(child, &m)` (dirty-aware, `CMilTransformDuce::GetMatrix`); failure → `DoStackCapture(hr, 55)`; `CBaseMatrix::Multiply(out, m)` (out = out × m, in child order).
4. Decrement the counter; return the last `hr` (0 on success).

### 0x7FF4E14AE48 `IsOfType(t)` → `t == 39 || t == 38`
### 0x7FF4E151A2C `~CMilTransformGroupDuce()`: primary vptr; secondary vptr at +0x60; `UnRegisterNotifiers()`; `~CMilCyclicResourceListEntry(this+0x60)`; `~CMilSlaveResource()`.

## Constants
- Opcode 132. Payload: 12 bytes + 4 per child.
- Transform category 38 (child type check), group type 39.
- Errors: `DoStackCapture` lines 1499, 1502, 0x5F6, 55, 61; `E_INVALIDARG` for a NULL child.

## Relationships
- Base: `CMilTransformDuce`, `CMilCyclicResourceListEntry`.
- Children: any `CMilTransformDuce` (translate, scale, matrix, nested group).
- Uses: `UnmarshalResourceArray`, `CMilSlaveResource::{RegisterNNotifiersInternal, UnRegisterNNotifiersInternal}`, `GetMatrixCurrentValue` (`_global.c`), `CBaseMatrix::{SetToIdentity, Multiply}`.
- Used by: `CMilVisual`, brushes, `CDrawingContext::PushTransform`.

## Open questions
1. The multiplication order `out = out × child` (first child applied first, in row-vector convention) is taken from the code; confirm `CBaseMatrix::Multiply`'s operand convention against the group 2/4 docs.
2. The re-entrancy counter in bits 1-2 of +0x18 is the same protocol as `CMilSlaveResource::NotifyOnChanged` (cycle guard).
