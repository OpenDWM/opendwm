#pragma once

// docs/CBitmapOfDeviceBitmaps.md: a bitmap made of device textures (one per display or adapter), each valid over a
// region of the bitmap: the bitmap of a texture render target and of a redirected window surface. Each update moves
// the valid area from the other textures to the one that was written; a Lock reads the textures into a system-memory
// copy as needed.

#include "CBitmap.h"
#include "DisplayId.h"
#include "DynArray.h"

class CHwDeviceBitmapColorSource;

extern int g_LockAndReadSharedSurfaceTexture;

HRESULT HrgnToRgnData(HRGN hrgn, RGNDATA **ppRgnData);

class CBitmapOfDeviceBitmaps : public CBitmap
{
public:
    // GetValidContentStateForTargetedDisplay's answer.
    enum ValidContentState
    {
        NoValidContent = 0,     // (guess: names)
        ValidContentElsewhere = 1,
        ValidContentForDisplay = 2,
    };

    struct DeviceBitmapInfo
    {
        typedef TMilRect<UINT, MilRectU, RectUniqueness::NotNeeded> Rect;

        void Construct(UINT uId, DisplayId idDisplay, void *hSurface, CHwDeviceBitmapColorSource *pSource);
        void Destruct();
        HRESULT AddValidRect(const Rect &rc, HRGN &hrgnUpdate, bool &fCovered);
        HRESULT SubtractValidRect(const Rect &rc, HRGN &hrgnUpdate);
        bool DoesIntersectValid(const Rect &rc) const;
        bool DoesIntersectValid(const TMilRect_<float, MilRectF, MilPointAndSizeF, RectUniqueness::NotNeeded> &rc) const;
        HRESULT EnsureRgnData();
        HRESULT GetPointerToValidRects(DisplayId idDisplay, UINT &cRects, const Rect *&rgRects);

        UINT m_uId;                             // +0x00
        DisplayId m_idDisplay;                  // +0x04 None: valid for every display
        void *m_hSurface;                       // +0x08 the shared handle
        CHwDeviceBitmapColorSource *m_pSource;  // +0x10 AddRef'd
        Rect m_rcValid;                         // +0x18 bounds of the valid area
        HRGN m_hrgnValid;                       // +0x28 the valid area when it is not a rectangle
        RGNDATA *m_pRgnData;                    // +0x30 m_hrgnValid's rectangles, made on demand
        Rect m_rcSysMemCopied;                  // +0x38 what the system-memory copy holds from this texture
        Rect m_rcSysMemStale;                   // +0x48 the part of that which has changed since
        bool m_fSysMemStale;                    // +0x58 the system-memory copy needs an update from this texture
    };
    static_assert(sizeof(DeviceBitmapInfo) == 0x60, "DeviceBitmapInfo layout");

    static HRESULT Create(UINT uWidth, UINT uHeight, DXGI_FORMAT format, bool fPremultiplied, ColorSpace colorSpace,
                          CBitmapOfDeviceBitmaps **ppBitmap);

    SourceStateEnum SourceState() const override;
    HRESULT STDMETHODCALLTYPE Lock(const WICRect *prcLock, DWORD flags, IMILBitmapLock **ppLock) override;
    using CBitmap::Lock;

    HRESULT SetDeviceBitmapColorSource(UINT uId, DisplayId id, void *hSurface, CHwDeviceBitmapColorSource *pSource);
    void AddUpdateRect(void *hSurface, const TMilRect<UINT, MilRectU, RectUniqueness::NotNeeded> &rc);
    void AddUpdateRect(void *hSurface, const TMilRect_<float, MilRectF, MilPointAndSizeF, RectUniqueness::NotNeeded> &rc);
    void SetDisplayRestriction(void *hSurface, DisplayId idDisplay);
    HRESULT CheckSharedResourceAccess(UINT uAccess);

    UINT GetValidCount();
    bool HasValidUnrestrictedDeviceBitmaps();
    ValidContentState GetValidContentStateForTargetedDisplay(DisplayId idDisplay);
    bool HasContributorFromDifferentAdapter(LUID luidAdapter);
    bool GetSingleContributorToRealizationAreaNoRef(const TMilRect<UINT, MilRectU, RectUniqueness::NotNeeded> &rc,
                                                    CHwDeviceBitmapColorSource *&pSource);
    bool GetSingleContributorToRealizationAreaNoRef(
        TMilRect_<float, MilRectF, MilPointAndSizeF, RectUniqueness::NotNeeded> &rc, CHwDeviceBitmapColorSource *&pSource);
    HRESULT GetPointerToValidRectsForSurface(void *hSurface, DisplayId idDisplay, UINT &cRects,
                                             const TMilRect<UINT, MilRectU, RectUniqueness::NotNeeded> *&rgRects);

    CBitmapOfDeviceBitmaps(UINT uWidth, UINT uHeight, DXGI_FORMAT format, bool fPremultiplied, ColorSpace colorSpace);   // use Create

protected:
    ~CBitmapOfDeviceBitmaps() override;

private:
    DeviceBitmapInfo *LookupSurfInfoById(UINT uId) const;
    DeviceBitmapInfo *LookupSurfInfoByHANDLE(void *hSurface) const;
    void CleanupInvalidSources();
    HRESULT PrepareSysMemBufferAsSourcePixels();
    HRESULT EnsureUpdatedSysMemBuffer(const TMilRect<UINT, MilRectU, RectUniqueness::NotNeeded> &rc);

public:
    BYTE *m_pbSysMem;                               // +0x100 the system-memory copy, made by the first Lock
    UINT m_cbStride;                                // +0x108
    UINT m_cbSysMem;                                // +0x10C
    UINT m_cbPixel;                                 // +0x110
    DynArray<DeviceBitmapInfo> m_rgInfos;           // +0x118
    DeviceBitmapInfo m_rgInlineInfos[2];            // +0x138
};
static_assert(offsetof(CBitmapOfDeviceBitmaps, m_rgInfos) == 0x118, "CBitmapOfDeviceBitmaps layout");
static_assert(offsetof(CBitmapOfDeviceBitmaps, m_rgInlineInfos) == 0x138, "CBitmapOfDeviceBitmaps layout");
static_assert(sizeof(CBitmapOfDeviceBitmaps) == 504, "CBitmapOfDeviceBitmaps layout");
