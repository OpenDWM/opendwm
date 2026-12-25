# CHwPipelineBuilder

**Base:** none. The vtable (`0x7FF4E17DB68`) is abstract: slots +0x00, +0x08, +0x10, +0x28, +0x30 are `_purecall`; `Set_BumpMap` (+0x18) and `Mul_AlphaMask` (+0x20) are implemented here as E_NOTIMPL stubs. The concrete class is `CHwShaderPipelineBuilder` (group 6, vtable `0x7FF4E17DBF0`: +0x00 `Set_Constant`, +0x08 `Set_Texture`), which implements the pure slots. · **Implements:** `IHwPipelineBuilder`-style interface (name not confirmed) · **Size:** not known (constructed inline by the caller, see open question 1)
**Source:** `export/classes/CHwPipelineBuilder.c` (15 functions, 785 lines of pseudocode, longer file)

## Purpose
The builder turns a brush and its effect list into the **pipeline items** and the **vertex builder** of one `CHwPipeline` (`CHwPipeline.md`):
1. the **primary color source** (`IHwPrimaryColorSource`, one of the `CHw*ColorSource` classes, group 7) emits its operations into the builder (`SendOperations(builder)`, vtbl +0x00 of the source);
2. the **effect list** (`IMILEffectList`) is processed item by item: alpha scale, alpha mask (bitmap based) and color transform become extra color sources or merge into existing ones;
3. the **geometry generator** (`IGeometryGenerator`, e.g. `CMesh2DGeometryGenerator`, `CFillTessellator`) adds its per-vertex attributes and modifiers (`SendGeometryModifiers(builder)`);
4. `SetupVertexBuilder` creates the vertex builder for the attributes that were collected, asks every item to add its vertex mapping (`SendVertexMapping`), and finalizes the mappings.

The builder is a short-lived helper that lives on the stack of the caller (`CHwSurfaceRenderTarget` batch code, group 5) and is used once per batch. It is not thread-shared. Errors are reported with `DoStackCapture(hr, line)`.

## Field layout
Offsets from the builder object (derived from the constructor, `InitializePipelineMembers`, and the functions that use the fields; "guess" marks inferred meanings).

| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | vptr | | `0x7FF4E17DB68` (abstract, see above) |
| +0x08 | `DWORD` | m_kind | set by `InitializePipelineMembers`: 6 for composition modes 6 and 7, else 1 (the `HwPipeline::Type`, guess). Initial value -1 |
| +0x0C | `DWORD` | m_attribs | per-vertex attributes (MilVertexFormatAttribute bits) from `IGeometryGenerator::GetPerVertexDataType(&m_attribs)` (vtbl +0x00 of the generator) |
| +0x10 | `DWORD` | m_extraAttribs | 0 at construction (guess: attributes added by color sources; the vertex builder request ORs it into the `want` set) |
| +0x14 | `BYTE` | m_hasAA | 1 after `Set_AAColorSource`; `ChooseVertexBuilder` then requests `format = 8` (diffuse) |
| +0x18 | `CHwPipeline*` | m_pPipeline | the pipeline the items go to (constructor argument; the code reads it at `+24`) |
| +0x20 | `DWORD` | m_stage | 1 at construction (guess: stage counter) |
| +0x24 | `DWORD` | m_colorIndex | -1 at construction (guess) |
| +0x28 | `DWORD` | m_lastConstIndex | -1 (guess: index of the item that last received a constant alpha) |
| +0x2C | `DWORD` | m_firstItem | -1 (guess: first item index owned by this builder; compared with the pipeline item count) |
| +0x30 | `DWORD` | m_mergeIndex | -1 (guess: item index updated by `TryToMultiplyConstantAlphaToExistingStage`) |
| +0x34 | `DWORD` | m_aaIndex | -1 = no AA location yet (`CheckForBlendAlreadyPresentAtAALocation` tests this) |

## Vtable
`0x7FF4E17DB68`: +0x00, +0x08, +0x10 `_purecall`; +0x18 `Set_BumpMap(CHwTexturedColorSource*)` (`0x7FF4E15D3F0`); +0x20 `Mul_AlphaMask(CHwTexturedColorSource*)` (`0x7FF4E15D414`); +0x28, +0x30 `_purecall`. Other virtual calls the code makes:
- `this->vtbl+0x10` (pure here, implemented by the subclass): called with a `CHwConstantAlphaScalableColorSource*` or a constant source to **add an item** to the pipeline (named `AddColorSource`, guess).
- `this->vtbl+0x20` (`Mul_AlphaMask`) and `this->vtbl+0x30` (pure here, `Mul_BlendColors` target, called with a `CHwColorComponentSource*`): the multiply/blend operation insertion (subclass).

