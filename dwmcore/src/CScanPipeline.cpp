// docs/CScanPipeline.md, docs/ScanPipelineBuilder.md

#include "CScanPipeline.h"
#include "CHalftone.h"
#include "Instrumentation.h"

// 0x7FF4E10E0F8 CScanPipeline::CScanPipeline
CScanPipeline::CScanPipeline()
    : m_items(m_rgInlineItems, 10), m_destRefs(m_rgInlineDestRefs, 3), m_srcRefs(m_rgInlineSrcRefs, 2)
{
    m_rgpBuffers[0] = nullptr;
    m_pHalftone = nullptr;
    m_pClonedPalette = nullptr;
}

// 0x7FF4E10D5F8 CScanPipeline::~CScanPipeline
// 0x7FF4E169378 CScanPipeline::`scalar deleting destructor'
CScanPipeline::~CScanPipeline()
{
    ReleaseExpensiveResources();
    GpFree(m_rgpBuffers[0]);
    m_rgpBuffers[0] = nullptr;
}

// 0x7FF4E10D650 CScanPipeline::ReleaseExpensiveResources
void CScanPipeline::ReleaseExpensiveResources()
{
    if (m_pHalftone)
    {
        CHalftone *pHalftone = m_pHalftone;
        pHalftone->~CHalftone();
        WPF::g_pProcessHeap->Free(pHalftone);
        m_pHalftone = nullptr;
    }
    if (m_pClonedPalette)
    {
        GpFree(m_pClonedPalette);
        m_pClonedPalette = nullptr;
    }
    OnReleaseExpensiveResources();
}

// 0x7FF4E10D890 CScanPipeline::ResetPipeline
void CScanPipeline::ResetPipeline()
{
    m_items.m_cCount = 0;
    m_items.ShrinkToSize(sizeof(PipelineItem));
    m_destRefs.m_cCount = 0;
    m_destRefs.ShrinkToSize(sizeof(INT64));
    m_srcRefs.m_cCount = 0;
    m_srcRefs.ShrinkToSize(sizeof(INT64));
    OnReleaseExpensiveResources();
}

// 0x7FF4E10D3C0 CScanPipeline::ConvertOffsetToPipelinePointer
void **CScanPipeline::ConvertOffsetToPipelinePointer(INT64 offset)
{
    return reinterpret_cast<void **>(offset + reinterpret_cast<INT64>(m_items.m_pData));
}

// 0x7FF4E10D880 CScanPipeline::ConvertPipelinePointerToOffset
INT64 CScanPipeline::ConvertPipelinePointerToOffset(const void **ppv)
{
    return reinterpret_cast<INT64>(ppv) - reinterpret_cast<INT64>(m_items.m_pData);
}

// 0x7FF4E10D350 CScanPipeline::UpdatePipelinePointers
// The source references are only written when pvSrc is given.
void CScanPipeline::UpdatePipelinePointers(void *pvDst, const void *pvSrc)
{
    const INT64 *pOffset = static_cast<const INT64 *>(m_destRefs.m_pData);
    for (UINT i = m_destRefs.m_cCount; i; --i)
        *ConvertOffsetToPipelinePointer(*pOffset++) = pvDst;
    if (pvSrc)
    {
        pOffset = static_cast<const INT64 *>(m_srcRefs.m_pData);
        for (UINT i = m_srcRefs.m_cCount; i; --i)
            *ConvertOffsetToPipelinePointer(*pOffset++) = const_cast<void *>(pvSrc);
    }
}

// 0x7FF4E10D2E4 CScanPipeline::Run
// Converts one row of width pixels starting at (x, y) (the dither phase).
void CScanPipeline::Run(void *pvDst, const void *pvSrc, UINT width, int x, int y)
{
    if (!width)
        return;
    m_params.width = width;
    m_params.x = x;
    m_params.y = y;
    UpdatePipelinePointers(pvDst, pvSrc);
    PipelineItem *pItem = static_cast<PipelineItem *>(m_items.m_pData);
    for (UINT i = m_items.m_cCount; i; --i, ++pItem)
        pItem->pfnOp(&m_params, &pItem->params);
}

