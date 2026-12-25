#pragma once

// docs/MILMatrix3x2.md: the 2-D affine matrix in six floats {m11, m12, m21, m22, dx, dy} (row vectors, like CBaseMatrix).

#include "TMilRect.h"

class MILMatrix3x2
{
public:
    void SetProduct(const MILMatrix3x2 &a, const MILMatrix3x2 &b);
    bool SetInverse(float m11, float m12, float m21, float m22, float dx, float dy);
    void TransformPoints(const MilPoint2F *pSrc, MilPoint2F *pDst, UINT count) const;
    void Transform2DBounds(const MilRectF &rc, MilRectF &rcOut) const;

    float m_11, m_12, m_21, m_22, m_dx, m_dy;
};
static_assert(sizeof(MILMatrix3x2) == 24, "MILMatrix3x2 layout");
