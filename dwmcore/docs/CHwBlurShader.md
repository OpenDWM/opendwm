# CHwBlurShader

**Base:** `CHwShader` (secondary base at +0x10) and `CMILRefCountBase` (primary, +0x00) · **Implements:** `CMILRefCountBase`, `CHwShader` (vtables `CHwBlurShader::vftable{for CMILRefCountBase}` at `0x7FF4E1763B8`, `{for CHwShader}` at `0x7FF4E1763D0`) · **Size:** 128 bytes (0x80, `WPF::g_pProcessHeap->Alloc(128)` in `Create`)
**Source:** `export/classes/CHwBlurShader.c` (10 functions, 302 lines)

## Purpose
`CHwBlurShader` is the **shader for the blur effect** (the glass blur behind the window frames, the "blur behind" of the composition). It is a two-stage shader: the first stage blurs the dirty rectangles of the source surface into an intermediate texture (`BlurFirstStageIntoIntermediate`, which calls `CBlurEffect` with a separable Gaussian built by `CHw1DConvolutionFilterSampleCalculator`), and the second stage draws the blurred result through its single pass (`SetupPassVirtual` binds the blurred texture as stage 0 and the blur effect prepares the draw). The geometry of the draw is built with a vertex buffer builder that asks for texture coordinates UV0..UV7 (format `0xFF03`).

## Field layout (byte offsets; the object has two bases)
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | vptr | | `CHwBlurShader::vftable{for CMILRefCountBase}`; refcount at +0x08 |
| +0x10 | vptr | | `CHwBlurShader::vftable{for CHwShader}` (the `CHwShader` base starts here) |
| +0x18 | `CD3DDeviceLevel1*` | m_device | the `CHwShader` device field (`CHwShader+8`) |
| +0x20 | `DWORD` | m_passCount | `CHwShader` pass count, set to 1 by the constructor (`CHwShader+0x10`) |
| +0x28 | `DynArray<0>` (8-byte elements) | m_passes | data at +0x28, capacity at +0x3C, count at +0x40 (`CHwShader+0x18` view) |
| +0x50 | `CBlurEffect*` | m_blurEffect | created by `Init` (`CBlurEffect::Create(device, &out)`); released in the destructor |
| +0x48 | `CHwBlurShader` state | (rect state) | `Begin` copies a 16-byte rectangle to +0x48 (`a1+72`, the base-relative offset of the `CHwShader` subobject) |

Note: the `CHwShader` subobject is at +0x10, so `CHwShader` members at +0x08, +0x10, +0x18, +0x20 map to +0x18, +0x20, +0x28, +0x30 of the blur object. The field table uses the blur object's own offsets; the blur effect is at `CHwShader+0x40` = +0x50.

## Vtable
Primary `CHwBlurShader::vftable{for CMILRefCountBase}` (`0x7FF4E1763B8`): `AddRef`, `Release` (thunk to `CMILRefCountBase::Release`, `0x7FF4E0B11AC`), destructor (`0x7FF4E1185A0`). Secondary `CHwBlurShader::vftable{for CHwShader}` (`0x7FF4E1763D0`): overrides `SetupPassVirtual` (`0x7FF4E0CAAC0`) and `CreateCompatibleVertexBufferBuilder` (`0x7FF4E0CAB8C`, slot +0x10 of the `CHwShader` table, see `CHwShader.md`).

## Methods

### Begin(CHwSurfaceRenderTarget *rt, uint, const RECT *clip) `0x7FF4E0C9B2C`
Stores the 16-byte clip rectangle in the blur object (+0x48) and returns 0.

### SetupPassVirtual(IGeometryGenerator *geo, CHwPipeline *pipe, VertexType *vt, uint flags) `0x7FF4E0CAAC0`
1. `CBlurEffect::GetBlurredResult(m_blurEffect, &tex)` (the blurred `CD3DTexture`).
2. `CD3DDeviceLevel1::SetTexture(device, 0, tex)` binds it as texture stage 0 (line 0x230 on failure).
3. `CBlurEffect::SetupToBlurFromBuffer(m_blurEffect)`: prepares the draw.
4. Releases `tex`.

### CreateCompatibleVertexBufferBuilder(ulong source, MilVertexFormatAttribute format, CBufferDispenser *disp, CHwVertexBuffer::Builder **out) `0x7FF4E0CAB8C`
`CHwVertexBuffer::Builder::Create(source, want = 0xFF03, format, pipeline = 0, device, disp, out)` (line 614 on failure): the blur geometry needs XY, Z and UV0..UV7 (`0xFF03` = `0x1 | 0x2 | 0xFF00`; no diffuse). Then `CBlurEffect::SetupVertexBuffer(m_blurEffect, &transform (the 24-byte matrix at +0x58), builder)` (line 617 on failure).

