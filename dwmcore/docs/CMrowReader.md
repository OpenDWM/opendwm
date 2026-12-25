# CMrowReader

**Template family:** `CMrowReader<T>`, with `CMrowReader<T>::CDataWrapper` · **Instances:** `CMrowReader<_DWM_TIMING_INFO_EX>` (the
composition timing, layer 6) and `CMrowReader<SharedBufferDataFlipChain>` (flip chains, layer 10) · **Derived:** `CMrowWriter<T>` →
`CLocalMrowWriter<T>` · **Size:** 0x10 (vptr, `m_pData`) · **Source:** `export/classes/CMrowReader_*.c` · **Re-implementation:**
`src/CMrowReader.h` (all three templates, layer 6)

## Purpose
"Multiple readers, one writer": a two-row buffer that publishes a structure without locks (`d:\w7rtm\windows\dwm\common\shared\mrow.h`).
The writer (`CMrowWriter::UpdateData`) always fills the row readers are not using and publishes it as Pending; a reader takes the Read row
by counting itself in `m_cReaders`. When it is the only reader it can take the write lock and promote Pending to Read, so a newer row
becomes visible as soon as no one else holds the old one. Readers never see a torn row: the writer never touches the Read row, and the
Read index only changes under the write lock.

dwmredir reads the timing through this vtable (`MilCompositionEngine_GetFeedbackReader` →
`CPartitionManager::GetFeedbackReader` → the vblank scheduler's `CLocalMrowWriter::GetReader`). Slots +0x00 to +0x10 are a contract with
dwmredir.

## CDataWrapper (the shared rows)
A `CMILRefCountBase` (`CMrowReader<T>::CDataWrapper::vftable`), created with one reference by `CLocalMrowWriter::Create`; the writer and
each reader hold one, and so does each read lock outstanding.

| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | vptr, refcount | | `CMILRefCountBase` |
| +0x10 | UINT64 | m_cbData | `sizeof(m_rows)` |
| +0x18 | WORD | m_read | the readers' row \ one DWORD for the CASs |
| +0x1A | WORD | m_pending | the row the writer finished last, or `NoData` (0xFFFF) / |
| +0x1C | LONG | m_cReaders | readers holding a row, or `WriteLock` (0x80000000) |
| +0x20 | T[2] | m_rows | for `_DWM_TIMING_INFO_EX` (316 bytes): rows at +0x20 and +0x15C |

## Reader layout

| Offset | Type | Name |
|---|---|---|
| +0x00 | vptr | `CMrowReader<_DWM_TIMING_INFO_EX>::vftable` 0x7FF4E17E918 |
| +0x08 | CDataWrapper * | m_pData (a reference) |

## Vtable

| Slot | Method | `_DWM_TIMING_INFO_EX` | `SharedBufferDataFlipChain` |
|---|---|---|---|
| +0x00 | deleting destructor | 0x7FF4E119264 (folded) | 0x7FF4E1145A4 |
| +0x08 | `GetReadPointer(fWait, &p)` | 0x7FF4E0E0748 (folded) | same |
| +0x10 | `ReleaseReadPointer(p)` | 0x7FF4E0E5D64 | 0x7FF4E113510 |
| +0x18 | `GetReadPointerInternal(fWait, &p)` | 0x7FF4E0E5DBC | 0x7FF4E113564 |
| +0x20 | `UpdateReadPointer()` | 0x7FF4E0E0718 (folded) | same |
| +0x28 | `UpgradeToWriteLock()` | 0x7FF4E0E08A0 (folded) | same |

`CLocalMrowWriter` adds +0x30 `GetReader`.

## Methods
- **`~CMrowReader()`**: releases `m_pData`.
- **`GetReadPointer(fWait, &p)`**: `GetReadPointerInternal` (failure traced at line 139, `MILERR_MROW_READLOCK_FAILED` not reported); with a
  row and `UpdateReadPointer()` true (a newer row was promoted, which gave up the read lock), takes it again (146).
- **`GetReadPointerInternal(fWait, &p)`**: no data `WINCODEC_ERR_NOTINITIALIZED` (180), no `p` `E_INVALIDARG` (183). A read lock is a CAS of
  `m_cReaders` to `n + 1` when `n >= 0` (not write-locked) and does not overflow; then `p = &m_rows[m_read]`. With `fWait`, `Sleep(0)` and
  retry; else `MILERR_MROW_READLOCK_FAILED` (220). A lock adds a reference to the wrapper.
- **`ReleaseReadPointer(p)`**: no data (259), NULL `p` (244); when `p` is the current Read row, `m_cReaders - 1` and a wrapper release. A
  row that is no longer the Read row is ignored (cannot happen: Read only changes when this is the only reader).
- **`UpdateReadPointer()`**: with a Pending row and `UpgradeToWriteLock()`: CAS `{read, pending}` to `{pending, NoData}` (when Pending is
  still set), `ReleaseWriteLock`. Returns whether it upgraded.
- **`UpgradeToWriteLock()`**: CAS `m_cReaders` 1 → `WriteLock`: only the sole reader can.
- **`ReleaseWriteLock()`** (not virtual): CAS `WriteLock` → 0 and a wrapper release (the reference of the read lock the upgrade replaced).
- **0x7FF4E0E07C0 `IsUpdatePending()`** (not virtual, folded): `m_pending != NoData`.

## Relationships
- `CMrowWriter`, `CLocalMrowWriter` (`CMrowWriter.md`, `CLocalMrowWriter.md`).
- `CPartitionVerticalBlankScheduler` (`GetFeedbackReader`, `WriteSharedTimingInfo`); `_DWM_TIMING_INFO_EX.md`.
- `CFlipChain` (layer 10).

## Tests
`Scheduler_MrowNoTornRows` (`tests/SchedulerTests.cpp`): a writer thread publishes rows whose fields all carry the same sequence number
while reader threads read them; no reader sees a mixed row, the sequence never goes back, and every lock is released.
