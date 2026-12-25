# CMilDataStreamReader

**Base:** none · **Size:** 0x18 bytes (embedded in `CMilDataBlockReader` at `+0x10`) · **Source:**
`export/classes/CMilDataStreamReader.c` (2 functions, 46 lines) · **Re-implemented:** `src/CMilDataStreamReader.h/.cpp` (layer 4)

## Purpose
Walks the items of one block (the framing is in `CMilDataStreamWriter.md`), validating each size against the bytes left.

## Field layout

| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | BYTE * | `m_pbBegin` | the block's data |
| +0x08 | BYTE * | `m_pbCursor` | the next item |
| +0x10 | UINT | `m_cb` | the block's used bytes |

## Methods

**0x7FF4E0B54C0 `GetFirstItemSafe(uint *opcode, void **cmd, uint *cb)`**: cursor = begin, then `GetNextItemSafe`.

**0x7FF4E0B54D0 `GetNextItemSafe(uint *opcode, void **cmd, uint *cb)`**:
- nothing left: `*cmd = NULL`, `*cb = 0`, returns `S_FALSE` (1);
- fewer than 8 bytes left, or an item size below 8, not a multiple of 4 or beyond the block: `E_FAIL` (0x80004005);
- otherwise `*cmd` = the item after its size DWORD (the command), `*opcode` = its first DWORD, `*cb = size - 4`, advances, `S_OK`.

(The first-pass doc read `2147500037` as 0x80000005; it is 0x80004005.)

## Tests
`Diff_CMilDataBlockReader_Malformed` (5,000 crafted chains) and `Diff_CMilDataStreamWriter` (the streams it writes).
