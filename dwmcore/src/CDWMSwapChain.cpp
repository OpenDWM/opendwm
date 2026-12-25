// docs/CDWMSwapChain.md

#include "CDWMSwapChain.h"
#include "Instrumentation.h"

// 0x7FF4E0FCF40 CDWMSwapChain::Create
// The buffer count comes from the chain's own description, so cBuffers is not used.
HRESULT CDWMSwapChain::Create(CD3DResourceManager *pManager, IDXGISwapChainDWM *pSwapChain, UINT cBuffers,
                              CDWMSwapChain **ppSwapChain, LUID luidAdapter, UINT uVidPnSourceId,
                              ULONG displayUniqueness, ULONG adaptersUniqueness)
{
    UNREFERENCED_PARAMETER(cBuffers);

    DXGI_SWAP_CHAIN_DESC desc;
    UINT line;
    *ppSwapChain = nullptr;
    HRESULT hr = pSwapChain->GetDesc(&desc);
    if (FAILED(hr))
    {
        line = 627;
    }
    else
    {
        void *pv = WPF::g_pProcessHeap->Alloc(sizeof(CDWMSwapChain));
        *ppSwapChain = pv ? new (pv) CDWMSwapChain(pSwapChain, desc, luidAdapter, uVidPnSourceId, displayUniqueness,
                                                   adaptersUniqueness)
                          : nullptr;
        if (!*ppSwapChain)
        {
            hr = E_OUTOFMEMORY;
            line = 640;
        }
        else
        {
            (*ppSwapChain)->AddRef();
            hr = (*ppSwapChain)->Init(pManager);
            if (SUCCEEDED(hr))
                return hr;
            line = 647;
        }
    }

    DoStackCapture(hr, line);
    if (*ppSwapChain)
    {
        (*ppSwapChain)->Release();
        *ppSwapChain = nullptr;
    }
    return hr;
}

// 0x7FF4E0FD01C CDWMSwapChain::CDWMSwapChain
CDWMSwapChain::CDWMSwapChain(IDXGISwapChainDWM *pSwapChain, DXGI_SWAP_CHAIN_DESC &desc, LUID luidAdapter,
                             UINT uVidPnSourceId, ULONG displayUniqueness, ULONG adaptersUniqueness)
    : CSwapChainBase(desc),
      m_luidAdapter(luidAdapter),
      m_uVidPnSourceId(uVidPnSourceId),
      m_displayUniqueness(displayUniqueness),
      m_adaptersUniqueness(adaptersUniqueness),
      m_pIndirectPresenter(nullptr),
      m_fWholeFrame(false)
{
    m_pSwapChainObject = pSwapChain;
    pSwapChain->AddRef();
}

// 0x7FF4E0FDB80 CDWMSwapChain::~CDWMSwapChain
CDWMSwapChain::~CDWMSwapChain()
{
    ReleaseD3DResourcesInternal();
}

// PORT10: an indirect display's chain on 19041-19045 presents with rectangles (platform/IndirectPresent.h).
void CDWMSwapChain::UseIndirectPresent(bool fIndirectDisplay)
{
    if (!m_pIndirectPresenter && m_pSwapChainObject)
        m_pIndirectPresenter = Platform::QueryIndirectPresenter(m_pSwapChainObject, fIndirectDisplay);
}

// The rectangles are kept until the present that follows, when the chain presents with them.
void CDWMSwapChain::SetDirtyRects(const RECT *prgDirty, UINT cDirty)
{
    if (!m_pIndirectPresenter)
        return;
    m_rgDirty.Reset(false);
    if (cDirty && FAILED(m_rgDirty.AddMultipleAndSet(prgDirty, cDirty)))
        m_fWholeFrame = true;
}

