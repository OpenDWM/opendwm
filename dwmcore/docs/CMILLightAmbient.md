# CMILLightAmbient
**Base:** none (a vtable at +0x00) · **Size:** 0x18 bytes
**Source:** export/classes/CMILLightAmbient.c (2 functions); `/src/CMILLight.{h,cpp}`. Differential test:
`Diff_CMILLight`.

## Purpose
An ambient light: its colour in sRGB, sent to a pixel shader multiplied by the material colour.

## Field layout
| Offset | Type | Name |
|---|---|---|
| +0x00 | vptr | 0x7FF4E179C48 |
| +0x08 | `D3DCOLORVALUE` | m_color (sRGB) |

## Vtable
+0x00 `SendShaderData`, +0x08 an empty method (folded `retn`; name unknown).

## Methods
- 0x7FF4E0E9034 `Set(const D3DCOLORVALUE *)`: `m_color = Convert_MilColorF_scRGB_To_MilColorF_sRGB(c)`.
- 0x7FF4E171A9C `SendShaderData(shader, material, &reg) const`: `SetFloat4(reg, {c.r·m.r, m.g·c.g, m.b·c.b, m.a})`,
  `reg++`, S_OK. (`CHwPipelineShader::SetFloat4` is layer 8; stubbed.)

Callers: `CMilAmbientLightDuce` (layer 5) sets it and adds it to `CMILLightData`.
