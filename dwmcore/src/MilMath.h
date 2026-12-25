#pragma once

// Globals.md section 5: the free matrix, vector, point, rectangle and projection helpers.

#include "D2DMatrix.h"
#include "D2DVector3.h"
#include "TMilRect.h"
#include "CBaseMatrix.h"

class CMILMatrix;
class CMilPointAndSize3F;
struct GpPointR;
struct MilPointAndSizeD;

namespace RobustIntersections
{
    enum COMPARISON
    {
        LESS = -1,      // (guess: names)
        EQUAL = 0,
        GREATER = 1,
    };
}

// ---- D2DMatrix (5.2) --------------------------------------------------------------------------------------------------

D2DMatrix *D2DMatrixIdentity(D2DMatrix *pOut);
D2DMatrix *D2DMatrixScaling(D2DMatrix *pOut, float sx, float sy, float sz);
D2DMatrix *D2DMatrixTranslation(D2DMatrix *pOut, float dx, float dy, float dz);
D2DMatrix *D2DMatrixRotationZ(D2DMatrix *pOut, float angle);
// OpenDWM (10240's, for DirectComposition's 3D transforms): a rotation by angle radians about an axis it normalizes, and
// a rotation by a unit quaternion.
D2DMatrix *D2DMatrixRotationAxis(D2DMatrix *pOut, float x, float y, float z, float angle);
D2DMatrix *D2DMatrixRotationQuaternion(D2DMatrix *pOut, float x, float y, float z, float w);
D2DMatrix *D2DMatrixMultiply(D2DMatrix *pOut, const D2DMatrix *pA, const D2DMatrix *pB);
D2DMatrix *D2DMatrixMultiplyTranspose(D2DMatrix *pOut, const D2DMatrix *pA, const D2DMatrix *pB);
D2DMatrix *D2DMatrixTranspose(D2DMatrix *pOut, const D2DMatrix *pM);
bool D2DMatrixIsIdentity(const D2DMatrix *pM);
float D2DMatrixDeterminant(const D2DMatrix *pM);
D2DMatrix *D2DMatrixInverse(D2DMatrix *pOut, float *pDeterminant, const D2DMatrix *pM);

D2DVector4 *D3DXVec4TransformArray(D2DVector4 *pOut, UINT cbOutStride, const D2DVector4 *pIn, UINT cbInStride,
                                   const D2DMatrix *pM, UINT count);
HRESULT D3DXComputeBoundingBox(const D2DVector3 *pPoints, DWORD count, DWORD cbStride, D2DVector3 *pMin,
                               D2DVector3 *pMax);

extern "C" {
D2DMatrix *MatrixAppendScale2D(D2DMatrix *pM, float sx, float sy);
void MatrixAppendTranslate2D(D2DMatrix *pM, float dx, float dy);
D2DMatrix *MatrixPrependTranslate2D(D2DMatrix *pM, float dx, float dy);
D2DMatrix *MatrixAppendRotate2D(D2DMatrix *pM, float angle);
}

extern const CMILMatrix IdentityMatrix;        // 0x7FF4E18CE20

// ---- Points and vectors (5.1, 5.2) -----------------------------------------------------------------------------------

void TransformPoint(const CBaseMatrix &m, MilPoint2F &pt);
void TransformPoint(const CMILMatrix &m, const MilPoint2F &pt, GpPointR &ptOut);
float D2DVec2Length(const D2DVector2 *pV);
float Distance(MilPoint2F a, MilPoint2F b);
RobustIntersections::COMPARISON YXComparePoints(double x1, double y1, double x2, double y2);

// ---- Rectangles (5.4) ------------------------------------------------------------------------------------------------

float RectArea(const MilRectF *pRect);
BOOL RectF_RBFromParallelogramPointsF(const MilPoint2F *prgPoints, MilRectF *pRect);
BOOL AreTransformedRectanglesClose(const CMilRectF *pA, const CMilRectF *pB, const CMILMatrix *pMatrix, float tolerance);
void InflateRectF_InPlace(CMilRectF *pRect, float delta);
HRESULT InflateRectFToPointAndSizeL(const CMilRectF &rc, MilPointAndSizeL &rcOut);
void CalcHomogeneousClipTo2D(const CMilRectF &rc, const CBaseMatrix &matrix, CBaseMatrix &result);
void AdjustRelativeRectangle(const MilPointAndSizeD *pBounds, MilPointAndSizeD *pRect);
void AdjustRelativePoint(const MilPointAndSizeD *pBounds, MilPoint2F *pPoint);
template <typename T> BOOL IntersectRectT(T *pOut, const T *pA, const T *pB);
template <typename TRect> void ExtendBaseByAdjacentSectionsOfRect(const TRect &rcBase, const TRect &rcAdjacent, TRect &rcOut);
bool IntersectAliasedBoundsRectFWithSurfaceRect(const MilRectF &rcBounds, const CMILSurfaceRect &rcSurface,
                                                CMILSurfaceRect *pOut);
bool IntersectBoundsRectFWithSurfaceRect(const CRectF<CoordinateSpace::DeviceHPC> &rcBounds,
                                         const CMILSurfaceRect &rcSurface, CMILSurfaceRect *pOut);
void ClampRoundedRectangleRadius(float extent, float &radius);
double ClampToZeroOne(double value);

extern float g_fTranslucent_Draw_Scale;     // 0x7FF4E18CF58 0.5

