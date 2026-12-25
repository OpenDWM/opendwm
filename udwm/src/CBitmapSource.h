#pragma once

#include "CResource.h"
#include <wincodec.h>

class CDrawNineGridInstruction;

// docs/CBitmapSource.md: a bitmap known to dwmcore (TYPE_BITMAPSOURCE), with its size, nine-grid margins
// and an optional source clip (sub-images of the non-client atlas share the atlas resource).
class CBitmapSource : public CBaseObject
{
public:
    static HRESULT Create(HICON hIcon, MIL_CHANNEL__ *const pChannel, CBitmapSource **ppBitmap);
    static HRESULT Create(IWICBitmap *pBitmap, const MARGINS *pNineGrid, MIL_CHANNEL__ *const pChannel,
                          CBitmapSource **ppBitmap);
    static HRESULT Create(UINT width, UINT height, UINT dstWidth, UINT dstHeight, const void *pvPixels,
                          MIL_CHANNEL__ *const pChannel, CBitmapSource **ppBitmap);
    static HRESULT Create(const CBitmapSource *pAtlas, const RECT &rcSource, const MARGINS *pNineGrid,
                          CBitmapSource **ppBitmap);
    static HRESULT CreateCompressedBitmap(HINSTANCE hInstance, void *hTheme, int unused,
                                          MIL_CHANNEL__ *const pChannel, CBitmapSource **ppBitmap);

    bool HasSourceClip() const;
    HRESULT GetDrawNineGridInstruction(CDrawNineGridInstruction **ppInstruction);
    HRESULT CreateOrUpdateImageBrush(CResource **ppBrush, CResource **ppViewport, CResource **ppOpacity,
                                     MilStretch::Enum stretch);

    CResource *GetResource() const { return m_pResource; }

    CBitmapSource();

    CResource *m_pResource;     // +0x10 TYPE_BITMAPSOURCE (shared with the atlas for sub-images)
    int m_cx;                   // +0x18
    int m_cy;                   // +0x1C
    MARGINS m_nineGrid;         // +0x20 source nine-grid insets
    MARGINS m_outset;           // +0x30 destination outset
    MARGINS m_contentMargins;   // +0x40 TMT_CONTENTMARGINS of the frame part (set by CTopLevelWindow)
    RECT m_rcSourceClip;        // +0x50 0x80000000 in all four fields = no clip

protected:
    ~CBitmapSource() override;

    HRESULT Initialize(MIL_CHANNEL__ *const pChannel);
    HRESULT Update(IWICBitmap *pBitmap);
    HRESULT Update(HICON hIcon);
    HRESULT CreateCompressedBitmapLocal(void *pvData, ULONG cbData);
    HRESULT CreateCompressedBitmapRemote(void *pvData, ULONG cbData);
};
static_assert(offsetof(CBitmapSource, m_nineGrid) == 0x20, "CBitmapSource layout");
static_assert(offsetof(CBitmapSource, m_rcSourceClip) == 0x50, "CBitmapSource layout");
static_assert(sizeof(CBitmapSource) == 0x60, "CBitmapSource layout");

HRESULT CreateFormatConverterToPBGRA(IWICBitmapSource *pSource, IWICBitmap **ppBitmap);
