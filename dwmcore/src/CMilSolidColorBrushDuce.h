#pragma once

// docs/CMilSolidColorBrushDuce.md: a solid colour brush with an opacity; both optionally from value resources. Its
// realization is the embedded CMILBrushSolid (+0x68).

#include "CMilBrushDuce.h"
#include "CMILBrushSolid.h"
#include "CMilTransformDuce.h"
#include "TMilSlaveValue.h"

class CMilSolidColorBrushDuce : public CMilBrushDuce
{
public:
    explicit CMilSolidColorBrushDuce(CComposition *pComposition) : CMilBrushDuce(pComposition) {}
    ~CMilSolidColorBrushDuce() override;

    static HRESULT CreateFromColor(CMilSolidColorBrushDuce **ppBrush, CComposition *pComposition,
                                   D3DCOLORVALUE &color);

    // Vtable 0x7FF4E176A20.
    bool IsOfType(MIL_RESOURCE_TYPE type) const override;                               // +0x30
    void UnRegisterNotifiers() override;                                                // +0x38
    BOOL HasRealizationContextChanged(const BrushContext *pContext) const override;     // +0x58
    bool IsConstantOpaque() override;                                                   // +0x60
    bool NeedsBounds(const BrushContext *pContext) const override;                      // +0x68
    HRESULT GetBrushRealizationInternal(const BrushContext *pContext, DXGI_FORMAT format, bool fFlag,
                                        ColorSpace colorSpace, CMILBrush **ppBrush) override;  // +0x78

    HRESULT ProcessUpdate(CMilSlaveHandleTable *pTable, const MILCMD_SOLIDCOLORBRUSH *pCmd);
    HRESULT RegisterNotifiers(CMilSlaveHandleTable *pTable);

    double m_opacity;                               // +0x30
    CMilSlaveDouble *m_pOpacityAnimations;          // +0x38
    CMilTransformDuce *m_pTransform;                // +0x40
    CMilTransformDuce *m_pRelativeTransform;        // +0x48
    D3DCOLORVALUE m_color;                          // +0x50
    CMilSlaveColor *m_pColorAnimations;             // +0x60
    LocalMILObject<CMILBrushSolid> m_realization;   // +0x68
};
static_assert(offsetof(CMilSolidColorBrushDuce, m_opacity) == 0x30, "CMilSolidColorBrushDuce layout");
static_assert(offsetof(CMilSolidColorBrushDuce, m_realization) == 0x68, "CMilSolidColorBrushDuce layout");
static_assert(sizeof(CMilSolidColorBrushDuce) == 0xA0, "CMilSolidColorBrushDuce layout");
