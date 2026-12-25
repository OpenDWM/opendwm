// docs/CShapeBase.md: the shape algorithms.

#include "CShapeBase.h"
#include "Instrumentation.h"
#include "CShape.h"
#include "CFigureBase.h"
#include "CBounds.h"
#include "CBufferDispenser.h"
#include "CFillTessellator.h"
#include "CBoolean.h"
#include "CStripClipper.h"
#include "CPopulationSinkAdapter.h"
#include "MilMath.h"

// 0x7FF4E0B441C (the folded `return false`) as CShapeBase::IsARegion
bool CShapeBase::IsARegion() const
{
    return false;
}

// 0x7FF4E0B7594 CShapeBase::GetTightBounds
HRESULT CShapeBase::GetTightBounds(CMilRectF &rc) const
{
    return GetTightBounds(rc, nullptr, 0.0, false, false);
}

// 0x7FF4E0B945C CShapeBase::GetTightBounds
// The figures' exact bounds when the matrix is not translate/scale or the shape has holes; else the cached bounds,
// transformed.
HRESULT CShapeBase::GetTightBounds(CMilRectF &rc, const CMILMatrix *pMatrix, double rTolerance, bool fRelative,
                                   bool fFillableOnly) const
{
    UNREFERENCED_PARAMETER(rTolerance);
    UNREFERENCED_PARAMETER(fRelative);
    HRESULT hr;
    if ((pMatrix && !pMatrix->IsTranslateOrScale()) || HasHollows())
    {
        hr = GetFillBounds(rc, fFillableOnly, pMatrix);
        if (FAILED(hr))
            DoStackCapture(hr, 1070);
        return hr;
    }
    hr = GetCachedBounds(rc);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 1061);
        return hr;
    }
    if (pMatrix)
        pMatrix->Transform2DBounds(rc, rc);
    return hr;
}

// 0x7FF4E0B9514 CShapeBase::GetCachedBounds
HRESULT CShapeBase::GetCachedBounds(CMilRectF &rc) const
{
    HRESULT hr = S_OK;
    if (!GetCachedBoundsCore(rc))
    {
        CMilRectF rcBounds;
        hr = GetFillBounds(rcBounds, false, nullptr);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 1170);
        }
        else
        {
            SetCachedBounds(rcBounds);
            rc = rcBounds;
        }
    }
    return hr;
}

// 0x7FF4E0C7B40 CShapeBase::GetTightBoundsNoBadNumber
// Non-finite bounds become four NaNs (and success).
HRESULT CShapeBase::GetTightBoundsNoBadNumber(CMilRectF &rc, const CMILMatrix *pMatrix, double rTolerance,
                                              bool fRelative, bool fFillableOnly) const
{
    HRESULT hr = GetTightBounds(rc, pMatrix, rTolerance, fRelative, fFillableOnly);
    if (hr == MILERR_BADNUMBER)
    {
        hr = S_OK;
        float rNaN = GetFloatQNaN();
        rc.bottom = rNaN;
        rc.top = rNaN;
        rc.right = rNaN;
        rc.left = rNaN;
    }
    else if (FAILED(hr))
    {
        DoStackCapture(hr, 1018);
    }
    return hr;
}

// 0x7FF4E0CD3B0 CShapeBase::GetFillBounds
HRESULT CShapeBase::GetFillBounds(CMilRectF &rc, bool fFillableOnly, const CMILMatrix *pMatrix) const
{
    CBounds bounds;
    HRESULT hr = UpdateBounds(bounds, fFillableOnly, pMatrix);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 1105);
        return hr;
    }
    hr = bounds.SetRect(rc);
    if (FAILED(hr))
        DoStackCapture(hr, 1107);
    return hr;
}

// 0x7FF4E0CD430 CShapeBase::UpdateBounds
HRESULT CShapeBase::UpdateBounds(CBounds &bounds, bool fFillableOnly, const CMILMatrix *pMatrix) const
{
    HRESULT hr = S_OK;
    for (UINT i = 0; i < GetFigureCount(); i++)
    {
        const IFigureData &figure = GetFigure(i);
        if (!fFillableOnly || figure.IsFillable())
        {
            CFigureBase figureBase(figure);
            hr = figureBase.UpdateBounds(bounds, pMatrix);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 1138);
                return hr;
            }
        }
    }
    return hr;
}

