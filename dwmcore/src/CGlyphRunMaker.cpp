// docs/CGlyphRunMaker.md

#include "CGlyphRunMaker.h"
#include "CBaseGlyphRunPainter.h"
#include "CGlyphPainterMemory.h"
#include "CGlyphRunResource.h"
#include "CMilSlaveGlyphCache.h"
#include "CFloatFPU.h"
#include "Instrumentation.h"
#include "ImagingTables.inc"

static const BYTE s_rgFilter1Row[64] = { GLYPH_FILTER_1ROW_DATA };      // 0x7FF4E17E8C0
static const BYTE s_rgFilter5Rows[64] = { GLYPH_FILTER_5ROWS_DATA };    // 0x7FF4E180E80

// CContextState (layer 9) +0x1B0 points at the target's DisplaySettings (docs/CDisplaySet.md), whose +0x0C is the
// TextContrastLevel. Read through the offsets until the class exists.
static int GetTextContrastLevel(const CContextState *pContextState)
{
    const BYTE *pDisplaySettings = *reinterpret_cast<const BYTE *const *>(
        reinterpret_cast<const BYTE *>(pContextState) + 0x1B0);
    return *reinterpret_cast<const int *>(pDisplaySettings + 0x0C);
}

// 0x7FF4E0D3B24 CGlyphRunMaker::CGlyphRunMaker
CGlyphRunMaker::CGlyphRunMaker()
{
    memset(this, 0, sizeof(CGlyphRunMaker));
}

// 0x7FF4E0D3B50 CGlyphRunMaker::Init
// The thickening is the text contrast level plus the run's bold strength, in 0..6; 6 without a context (a precomputed
// run).
void CGlyphRunMaker::Init(CBaseGlyphRunPainter *pPainter)
{
    m_pPainter = pPainter;
    int thickening = 0;
    m_pMemory = pPainter->m_pMemory;
    if (pPainter->m_pContextState)
    {
        int level = GetTextContrastLevel(pPainter->m_pContextState);
        m_thickening = level;
        int sum = level + pPainter->m_pRun->m_storage.m_boldStrength;
        if (sum >= 0)
        {
            if (sum > 6)
                sum = 6;
            thickening = sum;
        }
        m_thickening = thickening;
    }
    else
    {
        m_thickening = 6;
    }
}

// 0x7FF4E0F1F0C CGlyphRunMaker::ComposeBitmapRequest
HRESULT CGlyphRunMaker::ComposeBitmapRequest()
{
    HRESULT hr = S_OK;
    UINT line;
    faceIndex = m_pPainter->m_faceIndex;
    const CGlyphRunStorage &storage = m_pPainter->m_pRun->m_storage;
    glyphCount = storage.m_glyphCount;
    pGlyphIndices = storage.m_pGlyphIndices;
    m_pPositions = (GlyphPosition *)m_pMemory->m_positions.GetMem(8 * (UINT)glyphCount);
    if (!m_pPositions)
    {
        line = 181;
        goto Error;
    }
    ppBitmaps = (const MILGLYPHBITMAP **)m_pMemory->m_bitmaps.GetMem(8 * (UINT)glyphCount);
    if (!ppBitmaps)
    {
        line = 184;
        goto Error;
    }
    memset(ppBitmaps, 0, 8 * (size_t)glyphCount);
    return hr;

Error:
    hr = E_OUTOFMEMORY;
    DoStackCapture(hr, line);
    return hr;
}

// 0x7FF4E0F1FB0 CGlyphRunMaker::CalculateGlyphPositions
// Glyph i is at the run's position i - 1 (0 for the first) in subsamples, offset by its bitmap's origin; its top row
// is -originY (the y of the run's origin is multiplied by 0, as in the binary).
void CGlyphRunMaker::CalculateGlyphPositions()
{
    const CBaseGlyphRunPainter *pPainter = m_pPainter;
    const CGlyphRunStorage &storage = pPainter->m_pRun->m_storage;
    float scaleX = (float)m_overscaleX * pPainter->m_glyphScaleX;
    float scaleY = (float)m_overscaleY * pPainter->m_glyphScaleY;
    double baselineY = (double)scaleY * 0.0;
    for (UINT i = 0; i < glyphCount; i++)
    {
        const MILGLYPHBITMAP *pBitmap = ppBitmaps[i];
        float position = (i != 0) ? storage.m_pGlyphPositions[i - 1] : 0.0f;
        float x = (float)((double)position * (double)scaleX + (double)pBitmap->originX - (double)pBitmap->blackBoxX);
        float y = (float)(baselineY - (double)pBitmap->originY);
        m_pPositions[i].x = CFloatFPU::SmallRound(x);
        m_pPositions[i].y = CFloatFPU::SmallRound(y);
    }
}

