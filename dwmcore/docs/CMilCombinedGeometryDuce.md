# CMilCombinedGeometryDuce

**Base:** `CMilGeometryDuce` (primary, +0x00) and `CMilCyclicResourceListEntry` (secondary, at +0x28) · **Implements:** none · **Size:** 0x180 bytes (384) (factory type 0x2D, `AllocClear(384)`, `CResourceFactory.md`; the factory constructs the cyclic entry with the handle table and `CShape` at +0x40; dtor 0x7FF4E115BA0)
**Source:** export/classes/CMilCombinedGeometryDuce.c (7 functions). Vtables: `{for CMilGeometryDuce}` (primary) and `{for CMilCyclicResourceListEntry}` (at +0x28).

## Purpose
A geometry combining two geometries with a boolean mode (union, intersect, xor, exclude; WPF `CombinedGeometry`). The combined shape is **embedded** in the object (a `CShape` at +0x40), so the geometry needs no separate allocation. Opcode 137 (`MILCMD_COMBINEDGEOMETRY`, 20 bytes).

## Field layout
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00..+0x1F | `CMilSlaveResource` (+ `CMilGeometryDuce` cache at +0x20: `CShapeBase*`, the result pointer = `this+0x40`) | base | flags +0x18: bit0 shape dirty, bits 1-2 re-entrancy counter |
| +0x28 | `CMilCyclicResourceListEntry` (secondary vptr at +0x28) | | cyclic list membership; `GetResource` returns `this - 0x28` |
| +0x40 | `CShape` (296 bytes, embedded) | m_shape | the combined result, reset and rebuilt in `GetShapeDataCore` |
| +0x168 | `DWORD` | m_combineMode | from `cmd+8` (`CShapeBase::Combine` mode) |
| +0x170 | `CMilGeometryDuce*` | m_geometry1 | from `cmd+12` (handle), registered |
| +0x178 | `CMilGeometryDuce*` | m_geometry2 | from `cmd+16` (handle), registered |
| +0x180 | | (end) | sizeof 0x180 |

## Vtable
Primary `{for CMilGeometryDuce}`: slot 3 dtor, slot 6 `IsOfType` (0x7FF4E115AFC: `t == 45 || t == 43`), slot 7 `UnRegisterNotifiers` (0x7FF4E115B14), slot 8 `OnChanged` (`CMilGeometryDuce::OnChanged`), slot 9 `GetShapeDataCore` (0x7FF4E115F24). Secondary `{for CMilCyclicResourceListEntry}` at +0x28.

## Methods
### 0x7FF4E116188 `ProcessUpdate(handles, cmd)` (opcode 137, 20 bytes)
Payload: `Type` (+0), `Handle` (+4), `DWORD combineMode` (+8), `HANDLE hGeometry1` (+12), `HANDLE hGeometry2` (+16).
1. `UnRegisterNotifiers()` (vtable +0x38).
2. `m_combineMode = cmd+8`.
3. `m_geometry1 = hGeometry1 != 0 ? GetResource(handles, hGeometry1) : NULL` (missing → `0x88980403`, line 2017).
4. `m_geometry2 = hGeometry2 != 0 ? GetResource(handles, hGeometry2) : NULL` (missing → `0x88980403`, line 2037).
5. `RegisterNotifiers(handles)` (`RegisterNotifier` for both geometries, NULL-safe), `NotifyOnChanged(this, 0)`.
The geometries are resolved without a type check (any geometry-category resource).

### 0x7FF4E116250 `RegisterNotifiers(handles)`: `RegisterNotifier(this, m_geometry1)`, `RegisterNotifier(this, m_geometry2)`.
### 0x7FF4E115B14 `UnRegisterNotifiers()`: `UnRegisterNotifierInternal` for `+0x170` and `+0x178`; both set to NULL.
### 0x7FF4E115F24 `GetShapeDataCore(CShapeBase **out)` (slot 9)
Re-entrancy guard on bits 1-2 of +0x18 (as `NotifyOnChanged`): the body runs only on the outermost entry; otherwise `*out` stays NULL.
1. `CShape::Reset(this+0x40, 0)` (clear the embedded result).
2. `hr = GetGeometryCurrentValue(m_geometry1, &s1)` (`_global.c`; NULL geometry gives `s1 = NULL`). Failure → `DoStackCapture(hr, 72)`, leave.
3. If `s1 == NULL`: allocate a temporary empty `CShape` (296 bytes, `Alloc`, `CShape::CShape`) with flag `tmp1 = 1`; failure → `E_OUTOFMEMORY`, line 75.
4. `hr = GetGeometryCurrentValue(m_geometry2, &s2)`; failure → `DoStackCapture(hr, 83)`, leave (free temps).
5. If `s2 == NULL`: temporary empty `CShape` (`tmp2 = 1`); failure → `E_OUTOFMEMORY`, line 86.
6. `hr = CShapeBase::Combine(s1, s2, m_combineMode, this+0x40, NULL, NULL, 0.25)` (tolerance 0.25); failure → `DoStackCapture(hr, 101)`.
7. Success: `*out = this+0x40`. Release the temporary shapes (vtable +0x00, flag 1).
8. Clear the counter bit; return `hr`.

### 0x7FF4E115BA0 `~CMilCombinedGeometryDuce()`: primary vptr; secondary vptr at +0x28; `UnRegisterNotifiers()`; `~CShape(this+0x40)`; `~CMilCyclicResourceListEntry(this+0x28)`; `~CMilSlaveResource()`.
### 0x7FF4E14ED60 `GetResource()`: returns `this - 0x28` (owner of the cyclic entry).
### 0x7FF4E115AFC `IsOfType(t)` → `t == 45 || t == 43`.

## Constants
- Opcode 137; payload 20 bytes.
- Combine tolerance `0.25` (double, `CShapeBase::Combine` argument).
- Mode values: passed through to `CShapeBase::Combine` (the enum is the WPF `GeometryCombineMode`: Union 0, Intersect 1, Xor 2, Exclude 3, guess; check `CShapeBase::Combine`).
- Errors: `0x88980403` (lines 2017, 2037), `DoStackCapture` 72, 75, 83, 86, 101, `E_OUTOFMEMORY` 0x8007000E.

## Relationships
- Base: `CMilGeometryDuce`, `CMilCyclicResourceListEntry`.
- Uses: `CShapeBase::Combine`, `CShape`, `GetGeometryCurrentValue` (`_global.c`), `CMilSlaveResource` notifier APIs.
- Used by: clips, `DrawGeometry`, window nodes.

## Open questions
1. Enum values of the combine mode (see Constants) to be confirmed in `CShapeBase::Combine`. `GetShapeDataCore` calls
   `Combine(geometry1, geometry2, mode, ..., 0.25 tolerance, false)`; the two geometries are type 0x2B.
2. The `CShape` at +0x40 is embedded and is reset on each rebuild; any shape pointer handed out (`*out`) must not outlive the next rebuild. Confirm the callers copy or use it immediately.
