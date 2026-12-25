# CFloat16
**Base:** none (value type) · **Implements:** none · **Size:** 2 bytes (`WORD`, an IEEE 754 binary16 value)
**Source:** export/classes/CFloat16.c (1 function, the constructor from a float)

## Purpose
A 16-bit float value type used by the HW side for half-precision colour data (gradient stops and colour keys are converted before being uploaded). The only method is the constructor `CFloat16::CFloat16(float)` (`0x7FF4E15C968`), which converts a single-precision float to a half-precision bit pattern with round-to-nearest.

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | `WORD` | bits | the binary16 bit pattern (sign, 5-bit exponent, 10-bit mantissa) |

## Vtable
None.

## Methods
### 0x7FF4E15C968 `CFloat16::CFloat16(float f)`
DirectXMath's `XMConvertFloatToHalf`, split between the callers and the constructor. LTCG passes the float's bits in `edx`
and their magnitude (`bits & 0x7FFFFFFF`) in `r8d`; the float register is not read. The callers
(`CBitmapColorKey`) first saturate: a magnitude above `0x47FFEFFF` (65520 and up, infinities, NaN) gives `sign | 0x7FFF`
without calling the constructor. The constructor:
```
sign = (bits >> 16) & 0x8000
if (magnitude >= 0x38800000)                  // |f| >= 2^-14: normal half
    h = sign | ((magnitude + 0xC8000FFF + ((magnitude >> 13) & 1)) >> 13)    // lea eax,[rax+r8-37FFF001h]: rebias
                                                                           // the exponent, round to nearest even
else                                          // subnormal half or zero
    shift = 113 - (magnitude >> 23)
    m = shift >= 24 ? 0 : ((magnitude & 0x7FFFFF) | 0x800000) >> shift
    h = sign | ((m + 0xFFF + ((m >> 13) & 1)) >> 13)
```
`/src` folds the callers' saturation into the constructor. Checked against the original for every 997th float bit pattern
(differential test `Diff_CFloat16_FromFloat`).

### 0x7FF4E15C8D8 `CFloat16::operator float()`
`XMConvertHalfToFloat`: a non-zero exponent (including 31: no infinity or NaN handling) gives
`((e << 13) + 0x38000000) | ((mantissa | sign << 3) << 13)`; a subnormal is normalized (exponent from -14 down); zero keeps
its sign. Identical to the original for all 65536 values (`Diff_CFloat16_ToFloat`).

## Constants
- `0x38800000` = the single-precision bit pattern of 2^-14 (smallest normal half); `0x47FFEFFF` the saturation limit.
- `0x800000` implicit bit, `0x7FFFFF` mantissa mask, `0x8000` sign.

## Relationships
- `CBitmapColorKey` packs half-precision colour keys with it (layer 3).

## Open questions
None.
