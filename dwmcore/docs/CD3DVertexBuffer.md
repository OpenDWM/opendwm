# CD3DVertexBuffer

**Base:** none (plain object with a vtable) · **Implements:** none · **Size:** 0x20 bytes (from the constructor layout: vptr, data, stride, used count, capacity)
**Vtable:** `0x7FF4E17F990` (named `CD3DVertexBufferDUV6` in the binary; the same vtable is used for both legacy instances)
**Source:** `export/classes/CD3DVertexBuffer.c` (4 functions)
**Re-implementation:** `src/CD3DVertexBuffer.h/.cpp` (layer 7a)

## Purpose
`CD3DVertexBuffer` is a simple **CPU-side growable vertex array** owned by the device (`CD3DDeviceLevel1`). The device embeds two of them as legacy strip buffers: one with stride `0x20` at `device+0x12B8` and one with stride `0x40` at `device+0x1308` (see `CD3DDeviceLevel1.md`). Users reserve space with `GetMultipleVertices`, which returns a pointer into the array and bumps the used count; the buffer grows on demand. `FlushBufferStrip` draws the array as a triangle strip (`CD3DDeviceLevel1::FlushBufferStrip`).

Lifetime: owned by the device; freed in the device destructor. Threading: under the device lock.

## Field layout
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | vptr | | `0x7FF4E17F990` |
| +0x08 | `void*` | m_data | heap block from `WPF::g_pProcessHeap` (vtbl +0x18 realloc; freed with vtbl +0x20) |
| +0x10 | `DWORD` | m_used | vertices used (`GetMultipleVertices` increments by 4) |
| +0x14 | `DWORD` | m_stride | bytes per vertex (the constructor argument: 0x20 or 0x40) |
| +0x18 | `DWORD` | m_capacity | vertices allocated |

## Vtable
`0x7FF4E17F990`: slot 0 (`+0x00`) the vptr of this class. The destructor is `CD3DVertexBuffer::~CD3DVertexBuffer` (`0x7FF4E11822C`). (Other slots not shown in the table; the class has no virtuals used by the code.)

## Methods

### CD3DVertexBuffer(uint stride) `0x7FF4E10499C`
Sets `+0x14 = stride`, the vptr, `+0x08 = 0`, `+0x10 = 0`, `+0x18 = 0`.

### ~CD3DVertexBuffer() `0x7FF4E11822C`
Sets the vptr and frees `+0x08` with `WPF::g_pProcessHeap->vtbl[+0x20](heap, data)`.

### GetMultipleVertices(void **out, uint) `0x7FF4E0D5470`
Reserves four vertices. If `capacity - used > 4` (strictly greater), or `GrowVertexBufferSize(4)` succeeds: `*out = data + used*stride; used += 4`. Otherwise `DoStackCapture(hr, 81)` (the grow failure).

### GrowVertexBufferSize(uint need) `0x7FF4E0FA950`
Let `c` be the current capacity (`+0x18`). The new capacity `v` is the first value in the doubling sequence (starting at `c`, and at least 4 when `c == 0`) that is strictly greater than `c + 4`. If `v >= 0xFFFF`: `E_INVALIDARG` (`0x80070057`), line 123. Reallocate with `WPF::g_pProcessHeap->vtbl[+0x18](heap, &data, v*stride)` (line 129 on failure). Zero the new tail `[c .. v)` and set `capacity = v`.

## Constants
- `0x80070057` (E_INVALIDARG) when the array would exceed 0xFFFE vertices.
- DoStackCapture lines 81, 123, 129.

## Relationships
- Owned by `CD3DDeviceLevel1` (two instances). Drawn by `CD3DDeviceLevel1::FlushBufferStrip` via `DrawPrimitiveUP(TRIANGLESTRIP, data, count, stride)`.
- Heap: `WPF::g_pProcessHeap` (`WPF.md`).

## Open questions
1. The only caller of `GetMultipleVertices` is the glyph painter (layer 7b). The binary is specialised for 4 vertices; `/src` takes the count as a parameter.
2. The vtable holds only the destructor (`0x7FF4E1578F4`).
