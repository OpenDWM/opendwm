// docs/CFloatFPU.md

#include "CFloatFPU.h"

// 0x7FF4E16B75C CFloatFPU::LargeRound
// Round half up: the nearest-even result moves up when x was exactly halfway above it.
int CFloatFPU::LargeRound(float x)
{
    int i = Round(x);
    return ((float)i - x <= -0.5f) ? i + 1 : i;
}