// Allocates the three intermediate rows (16 bytes per pixel each).
static HRESULT AllocateIntermediateBuffers(void **rgpBuffers, UINT width)
{
    GpFree(rgpBuffers[0]);
    rgpBuffers[0] = nullptr;
    HRESULT hr = WPF::HrMalloc(0, 0x30, width, &rgpBuffers[0]);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 92);
        return hr;
    }
    for (int i = 1; i < 3; ++i)
        rgpBuffers[i] = static_cast<BYTE *>(rgpBuffers[i - 1]) + 16 * (SIZE_T)width;
    return hr;
}

// 0x7FF4E10E18C CScanPipeline::InitializeForFormatConversion
HRESULT CScanPipeline::InitializeForFormatConversion(DXGI_FORMAT dstFormat, DXGI_FORMAT srcFormat, UINT width,
                                                     BYTE unused)
{
    UNREFERENCED_PARAMETER(unused);
    ResetPipeline();
    BOOL fSrcOpaque = !HasAlphaChannel(srcFormat);
    HRESULT hr = AllocateIntermediateBuffers(m_rgpBuffers, width);
    UINT line;
    if (FAILED(hr))
    {
        line = 83;
        goto Fail;
    }
    {
        ScanPipelineBuilder builder(this, m_rgpBuffers, (ScanPipelineBuilder::BuilderMode)0);
        m_params.fDither = 0;
        hr = builder.Append_Convert_NonHalftoned(dstFormat, srcFormat, fSrcOpaque, (ScanPipelineBuilder::Subpipe)0);
        if (FAILED(hr))
        {
            line = 99;
            goto Fail;
        }
        if (!builder.m_pPipeline->m_items.m_cCount)
        {
            hr = builder.AddOp_Binary(GetOp_Copy(srcFormat), nullptr, (ScanPipelineBuilder::Subpipe)0);
            if (FAILED(hr))
            {
                line = 110;
                goto Fail;
            }
        }
        hr = builder.End();
        if (FAILED(hr))
        {
            line = 113;
            goto Fail;
        }
    }
    return hr;

Fail:
    DoStackCapture(hr, line);
    ReleaseExpensiveResources();
    return hr;
}

