# CHwTexturedColorSource
**Base:** `CMILRefCountBase` (+0x00 vptr, +0x08 refcount) · **Implements:** `IHwPrimaryColorSource` contract (virtual: `SendShaderData`, `SendDeviceStates`, `SendVertexMapping`, `ResetForPipelineReuse`, `CalcTextureTransform`, `SetFilterMode`) · **Size:** at least 0x58 bytes (fields to +0x54; the derived `CHwBitmapColorSource` is 0x138 bytes)
**Source:** export/classes/CHwTexturedColorSource.c (13 functions)

## Purpose
The common base of the **texture-sampling colour sources** of the HW pipeline. It owns the sampler state (filter mode, address modes), the texture-coordinate transform (a 3x2 matrix in shader constants) and the shader slots that the pipeline fills. Derived: `CHwBitmapColorSource` (realized bitmap textures, `CHwBitmapColorSource.md`) and `CHwLinearGradientColorSource` (gradient textures, `CHwLinearGradientColorSource.md`). Its methods are the defaults; the derived class adds its texture and realization.

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | `void*` | vptr | `CHwTexturedColorSource::vftable` |
| +0x08 | `int` | m_cRef | `CMILRefCountBase` |
| +0x10 | `CD3DDeviceLevel1*` | m_pDevice | device (ctor argument) |
| +0x18 | `UINT` | m_filterCode | 1, 2 or 3 (see `SetFilterMode`); 0 in ctor |
| +0x1C | `UINT` | m_addressU | `D3D10_TEXTURE_ADDRESS_MODE` (0 in ctor; set by `SetWrapModes`) |
| +0x20 | `UINT` | m_addressV | `D3D10_TEXTURE_ADDRESS_MODE` (0 in ctor) |
| +0x24 | `BYTE` | m_skipCoords | set to 1 when `SendVertexMapping` is called with a NULL builder (`a2 == 0`) |
| +0x28 | `UINT` | m_matrixReg | shader register for the 3x2 coordinate matrix; -1 = unbound (ctor, `ResetForPipelineReuse`, `CalcTextureTransform`) |
| +0x2C | `UINT` | m_float4Reg | shader register for the 2-float offset/scale; -1 = unbound (ctor) |
| +0x30 | `float[2]` | m_offset | the 2-float vector sent with `SetFloat4` (set by `SetFilterMode` as `a3`); `+0x30`,`+0x34` |
| +0x38 | `MILMatrix3x2` (24 bytes) | m_texMatrix | texture-coordinate matrix (inverse of the bitmap-to-texture transform; computed by `CalcTextureTransform`) |
| +0x50 | `UINT` | m_reserved50 | 0 in ctor (derived-class use) |
| +0x54 | `BYTE` | m_flag54 | 1 in ctor (derived-class use; `CHwBitmapColorSource` reads it through its own view) |

## Vtable
`CHwTexturedColorSource::vftable` (the derived classes override `SendDeviceStates`, `SendVertexMapping`, `SendShaderData`, `Realize`, `IsValid`, ...). The base entries are the methods below.

## Methods
### 0x7FF4E0DD9CC `CHwTexturedColorSource::CHwTexturedColorSource(CD3DDeviceLevel1 *device)` (ctor)
`CMILRefCountBase::CMILRefCountBase(this)`; `m_pDevice = device`; `m_filterCode = 0`; `m_addressU = m_addressV = 0`; `m_matrixReg = m_float4Reg = -1`; `m_skipCoords = 0`; `m_reserved50 = 0`; `m_flag54 = 1`; `vptr = CHwTexturedColorSource::vftable`.

### 0x7FF4E0BB3A8 `ResetForPipelineReuse(void)`
`m_skipCoords = 0`; `m_matrixReg = -1`; `m_float4Reg = -1`.

### 0x7FF4E0BB81C `SetFilterMode(MilBitmapInterpolationMode mode, D2DVector2 const *offset)`
```
switch (mode):
    0 (nearest / default)      -> m_filterCode = 1
    4                          -> m_filterCode = 3
    5                          -> m_filterCode = device->+0x1218 (4632), a device-level setting
    otherwise                  -> m_filterCode = 2
m_float4Reg = -1
if (offset) m_offset = *offset (8 bytes)   else m_offset = (0, 0)
```
(The filter code is later mapped to a sampler state by `SendDeviceStates`.)

### 0x7FF4E0C470C `SetWrapModes(D3D10_TEXTURE_ADDRESS_MODE u, D3D10_TEXTURE_ADDRESS_MODE v)`
`m_addressU = u; m_addressV = v`.

