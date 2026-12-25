// docs/CPalette.md

#include "CPalette.h"
#include "CColorReduceMC.h"
#include "CMILBitmapSourceFromWic.h"
#include "CScanPipeline.h"
#include "CSourceBitmap.h"
#include "Instrumentation.h"

#include "ImagingTables.inc"

namespace
{
    // 0x7FF4E1815C0 rgPaletteAttributes and 0x7FF4E1819C0 (CPalette's copy of the VGA colours).
    const int c_rgPaletteAttributes[13][3] = { PALETTE_ATTRIBUTES_DATA };
    const UINT c_rgPaletteVgaColors[16] = { PALETTE_VGA_COLORS_DATA };
}

// 0x7FF4E195330 pfCreateWICFormatConverter: never set in the binary, so InitializeFromBitmap(IWICBitmapSource *) never
// converts its source.
HRESULT (*pfCreateWICFormatConverter)(IWICFormatConverter **ppConverter) = nullptr;

// 0x7FF4E163060 CPalette::CPalette
CPalette::CPalette()
{
    m_cColors = 0;
    m_type = (MilBitmapPaletteType::Enum)0;
}

// 0x7FF4E163108 CPalette::~CPalette
// 0x7FF4E1630C8 CPalette::`vector deleting destructor'
// 0x7FF4E1645D4 [thunk]:CPalette::`vector deleting destructor'`adjustor{16}'
CPalette::~CPalette()
{
}

// 0x7FF4E164250 CPalette::HrFindInterface
HRESULT CPalette::HrFindInterface(REFIID riid, void **ppv)
{
    if (!ppv)
        return E_INVALIDARG;
    if (riid == IID_IMILPalette)
        *ppv = static_cast<IMILPalette *>(this);
    else if (riid == IID_IWICPalette)
        *ppv = static_cast<IWICPalette *>(this);
    else
        return E_NOINTERFACE;
    return S_OK;
}

// 0x7FF4E164230 CPalette::HrGetGUID
HRESULT CPalette::HrGetGUID(GUID *pGuid)
{
    if (!pGuid)
        return E_INVALIDARG;
    *pGuid = IID_IMILPalette;
    return S_OK;
}

// 0x7FF4E163450 CPalette::InsertUniqueColors
// Appends the VGA colours not yet in the palette, up to 256. The arguments are ignored in the binary.
void CPalette::InsertUniqueColors(const UINT *pColors, UINT cColors, UINT cMax)
{
    UNREFERENCED_PARAMETER(pColors);
    UNREFERENCED_PARAMETER(cColors);
    UNREFERENCED_PARAMETER(cMax);
    for (UINT i = 0; i < 16; ++i)
    {
        if (m_cColors >= 256)
            break;
        UINT j = 0;
        for (; j < m_cColors; ++j)
        {
            if (c_rgPaletteVgaColors[i] == m_rgColors[j])
                break;
        }
        if (j == m_cColors)
            m_rgColors[m_cColors++] = c_rgPaletteVgaColors[i];
    }
}

