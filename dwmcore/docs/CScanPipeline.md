# CScanPipeline

**Base:** none (vptr `CScanPipeline::vftable`) · **Size:** 0x2B8 bytes (inline item storage, the parameter block at +0x208,
the relocation arrays, and the pointers to the halftone and intermediate buffers at +0x280..+0x2B0).
**Source:** `export/classes/CScanPipeline.c` (10 functions). Built by `ScanPipelineBuilder` (ScanPipelineBuilder.md).

## Purpose
A **software scanline pipeline**: an ordered list of per-block operations (pixel-format conversion, gamma conversion,
grayscale, dithering/halftone) that transforms a source scanline buffer into a destination buffer. Used when a bitmap or
glyph must be converted to the format of the destination surface on the CPU (the software path of the bitmap code,
CSystemMemoryBitmap / CClientMemoryBitmap, see those docs). A pipeline is built once for a (source format, destination format,
palette, dither) combination and then run for each block of scanlines.

## Layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x000 | vptr | | `CScanPipeline::vftable` (virtual `Reset`/`ReleaseExpensiveResources` helpers at slot 2 (+0x10)) |
| +0x008 | DynArray (items) | m_items | DynArrayImpl<0>: data +0x08, inline ptr +0x10, inline capacity +0x18 (10 items), capacity +0x1C, count +0x20 (DWORD). Item size 48 bytes. Inline storage at +0x28. |
| +0x208 | PipelineParams | m_params | run parameters: the block count (DWORD +0x210, `this+132*4`), the two stride values (DWORD +0x208+8, +0x20C), written by `Run`. Read by every operation. |
| +0x218 | DynArray (relocations) | m_pointerFix | DynArrayImpl<0>: offsets of buffer pointers stored in the items, relocated by `UpdatePipelinePointers`; inline 3 QWORDs at +0x238 |
| +0x250 | DynArray (dest refs) | m_destRefs | DynArrayImpl<0> of pointers to the destination buffer references; inline 2 QWORDs at +0x270 |
| +0x280 | void* | m_scratch | GpFree'd scratch buffer (`GpFree`) |
| +0x2A8 | void* | m_intermediate | intermediate buffer (freed by `ReleaseExpensiveResources`) |
| +0x2B0 | CHalftone* | m_halftone | dither object (freed by `ReleaseExpensiveResources` through the heap) |

The pipeline item record (48 bytes, the element of m_items):
| Item offset | Name | Notes |
|-------------|------|-------|
| +0x00 | op | `void (*)(const PipelineParams *, const ScanOpParams *)` |
| +0x08..+0x1F | (arguments) | per-op scalars and buffer offsets |
| +0x20 | opData | `OpSpecificData *` (e.g. the palette or the gamma table) |
| +0x28 | flags | DWORD: operation flags (the builder passes `a4`) |

## Methods
- `Run(void *dst, const void *src, uint blockCount, int a5, int a6)` (0x7FF4E10D2E4): if `blockCount != 0`: store the block
  count and the two strides (DWORDs at +0x208..), `UpdatePipelinePointers(dst, src)` (relocates pointers), then calls each item's
  op in order with `(params = this+520, item)` (`(*item.op)(this+520, item+8)`-style call; the decompile shows
  `(*i)(v6, i+1)` with `i` stepping 48 bytes).
- `UpdatePipelinePointers(void *dst, const void *src)` (0x7FF4E10D350): for each relocation offset in m_pointerFix, the stored offset
  is converted to an absolute pointer `base + offset` (base = m_items.data, `ConvertOffsetToPipelinePointer`); if `src` is non-null,
  the same for the destination references in m_destRefs. This makes the stored items position-independent: offsets are kept and
  pointers are materialised at run time.
- `ConvertOffsetToPipelinePointer(offset)` (0x7FF4E10D3C0): `(void**)(offset + this->m_items.data)`.
- `ConvertPipelinePointerToOffset(p)` (0x7FF4E10D880): `(char*)p - this->m_items.data`.
- `ResetPipeline()` (0x7FF4E10D890): clears the item list (ShrinkToSize(48)), the relocation list (8-byte), the destination list
  (8-byte); calls the virtual reset (slot 2).
- `ReleaseExpensiveResources()` (0x7FF4E10D650): destroys and frees the CHalftone object and its heap block (vt+0x20), frees the
  intermediate buffer (GpFree), then the virtual slot 2.
- `~CScanPipeline()` (0x7FF4E10D5F8): vptr; ReleaseExpensiveResources; GpFree of m_scratch; the three DynArrayImpl<1> destructors.
- `CScanPipeline()` (0x7FF4E10E0F8): vptr; the three DynArrays with inline capacities 10 (items), 3 (relocations), 2 (dest refs);
  pointers cleared.
- `InitializeForFormatConversion(DXGI_FORMAT src, DXGI_FORMAT dst, uint, uchar)` (0x7FF4E10E18C) and
  `InitializeForFormatConversion(MilPixelFormat src, MilPixelFormat dst, const ColorPalette *, MilBitmapPaletteType,
  MilBitmapDitherType)` (0x7FF4E1693B8): reset the pipeline and let `ScanPipelineBuilder` append the conversion operations
  for the (source, destination) pair (ScanPipelineBuilder.md). The two overloads serve the D3D (DXGI) and the WIC/MIL
  pixel-format vocabularies.

## Relationships
- ScanPipelineBuilder (ScanPipelineBuilder.md) builds the items; the operations themselves (GammaConvert_*, Convert_*, halftone
  dithering) are free functions in the same area of the export.
- CHalftone (dither) and CSPIntermediateBuffers (intermediate buffers), the bitmap classes (CSystemMemoryBitmap.md,
  CClientMemoryBitmap.md) that call Run.
- DynArrayImpl<0> (DynArrayImpl.md) and WPF heap (WPF.md).

## Open questions
1. The exact `PipelineParams` and `ScanOpParams` layouts (the block count and stride fields) are used by all operations; collect
   them from the operation functions (`GammaConvert_*`, `Convert_*`) before re-implementing.
2. The DXGI and MIL overloads of InitializeForFormatConversion: confirm which callers use which vocabulary.
3. The meaning of the two-slot inline arrays (relocations 3, dest refs 2): confirm which items carry relocations.
