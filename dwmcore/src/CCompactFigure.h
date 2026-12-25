#pragma once

// docs/CCompactFigure.md: the base of the fixed-size figures (CRectangleFigure, CParallelogramFigure): closed, fillable
// figures of line segments (and the rounded rectangle's Bezier corners) without gaps or stops. The default bodies are
// the folded ones their vtables share.

#include "IFigureData.h"

class CCompactFigure : public IFigureData
{
public:
    bool IsEmpty() const override { return false; }                         // +0x08 0x7FF4E0B441C (folded)
    bool HasNoSegments() const override { return false; }                   // +0x10 0x7FF4E0B441C (folded)
    bool IsClosed() const override { return true; }                         // +0x20 0x7FF4E0BA48C (folded)
    bool HasGaps() const override { return false; }                         // +0x30 0x7FF4E0B441C (folded)
    bool IsAtAGap() const override { return false; }                        // +0x38 0x7FF4E0B441C (folded)
    bool IsFillable() const override { return true; }                       // +0x40 0x7FF4E0BA48C (folded)
    void SetStop() const override {}                                        // +0x98 0x7FF4E0B44CC (folded)
    void ResetStop() const override {}                                      // +0xA0 0x7FF4E0B44CC (folded)
    bool IsStopSet() const override { return false; }                       // +0xA8 0x7FF4E0B441C (folded)

protected:
    static void ComputeBoundsOfPoints(const MilPoint2F *prgPoints, UINT cPoints, MilRectF &rc);
};