## Methods

### 0x7FF4E0BB89C `InitializePipelineMembers(MilCompositingMode::Enum mode, IGeometryGenerator const *gen)` (protected)
`m_kind = (mode == 6 || mode == 7) ? 6 : 1`. Calls `gen->GetPerVertexDataType(&m_attribs)` (the return value is the result). Then `m_missing = ~m_attribs & 0xF0B` (stored at builder+0x38? the code writes `a1[14]` which is `+0x38`). Mask `0xF0B` = XY(1), Z(2), Diffuse(8), UV0..UV3 (0x100..0x800). The result is the set of vertex attributes that the batch still lacks.

### 0x7FF4E0BB8F4 `SendPipelineOperations(IHwPrimaryColorSource *src, IMILEffectList const *fx, CHwBrushContext const *brush, IGeometryGenerator *geo)` (protected)
1. `hr = src->vtbl[+0x00](src, this)` (`SendOperations`, error 141).
2. If `fx != NULL`: `hr = ProcessEffectList(fx, brush)` (error 146).
3. `hr = geo->vtbl[+0x10](geo, this)` (`SendGeometryModifiers`, error 149).
4. `hr = CFillTessellator::SendGeometryModifiers(this)` (error 152). (This is a static helper of `CFillTessellator`, group 7/CShape; it is called with the builder as argument.)
Returns the first failure.

