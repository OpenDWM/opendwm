#pragma once

// Globals.md section 8: the D3DX-style math library. Row-major 4x4 matrices with the translation in
// m[12..14] (D3DX convention). All arithmetic is single precision; the evaluation order of the sums is
// kept as in the original so results match bit for bit.

#include "D2DVector2.h"
#include "D2DVector3.h"

struct D2DMatrix
{
    float m[16];
};
static_assert(sizeof(D2DMatrix) == 64, "D2DMatrix layout");

struct D2DQuaternion
{
    float x, y, z, w;
};

D2DMatrix *D2DMatrixIdentity(D2DMatrix *pOut);
D2DMatrix *D2DMatrixTranslation(D2DMatrix *pOut, float x, float y, float z);
D2DMatrix *D2DMatrixScaling(D2DMatrix *pOut, float sx, float sy, float sz);
D2DMatrix *D2DMatrixRotationZ(D2DMatrix *pOut, float angle);
D2DMatrix *D2DMatrixRotationQuaternion(D2DMatrix *pOut, const D2DQuaternion *pQ);
D2DMatrix *D2DMatrixRotationYawPitchRoll(D2DMatrix *pOut, float yaw, float pitch, float roll);
D2DMatrix *D2DMatrixInverse(D2DMatrix *pOut, float *pDeterminant, const D2DMatrix *pM);
D2DMatrix *D2DMatrixMultiply(D2DMatrix *pOut, const D2DMatrix *pA, const D2DMatrix *pB);
D2DMatrix *D2DMatrixPerspectiveRH(D2DMatrix *pOut, float w, float h, float zn, float zf);
D2DMatrix *D2DMatrixLookAtRH(D2DMatrix *pOut, const D2DVector3 *pEye, const D2DVector3 *pAt, const D2DVector3 *pUp);

D2DQuaternion *D3DXQuaternionRotationYawPitchRoll(D2DQuaternion *pOut, float yaw, float pitch, float roll);

D2DVector2 *D3DXVec2TransformCoord(D2DVector2 *pOut, const D2DVector2 *pV, const D2DMatrix *pM);
D2DVector3 *D3DXVec3Cross(D2DVector3 *pOut, const D2DVector3 *pA, const D2DVector3 *pB);
D2DVector3 *D3DXVec3Subtract(D2DVector3 *pOut, const D2DVector3 *pA, const D2DVector3 *pB);
float D3DXVec3Dot(const D2DVector3 *pA, const D2DVector3 *pB);
float D3DXVec3LengthSq(const D2DVector3 *pV);
D2DVector3 *D3DXVec3Normalize(D2DVector3 *pOut, const D2DVector3 *pV);
D2DVector3 *D3DXVec3BaryCentric(D2DVector3 *pOut, const D2DVector3 *pA, const D2DVector3 *pB, const D2DVector3 *pC,
                                float f, float g);
D2DVector3 *D3DXVec3TransformCoord(D2DVector3 *pOut, const D2DVector3 *pV, const D2DMatrix *pM);
D2DVector3 *D3DXVec3TransformCoordArray(D2DVector3 *pOut, UINT cbOutStride, const D2DVector3 *pV, UINT cbVStride,
                                        const D2DMatrix *pM, UINT n);

// D3D10_VIEWPORT's layout (the binary's D3DXVec3ProjectArray takes one).
struct D2DViewport
{
    INT TopLeftX;
    INT TopLeftY;
    UINT Width;
    UINT Height;
    FLOAT MinDepth;
    FLOAT MaxDepth;
};

bool IntersectRayTriangle(const D2DVector3 &origin, const D2DVector3 &direction, const D2DVector3 *const pTriangle,
                          double *pT, double *pU, double *pV);
D2DVector3 *D3DXVec3ProjectArray(D2DVector3 *pOut, UINT cbOutStride, const D2DVector3 *pV, UINT cbVStride,
                                 const D2DViewport *pViewport, const D2DMatrix *pProjection, const D2DMatrix *pView,
                                 const D2DMatrix *pWorld, UINT n);
