// Globals.md section 5: matrix, vector, point, rectangle and projection helpers. The float expressions keep the
// original's operation order.

#include "MilMath.h"
#include "CMILMatrix.h"
#include "CMilPointAndSize3F.h"
#include "GpPointR.h"
#include "CFloatFPU.h"
#include "Instrumentation.h"
#include "milcore.h"
#include <math.h>

float g_fTranslucent_Draw_Scale = 0.5f;

namespace
{
    // The "empty" relative rectangle of AdjustRelativeRectangle (0x7FF4E181A20).
    const MilPointAndSizeD c_rcEmptyD = { 0.0, 0.0, -1.0, -1.0 };

    // The twelve edges of the box ToD2DVector4Array produces (0x7FF4E17F0C0).
    const UINT c_rgBoxEdges[12][2] =
    {
        { 0, 1 }, { 1, 2 }, { 2, 3 }, { 3, 0 },
        { 1, 5 }, { 5, 6 }, { 6, 2 }, { 6, 7 },
        { 7, 4 }, { 4, 5 }, { 7, 3 }, { 0, 4 },
    };

    // 0x7FF4E0E7FBC sub_7FF4E0E7FBC
    // Adds the projected point (x/w, y/w, z/w) to the bounds; the first point sets them. A point at infinity (w == 0)
    // makes the bounds huge (+-1.7e38).
    void AddProjectedPointToBounds(const D2DVector4 &v, D2DVector3 *pMin, D2DVector3 *pMax, bool *pfFirst)
    {
        if (v.w == 0.0f)
        {
            UINT32 minBits = 0xFEFFFFFF, maxBits = 0x7EFFFFFF;
            float fMin, fMax;
            memcpy(&fMin, &minBits, sizeof(fMin));
            memcpy(&fMax, &maxBits, sizeof(fMax));
            pMin->x = pMin->y = pMin->z = fMin;
            pMax->x = pMax->y = pMax->z = fMax;
            *pfFirst = false;
            return;
        }

        D2DVector3 p(v.x / v.w, v.y / v.w, v.z / v.w);
        if (*pfFirst)
        {
            *pMax = p;
            *pMin = p;
            *pfFirst = false;
            return;
        }

        if (pMin->x > p.x)
            pMin->x = p.x;
        else if (p.x > pMax->x)
            pMax->x = p.x;
        if (pMin->y > p.y)
            pMin->y = p.y;
        else if (p.y > pMax->y)
            pMax->y = p.y;
        if (pMin->z > p.z)
            pMin->z = p.z;
        else if (p.z > pMax->z)
            pMax->z = p.z;
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// D2DMatrix

// 0x7FF4E0B5BDC D2DMatrixIdentity
D2DMatrix *D2DMatrixIdentity(D2DMatrix *pOut)
{
    float *m = pOut->m;
    m[14] = m[13] = m[12] = m[11] = m[9] = m[8] = m[7] = m[6] = m[4] = m[3] = m[2] = m[1] = 0.0f;
    m[15] = m[10] = m[5] = m[0] = 1.0f;
    return pOut;
}

// 0x7FF4E0DE54C D2DMatrixScaling
D2DMatrix *D2DMatrixScaling(D2DMatrix *pOut, float sx, float sy, float sz)
{
    float *m = pOut->m;
    m[0] = sx;
    m[5] = sy;
    m[14] = m[13] = m[12] = 0.0f;
    m[10] = sz;
    m[11] = m[9] = m[8] = m[7] = m[6] = m[4] = m[3] = m[2] = m[1] = 0.0f;
    m[15] = 1.0f;
    return pOut;
}

// 0x7FF4E10FCB8 D2DMatrixTranslation
D2DMatrix *D2DMatrixTranslation(D2DMatrix *pOut, float dx, float dy, float dz)
{
    float *m = pOut->m;
    m[12] = dx;
    m[13] = dy;
    m[11] = m[9] = m[8] = 0.0f;
    m[14] = dz;
    m[7] = m[6] = m[4] = m[3] = m[2] = m[1] = 0.0f;
    m[15] = m[10] = m[5] = m[0] = 1.0f;
    return pOut;
}

// 0x7FF4E16C2E4 D2DMatrixRotationZ
D2DMatrix *D2DMatrixRotationZ(D2DMatrix *pOut, float angle)
{
    float s = sinf(angle);
    float c = cosf(angle);
    float *m = pOut->m;
    m[1] = s;
    m[2] = 0.0f;
    m[3] = 0.0f;
    m[0] = c;
    m[10] = 1.0f;
    m[15] = 1.0f;
    m[5] = c;
    m[6] = 0.0f;
    m[7] = 0.0f;
    m[8] = 0.0f;
    m[4] = -s;
    m[9] = 0.0f;
    m[11] = 0.0f;
    m[12] = 0.0f;
    m[13] = 0.0f;
    m[14] = 0.0f;
    return pOut;
}

// OpenDWM: 10240's D3DXVec3Normalize (0x1801499B8), for D2DMatrixRotationAxis: a vector of length 1 within FLT_EPSILON
// (WithinEpsilon 0x180081194) stays as it is; a length at most FLT_MIN gives 0.
static void NormalizeAxis(float &x, float &y, float &z)
{
    float lengthSquared = x * x + y * y + z * z;
    float delta = lengthSquared - 1.0f;
    if (delta >= -1.1920929e-07f && delta <= 1.1920929e-07f)
        return;
    if (lengthSquared <= 1.1754944e-38f)
    {
        x = y = z = 0.0f;
        return;
    }
    float scale = 1.0f / sqrtf(lengthSquared);
    x *= scale;
    y *= scale;
    z *= scale;
}

// OpenDWM: 10240's D2DMatrixRotationAxis (0x18014979C), D3DX's.
D2DMatrix *D2DMatrixRotationAxis(D2DMatrix *pOut, float x, float y, float z, float angle)
{
    float s = sinf(angle);
    float c = cosf(angle);
    float t = 1.0f - c;
    NormalizeAxis(x, y, z);
    D2DMatrixIdentity(pOut);
    float *m = pOut->m;
    m[0] = x * x * t + c;
    m[1] = z * s + y * x * t;
    m[2] = z * x * t - y * s;
    m[4] = y * x * t - z * s;
    m[5] = y * y * t + c;
    m[6] = x * s + z * y * t;
    m[8] = y * s + z * x * t;
    m[9] = z * y * t - x * s;
    m[10] = z * z * t + c;
    return pOut;
}

// OpenDWM: 10240's D2DMatrixRotationQuaternion (0x18009B5A0), D3DX's, in its order of operations.
D2DMatrix *D2DMatrixRotationQuaternion(D2DMatrix *pOut, float x, float y, float z, float w)
{
    const float x2 = x + x, y2 = y + y, z2 = z + z;
    const float xx = x * x2, yy = y * y2, zz = z * z2;
    const float xy = x * y2, xz = x * z2, yz = y * z2;
    const float wx = w * x2, wy = w * y2, wz = w * z2;
    D2DMatrixIdentity(pOut);
    float *m = pOut->m;
    m[0] = (1.0f - yy) - zz;
    m[1] = xy + wz;
    m[2] = xz - wy;
    m[4] = xy - wz;
    m[5] = (1.0f - xx) - zz;
    m[6] = yz + wx;
    m[8] = xz + wy;
    m[9] = yz - wx;
    m[10] = (1.0f - xx) - yy;
    return pOut;
}

// 0x7FF4E0BA5D0 D2DMatrixMultiply
// pOut = pA * pB; pOut may be either input.
D2DMatrix *D2DMatrixMultiply(D2DMatrix *pOut, const D2DMatrix *pA, const D2DMatrix *pB)
{
    D2DMatrix temp;
    float *r = (pOut == pA || pOut == pB) ? temp.m : pOut->m;
    const float *a = pA->m;
    const float *b = pB->m;

    for (int i = 0; i < 4; ++i)
    {
        for (int j = 0; j < 4; ++j)
        {
            r[4 * i + j] = (((a[4 * i + 0] * b[j]) + (a[4 * i + 1] * b[4 + j])) + (a[4 * i + 2] * b[8 + j]))
                         + (a[4 * i + 3] * b[12 + j]);
        }
    }

    if (r != pOut->m)
        memcpy(pOut, r, sizeof(D2DMatrix));
    return pOut;
}

// 0x7FF4E0EB89C D2DMatrixMultiplyTranspose
// pOut = transpose(pA * pB); pOut may be either input.
D2DMatrix *D2DMatrixMultiplyTranspose(D2DMatrix *pOut, const D2DMatrix *pA, const D2DMatrix *pB)
{
    D2DMatrix temp;
    float *r = (pOut == pA || pOut == pB) ? temp.m : pOut->m;
    const float *a = pA->m;
    const float *b = pB->m;

    for (int i = 0; i < 4; ++i)
    {
        for (int j = 0; j < 4; ++j)
        {
            r[4 * j + i] = (((a[4 * i + 0] * b[j]) + (a[4 * i + 1] * b[4 + j])) + (a[4 * i + 2] * b[8 + j]))
                         + (a[4 * i + 3] * b[12 + j]);
        }
    }

    if (r != pOut->m)
        memcpy(pOut, r, sizeof(D2DMatrix));
    return pOut;
}

// 0x7FF4E0CA8A0 D2DMatrixTranspose
D2DMatrix *D2DMatrixTranspose(D2DMatrix *pOut, const D2DMatrix *pM)
{
    float *r = pOut->m;
    const float *m = pM->m;
    float t;
    t = m[1]; r[1] = m[4]; r[4] = t;
    t = m[2]; r[2] = m[8]; r[8] = t;
    t = m[3]; r[3] = m[12]; r[12] = t;
    t = m[6]; r[6] = m[9]; r[9] = t;
    t = m[7]; r[7] = m[13]; r[13] = t;
    t = m[11]; r[11] = m[14]; r[14] = t;
    if (pOut != pM)
    {
        r[0] = m[0];
        r[5] = m[5];
        r[10] = m[10];
        r[15] = m[15];
    }
    return pOut;
}

// 0x7FF4E0BD87C D2DMatrixIsIdentity
bool D2DMatrixIsIdentity(const D2DMatrix *pM)
{
    const float *m = pM->m;
    return m[0] == 1.0f && m[1] == 0.0f && m[2] == 0.0f && m[3] == 0.0f && m[4] == 0.0f && m[5] == 1.0f
        && m[6] == 0.0f && m[7] == 0.0f && m[8] == 0.0f && m[9] == 0.0f && m[10] == 1.0f && m[11] == 0.0f
        && m[12] == 0.0f && m[13] == 0.0f && m[14] == 0.0f && m[15] == 1.0f;
}

// 0x7FF4E0E7DF0 D2DMatrixDeterminant
// Cofactor expansion along row 0 with the 2x2 minors of rows 2 and 3.
float D2DMatrixDeterminant(const D2DMatrix *pM)
{
    const float *m = pM->m;
    float m8 = m[8];
    float c2323 = (m[10] * m[15]) - (m[11] * m[14]);
    float c1323 = (m[9] * m[15]) - (m[13] * m[11]);
    float c1223 = (m[9] * m[14]) - (m[13] * m[10]);
    float m12 = m[12];
    float c0123 = (m8 * m[13]) - (m12 * m[9]);
    float c0223 = (m8 * m[14]) - (m12 * m[10]);
    float c0323 = (m8 * m[15]) - (m12 * m[11]);
    return (((((m[5] * c2323) - (m[6] * c1323)) + (m[7] * c1223)) * m[0])
            - ((((m[4] * c2323) - (c0323 * m[6])) + (c0223 * m[7])) * m[1]))
         + ((((m[4] * c1323) - (c0323 * m[5])) + (c0123 * m[7])) * m[2])
         - ((((m[4] * c1223) - (c0223 * m[5])) + (c0123 * m[6])) * m[3]);
}

// 0x7FF4E11C6A4 D2DMatrixInverse
// NULL (pOut unchanged) when the matrix is singular or its determinant's inverse is not finite. *pDeterminant (optional)
// receives the determinant. pOut may be pM.
D2DMatrix *D2DMatrixInverse(D2DMatrix *pOut, float *pDeterminant, const D2DMatrix *pM)
{
    const float *a = pM->m;

    float a3 = a[3], a7 = a[7], a15 = a[15], a2 = a[2], a14 = a[14], a11 = a[11], a9 = a[9], a13 = a[13], a10 = a[10];
    float a1 = a[1];
    float s0 = (a[5] * a[0]) - (a[4] * a1);
    float s1 = (a9 * a[0]) - (a[8] * a1);
    float s2 = (a13 * a[0]) - (a[12] * a1);
    float s3 = (a9 * a[4]) - (a[8] * a[5]);
    float s4 = (a13 * a[4]) - (a[12] * a[5]);
    float s5 = (a13 * a[8]) - (a[12] * a9);
    float a6 = a[6];

    float r15 = ((a2 * s3) - (a6 * s1)) + (a10 * s0);
    float r14 = ((a6 * s2) - (a14 * s0)) - (a2 * s4);
    float r13 = ((a2 * s5) - (a10 * s2)) + (a14 * s1);
    float r12 = ((a10 * s4) - (a14 * s3)) - (a6 * s5);
    float r11 = ((s1 * a7) - (s0 * a11)) - (s3 * a3);
    float r10 = ((s4 * a3) - (s2 * a7)) + (s0 * a15);
    float t18 = (s5 * a7) - (s4 * a11);
    float c19 = (a2 * a7) - (a6 * a3);
    float r9 = ((s2 * a11) - (s1 * a15)) - (s5 * a3);
    float r8 = t18 + (s3 * a15);
    float c20 = (a2 * a11) - (a10 * a3);
    float c21 = (a2 * a15) - (a14 * a3);
    float c22 = (a6 * a11) - (a10 * a7);
    float c23 = (a6 * a15) - (a14 * a7);
    float a4 = a[4];
    float c25 = (a10 * a15) - (a14 * a11);
    float r3 = ((c20 * a[5]) - (c19 * a9)) - (c22 * a1);
    float r2 = ((c23 * a1) - (c21 * a[5])) + (c19 * a13);
    float a8 = a[8];
    float r1 = ((c21 * a9) - (c20 * a13)) - (c25 * a1);
    float r0 = ((c25 * a[5]) - (c23 * a9)) + (c22 * a13);
    float r7 = ((c22 * a[0]) - (c20 * a4)) + (c19 * a8);
    float a12 = a[12];
    float r6 = ((c21 * a4) - (c19 * a12)) - (c23 * a[0]);
    float r5 = ((c25 * a[0]) - (c21 * a8)) + (c20 * a12);
    float r4 = ((c23 * a8) - (c22 * a12)) - (c25 * a4);
    float det = (((r3 * a12) + (r2 * a8)) + (r1 * a4)) + (r0 * a[0]);

    if (pDeterminant)
        *pDeterminant = det;
    if (det == 0.0f)
        return nullptr;

    float inv = 1.0f / det;
    if (!_finite(inv))
        return nullptr;

    float *r = pOut->m;
    r[0] = r0 * inv;
    r[4] = inv * r4;
    r[1] = r1 * inv;
    r[5] = inv * r5;
    r[6] = inv * r6;
    r[2] = r2 * inv;
    r[3] = r3 * inv;
    r[8] = r8 * inv;
    r[7] = inv * r7;
    r[9] = r9 * inv;
    r[10] = r10 * inv;
    r[11] = r11 * inv;
    r[12] = r12 * inv;
    r[13] = r13 * inv;
    r[14] = r14 * inv;
    r[15] = r15 * inv;
    return pOut;
}

// 0x7FF4E0E7CD0 D3DXVec4TransformArray
// pOut[i] = pIn[i] * M (row vectors). The binary is specialized for its caller: 8 vectors, 16-byte strides.
D2DVector4 *D3DXVec4TransformArray(D2DVector4 *pOut, UINT cbOutStride, const D2DVector4 *pIn, UINT cbInStride,
                                   const D2DMatrix *pM, UINT count)
{
    D2DVector4 *pResult = pOut;
    const float *m = pM->m;
    for (; count; --count)
    {
        float y = pIn->y, x = pIn->x, z = pIn->z, w = pIn->w;
        D2DVector4 v;
        v.x = ((((y * m[4]) + (x * m[0])) + (z * m[8])) + (w * m[12]));
        v.y = ((((x * m[1]) + (y * m[5])) + (z * m[9])) + (w * m[13]));
        v.w = ((((x * m[3]) + (y * m[7])) + (z * m[11])) + (w * m[15]));
        v.z = ((((x * m[2]) + (y * m[6])) + (z * m[10])) + (w * m[14]));
        *pOut = v;
        pIn = (const D2DVector4 *)((const BYTE *)pIn + cbInStride);
        pOut = (D2DVector4 *)((BYTE *)pOut + cbOutStride);
    }
    return pResult;
}

// 0x7FF4E0ECC44 D3DXComputeBoundingBox
// The binary is specialized for 12-byte strides (its callers' D2DVector3 arrays).
HRESULT D3DXComputeBoundingBox(const D2DVector3 *pPoints, DWORD count, DWORD cbStride, D2DVector3 *pMin,
                               D2DVector3 *pMax)
{
    if (!pPoints || !pMin || !pMax)
        return E_INVALIDARG;

    if (!count)
    {
        *pMin = D2DVector3(0.0f, 0.0f, 0.0f);
        *pMax = D2DVector3(0.0f, 0.0f, 0.0f);
        return S_OK;
    }

    *pMin = *pPoints;
    *pMax = *pPoints;
    const D2DVector3 *p = pPoints;
    for (DWORD i = 1; i < count; ++i)
    {
        p = (const D2DVector3 *)((const BYTE *)p + cbStride);
        if (pMin->x > p->x)
            pMin->x = p->x;
        else if (p->x > pMax->x)
            pMax->x = p->x;
        if (pMin->y > p->y)
            pMin->y = p->y;
        else if (p->y > pMax->y)
            pMax->y = p->y;
        if (pMin->z > p->z)
            pMin->z = p->z;
        else if (p->z > pMax->z)
            pMax->z = p->z;
    }
    return S_OK;
}

// 0x7FF4E0DE5A8 MatrixAppendScale2D
D2DMatrix *MatrixAppendScale2D(D2DMatrix *pM, float sx, float sy)
{
    D2DMatrix scale;
    D2DMatrixScaling(&scale, sx, sy, 1.0f);
    return D2DMatrixMultiply(pM, pM, &scale);
}

// 0x7FF4E11028C MatrixAppendTranslate2D
void MatrixAppendTranslate2D(D2DMatrix *pM, float dx, float dy)
{
    float y = dy + pM->m[13];
    pM->m[12] = dx + pM->m[12];
    pM->m[13] = y;
}

// 0x7FF4E1544B8 MatrixPrependTranslate2D
D2DMatrix *MatrixPrependTranslate2D(D2DMatrix *pM, float dx, float dy)
{
    D2DMatrix translation;
    D2DMatrixTranslation(&translation, dx, dy, 0.0f);
    return D2DMatrixMultiply(pM, &translation, pM);
}

// 0x7FF4E1544E8 MatrixAppendRotate2D
D2DMatrix *MatrixAppendRotate2D(D2DMatrix *pM, float angle)
{
    D2DMatrix rotation;
    D2DMatrixRotationZ(&rotation, angle);
    return D2DMatrixMultiply(pM, pM, &rotation);
}

// ---------------------------------------------------------------------------------------------------------------------
// Points and vectors

// 0x7FF4E0C7FF0 TransformPoint
void TransformPoint(const CBaseMatrix &m, MilPoint2F &pt)
{
    float x = pt.X;
    float y = pt.Y;
    pt.X = ((y * m.m[4]) + (pt.X * m.m[0])) + m.m[12];
    pt.Y = ((y * m.m[5]) + (x * m.m[1])) + m.m[13];
}

// 0x7FF4E11D93C TransformPoint
// The point is transformed in float, then widened.
void TransformPoint(const CMILMatrix &m, const MilPoint2F &pt, GpPointR &ptOut)
{
    float x = ((m.m[4] * pt.Y) + (m.m[0] * pt.X)) + m.m[12];
    ptOut.X = x;
    ptOut.Y = (float)(((m.m[1] * pt.X) + (m.m[5] * pt.Y)) + m.m[13]);
}

// 0x7FF4E16C2C4 D2DVec2Length
float D2DVec2Length(const D2DVector2 *pV)
{
    return sqrtf((pV->x * pV->x) + (pV->y * pV->y));
}

// 0x7FF4E1549F8 Distance
float Distance(MilPoint2F a, MilPoint2F b)
{
    return sqrtf(((a.X - b.X) * (a.X - b.X)) + ((a.Y - b.Y) * (a.Y - b.Y)));
}

// 0x7FF4E16DE78 YXComparePoints
// Orders by y first, then x.
RobustIntersections::COMPARISON YXComparePoints(double x1, double y1, double x2, double y2)
{
    if (y1 > y2)
        return RobustIntersections::GREATER;
    if (y2 > y1)
        return RobustIntersections::LESS;
    if (x1 > x2)
        return RobustIntersections::GREATER;
    if (x2 <= x1)
        return RobustIntersections::EQUAL;
    return RobustIntersections::LESS;
}

// ---------------------------------------------------------------------------------------------------------------------
// Rectangles

// 0x7FF4E0B90C0 RectArea
float RectArea(const MilRectF *pRect)
{
    return (pRect->bottom - pRect->top) * (pRect->right - pRect->left);
}

// 0x7FF4E0B941C RectF_RBFromParallelogramPointsF
// TRUE when the four points (in Transform2DRectToParallelogram's order) form an axis-aligned rectangle; *pRect
// (optional) receives it.
BOOL RectF_RBFromParallelogramPointsF(const MilPoint2F *prgPoints, MilRectF *pRect)
{
    const MilPoint2F *p = prgPoints;
    if (p[0].X == p[3].X && p[0].Y == p[1].Y)
    {
        // Points 0 and 3 share x, 0 and 1 share y.
        if (!pRect)
            return TRUE;
        if (p[3].Y <= p[0].Y)
        {
            pRect->top = p[3].Y;
            pRect->bottom = p[0].Y;
        }
        else
        {
            pRect->top = p[0].Y;
            pRect->bottom = p[3].Y;
        }
        if (p[1].X > p[0].X)
        {
            pRect->left = p[0].X;
            pRect->right = p[1].X;
        }
        else
        {
            pRect->left = p[1].X;
            pRect->right = p[0].X;
        }
        return TRUE;
    }

    if (p[0].Y == p[3].Y && p[0].X == p[1].X)
    {
        if (!pRect)
            return TRUE;
        if (p[1].Y <= p[0].Y)
        {
            pRect->top = p[1].Y;
            pRect->bottom = p[0].Y;
        }
        else
        {
            pRect->top = p[0].Y;
            pRect->bottom = p[1].Y;
        }
        if (p[3].X > p[0].X)
        {
            pRect->left = p[0].X;
            pRect->right = p[3].X;
        }
        else
        {
            pRect->left = p[3].X;
            pRect->right = p[0].X;
        }
        return TRUE;
    }
    return FALSE;
}

// 0x7FF4E1548D0 AreTransformedRectanglesClose
// TRUE when every corner of a is within tolerance of the same corner of b. The binary does not use the matrix.
BOOL AreTransformedRectanglesClose(const CMilRectF *pA, const CMilRectF *pB, const CMILMatrix *pMatrix, float tolerance)
{
    UNREFERENCED_PARAMETER(pMatrix);

    float limit = tolerance * tolerance;
    float dl = pA->left - pB->left;
    float dt = pA->top - pB->top;
    float dr = pA->right - pB->right;
    float db = pA->bottom - pB->bottom;
    const MilPoint2F rgDelta[4] = { { dl, dt }, { dr, dt }, { dr, db }, { dl, db } };
    for (UINT i = 0; i < 4; ++i)
    {
        if ((rgDelta[i].Y * rgDelta[i].Y) + (rgDelta[i].X * rgDelta[i].X) > limit)    // NaN counts as close
            return FALSE;
    }
    return TRUE;
}

// 0x7FF4E148D60 InflateRectF_InPlace
// Grows the rectangle by delta on every side, then snaps it outwards to whole numbers (values of 2^23 and more are
// already whole).
void InflateRectF_InPlace(CMilRectF *pRect, float delta)
{
    float left = pRect->left - delta;
    float top = pRect->top - delta;
    float right = delta + pRect->right;
    float bottom = delta + pRect->bottom;
    pRect->left = left;
    pRect->bottom = bottom;
    pRect->top = top;
    pRect->right = right;

    if (fabsf(left) < 8388608.0f)
        left = (float)(int)floorf(left);
    pRect->left = left;
    if (fabsf(top) < 8388608.0f)
        top = (float)(int)floorf(top);
    pRect->top = top;
    if (fabsf(right) < 8388608.0f)
        right = (float)(int)ceilf(right);
    pRect->right = right;
    if (fabsf(bottom) < 8388608.0f)
        bottom = (float)(int)ceilf(bottom);
    pRect->bottom = bottom;
}

// 0x7FF4E11D058 InflateRectFToPointAndSizeL
// The smallest integer rectangle that contains rc. MILERR_BADNUMBER for an inverted rectangle or coordinates beyond
// +-2^30.
HRESULT InflateRectFToPointAndSizeL(const CMilRectF &rc, MilPointAndSizeL &rcOut)
{
    const float c_flMax = 1073741824.0f;
    // Written as !(a >= b) so that NaN fails like the original's comparisons.
    if (!(rc.right >= rc.left) || !(rc.bottom >= rc.top) || !(rc.left >= -c_flMax) || !(c_flMax >= rc.left)
        || !(rc.top >= -c_flMax) || !(c_flMax >= rc.top) || !(c_flMax >= rc.right) || !(c_flMax >= rc.bottom))
    {
        DoStackCapture(MILERR_BADNUMBER, 246);
        return MILERR_BADNUMBER;
    }

    int left = CFloatFPU::Floor(rc.left);
    rcOut.X = left;
    int top = CFloatFPU::Floor(rc.top);
    rcOut.Y = top;
    rcOut.Width = CFloatFPU::Ceiling(rc.right) - left;
    rcOut.Height = CFloatFPU::Ceiling(rc.bottom) - top;
    return S_OK;
}

// 0x7FF4E0EFC30 AdjustRelativeRectangle
// Maps a rectangle relative to pBounds (0..1) to absolute coordinates; a negative or NaN size or a NaN position gives the
// empty rectangle.
void AdjustRelativeRectangle(const MilPointAndSizeD *pBounds, MilPointAndSizeD *pRect)
{
    if (!(pBounds->Width >= 0.0) || !(pBounds->Height >= 0.0) || pBounds->X != pBounds->X || pBounds->Y != pBounds->Y
        || !(pRect->Width >= 0.0) || !(pRect->Height >= 0.0) || pRect->X != pRect->X || pRect->Y != pRect->Y)
    {
        *pRect = c_rcEmptyD;
        return;
    }

    double width = pRect->Width;
    double height = pRect->Height;
    double y = pRect->Y;
    pRect->X = pRect->X * pBounds->Width + pBounds->X;
    pRect->Y = y * pBounds->Height + pBounds->Y;
    pRect->Width = width * pBounds->Width;
    pRect->Height = height * pBounds->Height;
}

// 0x7FF4E152848 AdjustRelativePoint
// The bounds are narrowed to float first.
void AdjustRelativePoint(const MilPointAndSizeD *pBounds, MilPoint2F *pPoint)
{
    float x = (float)pBounds->X;
    float width = (float)pBounds->Width;
    pPoint->X = (width * pPoint->X) + x;
    float height = (float)pBounds->Height;
    float y = (float)pBounds->Y;
    pPoint->Y = (height * pPoint->Y) + y;
}

// 0x7FF4E0BAAF0 IntersectAliasedBoundsRectFWithSurfaceRect
// Intersects rcSurface with the pixels whose centers (sampled at 1/16 pixel) rcBounds covers. FALSE and a zero rectangle
// when nothing is left. Coordinates beyond +-2^24 do not clip.
bool IntersectAliasedBoundsRectFWithSurfaceRect(const MilRectF &rcBounds, const CMILSurfaceRect &rcSurface,
                                                CMILSurfaceRect *pOut)
{
    const float c_flMax = 16777216.0f;
    const float c_flMin = -16777215.0f;
    bool fResult;

    if (!(c_flMax > rcBounds.left) || !(c_flMax > rcBounds.top) || !(rcBounds.right >= c_flMin)
        || !(rcBounds.bottom >= c_flMin))
    {
        fResult = false;
    }
    else
    {
        *pOut = rcSurface;
        if (rcBounds.left >= c_flMin)
        {
            int left = ((int)floor((double)(rcBounds.left * 16.0f) + 0.5) + 7) >> 4;
            if (left > pOut->left)
                pOut->left = left;
        }
        if (rcBounds.top >= c_flMin)
        {
            int top = ((int)floor((double)(rcBounds.top * 16.0f) + 0.5) + 7) >> 4;
            if (top > pOut->top)
                pOut->top = top;
        }
        if (rcBounds.right < c_flMax)
        {
            int right = ((int)floor((double)(rcBounds.right * 16.0f) + 0.5) + 7) >> 4;
            if (right < pOut->right)
                pOut->right = right;
        }
        if (rcBounds.bottom < c_flMax)
        {
            int bottom = ((int)floor((double)(rcBounds.bottom * 16.0f) + 0.5) + 7) >> 4;
            if (bottom < pOut->bottom)
                pOut->bottom = bottom;
        }
        fResult = !(pOut->right <= pOut->left || pOut->bottom <= pOut->top);
    }

    if (!fResult)
        pOut->SetEmpty();
    return fResult;
}

// 0x7FF4E0BB23C IntersectBoundsRectFWithSurfaceRect
bool IntersectBoundsRectFWithSurfaceRect(const CRectF<CoordinateSpace::DeviceHPC> &rcBounds,
                                         const CMILSurfaceRect &rcSurface, CMILSurfaceRect *pOut)
{
    return IntersectAliasedBoundsRectFWithSurfaceRect(rcBounds, rcSurface, pOut);
}

// 0x7FF4E16D160 ClampRoundedRectangleRadius
// The radius is at most half the extent.
void ClampRoundedRectangleRadius(float extent, float &radius)
{
    float limit = extent * g_fTranslucent_Draw_Scale;
    if (radius > limit)
        radius = limit;
}

// 0x7FF4E16DE4C ClampToZeroOne
// NaN gives 1.
double ClampToZeroOne(double value)
{
    double clamped = 1.0 > value ? value : 1.0;
    return 0.0 > clamped ? 0.0 : clamped;
}

// ---------------------------------------------------------------------------------------------------------------------
// Projection

// 0x7FF4E0E83CC ClipLine4D
// Clips the segment v0-v1 against the planes whose signed distances are in rgDistance0/1 (a negative distance is
// outside; the outcodes have one bit per plane). false when the segment is entirely outside one plane. The binary is
// specialized for two planes.
bool ClipLine4D(DWORD cPlanes, D2DVector4 *pV0, const double *const rgDistance0, DWORD outcode0, D2DVector4 *pV1,
                const double *const rgDistance1, DWORD outcode1)
{
    if (outcode0 & outcode1)
        return false;
    if (!(outcode1 | outcode0))
        return true;

    double t0 = 0.0;
    double t1 = 1.0;
    DWORD bit = 1;
    for (DWORD i = 0; i < cPlanes; ++i, bit *= 2)
    {
        if (!(bit & (outcode1 | outcode0)))
            continue;

        double t = rgDistance0[i] / (rgDistance0[i] - rgDistance1[i]);
        if (bit & outcode0)
        {
            if (t > t0)
                t0 = t;
        }
        else if (t1 > t)
        {
            t1 = t;
        }
        if (t0 > t1)
            return false;
    }

    double x0 = pV0->x, y0 = pV0->y;
    double x1 = pV1->x, y1 = pV1->y, z1 = pV1->z, w1 = pV1->w;
    double z0 = pV0->z, w0 = pV0->w;
    if (outcode0)
    {
        pV0->x = (float)((1.0 - t0) * x0 + x1 * t0);
        pV0->y = (float)((1.0 - t0) * y0 + y1 * t0);
        pV0->z = (float)((1.0 - t0) * z0 + z1 * t0);
        pV0->w = (float)((1.0 - t0) * w0 + w1 * t0);
    }
    if (outcode1)
    {
        pV1->x = (float)((1.0 - t1) * x0 + x1 * t1);
        pV1->y = (float)((1.0 - t1) * y0 + y1 * t1);
        pV1->z = (float)((1.0 - t1) * z0 + z1 * t1);
        pV1->w = (float)((1.0 - t1) * w0 + w1 * t1);
    }
    return true;
}

// 0x7FF4E0E80FC CalcProjectedBounds
// The 2-D bounds of a 3-D box after the projection m: its corners are transformed, its edges clipped against the near
// (w * 0.0001 + z >= 0) and far (w * 1.0001 - z >= 0) planes, and the clipped edges' end points divided by w. Bounds
// that are not finite after the transform leave *pBounds infinite. pDDXY (optional) receives the screen-space lengths of
// the box's x and y edges from corner 0, inverted (CalcEstimatedDDXY).
void CalcProjectedBounds(const CBaseMatrix &m, const CMilPointAndSize3F *pBox, CMilRectF *pBounds, D2DVector2 *pDDXY)
{
    *pBounds = CMilRectF::sc_rcInfinite;

    D2DVector4 rgCorners[8];
    pBox->ToD2DVector4Array(rgCorners);
    D3DXVec4TransformArray(rgCorners, sizeof(D2DVector4), rgCorners, sizeof(D2DVector4), &m, 8);

    for (UINT i = 0; i < 8; ++i)
    {
        const float *p = &rgCorners[i].x;
        for (UINT k = 0; k < 4; ++k)
        {
            if (!(p[k] > -FLT_MAX) || !(FLT_MAX > p[k]))
                return;
        }
    }

    if (pDDXY)
    {
        float x0 = rgCorners[0].x / rgCorners[0].w;
        float y0 = rgCorners[0].y / rgCorners[0].w;
        D2DVector2 v;
        v.x = x0 + (0.0f - (rgCorners[1].x / rgCorners[1].w));
        v.y = y0 + (0.0f - (rgCorners[1].y / rgCorners[1].w));
        float ddx = D2DVec2Length(&v);
        v.x = x0 + (0.0f - (rgCorners[3].x / rgCorners[3].w));
        v.y = y0 + (0.0f - (rgCorners[3].y / rgCorners[3].w));
        float ddy = D2DVec2Length(&v);
        CalcEstimatedDDXY(ddx, ddy, pDDXY);
    }

    bool fFirst = true;
    D2DVector3 vMin(0.0f, 0.0f, 0.0f);
    D2DVector3 vMax(0.0f, 0.0f, 0.0f);

    double rgDistances[8][2];
    DWORD rgOutcodes[8];
    for (UINT i = 0; i < 8; ++i)
    {
        rgDistances[i][0] = (double)rgCorners[i].w * 0.0001 + (double)rgCorners[i].z;
        rgDistances[i][1] = (double)rgCorners[i].w * 1.0001 - (double)rgCorners[i].z;
        DWORD outcode = 0;
        DWORD bit = 1;
        for (UINT k = 0; k < 2; ++k, bit *= 2)
        {
            if (0.0 > rgDistances[i][k])
                outcode |= bit;
        }
        rgOutcodes[i] = outcode;
    }

    for (UINT e = 0; e < ARRAYSIZE(c_rgBoxEdges); ++e)
    {
        UINT a = c_rgBoxEdges[e][0];
        UINT b = c_rgBoxEdges[e][1];
        D2DVector4 v0 = rgCorners[a];
        D2DVector4 v1 = rgCorners[b];
        if (ClipLine4D(2, &v0, rgDistances[a], rgOutcodes[a], &v1, rgDistances[b], rgOutcodes[b]))
        {
            AddProjectedPointToBounds(v0, &vMin, &vMax, &fFirst);
            AddProjectedPointToBounds(v1, &vMin, &vMax, &fFirst);
        }
    }

    pBounds->left = vMin.x;
    pBounds->top = vMin.y;
    pBounds->right = vMax.x;
    pBounds->bottom = vMax.y;
}

// 0x7FF4E11BF30 CalcEstimatedDDXY
void CalcEstimatedDDXY(float ddx, float ddy, D2DVector2 *pDDXY)
{
    pDDXY->y = 1.0f / ddy;
    pDDXY->x = 1.0f / ddx;
}

// 0x7FF4E0EB35C Calc2DBoundsAndIdealSamplingEstimates
// *pOut scales the sample rectangle so that its width and height each become the projected box's diagonal (rounded
// down), the sampling density that keeps the texture sharp. A degenerate dimension (below 2^-23 * 10) gets scale 1.
// pBounds and pDDXY (both optional) receive CalcProjectedBounds' results.
void Calc2DBoundsAndIdealSamplingEstimates(const CMultiOutSpaceMatrix<CoordinateSpace::Local3D> &m,
                                           const CMilPointAndSize3F *pBox,
                                           const CRectF<CoordinateSpace::BaseSampling> *pSampleBounds,
                                           CMatrix<CoordinateSpace::BaseSampling, CoordinateSpace::IdealSampling> *pOut,
                                           CMultiSpaceRectF<CoordinateSpace::PageInPixels, CoordinateSpace::DeviceHPC> *pBounds,
                                           D2DVector2 *pDDXY)
{
    const float c_flEpsilon = 1.1920929e-6f;

    float width = pSampleBounds->right - pSampleBounds->left;
    bool fWidth = !(c_flEpsilon > fabsf(width - 0.0f));
    float height = pSampleBounds->bottom - pSampleBounds->top;
    bool fHeight = !(c_flEpsilon > fabsf(height - 0.0f));

    CMilRectF rcTemp;
    CMilRectF *pRect = pBounds ? static_cast<CMilRectF *>(pBounds) : &rcTemp;
    if (fWidth || fHeight || pBounds || pDDXY)
        CalcProjectedBounds(static_cast<const CBaseMatrix &>(m), pBox, pRect, pDDXY);

    float sx = 1.0f, sy = 1.0f;
    if (fWidth || fHeight)
    {
        float diagonal = sqrtf(((pRect->bottom - pRect->top) * (pRect->bottom - pRect->top))
                               + ((pRect->right - pRect->left) * (pRect->right - pRect->left)));
        if (fabsf(diagonal) < 8388608.0f)
            diagonal = (float)CFloatFPU::Floor(diagonal);
        if (fHeight)
            sy = diagonal / height;
        if (fWidth)
            sx = diagonal / width;
    }
    D2DMatrixScaling(pOut, sx, sy, 1.0f);
}

// ---------------------------------------------------------------------------------------------------------------------
// Miscellaneous

// 0x7FF4E0FD840 RoundToPow2
// The smallest power of two >= n (n > 0; values above 2^31 give 0).
UINT RoundToPow2(UINT n)
{
    UINT bit = 1024;
    if (n > 1024)
        bit = 0x80000000;
    while (!(bit & n))
        bit >>= 1;
    if (n != bit)
        return 2 * bit;
    return bit;
}

// 0x7FF4E0B1CC0 ReverseSList
void ReverseSList(SLIST_ENTRY **ppList)
{
    SLIST_ENTRY *pEntry = *ppList;
    SLIST_ENTRY *pReversed = nullptr;
    while (pEntry)
    {
        SLIST_ENTRY *pNext = pEntry->Next;
        pEntry->Next = pReversed;
        pReversed = pEntry;
        pEntry = pNext;
    }
    *ppList = pReversed;
}

// 0x7FF4E0B2924 ConvertTime
// time * toFrequency / fromFrequency without overflowing the intermediate product.
unsigned __int64 ConvertTime(unsigned __int64 time, unsigned __int64 fromFrequency, unsigned __int64 toFrequency)
{
    return toFrequency * (time / fromFrequency) + toFrequency * (time % fromFrequency) / fromFrequency;
}

// 0x7FF4E1052A0 GpRealInstrinsics::Pow (a thunk to msvcrt's pow)
double GpRealInstrinsics::Pow(double x, double y)
{
    return pow(x, y);
}

// 0x7FF4E0E7B1C CalcHomogeneousClipTo2D
// The transform from homogeneous clip space ([-1, 1] with y up) to the 2-D target.
void CalcHomogeneousClipTo2D(const CMilRectF &rc, const CBaseMatrix &matrix, CBaseMatrix &result)
{
    CMilRectF rcClip(-1.0f, 1.0f, 1.0f, -1.0f);
    CBaseMatrix matClipToRect;
    matClipToRect.InferAffineMatrix(rcClip, rc);
    result.SetToMultiplyResult(matClipToRect, matrix);
}