### 0x7FF4E0C506C `ConvertWrapModeToTextureAddressModes(MilBitmapWrapMode mode, D3D10_TEXTURE_ADDRESS_MODE *u, D3D10_TEXTURE_ADDRESS_MODE *v)`
Only the value 0 is converted: `*u = *v = 3` (`D3D10_TEXTURE_ADDRESS_CLAMP`). Other wrap modes leave the outputs unchanged (the decompile has no other branch).
**OpenDWM** (`../../docs/dcomp-plan.md` D7c): every mode but `Border` is converted, each axis on its own: `Tile` wraps
both, `FlipX` mirrors across and wraps down, `FlipY` the reverse, `FlipXY` mirrors both, and OpenDWM's `ExtendXTileY`,
`ExtendXFlipY`, `TileXExtendY`, `FlipXExtendY` (DirectComposition's extend modes, which clamp one axis) clamp the first
named axis. Windows 7's brushes have no mode but `Extend` (`CMILBrushBitmap::SetWrapMode`), so its rendering is as before.

### 0x7FF4E0BD500 `SendDeviceStates(...)` (sampler selection)
```
addrMode = (m_filterCode != 1) ? 0x15 : 0          // the sampler family, from the filter
samplerIdx = GetSamplerModeType(addrMode, m_addressU, m_addressV)
state = device.samplerTable[samplerIdx]            // device + 0xB10 + 8*idx
if (device.currentPSSampler != state) CHwRenderStateManager::ForceSetPSSamplers(...)   // only when it changes
```
The sampler is set on the pixel shader stage; the texture itself is bound by the derived class (`CD3DDeviceLevel1::SetTexture`, see `CHwBitmapColorSource.md`).

### 0x7FF4E0BD4F4 `SendDeviceStates(a, b)` (2-argument overload)
Forwards to the 3-argument form (the decompile shows the same function with an extra argument).

### 0x7FF4E0BB850 `HRESULT SendShaderData(CHwPipelineShader *shader, CHwSurfaceRenderTarget *rt)`
```
if (m_matrixReg != -1) shader->SetMatrix3x2(m_matrixReg, &m_texMatrix)
if (m_float4Reg != -1) shader->SetFloat4(m_float4Reg, {m_offset.x, m_offset.y, 0, 0})
return S_OK
```

### 0x7FF4E0BFF28 `HRESULT SendVertexMapping(CHwVertexBuffer::Builder *b, MilVertexFormatAttribute attr)`
```
m_skipCoords = (b == NULL)
if (b) {
    hr = MVFAttrToCoordIndex(attr, &idx)              // DoStackCapture 155 (0x9B)
    hr = b->vt[8](b, idx, -1, &m_texMatrix)           // DoStackCapture 162 (0xA2) on failure
}
```
So a textured source contributes one texture-coordinate set (index `idx`) whose transform is the 3x2 matrix `m_texMatrix`.

### 0x7FF4E0BFF9C `HRESULT MVFAttrToCoordIndex(MilVertexFormatAttribute attr, UINT *idx)` (static)
Table of texture-coordinate attribute codes: `256 -> 0`, `512` or `768 -> 1`, `1024` or `1792 -> 2`, `2048` or `3840 -> 3`. Any other value: `E_FAIL`-style `0x88980xxx`-class error `-2147467263` (`0x80004001`, E_NOTIMPL) with `DoStackCapture` 116 (0x74).

### 0x7FF4E0C848C `HRESULT CalcTextureTransform(BitmapToXSpaceTransform const *xf, INT w, INT h)`
Computes the texture matrix as the inverse of the bitmap-to-space transform scaled by the texture size: `m_texMatrix = inverse( [xf0*w, xf1*w; xf4*h, xf5*h; xf12, xf13] )` (`MILMatrix3x2::SetInverse`). On success `m_matrixReg = -1` (sets "needs binding"); on a singular matrix `DoStackCapture` 313 (0x139) and returns `-2003304441` (`0x88980007`-class, name not verified).

## Constants
- `D3D10_TEXTURE_ADDRESS_CLAMP` = 3.
- Sampler family code `0x15` (for non-nearest filters) and `0` (nearest), see `SendDeviceStates`.
- Device offsets: sampler table `+0xB10` (2832), render-state manager `+0xF98` (3992), filter setting `+0x1218` (4632), the render-state of the current PS sampler `+0xF98+104/112`.
- Attribute codes 256, 512, 768, 1024, 1792, 2048, 3840 (texcoord attributes).
- `DoStackCapture` lines: 116 (0x74), 155 (0x9B), 162 (0xA2), 313 (0x139).

## Relationships
- Base of `CHwBitmapColorSource` (`CHwBitmapColorSource.md`), `CHwLinearGradientColorSource` (`CHwLinearGradientColorSource.md`), and used by `CHwTexturedColorSourceBrush` (`CHwTexturedColorSourceBrush.md`).
- Uses `CHwPipelineShader::SetMatrix3x2`, `SetFloat4`, `CHwVertexBuffer::Builder` (vt[8]), `CHwRenderStateManager::ForceSetPSSamplers`, `GetSamplerModeType`, `MILMatrix3x2::SetInverse`.

## Open questions
1. The `MVFAttrToCoordIndex` return codes (`-2147467263` on the default branch) and the exact `vt[8]` slot name of `CHwVertexBuffer::Builder` (confirm).
2. `+0x50` and `+0x54` are set by the ctor but not used in this file; their meaning belongs to the derived classes (check `CHwBitmapColorSource` and `CHwLinearGradientColorSource`).
3. The `SendDeviceStates` sampler-table index formula `GetSamplerModeType(...)` returns an index into the device table; the table layout is in `CD3DDeviceLevel1` (not in group 7).

## Re-implementation (layer 7b)
`src/CHwTexturedColorSource.h/.cpp`.

- 0x60 bytes: device +0x10, filter mode +0x18, address modes +0x1C/+0x20, no-vertex-mapping flag +0x24, the texture transform's registers +0x28, the super-sample step's register +0x2C, the step +0x30, the X-space-to-UV matrix +0x38, source modifications +0x50, premultiplied +0x54, colour space +0x58. Anisotropic filtering takes the device's tier; the sampler index comes from `GetSamplerModeType` (D3DHelpers).

The field comments and `static_assert`s in the header are verified against the binary; where the sections above disagree with them, the code is right.
