#pragma once

// docs/CMilGradientBrushDuce.md: the abstract gradient brush (type 0x31). Only static helpers, templated on the
// concrete brush (whose fields they read): the binary has no vtable of its own for it.

#include "CMilBrushDuce.h"
#include "CGradientColorData.h"
#include "CMILBrushSolid.h"

class CMilGradientBrushDuce : public CMilBrushDuce
{
protected:
    explicit CMilGradientBrushDuce(CComposition *pComposition) : CMilBrushDuce(pComposition) {}

    template <typename T>
    static bool IsConstantOpaqueInternal(T *pBrush);
    template <typename T>
    static HRESULT GetGradientColorData(T *pBrush, CGradientColorData *pColorData);
    static HRESULT GetSolidColorRealization(CGradientColorData *pColorData, CMILBrushSolid *pSolid);
};

// 0x7FF4E14AAD0 CMilGradientBrushDuce::IsConstantOpaqueInternal<CMilLinearGradientBrushDuce>
// Opaque when the opacity and every stop's alpha are 1 (comiss/ja: a NaN alpha counts as opaque).
template <typename T>
bool CMilGradientBrushDuce::IsConstantOpaqueInternal(T *pBrush)
{
    const MilGradientStop *pStops = pBrush->m_pGradientStops;
    float opacity;
    HRESULT hr = GetBrushOpacity(pBrush->m_opacity, pBrush->m_pOpacityAnimations, &opacity);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 133);
        return false;
    }
    if (1.0f > opacity)
        return false;

    UINT cStops = pBrush->m_cbGradientStops / sizeof(MilGradientStop);
    for (UINT i = 0; i < cStops; i++)
    {
        if (1.0f > pStops[i].color.a)
            return false;
    }
    return true;
}

// 0x7FF4E1525E8 CMilGradientBrushDuce::GetGradientColorData<CMilLinearGradientBrushDuce>
// The stops (positions in float) with the brush opacity applied.
template <typename T>
HRESULT CMilGradientBrushDuce::GetGradientColorData(T *pBrush, CGradientColorData *pColorData)
{
    HRESULT hr;
    const MilGradientStop *pStops = pBrush->m_pGradientStops;
    float opacity;

    pColorData->Clear();
    IFC(GetBrushOpacity(pBrush->m_opacity, pBrush->m_pOpacityAnimations, &opacity), 202);

    {
        UINT cStops = pBrush->m_cbGradientStops / sizeof(MilGradientStop);
        for (UINT i = 0; i < cStops; i++)
            IFC(pColorData->AddColorWithPosition(&pStops[i].color, static_cast<float>(pStops[i].position)), 217);
    }
    IFC(pColorData->ApplyOpacity(opacity), 224);

Cleanup:
    return hr;
}