// 0x7FF4E0F20E0 CGlyphRunMaker::GetBitmaps
HRESULT CGlyphRunMaker::GetBitmaps()
{
    HRESULT hr = m_pPainter->m_pRun->m_pGlyphCache->GetBitmaps(this);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 255);
    }
    else
    {
        m_overscaleX = 6;
        m_overscaleY = 1;
    }
    return hr;
}

// 0x7FF4E0F212C CGlyphRunMaker::CalculateBitmapBox
// The union of the glyph bitmaps, widened by the thickening, with the left and right edges on even subsamples (whole
// subpixels). FALSE when it is empty.
bool CGlyphRunMaker::CalculateBitmapBox()
{
    int right = INT_MIN;
    int left = INT_MAX;
    int top = INT_MAX;
    int bottom = INT_MIN;
    for (UINT i = 0; i < glyphCount; i++)
    {
        const MILGLYPHBITMAP *pBitmap = ppBitmaps[i];
        if (pBitmap->height)
        {
            int x = m_pPositions[i].x;
            if (left >= x)
                left = x;
            int r = (int)pBitmap->width + x;
            if (right > r)
                r = right;
            right = r;
            int y = m_pPositions[i].y;
            if (top >= y)
                top = y;
            int b = (int)pBitmap->height + y;
            if (bottom > b)
                b = bottom;
            bottom = b;
        }
    }
    m_rcBitmap.top = top;
    m_rcBitmap.left = left & ~1;
    m_rcBitmap.bottom = bottom;
    m_rcBitmap.right = ((int)m_thickening + right + 1) & ~1;
    return m_rcBitmap.left < m_rcBitmap.right && top < bottom;
}

// 0x7FF4E0F2214 CGlyphRunMaker::CalculateAlphaBox
// In subpixels (two subsamples each), with one subpixel of filter margin on each side. Rows map to pixels 1:1, or
// 5:1 (rounded outwards) when the overscale is 5.
void CGlyphRunMaker::CalculateAlphaBox()
{
    m_rcAlpha.left = m_rcBitmap.left / 2 - 1;
    m_rcAlpha.right = m_rcBitmap.right / 2 + 1;
    if (m_overscaleY == 1)
    {
        m_rcAlpha.top = m_rcBitmap.top;
        m_rcAlpha.bottom = m_rcBitmap.bottom;
    }
    else
    {
        int top = m_rcBitmap.top;
        m_rcAlpha.top = (top < 0) ? -((4 - top) / 5) : top / 5;
        int bottom = m_rcBitmap.bottom;
        if (bottom >= 0)
            bottom += 4;
        m_rcAlpha.bottom = bottom / 5;
    }
}

