# CMilPathGeometryDuce

**Base:** `CMilGeometryDuce` (→ `CMilSlaveResource`) · **Implements:** none · **Size:** 0x150 bytes (336) (factory type 0x2E, `AllocClear(336)`, `CResourceFactory.md`; the factory also constructs `PathGeometryData` at +0x28 and a `DynArrayImpl<1>` at +0x130; dtor 0x7FF4E0DCF60)
**Source:** export/classes/CMilPathGeometryDuce.c (7 functions). Embedded shape: `PathGeometryData.md` (group 2/4).

## Purpose
A path geometry (WPF `PathGeometry`), sent as a serialized blob: figures, segments and points in WPF's binary `MILCMD_PATHGEOMETRY` layout. Opcode 138 (`MILCMD_PATHGEOMETRY`, variable length). udwm builds these for region-based clips (`UpdateGeometryFromRegionData`: each region rectangle is one closed figure, `udwm.md` §5) and for arbitrary paths. The shape is not built until needed: `GetShapeDataCore` wraps the stored blob in an embedded `PathGeometryData`.

## Field layout
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00..+0x1F | `CMilSlaveResource` (+ `CMilGeometryDuce` cache at +0x20) | base | flags bit0 = shape dirty |
| +0x28 | `PathGeometryData` (embedded, ~0xF0 B) | m_pathData | shape object wrapping the blob (`SetPathData`) |
| +0x120 | `DWORD` | m_fillRule | `cmd+8` (`MilFillMode`) |
| +0x124 | `DWORD` | m_cbData | size in bytes of the stored blob (`cmd+12`) |
| +0x128 | `BYTE*` | m_pData | heap copy of the blob (`WPF::HrAlloc(cbData)`; NULL when empty) |
| +0x130 | `DynArrayImpl<1>` (0x20 B) | m_resources | resource references used by the blob (8-byte elements). Count at +0x148 (DWORD). |
| +0x150 | | (end) | sizeof 0x150 |

## Vtable
Slot 3 dtor, slot 6 `IsOfType` (0x7FF4E0DBB0C; `t == 46 || t == 43`, the path exact type and the geometry category), slot 7 `UnRegisterNotifiers` (0x7FF4E0D7360), slot 8 `OnChanged` (`CMilGeometryDuce::OnChanged`), slot 9 `GetShapeDataCore` (0x7FF4E0D9984).

## Methods
### 0x7FF4E0D965C `ProcessUpdate(handles, cmd, data, cbData)` (opcode 138)
1. Load the 16-byte header `cmd` (`Type`, `Handle`, QWORD at +8, DWORD `cbBlob` at +12). `UnRegisterNotifiers()` (vtable +0x38).
2. `m_flags64 = cmd+8`.
3. `cbBlob = cmd+12`. If `cbBlob != 0`: `cbBlob > cbData` (the bytes actually delivered) → `0x88980403` (`DoStackCapture`, the exact line not traced). Else `m_pData = HrAlloc(cbBlob)` (failure → `DoStackCapture`, error exit), `memcpy(m_pData, data, m_cbData)`, `RegisterNotifiers(handles)`.
4. Error exit: `UnRegisterNotifiers()`.
5. `NotifyOnChanged(this, 0)`.

### 0x7FF4E0D9730 `RegisterNotifiers(handles)`
Resets the resource-array count (+0x148 = 0), then `RegisterCollectionNotifiers(handles)` which validates the blob and appends the referenced resources to `m_resources` (`DynArrayImpl<1>::AddMultipleAndSet`, 8-byte elements; overflow line `…`). Failure → `DoStackCapture(hr, line)`.

### 0x7FF4E0D97C0 `RegisterCollectionNotifiers(handles)`
Walks the blob's header and figure records (the WPF `PathGeometry` serialization: header size 0x30 or 0x28 bytes, the figure list, the segment records with their type fields). It checks each record's size and offset fields (`v7 < 0x28`, `v7 < 0xC`, offsets relative to the blob end), and rejects malformed blobs with `DoStackCapture` (lines in the 0x... range, not all traced). Then it registers the resource references the blob contains (figure/ segment collections) in `m_resources`. The validation is the only error path for a malformed blob.

### 0x7FF4E0D9984 `GetShapeDataCore(CShapeBase **out)` (slot 9)
1. If `m_pData != NULL`: `PathGeometryData::SetPathData(this+0x28, m_cbData, m_flags64 (as DWORD), this+0x130)` (initialises the embedded shape from the blob and the resource list); `*out = this+0x28`.
2. Else: `*out = &CShape::s_emptyShape` (the global empty shape).
3. Return 0.

### 0x7FF4E0D7360 `UnRegisterNotifiers()`
Releases the blob (`m_pData` freed, `m_cbData = 0`) and the notifier entries of `m_resources` (`UnRegisterNNotifiersInternal`, count reset to 0). Note: the body shown in the pseudocode frees `+0x128` and clears `+0x124`; the resource-list unregistration is in the same function (not fully traced, see open questions).

### 0x7FF4E0DBB0C `IsOfType(t)` → `t == 46 || t == 43`.

## Constants
- Opcode 138. Payload: `Type`, `Handle`, QWORD (+8), DWORD `cbBlob` (+12), then `cbBlob` bytes (the blob follows the 16-byte header).
- Type 46 (0x2E) exact, 43 (0x2B) geometry category.
- `CShape::s_emptyShape`: the global empty shape (returned when no data).

## Relationships
- Base: `CMilGeometryDuce`. Embedded: `PathGeometryData` (`PathGeometryData.md`, which parses figures via `PathFigureData`).
- Creators: udwm `UpdateGeometryFromRegionData` (`CTopLevelWindow` region clips), `CWindowNode::UpdateGeometryFromRegionData` (sprite clip).
- Consumers: clips, `CMilVisual::SetClip`, `CWindowNode` sprite clip (type-46 requirement, `CWindowNode.md`).

## Open questions
1. The blob's internal layout (header fields at 0x28/0x30, figure record size) is that of WPF's `MILCMD_PATHGEOMETRY`; the exact checks in `RegisterCollectionNotifiers` (lines not traced one by one) should be transcribed when writing `/src`.
2. The meaning of the QWORD at cmd+8 (+0x120): probably the figure-level fill mode and the flags, passed to `SetPathData` as its DWORD argument (`this[72]`, +0x120 low DWORD). Confirm.
3. `UnRegisterNotifiers` body beyond the blob release (resource-list unregistration) was not fully read.
- Layer 5: `RegisterCollectionNotifiers` (0x7FF4E0D97C0) only validates the `MilPathGeometry` (figures and segments must fit
  and chain by their back-sizes; region data has only 3-point poly-lines); a header with no figures is valid. It reads the
  flags before the size check, through a NULL pointer when the command has no data (`dwmcore.md` §16.18, fixed). +0x118 is
  not used by the batch side.
