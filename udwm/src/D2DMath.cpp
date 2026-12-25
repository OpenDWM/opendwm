#include "D2DMath.h"

// |w - 1| test used by the homogeneous divides and by D3DXVec3Normalize (__real@34000000 = 2^-23).
static inline bool IsNotOne(float v)
{
    float d = v - 1.0f;
    return d < -FLT_EPSILON || d > FLT_EPSILON;
}

// 0x7FF72FBC25C D2DMatrixIdentity
D2DMatrix *D2DMatrixIdentity(D2DMatrix *pOut)
{
    float *m = pOut->m;
    m[1] = m[2] = m[3] = m[4] = 0.0f;
    m[6] = m[7] = m[8] = m[9] = 0.0f;
    m[11] = m[12] = m[13] = m[14] = 0.0f;
    m[0] = m[5] = m[10] = m[15] = 1.0f;
    return pOut;
}

// 0x7FF72FAD418 D2DMatrixTranslation
D2DMatrix *D2DMatrixTranslation(D2DMatrix *pOut, float x, float y, float z)
{
    D2DMatrixIdentity(pOut);
    pOut->m[12] = x;
    pOut->m[13] = y;
    pOut->m[14] = z;
    return pOut;
}

// 0x7FF72FAC950 D2DMatrixScaling
D2DMatrix *D2DMatrixScaling(D2DMatrix *pOut, float sx, float sy, float sz)
{
    D2DMatrixIdentity(pOut);
    pOut->m[0] = sx;
    pOut->m[5] = sy;
    pOut->m[10] = sz;
    return pOut;
}

// 0x7FF72FE0208 D2DMatrixRotationZ
D2DMatrix *D2DMatrixRotationZ(D2DMatrix *pOut, float angle)
{
    float s = sinf(angle);
    float c = cosf(angle);
    D2DMatrixIdentity(pOut);
    pOut->m[0] = c;
    pOut->m[1] = s;
    pOut->m[4] = -s;
    pOut->m[5] = c;
    return pOut;
}

// 0x7FF72FAC9C8 D2DMatrixRotationQuaternion
D2DMatrix *D2DMatrixRotationQuaternion(D2DMatrix *pOut, const D2DQuaternion *pQ)
{
    float x = pQ->x, y = pQ->y, z = pQ->z, w = pQ->w;
    float *m = pOut->m;

    m[3] = m[7] = m[11] = 0.0f;
    m[12] = m[13] = m[14] = 0.0f;
    m[15] = 1.0f;

    float yy2 = y * (y + y);
    float wx2 = w * (x + x);
    float xy2 = x * (y + y);
    float oneMinusXx2 = 1.0f - x * (x + x);
    float z2 = z + z;
    float wy2 = w * (y + y);
    float zz2 = z * (z + z);
    float xz2 = x * z2;
    float wz2 = w * z2;

    m[0] = (1.0f - yy2) - zz2;
    m[1] = xy2 + wz2;
    m[2] = xz2 - wy2;
    m[4] = xy2 - wz2;
    m[5] = oneMinusXx2 - zz2;
    m[6] = y * z2 + wx2;
    m[8] = xz2 + wy2;
    m[9] = y * z2 - wx2;
    m[10] = oneMinusXx2 - yy2;
    return pOut;
}

// 0x7FF72FAC28C D3DXQuaternionRotationYawPitchRoll
D2DQuaternion *D3DXQuaternionRotationYawPitchRoll(D2DQuaternion *pOut, float yaw, float pitch, float roll)
{
    float sr = sinf(roll * 0.5f);
    float cr = cosf(roll * 0.5f);
    float sp = sinf(pitch * 0.5f);
    float cp = cosf(pitch * 0.5f);
    float sy = sinf(yaw * 0.5f);
    float cy = cosf(yaw * 0.5f);

    pOut->x = (cy * sp) * cr + (sy * cp) * sr;
    pOut->y = (sy * cp) * cr - (cy * sp) * sr;
    pOut->w = (sy * sp) * sr + (cy * cp) * cr;
    pOut->z = (cy * cp) * sr - (sy * sp) * cr;
    return pOut;
}

// 0x7FF72FAC998 D2DMatrixRotationYawPitchRoll
D2DMatrix *D2DMatrixRotationYawPitchRoll(D2DMatrix *pOut, float yaw, float pitch, float roll)
{
    D2DQuaternion q;
    D3DXQuaternionRotationYawPitchRoll(&q, yaw, pitch, roll);
    D2DMatrixRotationQuaternion(pOut, &q);
    return pOut;
}

