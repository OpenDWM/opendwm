// docs/CColorReduceMC.md

#include "CColorReduceMC.h"
#include "Instrumentation.h"

// 0x7FF4E1687BC CColorReduceMC::`scalar deleting destructor' (the destructor is inline in it)
CColorReduceMC::~CColorReduceMC()
{
    if (m_pHistogram)
    {
        GpFree(m_pHistogram);
        m_pHistogram = nullptr;
    }
    if (m_pUniqueColors)
    {
        GpFree(m_pUniqueColors);
        m_pUniqueColors = nullptr;
    }
}

// 0x7FF4E168830 CColorReduceMC::Init
HRESULT CColorReduceMC::Init(UINT maxColors, UINT bitsR, UINT bitsG, UINT bitsB)
{
    UNREFERENCED_PARAMETER(bitsR);
    UNREFERENCED_PARAMETER(bitsG);
    UNREFERENCED_PARAMETER(bitsB);
    m_maxColors = maxColors;
    for (int i = 0; i < 3; ++i)
    {
        m_bits[i] = 5;
        m_levels[i] = 32;
        m_shift[i] = 3;
    }
    m_pHistogram = static_cast<UINT *>(GpMalloc(0, 0x20000));
    if (!m_pHistogram)
        return E_OUTOFMEMORY;

    HRESULT hr = S_OK;
    UINT cColors = m_maxColors + 1;
    if (cColors < m_maxColors)
    {
        hr = HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
        DoStackCapture(hr, 156);
    }
    else if (4ull * cColors > 0xFFFFFFFF)
    {
        hr = HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
        DoStackCapture(hr, 157);
    }
    else
    {
        m_pUniqueColors = static_cast<UINT *>(GpMalloc(0, 4 * cColors));
        if (!m_pUniqueColors)
            return E_OUTOFMEMORY;
    }
    if (SUCCEEDED(hr))
        return Reset();
    return hr;
}

// 0x7FF4E1691D4 CColorReduceMC::Reset
// Every cell starts at 1.
HRESULT CColorReduceMC::Reset()
{
    if (!m_pHistogram || !m_pUniqueColors)
        return E_FAIL;
    int cCells = 1 << (BYTE)(m_bits[0] + m_bits[1] + m_bits[2]);
    for (__int64 i = 0; i < cCells; ++i)
        m_pHistogram[i] = 1;
    m_cUniqueColors = 0;
    return S_OK;
}

// 0x7FF4E16890C CColorReduceMC::ReallyAddUniqueColor
void CColorReduceMC::ReallyAddUniqueColor(ULONG color)
{
    for (UINT i = 0; i < m_cUniqueColors; ++i)
    {
        if (m_pUniqueColors[i] == color)
            return;
    }
    m_pUniqueColors[m_cUniqueColors++] = color;
}

// The histogram cell of a B, G, R pixel: red in the low bits, blue in the high bits.
UINT CColorReduceMC::HistogramIndex(const BYTE *p) const
{
    return (p[2] >> (BYTE)m_shift[0]) | (((p[1] >> (BYTE)m_shift[1]) | ((p[0] >> (BYTE)m_shift[2]) << m_bits[1]))
                                         << m_bits[0]);
}

// 0x7FF4E168944 CColorReduceMC::AddPixels
HRESULT CColorReduceMC::AddPixels(BYTE *pbPixels, int cPixels)
{
    for (const BYTE *p = pbPixels; cPixels; p += 3)
    {
        --cPixels;
        if (m_cUniqueColors <= m_maxColors)
            ReallyAddUniqueColor(p[2] | (p[0] << 16) | (p[1] << 8));
        UINT *pCell = &m_pHistogram[HistogramIndex(p)];
        if (*pCell != 0x1FFFFF)
            ++*pCell;
    }
    return S_OK;
}

// 0x7FF4E1689DC CColorReduceMC::AddPixelCounts
HRESULT CColorReduceMC::AddPixelCounts(BYTE *pbPixels, WORD *pCounts, int cPixels)
{
    const BYTE *p = pbPixels;
    while (cPixels)
    {
        --cPixels;
        if (m_cUniqueColors <= m_maxColors)
            ReallyAddUniqueColor(p[2] | (p[0] << 16) | (p[1] << 8));
        UINT count = *pCounts;
        UINT *pCell = &m_pHistogram[HistogramIndex(p)];
        if (*pCell <= 0x1FFFFF - count)
            *pCell += count;
        else
            *pCell = 0x1FFFFF;
        p += 3;
        ++pCounts;
    }
    return S_OK;
}

