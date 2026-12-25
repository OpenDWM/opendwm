#include "CBitmapSource.h"
#include "CDesktopManager.h"
#include "CDrawNineGridInstruction.h"
#include "Globals.h"

// IID_IMILBitmap (0x7FF72FE3D38, {B1784D3F-8115-4763-13AA-32EDDB68294A}) comes from windowscodecs.lib, like
// in the original; the SDK's value matches the binary's.

static inline IWICImagingFactory *GetWICFactory()
{
    return CDesktopManager::s_pDesktopManagerInstance->GetWICFactory();
}

// 0x7FF72FB2AF0 CreateFormatConverterToPBGRA
// Converts any WIC source into a cached 32bpp premultiplied BGRA bitmap.
HRESULT CreateFormatConverterToPBGRA(IWICBitmapSource *pSource, IWICBitmap **ppBitmap)
{
    IWICFormatConverter *pConverter = nullptr;
    HRESULT hr = GetWICFactory()->CreateFormatConverter(&pConverter);
    if (FAILED(hr))
    {
        MilTrace(hr, 27);
        goto Cleanup;
    }

    hr = pConverter->Initialize(pSource, GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0.0,
                                WICBitmapPaletteTypeCustom);
    if (FAILED(hr))
    {
        MilTrace(hr, 36);
        goto Cleanup;
    }

    hr = GetWICFactory()->CreateBitmapFromSource(pConverter, WICBitmapCacheOnLoad, ppBitmap);
    if (FAILED(hr))
    {
        MilTrace(hr, 38);
        goto Cleanup;
    }

    if (!*ppBitmap)
    {
        hr = E_HANDLE;
        MilTrace(hr, 39);
    }

Cleanup:
    if (pConverter)
        pConverter->Release();
    return hr;
}

// 0x7FF72FB25F0 CBitmapSource::CBitmapSource
CBitmapSource::CBitmapSource()
{
    m_rcSourceClip.left = (LONG)0x80000000;
    m_rcSourceClip.right = (LONG)0x80000000;
    m_rcSourceClip.top = (LONG)0x80000000;
    m_rcSourceClip.bottom = (LONG)0x80000000;
}

// 0x7FF72FBBD78 CBitmapSource::~CBitmapSource
CBitmapSource::~CBitmapSource()
{
    ReleaseInterface(m_pResource);
}

// 0x7FF72FB1C60 CBitmapSource::HasSourceClip
bool CBitmapSource::HasSourceClip() const
{
    return m_rcSourceClip.left > 0 && m_rcSourceClip.right > 0 && m_rcSourceClip.top > 0
        && m_rcSourceClip.bottom > 0;
}

// 0x7FF72FB2624 CBitmapSource::Initialize
HRESULT CBitmapSource::Initialize(MIL_CHANNEL__ *const pChannel)
{
    HRESULT hr = CResource::Create(TYPE_BITMAPSOURCE, pChannel, &m_pResource);
    if (FAILED(hr))
        MilTrace(hr, 0x209);
    return hr;
}

// 0x7FF72FB2650 CBitmapSource::Update
// Hands the WIC bitmap to dwmcore (forced to 96 DPI). Without a bitmap, sends a 1x1 placeholder.
HRESULT CBitmapSource::Update(IWICBitmap *pBitmap)
{
    IMILBitmapSource *pMILBitmap = nullptr;
    HRESULT hr;

    if (pBitmap)
    {
        hr = pBitmap->QueryInterface(IID_IMILBitmap, (void **)&pMILBitmap);
        if (FAILED(hr))
        {
            MilTrace(hr, 551);
            goto Cleanup;
        }
        if (!pMILBitmap)
        {
            hr = E_HANDLE;
            MilTrace(hr, 0x228);
            goto Cleanup;
        }

        UINT width = 0, height = 0;
        hr = pMILBitmap->GetSize(&width, &height);
        if (FAILED(hr))
        {
            MilTrace(hr, 555);
            goto Cleanup;
        }
        m_cx = width;
        m_cy = height;

        hr = pBitmap->SetResolution(96.0, 96.0);
        if (FAILED(hr))
        {
            MilTrace(hr, 562);
            goto Cleanup;
        }

        hr = MilResource_SendCommandBitmapSource(m_pResource->GetHandle(), pMILBitmap, TRUE, TRUE,
                                                 m_pResource->GetChannel());
        if (FAILED(hr))
            MilTrace(hr, 570);
    }
    else
    {
        MILCMD_BITMAP_SOURCE_PLACEHOLDER cmd = {};
        cmd.Type = MilCmdBitmapSource;
        cmd.Width = 1;
        cmd.Height = 1;
        cmd.Field10 = 16;
        cmd.Stride = 4;
        cmd.BufferSize = 4;
        DWORD pixel = 0;
        hr = m_pResource->SendWithData(&cmd, sizeof(cmd), &pixel, sizeof(pixel));
        if (FAILED(hr))
            MilTrace(hr, 596);
    }

Cleanup:
    if (pMILBitmap)
        pMILBitmap->Release();
    return hr;
}

