# TMilSlaveValue (template family `TMilSlaveValue<T, CMD, N>`)

**Base:** `CMilSlaveResource` (→ `CMILCOMBase`) · **Implements:** none beyond the base · **Size:** `0x20 + sizeof(T)` (see instances below)
**Source:** export/classes/TMilSlaveValue.c (19 functions: `IsOfType`, `ProcessUpdate`, constructors, for six instances; `GetCurrentValue` / `GetTypeSpecificResource` live in `_global.c`)

Instances (template arguments `T`, command struct `CMD`, MIL resource type `N`):

| `N` | `T` | `CMD` | object size | value at | value size | vftable |
|---|---|---|---|---|---|---|
| 28 (0x1C) | `double` | `MILCMD_DOUBLERESOURCE` | 40 | +0x20 | 8 | 0x7FF4E176DA0 |
| 29 (0x1D) | `_D3DCOLORVALUE` | `MILCMD_COLORRESOURCE` | 48 | +0x20 | 16 | 0x7FF4E176DF0 |
| 30 (0x1E) | `MilPoint2D` | `MILCMD_POINTRESOURCE` | 48 | +0x20 | 16 | 0x7FF4E176E40 |
| 31 (0x1F) | `MilPointAndSizeD` | `MILCMD_RECTRESOURCE` | 64 | +0x20 | 32 | 0x7FF4E176E90 |
| 32 (0x20) | `MilSizeD` | `MILCMD_SIZERESOURCE` | 48 | +0x20 | 16 | 0x7FF4E176EE0 |
| 33 (0x21) | `_MilMatrix3x2D` | `MILCMD_MATRIXRESOURCE` | 80 | +0x20 | 48 | 0x7FF4E176C80 |
| 34 (0x22) | `MilColorTransform` | `MILCMD_COLORTRANSFORMRESOURCE` | 136 | +0x20 | 100 | 0x7FF4E176CD0 |

Sizes come from `CResourceFactory::Create` (`CResourceFactory.md`), which allocates with `Alloc` (not zeroed): the constructor zeroes the value. The `N` values are the MIL resource-type numbers of `CMilSlaveResource::IsOfType`.

## Purpose
Server-side holder for one scalar, point, rectangle, size, matrix or colour-transform value, sent by udwm as a "resource update" command (`udwm.md` §5, opcodes 17-24: double 17/18, point 19/20/22, rect 21, matrix 23, colour transform 24). The value is kept in the object so that animated or constant parameters of other resources (brush opacity, transform components, viewport and viewbox rectangles, colour transform) can be given as a resource handle; the consumer reads it through `GetCurrentValue<T, V>` (below) at render time, and gets change notification through the base class notifier list.

Created with a handle by `CResourceFactory::Create`; lives in the composition's handle table until its handle is released (`MILCMD_CHANNEL_DELETERESOURCE`, opcode 11). Owned by the table; other resources reference it through `AddHandleToArrayAndReplace` (`CMilSlaveResource.md`).

Thread: the composition (render) thread only.

## Field layout
Derived from `CMilSlaveResource` (`CMilSlaveResource.md`), then:

| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | `void*` | vptr | `TMilSlaveValue<T,CMD,N>::vftable` (one per instance) |
| +0x08 | `LONG` | m_cRef | `CMILCOMBase` refcount |
| +0x10 | `CPtrArrayBase` | m_dependents | notifier list (base) |
| +0x18 | `DWORD` | m_flags | base flags (bits 1-2 notify re-entrancy counter) |
| +0x20 | `T` | m_value | the value (`double` / `D3DCOLORVALUE` / `MilPoint2D` / `MilPointAndSizeD` / `MilSizeD` / `_MilMatrix3x2D` / `MilColorTransform`) |

