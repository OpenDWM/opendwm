# CLocalMrowWriter

**Template family:** `CLocalMrowWriter<T>` (`_DWM_TIMING_INFO_EX`, `SharedBufferDataFlipChain`) · **Base:** `CMrowWriter<T>` →
`CMrowReader<T>` · **Size:** 0x10 · **Re-implementation:** `src/CMrowReader.h` (layer 6)

## Purpose
The MROW writer whose rows live in this process's heap (a "local" `CDataWrapper`, as opposed to a shared section). It creates the wrapper
and hands out readers that share it (`CMrowReader.md`).

## Vtable
`CLocalMrowWriter<_DWM_TIMING_INFO_EX>::vftable` 0x7FF4E17E948: the reader's six slots (`CMrowReader.md`), then +0x30 `GetReader`. The
deleting destructor is the reader's (0x7FF4E119264, folded; 0x7FF4E1145A4 for the flip-chain instance).

## Methods

**0x7FF4E0FB488 `Create(pInitial, &pWriter)`** (`_DWM_TIMING_INFO_EX`), **0x7FF4E115738** (`SharedBufferDataFlipChain`, no initial row): the
writer (0x10 bytes, line 533) and the wrapper (537; on failure the writer is deleted). The wrapper: `m_cbData = sizeof(rows)`, Read 0, Pending
`NoData`, no readers, rows zeroed, and the initial row copied into row 0.

**0x7FF4E0FB268 `GetReader(&pReader)`** (+0x30), **0x7FF4E114EA0**: NULL argument `E_INVALIDARG` (584). A new `CMrowReader<T>` (0x10 bytes)
with a reference to the wrapper; `E_OUTOFMEMORY` (588). The caller deletes the reader through its vtable slot +0x00.

## Relationships
- `CPartitionVerticalBlankScheduler` (`+0x48B8` `m_pTimingWriter`, created by the first `GetFeedbackReader` from `m_timingInfo`, lines
  1089 / 1092; deleted by the scheduler's destructor).
- `CFlipChain` (layer 10).
