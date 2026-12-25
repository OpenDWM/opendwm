# CHwD3DVertexBuffer

**Base:** `CD3DResource` (vptr `CHwD3DVertexBuffer::vftable`) · **Implements:** none · **Size:** 128 bytes (`WPF::g_pProcessHeap->Alloc(128)` in `Create`)
**Source:** `export/classes/CHwD3DVertexBuffer.c` (5 functions, 150 lines)

## Purpose
`CHwD3DVertexBuffer` is the **dynamic D3D10 vertex buffer** of the device: one `ID3D10Buffer` (`D3D10_USAGE_DYNAMIC`, vertex binding, CPU-write access) with a ring-buffer cursor (`CHwD3DBufferSpaceLocator`). The device creates one with capacity 640,032 bytes (`CD3DDeviceLevel1::Init`, `device+0x14B0`). `DrawPrimitiveUPInternal` and `TransferAndExpandVerticesGeneral` lock a chunk, write vertices into it, and unlock it; the draw then reads the chunk through the stream-0 binding. It is a `CD3DResource`, so it is registered with the resource manager.

## Field layout
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00..+0x4F | `CD3DResource` | base | refcount, manager, valid flag (see `CD3DResource.md`) |
| +0x50 | `CHwD3DBufferSpaceLocator` (16 bytes) | m_locator | ring cursor (see `CHwD3DBufferSpaceLocator.md`); its `+0x0C` is the capacity, `+0x08` the stride of the last lock |
| +0x60 | `ID3D10Buffer*` | m_buffer | the D3D buffer; created in `Init` (`CreateBuffer`, vtbl +0x238) |
| +0x68 | `ID3D10Buffer*` | m_streamBuffer | copy of `m_buffer` made in `Init` (the stream-state buffer, compared by the device against `rsm+0xD0`) |
| +0x70 | `DWORD` | m_streamStride | stride the device last bound (the code's `+112`; set by `Lock` to its stride argument) |
| +0x74 | `DWORD` | m_streamOffset | byte offset of the locked chunk (`0` for vertices) |
| +0x78 | `DWORD` | m_pendingUsed | bytes used by the current lock (set by `Unlock`) |
| +0x78 | `BYTE` | m_locked | 1 while locked (at `+0x78` in the code: `this+120`) |

Note on the code's offsets: `Lock` writes `this[28]` (+0x70) and `this[29]` (+0x74); `Unlock` writes `this[21]` (+0x54, the locator's `lastChunk` view) and `this[120]` (+0x78) as the locked flag. The table above uses the byte offsets the code writes, with the lock flag at +0x78.

## Methods

### CHwD3DVertexBuffer() `0x7FF4E103E20`
`CD3DResource()`; constructs the locator with capacity `0x9C420`; zeroes `+0x60`, `+0x68`, `+0x70` and the lock flag; sets the vptr.

### Create(CD3DResourceManager *mgr, CD3DDeviceLevel1 *dev, uint capacity, CHwD3DVertexBuffer **out) `0x7FF4E103CD0`
Allocates 128 bytes, constructs (the `capacity` argument is not used by the constructor, which always uses `0x9C420`), `Init(mgr, dev)`. Failure: `DoStackCapture(hr, 186)` / `E_OUTOFMEMORY` (`DoStackCapture(0x8007000E, 182)`).

### Init(CD3DResourceManager *mgr, CD3DDeviceLevel1 *dev) `0x7FF4E103D80`
Builds `D3D10_BUFFER_DESC { ByteWidth = capacity (this+0x5C, the locator's capacity), Usage = D3D10_USAGE_DYNAMIC (2), BindFlags = D3D10_BIND_VERTEX_BUFFER (1), CPUAccessFlags = D3D10_CPU_ACCESS_WRITE (0x10000), MiscFlags = 0 }` and calls `device->CreateBuffer(&desc, NULL, &m_buffer)` (vtbl +0x238; line 260 on failure). Then `m_streamBuffer = m_buffer`, and `CD3DResource::Init(this, mgr, capacity)` (the accounted size is the capacity).

### Lock(uint count, uint stride, void **data, uint *firstElement) `0x7FF4E0BF5F0`
1. `AdvanceToNextChunk(count, stride, &map, firstElement)` on the locator (`+0x50`).
2. `m_streamStride = stride`; `m_streamOffset = 0`.
3. `m_buffer->Map(0, map, 0, data)` (vtbl +0x50; line 333 on failure).
4. If `*data == 0`: `Unmap` (vtbl +0x58) and fail with `DXGI_ERROR_DRIVER_INTERNAL_ERROR` (`0x887A0020`, line 350).
5. `*data += cursor` (the locator cursor at +0x50, the byte offset of the reserved chunk) and sets the locked flag.



### Unlock(uint elementsWritten) `0x7FF4E0BF5AC`
`m_buffer->Unmap(0)` (vtbl +0x58); `locator.lastChunk = elementsWritten * locator.stride`; clear the locked flag. (The locator's `lastChunk` is what the next `AdvanceToNextChunk` uses to skip the written bytes.)

## Constants
- `D3D10_USAGE_DYNAMIC` = 2, `D3D10_BIND_VERTEX_BUFFER` = 1, `D3D10_CPU_ACCESS_WRITE` = 0x10000, `D3D10_MAP_*` as in the locator doc.
- Capacity `0x9C420` = 640,032 bytes.
- DoStackCapture lines: 182, 186, 260, 333, 350.
- `DXGI_ERROR_DRIVER_INTERNAL_ERROR` `0x887A0020` (mapped as a device error by the caller).

## Relationships
- Created by `CD3DDeviceLevel1::Init` (`+0x14B0`). Used by `CD3DDeviceLevel1::DrawPrimitiveUPInternal` (lock, copy, unlock, `IASetVertexBuffers` via the render-state manager) and `CHwTVertexBuffer<T>::Builder::RenderPrecomputedIndexedTriangles` (`device+0x14B0`).
- `CHwD3DBufferSpaceLocator` (`+0x50`), `CD3DResourceManager` (registration), `CD3DDeviceLevel1` (`CreateBuffer`).

## Open questions
1. The ring-buffer cursor uses `WRITE_DISCARD` on wrap; confirm that `DrawPrimitiveUP` never holds two locked chunks (the device lock makes this safe).
2. `m_streamStride`'s name and meaning (the device compares the value with `rsm+216`); confirm whether the stream-state stride is the vertex size or 0.

## Re-implementation (layer 7a)
`src/CHwD3DVertexBuffer.h/.cpp` · tests: Device_WarpClearDrawReadBack (`DrawPrimitiveUP`).

The field comments and `static_assert`s in `src/CHwD3DVertexBuffer.h` are verified against the binary (the differential tests run the original's functions on our objects); where the sections above disagree with them, the code is right.

- 0x80 bytes: `CD3DResource`, `CHwD3DBufferSpaceLocator` at +0x50, the buffer +0x60, the stream-source state +0x68, locked flag +0x78. Vtable `0x7FF4E175A08` folded with the index buffer's.
