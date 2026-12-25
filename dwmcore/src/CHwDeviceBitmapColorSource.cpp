// docs/CHwDeviceBitmapColorSource.md

#include "CHwDeviceBitmapColorSource.h"
#include "CBitmap.h"
#include "CBitmapOfDeviceBitmaps.h"
#include "CD3DDeviceLevel1.h"
#include "CD3DSurface.h"
#include "CD3DUseContextGuard.h"
#include "CD3DVidMemOnlyTexture.h"
#include "Instrumentation.h"
#include "PixelFormat.h"

// 0x7FF4E0F55E0 CHwDeviceBitmapColorSource::CHwDeviceBitmapColorSource
// The source has no CBitmap (the device bitmap's texels are not read back).
CHwDeviceBitmapColorSource::CHwDeviceBitmapColorSource(CD3DDeviceLevel1 *pDevice, const D3D10_TEXTURE2D_DESC &desc,
                                                       bool fPremultiplied, ColorSpace colorSpace, UINT cbTextureSize,
                                                       DisplayId idDisplay, UINT uId)
    : CHwBitmapColorSource(pDevice, nullptr, desc, fPremultiplied, colorSpace, cbTextureSize, idDisplay)
{
    m_hSharedHandle = nullptr;
    m_pNext = nullptr;
    m_uId = uId;
}

// 0x7FF4E0F5360 CHwDeviceBitmapColorSource::~CHwDeviceBitmapColorSource
CHwDeviceBitmapColorSource::~CHwDeviceBitmapColorSource()
{
    if (m_pNext)
        m_pNext->Release();
}

// 0x7FF4E0EE160 CHwDeviceBitmapColorSource::CreateForTexture
// Over a texture of the caller (no shared handle). The id is not kept (the binary passes 0).
HRESULT CHwDeviceBitmapColorSource::CreateForTexture(CD3DDeviceLevel1 *pDevice, CBitmap *pBitmap, DXGI_FORMAT fmt,
                                                     DisplayId idDisplay, UINT uId, const CMilRectU &rcValid,
                                                     CD3DVidMemOnlyTexture *pTexture,
                                                     CHwDeviceBitmapColorSource **ppSource)
{
    UNREFERENCED_PARAMETER(uId);
    return CreateInternal(pDevice, pBitmap, fmt, idDisplay, 0, rcValid, pTexture, ppSource, nullptr);
}

// 0x7FF4E15699C CHwDeviceBitmapColorSource::CreateForSharedTexture
HRESULT CHwDeviceBitmapColorSource::CreateForSharedTexture(CD3DDeviceLevel1 *pDevice, CBitmap *pBitmap,
                                                           DXGI_FORMAT fmt, DisplayId idDisplay, UINT uId,
                                                           const CMilRectU &rcValid, CD3DVidMemOnlyTexture *pTexture,
                                                           void *hShared, CHwDeviceBitmapColorSource **ppSource)
{
    UNREFERENCED_PARAMETER(uId);
    // The id is not kept (the binary passes 0).
    return CreateInternal(pDevice, pBitmap, fmt, idDisplay, 0, rcValid, pTexture, ppSource, &hShared);
}

// 0x7FF4E10F580 CHwDeviceBitmapColorSource::CreateWithSharedHandle
// A new shared texture (*phShared in: the handle to open, NULL to create; out: its handle).
HRESULT CHwDeviceBitmapColorSource::CreateWithSharedHandle(CD3DDeviceLevel1 *pDevice, CBitmap *pBitmap,
                                                           DXGI_FORMAT fmt, DisplayId idDisplay, UINT uId,
                                                           const CMilRectU &rcValid,
                                                           CHwDeviceBitmapColorSource **ppSource, void **phShared)
{
    return CreateInternal(pDevice, pBitmap, fmt, idDisplay, uId, rcValid, nullptr, ppSource, phShared);
}

