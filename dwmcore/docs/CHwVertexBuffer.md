# CHwVertexBuffer (nested `Builder` factory)

**Base:** none (the outer class `CHwVertexBuffer` is the abstract vertex-buffer interface; its own methods are not in group 6) · **Implements:** none · **Size:** the `CHwVertexBuffer::Builder` wrapper is the abstract base of the `CHwTVertexBuffer<T>::Builder` objects (`CHwTVertexBuffer.md`), with the vtable `0x7FF4E17DAE0`
**Source:** `export/classes/CHwVertexBuffer__Builder.c` (2 functions, 102 lines). This document covers the factory and the index-copy helper only; the builder implementations are in `CHwTVertexBuffer.md`.

## Purpose
`CHwVertexBuffer::Builder` is the **abstract interface** that every hardware pipeline uses to build vertex data without knowing the vertex type. Its static `Create` function chooses the concrete builder: the V2 (32-byte vertex) or V8 (80-byte vertex) `CHwTVertexBuffer<T>::Builder`, depending on the attributes the caller asks for. `TransferUIntIndicesAsWords` is a helper for the index buffer path.

Callers: `CHwPipelineBuilder::ChooseVertexBuilder` (group 6, `CHwPipelineBuilder.md`), `CHwBlurShader::CreateCompatibleVertexBufferBuilder` (`CHwBlurShader.md`), and the `CHwBitmapColorSource` family (group 7) through `SendVertexMapping`.

## Vtable
`CHwVertexBuffer::Builder::vftable` at `0x7FF4E17DAE0`: all slots `_purecall` except `+0x28` (scalar deleting destructor, `0x7FF4E0C0460`). The concrete builders (`CHwTVertexBuffer<T>::Builder`) provide the slots listed in `CHwTVertexBuffer.md`.

## Methods

### Create(ulong source, ulong want, MilVertexFormatAttribute format, CHwPipeline *pipeline, CD3DDeviceLevel1 *dev, CBufferDispenser *disp, CHwVertexBuffer::Builder **out) `0x7FF4E0C0018`
1. `*out = 0`.
2. If `want` is a subset of the V2 output format (`CHwTVertexBuffer<V2>::Builder::GetOutVertexFormat() = 779 = 0x30B`: XY, Z, Diffuse, UV0, UV1): `CHwTVertexBuffer<V2>::Builder::Create(dev+0x1368, source, want, format, disp, &b)` (line 404 on failure). Then `b->m_pPipeline (+8) = pipeline` and `b->m_pDevice (+16) = dev`, and `*out = b`.
3. Else, if `want` is a subset of the V8 output format (`65291 = 0xFF0B`: XY, Z, Diffuse, UV0..UV7): the same with `dev+0x1408` (line 420 on failure).
4. Else `E_FAIL` (`0x80004005`, `-2147467263`) with `DoStackCapture(hr, 431)`.

Note: the `want` argument is tested as `(~OutFormat & want) != 0` (any requested bit missing from the output format selects the next size). The `source` argument is the set of attributes the caller provides; `want` must include `source`.

### TransferUIntIndicesAsWords(const uint *src, ushort *dst, uint n) `0x7FF4E0D4720`
Copies `n` 32-bit indices to 16-bit indices (the low 16 bits of each index are kept). If `dst` is not 4-byte aligned (`dst & 2`), the first index is copied on its own so that the rest is written as 32-bit words. Pairs of indices are then packed into one DWORD (`lo | (hi << 16)`) and written with a single store; an odd trailing index is written as a word. The destination is the locked index buffer (`CHwD3DIndexBuffer::Lock`, `CHwD3DIndexBuffer.md`).

## Constants
- Output formats: `0x30B` (V2, 779) and `0xFF0B` (V8, 65291) — XY `0x1`, Z `0x2`, Diffuse `0x8`, UV0..UV7 `0x100..0x8000`.
- `E_FAIL` `0x80004005`.
- DoStackCapture lines: 404 (V2 create failure), 420 (V8 create failure), 431 (no format fits).

## Relationships
- Builds `CHwTVertexBuffer<T>::Builder` (`CHwTVertexBuffer.md`). The device passes its embedded vertex buffers (`device+0x1368`, `device+0x1408`).
- `CHwPipeline`, `CD3DDeviceLevel1`, `CBufferDispenser`.

## Open questions
1. The callers' `format` argument is the output format used for the diffuse-column choice of the expansion table (`CHwTVertexBuffer.md`); confirm for each caller (group 6 pipeline builder and group 7 colour sources) that bit `0x8` is set only when a diffuse colour is generated.

## Re-implementation (layer 7a)
`src/CHwVertexBuffer.h` · tests: through CHwTVertexBuffer.

The field comments and `static_assert`s in `src/CHwVertexBuffer.h` are verified against the binary (the differential tests run the original's functions on our objects); where the sections above disagree with them, the code is right.

- `CHwVertexBuffer` is 0x30 (vptr, `DynArray<WORD>` indices +0x08, builder +0x28); `CHwVertexBuffer::Builder` is 0x28 with the vtable described in `CHwTVertexBuffer.md` (IGeometrySink 4 slots, IsEmpty +0x20, destructor +0x28 freeing through `CBufferDispenser::FreeInternal`, ..., GetVertexType +0x78, FlushInternal +0x80). `TransferUIntIndicesAsWords` is bit-exact (Diff_TransferUIntIndicesAsWords).
