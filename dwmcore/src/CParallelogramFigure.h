#pragma once

// docs/CParallelogramFigure.md: four corners, four lines.

#include "CCompactFigure.h"

class CBaseMatrix;

class CParallelogramFigure : public CCompactFigure
{
public:
    void Set(const MilRectF &rc);
    void GetBounds(MilRectF &rc) const;
    void Transform(const CBaseMatrix *pMatrix);

    HRESULT GetCountsEstimate(UINT &cSegments, UINT &cPoints) const override;                      // +0x18
    bool IsAtASmoothJoin() const override { return false; }                                        // +0x28 (folded)
    bool IsAParallelogram() const override { return true; }                                        // +0x48 (folded)
    bool IsAxisAlignedRectangle() const override;                                                  // +0x50
    void GetAsRectangle(MilRectF &rc) const override { GetAsWellOrderedRectangle(rc); }            // +0x58
    void GetAsWellOrderedRectangle(MilRectF &rc) const override;                                   // +0x60
    void GetParallelogramVertices(MilPoint2F *prgPoints, const CMILMatrix *pMatrix) const override;// +0x68
    void GetRectangleCorners(MilPoint2F *prgCorners) const override;                               // +0x70
    bool SetToFirstSegment() const override;                                                       // +0x78
    bool GetCurrentSegment(BYTE &type, const MilPoint2F *&pPoints) const override;                 // +0x80
    bool SetToNextSegment() const override;                                                        // +0x88
    const MilPoint2F &GetCurrentSegmentStart() const override;                                     // +0x90
    const MilPoint2F &GetStartPoint() const override;                                              // +0xB0
    const MilPoint2F &GetEndPoint() const override;                                                // +0xB8
    bool SetToLastSegment() const override;                                                        // +0xC0
    bool SetToPreviousSegment() const override;                                                    // +0xC8

    MilPoint2F m_rgPoints[4];           // +0x08
    mutable UINT m_uCurrentSegment;     // +0x28
};
static_assert(offsetof(CParallelogramFigure, m_uCurrentSegment) == 0x28, "CParallelogramFigure layout");
static_assert(sizeof(CParallelogramFigure) == 0x30, "CParallelogramFigure layout");
