// docs/GpPointR.md

#include "GpPointR.h"
#include "MilMath.h"

// 0x7FF4E0D0B18 GpPointR::GpPointR
// The point, transformed by pMatrix when there is one.
GpPointR::GpPointR(const MilPoint2F &pt, const CMILMatrix *pMatrix)
{
    X = pt.X;
    Y = pt.Y;
    if (pMatrix)
        TransformPoint(*pMatrix, pt, *this);
}