// 0x7FF4E0F58F0 CHwDeviceBitmapColorSource::CreateInternal
// The parameters of the device bitmap: its size, the valid rectangle as the realized part, clamped; the colour
// space of the bitmap (or of the format when it differs).
HRESULT CHwDeviceBitmapColorSource::CreateInternal(CD3DDeviceLevel1 *pDevice, CBitmap *pBitmap, DXGI_FORMAT fmt,
                                                   DisplayId idDisplay, UINT uId, const CMilRectU &rcValid,
                                                   CD3DVidMemOnlyTexture *pTexture,
                                                   CHwDeviceBitmapColorSource **ppSource, void **phShared)
{
    HRESULT hr;
    UINT line;
    CacheParameters oParams;
    memset(&oParams, 0, sizeof(oParams));
    oParams.fmtTexture = fmt;

    IDWMPixelFormat *pPixelFormat = static_cast<IDWMPixelFormat *>(pBitmap);
    DXGI_FORMAT fmtBitmap;
    hr = pPixelFormat->GetPixelFormat(&fmtBitmap);
    if (FAILED(hr))
    {
        line = 302;
        goto Error;
    }
    if (fmtBitmap == fmt)
    {
        oParams.colorSpace = pPixelFormat->GetColorSpace();
    }
    else
    {
        switch (fmt)
        {
        case DXGI_FORMAT_R32G32B32A32_FLOAT:
        case DXGI_FORMAT_R16G16B16A16_FLOAT:
            oParams.colorSpace = ColorSpace_scRGB;
            break;
        case DXGI_FORMAT_R16G16B16A16_UNORM:
        case DXGI_FORMAT_R10G10B10A2_UNORM:
        case DXGI_FORMAT_R8G8B8A8_UNORM:
        case DXGI_FORMAT_R8_UNORM:
        case DXGI_FORMAT_B8G8R8A8_UNORM:
        case DXGI_FORMAT_B8G8R8X8_UNORM:
            oParams.colorSpace = ColorSpace_sRGB;
            break;
        default:
            hr = WINCODEC_ERR_INTERNALERROR;
            line = 309;
            goto Error;
        }
    }
    oParams.fPremultiplied = pPixelFormat->HasPremultipliedAlpha() != FALSE;

    {
        UINT uWidth, uHeight;
        hr = pBitmap->GetIMILBitmap()->GetSize(&uWidth, &uHeight);
        if (FAILED(hr))
        {
            line = 315;
            goto Error;
        }

        CacheSizeLayoutParameters &sl = oParams.sizeLayout;
        sl.uWidth = uWidth;
        sl.uHeight = uHeight;
        sl.uReserved0C = 0;
        sl.rcSourceContained = rcValid;
        sl.dlU.uLength = rcValid.right - rcValid.left;
        sl.dlU.eLayout = Natural;
        sl.dlU.d3dta = D3D10_TEXTURE_ADDRESS_CLAMP;
        sl.dlV.uLength = rcValid.bottom - rcValid.top;
        sl.dlV.eLayout = Natural;
        sl.dlV.d3dta = D3D10_TEXTURE_ADDRESS_CLAMP;
        sl.fOnlyContainsSubRectOfSource = sl.dlU.uLength != uWidth || sl.dlV.uLength != uHeight;
    }

    {
        D3D10_TEXTURE2D_DESC desc;
        UINT cbSize = 0;
        if (pTexture)
        {
            memcpy(&desc, &pTexture->m_desc, sizeof(desc));
            cbSize = pTexture->m_cLevels;
        }
        else
        {
            GetD3DSDRequired(pDevice, oParams, &desc, &cbSize);
            desc.BindFlags |= D3D10_BIND_RENDER_TARGET;
            desc.MiscFlags |= D3D10_RESOURCE_MISC_SHARED;
        }
        if (desc.Width > pDevice->GetCaps().m_uMaxTextureWidth || desc.Height > pDevice->GetCaps().m_uMaxTextureHeight)
        {
            hr = MILERR_MAX_TEXTURE_SIZE_EXCEEDED;
            line = 384;
            goto Error;
        }

        CHwDeviceBitmapColorSource *pSource = HeapNew<CHwDeviceBitmapColorSource>(
            pDevice, desc, oParams.fPremultiplied, oParams.colorSpace, cbSize, idDisplay, uId);
        if (!pSource)
        {
            hr = E_OUTOFMEMORY;
            line = 399;
            goto Error;
        }
        pSource->AddRef();
        hr = pSource->Init(pBitmap, oParams, pTexture, phShared);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 405);
        }
        else
        {
            *ppSource = pSource;
            pSource = nullptr;
        }
        if (pSource)
            pSource->Release();
        return hr;
    }

