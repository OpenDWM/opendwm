#pragma once

// docs/PathFigureData.md: a read-only IFigureData view of a MilPathFigure in a command buffer. Every MIL point is
// presented as one line segment (a poly line of n points is n segments); a closed figure whose last point differs from
// its start gets an implicit closing segment.

#include "IFigureData.h"
#include "milcore.h"

class CMilSlaveResource;
template <typename T, int fZeroMemory> class DynArray;

class PathFigureData : public IFigureData
{
public:
    PathFigureData();
    PathFigureData(MilPathFigure *pFigure, UINT cbFigure, const CMILMatrix *pMatrix);

    void SetFigureData(MilPathFigure *pFigure, UINT cbFigure, const CMILMatrix *pMatrix);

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

private:
    const MilPoint2D *GetSegmentLastPoint(const MilSegment *pSegment) const;
    const MilPoint2D *GetCurrentSegmentStartD() const;
    void ToFloat(const MilPoint2D &pt, MilPoint2F &ptOut) const;

public:
    MilPathFigure *m_pFigure;                       // +0x08
    UINT m_cbFigure;                                // +0x10
    const CMILMatrix *m_pMatrix;                    // +0x18 NULL for identity
    DynArray<CMilSlaveResource *, 1> *m_pResources; // +0x20 PathGeometryData's resource list (not read here)
    mutable const MilSegment *m_pSegment;           // +0x28 the current segment
    mutable UINT m_uPointIndex;                     // +0x30 inside a poly line
    mutable UINT m_uSegmentIndex;                   // +0x34 (== Count: the implicit closing segment)
    mutable UINT m_uStopSegment;                    // +0x38
    mutable UINT m_uStopPoint;                      // +0x3C
    mutable MilPoint2F m_ptCurrent;                 // +0x40 GetCurrentSegment's point
    BYTE m_rgUnused[0x58];                          // +0x48
    mutable MilPoint2F m_ptStart;                   // +0xA0 GetStartPoint / GetCurrentSegmentStart
    mutable MilPoint2F m_ptEnd;                     // +0xA8
    mutable bool m_fEndPointValid;                  // +0xB0
    UINT m_uUnused;                                 // +0xB4 (cleared by SetFigureData)
};
static_assert(offsetof(PathFigureData, m_pSegment) == 0x28, "PathFigureData layout");
static_assert(offsetof(PathFigureData, m_ptStart) == 0xA0, "PathFigureData layout");
static_assert(sizeof(PathFigureData) == 0xB8, "PathFigureData layout");
