# CMilDataStreamWriter

**Base:** none · **Derived:** `CMilCommandBatch` · **Size:** 0x30 bytes · **Source:** `export/classes/CMilDataStreamWriter.c`
(15 functions, 476 lines) · **Re-implemented:** `src/CMilDataStreamWriter.h/.cpp` (layer 4)

## Purpose
Writes the item stream of a command batch into a chain of heap blocks. An item is `{UINT itemSize; payload}`; `itemSize` counts
itself and the payload padded to 4 bytes. The payload of a render command is the command (`{opcode; handle; ...}`), so the dispatcher
sees `itemSize - 4` as the command size. The padding bytes are not written (they are whatever the heap block held).

The **current block is not in the list**: `AllocateNewBlock` moves the previous current block to the list's tail; whoever reads a
batch links the last one first (`CTransportCmdPacker::PackBatch` inlines it; `LinkCurrentBlock` in `/src`).

## Field layout

| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | LIST_ENTRY | `m_blocks` | the completed blocks; self-linked when empty |
| +0x10 | block * | `m_pCurrent` | the block being written (NULL before the first `EnsureSize` / `Initialize(n)`) |
| +0x18 | UINT | `m_cbAllocated` | all blocks so far, headers included (it does not shrink when an empty block is freed) |
| +0x1C | UINT | `m_cbWritten` | bytes written (the packet payload size) |
| +0x20 | UINT * | `m_pItemSize` | the open item's size DWORD |
| +0x28 | UINT | `m_cbItem` | the open item's bytes, 4 (the size DWORD) at first |

Block (`AllocHeap(capacity + 28)`): `+0x00` LIST_ENTRY, `+0x10` UINT capacity, `+0x14` UINT used, `+0x18` data.

## Methods

| Address | Method | Behaviour |
|---|---|---|
| 0x7FF4E0DA620 | `CMilDataStreamWriter()` | `Initialize()` |
| 0x7FF4E0DA9F8 | `~CMilDataStreamWriter()` | `FreeResources()` |
| 0x7FF4E0D9D8C | `Initialize()` (protected) | list self-linked, everything 0 |
| 0x7FF4E0DA4E0 | `Initialize(uint n)` | `n != 0`: rounds up to 4 (322) and `AllocateNewBlock` (324) |
| 0x7FF4E0DA530 | `AllocateNewBlock(n)` | `AllocHeap(n + 28)` (overflow 497, OOM 501), capacity `n`, used 0; `m_cbAllocated += n + 28` (overflow 506, the count saturates); the old current block goes to the list's tail |
| 0x7FF4E0DA638 | `BeginItem()` | an open item or fewer than 4 free bytes: `E_UNEXPECTED` (118). Writes a 0 size DWORD, `m_cbItem = 4`, `IncreaseWrittenByteCount(4)` (135) |
| 0x7FF4E0DA358 | `AddItemData(p, n)` | no open item or `n` > free: `E_UNEXPECTED` (163); copies, counts (175) |
| 0x7FF4E0DA3D0 | `EndItem()` | no open item: `E_UNEXPECTED` (204); pads `m_cbItem` to 4 (224), counts the padding (228), writes the size, closes the item |
| 0x7FF4E0DA6A0 | `IncreaseWrittenByteCount(n)` | the block's used count (541) and `m_cbWritten` (542), saturating on overflow |
| 0x7FF4E0DA700 | `EnsureItem(n)` | `EnsureSize(n + 4)` (345, 347) |
| 0x7FF4E0DA740 | `EnsureSize(n)` (protected) | `n` rounded to 4 (369). Without room: an empty current block is freed (not linked), and a new block of `min(m_cbAllocated, 0x10000) + n` bytes is allocated (443, 445): blocks grow with the batch, up to 64 KB of slack |
| 0x7FF4E0DEBB0 | `AddBlockData(p, n)` | raw bytes outside an item (the server copies a packed batch with it): refused while an item is open (290); `EnsureSize` (295), copy, count (299) |
| 0x7FF4E15422C | `BeginAddEndItem(p, n)` | `BeginItem` (264), `AddItemData` (265), then `EndItem` always (268); the first failure is returned |
| 0x7FF4E0DBC90 | `Reset()` | `FreeResources()`, `Initialize()` |
| 0x7FF4E0DAA00 | `FreeResources()` (protected) | frees the listed blocks and the current one |

Errors: `E_UNEXPECTED` (0x8000FFFF) for misuse, `HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW)` (0x80070216) for overflow,
`E_OUTOFMEMORY`.

## Tests
`Diff_CMilDataStreamWriter`: 300 random sequences of every method against the original's (results, block shapes, totals and bytes
identical; item data in 4-byte multiples because the padding is uninitialized in both), then `PackBatch` and the block reader over
both.
