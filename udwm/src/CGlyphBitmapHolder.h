#pragma once

#include "udwm.h"

class CGlyphGen;

// docs/CGlyphBitmapHolder.md: rasterizes one string into a 1bpp DIB (6x horizontal subpixels) for the glyph
// cache. A stack object of CGlyphCache::UpdateCache.
class CGlyphBitmapHolder
{
public:
    explicit CGlyphBitmapHolder(CGlyphGen &gen);
    ~CGlyphBitmapHolder();

    HRESULT MakeBitmap(const WCHAR *pszText, SIZE *pSize, bool fRTL);

    HDC m_hdc;          // +0x00 CGlyphGen's DC
    BYTE *m_pBits;      // +0x08 DIB bits, LSB-first after MakeBitmap
    UINT m_cxInk;       // +0x10 width drawn, in 6x subpixels
    UINT m_cyInk;       // +0x14 rows drawn
    UINT m_cbStride;    // +0x18
    int m_yOffset;      // +0x1C (requested height - rows) / 2
    HBITMAP m_hbm;      // +0x20
};
