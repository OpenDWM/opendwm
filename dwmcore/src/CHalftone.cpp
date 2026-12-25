// docs/CHalftone.md, and the halftoner's operators (Globals.md 4.5): StandardDither, StandardDither8x8,
// Ordered16Dither, NearestColor, ErrorDiffusion.

#include "CHalftone.h"
#include "Instrumentation.h"
#include "WPF.h"

#include "ImagingTables.inc"

namespace
{
    template <int N>
    struct DitherPatternN
    {
        UINT header[4];
        BYTE matrix[N];
    };

    // 0x7FF4E1816A8..0x7FF4E181900
    const DitherPatternN<1> c_patternSolid = { { DITHERPATTERN_SOLID_HEADER_DATA }, { DITHERPATTERN_SOLID_MATRIX_DATA } };
    const DitherPatternN<16> c_patternOrdered4x4 = { { DITHERPATTERN_ORDERED4X4_HEADER_DATA },
                                                     { DITHERPATTERN_ORDERED4X4_MATRIX_DATA } };
    const DitherPatternN<64> c_patternOrdered8x8 = { { DITHERPATTERN_ORDERED8X8_HEADER_DATA },
                                                     { DITHERPATTERN_ORDERED8X8_MATRIX_DATA } };
    const DitherPatternN<256> c_patternOrdered16x16 = { { DITHERPATTERN_ORDERED16X16_HEADER_DATA },
                                                        { DITHERPATTERN_ORDERED16X16_MATRIX_DATA } };
    const DitherPatternN<16> c_patternSpiral4x4 = { { DITHERPATTERN_SPIRAL4X4_HEADER_DATA },
                                                    { DITHERPATTERN_SPIRAL4X4_MATRIX_DATA } };
    const DitherPatternN<64> c_patternSpiral8x8 = { { DITHERPATTERN_SPIRAL8X8_HEADER_DATA },
                                                    { DITHERPATTERN_SPIRAL8X8_MATRIX_DATA } };
    const DitherPatternN<16> c_patternDualSpiral4x4 = { { DITHERPATTERN_DUALSPIRAL4X4_HEADER_DATA },
                                                        { DITHERPATTERN_DUALSPIRAL4X4_MATRIX_DATA } };
    const DitherPatternN<64> c_patternDualSpiral8x8 = { { DITHERPATTERN_DUALSPIRAL8X8_HEADER_DATA },
                                                        { DITHERPATTERN_DUALSPIRAL8X8_MATRIX_DATA } };

    // 0x7FF4E181660, by MilBitmapDitherType (8, error diffusion, has no matrix).
    const DITHERPATTERN *const c_rgDitherPatterns[9] = {
        reinterpret_cast<const DITHERPATTERN *>(&c_patternSolid),
        reinterpret_cast<const DITHERPATTERN *>(&c_patternOrdered4x4),
        reinterpret_cast<const DITHERPATTERN *>(&c_patternOrdered8x8),
        reinterpret_cast<const DITHERPATTERN *>(&c_patternOrdered16x16),
        reinterpret_cast<const DITHERPATTERN *>(&c_patternSpiral4x4),
        reinterpret_cast<const DITHERPATTERN *>(&c_patternSpiral8x8),
        reinterpret_cast<const DITHERPATTERN *>(&c_patternDualSpiral4x4),
        reinterpret_cast<const DITHERPATTERN *>(&c_patternDualSpiral8x8),
        nullptr,
    };

    // 0x7FF4E1815C0 rgPaletteAttributes: the cube levels of R, G, B per MilBitmapPaletteType.
    const int c_rgPaletteAttributes[13][3] = { PALETTE_ATTRIBUTES_DATA };

    // 0x7FF4E181980: the 16 VGA colours (the same values as CPalette's copy at 0x7FF4E1819C0).
    const UINT c_rgHalftoneVgaColors[16] = { PALETTE_VGA_COLORS_DATA };
}

