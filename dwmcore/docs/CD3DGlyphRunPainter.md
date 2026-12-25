# CD3DGlyphRunPainter
**Base:** `CBaseGlyphRunPainter` → `CGlyphRunMaker` (the painter inherits the maker; the ctor calls `CGlyphRunMaker::CGlyphRunMaker(this)`) · **Implements:** none (its entry point is `Paint`) · **Size:** not known here (fields used reach +0x138 plus the inherited maker and base state)
**Source:** export/classes/CD3DGlyphRunPainter.c (6 functions; 610 lines)

**Coverage note:** `Paint` (the main flow, about 270 lines) was read in outline (the call sequence and the clipping tests); `ValidateGlyphRun` and `EnsureAlphaMap` were read; `DrawClearTypeRectangle` (about 140 lines) and `DrawRectangle` (about 110 lines) were located only.

## Purpose
Draws a glyph run on the D3D device. It binds the glyph atlas, makes sure that the run's geometry and the glyphs' alpha maps are valid, sets the text render state (grayscale `SetRenderState_Text` or ClearType `SetRenderState_ClearTypeText`) and draws either the glyph quads or, for ClearType, a rectangle pass per glyph that uses the subpixel coverage (`DrawClearTypeRectangle`). It is created per glyph run that is painted (the `CD3DGlyphRunPainter` object is the working state of one paint call; the realization it works on is `CGlyphRunRealization`).