// 0x7FF4E0F2378 CGlyphRunMaker::ComposeGlyphs
// ORs the glyph bitmaps into a zeroed 1bpp bitmap of m_rcBitmap's size (DWORD rows, plus 4 bytes of slack for the
// shifted copies).
HRESULT CGlyphRunMaker::ComposeGlyphs()
{
    HRESULT hr = S_OK;
    int left = m_rcBitmap.left;
    int top = m_rcBitmap.top;
    UINT width = (UINT)(m_rcBitmap.right - left);
    UINT height = (UINT)(m_rcBitmap.bottom - top);
    UINT dwords = width >> 5;
    if (width & 0x1F)
        dwords++;
    m_coverageStride = 4 * dwords;
    ULONGLONG cb = (ULONGLONG)height * (ULONGLONG)m_coverageStride;
    if (cb > 100000000)
    {
        hr = MILERR_MALFORMEDGLYPHCACHE;
        DoStackCapture(hr, 406);
        return hr;
    }
    UINT cbAlloc = (UINT)cb + 4;
    m_pCoverage = (BYTE *)m_pMemory->m_coverage.GetMem(cbAlloc);
    if (!m_pCoverage)
    {
        hr = E_OUTOFMEMORY;
        DoStackCapture(hr, 417);
        return hr;
    }
    memset(m_pCoverage, 0, cbAlloc);

    for (UINT i = 0; i < glyphCount; i++)
    {
        const MILGLYPHBITMAP *pBitmap = ppBitmaps[i];
        UINT rows = pBitmap->height;
        if (rows == 0)
            continue;

        UINT x = (UINT)(m_pPositions[i].x - left);
        const BYTE *pSrc = pBitmap->bits;
        UINT srcStride = pBitmap->stride;
        int srcDwords = (int)((pBitmap->width + 31) >> 5);
        BYTE *pDst = m_pCoverage + (UINT)(m_coverageStride * (m_pPositions[i].y - top)) + 4 * (size_t)(x >> 5);
        UINT shift = x & 0x1F;
        if (shift != 0)
        {
            UINT shiftRight = 32 - shift;
            do
            {
                const UINT *s = reinterpret_cast<const UINT *>(pSrc);
                UINT *d = reinterpret_cast<UINT *>(pDst);
                d[0] |= s[0] << shift;
                d[srcDwords] |= s[srcDwords - 1] >> shiftRight;
                for (__int64 j = srcDwords - 2; j >= 0; j--)
                    d[j + 1] |= (s[j + 1] << shift) | (s[j] >> shiftRight);
                pSrc += srcStride;
                pDst += m_coverageStride;
            } while (--rows);
        }
        else
        {
            do
            {
                const UINT *s = reinterpret_cast<const UINT *>(pSrc);
                UINT *d = reinterpret_cast<UINT *>(pDst);
                for (__int64 j = srcDwords - 1; j >= 0; j--)
                    d[j] |= s[j];
                pSrc += srcStride;
                pDst += m_coverageStride;
            } while (--rows);
        }
    }
    return hr;
}

// 0x7FF4E0F2ABC CGlyphRunMaker::FilterBox
// Writes width/2 + 2 coverage bytes per row (one per subpixel, from one subpixel left of the box to one right): the
// popcount of the 6-subsample window centred on the subpixel, scaled to 255. With a row overscale of 5, five rows add
// into each output row (the output rows are cleared first).
void CGlyphRunMaker::FilterBox(BYTE *pAlpha, int alphaStride)
{
    const BYTE *pSrcRow = m_pCoverage;
    BYTE *pDstRow = pAlpha;
    int subpixels = (m_rcBitmap.right - m_rcBitmap.left) / 2;
    int words = subpixels >> 3;
    int rest = subpixels & 7;

    if (m_overscaleY == 1)
    {
        const BYTE *t = s_rgFilter1Row;
        for (int row = m_rcBitmap.top; row < m_rcBitmap.bottom; row++)
        {
            const BYTE *s = pSrcRow + 2 * words;
            BYTE *d = pDstRow + 8 * words;
            UINT bits = 0;
            if (rest != 0)
            {
                bits = *reinterpret_cast<const WORD *>(s);
                switch (rest)
                {
                case 7: d[8] = t[(bits >> 12) & 0x3F];      // fall through
                case 6: d[7] = t[(bits >> 10) & 0x3F];      // fall through
                case 5: d[6] = t[(bits >> 8) & 0x3F];       // fall through
                case 4: d[5] = t[(bits >> 6) & 0x3F];       // fall through
                case 3: d[4] = t[(bits >> 4) & 0x3F];       // fall through
                case 2: d[3] = t[(bits >> 2) & 0x3F];       // fall through
                case 1: d[2] = t[bits & 0x3F];
                }
            }
            for (int j = words - 1; j >= 0; j--)
            {
                d -= 8;
                s -= 2;
                bits = *reinterpret_cast<const WORD *>(s) | (bits << 16);
                d[9] = t[(bits >> 14) & 0x3F];
                d[8] = t[(bits >> 12) & 0x3F];
                d[7] = t[(bits >> 10) & 0x3F];
                d[6] = t[(bits >> 8) & 0x3F];
                d[5] = t[(bits >> 6) & 0x3F];
                d[4] = t[(bits >> 4) & 0x3F];
                d[3] = t[(bits >> 2) & 0x3F];
                d[2] = t[bits & 0x3F];
            }
            d[1] = t[4 * (bits & 0xF)];
            d[0] = t[16 * (bits & 3)];
            pDstRow = d + alphaStride;
            pSrcRow = s + m_coverageStride;
        }
    }
    else
    {
        const BYTE *t = s_rgFilter5Rows;
        BYTE *pClear = pAlpha;
        for (int row = m_rcAlpha.top; row < m_rcAlpha.bottom; row++)
        {
            memset(pClear, 0, (size_t)(subpixels + 2));
            pClear += alphaStride;
        }
        for (int row = m_rcBitmap.top; row < m_rcBitmap.bottom; row++)
        {
            const BYTE *s = pSrcRow + 2 * (__int64)words;
            UINT bits = 0;
            BYTE *d = pAlpha + 8 * (__int64)words + alphaStride * ((row - 5 * m_rcAlpha.top) / 5);
            if (rest != 0)
            {
                bits = *reinterpret_cast<const WORD *>(s);
                switch (rest)
                {
                case 7: d[8] += t[(bits >> 12) & 0x3F];     // fall through
                case 6: d[7] += t[(bits >> 10) & 0x3F];     // fall through
                case 5: d[6] += t[(bits >> 8) & 0x3F];      // fall through
                case 4: d[5] += t[(bits >> 6) & 0x3F];      // fall through
                case 3: d[4] += t[(bits >> 4) & 0x3F];      // fall through
                case 2: d[3] += t[(bits >> 2) & 0x3F];      // fall through
                case 1: d[2] += t[bits & 0x3F];
                }
            }
            for (int j = words - 1; j >= 0; j--)
            {
                d -= 8;
                s -= 2;
                bits = *reinterpret_cast<const WORD *>(s) | (bits << 16);
                d[9] += t[(bits >> 14) & 0x3F];
                d[8] += t[(bits >> 12) & 0x3F];
                d[7] += t[(bits >> 10) & 0x3F];
                d[6] += t[(bits >> 8) & 0x3F];
                d[5] += t[(bits >> 6) & 0x3F];
                d[4] += t[(bits >> 4) & 0x3F];
                d[3] += t[(bits >> 2) & 0x3F];
                d[2] += t[bits & 0x3F];
            }
            d[1] += t[4 * (bits & 0xF)];
            d[0] += t[16 * (bits & 3)];
            pSrcRow = s + m_coverageStride;
        }
    }
}

