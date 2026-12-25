# CHwDiffuseShader

**Base:** `CHwFFShader` (and so `CHwShader`); primary vtable `CHwDiffuseShader::vftable{for CHwShader}` at `0x7FF4E17A680`, secondary `CHwDiffuseShader::vftable{for CMILRefCountBase}` at `0x7FF4E17F158` (+0x40) · **Implements:** `CMILRefCountBase` (the `AddRef`/`Release` thunks forward to the secondary base at +0x40) · **Size:** 104 bytes (0x68, `WPF::g_pProcessHeap->Alloc(104)` in `Create`)
**Source:** `export/classes/CHwDiffuseShader.c` (4 functions, 84 lines)

## Purpose
`CHwDiffuseShader` is the **solid/diffuse shader**: a fixed-function shader (see `CHwFFShader.md`) whose single pass feeds the brush's primary colour source straight into the pipeline, so the output is the brush colour with the effect list applied. It is the cheapest path for solid-colour and simple fills. Its `SetupPassVirtual` builds the pipeline for that pass by calling the pipeline's setup routine with the brush's colour source.

## Field layout
Inherits `CHwFFShader` (see `CHwFFShader.md`): device +0x08, pass count +0x10 (=1), pass array +0x18, secondary `CMILRefCountBase` at +0x40, brush at +0x50, effect list at +0x58, brush context at +0x60. The allocation is 104 bytes, so the object has 0x08 bytes beyond the fields used by the code (unused).

## Vtable
Primary `CHwDiffuseShader::vftable{for CHwShader}` (`0x7FF4E17A680`) overrides `SetupPass` (the `SetupPassVirtual` below). Secondary `CHwDiffuseShader::vftable{for CMILRefCountBase}` (`0x7FF4E17F158`) at +0x40.

## Methods

### SetupPassVirtual(IGeometryGenerator *geo, CHwPipeline *pipe, VertexType::Enum *vt, uint flags) `0x7FF4E0EA064`
1. `src = brush (m_brush at +0x50)`; the colour source argument is `src + 8` if `src` is non-null, else null (the brush's primary colour source at offset +8).
2. Calls a virtual of the pipeline `pipe` (vtable entry in `CHwPipeline`'s derived table, slot to be identified) with `(pipe, 0, geo, vt, src+8, m_effects (+0x58), m_context (+0x60), 0, 1)`.
Returns the hr of that call.

### AddRef() `0x7FF4E0EA0C0`, Release() `0x7FF4E0EA0D0`
Forward to `CMILRefCountBase::AddRef` / `Release` on the secondary base at `this+0x40`.

### Create(CD3DDeviceLevel1 *dev, CHwBrush *brush, IMILEffectList *effects, const CHwBrushContext &ctx, CHwDiffuseShader **out) `0x7FF4E0EB6B4`
`*out = 0`; allocate 104 bytes (line 180 on `E_OUTOFMEMORY` `0x8007000E`, line 0xB4); construct the `CHwFFShader` part, set both vptrs to the diffuse tables, `Init(brush, effects, ctx)` (`CHwFFShader::Init`, line 190 on failure). On success `*out` is the object (ownership to the caller).

## Relationships
- Derives from `CHwFFShader`; uses `CHwBrush` (its colour source at +8), `IMILEffectList`, `CHwBrushContext`, `IGeometryGenerator`, `CHwPipeline`.

## Open questions
1. The pipeline virtual called from `SetupPassVirtual` (`pipe` vtable slot at offset 0x..): identify it through `CHwPipeline`'s vtable (the `CHwPipeline` table in `vtables.txt` lists only slots 0..2) or through `CHwShaderPipelineBuilder` (group 6). Likely `CHwPipelineBuilder::SendPipelineOperations` entry through a wrapper.
2. The brush colour source at `brush+8`: confirm the `CHwBrush` layout (group 7 `CHwBrush.md` if written).

## Re-implementation (layer 7b)
`src/CHwDiffuseShader.h/.cpp`.

- `SetupPassVirtual` calls the pipeline's `InitializeForRendering(SourceOver, generator, vertex type, brush's primary source (brush + 8), effects, context, NULL, true)`. AddRef/Release are the `CMILRefCountBase` at +0x40 (adjustor thunks 0x7FF4E15D0B0/0x7FF4E15D0C0). `Begin` is `S_OK`, the +0x30 slot true.

The field comments and `static_assert`s in the header are verified against the binary; where the sections above disagree with them, the code is right.
