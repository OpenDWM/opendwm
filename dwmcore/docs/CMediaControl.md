# CMediaControl

**Base:** none (vptr `CMediaControl::vftable`) · **Size:** 24 bytes (vptr, file-mapping handle, view pointer) · **Source:** `export/classes/CMediaControl.c` (7 functions, 121 lines)

## Purpose
A **named shared-memory control block** for media/telemetry tools: a file mapping (124 bytes, `0x7C`) created under a caller-provided name. An external
tool (the media-control client, e.g. a performance tool) maps the same name and reads or writes the counters. `CMediaControl` creates the mapping, sets a
version field, and at each frame (`UpdatePerFrameCounters`) folds the per-frame maxima into the published pair. A global `g_pMediaControl` points to the
single instance when the name was accepted; its presence also enables extra tracing in the composition (`CCrossThreadComposition::OnBeginComposition`
records the frame QPC when `g_pMediaControl` exists and the mapping flag at `+0x0E0`).

## Field layout

| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | vptr | `CMediaControl::vftable` | |
| +0x08 | HANDLE | file mapping | `this[1]`; `CreateFileMappingW(INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE, 0, 0x7C, name)` |
| +0x10 | void * | view | `this[2]`; `MapViewOfFile(FILE_MAP_ALL_ACCESS, 0x7C)`; zeroed, then the version DWORD at view `+0` is set to **3** |

Shared block (`CMediaControlFile`, at view `+4`, after the version DWORD; offsets from the block, view offsets in brackets):

| Offset | Field | Written by |
|---|---|---|
| +0x10 [+0x14] | dwFrameRate | `CCrossThreadComposition::DbgEndPerformanceDataCollection`, frames per second, once a second |
| +0x14 [+0x18] | dwAddedRectRate | `CDirtyRegion2::UpdatePerFrameStatistics` |
| +0x18 [+0x1C] | dwComposeTimePercent | `DbgEndPerformanceDataCollection`, the share of the time spent composing |
| +0x54 / +0x58 [+0x58 / +0x5C] | dwValue0 / dwMax0 | folded by `UpdatePerFrameCounters` (no writer of the value in this binary) |
| +0x5C / +0x60 [+0x60 / +0x64] | dwValue1 / dwMax1 | the same |

The other DWORDs are not touched by dwmcore.

## Methods

**0x7FF4E154AE0 `CMediaControl()`**: vptr, handle and view NULL.

**0x7FF4E154B40 `Initialize(const WCHAR *name)`**: if `name` is NULL `E_INVALIDARG` (`0x80070057`). Creates the mapping (see the table); if it already exists
(`ERROR_ALREADY_EXISTS` 183) the handle is closed and `E_FAIL` (`-2147467259`) is returned (only one control block per name). Maps the view; zeroes 124
bytes; sets the version to 3. Map failures return the mapped `GetLastError`.

**0x7FF4E154C0C `Create(const WCHAR *name, CMediaControl **out)`** (static): heap 24 bytes (slot +8), ctor, `Initialize`; on success `g_pMediaControl = obj`; on
failure the object is released. Errors `E_OUTOFMEMORY` / `E_INVALIDARG`.

**0x7FF4E154C98 `~CMediaControl()`**: vptr, `UnmapViewOfFile(view)`, `CloseHandle(mapping)`.

**0x7FF4E154CD8 `GetDataPtr()`**: `(CMediaControlFile *)(g_pMediaControl->view + 4)`.

**0x7FF4E154CF0 `UpdateMaxValuePair(DWORD *max, DWORD *value)`**: `if (*value > *max) max = *value` (interlocked), then `*value = 0` (interlocked). Used for
per-frame maxima (the value is reset each frame).

**0x7FF4E154D08 `UpdatePerFrameCounters()`**: `UpdateMaxValuePair(view+92, view+88)` and `UpdateMaxValuePair(view+100, view+96)` on the global instance.

## Constants
- Mapping size `0x7C` (124) bytes; version field `3`.
- Name: `DwmCore-%d` with the process id (`CPartitionManager::Initialize`).
- `E_FAIL` (`0x80004005`) for "already exists".

## Relationships
- `CCrossThreadComposition` (`OnBeginComposition`, `DbgInitialize`, `DbgEndPerformanceDataCollection` use `g_pMediaControl`; only with
  QPC support).
- Created by `CPartitionManager::Initialize` (0x7FF4E100968, line 282) when the Avalon graphics registry key
  (`GetAvalonRegistrySettingsKey`) has `EnableDebugControl` non-zero, under the name `DwmCore-<pid>`; deleted by
  `CPartitionManager::Shutdown`.
- `CDesktopRenderTarget` calls `UpdatePerFrameCounters` (layer 8).

## Re-implementation
Layer 2 (`src/CMediaControl.h/.cpp`), because CDirtyRegion2 needs `g_pMediaControl` and `GetDataPtr`; its creator and the composition's
writers came with layer 6. `CMediaControlFile`
+0x14 is the added-rectangle rate (CDirtyRegion2::UpdatePerFrameStatistics). `Create` does not write its out parameter.

## Open questions
1. The names of the untouched `CMediaControlFile` fields (no header of the external tool is available).
