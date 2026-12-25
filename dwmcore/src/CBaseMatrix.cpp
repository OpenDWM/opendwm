// docs/CBaseMatrix.md

#include "CBaseMatrix.h"
#include "MilMath.h"
#include "PixelFormat.h"

// 0x7FF4E0B5C1C CBaseMatrix::SetToIdentity
void CBaseMatrix::SetToIdentity()
{
    D2DMatrixIdentity(this);
}

// 0x7FF4E154480 CBaseMatrix::SetToZeroMatrix
// m[15] stays 1.
void CBaseMatrix::SetToZeroMatrix()
{
    memset(m, 0, sizeof(m));
    m[15] = 1.0f;
}

// 0x7FF4E0BD874 CBaseMatrix::IsIdentity
bool CBaseMatrix::IsIdentity() const
{
    return D2DMatrixIsIdentity(this);
}

// 0x7FF4E0D7540 CBaseMatrix::IsTranslateOrScale
bool CBaseMatrix::IsTranslateOrScale() const
{
    return m[1] == 0.0f && m[2] == 0.0f && m[3] == 0.0f && m[4] == 0.0f && m[6] == 0.0f && m[7] == 0.0f
        && m[8] == 0.0f && m[9] == 0.0f && m[11] == 0.0f;
}

// 0x7FF4E0C3F40 CBaseMatrix::Is2DAxisAlignedPreserving
// The 2-D part is diagonal or anti-diagonal.
bool CBaseMatrix::Is2DAxisAlignedPreserving() const
{
    return (m[1] == 0.0f && m[4] == 0.0f) || (m[0] == 0.0f && m[5] == 0.0f);
}

// 0x7FF4E0BFBDC CBaseMatrix::SetToMultiplyResult
void CBaseMatrix::SetToMultiplyResult(const CBaseMatrix &a, const CBaseMatrix &b)
{
    D2DMatrixMultiply(this, &a, &b);
}

// 0x7FF4E0E3350 CBaseMatrix::Multiply
// this = this * m (this first, then m).
void CBaseMatrix::Multiply(const CBaseMatrix &mat)
{
    D2DMatrixMultiply(this, this, &mat);
}

// 0x7FF4E1544A8 CBaseMatrix::PreMultiply
// this = m * this.
void CBaseMatrix::PreMultiply(const CBaseMatrix &mat)
{
    D2DMatrixMultiply(this, &mat, this);
}

// 0x7FF4E0DE5A0 CBaseMatrix::Scale
void CBaseMatrix::Scale(float sx, float sy)
{
    MatrixAppendScale2D(this, sx, sy);
}

// 0x7FF4E110284 CBaseMatrix::Translate
void CBaseMatrix::Translate(float dx, float dy)
{
    MatrixAppendTranslate2D(this, dx, dy);
}

// 0x7FF4E154470 CBaseMatrix::Rotate
void CBaseMatrix::Rotate(float angle)
{
    MatrixAppendRotate2D(this, angle);
}

// 0x7FF4E10B7C8 CBaseMatrix::SetTranslation
void CBaseMatrix::SetTranslation(float dx, float dy)
{
    m[12] = dx;
    m[13] = dy;
}

// 0x7FF4E11C67C CBaseMatrix::Invert
bool CBaseMatrix::Invert(const CBaseMatrix &src)
{
    float det;
    return D2DMatrixInverse(this, &det, &src) != nullptr;
}

// 0x7FF4E1543F4 CBaseMatrix::SetToInverseOfTranslateOrScale
void CBaseMatrix::SetToInverseOfTranslateOrScale(const CBaseMatrix &src)
{
    m[12] = -(src.m[12] / src.m[0]);
    m[13] = -(src.m[13] / src.m[5]);
    m[0] = 1.0f / src.m[0];
    float m22 = 1.0f / src.m[5];
    m[10] = 1.0f;
    m[15] = 1.0f;
    m[1] = 0.0f;
    m[2] = 0.0f;
    m[3] = 0.0f;
    m[4] = 0.0f;
    m[6] = 0.0f;
    m[7] = 0.0f;
    m[8] = 0.0f;
    m[5] = m22;
    m[9] = 0.0f;
    m[11] = 0.0f;
    m[14] = 0.0f;
}

// 0x7FF4E0C1250 CBaseMatrix::Transform
// In place is allowed.
void CBaseMatrix::Transform(const MilPoint2F *pSrc, MilPoint2F *pDst, UINT count) const
{
    for (; count; --count, ++pSrc, ++pDst)
    {
        float x = pSrc->X;
        float y = pSrc->Y;
        pDst->X = ((y * m[4]) + (x * m[0])) + m[12];
        pDst->Y = ((x * m[1]) + (y * m[5])) + m[13];
    }
}