// 0x7FF4E163524 CPalette::InitializePredefined
// Types 2..12: black and white, the 4/16/256 gray ramps, or a colour cube of rgPaletteAttributes' levels (rounded),
// with the VGA colours added for types 3..7. fAddTransparent appends transparent black to the cube palettes only.
HRESULT CPalette::InitializePredefined(MilBitmapPaletteType::Enum type, BOOL fAddTransparent)
{
    Enter();
    if ((int)type < 2 || (int)type > 12)
    {
        Leave();
        return E_INVALIDARG;
    }

    bool fAddVgaColors = !(type == 8 || type == 9 || type == 10 || type == 11 || type == 12 || type == 2);
    int levelsR = c_rgPaletteAttributes[type][0];
    int levelsG = c_rgPaletteAttributes[type][1];
    int levelsB = c_rgPaletteAttributes[type][2];
    memset(m_rgColors, 0, sizeof(m_rgColors));
    m_cColors = 0;
    m_type = type;
    switch (type)
    {
    case 2:
        m_rgColors[1] = 0xFFFFFFFF;
        m_cColors = 2;
        m_rgColors[0] = 0xFF000000;
        break;
    case 10:
        m_rgColors[3] = 0xFFFFFFFF;
        m_cColors = 4;
        m_rgColors[0] = 0xFF000000;
        m_rgColors[1] = 0xFF555555;
        m_rgColors[2] = 0xFFAAAAAA;
        break;
    case 11:
        m_rgColors[15] = 0xFFFFFFFF;
        m_cColors = 16;
        for (UINT i = 0; i < 15; ++i)
            m_rgColors[i] = 0xFF000000 | (0x111111 * i);
        break;
    case 12:
        m_cColors = 256;
        for (UINT i = 0; i < 256; ++i)
            m_rgColors[i] = 0xFF000000 | (i | ((i | (i << 8)) << 8));
        break;
    default:
        for (int r = 0; r < levelsR; ++r)
        {
            for (int g = 0; g < levelsG; ++g)
            {
                for (int b = 0; b < levelsB; ++b, ++m_cColors)
                {
                    BYTE *pEntry = reinterpret_cast<BYTE *>(&m_rgColors[m_cColors]);
                    pEntry[2] = (BYTE)(int)(255.0f / (float)(levelsR - 1) * (float)r + 0.5f);
                    pEntry[1] = (BYTE)(int)(255.0f / (float)(levelsG - 1) * (float)g + 0.5f);
                    pEntry[0] = (BYTE)(int)((float)b * (255.0f / (float)(levelsB - 1)) + 0.5f);
                    pEntry[3] = 0xFF;
                }
            }
        }
        if (fAddVgaColors)
            InsertUniqueColors();
        if (fAddTransparent)
        {
            if (m_cColors >= 256)
                --m_cColors;
            m_rgColors[m_cColors++] = 0;
        }
        break;
    }
    Leave();
    return S_OK;
}

// 0x7FF4E1634B4 CPalette::InitializePredefined
HRESULT CPalette::InitializePredefined(WICBitmapPaletteType type, BOOL fAddTransparent)
{
    Enter();
    HRESULT hr = static_cast<IMILPalette *>(this)->InitializePredefined((MilBitmapPaletteType::Enum)type,
                                                                       fAddTransparent);
    Leave();
    return hr;
}

// 0x7FF4E163850 CPalette::InitializeCustom
// 0x7FF4E164564 [thunk]:CPalette::InitializeCustom`adjustor{8}'
HRESULT CPalette::InitializeCustom(UINT *pColors, UINT cCount)
{
    HRESULT hr = S_OK;
    Enter();
    if (cCount > 256)
    {
        hr = E_INVALIDARG;
        DoStackCapture(hr, 523);
    }
    if (cCount && !pColors)
    {
        hr = E_INVALIDARG;
        DoStackCapture(hr, 528);
    }
    if (SUCCEEDED(hr))
    {
        if (cCount)
            memcpy(m_rgColors, pColors, 4 * (SIZE_T)cCount);
        m_type = (MilBitmapPaletteType::Enum)0;
        m_cColors = cCount;
    }
    Leave();
    return hr;
}

