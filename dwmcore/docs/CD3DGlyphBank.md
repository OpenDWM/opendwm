# CD3DGlyphBank
**Base:** `CD3DResource`-side manager (no MIL base) · **Implements:** none · **Size:** not known here (allocated by the device code; the fields used below reach at least +0x64)
**Source:** export/classes/CD3DGlyphBank.c (8 functions; 497 lines)

**Coverage note:** `AllocRect` (the packing policy) and `Init`/dtor placement are read; `CreateTank`, `RectFillAlpha`, `CollectGarbage`, `ReleaseLazyTanks`, `ReleaseStubs` are summarised from their names only.

## Purpose
The glyph **atlas manager** of the D3D device: it owns a list of glyph **tanks** (`CD3DGlyphTank`, each a D3D texture page holding many small glyph alpha maps) and hands out rectangles in them to `CD3DSubGlyph`s. When the current tank is full it creates a larger one (up to a cap) or evicts the oldest one; tanks that are no longer valid are dropped.

## Field layout (partial)
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x10 | `CD3DGlyphTank*` | m_pHead | current tank; the list continues through each tank's `+0x50` next pointer |
| +0x24 | `UINT` | m_maxSize | the bank's tank size cap (compared against a tank's `+0x64` in `AllocRect`) |
| (others) | | | device, resource manager and lazy-tank lists are set in `Init` |

## Methods
### 0x7FF4E0F28C8 `HRESULT AllocRect(UINT w, UINT h, int allowNew, CD3DGlyphTank **outTank, POINT *outPos)`
```
if (allowNew) {
    // drop invalid tanks from the head (vt[3] IsValid false -> Release)
    for (t = m_pHead; t; ) {
        if (t->vt[3]()) break
        m_pHead = t->next (+0x50); t->Release()
    }
    for each tank t from m_pHead:
        hr = CD3DGlyphTank::AllocRect(t, w, h, outPos)
        if (hr >= 0) { *outTank = t; return S_OK }
        if (t->size (+0x64) == m_maxSize) break                    // full at the cap
        // grow: destroy the head tank and recreate a tank of twice the size (RoundToPow2(h) if smaller)
        m_pHead = t->next; DestroyAndRelease(t)
        size = max(2 * t->size, RoundToPow2(h))
        hr = CreateTank(this, size, 1)                              // DoStackCapture 212 (0xD4) on failure
    }
}
return E_FAIL (0x80004005)   // if not allowNew or no room at the cap
```
(The loop structure of the decompile is kept in spirit: a full tank at the cap ends the search; otherwise the list is rebuilt with a larger tank.)

## Constants
- `DoStackCapture` line 212 (0xD4).
- `E_FAIL` `0x80004005` when no rectangle fits.

## Relationships
- Owns `CD3DGlyphTank` instances (`CD3DGlyphTank.md`), allocates glyph rectangles for `CD3DSubGlyph` (`CD3DSubGlyph.md`), is driven by `CD3DGlyphRunPainter` (`CD3DGlyphRunPainter.md`).
- `CreateTank` makes the D3D surface through `CD3DSurface`/`CD3DDeviceLevel1` (not read).

## Open questions
1. `CreateTank(bank, size, flag)`, `CollectGarbage`, `RectFillAlpha` (fills a glyph's alpha rectangle into the tank surface, 147 lines), `ReleaseLazyTanks` and `ReleaseStubs` need a second pass.
2. Eviction policy: the tank list is LIFO-ish (the head tank is destroyed on growth); whether the alpha maps of evicted glyphs are re-rasterised on demand (`CD3DSubGlyph::ValidateAlphaMap`) should be confirmed.

## Re-implementation (layer 7b)
`src/CD3DGlyphBank.h/.cpp` · tests: Glyph_Run.

- 0x80 bytes (embedded in the device at +0x1540): device, resource manager (the tanks' pool manager), the persistent tanks +0x10, the one-off tank +0x18, tank width +0x20 (the device's maximum texture width, at most 2048), maximum tank height +0x24 (at most 256), sub-glyph width limit +0x28 (width rounded down to a multiple of 3), **the glyph painters' `CGlyphPainterMemory` +0x30** (not four separate blocks), the upload buffer size +0x70 and pointer +0x78. `Init` fails below 256 x 64.
- Tanks are R8_UNORM, DEFAULT, SHADER_RESOURCE. `AllocRect`: persistent rectangles go to the newest tank, which is replaced by one twice as tall until the maximum height, then a new tank is added (full height when tanks exist or more than 20 glyph runs are alive), and with 10 tanks the least used (max of this and last period, signed compare) is reset through `StubifyForReuseAndRelease`. One-off rectangles use a single tank remade when too short. `CollectGarbage` drops lost tanks and (but the newest) half-freed ones, ages the usage counters and trims the painter memory.

The field comments and `static_assert`s in the header are verified against the binary; where the sections above disagree with them, the code is right.