// 0x7FF72FAD018 D2DMatrixMultiply
// pOut = pA * pB; pOut may alias either input.
D2DMatrix *D2DMatrixMultiply(D2DMatrix *pOut, const D2DMatrix *pA, const D2DMatrix *pB)
{
    D2DMatrix tmp;
    float *r = (pOut == pA || pOut == pB) ? tmp.m : pOut->m;
    const float *a = pA->m;
    const float *b = pB->m;

    for (int row = 0; row < 4; ++row)
    {
        const float *ar = a + 4 * row;
        for (int col = 0; col < 4; ++col)
            r[4 * row + col] = ((ar[1] * b[4 + col] + ar[0] * b[col]) + ar[2] * b[8 + col]) + ar[3] * b[12 + col];
    }

    if (r != pOut->m)
        memcpy(pOut, r, sizeof(D2DMatrix));
    return pOut;
}

// 0x7FF72FABE34 D2DMatrixPerspectiveRH
D2DMatrix *D2DMatrixPerspectiveRH(D2DMatrix *pOut, float w, float h, float zn, float zf)
{
    float *m = pOut->m;
    memset(m, 0, sizeof(D2DMatrix));
    m[0] = (zn * 2.0f) / w;
    m[5] = (zn * 2.0f) / h;
    float q = zf / (zn - zf);
    m[10] = q;
    m[11] = -1.0f;
    m[14] = q * zn;
    return pOut;
}

// 0x7FF72FAC120 D2DMatrixLookAtRH
D2DMatrix *D2DMatrixLookAtRH(D2DMatrix *pOut, const D2DVector3 *pEye, const D2DVector3 *pAt, const D2DVector3 *pUp)
{
    D2DVector3 zaxis, xaxis, yaxis;
    D3DXVec3Subtract(&zaxis, pEye, pAt);
    D3DXVec3Normalize(&zaxis, &zaxis);
    D3DXVec3Cross(&xaxis, pUp, &zaxis);
    D3DXVec3Normalize(&xaxis, &xaxis);
    D3DXVec3Cross(&yaxis, &zaxis, &xaxis);

    float *m = pOut->m;
    m[0] = xaxis.x;  m[1] = yaxis.x;  m[2] = zaxis.x;   m[3] = 0.0f;
    m[4] = xaxis.y;  m[5] = yaxis.y;  m[6] = zaxis.y;   m[7] = 0.0f;
    m[8] = xaxis.z;  m[9] = yaxis.z;  m[10] = zaxis.z;  m[11] = 0.0f;
    m[12] = -D3DXVec3Dot(&xaxis, pEye);
    m[13] = -D3DXVec3Dot(&yaxis, pEye);
    m[14] = -D3DXVec3Dot(&zaxis, pEye);
    m[15] = 1.0f;
    return pOut;
}

// 0x7FF72FBD5D4 D3DXVec2TransformCoord
D2DVector2 *D3DXVec2TransformCoord(D2DVector2 *pOut, const D2DVector2 *pV, const D2DMatrix *pM)
{
    const float *m = pM->m;
    float x = pV->x, y = pV->y;
    D2DVector2 r;
    r.x = (y * m[4] + x * m[0]) + m[12];
    r.y = (x * m[1] + y * m[5]) + m[13];
    float w = (x * m[3] + y * m[7]) + m[15];
    *pOut = r;
    if (IsNotOne(w))
        *pOut /= w;
    return pOut;
}

// 0x7FF72FABD7C D3DXVec3Cross
D2DVector3 *D3DXVec3Cross(D2DVector3 *pOut, const D2DVector3 *pA, const D2DVector3 *pB)
{
    D2DVector3 r;
    r.x = pB->z * pA->y - pB->y * pA->z;
    r.y = pB->x * pA->z - pA->x * pB->z;
    r.z = pA->x * pB->y - pB->x * pA->y;
    *pOut = r;
    return pOut;
}

// 0x7FF72FABDFC D3DXVec3Subtract
D2DVector3 *D3DXVec3Subtract(D2DVector3 *pOut, const D2DVector3 *pA, const D2DVector3 *pB)
{
    pOut->x = pA->x - pB->x;
    pOut->y = pA->y - pB->y;
    pOut->z = pA->z - pB->z;
    return pOut;
}

// 0x7FF72FAC260 D3DXVec3Dot
float D3DXVec3Dot(const D2DVector3 *pA, const D2DVector3 *pB)
{
    return (pA->y * pB->y + pA->x * pB->x) + pA->z * pB->z;
}

// 0x7FF72FACB90 D3DXVec3LengthSq
float D3DXVec3LengthSq(const D2DVector3 *pV)
{
    return (pV->x * pV->x + pV->y * pV->y) + pV->z * pV->z;
}