// 0x7FF4E0D08F0 CShapeBase::Populate
// The fill mode, then every fillable figure.
HRESULT CShapeBase::Populate(IPopulationSink *pSink, const CBaseMatrix *pMatrix) const
{
    HRESULT hr = S_OK;
    pSink->SetFillMode(GetFillMode());
    for (UINT i = 0; i < GetFigureCount(); i++)
    {
        if (GetFigure(i).IsFillable())
        {
            CFigureBase figureBase(GetFigure(i));
            hr = figureBase.Populate(pSink, static_cast<const CMILMatrix *>(pMatrix));
            if (FAILED(hr))
            {
                DoStackCapture(hr, 235);
                return hr;
            }
        }
    }
    return hr;
}

// 0x7FF4E0C0BE8 CShapeBase::SetupFillTessellator
// A region gets the region tessellator; a single fillable parallelogram the rectangle tessellator; anything else the
// scanner.
HRESULT CShapeBase::SetupFillTessellator(const CBaseMatrix *pMatrix, CBufferDispenser *pDispenser,
                                         CFillTessellator **ppTessellator) const
{
    HRESULT hr = S_OK;
    UINT line;
    *ppTessellator = nullptr;
    if (IsARegion())
    {
        void *pv = pDispenser->Allocate(0x18, 8, 0);
        *ppTessellator = pv ? new (pv) CRegionFillTessellator(*this, pMatrix) : nullptr;
        if (*ppTessellator)
            return hr;
        line = 156;
        goto OutOfMemory;
    }

    {
        UINT cFillable = 0, iFillable = 0;
        if (!GetFigureCount())
            return S_NOTHING_TO_FILL;
        UINT i = 0;
        do
        {
            if (cFillable >= 2)
                break;
            if (GetFigure(i).IsFillable())
            {
                cFillable++;
                iFillable = i;
            }
            i++;
        } while (i < GetFigureCount());
        if (!cFillable)
            return S_NOTHING_TO_FILL;

        if (cFillable == 1 && GetFigure(iFillable).IsAParallelogram())
        {
            void *pv = pDispenser->Allocate(0x18, 8, 0);
            *ppTessellator = pv ? new (pv) CRectFillTessellator(GetFigure(iFillable), pMatrix) : nullptr;
            if (!*ppTessellator)
            {
                line = 188;
                goto OutOfMemory;
            }
        }
        else
        {
            void *pv = pDispenser->Allocate(0x18, 8, 0);
            *ppTessellator = pv ? new (pv) CGeneralFillTessellator(*this, pMatrix) : nullptr;
            if (!*ppTessellator)
            {
                line = 196;
                goto OutOfMemory;
            }
        }
    }
    return hr;

OutOfMemory:
    hr = E_OUTOFMEMORY;
    DoStackCapture(hr, line);
    return hr;
}

// 0x7FF4E16C994 CShapeBase::GetLooseBounds
// The cached bounds, transformed when non-empty.
HRESULT CShapeBase::GetLooseBounds(CMilRectF &rc, const CBaseMatrix *pMatrix) const
{
    HRESULT hr = GetCachedBounds(rc);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 943);
        return hr;
    }
    if (rc.left < rc.right && rc.top < rc.bottom && pMatrix)
        pMatrix->Transform2DBounds(rc, rc);
    return hr;
}

// 0x7FF4E16CA40 CShapeBase::GetAbsoluteTolerance
// At least 1e-12 of the shape's extent.
HRESULT CShapeBase::GetAbsoluteTolerance(double rTolerance, bool fRelative, const CBaseMatrix *pMatrix,
                                         double &rAbsolute) const
{
    UNREFERENCED_PARAMETER(fRelative);
    CMilRectF rc;
    HRESULT hr = GetLooseBounds(rc, pMatrix);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 1210);
        return hr;
    }
    double rWidth = (double)rc.right - (double)rc.left;
    double rHeight = (double)rc.bottom - (double)rc.top;
    if (_isnan(rWidth) || _isnan(rHeight))
    {
        hr = MILERR_BADNUMBER;
        DoStackCapture(hr, 1218);
        return hr;
    }
    if (!(rWidth > rHeight))
        rWidth = rHeight;
    double rFloor = rWidth * 1.0e-12;
    rAbsolute = rTolerance > rFloor ? rTolerance : rFloor;
    return hr;
}

