# CHwShaderPipeline

**Base:** `CHwPipeline` (vtable `CHwShaderPipeline::vftable` at `0x7FF4E17DBA0`, overriding the base's pure slots) · **Implements:** none · **Size:** at least 0x480 bytes (the base's item array ends at +0x3A0 + 4·56; the flag `+0x478` (1144) and the shader pointer `+0x470` (142·8) lie beyond it)
**Source:** `export/classes/CHwShaderPipeline.c` (6 functions, 233 lines)

## Purpose
`CHwShaderPipeline` is the **shader-backed pipeline**: a `CHwPipeline` whose color sources are realised, their vertex mappings sent to a vertex builder, and whose result is one compiled shader pair (`CHwPipelineShader`) selected from the precompiled shader table (see dwmcore.md §19, "Shader selection"). It is created per batch (for the stack-allocated pipeline of `CHwShader::ShaderDrawMesh3D`, and by the render-target code of group 5) and drawn through `Execute`.

The construction protocol is:
1. `InitializeForRendering` builds the color source items with a `CHwShaderPipelineBuilder` (`CHwShaderPipelineBuilder.md`) and, when the batch needs geometry, creates the vertex builder (`SetupVertexBuilder`).
2. `RealizeColorSourcesAndSendState(vb)` realises the sources, looks up the shader for the item set, and sends the device states.
3. `Execute` draws.

