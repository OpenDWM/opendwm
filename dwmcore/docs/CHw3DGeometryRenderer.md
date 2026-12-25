# CHw3DGeometryRenderer

**Base:** `IMilServerChannel` interface slot (`IMilBatchDevice`) at +0x00 and `CMILRefCountBase` at +0x08, plus `IGeometryGenerator` at +0x10 (vtables `CHw3DGeometryRenderer::vftable{for IGeometryGenerator}` etc.) · **Implements:** `IGeometryGenerator` (`SendGeometryModifiers`, the geometry side of the pipeline), and a render entry point (`Render`) for 3-D meshes · **Size:** 88 bytes (0x58; fields to +0x50)
**Source:** `export/classes/CHw3DGeometryRenderer.c` (9 functions, 415 lines)

## Purpose
`CHw3DGeometryRenderer` draws a **3-D mesh** (`CMILMesh3D`: positions, per-vertex colours, texture coordinates and an index list) on the hardware path. It is a geometry generator in the pipeline sense: `SendGeometryModifiers` adds the anti-aliasing colour component to the pipeline (`Set_AAColorSource`), and `Render` copies the mesh into the device's dynamic vertex and index buffers in the XYZDUV2 input layout (position, colour, one texture coordinate pair) and draws it chunk by chunk with the shader selected for the batch (`CHwShader::ShaderDrawMesh3D`, `CHwShader.md`).

Lifetime: created on the stack by `CHwShader::ShaderDrawMesh3D` for each draw; not shared. Thread: composition thread.

## Field layout
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | vptr | | `IMilServerChannel::vftable{for IMilBatchDevice}` (interface slot; not used by this class) |
| +0x08 | `CMILRefCountBase` | base | refcount at +0x08 |
| +0x10 | vptr | | `CHw3DGeometryRenderer::vftable{for IGeometryGenerator}` |
| +0x18 | `D2DVector3 const*` | m_positions | the vertex positions (12-byte stride) (`SetArrays` `a2`) |
| +0x20 | `DWORD const*` | m_colors (optional) | per-vertex colours (`ulong`, 4 bytes); used only when `m_hasColor` |
| +0x28 | `D2DVector2 const*` | m_texcoords | per-vertex texture coordinates (8-byte stride) |
| +0x30 | `DWORD const*` | m_indices | index list (32-bit) |
| +0x38 | `CD3DDeviceLevel1*` | m_device | (the 2nd constructor argument, `this[7]` in `SendGeometryModifiers`) |
| +0x40 | `DWORD` | m_vertexCount | `SetArrays` (`a5`), `this[17]` |
| +0x44 | `DWORD` | m_indexCount | `SetArrays` (`a7`), `this[18]` |
| +0x48 | `DWORD` | m_indexCursor | number of indices already drawn (`this[19]`), advanced by `PrepareIndexed` |
| +0x4C | `DWORD` | m_vertexDone (guess) | `this[16]`, set from the caller's value in `Render` |
| +0x50 | `BYTE` | m_hasColor | constructor argument `a2` (bool): the mesh supplies colours and the AA colour component applies |

## Vertex layout written by `CopyVerticesIntoBuffer` (32 bytes, the XYZDUV2 input layout, `device+0x0B70`)
| Offset | Type | Semantic | Source |
|---|---|---|---|
| +0x00 | `float x, y, z` | POSITION0 | `positions[i]` |
| +0x0C | `DWORD` | TEXCOORD0 (diffuse, UNORM4) | `colors[i]` (only when `m_hasColor`; otherwise not written) |
| +0x10 | `float u, v` | TEXCOORD1 | `texcoords[i]` |
| +0x18 | (unused) | TEXCOORD2 | |

The layout is input layout 0 of the device (`CD3DDeviceLevel1` +0x0B70, see `CHwTVertexBuffer.md`).

## Methods

### CHw3DGeometryRenderer(CD3DDeviceLevel1 *dev, bool hasColor) `0x7FF4E0E9E90`
Sets the vptrs (interface, base, `IGeometryGenerator`), zeroes the array pointers and counters, `m_device = dev`, `m_hasColor = hasColor`.

### SetArrays(positions, colors, texcoords, vertexCount, indices, indexCount) `0x7FF4E0E9EF0`
Stores the arrays and counts; `m_indexCursor = 0`.

### CopyVerticesIntoBuffer(void *dst, uint count) `0x7FF4E0E9F20`
For `i` in `0..count-1`: `dst[i] = { positions[i] (12 bytes), colour (+12, only if m_hasColor and colours exist), texcoord (8 bytes at +0x10) }`, stride 32 bytes (the code advances `dst` by 8 DWORDs, `src` by 12, 4 and 8 bytes respectively).

### SendDeviceState(bool twoD, CD3DDeviceLevel1 *dev, const CHwD3DVertexBuffer *vb, const CHwD3DIndexBuffer *ib) `0x7FF4E0E9FA8`
Sets the input layout: `layout = dev->+0x0B70` (index 0, XYZDUV2); `rsm->ForceSetInputLayout(layout)` when the cached layout differs (render-state manager `dev+0x0F98`, `CHwRenderStateManager.md`). (The first argument of the code, the vertex-type index, is the `CFillTessellator::SendGeometryModifiers` result in the decompilation, which is not meaningful here: the input layout is index 0.)

