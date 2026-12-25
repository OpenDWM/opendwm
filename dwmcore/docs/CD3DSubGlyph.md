# CD3DSubGlyph
**Base:** none (plain record owned by a glyph run realization) · **Implements:** none · **Size:** 0x28 bytes (guess from the highest offset used, +0x24, plus alignment)
**Source:** export/classes/CD3DSubGlyph.c (3 functions)

## Purpose
One **glyph instance** on the D3D side: the device-side record of a glyph's alpha map (coverage bitmap) and where it lives in a glyph atlas page (`CD3DGlyphTank`). It is created per glyph of a run (`CD3DGlyphRun` holds them), validated when the glyph is drawn (`CD3DGlyphRunPainter::Paint` calls `ValidateAlphaMap` when the run has no valid map), and released when the map is no longer needed (`FreeAlphaMap`, unless the run's flag `0x20` keeps it).

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x08 | `CD3DGlyphTank*` | m_pTank | the atlas page holding the alpha map; NULL when no map is allocated. Released (vt[1]) in `FreeAlphaMap`. |
| +0x10 | `RECT` (16 bytes) | m_alphaRect | glyph alpha rectangle in glyph space: left +0x10, top +0x14, right +0x18, bottom +0x1C (the decompile's `this[1]`) |
| +0x20 | `POINT` | m_tankPos | top-left of the allocated rectangle inside the tank (x +0x20, y +0x24); set by `ValidateAlphaMap` from `CD3DGlyphBank::AllocRect` |

## Methods
### 0x7FF4E0F1560 `void FreeAlphaMap(void)`
```
if (m_pTank) {
    x = m_alphaRect.left + m_tankPos.x? (the decompile: tank x = this[8] + this[4]) ; y similarly
    CD3DGlyphTank::FreeRect(m_pTank, right - left, bottom - top, (x, y))
    m_pTank->Release()                     // vt[1]
    m_pTank = NULL
}
```
(The decompile computes the position as `(this[4] + this[8], this[5] + this[9])`, i.e. the RECT's left/top plus the tank offset; the rectangle size is `right - left` and `bottom - top`.)

### 0x7FF4E0F1F00 `~CD3DSubGlyph()` (thunk to `FreeAlphaMap`)
Only `FreeAlphaMap`.

### 0x7FF4E0F2530 `HRESULT ValidateAlphaMap(CD3DGlyphRunPainter *painter)`
```
if (m_pTank) FreeAlphaMap()
hr = CD3DGlyphRunPainter::EnsureAlphaMap(painter)     // rasterise the run's coverage bitmap on the CPU; DoStackCapture 65 (0x41) on failure, then FreeAlphaMap
hr = CD3DGlyphBank::AllocRect(&device->glyphBank (device + 0x1540), w, h, keepFlag = (run.flags & 0x20) != 0, &m_pTank, &m_tankPos)
   // w = m_alphaRect.right - m_alphaRect.left ; h = bottom - top
   // on failure: DoStackCapture and FreeAlphaMap (rest not read)
upload the alpha rectangle into the tank at m_tankPos (not read in this pass)
```
(`keepFlag` is bit 5 (`0x20`) of the run's flags: the alpha map is kept, not freed after the draw; `Paint` also tests the same bit.)

## Constants
- `DoStackCapture` line 65 (0x41).
- Bank offset in the device: `+0x1540` (5440).
- Run flag `0x20` = keep alpha map.

## Relationships
- Owned by `CD3DGlyphRun` (`CD3DGlyphRun.md`) through the glyph array; allocated in `CD3DGlyphBank` tanks (`CD3DGlyphBank.md`, `CD3DGlyphTank.md`).
- Filled by `CD3DGlyphRunPainter::EnsureAlphaMap` / `CBaseGlyphRunPainter::MakeAlphaMap` (CPU coverage, see `CGlyphRunMaker.md`).

## Open questions
1. The upload of the alpha rectangle into the tank (after `AllocRect` succeeds) is not read in this pass; it presumably uses the device's texture update path (`CD3DDeviceLevel1::UpdateSubresource`-like call). Confirm the destination box.
2. The exact field names of the RECT and POINT offsets were taken from `FreeAlphaMap` and the `AllocRect` call; `this[1]` is the RECT at +0x10 (the decompile indexes 16-byte records).

## Re-implementation (layer 7b)
`src/CD3DGlyphRun.h/.cpp` (with CD3DGlyphRun).

- 0x28 bytes (AllocClear): next +0x00, tank +0x08 (AddRef'd while uploaded), tile +0x10, tank position minus the tile's top-left +0x20. `ValidateAlphaMap` puts the tile in a tank (persistent runs in the shared tanks) and uploads it with `RectFillAlpha` (zeros outside the alpha box).

The field comments and `static_assert`s in the header are verified against the binary; where the sections above disagree with them, the code is right.
