#pragma once

#include "CVisual.h"

class CBitmapSource;

// CImage dirty bits.
enum : DWORD
{
    CIMAGE_DIRTY_BITMAP   = 0x1000,
    CIMAGE_DIRTY_VIEWPORT = 0x2000,
};

// docs/CImage.md: a visual showing a bitmap, either as a nine-grid or (with a geometry) as an image brush filling
// that geometry. In brush mode the opacity and viewport are separate resources bound to the brush.
class CImage : public CVisual
{
public:
    static HRESULT Create(MIL_CHANNEL__ *const pChannel, CImage **ppImage);

    HRESULT ValidateVisual() override;
    void Hide() override;

    HRESULT SetBitmapSource(CBitmapSource *pBitmap);
    HRESULT SetGeometry(CResource *pGeometry);
    void SetViewPort(const MilPointAndSizeL *pViewport);
    HRESULT UpdateBitmap();
    HRESULT UpdateViewPort();

protected:
    CImage();
    ~CImage() override;

    HRESULT Initialize(MIL_CHANNEL__ *const pChannel) override;
    HRESULT UpdateOpacity() override;

    template <typename T, typename... Args> friend T *HeapNew(Args... args);

public:
    CBitmapSource *m_pBitmap;       // +0xE0
    CResource *m_pGeometry;         // +0xE8 NULL = nine-grid mode
    CResource *m_pImageBrush;       // +0xF0
    CResource *m_pViewport;         // +0xF8 TYPE_RECTRESOURCE
    CResource *m_pOpacity;          // +0x100 TYPE_DOUBLERESOURCE
    MilPointAndSizeL m_viewport;    // +0x108 a zero size means the visual's size
};
static_assert(offsetof(CImage, m_viewport) == 0x108, "CImage layout");
static_assert(sizeof(CImage) == 0x118, "CImage layout");
