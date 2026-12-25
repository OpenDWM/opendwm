#pragma once

// docs/GpPointR.md: a point in double precision.

#include "dwmcore.h"

class CMILMatrix;

struct GpPointR
{
    GpPointR() {}
    GpPointR(double x, double y) : X(x), Y(y) {}
    GpPointR(const MilPoint2F &pt, const CMILMatrix *pMatrix);

    double X;
    double Y;
};
static_assert(sizeof(GpPointR) == 16, "GpPointR layout");
