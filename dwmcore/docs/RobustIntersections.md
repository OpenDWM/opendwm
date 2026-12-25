# RobustIntersections (namespace)

**Covers:** `RobustIntersections::CLineSegmentIntersection` (29 fn), `RobustIntersections::CIntegralInterval` (3 fn),
`RobustIntersections::CZBase` (1 fn), `RobustIntersections::CZ64` (2 fn), `RobustIntersections::CZ128` (3 fn),
`RobustIntersections::CZ192` (5 fn), plus the free predicates in `_global.c` that they serve
(`ComputeDeterminantExactSign` x2 at `0x7FF4E16DC30` / `0x7FF4E16DD4C`, `sub_7FF4E170BE4` magnitude compare,
`sub_7FF4E170C9C` digit-array multiply-accumulate, `sub_7FF4E106FCC` threshold init).
**Base:** none (plain value types; no vtables, no COM) · **Size:** CZ64 0x1C (inline digits), CZ128 0x24,
CZ192 0x2C, CIntegralInterval 0x10, CLineSegmentIntersection 0x73 used (sized by its owner, see CScanner.md)
**Source:** `export/classes/RobustIntersections__CLineSegmentIntersection.c` (29), `..._CIntegralInterval.c` (3),
`..._CZBase.c` (1), `..._CZ64.c` (2), `..._CZ128.c` (3), `..._CZ192.c` (5), `_global.c` (predicates).

## Purpose
Exact segment-vs-segment classification for the scan converter (`CScanner`, see CScanner.md). Given two segments
AB and CD whose coordinates are integer-valued doubles, the code decides whether they cross, touch or overlap, where
on each segment the crossing lies (at start, interior, or at end), and orders several crossings along a scan line
(by y, then x). Each decision first tries double arithmetic with a precision guard; when the guard fails it falls
back to interval arithmetic and then to exact big-integer arithmetic (CZ64/CZ128/CZ192). The results must be exact:
the scanner's sweep depends on a consistent total order.

Key invariant (why the guards are 2^26 and 2^53): the scanner maps coordinates into a workspace of about +-2^26
(`CScanner::SetWorkspaceTransform`, `a1[61] = 2^26 / extent`, see CScanner.md). Then a coordinate difference is at most
2^27 and a product of two such values is at most 2^54. Doubles are exact up to 2^53, so:
- a product or difference of two inputs each `|x| <= 2^26` is exact in double (the fast path), and
- a tie between two rounded double products is only ambiguous when the magnitude exceeds 2^53 (exact path).

Digits in the CZ classes are 32-bit, and the CZ64 constructor truncates to a 32-bit int, which is safe because the
exact path only sees values below 2^31.

## Constants
| Name | Value | Where | Meaning |
|------|-------|-------|---------|
| `_mask__AbsDouble_` | `0x7FFFFFFFFFFFFFFF` | many | fabs bit mask |
| `_mask__NegDouble_` | `0x8000000000000000` | `SetToSwappedTransverseIntersection` | sign-flip mask |
| `67108864.0` | 2^26 | `PairwiseIntersect`, `LocatePointRelativeToLine`, `Lambda*`, `YXSortTransverseIntersectionAndPoint` | fast-path guard: all inputs `|x| <= 2^26` |
| `qword_7FF4E189188` | 2^53 (= 8589934592.0 * 2^20) | `CIntegralInterval::*`, `ComputeDeterminantExactSign` | interval rounding threshold and exact-tie threshold |
| `qword_7FF4E189180` | 2^53 (= `qword_7FF4E18FA00 * 2^20`, FA00 = 2^33) | `sub_7FF4E106FAC` (CRT-style init) | copy of the same threshold; not used in this family |
| `qword_7FF4E189190` | 2^53 (= `qword_7FF4E18FA10 * 2^20`) | `sub_7FF4E106FEC` (init) | same, unused here |
| `DOUBLE_N1_0`, `DOUBLE_1_0` | -1.0, 1.0 | `ParameterAlongAB/CD` | sentinel and parameter 1 |
| `ClampToZeroOne(x)` | clamp to [0,1] | `ParameterAlongAB/CD` | |

Note: the init routines `sub_7FF4E106FAC/FCC/FEC` are static initializers that run before `DllMain`. Their stored
values are `FA00*2^20`, `FA08*2^20`, `FA10*2^20` (peek shows FA00/FA08/FA10 all = 2^33), i.e. 2^53 each. Re-implement
as the constants `2^26` and `2^53`.

