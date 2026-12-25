// docs/CD3DTexture.md

#include "CD3DTexture.h"
#include "CD3DTextureSurface.h"
#include "CD3DResourceManager.h"
#include "CD3DDeviceLevel1.h"
#include "D3DHelpers.h"
#include "Instrumentation.h"

// 0x7FF4E0DD6AC CD3DTexture::CD3DTexture
CD3DTexture::CD3DTexture()
{
    m_pTexture = nullptr;
    m_rgpSurfaceLevels = nullptr;
}

// 0x7FF4E0DE0E4 CD3DTexture::~CD3DTexture
// 0x7FF4E15810C CD3DTexture::`scalar deleting destructor'
CD3DTexture::~CD3DTexture()
{
    if (m_rgpSurfaceLevels)
    {
        while (m_cLevels)
        {
            m_cLevels--;
            if (m_rgpSurfaceLevels[m_cLevels])
                m_rgpSurfaceLevels[m_cLevels]->Release();
        }
        m_cLevels--;
        WPF::g_pProcessHeap->Free(m_rgpSurfaceLevels);
    }
    if (m_pTexture)
        m_pTexture->Release();
}

// 0x7FF4E0DD850 CD3DTexture::Init
HRESULT CD3DTexture::Init(CD3DResourceManager *pManager, ID3D10Texture2D *pTexture)
{
    HRESULT hr;
    pTexture->GetDesc(&m_desc);
    m_cLevels = m_desc.MipLevels;
    if (m_cLevels == 0 || m_cLevels > 32)
    {
        hr = E_FAIL;
        DoStackCapture(hr, 86);
        return hr;
    }
    hr = InitResource(pManager, pTexture);
    if (FAILED(hr))
        DoStackCapture(hr, 96);
    return hr;
}

// 0x7FF4E0DD8D0 CD3DTexture::InitResource
// The accounted size counts every level at the full size (the original does not halve it per level; kept, since
// the number only steers the eviction policy).
HRESULT CD3DTexture::InitResource(CD3DResourceManager *pManager, ID3D10Texture2D *pTexture)
{
    UINT cbSize = 0;
    for (UINT i = 0; i < m_cLevels; i++)
    {
        D3D10_TEXTURE2D_DESC desc;
        pTexture->GetDesc(&desc);
        UINT cbPixel = D3DFormatBitsPerPixel(desc.Format) >> 3;
        if (!cbPixel)
        {
            DoStackCapture(WINCODEC_ERR_UNSUPPORTEDPIXELFORMAT, 133);
            return WINCODEC_ERR_UNSUPPORTEDPIXELFORMAT;
        }
        cbSize += cbPixel * desc.Width * desc.Height;
    }
    CD3DResource::Init(pManager, cbSize);
    m_pTexture = pTexture;
    pTexture->AddRef();
    return S_OK;
}

// 0x7FF4E0BF104 CD3DTexture::GetD3DSurfaceLevel
// Counts as a use of the texture. The binary always returns the view of level 0 (every caller asks for level 0); the
// level is honored here as the slot of the view.
HRESULT CD3DTexture::GetD3DSurfaceLevel(UINT level, CD3DSurface **ppSurface)
{
    HRESULT hr = S_OK;
    Device().GetResourceManager()->Use(*this);

    if (!m_rgpSurfaceLevels)
    {
        m_rgpSurfaceLevels = (CD3DSurface **)WPF::g_pProcessHeap->AllocClear(sizeof(CD3DSurface *) * m_cLevels);
        if (!m_rgpSurfaceLevels)
        {
            hr = E_OUTOFMEMORY;
            DoStackCapture(hr, 244);
            return hr;
        }
    }

    CD3DSurface **ppLevel = &m_rgpSurfaceLevels[level];
    if (!*ppLevel)
    {
        hr = CD3DTextureSurface::Create(&Manager(), m_pTexture, ppLevel);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 254);
            return hr;
        }
    }
    *ppSurface = *ppLevel;
    (*ppLevel)->AddRef();
    return hr;
}

// 0x7FF4E0DDFAC CD3DTexture::ReleaseD3DResources
void CD3DTexture::ReleaseD3DResources()
{
    if (m_pTexture)
    {
        m_pTexture->Release();
        m_pTexture = nullptr;
    }
    if (m_rgpSurfaceLevels)
    {
        for (UINT i = 0; i < m_cLevels; i++)
        {
            if (m_rgpSurfaceLevels[i])
            {
                m_rgpSurfaceLevels[i]->Release();
                m_rgpSurfaceLevels[i] = nullptr;
            }
        }
    }
}

// 0x7FF4E117350 CD3DTexture::CheckD3DResidencyAndDestroy
// A texture DXGI evicted (or moved to shared memory) is destroyed rather than paged back in.
void CD3DTexture::CheckD3DResidencyAndDestroy()
{
    DXGI_RESIDENCY residency;
    HRESULT hr = Device().QueryResourceResidency(m_pTexture, &residency);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 287);
    }
    else if (residency == DXGI_RESIDENCY_EVICTED_TO_DISK || residency == DXGI_RESIDENCY_RESIDENT_IN_SHARED_MEMORY)
    {
        InvalidateAndDestroy();
    }
}

// 0x7FF4E158150 CD3DTexture::GetTextureSize
void CD3DTexture::GetTextureSize(UINT *puWidth, UINT *puHeight) const
{
    *puWidth = m_desc.Width;
    *puHeight = m_desc.Height;
}
