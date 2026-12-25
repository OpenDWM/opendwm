#pragma once

// docs/CPopulationSinkAdapter.md: a population sink that writes the figures into a CShape (through its figures'
// IFigureBuilder). Each point is held back until the next one, so that the smooth and stroke states that follow it
// in the population protocol are applied to it.

#include "IPopulationSink.h"

class CShape;
class IFigureBuilder;

class CPopulationSinkAdapter : public IPopulationSink
{
public:
    // Built inline by CShapeBase::ClipWithRect.
    CPopulationSinkAdapter(CShape *pShape)
        : m_pShape(pShape), m_pFigure(nullptr), m_state(0), m_fSmooth(false), m_fStroked(true),
          m_fStrokeStateChanged(false)
    {
    }

    HRESULT StartFigure(const GpPointR &pt) override;               // +0x08
    HRESULT AddLine(const GpPointR &pt) override;                   // +0x10
    void SetCurrentVertexSmooth(bool fSmooth) override;             // +0x18
    void SetStrokeState(bool fStroked) override;                    // +0x20
    HRESULT EndFigure(bool fClosed) override;                       // +0x28
    void SetFillMode(MilFillMode::Enum fillMode) override;          // +0x30

private:
    HRESULT FlushPendingPoint();

public:
    CShape *m_pShape;               // +0x08
    IFigureBuilder *m_pFigure;      // +0x10
    int m_state;                    // +0x18 1: m_ptPending holds a point
    GpPointR m_ptPending;           // +0x20
    BYTE m_rgUnused[0x20];          // +0x30
    bool m_fSmooth;                 // +0x50
    bool m_fStroked;                // +0x51
    bool m_fStrokeStateChanged;     // +0x52
};
static_assert(offsetof(CPopulationSinkAdapter, m_fSmooth) == 0x50, "CPopulationSinkAdapter layout");
static_assert(sizeof(CPopulationSinkAdapter) == 0x58, "CPopulationSinkAdapter layout");