// 0x7FF72FACB30 D3DXVec3Normalize
D2DVector3 *D3DXVec3Normalize(D2DVector3 *pOut, const D2DVector3 *pV)
{
    float lenSq = D3DXVec3LengthSq(pV);
    if (IsNotOne(lenSq))
    {
        if (lenSq <= FLT_MIN)
            *pOut = D2DVector3(0.0f, 0.0f, 0.0f);
        else
            *pOut = *pV / sqrtf(lenSq);
    }
    else if (pOut != pV)
    {
        *pOut = *pV;
    }
    return pOut;
}

// 0x7FF72FDF624 D3DXVec3BaryCentric
D2DVector3 *D3DXVec3BaryCentric(D2DVector3 *pOut, const D2DVector3 *pA, const D2DVector3 *pB, const D2DVector3 *pC,
                                float f, float g)
{
    pOut->x = ((pB->x - pA->x) * f + pA->x) + (pC->x - pA->x) * g;
    pOut->y = ((pB->y - pA->y) * f + pA->y) + (pC->y - pA->y) * g;
    pOut->z = ((pB->z - pA->z) * f + pA->z) + (pC->z - pA->z) * g;
    return pOut;
}

// 0x7FF72FDF6B8 D3DXVec3TransformCoord
D2DVector3 *D3DXVec3TransformCoord(D2DVector3 *pOut, const D2DVector3 *pV, const D2DMatrix *pM)
{
    const float *m = pM->m;
    float x = pV->x, y = pV->y, z = pV->z;
    D2DVector3 r;
    r.x = ((y * m[4] + x * m[0]) + z * m[8]) + m[12];
    r.y = ((x * m[1] + y * m[5]) + z * m[9]) + m[13];
    r.z = ((x * m[2] + y * m[6]) + z * m[10]) + m[14];
    float w = ((x * m[3] + y * m[7]) + z * m[11]) + m[15];
    *pOut = r;
    if (IsNotOne(w))
        *pOut /= w;
    return pOut;
}

// 0x7FF72FDF7CC D3DXVec3TransformCoordArray
// The binary is specialized for its only caller: 4 points, 12-byte strides, counts ignored.
D2DVector3 *D3DXVec3TransformCoordArray(D2DVector3 *pOut, UINT cbOutStride, const D2DVector3 *pV, UINT cbVStride,
                                        const D2DMatrix *pM, UINT n)
{
    BYTE *pDst = (BYTE *)pOut;
    const BYTE *pSrc = (const BYTE *)pV;
    for (UINT i = 0; i < n; ++i)
    {
        D3DXVec3TransformCoord((D2DVector3 *)pDst, (const D2DVector3 *)pSrc, pM);
        pDst += cbOutStride;
        pSrc += cbVStride;
    }
    return pOut;
}

// 0x7FF72FDFC14 D2DMatrixInverse
// Cofactor inverse; NULL when the determinant is 0 or its reciprocal isn't finite. The binary never writes
// the determinant (callers pass NULL); it is stored here when requested.
D2DMatrix *D2DMatrixInverse(D2DMatrix *pOut, float *pDeterminant, const D2DMatrix *pM)
{
    const float *a = pM->m;

    float s0 = a[5] * a[0] - a[4] * a[1];
    float s1 = a[9] * a[0] - a[8] * a[1];
    float s2 = a[13] * a[0] - a[12] * a[1];
    float s3 = a[9] * a[4] - a[8] * a[5];
    float s4 = a[13] * a[4] - a[12] * a[5];
    float s5 = a[13] * a[8] - a[12] * a[9];

    float r15 = (a[2] * s3 - a[6] * s1) + a[10] * s0;
    float r14 = (a[6] * s2 - a[14] * s0) - a[2] * s4;
    float r13 = (a[2] * s5 - a[10] * s2) + a[14] * s1;
    float r12 = (a[10] * s4 - a[14] * s3) - a[6] * s5;
    float r11 = (s1 * a[7] - s0 * a[11]) - s3 * a[3];
    float r10 = (s4 * a[3] - s2 * a[7]) + s0 * a[15];
    float r9 = (s2 * a[11] - s1 * a[15]) - s5 * a[3];
    float r8 = (s5 * a[7] - s4 * a[11]) + s3 * a[15];

    float c0 = a[2] * a[7] - a[6] * a[3];
    float c1 = a[2] * a[11] - a[10] * a[3];
    float c2 = a[2] * a[15] - a[14] * a[3];
    float c3 = a[6] * a[11] - a[10] * a[7];
    float c4 = a[6] * a[15] - a[14] * a[7];
    float c5 = a[10] * a[15] - a[14] * a[11];

    float r3 = (c1 * a[5] - c0 * a[9]) - c3 * a[1];
    float r2 = (c4 * a[1] - c2 * a[5]) + c0 * a[13];
    float r1 = (c2 * a[9] - c1 * a[13]) - c5 * a[1];
    float r0 = (c5 * a[5] - c4 * a[9]) + c3 * a[13];
    float r7 = (c3 * a[0] - c1 * a[4]) + c0 * a[8];
    float r6 = (c2 * a[4] - c0 * a[12]) - c4 * a[0];
    float r5 = (c5 * a[0] - c2 * a[8]) + c1 * a[12];
    float r4 = (c4 * a[8] - c3 * a[12]) - c5 * a[4];

    float det = ((r3 * a[12] + r2 * a[8]) + r1 * a[4]) + r0 * a[0];
    if (det == 0.0f)
        return nullptr;
    float inv = 1.0f / det;
    if (!_finite(inv))
        return nullptr;
    if (pDeterminant)
        *pDeterminant = det;

    float *m = pOut->m;
    m[0] = r0 * inv;    m[1] = r1 * inv;    m[2] = r2 * inv;    m[3] = r3 * inv;
    m[4] = r4 * inv;    m[5] = r5 * inv;    m[6] = r6 * inv;    m[7] = r7 * inv;
    m[8] = r8 * inv;    m[9] = r9 * inv;    m[10] = r10 * inv;  m[11] = r11 * inv;
    m[12] = r12 * inv;  m[13] = r13 * inv;  m[14] = r14 * inv;  m[15] = r15 * inv;
    return pOut;
}

