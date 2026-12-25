// docs/CD3DTextureSurface.md

#include "CD3DTextureSurface.h"
#include "CD3DResourceManager.h"
#include "CD3DDeviceLevel1.h"
#include "Instrumentation.h"

// 0x7FF4E0DD4E4 CD3DTextureSurface::CD3DTextureSurface
CD3DTextureSurface::CD3DTextureSurface(ID3D10Texture2D *pTexture) : CD3DSurface(pTexture)
{
}

// 0x7FF4E0DD540 CD3DTextureSurface::Create
// Init's result is not checked (*ppSurface is set either way; it is null only when the allocation fails).
HRESULT CD3DTextureSurface::Create(CD3DResourceManager *pManager, ID3D10Texture2D *pTexture, CD3DSurface **ppSurface)
{
    HRESULT hr = S_OK;
    CD3DTextureSurface *pSurface = HeapNew<CD3DTextureSurface>(pTexture);
    if (pSurface)
    {
        pSurface->AddRef();
        pSurface->Init(pManager);
    }
    else
    {
        hr = E_OUTOFMEMORY;
        DoStackCapture(hr, 48);
    }
    *ppSurface = pSurface;
    return hr;
}

// 0x7FF4E0DD5C8 CD3DTextureSurface::Init
HRESULT CD3DTextureSurface::Init(CD3DResourceManager *pManager)
{
    HRESULT hr = S_OK;
    m_pTexture->GetDesc(&m_desc);
    CD3DResource::Init(pManager, 0);

    if (m_desc.BindFlags & D3D10_BIND_SHADER_RESOURCE)
    {
        hr = Device().GetD3DDeviceNoRef()->CreateShaderResourceView(m_pTexture, nullptr, &m_pShaderResourceView);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 124);
            return hr;
        }
    }
    if (m_desc.BindFlags & D3D10_BIND_RENDER_TARGET)
    {
        hr = Device().GetD3DDeviceNoRef()->CreateRenderTargetView(m_pTexture, nullptr, &m_pRenderTargetView);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 136);
            return hr;
        }
    }
    return hr;
}

// 0x7FF4E0DE030 CD3DTextureSurface::ReleaseD3DResources
// Unlike CD3DSurface's, it does not tell the device (the texture surface is never its render target).
void CD3DTextureSurface::ReleaseD3DResources()
{
    if (m_pTexture)
    {
        m_pTexture->Release();
        m_pTexture = nullptr;
    }
    if (m_pShaderResourceView)
    {
        m_pShaderResourceView->Release();
        m_pShaderResourceView = nullptr;
    }
    if (m_pRenderTargetView)
    {
        m_pRenderTargetView->Release();
        m_pRenderTargetView = nullptr;
    }
}
