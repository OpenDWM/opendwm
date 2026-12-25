#pragma once

// docs/CHwDeviceBitmapColorSource.md: a bitmap colour source over a device texture of a device bitmap (a
// redirected window surface: its own texture, a texture shared through a handle, or a texture of the caller), with
// the valid rectangle and the display it serves. Kept in the bitmap's CHwBitmapCache list (linked through m_pNext).

#include "CHwBitmapColorSource.h"

struct IMILBitmap;

class CHwDeviceBitmapColorSource : public CHwBitmapColorSource
{
    friend class CHwBitmapCache;

public:
    static HRESULT CreateForTexture(CD3DDeviceLevel1 *pDevice, CBitmap *pBitmap, DXGI_FORMAT fmt, DisplayId idDisplay,
                                    UINT uId, const CMilRectU &rcValid, CD3DVidMemOnlyTexture *pTexture,
                                    CHwDeviceBitmapColorSource **ppSource);
    static HRESULT CreateForSharedTexture(CD3DDeviceLevel1 *pDevice, CBitmap *pBitmap, DXGI_FORMAT fmt,
                                          DisplayId idDisplay, UINT uId, const CMilRectU &rcValid,
                                          CD3DVidMemOnlyTexture *pTexture, void *hShared,
                                          CHwDeviceBitmapColorSource **ppSource);
    static HRESULT CreateWithSharedHandle(CD3DDeviceLevel1 *pDevice, CBitmap *pBitmap, DXGI_FORMAT fmt,
                                          DisplayId idDisplay, UINT uId, const CMilRectU &rcValid,
                                          CHwDeviceBitmapColorSource **ppSource, void **phShared);

    // Vtable 0x7FF4E1758C0 (Realize is a no-op: the texture is filled by its producer).
    HRESULT Realize() override { return S_OK; }
    HRESULT GetPointerToValidSourceRects(CBitmap *pBitmap, DisplayId idDisplay, UINT &cRects,
                                         const CMilRectU *&rgRects) const override;

    void UpdateValidBounds(const CMilRectU &rcValid);
    // PORT10: OpenDWM (D7c): samples with a wrap mode's address modes for the primitive at hand (DirectComposition's
    // extend modes; Windows 7's brushes clamp). False when it cannot: a texture holding part of the bitmap, or larger
    // than it, does not wrap or mirror as the bitmap does.
    bool SetWrapModeForUse(MilBitmapWrapMode::Enum wrapMode);
    HRESULT ReadTexture();
    bool IsAdapter(LUID luid) const;
    HRESULT CopyPixelsToBitmap(const CMilRectU &rcCopy, UINT cClipRects, const CMilRectU *rgClipRects,
                               IMILBitmap *pBitmap);

    CHwDeviceBitmapColorSource(CD3DDeviceLevel1 *pDevice, const D3D10_TEXTURE2D_DESC &desc, bool fPremultiplied,
                               ColorSpace colorSpace, UINT cbTextureSize, DisplayId idDisplay, UINT uId);   // use Create*

private:
    ~CHwDeviceBitmapColorSource() override;

    static HRESULT CreateInternal(CD3DDeviceLevel1 *pDevice, CBitmap *pBitmap, DXGI_FORMAT fmt, DisplayId idDisplay,
                                  UINT uId, const CMilRectU &rcValid, CD3DVidMemOnlyTexture *pTexture,
                                  CHwDeviceBitmapColorSource **ppSource, void **phShared);
    HRESULT Init(CBitmap *pBitmap, const CacheParameters &oCacheParams, CD3DVidMemOnlyTexture *pTexture,
                 void **phShared);

public:
    UINT m_uId;                                 // +0x138 the caller's id (CHwBitmapCache::GetSharedHandle)
    void *m_hSharedHandle;                      // +0x140 the texture's shared handle (or NULL)
    CHwDeviceBitmapColorSource *m_pNext;        // +0x148 the cache's list (AddRef'd)
};
static_assert(offsetof(CHwDeviceBitmapColorSource, m_uId) == 0x138, "CHwDeviceBitmapColorSource layout");
static_assert(offsetof(CHwDeviceBitmapColorSource, m_pNext) == 0x148, "CHwDeviceBitmapColorSource layout");
static_assert(sizeof(CHwDeviceBitmapColorSource) == 0x150, "CHwDeviceBitmapColorSource layout");
