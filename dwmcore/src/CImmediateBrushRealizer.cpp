// docs/CImmediateBrushRealizer.md

#include "CImmediateBrushRealizer.h"
#include "CMetaBitmapRenderTarget.h"
#include "IMILEffectList.h"
#include "Instrumentation.h"

// 0x7FF4E0BE640 CImmediateBrushRealizer::CImmediateBrushRealizer
CImmediateBrushRealizer::CImmediateBrushRealizer() : m_pEffectMetaIntermediate(nullptr), m_pEffects(nullptr)
{
}

// 0x7FF4E0BA500 CImmediateBrushRealizer::~CImmediateBrushRealizer
CImmediateBrushRealizer::~CImmediateBrushRealizer()
{
    if (m_pEffects)
        m_pEffects->Release();
}

// 0x7FF4E0BAD8C CImmediateBrushRealizer::GetRealizedEffectsNoRef
HRESULT CImmediateBrushRealizer::GetRealizedEffectsNoRef(IMILEffectList **ppEffects)
{
    *ppEffects = m_pEffects;
    return S_OK;
}

// 0x7FF4E0BD9B8 CImmediateBrushRealizer::RestoreMetaIntermediates
void CImmediateBrushRealizer::RestoreMetaIntermediates()
{
    CBrushRealizer::RestoreMetaIntermediates();
    PutBackEffectMetaIntermediate();
}

// 0x7FF4E0BD9D8 CImmediateBrushRealizer::PutBackEffectMetaIntermediate
void CImmediateBrushRealizer::PutBackEffectMetaIntermediate()
{
    if (m_pEffectMetaIntermediate)
    {
        m_pEffects->ReplaceResource(0, reinterpret_cast<IUnknown *>(static_cast<CMILCOMBase *>(m_pEffectMetaIntermediate)));
        m_pEffectMetaIntermediate->Release();
        m_pEffectMetaIntermediate = nullptr;
    }
}

// 0x7FF4E0BD9FC CImmediateBrushRealizer::SetMILBrush
void CImmediateBrushRealizer::SetMILBrush(CMILBrush *pBrush, IMILEffectList *pEffects, bool fSkipMetaFixups)
{
    SetRealizedBrush(pBrush, fSkipMetaFixups);
    SetEffect(pEffects, fSkipMetaFixups);
}

// 0x7FF4E0BDA3C CImmediateBrushRealizer::SetEffect
// (The binary does not release m_pEffects first: a realizer gets its effects once.)
void CImmediateBrushRealizer::SetEffect(IMILEffectList *pEffects, bool fSkipMetaFixups)
{
    IUnknown *pResource = nullptr;
    m_pEffects = pEffects;
    if (pEffects)
        pEffects->AddRef();
    if (!fSkipMetaFixups && m_pEffects)
    {
        UINT cResources;
        m_pEffects->GetTotalResourceCount(&cResources);
        if (cResources == 1)
        {
            m_pEffects->GetResource(0, &pResource);
            pResource->QueryInterface(IID_CMetaBitmapRenderTarget, reinterpret_cast<void **>(&m_pEffectMetaIntermediate));
        }
    }
    if (pResource)
        pResource->Release();
}

// 0x7FF4E0BEF20 CImmediateBrushRealizer::EnsureRealization
// A target outside any adapter (-1) uses adapter 0.
HRESULT CImmediateBrushRealizer::EnsureRealization(UINT uAdapterIndex, DisplayId displayId, BrushContext *pBrushContext,
                                                   const CContextState *pContextState, DXGI_FORMAT fmtTarget,
                                                   bool fTargetHasAlpha, ColorSpace colorSpace,
                                                   IRenderTargetCreator *pCreator)
{
    UNREFERENCED_PARAMETER(pContextState);
    UNREFERENCED_PARAMETER(fmtTarget);
    UNREFERENCED_PARAMETER(fTargetHasAlpha);
    UNREFERENCED_PARAMETER(colorSpace);
    UNREFERENCED_PARAMETER(pCreator);

    if (uAdapterIndex == 0xFFFFFFFF)
        uAdapterIndex = 0;
    HRESULT hr = ReplaceBrushMetaIntermedateWithInternalIntermediate(pBrushContext, uAdapterIndex, displayId);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 1002);
        return hr;
    }
    hr = ReplaceEffectMetaIntermedateWithInternalIntermediate(uAdapterIndex, displayId);
    if (FAILED(hr))
        DoStackCapture(hr, 1006);
    return hr;
}

// 0x7FF4E0BEFA0 CImmediateBrushRealizer::ReplaceEffectMetaIntermedateWithInternalIntermediate
HRESULT CImmediateBrushRealizer::ReplaceEffectMetaIntermedateWithInternalIntermediate(ULONG uAdapterIndex,
                                                                                      DisplayId displayId)
{
    if (!m_pEffectMetaIntermediate)
        return S_OK;

    IMILRenderTargetBitmap *pSubTarget = nullptr;
    IMILBitmapSource *pBitmap = nullptr;
    D2DMatrix matrix;
    HRESULT hr = m_pEffectMetaIntermediate->GetCompatibleSubRenderTargetNoRef(uAdapterIndex, displayId, &pSubTarget, &matrix);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 1159);
    }
    else
    {
        hr = pSubTarget->GetBitmapSource(&pBitmap);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 1161);
        }
        else
        {
            hr = m_pEffects->ReplaceResource(0, pBitmap);
            if (FAILED(hr))
                DoStackCapture(hr, 1163);
        }
    }
    if (pBitmap)
        pBitmap->Release();
    return hr;
}

// 0x7FF4E0EC570 CImmediateBrushRealizer::SetSolidColorBrush
void CImmediateBrushRealizer::SetSolidColorBrush(const D3DCOLORVALUE *pColor)
{
    m_solidBrush.SetColor(pColor);
    SetRealizedBrush(&m_solidBrush, true);
    m_pEffects = nullptr;
}
