#pragma once

// docs/CFigureTask.md, CBoundsTask.md: a visitor over the segments of a figure (DoLine gets each segment's first
// point), and the subclass that accumulates bounds.

#include "IFigureData.h"
#include "IPopulationSink.h"

class CBounds;

class CFigureTask : public CFlatteningSink
{
public:
    CFigureTask() : m_fAborted(false) {}

    virtual HRESULT DoLine(const MilPoint2F &pt) = 0;      // +0x20

    HRESULT TraverseForward(const IFigureData &figure);

    bool m_fAborted;        // +0x08 set by DoLine to stop the walk
};

// Vtable 0x7FF4E17E5F0 (CFlatteningSink's slots, then DoLine).
class CBoundsTask : public CFigureTask
{
public:
    CBoundsTask(CBounds *pBounds, const CMILMatrix *pMatrix) : m_pBounds(pBounds), m_pMatrix(pMatrix) {}

    HRESULT DoLine(const MilPoint2F &pt) override;
    void DoLineNoHRESULT(const MilPoint2F &pt);

    CBounds *m_pBounds;             // +0x10
    const CMILMatrix *m_pMatrix;    // +0x18
    GpPointR m_pt;                  // +0x20
};
static_assert(offsetof(CBoundsTask, m_pBounds) == 0x10, "CBoundsTask layout");
static_assert(sizeof(CBoundsTask) == 0x30, "CBoundsTask layout");
