#pragma once

// docs/CFloatFPU.md: float-to-int rounding with the SSE conversion (cvtss2si, round to nearest even under the default
// rounding mode) and a correction step, as WPF's CFloatFPU does.

#include "dwmcore.h"
#include <xmmintrin.h>

class CFloatFPU
{
public:
    // cvtss2si: round to nearest, ties to even.
    static int Round(float x) { return _mm_cvtss_si32(_mm_set_ss(x)); }

    static int Floor(float x)
    {
        int i = Round(x);
        return x < (float)i ? i - 1 : i;
    }

    static int Ceiling(float x)
    {
        int i = Round(x);
        return (float)i < x ? i + 1 : i;
    }

    static int LargeRound(float x);

    // The rounding the binary inlines as x + 6291456.25 (1.5 * 2^22 + 1/4, added in double, rounded to float): the
    // integer nearest to x (halves round up) is left in the low mantissa bits, read as (bits << 10) >> 11. Valid for
    // |x| < 2^21. (Name from WPF (guess).)
    static int SmallRound(float x)
    {
        float f = (float)((double)x + 6291456.25);
        int bits;
        memcpy(&bits, &f, sizeof(bits));
        return (bits << 10) >> 11;
    }

    // The integer nearest to x, halves rounded up, as the binary inlines it: SmallRound below 2^20 in magnitude,
    // LargeRound above (CDiagnosticFeedback's counters; 10240's CVisual::CalcEffectiveTransform 0x18002B870 for pixel
    // snapping).
    static int RoundHalvesUp(float x)
    {
        UINT bits;
        memcpy(&bits, &x, sizeof(bits));
        return (bits & 0x7FFFFFFF) > 0x497FFFF0 ? LargeRound(x) : SmallRound(x);
    }
};
