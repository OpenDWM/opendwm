#pragma once

#include "udwm.h"

// docs/D2DVector3.md: 3-component float vector. All arithmetic is single precision.
struct D2DVector3
{
    float x;
    float y;
    float z;

    D2DVector3() = default;
    D2DVector3(float x, float y, float z);

    D2DVector3 &operator/=(float s);
    D2DVector3 operator+(const D2DVector3 &rhs) const;
    D2DVector3 operator-(const D2DVector3 &rhs) const;
    D2DVector3 operator*(float s) const;
    D2DVector3 operator/(float s) const;
};
static_assert(sizeof(D2DVector3) == 12, "D2DVector3 layout");
