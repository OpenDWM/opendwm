#include "D2DVector2.h"

// 0x7FF72FDF560 D2DVector2::operator+=
D2DVector2 &D2DVector2::operator+=(const D2DVector2 &rhs)
{
    x += rhs.x;
    y += rhs.y;
    return *this;
}

// 0x7FF72FDF590 D2DVector2::operator*=
D2DVector2 &D2DVector2::operator*=(float s)
{
    x *= s;
    y *= s;
    return *this;
}

// 0x7FF72FDF5B0 D2DVector2::operator/=
D2DVector2 &D2DVector2::operator/=(float s)
{
    float r = 1.0f / s;
    x *= r;
    y *= r;
    return *this;
}

// 0x7FF72FDF5DC D2DVector2::operator+
D2DVector2 D2DVector2::operator+(const D2DVector2 &rhs) const
{
    D2DVector2 v = { x + rhs.x, y + rhs.y };
    return v;
}

// 0x7FF72FDF604 D2DVector2::operator*
D2DVector2 D2DVector2::operator*(float s) const
{
    D2DVector2 v = { s * x, s * y };
    return v;
}