// 0x7FF4E0B3D10 CStandardSwapChain::PresentInternal (folded: the same slot)
// PORT10: an indirect display's chain presents with the frame's changed rectangles (UseIndirectPresent), clipped to the
// buffer: all of it when they could not be kept, none for DXGI_PRESENT_DO_NOT_SEQUENCE, which CHwDisplayRenderTarget::
// Present asks for when nothing changed. A test keeps them for the present that follows.
HRESULT CDWMSwapChain::PresentInternal(UINT uSyncInterval, UINT uFlags)
{
    if (!m_pIndirectPresenter || (uFlags & DXGI_PRESENT_TEST))
        return Chain()->Present(uSyncInterval, uFlags);

    const RECT rcWhole = {0, 0, static_cast<LONG>(m_desc.BufferDesc.Width), static_cast<LONG>(m_desc.BufferDesc.Height)};
    RECT *prgKept = m_rgDirty.GetDataBuffer();
    const RECT *prgDirty = prgKept;
    UINT cDirty = 0;
    if (m_fWholeFrame)
    {
        prgDirty = &rcWhole;
        cDirty = 1;
    }
    else if (!(uFlags & DXGI_PRESENT_DO_NOT_SEQUENCE))
    {
        for (UINT i = 0; i < m_rgDirty.GetCount(); i++)
        {
            RECT rc;
            if (IntersectRect(&rc, &prgKept[i], &rcWhole))
                prgKept[cDirty++] = rc;
        }
    }
    HRESULT hr = Platform::PresentIndirect(m_pIndirectPresenter, uSyncInterval, uFlags, prgDirty, cDirty);
    if (SUCCEEDED(hr))
        m_fWholeFrame = false;
    m_rgDirty.Reset(false);
    return hr;
}

// 0x7FF4E0FDAFC CStandardSwapChain::ReleaseD3DResourcesInternal (folded)
void CDWMSwapChain::ReleaseD3DResourcesInternal()
{
    if (m_pIndirectPresenter)
    {
        m_pIndirectPresenter->lpVtbl->Release(m_pIndirectPresenter);
        m_pIndirectPresenter = nullptr;
    }
    if (m_pSwapChainObject)
    {
        m_pSwapChainObject->Release();
        m_pSwapChainObject = nullptr;
    }
}

// 0x7FF4E0FCC88 CDWMSwapChain::GetBuffer
HRESULT CDWMSwapChain::GetBuffer(UINT uBuffer, UINT *pUsage, ID3D10Texture2D **ppTexture)
{
    IDXGIResource *pResource = nullptr;
    HRESULT hr = Chain()->GetBuffer(uBuffer, __uuidof(ID3D10Texture2D), reinterpret_cast<void **>(ppTexture));
    if (FAILED(hr))
    {
        DoStackCapture(hr, 743);
    }
    else
    {
        hr = Chain()->GetBuffer(uBuffer, __uuidof(IDXGIResource), reinterpret_cast<void **>(&pResource));
        if (FAILED(hr))
        {
            DoStackCapture(hr, 749);
        }
        else
        {
            hr = pResource->GetUsage(pUsage);
            if (FAILED(hr))
                DoStackCapture(hr, 753);
        }
    }
    if (pResource)
        pResource->Release();
    return hr;
}

// 0x7FF4E0B3ED8 CDWMSwapChain::GetFrameStatisticsInternal
// Before the first present the private interface says DXGI_ERROR_INVALID_CALL: treated as occluded.
HRESULT CDWMSwapChain::GetFrameStatisticsInternal(DXGI_FRAME_STATISTICS *pStats)
{
    HRESULT hr = Chain()->GetFrameStatistics(pStats);
    if (hr == DXGI_ERROR_INVALID_CALL)
        return DXGI_STATUS_OCCLUDED;
    return hr;
}

// 0x7FF4E0C3304 CDWMSwapChain::GetLastPresentCountInternal
HRESULT CDWMSwapChain::GetLastPresentCountInternal(UINT *pCount)
{
    return Chain()->GetLastPresentCount(pCount);
}
