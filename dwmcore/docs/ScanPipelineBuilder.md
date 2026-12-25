# ScanPipelineBuilder

**Base:** none · **Size:** 0x28 bytes (builder state: pipeline pointer at +0x00, intermediate buffer manager at +0x08,
flags/mode at +0x10..+0x12, counters at +0x14..+0x24).
**Source:** `export/classes/ScanPipelineBuilder.c` (15 functions).

## Purpose
Assembles a `CScanPipeline` (CScanPipeline.md) from conversion steps. It knows the interchange formats (the 128-bit float ABGR,
the 64-bit ARGB, the 32-bit BGRA of the DXGI vocabulary, and the MIL pixel formats), chooses the operation that converts between
two formats (with or without gamma, and the grayscale and halftone variants), appends it to the pipeline, and wires the buffers
between operations (ping-pong between two intermediate buffers, or a direct destination write for the last step).

## Layout (builder object)
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | CScanPipeline* | m_pipeline | the pipeline being built (its item array is at pipeline+8) |
| +0x08 | CSPIntermediateBuffers* | m_buffers | the intermediate-buffer manager (`GetFreeIntermediateBuffer`, `ReleaseBuffer`, `PingPongBuffer`) |
| +0x10 | WORD | m_state | initial 0x0101: two state bytes (current subpipe and "last step" flags) |
| +0x12 | BYTE | m_mode | builder mode flag (from the constructor's BuilderMode argument) |
| +0x14 | DWORD | m_count | operations appended (`AddOperation`) |
| +0x18 | DWORD | m_nextBuffer | initial 2: the next intermediate buffer index (ping-pong) |
| +0x1C..+0x24 | DWORD x3 | (zeroed) | per-subpipe bookkeeping |

## Methods
- `ScanPipelineBuilder(CScanPipeline *p, CSPIntermediateBuffers *buffers, BuilderMode mode)` (0x7FF4E10D8EC): stores the three
  arguments, the state word 0x0101, mode, next-buffer index 2, zeroes the counters.
- `AddOperation(void (*op)(const PipelineParams *, const ScanOpParams *), OpSpecificData *data, uint flags, PipelineItem **out)`
  (0x7FF4E10D978) returns HRESULT: appends a 48-byte item to the pipeline (`DynArrayImpl<0>::AddMultiple(pipeline+8, 48, 1)`,
  error 0x3FF = 1023); fills op at +0x00, data at +0x20, flags at +0x28; returns the item.
- `AddOp_Binary(op, data, Subpipe)` (0x7FF4E10DB20): appends an operation that reads one buffer and writes another (the usual
  conversion step); allocates the buffers from `GetFreeIntermediateBuffer` as needed.
- `AddBufferReference(void **ref, BufferLocation loc)` (0x7FF4E10DBC0) and the const overload (0x7FF4E10DBC8): records a
  pointer to a buffer reference in the pipeline's relocation list (the pointer will be stored as an offset, see CScanPipeline.md).
- `GetFreeIntermediateBuffer()` (0x7FF4E10D944): returns the next free intermediate buffer (the ping-pong pair).
- `PingPongBuffer(Subpipe)` (0x7FF4E10E4B4): switches the current buffer between the two intermediates.
- `ReleaseBuffer(BufferLocation)` (0x7FF4E10E4E0): returns a buffer to the manager.
- `Append_Convert_Interchange(DXGI_FORMAT src, DXGI_FORMAT dst, Subpipe)` (0x7FF4E10D924) returns HRESULT: when the formats differ,
  chooses a conversion between the DXGI interchange formats: 2 = R32G32B32A32_FLOAT (128bpp ABGR), 11 = R16G16B16A16_UNORM (64bpp
  ARGB), 87 = B8G8R8A8_UNORM (32bpp ARGB/BGRA). Pairs: 128->64 (`GammaConvert_128bppABGR_64bppARGB`), 64->128
  (`GammaConvert_64bppARGB_128bppABGR`), 128->32 (`GammaConvert_128bppABGR_32bppARGB`), 32->128
  (`GammaConvert_32bppARGB_128bppABGR`), 64->32 (`Convert_64bppABGR_32bppARGB`), 32->64 (`Convert_32bppARGB_64bppABGR`). Any other
  pair returns E_INVALIDARG-style error `-2003304320` (0x88980040) at line 372 or 394/416.
- `Append_Convert_Interchange(MilPixelFormat src, MilPixelFormat dst, Subpipe)` (0x7FF4E1698C0): the same choice for the MIL
  pixel-format enum (about 130 lines of pairs; the structure matches the DXGI version).
- `Append_Convert_BGRA32bpp_Grayscale(Subpipe)` (0x7FF4E169A18): appends the grayscale conversion of a 32bpp BGRA buffer (thunk to
  the grayscale operation).
- `Append_Convert_NonHalftoned(DXGI_FORMAT, DXGI_FORMAT, int, Subpipe)` (0x7FF4E10DF40) and the MIL overload (0x7FF4E169A30):
  conversion without dithering; the `int` selects the variant (alpha or not).
- `ConvertDestBufferReferences()` (0x7FF4E10E300): rewrites the destination references to point at the final destination buffer
  (for the last item).
- `End()` (0x7FF4E10E2DC): finishes the pipeline: the last item writes to the destination; releases unused intermediates.

## Constants
| Value | Meaning |
|-------|---------|
| 2, 11, 87 | DXGI_FORMAT_R32G32B32A32_FLOAT, R16G16B16A16_UNORM, B8G8R8A8_UNORM |
| 0x0101 | initial state word |
| 0x88980040 | unsupported conversion pair (DoStackCapture lines 372, 394, 416) |
| 0x3FF (1023) | AddOperation failure line 1023 |

## Relationships
- Builds CScanPipeline items (CScanPipeline.md); the convert operations and gamma tables are free functions (Globals.md area).
- Used by `CScanPipeline::InitializeForFormatConversion` (both overloads).

## Open questions
1. The constructor's argument order: the decompile stores (a2 -> +0x00, a3 -> +0x08) and the header names (pipeline, buffers, mode)
   suggest +0x08 is the buffer manager; confirm from the caller in CScanPipeline.
2. `BuilderMode` and `Subpipe` enum values are not in this group; confirm from the builder users.
3. The full pair tables of the MIL overload (`0x7FF4E1698C0`, 130 lines) are not transcribed here; re-read before implementing it.