### SendGeometryModifiers(CHwPipelineBuilder *b) `0x7FF4E0E9FD8`
If `m_hasColor`: `CHwSurfaceRenderTargetSharedData::GetColorComponentSource(device+0x18, &src)` (the AA colour component), then `b->Set_AAColorSource(src)` (base builder, `CHwPipelineBuilder.md`; error 0x54E = 1358 on failure), release `src`.

### PrepareIndexed(uint *firstVertex, uint *firstIndex, uint *triangles, bool *more, CHwD3DVertexBuffer *vb, CHwD3DIndexBuffer *ib) `0x7FF4E0EA38C`
1. `*more = 1`. If `m_indexCursor == 0` (the first chunk): lock the vertex buffer for `m_vertexCount` vertices of stride `0x20` (`CHwD3DVertexBuffer::Lock`, line 769 on failure) and `CopyVerticesIntoBuffer` into it.
2. `n = ib->GetNextUsableNumberOfElements(stride 0x20)`: the number of indices that fit (`3*(k/3)`), limited to the remaining indices (`m_indexCount - m_indexCursor`); if none remain, `*more = 0`.
3. `CHwD3DIndexBuffer::CopyFromInputBuffer(ib, indices + m_indexCursor, n, firstIndex)` (line 811 on failure); `m_indexCursor += n`; `*triangles = n/3`.
4. Unlock the vertex buffer if locked.

### PrepareNonIndexed(uint *firstVertex, uint *count, bool *more, CHwD3DVertexBuffer *vb) `0x7FF4E1579E8`
The non-indexed variant for meshes without an index list: the vertices are copied in order (`CopyIndexOrderedVerticesIntoBuffer`, `0x7FF4E157AB8`, which writes the vertices in index order), in chunks that fit the vertex buffer (`VB size / 32` vertices).

### Render(const CMILMesh3D *mesh, const uint &flags, CD3DDeviceLevel1 *dev) `0x7FF4E0EAA68`
1. `m_vertexDone = *flags` (`this[16]`).
2. Chooses the chunk capacity `cap = (vbSize >> 5)` (the dynamic vertex buffer `device+0x14B0` `+92` bytes divided by 32) and decides indexed vs non-indexed: indexed when the mesh's vertex count `<= cap` and the mesh has an index list (`mesh+24`, vtbl +0x48 returns the count).
3. Loops over the mesh's chunks: for each chunk, `PrepareIndexed` (or `PrepareNonIndexed`), `SendDeviceState`, then the draw: `dev->DrawIndexedTriangleList(firstVertex, firstIndex, triangles)` (or `DrawTriangleList`), and `CHwShader` continues the pass loop. Stops when `more == 0`.
4. Errors are reported with `DoStackCapture` at the chunk level.

## Constants
- Vertex stride `0x20` (32 bytes), index stride 2 (16-bit indices written by `CopyFromInputBuffer`).
- Input layout index 0 (XYZDUV2, `device+0x0B70`).
- DoStackCapture lines: 769 (vertex lock), 811 (index copy), 1358 (`Set_AAColorSource`).

## Relationships
- `IGeometryGenerator` implementer: used by `CHwPipelineBuilder::SendPipelineOperations` (`CHwPipelineBuilder.md`) as the geometry source, and by `CHwShader::ShaderDrawMesh3D` (`CHwShader.md`) for the 3-D draw.
- Uses `CHwD3DVertexBuffer` (`CHwD3DVertexBuffer.md`), `CHwD3DIndexBuffer` (`CHwD3DIndexBuffer.md`), `CHwD3DBufferSpaceLocator` (`CHwD3DBufferSpaceLocator.md`), `CHwRenderStateManager`, `CD3DDeviceLevel1` (`DrawIndexedTriangleList`, `DrawTriangleList`), `CMILMesh3D` (group 7/geometry).

## Open questions
1. The `Render` argument order in the decompilation (mesh, flags, device) and the flag's meaning (`this[16]`): read the caller `CHwShader::ShaderDrawMesh3D` (`CHwShader.md`).
2. The `PrepareNonIndexed` loop body (the `CopyIndexOrderedVerticesIntoBuffer` path) was summarised from the function list; read `0x7FF4E157AB8` in full if the non-indexed meshes are to be ported.
3. The 3-D transforms (`Set3DTransformForVertexShader`) are applied by the shader pipeline, not here.

## Re-implementation (layer 7b)
`src/CHw3DGeometryRenderer.h/.cpp` (no test yet: the 3-D path needs layer 9's camera and mesh drawing).

- 0x58 bytes: `IGeometryGenerator` vptr +0x00, `CMILRefCountBase` +0x08, positions +0x18, blend colours +0x20, texture coordinates +0x28, indices +0x30, device +0x38, the default colour +0x40, vertex count +0x44, index count +0x48 (the vertex count without indices), indices done +0x4C, use-blend-colours +0x50.
- Vertices are XYZDUV2 (input layout 0). A mesh whose vertices fit the dynamic vertex buffer and that has indices is drawn indexed: all vertices once, then index chunks sized by the **index** buffer's free space counted in 32-byte elements (the binary passes the vertex size; kept). Otherwise the indices are expanded into vertex chunks. `CopyVerticesIntoBuffer` writes the diffuse only with blend colours (else the buffer keeps whatever it had); the expanded path writes the default colour.
- `GetPerVertexDataType` is `CMesh2DGeometryGenerator`'s (0x10B), `SendGeometry` is `S_OK`.

The field comments and `static_assert`s in the header are verified against the binary; where the sections above disagree with them, the code is right.