// 0x7FF4E166918 PaletteInsertUniqueColors
// Appends the VGA colours not yet in the palette, up to 256 entries. The colour list and counts are ignored in the
// binary (every caller passes the VGA table, 16, 256).
void PaletteInsertUniqueColors(ColorPalette *pPalette, const UINT *pColors, UINT cColors, UINT cMax)
{
    UNREFERENCED_PARAMETER(pColors);
    UNREFERENCED_PARAMETER(cColors);
    UNREFERENCED_PARAMETER(cMax);
    for (UINT i = 0; i < 16; ++i)
    {
        UINT count = pPalette->Count;
        if (count >= 256)
            break;
        UINT j = 0;
        for (; j < count; ++j)
        {
            if (c_rgHalftoneVgaColors[i] == pPalette->Entries[j])
                break;
        }
        if (j == count || !count)
        {
            pPalette->Entries[count] = c_rgHalftoneVgaColors[i];
            ++pPalette->Count;
        }
    }
}

// 0x7FF4E166974 CHalftone::CHalftone
CHalftone::CHalftone()
{
    m_pDitherTable = nullptr;
    m_pErrorCurrent = nullptr;
    m_pErrorNext = nullptr;
    m_pNearestTable = nullptr;
    m_pPalette = nullptr;
    m_levels[0] = m_levels[1] = m_levels[2] = 2;
    m_pFixedPalette = nullptr;
    m_ditherType = (MilBitmapDitherType::Enum)0;
    m_paletteType = (MilBitmapPaletteType::Enum)0;
    m_matrixWidth = 0;
    m_matrixHeight = 0;
    m_matrixRange = 0;
    m_alphaThreshold = 0;
}

// 0x7FF4E1669D8 CHalftone::~CHalftone
CHalftone::~CHalftone()
{
    Cleanup();
}

// 0x7FF4E1669E0 CHalftone::Cleanup
void CHalftone::Cleanup()
{
    if (m_pErrorCurrent)
    {
        GpFree(m_pErrorCurrent);
        m_pErrorCurrent = nullptr;
    }
    if (m_pErrorNext)
    {
        GpFree(m_pErrorNext);
        m_pErrorNext = nullptr;
    }
    if (m_pDitherTable)
    {
        GpFree(m_pDitherTable);
        m_pDitherTable = nullptr;
    }
    if (m_pNearestTable)
    {
        GpFree(m_pNearestTable);
        m_pNearestTable = nullptr;
    }
    if (m_pFixedPalette)
    {
        GpFree(m_pFixedPalette);
        m_pFixedPalette = nullptr;
    }
    m_pPalette = nullptr;
    m_ditherType = (MilBitmapDitherType::Enum)0;
    m_paletteType = (MilBitmapPaletteType::Enum)0;
    m_matrixWidth = 0;
    m_matrixHeight = 0;
    m_matrixRange = 0;
    m_levels[0] = m_levels[1] = m_levels[2] = 2;
}

// 0x7FF4E166AA4 CHalftone::FindNearestColor
// The entry with the least squared ARGB distance; the first of equals, and an exact match ends the search.
BYTE CHalftone::FindNearestColor(const ColorPalette *pPalette, UINT color)
{
    BYTE best = 0;
    int bestDistance = 0x7FFFFFFF;
    for (UINT i = 0; i < pPalette->Count; ++i)
    {
        const BYTE *pEntry = reinterpret_cast<const BYTE *>(&pPalette->Entries[i]);
        int da = (int)(color >> 24) - pEntry[3];
        int dr = (int)((color >> 16) & 0xFF) - pEntry[2];
        int dg = (int)((color >> 8) & 0xFF) - pEntry[1];
        int db = (int)(color & 0xFF) - pEntry[0];
        int distance = da * da + dr * dr + dg * dg + db * db;
        if (distance < bestDistance)
        {
            best = (BYTE)i;
            bestDistance = distance;
            if (!distance)
                break;
        }
    }
    return best;
}

