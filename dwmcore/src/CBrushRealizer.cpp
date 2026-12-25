// docs/CBrushRealizer.md

#include "CBrushRealizer.h"
#include "CImmediateBrushRealizer.h"
#include "CMILBrushBitmap.h"
#include "CMetaBitmapRenderTarget.h"
#include "Instrumentation.h"

// 0x7FF4E0BE674 CBrushRealizer::CBrushRealizer
CBrushRealizer::CBrushRealizer() : m_pRealizedBrush(nullptr), m_pMetaIntermediate(nullptr)
{
    D3DCOLORVALUE color = {};
    m_solidBrush.SetColor(&color);
}

// 0x7FF4E0BA44C CBrushRealizer::~CBrushRealizer
CBrushRealizer::~CBrushRealizer()
{
    if (m_pRealizedBrush)
        m_pRealizedBrush->Release();
}

// 0x7FF4E0BB104 CBrushRealizer::SetRealizedBrush
// A bitmap brush over a meta bitmap target is noted, for ReplaceBrushMetaIntermedateWithInternalIntermediate.
void CBrushRealizer::SetRealizedBrush(CMILBrush *pBrush, bool fSkipMetaFixups)
{
    m_pMetaIntermediate = nullptr;
    if (m_pRealizedBrush)
        m_pRealizedBrush->Release();
    m_pRealizedBrush = pBrush;
    if (pBrush)
        pBrush->AddRef();
    if (!fSkipMetaFixups && m_pRealizedBrush && m_pRealizedBrush->GetType() == BrushBitmap)
    {
        CMILBrushBitmap *pBitmapBrush = static_cast<CMILBrushBitmap *>(m_pRealizedBrush);
        pBitmapBrush->m_pBitmap->QueryInterface(IID_CMetaBitmapRenderTarget, reinterpret_cast<void **>(&m_pMetaIntermediate));
    }
}

// 0x7FF4E0BB1AC CBrushRealizer::GetRealizedBrushNoRef
CMILBrush *CBrushRealizer::GetRealizedBrushNoRef(bool fConvertNULLToTransparent)
{
    CMILBrush *pBrush = m_pRealizedBrush;
    if (fConvertNULLToTransparent && !pBrush)
        return &m_solidBrush;
    return pBrush;
}

// 0x7FF4E149B30 CBrushRealizer::GetRealizedBrushNoRef
CMILBrush *CBrushRealizer::GetRealizedBrushNoRef()
{
    return m_pRealizedBrush;
}

// 0x7FF4E0BB1C0 CBrushRealizer::ReplaceBrushMetaIntermedateWithInternalIntermediate
// The brush shows the sub-target of the display being drawn on, not the whole meta bitmap.
HRESULT CBrushRealizer::ReplaceBrushMetaIntermedateWithInternalIntermediate(BrushContext *pBrushContext,
                                                                            ULONG uAdapterIndex, DisplayId displayId)
{
    if (!m_pMetaIntermediate)
        return S_OK;

    CMILBrushBitmap *pBitmapBrush = static_cast<CMILBrushBitmap *>(m_pRealizedBrush);
    IMILRenderTargetBitmap *pSubTarget = nullptr;
    IMILBitmapSource *pBitmap = nullptr;
    D2DMatrix *pMatrix = &pBrushContext->m_matMetaToSubTarget;
    HRESULT hr = m_pMetaIntermediate->GetCompatibleSubRenderTargetNoRef(uAdapterIndex, displayId, &pSubTarget, pMatrix);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 534);
        return hr;
    }
    hr = pSubTarget->GetBitmapSource(&pBitmap);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 538);
        return hr;
    }

    pBitmapBrush->m_pBitmap->Release();
    pBitmapBrush->UpdateUniqueness();
    pBitmapBrush->m_pBitmap = pBitmap;
    if (pBrushContext && !static_cast<CBaseMatrix *>(pMatrix)->IsIdentity())
        pBrushContext->m_fHasMetaTransform = true;
    return hr;
}

// 0x7FF4E0BC874 CBrushRealizer::RestoreMetaIntermediates
void CBrushRealizer::RestoreMetaIntermediates()
{
    PutBackBrushMetaIntermediate();
}

// 0x7FF4E0BC87C CBrushRealizer::PutBackBrushMetaIntermediate
// The noted reference goes back into the brush.
void CBrushRealizer::PutBackBrushMetaIntermediate()
{
    if (m_pMetaIntermediate)
    {
        CMILBrushBitmap *pBitmapBrush = static_cast<CMILBrushBitmap *>(m_pRealizedBrush);
        pBitmapBrush->m_pBitmap->Release();
        pBitmapBrush->UpdateUniqueness();
        pBitmapBrush->m_pBitmap = static_cast<IMILBitmapSource *>(m_pMetaIntermediate);
        m_pMetaIntermediate = nullptr;
    }
}

// 0x7FF4E0CBDE0 CBrushRealizer::FreeRealizationResources
void CBrushRealizer::FreeRealizationResources()
{
    RestoreMetaIntermediates();
    if (m_pRealizedBrush)
    {
        m_pRealizedBrush->Release();
        m_pRealizedBrush = nullptr;
    }
}

// 0x7FF4E0CBEF0 CBrushRealizer::GetOpacityFromRealizedBrush
float CBrushRealizer::GetOpacityFromRealizedBrush()
{
    if (!m_pRealizedBrush || m_pRealizedBrush->GetType() != BrushBitmap)
        return 1.0f;
    return static_cast<CMILBrushBitmap *>(m_pRealizedBrush)->m_opacity;
}

// 0x7FF4E0E4B80 CBrushRealizer::CreateNullBrush
HRESULT CBrushRealizer::CreateNullBrush(CBrushRealizer **ppRealizer)
{
    void *pv = WPF::g_pProcessHeap->Alloc(sizeof(CImmediateBrushRealizer));
    CImmediateBrushRealizer *pRealizer = pv ? new (pv) CImmediateBrushRealizer() : nullptr;
    if (!pRealizer)
    {
        DoStackCapture(E_OUTOFMEMORY, 245);
        return E_OUTOFMEMORY;
    }
    pRealizer->AddRef();
    *ppRealizer = pRealizer;
    return S_OK;
}

// (Inlined in CDrawingContext::CDrawingContext; the object comes zeroed from the heap.)
void BrushContext::Init2D(CComposition *pCompositionIn)
{
    fBrushIsUsedFor3D = false;
    reinterpret_cast<CBaseMatrix *>(&m_matMetaToSubTarget)->SetToIdentity();
    pComposition = pCompositionIn;
    pCreator = nullptr;
    f3D = FALSE;
}

// (Inlined in CDrawingContext::CDrawingContext.)
void BrushContext::Init3D(CComposition *pCompositionIn)
{
    fBrushIsUsedFor3D = true;
    reinterpret_cast<CBaseMatrix *>(&m_matMetaToSubTarget)->SetToIdentity();
    pComposition = pCompositionIn;
    pCreator = nullptr;
    f3D = TRUE;
    rcClip = CMilRectF::sc_rcInfinite;
}
