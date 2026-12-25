# CBlurEffect

**Base:** `CMILRefCountBase` (vptr +0x00, refcount +0x08) · **Implements:** none (D3D10 glass-blur helper; `CBlurEffect::vftable` @ 0x7FF4E175E10, slot 2 is the vector deleting destructor) · **Size:** 0xBD0 bytes (3024), from `CBlurEffect::Create` (`Alloc(3024)`, 0x7FF4E1057E0)
**Source:** export/classes/CBlurEffect.c (19 functions)

## Purpose
Two-pass separable Gaussian blur of the glass background on the GPU (Direct3D 10.1). It backs the blur of the hardware
render target (`BlurShapes`, reached from CDrawingContext::DrawGlass's blur path). It owns an accumulation texture
(`CD3DVidMemOnlyTexture` with a render-target surface), builds a vertex buffer of rectangles whose texture coordinates are
offset per Gaussian tap, computes the tap offsets and weights for the requested radius
(`CHw1DConvolutionFilterSampleCalculator`, at most 100 samples), and sends the weights to the pixel shader. The glass
colorization (blend colour and afterglow, CCapturedGlassColorizationParameters.md) is applied in the final pass. Created
once per hardware device (owned by CD3DDeviceLevel1, group 6); render thread only.

## Field layout (byte offsets, derived from the pseudocode's index units)
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | vptr | | `CBlurEffect::vftable` |
| +0x08 | uint32 | m_refCount | CMILRefCountBase |
| +0x10 | CD3DVidMemOnlyTexture* | m_bufferTexture | accumulation texture (`CD3DVidMemOnlyTexture::Create` into this+0x10) |
| +0x18 | CD3DSurface* | m_bufferSurface | level-0 render-target surface of m_bufferTexture (`CD3DTexture::GetD3DSurfaceLevel`) |
| +0x20 | object (AddRef'd) | m_sharedA | the device's object at device+0x48 (pseudocode `device[9]`) |
| +0x28 | object (AddRef'd) | m_sharedB | the device's object at device+0x1D0 (`device[58]`) |
| +0x30 | object (AddRef'd) | m_sharedC | the device's object at device+0x1E0 (`device[60]`) |
| +0x38 | CD3DDeviceLevel1* | m_device | set by Init (not AddRef'd) |
| +0x40 | mesh storage | m_vertices | accumulation vertex data, 20 bytes per vertex, 6 vertices per rectangle, 120 bytes per rectangle |
| 0x884 (2180) | uint32 | m_width | cached buffer width (SetupBlurBuffer) |
| 0x888 (2184) | uint32 | m_height | cached buffer height |
| 0x88C (2188) | uint32 | m_format | cached DXGI_FORMAT |
| 0x890 (2192) | uint32 | m_colourMode | read as ColorSpace by SetupBlurBuffer, and as the colour-pass selector (1 or 2) by SendSampleWeightsAndBlendColorToDevice (open question 1) |
| 0x894 .. 0x8A0 | CHw1DConvolutionFilterSampleCalculator (embedded) | m_samples | Gaussian tap calculator (ResetSamples, GetNextSamplePositionForWeightSetting, SetInputSampleWeight) |
| 0x7C0 (1984) | uint32 | m_sampleMode | selects the vertex layout used by SetupVertexBuffer |
| 0x8D0 (2196) | uint32 | m_sampleCount | tap count (+1 is passed to the weight sender) |
| 0xBC4 (3012) | uint32 | m_stateValid | sample state valid flag |
| 0xBC8 (3016) | float | m_sigma | radius used for the current samples |
| 0xBCC (3020) | uint32 | m_rectCount | rectangles added with AddRectForBlur |

Offsets 0x894..0xBC0 hold the sample calculator storage and the 8 weight/offset constant sets; the exact split is not
resolved in the pseudocode (open question 2).

## Methods
### 0x7FF4E1058B8 CBlurEffect() (protected)
CMILRefCountBase ctor; constructs the sample calculator; zeroes +0x10, +0x18, +0x20..+0x38; m_width, m_height, m_format, m_colourMode = 0; m_stateValid = 0.

### 0x7FF4E1057E0 Create(CD3DDeviceLevel1 *dev, CBlurEffect **out) (static)
Allocates 3024 bytes, constructs, `Init(dev)`, returns it. Failure E_OUTOFMEMORY (0x8007000E).

### 0x7FF4E105864 Init(CD3DDeviceLevel1 *dev)
m_device = dev; m_sharedA, m_sharedB, m_sharedC = the device's objects (AddRef each, via their `vt[1]`).

### 0x7FF4E118714 ~CBlurEffect()
Releases the surface, the texture, the three shared objects and the sample calculator; then the base.

### 0x7FF4E0C9E18 GetBlurredResult(CD3DVidMemOnlyTexture **out)
`*out = m_bufferTexture` (AddRef'd).

### 0x7FF4E0CB15C SetupBlurBuffer(DXGI_FORMAT fmt, ColorSpace cs, uint width, uint height)
Width and height must be multiples of 4 (`(h >> 2) == 0` and `(w >> 2) == 0` test; invalid sizes fail). If size, format or colour space changed: release the old texture and surface; `PopulateSurfaceDesc(width, height, fmt, DEFAULT usage, bind flags 0x28 = SHADER_RESOURCE | RENDER_TARGET)`; `CD3DVidMemOnlyTexture::Create(desc, 0, m_device, &m_bufferTexture)`; `CD3DTexture::GetD3DSurfaceLevel(m_bufferTexture, 0, &m_bufferSurface)`.

### 0x7FF4E1053A4 GenerateGaussianSampleOffsetsAndWeights(float sigma)
Resets the calculator; accumulates up to 100 tap positions (`GetNextSamplePositionForWeightSetting`), setting each input sample weight (normalized: `1 / total`). More than 100 taps → E_INVALIDARG (0x80070057).

### 0x7FF4E0C9BC0 SetCommonDeviceState()
`CD3DRenderState::SetAlphaBlendMode(none)`, `CHwRenderStateManager::Set2DTransformForVertexShader`; forces the vertex shader, input layout, pixel-shader samplers and pixel shader when they differ from the cached state.

### 0x7FF4E0CA130 SetupInitialState(float sigma, const CCapturedGlassColorizationParameters *glass, ID3D10ShaderResourceView *src)
If `!m_stateValid || m_sigma != sigma`: regenerate the samples (line-free early return on failure). Then `SetInitalAccumulationBufferDeviceState(src, m_bufferSurface)`, `SetCommonDeviceState()`, `SendSampleWeightsAndBlendColorToDevice(m_sampleCount + 1, glass)`.

### 0x7FF4E0CA1CC SendSampleWeightsAndBlendColorToDevice(int taps, const CCapturedGlassColorizationParameters *glass)
Sends the tap weights as pixel shader constants (`SetPixelShaderConstantF(i, weight, 1)` for i < 8). For colour pass modes 1 and 2 also sends the blend colour and afterglow derived from `glass` (see CCapturedGlassColorizationParameters.md).

### 0x7FF4E0CA74C SetInitalAccumulationBufferDeviceState(ID3D10ShaderResourceView *src, CD3DSurface *dst)
`CD3DDeviceLevel1::SetRenderTarget(dst)`; clip rectangle `(0, 0, dst.width, dst.height)`; `SetD3DTexture(stage 0, src)`.

### 0x7FF4E0CAB34 SetupToBlurFromBuffer()
Forces the vertex and pixel shaders for the blur pass and updates the constant buffers.

### 0x7FF4E0CAC04 SetupVertexBuffer(const MILMatrix3x2 *xf, CHwVertexBuffer::Builder *b)
Copies the 24-byte matrix, then for each of up to 8 tap sets adds the transformed indexed vertices (`AddIndexedVertices`, index -1 / 0xFFFFFFFF as "no index").

### 0x7FF4E0CAF04 BlurRectsIntoBuffer(BlurDirection dir)
`CalculateAccumulationBufferSampleCoordinates(dir, taps)`; updates the constant buffers; draws `6 * m_rectCount` vertices as a triangle list from the vertex storage (+0x40), vertex stride 0x50 bytes.

### 0x7FF4E0CAF78 CalculateAccumulationBufferSampleCoordinates(BlurDirection dir, uint taps)
For each tap i: `SetAccumulationBufferMeshToOffsetedTextureCoordinates(i, (offset_i - g_fTranslucent_Draw_Scale) * scale, 0)`.

### 0x7FF4E0CAFF0 SetAccumulationBufferMeshToOffsetedTextureCoordinates(int tap, float dx, float dy)
For each of the vertices of all rectangles: `u += dx`, `v += dy` (20-byte vertices, texture coordinates at +12/+16).

### 0x7FF4E0CB050 AddRectForBlur(const RectL &pixels, const MilRectF &uv)
`CalculateAccumulationBufferTextureCoordinates(uv, m_rectCount)`; `m_rectCount++`.

### 0x7FF4E0CB08C CalculateAccumulationBufferTextureCoordinates(const MilRectF &uv, uint index)
Writes the six vertices of rectangle `index` (120 bytes each) into the vertex storage.

### 0x7FF4E0C9CAC CalculateAccumulationBufferMesh(const RectL &r, uint count)
Doubles the extents of the accumulation vertices (the buffer is sampled at twice the pixel scale).

## Constants
- Pixel shader constant slots: 8 weights; colour constants for passes 1 and 2.
- Tap limit: 100 (E_INVALIDARG 0x80070057 beyond it).
- Vertex: 20 bytes (position and texture coordinate), triangle list, draw stride 0x50.
- Buffer size: width and height multiples of 4; surface bind flags 0x28.
- `g_fTranslucent_Draw_Scale`: used as the texel offset (open question 3).

## Relationships
- Used by the hardware render target's BlurShapes (group 5), reached from CDrawingContext::DrawGlass.
- Device and buffers: CD3DDeviceLevel1, CHwRenderStateManager, CD3DRenderState, CD3DVidMemOnlyTexture, CD3DSurface, CD3DTexture, CHwVertexBuffer::Builder, CHw1DConvolutionFilterSampleCalculator (group 6).
- Glass colours: CCapturedGlassColorizationParameters.

## Open questions
1. The field at +0x890 (2192) is used both as a colour space (SetupBlurBuffer) and as the colour-pass selector (SendSampleWeights). Confirm with the asm (0x7FF4E0CA1CC, 0x7FF4E0CB15C); it may be two different fields that the pseudocode shares.
2. The split of the 0x894..0xBC0 region (sample calculator, weight constants, vertex storage) is not resolved; read the struct layout from the constructor (0x7FF4E1058B8) and the calculator size.
3. `g_fTranslucent_Draw_Scale` appears as a texel offset here; check the value of the global.
4. The BlurDirection enum values are not named in this export.

## Re-implementation (layer 7b)
`src/CBlurEffect.h/.cpp` · tests: Blur_Gaussian, Blur_Pieces, Blur_WidthDivisor. **Pulled forward from layer 9** (the blur is a layer-7 exit criterion). The layout and several method descriptions above are wrong; the code is right:

- 0xBD0 bytes: accumulation texture +0x10, its surface +0x18, the device's vertex shader 0 +0x20, pixel shaders 3 (first pass) +0x28 and 5 (second pass) +0x30 (all AddRef'd in `Init`, released in the destructor), device +0x38, 24 `CD3DVertexXYZDUV8` vertices (4 rectangles of 6) +0x40, the pass direction +0x7C0, the vertices' base texture coordinates (24 pairs) +0x7C4, buffer width +0x884, height +0x888, format +0x88C, colour space +0x890, the `CHw1DConvolutionFilterSampleCalculator` +0x894, samples-valid +0xBC4, sigma +0xBC8, rectangle count +0xBCC.
- The accumulation texture is a **quarter of the source's width** (at least 1) by its height; vertex x is divided by 4. `SetupBlurBuffer` remakes it on any change of size, format or colour space (DEFAULT, SHADER_RESOURCE|RENDER_TARGET).
- **A source of any width** (BUG FIX, OpenDWM): the original rounds the quarter down and stretches the blur over the source, so what is blurred lies too far right, by up to the width modulo 4 (2 pixels on a screen 1366 or 1718 wide) at the source's right end. OpenDWM therefore differs from Windows 7 there, on purpose (measured on Windows 7 at 1718: 0.3 pixels at the left, 1.6 near the right of a maximized window's caption). Areas are aligned to 4 except at the target's right edge, so on a screen 1366 or 1718 wide a pooled source (every blur below feature level 10) that once held such an area stretches all later ones; at feature level 10 the source is the target itself, stretched evenly. OpenDWM rounds up, both passes scale by exactly `m_uWidthDivisor` (`m_uSourceWidth`), and the first pass fills the last texel at the source's right edge. Found on Windows 7 with build 204, whose freed textures made the same glass come out both ways, up to 26 levels apart. Test: Blur_OfAnyTextureWidth.
- **Unused textures** (`ReleaseUnused(ms)`, OpenDWM): each of the 4 cached accumulation textures has the tick count of its last use; those unused for `ms` are freed, from the last slot (`CD3DDeviceLevel1::ReleaseUnusedTextures`). With slot 0 gone, `SetupBlurBuffer` makes a new one.
- **The width divisor** (`m_uWidthDivisor`, OpenDWM): 4, Windows 7's look. It is the one place that knows the quarter: the accumulation texture's width, the mesh's x, the texel size of the samples and the pieces' scissor follow it. **To blur at full width set it to 1**; nothing else changes. Three things to know then: the picture changes (it is finer across, and Windows 7's blur lies half a pixel to one side, because the middle of 4 source texels is between two of them, which full width does not have); the texture and the first pass's work grow fourfold; `GetHwDestinationTexture`'s alignment of 4 is then more than needed, which is harmless. `Blur_Pieces` compares the pieces with the whole at both widths, and `Blur_WidthDivisor` checks that full width is centred and as fine across as down.
- **The pieces** (`BlurRectsIntoBuffer`, OpenDWM): parts of the rectangles to blur instead of all of them (`CHwBlurShader.md`). Each draws the same whole rectangles under its own scissor, so a texel's interpolated coordinates, and with them its value, are the same to the bit; a smaller rectangle's would be rounded differently.
- The samples: radius ceil(6.9) = 7 whatever sigma is (15 taps folded into 8 bilinear samples), weights e^(-x^2 / 2 sigma^2) / sqrt(2 pi sigma^2) through `GpRealInstrinsics::Pow` in double, sigma `CCommonRegistryData::m_flBlurSigma` (3.0). More than 100 samples would be `E_INVALIDARG` (without a stack capture).
- First pass: render target the accumulation surface, clip its size, the source as texture 0, blending off (Copy), VS 0, the XYZDUV8 layout (device input layout 2), sampler 4, PS 3; c0..c7 the weights (broadcast), c8 the afterglow colour (sRGB, also for an scRGB buffer), c9 (opacity term +0x48, 0, 0, 0), c10 the glass colour of the buffer's colour space (+0x00 sRGB or +0x10 scRGB). For another colour space the binary passes an uninitialized pointer for c8/c10 (dwmcore.md §16); ours uses the sRGB colours. Sample i's coordinates are offset by (offset_i - 0.5) / (4 * buffer width); `BlurRectsIntoBuffer` draws 6 vertices per rectangle (`DrawPrimitiveUP`, stride 0x50) and always passes direction 0.
- Second pass (`SetupVertexBuffer`): coordinate set i is the device-to-buffer matrix with dy moved by offset_i / buffer height (dx by offset_i / width if the direction were not 0).

The field comments and `static_assert`s in the header are verified against the binary; where the sections above disagree with them, the code is right.
