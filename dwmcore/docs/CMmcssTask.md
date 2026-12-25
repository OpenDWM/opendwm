# CMmcssTask

**Base:** none · **Embedded in:** `CComposition` at `+0xD0` · **Size:** 0x28 · **Source:** `export/classes/CMmcssTask.c` (7 functions) ·
**Re-implementation:** `src/CMmcssTask.h/.cpp` (layer 6)

## Purpose
The Multimedia Class Scheduler Service task the composition's thread joins. The client sends it with
`MILCMD_PARTITION_SETCURRENTMMTASK` (opcode 6; `CComposition::Partition_SetCurrentMmTask` passes the command's 144-byte `DWM_MMTASK` to
`Set`, line 1276 on failure). `avrt.dll` is loaded with the first task; the thread joins (`Apply`) and leaves (`Revert`) as the
composition's rendering status changes. The calls run on whichever thread processes the batch or the status change, which for a
cross-thread composition is the partition thread.

## DWM_MMTASK (0x90 bytes, the command payload)

| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | WCHAR[64] | szTaskName | an MMCSS task (udwm sends `"Window Manager"`, guess from the name); empty: no task |
| +0x80 | DWORD | taskIndex | `AvSetMmThreadCharacteristicsW`'s index |
| +0x84 | int | priority | `AVRT_PRIORITY` |
| +0x88 | HANDLE | hTask | the joined task, or NULL |

## Field layout

| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | DWM_MMTASK * | m_pTask | a heap copy of the task, or NULL |
| +0x08 | HMODULE | m_hAvrt | |
| +0x10 | PFN | m_pfnSetCharacteristics | `AvSetMmThreadCharacteristicsW` |
| +0x18 | PFN | m_pfnRevert | `AvRevertMmThreadCharacteristics` |
| +0x20 | PFN | m_pfnSetPriority | `AvSetMmThreadPriority` |

## Methods

**0x7FF4E0FFFE4 `CMmcssTask()`** (all NULL), **0x7FF4E119C28 `~CMmcssTask()`** (`UnloadRuntime`).

**0x7FF4E110ACC `AreEqualMmTask(t1, t2)`** (free function): the same pointer; else both non-NULL and either the same non-zero task index with
the same priority, or `CompareStringOrdinal` of the names (64 characters) equal.

**0x7FF4E110A50 `Set(task)`**: a task with an empty name means none. Nothing when it equals the current one. Otherwise `Revert`; with no new
task the copy is freed. Else, the first time: `LoadRuntime` (line 108) and a 0x90-byte heap copy (117, `E_OUTOFMEMORY`); the task is copied
over it and `Apply`ed (124). Always returns S_OK: on `HRESULT_FROM_WIN32(ERROR_INVALID_PRIORITY)` the task is kept with priority 0; any other
failure frees the copy.

**0x7FF4E0C14A8 `Apply()`**: once (no task, an empty name or an `hTask` already: S_OK): `hTask = AvSetMmThreadCharacteristicsW(name,
&taskIndex)` on the calling thread (failure 172, the last error), then `AvSetMmThreadPriority(hTask, priority)` (176).

**0x7FF4E0F6444 `Revert()`**: with a joined task, `AvRevertMmThreadCharacteristics(hTask)` and `hTask = NULL`.

**0x7FF4E110C5C `LoadRuntime()`**: once: `LoadLibraryW(L"avrt.dll")` (233) and the three entry points (236, 238, 240); a failure returns the
last error as an HRESULT and unloads.

**0x7FF4E119C30 `UnloadRuntime()`**: reverts a joined task (clearing its index rather than its handle, §16.26, harmless since the copy is
freed next), frees the copy, clears the entry points, `FreeLibrary`.

## Rendering status (`CComposition::ProcessRenderingStatus`, 0x7FF4E0B1EB0)
The requests come from `RenderingStatusFromHr` of the device check (`CComposition.md`): status 0 is rendering, 1 not rendering (an invalid
display set or a device failure), 2 occluded.
- Request 0 or 1 (status 1): `Apply` when the old status was 2 (line 2714).
- Request 2 (occluded): `Revert` when the old status was 0.
- Request 3 (`CheckDeviceState` returned S_OK; status 0): `Apply` unless the old status was 2 (2691).

## Relationships
- `CComposition` (owner, `Partition_SetCurrentMmTask`, `ProcessRenderingStatus`).
- `avrt.dll` (loaded dynamically; not in the import table).

## Tests
`Scheduler_MmcssTask` (`tests/SchedulerTests.cpp`) sets, replaces and clears tasks against the real `avrt.dll` and checks the joins and
the priority fallback.
