#pragma once

// docs/CMilPointAndSize3F.md: a 3-D box (origin and extents).

#include "D2DVector3.h"

class CMilPointAndSize3F
{
public:
    void ToD2DVector4Array(D2DVector4 (&rgCorners)[8]) const;

    static const CMilPointAndSize3F sc_boxEmpty;    // 0x7FF4E1891F0 all zero

    float X, Y, Z;
    float LengthX, LengthY, LengthZ;
};
static_assert(sizeof(CMilPointAndSize3F) == 24, "CMilPointAndSize3F layout");