// 0x7FF4E166B58 CHalftone::CalcNearestEntry
BYTE CHalftone::CalcNearestEntry(int r, int g, int b, ColorPalette *pPalette)
{
    return FindNearestColor(pPalette, 0xFF000000 | ((BYTE)r << 16) | ((BYTE)g << 8) | (BYTE)b);
}

// 0x7FF4E166B80 CHalftone::ComputePalettePermutationTable
void CHalftone::ComputePalettePermutationTable(const ColorPalette *pFrom, const ColorPalette *pTo, BYTE *pTable)
{
    for (UINT i = 0; i < pFrom->Count; ++i)
        *pTable++ = FindNearestColor(pTo, pFrom->Entries[i]);
}

// 0x7FF4E166BF0 CHalftone::GetNearestEntry
BYTE CHalftone::GetNearestEntry(int r, int g, int b)
{
    return m_pNearestTable[(UINT64)(((__int64)b >> 4) | ((__int64)g & ~0xFull) | (__int64)(int)(16 * (r & ~0xF)))];
}

// 0x7FF4E166C20 CHalftone::BuildNearestEntryTable
// The nearest entry for every cell of a 16x16x16 cube (cell k stands for the value 17 * k).
BYTE *CHalftone::BuildNearestEntryTable(ColorPalette *pPalette)
{
    if (!pPalette)
        return nullptr;
    BYTE *pTable = static_cast<BYTE *>(GpMalloc(0, 0x1000));
    if (!pTable)
        return nullptr;
    for (int ri = 0, r = 0; r < 4080; ++ri, r += 255)
    {
        for (int gi = 0, g = 0; g < 4080; ++gi, g += 255)
        {
            UINT row = 16 * (gi | 16 * ri);
            UINT bi = 0;
            for (int b = 0; b < 4080; b += 255)
                pTable[row | bi++] = CalcNearestEntry(r / 15, g / 15, b / 15, pPalette);
        }
    }
    return pTable;
}

// 0x7FF4E166D8C CHalftone::AllocPalette
// A 256-entry ColorPalette (the size is fixed in the binary).
HRESULT CHalftone::AllocPalette(ColorPalette **ppPalette, int cEntries)
{
    UNREFERENCED_PARAMETER(cEntries);
    *ppPalette = static_cast<ColorPalette *>(GpMalloc(0, 255 * 4 + 12));
    if (!*ppPalette)
    {
        DoStackCapture(E_OUTOFMEMORY, 408);
        return E_OUTOFMEMORY;
    }
    (*ppPalette)->Flags = 0;
    (*ppPalette)->Count = 256;
    return S_OK;
}