// 0x7FF4E0F2D10 CGlyphRunMaker::MakeBitmap
// S_FALSE (1) when the run has nothing to draw.
HRESULT CGlyphRunMaker::MakeBitmap(RECT *prcAlpha)
{
    UINT line;
    HRESULT hr = ComposeBitmapRequest();
    if (FAILED(hr))
    {
        line = 118;
        goto Error;
    }
    hr = GetBitmaps();
    if (FAILED(hr))
    {
        line = 119;
        goto Error;
    }
    CalculateGlyphPositions();
    if (!CalculateBitmapBox())
        return S_FALSE;
    hr = ComposeGlyphs();
    if (FAILED(hr))
    {
        line = 136;
        goto Error;
    }
    if (m_thickening)
        ThickenBitmap();
    CalculateAlphaBox();
    *prcAlpha = m_rcAlpha;
    return hr;

Error:
    DoStackCapture(hr, line);
    return hr;
}

// 0x7FF4E0F2DA8 CGlyphRunMaker::ThickenBitmap
// Emboldens: ORs each row with itself shifted right by 1..m_thickening subsamples (towards higher bits, carried
// across DWORDs). The binary has one unrolled loop per amount 1..5, and the loop for 6 serves every other value
// (0 included; MakeBitmap does not call it for 0).
void CGlyphRunMaker::ThickenBitmap()
{
    UINT *pRow = reinterpret_cast<UINT *>(m_pCoverage);
    UINT dwords = m_coverageStride >> 2;
    UINT amount = (m_thickening - 1 < 5) ? m_thickening : 6;
    for (int row = m_rcBitmap.bottom - m_rcBitmap.top - 1; row >= 0; row--)
    {
        for (UINT i = dwords - 1; i != 0; i--)
        {
            ULONGLONG v = ((ULONGLONG)pRow[i] << 32) | pRow[i - 1];
            ULONGLONG spread = v;
            for (UINT k = 1; k <= amount; k++)
                spread |= v << k;
            pRow[i] = (UINT)(spread >> 32);
        }
        UINT first = pRow[0];
        UINT spread = first;
        for (UINT k = 1; k <= amount; k++)
            spread |= first << k;
        pRow[0] = spread;
        pRow = reinterpret_cast<UINT *>(reinterpret_cast<BYTE *>(pRow) + m_coverageStride);
    }
}
