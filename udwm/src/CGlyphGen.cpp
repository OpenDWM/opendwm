#include "CGlyphGen.h"
#include "Globals.h"

// 0x7FF72FB9880 CGlyphGen::CGlyphGen
CGlyphGen::CGlyphGen()
    : m_hFont(nullptr), m_hdc(nullptr), m_hOldFont(nullptr)
{
}

// 0x7FF72FC06BC CGlyphGen::~CGlyphGen
CGlyphGen::~CGlyphGen()
{
    if (m_hFont)
        ReleaseFont();
    if (m_hdc)
    {
        DeleteDC(m_hdc);
        m_hdc = nullptr;
    }
}

// 0x7FF72FB97E0 CGlyphGen::Init
HRESULT CGlyphGen::Init()
{
    SetLastError(0);
    m_hdc = CreateCompatibleDC(nullptr);
    if (!m_hdc)
    {
        HRESULT hr = HrFromLastErrorCheckQuota();
        MilTrace(hr, 0x78);
        return hr;
    }
    SetBkMode(m_hdc, TRANSPARENT);
    return S_OK;
}

// 0x7FF72FB57D4 CGlyphGen::SetupFont
HRESULT CGlyphGen::SetupFont()
{
    SetLastError(0);
    m_hFont = CreateFontIndirectW(&m_lf);
    if (!m_hFont)
    {
        HRESULT hr = HrFromLastErrorCheckQuota();
        MilTrace(hr, 0x4C);
        return hr;
    }
    m_hOldFont = SelectObject(m_hdc, m_hFont);
    return S_OK;
}

// 0x7FF72FB5BA0 CGlyphGen::ReleaseFont
void CGlyphGen::ReleaseFont()
{
    SelectObject(m_hdc, m_hOldFont);
    DeleteObject(m_hFont);
    m_hFont = nullptr;
    m_hOldFont = nullptr;
}

// 0x7FF72FB3210 CGlyphGen::SetFont
// Glyphs are rendered at 6x horizontal resolution: the font is created with the requested height and the
// average character width of the same font at 6x size. The stored key is the request itself.
HRESULT CGlyphGen::SetFont(const LOGFONTW &lf)
{
    if (m_hFont)
    {
        if (memcmp(&m_lf, &lf, sizeof(m_lf)) == 0)
            return S_OK;
        ReleaseFont();
    }

    m_lf = lf;
    m_lf.lfHeight *= 6;
    m_lf.lfWidth *= 6;
    HRESULT hr = SetupFont();
    if (FAILED(hr))
    {
        MilTrace(hr, 164);
        return hr;
    }

    SetLastError(0);
    TEXTMETRICW tm;
    BOOL fMetrics = GetTextMetricsW(m_hdc, &tm);
    ReleaseFont();
    if (!fMetrics)
    {
        hr = HrFromLastError();
        MilTrace(hr, 175);
        return hr;
    }

    m_lf.lfHeight = lf.lfHeight;
    m_lf.lfWidth = tm.tmAveCharWidth;
    hr = SetupFont();
    if (FAILED(hr))
    {
        MilTrace(hr, 185);
        return hr;
    }

    m_lf.lfWidth = lf.lfWidth;
    return hr;
}
