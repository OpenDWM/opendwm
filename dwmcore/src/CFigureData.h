#pragma once

// docs/CFigureData.md: the editable figure (a point array and one type byte per segment), IFigureData at +0x00 and
// IFigureBuilder at +0x08.

#include "IFigureData.h"
#include "DynArray.h"

class CBaseMatrix;

class CFigureData : public IFigureData, public IFigureBuilder
{
public:
    // Flags (m_wFlags).
    enum : WORD
    {
        FLAG_CLOSED = 0x0001,
        FLAG_HAS_CURVES = 0x0008,
        FLAG_PARALLELOGRAM = 0x0010,
        FLAG_NOT_FILLABLE = 0x0100,
        FLAG_PEN_UP = 0x0200,       // SetStrokeState(0): new segments are gaps
        FLAG_HAS_GAPS = 0x0400,
    };

    CFigureData();

    // IFigureData
    bool IsEmpty() const override;                                                                 // +0x08
    bool HasNoSegments() const override;                                                           // +0x10
    HRESULT GetCountsEstimate(UINT &cSegments, UINT &cPoints) const override;                      // +0x18
    bool IsClosed() const override;                                                                // +0x20
    bool IsAtASmoothJoin() const override;                                                         // +0x28
    bool HasGaps() const override;                                                                 // +0x30
    bool IsAtAGap() const override;                                                                // +0x38
    bool IsFillable() const override;                                                              // +0x40
    bool IsAParallelogram() const override;                                                        // +0x48
    bool IsAxisAlignedRectangle() const override;                                                  // +0x50
    void GetAsRectangle(MilRectF &rc) const override;                                              // +0x58
    void GetAsWellOrderedRectangle(MilRectF &rc) const override;                                   // +0x60
    void GetParallelogramVertices(MilPoint2F *prgPoints, const CMILMatrix *pMatrix) const override;// +0x68
    void GetRectangleCorners(MilPoint2F *prgCorners) const override;                               // +0x70
    bool SetToFirstSegment() const override;                                                       // +0x78
    bool GetCurrentSegment(BYTE &type, const MilPoint2F *&pPoints) const override;                 // +0x80
    bool SetToNextSegment() const override;                                                        // +0x88
    const MilPoint2F &GetCurrentSegmentStart() const override;                                     // +0x90
    void SetStop() const override;                                                                 // +0x98
    void ResetStop() const override;                                                               // +0xA0
    bool IsStopSet() const override;                                                               // +0xA8
    const MilPoint2F &GetStartPoint() const override;                                              // +0xB0
    const MilPoint2F &GetEndPoint() const override;                                                // +0xB8
    bool SetToLastSegment() const override;                                                        // +0xC0
    bool SetToPreviousSegment() const override;                                                    // +0xC8
    virtual bool HasCurve() const;                                                                 // +0xD0

    // IFigureBuilder
    HRESULT StartAt(float x, float y) override;
    HRESULT LineTo(float x, float y, bool fSmoothJoin) override;
    void SetStrokeState(int fStroked) override;
    HRESULT Close() override;
    void SetFillable(int fFillable) override;

    HRESULT InitAsRectangle(const CMilRectF &rc);
    HRESULT AddSegments(int cPoints, int cSegments, const MilPoint2F *prgPoints, BYTE type, bool fSmoothJoin);
    HRESULT AddAndSetTypes(int cSegments, BYTE type, bool fSmoothJoin);
    HRESULT SetFrom(const IFigureData &source, const CBaseMatrix *pMatrix);
    void Transform(const CBaseMatrix &matrix);

    static void InitBufferWithRectanglePoints(MilPoint2F *prgPoints, const MilRectF &rc);
    static void InitBufferWithRoundedRectanglePoints(MilPoint2F *prgPoints, const CMilRectF &rc, float rRadiusX,
                                                     float rRadiusY);

    // Used by CShape when it reuses its embedded first figure.
    void ResetCounts()
    {
        m_wFlags = 0;
        m_points.SetCount(0);
        m_types.SetCount(0);
    }

    DynArray<MilPoint2F, 0> m_points;   // +0x10
    MilPoint2F m_rgInlinePoints[13];    // +0x30
    DynArray<BYTE, 0> m_types;          // +0x98
    BYTE m_rgInlineTypes[4];            // +0xB8
    UINT m_uPadding;                    // +0xBC
    WORD m_wFlags;                      // +0xC0
    mutable UINT m_uCurrentSegment;     // +0xC4
    mutable UINT m_uCurrentPoint;       // +0xC8 index of the current segment's first point
    mutable UINT m_uStopSegment;        // +0xCC -1: no stop
};
static_assert(offsetof(CFigureData, m_points) == 0x10, "CFigureData layout");
static_assert(offsetof(CFigureData, m_types) == 0x98, "CFigureData layout");
static_assert(offsetof(CFigureData, m_wFlags) == 0xC0, "CFigureData layout");
static_assert(sizeof(CFigureData) == 0xD0, "CFigureData layout");
