# CHwShaderPipelineBuilder

**Base:** `CHwPipelineBuilder` (`CHwPipelineBuilder.md`); concrete implementation of its pure slots · **Implements:** the `IHwPipelineBuilder` interface that the color sources call (`Set_Constant`, `Set_Texture`, `Mul_*`, `TransformColor`) · **Size:** the builder is constructed on the caller's stack inside `CHwShaderPipeline::InitializeForRendering` (about 0x100 bytes of fields plus the base; exact size not established)
**Vtable:** `CHwShaderPipelineBuilder::vftable` at `0x7FF4E17DBF0` (+0x00 `Set_Constant`, +0x08 `Set_Texture`; the other entries are the base's)
**Source:** `export/classes/CHwShaderPipelineBuilder.c` (12 functions, 736 lines)

## Purpose
This is the **shader-mode** builder. It turns the colour sources of one brush into the **pipeline items** of a `CHwShaderPipeline` (`CHwShaderPipeline.md`), each item being a `ShaderPipelineItem`-style record (56 bytes, see Field layout) that names one step of the shader: a constant colour, a texture, a multiply, an alpha mask, a colour transform. For each step it also allocates the **constant registers** that the step's shader function needs (vertex and pixel), so the render-state manager can upload the values.

The flow for one batch:
1. `Setup(...)` resets the register counters and adds the base items: kind 1 (diffuse/constant vertex source) or kind 2 (texture coordinate source), with the vertex mask `0xFFFFFFFF` (all attributes).
2. `CHwPipelineBuilder::SendPipelineOperations` runs the primary colour source (`SendOperations(builder)`), the effect list and the geometry modifiers. Each colour source calls back into this builder (`Set_Constant`, `Set_Texture`, `Mul_BlendColorsInternal`, `Mul_ConstAlpha`, `Mul_AlphaMask`, `TransformColor`, ...), which append items.
3. `FinalizeOperations(mode)` decides the composition mode from the transparency of the items (`GetTransparencyEffect`) and sets the pipeline's composition mode (`CHwPipeline::SetupCompositionMode`).

The interface the colour sources call is the list in the "Vtable" section; those calls are the only way the source classes (group 7) affect the pipeline.

## Field layout
Byte offsets from the builder object. The base `CHwPipelineBuilder` fields (kind, attributes, pipeline at +0x18, missing mask at +0x38) are in `CHwPipelineBuilder.md`.

| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | vptr | | `CHwShaderPipelineBuilder::vftable` |
| +0x24 | `DWORD` | m_textureIndex | `++` in `Mul_TextureInternal` |
| +0x28 | `DWORD` | m_itemSeq | `++` in `AddShaderPipelineItem`; the item's id at item+0 |
| +0x38 | `DWORD` | m_missing | base field: `~attribs & 0xF0B`; cleared as items cover attributes |
| +0x40 | `DWORD` | m_attribsOut | base attribute mirror; OR-ed by `AddShaderPipelineItem` (`flag`) |
| +0x48 | `DWORD` | m_pixelRegCursor | PS constant register cursor, initialised to `0x80000000` (high bit = pixel side) |
| +0x4C | `DWORD` | m_vertexRegCursor | VS constant register cursor, initialised to 0 |
| +0x50 | `BYTE` | m_solidStart | `Setup`'s `solid` argument: 1 = batch starts from a solid colour, 0 = from a texture |

Verified fields, from the code of `Setup`, `AddShaderPipelineItem`, `GetShaderParameterHandles` and `Mul_TextureInternal`:

| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x28 | `DWORD` | m_itemSeq | `++` in `AddShaderPipelineItem`; the new item's +0 |
| +0x24 | `DWORD` | m_textureIndex | `++` in `Mul_TextureInternal` |
| +0x48 | `DWORD` | m_pixelRegCursor | PS constant register cursor (initialised to `0x80000000`: the high bit marks the pixel side); advanced by `GetShaderParameterHandles` |
| +0x4C | `DWORD` | m_vertexRegCursor | VS constant register cursor (initialised to 0) |
| +0x50 | `BYTE` | m_solidStart | `Setup`'s `a2`: 1 = the batch starts from a solid colour (kind 1 item first), 0 = starts from a texture (kind 2) |
| +0x40 | `DWORD` | m_mask | the base's `m_attribs` mirror (OR-ed by `AddShaderPipelineItem` when an item covers attributes) |
| +0x38 | `DWORD` | m_missing | the base's missing-attribute mask, cleared by `AddShaderPipelineItem` as items cover it |

The pipeline item (56 bytes, `pipeline+880 + 56*k`), written by `AddShaderPipelineItem`:

| Item offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | `DWORD` | id | `m_itemSeq` (1-based sequence) |
| +0x04 | `DWORD` | kind | the item kind (`a3`: 0, 1, 2 or a texture index) |
| +0x08 | `IHwColorSource*` | source | the colour source (or null for shader-only items); the function `AddShaderPipelineItem` calls the source's vtable slot 0 and vtable +0x50 on it |
| +0x10..+0x2F | `DWORD[8]` | params | the 8-DWORD shader parameter block (`ShaderFunctionDefinition`); **this block is what `CalcShaderDefinitionHash` hashes** (group6-notes) |
| +0x30 | `DWORD` | flag | `a4`: the attribute mask the item covers (bits of `MilVertexFormatAttribute`); `m_attribsOut |= flag` and the missing mask is cleared by it |

The 8-DWORD parameter block of the item is `ShaderFunctionDefinition` (the stage functions chosen for the item, plus its flags); its meaning per field is not yet named (see open question 1).

## Constant-register allocation (`GetShaderParameterHandles`)
Each shader stage function has parameter records (16 bytes each; the register type at record +8, DWORD). The register cost of one parameter is:
- type `0..3`: 1 register;
- type `4`: 2 registers;
- type `>= 5`: 4 registers.

For the four vertex stages and then the four pixel stages, the builder assigns consecutive registers: `m_vertexRegCursor += cost` (for VS) and `m_pixelRegCursor += cost` (for PS). The register index given to a parameter is the cursor value before the add (the PS registers carry the high-bit flag from `0x80000000`). The indices are written to the caller-provided arrays (`out`), one DWORD per parameter, so the item can later be sent with `SetFloat4(index, ...)` (see `CHwPipelineShader.md`).

## Vtable
`CHwShaderPipelineBuilder::vftable` (`0x7FF4E17DBF0`):

| Slot | Offset | Address | Method (called by the colour sources) |
|---|---|---|---|
| 0 | +0x00 | `0x7FF4E0EC100` | `Set_Constant(CHwConstantColorSource const *)` |
| 1 | +0x08 | `0x7FF4E0BDBB8` | `Set_Texture(CHwTexturedColorSource *)` |

Other entries used through the base class (`CHwPipelineBuilder.md`): `Set_BumpMap` (+0x18, E_NOTIMPL in the base), `Mul_AlphaMask` (+0x20, overridden here by `0x7FF4E15FE34`), `Mul_BlendColors` (the base calls `vtbl+0x30`, implemented here by `Mul_BlendColorsInternal` `0x7FF4E0D4220`), `TransformColor` (`0x7FF4E15FF10`, for `CHwColorTransformColorSource`), `Mul_ConstAlpha` (`0x7FF4E0D7E90`, for `CHwConstantAlphaColorSource`).

## Methods

### CHwShaderPipelineBuilder(CHwShaderPipeline *pipe) `0x7FF4E0C0C9C`
Constructs the base `CHwPipelineBuilder(pipe, type)`; sets the vptr; zeroes `m_itemSeq`, `m_textureIndex`.

### Setup(bool solid, MilCompositingMode mode, IGeometryGenerator *geo, IHwPrimaryColorSource *src, IMILEffectList const *fx, CHwBrushContext *ctx) `0x7FF4E0BCC9C`
1. `m_pixelRegCursor = 0x80000000`, `m_vertexRegCursor = 0`; `InitializePipelineMembers(mode, geo)` (base; errors none).
2. `m_solidStart = solid`.
3. If `solid`: append the kind-1 item (`AddShaderPipelineItem(0, 0xFFFFFFFF, 0, {1, 0, …})`, error 99), then `GetShaderParameterHandles` for the kind-1 parameters.
4. Otherwise: append the kind-2 item (`{2, 0, …}`, error 138), then `GetShaderParameterHandles` for kind 2.
5. `CHwPipelineBuilder::SendPipelineOperations(src, fx, ctx, geo)` (error 159): this is where the colour sources add their steps.
6. `FinalizeOperations(mode)`.

### AddShaderPipelineItem(CHwColorSource *src, int kind, uint flag, const ShaderFunctionDefinition *def) `0x7FF4E0BD770`
Appends a 56-byte item to the pipeline's item array (`DynArrayImpl<0>::AddMultiple`, line 1064 = 0x428 on failure). `item.id = ++m_itemSeq`; `item.kind = kind`; `item.source = src` (the source's vtable slot 0, then vtbl +0x50, are called on it, see the item table); `item.params = def` (32 bytes); `item.flag = flag`. Then `m_attribsOut |= flag` and `m_missing &= ~flag` when the flag covers the missing attributes.