// 0x7FF4E168A90 CColorReduceMC::ShrinkBox
// Tightens the box to its non-empty cells and recomputes its sums. The running minimum starts at the old maximum (and
// the maximum at the old minimum), so an empty box comes out inverted.
void CColorReduceMC::ShrinkBox(Box *pBox)
{
    BYTE min0 = pBox->max0, max0 = pBox->min0;
    BYTE min1 = pBox->max1, max1 = pBox->min1;
    BYTE min2 = pBox->max2, max2 = pBox->min2;
    UINT sum0 = 0, sum1 = 0, sum2 = 0, count = 0;

    int n0 = pBox->max0 - pBox->min0 + 1;
    int n1 = pBox->max1 - pBox->min1 + 1;
    int n2 = pBox->max2 - pBox->min2 + 1;
    BYTE c2 = pBox->min2;
    for (int i2 = n2; i2; ++c2)
    {
        --i2;
        BYTE c1 = pBox->min1;
        for (int i1 = n1; i1; ++c1)
        {
            --i1;
            BYTE c0 = pBox->min0;
            UINT row = (c1 | (c2 << m_bits[1])) << m_bits[0];
            for (int i0 = n0; i0; ++c0)
            {
                --i0;
                UINT cell = m_pHistogram[row | c0];
                if (cell)
                {
                    if (c0 < min0)
                        min0 = c0;
                    if (c0 > max0)
                        max0 = c0;
                    if (c1 < min1)
                        min1 = c1;
                    if (c1 > max1)
                        max1 = c1;
                    if (c2 < min2)
                        min2 = c2;
                    if (c2 > max2)
                        max2 = c2;
                    sum0 += cell * c0;
                    sum1 += cell * c1;
                    sum2 += cell * c2;
                    count += cell;
                }
            }
        }
    }
    pBox->min0 = min0;
    pBox->min1 = min1;
    pBox->max0 = max0;
    pBox->min2 = min2;
    pBox->max2 = max2;
    pBox->sum0 = sum0;
    pBox->sum1 = sum1;
    pBox->max1 = max1;
    pBox->sum2 = sum2;
    pBox->count = count;
}

// 0x7FF4E168D1C CColorReduceMC::SplitBestBox
// Splits the box with the largest extent * count (boxes of one pixel are skipped) at its mean along that axis; the
// upper half becomes box cBoxes.
BOOL CColorReduceMC::SplitBestBox(Box *pBoxes, int cBoxes)
{
    Box *pBest = nullptr;
    UINT best = 0;
    int axis = 0;
    Box *pEnd = pBoxes + cBoxes;
    for (Box *p = pBoxes; p < pEnd; ++p)
    {
        if (p->count == 1)
            continue;
        UINT e0 = p->count * (p->max0 - p->min0);
        UINT e1 = p->count * (p->max1 - p->min1);
        UINT e2 = p->count * (p->max2 - p->min2);
        if (e0 < e1 || e0 < e2)
        {
            if (e1 < e2)
            {
                if (e2 <= best)
                    continue;
                best = e2;
                axis = 2;
            }
            else
            {
                if (e1 <= best)
                    continue;
                best = e1;
                axis = 1;
            }
        }
        else
        {
            if (e0 <= best)
                continue;
            best = e0;
            axis = 0;
        }
        pBest = p;
    }
    if (!pBest)
        return FALSE;

    Box *pNew = pEnd;
    memcpy(pNew, pBest, 6);
    if (axis == 0)
    {
        BYTE mean = (BYTE)(pBest->sum0 / pBest->count);
        pNew->max0 = mean;
        pBest->min0 = (BYTE)(mean + 1);
    }
    else if (axis == 1)
    {
        BYTE mean = (BYTE)(pBest->sum1 / pBest->count);
        pNew->max1 = mean;
        pBest->min1 = (BYTE)(mean + 1);
    }
    else
    {
        BYTE mean = (BYTE)(pBest->sum2 / pBest->count);
        pNew->max2 = mean;
        pBest->min2 = (BYTE)(mean + 1);
    }
    ShrinkBox(pBest);
    ShrinkBox(pNew);
    return TRUE;
}