### 0x7FF4E0BD68C `SetupVertexBuilder(CHwVertexBuffer::Builder **out)` (protected)
1. `hr = ChooseVertexBuilder(out)` (error 826 on failure).
2. `v6 = *out`; `pipe = m_pPipeline`; if `m_attribs & 0x100` (texture 0 present, bit set in the request) then `v6 = NULL` (the items are sent without the builder).
3. If `m_firstItem`-style flag `+0x20 != 0` (the code's `this+32` = m_stage) and the pipeline has items: for each item `k` with a source `s` (object at `item+8`) and `item+0x30 != 0`: `hr = s->vtbl[+0x38](s, v6)` (`SendVertexMapping(builder, MVFA)`, error 858 on failure). Note: the code tests `item+0x30` for this loop.
4. Otherwise (the other loop): for each item with a source, `hr = s->vtbl[+0x38](s, v6, item.m_vertexFormat)` (error 847).
5. After the loop: `hr = (*out)->vtbl[+0x50](*out)` (`FinalizeMappings`, error 864).
6. On any failure: `DoStackCapture`, release `*out` (vtbl +0x28, arg 1), `*out = NULL`.

### 0x7FF4E0BFFC0 `ChooseVertexBuilder(CHwVertexBuffer::Builder **out)` (protected)
`hr = CHwVertexBuffer::Builder::Create(source = m_attribs, want = m_attribs | m_extraAttribs, format = (m_hasAA ? 8 : 0), pipeline = m_pPipeline, device = pipe->+16, dispenser = pipe+56, out)`. Error 0x246 (582) on failure. The factory picks V2 or V8 (see CHwTVertexBuffer.md).

### 0x7FF4E0C0CCC `CHwPipelineBuilder(CHwPipeline *pipe, HwPipeline::Type type)`
Sets the vptr, `m_pPipeline = pipe` (the constructor writes the second argument; the type argument is not stored here), `m_stage = 1`, `m_extraAttribs = 0`, `m_hasAA = 0`, and -1 in `m_kind`, `m_colorIndex`, `m_lastConstIndex`, `m_firstItem`, `m_mergeIndex`, `m_aaIndex`.

### 0x7FF4E0D4C40 `Mul_BlendColors(CHwColorComponentSource *c)` (protected)
`hr = this->vtbl[+0x30](this, c)` (the subclass operation). Error 0x384 (900).

### 0x7FF4E0D7B34 `ProcessEffectList(IMILEffectList const *fx, CHwBrushContext const *brush)` (protected)
1. `count = fx->vtbl[+0x30](fx)` (`GetCount`, error 284). If `count == 0` nothing to do (the loop still runs for count > 0 only).
2. For `i` in `0..count-1`: `fx->vtbl[+0x38](fx, i, &clsid)` (`GetEffectClsid`, error 294), `fx->vtbl[+0x40](fx, i, &inputCount)` (error 295), `fx->vtbl[+0x50](fx, i, &paramCount)` (error 296).
3. Dispatch on the CLSID:
   - `CLSID_MILEffectAlphaScale` -> `ProcessAlphaScaleEffect(fx, i, inputCount, paramCount)` (error 303);
   - else `CLSID_MILEffectAlphaMask` -> `ProcessAlphaMaskEffect(brush, fx, i, inputCount, paramCount)` (error 311);
   - else `CLSID_MILEffectColorTransform` -> `ProcessColorTransformEffect(fx, i, inputCount, paramCount)` (error 318);
   - else error `0x88982F81` (`-2003292287`, unsupported effect; line 322).
   (The `ProcessAlphaScaleEffect` etc. parameters are passed through as shown; the decompiler drops some arguments.)

### 0x7FF4E0D7C68 `ProcessAlphaScaleEffect(fx, index, inputCount, paramCount)` (protected)
Requires `inputCount == 4` (line 363) and `paramCount == 0` (line 368). Reads one float parameter at `fx->vtbl[+0x48](fx, index, 4, &alpha)` (error 371). Requires `0 <= alpha <= 1` (line 375, error `0x88982F81`). Creates `CHwConstantAlphaScalableColorSource::Create(device, alpha, NULL, dispenser, &src)` (error 384), then `this->vtbl[+0x10](this, src)` (add item; error 386). Releases `src`.

### 0x7FF4E0D7FF0 `TryToMultiplyConstantAlphaToExistingStage(CHwConstantAlphaColorSource const *a)` (protected) -> bool
Only when the alpha `a->+40 (float) != 1.0`. Uses the pipeline items from the last one backwards: finds the highest-index item whose source has `GetSourceType()` bit 0 set (`vtbl +0x18` returns a value with bit 0 = "is a constant color", guess), and replaces that item's source with `CHwConstantAlphaScalableColorSource::Create(device, alpha, oldSrc, dispenser, &new)`. On success it releases the old source and the temporary, sets the merge index (`m_mergeIndex`), and returns true. Returns false when no item qualifies, or `Create` fails (error 0x2C4 = 708).

### 0x7FF4E15D3F0 `Set_BumpMap(CHwTexturedColorSource *)` (E_NOTIMPL stub)
`DoStackCapture(0x80004001 (E_NOTIMPL), 186)`; returns `0x80004001`. Not implemented in the base; no bump-map pipeline in this binary build (guess: bump is unused).

### 0x7FF4E15D414 `Mul_AlphaMask(CHwTexturedColorSource *)` (E_NOTIMPL stub)
`DoStackCapture(0x80004001, 212)`; returns `0x80004001`.

### 0x7FF4E15D438 `ProcessAlphaMaskEffect(brush, fx, index, inputCount, paramCount)` (protected)
Requires `paramCount == 64` (`0x40`, line 437) and `inputCount == 1` (line 442). Reads a 64-byte parameter (a `MILMatrix`-like block) at `fx->vtbl[+0x48]` (line 445). Reads the input 0 bitmap: `fx->vtbl[+0x58](fx, index, 1, &input)` (line 447) and `QueryInterface(IID_IMILBitmapSource)` on it (line 450). Then `brush->GetRealizationBoundsAndTransforms(...)`, `CHwBitmapColorSource::CacheContextParameters(1, ...)` (group 7), and `CHwBitmapColorSource::DeriveFromBitmapAndContext(device, bitmap, ...)` producing a `CHwBitmapColorSource` (line 0x1DF on failure). Then `this->vtbl[+0x20]`... the new bitmap source is added (`this->vtbl[+0x20]`, error 481). The effect's alpha is taken from the bitmap; this is the only path that creates a bitmap color source from an effect.

### 0x7FF4E15D6A8 `ProcessColorTransformEffect(fx, index, inputCount, paramCount)` (protected)
Requires `inputCount == 100` (line 524) and `paramCount == 0` (line 529). Reads the 100-byte `MilColorTransform` at `fx->vtbl[+0x48](fx, index, 100, buf)` (line 532). `CHwSurfaceRenderTargetSharedData::GetHwColorTransform(shared = device+24, &buf, &src)` creates the `CHwColorTransformColorSource` (line 535). Adds it with `this->vtbl[+0x10](this, src)` (line 537).

### 0x7FF4E15D7A0 `CheckForBlendAlreadyPresentAtAALocation(bool *present)` (protected)
`*present = 0`. Literal logic: if the signed compare `m_aaIndex (+0x34) < m_firstItem (+0x2C)` holds, then: when `m_aaIndex == -1`, `*present = 1`; otherwise `DoStackCapture(0x80004005, 789)` and E_FAIL is returned. With the constructor defaults (both -1) the compare is false, so `*present` stays 0.

### 0x7FF4E15D7DC `Set_AAColorSource(CHwColorComponentSource *c)` (protected)
`present = 1` initially; `CheckForBlendAlreadyPresentAtAALocation(&present)` (on failure error 934). If `present == 0`: set `m_hasAA = 1` directly. If `present != 0`: call `Mul_BlendColors(c)` (`this->vtbl[+0x30]`); on success set `m_hasAA = 1` (error 938 on failure).

## Constants
- Mask `0xF0B` (missing attributes = `~attribs & 0xF0B`): XY 0x1, Z 0x2, Diffuse 0x8, UV0 0x100, UV1 0x200, UV2 0x400, UV3 0x800.
- Format passed to `Create`: `8` (diffuse) when `m_hasAA`, else `0`.
- CLSIDs (effect dispatch): `CLSID_MILEffectAlphaScale`, `CLSID_MILEffectAlphaMask`, `CLSID_MILEffectColorTransform` (names from the binary; their GUID bytes are in `.rdata` near the constructor calls).
- Error codes: `0x88982F81` (`-2003292287`, unsupported effect or parameter; WGX family, name unverified), `0x80004001` (E_NOTIMPL), `0x80004005` (E_FAIL, line 789).
- DoStackCapture lines: 141, 146, 149, 152, 186, 212, 284, 294, 295, 296, 303, 311, 318, 322, 363, 368, 371, 375, 384, 386, 437, 442, 445, 447, 450, 481, 524, 529, 532, 535, 537, 582, 708, 789, 826, 847, 858, 864, 900, 934, 938, 0x1DF.

## Relationships
- Called by the batch code of `CHwSurfaceRenderTarget` (group 5) and `CHwPipeline` owns the output.
- Calls: `IHwPrimaryColorSource::SendOperations` (group 7 sources), `IGeometryGenerator` (group 7/geometry), `CFillTessellator::SendGeometryModifiers`, `CHwConstantAlphaScalableColorSource::Create`, `CHwBitmapColorSource::DeriveFromBitmapAndContext`, `CHwSurfaceRenderTargetSharedData::GetHwColorTransform` (group 5), `CHwVertexBuffer::Builder::Create` (see CHwTVertexBuffer.md).
- Subclass: `CHwShaderPipelineBuilder` (group 6, `CHwShaderPipelineBuilder.md`) implements `Set_Constant` (+0x00) and `Set_Texture` (+0x08) and the pure slots.

## Open questions
1. **Object size and allocation**: the builder is constructed on the caller's stack or inside a larger object; find the caller and the size.
2. **Pure slots +0x10 (add item) and +0x30 (blend)** are implemented by `CHwShaderPipelineBuilder`. Confirm the names and argument types from that class.
3. **Fields +0x20 .. +0x34**: the guesses above come from the ctor and from `TryToMultiply`/`CheckForBlend`; verify with the `.asm` of `TryToMultiplyConstantAlphaToExistingStage` (`0x7FF4E0D7FF0`).
4. **`ProcessAlphaMaskEffect`** parameter count (64) and its matrix layout: the `DeriveFromBitmapAndContext` arguments are only partly reconstructed.
5. **`Set_BumpMap` and `Mul_AlphaMask` are E_NOTIMPL in the base**; check whether `CHwShaderPipelineBuilder` overrides them (if not, bump and alpha-mask textured sources always fail).

## Re-implementation (layer 7b)
`src/CHwPipelineBuilder.h/.cpp` · tests: Pipeline_*Fill (through `CHwShaderPipelineBuilder`).

- 0x40 bytes: multiply type +0x08 (`HwPipelineMultiplyType`: premultiplied 1, non-premultiplied 6), input vertex format +0x0C, generated format +0x10, anti-aliasing used +0x14, the pipeline +0x18, shader-items flag +0x20, current sampler +0x24, current stage +0x28, the alpha-multiply item +0x2C, the last alpha-scalable item +0x30, the item the anti-aliasing piggybacks on +0x34, available attributes +0x38.
- `TryToMultiplyConstantAlphaToExistingStage` uses signed comparisons of the item indices (-1 = none); the effect list is walked by CLSID (`{00000520/521/522-A8F2-4877-BA0A-FD2B6645FB94}`: alpha scale, alpha mask, colour transform).
- The slot `SendLighting` (name (guess)) is folded with the `S_OK` function.

The field comments and `static_assert`s in the header are verified against the binary; where the sections above disagree with them, the code is right.