// 0x7FF4E163158 CPalette::InitializeWithMedianCut
// Median cut over the locked pixels, converted to 24bppBGR row by row (pSrcPalette for indexed formats).
HRESULT CPalette::InitializeWithMedianCut(IMILBitmapLock *pLock, const ColorPalette *pSrcPalette, UINT cCount)
{
    if (!pLock)
        return E_INVALIDARG;

    UINT width = 0, height = 0;
    HRESULT hr = pLock->GetSize(&width, &height);
    if (FAILED(hr))
        DoStackCapture(hr, 81);

    IColorReduce *pReduce = nullptr;
    if (SUCCEEDED(hr))
    {
        pReduce = ColorReduce_CreateMedianCut(cCount);
        if (!pReduce)
        {
            hr = E_OUTOFMEMORY;
            DoStackCapture(hr, 96);
        }
    }
    BYTE *pbData = nullptr;
    UINT cbData = 0;
    if (SUCCEEDED(hr))
    {
        hr = pLock->GetDataPointer(&cbData, &pbData);
        if (FAILED(hr))
            DoStackCapture(hr, 105);
    }

    CScanPipeline pipeline;
    MilPixelFormat::Enum format = MilPixelFormat::DontCare;
    if (SUCCEEDED(hr))
    {
        hr = pLock->GetPixelFormat(&format);
        if (FAILED(hr))
            DoStackCapture(hr, 113);
    }
    BYTE *pbRow = nullptr;
    if (SUCCEEDED(hr))
    {
        if (format != MilPixelFormat::BGR24bpp)
        {
            hr = pipeline.InitializeForFormatConversion(MilPixelFormat::BGR24bpp, format, pSrcPalette,
                                                        (MilBitmapPaletteType::Enum)0, (MilBitmapDitherType::Enum)0,
                                                        nullptr, width, 0);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 140);
                goto Cleanup;
            }
            if (3ull * width > 0xFFFFFFFF)
            {
                hr = HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
                DoStackCapture(hr, 144);
                goto Cleanup;
            }
            pbRow = static_cast<BYTE *>(GpMalloc(0, 3 * width));
            if (!pbRow)
            {
                hr = E_OUTOFMEMORY;
                DoStackCapture(hr, 153);
            }
        }
        if (SUCCEEDED(hr))
        {
            UINT stride;
            hr = pLock->GetStride(&stride);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 163);
                goto Cleanup;
            }
            for (UINT y = 0; y < height; ++y)
            {
                BYTE *pbPixels = pbData;
                if (pbRow)
                {
                    pipeline.Run(pbRow, pbPixels, width, 0, y);
                    pbPixels = pbRow;
                }
                pReduce->AddPixels(pbPixels, width);
                pbData += stride;
            }
            GpFree(pbRow);

            LOGPALETTE *pLogPalette = pReduce->GenerateLOGPALETTE();
            if (!pLogPalette)
            {
                hr = E_OUTOFMEMORY;
                DoStackCapture(hr, 202);
            }
            if (SUCCEEDED(hr))
            {
                UINT cEntries = pLogPalette->palNumEntries;
                if (cCount >= cEntries)
                {
                    m_cColors = cEntries;
                    for (UINT i = 0; i < m_cColors; ++i)
                    {
                        const PALETTEENTRY &entry = pLogPalette->palPalEntry[i];
                        m_rgColors[i] = 0xFF000000 | (entry.peRed << 16) | (entry.peGreen << 8) | entry.peBlue;
                    }
                }
                else
                {
                    hr = E_INVALIDARG;
                    DoStackCapture(hr, 211);
                }
                WPF::g_pProcessHeap->Free(pLogPalette);
            }
        }
    }

Cleanup:
    if (pReduce)
        pReduce->Release();
    return hr;
}

