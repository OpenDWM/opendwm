// docs/CD3DSurface.md

#include "CD3DSurface.h"
#include "CD3DResourceManager.h"
#include "CD3DDeviceLevel1.h"
#include "CFormatConverter.h"
#include "D3DHelpers.h"
#include "PixelFormat.h"
#include "Instrumentation.h"

// 0x7FF4E0DD398 CD3DSurface::CD3DSurface
CD3DSurface::CD3DSurface(ID3D10Texture2D *pTexture)
{
    m_pTexture = pTexture;
    m_uSubresource = 0;
    m_fHasAlpha = false;
    m_colorSpace = ColorSpace_Unknown;
    m_pShaderResourceView = nullptr;
    m_pRenderTargetView = nullptr;
    pTexture->AddRef();
}

// 0x7FF4E0DDF4C CD3DSurface::~CD3DSurface
// 0x7FF4E0DDF0C CD3DTextureSurface::`vector deleting destructor' (folded with CD3DSurface's)
CD3DSurface::~CD3DSurface()
{
    if (m_pTexture)
        m_pTexture->Release();
    if (m_pShaderResourceView)
        m_pShaderResourceView->Release();
    if (m_pRenderTargetView)
        m_pRenderTargetView->Release();
}

// 0x7FF4E0B4770 CD3DSurface::Release
// 0x7FF4E0DE1B0 [thunk]:CD3DSurface::Release`adjustor{80}'
ULONG CD3DSurface::Release()
{
    return CMILPoolResource::Release();
}

// 0x7FF4E0F66AC CD3DSurface::Create
// pInitialData is not used here (the texture exists already).
HRESULT CD3DSurface::Create(CD3DResourceManager *pManager, ID3D10Texture2D *pTexture, UINT *pFlags,
                            D3D10_SUBRESOURCE_DATA *pInitialData, CD3DSurface **ppSurface)
{
    UNREFERENCED_PARAMETER(pInitialData);

    HRESULT hr;
    CD3DSurface *pSurface = HeapNew<CD3DSurface>(pTexture);
    if (!pSurface)
    {
        hr = E_OUTOFMEMORY;
        DoStackCapture(hr, 77);
        return hr;
    }

    pSurface->AddRef();
    hr = pSurface->Init(pManager, pFlags);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 83);
    }
    else
    {
        *ppSurface = pSurface;
        pSurface = nullptr;
    }
    if (pSurface)
        pSurface->Release();
    return hr;
}

// 0x7FF4E0F6A10 CD3DSurface::Create
HRESULT CD3DSurface::Create(CD3DResourceManager *pManager, D3D10_TEXTURE2D_DESC desc,
                            D3D10_SUBRESOURCE_DATA *pInitialData, CD3DSurface **ppSurface)
{
    ID3D10Texture2D *pTexture = nullptr;
    *ppSurface = nullptr;

    HRESULT hr = pManager->GetDevice()->CreateTexture(&desc, pInitialData, &pTexture, nullptr);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 44);
    }
    else
    {
        hr = Create(pManager, pTexture, nullptr, pInitialData, ppSurface);
        if (FAILED(hr))
            DoStackCapture(hr, 49);
    }

    if (pTexture)
        pTexture->Release();
    if (FAILED(hr) && *ppSurface)
    {
        (*ppSurface)->Release();
        *ppSurface = nullptr;
    }
    return hr;
}

// 0x7FF4E0F6750 CD3DSurface::Init
// Only the formats the device layer knows are accepted. The accounted size is width x height x bytes per pixel
// (none for a dynamic texture, which lives in system memory).
HRESULT CD3DSurface::Init(CD3DResourceManager *pManager, UINT *pFlags)
{
    HRESULT hr = S_OK;
    m_pTexture->GetDesc(&m_desc);
    m_fHasAlpha = HasAlphaChannel(m_desc.Format);

    switch (m_desc.Format)
    {
    case DXGI_FORMAT_R32G32B32A32_FLOAT:
    case DXGI_FORMAT_R16G16B16A16_FLOAT:
        m_colorSpace = ColorSpace_scRGB;
        break;
    case DXGI_FORMAT_R16G16B16A16_UNORM:
    case DXGI_FORMAT_R10G10B10A2_UNORM:
    case DXGI_FORMAT_R8G8B8A8_UNORM:
    case DXGI_FORMAT_R8_UNORM:
    case DXGI_FORMAT_A8_UNORM:     // PORT10: XAML's masks
    case DXGI_FORMAT_B8G8R8A8_UNORM:
    case DXGI_FORMAT_B8G8R8X8_UNORM:
        m_colorSpace = ColorSpace_sRGB;
        break;
    default:
        hr = WINCODEC_ERR_INTERNALERROR;
        break;
    }
    if (FAILED(hr))
    {
        DoStackCapture(hr, 155);
        return hr;
    }

    UINT cbSize = 0;
    if (m_desc.Usage != D3D10_USAGE_DYNAMIC)
        cbSize = m_desc.Width * m_desc.Height * (D3DFormatBitsPerPixel(m_desc.Format) >> 3);
    CD3DResource::Init(pManager, cbSize);

    if (m_desc.BindFlags & D3D10_BIND_SHADER_RESOURCE)
    {
        hr = Device().GetD3DDeviceNoRef()->CreateShaderResourceView(m_pTexture, nullptr, &m_pShaderResourceView);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 193);
            return hr;
        }
    }
    if ((m_desc.BindFlags & D3D10_BIND_RENDER_TARGET) && !(pFlags && (*pFlags & c_uSurfaceFlagNoRenderTargetView)))
    {
        hr = Device().GetD3DDeviceNoRef()->CreateRenderTargetView(m_pTexture, nullptr, &m_pRenderTargetView);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 204);
            return hr;
        }
    }
    return hr;
}

