#pragma once

// docs/CMilLinearGradientBrushDuce.md: a linear gradient brush: opacity, start and end points (each optionally from a
// value resource), two transforms, and a copy of the command's gradient stops. Its realizations are the embedded
// CMILBrushLinearGradient (+0xD8) and, for a single stop, CMILBrushSolid (+0x1B0).

#include "CMilGradientBrushDuce.h"
#include "CMILBrushLinearGradient.h"
#include "CMilTransformDuce.h"
#include "TMilSlaveValue.h"

class CMilLinearGradientBrushDuce : public CMilGradientBrushDuce
{
public:
    explicit CMilLinearGradientBrushDuce(CComposition *pComposition) : CMilGradientBrushDuce(pComposition) {}
    ~CMilLinearGradientBrushDuce() override;

    // Vtable 0x7FF4E1772C0.
    bool IsOfType(MIL_RESOURCE_TYPE type) const override;                               // +0x30
    void UnRegisterNotifiers() override;                                                // +0x38
    BOOL HasRealizationContextChanged(const BrushContext *pContext) const override;     // +0x58
    bool IsConstantOpaque() override;                                                   // +0x60
    bool NeedsBounds(const BrushContext *pContext) const override;                      // +0x68
    HRESULT GetBrushRealizationInternal(const BrushContext *pContext, DXGI_FORMAT format, bool fFlag,
                                        ColorSpace colorSpace, CMILBrush **ppBrush) override;  // +0x78

    HRESULT ProcessUpdate(CMilSlaveHandleTable *pTable, const MILCMD_LINEARGRADIENTBRUSH *pCmd, const void *pvData,
                          UINT cbData);
    HRESULT RegisterNotifiers(CMilSlaveHandleTable *pTable);
    HRESULT GetLinearGradientRealization(const MilPointAndSizeD *pBounds, CGradientColorData *pColorData,
                                         CMILBrushLinearGradient *pRealization);
    HRESULT RealizeGradientPoints(const MilPointAndSizeD *pBounds, MilPoint2F *pStart, MilPoint2F *pEnd,
                                  MilPoint2F *pDirection);

    MilPointAndSizeD m_rcLastRealizationBounds;             // +0x30 the bounds of the last realization
    double m_opacity;                                       // +0x50
    CMilSlaveDouble *m_pOpacityAnimations;                  // +0x58
    CMilTransformDuce *m_pTransform;                        // +0x60
    CMilTransformDuce *m_pRelativeTransform;                // +0x68
    MilColorInterpolationMode::Enum m_colorInterpolationMode;   // +0x70
    MilBrushMappingMode::Enum m_mappingMode;                // +0x74
    MilGradientWrapMode::Enum m_spreadMethod;               // +0x78
    UINT m_cbGradientStops;                                 // +0x7C
    MilGradientStop *m_pGradientStops;                      // +0x80 heap copy of the command's stops
    DynArray<CMilSlaveResource *, 1> m_resources;           // +0x88 only the NULL entry
    MilPoint2D m_startPoint;                                // +0xA8
    CMilSlavePoint *m_pStartPointAnimations;                // +0xB8
    MilPoint2D m_endPoint;                                  // +0xC0
    CMilSlavePoint *m_pEndPointAnimations;                  // +0xD0
    LocalMILObject<CMILBrushLinearGradient> m_realization;  // +0xD8
    LocalMILObject<CMILBrushSolid> m_solidRealization;      // +0x1B0
};
static_assert(offsetof(CMilLinearGradientBrushDuce, m_opacity) == 0x50, "CMilLinearGradientBrushDuce layout");
static_assert(offsetof(CMilLinearGradientBrushDuce, m_resources) == 0x88, "CMilLinearGradientBrushDuce layout");
static_assert(offsetof(CMilLinearGradientBrushDuce, m_realization) == 0xD8, "CMilLinearGradientBrushDuce layout");
static_assert(offsetof(CMilLinearGradientBrushDuce, m_solidRealization) == 0x1B0, "CMilLinearGradientBrushDuce layout");
static_assert(sizeof(CMilLinearGradientBrushDuce) == 0x1E8, "CMilLinearGradientBrushDuce layout");
