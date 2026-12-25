#pragma once

#include "udwm.h"

// docs/D2DVector2.md: 2-component float vector. All arithmetic is single precision.
struct D2DVector2
{
    float x;
    float y;

    D2DVector2 &operator+=(const D2DVector2 &rhs);
    D2DVector2 &operator*=(float s);
    D2DVector2 &operator/=(float s);
    D2DVector2 operator+(const D2DVector2 &rhs) const;
    D2DVector2 operator*(float s) const;
};
static_assert(sizeof(D2DVector2) == 8, "D2DVector2 layout");