// 0x7FF4E0F6890 CD3DSurface::ReleaseD3DResources
void CD3DSurface::ReleaseD3DResources()
{
    if (m_desc.BindFlags & D3D10_BIND_RENDER_TARGET)
        Device().ReleaseUseOfRenderTarget(this);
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

// 0x7FF4E10D698 CD3DSurface::LockRect
HRESULT CD3DSurface::LockRect(LOCKED_RECT *pLocked, const RECT *prc, D3D10_MAP map)
{
    D3D10_MAPPED_TEXTURE2D mapped;
    HRESULT hr = m_pTexture->Map(m_uSubresource, map, 0, &mapped);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 127);
        return hr;
    }
    UINT cbPixel = D3DFormatBitsPerPixel(m_desc.Format) >> 3;
    pLocked->Pitch = mapped.RowPitch;
    pLocked->pBits = (BYTE *)mapped.pData + prc->left * cbPixel + (UINT)(mapped.RowPitch * prc->top);
    return hr;
}

// 0x7FF4E11AE24 CD3DSurface::GetSurfaceSize
void CD3DSurface::GetSurfaceSize(UINT *puWidth, UINT *puHeight) const
{
    *puWidth = m_desc.Width;
    *puHeight = m_desc.Height;
}

// 0x7FF4E10CAA0 CD3DSurface::CopyPixelsToBitmap
// Reads rcSource back through a staging copy into pBitmap at (x, y), converting to the bitmap's format. With rects,
// only their intersections with rcSource are copied.
HRESULT CD3DSurface::CopyPixelsToBitmap(const CMilRectU &rcSource, UINT cRects, const CMilRectU *rgRects,
                                        IMILBitmap *pBitmap, int x, int y)
{
    const HRESULT hrOverflow = HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
    CD3DSurface *pStaging = nullptr;
    IMILBitmap *pRead = nullptr;
    IMILBitmapSource *pConverted = nullptr;
    IMILBitmapSource *pSource = nullptr;
    IMILBitmapLock *pLock = nullptr;
    bool fLocked = false;
    UINT line;
    HRESULT hr;

    UINT width = rcSource.right - rcSource.left;
    UINT height = rcSource.bottom - rcSource.top;
    D3D10_TEXTURE2D_DESC desc;
    desc.Width = width;
    desc.Height = height;
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = m_desc.Format;
    desc.SampleDesc.Count = 1;
    desc.SampleDesc.Quality = 0;
    desc.Usage = D3D10_USAGE_STAGING;
    desc.BindFlags = 0;
    desc.CPUAccessFlags = D3D10_CPU_ACCESS_READ;
    desc.MiscFlags = 0;

    {
        hr = Create(&Manager(), desc, nullptr, &pStaging);
        if (FAILED(hr))
        {
            line = 345;
            goto Error;
        }

        RECT rcSourceRect = { (LONG)rcSource.left, (LONG)rcSource.top, (LONG)rcSource.right, (LONG)rcSource.bottom };
        Device().CopySurfaceRect(this, &rcSourceRect, pStaging, nullptr);

        RECT rcAll = { 0, 0, (LONG)width, (LONG)height };
        LOCKED_RECT locked;
        hr = pStaging->LockRect(&locked, &rcAll, D3D10_MAP_READ);
        if (FAILED(hr))
        {
            line = 385;
            goto Error;
        }
        fLocked = true;

        hr = MILHrCreateBitmapFromMemory(width, height, m_desc.Format, m_fHasAlpha, m_colorSpace, locked.Pitch,
                                         height * locked.Pitch, locked.pBits, &pRead);
        if (FAILED(hr))
        {
            line = 404;
            goto Error;
        }

        DXGI_FORMAT dstFormat;
        bool fPremultiplied;
        hr = DXGIFormatFromIBitmapSource(pBitmap, &dstFormat, &fPremultiplied, nullptr);
        if (FAILED(hr))
        {
            line = 411;
            goto Error;
        }
        UINT cbPixel = D3DFormatBitsPerPixel(dstFormat) >> 3;

        if (m_desc.Format == dstFormat)
        {
            pSource = pRead;
        }
        else
        {
            hr = CFormatConverter::HrConvertBitmapNoHalftone(dstFormat, fPremultiplied, pRead, &pConverted);
            if (FAILED(hr))
            {
                line = 428;
                goto Error;
            }
            pSource = pConverted;
        }

        WICRect rcLock = { x, y, (INT)width, (INT)height };
        hr = pBitmap->Lock(&rcLock, MilBitmapLock_Write, &pLock);
        if (FAILED(hr))
        {
            line = 441;
            goto Error;
        }
        UINT cbBuffer;
        BYTE *pbData;
        hr = pLock->GetDataPointer(&cbBuffer, &pbData);
        if (FAILED(hr))
        {
            line = 443;
            goto Error;
        }
        UINT cbStride;
        hr = pLock->GetStride(&cbStride);
        if (FAILED(hr))
        {
            line = 444;
            goto Error;
        }

        if (!cRects || !rgRects)
        {
            cRects = 1;
            rgRects = &rcSource;
        }

        for (UINT i = 0; i < cRects; i++)
        {
            UINT left = rgRects[i].left, top = rgRects[i].top, right = rgRects[i].right, bottom = rgRects[i].bottom;
            if (rcSource.left > left)
                left = rcSource.left;
            if (rcSource.top > top)
                top = rcSource.top;
            if (rcSource.right < right)
                right = rcSource.right;
            if (rcSource.bottom < bottom)
                bottom = rcSource.bottom;
            if (right <= left || bottom <= top)
                continue;

            WICRect rcCopy;
            rcCopy.X = left - rcSource.left;
            rcCopy.Y = top - rcSource.top;
            rcCopy.Width = right - left;
            rcCopy.Height = bottom - top;

            UINT64 cbRows = (UINT64)cbStride * (UINT)rcCopy.Y;
            if (cbRows > 0xFFFFFFFF)
            {
                hr = hrOverflow;
                line = 507;
                goto Error;
            }
            UINT64 cbColumns = (UINT64)cbPixel * (UINT)rcCopy.X;
            if (cbColumns > 0xFFFFFFFF)
            {
                hr = hrOverflow;
                line = 511;
                goto Error;
            }
            UINT cbOffset = (UINT)cbColumns + (UINT)cbRows;
            if (cbOffset < (UINT)cbRows)
            {
                hr = hrOverflow;
                line = 513;
                goto Error;
            }

            hr = pSource->CopyPixels(&rcCopy, cbStride, cbBuffer - cbOffset, pbData + cbOffset);
            if (FAILED(hr))
            {
                line = 523;
                goto Error;
            }
        }
        hr = S_OK;
        goto Cleanup;
    }

Error:
    DoStackCapture(hr, line);
Cleanup:
    if (pLock)
        pLock->Release();
    if (pConverted)
        pConverted->Release();
    if (pRead)
        pRead->Release();
    if (fLocked)
        pStaging->GetTextureNoRef()->Unmap(pStaging->GetSubresource());
    if (pStaging)
        pStaging->DestroyAndRelease();
    return hr;
}