// 0x7FF4E163B14 CPalette::InitializeFromBitmap
// A median-cut palette of cCount colours (2..256, one less with fAddTransparent, which appends transparent black) for
// the source. Indexed sources are expanded through their palette.
HRESULT CPalette::InitializeFromBitmap(IMILBitmapSource *pSource, UINT cCount, BOOL fAddTransparent)
{
    HRESULT hr = S_OK;
    Enter();
    if (cCount - 2 > 254 || !pSource)
    {
        hr = E_INVALIDARG;
        DoStackCapture(hr, 616);
    }
    if (fAddTransparent)
        --cCount;

    MilPixelFormat::Enum format = MilPixelFormat::DontCare;
    if (SUCCEEDED(hr))
    {
        hr = pSource->GetPixelFormat(&format);
        if (FAILED(hr))
            DoStackCapture(hr, 633);
    }

    struct
    {
        UINT Flags, Count, Entries[256];
    } palette;
    memset(&palette, 0, sizeof(palette));
    if (SUCCEEDED(hr) && format > 0 && format <= 4)
    {
        CPalette *pSrcPalette = HeapNew<CPalette>();
        UINT cActual = 0;
        if (!pSrcPalette)
        {
            hr = E_OUTOFMEMORY;
            DoStackCapture(hr, 648);
        }
        else
        {
            pSrcPalette->AddRef();
            hr = pSource->CopyPalette(static_cast<IMILPalette *>(pSrcPalette));
            if (FAILED(hr))
            {
                DoStackCapture(hr, 657);
            }
            else
            {
                IMILPalette *pMilPalette = static_cast<IMILPalette *>(pSrcPalette);
                hr = pMilPalette->GetColorCount(&palette.Count);
                if (FAILED(hr))
                    DoStackCapture(hr, 662);
                // At least 256 (the original's min/max mix-up; the entries past the palette stay zero).
                if (palette.Count <= 256)
                    palette.Count = 256;
                if (SUCCEEDED(hr))
                {
                    hr = pMilPalette->GetColors(palette.Count, palette.Entries, &cActual);
                    if (FAILED(hr))
                        DoStackCapture(hr, 668);
                }
            }
            pSrcPalette->Release();
        }
    }

    WICRect rc = { 0, 0, 0, 0 };
    if (SUCCEEDED(hr))
    {
        hr = pSource->GetSize(reinterpret_cast<UINT *>(&rc.Width), reinterpret_cast<UINT *>(&rc.Height));
        if (FAILED(hr))
            DoStackCapture(hr, 678);
    }
    {
        CUnknownNoRefWrapper<CSourceBitmap> bitmap;
        if (SUCCEEDED(hr))
        {
            hr = bitmap.HrInit(pSource);
            if (FAILED(hr))
                DoStackCapture(hr, 687);
        }
        IMILBitmapLock *pLock = nullptr;
        if (SUCCEEDED(hr))
        {
            hr = bitmap.GetIMILBitmap()->Lock(&rc, MilBitmapLock_Read, &pLock);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 698);
            }
            else
            {
                hr = InitializeWithMedianCut(pLock, reinterpret_cast<const ColorPalette *>(&palette), cCount);
                if (FAILED(hr))
                {
                    DoStackCapture(hr, 707);
                }
                else
                {
                    m_type = (MilBitmapPaletteType::Enum)0;
                    if (fAddTransparent)
                        m_rgColors[m_cColors++] = 0;
                }
            }
            if (pLock)
                pLock->Release();
        }
    }
    Leave();
    return hr;
}

