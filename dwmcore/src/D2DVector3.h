#pragma once

// docs/D2DVector3.md: the float vectors of the D2D-style math (D2DVector2 and D2DVector4 have no methods of their own).

#include "dwmcore.h"

struct D2DVector2
{
    float x, y;
};

struct D2DVector3
{
    D2DVector3() {}
    D2DVector3(float x, float y, float z);

    float x, y, z;
};

struct D2DVector4
{
    float x, y, z, w;
};

static_assert(sizeof(D2DVector2) == 8, "D2DVector2 layout");
static_assert(sizeof(D2DVector3) == 12, "D2DVector3 layout");
static_assert(sizeof(D2DVector4) == 16, "D2DVector4 layout");
