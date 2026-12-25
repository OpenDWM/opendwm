#pragma once

// docs/CStripClipper.md, CAxisAlignedStripClipper.md: a population sink that clips figures to the strip
// lower <= a*x + b*y <= upper and forwards the clipped figures to the next sink. CShapeBase::ClipWithRect chains two
// axis-aligned ones (y, then x) in front of a CPopulationSinkAdapter.

#include "IPopulationSink.h"

enum PointRegion
{
    PointRegion_Below = 0,      // (guess: names)
    PointRegion_Inside = 1,
    PointRegion_Above = 2,
};

class CStripClipper : public IPopulationSink, public CFlatteningSink
{
public:
    CStripClipper(IPopulationSink *pSink, double rTolerance, double rA, double rB, double rBound1, double rBound2);

    HRESULT StartFigure(const GpPointR &pt) override;                       // +0x08
    HRESULT AddLine(const GpPointR &pt) override;                           // +0x10
    void SetCurrentVertexSmooth(bool fSmooth) override;                     // +0x18
    void SetStrokeState(bool fStroked) override;                            // +0x20
    HRESULT EndFigure(bool fClosed) override;                               // +0x28
    void SetFillMode(MilFillMode::Enum fillMode) override;                  // +0x30
    virtual GpPointR GetIntersectionWithBound(const GpPointR &ptA, const GpPointR &ptB,
                                              PointRegion region) = 0;      // +0x38

    HRESULT AcceptPoint(const GpPointR &pt, double t, bool &fAborted) override;    // CFlatteningSink +0x10

    DECLARE_PROCESS_HEAP_DELETE

protected:
    PointRegion GetPointRegion(const GpPointR &pt);
    HRESULT AddPoint(const GpPointR &pt);
    HRESULT AddIntersectionPointsOnSegment(const GpPointR &ptA, PointRegion regionA, const GpPointR &ptB,
                                           PointRegion regionB, bool fAddEnd);

public:
    bool m_fFigureStarted;          // +0x10 a point has gone to the sink
    GpPointR m_ptStart;             // +0x18
    GpPointR m_ptPrevious;          // +0x28
    PointRegion m_regionPrevious;   // +0x38
    IPopulationSink *m_pSink;       // +0x40
    double m_rTolerance;            // +0x48 (not read)
    double m_rA;                    // +0x50 the strip's direction: v = b*y + a*x
    double m_rB;                    // +0x58
    double m_rLower;                // +0x60
    double m_rUpper;                // +0x68
};
static_assert(offsetof(CStripClipper, m_pSink) == 0x40, "CStripClipper layout");
static_assert(offsetof(CStripClipper, m_rUpper) == 0x68, "CStripClipper layout");

class CAxisAlignedStripClipper : public CStripClipper
{
public:
    // fVertical: the strip is lower <= x <= upper (else on y).
    CAxisAlignedStripClipper(IPopulationSink *pSink, double rTolerance, bool fVertical, double rBound1, double rBound2)
        : CStripClipper(pSink, rTolerance, fVertical ? 1.0 : 0.0, fVertical ? 0.0 : 1.0, rBound1, rBound2),
          m_fVertical(fVertical)
    {
    }

    GpPointR GetIntersectionWithBound(const GpPointR &ptA, const GpPointR &ptB, PointRegion region) override;

    bool m_fVertical;               // +0x70
};
static_assert(sizeof(CAxisAlignedStripClipper) == 0x78, "CAxisAlignedStripClipper layout");
