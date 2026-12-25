# CMilScheduleManager

**Base:** none · **Size:** 0x18 bytes (embedded in `CComposition` at `+0x98`) · **Source:** `export/classes/CMilScheduleManager.c` (5 functions, 96 lines) · **Re-implementation:** `src/CMilScheduleManager.h/.cpp` (layer 6)

## Purpose
The **activity timer queue** of one composition: resources that need to be notified at a future time (animations, time-based
changes; a `CMilScheduleRecord` per request) are kept in an unsorted list. Nothing in this binary inserts records: the
visuals and render data only unschedule theirs, so the queue is always empty in practice. `Tick` runs once per frame in
`CComposition::Render`: it fires every record whose deadline has passed (`CMilSlaveResource::NotifyOnChanged`) and computes the
earliest remaining deadline, which `GetNextActivityTimeout` returns (ms) so that the scheduler knows how long it may sleep.
Deadlines are `GetTickCount()` values (ms, DWORD).

## Field layout

| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | CMilScheduleRecord * | m_pHead | `this[0]`: records linked through `record+8` (next) and `+16/+24` (prev/owner pointers) |
| +0x08 | CMilScheduleRecord * | m_pFree | `this[1]`: records released by `Unschedule`, reused or freed at the next `Tick`/dtor |
| +0x10 | DWORD | m_now | `this[4]`: `GetTickCount()` at the last `Tick` |
| +0x14 | DWORD | m_nextDeadline | `this[5]`: earliest deadline seen (initialised to -1 = "none") |

Record (`CMilScheduleRecord`, 0x28 bytes): `+0x00` resource (`CMilSlaveResource *`), `+0x08` next, `+0x10` the pointer that points at this
record, `+0x18` the owner's field (for example `CMilVisual +0x30`), cleared on unlink, `+0x20` DWORD deadline (ms).

## Methods

**0x7FF4E0FFFC8 `CMilScheduleManager()`**: head and free list NULL, `now = 0`, `next = -1`.

**0x7FF4E0C1998 `Tick()`**: `now = GetTickCount()`; `next = now - 1` (the farthest deadline, so the scan below lowers it). First, the free list is freed (`GpFree` through the
process heap, slot +32). Then walks the list: for each record `r`: if `r.deadline - now > 0` (not yet due), `next = min(next, r.deadline)`
when `r.deadline - now < next - now`. Else (due): `CMilSlaveResource::NotifyOnChanged(r.resource, 0)`, the record is unlinked and moved to the
free list.

**0x7FF4E0C1690 `GetNextActivityTimeout()`**: `next - now` (ms, unsigned). With no record left it is `0xFFFFFFFF` (`INFINITE`), which
`CCrossThreadComposition` tests to decide whether the composition needs another frame.

**0x7FF4E148D20 `Unschedule(CMilScheduleRecord **pRec)`**: when `*pRec` is set, unlinks the record (which clears the owner's field, normally
`*pRec` itself) and pushes it on the free list.

**0x7FF4E119BFC `~CMilScheduleManager()`**: frees every record in the list and the free list through the process heap (slot +32).

## Relationships
- `CComposition` (`+0x98`; `Tick` in `Render`); `CCrossThreadComposition` (`GetNextActivityTimeout` when deciding on the next frame).
- `CMilSlaveResource::NotifyOnChanged` (animations; group 1 or 3).
- `WPF::g_pProcessHeap` (records are heap blocks).

