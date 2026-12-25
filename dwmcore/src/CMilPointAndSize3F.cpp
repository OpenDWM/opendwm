// docs/CMilPointAndSize3F.md

#include "CMilPointAndSize3F.h"

// 0x7FF4E106D70 (the dynamic initializer of sc_boxEmpty: the box from (0, 0, 0) to (0, 0, 0))
const CMilPointAndSize3F CMilPointAndSize3F::sc_boxEmpty = { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };

// 0x7FF4E0E7C10 CMilPointAndSize3F::ToD2DVector4Array
// The corners as homogeneous points (w = 1): the near face (x, y), (x+dx, y), (x+dx, y+dy), (x, y+dy) at z, then the
// same four at z + dz.
void CMilPointAndSize3F::ToD2DVector4Array(D2DVector4 (&rgCorners)[8]) const
{
    rgCorners[0].x = X;
    rgCorners[0].y = Y;
    rgCorners[0].w = 1.0f;
    rgCorners[0].z = Z;
    rgCorners[1].x = LengthX + X;
    rgCorners[1].y = Y;
    rgCorners[1].w = 1.0f;
    rgCorners[1].z = Z;
    rgCorners[2].x = LengthX + X;
    rgCorners[2].y = Y + LengthY;
    rgCorners[2].w = 1.0f;
    rgCorners[2].z = Z;
    rgCorners[3].x = X;
    rgCorners[3].y = Y + LengthY;
    rgCorners[3].w = 1.0f;
    rgCorners[3].z = Z;
    for (int i = 0; i < 4; ++i)
    {
        rgCorners[4 + i].x = rgCorners[i].x;
        rgCorners[4 + i].y = rgCorners[i].y;
        rgCorners[4 + i].z = rgCorners[i].z + LengthZ;
        rgCorners[4 + i].w = 1.0f;
    }
}
