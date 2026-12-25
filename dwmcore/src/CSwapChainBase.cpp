// docs/CSwapChainBase.md

#include "CSwapChainBase.h"
#include "CD3DResourceManager.h"
#include "CD3DSurface.h"
#include "Instrumentation.h"

// 0x7FF4E0FD094 CSwapChainBase::CSwapChainBase
CSwapChainBase::CSwapChainBase(DXGI_SWAP_CHAIN_DESC &desc) : m_desc(desc), m_pSwapChainObject(nullptr)
{
}

// 0x7FF4E0FDBB4 CSwapChainBase::~CSwapChainBase
CSwapChainBase::~CSwapChainBase()
{
    for (UINT i = 0; i < m_rgpBuffers.GetCount(); i++)
    {
        if (m_rgpBuffers[i])
            m_rgpBuffers[i]->Release();
    }
}

// 0x7FF4E0FCE14 CSwapChainBase::Init
// A surface wrapper for each buffer.
HRESULT CSwapChainBase::Init(CD3DResourceManager *pManager)
{
    HRESULT hr = S_OK;
    CD3DSurface *pSurface = nullptr;
    ID3D10Texture2D *pTexture = nullptr;
    UINT usage;

    CD3DResource::Init(pManager, 0);
    for (UINT i = 0; i < m_desc.BufferCount; i++)
    {
        hr = GetBuffer(i, &usage, &pTexture);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 86);
            break;
        }
        hr = CD3DSurface::Create(pManager, pTexture, &usage, nullptr, &pSurface);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 92);
            break;
        }
        hr = m_rgpBuffers.Add(pSurface);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 94);
            break;
        }
        pSurface = nullptr;
        pTexture->Release();
        pTexture = nullptr;
    }

    if (pTexture)
        pTexture->Release();
    if (pSurface)
        pSurface->Release();
    return hr;
}

// 0x7FF4E0FDA80 CSwapChainBase::ReleaseD3DResources
// Every window is repainted, since whatever the chain showed is gone.
void CSwapChainBase::ReleaseD3DResources()
{
    ReleaseD3DResourcesInternal();
    for (UINT i = 0; i < m_rgpBuffers.GetCount(); i++)
    {
        if (m_rgpBuffers[i])
        {
            m_rgpBuffers[i]->Release();
            m_rgpBuffers[i] = nullptr;
        }
    }
    ::InvalidateRect(nullptr, nullptr, TRUE);
}

// 0x7FF4E0C2F24 CSwapChainBase::Present
HRESULT CSwapChainBase::Present(UINT uSyncInterval, UINT uFlags)
{
    return PresentInternal(uSyncInterval, uFlags);
}

// 0x7FF4E0B3CFC CSwapChainBase::CheckPresentState
HRESULT CSwapChainBase::CheckPresentState()
{
    return PresentInternal(0, DXGI_PRESENT_TEST);
}

// 0x7FF4E0B3FF0 CSwapChainBase::GetFrameStatistics
HRESULT CSwapChainBase::GetFrameStatistics(DXGI_FRAME_STATISTICS *pStats)
{
    return GetFrameStatisticsInternal(pStats);
}

// 0x7FF4E0C3770 CSwapChainBase::GetLastPresentCount
HRESULT CSwapChainBase::GetLastPresentCount(UINT *pCount)
{
    HRESULT hr = GetLastPresentCountInternal(pCount);
    if (FAILED(hr))
        DoStackCapture(hr, 287);
    return hr;
}

// 0x7FF4E0C73E8 CSwapChainBase::GetFrontBuffer
// The last buffer, AddRef'd.
HRESULT CSwapChainBase::GetFrontBuffer(CD3DSurface **ppSurface)
{
    CD3DSurface *pSurface = m_rgpBuffers[m_desc.BufferCount - 1];
    *ppSurface = pSurface;
    pSurface->AddRef();
    return S_OK;
}

// 0x7FF4E0FCC48 CSwapChainBase::GetBackBuffer
// The binary ignores uBuffer (every caller passes 0; the first buffer is returned). With the sequential effect the
// last buffer is the front buffer, so it is not a back buffer.
HRESULT CSwapChainBase::GetBackBuffer(UINT uBuffer, CD3DSurface **ppSurface) const
{
    UINT cBackBuffers = m_desc.BufferCount;
    if (m_desc.SwapEffect == DXGI_SWAP_EFFECT_SEQUENTIAL)
        cBackBuffers--;
    if (uBuffer >= cBackBuffers)
    {
        DoStackCapture(E_INVALIDARG, 176);
        return E_INVALIDARG;
    }
    CD3DSurface *pSurface = m_rgpBuffers[uBuffer];
    *ppSurface = pSurface;
    pSurface->AddRef();
    return S_OK;
}