// 0x7FF4E0B7B20 CBaseMatrix::Transform2DRectToParallelogram
// The corners (left, top), (left, bottom), (right, bottom), (right, top).
void CBaseMatrix::Transform2DRectToParallelogram(const MilRectF &rc, MilPoint2F *const prgPoints) const
{
    float m12l = m[1] * rc.left;
    float m11l = m[0] * rc.left;
    float bottom = rc.bottom;
    float m22t = m[5] * rc.top;
    float m21t = m[4] * rc.top;
    float m22b = bottom * m[5];
    float x0 = (m21t + m11l) + m[12];
    float m21b = bottom * m[4];
    prgPoints[0].Y = (m22t + m12l) + m[13];
    prgPoints[0].X = x0;
    float y1 = m22b + m12l;
    float x1 = m21b + m11l;
    float right = rc.right;
    float m12r = right * m[1];
    float m11r = right * m[0];
    prgPoints[1].X = x1 + m[12];
    prgPoints[1].Y = y1 + m[13];
    prgPoints[3].X = (m11r + m21t) + m[12];
    prgPoints[2].X = (m11r + m21b) + m[12];
    prgPoints[3].Y = (m12r + m22t) + m[13];
    prgPoints[2].Y = (m12r + m22b) + m[13];
}

// 0x7FF4E0B7CD0 CBaseMatrix::Transform2DBounds
// rc and rcOut may be the same.
void CBaseMatrix::Transform2DBounds(const MilRectF &rc, MilRectF &rcOut) const
{
    MilRectF rcCopy = rc;
    MilPoint2F rgPoints[4];
    Transform2DRectToParallelogram(rcCopy, rgPoints);

    float left = rgPoints[0].X, right = rgPoints[0].X;
    float top = rgPoints[0].Y, bottom = rgPoints[0].Y;
    for (int i = 1; i < 4; ++i)
    {
        float x = rgPoints[i].X;
        if (left > x)
            left = x;
        float y = rgPoints[i].Y;
        if (top > y)
            top = y;
        if (x > right)
            right = x;
        if (y > bottom)
            bottom = y;
    }
    rcOut.left = left;
    rcOut.top = top;
    rcOut.right = right;
    rcOut.bottom = bottom;
}

// 0x7FF4E0BBFD4 CBaseMatrix::Transform2DBoundsConservative
// Transform2DBounds, except that a NaN corner gives the infinite rectangle (rc and rcOut must not be the same).
void CBaseMatrix::Transform2DBoundsConservative(const CMilRectF &rc, CMilRectF &rcOut) const
{
    MilPoint2F rgPoints[4];
    Transform2DRectToParallelogram(rc, rgPoints);
    for (int i = 0; i < 4; ++i)
    {
        if (rgPoints[i].X != rgPoints[i].X || rgPoints[i].Y != rgPoints[i].Y)     // NaN
        {
            rcOut = CMilRectF::sc_rcInfinite;
            return;
        }
    }

    float left = rgPoints[0].X, right = rgPoints[0].X;
    float top = rgPoints[0].Y, bottom = rgPoints[0].Y;
    for (int i = 1; i < 4; ++i)
    {
        float x = rgPoints[i].X;
        if (left > x)
            left = x;
        float y = rgPoints[i].Y;
        if (top > y)
            top = y;
        if (x > right)
            right = x;
        if (y > bottom)
            bottom = y;
    }
    rcOut.left = left;
    rcOut.top = top;
    rcOut.right = right;
    rcOut.bottom = bottom;
}

// 0x7FF4E0C45A0 CBaseMatrix::InferAffineMatrix
// The scale and translation that map rcSource onto rcTarget, computed in double.
void CBaseMatrix::InferAffineMatrix(const CMilRectF &rcSource, const CMilRectF &rcTarget)
{
    SetToIdentity();

    double sx = ((double)rcTarget.right - (double)rcTarget.left) / ((double)rcSource.right - (double)rcSource.left);
    m[0] = (float)sx;
    m[12] = (float)((double)rcTarget.left - (double)rcSource.left * sx);

    double sy = ((double)rcTarget.bottom - (double)rcTarget.top) / ((double)rcSource.bottom - (double)rcSource.top);
    m[5] = (float)sy;
    m[13] = (float)((double)rcTarget.top - (double)rcSource.top * sy);
}

// 0x7FF4E0EC9D0 CBaseMatrix::GetScaleDimensions
// The lengths of the two 2-D row vectors; a NaN length is reported as 0.
void CBaseMatrix::GetScaleDimensions(float *psx, float *psy) const
{
    float sx = sqrtf((m[0] * m[0]) + (m[1] * m[1]));
    float sy = sqrtf((m[4] * m[4]) + (m[5] * m[5]));
    if (sx != sx)
        sx = 0.0f;
    if (sy != sy)
        sy = 0.0f;
    *psx = sx;
    *psy = sy;
}

// 0x7FF4E0EC958 CBaseMatrix::ComputePrefilteringDimensions
void CBaseMatrix::ComputePrefilteringDimensions(UINT width, UINT height, float scale, UINT &widthOut,
                                                UINT &heightOut) const
{
    if (scale > 0.0f)
    {
        float inverse = 1.0f / scale;
        float sx, sy;
        GetScaleDimensions(&sx, &sy);
        if (inverse >= sx)
            ComputePrefilteredSize(width, inverse, sx, width);
        if (inverse >= sy)
            ComputePrefilteredSize(height, inverse, sy, height);
    }
    widthOut = width;
    heightOut = height;
}
