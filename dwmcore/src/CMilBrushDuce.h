#pragma once

// docs/CMilBrushDuce.md: the abstract brush resource. The drawing code realizes a brush per drawing call
// (GetRealizer, GetBrushRealizationNoRef, layer 9); OnChanged marks the realization dirty.

#include "CMilSlaveResource.h"
#include "CBrushRealizer.h"
#include "MilImaging.h"

class CMILBrush;


class CMilBrushDuce : public CMilSlaveResource
{
public:
    ~CMilBrushDuce() override;

    // Vtable 0x7FF4E176900.
    bool IsOfType(MIL_RESOURCE_TYPE type) const override;                               // +0x30

protected:
    BOOL OnChanged(NotificationEventArgs::Flags flags) override;                        // +0x40

public:
    virtual HRESULT GetRealizer(const BrushContext *pContext, CBrushRealizer **ppRealizer);     // +0x48
    // (guess: name) No override returns anything but false.
    virtual bool RealizationWillHaveSource() const { return false; }                           // +0x50
    virtual BOOL HasRealizationContextChanged(const BrushContext *pContext) const;             // +0x58
    virtual bool IsConstantOpaque() { return false; }                                          // +0x60
    virtual bool NeedsBounds(const BrushContext *pContext) const = 0;                           // +0x68
    virtual void FreeRealizationResources() {}                                                 // +0x70
    virtual HRESULT GetBrushRealizationInternal(const BrushContext *pContext, DXGI_FORMAT format, bool fFlag,
                                                ColorSpace colorSpace, CMILBrush **ppBrush) = 0;    // +0x78

    HRESULT GetBrushRealizationNoRef(const BrushContext *pContext, DXGI_FORMAT format, bool fFlag,
                                     ColorSpace colorSpace, CMILBrush **ppBrush);

protected:
    // The factory creates every brush with its realization dirty.
    explicit CMilBrushDuce(CComposition *pComposition)
    {
        UNREFERENCED_PARAMETER(pComposition);
        SetDirty();
    }

public:
    CBrushRealizer *m_pRealizer;            // +0x20 created by GetRealizer, a reference
    CMILBrush *m_pCurrentRealization;       // +0x28 the last GetBrushRealizationInternal result (no reference)
};
static_assert(offsetof(CMilBrushDuce, m_pRealizer) == 0x20, "CMilBrushDuce layout");
static_assert(sizeof(CMilBrushDuce) == 0x30, "CMilBrushDuce layout");

// The opacity of a brush: the double resource's value (or the constant) clamped to [0, 1]; NaN gives 0. Inlined in the
// brushes with its own trace line (150).
HRESULT GetBrushOpacity(double opacity, CMilSlaveResource *pOpacityAnimations, float *pOpacity);
