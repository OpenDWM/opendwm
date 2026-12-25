# CSameThreadComposition

**Base:** `CComposition` (`CComposition.md`; the `Partition` interface at `+0x10`, `IMilBatchDevice` at `+0x30`) · **Size:** 0x310 bytes (784; `WPF::g_pProcessHeap` slot +16 in `Create`; OpenDWM's 0x3B8, its `CComposition`'s) · **Source:** `export/classes/CSameThreadComposition.c` (4 functions, 81 lines)

## Purpose
The composition for **same-thread** clients (`MilMarshalType::SameThread`, value 1; `GetOwningComposition` picks it for channel 0 when the
connection's version is 1). Batches are not queued: `SubmitBatch` runs `CComposition::ProcessPartitionCommand` **synchronously on the
calling thread**, so the command is processed before `SubmitBatch` returns, and then the partition's `FlushChannels(false)` (slot 8) runs.
No separate render thread is needed for the batch path; frames are still driven by the partition manager's worker/vblank scheduler.

## Vtables
`CSameThreadComposition::vftable{for CMILRefCountBase}` (primary), `{for Partition}` (+0x10), `{for IMilBatchDevice}` (+0x30). The ctor
replaces only the vptrs; all behaviour is inherited from `CComposition` except `SubmitBatch`.

## Methods

**0x7FF4E144CC4 `CSameThreadComposition(marshal, sm, wm, wm2, ...)`**: `CComposition::CComposition(...)`, then the three vptrs are set to the
SameThread vtables.

**0x7FF4E144D4C `~CSameThreadComposition()`**: vptrs back to the SameThread tables, `CComposition::~CComposition`.

**0x7FF4E144D80 `Create(marshal, sm, wm, wm2, CRenderTargetManager ***out)`** (static): heap 784 bytes (AllocClear, slot +16), constructor, then
`CComposition::Initialize(this)` (creates `CMILFactory` and `CRenderTargetManager`; errors 145/151); on success `*out = comp` and the references
are balanced (`AddRef` then `Release` through the vtable). Failure: `E_OUTOFMEMORY`.

**0x7FF4E144E3C `SubmitBatch(CMilCommandBatch **pBatch)`** (IMilBatchDevice view, `this = primary + 0x30`):
1. trace begin (`sub_7FF4E0B113C(0xD0000000, batch)`);
2. `r = CComposition::ProcessPartitionCommand(primary, batch, process = 1)` (runs the batch: kind 1 -> `ProcessCommandBatch`);
3. on failure only: nothing extra; always `partition->vtbl[+64](partition, 0)` (`FlushChannels(false)`, slot 8) with the partition at `this - 32`;
4. trace end; `*pBatch = 0` (ownership taken); returns `r`.

## Relationships
- `CComposition` (base; `ProcessCommandBatch`, `ProcessPartitionCommand`, `Initialize`, frame driver).
- `CConnectionContext::GetOwningComposition` (creates it for version 1), `CMilServerChannel` (`SubmitBatch` from the channel's batch device).
- `CCrossThreadComposition` (the asynchronous variant, `CCrossThreadComposition.md`).

## Open questions
1. `SubmitBatch` ignores the `ProcessPartitionCommand` result when it fails (the caller gets it back); confirm the exact return path (`v6`) in the asm.
2. Size check: 784 bytes is the composition object (`CComposition` is 0x310 bytes including the base members; CrossThread is 864 = 0x360).