// 0x7FF4E168EB8 CColorReduceMC::SortBoxes
// Insertion sort of the box indices by count, descending (stable).
void CColorReduceMC::SortBoxes(Box *pBoxes, UINT cBoxes)
{
    for (UINT i = 0; i < cBoxes; ++i)
        pBoxes[i].index = i;
    for (UINT i = 1; i < cBoxes; ++i)
    {
        UINT index = pBoxes[i].index;
        UINT j = i;
        while (j)
        {
            if (pBoxes[pBoxes[j - 1].index].count >= pBoxes[index].count)
                break;
            pBoxes[j].index = pBoxes[j - 1].index;
            --j;
        }
        pBoxes[j].index = index;
    }
}

// 0x7FF4E168F70 CColorReduceMC::GenerateLOGPALETTE
// The palette (GpMalloc'd LOGPALETTE): the exact colours when there are at most maxColors, else the box means of the
// median cut, most populated first. NULL on failure.
LOGPALETTE *CColorReduceMC::GenerateLOGPALETTE()
{
    if (!m_maxColors)
        return nullptr;
    UINT64 cbEntries = 4ull * (m_maxColors - 1);
    if (cbEntries > 0xFFFFFFFFFFFFFFFFull / 4 || cbEntries + 8 < cbEntries)
        return nullptr;
    LOGPALETTE *pPalette = static_cast<LOGPALETTE *>(GpMalloc(0, (SIZE_T)(cbEntries + 8)));
    if (!pPalette)
        return nullptr;

    if (m_cUniqueColors <= m_maxColors)
    {
        pPalette->palVersion = 0x300;
        pPalette->palNumEntries = (WORD)m_cUniqueColors;
        const BYTE *pColor = reinterpret_cast<const BYTE *>(m_pUniqueColors);
        for (UINT i = 0; i < m_cUniqueColors; ++i)
        {
            pPalette->palPalEntry[i].peRed = pColor[4 * i];
            pPalette->palPalEntry[i].peGreen = pColor[4 * i + 1];
            pPalette->palPalEntry[i].peFlags = 0;
            pPalette->palPalEntry[i].peBlue = pColor[4 * i + 2];
        }
        return pPalette;
    }

    Box *pBoxes = nullptr;
    if (SUCCEEDED(WPF::HrMalloc(0, m_maxColors, sizeof(Box), &pBoxes)))
    {
        pBoxes->min2 = 0;
        pBoxes->min1 = 0;
        pBoxes->min0 = 0;
        pBoxes->max0 = (BYTE)(m_levels[0] - 1);
        pBoxes->max1 = (BYTE)(m_levels[1] - 1);
        pBoxes->max2 = (BYTE)(m_levels[2] - 1);
        ShrinkBox(pBoxes);
        if (pBoxes->count)
        {
            UINT cBoxes = 1;
            while (cBoxes < m_maxColors && SplitBestBox(pBoxes, cBoxes))
                ++cBoxes;
            SortBoxes(pBoxes, cBoxes);
            pPalette->palNumEntries = (WORD)cBoxes;
            pPalette->palVersion = 0x300;
            int max0 = (1 << m_bits[0]) - 1, max1 = (1 << m_bits[1]) - 1, max2 = (1 << m_bits[2]) - 1;
            for (UINT i = 0; i < cBoxes; ++i)
            {
                const Box &box = pBoxes[pBoxes[i].index];
                PALETTEENTRY &entry = pPalette->palPalEntry[i];
                entry.peRed = (BYTE)((255 * (WORD)(box.sum0 / box.count) + max0 / 2) / max0);
                entry.peGreen = (BYTE)((255 * (WORD)(box.sum1 / box.count) + max1 / 2) / max1);
                entry.peFlags = 0;
                entry.peBlue = (BYTE)((255 * (WORD)(box.sum2 / box.count) + max2 / 2) / max2);
            }
            GpFree(pBoxes);
            return pPalette;
        }
        GpFree(pBoxes);
    }
    GpFree(pPalette);
    return nullptr;
}

// 0x7FF4E169228 ColorReduce_CreateMedianCut
// The bit counts are ignored in the binary (Init always uses 5).
IColorReduce *ColorReduce_CreateMedianCut(UINT maxColors, UINT bitsR, UINT bitsG, UINT bitsB)
{
    CColorReduceMC *pReduce = HeapNew<CColorReduceMC>();
    if (!pReduce)
        return nullptr;
    if (FAILED(pReduce->Init(maxColors, bitsR, bitsG, bitsB)))
    {
        delete pReduce;
        return nullptr;
    }
    pReduce->AddRef();
    return pReduce;
}