Field notes:
- `MilPointAndSizeD` is `{double x, y, width, height}` (32 bytes).
- `_MilMatrix3x2D` is 6 doubles, `MilColorTransform` is 25 floats (5×5, row-major; `m[4]` row is the offset row, per udwm's `CVisual::SetColorTransform`).
- `_D3DCOLORVALUE` is `{float r, g, b, a}`.

## Vtable
Each instance has its own vtable (addresses above). Every one is the base `CMilSlaveResource` vtable with two differences:

| Slot | Offset | Method |
|---|---|---|
| 0 | +0x00 | `QueryInterface` (base thunk) |
| 1 | +0x08 | `AddRef` (base thunk) |
| 2 | +0x10 | `Release` (base thunk) |
| 3 | +0x18 | `TMilSlaveValue<...>::`scalar deleting destructor`` (double, matrix) or `` `vector deleting destructor` `` (others): `~TMilSlaveValue()` then `g_pProcessHeap->Free(this)` if `flags & 1` |
| 4 | +0x20 | `ProcessSection` (base, `E_NOTIMPL`) |
| 5 | +0x28 | base (returns 0) |
| 6 | +0x30 | `IsOfType(MIL_RESOURCE_TYPE t)`: returns `t == N` (addresses: 0x7FF4E0B564C double, 0x7FF4E0B565C colour, 0x7FF4E0E3328 rect, 0x7FF4E0E5F60 size, 0x7FF4E14A74C matrix, 0x7FF4E14A75C colour transform, 0x7FF4E14A95C point) |
| 7 | +0x38 | base no-op |
| 8 | +0x40 | `OnChanged` (base, returns 1) |

No further virtuals. `ProcessUpdate` is **not** virtual: `CComposition`'s command dispatcher calls it directly for the matching opcode (see Methods).

## Methods

### `ProcessUpdate(CMilSlaveHandleTable *handles, const CMD *cmd)` (non-virtual, one per instance)
Command handler for the value update opcode. The command's payload begins at `cmd+8` (after the 4-byte opcode and 4-byte handle; the target handle is already resolved by the dispatcher). Behaviour per instance:

| Instance | Address | Action |
|---|---|---|
| double (28) | 0x7FF4E0DB580 | `m_value = *(double*)(cmd+8)`; `NotifyOnChanged(this, 0)`; return 0 |
| point (30) | 0x7FF4E0DB610 | `m_value = 16 bytes at cmd+8` (`MilPoint2D`); `NotifyOnChanged(this, 0)`; return 0 |
| rect (31) | 0x7FF4E0E3384 | `memcpy(&m_value, cmd+8, 0x20)`; `NotifyOnChanged(this, 0)`; return 0 |
| matrix (33) | 0x7FF4E147FB4 | `memcpy(&m_value, cmd+8, 0x30)`; `NotifyOnChanged(this, 0)`; return 0 |
| colour transform (34) | 0x7FF4E147FE8 | `memcpy(&m_value, cmd+8, 0x64)`; `NotifyOnChanged(this, 0)`; return 0 |
| colour (29), size (32) | 0x7FF4E0DB610 (point routine) | no own handler: the dispatcher calls the point routine for these types (16-byte copy; see Open questions 2) |

Return: always `S_OK` (0). `NotifyOnChanged` with flags 0 walks the dependents (brushes, transforms, render data) that registered on this value.

Payload sizes the dispatcher checks (the `v258` value in `CComposition::ProcessCommandBatch`): double 16 bytes (`op`, `h`, double), point 24 (`op`, `h`, 16), rect 40 (`op`, `h`, 32), matrix 56 (`op`, `h`, 48), colour transform 108 (`op`, `h`, 100). These totals are the bytes of the whole command including the 8-byte header.

### Constructor `TMilSlaveValue(CComposition *comp)` (per instance)
Calls `CMILCOMBase::CMILCOMBase`, then writes `+0x10 = 0`, `+0x18 = 0`, sets the vptr, and zeroes the value at `+0x20`. (The double instance also writes `+0x20 = 0`; the colour instance writes 16 zero bytes at +0x20 through an `__m128i` temporary.) The composition pointer is not stored.

### `GetCurrentValue<T, V>(const T *dflt, CMilSlaveResource *res, MIL_RESOURCE_TYPE type, T *out)` (`_global.c`, one per instance)
Render-time reader used by consumers of an optional resource (brush opacity, transforms, viewbox):
1. `*out = *dflt` (the value the caller has when no resource is bound).
2. `hr = GetTypeSpecificResource<V>(res, type, &v)`:
   - `res == NULL`: `v = NULL`, `hr = 0`.
   - else if `res->IsOfType(type)` (vtable +0x30): `v = res`, `hr = 0`.
   - else `hr = E_INVALIDARG` (0x80070057), `DoStackCapture(hr, 0x32)`; `v = NULL`.
3. If `hr < 0`: `DoStackCapture(hr, 0x68)` and return `hr`.
4. If `v != NULL`: `*out = v->m_value` (copied from +0x20; the colour instance copies 16 bytes).
5. Return `hr`.

So a consumer gets the dflt when no resource is set, and the stored value otherwise. Errors are `E_INVALIDARG` (wrong resource type handed in).

## Constants
- Resource type numbers: 28 (double), 29 (colour), 30 (point), 31 (rect), 32 (size), 33 (matrix), 34 (colour transform). Also used as `MILCMD_*RESOURCE` names in the templates.
- `E_INVALIDARG` 0x80070057 (type mismatch in `GetTypeSpecificResource`), `DoStackCapture` lines 0x32 and 0x68 in `_global.c`.
- Command payload sizes (dispatch checks): double 16, point 24, rect 40, matrix 56, colour transform 108.

## Relationships
- Base: `CMilSlaveResource` (notifier list, refcount, `NotifyOnChanged`).
- Created by: `CResourceFactory::Create` (types 28-34).
- Updated by: `CComposition::ProcessCommandBatch`. Opcodes (decimal, as udwm.md §5 numbers them; the dispatcher case labels are hex): 18 (0x12) double, 19 (0x13) colour, 20 (0x14) point, 21 (0x15) rect, 22 (0x16) size, 23 (0x17) matrix, 24 (0x18) colour transform. Payload sizes checked: 16, 24, 24, 40, 24, 56, 108 bytes respectively.
- Read by: brushes, transforms, render data, scene/light objects, `CDrawingContext` and `COcclusionContext` (`DrawImage` takes a rect resource), via `GetCurrentValue`.

## Open questions
1. Opcode 17 (0x11) is not one of these six: the dispatcher routes 0x11 to a type-54 (bitmap) resource with a 56-byte payload, while udwm.md §5 lists 17 as a double update. Check the 0x11 handler (CComposition.c around line 1300) before relying on either.
2. The 16-byte copy routine (`TMilSlaveValue<MilPoint2D>::ProcessUpdate`) is also used by the colour (type 29) and size (type 32) cases. Those cases do the same 16-byte copy into a colour or size object, so the colour and size resources have no handler of their own.
3. Double payload: the 16-byte command is `{op, h, double}`, with nothing trailing. The rect payload is 40 bytes and matrix 56, as listed above; re-check udwm's `MILCMD_DOUBLERESOURCE` for a trailing field.