Error:
    DoStackCapture(hr, line);
    return hr;
}

// 0x7FF4E0F5B14 CHwDeviceBitmapColorSource::Init
HRESULT CHwDeviceBitmapColorSource::Init(CBitmap *pBitmap, const CacheParameters &oCacheParams,
                                         CD3DVidMemOnlyTexture *pTexture, void **phShared)
{
    IMILBitmapSource *pSource = pBitmap->GetIMILBitmap();
    HRESULT hr = pSource->GetSize(&m_uBitmapWidth, &m_uBitmapHeight);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 513);
        return hr;
    }
    if (m_uBitmapWidth > 0x1000000 || m_uBitmapHeight > 0x1000000)
    {
        hr = WINCODEC_ERR_UNSUPPORTEDOPERATION;
        DoStackCapture(hr, 518);
        return hr;
    }

    if (!pTexture)
    {
        if (phShared)
            m_hSharedHandle = *phShared;
        hr = CreateTexture(&m_hSharedHandle);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 551);
            return hr;
        }
    }
    else
    {
        m_pVidMemOnlyTexture = pTexture;
        pTexture->AddRef();
        if (phShared && *phShared)
        {
            pTexture->GetTextureSize(&m_uBitmapWidth, &m_uBitmapHeight);
            m_hSharedHandle = *phShared;
        }
    }

    SetBitmapAndContextCacheParameters(pSource, oCacheParams);
    if (phShared)
        *phShared = m_hSharedHandle;
    if (pTexture && phShared && *phShared)
    {
        // A shared texture is the whole bitmap.
        m_uPrefilterWidth = m_uBitmapWidth;
        m_uPrefilterHeight = m_uBitmapHeight;
        m_rcPrefilteredBitmap.left = 0;
        m_rcPrefilteredBitmap.top = 0;
        m_rcPrefilteredBitmap.right = m_uBitmapWidth;
        m_rcPrefilteredBitmap.bottom = m_uBitmapHeight;
    }
    return hr;
}

// 0x7FF4E0F5550 CHwDeviceBitmapColorSource::UpdateValidBounds
void CHwDeviceBitmapColorSource::UpdateValidBounds(const CMilRectU &rcValid)
{
    m_rcCachedRealizationBounds = rcValid;
    m_rcRequiredRealizationBounds = rcValid;
}

// PORT10: OpenDWM (docs/dcomp-plan.md D7c). The texture is the bitmap's own, sampled as it is: its address modes are
// the primitive's (they are clamped otherwise, as Init sets them); wrapping or mirroring needs the whole bitmap to be
// the whole texture.
bool CHwDeviceBitmapColorSource::SetWrapModeForUse(MilBitmapWrapMode::Enum wrapMode)
{
    D3D10_TEXTURE_ADDRESS_MODE addressU = D3D10_TEXTURE_ADDRESS_CLAMP, addressV = D3D10_TEXTURE_ADDRESS_CLAMP;
    ConvertWrapModeToTextureAddressModes(wrapMode, &addressU, &addressV);
    const bool fWhole = m_rcPrefilteredBitmap.left == 0 && m_rcPrefilteredBitmap.top == 0 &&
                        m_rcPrefilteredBitmap.right == m_uPrefilterWidth &&
                        m_rcPrefilteredBitmap.bottom == m_uPrefilterHeight && m_desc.Width == m_uPrefilterWidth &&
                        m_desc.Height == m_uPrefilterHeight;
    if ((addressU != D3D10_TEXTURE_ADDRESS_CLAMP || addressV != D3D10_TEXTURE_ADDRESS_CLAMP) && !fWhole)
        return false;
    SetWrapModes(addressU, addressV);
    return true;
}