// 0x7FF72FB2A50 CBitmapSource::Update
// An icon WIC can't convert leaves the bitmap empty and is not an error.
HRESULT CBitmapSource::Update(HICON hIcon)
{
    IWICBitmap *pIconBitmap = nullptr;
    IWICBitmap *pBitmap = nullptr;
    HRESULT hr = GetWICFactory()->CreateBitmapFromHICON(hIcon, &pIconBitmap);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 679);
        hr = S_OK;
        goto Cleanup;
    }

    hr = CreateFormatConverterToPBGRA(pIconBitmap, &pBitmap);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x2B5);
        goto Cleanup;
    }

    hr = Update(pBitmap);
    if (FAILED(hr))
        MilTrace(hr, 0x2B7);

Cleanup:
    if (pBitmap)
        pBitmap->Release();
    if (pIconBitmap)
        pIconBitmap->Release();
    return hr;
}

// 0x7FF72FB29A4 CBitmapSource::Create(HICON)
HRESULT CBitmapSource::Create(HICON hIcon, MIL_CHANNEL__ *const pChannel, CBitmapSource **ppBitmap)
{
    CBitmapSource *pBitmap = HeapNew<CBitmapSource>();
    if (!pBitmap)
    {
        MilTrace(E_OUTOFMEMORY, 0x12D);
        return E_OUTOFMEMORY;
    }

    HRESULT hr = pBitmap->Initialize(pChannel);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x12F);
    }
    else
    {
        hr = pBitmap->Update(hIcon);
        if (FAILED(hr))
            MilTrace(hr, 0x131);
    }

    if (FAILED(hr))
    {
        pBitmap->Release();
        return hr;
    }
    *ppBitmap = pBitmap;
    return hr;
}

// 0x7FF72FB9D3C CBitmapSource::Create(IWICBitmap)
// The binary ignores pNineGrid (both callers pass NULL); it is stored here when given.
HRESULT CBitmapSource::Create(IWICBitmap *pWICBitmap, const MARGINS *pNineGrid, MIL_CHANNEL__ *const pChannel,
                              CBitmapSource **ppBitmap)
{
    CBitmapSource *pBitmap = HeapNew<CBitmapSource>();
    if (!pBitmap)
    {
        MilTrace(E_OUTOFMEMORY, 0x17A);
        return E_OUTOFMEMORY;
    }

    if (pNineGrid)
        pBitmap->m_nineGrid = *pNineGrid;

    HRESULT hr = pBitmap->Initialize(pChannel);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x17C);
    }
    else
    {
        hr = pBitmap->Update(pWICBitmap);
        if (FAILED(hr))
            MilTrace(hr, 0x17E);
    }

    if (FAILED(hr))
    {
        pBitmap->Release();
        return hr;
    }
    *ppBitmap = pBitmap;
    return hr;
}

