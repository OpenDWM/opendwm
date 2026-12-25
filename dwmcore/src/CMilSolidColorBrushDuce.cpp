// docs/CMilSolidColorBrushDuce.md

#include "CMilSolidColorBrushDuce.h"
#include "CMilSlaveHandleTable.h"

// 0x7FF4E0F1DF4 CMilSolidColorBrushDuce::~CMilSolidColorBrushDuce
CMilSolidColorBrushDuce::~CMilSolidColorBrushDuce()
{
    UnRegisterNotifiers();
}

// 0x7FF4E14D7C4 CMilSolidColorBrushDuce::CreateFromColor
// A brush of the colour with opacity 1 (the drawing code's colour brushes); *ppBrush gets a reference.
HRESULT CMilSolidColorBrushDuce::CreateFromColor(CMilSolidColorBrushDuce **ppBrush, CComposition *pComposition,
                                                 D3DCOLORVALUE &color)
{
    CMilSolidColorBrushDuce *pBrush = HeapNewClear<CMilSolidColorBrushDuce>(pComposition);
    if (!pBrush)
    {
        DoStackCapture(E_OUTOFMEMORY, 68);
        return E_OUTOFMEMORY;
    }
    pBrush->m_opacity = 1.0;
    pBrush->m_color = color;
    pBrush->AddRef();
    *ppBrush = pBrush;
    return S_OK;
}

// 0x7FF4E0D3B08 CMilSolidColorBrushDuce::IsOfType
bool CMilSolidColorBrushDuce::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_SOLIDCOLORBRUSH || type == TYPE_BRUSH;
}

// 0x7FF4E0F1764 CMilSolidColorBrushDuce::UnRegisterNotifiers
void CMilSolidColorBrushDuce::UnRegisterNotifiers()
{
    UnRegisterNotifier(m_pTransform);
    UnRegisterNotifier(m_pRelativeTransform);
    UnRegisterNotifier(m_pOpacityAnimations);
    UnRegisterNotifier(m_pColorAnimations);
}

// 0x7FF4E0B44A8 CMilSolidColorBrushDuce::HasRealizationContextChanged (the folded `return 0`)
BOOL CMilSolidColorBrushDuce::HasRealizationContextChanged(const BrushContext *pContext) const
{
    UNREFERENCED_PARAMETER(pContext);
    return FALSE;
}

// 0x7FF4E148CA0 CMilSolidColorBrushDuce::IsConstantOpaque
bool CMilSolidColorBrushDuce::IsConstantOpaque()
{
    return !m_pOpacityAnimations && m_opacity == 1.0 && m_color.a == 1.0f && !m_pColorAnimations;
}

// 0x7FF4E0B441C CMilSolidColorBrushDuce::NeedsBounds (the folded `return false`)
bool CMilSolidColorBrushDuce::NeedsBounds(const BrushContext *pContext) const
{
    UNREFERENCED_PARAMETER(pContext);
    return false;
}

// 0x7FF4E0F3A50 CMilSolidColorBrushDuce::ProcessUpdate
HRESULT CMilSolidColorBrushDuce::ProcessUpdate(CMilSlaveHandleTable *pTable, const MILCMD_SOLIDCOLORBRUSH *pCmd)
{
    HRESULT hr = S_OK;
    MILCMD_SOLIDCOLORBRUSH cmd = *pCmd;

    UnRegisterNotifiers();

    m_opacity = cmd.opacity;
    if (cmd.hOpacityAnimations)
    {
        m_pOpacityAnimations =
            static_cast<CMilSlaveDouble *>(pTable->GetResource(cmd.hOpacityAnimations, TYPE_DOUBLERESOURCE));
        if (!m_pOpacityAnimations)
            IFCFAIL(UCEERR_MALFORMEDPACKET, 2224);
    }
    else
    {
        m_pOpacityAnimations = nullptr;
    }

    if (cmd.hTransform)
    {
        m_pTransform = static_cast<CMilTransformDuce *>(pTable->GetResource(cmd.hTransform, TYPE_TRANSFORM));
        if (!m_pTransform)
            IFCFAIL(UCEERR_MALFORMEDPACKET, 2244);
    }
    else
    {
        m_pTransform = nullptr;
    }

    if (cmd.hRelativeTransform)
    {
        m_pRelativeTransform =
            static_cast<CMilTransformDuce *>(pTable->GetResource(cmd.hRelativeTransform, TYPE_TRANSFORM));
        if (!m_pRelativeTransform)
            IFCFAIL(UCEERR_MALFORMEDPACKET, 2264);
    }
    else
    {
        m_pRelativeTransform = nullptr;
    }

    m_color = cmd.color;
    if (cmd.hColorAnimations)
    {
        m_pColorAnimations =
            static_cast<CMilSlaveColor *>(pTable->GetResource(cmd.hColorAnimations, TYPE_COLORRESOURCE));
        if (!m_pColorAnimations)
            IFCFAIL(UCEERR_MALFORMEDPACKET, 2284);
    }
    else
    {
        m_pColorAnimations = nullptr;
    }

    IFC(RegisterNotifiers(pTable), 2294);

Cleanup:
    if (FAILED(hr))
        UnRegisterNotifiers();
    NotifyOnChanged(NotificationEventArgs::None);
    return hr;
}

// 0x7FF4E0F3B0C CMilSolidColorBrushDuce::RegisterNotifiers
HRESULT CMilSolidColorBrushDuce::RegisterNotifiers(CMilSlaveHandleTable *pTable)
{
    UNREFERENCED_PARAMETER(pTable);
    HRESULT hr;
    IFC(RegisterNotifier(m_pTransform), 2318);
    IFC(RegisterNotifier(m_pRelativeTransform), 2319);
    IFC(RegisterNotifier(m_pOpacityAnimations), 2320);
    IFC(RegisterNotifier(m_pColorAnimations), 2321);
Cleanup:
    return hr;
}

// 0x7FF4E0F2F38 CMilSolidColorBrushDuce::GetBrushRealizationInternal
// The colour (the animation's when there is one) with its alpha scaled by the opacity.
HRESULT CMilSolidColorBrushDuce::GetBrushRealizationInternal(const BrushContext *pContext, DXGI_FORMAT format,
                                                             bool fFlag, ColorSpace colorSpace, CMILBrush **ppBrush)
{
    UNREFERENCED_PARAMETER(pContext);
    UNREFERENCED_PARAMETER(format);
    UNREFERENCED_PARAMETER(fFlag);
    UNREFERENCED_PARAMETER(colorSpace);

    float opacity;
    HRESULT hr = GetBrushOpacity(m_opacity, m_pOpacityAnimations, &opacity);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 58);
        return hr;
    }

    D3DCOLORVALUE color = m_pColorAnimations ? m_pColorAnimations->m_value : m_color;
    color.a *= opacity;
    static_cast<IMILBrushSolid &>(m_realization).SetColor(&color);
    *ppBrush = static_cast<CMILBrush *>(&m_realization);
    return hr;
}
