// docs/MILMatrix3x2.md

#include "MILMatrix3x2.h"

// 0x7FF4E0B5D54 MILMatrix3x2::SetProduct
// this = a * b; this must not be a or b.
void MILMatrix3x2::SetProduct(const MILMatrix3x2 &a, const MILMatrix3x2 &b)
{
    m_11 = (a.m_11 * b.m_11) + (b.m_21 * a.m_12);
    m_12 = (b.m_22 * a.m_12) + (b.m_12 * a.m_11);
    m_21 = (a.m_22 * b.m_21) + (a.m_21 * b.m_11);
    m_22 = (b.m_22 * a.m_22) + (b.m_12 * a.m_21);
    m_dx = ((a.m_dy * b.m_21) + (a.m_dx * b.m_11)) + b.m_dx;
    m_dy = ((b.m_22 * a.m_dy) + (b.m_12 * a.m_dx)) + b.m_dy;
}

// 0x7FF4E0BFDA0 MILMatrix3x2::SetInverse
// false (this unchanged) when the matrix is singular or the determinant's inverse is not finite.
bool MILMatrix3x2::SetInverse(float m11, float m12, float m21, float m22, float dx, float dy)
{
    float det = (m11 * m22) - (m12 * m21);
    if (det == 0.0f)
        return false;

    float inv = 1.0f / det;
    if (!_finite(inv))
        return false;

    m_11 = inv * m22;
    m_21 = -(inv * m21);
    m_12 = -(inv * m12);
    m_dx = ((m21 * dy) - (m22 * dx)) * inv;
    m_22 = inv * m11;
    m_dy = ((m12 * dx) - (m11 * dy)) * inv;
    return true;
}

// 0x7FF4E0F49F4 MILMatrix3x2::TransformPoints
// In place is allowed. The binary is specialized for 4 points (its callers' parallelograms).
void MILMatrix3x2::TransformPoints(const MilPoint2F *pSrc, MilPoint2F *pDst, UINT count) const
{
    for (; count; --count, ++pSrc, ++pDst)
    {
        float x = pSrc->X;
        float y = pSrc->Y;
        pDst->X = ((y * m_21) + (x * m_11)) + m_dx;
        pDst->Y = ((x * m_12) + (y * m_22)) + m_dy;
    }
}

// 0x7FF4E0F4A60 MILMatrix3x2::Transform2DBounds
// The bounds of the transformed corners (left, top), (right, top), (left, bottom), (right, bottom).
void MILMatrix3x2::Transform2DBounds(const MilRectF &rc, MilRectF &rcOut) const
{
    MilPoint2F rgPoints[4] =
    {
        { rc.left, rc.top },
        { rc.right, rc.top },
        { rc.left, rc.bottom },
        { rc.right, rc.bottom },
    };
    TransformPoints(rgPoints, rgPoints, 4);

    float left = rgPoints[0].X;
    float top = rgPoints[0].Y;
    rcOut.left = left;
    rcOut.top = top;
    rcOut.right = left;
    rcOut.bottom = top;
    for (UINT i = 1; i < 4; ++i)
    {
        float x = rgPoints[i].X;
        if (left > x)
            left = x;
        else if (x > rcOut.right)
            rcOut.right = x;
        float y = rgPoints[i].Y;
        if (top > y)
            top = y;
        else if (y > rcOut.bottom)
            rcOut.bottom = y;
    }
    rcOut.left = left;
    rcOut.top = top;
}
