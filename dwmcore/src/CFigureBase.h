#pragma once

// docs/CFigureBase.md: the algorithms on one figure (an IFigureData wrapper built on the stack by the shape code).

#include "IFigureData.h"
#include "IPopulationSink.h"

class CBounds;

// Vtable CFigureBase::`vftable' (0x7FF4E17E258): only the destructor.
class CFigureBase
{
public:
    CFigureBase(const IFigureData &figure) : m_pFigure(&figure) {}
    virtual ~CFigureBase() {}

    HRESULT Populate(IPopulationSink *pSink, const CMILMatrix *pMatrix) const;
    HRESULT UpdateBounds(CBounds &bounds, const CMILMatrix *pMatrix) const;

    const IFigureData *m_pFigure;   // +0x08

    DECLARE_PROCESS_HEAP_DELETE
};
static_assert(sizeof(CFigureBase) == 0x10, "CFigureBase layout");