// 0x7FF4E166E2C CHalftone::GetFixedPalette
// The predefined palette of a type, like CPalette::InitializePredefined but with the cube levels truncated (no 0.5) and
// the flags holding type << 8. Types 0 and 1 leave the palette untouched.
void CHalftone::GetFixedPalette(ColorPalette *pPalette, MilBitmapPaletteType::Enum type)
{
    if (type == 1 || type == 0)
        return;
    bool fAddVgaColors = !(type == 8 || type == 9 || type == 10 || type == 11 || type == 12 || type == 2);
    int levelsR = c_rgPaletteAttributes[type][0];
    int levelsG = c_rgPaletteAttributes[type][1];
    int levelsB = c_rgPaletteAttributes[type][2];
    memset(pPalette, 0, 0x408);
    pPalette->Flags = (UINT)type << 8;
    UINT *pEntries = pPalette->Entries;
    switch (type)
    {
    case 2:
        pEntries[1] = 0xFFFFFFFF;
        pPalette->Count = 2;
        pEntries[0] = 0xFF000000;
        break;
    case 10:
        pEntries[3] = 0xFFFFFFFF;
        pPalette->Count = 4;
        pEntries[0] = 0xFF000000;
        pEntries[1] = 0xFF555555;
        pEntries[2] = 0xFFAAAAAA;
        break;
    case 11:
        pEntries[15] = 0xFFFFFFFF;
        pPalette->Count = 16;
        for (UINT i = 0; i < 15; ++i)
            pEntries[i] = 0xFF000000 | (0x111111 * i);
        break;
    case 12:
        pPalette->Count = 256;
        for (UINT i = 0; i < 256; ++i)
            pEntries[i] = 0xFF000000 | (i | ((i | (i << 8)) << 8));
        break;
    default:
        for (int r = 0; r < levelsR; ++r)
        {
            for (int g = 0; g < levelsG; ++g)
            {
                for (int b = 0; b < levelsB; ++b, ++pPalette->Count)
                {
                    BYTE *pEntry = reinterpret_cast<BYTE *>(&pEntries[pPalette->Count]);
                    pEntry[2] = (BYTE)(int)(255.0f / (float)(levelsR - 1) * (float)r);
                    pEntry[1] = (BYTE)(int)(255.0f / (float)(levelsG - 1) * (float)g);
                    pEntry[0] = (BYTE)(int)((float)b * (255.0f / (float)(levelsB - 1)));
                    pEntries[pPalette->Count] |= 0xFF000000;
                }
            }
        }
        if (fAddVgaColors)
            PaletteInsertUniqueColors(pPalette);
        break;
    }
}

