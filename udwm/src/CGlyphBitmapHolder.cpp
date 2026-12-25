#include "CGlyphBitmapHolder.h"
#include "CGlyphGen.h"
#include "Globals.h"

// 0x7FF72FE38C0: reverses the bit order of a byte (DIB rows are MSB-first; the glyph cache reads LSB-first).
struct BitReverseTable
{
    BYTE v[256];

    constexpr BitReverseTable() : v()
    {
        for (int i = 0; i < 256; ++i)
        {
            int r = 0;
            for (int bit = 0; bit < 8; ++bit)
            {
                if (i & (1 << bit))
                    r |= 0x80 >> bit;
            }
            v[i] = (BYTE)r;
        }
    }
};
static constexpr BitReverseTable s_bitReverse;

// 0x7FF72FB3268 CGlyphBitmapHolder::CGlyphBitmapHolder
CGlyphBitmapHolder::CGlyphBitmapHolder(CGlyphGen &gen)
    : m_hdc(gen.GetDC()), m_pBits(nullptr), m_hbm(nullptr)
{
}

// 0x7FF72FB3A80 CGlyphBitmapHolder::~CGlyphBitmapHolder
CGlyphBitmapHolder::~CGlyphBitmapHolder()
{
    if (m_hbm)
        DeleteObject(m_hbm);
}

// 0x7FF72FB3290 CGlyphBitmapHolder::MakeBitmap
// *pSize is the maximum size on input and the text's advance width and height on output. The ink is clipped
// to the maximum (6x the width, in subpixels) and drawn with an end ellipsis.
HRESULT CGlyphBitmapHolder::MakeBitmap(const WCHAR *pszText, SIZE *pSize, bool fRTL)
{
    HRESULT hr = S_OK;
    UINT oldAlign = 0;
    if (fRTL)
        oldAlign = SetTextAlign(m_hdc, GetTextAlign(m_hdc) | TA_RTLREADING);

    SIZE sizeMax = *pSize;
    RECT rc = { 0, 0, sizeMax.cx, sizeMax.cy };
    UINT format = DT_SINGLELINE | DT_NOPREFIX | (fRTL ? DT_RIGHT : 0);

    SetLastError(0);
    if (!DrawTextW(m_hdc, pszText, -1, &rc, format | DT_CALCRECT))
    {
        hr = HrFromLastError();
        MilTrace(hr, 292);
        goto Cleanup;
    }

    {
        pSize->cy = rc.bottom;
        pSize->cx = (rc.right + 5) / 6;
        int right = rc.right < 6 * sizeMax.cx ? rc.right : 6 * sizeMax.cx;
        int bottom = rc.bottom < sizeMax.cy ? rc.bottom : sizeMax.cy;
        rc.right = right;
        rc.bottom = bottom;
        if (!right || !bottom)
        {
            m_cxInk = 0;
            m_cyInk = 0;
            m_cbStride = 0;
            m_yOffset = 0;
            goto Cleanup;
        }

        struct
        {
            BITMAPINFOHEADER bmiHeader;
            RGBQUAD bmiColors[2];
        } bmi = {};
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = (right + 31) & ~31;
        bmi.bmiHeader.biHeight = -bottom;
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 1;
        bmi.bmiHeader.biCompression = BI_RGB;
        *(DWORD *)&bmi.bmiColors[0] = 0x00FFFFFF;

        SetLastError(0);
        m_hbm = CreateDIBSection(m_hdc, (BITMAPINFO *)&bmi, DIB_RGB_COLORS, (void **)&m_pBits, nullptr, 0);
        if (!m_hbm)
        {
            hr = HrFromLastErrorCheckQuota();
            MilTrace(hr, 0x14C);
            goto Cleanup;
        }

        HGDIOBJ hbmOld = SelectObject(m_hdc, m_hbm);
        SetLastError(0);
        if (!DrawTextW(m_hdc, pszText, -1, &rc, format | DT_END_ELLIPSIS | DT_VCENTER))
        {
            hr = HrFromLastError();
            MilTrace(hr, 343);
            goto Cleanup;
        }
        SelectObject(m_hdc, hbmOld);
        GdiFlush();

        m_cyInk = rc.bottom;
        m_cbStride = bmi.bmiHeader.biWidth >> 3;
        m_cxInk = rc.right;
        m_yOffset = (sizeMax.cy - rc.bottom) >> 1;
        for (int i = (int)(m_cyInk * m_cbStride) - 1; i >= 0; --i)
            m_pBits[i] = s_bitReverse.v[m_pBits[i]];
    }

Cleanup:
    if (fRTL)
        SetTextAlign(m_hdc, oldAlign);
    return hr;
}
