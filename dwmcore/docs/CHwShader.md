# CHwShader

**Base:** none (primary vtable `CHwShader::vftable` at `0x7FF4E17EE80`; `CMILRefCountBase` is a secondary base in the derived classes at +0x40) · **Implements:** none · **Size:** 0x40 bytes plus the derived class's data (the constructor writes +0x00..+0x3F)
**Source:** `export/classes/CHwShader.c` (5 functions, 255 lines)

## Purpose
`CHwShader` is the **base of the hardware shader family**. A shader is a recipe for drawing a batch of geometry on the device: it has a number of **passes** (each pass sets up a pipeline with `SetupPass` and draws the resulting vertex buffer), and it draws either a tessellated 2-D geometry (`DrawHwVertexBuffer`) or a 3-D mesh (`DrawMesh3D`). The derived classes are `CHwFFShader` (fixed-function: a brush and an effect list, `CHwFFShader.md`), `CHwDiffuseShader` (the solid/diffuse case, `CHwDiffuseShader.md`), `CHwBlurShader` (the blur filter, `CHwBlurShader.md`) and `CHwPipelineShader` (a pipeline-backed shader, `CHwPipelineShader.md`).

Lifetime: shaders are reference-counted (through the secondary `CMILRefCountBase` in the derived class) and owned by the render-target code or the shader cache (`CHwShaderCache`). Thread: composition thread.

