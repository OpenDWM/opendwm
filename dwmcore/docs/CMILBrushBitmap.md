# CMILBrushBitmap
**Base:** `CMILObject` (+0x00), `CMILBrush` (+0x18), `CMILResourceCache` (+0x20) · **Size:** 0xF0 bytes
(`Create`: `Alloc(240)`)
**Source:** export/classes/CMILBrushBitmap.c (11 functions); `/src/CMILBrushBitmap.{h,cpp}`. Differential test:
`Diff_CMILBrushBitmap`.

## Purpose
A brush that samples a bitmap source through a bitmap-to-sample (or bitmap-to-world) matrix, with an opacity, a colour
key, source-modification flags and a wrap mode. The drawing context reuses one per draw through
`CMILBrushBitmapLocalSetterWrapper`.

## Field layout
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x60 | `UINT` | m_uniqueness | 1; bumped by every setter (0 skipped) |
| +0x64 | `XSpaceDefinition` | m_xSpace | 1. WPF names: `XSpaceIsSampleSpace` 0, `XSpaceIsWorldSpace` 1 |
| +0x68 | `CBaseMatrix` | m_bitmapToXSpace | identity |
| +0xA8 | `IMILBitmapSource *` | m_pBitmap | AddRef'd by SetBitmap; not by the setter wrapper |
| +0xB0 | `MilBitmapWrapMode` | m_wrapMode | Extend (the only accepted mode) |
| +0xB4 | `D3DCOLORVALUE` | m_borderColor | zero |
| +0xC4 | `CColorKey` | m_colorKey | default key |
| +0xE4 | `TMILFlagsEnum<MilSourceModification>` | m_sourceModifications | 0; bit 2 = colour key |
| +0xE8 | `float` | m_opacity | 1.0 |

## Vtables
Primary 0x7FF4E178088: HrFindInterface returns E_NOINTERFACE (folded with `CMILBitmapSourceFromWic::GetCBitmapNoRef`,
0x7FF4E14B340). CMILBrush 0x7FF4E17AEC0, CMILResourceCache 0x7FF4E17AEE8 (base methods).

## Methods
- 0x7FF4E0E5490 `static Create(factory, bitmap, out)`: `Alloc(0xF0)` (E_OUTOFMEMORY, 342), constructor, AddRef,
  `m_pBitmap = NULL` (the bitmap argument is not stored).
- 0x7FF4E0E4850 constructor (NULL factory), 0x7FF4E0E48FC destructor (releases the bitmap).
- 0x7FF4E0BAD9C `GetType()` = 3. 0x7FF4E0CBE10 `ObviouslyHasZeroAlpha()`: `opacity == 0` (`ucomiss`; NaN is not).
- 0x7FF4E0EE5C8 `SetBitmap`: release old, AddRef new, bump.
- 0x7FF4E0EE620 `SetBitmapToXSpaceTransform(matrix, xSpace)`: bump.
- 0x7FF4E0EE674 `SetWrapMode(mode, border)`: non-zero mode → E_INVALIDARG (611) and the mode is kept; the border colour
  is always zeroed — the argument is not read in the binary (callers pass NULL; `/src` uses it when given); bump;
  failure captured again (626).
- 0x7FF4E0EF2C0 `SetSourceModifications(flags, keyMin, keyMax)`: stores the flags; with both colours stores the key and
  clears bit 2 unless `CColorKey::IsNonEmptyOverNormalizedRange`; without either clears bit 2; bump.
- 0x7FF4E0BFBAC `GetBitmapToSampleSpaceTransform(worldToDevice, out)`: `xSpace != 0` → `m · worldToDevice`, else `m`.
- 0x7FF4E0D40E0 `GetBitmapToWorldSpaceTransform(out)`: `m`.

(The first-pass layout, which put the uniqueness counter and the matrix elsewhere, was wrong.)