// 0x7FF4E163918 CPalette::InitializeFromBitmap
// Through the source's IMILBitmapSource, or a CMILBitmapSourceFromWic over it.
HRESULT CPalette::InitializeFromBitmap(IWICBitmapSource *pSource, UINT cCount, BOOL fAddTransparent)
{
    HRESULT hr;
    UINT line;
    IMILBitmapSource *pMilSource = nullptr;
    IWICFormatConverter *pConverter = nullptr;
    Enter();
    if (!pSource)
    {
        hr = E_INVALIDARG;
        line = 573;
        goto Fail;
    }
    {
        WICPixelFormatGUID format;
        hr = pSource->GetPixelFormat(&format);
        if (FAILED(hr))
        {
            line = 575;
            goto Fail;
        }
        if (format != GUID_WICPixelFormat24bppBGR && pfCreateWICFormatConverter)
        {
            hr = pfCreateWICFormatConverter(&pConverter);
            if (FAILED(hr))
            {
                line = 579;
                goto Fail;
            }
            hr = pConverter->Initialize(pSource, GUID_WICPixelFormat24bppBGR, WICBitmapDitherTypeNone, nullptr, 0.0,
                                        WICBitmapPaletteTypeCustom);
            if (FAILED(hr))
            {
                line = 581;
                goto Fail;
            }
            pSource = pConverter;
        }
    }
    if (FAILED(pSource->QueryInterface(IID_IMILBitmapSource, (void **)&pMilSource)))
    {
        CMILBitmapSourceFromWic *pWrapper = HeapNew<CMILBitmapSourceFromWic>(pSource);
        if (!pWrapper)
        {
            hr = E_OUTOFMEMORY;
            line = 590;
            goto Fail;
        }
        pWrapper->AddRef();
        pMilSource = static_cast<IMILBitmapSource *>(pWrapper);
    }
    hr = static_cast<IMILPalette *>(this)->InitializeFromBitmap(pMilSource, cCount, fAddTransparent);
    if (SUCCEEDED(hr))
        goto Cleanup;
    line = 595;

Fail:
    DoStackCapture(hr, line);
Cleanup:
    if (pMilSource)
    {
        pMilSource->Release();
        pMilSource = nullptr;
    }
    if (pConverter)
    {
        pConverter->Release();
        pConverter = nullptr;
    }
    Leave();
    return hr;
}

// 0x7FF4E163F24 CPalette::InitializeFromPalette
HRESULT CPalette::InitializeFromPalette(IMILPalette *pPalette)
{
    Enter();
    if (!pPalette)
    {
        Leave();
        return E_INVALIDARG;
    }
    UINT cColors = 0, cActual = 0;
    MilBitmapPaletteType::Enum type;
    HRESULT hr = pPalette->GetColorCount(&cColors);
    UINT line;
    if (FAILED(hr))
    {
        line = 774;
    }
    else
    {
        hr = pPalette->GetType(&type);
        if (FAILED(hr))
        {
            line = 780;
        }
        else
        {
            hr = pPalette->GetColors(cColors, m_rgColors, &cActual);
            if (SUCCEEDED(hr))
            {
                m_cColors = cColors;
                m_type = type;
                Leave();
                return hr;
            }
            line = 785;
        }
    }
    DoStackCapture(hr, line);
    Leave();
    return hr;
}

// 0x7FF4E163E60 CPalette::InitializeFromPalette
HRESULT CPalette::InitializeFromPalette(IWICPalette *pPalette)
{
    HRESULT hr;
    UINT line;
    IMILPalette *pMilPalette = nullptr;
    Enter();
    if (!pPalette)
    {
        hr = E_INVALIDARG;
        line = 752;
    }
    else
    {
        hr = pPalette->QueryInterface(IID_IMILPalette, (void **)&pMilPalette);
        if (FAILED(hr))
        {
            line = 754;
        }
        else
        {
            hr = static_cast<IMILPalette *>(this)->InitializeFromPalette(pMilPalette);
            if (SUCCEEDED(hr))
                goto Cleanup;
            line = 755;
        }
    }
    DoStackCapture(hr, line);
Cleanup:
    if (pMilPalette)
    {
        pMilPalette->Release();
        pMilPalette = nullptr;
    }
    Leave();
    return hr;
}

// 0x7FF4E164098 CPalette::GetType
HRESULT CPalette::GetType(MilBitmapPaletteType::Enum *pType)
{
    HRESULT hr = E_INVALIDARG;
    Enter();
    if (pType)
    {
        hr = S_OK;
        *pType = m_type;
    }
    Leave();
    return hr;
}

// 0x7FF4E16400C CPalette::GetType
HRESULT CPalette::GetType(WICBitmapPaletteType *pType)
{
    Enter();
    if (!pType)
    {
        Leave();
        return E_INVALIDARG;
    }
    MilBitmapPaletteType::Enum type;
    HRESULT hr = static_cast<IMILPalette *>(this)->GetType(&type);
    if (SUCCEEDED(hr))
    {
        hr = S_OK;
        *pType = (WICBitmapPaletteType)type;
    }
    Leave();
    return hr;
}

