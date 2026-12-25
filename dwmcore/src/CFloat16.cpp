// docs/CFloat16.md

#include "CFloat16.h"

// 0x7FF4E15C968 CFloat16::CFloat16
// The callers inline the saturation of magnitudes above 0x47FFEFFF (65520) to 0x7FFF.
CFloat16::CFloat16(float f)
{
    UINT32 bits;
    memcpy(&bits, &f, sizeof(bits));
    UINT32 sign = (bits >> 16) & 0x8000;
    UINT32 value = bits & 0x7FFFFFFF;

    if (value > 0x47FFEFFF)
    {
        m_bits = (WORD)(sign | 0x7FFF);
        return;
    }

    if (value >= 0x38800000)
    {
        // Normal: rebias the exponent (127 -> 15) and round to nearest even.
        m_bits = (WORD)(sign | ((((value >> 13) & 1) + value - 0x37FFF001) >> 13));
    }
    else
    {
        // Subnormal (or zero).
        int shift = 113 - (int)(value >> 23);
        UINT32 mantissa = shift >= 24 ? 0 : ((value & 0x7FFFFF) | 0x800000) >> shift;
        m_bits = (WORD)(sign | ((((mantissa >> 13) & 1) + mantissa + 0xFFF) >> 13));
    }
}

// 0x7FF4E15C8D8 CFloat16::operator float
CFloat16::operator float() const
{
    UINT32 h = m_bits;
    UINT32 bits;
    if (h & 0x7C00)
    {
        bits = (((h & 0x7C00) << 13) + 0x38000000) | (((h & 0x3FF) | ((h & 0xFFFF8000) << 3)) << 13);
    }
    else if (h & 0x3FF)
    {
        // Subnormal: normalize the mantissa.
        int exponent = -14;
        UINT32 mantissa = h & 0x3FF;
        while (!(mantissa & 0x400))
        {
            --exponent;
            mantissa *= 2;
        }
        bits = ((UINT32)(exponent + 127) << 23) | (((mantissa | ((h & 0xFFFF8080) << 3)) & ~0x400u) << 13);
    }
    else
    {
        bits = (h & 0xFFFF8000) << 16;
    }

    float f;
    memcpy(&f, &bits, sizeof(f));
    return f;
}
