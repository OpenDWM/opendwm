// docs/CBrushResourceRealizer.md

#include "CBrushResourceRealizer.h"
#include "CContextState.h"
#include "CEffectList.h"
#include "CMilBrushDuce.h"

// 0x7FF4E0DF67C CBrushResourceRealizer::CBrushResourceRealizer
CBrushResourceRealizer::CBrushResourceRealizer(CMilBrushDuce *pBrush) : m_pBrush(pBrush), m_pEffects(nullptr)
{
}

// 0x7FF4E0DF5B8 CBrushResourceRealizer::~CBrushResourceRealizer
CBrushResourceRealizer::~CBrushResourceRealizer()
{
    if (m_pEffects)
        m_pEffects->Release();
}

// 0x7FF4E0DF610 CBrushRealizer::CreateResourceRealizer
HRESULT CBrushRealizer::CreateResourceRealizer(CMilBrushDuce *pBrush, CBrushRealizer **ppRealizer)
{
    void *pv = WPF::g_pProcessHeap->Alloc(sizeof(CBrushResourceRealizer));
    CBrushResourceRealizer *pRealizer = pv ? new (pv) CBrushResourceRealizer(pBrush) : nullptr;
    if (!pRealizer)
    {
        DoStackCapture(E_OUTOFMEMORY, 121);
        return E_OUTOFMEMORY;
    }
    pRealizer->AddRef();
    *ppRealizer = pRealizer;
    return S_OK;
}

// 0x7FF4E0CBBF8 CBrushResourceRealizer::EnsureRealization
HRESULT CBrushResourceRealizer::EnsureRealization(UINT uAdapterIndex, DisplayId displayId, BrushContext *pBrushContext,
                                                  const CContextState *pContextState, DXGI_FORMAT fmtTarget, bool fTargetHasAlpha,
                                                  ColorSpace colorSpace, IRenderTargetCreator *pCreator)
{
    pBrushContext->pCreator = pCreator;
    pBrushContext->compositingMode = pContextState->m_pRenderOptions->compositingMode;
    if (!pBrushContext->fBrushIsUsedFor3D)
    {
        memcpy(&pBrushContext->matWorldToSample, &pContextState->m_worldToDevice, sizeof(pBrushContext->matWorldToSample));
        pBrushContext->rcClip = pContextState->m_aliasedClip.m_rc;
    }
    pBrushContext->uAdapterIndex = uAdapterIndex;
    pBrushContext->m_fHasMetaTransform = false;
    reinterpret_cast<CBaseMatrix *>(&pBrushContext->m_matMetaToSubTarget)->SetToIdentity();
    CBrushRealizer::FreeRealizationResources();

    CMILBrush *pBrush = nullptr;
    HRESULT hr = m_pBrush->GetBrushRealizationNoRef(pBrushContext, fmtTarget, fTargetHasAlpha, colorSpace, &pBrush);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 720);
        return hr;
    }

    SetRealizedBrush(pBrush, false);
    hr = ReplaceBrushMetaIntermedateWithInternalIntermediate(pBrushContext, uAdapterIndex, displayId);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 729);
        return hr;
    }

    if (!pBrushContext->fBrushIsUsedFor3D && pBrushContext->m_fHasMetaTransform)
        pBrushContext->matWorldToSample.Multiply(*reinterpret_cast<const CBaseMatrix *>(&pBrushContext->m_matMetaToSubTarget));
    return hr;
}

// 0x7FF4E0CBDBC CBrushResourceRealizer::FreeRealizationResources
void CBrushResourceRealizer::FreeRealizationResources()
{
    CBrushRealizer::FreeRealizationResources();
    m_pBrush->FreeRealizationResources();
}

// 0x7FF4E0CBE50 CBrushResourceRealizer::GetRealizedEffectsNoRef
HRESULT CBrushResourceRealizer::GetRealizedEffectsNoRef(IMILEffectList **ppEffects)
{
    HRESULT hr = S_OK;
    float rOpacity = GetOpacityFromRealizedBrush();
    if (rOpacity == 1.0f)
    {
        *ppEffects = nullptr;
        return hr;
    }

    if (!m_pEffects)
    {
        IMILEffectList *pEffects = nullptr;
        hr = MILCreateEffectList(&pEffects);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 802);
            return hr;
        }
        m_pEffects = pEffects;
    }

    m_pEffects->Clear();
    hr = m_pEffects->Add(CLSID_MILEffectAlphaScale, sizeof(rOpacity), &rOpacity);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 828);
        return hr;
    }
    *ppEffects = m_pEffects;
    return hr;
}