## Field layout
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | vptr | | `CHwShader::vftable` (or the derived class's) |
| +0x08 | `CD3DDeviceLevel1*` | m_device | set by the constructor (`a2`). Used for `device+0x0F98` (render-state manager) in `DrawHwVertexBuffer` and `ShaderDrawMesh3D` |
| +0x10 | `DWORD` | m_passCount | `GetNumPasses()` returns it; 0 in the base constructor, 1 in `CHwFFShader` |
| +0x18 | `DynArray<0>` (8-byte elements) | m_passes | data pointer at +0x18, capacity at +0x2C, count at +0x20 (the derived class fills it); constructed with one inline element (`+0x38`) |
| +0x38 | `QWORD` | m_inlinePass | inline storage for one pass entry |

## Vtable
Primary `CHwShader::vftable` (`0x7FF4E17EE80`). Slots called by the base class:
- `+0x18` (slot 3) `SetupPass(IGeometryGenerator *geo, CHwPipeline *pipe, VertexType *vt, uint flags)` (virtual; `CHwDiffuseShader::SetupPassVirtual` is the diffuse implementation, `0x7FF4E0EA064`).
- `+0x10` (slot 2) `GetOrBuildBuilder(ulong source, ulong want, MVFA format, CBufferDispenser *disp, CHwVertexBuffer::Builder **out)` (virtual; `CHwBlurShader::CreateCompatibleVertexBufferBuilder` is the blur implementation).
- `+0x20` (slot 4) `FinishPass(...)` (called after each pass; the base's `DrawHwVertexBuffer` calls it once at the end, and its return value becomes the result when the pass loop succeeded).
- `+0x28` (slot 5) `SetPassState(...)` (per pass, `(this, 0, 0, &count, passIndex)`).

## Methods

### CHwShader(CD3DDeviceLevel1 *dev) `0x7FF4E0EFB30`
Sets the vptr, constructs the pass DynArray with one inline element, `m_passCount = 0`, `m_device = dev`.

### DrawHwVertexBuffer(CD3DDeviceLevel1 *dev, CHwSurfaceRenderTarget *rt, IGeometryGenerator *geo, CBufferDispenser *disp, const RECT &clip, bool flag) `0x7FF4E0CB8AC`
1. `CHwRenderStateManager::Set2DTransformForVertexShader(dev->+0x0F98)`.
2. `hr = this->vtbl[+0x18](this, geo, pipe, …, flag)` (`SetupPass`; line 194 on failure).
3. `geo->vtbl[+0x00](geo, &vertexType)` (`GetPerVertexDataType`).
4. `hr = this->vtbl[+0x10](this, vertexType, 8, disp, &builder)` (create the vertex builder; line 206).
5. `builder->vtbl[+0x50]()` (`FinalizeMappings`, line 210); `builder->vtbl[+0x68]()` (`BeginBuilding`, line 212).
6. `geo->vtbl[+0x08](geo, builder)` (`SendGeometry`; `144179202` = "no work" stops here, success).
7. `builder->vtbl[+0x70](builder, &vb)` (`EndBuilding`, line 223).
8. `vb->vtbl[+0x00](vb, dev)` (`SendVertexFormat`); then for each pass `p < passCount`: `this->vtbl[+0x28](this, 0, 0, &count, p)` (line 239) and `pass->vtbl[+0x08](pass, rt)` (draw, line 241).
9. `this->vtbl[+0x20]()` (`FinishPass`) once at the end, and its hr is returned if the loop succeeded.
Error lines 206, 210, 212, 214, 223, 239, 241. The builder is released at the end.

### GetNumPasses() `0x7FF4E0CBA70`
Returns `m_passCount` (+0x10).

### DrawMesh3D(CD3DDeviceLevel1 *dev, CHwSurfaceRenderTarget *rt, CMILMesh3D *mesh, const CContextState &ctx, bool flag) `0x7FF4E0EA868`
`hr = this->vtbl[+0x18](this, rt, …, mesh, flag)` (`SetupPass`; line 72 on failure), then `ShaderDrawMesh3D(dev, rt, mesh, ctx)` (line 87 on failure), then the finish call `this->vtbl[+0x20]()`.

### ShaderDrawMesh3D(CD3DDeviceLevel1 *dev, CHwSurfaceRenderTarget *rt, const CMILMesh3D *mesh, CContextState *ctx) `0x7FF4E0EA900`
Builds a `CHwShaderPipeline` on the stack over `rt` (`CHwPipeline::CHwPipeline`, the object is 0x3B8 bytes on the stack) and runs each pass: `this->vtbl[+0x28](...)` sets the pass; `CHwShaderPipeline::Execute` (line 141 on failure) draws; a `CHw3DGeometryRenderer` (`CHw3DGeometryRenderer.md`) renders the mesh geometry (`Render`, line 145). After each pass `CHwPipeline::ReleaseExpensiveResources`. Finally `ReleaseExpensiveResources` and the pipeline destructor. Errors 135, 141, 145.

## Constants
- `144179202` (`0x08980002`) "no work" status (treated as success in the draw loop).
- DoStackCapture lines: 72, 87, 135, 141, 145, 194, 206, 210, 212, 214, 223, 239, 241.

## Relationships
- Base of `CHwFFShader`, `CHwDiffuseShader`, `CHwBlurShader`, `CHwPipelineShader`. Uses `CHwRenderStateManager` (`Set2DTransformForVertexShader`), `CHwVertexBuffer::Builder` (`CHwVertexBuffer.md`), `CHwTVertexBuffer<T>` (`CHwTVertexBuffer.md`), `CHwPipeline` and `CHwShaderPipeline` (`CHwPipeline.md`, `CHwShaderPipeline.md`), `CHw3DGeometryRenderer`, `CFillTessellator` (group 7).

## Open questions
1. The slot numbers of the virtual calls (`+0x10`, `+0x18`, `+0x20`, `+0x28`) are the byte offsets in the code; the names are inferred from the derived classes. Confirm against the vtables in `vtables.txt` (`CHwShader::vftable` at `0x7FF4E17EE80`).
2. `DrawHwVertexBuffer` passes `8` (the diffuse MVFA bit) as the format to the builder for every shader. Check whether `CHwBlurShader` requests a different format (it uses `0xFF03` in its own factory).

## Re-implementation (layer 7b)
`src/CHwShader.h/.cpp` · tests: Blur_Gaussian (DrawHwVertexBuffer).

- 0x40 bytes: vptr, device +0x08, pass count +0x10 (set to 1 by both shaders; the pass list is not counted), a `DynArray` of 8-byte pass records +0x18 with one inline record at +0x38 (the diffuse shader adds {1, 1}, the blur {0, 0}; nothing reads them).
- Vtable 0x7FF4E17EE80 (all pure): AddRef, Release, `CreateCompatibleVertexBufferBuilder` +0x10, `Begin` +0x18, `End` +0x20, `SetupPassVirtual` +0x28, and a bool slot +0x30 (true for the diffuse shader, false for the blur, no caller; named `IsDiffuse` (guess)).
- `DrawHwVertexBuffer`: Begin, the generator's vertex format, the shader's builder (anti-alias attribute `MILVFAttrDiffuse`), FinalizeMappings, BeginBuilding, the geometry (`S_NOTHING_TO_FILL` ends it), EndBuilding, then per pass `SetupPassVirtual(NULL, NULL, &vertexType, pass)` and `DrawPrimitive`; End runs whenever Begin succeeded and its result wins when all else succeeded. The builder is deleted (dispenser or heap).
- `ShaderDrawMesh3D`: a stack `CHwShaderPipeline(rt, false)` and, per pass, a `CHw3DGeometryRenderer` (blend colours from `CMILMesh3D::HasBlendColors`); the vertex type starts at XYZDUV2 (a folded function returning 0); the context state is not used.

The field comments and `static_assert`s in the header are verified against the binary; where the sections above disagree with them, the code is right.