// 0x7FF72FD1060 CBitmapSource::Create(pixels)
// 32bpp PBGRA pixels, scaled (linear) to dstWidth x dstHeight when that differs.
HRESULT CBitmapSource::Create(UINT width, UINT height, UINT dstWidth, UINT dstHeight, const void *pvPixels,
                              MIL_CHANNEL__ *const pChannel, CBitmapSource **ppBitmap)
{
    IWICBitmap *pBitmap = nullptr;
    IWICBitmap *pOriginal = nullptr;
    IWICBitmapScaler *pScaler = nullptr;
    HRESULT hr;

    // The original checks the stride only.
    UINT64 cbStride = 4ull * width;
    if (cbStride > 0xFFFFFFFF || cbStride * height > 0xFFFFFFFF)
    {
        hr = HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
        MilTrace(hr, 0x1D3);
        goto Cleanup;
    }

    hr = GetWICFactory()->CreateBitmapFromMemory(width, height, GUID_WICPixelFormat32bppPBGRA, (UINT)cbStride,
                                                 (UINT)cbStride * height, (BYTE *)pvPixels, &pBitmap);
    if (FAILED(hr))
    {
        MilTrace(hr, 477);
        goto Cleanup;
    }
    if (!pBitmap)
    {
        hr = E_HANDLE;
        MilTrace(hr, 0x1DE);
        goto Cleanup;
    }

    if (dstWidth != width || dstHeight != height)
    {
        pOriginal = pBitmap;
        pBitmap = nullptr;

        hr = GetWICFactory()->CreateBitmapScaler(&pScaler);
        if (FAILED(hr))
        {
            MilTrace(hr, 485);
            goto Cleanup;
        }
        if (!pScaler)
        {
            hr = E_HANDLE;
            MilTrace(hr, 0x1E6);
            goto Cleanup;
        }

        hr = pScaler->Initialize(pOriginal, dstWidth, dstHeight, WICBitmapInterpolationModeLinear);
        if (FAILED(hr))
        {
            MilTrace(hr, 488);
            goto Cleanup;
        }

        hr = GetWICFactory()->CreateBitmapFromSource(pScaler, WICBitmapCacheOnLoad, &pBitmap);
        if (FAILED(hr))
        {
            MilTrace(hr, 490);
            goto Cleanup;
        }
        if (!pBitmap)
        {
            hr = E_HANDLE;
            MilTrace(hr, 0x1EB);
            goto Cleanup;
        }
    }

    hr = Create(pBitmap, nullptr, pChannel, ppBitmap);
    if (FAILED(hr))
        MilTrace(hr, 500);

Cleanup:
    if (pBitmap)
        pBitmap->Release();
    if (pOriginal)
        pOriginal->Release();
    if (pScaler)
        pScaler->Release();
    return hr;
}

// 0x7FF72FB6F34 CBitmapSource::Create(sub-image)
// A view of rcSource in pAtlas, sharing its bitmap resource. The binary ignores pAtlas and reads
// CTopLevelWindow::s_pbsNonClientAtlas, which every caller passes.
HRESULT CBitmapSource::Create(const CBitmapSource *pAtlas, const RECT &rcSource, const MARGINS *pNineGrid,
                              CBitmapSource **ppBitmap)
{
    CBitmapSource *pBitmap = HeapNew<CBitmapSource>();
    if (!pBitmap)
    {
        MilTrace(E_OUTOFMEMORY, 0x1A9);
        return E_OUTOFMEMORY;
    }

    ReplaceInterface(pBitmap->m_pResource, pAtlas->m_pResource);
    pBitmap->m_rcSourceClip = rcSource;
    int cx = rcSource.right - rcSource.left;
    int cy = rcSource.bottom - rcSource.top;
    pBitmap->m_cx = cx < 0 ? 0 : cx;
    pBitmap->m_cy = cy < 0 ? 0 : cy;
    if (pNineGrid)
        pBitmap->m_nineGrid = *pNineGrid;

    *ppBitmap = pBitmap;
    return S_OK;
}