// 0x7FF4E1670C8 CHalftone::Initialize
// Sets up the dither for a target palette. The ordered dithers (types 1..7) need a cube palette type (3..9); the
// cube's colours are mapped onto the target through m_rgPermutation, and m_pDitherTable holds, for each matrix cell
// and channel value, the cube index contribution (cube level times stride, plus 1 when the value's fraction beats the
// threshold). Ordered16x16 uses a compact six-table form (Ordered16Dither) instead.
HRESULT CHalftone::Initialize(MilBitmapPaletteType::Enum paletteType, MilBitmapDitherType::Enum ditherType,
                              BYTE alphaThreshold, ColorPalette *pPalette)
{
    Cleanup();
    m_alphaThreshold = alphaThreshold;
    m_pPalette = pPalette;
    if (!pPalette)
        return E_INVALIDARG;
    m_paletteType = paletteType;
    m_ditherType = ditherType;
    if (!paletteType)
        m_paletteType = (MilBitmapPaletteType::Enum)1;
    UINT type = m_paletteType;
    if ((type == 1 || type == 2 || type == 10 || type == 11 || type == 12) && ditherType != 8 && ditherType)
        return E_INVALIDARG;

    const DITHERPATTERN *pPattern = c_rgDitherPatterns[ditherType];
    m_levels[0] = c_rgPaletteAttributes[paletteType][0];
    m_levels[1] = c_rgPaletteAttributes[paletteType][1];
    m_levels[2] = c_rgPaletteAttributes[paletteType][2];
    if (m_paletteType >= 2 && ditherType != 8 && ditherType)
    {
        HRESULT hr = AllocPalette(&m_pFixedPalette);
        if (FAILED(hr))
            return hr;
        GetFixedPalette(m_pFixedPalette, paletteType);
        ComputePalettePermutationTable(m_pFixedPalette, m_pPalette, m_rgPermutation);
    }
    m_transparentIndex = FindNearestColor(m_pPalette, 0);

    if (!pPattern || ditherType == 8 || !ditherType)
        return S_OK;
    int levelsB = m_levels[2];
    if (levelsB < 2)
        return S_OK;
    int levelsG = m_levels[1];
    if (levelsG < 2 || m_levels[0] < 2)
        return S_OK;

    UINT64 cCells64 = (UINT64)pPattern->height * pPattern->width;
    if (cCells64 > 0xFFFFFFFF)
        return HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
    UINT cCells = (UINT)cCells64;
    m_matrixWidth = pPattern->width;
    int strideR = levelsB * levelsG;
    m_matrixHeight = pPattern->height;
    m_matrixRange = pPattern->range;
    const float c_255 = 255.0f, c_Epsilon = 0.001f;

    if (cCells > 64)
    {
        m_pDitherTable = static_cast<BYTE *>(GpMalloc(0, 0x600));
        if (!m_pDitherTable)
        {
            Cleanup();
            return E_OUTOFMEMORY;
        }
        for (int v = 0; v < 256; ++v)
        {
            float stepR = c_255 / (float)(m_levels[0] - 1);
            float fR = (float)v / stepR;
            float baseR = (float)(int)floorf(fR) * stepR + c_Epsilon;
            float stepG = c_255 / (float)(m_levels[1] - 1);
            float fG = (float)v / stepG;
            float baseG = (float)(int)floorf(fG) * stepG + c_Epsilon;
            float stepB = c_255 / (float)(m_levels[2] - 1);
            float levelB = (float)(int)floorf((float)v / stepB);
            float baseB = levelB * stepB + c_Epsilon;
            m_pDitherTable[v] = (BYTE)(int)floorf(levelB);
            m_pDitherTable[v + 512] = (BYTE)(int)floorf((float)(levelsB * (int)floorf(fG)));
            m_pDitherTable[v + 1024] = (BYTE)(int)floorf((float)(strideR * (int)floorf(fR)));
            // The B and R fractions are scaled by the other channel's levels, as in the original.
            m_pDitherTable[v + 256] = (BYTE)(int)floorf((float)(v - (int)floorf(baseB)) * (float)(m_levels[0] - 1));
            m_pDitherTable[v + 768] = (BYTE)(int)floorf((float)(v - (int)floorf(baseG)) * (float)(m_levels[1] - 1));
            m_pDitherTable[v + 1280] = (BYTE)(int)floorf((float)(v - (int)floorf(baseR)) * (float)(m_levels[2] - 1));
        }
        return S_OK;
    }

    m_pDitherTable = static_cast<BYTE *>(GpMalloc(0, 0x300 * (SIZE_T)cCells));
    if (!m_pDitherTable)
    {
        Cleanup();
        return E_OUTOFMEMORY;
    }
    float rangeR = (float)(int)pPattern->range;
    float rangeG = rangeR, rangeB = rangeR;
    if (m_levels[0] == 2)
        rangeR = rangeR + 1.0f;
    if (m_levels[1] == 2)
        rangeG = rangeG + 1.0f;
    if (m_levels[2] == 2)
        rangeB = rangeB + 1.0f;
    for (int v = 0; v < 256; ++v)
    {
        float stepR = c_255 / (float)(m_levels[0] - 1);
        int levelR = (int)floorf((float)v / stepR);
        float baseContributionR = (float)(strideR * levelR);
        float stepG = c_255 / (float)(m_levels[1] - 1);
        int levelG = (int)floorf((float)v / stepG);
        float baseContributionG = (float)(levelsB * levelG);
        float stepB = c_255 / (float)(m_levels[2] - 1);
        float levelB = (float)(int)floorf((float)v / stepB);
        float fracR = (float)(v - (int)floorf((float)levelR * stepR + c_Epsilon)) * (rangeR / stepR);
        float fracG = (float)(v - (int)floorf((float)levelG * stepG + c_Epsilon)) * (rangeG / stepG);
        float fracB = (float)(v - (int)floorf(levelB * stepB + c_Epsilon)) * (rangeB / stepB);
        SIZE_T offset = 0;
        UINT cell = 0;
        for (int y = 0; y < (int)m_matrixHeight; ++y)
        {
            for (int x = 0; x < (int)m_matrixWidth; ++x)
            {
                float threshold = (float)pPattern->matrix[cell];
                m_pDitherTable[v + offset] =
                    (BYTE)(int)floorf((float)(fracR < threshold ? 0 : strideR) + baseContributionR);
                m_pDitherTable[v + offset + 256] =
                    (BYTE)(int)floorf((float)(fracG < threshold ? 0 : levelsB) + baseContributionG);
                m_pDitherTable[v + offset + 512] = (BYTE)(int)floorf((float)(fracB >= threshold) + levelB);
                offset += 768;
                ++cell;
            }
        }
    }
    return S_OK;
}