// 0x7FF4E1569E4 CHwDeviceBitmapColorSource::GetPointerToValidSourceRects
// A device bitmap knows the valid rectangles of its surfaces.
HRESULT CHwDeviceBitmapColorSource::GetPointerToValidSourceRects(CBitmap *pBitmap, DisplayId idDisplay, UINT &cRects,
                                                                 const CMilRectU *&rgRects) const
{
    if (pBitmap && pBitmap->SourceState() == CBitmap::SourceState_DeviceBitmaps)
        return static_cast<CBitmapOfDeviceBitmaps *>(pBitmap)->GetPointerToValidRectsForSurface(
            m_hSharedHandle, idDisplay, cRects, rgRects);
    return CHwBitmapColorSource::GetPointerToValidSourceRects(pBitmap, idDisplay, cRects, rgRects);
}

// 0x7FF4E156A70 CHwDeviceBitmapColorSource::ReadTexture
HRESULT CHwDeviceBitmapColorSource::ReadTexture()
{
    return m_pDevice->ReadTexture(m_pVidMemOnlyTexture->GetTextureNoRef());
}

// 0x7FF4E156A8C CHwDeviceBitmapColorSource::IsAdapter
bool CHwDeviceBitmapColorSource::IsAdapter(LUID luid) const
{
    const LUID &luidDevice = m_pDevice->GetAdapterLuid();
    return luid.LowPart == luidDevice.LowPart && luid.HighPart == luidDevice.HighPart;
}

