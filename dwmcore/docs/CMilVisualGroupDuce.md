# CMilVisualGroupDuce

**Base:** `CMilSlaveResource` (secondary: none) · **Implements:** none · **Size:** 0x58 bytes (88) (factory type 0x35, `Alloc(88)`, `CResourceFactory.md`; ctor 0x7FF4E14E018, dtor 0x7FF4E14E0A4)
**Source:** export/classes/CMilVisualGroupDuce.c (12 functions). Command: opcode 65 (`MILCMD_VISUALGROUP`, udwm `CMagnifier.cpp`: header then the visual handles). Per-visual record: `VisualContextualizedOpacityData` (88 bytes, group 2/4).

## Purpose
A group of visuals that share a contextualised effect: the magnifier's filter list. The group holds two lists of visuals, "top level" and "content" (the magnifier's two rendering roles), and, for each visual, a `VisualContextualizedOpacityData` record. While the group exists, each member visual has a render parameter of the contextualised-opacity kind (`CMilVisual::AddRenderParameter`, type 2), which the walkers use to apply the group's opacity and filter values. A visual remembers the groups it belongs to (`CMilVisual::RegisterVisualGroup`), so that the group can be removed from the visual on destruction (`CMilVisual::UnregisterVisualGroups`).

## Command layout (opcode 65, `MILCMD_VISUALGROUP`)
| Offset | Type | Field |
|---|---|---|
| +0x00 | `UINT` | Type (65) |
| +0x04 | `HMIL_RESOURCE` | Handle |
| +0x08 | `UINT` | cbTopLevel (bytes of top-level visual handles, 4 per visual) |
| +0x0C | `UINT` | cbContent (bytes of content visual handles) |
| +0x10 | `HMIL_RESOURCE[]` | top-level handles, then content handles |

## Field layout
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00..+0x1F | base | | |
| +0x20 | `CComposition*` | m_pComposition | set by the ctor |
| +0x28 | `DWORD` | m_topCount | number of top-level visuals |
| +0x30 | `CMilVisual**` | m_topVisuals | top-level visual array (raw pointers, the visuals are not AddRef'd here) |
| +0x38 | `VisualContextualizedOpacityData*` | m_topData | one 88-byte record per top-level visual (`WPF::HrMallocClear`) |
| +0x40 | `DWORD` | m_contentCount | number of content visuals |
| +0x48 | `CMilVisual**` | m_contentVisuals | content visual array |
| +0x50 | `VisualContextualizedOpacityData*` | m_contentData | one 88-byte record per content visual |

## Vtable
Slot 6 `IsOfType` (0x7FF4E14E7EC; `t == 53`), slot 7 `UnRegisterNotifiers` (0x7FF4E14E438), slot 8 `OnChanged` (base). Other methods are called directly.

## Methods
### 0x7FF4E14E19C `ProcessUpdate(handles, cmd, data, cbData)` (opcode 65)
1. `UnRegisterNotifiers()` (vtable +0x38). (Whether the previous members' render parameters are removed here is not confirmed by the summary; see open question 3.)
2. `UnmarshalResourceArray(&data, &cbData, cbTopLevel/4, 18 (visual), NULL, &m_topCount, &m_topVisuals, handles, 0)`: resolves the top-level visuals (type 18). Failure → error exit.
3. `UnmarshalResourceArray(…, cbContent/4, 18, …, &m_contentCount, &m_contentVisuals, …)`. Failure → error exit.
4. If `m_topCount != 0`: `HrMallocClear(88 * m_topCount)` into `m_topData`; if `m_contentCount != 0`: the same into `m_contentData`. Failure → error exit.
5. `RegisterNotifiers(handles)`: `RegisterNNotifiersInternal` for both arrays (each visual is a notifier source of the group; the group keeps a reference); failure → error exit. Then `NotifyOnChanged(this, 0)`.
6. Error exit: `DoStackCapture`, `UnRegisterNotifiers()`.

### 0x7FF4E14E304 `RegisterNotifiers(handles)`: `RegisterNNotifiersInternal(this, m_topVisuals, m_topCount)` and the same for the content array (failure → `DoStackCapture`).
### 0x7FF4E14E438 `UnRegisterNotifiers()`: `UnRegisterNNotifiersInternal` for both arrays (with the visual back-links, `CMilVisual::UnregisterVisualGroup`), frees the arrays and the records, counts 0.
### 0x7FF4E14E360 `RegisterNNotifiersInternal(CMilVisual **arr, UINT n)` / 0x7FF4E14E3EC `UnRegisterNNotifiersInternal(…)`: the loops over the array (see `CMilSlaveResource.md`).
### 0x7FF4E14E0D0 `RemoveVisual(CMilVisual *v)` (called by `CMilVisual::UnregisterVisualGroups`)
Calls `RemoveVisualInternal` for the top array (`m_topVisuals`, `m_topCount`) and for the content array (`m_contentVisuals`, `m_contentCount`); each failure → `DoStackCapture`.
### 0x7FF4E14E140 `RemoveVisualInternal(CMilVisual **arr, UINT *count, CMilVisual *v)`: finds `v` in `arr`; if found, `memmove`s the tail down and decrements `*count`. Not found → 0 (no error).
### 0x7FF4E14E4D4 `AddRenderParameters(VisualContextualizedOpacityData *data)`: for each member visual (top and content) adds the contextualised-opacity render parameter (`CMilVisual::AddRenderParameter`, type 2, 40-byte element) using the record's value.
### 0x7FF4E14E678 `RemoveRenderParameters(VisualContextualizedOpacityData *data)`: the inverse (`CMilVisual::RemoveRenderParameter`).
### 0x7FF4E14E7EC `IsOfType(t)` → `t == 53`.

## Constants
- Opcode 65. Visual category 18 (0x12).
- Per-visual record: 88 bytes (`VisualContextualizedOpacityData`).
- Render parameter type 2 (contextualised opacity, udwm's guess confirmed by the parameter use here).

## Relationships
- Members: `CMilVisual` (`RegisterVisualGroup`, `UnregisterVisualGroup`, `AddRenderParameter`, `RemoveRenderParameter`).
- Uses: `UnmarshalResourceArray`, `RegisterNNotifiersInternal`, `WPF::HrMallocClear`.
- udwm: `CMagnifier` (the filter list), `CFullScreenMagnifier`.

## Open questions
1. The `VisualContextualizedOpacityData` record contents (the 88 bytes: the opacity and filter values) are defined in group 2/4 docs; the layout is not recovered here.
2. Whether `m_topVisuals` and `m_contentVisuals` hold the members with a notifier reference (`RegisterNNotifiersInternal` adds one) or only raw pointers (the visual back-links suggest a raw pointer relation with the unregistration done from the visual side): verify in `RegisterNNotifiersInternal` callers.
3. The exact order in `ProcessUpdate` for removing the previous render parameters (before the new arrays are read) follows the pseudocode; confirm the first call.
