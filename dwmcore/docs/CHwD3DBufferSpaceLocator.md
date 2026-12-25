# CHwD3DBufferSpaceLocator

**Base:** none · **Implements:** none · **Size:** 16 bytes (embedded at offset +0x50 of `CHwD3DVertexBuffer` and `CHwD3DIndexBuffer`)
**Source:** `export/classes/CHwD3DBufferSpaceLocator.c` (3 functions, 50 lines)

## Purpose
A **ring-buffer cursor** for the device's dynamic vertex and index buffers. The dynamic buffers are written in chunks: each `Lock` reserves the next chunk after the previous one, aligned to the element stride. When the next chunk would not fit, the cursor wraps to the start and the lock is `WRITE_DISCARD` (the driver may then hand back fresh memory). Otherwise the lock is `WRITE_NO_OVERWRITE` (the GPU may still read the earlier chunks, the CPU only writes beyond them). This is what lets `DrawPrimitiveUP` and the indexed path stream geometry without a GPU stall.

## Field layout
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | `DWORD` | m_cursor | byte offset of the next free byte (advanced by `AdvanceToNextChunk`) |
| +0x04 | `DWORD` | m_lastChunk | size in bytes of the last reserved chunk (`count * stride`); the owner's `Unlock` overwrites it with the bytes actually written |
| +0x08 | `DWORD` | m_stride | element stride of the last reservation |
| +0x0C | `DWORD` | m_capacity | total buffer size in bytes (set by the constructor) |

The owner adds this object at its offset +0x50 (80 decimal): `CHwD3DVertexBuffer` at `this+0x50`, `CHwD3DIndexBuffer` at `this+0x50`.

## Methods

### CHwD3DBufferSpaceLocator(uint capacity) `0x7FF4E103E70`
`m_cursor = 0`, `m_lastChunk = 0`, `m_capacity = capacity`. (The stride is not initialised; it is set by the first `AdvanceToNextChunk`.)

### AdvanceToNextChunk(uint count, uint stride, D3D10_MAP *map, uint *firstElement) `0x7FF4E0BF67C`
1. `cursor += lastChunk` (the previous chunk is now behind the cursor).
2. If `cursor % stride != 0`: round the cursor up to the next multiple of `stride` (`cursor = stride + cursor - cursor % stride`).
3. `m_stride = stride`; `m_lastChunk = stride * count`.
4. If `cursor + lastChunk > m_capacity`: wrap (`cursor = 0`) and report `*map = D3D10_MAP_WRITE_DISCARD` (4). Otherwise `*map = D3D10_MAP_WRITE_NO_OVERWRITE` (5).
5. `*firstElement = cursor / stride` (the first element index of the chunk).

### GetNextUsableNumberOfElements(uint stride) `0x7FF4E0E9E58`
Returns the number of elements that can still be reserved, rounded down to a multiple of 3 (a whole number of triangles): `n = (capacity - lastChunk - cursor) / stride`; if `n < 3`, `n = capacity / stride` (the buffer is wrapped on the next lock). Result `3 * (n / 3)`.

## Constants
- `D3D10_MAP_WRITE_DISCARD` = 4, `D3D10_MAP_WRITE_NO_OVERWRITE` = 5.
- The vertex-buffer capacity is `0x9C420` (640,032) bytes and the index-buffer capacity is `120006` bytes (both set by the device's `Init`, see `CD3DDeviceLevel1.md`).

## Relationships
- Owned by `CHwD3DVertexBuffer` and `CHwD3DIndexBuffer` (`CHwD3DVertexBuffer.md`, `CHwD3DIndexBuffer.md`); their `Lock` calls `AdvanceToNextChunk`, their `Unlock` writes `m_lastChunk = count_written * m_stride`.

## Open questions
1. The alignment step (point 2) uses the stride of the new reservation, not the previous one; check on the asm whether the cursor is aligned to the stride or to 4 bytes.

## Re-implementation (layer 7a)
`src/CHwD3DBufferSpaceLocator.h/.cpp`

The field comments and `static_assert`s in `src/CHwD3DBufferSpaceLocator.h` are verified against the binary (the differential tests run the original's functions on our objects); where the sections above disagree with them, the code is right.

- 0x10 bytes: offset, last chunk size, element size, buffer size. A chunk that does not fit restarts at 0 with `WRITE_DISCARD` (4), otherwise `WRITE_NO_OVERWRITE` (5).
