# CHwConstantAlphaColorSource
**Base:** `CHwConstantColorSource` (whole base object) · **Implements:** as the base (virtual protocol: `GetColor`, `SendShaderData`, ...) · **Size:** 0x30 bytes (base + alpha at +0x28, shader register at +0x2C)
**Source:** export/classes/CHwConstantAlphaColorSource.c (5 functions)

## Purpose
A constant colour source that supplies **white with a constant alpha**: RGB = (1, 1, 1), A = the value given at construction. It is used for the opacity of a draw (e.g., a constant-alpha multiply on a bitmap or a brush), so the shader only needs the alpha as a constant.

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00..+0x27 | | (CHwConstantColorSource) | see `CHwConstantColorSource.md` (m_pChild at +0x18, m_shaderReg at +0x20) |
| +0x28 | `float` | m_alpha | constant alpha (ctor argument). Overlaps the base colour block; this subclass never uses the base colour. |
| +0x2C | `int` | m_shaderReg | shader register for the colour constant; -1 = not bound (ctor, `ResetForPipelineReuse`). |

## Vtable
`CHwConstantAlphaColorSource::vftable` (overrides `GetColor` (slot 12) and `SendShaderData`, `ResetForPipelineReuse`, dtor; the rest is inherited).

## Methods
### 0x7FF4E0D7E08 `CHwConstantAlphaColorSource::CHwConstantAlphaColorSource(CD3DDeviceLevel1 *device, float alpha)` (ctor)
`CHwConstantColorSource::CHwConstantColorSource(this, device)`; `m_shaderReg = -1` (+0x2C); `m_alpha = alpha` (+0x28); `vptr = CHwConstantAlphaColorSource::vftable`.

### 0x7FF4E0D7E74 `void GetColor(D3DCOLORVALUE *c)`
`c = { 1.0, 1.0, 1.0, m_alpha }`.

### 0x7FF4E15FB80 `HRESULT SendShaderData(CHwPipelineShader *shader, CHwSurfaceRenderTarget *rt)`
```
if (m_shaderReg != -1) {
    GetColor(&c)                        // vt[12]; the decompile passes a 6-float buffer, SetFloat4 reads the first four
    shader->SetFloat4(m_shaderReg, c)   // CHwPipelineShader::SetFloat4
}
return S_OK
```
(No premultiply and no colour-space conversion here, unlike the base `SendShaderData`.)

### 0x7FF4E0D77E0 `void ResetForPipelineReuse(void)`
`m_shaderReg = -1` (+0x2C).

### 0x7FF4E0D7B00 `CHwConstantAlphaColorSource::~CHwConstantAlphaColorSource(void)`
`vptr = CHwConstantAlphaColorSource::vftable; CHwConstantColorSource::~CHwConstantColorSource(this)`.

## Constants
None (the register sentinel -1).

## Relationships
- Derived from `CHwConstantColorSource`. Used as an opacity source by the HW pipeline (the callers are in the brush/bitmap-colour-source code of group 7: see `CHwBitmapColorSource.md` when written).

## Open questions
1. Which caller creates it with which alpha (search `CHwConstantAlphaColorSource::CHwConstantAlphaColorSource` in the other classes' pseudocode).

## Re-implementation (layer 7b)
See CHwConstantColorSource.md: 0x30 bytes, alpha +0x28, its register +0x2C.