// 0x7FF4E167F70 CHalftone::InitErrorDiffusionBuffers
// Two rows of 3 * (width + 6) error sums (kept when they exist already).
HRESULT CHalftone::InitErrorDiffusionBuffers(int width)
{
    if (m_pErrorCurrent || m_pErrorNext)
        return S_OK;
    const HRESULT hrOverflow = HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
    if (width < 0)
    {
        DoStackCapture(hrOverflow, 1332);
        return hrOverflow;
    }
    SIZE_T cb = 4 * 3 * ((SIZE_T)width + 6);
    m_pErrorCurrent = static_cast<int *>(GpMalloc(0, cb));
    m_pErrorNext = static_cast<int *>(GpMalloc(0, cb));
    if (m_pErrorCurrent && m_pErrorNext)
    {
        memset(m_pErrorNext, 0, cb);
        return S_OK;
    }
    GpFree(m_pErrorCurrent);
    GpFree(m_pErrorNext);
    m_pErrorCurrent = nullptr;
    m_pErrorNext = nullptr;
    return E_OUTOFMEMORY;
}

// 0x7FF4E1680B4 CHalftone::HrCheckFormat
// The destination must be an indexed or gray format with room for the palette.
HRESULT CHalftone::HrCheckFormat(MilPixelFormat::Enum format)
{
    if (!m_pPalette || ((format <= 0 || format > 4) && format != 5 && format != 6 && format != 7) ||
        m_pPalette->Count > (UINT)(1 << GetPixelFormatSize(format)))
    {
        return E_INVALIDARG;
    }
    return S_OK;
}

// ---- The halftoner's operators ---------------------------------------------------------------------------------------

static CHalftone *OpHalftone(const ScanOpParams *pSOP)
{
    return reinterpret_cast<CHalftone *>(pSOP->pData);
}

// 0x7FF4E1678AC Ordered16Dither
// The 16x16 ordered dither with the six-table form of m_pDitherTable.
void Ordered16Dither(const PipelineParams *pPP, const ScanOpParams *pSOP)
{
    CHalftone *pHT = OpHalftone(pSOP);
    BYTE strideG = (BYTE)pHT->m_levels[2];
    const BYTE *pTable = pHT->m_pDitherTable;
    BYTE transparent = pHT->m_transparentIndex;
    const BYTE *pSrc = static_cast<const BYTE *>(pSOP->pvSrc);
    BYTE *pDst = static_cast<BYTE *>(pSOP->pvDest);
    UINT x = pPP->x & 0xF;
    const BYTE *pRow = &c_patternOrdered16x16.matrix[16 * (pPP->y & 0xF)];
    BYTE strideR = (BYTE)((BYTE)pHT->m_levels[1] * strideG);
    for (UINT i = pPP->width; i; --i)
    {
        BYTE threshold = pRow[x++ & 0xF];
        BYTE index;
        if (pSrc[3] >= pHT->m_alphaThreshold)
        {
            BYTE v = pTable[pSrc[0]];
            if (pTable[pSrc[0] + 256] > threshold)
                ++v;
            v = (BYTE)(pTable[pSrc[1] + 512] + v);
            if (pTable[pSrc[1] + 768] > threshold)
                v = (BYTE)(v + strideG);
            v = (BYTE)(pTable[pSrc[2] + 1024] + v);
            if (pTable[pSrc[2] + 1280] > threshold)
                v = (BYTE)(v + strideR);
            index = pHT->m_rgPermutation[v];
        }
        else
        {
            index = transparent;
        }
        *pDst++ = index;
        pSrc += 4;
    }
}