### Set_Constant(CHwConstantColorSource *c) `0x7FF4E0EC100`
Appends a constant-colour step (the colour is a shader constant: `GetShaderParameterHandles` for a constant function). The colour value is read from the source (`vtbl +0x60`, `GetColor`, see `CHwConstantColorSource.md`).

### Set_Texture(CHwTexturedColorSource *t) `0x7FF4E0BDBB8`
Appends a texture-sampling step. Chooses the sampling function by the source's interpolation/sampling flags (`t+80` bit 0 and `vtbl+0x20`): a "super-sampled" variant uses a second texture-coordinate pair (`v12 = 2`). Compares the source's texture stage index (`t+88`) with the pipeline's current stage (`builder+0x20`) and the texture-function type (`v13`: 1 for `index == 1`, 2 for `index == 2`), then calls `Mul_TextureInternal`.

### Mul_TextureInternal(CHwTexturedColorSource *t, const ShaderFunctionDefinition *def) `0x7FF4E0BCA80`
`++m_textureIndex`; the texture-coordinate mask: `0x100` if the source has the bit-8 flag, else `((256 << (index+1)) - 1) & 0xFF00`. `AddShaderPipelineItem(t, index, mask, def)` (error 0x339 = 825, line 0x339 is the same numeric value as in the blur shader file: the code's DoStackCapture number). `GetShaderParameterHandles(def, ...)` allocates the stage registers; the texture's second coordinate pair (if present) is recorded at item+40 and item+44.

### GetShaderParameterHandles(ShaderFunctionDefinition def, int *kinds, uint n, uint *vsRegs, uint, uint *psRegs) `0x7FF4E0BCB80`
Described in "Constant-register allocation".

### Mul_BlendColorsInternal(CHwColorComponentSource *c) `0x7FF4E0D4220`
Appends a multiply-blend step (the source's colour multiplies the current colour): an item with the blend function; the base's `Mul_BlendColors` forwards here.

### Mul_ConstAlpha(CHwConstantAlphaColorSource *c) `0x7FF4E0D7E90`
Appends a constant-alpha multiply: the alpha is a shader constant (register from `GetShaderParameterHandles`), with the constant colour's alpha.

### Mul_AlphaMask(CHwTexturedColorSource *t) `0x7FF4E15FE34`
Appends an alpha-mask multiply: the mask texture's alpha multiplies the current colour (a texture step with the alpha-only sampling function).

### TransformColor(CHwColorTransformColorSource *c) `0x7FF4E15FF10`
Appends a colour-matrix step: the 4x4 colour transform and the offset row are shader constants (`TransformColor` fragment, strings in the binary: `mul(psStageData.Color, data.mat4x4) + data.matRow4`).

### FinalizeOperations(MilCompositingMode mode) `0x7FF4E0BCDFC`
If `mode == 0` (not yet decided): walk the items from the last one back: for each item, `GetTransparencyEffect(item)` (2 = transparent, 1 = opaque; the item's source `vtbl +0x20` decides the rest); if all are opaque the mode becomes 1 (`mode = 1`). If `m_flags & 2` (the base's attribute bit, `this+56`), set `pipeline+16 |= 2` and clear it locally. Then `CHwPipeline::SetupCompositionMode(pipeline, mode)` (the mapping is in `CHwPipeline.md`).

## Constants
- Constant-register flag `0x80000000` (pixel side). Initial VS cursor 0.
- Register cost rule (types 0..3 -> 1, 4 -> 2, >= 5 -> 4).
- Base vertex masks: `0xF0B` (missing attributes, from the base class) and `0xFFFFFFFF` for the base kind-1 item.
- Item size 56 bytes; parameter block 32 bytes (8 DWORDs, hashed by `CalcShaderDefinitionHash`).
- DoStackCapture lines: 99, 138, 159, 0x339 (825, `Mul_TextureInternal`), 0x428 (1064, `AddShaderPipelineItem`), 0x2C4 (708, in the base), and the `Mul_*` error lines.

## Relationships
- Base `CHwPipelineBuilder` (`CHwPipelineBuilder.md`). Created by `CHwShaderPipeline::InitializeForRendering` (`CHwShaderPipeline.md`).
- Calls: `CHwPipelineBuilder::SendPipelineOperations`, `CHwPipelineBuilder::SetupVertexBuilder`, `CHwPipeline::SetupCompositionMode`, `GetVertexShaderFunction` / `GetPixelShaderFunction` (the function tables, `CHwPipelineShader.md`), `CBlurEffect`-free.
- The colour sources (group 7: `CHwConstantColorSource`, `CHwTexturedColorSource`, `CHwConstantAlphaColorSource`, `CHwColorTransformColorSource`, `CHwColorComponentSource`) call back into this builder.

## Open questions
1. The 8-DWORD `ShaderFunctionDefinition` (item+16..+47): name its fields (stage function ids for VS/PS, texture-coordinate count, sampling mode). Check `GetVertexShaderFunction` and the `g_pTransformDataFunctions`-style tables.
2. `AddShaderPipelineItem` calls the source's vtable slot 0 and then vtable +0x50 on it (for AddRef-like and map-like steps); identify those slots in the group-7 colour source docs.
3. The builder object's size (constructed on the caller's stack): read `CHwShaderPipeline::InitializeForRendering` (`0x7FF4E0BD5C0`) for the stack frame.
4. `Set_Texture`'s flag tests (`t+80` bit 0 and `vtbl+0x20`): confirm the sampling variants.
5. The field names of +0x4C (`m_vertexRegCursor`) and +0x48 (`m_pixelRegCursor`) were checked against the initialisation in `Setup`; the offsets of `m_missing` and `m_mask` in the base are inferred (`CHwPipelineBuilder.md`).

## Re-implementation (layer 7b)
`src/CHwShaderPipelineBuilder.h/.cpp` · tests: Pipeline_*Fill, Diff_DerivePipelineShader (the item lists).

- 0x58 bytes: the shader pipeline +0x40, the next pixel register +0x48, the next vertex register +0x4C, the 2-D flag +0x50.
- Registers: constant types 0..3 take one register, 4 two, the rest four; pixel registers carry the 0x80000000 flag.
- `Set_Texture` super-samples only when both super-sample steps are greater than 0 (a NaN step does not).

The field comments and `static_assert`s in the header are verified against the binary; where the sections above disagree with them, the code is right.
