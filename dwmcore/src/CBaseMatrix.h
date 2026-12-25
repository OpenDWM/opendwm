#pragma once

// docs/CBaseMatrix.md: the 4x4 float matrix with its 2-D helpers (row vectors; the 2-D part is m[0], m[1], m[4], m[5],
// the translation m[12], m[13]). CMatrix<In, Out> and CMultiOutSpaceMatrix<In> tag it with coordinate spaces.

#include "D2DMatrix.h"
#include "TMilRect.h"

class CBaseMatrix : public D2DMatrix
{
public:
    CBaseMatrix() {}
    CBaseMatrix(const D2DMatrix &m) : D2DMatrix(m) {}

    void SetToIdentity();
    void SetToZeroMatrix();
    bool IsIdentity() const;
    bool IsTranslateOrScale() const;
    bool Is2DAxisAlignedPreserving() const;

    void SetToMultiplyResult(const CBaseMatrix &a, const CBaseMatrix &b);
    void Multiply(const CBaseMatrix &m);
    void PreMultiply(const CBaseMatrix &m);
    void Scale(float sx, float sy);
    void Translate(float dx, float dy);
    void Rotate(float angle);
    void SetTranslation(float dx, float dy);
    bool Invert(const CBaseMatrix &src);
    void SetToInverseOfTranslateOrScale(const CBaseMatrix &src);

    void Transform(const MilPoint2F *pSrc, MilPoint2F *pDst, UINT count) const;
    void Transform2DRectToParallelogram(const MilRectF &rc, MilPoint2F *const prgPoints) const;
    void Transform2DBounds(const MilRectF &rc, MilRectF &rcOut) const;
    void Transform2DBoundsConservative(const CMilRectF &rc, CMilRectF &rcOut) const;
    void GetScaleDimensions(float *psx, float *psy) const;
    void InferAffineMatrix(const CMilRectF &rcSource, const CMilRectF &rcTarget);
    void ComputePrefilteringDimensions(UINT width, UINT height, float scale, UINT &widthOut, UINT &heightOut) const;

    float GetM11() const { return m[0]; }
    float GetM12() const { return m[1]; }
    float GetM21() const { return m[4]; }
    float GetM22() const { return m[5]; }
    float GetDx() const { return m[12]; }
    float GetDy() const { return m[13]; }

protected:
};
static_assert(sizeof(CBaseMatrix) == 0x40, "CBaseMatrix layout");

namespace CoordinateSpace
{
    struct Local3D;
    struct PageInPixels;
    struct BaseSampling;
    struct RealizationSampling;
    struct IdealSampling;
    struct LocalRenderingHPC;
    struct DeviceHPC;
}

template <typename InSpace, typename OutSpace>
class CMatrix : public CBaseMatrix
{
public:
    CMatrix() {}
    CMatrix(const D2DMatrix &m) : CBaseMatrix(m) {}

    // The matrix that maps rcSource (in InSpace) onto rcTarget (in OutSpace).
    void InferAffineMatrix(const CRectF<InSpace> &rcSource, const CRectF<OutSpace> &rcTarget)
    {
        CBaseMatrix::InferAffineMatrix(rcSource, rcTarget);
    }
};

// A matrix from InSpace to one of several output spaces (WPF: the output space is tracked in debug builds only).
template <typename InSpace>
class CMultiOutSpaceMatrix : public CBaseMatrix
{
public:
    CMultiOutSpaceMatrix() {}
    CMultiOutSpaceMatrix(const D2DMatrix &m) : CBaseMatrix(m) {}
};