// 0x7FF72FB8AC0 CBitmapSource::CreateCompressedBitmap
// Uploads the theme's compressed image (theme stream 213) as a bitmap. On the same-process channel dwmcore
// decodes it from an IWICStream (opcode 16); otherwise the bytes are sent (opcode 15).
HRESULT CBitmapSource::CreateCompressedBitmap(HINSTANCE hInstance, void *hTheme, int unused,
                                              MIL_CHANNEL__ *const pChannel, CBitmapSource **ppBitmap)
{
    UNREFERENCED_PARAMETER(unused);

    void *pvStream = nullptr;
    DWORD cbStream = 0;
    HRESULT hr = GetThemeStream((HTHEME)hTheme, 0, 0, 213, &pvStream, &cbStream, hInstance);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x5C);
        return hr;
    }

    CBitmapSource *pBitmap = HeapNew<CBitmapSource>();
    if (!pBitmap)
    {
        MilTrace(E_OUTOFMEMORY, 0x5F);
        return E_OUTOFMEMORY;
    }

    hr = pBitmap->Initialize(pChannel);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x61);
    }
    else if (CDesktopManager::s_pDesktopManagerInstance->m_marshalType == MilMarshalType::CrossThread)
    {
        hr = pBitmap->CreateCompressedBitmapLocal(pvStream, cbStream);
        if (FAILED(hr))
            MilTrace(hr, 0x64);
    }
    else
    {
        hr = pBitmap->CreateCompressedBitmapRemote(pvStream, cbStream);
        if (FAILED(hr))
            MilTrace(hr, 0x68);
    }

    if (FAILED(hr))
    {
        pBitmap->Release();
        return hr;
    }

    // BUG FIX (udwm.md section 16.7): the original overwrites *ppBitmap (the atlas) without releasing it.
    if (*ppBitmap)
        (*ppBitmap)->Release();
    *ppBitmap = pBitmap;
    return hr;
}

// 0x7FF72FB8BB0 CBitmapSource::CreateCompressedBitmapLocal
// The stream and its LocalAlloc'd copy of the data are handed over with the command.
HRESULT CBitmapSource::CreateCompressedBitmapLocal(void *pvData, ULONG cbData)
{
    if (!pvData)
        return E_INVALIDARG;

    IWICStream *pStream = nullptr;
    void *pvCopy = nullptr;
    HRESULT hr = GetWICFactory()->CreateStream(&pStream);
    if (FAILED(hr))
    {
        MilTrace(hr, 0xC4);
        goto Cleanup;
    }
    if (!pStream)
    {
        hr = E_HANDLE;
        MilTrace(hr, 0xC5);
        goto Cleanup;
    }

    pStream->AddRef();      // the reference that travels with the command
    pvCopy = LocalAlloc(LMEM_ZEROINIT, cbData);
    if (!pvCopy)
    {
        hr = E_OUTOFMEMORY;
        MilTrace(hr, 0xCB);
        goto Cleanup;
    }
    memcpy(pvCopy, pvData, cbData);

    hr = pStream->InitializeFromMemory((BYTE *)pvCopy, cbData);
    if (FAILED(hr))
    {
        MilTrace(hr, 206);
        goto Cleanup;
    }

    {
        MILCMD_BITMAP_COMPRESSEDSOURCE cmd = {};
        cmd.Type = MilCmdBitmapCompressedSource;
        cmd.pStream = pStream;
        cmd.pBuffer = pvCopy;
        cmd.cbBuffer = cbData;
        cmd.DpiX = 96.0;
        cmd.DpiY = 96.0;
        hr = m_pResource->Send(&cmd, sizeof(cmd));
        if (FAILED(hr))
        {
            MilTrace(hr, 218);
            goto Cleanup;
        }
    }

    pvCopy = nullptr;
    m_cx = 0;
    m_cy = 0;

Cleanup:
    if (pvCopy)
        LocalFree(pvCopy);
    if (pStream)
        pStream->Release();
    return hr;
}

// 0x7FF72FD0F58 CBitmapSource::CreateCompressedBitmapRemote
HRESULT CBitmapSource::CreateCompressedBitmapRemote(void *pvData, ULONG cbData)
{
    if (!pvData)
        return E_INVALIDARG;

    MILCMD_BITMAP_COMPRESSEDPIXELS cmd = {};
    cmd.Type = MilCmdBitmapCompressedPixels;
    cmd.DpiX = 96.0;
    cmd.DpiY = 96.0;
    HRESULT hr = m_pResource->BeginCommand(&cmd, sizeof(cmd), cbData);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x8F);
        return hr;
    }

    hr = m_pResource->AppendCommandData(pvData, cbData);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x94);
        m_pResource->EndCommand();
        return hr;
    }

    hr = m_pResource->EndCommand();
    if (FAILED(hr))
    {
        MilTrace(hr, 0x97);
        return hr;
    }

    m_cx = 0;
    m_cy = 0;
    return hr;
}