// 0x7FF4E16C83C CShapeBase::IntersectAxisAlignedRectangles
// Two axis-aligned rectangles intersect directly (pfDone) unless shape B's matrix does not preserve axis alignment.
HRESULT CShapeBase::IntersectAxisAlignedRectangles(const CShapeBase &shapeA, const CShapeBase &shapeB,
                                                   CShape *pResult, const CMILMatrix *pMatrixA,
                                                   const CMILMatrix *pMatrixB, int *pfDone)
{
    UNREFERENCED_PARAMETER(pMatrixA);
    HRESULT hr = S_OK;
    *pfDone = 0;
    CMilRectF rcA, rcB;
    if (!pMatrixB)
    {
        shapeA.GetFigure(0).GetAsWellOrderedRectangle(rcA);
        shapeB.GetFigure(0).GetAsWellOrderedRectangle(rcB);
        if (rcA.Intersect(rcB))
        {
            hr = pResult->AddRect(rcA, nullptr);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 610);
                return hr;
            }
        }
        *pfDone = 1;
    }
    else if (pMatrixB->Is2DAxisAlignedPreserving())
    {
        shapeA.GetFigure(0).GetAsWellOrderedRectangle(rcA);
        shapeB.GetFigure(0).GetAsWellOrderedRectangle(rcB);
        pMatrixB->Transform2DBounds(rcB, rcB);
        if (rcA.Intersect(rcB))
        {
            hr = pResult->AddRect(rcA, nullptr);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 665);
                return hr;
            }
        }
        *pfDone = 1;
    }
    return hr;
}

// 0x7FF4E0D2A18 CShapeBase::Combine
// The boolean combination of A and B (B transformed by pMatrixB) into pResult, through a CBoolean scan of both
// shapes; two axis-aligned rectangles intersect directly.
HRESULT CShapeBase::Combine(const CShapeBase *pShapeA, const CShapeBase *pShapeB, MilCombineMode::Enum mode,
                            CShape *pResult, const CMILMatrix *pMatrixA, const CMILMatrix *pMatrixB,
                            double rTolerance, bool fRelative)
{
    UNREFERENCED_PARAMETER(pMatrixA);
    UNREFERENCED_PARAMETER(fRelative);
    HRESULT hr;
    int fDone = 0;
    if (!pShapeA || !pShapeB || !pResult)
    {
        hr = E_INVALIDARG;
        DoStackCapture(hr, 481);
        return hr;
    }

    if (mode == MilCombineMode::Intersect && pShapeA->IsAxisAlignedRectangle() && pShapeB->IsAxisAlignedRectangle())
    {
        hr = IntersectAxisAlignedRectangles(*pShapeA, *pShapeB, pResult, nullptr, pMatrixB, &fDone);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 497);
            return hr;
        }
        if (fDone)
            return hr;
    }

    CMilRectF rcBounds, rcB;
    hr = pShapeA->GetTightBounds(rcBounds, nullptr, 0.0, false, true);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 508);
        return hr;
    }
    hr = pShapeB->GetTightBounds(rcB, pMatrixB, 0.0, false, true);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 509);
        return hr;
    }
    if (rcBounds.left > rcB.left)
        rcBounds.left = rcB.left;
    if (rcBounds.top > rcB.top)
        rcBounds.top = rcB.top;
    if (rcB.right > rcBounds.right)
        rcBounds.right = rcB.right;
    if (rcB.bottom > rcBounds.bottom)
        rcBounds.bottom = rcB.bottom;

    double rExtent = (double)rcBounds.right - (double)rcBounds.left;
    double rHeight = (double)rcBounds.bottom - (double)rcBounds.top;
    if (!(rExtent > rHeight))
        rExtent = rHeight;
    double rFloor = rExtent * 1.0e-12;
    double rAbsolute = rTolerance > rFloor ? rTolerance : rFloor;

    CBoolean scanner(pResult, rAbsolute, mode);
    bool fEmpty;
    UINT line;
    hr = scanner.SetWorkspaceTransform(rcBounds, fEmpty);
    if (FAILED(hr))
    {
        line = 530;
        goto Error;
    }
    if (!fEmpty)
    {
        hr = pShapeA->Populate(&scanner, nullptr);
        if (FAILED(hr))
        {
            line = 535;
            goto Error;
        }
        hr = scanner.m_chains.m_chainPool.SetNext();
        if (FAILED(hr))
        {
            line = 538;
            goto Error;
        }
        hr = pShapeB->Populate(&scanner, pMatrixB);
        if (FAILED(hr))
        {
            line = 539;
            goto Error;
        }
        hr = scanner.Scan();
    }
    return hr;

