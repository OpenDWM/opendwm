#include "D2DVector3.h"

// 0x7FF72FAC108 D2DVector3::D2DVector3
D2DVector3::D2DVector3(float x, float y, float z)
    : x(x), y(y), z(z)
{
}

// 0x7FF72FDF914 D2DVector3::operator/=
D2DVector3 &D2DVector3::operator/=(float s)
{
    float r = 1.0f / s;
    x *= r;
    y *= r;
    z *= r;
    return *this;
}

// 0x7FF72FDF94C D2DVector3::operator+
D2DVector3 D2DVector3::operator+(const D2DVector3 &rhs) const
{
    return D2DVector3(x + rhs.x, y + rhs.y, z + rhs.z);
}

// 0x7FF72FDF990 D2DVector3::operator-
D2DVector3 D2DVector3::operator-(const D2DVector3 &rhs) const
{
    return D2DVector3(x - rhs.x, y - rhs.y, z - rhs.z);
}

// 0x7FF72FDF9CC D2DVector3::operator*
D2DVector3 D2DVector3::operator*(float s) const
{
    return D2DVector3(s * x, s * y, s * z);
}

// 0x7FF72FDF9FC D2DVector3::operator/
D2DVector3 D2DVector3::operator/(float s) const
{
    float r = 1.0f / s;
    return D2DVector3(r * x, r * y, r * z);
}