// 0x7FF72FB2BC8 CBitmapSource::GetDrawNineGridInstruction
HRESULT CBitmapSource::GetDrawNineGridInstruction(CDrawNineGridInstruction **ppInstruction)
{
    HRESULT hr = CDrawNineGridInstruction::Create(this, ppInstruction);
    if (FAILED(hr))
        MilTrace(hr, 0x2D0);
    return hr;
}

// 0x7FF72FB4730 CBitmapSource::CreateOrUpdateImageBrush
// Creates (or reuses) an image brush of this bitmap, plus optional viewport (rect) and opacity (double)
// resources that the brush is bound to. Without a viewport resource the brush fills its bounding box; without
// a source clip it shows the whole bitmap. The binary is specialized for stretch = Fill.
HRESULT CBitmapSource::CreateOrUpdateImageBrush(CResource **ppBrush, CResource **ppViewport, CResource **ppOpacity,
                                                MilStretch::Enum stretch)
{
    MIL_CHANNEL__ *pChannel = m_pResource->GetChannel();
    CResource *pBrush = nullptr;
    CResource *pViewport = nullptr;
    CResource *pOpacity = nullptr;
    HRESULT hr = S_OK;

    if (*ppBrush)
    {
        pBrush = *ppBrush;
        pBrush->AddRef();
    }
    else
    {
        hr = CResource::Create(TYPE_IMAGEBRUSH, pChannel, &pBrush);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x2FE);
            goto Cleanup;
        }
    }

    if (ppViewport)
    {
        if (*ppViewport)
        {
            pViewport = *ppViewport;
            pViewport->AddRef();
        }
        else
        {
            hr = CResource::Create(TYPE_RECTRESOURCE, pChannel, &pViewport);
            if (FAILED(hr))
            {
                MilTrace(hr, 0x307);
                goto Cleanup;
            }
        }
    }

    if (ppOpacity)
    {
        if (*ppOpacity)
        {
            pOpacity = *ppOpacity;
            pOpacity->AddRef();
        }
        else
        {
            hr = CResource::Create(TYPE_DOUBLERESOURCE, pChannel, &pOpacity);
            if (FAILED(hr))
            {
                MilTrace(hr, 0x311);
                goto Cleanup;
            }
        }
    }

    {
        MILCMD_IMAGEBRUSH cmd = {};
        cmd.Type = MilCmdImageBrush;
        cmd.Opacity = 1.0;
        cmd.hOpacityAnimations = GetHandle(pOpacity);
        if (pViewport)
        {
            cmd.ViewportUnits = BrushMappingModeAbsolute;
            cmd.hViewportAnimations = pViewport->GetHandle();
        }
        else
        {
            cmd.Viewport.Width = 1.0;
            cmd.Viewport.Height = 1.0;
            cmd.ViewportUnits = BrushMappingModeRelativeToBoundingBox;
        }

        if (HasSourceClip())
        {
            int cx = m_rcSourceClip.right - m_rcSourceClip.left;
            int cy = m_rcSourceClip.bottom - m_rcSourceClip.top;
            cmd.Viewbox.X = (double)m_rcSourceClip.left;
            cmd.Viewbox.Y = (double)m_rcSourceClip.top;
            cmd.Viewbox.Width = (double)(cx < 0 ? 0 : cx);
            cmd.Viewbox.Height = (double)(cy < 0 ? 0 : cy);
            cmd.ViewboxUnits = BrushMappingModeAbsolute;
        }
        else
        {
            cmd.Viewbox.Width = 1.0;
            cmd.Viewbox.Height = 1.0;
            cmd.ViewboxUnits = BrushMappingModeRelativeToBoundingBox;
        }

        cmd.Stretch = stretch;
        cmd.AlignmentX = 1;
        cmd.AlignmentY = 1;
        cmd.hImageSource = m_pResource->GetHandle();
        hr = pBrush->Send(&cmd, sizeof(cmd));
        if (FAILED(hr))
        {
            MilTrace(hr, 0x34F);
            goto Cleanup;
        }
    }

    ReplaceInterface(*ppBrush, pBrush);
    if (ppViewport)
        ReplaceInterface(*ppViewport, pViewport);
    if (ppOpacity)
        ReplaceInterface(*ppOpacity, pOpacity);

Cleanup:
    ReleaseInterface(pBrush);
    ReleaseInterface(pViewport);
    ReleaseInterface(pOpacity);
    return hr;
}
