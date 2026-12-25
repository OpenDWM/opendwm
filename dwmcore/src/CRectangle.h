#pragma once

// docs/CRectangle.md, CParallelogram.md: single-figure shapes over an embedded CRectangleFigure or
// CParallelogramFigure (the drawing code builds them on the stack).

#include "CShapeBase.h"
#include "CRectangleFigure.h"
#include "CParallelogramFigure.h"

class CRectangle : public CShapeBase
{
public:
    bool HasGaps() const override { return false; }                         // +0x08 (folded)
    bool HasHollows() const override { return false; }                      // +0x10 (folded)
    bool IsEmpty() const override { return false; }                         // +0x18 (folded)
    UINT GetFigureCount() const override { return 1; }                      // +0x20 (folded)
    const IFigureData &GetFigure(UINT index) const override;                // +0x28
    MilFillMode::Enum GetFillMode() const override { return MilFillMode::Winding; }    // +0x30 (folded)
    bool IsAxisAlignedRectangle() const override;                           // +0x38
protected:
    bool GetCachedBoundsCore(MilRectF &rc) const override;                  // +0x40
    void SetCachedBounds(const MilRectF &rc) const override;                // +0x48
public:
    HRESULT GetTightBounds(CMilRectF &rc, const CMILMatrix *pMatrix, double rTolerance, bool fRelative,
                           bool fFillableOnly) const override;              // +0x58
    HRESULT GetTightBounds(CMilRectF &rc) const override;                   // +0x60

    CRectangleFigure m_figure;      // +0x08
};
static_assert(offsetof(CRectangle, m_figure) == 0x08, "CRectangle layout");

class CParallelogram : public CShapeBase
{
public:
    bool HasGaps() const override { return false; }                         // +0x08 (folded)
    bool HasHollows() const override { return false; }                      // +0x10 (folded)
    bool IsEmpty() const override { return false; }                         // +0x18 (folded)
    UINT GetFigureCount() const override { return 1; }                      // +0x20 (folded)
    const IFigureData &GetFigure(UINT index) const override;                // +0x28
    MilFillMode::Enum GetFillMode() const override { return MilFillMode::Winding; }    // +0x30 (folded)
    bool IsAxisAlignedRectangle() const override;                           // +0x38
protected:
    bool GetCachedBoundsCore(MilRectF &rc) const override;                  // +0x40
    void SetCachedBounds(const MilRectF &rc) const override;                // +0x48
public:
    bool IsARegion() const override { return IsAxisAlignedRectangle(); }    // +0x50
    using CShapeBase::GetTightBounds;
    HRESULT GetTightBounds(CMilRectF &rc) const override;                   // +0x60
    virtual void GetRectangleCorners(MilPoint2F *prgCorners) const;         // +0x68

    CParallelogramFigure m_figure;  // +0x08
};
static_assert(offsetof(CParallelogram, m_figure) == 0x08, "CParallelogram layout");
