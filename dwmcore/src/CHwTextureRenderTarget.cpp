// docs/CHwTextureRenderTarget.md

#include "CHwTextureRenderTarget.h"
#include "CBitmapOfDeviceBitmaps.h"
#include "CD3DDeviceLevel1.h"
#include "CD3DSurface.h"
#include "CD3DVidMemOnlyTexture.h"
#include "CHwBitmapCache.h"
#include "CHwDeviceBitmapColorSource.h"
#include "D3DHelpers.h"
#include "Instrumentation.h"

// PORT10: OpenDWM's: the target itself, for a copy into its surface (CHwSurfaceRenderTarget::CopyRectTo; the
// magnifier's slicer, docs/magnifier-plan.md §8). {3B1344A6-8902-4B83-918C-E59331C7E62C}
const IID IID_CHwTextureRenderTarget = { 0x3B1344A6, 0x8902, 0x4B83, { 0x91, 0x8C, 0xE5, 0x93, 0x31, 0xC7, 0xE6, 0x2C } };

// 0x7FF4E0ED410 CHwTextureRenderTarget::CHwTextureRenderTarget
CHwTextureRenderTarget::CHwTextureRenderTarget(CD3DDeviceLevel1 *pDevice, DXGI_FORMAT format, bool fAlpha,
                                               ColorSpace colorSpace, DisplayId id)
    : CHwSurfaceRenderTarget(pDevice, format, id),
      m_pTexture(nullptr),
      m_format(format),
      m_fAlpha(fAlpha),
      m_colorSpace(colorSpace),
      m_pBitmap(nullptr),
      m_hSharedHandle(nullptr)
{
}

// 0x7FF4E0E91DC CHwTextureRenderTarget::~CHwTextureRenderTarget
// 0x7FF4E0E919C CHwTextureRenderTarget::`scalar deleting destructor'
// A valid texture may be evicted once nothing draws into it.
CHwTextureRenderTarget::~CHwTextureRenderTarget()
{
    if (m_pTexture && m_pTexture->IsValid())
    {
        CD3DDeviceLevel1 *pDevice = m_pD3DDevice;
        pDevice->Enter();
        m_pTexture->SetAsEvictable();
        pDevice->Leave();
    }
    if (m_pTexture)
        m_pTexture->Release();
    if (m_pBitmap)
        m_pBitmap->Release();
}

// 0x7FF4E0ED51C CHwTextureRenderTarget::HrFindInterface
HRESULT CHwTextureRenderTarget::HrFindInterface(REFIID riid, void **ppv)
{
    if (!ppv)
        return E_INVALIDARG;
    if (riid == IID_IMILRenderTargetBitmap)
    {
        *ppv = static_cast<IMILRenderTargetBitmap *>(this);
        return S_OK;
    }
    if (riid == IID_CHwTextureRenderTarget)     // PORT10: OpenDWM's
    {
        *ppv = this;
        return S_OK;
    }
    return CHwSurfaceRenderTarget::HrFindInterface(riid, ppv);
}

// 0x7FF4E0ED77C CHwTextureRenderTarget::Create
// A format of 0 means RGBA8 with alpha; without a colour space the format's own is taken. OpenDWM: with fRecycle its
// texture may be one used before, with that content, and is used again after it.
HRESULT CHwTextureRenderTarget::Create(UINT uWidth, UINT uHeight, CD3DDeviceLevel1 *pDevice, DisplayId id,
                                       DXGI_FORMAT *pFormat, bool fAlpha, ColorSpace colorSpace, void **ppSharedHandle,
                                       CHwTextureRenderTarget **ppTarget, bool fRecycle)
{
    HRESULT hr = S_OK;
    *ppTarget = nullptr;
    if (*pFormat)
    {
        if (colorSpace == ColorSpace_Unknown)
        {
            DXGI_FORMAT format = *pFormat;
            if (format == DXGI_FORMAT_R32G32B32A32_FLOAT || format == DXGI_FORMAT_R16G16B16A16_FLOAT)
            {
                colorSpace = ColorSpace_scRGB;
            }
            else if (format == DXGI_FORMAT_R16G16B16A16_UNORM || format == DXGI_FORMAT_R10G10B10A2_UNORM ||
                     format == DXGI_FORMAT_R8G8B8A8_UNORM || format == DXGI_FORMAT_R8_UNORM ||
                     format == DXGI_FORMAT_B8G8R8A8_UNORM || format == DXGI_FORMAT_B8G8R8X8_UNORM)
            {
                colorSpace = ColorSpace_sRGB;
            }
            else
            {
                hr = WINCODEC_ERR_INTERNALERROR;
                DoStackCapture(hr, 112);
                goto Done;
            }
        }
    }
    else
    {
        fAlpha = true;
        *pFormat = DXGI_FORMAT_R8G8B8A8_UNORM;
        colorSpace = ColorSpace_sRGB;
    }

    hr = pDevice->CheckRenderTargetFormat(*pFormat);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 118);
        goto Done;
    }

    {
        void *pv = WPF::g_pProcessHeap->Alloc(sizeof(CHwTextureRenderTarget));
        *ppTarget = pv ? new (pv) CHwTextureRenderTarget(pDevice, *pFormat, fAlpha, colorSpace, id) : nullptr;
    }
    if (!*ppTarget)
    {
        hr = E_OUTOFMEMORY;
        DoStackCapture(hr, 128);
        goto Done;
    }
    (*ppTarget)->AddRef();
    hr = (*ppTarget)->Init(uWidth, uHeight, ppSharedHandle, fRecycle);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 137);
        goto Done;
    }
    if (ppSharedHandle)
        (*ppTarget)->m_hSharedHandle = *ppSharedHandle;