// 0x7FF4E1693B8 CScanPipeline::InitializeForFormatConversion
// Indexed sources are expanded to 32bppBGRA through their palette (grown to the format's size); indexed and low-bit
// gray destinations go through 32bppBGRA, (gray), the halftoner's operator for the dither type, and the packing of
// the indices.
HRESULT CScanPipeline::InitializeForFormatConversion(MilPixelFormat::Enum dstFormat, MilPixelFormat::Enum srcFormat,
                                                     const ColorPalette *pSrcPalette,
                                                     MilBitmapPaletteType::Enum paletteType,
                                                     MilBitmapDitherType::Enum ditherType, ColorPalette *pDstPalette,
                                                     UINT width, BYTE alphaThreshold)
{
    ResetPipeline();
    CHalftone *pHalftone = nullptr;
    BOOL fSrcOpaque = HasAlphaChannel(srcFormat) == 0;
    HRESULT hr;
    UINT line;
    bool fDstIndexed = (dstFormat > 0 && dstFormat <= 4) || dstFormat == 5 || dstFormat == 6 || dstFormat == 7;
    if (fDstIndexed)
    {
        pHalftone = HeapNew<CHalftone>();
        m_pHalftone = pHalftone;
        if (!pHalftone)
        {
            hr = E_OUTOFMEMORY;
            line = 192;
            goto Fail;
        }
    }

    hr = AllocateIntermediateBuffers(m_rgpBuffers, width);
    if (FAILED(hr))
    {
        line = 197;
        goto Fail;
    }
    {
        ScanPipelineBuilder builder(this, m_rgpBuffers, (ScanPipelineBuilder::BuilderMode)0);
        const ScanPipelineBuilder::Subpipe subpipe = (ScanPipelineBuilder::Subpipe)0;
        MilPixelFormat::Enum src = srcFormat;
        MilPixelFormat::Enum dst = dstFormat;
        const MilPixelFormat::Enum interchange = MilPixelFormat::BGRA32bpp;
        if (srcFormat > 0 && srcFormat <= 4)
        {
            if (!pSrcPalette)
            {
                hr = WINCODEC_ERR_PALETTEUNAVAILABLE;
                line = 216;
                goto Fail;
            }
            UINT cEntries = 1u << GetPixelFormatSize(srcFormat);
            if (pSrcPalette->Count < cEntries)
            {
                pSrcPalette = CloneColorPaletteResize(pSrcPalette, cEntries, 0xFF000000);
                m_pClonedPalette = const_cast<ColorPalette *>(pSrcPalette);
                if (!pSrcPalette)
                {
                    hr = E_OUTOFMEMORY;
                    line = 238;
                    goto Fail;
                }
            }
            m_pSrcPalette = pSrcPalette;
            hr = builder.AddOp_Binary(GetOp_ConvertFormat_ToInterchange(srcFormat),
                                      reinterpret_cast<OpSpecificData *>(&m_pSrcPalette), subpipe);
            if (FAILED(hr))
            {
                line = 253;
                goto Fail;
            }
            src = interchange;
        }
        if (fDstIndexed)
            dst = interchange;

        m_params.fDither = ditherType == 1 && GetPixelFormatSize(dstFormat) == 16;
        hr = builder.Append_Convert_NonHalftoned(dst, src, fSrcOpaque, subpipe);
        if (FAILED(hr))
        {
            line = 293;
            goto Fail;
        }

        if (dstFormat != dst)
        {
            if (dstFormat == 5 || dstFormat == 6 || dstFormat == 7)
            {
                hr = builder.Append_Convert_BGRA32bpp_Grayscale(subpipe);
                if (FAILED(hr))
                {
                    line = 323;
                    goto Fail;
                }
            }
            hr = pHalftone->Initialize(paletteType, ditherType, alphaThreshold, pDstPalette);
            if (FAILED(hr))
            {
                line = 333;
                goto Fail;
            }
            if (ditherType == 8)
            {
                hr = pHalftone->InitErrorDiffusionBuffers(width);
                if (FAILED(hr))
                {
                    line = 339;
                    goto Fail;
                }
            }
            hr = pHalftone->HrCheckFormat(dstFormat);
            if (FAILED(hr))
            {
                line = 344;
                goto Fail;
            }

            ScanOpFunc pfnDither;
            switch (ditherType)
            {
            case 0:
                pfnDither = NearestColor;
                line = 353;
                break;
            case 1:
            case 4:
            case 6:
                pfnDither = StandardDither;
                line = 359;
                break;
            case 2:
            case 5:
            case 7:
                pfnDither = StandardDither8x8;
                line = 365;
                break;
            case 3:
                pfnDither = Ordered16Dither;
                line = 369;
                break;
            default:
                pfnDither = ErrorDiffusion;
                line = 373;
                break;
            }
            hr = builder.AddOp_Binary(pfnDither, reinterpret_cast<OpSpecificData *>(pHalftone), subpipe);
            if (FAILED(hr))
                goto Fail;

            ScanOpFunc pfnPack = nullptr;
            switch (dstFormat)
            {
            case 1:
            case 5:
                pfnPack = Quantize_8_1;
                line = 405;
                break;
            case 2:
            case 6:
                pfnPack = Quantize_8_2;
                line = 400;
                break;
            case 4:
                break;
            default:
                pfnPack = Quantize_8_4;
                line = 395;
                break;
            }
            if (pfnPack)
            {
                hr = builder.AddOp_Binary(pfnPack, nullptr, subpipe);
                if (FAILED(hr))
                    goto Fail;
            }
        }

        if (!builder.m_pPipeline->m_items.m_cCount)
        {
            hr = builder.AddOp_Binary(GetOp_Copy(srcFormat), nullptr, subpipe);
            if (FAILED(hr))
            {
                line = 422;
                goto Fail;
            }
        }
        hr = builder.End();
        if (FAILED(hr))
        {
            line = 425;
            goto Fail;
        }
    }
    return hr;

Fail:
    DoStackCapture(hr, line);
    ReleaseExpensiveResources();
    return hr;
}