// 0x7FF72FD2078 IntersectRayTriangle
// Moller-Trumbore. u and v are the barycentric coordinates of the hit (on the edges v0->v1 and v0->v2), t the ray
// parameter (not checked for being in front of the origin). The products are taken in double.
bool IntersectRayTriangle(const D2DVector3 &origin, const D2DVector3 &direction, const D2DVector3 *const pTriangle,
                          double *pT, double *pU, double *pV)
{
    D2DVector3 edge1 = pTriangle[1] - pTriangle[0];
    D2DVector3 edge2 = pTriangle[2] - pTriangle[0];
    D2DVector3 p;
    D3DXVec3Cross(&p, &direction, &edge2);
    double det = (double)D3DXVec3Dot(&edge1, &p);
    if (fabsf((float)det - 0.0f) < 1.1920929e-6f)
        return false;
    double invDet = 1.0 / det;
    D2DVector3 tvec = origin - pTriangle[0];
    double u = (double)D3DXVec3Dot(&tvec, &p) * invDet;
    *pU = u;
    if (u < 0.0 || u > 1.0)
        return false;
    D2DVector3 q;
    D3DXVec3Cross(&q, &tvec, &edge1);
    double v = (double)D3DXVec3Dot(&direction, &q) * invDet;
    *pV = v;
    if (v < 0.0 || v + *pU > 1.0)
        return false;
    *pT = (double)D3DXVec3Dot(&edge2, &q) * invDet;
    return true;
}

// 0x7FF72FDFA38 D3DXVec3ProjectArray
// world x view x projection, then the viewport. The binary is specialized for its only caller (no world, four
// points); both are honored here.
D2DVector3 *D3DXVec3ProjectArray(D2DVector3 *pOut, UINT cbOutStride, const D2DVector3 *pV, UINT cbVStride,
                                 const D2DViewport *pViewport, const D2DMatrix *pProjection, const D2DMatrix *pView,
                                 const D2DMatrix *pWorld, UINT n)
{
    D2DMatrix combined;
    const D2DMatrix *pMatrix = &combined;
    const D2DMatrix *rgp[3] = { pWorld, pView, pProjection };
    UINT c = 0;
    for (UINT i = 0; i < 3; i++)
    {
        if (!rgp[i])
            continue;
        if (!c)
            pMatrix = rgp[i];
        else
            pMatrix = D2DMatrixMultiply(&combined, pMatrix, rgp[i]);
        c++;
    }
    if (!c)
        D2DMatrixIdentity(&combined);
    if (pViewport)
    {
        D2DMatrix viewport = {};
        float width = (float)(int)pViewport->Width;
        float height = (float)(int)pViewport->Height;
        viewport.m[0] = width * 0.5f;
        viewport.m[5] = height * -0.5f;
        viewport.m[10] = pViewport->MaxDepth - pViewport->MinDepth;
        viewport.m[12] = (float)pViewport->TopLeftX + width * 0.5f;
        viewport.m[13] = (float)pViewport->TopLeftY + height * 0.5f;
        viewport.m[14] = pViewport->MinDepth;
        viewport.m[15] = 1.0f;
        D2DMatrix projected;
        D2DMatrixMultiply(&projected, pMatrix, &viewport);
        combined = projected;
        pMatrix = &combined;
    }
    return D3DXVec3TransformCoordArray(pOut, cbOutStride, pV, cbVStride, pMatrix, n);
}