Done:
    if (FAILED(hr) && *ppTarget)
    {
        (*ppTarget)->Release();
        *ppTarget = nullptr;
    }
    return hr;
}

// 0x7FF4E0ED89C CHwTextureRenderTarget::Init
HRESULT CHwTextureRenderTarget::Init(UINT uWidth, UINT uHeight, void **ppSharedHandle, bool fRecycle)
{
    HRESULT hr;
    D3D10_TEXTURE2D_DESC desc;
    if (m_pD3DDevice->GetIndex() == 0xFFFFFFFF)
    {
        hr = E_FAIL;
        DoStackCapture(hr, 359);
    }
    else
    {
        hr = GetSurfaceDescription(uWidth, uHeight, &desc);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 367);
        }
        else
        {
            if (ppSharedHandle)
                desc.MiscFlags |= D3D10_RESOURCE_MISC_SHARED;
            fRecycle = fRecycle && !ppSharedHandle;
            if (fRecycle)
                m_pTexture = static_cast<CD3DVidMemOnlyTexture *>(
                    m_pD3DDevice->GetResourceManager()->TakeRecycledTexture(desc));
            if (!m_pTexture)
            {
                hr = CD3DVidMemOnlyTexture::Create(&desc, false, m_pD3DDevice, &m_pTexture, ppSharedHandle);
                if (SUCCEEDED(hr))
                    m_pTexture->m_fRecyclable = fRecycle;
            }
            if (FAILED(hr))
            {
                DoStackCapture(hr, 384);
            }
            else
            {
                hr = m_pTexture->GetD3DSurfaceLevel(0, &m_pD3DTargetSurface);
                if (FAILED(hr))
                {
                    DoStackCapture(hr, 398);
                }
                else
                {
                    m_uWidth = uWidth;
                    m_uHeight = uHeight;
                    hr = CBaseRenderTarget::Init();
                    if (SUCCEEDED(hr))
                        return hr;
                    DoStackCapture(hr, 403);
                }
            }
        }
    }
    if (m_pD3DTargetSurface)
    {
        m_pD3DTargetSurface->Release();
        m_pD3DTargetSurface = nullptr;
    }
    return hr;
}

// 0x7FF4E0ED974 CHwTextureRenderTarget::GetSurfaceDescription
// The device must take the size as it is.
HRESULT CHwTextureRenderTarget::GetSurfaceDescription(UINT uWidth, UINT uHeight, D3D10_TEXTURE2D_DESC *pDesc) const
{
    pDesc->Height = uHeight;
    pDesc->Width = uWidth;
    pDesc->MipLevels = 1;
    pDesc->ArraySize = 1;
    pDesc->SampleDesc.Quality = 0;
    pDesc->Usage = D3D10_USAGE_DEFAULT;
    pDesc->CPUAccessFlags = 0;
    pDesc->MiscFlags = 0;
    pDesc->Format = m_format;
    pDesc->SampleDesc.Count = 1;
    pDesc->BindFlags = D3D10_BIND_SHADER_RESOURCE | D3D10_BIND_RENDER_TARGET;
    HRESULT hr = GetMinimalTextureDesc(m_pD3DDevice->GetD3DDeviceNoRef(), m_pD3DDevice->GetRenderTargetDesc().Format,
                                       &m_pD3DDevice->GetCaps(), pDesc, FALSE, 0);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 187);
    }
    else if (hr == S_FALSE)
    {
        hr = WINCODEC_ERR_UNSUPPORTEDOPERATION;
        DoStackCapture(hr, 194);
    }
    else if (pDesc->Width != uWidth || pDesc->Height != uHeight)
    {
        hr = WINCODEC_ERR_UNSUPPORTEDOPERATION;
        DoStackCapture(hr, 202);
    }
    return hr;
}