// ---- ScanPipelineBuilder ---------------------------------------------------------------------------------------------

// 0x7FF4E10D8EC ScanPipelineBuilder::ScanPipelineBuilder
ScanPipelineBuilder::ScanPipelineBuilder(CScanPipeline *pPipeline, void **rgpBuffers, BuilderMode mode)
{
    UNREFERENCED_PARAMETER(mode);
    m_pPipeline = pPipeline;
    m_cOps = 0;
    m_rgpBuffers = rgpBuffers;
    m_rgfFree[0] = 1;
    m_rgfFree[1] = 1;
    m_rgfFree[2] = 1;
    m_rgfFree[3] = 0;
    m_current = BufferLocation_Source;
    m_reserved1C = 0;
    m_opId = 0;
    m_reserved24 = 0;
}

// 0x7FF4E10D978 ScanPipelineBuilder::AddOperation
HRESULT ScanPipelineBuilder::AddOperation(ScanOpFunc pfnOp, OpSpecificData *pData, UINT opId, PipelineItem **ppItem)
{
    HRESULT hr = m_pPipeline->m_items.AddMultiple(sizeof(PipelineItem), 1, reinterpret_cast<void **>(ppItem));
    if (FAILED(hr))
    {
        DoStackCapture(hr, 1023);
        return hr;
    }
    PipelineItem *pItem = *ppItem;
    pItem->pfnOp = pfnOp;
    pItem->params.pData = pData;
    pItem->opId = opId;
    return hr;
}

// 0x7FF4E10DBC0 ScanPipelineBuilder::AddBufferReference (a thunk to the const form)
HRESULT ScanPipelineBuilder::AddBufferReference(void **ppv, BufferLocation location)
{
    return AddBufferReference(const_cast<const void **>(ppv), location);
}

// 0x7FF4E10DBC8 ScanPipelineBuilder::AddBufferReference
// An intermediate buffer is stored as its address; the destination and source rows are recorded (as offsets into the
// item array) for Run to fill in.
HRESULT ScanPipelineBuilder::AddBufferReference(const void **ppv, BufferLocation location)
{
    if ((UINT)(location - BufferLocation_Intermediate0) <= 2)
    {
        *ppv = m_rgpBuffers[location - BufferLocation_Intermediate0];
        return S_OK;
    }
    *ppv = nullptr;
    INT64 offset = m_pPipeline->ConvertPipelinePointerToOffset(ppv);
    DynArrayImpl<0> *pRefs;
    if (location == BufferLocation_Destination)
        pRefs = &m_pPipeline->m_destRefs;
    else if (location == BufferLocation_Source)
        pRefs = &m_pPipeline->m_srcRefs;
    else
        return MILERR_INTERNALERROR;

    UINT count = pRefs->m_cCount;
    if (count + 1 < count)
    {
        HRESULT hr = HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
        DoStackCapture(hr, 176);
        return hr;
    }
    if (count + 1 > pRefs->m_cCapacity)
    {
        HRESULT hr = pRefs->AddMultipleAndSet(sizeof(INT64), 1, &offset);
        if (FAILED(hr))
            DoStackCapture(hr, 187);
        return hr;
    }
    static_cast<INT64 *>(pRefs->m_pData)[pRefs->m_cCount] = offset;
    pRefs->m_cCount = count + 1;
    return S_OK;
}