### BlurFirstStageIntoIntermediate(DXGI_FORMAT format, ColorSpace cs, const RECT &bounds, CCapturedGlassColorizationParameters *colour, CHwDestinationTexture *src, CHwSurfaceRenderTarget *rt) `0x7FF4E0CAD00`
1. Gets the source SRV (`src->+152`) and the inflation radius `r = ceil(6.8999996f) = 7` (`0x40DCCCCC`).
2. Copies 24 bytes of the source's transform (`src+24`) to the blur object (+0x68, the transform for the blur).
3. `CHwSurfaceRenderTarget::GetSize(rt, &size)` (line 681); `SetupBuffers(format, cs, w, h)` → `CBlurEffect::SetupBlurBuffer` (line 686 / 0x339 on failure).
4. `CBlurEffect::SetupInitialState(m_blurEffect, CCommonRegistryData::m_flBlurSigma (the Gaussian sigma), colour, srv)` (line 690).
5. For each of the four dirty rectangles `i = 0..3` (`bounds[i]`, skipped unless `right > left` and `bottom > top`): transform the device-space bounds to inflated device space by `r` (`TransformDeviceSpaceBoundsToInflatedDeviceSpaceBounds`), to texture space (`TransformDeviceSpaceBoundsToTextureSpaceBounds`), then to texture coordinates (`TransformDeviceSpaceToTextureCoordinates`), and add the rectangle to the blur (`CBlurEffect::AddRectForBlur`).
6. `CBlurEffect::BlurRectsIntoBuffer(m_blurEffect)` (line 721 on failure): runs the two separable passes (horizontal then vertical) through the Gaussian kernel of `CHw1DConvolutionFilterSampleCalculator` (see that doc).

### Create(CD3DDeviceLevel1 *dev, CHwBlurShader **out) `0x7FF4E1056B0`
Allocates 128 bytes (line 0x2F4 on `E_OUTOFMEMORY`), constructs, `Init()` (line 0x2F8 on failure).

### CHwBlurShader(CD3DDeviceLevel1 *dev) `0x7FF4E105060`
Sets the `CMILRefCountBase` vptr at +0x00, constructs the `CHwShader` subobject at +0x10 with `dev`, `m_blurEffect = 0`, `m_passCount = 1`, and sets the `CHwShader` vptr at +0x10.

### Init() `0x7FF4E105740`
Appends one pass entry (8 bytes, `DynArrayImpl<0>::AddMultipleAndSet`; errors 176, 187; line 0x316 on failure); then `CBlurEffect::Create(device, &m_blurEffect)` (line 0x318 on failure).

### ~CHwBlurShader() `0x7FF4E1185A0`
Resets the vptrs, releases `m_blurEffect` (vtbl +0x08), destroys the pass array, `~CMILRefCountBase`.

## Constants
- Blur inflation radius `r = 7` (`ceil(6.8999996f)`, float `0x40DCCCCC`).
- Vertex format `0xFF03` (XY, Z, UV0..UV7).
- Registry: `CCommonRegistryData::m_flBlurSigma` (Gaussian sigma).
- DoStackCapture lines: 560 (`0x230`, `SetTexture` in `SetupPassVirtual`), 614, 617, 681, 686, 690, 721, 756 (`0x2F4`, `Create` allocation), 760 (`0x2F8`, `Create` init), 790 (`0x316`, `Init` pass append), 792 (`0x318`, `CBlurEffect::Create`), 825 (`0x339`, `SetupBlurBuffer`).

## Relationships
- Derives from `CHwShader` (`CHwShader.md`). Uses `CBlurEffect` (group 7), `CHw1DConvolutionFilterSampleCalculator` (`CHw1DConvolutionFilterSampleCalculator.md`), `CHwVertexBuffer::Builder` (`CHwVertexBuffer.md`), `CHwDestinationTexture` (`CHwDestinationTexture.md`), `CD3DDeviceLevel1::SetTexture`, `CCommonRegistryData`.
- Created by the render-target blur code (group 5, `CHwSurfaceRenderTarget::BlurShapes` and the glass effect).

## Open questions
1. The field offsets of the blur object relative to its `CHwShader` subobject: the code passes `this+16` as the `CHwShader` `this`, so `CHwShader+8` (device) is at blur +0x18. Verify the `DynArray` offsets (+0x28 data, +0x40 count) against the asm of `Init`.
2. The blur sigma: `CCommonRegistryData::m_flBlurSigma` default value (not read here).
3. `BlurFirstStageIntoIntermediate` loops over four rectangles: confirm the rectangle array (a `CCapturedGlassColorizationParameters`-related structure, 4 x 16 bytes) and its owner.

## Re-implementation (layer 7b)
`src/CHwBlurShader.h/.cpp` · tests: Blur_Pieces, Blur_Gaussian (also run with the original's `CHwBlurShader` on a second WARP device: identical pixels).

- 0x80 bytes: `CMILRefCountBase` at +0x00, `CHwShader` at +0x10, the `CBlurEffect` +0x50, the rectangle from `Begin` +0x58 (not read), the device-to-buffer matrix +0x68.
- `BlurParameters` (0x30, built by the render target): the source `CD3DSurface` (its shader-resource view is sampled; its size sizes the buffer), the source's origin +0x08 and texel size +0x10, the device-to-accumulation-texture matrix +0x18.
- `BlurFirstStageIntoIntermediate`: each non-empty one of the 4 rectangles is inflated by ceil(6.9) = 7 within the target (`CHwDestinationTexture` helpers) and added to the effect; then the horizontal pass. OpenDWM: with pieces (at most `c_cMaxPieces` = 8, from `CHwSurfaceRenderTarget::GetBlurPieces`) only their surroundings are blurred: each inflated by the radius 7 and one texel more, against rounding. The second pass is `DrawHwVertexBuffer`: an XYZDUV8 builder whose 8 coordinate sets the effect sets (`CreateCompatibleVertexBufferBuilder`), the accumulation texture as texture 0 and the second pixel shader (`SetupPassVirtual`). `End` is `S_OK`, the +0x30 slot false.

The field comments and `static_assert`s in the header are verified against the binary; where the sections above disagree with them, the code is right.
