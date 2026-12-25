# CHwD3DIndexBuffer

**Base:** `CD3DResource` (vptr set to the `CHwD3DVertexBuffer::vftable` in the constructor, see note) · **Implements:** none · **Size:** 128 bytes (`WPF::g_pProcessHeap->Alloc(128)` in `Create`)
**Source:** `export/classes/CHwD3DIndexBuffer.c` (8 functions, 211 lines)

## Purpose
`CHwD3DIndexBuffer` is the **dynamic D3D10 index buffer** of the device: one `ID3D10Buffer` of 120,006 bytes (`D3D10_USAGE_DYNAMIC`, CPU-write), used by the indexed triangle path (`CHwTVertexBuffer<T>::Builder::RenderPrecomputedIndexedTriangles`, `device+0x14A8`). It has the same structure as `CHwD3DVertexBuffer` (a `CD3DResource`, a `CHwD3DBufferSpaceLocator` at +0x50 with stride 2) but its elements are 16-bit indices.

Note: the constructor and `Create` assign the vtable `CHwD3DVertexBuffer::vftable` (the code's name; the two classes share a vtable body in the binary). Treat the index buffer as its own class with the same layout.

## Field layout
Same as `CHwD3DVertexBuffer` (see `CHwD3DVertexBuffer.md`):

| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00..+0x4F | `CD3DResource` | base | |
| +0x50 | `CHwD3DBufferSpaceLocator` | m_locator | stride 2 for index chunks; capacity 120006 |
| +0x60 | `ID3D10Buffer*` | m_buffer | created in `Init` |
| +0x68 | `ID3D10Buffer*` | m_streamBuffer | copy of `m_buffer`; compared with `rsm+0xE0` |
| +0x70 | `DWORD` | m_format | `DXGI_FORMAT_R16_UINT` (57) (set by `Lock`, guess: the device compares it with `rsm+0xE8`) |
| +0x74 | `DWORD` | m_offset | byte offset of the locked chunk (`2 * firstIndex`, set by `Lock`) |
| +0x78 | `BYTE` | m_locked | 1 while locked |

## Methods

### CHwD3DIndexBuffer() `0x7FF4E103C20`
`CD3DResource()`; the locator is constructed with capacity 120006 (`0x1D4C6`); zeroes `+0x60`, `+0x68`, `+0x70` and the lock flag; sets the vptr.

### Create(CD3DResourceManager *mgr, CD3DDeviceLevel1 *dev, uint capacity, CHwD3DIndexBuffer **out) `0x7FF4E103E84`
Allocates 128 bytes, constructs, `Init(mgr, dev)`. Failure: `DoStackCapture(hr, 410)` (`0x19A`).

### Init(mgr, dev) (not reconstructed in full)
Creates the buffer as in `CHwD3DVertexBuffer::Init` with `ByteWidth = 120006`, `Usage = DYNAMIC (2)`, `BindFlags = D3D10_BIND_INDEX_BUFFER (2)` (guess: the bind value is index buffer, not vertex) and `CPUAccessFlags = WRITE (0x10000)`; `m_streamBuffer = m_buffer`; `CD3DResource::Init(this, mgr, 120006)`.

### Lock(uint count, ushort **data, uint *firstIndex) `0x7FF4E0D3F50`
1. `AdvanceToNextChunk(count, stride = 2, &map, firstIndex)` on the locator (`+0x50`).
2. `m_buffer->Map(0, map, 0, data)` (vtbl +0x50; line 555 on failure).
3. If `*data == 0`: `Unmap`, fail with `DXGI_ERROR_DRIVER_INTERNAL_ERROR` (line 572).
4. `m_offset = 2 * firstIndex`; `*data += locator.cursor`; lock flag set.

### Unlock() `0x7FF4E0D3FE0`
`m_buffer->Unmap(0)`; clear the lock flag.

### CopyFromInputBuffer(const uint *src, uint count, uint *firstIndex) `0x7FF4E0EA490`
Locks `count` indices and copies them: each destination element is the low 16 bits of one 32-bit source index (`dst[i] = (ushort)src32[i]`; the code advances the source pointer by 4 bytes per index, see open question 1), then unlocks if the lock succeeded. Error 635 (`0x27B`) on lock failure.

## Constants
- Capacity `120006` (`0x1D4C6`) bytes. `DXGI_FORMAT_R16_UINT` = 57 (guess for `m_format`).
- D3D10 usage 2 (dynamic), bind index buffer 2, CPU write `0x10000`.
- DoStackCapture lines: 410, 555, 572, 635 (`0x27B`).

## Relationships
- Created by `CD3DDeviceLevel1::Init` (`+0x14A8`). Used by `CHwTVertexBuffer<T>::Builder::RenderPrecomputedIndexedTriangles` (via `Lock`, `TransferUIntIndicesAsWords`, `Unlock`) and by the device's `DrawIndexedTriangleList`.
- `CHwD3DBufferSpaceLocator`, `CD3DResourceManager`, `CD3DDeviceLevel1`.

## Open questions
1. `CopyFromInputBuffer` reads `*src` and advances by two elements: the source is `uint const*` in the signature, but the loop reads one 16-bit value per iteration from a 32-bit array. Verify the element type on the asm (`0x7FF4E0EA490`); the port should copy `count` indices from `uint` to `ushort`.
2. The index buffer's `Init` bind flag: `D3D10_BIND_INDEX_BUFFER` (2) assumed; confirm from `Init`'s asm.

## Re-implementation (layer 7a)
`src/CHwD3DIndexBuffer.h/.cpp` · tests: Device_WarpInit.

The field comments and `static_assert`s in `src/CHwD3DIndexBuffer.h` are verified against the binary (the differential tests run the original's functions on our objects); where the sections above disagree with them, the code is right.

- 0x80 bytes, 120,006-byte buffer, same layout as `CHwD3DVertexBuffer`.
