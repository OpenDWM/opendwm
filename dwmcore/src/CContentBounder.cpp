// docs/CContentBounder.md

#include "CContentBounder.h"
#include "CDrawingContext.h"
#include "CMilSlaveRenderData.h"
#include "CSwRenderTargetGetBounds.h"

// 0x7FF4E0E4D80 CContentBounder::CContentBounder
CContentBounder::CContentBounder(CComposition *pComposition)
{
    m_pBoundsTarget = nullptr;
    m_pDrawingContext = nullptr;
    m_pComposition = pComposition;
}

// 0x7FF4E0E53B0 CContentBounder::~CContentBounder
CContentBounder::~CContentBounder()
{
    if (m_pDrawingContext)
        m_pDrawingContext->Release();
    if (m_pBoundsTarget)
        m_pBoundsTarget->Release();
}

// 0x7FF4E0E4D10 CContentBounder::Create
HRESULT CContentBounder::Create(CComposition *pComposition, CContentBounder **ppBounder)
{
    *ppBounder = nullptr;
    void *pv = WPF::g_pProcessHeap->Alloc(sizeof(CContentBounder));
    CContentBounder *pBounder = pv ? new (pv) CContentBounder(pComposition) : nullptr;
    if (!pBounder)
    {
        DoStackCapture(E_OUTOFMEMORY, 77);
        return E_OUTOFMEMORY;
    }
    *ppBounder = pBounder;
    return S_OK;
}

// 0x7FF4E0EFF8C CContentBounder::Initialize
HRESULT CContentBounder::Initialize(CComposition *pComposition)
{
    HRESULT hr = CSwRenderTargetGetBounds::Create(&m_pBoundsTarget);
    UINT line = 113;
    if (SUCCEEDED(hr))
    {
        hr = CDrawingContext::Create(pComposition, &m_pDrawingContext);
        if (SUCCEEDED(hr))
            return hr;
        line = 114;
    }

    DoStackCapture(hr, line);
    if (m_pDrawingContext)
    {
        m_pDrawingContext->Release();
        m_pDrawingContext = nullptr;
    }
    if (m_pBoundsTarget)
    {
        m_pBoundsTarget->Release();
        m_pBoundsTarget = nullptr;
    }
    return hr;
}

// 0x7FF4E0D930C CContentBounder::GetContentBounds
// The bounds of a dry run of the content. An inverted result means the content could not be measured: infinite bounds.
HRESULT CContentBounder::GetContentBounds(CMilSlaveResource *pContent, CMilRectF *prcBounds, bool *pfHasBlur)
{
    HRESULT hr = S_OK;
    UINT line;
    prcBounds->left = prcBounds->top = prcBounds->right = prcBounds->bottom = 0.0f;

    if (pContent)
    {
        if (!m_pDrawingContext)
        {
            hr = Initialize(m_pComposition);
            if (FAILED(hr))
            {
                line = 171;
                goto Failed;
            }
        }

        hr = m_pDrawingContext->BeginFrame(m_pBoundsTarget ? static_cast<IRenderTargetInternal *>(m_pBoundsTarget) : nullptr,
                                           FALSE, nullptr);
        if (FAILED(hr))
        {
            line = 186;
            goto Failed;
        }

        if (!pContent->IsOfType(TYPE_RENDERDATA))
        {
            hr = E_INVALIDARG;
            line = 198;
            goto Failed;
        }

        hr = static_cast<CMilSlaveRenderData *>(pContent)->Draw(m_pDrawingContext);
        if (FAILED(hr))
        {
            line = 192;
            goto Failed;
        }

        *prcBounds = m_pBoundsTarget->GetAccumulatedBounds();
        if (prcBounds->right < prcBounds->left || prcBounds->bottom < prcBounds->top)
            *prcBounds = CMilRectF::sc_rcInfinite;
        if (pfHasBlur)
            *pfHasBlur = m_pBoundsTarget->HasBlur();
    }
    goto Done;

Failed:
    DoStackCapture(hr, line);

Done:
    if (m_pDrawingContext)
        m_pDrawingContext->EndFrame(false);
    if (m_pBoundsTarget)
        m_pBoundsTarget->ResetBounds();
    return hr;
}
