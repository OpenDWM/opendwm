# CHwFilterEffectShaders

**OpenDWM** (not in the original; `../../docs/dcomp-plan.md` D7d; the design: `FilterEffects.md`). **Base:**
`CMILRefCountBase` · made by `CD3DDeviceLevel1::GetFilterEffectShaders` on the first effect drawn on a device, held by
the device (`m_pFilterEffectShaders` +0x1670) until its destructor. Source: `src/CHwFilterEffectShaders.{h,cpp}`, the
shaders `src/shaders/FilterEffects.hlsl`.

## Purpose
The filter effects' Direct3D 10 objects on one device, and the draw of one pass (`FilterEffectPass`) with them.

## Fields
- `m_pDevice`: the device (no reference: it owns this object).
- `m_pVertexShader` (`VSQuad`: a position in clip space, passed through) and `m_pInputLayout` (`POSITION`, R32G32_FLOAT).
- `m_rgpPixelShaders[FilterEffectShader::Count]`: `PSSample`, `PSColorMatrix`, `PSBrightness`, `PSTableTransfer`,
  `PSBlur`, `PSFlood`, `PSTurbulence`, `PSArithmetic`, `PSBlend` (shader model 4: feature level 10.0 or above).
- `m_rgpBlendStates[13]`: a blend state per `D2D1_COMPOSITE_MODE`, its documentation's equations (the shader's output
  the source, the target's pixel the destination): source over (ONE, INV_SRC_ALPHA), destination over (INV_DEST_ALPHA,
  ONE), source in (DEST_ALPHA, ZERO), destination in (ZERO, SRC_ALPHA), source out (INV_DEST_ALPHA, ZERO), destination
  out (ZERO, INV_SRC_ALPHA), source atop (DEST_ALPHA, INV_SRC_ALPHA), destination atop (INV_DEST_ALPHA, SRC_ALPHA), xor
  (INV_DEST_ALPHA, INV_SRC_ALPHA), plus (ONE, ONE), source copy and bounded source copy (ONE, ZERO), mask invert
  (INV_DEST_COLOR, INV_SRC_ALPHA; its alpha ZERO, ONE: kept). Every other pass draws with source copy.
- `m_rgpSamplers[2]`: nearest and bilinear, both clamped (`s0`, `s1`).
- `m_pConstants` (`b1`, `FilterEffectConstants`, 432 bytes) and `m_pTable` (`b2`, 4096 float4s, 64 KB, D3D10's most).

## Methods
- `Create` (42201-42202), `Init` (42211-42218): the objects above; any failure fails the effect (a feature level 9
  device has no shader model 4: its effects draw nothing).
- `Draw(pass, constants, rgpInputs, cxTarget, cyTarget)` (42221-42222): into the device's current target (the caller's
  `SetAsRenderTarget`): the scissor to the pass's rectangle (nothing when it is empty), the constants and the table
  (whole buffers: D3D10 updates a constant buffer whole), the input layout, shaders, samplers and blend state through
  the state manager (`CHwRenderStateManager`'s Force setters, only for a change, so that the Windows 7 pipeline's next
  draw sets what it needs again), the inputs at `t0` and `t1`, a quad over the pass's rectangle in clip space
  (`DrawPrimitiveUP`, a triangle strip), then the inputs unbound (an input may be the next pass's target). The constant
  buffers sit at slots 1 and 2, which the Windows 7 pipeline does not use.

## Relationships
`CD3DDeviceLevel1` (owner), `CHwSurfaceRenderTarget::DrawFilterEffectPass` (its caller), `CHwRenderStateManager`
(cached state), the build's fxc step (`src/CMakeLists.txt`: `shaders/FilterEffects.hlsl` into `g_rgb<entry>[]` headers).