// 0x7FF4E0EC0AC CHwTextureRenderTarget::IsValid
bool CHwTextureRenderTarget::IsValid() const
{
    return m_pTexture->IsValid();
}

// 0x7FF4E0EC0C0 CHwTextureRenderTarget::GetPixelFormat
HRESULT CHwTextureRenderTarget::GetPixelFormat(DXGI_FORMAT *pFormat)
{
    *pFormat = m_format;
    return S_OK;
}

// 0x7FF4E0EC0D4 CHwTextureRenderTarget::HasPremultipliedAlpha
BOOL CHwTextureRenderTarget::HasPremultipliedAlpha()
{
    return m_fAlpha;
}

// 0x7FF4E0EC0E4 CHwTextureRenderTarget::GetColorSpace
ColorSpace CHwTextureRenderTarget::GetColorSpace()
{
    return m_colorSpace;
}

// 0x7FF4E0E9BE8 CHwTextureRenderTarget::GetBitmapSource
// The texture as a device bitmap of a new CBitmapOfDeviceBitmaps, on first use.
HRESULT CHwTextureRenderTarget::GetBitmapSource(IMILBitmapSource **ppBitmap)
{
    HRESULT hr = S_OK;
    CBitmapOfDeviceBitmaps *pBitmap = nullptr;
    CHwBitmapCache *pCache = nullptr;
    CHwDeviceBitmapColorSource *pSource = nullptr;

    if (!m_pBitmap)
    {
        CD3DDeviceLevel1 *pDevice = m_pD3DDevice;
        pDevice->Enter();
        hr = CBitmapOfDeviceBitmaps::Create(m_uWidth, m_uHeight, m_format, m_fAlpha, m_colorSpace, &pBitmap);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 596);
            pDevice->Leave();
            goto Done;
        }
        hr = CHwBitmapCache::GetCache(m_pD3DDevice, pBitmap, nullptr, true, &pCache);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 609);
            pDevice->Leave();
            goto Done;
        }

        CMilRectU rcValid(0, 0, m_uWidth, m_uHeight);
        if ((m_pTexture->GetDesc().MiscFlags & D3D10_RESOURCE_MISC_SHARED) && m_hSharedHandle)
        {
            hr = pCache->CreateColorSourceForSharedTexture(m_format, 0, m_displayId, rcValid, m_pTexture, m_hSharedHandle,
                                                           &pSource);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 624);
                pDevice->Leave();
                goto Done;
            }
        }
        else
        {
            hr = pCache->CreateColorSourceForTexture(m_format, 0, m_displayId, rcValid, m_pTexture, &pSource);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 634);
                pDevice->Leave();
                goto Done;
            }
        }

        hr = pBitmap->SetDeviceBitmapColorSource(0, m_displayId, pSource->m_hSharedHandle, pSource);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 642);
            pDevice->Leave();
            goto Done;
        }
        pBitmap->AddUpdateRect(pSource->m_hSharedHandle, rcValid);
        m_pBitmap = pBitmap;
        pBitmap = nullptr;
        pDevice->Leave();
    }

    *ppBitmap = m_pBitmap ? static_cast<IMILBitmap *>(m_pBitmap) : nullptr;
    m_pBitmap->AddRef();

Done:
    if (pBitmap)
        pBitmap->Release();
    if (pCache)
        pCache->Release();
    if (pSource)
        pSource->Release();
    return hr;
}

// 0x7FF4E15FC7C CHwTextureRenderTarget::GetCacheableBitmapSource
// Only a target that is not tied to one display can be cached.
HRESULT CHwTextureRenderTarget::GetCacheableBitmapSource(IMILBitmapSource **ppBitmap)
{
    if (m_displayId != DisplayId::None)
    {
        HRESULT hr = HRESULT_FROM_WIN32(ERROR_ACCESS_DENIED);
        DoStackCapture(hr, 696);
        return hr;
    }
    HRESULT hr = GetBitmapSource(ppBitmap);
    if (FAILED(hr))
        DoStackCapture(hr, 699);
    return hr;
}

// 0x7FF4E15FCD0 CHwTextureRenderTarget::ReadTexture
HRESULT CHwTextureRenderTarget::ReadTexture()
{
    return m_pD3DDevice->ReadTexture(m_pD3DTargetSurface->GetTextureNoRef());
}

// Defined inline in the header:
// 0x7FF4E0ED5E4 CHwTextureRenderTarget::QueryInterface
