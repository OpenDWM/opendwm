#pragma once

// The geometry pipeline's sink interfaces (docs/CScanner.md, docs/CStripClipper.md, docs/CPopulationSinkAdapter.md).
// CFigureBase::Populate feeds figures to an IPopulationSink (CScanner and its subclasses, CStripClipper,
// CPopulationSinkAdapter); CFlatteningSink receives the points of flattened curves (CScanner::CChainList,
// CStripClipper, CFigureTask).

#include "GpPointR.h"
#include "milcore.h"
#include "WPF.h"

// Vtable IPopulationSink::`vftable' (0x7FF4E17E368): the destructor, then six pure methods.
class IPopulationSink
{
public:
    virtual ~IPopulationSink() {}
    virtual HRESULT StartFigure(const GpPointR &pt) = 0;            // +0x08
    virtual HRESULT AddLine(const GpPointR &pt) = 0;                // +0x10
    virtual void SetCurrentVertexSmooth(bool fSmooth) = 0;          // +0x18
    virtual void SetStrokeState(bool fStroked) = 0;                 // +0x20
    virtual HRESULT EndFigure(bool fClosed) = 0;                    // +0x28
    virtual void SetFillMode(MilFillMode::Enum fillMode) = 0;       // +0x30

    DECLARE_PROCESS_HEAP_DELETE
};

// Vtable CFlatteningSink::`vftable' (0x7FF4E17E348): the destructor, then three methods whose base bodies are the
// folded `return E_NOTIMPL` (0x7FF4E155628). Names of slots 1 and 3 from WPF (guess); dwmcore has no curves, so only
// AcceptPoint is ever overridden.
class CFlatteningSink
{
public:
    virtual ~CFlatteningSink() {}
    virtual HRESULT Begin(const GpPointR &pt)                                           // +0x08
    {
        UNREFERENCED_PARAMETER(pt);
        return E_NOTIMPL;
    }
    virtual HRESULT AcceptPoint(const GpPointR &pt, double t, bool &fAborted)          // +0x10
    {
        UNREFERENCED_PARAMETER(pt);
        UNREFERENCED_PARAMETER(t);
        UNREFERENCED_PARAMETER(fAborted);
        return E_NOTIMPL;
    }
    virtual HRESULT AcceptPointAndTangent(const GpPointR &pt, const GpPointR &vecTangent, bool fLast)  // +0x18
    {
        UNREFERENCED_PARAMETER(pt);
        UNREFERENCED_PARAMETER(vecTangent);
        UNREFERENCED_PARAMETER(fLast);
        return E_NOTIMPL;
    }

    DECLARE_PROCESS_HEAP_DELETE
};