Error:
    DoStackCapture(hr, line);
    return hr;
}

// 0x7FF4E16C5F0 CShapeBase::ClipWithRect
// The shape clipped to the rectangle into pResult: populated through a y strip, then an x strip, into the shape.
HRESULT CShapeBase::ClipWithRect(const CShapeBase *pShape, const CRectF<CoordinateSpace::DeviceHPC> *prcClip,
                                 CShape *pResult,
                                 const CMatrix<CoordinateSpace::LocalRenderingHPC, CoordinateSpace::DeviceHPC> *pMatrix,
                                 double rTolerance, bool fRelative)
{
    UNREFERENCED_PARAMETER(fRelative);
    double rAbsolute;
    HRESULT hr = pShape->GetAbsoluteTolerance(rTolerance, false, pMatrix, rAbsolute);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 431);
        return hr;
    }

    CPopulationSinkAdapter adapter(pResult);
    CAxisAlignedStripClipper xClipper(&adapter, rAbsolute, true, (double)prcClip->left, (double)prcClip->right);
    CAxisAlignedStripClipper yClipper(&xClipper, rAbsolute, false, (double)prcClip->top, (double)prcClip->bottom);
    hr = pShape->Populate(&yClipper, pMatrix);
    if (FAILED(hr))
        DoStackCapture(hr, 441);
    return hr;
}

// 0x7FF4E0BB248 ClipToSafeDeviceBounds
HRESULT ClipToSafeDeviceBounds(const CShapeBase *pShape, const CBaseMatrix *pMatrix, const MilRectF *prcBounds,
                               CShape *pResult, bool *pfClipped)
{
    // 0x7FF4E195260: a coordinate the rasterizer can always take (0x48FFFFE0 is its limit).
    static const CRectF<CoordinateSpace::DeviceHPC> s_rcSafe(-524287.0f, -524287.0f, 524287.0f, 524287.0f);
    const auto IsBeyondLimit = [](float r) {
        UINT uBits;
        memcpy(&uBits, &r, sizeof(uBits));
        return (uBits & 0x7FFFFFFF) > 0x48FFFFE0;
    };

    *pfClipped = false;
    if (!pShape)
    {
        HRESULT hr = pResult->AddRect(s_rcSafe, nullptr);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 374);
            return hr;
        }
        *pfClipped = true;
        return hr;
    }

    MilPoint2F rgPoints[4];
    const float *prgCoordinates = reinterpret_cast<const float *>(prcBounds);
    if (pMatrix)
    {
        pMatrix->Transform2DRectToParallelogram(*prcBounds, rgPoints);
        prgCoordinates = reinterpret_cast<const float *>(&rgPoints[2]);
    }

    bool fBeyond = false;
    if (pMatrix)
    {
        const float *prgFirst = reinterpret_cast<const float *>(rgPoints);
        for (int i = 0; i < 4; i++)
            fBeyond |= IsBeyondLimit(prgFirst[i]);
    }
    for (int i = 0; i < 4; i++)
        fBeyond |= IsBeyondLimit(prgCoordinates[i]);

    if (fBeyond)
    {
        HRESULT hr = CShapeBase::ClipWithRect(pShape, &s_rcSafe, pResult,
                                  reinterpret_cast<const CMatrix<CoordinateSpace::LocalRenderingHPC, CoordinateSpace::DeviceHPC> *>(pMatrix),
                                  0.25, false);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 365);
            return hr;
        }
        *pfClipped = true;
    }
    return S_OK;
}
