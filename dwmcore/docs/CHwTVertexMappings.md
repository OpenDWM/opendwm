# CHwTVertexMappings&lt;T&gt; (T = CD3DVertexXYZDUV2 | CD3DVertexXYZDUV8)

**Base:** none · **Implements:** none · **Size:** V2 136 bytes (0x88; the mapping block is at builder+0x54), V8 400 bytes (0x190; builder+0x54)
**Source:** `export/classes/CHwTVertexMappings.c` (7 functions, 124 lines). Two instantiations.

## Purpose
`CHwTVertexMappings<T>` is the **attribute-mapping block** embedded in each `CHwTVertexBuffer<T>::Builder` (at builder+0x54). It records, for one batch, which vertex attributes are generated from a constant or a texture mapping rather than taken from the source, and it holds the values for those: the constant colour (+0x04), the position transform (+0x14), one texture-coordinate matrix per texture stage (+0x2C + 24k), and the waffle (coverage atlas) rectangles and modes per stratum. The builder's expansion code (`CHwTVertexBuffer.md`) reads these fields directly. The full field table is in `CHwTVertexBuffer.md` ("Mappings"); this document summarises the setters.

## Field layout (mapping-relative offsets)
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | `DWORD` | m_flags | `MilVertexFormatAttribute` bits set by the setters: `0x2` z constant, `0x8` diffuse constant, `0x100 << k` texture stage k mapped |
| +0x04 | `MilColorF` (16 bytes) | m_constantColor | written by `CHwConstantColorSource` (`vtbl +0x60`) through `SetConstantMapping` |
| +0x14 | `MILMatrix3x2` (24 bytes) | m_positionTransform | identity in the constructor (`_11=1, _22=1`); `SetPositionTransform` copies 24 bytes |
| +0x2C + 24k | `MILMatrix3x2` (24 bytes) | m_texMatrix[k] | `SetTextureMapping(k, -1, m)`: V2 k = 0..1, V8 k = 0..7 |
| V2 +0x5C + 16s | `CMilPointAndSizeF` (16 bytes) | m_waffleRect[s] | `SetWaffling(s, rect, mode)`, s = 0..1 |
| V2 +0x7C + 4s | `DWORD` | m_waffleMode[s] | bit 0 = enabled, bit 1 = U mirror on odd tiles, bit 2 = V mirror on odd tiles |
| V2 +0x84 | `BYTE` | m_waffleEnabled | any stratum enabled |
| V8 +0xEC + 16s | `CMilPointAndSizeF` | m_waffleRect[s] | s = 0..7 |
| V8 +0x16C + 4s | `DWORD` | m_waffleMode[s] | s = 0..7 |
| V8 +0x18C | `BYTE` | m_waffleEnabled | |

The V8 texture matrices are at +0x2C + 24k for k = 0..7 (so the last one ends at +0xEC), which is why the waffle rectangles of V8 start at +0xEC.

## Methods

### CHwTVertexMappings() (V2 `0x7FF4E0C0260`, V8 `0x7FF4E0CA9B0`)
Zeroes the flags, sets the position transform to identity (`+0x14` = 1.0, `+0x20` = 1.0 in the `_11`/`_22` slots), zeroes the waffle state. The constant colour is not initialised.

### SetTextureMapping(ulong k, ulong flag, const MILMatrix3x2 *m) (V2 `0x7FF4E0C03F4`)
`flag` must be `-1` and `m` non-null; otherwise `E_NOTIMPL`-class failure (`0x80004001`, lines 622/623). Copies 24 bytes to `+0x2C + 24k` and ORs `0x100 << k` into `m_flags`.

### SetPositionTransform(const MILMatrix3x2 &m) (V8 `0x7FF4E0D4558`)
Copies 24 bytes to `+0x14`. (The V2 builder uses the same routine through the builder's `SetTransformMapping`.)

### SetConstantMapping(MilVertexFormatAttribute a, const CHwConstantColorSource *src) (V8 `0x7FF4E0D8160`)
`src->vtbl[+0x60](src, &m_constantColor)` writes the colour; `m_flags |= a`.

### SetWaffling(ulong stratum, const CMilPointAndSizeF *rect, WaffleModeFlags mode) (V2 `0x7FF4E15A320`, V8 `0x7FF4E15AB60`)
Stores the rectangle and the mode for `stratum`. The enabled byte is set when bit 0 of `mode` is set (for V2, `enabled = OR of the stratum modes' bit 0`; the V8 version uses the same rule over eight strata).

## Constants
- `MilVertexFormatAttribute` bits used by the mappings: `0x2` (z), `0x8` (diffuse), `0x100..0x8000` (texture stages).
- `E_NOTIMPL` `0x80004001` for an invalid texture-mapping argument (lines 622, 623).
- `g_fTranslucent_Draw_Scale` is not used here.

## Relationships
- Embedded in `CHwTVertexBuffer<T>::Builder` (`CHwTVertexBuffer.md`); written by the colour sources through `SendVertexMapping` (group 7 `CHwConstantColorSource`, `CHwTexturedColorSource`, `CHwBitmapColorSource`) and by `CHwPipelineBuilder`/`CHwShaderPipelineBuilder` (group 6).

## Open questions
1. The constant colour block at `+0x04` is 16 bytes, while `+0x14` (position transform) starts 4 bytes after its end minus 4: confirm that the colour is `MilColorF` (16 bytes) and not 12 (the `_11` of the transform sits at +0x14 exactly after the colour, so there is no overlap in the code).
2. The waffle mode bit semantics (mirror bits) are verified only through `ViewportToPackedCoordinates`; see `CHwTVertexBuffer.md`.

## Re-implementation (layer 7a)
`src/CHwTVertexMappings.h/.cpp` · tests: Diff_VertexBuilderV2 / V8.

The field comments and `static_assert`s in `src/CHwTVertexMappings.h` are verified against the binary (the differential tests run the original's functions on our objects); where the sections above disagree with them, the code is right.

- Layout: +0x00 mapped attributes, +0x04 constant colour (not initialised), +0x14 position transform (identity), +0x2C one matrix per stage, then the subrectangles (V2 +0x5C, V8 +0xEC), the waffle modes (V2 +0x7C, V8 +0x16C), `m_fAnyWaffling` (V2 +0x84, V8 +0x18C). `SetTextureMapping` only accepts source index -1 (else `E_NOTIMPL`, lines 622 / 623).
