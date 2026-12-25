# CMrowWriter

**Template family:** `CMrowWriter<T>` (`_DWM_TIMING_INFO_EX`, `SharedBufferDataFlipChain`) · **Base:** `CMrowReader<T>` · **Derived:**
`CLocalMrowWriter<T>` · **Size:** 0x10 (no fields of its own) · **Re-implementation:** `src/CMrowReader.h` (layer 6)

## Purpose
The writer side of the two-row MROW buffer (`CMrowReader.md`): one non-virtual method that publishes a new row. There is a single writer
per buffer (the vblank scheduler's thread for the timing, the flip chain for its shared data).

## Methods

**0x7FF4E0C6954 `UpdateData(p)`** (`_DWM_TIMING_INFO_EX`), **0x7FF4E112E38** (`SharedBufferDataFlipChain`): no data
`WINCODEC_ERR_NOTINITIALIZED` (426).
1. With a Pending row not yet read, CAS `{read, pending}` to `{read, NoData}` to withdraw it. If the CAS fails, a reader promoted it in the
   meantime: Read must now be the old Pending. Asserts (`mrow.h` lines 0x1C0, 0x1C5) check both cases, and 0x1C9 that Pending is now
   `NoData`.
2. The target is the row that is not Read (`read == 0 ? 1 : 0`); the row is copied into it (`memcpy` for the timing; the flip chain's copy
   can fail, line 468).
3. CAS `{read, NoData}` to `{read, target}`: published.

Because the target is never the Read row and Read only moves under the write lock (no other reader), a reader's row is never written while
it holds it.

## Relationships
`CMrowReader` (base, the wrapper layout), `CLocalMrowWriter` (the instantiated class), `CPartitionVerticalBlankScheduler::WriteSharedTimingInfo`
(0x7FF4E0B25B0, after each frame's `UpdateDwmTimingInfo`).