Enums (names from the mangled symbols; values from the code):
- `COMPARISON` (return of the Compare/Sort functions): `-1` less, `0` equal, `1` greater, `255` = "undetermined, use
  the next precision level" (only from the interval-arithmetic helpers).
- `SIGNINDICATOR` (return of `LocatePointRelativeToLine`, `ComputeDeterminantExactSign`): `-1`, `0`, `1`.
- `KIND` (return of `PairwiseIntersect`, stored at `+0x58`): `0` = no intersection; `1` = collinear overlap or
  touching (guess, see below); `2` = a single transverse intersection point; `3` = not yet computed (set by `Reset`).
- `LOCATION` (stored at `+0x5C` for AB and `+0x60` for CD): `0` = the point is at the segment's start (parameter 0);
  `1` = interior; `2` = at the segment's end (parameter 1). The values are used as indices in the sort tables.
- `REGION` (return of `ComputeRegionWhenPointPIsOnAB`): `0` = the other point lies on the opposite side of the origin;
  `1` = zero; `2` = strictly between the origin and the reference vector; `3` = equal to the reference vector; `4` =
  beyond it.
- `PAIRING` (`SortTransverseIntersectionsAlongCommonLineSegment` arg): `0`, `1`, `2` select which of the four
  "Lambda" comparators (AB or CD ordering, with or without a swapped pair) is used.

## CZ bigint family (exact integers)
One struct layout shared by CZBase, CZ64, CZ128, CZ192 (the derived classes differ only in the inline capacity):

| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | `UINT` | `m_cDigits` | capacity in 32-bit digits: CZ64 = 3, CZ128 = 5, CZ192 = 7 (written by the ctor) |
| +0x04 | `int` | `m_sign` | -1, 0 or +1; 0 means the value is zero (magnitude is then all zero digits) |
| +0x08 | `UINT*` | `m_pDigits` | points at the inline array (`this+0x10`); digits are little-endian (digit 0 least significant) |
| +0x10 | `UINT[cDigits]` | inline digits | CZ64: `+0x10..+0x1B`, CZ128: `+0x10..+0x23`, CZ192: `+0x10..+0x2B` |

Constructors: `CZ64(double)`, `CZ128(double)`, `CZ192(double)` all set `m_sign` from the sign of the argument, store
the magnitude into the digits, and set `m_pDigits = this+0x10`. `CZBase` is protected and only provides
`GetDigitCount()`: it scans down from the top digit skipping zeros; it returns the count of significant digits, minimum 1.

**CZ64(double a)**: `sign = (a>0) - (a<0)`; `digit[0] = (UINT)(int)|a|` (32-bit truncation, see above); digits 1 and 2 = 0.
**CZ128(double a)**: `sign = sign(a)`; the magnitude `m = |a|` (truncated to integer) is split as: if `m >= 2^63`,
`m = 2^63 + (uint64)(m - 2^63)`, else `m = (uint64)m`; the 64-bit result is stored as digits 0 (low) and 1 (high);
digits 2..4 = 0. (Asm: `cvttsd2si rax` 64-bit with the 2^63 constant `0x43E0000000000000`.)
**CZ192(double a)**: same as CZ128 but with 7 digits (only digits 0..1 set).

Operations (all in place, return `this`):
- `CZBase::GetDigitCount()` as above.
- `CZ64::Multiply(const CZ64& b)`: `prod = sub_7FF4E170C9C(this->digits, 1 digit x b.digits, 1 digit)` (64-bit product
  of the two single digits), written to `digit[0..1]`; `sign *= b.sign`.
- `CZ128::Multiply(b)`: `n = digitCount(this) + digitCount(b)`; zero a temp of 6 digits; schoolbook multiply
  `tmp = this * b` into `tmp[0..n)`; copy back `n` digits; `sign *= b.sign`.
- `CZ192::Multiply(b)`: same as CZ128 with a 10-digit temp.
- `CZ192::Compare(a, b)` (a static-style compare of two `CZ192*`): returns `1/0/-1` as `a` is greater/equal/less.
  Compare signs first (if `a.sign != b.sign`, the larger sign wins); if both are zero it returns 0; if both are
  positive it compares magnitudes with `sub_7FF4E170BE4(a.digits, len(a), b.digits, len(b))`; if both negative it
  reverses the magnitude result.
