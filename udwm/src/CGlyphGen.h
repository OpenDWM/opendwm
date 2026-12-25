#pragma once

#include "udwm.h"

// docs/CGlyphGen.md: the GDI memory DC and font used to rasterize text. Embedded in CGlyphCache at +0x28.
class CGlyphGen
{
public:
    CGlyphGen();
    ~CGlyphGen();

    HRESULT Init();
    HRESULT SetFont(const LOGFONTW &lf);

    HDC GetDC() const { return m_hdc; }

private:
    HRESULT SetupFont();
    void ReleaseFont();

    HFONT m_hFont;      // +0x00
    HDC m_hdc;          // +0x08
    HGDIOBJ m_hOldFont; // +0x10
    LOGFONTW m_lf;      // +0x18 the requested font (cache key)
};
static_assert(sizeof(CGlyphGen) == 0x78, "CGlyphGen layout");