// 0x7FF4E1679A8 StandardDither
void StandardDither(const PipelineParams *pPP, const ScanOpParams *pSOP)
{
    CHalftone *pHT = OpHalftone(pSOP);
    UINT width = pHT->m_matrixWidth;
    BYTE transparent = pHT->m_transparentIndex;
    const BYTE *pSrc = static_cast<const BYTE *>(pSOP->pvSrc);
    BYTE *pDst = static_cast<BYTE *>(pSOP->pvDest);
    UINT x = pPP->x % width;
    const BYTE *pRow = pHT->m_pDitherTable + 768 * width * (pPP->y % pHT->m_matrixHeight);
    const BYTE *pCell = pRow + 768 * x;
    for (UINT i = pPP->width; i; --i)
    {
        if (pSrc[3] >= pHT->m_alphaThreshold)
            *pDst = pHT->m_rgPermutation[(BYTE)(pCell[pSrc[0] + 512] + pCell[pSrc[2]] + pCell[pSrc[1] + 256])];
        else
            *pDst = transparent;
        ++x;
        ++pDst;
        pSrc += 4;
        pCell += 768;
        if (x >= width)
        {
            pCell = pRow;
            x = 0;
        }
    }
}

// 0x7FF4E167A8C StandardDither8x8
void StandardDither8x8(const PipelineParams *pPP, const ScanOpParams *pSOP)
{
    CHalftone *pHT = OpHalftone(pSOP);
    const BYTE *pSrc = static_cast<const BYTE *>(pSOP->pvSrc);
    BYTE *pDst = static_cast<BYTE *>(pSOP->pvDest);
    BYTE transparent = pHT->m_transparentIndex;
    const BYTE *pRow = pHT->m_pDitherTable + 6144 * (pPP->y & 7);
    SIZE_T offset = 768 * (pPP->x & 7);
    for (UINT i = pPP->width; i; --i)
    {
        if (offset >= 6144)
            offset = 0;
        if (pSrc[3] >= pHT->m_alphaThreshold)
            *pDst = pHT->m_rgPermutation[(BYTE)(pRow[offset + pSrc[0] + 512] + pRow[offset + pSrc[2]] +
                                                pRow[offset + pSrc[1] + 256])];
        else
            *pDst = transparent;
        ++pDst;
        pSrc += 4;
        offset += 768;
    }
}

// 0x7FF4E167B5C NearestColor
void NearestColor(const PipelineParams *pPP, const ScanOpParams *pSOP)
{
    CHalftone *pHT = OpHalftone(pSOP);
    BYTE transparent = pHT->m_transparentIndex;
    if (!pHT->m_pNearestTable)
    {
        pHT->m_pNearestTable = pHT->BuildNearestEntryTable(pHT->m_pPalette);
        if (!pHT->m_pNearestTable)
            return;
    }
    const BYTE *pSrc = static_cast<const BYTE *>(pSOP->pvSrc);
    BYTE *pDst = static_cast<BYTE *>(pSOP->pvDest);
    for (UINT i = pPP->width; i; --i)
    {
        if (pSrc[3] >= pHT->m_alphaThreshold)
            *pDst = pHT->GetNearestEntry(pSrc[2], pSrc[1], pSrc[0]);
        else
            *pDst = transparent;
        ++pDst;
        pSrc += 4;
    }
}

