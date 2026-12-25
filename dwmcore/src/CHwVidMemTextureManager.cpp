// docs/CHwVidMemTextureManager.md

#include "CHwVidMemTextureManager.h"
#include "CD3DDeviceLevel1.h"
#include "CD3DSurface.h"
#include "CD3DVidMemOnlyTexture.h"
#include "Instrumentation.h"

// 0x7FF4E15F7CC CHwVidMemTextureManager::CHwVidMemTextureManager
CHwVidMemTextureManager::CHwVidMemTextureManager()
{
    Initialize();
}

// 0x7FF4E15F830 CHwVidMemTextureManager::~CHwVidMemTextureManager
CHwVidMemTextureManager::~CHwVidMemTextureManager()
{
    Destroy();
}

// 0x7FF4E15F7EC CHwVidMemTextureManager::Initialize
void CHwVidMemTextureManager::Initialize()
{
    m_pDevice = nullptr;
    m_pSysMemSurface = nullptr;
    m_pVidMemTexture = nullptr;
    memset(&m_desc, 0, sizeof(m_desc));
    m_uReserved44 = 0;
}

// 0x7FF4E15F838 CHwVidMemTextureManager::Destroy
void CHwVidMemTextureManager::Destroy()
{
    if (m_pSysMemSurface)
        m_pSysMemSurface->Release();
    if (m_pVidMemTexture)
        m_pVidMemTexture->Release();
}

// 0x7FF4E15F870 CHwVidMemTextureManager::HasRealizationParameters
bool CHwVidMemTextureManager::HasRealizationParameters() const
{
    return m_pDevice != nullptr;
}

// 0x7FF4E15F880 CHwVidMemTextureManager::SetRealizationParameters
void CHwVidMemTextureManager::SetRealizationParameters(CD3DDeviceLevel1 *pDevice, DXGI_FORMAT format, UINT width,
                                                       UINT height, TextureMipMapLevel mipLevels)
{
    m_pDevice = pDevice;
    ComputeTextureDesc(format, width, height, mipLevels);
}

// 0x7FF4E15F8B0 CHwVidMemTextureManager::PrepareForNewRealization
void CHwVidMemTextureManager::PrepareForNewRealization()
{
    Destroy();
    Initialize();
}

// 0x7FF4E15F8D4 CHwVidMemTextureManager::ReCreateAndLockSysMemSurface
// (Re)makes the system-memory surface when it is missing or was destroyed, and maps it for writing.
HRESULT CHwVidMemTextureManager::ReCreateAndLockSysMemSurface(LOCKED_RECT *pLocked)
{
    HRESULT hr;
    if (!m_pSysMemSurface || !m_pSysMemSurface->IsValid())
    {
        if (m_pSysMemSurface)
        {
            m_pSysMemSurface->Release();
            m_pSysMemSurface = nullptr;
        }
        hr = m_pDevice->CreateSysMemSurface(m_desc.Width, m_desc.Height, m_desc.Format, nullptr, &m_pSysMemSurface);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 231);
            return hr;
        }
    }

    RECT rc = { 0, 0, (LONG)m_desc.Width, (LONG)m_desc.Height };
    hr = m_pSysMemSurface->LockRect(pLocked, &rc, D3D10_MAP_WRITE_DISCARD);
    if (FAILED(hr))
        DoStackCapture(hr, 250);
    return hr;
}

// 0x7FF4E15F9A0 CHwVidMemTextureManager::UnlockSysMemSurface
void CHwVidMemTextureManager::UnlockSysMemSurface()
{
    m_pSysMemSurface->GetTextureNoRef()->Unmap(m_pSysMemSurface->GetSubresource());
}

// 0x7FF4E15F9B8 CHwVidMemTextureManager::PushBitsToVidMemTexture
// (Re)makes the evictable video-memory texture and copies the system-memory surface into its level 0.
HRESULT CHwVidMemTextureManager::PushBitsToVidMemTexture()
{
    HRESULT hr = S_OK;
    CD3DSurface *pLevel = nullptr;

    if (m_pVidMemTexture && !m_pVidMemTexture->IsValid())
    {
        m_pVidMemTexture->Release();
        m_pVidMemTexture = nullptr;
    }
    if (!m_pVidMemTexture)
    {
        hr = CD3DVidMemOnlyTexture::Create(&m_desc, true, m_pDevice, &m_pVidMemTexture, nullptr);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 340);
            return hr;
        }
    }

    hr = m_pVidMemTexture->GetD3DSurfaceLevel(0, &pLevel);
    if (SUCCEEDED(hr))
        m_pDevice->CopySurfaceRect(m_pSysMemSurface, nullptr, pLevel, nullptr);
    else
        DoStackCapture(hr, 350);
    if (pLevel)
        pLevel->Release();
    return hr;
}

// 0x7FF4E15FA94 CHwVidMemTextureManager::ComputeTextureDesc
// A shader-resource texture in the default pool with one level. mipLevels is not used (the binary's
// SetRealizationParameters even passes 0 for it).
void CHwVidMemTextureManager::ComputeTextureDesc(DXGI_FORMAT format, UINT width, UINT height,
                                                 TextureMipMapLevel mipLevels)
{
    UNREFERENCED_PARAMETER(mipLevels);

    m_desc.Width = width;
    m_desc.Height = height;
    m_desc.MipLevels = 1;
    m_desc.ArraySize = 1;
    m_desc.SampleDesc.Count = 1;
    m_desc.Format = format;
    m_desc.BindFlags = D3D10_BIND_SHADER_RESOURCE;
    m_desc.SampleDesc.Quality = 0;
    m_desc.Usage = D3D10_USAGE_DEFAULT;
    m_desc.CPUAccessFlags = 0;
    m_desc.MiscFlags = 0;
}