// 0x7FF4E10D944 ScanPipelineBuilder::GetFreeIntermediateBuffer
// The first free intermediate buffer (marked used). With none free it answers location 6, which nothing maps.
ScanPipelineBuilder::BufferLocation ScanPipelineBuilder::GetFreeIntermediateBuffer()
{
    UINT i = 0;
    while (i < 3 && !m_rgfFree[i])
        ++i;
    m_rgfFree[i] = 0;
    return (BufferLocation)(i + BufferLocation_Intermediate0);
}

// 0x7FF4E10E4E0 ScanPipelineBuilder::ReleaseBuffer
void ScanPipelineBuilder::ReleaseBuffer(BufferLocation location)
{
    if ((UINT)(location - BufferLocation_Intermediate0) <= 2)
        m_rgfFree[location - BufferLocation_Intermediate0] = 1;
}

// 0x7FF4E10E4B4 ScanPipelineBuilder::PingPongBuffer
// The next operation writes a free buffer; the one just read becomes free.
void ScanPipelineBuilder::PingPongBuffer(Subpipe subpipe)
{
    UNREFERENCED_PARAMETER(subpipe);
    BufferLocation next = GetFreeIntermediateBuffer();
    ReleaseBuffer(m_current);
    m_current = next;
    ++m_cOps;
    m_opId = m_cOps;
}

// 0x7FF4E10DB20 ScanPipelineBuilder::AddOp_Binary
// An operator from the current buffer to a fresh one. A NULL operator (an unsupported conversion) fails.
HRESULT ScanPipelineBuilder::AddOp_Binary(ScanOpFunc pfnOp, OpSpecificData *pData, Subpipe subpipe)
{
    UNREFERENCED_PARAMETER(subpipe);
    HRESULT hr;
    UINT line;
    PipelineItem *pItem;
    if (!pfnOp)
    {
        hr = WINCODEC_ERR_UNSUPPORTEDOPERATION;
        line = 233;
        goto Fail;
    }
    hr = AddOperation(pfnOp, pData, m_opId, &pItem);
    if (FAILED(hr))
    {
        line = 237;
        goto Fail;
    }
    pItem->params.pvReserved = nullptr;
    hr = AddBufferReference(&pItem->params.pvSrc, m_current);
    if (FAILED(hr))
    {
        line = 241;
        goto Fail;
    }
    PingPongBuffer((Subpipe)0);
    pItem->opId = m_opId;
    hr = AddBufferReference(&pItem->params.pvDest, m_current);
    if (FAILED(hr))
    {
        line = 245;
        goto Fail;
    }
    return hr;

Fail:
    DoStackCapture(hr, line);
    return hr;
}

// 0x7FF4E10D924 ScanPipelineBuilder::Append_Convert_Interchange
// Between the DXGI interchange formats 128bppABGR float (2), 64bppARGB (11) and 32bppBGRA (87).
HRESULT ScanPipelineBuilder::Append_Convert_Interchange(DXGI_FORMAT dstFormat, DXGI_FORMAT srcFormat, Subpipe subpipe)
{
    if (srcFormat == dstFormat)
        return S_OK;
    ScanOpFunc pfn = nullptr;
    UINT line = 0, lineFail = 0;
    switch (srcFormat)
    {
    case DXGI_FORMAT_R32G32B32A32_FLOAT:
        if (dstFormat == DXGI_FORMAT_R16G16B16A16_UNORM)
            pfn = GammaConvert_128bppABGR_64bppARGB, line = 411;
        else if (dstFormat == DXGI_FORMAT_B8G8R8A8_UNORM)
            pfn = GammaConvert_128bppABGR_32bppARGB, line = 405;
        else
            lineFail = 416;
        break;
    case DXGI_FORMAT_R16G16B16A16_UNORM:
        if (dstFormat == DXGI_FORMAT_R32G32B32A32_FLOAT)
            pfn = GammaConvert_64bppARGB_128bppABGR, line = 389;
        else if (dstFormat == DXGI_FORMAT_B8G8R8A8_UNORM)
            pfn = Convert_64bppABGR_32bppARGB, line = 383;
        else
            lineFail = 394;
        break;
    case DXGI_FORMAT_B8G8R8A8_UNORM:
        if (dstFormat == DXGI_FORMAT_R32G32B32A32_FLOAT)
            pfn = GammaConvert_32bppARGB_128bppABGR, line = 367;
        else if (dstFormat == DXGI_FORMAT_R16G16B16A16_UNORM)
            pfn = Convert_32bppARGB_64bppABGR, line = 361;
        else
            lineFail = 372;
        break;
    default:
        return S_OK;
    }
    if (!pfn)
    {
        DoStackCapture(MILERR_INTERNALERROR, lineFail);
        return MILERR_INTERNALERROR;
    }
    HRESULT hr = AddOp_Binary(pfn, nullptr, subpipe);
    if (FAILED(hr))
        DoStackCapture(hr, line);
    return hr;
}

