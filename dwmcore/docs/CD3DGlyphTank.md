# CD3DGlyphTank
**Base:** `CD3DResource` / `CMILPoolResource` (pool-managed D3D surface; the `IMILPoolManager` is the glyph bank's pool) · **Implements:** the pool resource protocol (`CMILPoolResource`) · **Size:** not known here (fields used below reach +0x84)
**Source:** export/classes/CD3DGlyphTank.c (6 functions)

## Purpose
One **glyph atlas page**: a D3D surface (`CD3DSurface`, alpha texture) in which the coverage bitmaps (alpha maps) of many glyphs are packed. Allocation is a **shelf packer**: rectangles are placed left to right on the current shelf; a new shelf starts below when the row is full. Freed rectangles are only counted (`FreeRect` returns the area), and the tank is recycled as a whole ("stubify for reuse") rather than defragmented.

## Field layout (as used by the methods)
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x50 | `CD3DGlyphTank*` | m_pNext | next tank in the bank's list |
| +0x60 | `UINT` | m_width | tank width (texels) |
| +0x64 | `UINT` | m_height | tank height (texels); also the "size" compared with the bank's cap |
| +0x70 | `UINT` | m_shelfX | next free x on the current shelf |
| +0x74 | `UINT` | m_shelfY | top of the current shelf |
| +0x78 | `UINT` | m_shelfHeight | height of the current shelf (0 = no shelf yet) |
| +0x7C | `UINT` | m_usedArea | sum of the allocated rectangle areas (`w*h`, incremented by `AllocRect`, decremented by an in-order `FreeRect`) |
| +0x80 | `UINT` | m_freedArea | area released out of order by `FreeRect` (counted only; used to decide recycling) |

## Methods
### 0x7FF4E0F295C `HRESULT AllocRect(UINT w, UINT h, POINT *out)`
Shelf packing (`W = m_width`, `H = m_height`, `x = m_shelfX`, `y = m_shelfY`, `sh = m_shelfHeight`):
```
if (w <= W && h <= H && sh != 0) {
    room = W - x
    if (room >= w) {
        // the current shelf can take the rectangle; grow the shelf to h if that wastes less area
        if (sh < h && H - shelfTop >= h && sh*room > x*(h - sh)) m_shelfHeight = h   // (shelf growth rule)
        if (m_shelfHeight >= h) { out = (x, y); m_shelfX = x + w; m_usedArea += w*h; return S_OK }
    }
    // no room on this shelf: start a new one below it
    m_shelfY += m_shelfHeight; m_shelfHeight = 0; m_shelfX = 0
}
if (w <= W && h <= H && (H - m_shelfY) >= h) {                // new shelf
    m_shelfHeight = h; out = (0, m_shelfY); m_shelfX = w; m_usedArea += w*h; return S_OK
}
return E_FAIL (0x80004005)
```
(The condition on the shelf growth is the decompile's `v7 * v13 > v12 * (a3 - v7)` with `v7 = shelf height`, `v12 = x`, `v13 = W - x`.)

### 0x7FF4E0F15C4 `FreeRect(UINT w, UINT h, POINT pos)`
```
if ((pos.x + w, pos.y) == (m_shelfX, m_shelfY)) {          // the rectangle is the last one on the current shelf
    m_shelfX -= w
    if (m_shelfX == 0) m_shelfHeight = 0                     // empty shelf: the next AllocRect starts a new shelf
    m_usedArea -= w*h
} else {
    InterlockedExchangeAdd(&m_freedArea, w*h)               // (+0x80) area freed out of order: only counted
}
```
Out-of-order frees are only counted (`+0x80`); the packer does not reuse them until the tank is stubified or recreated.

### 0x7FF4E0FA348 `CD3DGlyphTank::CD3DGlyphTank(CD3DSurface *surface, UINT w, UINT h, IMILPoolManager *pool)`
Pool-resource constructor: `CMILPoolResource(this, pool)`, stores the surface and the size, the shelf state zero (`m_shelfX = m_shelfY = m_shelfHeight = m_usedArea = m_freedArea = 0`).

### 0x7FF4E0FA3DC `InitResource(IMILPoolManager *)` and 0x7FF4E0FA3F0 `ReleaseD3DResources(void)`
Initialises the pool-side state (resource init) and releases the D3D surface (not read in detail).

### 0x7FF4E157810 `StubifyForReuseAndRelease(void)`
Turns the tank into a stub for reuse: the shelf and used/freed areas are reset and the D3D resources are released, so the tank object can be returned to the pool without its texture (not read in detail).

## Constants
- `E_FAIL` `0x80004005` when the rectangle does not fit.

## Relationships
- Owned by `CD3DGlyphBank` (`CD3DGlyphBank.md`), which allocates through `AllocRect`.
- Holds a `CD3DSurface` (texture) that the glyph painter samples (`CD3DGlyphRunPainter.md`, `CD3DSubGlyph.md`).

## Open questions
1. The shelf-growth rule (`sh*room > x*(h-sh)`) is taken from the decompile; check the asm before fixing it in the re-implementation (it decides how tall a shelf becomes).
2. `FreeRect` semantics: out-of-order frees are only counted (`+0x80`); confirm that nothing reuses those areas before `StubifyForReuseAndRelease`.

## Re-implementation (layer 7b)
`src/CD3DGlyphTank.h/.cpp` · tests: Diff_GlyphTank (random allocate/free sequences, bit-identical state).

- 0x90 bytes (AllocClear): `CD3DResource`, next tank +0x50, surface +0x58, size +0x60/+0x64, inverse size +0x68/+0x6C, the current row's x +0x70, top +0x74, height +0x78, allocated area +0x7C, freed area +0x80 (interlocked), usage this/last period +0x84/+0x88. Vtable 0x7FF4E175998.
- A shelf allocator: a taller rectangle grows the row when rowHeight x spaceLeft > rowX x growth; only the row's last rectangle is really freed.

The field comments and `static_assert`s in the header are verified against the binary; where the sections above disagree with them, the code is right.