## Field layout (additions to `CHwPipeline`, see `CHwPipeline.md`)
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00..+0x3AF | `CHwPipeline` | base | device +0x10, mode +0x18, items +0x370 (data) and +0x388 (count) (the code: `this+880` and `this+904`) |
| +0x20 .. +0x2F (the code's `this[4]`, `this[5]`) | `IObject*` | | `this[4]` (+0x20) is the object whose vtbl +0x78 gives the vertex-builder key in `RealizeColorSources`; `this[5]` (+0x28) is the geometry generator set by `InitializeForRendering` |
| +0x18 | `DWORD` | m_compositionMode (base field) | `this[6]` as DWORD: the mode passed to `CD3DRenderState::SetAlphaBlendMode` in `SendDeviceStates` |
| +0x80 (index 32) | `CHwVertexBuffer::Builder*` | m_vertexBuilder | `this[4..]` as passed to `SetupVertexBuilder(this+32)` (the builder pointer is at `a1+4` in the constructor argument frame: `a1[4]`) |
| +0x470 (index 142) | `CHwPipelineShader*` | m_shader | set by `CHwShaderCache::GetHwShader`; released in the destructor |
| +0x478 (byte 1144) | `BYTE` | m_hasGeometry | 1 when the batch has a vertex builder (`SetupVertexBuilder` runs, `SendVertexFormat` is sent, and the geometry is drawn through the shader) |

Note: the code addresses the object with `unsigned int **this` in `RealizeColorSources` (`this[144]` = +0x480 is used as the builder array slot, see open question 1).

## Vtable
`CHwShaderPipeline::vftable` (`0x7FF4E17DBA0`):

| Slot | Offset | Address | Method |
|---|---|---|---|
| 0 | +0x00 | `0x7FF4E15EE00` | `vector deleting destructor` |
| 1 | +0x08 | `0x7FF4E0C0988` | `Execute()` |
| 2 | +0x10 | `0x7FF4E0C0660` | `RealizeColorSourcesAndSendState(CHwVertexBuffer const *)` |
| 3 | +0x18 | `0x7FF4E0BD5C0` | `InitializeForRendering(MilCompositingMode, IGeometryGenerator *, VertexType *, IHwPrimaryColorSource *, IMILEffectList const *, CHwBrushContext *, …)` |
| 4 | +0x20 | `0x7FF4E0C04D4` | `SendDeviceStates(CHwVertexBuffer const *)` |

These are the pure slots of `CHwPipeline` (`CHwPipeline.md`), so the base class's virtual interface is named here.

## Methods

### ~CHwShaderPipeline() `0x7FF4E0BD464`
Sets the vptr; releases the shader (`+0x470`, vtbl +0x08); `~CHwPipeline`.

### InitializeForRendering(...) `0x7FF4E0BD5C0`
1. Constructs a `CHwShaderPipelineBuilder` over this pipeline, and `Setup(builder, mode, geometry, primary source, effect list, brush context)` (line 365 on failure).
2. If `m_hasGeometry`: `CHwPipelineBuilder::SetupVertexBuilder(builder, &m_vertexBuilder)` (line 370 on failure).
3. If a rectangle argument is given: `vertexBuilder->vtbl[+0x58](vertexBuilder, rect, flag)` (`SetOutsideBounds`).
4. `m_geometry = geometry` (`this[5]`).

### SendDeviceStates(CHwVertexBuffer const *vb) `0x7FF4E0C04D4`
For each item `k` (56-byte records at `+0x370`): `item.source->vtbl[+0x48](source, item.format, item.format)` (`SendVertexMapping`-class call, error 415 for the second call's failure path); `item.source->vtbl[+0x58](source, this, …)` (the call that binds the source's shader constants, error 418). Then, if `m_hasGeometry`: `vb->vtbl[+0x00](vb, device)` (`SendVertexFormat`). `CD3DRenderState::SetAlphaBlendMode(rsm, m_mode, NULL)` clears the blend factor. `CHwPipelineShader::SetState(m_shader, m_hasGeometry)` applies the shader (2-D transform if the flag is set, else 3-D; uploads the constant buffers; sets the VS and PS).

### RealizeColorSourcesAndSendState(CHwVertexBuffer const *vb) `0x7FF4E0C0660`
1. `RealizeColorSources()` (line 606 on failure).
2. `this->vtbl[+0x20](this, vb)` = `SendDeviceStates(vb)` (line 607 on failure).

### RealizeColorSources() `0x7FF4E0C06B4`
1. `CHwPipeline::RealizeColorSources()` (realise the sources, line 0x22A on failure).
2. `key = CHwSurfaceRenderTargetSharedData::GetHwShaderCache(device+24, &cache)`: the device's shader cache (`CHwShaderCache`, `CHwShaderCache.md`).
3. If the cache is available: `vb key = m_vertexBuilder ? (*builder) : this->vtbl[+0x78](items)` (the vertex builder's key or the pipeline's); `CHwShaderCache::GetHwShader(cache, items, count, key, &m_shader)` (line 0x23C / 0x241 with `MilInstrumentationCheckHR` when the optional-shader flag is set, lines 572, 577 otherwise).

### Execute() `0x7FF4E0C0988`
If `m_hasGeometry` is clear: `this->vtbl[+0x10](this, device?)` = `RealizeColorSourcesAndSendState` (error 633 on failure). Then `CHwPipeline::Execute(this)` (error 629 on failure).

## Constants
- DoStackCapture lines: 365, 370, 415, 418, 572, 577, 606, 607, 629, 633, 0x22A (554), 0x23C (572 as `MilInstrumentationCheckHR`), 0x241 (577).
- Byte flag 1144 (`0x478`).

## Relationships
- Base `CHwPipeline` (`CHwPipeline.md`). Uses `CHwShaderPipelineBuilder` (group 6, `CHwShaderPipelineBuilder.md`), `CHwPipelineBuilder::SetupVertexBuilder` (`CHwPipelineBuilder.md`), `CHwShaderCache` / `CHwShaderCacheNode` (`CHwShaderCache.md`), `CHwPipelineShader` (`CHwPipelineShader.md`), `CD3DRenderState::SetAlphaBlendMode`, `CHwSurfaceRenderTargetSharedData::GetHwShaderCache` (group 5).
- Created by `CHwShader::ShaderDrawMesh3D` (`CHwShader.md`) and by the render-target draw code (group 5).

## Open questions
1. The layout around +0x470..+0x480 (`this[142]` = shader, `this[144]` = a builder array slot used as `this[144]` in `RealizeColorSources`): the object is larger than the base; confirm the size from the allocation site.
2. The vtable slot numbers used by the item sources (`vtbl +0x48`, `+0x58`, `+0x78`) inside `SendDeviceStates` and `RealizeColorSources` are the code's byte offsets; name them from the `IHwPrimaryColorSource` and `CHwColorSource` vtables (group 7 docs).
3. The meaning of the second `SendVertexMapping`-style argument `item.format` (the same value passed twice in `SendDeviceStates`).

## Re-implementation (layer 7b)
`src/CHwShaderPipeline.h/.cpp` · tests: Pipeline_*Fill, Blur_Gaussian.

- 0x488 bytes: `CHwPipeline`, the pipeline shader +0x470, the 2-D flag +0x478, the 3-D vertex type pointer +0x480. The constructor is inlined at both construction sites (the 2-D fill path of the render target, `CHwShader::ShaderDrawMesh3D` with 2-D false).
- `RealizeColorSources` takes the shader from the device's `CHwShaderCache`; for 2-D primitives a failure goes through `MilInstrumentationCheckHR` with the trap list {`MILERR_SHADER_COMPILE_FAILED`} and BREAK|TRAPLIST|STACKCAPTURE (lines 572, 577).
- 3-D primitives only realize and send states in `Execute` (the `CHw3DGeometryRenderer` draws).

The field comments and `static_assert`s in the header are verified against the binary; where the sections above disagree with them, the code is right.
