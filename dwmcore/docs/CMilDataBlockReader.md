# CMilDataBlockReader

**Base:** none · **Size:** 0x28 bytes · **Source:** `export/classes/CMilDataBlockReader.c` (3 functions, 71 lines) ·
**Re-implemented:** `src/CMilDataStreamReader.h/.cpp` (with `CMilDataStreamReader`, layer 4)

## Purpose
Walks all items of a batch: the batch's block list, each block through an embedded `CMilDataStreamReader`. Items never span blocks.
`CComposition::ProcessCommandBatch` calls it.

## Field layout

| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | LIST_ENTRY * | `m_pHead` | the batch's block list |
| +0x08 | LIST_ENTRY * | `m_pCurrent` | the block being read |
| +0x10 | CMilDataStreamReader | `m_reader` | begin, cursor, count of the current block |

## Methods

**0x7FF4E0B5460 `CMilDataBlockReader(LIST_ENTRY *head)`**: stores the head, current = NULL.

**0x7FF4E0B5474 `GetFirstItemSafe(...)`**: an empty list returns `S_FALSE`. Otherwise opens the first block (its data and used count)
and reads its first item; an empty first block followed by others is `E_FAIL`.

**0x7FF4E0B5550 `GetNextItemSafe(...)`**: the next item of the block; at its end (`S_FALSE`) moves to the next block and reads its
first item; an empty block followed by others is `E_FAIL`. `S_FALSE` at the end of the last block.

Returns: `S_OK` with an item, `S_FALSE` at the end, `E_FAIL` for a malformed stream (`CMilDataStreamReader.md`).

## Tests
`Diff_CMilDataBlockReader_Malformed` (random malformed chains: every result and pointer identical to the original's).