## Methods
### 0x7FF4E0D5340 `CD3DGlyphRunPainter(void)` (ctor)
`CGlyphRunMaker::CGlyphRunMaker(this)` (the maker's state is initialised; the painter adds the device-side fields).

### 0x7FF4E0D5360 `HRESULT ValidateGlyphRun(void)`
```
index = run->realizationIndex (run+0x18 = DWORD 6)     // -1 means the run has no realization on this device
if (index == -1) E_FAIL (0x80004005), DoStackCapture 283 (0x11B)
hr = CGlyphRunRealization::GetD3DGlyphRun(this->realization (+0x110), index, &this->d3dRun (+0x138))   // DoStackCapture 285 (0x11D)
if (d3dRun == NULL) { d3dRun = g_pProcessHeap->AllocClear(48); SetD3DGlyphRun(realization, index, d3dRun) }
```
(The `CD3DGlyphRun` created here is 48 bytes.)

### 0x7FF4E0D5A70 `HRESULT Paint(DrawGlyphsParameters &p, bool clearType, CD3DDeviceLevel1 *device, DXGI_FORMAT target, bool, ColorSpace cs, DisplayId display)` (main flow)
Outline of the decompile:
```
bind the glyph atlas and the device state for the target format and colour space
ValidateGlyphRun()                                             // see above
CD3DGlyphRun::ValidateGeometry(run)                            // DoStackCapture on failure
if (run.flags & 0x10) -> the run needs its geometry rebuilt
if (painter.flag296) -> ...                                    // a per-run "text is clipped" flag (not decoded)
device->Set2DTransform...; if (clearType) SetRenderState_ClearTypeText(...) else SetRenderState_Text(...)
for each sub-glyph of the run (loop with 'v47'):
    compute the glyph's clip rectangle (the four comparisons against the clip box, rectangles inset by g_fTranslucent_Draw_Scale = 0.5 texel)
    if (glyph is outside the clip box) skip
    if (glyph has no valid alpha map (vt[3] of its tank is false)) ValidateAlphaMap(glyph, painter)   // CD3DSubGlyph::ValidateAlphaMap; DoStackCapture on failure
    tank bookkeeping: tank.used += glyph area                  // CD3DGlyphTank+0x7C (decompile)
    if (clearType) DrawClearTypeRectangle() else DrawRectangle() ; DoStackCapture on failure
    if (!(run.flags & 0x20)) FreeAlphaMap(glyph)              // keep alpha maps only when the run asks for it
```
The inset of 0.5 texels (`g_fTranslucent_Draw_Scale`) on the glyph rectangle is applied when the glyph's rectangle is computed for the draw (`(float)rect.left + 0.5` and `(float)rect.right - 0.5`), so the bilinear sampling stays inside the glyph's alpha rectangle.

### 0x7FF4E0F29D8 `HRESULT EnsureAlphaMap(void)`
`if (alphaMap == NULL) hr = CBaseGlyphRunPainter::MakeAlphaMap(this, run)`; the alpha map is the CPU-rendered coverage bitmap of the run (see `CBaseGlyphRunPainter.md`). Returns `S_OK` if it exists.

### 0x7FF4E0D62C0 `DrawClearTypeRectangle(void)` (not read in full)
Draws one glyph with the ClearType (subpixel) path: the coverage rectangle is sampled with per-channel alpha (R, G, B coverages from the alpha map) through the ClearType text render state.

### 0x7FF4E11BBEC `DrawRectangle(void)` (not read in full)
Draws one glyph with grayscale coverage: a single textured quad (position from the run geometry, texcoord from the glyph's tank rectangle).

## Constants
- `DoStackCapture` lines: 283 (0x11B), 285 (0x11D), and the paint-step failure lines (not all listed).
- `E_FAIL` `0x80004005`.
- `g_fTranslucent_Draw_Scale` = 0.5 (texel inset).
- Run flags: `0x10` rebuild geometry, `0x20` keep alpha maps.
- Painter fields: realization `+0x110`, current D3D run `+0x138`, alpha map `+0x120`, the run resource `+0x130` (`this[38]`), device `+0x130..` (not decoded).
- Device render-state manager: `device + 3992` (`CD3DRenderState`), with `SetRenderState_Text`, `SetRenderState_ClearTypeText` and `CHwRenderStateManager::Set2DTransformForVertexShader`.

## Relationships
- Derives from `CBaseGlyphRunPainter` → `CGlyphRunMaker` (`CBaseGlyphRunPainter.md`, `CGlyphRunMaker.md`).
- Uses `CGlyphRunRealization` (`CGlyphRunRealization.md`), `CD3DGlyphRun` (`CD3DGlyphRun.md`), `CD3DSubGlyph` (`CD3DSubGlyph.md`), `CD3DGlyphTank` / `CD3DGlyphBank` (`CD3DGlyphTank.md`, `CD3DGlyphBank.md`), `CD3DRenderState` (device state, outside group).

## Open questions
1. `DrawClearTypeRectangle` and `DrawRectangle`: the vertex and shader setup (which PS, which sampler, which blend) must be read; they define the ClearType blending formula (the alpha-to-subpixel gamma).
2. The clip tests in `Paint` (the four comparisons against `v70..v74` etc.) and the gamma of ClearType: read `Paint` lines 150-260 again with the asm.

## Re-implementation (layer 7b)
`src/CD3DGlyphRunPainter.h/.cpp` · tests: Glyph_Run (grayscale and ClearType, twice each, also painted by the original's `Paint` on a second device: identical pixels).

- 0x190 bytes: device +0x130, the device's glyph run +0x138, the current sub-glyph +0x140, the render matrix pointer +0x148, u/v scale +0x150/+0x154 (u per pixel: 3 / tank width; the binary loads the 3.0 from `CCommonRegistryData::m_flBlurSigma`'s storage), u/v offset +0x158/+0x15C, the tank surface +0x160, ClearType offsets +0x168/+0x16C (gamma exponent x render inverse x scale), colour +0x170, the sub-glyph quad +0x180..+0x18C ((left + 1.5) / 3, (right - 1.5) / 3, top + 0.5, bottom - 0.5).
- `DrawGlyphsParameters`: context +0x00 (+0x1B0 its `DisplaySettings`), run +0x10, brush realizer +0x18 (a solid brush), device bounds +0x20.
- `Paint` returns early unless the bounds meet the clip; ClearType is dropped at small scales; an sRGB target gets the colour converted, scRGB as is, any other keeps the previous colour. Several sub-glyphs are culled against the clip. Tank usage is counted per period. A run drawn for the first time on a device frees its tank rectangles right after drawing; the next time it is persistent. The quad is a 4-vertex strip in the device's 0x20 scratch buffer (XYZDUV2, diffuse 0xFF000000).

The field comments and `static_assert`s in the header are verified against the binary; where the sections above disagree with them, the code is right.
