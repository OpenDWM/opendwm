# CMilCommandBatch

**Base:** `CMilDataStreamWriter` (at `+0x00`) · **Size:** 0x60 bytes (96: `AllocBatch` and the server's direct allocations, all
AllocClear) · **Source:** `export/classes/CMilCommandBatch.c` (3 functions, 27 lines); `AllocBatch` / `FreeBatch` in `_global` ·
**Re-implemented:** `src/CMilCommandBatch.h/.cpp` (layer 4)

## Purpose
One batch: the item stream plus its routing. The client channel records into it; the client connection either packs it into a
type-7 packet (remote marshal types) or hands the object itself to the server (type-8 packet, same process). On the server the
compositions queue it and `CComposition::ProcessPartitionCommand` switches on its kind.

## Field layout

| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | CMilDataStreamWriter | | `CMilDataStreamWriter.md` |
| +0x30 | SLIST_ENTRY | `m_link` | `CCrossThreadComposition::EnqueueBatch` pushes `batch + 0x30` on the partition's SLIST (16-byte aligned) |
| +0x40 | UINT | `m_kind` | `MilBatchKind`: 1 commands (the constructor), 2 attach channel (`CConnectionContext::OpenChannel`), 3 detach (`CloseChannel`), 4 / 5 surface notifications on / off (`HandleSFMEvent`) |
| +0x48 | IMilServerChannel * | `m_pChannel` | `SetChannelPtr`: a reference through the channel's `IMilBatchDevice` view |
| +0x50 | UINT | `m_channelId` | written by `CMilChannel::FlushCommands` and the server's control batches |
| +0x54 | bool | `m_fOrdered` | OpenDWM (PORT10): holds a command whose order with the applications' batches matters (`CMilChannel::BeginCommand`: `CACHEDVISUALIMAGE_SNAPSHOT`); `CCrossThreadComposition.md`, "The kernel's order" |
| +0x58 | UINT64 | `m_sequence` | OpenDWM (PORT10): its number in the composition's queue (`CCrossThreadComposition::EnqueueBatch`), from 1 |

## Methods

| Address | Method | Behaviour |
|---|---|---|
| 0x7FF4E0DA600 | `CMilCommandBatch()` | the writer's constructor, kind 1 |
| 0x7FF4E0DA93C | `~CMilCommandBatch()` | the writer's destructor; the channel reference is not dropped (consumers call `SetChannelPtr(NULL)` first) |
| 0x7FF4E0D9D30 | `SetChannelPtr(IMilServerChannel *)` | releases the old channel (`(ch + 8)->vtbl[1]`), stores and AddRefs the new one (`(ch + 8)->vtbl[0]`) |
| 0x7FF4E0DA460 | `AllocBatch(uint cbInitial, CMilCommandBatch **)` | AllocClear 96 bytes (OOM line 41), constructor, `Initialize(cbInitial)` (43); the channel recorder uses 0x1000, the server's copies 0 |
| 0x7FF4E0DA9B0 | `FreeBatch(CMilCommandBatch *)` | NULL-safe destructor + free |
