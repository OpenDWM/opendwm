# CD3DRenderState

**Base:** none · **Implements:** none · **Size:** 16 bytes (embedded in `CD3DDeviceLevel1` at +0x0F98)
**Source:** `export/classes/CD3DRenderState.c` (8 functions, 174 lines)

## Purpose
`CD3DRenderState` is the small holder that the device embeds to own the **hardware render-state manager** (`CHwRenderStateManager`, `CHwRenderStateManager.md`) and to run the few **state presets** that the text and ClearType paths need: switch to the text pixel and vertex shaders, set the gamma constants, select the text blend state, and bind the text sampler. It is created as part of `CD3DDeviceLevel1`'s constructor, initialised by `CD3DDeviceLevel1::Init` (which creates the manager), and destroyed with the device.

## Field layout
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | `CHwRenderStateManager*` | m_pRSM | created by `CHwRenderStateManager::Create`; released in the destructor |
| +0x08 | `CD3DDeviceLevel1*` | m_pDevice | set by `Init` (`this[1] = device`). The state presets read the device's shared-state arrays through it |

The device reads the manager as `*(dev+0x0F98)` (the `+0x0F98` object is this class; its first word is the manager).

## Methods

### CD3DRenderState() `0x7FF4E104410`
Zeroes the first QWORD (the manager pointer).

### ~CD3DRenderState() `0x7FF4E117870`
Releases the manager (vtbl +0x08) and nulls the pointer.

### Init(CD3DDeviceLevel1 *dev, ID3D10Device *d3d) `0x7FF4E104BE4`
`m_pDevice = dev`. Maximum texture-stage count `n = min(8, dev+0x11E4 (DWORD 1145))`; `CHwRenderStateManager::Create(d3d, n, dev+0x11E0 (DWORD 1144), &m_pRSM)` (the second value is the device's tier/feature flag). Failure: `DoStackCapture(hr, 546)`.

### SetAlphaBlendMode(int mode, const D3DCOLORVALUE *color) `0x7FF4E0BB568`
Blend state for `mode` is `device+0xAC0 + 8*mode` (the `CD3DDeviceLevel1` shared blend-state array, see `CHwSurfaceRenderTargetSharedData`). If the manager's current blend state (`rsm+0xB0`) differs, or the blend-factor colour (`rsm+0xB8`/`+0xC0`, whether present and its four floats) differs from `color`, call `rsm->ForceSetBlendState(state, color)`.

### SetConstantRegisters(D3DCOLORVALUE *c, const DisplaySettings *ds) `0x7FF4E0D53DC`
Builds the ClearType gamma constant (pixel-shader `c0`): `v = (r + 2g + b) / 4` (a luma-like average, `0.25 * (r + 2g + b)`); `gamma index k = ds[8]` (DWORD at +0x20 of the display settings); the constant is `{a, 1.0, v*G[2k] + G[2k+1], v*G[2k+2] + G[2k+3]}` where `G` is `CGammaHandler::sc_gammaRatios` (pairs of floats per gamma table row, see `CGammaHandler.md`). Calls `rsm->SetPixelShaderConstantF(0, c, 1)`.

### SetRenderState_ClearTypeText(D3DCOLORVALUE *c, const DisplaySettings *ds) `0x7FF4E0D61D8`
ClearType text preset:
1. Pixel shader = `device+0x1C0` (shared-state ClearType PS, `device+448`) if different from the manager's current PS (`rsm+0x30`): `ForceSetPixelShader`.
2. Vertex shader = `device+0x58` (shared-state text VS) if different (`rsm+0x28`): `ForceSetVertexShader`.
3. `SetConstantRegisters(c, ds)`.
4. `SetAlphaBlendMode(2, c)` (blend mode 2 = the text blend).
5. Sampler: the single state at `device+0xB30` (`*(device+2864)`) is bound through `ForceSetPSSamplers` when the manager's sampler state (`rsm+0x68`, count `rsm+0x68 == 1`, and `rsm+0x70` the array) differs.

### SetClearTypeOffsets(float x, float y) `0x7FF4E0D65B8`
Pixel-shader constant `c1 = (x, y, 0, 0)` via `SetPixelShaderConstantF(1, ...)`. (The ClearType sub-pixel offsets.)

### SetRenderState_Text(D3DCOLORVALUE *c, const DisplaySettings *ds) `0x7FF4E11BAF4`
Same as the ClearType preset but with the grayscale text pixel shader `device+0x1D8` (`*(device+472)`) instead of the ClearType shader; vertex shader, constants, blend mode 2 and the sampler are bound as above.

## Constants
- Blend mode 2 = text blend. Shared-state offsets (device-relative): blend states `+0xAC0`, sampler `+0xB40`, text PS `+0x1D8`, ClearType PS `+0x1C0`, VS `+0x58`. (Derived from `CHwSurfaceRenderTargetSharedData::InitStateObjects`: blend `shared+0xA8+8i`, samplers `shared+0xB8+8i`, shaders in `shared+0x40..`.)
- Gamma table `CGammaHandler::sc_gammaRatios`.
- DoStackCapture line 546 (manager creation).

## Relationships
- Owned by `CD3DDeviceLevel1` (+0x0F98). Uses `CHwRenderStateManager` (`ForceSetBlendState`, `ForceSetPixelShader`, `ForceSetVertexShader`, `ForceSetPSSamplers`, `SetPixelShaderConstantF`) and `CHwSurfaceRenderTargetSharedData` (the shared-state arrays, device+24).
- `CGammaHandler` (`sc_gammaRatios`).

## Open questions
1. The `DisplaySettings` index field used for the gamma row (`ds+0x20`) and the `CGammaHandler` table layout were read from the code only; confirm with `CDisplay.md`/`CGammaHandler.md`.
2. The shared-state offsets above are derived from the device-relative offsets used here (`device+448`, `+472`, `+2864`); confirm against `CHwSurfaceRenderTargetSharedData` when that doc is reviewed.

## Re-implementation (layer 7a)
`src/CD3DRenderState.h/.cpp` · tests: Device_WarpInit.

The field comments and `static_assert`s in `src/CD3DRenderState.h` are verified against the binary (the differential tests run the original's functions on our objects); where the sections above disagree with them, the code is right.

- 0x1F0 bytes, of which 0x1E0 are not used by the binary; the text presets: vertex shader 2, pixel shader 4 (grey-scale text) or 1 (ClearType), sampler 4.
