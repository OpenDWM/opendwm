# CMILLightData
**Base:** none · **Size:** at least 0xBC bytes (embedded in `CContextState` at +0x1B8 and in `CDrawingContext` at
+0x260; the enclosing class fixes the size)
**Source:** export/classes/CMILLightData.c (2 functions); `/src/CMILLight.{h,cpp}`. Differential test: `Diff_CMILLight`.

## Purpose
The lighting state of a drawing context: the sum of the ambient lights and fields the 3-D code (layer 8 and later)
reads. Only the fields the two methods touch are known.

## Field layout (as written by Reset)
| Offset | Type | Value after Reset |
|---|---|---|
| +0x00, +0x01 | `bool` | false |
| +0x04 | `float` | 40.0 |
| +0x48..+0x50 | `float[3]` | 0 |
| +0x54 | `float` | -FLT_MAX |
| +0x60 | `D3DCOLORVALUE` m_ambient | (0, 0, 0, 1) |
| +0x88, +0xA8, +0xB0, +0xB4 | `UINT` | 0 |
| +0xB8 | `int` | -1 |

## Methods
- 0x7FF4E0C8DA8 `Reset(bool)`: the values above; the argument is not read in the binary.
- 0x7FF4E0E8FB0 `AddAmbientLight(const CMILLightAmbient *)`: adds the light's r, g, b to `m_ambient`.

## Open questions
1. The meaning of the other fields (layer 8: the 3-D lighting shaders).
