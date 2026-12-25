# CCaptureBitmap

**Base:** none (plain object; the bitmap it describes is a `CSystemMemoryBitmap` created in `Init`) · **Implements:** none · **Size:** 0x60-ish (fields used up to +0x60; the constructor writes +0x00..+0x5F, `CreateBitmap` and `Init` add the mapping handles); allocated from the process heap in `CSlaveHWndRenderTarget::CompleteCaptureResponse` (line 1432 `ProcessHeap->Alloc`)
**Source:** export/classes/CCaptureBitmap.c (5 functions). Summary depth for `Init` (161 lines) and `CopyBitsFromBackBuffer` (100 lines).

## Purpose
The **destination of a screen capture** (the magnifier's and the "capture bits" path's reply image). A capture request asks for a rectangle of the desktop (or of one display) in a given format; `CCaptureBitmap` holds the rectangle, the monitor rotation (so the captured image is rotated to upright), the output format class, and the memory for the pixels. The pixels live in a **file mapping shared with the client** (`CreateFileMappingW` + `MapViewOfFile`), so the reply does not copy them through the channel; the reply carries the mapping handle and the layout.

Flow: `CSlaveHWndRenderTarget::CompleteCaptureResponse` (or `CSlaveOffScreenRenderTarget::CompleteCaptureResponse`) creates the object, calls `Init`, and then `CopyBitsFromBackBuffer(renderTarget)`, which reads the render target's pixels (`IRenderTargetInternal::GetBits`, vtable +0xC8) into the mapped memory with the rotation applied. `GetRenderRect` gives the rectangle the reply reports.

## Field layout
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | `MilPointAndSizeL` (16 bytes) | m_rect | capture rectangle (x, y, w, h) from the request |
| +0x10 | `DWORD` | m_format | `DXGI_FORMAT` argument of the constructor |
| +0x14 | `DWORD` | m_formatClass | 2 for float formats (2, 10), 1 for 8/10-bit (11, 24, 28, 61, 87..88), else 1 (`(guess)` default) |
| +0x18 | `QWORD` | m_pSystemBitmap | `CSystemMemoryBitmap` created by `Init` (`CSystemMemoryBitmap::CSystemMemoryBitmap`, `CClientMemoryBitmap::HrInit`) |
| +0x24 | `DWORD` | m_rotation | `MonitorRotationData` argument (`*(a4)` at +0x3C `(guess)`) |
| +0x24..+0x2C | `DWORD` x3 | m_rotatedX/Y/W | rotated rectangle, computed by the switch on the rotation (cases 2, 3, ... of the constructor) |
| +0x34 | `DWORD` | m_rotatedH | rotated height `(guess)` |
| +0x38 | `QWORD` | m_pMappingView | `MapViewOfFile` view (set by `Init`) |
| +0x40 | `QWORD` | m_hMapping | `CreateFileMappingW` handle (`(guess)`) |
| +0x44 | `DWORD` | m_stride | `HrCalcDWordAlignedScanlineStride(width, format)` (line 240 of `Init`) |
| +0x48 | `DWORD` | m_mappingSize | `height * stride` (checked against 0xFFFFFFFF) |
| +0x58 | `BYTE` | m_mapped | 1 after `Init` succeeded `(guess)` |
| +0x60 | `QWORD` | m_pCopyTarget | the render target used by `CopyBitsFromBackBuffer` (`(this+96)`) `(guess)` |

## Methods

### 0x7FF4E10E6B8 `CCaptureBitmap(MilPointAndSizeL const *rect, DXGI_FORMAT, MonitorRotationData const *rot)` (63 lines)
Copies the rectangle, stores the format and its class, zeroes the mapping fields, and computes the **rotated rectangle** from the monitor rotation: rotation case 2 (90 degrees) and case 3 (270 degrees) swap width and height and move the origin by the display size; rotation 0 keeps the rectangle. Uses the monitor's width/height from `MonitorRotationData+4/+8`.

