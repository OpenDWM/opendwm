// docs/CStandardSwapChain.md

#include "CStandardSwapChain.h"
#include "Instrumentation.h"

// 0x7FF4E157CB0 CStandardSwapChain::Create
// The buffer count comes from the chain's own description, so cBuffers is not used.
HRESULT CStandardSwapChain::Create(CD3DResourceManager *pManager, IDXGISwapChain *pSwapChain, UINT cBuffers,
                                   CStandardSwapChain **ppSwapChain)
{
    UNREFERENCED_PARAMETER(cBuffers);

    DXGI_SWAP_CHAIN_DESC desc;
    UINT line;
    *ppSwapChain = nullptr;
    HRESULT hr = pSwapChain->GetDesc(&desc);
    if (FAILED(hr))
    {
        line = 346;
    }
    else
    {
        void *pv = WPF::g_pProcessHeap->Alloc(sizeof(CStandardSwapChain));
        *ppSwapChain = pv ? new (pv) CStandardSwapChain(pSwapChain, desc) : nullptr;
        if (!*ppSwapChain)
        {
            hr = E_OUTOFMEMORY;
            line = 355;
        }
        else
        {
            (*ppSwapChain)->AddRef();
            hr = (*ppSwapChain)->Init(pManager);
            if (SUCCEEDED(hr))
                return hr;
            line = 362;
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

// 0x7FF4E157D84 CStandardSwapChain::CStandardSwapChain
CStandardSwapChain::CStandardSwapChain(IDXGISwapChain *pSwapChain, DXGI_SWAP_CHAIN_DESC &desc)
    : CSwapChainBase(desc)
{
    m_pSwapChainObject = pSwapChain;
    pSwapChain->AddRef();
}

// 0x7FF4E157E0C CStandardSwapChain::~CStandardSwapChain
// 0x7FF4E157DCC CStandardSwapChain::`vector deleting destructor'
CStandardSwapChain::~CStandardSwapChain()
{
    if (m_pSwapChainObject)
        m_pSwapChainObject->Release();
}

// 0x7FF4E0B3D10 CStandardSwapChain::PresentInternal
HRESULT CStandardSwapChain::PresentInternal(UINT uSyncInterval, UINT uFlags)
{
    return Chain()->Present(uSyncInterval, uFlags);
}

// 0x7FF4E0FDAFC CStandardSwapChain::ReleaseD3DResourcesInternal
void CStandardSwapChain::ReleaseD3DResourcesInternal()
{
    if (m_pSwapChainObject)
    {
        m_pSwapChainObject->Release();
        m_pSwapChainObject = nullptr;
    }
}

// 0x7FF4E157E44 CStandardSwapChain::GetBuffer
// The buffer as a texture, with its DXGI usage.
HRESULT CStandardSwapChain::GetBuffer(UINT uBuffer, UINT *pUsage, ID3D10Texture2D **ppTexture)
{
    IDXGIResource *pResource = nullptr;
    HRESULT hr = Chain()->GetBuffer(uBuffer, __uuidof(ID3D10Texture2D), reinterpret_cast<void **>(ppTexture));
    if (FAILED(hr))
    {
        DoStackCapture(hr, 449);
    }
    else
    {
        hr = Chain()->GetBuffer(uBuffer, __uuidof(IDXGIResource), reinterpret_cast<void **>(&pResource));
        if (FAILED(hr))
        {
            DoStackCapture(hr, 455);
        }
        else
        {
            hr = pResource->GetUsage(pUsage);
            if (FAILED(hr))
                DoStackCapture(hr, 459);
        }
    }
    if (pResource)
        pResource->Release();
    return hr;
}

// 0x7FF4E157F00 CStandardSwapChain::GetFrameStatisticsInternal
HRESULT CStandardSwapChain::GetFrameStatisticsInternal(DXGI_FRAME_STATISTICS *pStats)
{
    return Chain()->GetFrameStatistics(pStats);
}

// 0x7FF4E157F18 CStandardSwapChain::GetLastPresentCountInternal
HRESULT CStandardSwapChain::GetLastPresentCountInternal(UINT *pCount)
{
    return Chain()->GetLastPresentCount(pCount);
}
