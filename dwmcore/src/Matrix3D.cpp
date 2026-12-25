// OpenDWM: Matrix3D.h (../docs/dcomp-plan.md D4).

#include "Matrix3D.h"

#include <float.h>

#include "CShape.h"
#include "MilMath.h"

namespace
{
// w at or below this is at or behind the eye.
const float c_rMinW = 1e-6f;

struct HomogeneousPoint
{
    float x, y, w;
};

HomogeneousPoint Transform(const CBaseMatrix &m, float x, float y)
{
    return {x * m.m[0] + y * m.m[4] + m.m[12], x * m.m[1] + y * m.m[5] + m.m[13], x * m.m[3] + y * m.m[7] + m.m[15]};
}

void Include(CMilRectF *prc, bool *pfAny, const HomogeneousPoint &p)
{
    float x = p.x / p.w;
    float y = p.y / p.w;
    if (!*pfAny)
    {
        *prc = CMilRectF(x, y, x, y);
        *pfAny = true;
        return;
    }
    prc->left = x < prc->left ? x : prc->left;
    prc->top = y < prc->top ? y : prc->top;
    prc->right = x > prc->right ? x : prc->right;
    prc->bottom = y > prc->bottom ? y : prc->bottom;
}
}

void Matrix3D::SetToTranslation(CBaseMatrix *pMatrix, float x, float y, float z)
{
    pMatrix->SetToIdentity();
    pMatrix->m[12] = x;
    pMatrix->m[13] = y;
    pMatrix->m[14] = z;
}

bool Matrix3D::IsProjective(const CBaseMatrix &matrix)
{
    return matrix.m[3] != 0.0f || matrix.m[7] != 0.0f;
}

bool Matrix3D::KeepsPlane(const CBaseMatrix &matrix)
{
    return matrix.m[2] == 0.0f && matrix.m[6] == 0.0f && matrix.m[14] == 0.0f;
}

void Matrix3D::NormalizeW(CBaseMatrix *pMatrix)
{
    float w = pMatrix->m[15];
    if (w > 0.0f && w != 1.0f)
    {
        for (float &value : pMatrix->m)
            value /= w;
        pMatrix->m[15] = 1.0f;
    }
}

bool Matrix3D::TransformPoint(const CBaseMatrix &matrix, float x, float y, MilPoint2F *pPoint)
{
    HomogeneousPoint p = Transform(matrix, x, y);
    if (!(p.w > c_rMinW))
        return false;
    pPoint->X = p.x / p.w;
    pPoint->Y = p.y / p.w;
    return true;
}

void Matrix3D::TransformBounds(const CBaseMatrix &matrix, const CMilRectF &rc, CMilRectF *prcOut)
{
    if (rc.IsInfinite())
    {
        *prcOut = CMilRectF::sc_rcInfinite;
        return;
    }
    const HomogeneousPoint rgCorners[4] = {Transform(matrix, rc.left, rc.top), Transform(matrix, rc.right, rc.top),
                                           Transform(matrix, rc.right, rc.bottom), Transform(matrix, rc.left, rc.bottom)};
    // The quadrilateral cut at w = c_rMinW (Sutherland-Hodgman with one plane), each point divided by its w.
    CMilRectF rcBounds(0.0f, 0.0f, 0.0f, 0.0f);
    bool fAny = false;
    for (UINT i = 0; i < 4; ++i)
    {
        const HomogeneousPoint &a = rgCorners[i];
        const HomogeneousPoint &b = rgCorners[(i + 1) % 4];
        bool fInA = a.w > c_rMinW;
        bool fInB = b.w > c_rMinW;
        if (fInA)
            Include(&rcBounds, &fAny, a);
        if (fInA != fInB)
        {
            float t = (c_rMinW - a.w) / (b.w - a.w);
            HomogeneousPoint cut = {a.x + t * (b.x - a.x), a.y + t * (b.y - a.y), c_rMinW};
            Include(&rcBounds, &fAny, cut);
        }
    }
    *prcOut = fAny ? rcBounds : CMilRectF(0.0f, 0.0f, 0.0f, 0.0f);
}

bool Matrix3D::TransformRectToQuad(const CBaseMatrix &matrix, const CMilRectF &rc, MilPoint2F *prgCorners)
{
    return TransformPoint(matrix, rc.left, rc.top, &prgCorners[0]) &&
           TransformPoint(matrix, rc.right, rc.top, &prgCorners[1]) &&
           TransformPoint(matrix, rc.right, rc.bottom, &prgCorners[2]) &&
           TransformPoint(matrix, rc.left, rc.bottom, &prgCorners[3]);
}

void Matrix3D::ProjectShape(const CBaseMatrix &matrix, CShape *pShape)
{
    CMilRectF rcLocal;
    if (FAILED(pShape->GetTightBounds(rcLocal)))
        rcLocal = CMilRectF::sc_rcInfinite;
    bool fInFront = true;
    for (UINT i = 0; fInFront && i < pShape->GetFigureCount(); ++i)
    {
        CFigureData &figure = pShape->GetModifyFigure(i);
        MilPoint2F *pPoints = figure.m_points.GetDataBuffer();
        for (UINT j = 0; fInFront && j < figure.m_points.GetCount(); ++j)
            fInFront = TransformPoint(matrix, pPoints[j].X, pPoints[j].Y, &pPoints[j]);
    }
    if (fInFront)
        return;
    CMilRectF rcFront;
    TransformBounds(matrix, rcLocal, &rcFront);
    pShape->Reset(false);
    if (!rcFront.IsEmpty())
        pShape->AddRect(rcFront, nullptr);
}

bool Matrix3D::IsFacingUser(const CBaseMatrix &matrix)
{
    float rDeterminant = D2DMatrixDeterminant(&matrix);
    const float *m = matrix.m;
    if (rDeterminant == 0.0f || !_finite(1.0f / rDeterminant))
        return m[0] * m[5] - m[1] * m[4] > 0.0f;        // 19041's walk (0x18007C2FB); 10240: false
    float rPlane = (m[4] * m[3] - m[0] * m[7]) * m[13] + (m[1] * m[7] - m[3] * m[5]) * m[12] +
                   (m[0] * m[5] - m[4] * m[1]) * m[15];
    return (rPlane < 0.0f) == (rDeterminant < 0.0f);
}