// 0x7FF4E157B90 CD3DSurface::GetColorSpace
ColorSpace CD3DSurface::GetColorSpace()
{
    return m_colorSpace;
}

// 0x7FF4E157B9C CD3DSurface::HasPremultipliedAlpha
BOOL CD3DSurface::HasPremultipliedAlpha()
{
    return m_fHasAlpha;
}

// 0x7FF4E157BA8 CD3DSurface::GetPixelFormat
HRESULT CD3DSurface::GetPixelFormat(DXGI_FORMAT *pFormat)
{
    *pFormat = m_desc.Format;
    return S_OK;
}

// 0x7FF4E157BB8 CD3DSurface::QueryInterface
// IUnknown and IDWMPixelFormat both answer the IDWMPixelFormat pointer. Any other interface is E_INVALIDARG (not
// E_NOINTERFACE), as in the original.
HRESULT CD3DSurface::QueryInterface(REFIID riid, void **ppv)
{
    if (!ppv)
        return E_INVALIDARG;
    if (riid == IID_IUnknown || riid == IID_IDWMPixelFormat)
    {
        *ppv = static_cast<IDWMPixelFormat *>(this);
        CD3DResource::AddRef();
        return S_OK;
    }
    *ppv = nullptr;
    return E_INVALIDARG;
}