- `CZ192::Add(b)`: result is `this + b`, with sign rules: if signs equal, magnitudes are added (the larger-digit-count
  operand is the base; carry propagates through the high digits; the result is written back and the sign is kept).
  If signs differ: compare magnitudes; if `|this| > |b|`, `this = |this| - |b|` (sign kept); if `|this| < |b|`,
  `this = |b| - |this|` and `sign = b.sign`; if equal, the result is zero and `sign = 0`. (Asm/psuedocode uses `~x + 1`
  borrow chains; this is ordinary two's-complement subtraction on the magnitudes.)
- `CZ192::Subtract(b)`: if `this == &b` the result is zero; else negate `b.sign`, `Add`, restore `b.sign`.

Usage pattern: each exact predicate builds 2 to 12 CZ192 values from doubles, multiplies and adds/subtracts them, then
calls `Compare` on two of the results. The final CZ192 value is never reduced; it holds up to 7 digits (224 bits),
enough for a product of 4 values of 2^27 magnitude plus a sum of two such products.

## CIntegralInterval (outward-rounded interval)
Layout: `+0x00 double lo`, `+0x08 double hi` (16 bytes). Interval arithmetic with outward rounding applied only when a
bound exceeds 2^53 in magnitude (below that all values are exact integers):

```c
// one-ulp outward step used for every bound (bit-pattern arithmetic on the double)
double next_down(double x) { // toward -inf
    if (x == 0.0)           return bits(0x8000000000000001);   // -denorm_min
    return (sign(x) ? bits(x)+1 : bits(x)-1);
}
double next_up(double x) {   // toward +inf
    if (x == 0.0)           return bits(1);                    // +denorm_min
    return (sign(x) ? bits(x)-1 : bits(x)+1);
}
void round_out_if_big(double *lo, double *hi) {
    if (fabs(*lo) > 2^53) *lo = next_down(*lo);
    if (fabs(*hi) > 2^53) *hi = next_up(*hi);
}
```

- `CIntegralInterval(double a, double b, double c, double d)`: the interval of `a*d - b*c`. Let `p = a*d`, `q = b*c`
  (double products). Let `p_lo, p_hi` be `p` rounded outward if `|p| > 2^53` (next_down / next_up), similarly `q_lo, q_hi`.
  Result `lo = p_lo - q_hi`, `hi = p_hi - q_lo`, then `round_out_if_big` on the difference. (Asm check: `v7`/`v6` are the
  `q` bounds used for the subtraction.)
- `Add(b)`: `lo += b.lo`, `hi += b.hi`, then `round_out_if_big`.
- `Multiply(b)`: if `this == [0,0]` or `b == [0,0]` the result is `[0,0]`. Otherwise the usual 4-way sign case
  analysis (`[a,b]*[c,d] = [min(ac,ad,bc,bd), max(ac,ad,bc,bd)]`, with the branch structure choosing the endpoints
  from the signs of `a` and `c`), then `round_out_if_big`.

These are used for the double-precision filter stage of the transverse-order comparisons (`*UsingIntervalArithmetic`):
if the interval comparison is decisive (`!= 255`) it is used; otherwise the code falls through to the exact `CZ192` path.

## CLineSegmentIntersection
A value object holding the geometry of two segments and the cached determinants of one intersection test.
Created by `CLineSegmentIntersection()` (calls `Initialize`), reused across calls. Size at least 0x73 bytes.

### Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | `double` | `AB.x` | `A1.x - A0.x` (segment A = AB, from `arg1[0..3] = x0,y0,x1,y1`) |
| +0x08 | `double` | `AB.y` | `A1.y - A0.y` |
| +0x10 | `double` | `CD.x` | `C0.x - C1.x` (**CD is stored reversed**: from D to C, see `PairwiseIntersect`) |
| +0x18 | `double` | `CD.y` | `C0.y - C1.y` |
| +0x20 | `double` | `AC.x` | `C0.x - A0.x` |
| +0x28 | `double` | `AC.y` | `C0.y - A0.y` |
| +0x30 | `double` | `A0.x` | start of AB |
| +0x38 | `double` | `A0.y` | start of AB |
| +0x40 | `double` | `det1` | `det(AB, CD) = AB.x*CD.y - AB.y*CD.x` (computed in `PairwiseIntersect` as `v20`) |
| +0x48 | `double` | `det2` | `det(AC, CD) = AC.x*CD.y - AC.y*CD.x` |
| +0x50 | `double` | `det3` | `det(AB, AC) = AB.x*AC.y - AB.y*AC.x` |
| +0x58 | `int` | `m_kind` | `KIND` 0..3 (see Constants). Reset value 3 |
| +0x5C | `int` | `m_loc1` | `LOCATION` on AB. Reset value 3 |
| +0x60 | `int` | `m_loc2` | `LOCATION` on CD. Reset value 3 |
| +0x64 | `int` | `m_sign1` | sign of det1 (-1/0/1) |
| +0x68 | `int` | `m_sign2` | sign of det2 |
| +0x6C | `int` | `m_sign3` | sign of det3 |
| +0x70 | `BYTE` | `m_exact1` | 1 if det1 was computed in double with all inputs `<= 2^26` (cached double is exact) |
| +0x71 | `BYTE` | `m_exact2` | same for det2 |
| +0x72 | `BYTE` | `m_exact3` | same for det3 |

Reset (`Reset()`): `m_kind = m_loc1 = m_loc2 = 3`; `m_sign1 = m_sign2 = m_sign3 = 0`; `m_exact1..3 = 0`.
`Initialize()` sets only `m_kind = m_loc1 = m_loc2 = 3`. The constructor calls `Initialize`.

Here `A` is the first segment (`arg1`, 4 doubles `x0,y0,x1,y1`), `C` and `D` are the second segment's endpoints
(`arg2`, same layout, `C = (arg2[0], arg2[1])`, `D = (arg2[2], arg2[3])`).

### Methods
- `0x7FF4E0CED30 CLineSegmentIntersection::CLineSegmentIntersection()` calls `Initialize`.
- `0x7FF4E0D0F54 Initialize()` sets kind/loc1/loc2 to 3 (no other fields).
- `0x7FF4E0CED48 Reset()` sets kind/loc1/loc2 to 3, signs to 0, exact flags to 0.

- `0x7FF4E0CED74 CompareDeterminantABDCandDeterminantACDC()` returns `COMPARISON` of `det1` against `det2`:
  if `m_exact1 && m_exact2` the cached doubles are used: `return sign(det1 - det2)` (note: `det1 > det2` gives `1`).
  Otherwise it compares exact products (`CZ64`/`CZ192` of the input coordinates) with the same convention. It is only
  called with `m_sign1 != 0 && m_sign2 != 0` in practice.
- `0x7FF4E0CEDC4 CompareDeterminantABDCandDeterminantABAC()` is the same test for `det2`-vs-`det3`. (It uses `m_exact1`,
  `m_exact3` and the cached `det3` at `+0x50`; the code reads `det3` at `+0x50` and `AB.x` at `+0x00`.)

- `0x7FF4E0CF2C4 static LocatePointRelativeToLine(const double *P0, const double *P1)` (the point is the first
  argument, the line is the second). `v2 = P1.x - P0.x`... i.e. with line direction `(dx,dy) = (P1.x-P0.x, P1.y-P0.y)`
  and `(ex,ey) = (p.x-P0.x, p.y-P0.y)`, returns `sign(dy*ex - dx*ey)`... more exactly `v6 = v5*v2 - v4*v3` with
  `v2 = dx, v3 = dy, v4 = ex, v5 = ey`, so `v6 = ey*dx - ex*dy` = `det(d, e)`; `+1` if positive, `0` if zero, `-1` if
  negative. If any of `|dx|, |dy|, |ex|, |ey|` exceeds 2^26, it returns `ComputeDeterminantExactSign(dx, dy, ex, ey)`.
  Result sign: `+1` means the point is left of the directed line P0->P1 (in these coordinates).

- `0x7FF4E0CF930 PairwiseIntersect(const double *A, const double *C, LOCATION &locAB, LOCATION &locCD)` returns `KIND`.
  The main routine. Steps as implemented:
  1. `Reset()`; `locAB = locCD = 3` (the out params are first set to 3 in the caller's view).
  2. Fill the fields: `AB = A1-A0`; `CD = C0-C1` (note reversed); `AC = C0-A0`; `A0 = A`. With `A = (x0,y0,x1,y1)`, `C` as above.
  3. Bounding-box rejection on x: if `max(A.x0,A.x1) < min(C.x0,C.x1)` or `max(C.x0,C.x1) < min(A.x0,A.x1)`, return 0 (the
     `LABEL_11` path). Same on y (checks use `min`/`max` of `y0,y1` with the sign/swap logic in the code).
  4. Compute `det1, det2, det3` with the 2^26 guard (double, else exact sign); store `m_exact*`, `m_sign*`.
  5. Early outs: `sign1 == -1 && sign2 == 1` or `sign1 == 1 && sign2 == -1` return 0 (no crossing, by the sign pattern
     of the two "AB" determinants). Then `m_sign1 == 1` and det3 pattern rejects (return 0).
  6. Otherwise (the `CompareDeterminantABDC...` tie-break), if `sign3 == 0` (C on the line AB) the collinear branch: the
     region codes of C and D relative to AB (`ComputeRegionWhenPointPIsOnAB`) decide: if `(r1 != 0 || r2 != 0) &&
     !(r1 == 4 && r2 == 4)` the result is `KIND 1` (collinear overlap, guess), otherwise 0.
  7. Otherwise: `KIND = 2` and the locations: `loc1 = (sign2 != 0) ? (cmp != -1) + 1 : 0` (so 0 = start, 1 = interior,
     2 = end, from the comparison of `det1` with `det2`), `loc2 = (sign3 != 0) ? (cmp2 != -1) + 1 : 0`. Store
     `*locAB = loc1`, `*locCD = loc2`, return `KIND`.
  The exact flags ensure all comparisons are decided with exact arithmetic when the double filter fails.

- `0x7FF4E16DEA4 ParameterAlongAB()` returns the parameter `t` in `[0,1]` of the intersection point along AB:
  if `kind != 2` return `-1.0`; if `det1 == 0` return `-1.0`; if `loc1 == 0` return `0.0`; if `loc1 == 2` return `1.0`;
  otherwise `clamp01(det2 / det1)`.
- `0x7FF4E16DF00 ParameterAlongCD()` the same with `loc2` and `det3 / det1`.

- `0x7FF4E16DF58 LocateTransverseIntersectionRelativeToLine(const double *P0, const double *Line)` returns the SIDE of
  the point of intersection (an `SIDEINDICATOR`, -1/0/+1) relative to a line through a point. It uses the 4 orientation
  determinants `ComputeDeterminantExactSign` over offsets `a1[0..7]` (the intersection `AB` and `CD` fields) and, if the
  signs are ambiguous, the `CIntegralInterval` products and then the exact `CZ192` products. It is the pivot for the
  scan converter to decide whether a crossing is above or below a vertex. (Full detail: the code is 220 lines of
  interval/`CZ192` calls; the structure is: 2 signs; if they agree return them; else compare the two intersection
  parameters with interval arithmetic, then exact.)

- `0x7FF4E16E4CC YXSortTransverseIntersectionPair(const CLineSegmentIntersection &a, const CLineSegmentIntersection &b)`
  returns `COMPARISON`: orders two transverse intersections by their point, Y first, then X. Uses
  `GetTransverseIntersectionYSpan` for both. If `y-spans` do not overlap, the one with the lower Y span is less. If
  both are `kind 2`, both locations are `1` (interior), and both points lie on the open segments, the comparison uses
  interval arithmetic (`YXSortTransverseIntersectionPairUsingIntervalArithmetic`), then exact
  (`...UsingExactArithmetic`, 192-bit products). Otherwise `YXSortSpecificPosition`.
- `0x7FF4E16E600 YXSortTransverseIntersectionAndPoint(const CLineSegmentIntersection &a, const double *P)` (void): if the
  point's y lies in `a`'s Y span, it decides whether the intersection and the point are in the same order with a
  sign test on `(P.y - A0.y)` (the cached `det` terms), then the interval and exact versions. Its result is applied by the
  caller (the `YXSortSpecificPosition` path).
- `0x7FF4E16E778 ComputeIntersectionPointYCoordinateInterval(double &lo, double &hi)` computes the y-coordinate
  interval of the intersection point of AB. With `r = det2 / det1` (the AB parameter) and `ylo, yhi` its
  one-ulp bounds (`next_down(r)`, `next_up(r)`):
  ```c
  // AB.y > 0 case shown; AB.y < 0 swaps which ratio bound feeds lo and hi; AB.y == 0 gives lo = hi = A0.y
  lo = next_down( A0.y + next_down(AB.y * ylo_r) );
  hi = next_up  ( A0.y + next_up  (AB.y * yhi_r) );
  ```
  Each product and each sum is widened by one ulp (bit-pattern step, zero handled as +-denorm_min). Used when two
  intersections must be compared along y (`YXSortTransverseIntersectionPair`).
- `0x7FF4E16E9A8 ComputeRegionWhenPointPIsOnAB(double a1, double a2, double a3, double a4)` returns `REGION`.
  `(a1,a2)` is a reference vector and `(a3,a4)` another vector, both parallel to the same line. If `a1 != 0` compare
  along x: if `a1 < 0` the test is `a3 > 0` -> 0 (opposite), `a3 == 0` -> 1, else `a3 <= a1` (beyond) with `a3 == a1` -> 3
  and `a3 < a1` -> 4; if `a1 > 0` the mirror image. If `a1 == 0`, compare along y with `a2`,`a4` the same way. The
  codes: 0 opposite side, 1 zero, 2 strictly between, 3 equal, 4 beyond.
- `0x7FF4E16EA40 YXSortTransverseIntersectionPairUsingIntervalArithmetic(a, b)` and
  `0x7FF4E16EEDC YXSortTransverseIntersectionPairUsingExactArithmetic(a, b)`: the two levels used by
  `YXSortTransverseIntersectionPair`. The interval version builds the x and y intervals of both intersection points
  (`CIntegralInterval` of the determinant ratios) and returns `COMPARISON` when the intervals are disjoint, `0` when they
  are identical points, `255` when undecided. The exact version compares the cross-multiplied CZ192 numerators/denominators
  with `CZ192::Compare` and the sign bookkeeping (`v20`, `v21`), returning `-1/0/1`.
- `0x7FF4E16F380 GetTransverseIntersectionYSpan(double *out2)`: writes `[ymin, ymax]` of the intersection point's Y
  coordinate. With `base = A0.y` (`+0x38`), `t1 = base + AB.y`, `t2 = base + AC.y`... as in the code:
  `ymin = min(A0.y + ..., ...)`, `ymax = max(...)`. Practically it is the interval hull of `{ A0.y, A0.y + AB.y } +
  { 0, CD.y }` evaluated at the intersection (the four values `v2`, `v3`, `v4`, `v5` in the code). Used only for sorting.
- `0x7FF4E16F3F8 GetTransverseIntersectionWhenNotOnOpenSegments(double *out2)` returns `bool`: true iff `kind == 2`; it
  writes the intersection point `(x,y)`. If `loc1 == 0` the point is `A0`; `loc1 == 2` it is `A1 = A0 + AB`; otherwise
  for `loc2 == 2` it is `A0 + AB + (CD ... )`. The point is the absolute coordinate, `x = A0.x + t*AB.x` in the interior
  case computed as `A0.x + AB.x` at ends.
- `0x7FF4E16F4A0 YXSortSpecificPosition(a, b)` returns `COMPARISON`: uses `GetTransverseIntersectionWhenNotOnOpenSegments`
  on both; if both succeed, compares the two points with `YXComparePoints` (Y first, X second, free function in
  `_global.c`); if only one succeeds the other is compared with `YXSortTransverseIntersectionAndPoint`.
- `0x7FF4E16F534 YXSortTransverseIntersectionAndPointUsingIntervalArithmetic(a, P, bool swapped)` returns `COMPARISON` or
  `255`. Uses the two intervals `[AB.x*t]...` built from `CIntegralInterval` of the 2x2 determinants, with the `swapped`
  flag selecting the sign convention for the point (`P` vs the CD endpoint). `255` means undecided.
- `0x7FF4E16F7B4 YXSortTransverseIntersectionAndPointUsingExactArithmetic(a, P, bool swapped)` is the exact version
  (CZ192 products of the 6 coordinates of `a` and `P`), and returns the final `COMPARISON`.
- `0x7FF4E16F9C8 SortTransverseIntersectionsAlongCommonLineSegment(a, b, PAIRING p)` returns `COMPARISON`: dispatches
  on `p` to one of the four Lambda comparators. For `p == 1` and `p == 2`, `b` is first swapped with
  `SetToSwappedTransverseIntersection` into a temporary (so that `b` is viewed from the CD side).
- `0x7FF4E16FA4C LambdaABSortTransverseIntersectionPair(a, b)` returns `char` `COMPARISON` for two intersections
  parameterized along AB. `loc` = `+0x5C`. Cases: both `loc == 0` -> 0 (equal); one `loc == 0` -> the other's loc decides;
  `loc == 2` ends sort after interior ones; if both are `loc == 1` the comparison is `det2_a/det1_a` vs
  `det2_b/det1_b`, done in double when all four `|det|` are `<= 2^26` (`v9 = |a.det2|*|b.det1|` vs `v10 = |b.det2|*|a.det1|`)
  or with `CZ128` products when the two products tie and a magnitude is `>= 2^26`; otherwise
  `LambdaABSortTransverseIntersectionPairUsingIntervalArithmetic` then `...ExactArithmetic`.
- `0x7FF4E16FC00 LambdaCDSortTransverseIntersectionPair(a, b)`: identical to the AB version, using `loc2` (+0x60) and
  `det3` (+0x50) in place of `det2`.
- `0x7FF4E16FDB4 LambdaABSortTransverseIntersectionPairUsingIntervalArithmetic(a, b)` and
  `0x7FF4E170230 LambdaCDSortTransverseIntersectionPairUsingIntervalArithmetic(a, b)`: interval comparison of the two
  parameters (the ratio intervals `[lo,hi]` of `det2/det1` for both), returning `COMPARISON` or `255`.
- `0x7FF4E16FF6C LambdaABSortTransverseIntersectionPairUsingExactArithmetic(a, b)` and
  `0x7FF4E1703F0 LambdaCDSortTransverseIntersectionPairUsingExactArithmetic(a, b)`: exact comparison of
  `det2_a*det1_b` vs `det2_b*det1_a` (with the sign of `det1`) using `CZ192` products of the 6 coordinates, returning
  `-1/0/1`.
- `0x7FF4E170630 SetToSwappedTransverseIntersection(const CLineSegmentIntersection &a)` copies `a` into `this` with the
  roles of AB and CD exchanged: the new `AB` is `-a.CD` (i.e. `a.C - a.D`, sign-flipped), the new `CD` is `-a.AB`, the new
  `AC` is `-a.AC`, the new `A0` is `a.C` (`a.A0 + a.AC` = C0), the determinants are `det1' = -det1`, `det2' = -det3`,
  `det3' = -det2`, signs negated the same way, exact flags `m_exact1' = a.m_exact1`, `m_exact2' = a.m_exact3`, `m_exact3' = a.m_exact2`,
  and kind unchanged, `loc1' = a.loc2`, `loc2' = a.loc1` (both swapped). Note the byte `+0x71` and `+0x72` are swapped too.

### Field offsets used by the sorts (cross-check)
`GetTransverseIntersectionYSpan` reads `+0x38` (A0.y), `+0x28` (AC.y), `+0x08` (AB.y), `+0x18` (CD.y), `+0x30` (A0.x).
The sort comparators read `+0x58` (kind), `+0x5C`/`+0x60` (locs), `+0x64..+0x6C` (signs), `+0x40..+0x50` (dets),
`+0x70..+0x72` (exact flags).

## Relationships
- Called by `CScanner` (sweep, junction and intersection code): `PairwiseIntersect`, the `YXSort*` comparators (to order
  crossings on a scan line), `ParameterAlongAB/CD` (to place a crossing on a segment), `SetToSwappedTransverseIntersection`.
- Uses `ComputeDeterminantExactSign` (`_global.c`, `0x7FF4E16DC30` (5-arg, stores the double determinant) and
  `0x7FF4E16DD4C` (4-arg)): sign of `a*d - b*c` with the 2^53 tie rule above.
- Uses `YXComparePoints` (`_global.c`) and `sub_7FF4E170BE4` / `sub_7FF4E170C9C` (magnitude compare, schoolbook multiply).
- Users of the CZ family: only this namespace and `ComputeDeterminantExactSign` (`_global.c`).

## Open questions
Settled by the layer 2 re-implementation (`src/RobustIntersections.h/.cpp`): every function is transcribed from the asm and
`Diff_ComputeDeterminantExactSign`, `Diff_CZ192` and `Diff_LineSegmentIntersection` compare it with the original bit for bit
(the last over random segment pairs on small grids, including collinear and touching ones, which exercise `KIND 1`).
- The exact-arithmetic threshold is 2^53 (`0x7FF4E189180/188/190`, set by static initializers; the differential harness sets
  them because it does not run the CRT initializers).
- `CZ192::Compare` is the shared comparison of all three digit classes (they all derive from `CZBase`, not from each other).
- `LambdaSortUsingIntervals` returns -255 for "undetermined" where 255 is expected; kept.

