# TriangleWaffler<PointXYA> (template family)

**Base:** `ITriangleSink<PointXYA>` (vtable `0x7FF4E1834B0`, slot 0 `AddTriangle`, no destructor) · **Size:** 0x20 ·
**Source:** `export/classes/TriangleWaffler.c` (4 functions) plus `SortByScore<PointXYA>` (`0x7FF4E15E378`) and the unnamed edge
interpolation `0x7FF4E15D850` · **Re-implemented:** `src/TriangleWaffler.h/.cpp` (layer 2), bit-exact against the original
(`Diff_TriangleWaffler`, 14.7 million triangles).

## Purpose
Cuts each triangle at the integer levels of a linear function `s(x, y)`, so that every piece lies between two consecutive
levels, and sends the pieces down the chain. `CHwTVertexBuffer<...>::Builder::BuildWafflePipeline` (layer 7) chains up to four
of them (one per texture axis that needs cutting at repeat boundaries; built inline in a stack array, stride 0x20) in front of
the vertex buffer, which implements `ITriangleSink<PointXYA>` (`0x7FF4E17E2E8`, `0x7FF4E17F658`).

`PointXYA` is `{float x; float y; float a;}` (12 bytes). All three components are interpolated as floats at the cuts.

## Layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | vptr | | `0x7FF4E1834B0` |
| +0x08 | float | m_rA | `s = (m_rB * y + m_rA * x) + m_rC` (float, in this order) |
| +0x0C | float | m_rB | |
| +0x10 | float | m_rC | |
| +0x18 | ITriangleSink<PointXYA>* | m_pSink | the next stage |

## Methods
### 0x7FF4E15DA88 AddTriangle(p0, p1, p2)
1. Copy the points, compute their scores, and sort (`SortByScore`): three compare-exchanges (`s0 > s1`, `s1 > s2`, `s0 > s1`);
   `MILERR_BADNUMBER` (line 235) when afterwards `!(s1 >= s0) || !(s2 >= s1)` (a NaN).
2. Levels: `L(s) = INT_MIN` if `!(s >= -2^31)` (NaN too), `INT_MAX` if `!(2^31 > s)`, else `(int)floorf(s)`. `L2 == INT_MAX`:
   `MILERR_BADNUMBER`, line 257.
3. For each level `r` from `L0` to `L2` (inclusive), count the vertices whose level is below and above `r`; `code = below << 4 |
   above`. `I(a, b, t)` is the point of edge a-b at score `t` (below); `lo = (float)r`, `hi = (float)(r + 1)`:

| code | piece | sent | line |
|------|-------|------|------|
| 0x00 | whole triangle | `Tri(p0, p1, p2)` | 298 |
| 0x01 | p2 above | `Quad(p0, p1, I(1,2,hi), I(0,2,hi))` | 305 |
| 0x02 | p1, p2 above | `Tri(p0, I(0,1,hi), I(0,2,hi))` | 312 |
| 0x10 | p0 below | `Quad(I(0,1,lo), p1, p2, I(2,0,lo))` | 320 |
| 0x11 | p0 below, p2 above | `Pent(I(0,1,lo), p1, I(1,2,hi), I(2,0,hi), I(2,0,lo))` | 329 |
| 0x12 | p0 below, p1, p2 above | `Quad(I(0,1,lo), I(0,1,hi), I(0,2,hi), I(0,2,lo))` | 338 |
| 0x20 | p0, p1 below | `Tri(I(1,2,lo), p2, I(2,0,lo))` | 345 |
| 0x21 | p0, p1 below, p2 above | `Quad(I(1,2,lo), I(1,2,hi), I(2,0,hi), I(2,0,lo))` | 354 |
| other | (cannot happen) | nothing | |

   A triangle spanning many levels sends pieces for every level; nothing bounds the count (a score of -inf or below -2^31
   gives `L0 = INT_MIN` and a loop of billions of levels).

### 0x7FF4E15D850 edge interpolation `I(sa, pa, sb, pb, t, out)`
`d0 = t - sa`, `d1 = -(t - sb)`. If `d1 > d0`: `w = d0 / (d1 + d0)`, interpolate from `pa` (`(1-w)*pa + w*pb`); else (also
NaN) `w = d1 / (d1 + d0)`, interpolate from `pb` (`w*pa + (1-w)*pb`). `w` is clamped: `> 1` gives 1, `!(w >= 0)` gives 0. Each
component is then clamped into the range of the two end values (the branch order is in `src/TriangleWaffler.cpp`,
`ClampBetween`).

### 0x7FF4E15E234 SendTriangle / 0x7FF4E15E264 SendQuad / 0x7FF4E15E2DC SendPent
Fans from the first point through `m_pSink->AddTriangle`: Tri (line 415), Quad `(0,1,2) (0,2,3)` (432, 433), Pent `(0,1,2)
(0,2,3) (0,3,4)` (451, 452, 453).

## Constants
| Value | Meaning |
|-------|---------|
| -2147483648.0f / 2147483648.0f | saturation bounds of the level conversion |
| 0x8898000A | `MILERR_BADNUMBER` (unsorted scores, level overflow) |

## Relationships
- Built and chained by `CHwTVertexBuffer<...>::Builder::BuildWafflePipeline` (`0x7FF4E15B434`, `0x7FF4E15B62C`, layer 7), which
  fills `m_rA..m_rC` from the texture mapping (the fractional part through `modf`) and links `m_pSink`.
