// docs/TMilRect.md

#include "TMilRect.h"

// 0x7FF4E18CE10
template <>
const TMilRect<float, MilRectF, RectUniqueness::NotNeeded> TMilRect<float, MilRectF, RectUniqueness::NotNeeded>::sc_rcInfinite(
    -FLT_MAX, -FLT_MAX, FLT_MAX, FLT_MAX);

// 0x7FF4E18CF08: +-2^24, the range of integers a float holds exactly.
template <>
const TMilRect<int, RECT, RectUniqueness::_CMILSurfaceRect_> TMilRect<int, RECT, RectUniqueness::_CMILSurfaceRect_>::sc_rcInfinite(
    -0x1000000, -0x1000000, 0x1000000, 0x1000000);
