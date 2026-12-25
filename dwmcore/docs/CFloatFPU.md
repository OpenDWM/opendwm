# CFloatFPU

**Base:** none (static helper) · **Size:** n/a. **Source:** `export/classes/CFloatFPU.c` (1 function, `LargeRound` `0x7FF4E16B75C`).

## Purpose
A rounding helper for `float` values that the geometry code uses where the integer conversion of the FPU's default
mode is not wanted. Its behaviour is specific and not symmetric; re-implement it exactly.

## Method
`static int LargeRound(float a)` (the decompiled version computes the result in `int`):
```c
t = (float)(int)a - a;                 // minus the fractional part, toward zero
result = (int)a;
if (t <= -0.5f) result += 1;           // only when the fraction is >= 0.5 (a positive fraction)
return result;
```
Concretely:
- `a = 2.7` gives `t = -0.7 <= -0.5`, so the result is `3` (round half up for positive values with fraction >= 0.5).
- `a = 2.3` gives `2`.
- `a = -2.7` gives `(int)a = -2` and `t = 0.7`, so the result is `-2` (truncation toward zero for negative values; the
  rounding branch never fires for negative inputs).

So `LargeRound(a) = trunc(a) + [a > 0 and frac(a) >= 0.5]`.

`static int SmallRound(float a)` and `static int RoundHalvesUp(float a)` (`src/CFloatFPU.h`): the nearest integer, halves
up, as the binary inlines it: `SmallRound` below 2^20 in magnitude, `LargeRound` above (`RoundHalvesUp` picks by the
float's bits, `(bits & 0x7FFFFFFF) > 0x497FFFF0`). `CDiagnosticFeedback`'s counters use it, and OpenDWM's pixel snapping
(`CMilVisual::GetWalkOffset`, `../../docs/dcomp-plan.md` D7b), as 10240's `CVisual::CalcEffectiveTransform`
(0x18002B870) does.

## Open questions
1. The name `LargeRound` suggests use with large magnitudes; the binary's callers should be checked for the intended range.
