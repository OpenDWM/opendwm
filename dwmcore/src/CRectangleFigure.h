#pragma once

// docs/CRectangleFigure.md: an axis-aligned rectangle (4 lines) or a rounded rectangle (16 points: 4 Bezier corners
// and 4 lines), stored inline.

#include "CCompactFigure.h"

class CRectangleFigure : public CCompactFigure
{
public:
    CRectangleFigure() : m_uCurrentSegment(0) {}

    HRESULT Set(const MilRectF &rc, float rRadius);
    void GetBounds(MilRectF &rc) const;

    HRESULT GetCountsEstimate(UINT &cSegments, UINT &cPoints) const override;                      // +0x18
    bool IsAtASmoothJoin() const override;                                                         // +0x28
    bool IsAParallelogram() const override { return IsAxisAlignedRectangle(); }                    // +0x48
    bool IsAxisAlignedRectangle() const override;                                                  // +0x50
    void GetAsRectangle(MilRectF &rc) const override { GetAsWellOrderedRectangle(rc); }            // +0x58
    void GetAsWellOrderedRectangle(MilRectF &rc) const override;                                   // +0x60
    void GetParallelogramVertices(MilPoint2F *prgPoints, const CMILMatrix *pMatrix) const override;// +0x68
    void GetRectangleCorners(MilPoint2F *prgCorners) const override;                               // +0x70
    bool SetToFirstSegment() const override;                                                       // +0x78
    bool GetCurrentSegment(BYTE &type, const MilPoint2F *&pPoints) const override;                 // +0x80
    bool SetToNextSegment() const override;                                                        // +0x88
    const MilPoint2F &GetCurrentSegmentStart() const override;                                     // +0x90
    const MilPoint2F &GetStartPoint() const override { return m_rgPoints[0]; }                     // +0xB0
    const MilPoint2F &GetEndPoint() const override { return m_rgPoints[0]; }                       // +0xB8
    bool SetToLastSegment() const override;                                                        // +0xC0
    bool SetToPreviousSegment() const override;                                                    // +0xC8

    MilPoint2F m_rgPoints[16];          // +0x08
    float m_rRadius;                    // +0x88
    bool m_fSquare;                     // +0x8C no rounding: points 0..3 are the corners
    mutable UINT m_uCurrentSegment;     // +0x90
};
static_assert(offsetof(CRectangleFigure, m_rRadius) == 0x88, "CRectangleFigure layout");
static_assert(sizeof(CRectangleFigure) == 0x98, "CRectangleFigure layout");