### 0x7FF4E10E770 `Init()` (161 lines)
1. Stride and size: `HrCalcDWordAlignedScanlineStride(width, bpp)` and `size = height * stride` (overflow check `> 0xFFFFFFFF` -> error line 0x... ). 
2. `CreateFileMappingW(INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE, 0, size, NULL)` (anonymous, shared with the client) and `MapViewOfFile(handle, FILE_MAP_WRITE, 0, 0, size)`; `GetLastError` / `SetLastError` around them.
3. `CSystemMemoryBitmap` over the mapped memory (`CSystemMemoryBitmap::CSystemMemoryBitmap`) and `CClientMemoryBitmap::HrInit` to register it as a bitmap source.
4. On success `m_mapped = 1`; failures return the HRESULT (the stack-capture lines are in the listing).

### 0x7FF4E10D3EC `~CCaptureBitmap()` (25 lines)
Releases the bitmap (`CSystemMemoryBitmap` release), `UnmapViewOfFile(m_pMappingView)`, closes the mapping handle.

### 0x7FF4E10C934 `CopyBitsFromBackBuffer(IRenderTargetInternal *rt)` (100 lines)
Builds the source rectangle `(x, y, x + w, y + h)` from `m_rect` (with the rotation applied) and calls `rt->GetBits(rect, ...)` (IMILRenderTarget slot +0xC8 at offset 200 of the vtable, `CHwSurfaceRenderTarget::GetBits`), which reads the render target's pixels into the bitmap (`CD3DSurface::CopyPixelsToBitmap`). The rotation is applied by the bitmap copy (per scanline); the result is in the mapped memory. Returns the HRESULT.

### 0x7FF4E10E970 `GetRenderRect(int rotation, RectF const *in, RectF const *out)` (30 lines)
Returns the rectangle in capture coordinates after the monitor rotation (used to report the rectangle of the reply). Returns 0.

## Constants
| Value | Meaning |
|---|---|
| 0x30 (48) | fields written by the ctor up to +0x5F (object size `(guess)`) |
| `PAGE_READWRITE` (0x04), `FILE_MAP_WRITE` (0x02) | mapping flags |
| 0xFFFFFFFF | maximum mapping size (overflow check) |
| 2, 3 | rotation cases (90 / 270 degrees) |
| 2, 10 | float formats (class 2) |
| 11, 24, 28, 61, 87, 88 | 8/10-bit formats (class 1) |
| 1432 (CSlaveHWndRenderTarget) | allocation line |
| 2 (`IRenderTargetInternal::GetBits` path) | the bitmap is written, not read |

## Relationships
- Created by: `CSlaveHWndRenderTarget::CompleteCaptureResponse` (line 1432) and `CSlaveOffScreenRenderTarget::CompleteCaptureResponse`.
- Uses: `CSystemMemoryBitmap`, `CClientMemoryBitmap`, `HrCalcDWordAlignedScanlineStride`, `HrGetRequiredBufferSize`, Win32 file mapping, `IRenderTargetInternal::GetBits`.
- Reply: the capture reply message (`CaptureBitsResponse`, see that doc; `MilMessageCaptureBitsReply`) carries the mapping and the layout.

## Open questions
1. Object size and the exact field names from the constructor (`MonitorRotationData` layout: width/height at +4/+8, rotation at +0): confirm from `MonitorRotationData` (other group).
2. `Init`'s mapping name (anonymous or named): the `CreateFileMappingW` name argument was not checked.
3. The `GetBits` argument list for `CopyBitsFromBackBuffer` (the (rect, bitmap, x, y) form) and the rotation handling per scanline: read lines 1-100 of the listing.

## Re-implementation (layer 8)

Authoritative over the first-pass text above.

Size 104 (`src/CCaptureBitmap.h` has the layout). A page-file section for the client; with a rotated monitor the back buffer rect is
rotated and the pixels go through a heap buffer, then are turned into the section (32 bits per pixel only). Allowed formats: 2, 10, 11, 24,
28, 61 (`R8_UNORM`), 87, 88. The original clears the last error before reading it, so section failures are `MILERR_WIN32ERROR`; kept.
