#pragma once

// docs/CFloat16.md: an IEEE binary16 value (the DirectXMath conversions: round to nearest, values above 65504 saturate
// to 0x7FFF, no infinities or NaN).

#include "dwmcore.h"

class CFloat16
{
public:
    CFloat16() {}
    explicit CFloat16(float f);
    operator float() const;

    WORD m_bits;
};
static_assert(sizeof(CFloat16) == 2, "CFloat16 layout");