// 0x7FF4E1698C0 ScanPipelineBuilder::Append_Convert_Interchange
// Between the MIL interchange formats 32bppBGRA (15), 64bppRGBA (22) and 128bppRGBAFloat (25).
HRESULT ScanPipelineBuilder::Append_Convert_Interchange(MilPixelFormat::Enum dstFormat, MilPixelFormat::Enum srcFormat,
                                                        Subpipe subpipe)
{
    if (srcFormat == dstFormat)
        return S_OK;
    ScanOpFunc pfn = nullptr;
    UINT line = 0, lineFail = 0;
    switch (srcFormat)
    {
    case MilPixelFormat::BGRA32bpp:
        if (dstFormat == MilPixelFormat::RGBA64bpp)
            pfn = Convert_32bppARGB_64bppARGB, line = 456;
        else if (dstFormat == MilPixelFormat::RGBA128bppFloat)
            pfn = GammaConvert_32bppARGB_128bppABGR, line = 460;
        else
            lineFail = 465;
        break;
    case MilPixelFormat::RGBA64bpp:
        if (dstFormat == MilPixelFormat::BGRA32bpp)
            pfn = Convert_64bppARGB_32bppARGB, line = 474;
        else if (dstFormat == MilPixelFormat::RGBA128bppFloat)
            pfn = GammaConvert_64bppARGB_128bppABGR, line = 484;
        else
            lineFail = 489;
        break;
    case MilPixelFormat::RGBA128bppFloat:
        if (dstFormat == MilPixelFormat::BGRA32bpp)
            pfn = GammaConvert_128bppABGR_32bppARGB, line = 498;
        else if (dstFormat == MilPixelFormat::RGBA64bpp)
            pfn = GammaConvert_128bppABGR_64bppARGB, line = 508;
        else
            lineFail = 514;
        break;
    default:
        return S_OK;
    }
    if (!pfn)
    {
        DoStackCapture(MILERR_INTERNALERROR, lineFail);
        return MILERR_INTERNALERROR;
    }
    HRESULT hr = AddOp_Binary(pfn, nullptr, subpipe);
    if (FAILED(hr))
        DoStackCapture(hr, line);
    return hr;
}

// 0x7FF4E10DF40 ScanPipelineBuilder::Append_Convert_NonHalftoned
// source -> its interchange format -> the destination's interchange format -> destination, skipping the identity
// steps. The third argument is ignored by the DXGI form.
HRESULT ScanPipelineBuilder::Append_Convert_NonHalftoned(DXGI_FORMAT dstFormat, DXGI_FORMAT srcFormat,
                                                         int fSkipAlphaOps, Subpipe subpipe)
{
    UNREFERENCED_PARAMETER(fSkipAlphaOps);
    UNREFERENCED_PARAMETER(subpipe);
    if (dstFormat == srcFormat)
        return S_OK;
    DXGI_FORMAT dstInterchange = GetNearestInterchangeFormat(dstFormat);
    DXGI_FORMAT srcInterchange = GetNearestInterchangeFormat(srcFormat);
    HRESULT hr;
    if (srcFormat != srcInterchange)
    {
        hr = AddOp_Binary(GetOp_ConvertFormat_ToInterchange(srcFormat), nullptr, (Subpipe)0);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 588);
            return hr;
        }
    }
    hr = Append_Convert_Interchange(dstInterchange, srcInterchange, (Subpipe)0);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 596);
        return hr;
    }
    if (dstFormat != dstInterchange && !IsNoAlphaFormOf(dstFormat, dstInterchange))
    {
        hr = AddOp_Binary(GetOp_ConvertFormat_InterchangeToNonHalftoned(dstFormat), nullptr, (Subpipe)0);
        if (FAILED(hr))
            DoStackCapture(hr, 614);
    }
    return hr;
}