// 0x7FF4E167C00 ErrorDiffusion
// Floyd-Steinberg (7, 1, 3, 5 of 16) in serpentine order: odd rows left to right, even rows right to left. The errors of
// the row come from the previous call (the current buffer takes the next-row sums, which restart at zero); channel
// values are kept times 16. Transparent pixels still diffuse the error of their nearest colour.
void ErrorDiffusion(const PipelineParams *pPP, const ScanOpParams *pSOP)
{
    CHalftone *pHT = OpHalftone(pSOP);
    UINT width = pPP->width;
    const BYTE *pSrc = static_cast<const BYTE *>(pSOP->pvSrc);
    BYTE *pDst = static_cast<BYTE *>(pSOP->pvDest);
    UINT y = pPP->y;
    BYTE transparent = pHT->m_transparentIndex;
    if (!pHT->m_pNearestTable)
    {
        pHT->m_pNearestTable = pHT->BuildNearestEntryTable(pHT->m_pPalette);
        if (!pHT->m_pNearestTable)
            return;
    }

    int *pCur = pHT->m_pErrorCurrent;
    int *pNext = pHT->m_pErrorNext;
    SIZE_T cb = 4 * (SIZE_T)(3 * width + 18);
    memcpy(pCur, pNext, cb);
    memset(pNext, 0, cb);
    for (UINT i = 0; i < width; ++i)
    {
        pCur[6 + 3 * i] += 16 * pSrc[4 * i + 2];
        pCur[7 + 3 * i] += 16 * pSrc[4 * i + 1];
        pCur[8 + 3 * i] += 16 * pSrc[4 * i + 0];
    }

    const ColorPalette *pPalette = pHT->m_pPalette;
    auto clamp = [](int v) { v >>= 4; if (v > 255) v = 255; return v > 0 ? v : 0; };
    auto quantize = [&](UINT i, int &er, int &eg, int &eb) -> BYTE {
        int r = clamp(pCur[6 + 3 * i]);
        int g = clamp(pCur[7 + 3 * i]);
        int b = clamp(pCur[8 + 3 * i]);
        BYTE index = pHT->GetNearestEntry(r, g, b);
        const BYTE *pEntry = reinterpret_cast<const BYTE *>(&pPalette->Entries[index]);
        er = r - pEntry[2];
        eg = g - pEntry[1];
        eb = b - pEntry[0];
        return pSrc[4 * i + 3] < pHT->m_alphaThreshold ? transparent : index;
    };

    if (y & 1)
    {
        if (!(3 * width))
            return;
        for (UINT i = 0; i < width; ++i)
        {
            int er, eg, eb;
            pDst[i] = quantize(i, er, eg, eb);
            pCur[9 + 3 * i] += 7 * er;
            pCur[10 + 3 * i] += 7 * eg;
            pCur[11 + 3 * i] += 7 * eb;
            pNext[9 + 3 * i] += er;
            pNext[10 + 3 * i] += eg;
            pNext[11 + 3 * i] += eb;
            pNext[3 + 3 * i] += 3 * er;
            pNext[4 + 3 * i] += 3 * eg;
            pNext[5 + 3 * i] += 3 * eb;
            pNext[6 + 3 * i] += 5 * er;
            pNext[7 + 3 * i] += 5 * eg;
            pNext[8 + 3 * i] += 5 * eb;
        }
    }
    else
    {
        if (3 * width < 3)
            return;
        for (UINT j = width; j--;)
        {
            int er, eg, eb;
            pDst[j] = quantize(j, er, eg, eb);
            pCur[3 + 3 * j] += 7 * er;
            pCur[4 + 3 * j] += 7 * eg;
            pCur[5 + 3 * j] += 7 * eb;
            pNext[3 + 3 * j] += er;
            pNext[4 + 3 * j] += eg;
            pNext[5 + 3 * j] += eb;
            pNext[9 + 3 * j] += 3 * er;
            pNext[10 + 3 * j] += 3 * eg;
            pNext[11 + 3 * j] += 3 * eb;
            pNext[6 + 3 * j] += 5 * er;
            pNext[7 + 3 * j] += 5 * eg;
            pNext[8 + 3 * j] += 5 * eb;
        }
    }
}
