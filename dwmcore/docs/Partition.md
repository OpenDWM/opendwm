# Partition

**Base:** none · **Derived:** `CComposition` (at +0x10; vtables `CComposition::vftable{for Partition}` 0x7FF4E176250,
`CCrossThreadComposition` 0x7FF4E176150, `CSameThreadComposition` 0x7FF4E176050) · **Size:** 0x20 · **Source:**
`export/classes/Partition.c` (2 functions) · **Re-implementation:** `src/Partition.h/.cpp` (layer 6)

## Purpose
The scheduler's view of a composition: the state flags `CPartitionManager` keeps, the link of its active list, the failure of a
zombie, and the interface the workers drive a frame through.

## Field layout (relative to the Partition subobject)

| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | vptr | | |
| +0x08 | LIST_ENTRY | m_link | `CPartitionManager::m_activePartitions` |
| +0x18 | HRESULT | m_hrStatus | a zombie's failure; `FlushChannels` signals it |
| +0x1C | DWORD | m_state | `PartitionState` (`CPartitionManager.md`) |

## Vtable

| Slot | Method | CComposition | CCrossThreadComposition | CSameThreadComposition |
|---|---|---|---|---|
| +0x00 / +0x08 | AddRef / Release | adjustor thunks 0x7FF4E0B117C / 0x7FF4E0B11A0 | same | same |
| +0x10 | destructor | | | |
| +0x18 | `Compose(bool *pfPresent, FRAME_TIME_INFO *)` | 0x7FF4E0B13FC | | |
| +0x20 | `WaitForVBlank()` | 0x7FF4E0B3ACC | | |
| +0x28 | `ForceNewDisplayState()` → bool | 0x7FF4E0B1724 | | |
| +0x30 | `CheckDeviceState()` | 0x7FF4E0B1E40 | | |
| +0x38 | `Present(CPartitionManager *, FRAME_TIME_INFO *)` | 0x7FF4E0C2A78 | | |
| +0x40 | `FlushChannels(bool fAll)` | 0x7FF4E0B1D9C | | |
| +0x48 | `GetDesktopPresentStatistics(UINT *, DXGI_FRAME_STATISTICS *)` | 0x7FF4E0B39D0 | | |
| +0x50 | `GetDesktopLastPresentCount(UINT *, UINT *)` | 0x7FF4E0C347C | | |
| +0x58 | `GetDesktopNumberOfDisplays(UINT *)` | 0x7FF4E147D98 | | |
| +0x60 | `GetDesktopStats(DIAG_MEM_STATS **)` | 0x7FF4E0C6EC0 | | |
| +0x68 | `UsePresentHistory(bool)` | 0x7FF4E0B3430 | | |
| +0x70 | `NotifyPartitionIsZombie()` | 0x7FF4E147CB8 | | |
| +0x78 | `EnqueueBatch(CMilCommandBatch *)` | pure | 0x7FF4E0DA874 | nothing (0x7FF4E0B44CC) |
| +0x80 | `GetCompositionDeviceState()` | 0x7FF4E0B2C80 | | |
| +0x88 | `ProcessPostPresent()` | 0x7FF4E0C3270 | | |
| +0x90 | `Reset()` | nothing (0x7FF4E0B44CC) | 0x7FF4E0E3280 | nothing |
| +0x98 | `ActivatePendingBatches()` | pure | 0x7FF4E0B1A44 | nothing |
| +0xA0 | `ProcessPostCompose(LIST_ENTRY *)` | 0x7FF4E0B27F8 | | |

The CComposition implementations are documented in `CComposition.md` (frame section).

## Methods
**0x7FF4E0B1128 `ClearStateFlags(flags)`** / **0x7FF4E0B1260 `SetStateFlags(flags)`**: `m_state &= ~flags` / `|= flags`, logged with
0x40000000 / 0x50000000. Only `CPartitionManager` calls them.

**0x7FF4E0B113C `PartitionManagerLog(kind, value)`** (`sub_7FF4E0B113C`): a 1024-entry ring `g_PartitionManagerLog` (0x7FF4E18B5E0)
with the index `g_PartitionManagerLogIndex` (0x7FF4E189044, advanced with a CAS before the store); each entry is
`kind | (value & 0x0FFFFFFF)`. Kinds: 0x1/0x2 manager created / destroyed, 0x3 scheduler type, 0x4/0x5 flags cleared / set, 0x6 new
state, 0x7/0x8 linked / unlinked, 0x9 batch queued, 0xA same-thread batch done (`CSameThreadComposition::SubmitBatch`), 0xB/0xC queue empty / taken, 0xD batch submitted, 0xE compose, 0xF batch
processed (the top nibble, times 0x10000000).
