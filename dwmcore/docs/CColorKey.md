# CColorKey
**Base:** none (value type) · **Implements:** none · **Size:** 0x20 bytes (8 floats)
**Source:** export/classes/CColorKey.c (4 functions)

## Purpose
A colour-key range: a per-channel min/max box in RGBA space, used for colour-keyed transparency of bitmaps (`CBitmapColorKey` stores one, see its doc). A key is "empty" (matches nothing) unless every channel's maximum is at least its minimum.

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | `float` | minR | channel minimum, red (ctor 1.0) |
| +0x04 | `float` | minG | ctor 1.0 |
| +0x08 | `float` | minB | ctor 1.0 |
| +0x0C | `float` | minA | ctor 1.0 |
| +0x10 | `float` | maxR | channel maximum, red (ctor 0.0) |
| +0x14 | `float` | maxG | ctor 0.0 |
| +0x18 | `float` | maxB | ctor 0.0 |
| +0x1C | `float` | maxA | ctor 0.0 |

The constructor's values (min 1, max 0) make a default key empty.

## Vtable
None.

## Methods
### 0x7FF4E0B5ACC `CColorKey::CColorKey(void)`
`min[0..3] = 1.0f; max[0..3] = 0.0f`.

### 0x7FF4E0D9D10 `bool IsNonEmpty(void)`
`return maxA >= minA && maxR >= minR && maxG >= minG && maxB >= minB`.

### 0x7FF4E0EF320 `bool IsNonEmptyOverNormalizedRange(void)`
`IsNonEmpty() && minR <= 1 && minG <= 1 && minB <= 1 && minA <= 1 && maxR >= 0 && maxG >= 0 && maxB >= 0 && maxA >= 0`. (The key range intersects the normalised [0,1] range.)

### 0x7FF4E0E0A18 `bool operator==(CColorKey const &other)`
```
if (!this->IsNonEmpty() && !other.IsNonEmpty()) return true   // both empty: equal
return all 8 floats equal (memberwise ==)
```
(The decompile tests the first `IsNonEmpty` and then `other`'s; the 8-float comparison is the fall-through.)

## Constants
None.

## Relationships
- Embedded in `CBitmapColorKey` (color key of a bitmap, `CBitmapColorKey.md`). The HW colour-key path uses the min/max box to build the transparency test.

## Open questions
1. `operator==` reads the other key through a register the decompile does not name (`v2` is uninitialised in the listing). The logic above assumes the other key's floats are compared; confirm in `disasm/CColorKey.asm`.
