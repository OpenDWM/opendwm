# CHwLinearGradientColorSource
**Base:** `CHwTexturedColorSource` (whole base; see `CHwTexturedColorSource.md`) · **Implements:** as the base (texture-stage colour source with gradient realization) · **Size:** not determined (the base up to +0x78, `CHwVidMemTextureManager` embedded at +0x78 (`this+120`), then the realization fields (`+0xC8`, `+0xD0`, `+0xD8`, `+0xE0`, `+0xE8`, `+0xFA`/`+0xC8` flags, `+0xCC` count) (allocation: `g_pProcessHeap->Alloc` in `Create`, error 0x27 = 39; the object size is not stated in the decompile)
**Source:** export/classes/CHwLinearGradientColorSource.c (9 functions; 287 lines)

## Purpose
The texture-based colour source of a **linear gradient** brush: the gradient colours are generated on the CPU into a 1-D texture (`CGradientTextureGenerator::GenerateGradientTexture<uint>`, see `CGradientTextureGenerator.md`), uploaded to a video-memory texture managed by `CHwVidMemTextureManager`, and sampled along the gradient direction with the mapping produced by `CalculateTextureSizeAndMapping`. It is owned by the linear gradient brush (`CHwLinearGradientBrush.md`, field `+0x70`) and regenerated when the gradient changes (`InvalidateRealization`).

## Field layout (added fields)
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x78 | `CHwVidMemTextureManager` | m_textures | the texture manager (created in the ctor, destroyed in the dtor); holds the realized texture and the realization parameters (`HasRealizationParameters`, `PrepareForNewRealization`, `SetRealizationParameters`, `ReCreateAndLockSysMemSurface`, `UnlockSysMemSurface`) |
| +0xC8 | `CMatrix` (3x2 / 4x4 block) | m_mapping | texture mapping from `CalculateTextureSizeAndMapping`, multiplied with the brush context (`SetToMultiplyResult`) |
| +0xCC | `UINT` | m_texWidth | texel count of the gradient texture (from `CGradientSpanInfo.texWidth`); the lock size check uses `4 * m_texWidth` |
| +0xD0 | `UINT` | (span info, offset) | |
| +0xDC..+0xE8 | `CGradientSpanInfo` (4 DWORDs) | m_span | texture size, offset, span, length (see `CGradientTextureGenerator.md`) |
| +0xC8 region | `BYTE` | m_needRealize | (guess) the texture must be regenerated (set by `InvalidateRealization`, checked by `Realize`) |
| +0x88 | `IMILBitmapSource*`-like | m_pRealizedTexture | (guess) the realized texture view used by `Realize` (`this+136` is read by `IsOpaque`: `*(this+136)+12`, the gradient stop array) |

(The layout after the base is partially inferred from the stores in `SetBrushAndContext` and `Realize`; the exact offsets must be confirmed in `disasm/CHwLinearGradientColorSource.asm`.)

## Vtable
`CHwLinearGradientColorSource::vftable` (overrides `SendDeviceStates`, `Realize`, `IsOpaque`; the rest from the textured base).

## Methods
### 0x7FF4E15E838 `HRESULT Create(CD3DDeviceLevel1 *device, CHwLinearGradientColorSource **out)` (static)
Allocates the object (`Alloc`), constructs it (`CHwLinearGradientColorSource(device)`), AddRef-s; on failure `DoStackCapture` 39 (0x27) with `E_OUTOFMEMORY`.

### 0x7FF4E15E8B4 `CHwLinearGradientColorSource(CD3DDeviceLevel1 *device)` (ctor)
`CHwTexturedColorSource::CHwTexturedColorSource(this, device)`; `vptr = CHwLinearGradientColorSource::vftable`; `CHwVidMemTextureManager::CHwVidMemTextureManager(this+0x78)`.

### 0x7FF4E15E954 `~CHwLinearGradientColorSource(void)`
`vptr` restore; `~CHwVidMemTextureManager(this+0x78)`; `~CHwTexturedColorSource(this)`.

### 0x7FF4E15E984 `HRESULT SetBrushAndContext(CMILBrushGradient *grad, CBaseMatrix const *ctxMatrix, CContextState const *state)`
```
CMILBrushGradient::GetEndPoints(grad, &p0, &p1, &p2)               // the gradient axis
hr = CGradientTextureGenerator::CalculateTextureSizeAndMapping(p0, p1, p2, ctxMatrix, wrap, &m_span, &m_mapping)   // DoStackCapture 129 (0x81) on failure
if (hr >= 0) CBaseMatrix::SetToMultiplyResult(this+0xCC?, mapping, ...)           // map to the brush space (uses the brush bounds)
if (grad->flag321 || grad->flag320)                                                   // world-space brush: use the world matrix
CHwTexturedColorSource::SetFilterAndWrapModes(this, 1)                              // linear filter, clamp (mode 1)
```
The gradient's end points define the 1-D texture axis; the texture size and the texel mapping come from `CalculateTextureSizeAndMapping` (see `CGradientTextureGenerator.md`).

### 0x7FF4E15EB20 `HRESULT FillGradientTexture(CGradientColorData const &colors, MilGradientWrapMode wrap, MilColorInterpolationMode interp, ...)`
```
hr = CHwVidMemTextureManager::ReCreateAndLockSysMemSurface(this+0x78, ...)          // system-memory staging surface, DoStackCapture 256 (0x100) on failure
if (lockedSize >= 4 * m_texWidth)                                                       // enough room for B8G8R8A8 texels
    hr = CGradientTextureGenerator::GenerateGradientTexture<unsigned int>(colors.positions, colors.colors, count, wrap, interp, &m_span, m_texWidth, staging)
    hr >= 0 -> CHwVidMemTextureManager::UnlockSysMemSurface(this+0x78)
```
(`DoStackCapture` lines 0x100 and the generator failure line are used; the generator fills `m_texWidth` texels.)

### 0x7FF4E15EBF0 `bool IsOpaque(void)`
`for (i = colors; i < colorCount; i++) if (alpha < 1.0) return false; return true` - the gradient is opaque when every stop's alpha is at least 1.0 (reads the stop array at `this+136`, stride 16, alpha at +12). Returns `1` for an empty gradient (`v2` initial value).

### 0x7FF4E15EC34 `InvalidateRealization(void)`
Marks the realization stale (the next `Realize` regenerates the texture); the body is one store (not decoded).

### 0x7FF4E15EC44 `HRESULT Realize(void)`
```
if (HasRealizationParameters(this+0x78)) PrepareForNewRealization(this+0x78)
if (!HasRealizationParameters(this+0x78)) SetRealizationParameters(this+0x78, ...)
if (!needRealize (+0xC8 byte) && colour-source chain valid (vt[3] of m_pSource(+0x80/+0x88)) ...)
    if (realized texture valid) return S_OK
    hr = FillGradientTexture(...)                          // DoStackCapture 0x??? on failure
```
(The early exit reuses the texture when the realization parameters match and the texture is still valid on the device.)

### 0x7FF4E15ED7C `HRESULT SendDeviceStates(ulong, ulong)`
Binds the realized gradient texture to the pixel-shader texture stage through the texture manager (the base `SendDeviceStates` plus `CD3DDeviceLevel1::SetTexture`, see `CHwBitmapColorSource.md` for the pattern).

## Constants
- `DoStackCapture` lines: 39 (0x27, Create), 129 (0x81, SetBrushAndContext), 256 (0x100, FillGradientTexture).
- The gradient texture is `B8G8R8A8` (`GenerateGradientTexture<uint>`).

## Relationships
- Base: `CHwTexturedColorSource` (`CHwTexturedColorSource.md`).
- Embeds: `CHwVidMemTextureManager` (outside this group; realization and staging of the texture).
- Uses: `CGradientTextureGenerator` (`CGradientTextureGenerator.md`), `CGradientColorData` (`CGradientColorData.md`), `CMILBrushGradient::GetEndPoints` (MIL brush, outside group), `CBaseMatrix` helpers.
- Owned by `CHwLinearGradientBrush` (`CHwLinearGradientBrush.md`, `+0x70`).

## Open questions
1. Field offsets after the base (`+0x88` realized texture view, `+0xC8` realize flag, `+0xCC` texel width, `+0xDC..+0xE8` span): the decompile mixes the base and the derived offsets; confirm with the asm.
2. `CHwVidMemTextureManager` layout and methods are not in this group's list; the realization protocol is described from the call sites only.

## Re-implementation (layer 7b)
`src/CHwLinearGradientColorSource.h/.cpp` · tests: Pipeline_LinearGradientFill (endpoints, monotonic, the cached HW brush reused).

- 0x110 bytes. The texture is B8G8R8A8, `width` x 1 (`SetRealizationParameters(device, B8G8R8A8, width, 1, 0)`); the U address mode is WRAP unless the wrap mode is Extend.

The field comments and `static_assert`s in the header are verified against the binary; where the sections above disagree with them, the code is right.