// 0x7FF4E169A30 ScanPipelineBuilder::Append_Convert_NonHalftoned
// With fSkipAlphaOps (an opaque source), premultiplying and unpremultiplying are identities and left out, and so is
// setting the alpha of a 32bppBGR source for a destination without alpha.
HRESULT ScanPipelineBuilder::Append_Convert_NonHalftoned(MilPixelFormat::Enum dstFormat,
                                                         MilPixelFormat::Enum srcFormat, int fSkipAlphaOps,
                                                         Subpipe subpipe)
{
    UNREFERENCED_PARAMETER(subpipe);
    if (srcFormat == dstFormat)
        return S_OK;
    MilPixelFormat::Enum dstInterchange = GetNearestInterchangeFormat(dstFormat);
    MilPixelFormat::Enum srcInterchange = GetNearestInterchangeFormat(srcFormat);
    BOOL fDstAlpha = HasAlphaChannel(dstFormat);
    HRESULT hr = S_OK;
    if (srcFormat != srcInterchange && (!fSkipAlphaOps || !IsPremultipliedFormOf(srcFormat, srcInterchange)) &&
        (fDstAlpha || srcFormat != MilPixelFormat::BGR32bpp))
    {
        hr = AddOp_Binary(GetOp_ConvertFormat_ToInterchange(srcFormat), nullptr, (Subpipe)0);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 692);
            return hr;
        }
    }
    hr = Append_Convert_Interchange(dstInterchange, srcInterchange, (Subpipe)0);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 699);
        return hr;
    }
    if (dstInterchange != dstFormat && (!fSkipAlphaOps || !IsPremultipliedFormOf(dstFormat, dstInterchange)) &&
        !IsNoAlphaFormOf(dstFormat, dstInterchange))
    {
        hr = AddOp_Binary(GetOp_ConvertFormat_InterchangeToNonHalftoned(dstFormat), nullptr, (Subpipe)0);
        if (FAILED(hr))
            DoStackCapture(hr, 721);
    }
    return hr;
}

// 0x7FF4E169A18 ScanPipelineBuilder::Append_Convert_BGRA32bpp_Grayscale
HRESULT ScanPipelineBuilder::Append_Convert_BGRA32bpp_Grayscale(Subpipe subpipe)
{
    return AddOp_Binary(Convert_32bppARGB_Grayscale, nullptr, subpipe);
}

// 0x7FF4E10E300 ScanPipelineBuilder::ConvertDestBufferReferences
// The operands that receive the last operation's output receive the destination row instead.
HRESULT ScanPipelineBuilder::ConvertDestBufferReferences()
{
    HRESULT hr = S_OK;
    UINT lastOp = m_cOps;
    if (!lastOp)
        return hr;
    PipelineItem *pItem = static_cast<PipelineItem *>(m_pPipeline->m_items.m_pData);
    for (UINT i = m_pPipeline->m_items.m_cCount; i; --i, ++pItem)
    {
        if (pItem->opId == lastOp)
        {
            hr = AddBufferReference(&pItem->params.pvDest, BufferLocation_Destination);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 906);
                return hr;
            }
        }
    }
    return hr;
}

// 0x7FF4E10E2DC ScanPipelineBuilder::End
HRESULT ScanPipelineBuilder::End()
{
    HRESULT hr = ConvertDestBufferReferences();
    if (FAILED(hr))
        DoStackCapture(hr, 161);
    return hr;
}