// 0x7FF4E156AB8 CHwDeviceBitmapColorSource::CopyPixelsToBitmap
// Copies the valid texels of rcCopy (clipped by the rectangles) into the bitmap. A texture for one display is not
// read: its part of the bitmap is cleared instead.
HRESULT CHwDeviceBitmapColorSource::CopyPixelsToBitmap(const CMilRectU &rcCopy, UINT cClipRects,
                                                       const CMilRectU *rgClipRects, IMILBitmap *pBitmap)
{
    HRESULT hr = S_OK;
    UINT line;
    IMILBitmapLock *pLock = nullptr;
    CD3DSurface *pSurface = nullptr;
    CD3DDeviceLevel1 *pDevice = m_pDevice;
    pDevice->Enter();

    CMilRectU rc = rcCopy;
    if (cClipRects == 1)
    {
        if (rgClipRects[0].left > rc.left)
            rc.left = rgClipRects[0].left;
        if (rgClipRects[0].top > rc.top)
            rc.top = rgClipRects[0].top;
        if (rgClipRects[0].right < rc.right)
            rc.right = rgClipRects[0].right;
        if (rgClipRects[0].bottom < rc.bottom)
            rc.bottom = rgClipRects[0].bottom;
        if (rc.right <= rc.left || rc.bottom <= rc.top)
            rc.SetEmpty();
        cClipRects = 0;
        rgClipRects = nullptr;
    }
    if (m_rcCachedRealizationBounds.left > rc.left)
        rc.left = m_rcCachedRealizationBounds.left;
    if (m_rcCachedRealizationBounds.top > rc.top)
        rc.top = m_rcCachedRealizationBounds.top;
    if (m_rcCachedRealizationBounds.right < rc.right)
        rc.right = m_rcCachedRealizationBounds.right;
    if (m_rcCachedRealizationBounds.bottom < rc.bottom)
        rc.bottom = m_rcCachedRealizationBounds.bottom;
    if (rc.right <= rc.left || rc.bottom <= rc.top)
        goto Cleanup;

    if (m_idAssociatedDisplay == DisplayId::None)
    {
        CD3DUseContextGuard guard(*m_pDevice);
        hr = m_pVidMemOnlyTexture->GetD3DSurfaceLevel(0, &pSurface);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 765);
            goto Cleanup;
        }
        hr = pSurface->CopyPixelsToBitmap(rc, cClipRects, rgClipRects, pBitmap, 0, 0);
        if (FAILED(hr))
            DoStackCapture(hr, 777);
        goto Cleanup;
    }

    {
        DXGI_FORMAT format;
        hr = DXGIFormatFromIBitmapSource(pBitmap, &format, nullptr, nullptr);
        if (FAILED(hr))
        {
            line = 795;
            goto Error;
        }
        UINT cbPixel;
        switch (format)
        {
        case DXGI_FORMAT_R32G32B32A32_FLOAT:
            cbPixel = 16;
            break;
        case DXGI_FORMAT_R16G16B16A16_FLOAT:
        case DXGI_FORMAT_R16G16B16A16_UNORM:
            cbPixel = 8;
            break;
        case DXGI_FORMAT_R10G10B10A2_UNORM:
        case DXGI_FORMAT_R8G8B8A8_UNORM:
        case DXGI_FORMAT_B8G8R8A8_UNORM:
        case DXGI_FORMAT_B8G8R8X8_UNORM:
            cbPixel = 4;
            break;
        case DXGI_FORMAT_R8_UNORM:
        case DXGI_FORMAT_A8_UNORM:     // PORT10: XAML's masks
            cbPixel = 1;
            break;
        default:
            cbPixel = 0;
            break;
        }

        UINT uWidth, uHeight;
        hr = pBitmap->GetSize(&uWidth, &uHeight);
        if (FAILED(hr))
        {
            line = 798;
            goto Error;
        }
        WICRect rcLock = { 0, 0, (INT)uWidth, (INT)uHeight };
        hr = pBitmap->Lock(&rcLock, 2, &pLock);
        if (FAILED(hr))
        {
            line = 807;
            goto Error;
        }
        UINT cbBuffer;
        BYTE *pbData;
        hr = pLock->GetDataPointer(&cbBuffer, &pbData);
        if (FAILED(hr))
        {
            line = 809;
            goto Error;
        }
        UINT cbStride;
        hr = pLock->GetStride(&cbStride);
        if (FAILED(hr))
        {
            line = 810;
            goto Error;
        }

        if (!cClipRects || !rgClipRects)
        {
            cClipRects = 1;
            rgClipRects = &rc;
        }
        for (UINT i = 0; i < cClipRects; i++)
        {
            CMilRectU rcClear = rgClipRects[i];
            if (rc.left > rcClear.left)
                rcClear.left = rc.left;
            if (rc.top > rcClear.top)
                rcClear.top = rc.top;
            if (rc.right < rcClear.right)
                rcClear.right = rc.right;
            if (rc.bottom < rcClear.bottom)
                rcClear.bottom = rc.bottom;
            if (rcClear.right <= rcClear.left || rcClear.bottom <= rcClear.top)
                continue;

            UINT64 cbRowOffset = (UINT64)cbStride * (rcClear.top - rc.top);
            if (cbRowOffset > 0xFFFFFFFF)
            {
                hr = HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
                line = 842;
                goto Error;
            }
            UINT64 cbColumnOffset = (UINT64)cbPixel * (rcClear.left - rc.left);
            if (cbColumnOffset > 0xFFFFFFFF)
            {
                hr = HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
                line = 846;
                goto Error;
            }
            UINT cbOffset = (UINT)cbColumnOffset + (UINT)cbRowOffset;
            if (cbOffset < (UINT)cbRowOffset)
            {
                hr = HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
                line = 848;
                goto Error;
            }
            UINT64 cbRow = (UINT64)cbPixel * (rcClear.right - rcClear.left);
            if (cbRow > 0xFFFFFFFF)
            {
                hr = HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
                line = 854;
                goto Error;
            }
            BYTE *pbRow = pbData + cbOffset;
            for (UINT y = rcClear.top; y < rcClear.bottom; y++)
            {
                memset(pbRow, 0, (size_t)cbRow);
                pbRow += cbStride;
            }
        }
        goto Cleanup;
    }

Error:
    DoStackCapture(hr, line);

Cleanup:
    if (pLock)
        pLock->Release();
    if (pSurface)
        pSurface->Release();
    if (pDevice)
        pDevice->Leave();
    return hr;
}
