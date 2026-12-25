// docs/CHwSolidColorTextureSource.md

#include "CHwSolidColorTextureSource.h"
#include "CD3DDeviceLevel1.h"
#include "CD3DLockableTexture.h"
#include "Instrumentation.h"
#include "PixelConvert.h"

// 0x7FF4E15E4C0 CHwSolidColorTextureSource::CHwSolidColorTextureSource
CHwSolidColorTextureSource::CHwSolidColorTextureSource(CD3DDeviceLevel1 *pDevice)
    : CHwTexturedColorSource(pDevice), m_pTexture(nullptr)
{
    m_color.a = 1.0f;
    m_color.r = 1.0f;
    m_color.g = 1.0f;
    m_color.b = 1.0f;
    m_fValidRealization = false;
    SetFilterAndWrapModes(MilBitmapInterpolationMode::Linear, D3D10_TEXTURE_ADDRESS_CLAMP, D3D10_TEXTURE_ADDRESS_CLAMP,
                          nullptr);
    m_fPremultiplied = true;
    m_colorSpace = ColorSpace_sRGB;
    m_matXSpaceToTextureUV.m_12 = 0.0f;
    m_matXSpaceToTextureUV.m_21 = 0.0f;
    m_matXSpaceToTextureUV.m_dx = 0.0f;
    m_matXSpaceToTextureUV.m_dy = 0.0f;
    m_matXSpaceToTextureUV.m_11 = 1.0f;
    m_matXSpaceToTextureUV.m_22 = 1.0f;
}

// 0x7FF4E15E588 CHwSolidColorTextureSource::~CHwSolidColorTextureSource
CHwSolidColorTextureSource::~CHwSolidColorTextureSource()
{
    if (m_pTexture)
        m_pTexture->Release();
}

// 0x7FF4E15E5C0 CHwSolidColorTextureSource::Create
HRESULT CHwSolidColorTextureSource::Create(CD3DDeviceLevel1 *pDevice, CHwSolidColorTextureSource **ppSource)
{
    *ppSource = nullptr;
    CHwSolidColorTextureSource *pSource = HeapNew<CHwSolidColorTextureSource>(pDevice);
    if (!pSource)
    {
        DoStackCapture(E_OUTOFMEMORY, 101);
        return E_OUTOFMEMORY;
    }
    pSource->AddRef();
    *ppSource = pSource;
    return S_OK;
}

// 0x7FF4E15E818 CHwSolidColorTextureSource::IsOpaque
bool CHwSolidColorTextureSource::IsOpaque() const
{
    return m_color.a >= 1.0f;
}

// 0x7FF4E15E640 CHwSolidColorTextureSource::SendDeviceStates
HRESULT CHwSolidColorTextureSource::SendDeviceStates(DWORD dwStage, DWORD dwSampler)
{
    HRESULT hr = CHwTexturedColorSource::SendDeviceStates(dwStage, dwSampler);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 156);
        return hr;
    }
    hr = m_pDevice->SetTexture(dwSampler, m_pTexture);
    if (FAILED(hr))
        DoStackCapture(hr, 158);
    return hr;
}

// 0x7FF4E15E6A0 CHwSolidColorTextureSource::Realize
HRESULT CHwSolidColorTextureSource::Realize()
{
    HRESULT hr = S_OK;
    if (!m_pTexture)
    {
        hr = CreateLockableTexture();
        if (FAILED(hr))
        {
            DoStackCapture(hr, 181);
            return hr;
        }
        m_fValidRealization = false;
    }
    if (!m_fValidRealization)
    {
        hr = FillTexture();
        if (FAILED(hr))
        {
            DoStackCapture(hr, 194);
            return hr;
        }
    }
    m_fValidRealization = true;
    return hr;
}

// 0x7FF4E15E704 CHwSolidColorTextureSource::CreateLockableTexture
HRESULT CHwSolidColorTextureSource::CreateLockableTexture()
{
    CD3DLockableTexture *pTexture = nullptr;
    D3D10_TEXTURE2D_DESC desc;
    memset(&desc, 0, sizeof(desc));
    desc.SampleDesc.Quality = 0;
    desc.MiscFlags = 0;
    desc.Width = 1;
    desc.Height = 1;
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D10_USAGE_DYNAMIC;
    desc.BindFlags = D3D10_BIND_SHADER_RESOURCE;
    desc.CPUAccessFlags = D3D10_CPU_ACCESS_WRITE;
    HRESULT hr = m_pDevice->CreateLockableTexture(&desc, &pTexture);
    if (SUCCEEDED(hr))
        m_pTexture = pTexture;
    else
        DoStackCapture(hr, 256);
    return hr;
}

// 0x7FF4E15E7B4 CHwSolidColorTextureSource::FillTexture
HRESULT CHwSolidColorTextureSource::FillTexture()
{
    D3DLOCKED_RECT locked;
    HRESULT hr = m_pTexture->LockRect(&locked, nullptr, D3D10_MAP_WRITE_DISCARD);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 285);
        return hr;
    }
    *(UINT *)locked.pBits = Convert_MilColorF_scRGB_To_Premultiplied_MilColorB_sRGB(&m_color);
    m_pTexture->UnlockRect();
    return hr;
}
