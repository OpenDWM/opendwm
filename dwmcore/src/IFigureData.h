#pragma once

// The figure interfaces (docs/CFigureData.md): IFigureData is the read side every figure class implements (CFigureData,
// PathFigureData, CRectangleFigure, CParallelogramFigure); IFigureBuilder is CFigureData's write side.
//
// A figure is a start point and segments; GetCurrentSegment gives the segment's kind (1: line, 1 point; otherwise a
// cubic Bezier, 3 points) and its points. CFigureBase::Populate and CFigureTask walk them with SetToFirstSegment /
// SetToNextSegment.

#include "TMilRect.h"
#include "WPF.h"

class CMILMatrix;

// Vtable IFigureData::`vftable' (0x7FF4E17ADF0): the destructor and 25 pure methods.
class IFigureData
{
public:
    virtual ~IFigureData() {}
    virtual bool IsEmpty() const = 0;                                                       // +0x08
    virtual bool HasNoSegments() const = 0;                                                 // +0x10
    virtual HRESULT GetCountsEstimate(UINT &cSegments, UINT &cPoints) const = 0;            // +0x18
    virtual bool IsClosed() const = 0;                                                      // +0x20
    virtual bool IsAtASmoothJoin() const = 0;                                               // +0x28
    virtual bool HasGaps() const = 0;                                                       // +0x30
    virtual bool IsAtAGap() const = 0;                                                      // +0x38
    virtual bool IsFillable() const = 0;                                                    // +0x40
    virtual bool IsAParallelogram() const = 0;                                              // +0x48
    virtual bool IsAxisAlignedRectangle() const = 0;                                        // +0x50
    virtual void GetAsRectangle(MilRectF &rc) const = 0;                                    // +0x58
    virtual void GetAsWellOrderedRectangle(MilRectF &rc) const = 0;                         // +0x60
    virtual void GetParallelogramVertices(MilPoint2F *prgPoints,
                                          const CMILMatrix *pMatrix) const = 0;             // +0x68
    virtual void GetRectangleCorners(MilPoint2F *prgCorners) const = 0;                     // +0x70
    virtual bool SetToFirstSegment() const = 0;                                             // +0x78
    virtual bool GetCurrentSegment(BYTE &type, const MilPoint2F *&pPoints) const = 0;       // +0x80
    virtual bool SetToNextSegment() const = 0;                                              // +0x88
    virtual const MilPoint2F &GetCurrentSegmentStart() const = 0;                           // +0x90
    virtual void SetStop() const = 0;                                                       // +0x98
    virtual void ResetStop() const = 0;                                                     // +0xA0
    virtual bool IsStopSet() const = 0;                                                     // +0xA8
    virtual const MilPoint2F &GetStartPoint() const = 0;                                    // +0xB0
    virtual const MilPoint2F &GetEndPoint() const = 0;                                      // +0xB8
    virtual bool SetToLastSegment() const = 0;                                              // +0xC0
    virtual bool SetToPreviousSegment() const = 0;                                          // +0xC8

    DECLARE_PROCESS_HEAP_DELETE
};

// Segment kinds (the low two bits of CFigureData's type byte) and flags.
namespace MilCoreSeg
{
    enum FlagsEnum : BYTE
    {
        TypeLine = 0x1,
        TypeBezier = 0x2,
        TypeMask = 0x3,
        IsAGap = 0x4,
        SmoothJoin = 0x8,
    };
}

// Vtable CFigureData::`vftable'{for `IFigureBuilder'} (0x7FF4E17B0E0).
class IFigureBuilder
{
public:
    virtual HRESULT StartAt(float x, float y) = 0;                      // +0x00
    virtual HRESULT LineTo(float x, float y, bool fSmoothJoin) = 0;     // +0x08
    virtual void SetStrokeState(int fStroked) = 0;                      // +0x10
    virtual HRESULT Close() = 0;                                        // +0x18
    virtual void SetFillable(int fFillable) = 0;                        // +0x20
};