// FLOAT_QNAN (0x7FF4E195270): the "no bounds" marker, all bits set.
inline float GetFloatQNaN()
{
    UINT32 bits = 0xFFFFFFFF;
    float f;
    memcpy(&f, &bits, sizeof(f));
    return f;
}

// ---- Projection (5.5) ------------------------------------------------------------------------------------------------

bool ClipLine4D(DWORD cPlanes, D2DVector4 *pV0, const double *const rgDistance0, DWORD outcode0, D2DVector4 *pV1,
                const double *const rgDistance1, DWORD outcode1);
void CalcProjectedBounds(const CBaseMatrix &m, const CMilPointAndSize3F *pBox, CMilRectF *pBounds, D2DVector2 *pDDXY);
template <typename Space>
void CalcProjectedBounds(const CMatrix<CoordinateSpace::Local3D, Space> &m, const CMilPointAndSize3F *pBox,
                         CRectF<Space> *pBounds, D2DVector2 *pDDXY);
void CalcEstimatedDDXY(float ddx, float ddy, D2DVector2 *pDDXY);
void Calc2DBoundsAndIdealSamplingEstimates(const CMultiOutSpaceMatrix<CoordinateSpace::Local3D> &m,
                                           const CMilPointAndSize3F *pBox,
                                           const CRectF<CoordinateSpace::BaseSampling> *pSampleBounds,
                                           CMatrix<CoordinateSpace::BaseSampling, CoordinateSpace::IdealSampling> *pOut,
                                           CMultiSpaceRectF<CoordinateSpace::PageInPixels, CoordinateSpace::DeviceHPC> *pBounds,
                                           D2DVector2 *pDDXY);

// ---- Miscellaneous (5.4) ---------------------------------------------------------------------------------------------

UINT RoundToPow2(UINT n);
void ReverseSList(SLIST_ENTRY **ppList);
unsigned __int64 ConvertTime(unsigned __int64 time, unsigned __int64 fromFrequency, unsigned __int64 toFrequency);

// ---------------------------------------------------------------------------------------------------------------------
// Templates

// 0x7FF4E0BF2A0 IntersectRectT<MilPointAndSizeL>
// FALSE (and a zero rectangle) when the intersection is empty.
template <typename T>
BOOL IntersectRectT(T *pOut, const T *pA, const T *pB)
{
    auto x = pB->X;
    auto right = pB->X + pB->Width;
    if (pA->X > pB->X)
        x = pA->X;
    if (pA->X + pA->Width < right)
        right = pA->X + pA->Width;
    pOut->X = x;
    pOut->Width = right - x;
    if (pOut->Width > 0)
    {
        auto y = pB->Y;
        auto bottom = pB->Y + pB->Height;
        if (pA->Y > y)
            y = pA->Y;
        pOut->Y = y;
        if (pA->Height + pA->Y < bottom)
            bottom = pA->Height + pA->Y;
        pOut->Height = bottom - y;
        if (pOut->Height > 0)
            return TRUE;
    }
    memset(pOut, 0, sizeof(*pOut));
    return FALSE;
}

// 0x7FF4E157764 ExtendBaseByAdjacentSectionsOfRect<TMilRect<uint,MilRectU,RectUniqueness::NotNeeded>>
// 0x7FF4E161814 ExtendBaseByAdjacentSectionsOfRect<TMilRect_<int,tagRECT,MilPointAndSizeL,RectUniqueness::_CMILSurfaceRect_>>
// rcOut = rcBase, extended in x by rcAdjacent when rcAdjacent touches it and spans its height, and in y when it touches
// it and spans its width (only the extending sides move).
template <typename TRect>
void ExtendBaseByAdjacentSectionsOfRect(const TRect &rcBase, const TRect &rcAdjacent, TRect &rcOut)
{
    bool fExtendY = rcAdjacent.bottom >= rcBase.top && rcAdjacent.top <= rcBase.bottom && rcAdjacent.left <= rcBase.left
                 && rcBase.right <= rcAdjacent.right;
    bool fExtendX = !(rcAdjacent.right < rcBase.left || rcAdjacent.left > rcBase.right || rcAdjacent.top > rcBase.top
                      || rcBase.bottom > rcAdjacent.bottom);

    rcOut.left = (fExtendX && rcAdjacent.left < rcBase.left) ? rcAdjacent.left : rcBase.left;
    rcOut.top = (fExtendY && rcAdjacent.top < rcBase.top) ? rcAdjacent.top : rcBase.top;
    rcOut.right = (fExtendX && rcAdjacent.right > rcBase.right) ? rcAdjacent.right : rcBase.right;
    rcOut.bottom = (fExtendY && rcAdjacent.bottom > rcBase.bottom) ? rcAdjacent.bottom : rcBase.bottom;
}

// 0x7FF4E0E80F4 CalcProjectedBounds<CoordinateSpace::PageInPixels> (a thunk to the untyped version)
template <typename Space>
void CalcProjectedBounds(const CMatrix<CoordinateSpace::Local3D, Space> &m, const CMilPointAndSize3F *pBox,
                         CRectF<Space> *pBounds, D2DVector2 *pDDXY)
{
    CalcProjectedBounds(static_cast<const CBaseMatrix &>(m), pBox, pBounds, pDDXY);
}

// The CRT wrappers of the WPF real helpers.
namespace GpRealInstrinsics
{
    double Pow(double x, double y);
}