// 0x7FF4E16410C CPalette::GetColorCount
// 0x7FF4E164534 [thunk]:CPalette::GetColorCount`adjustor{8}'
HRESULT CPalette::GetColorCount(UINT *pcCount)
{
    HRESULT hr = E_INVALIDARG;
    Enter();
    if (pcCount)
    {
        hr = S_OK;
        *pcCount = m_cColors;
    }
    Leave();
    return hr;
}

// 0x7FF4E164180 CPalette::GetColors
// 0x7FF4E164514 [thunk]:CPalette::GetColors`adjustor{8}'
HRESULT CPalette::GetColors(UINT cCount, UINT *pColors, UINT *pcActual)
{
    HRESULT hr = E_INVALIDARG;
    Enter();
    if (pColors && pcActual)
    {
        UINT n = m_cColors;
        if (cCount < n)
            n = cCount;
        if (n <= cCount)
        {
            memcpy(pColors, m_rgColors, 4 * (SIZE_T)n);
            *pcActual = n;
            hr = S_OK;
        }
    }
    Leave();
    return hr;
}

// 0x7FF4E16435C CPalette::IsGrayscale
// Opaque entries with R == G == B only (an empty palette counts as gray).
BOOL CPalette::IsGrayscale()
{
    for (UINT i = 0; i < m_cColors; ++i)
    {
        const BYTE *p = reinterpret_cast<const BYTE *>(&m_rgColors[i]);
        if (p[3] != 0xFF || p[2] != p[1] || p[2] != p[0])
            return FALSE;
    }
    return TRUE;
}

// 0x7FF4E164420 CPalette::IsBlackWhite
// Always FALSE: the original returns 0 on its success path too (it only looks at the first entry). Kept.
BOOL CPalette::IsBlackWhite()
{
    return FALSE;
}

// 0x7FF4E1644D0 CPalette::HasAlpha
BOOL CPalette::HasAlpha()
{
    for (UINT i = 0; i < m_cColors; ++i)
    {
        if ((m_rgColors[i] >> 24) != 0xFF)
            return TRUE;
    }
    return FALSE;
}

// 0x7FF4E1642D8 CPalette::IsGrayscale
// 0x7FF4E1645A4 [thunk]:CPalette::IsGrayscale`adjustor{8}'
HRESULT CPalette::IsGrayscale(BOOL *pfIsGrayscale)
{
    HRESULT hr = S_OK;
    Enter();
    if (pfIsGrayscale)
    {
        *pfIsGrayscale = IsGrayscale();
    }
    else
    {
        hr = E_INVALIDARG;
        DoStackCapture(hr, 943);
    }
    Leave();
    return hr;
}

// 0x7FF4E16439C CPalette::IsBlackWhite
// 0x7FF4E1645B4 [thunk]:CPalette::IsBlackWhite`adjustor{8}'
HRESULT CPalette::IsBlackWhite(BOOL *pfIsBlackWhite)
{
    HRESULT hr = S_OK;
    Enter();
    if (pfIsBlackWhite)
    {
        *pfIsBlackWhite = IsBlackWhite();
    }
    else
    {
        hr = E_INVALIDARG;
        DoStackCapture(hr, 976);
    }
    Leave();
    return hr;
}

// 0x7FF4E16444C CPalette::HasAlpha
HRESULT CPalette::HasAlpha(BOOL *pfHasAlpha)
{
    HRESULT hr = S_OK;
    Enter();
    if (pfHasAlpha)
    {
        *pfHasAlpha = HasAlpha();
    }
    else
    {
        hr = E_INVALIDARG;
        DoStackCapture(hr, 1012);
    }
    Leave();
    return hr;
}
