// docs/CHwSolidColorTextureSourcePool.md

#include "CHwSolidColorTextureSourcePool.h"
#include "CHwSolidColorTextureSource.h"
#include "Instrumentation.h"

// 0x7FF4E104AF0 CHwSolidColorTextureSourcePool::CHwSolidColorTextureSourcePool
CHwSolidColorTextureSourcePool::CHwSolidColorTextureSourcePool() : m_pDevice(nullptr), m_cUsed(0)
{
}

// 0x7FF4E1179D4 CHwSolidColorTextureSourcePool::~CHwSolidColorTextureSourcePool
CHwSolidColorTextureSourcePool::~CHwSolidColorTextureSourcePool()
{
    for (UINT i = 0; i < m_rgpSources.GetCount(); i++)
    {
        if (m_rgpSources[i])
            m_rgpSources[i]->Release();
    }
}

// 0x7FF4E1044D8 CHwSolidColorTextureSourcePool::Init
HRESULT CHwSolidColorTextureSourcePool::Init(CD3DDeviceLevel1 *pDevice)
{
    m_pDevice = pDevice;
    return S_OK;
}

// 0x7FF4E15BA10 CHwSolidColorTextureSourcePool::RetrieveTexture
// The next unused source of this primitive, set to the colour (and AddRef'd for the caller).
HRESULT CHwSolidColorTextureSourcePool::RetrieveTexture(const D3DCOLORVALUE &color,
                                                        CHwSolidColorTextureSource **ppSource)
{
    HRESULT hr = S_OK;
    if (m_cUsed >= m_rgpSources.GetCount())
    {
        hr = AddTexture();
        if (FAILED(hr))
        {
            DoStackCapture(hr, 84);
            return hr;
        }
    }
    m_rgpSources[m_cUsed]->SetColor(color);
    *ppSource = m_rgpSources[m_cUsed];
    (*ppSource)->AddRef();
    m_cUsed++;
    return hr;
}

// 0x7FF4E15BA9C CHwSolidColorTextureSourcePool::AddTexture
HRESULT CHwSolidColorTextureSourcePool::AddTexture()
{
    CHwSolidColorTextureSource *pSource = nullptr;
    HRESULT hr = CHwSolidColorTextureSource::Create(m_pDevice, &pSource);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 123);
    }
    else
    {
        hr = m_rgpSources.Add(pSource);
        if (SUCCEEDED(hr))
            pSource = nullptr;
        else
            DoStackCapture(hr, 129);
    }
    if (pSource)
        pSource->Release();
    return hr;
}
