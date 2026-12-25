#pragma once

// docs/CHwBitmapCache.md: the realizations of one bitmap on one device, stored in the bitmap's resource cache under
// the device's cache index. Realizations are kept per texture format (a chain of FormatCacheEntry) and per size and
// layout (CacheEntryList); the last used one is kept apart with the context it was used in. Device bitmaps (layer 10)
// add their textures as CHwDeviceBitmapColorSource.

#include "CD3DResource.h"
#include "CHwBitmapColorSource.h"
#include "CMILCacheableResource.h"

class CHwDeviceBitmapColorSource;

class CHwBitmapCache : public CD3DResource, public CMILCacheableResource
{
public:
    // The realizations of one format, by size and layout.
    class CacheEntryList
    {
    public:
        // CheckSizeLayoutMatch's answer.
        enum SizeLayoutMatch
        {
            NoMatch = 0,
            ReusableTexels = 1,     // a different realization of the same texels (a reusable source)
            ReplaceEntry = 2,       // the same layout; the entry's sub-rectangle does not cover the request
            Match = 3,
        };

        struct Entry
        {
            CHwBitmapColorSource::CacheSizeLayoutParameters key;    // +0x00
            CHwBitmapColorSource *pSource;                          // +0x40 AddRef'd
        };
        static_assert(sizeof(Entry) == 0x48, "CacheEntryList::Entry layout");

        CacheEntryList();
        ~CacheEntryList();

        void GetSetBitmapColorSource(CHwBitmapColorSource::CacheParameters &oParams, CHwBitmapColorSource *&pSource,
                                     CHwBitmapColorSource **ppReusableList);
        bool KeepOnlyFullValidRealizations();

    private:
        static SizeLayoutMatch CheckSizeLayoutMatch(const CHwBitmapColorSource::CacheSizeLayoutParameters &a,
                                                    const CHwBitmapColorSource::CacheSizeLayoutParameters &b);

public:
        DynArray<Entry> m_rgEntries;    // +0x00
        Entry m_rgInline[4];            // +0x20
    };
    static_assert(sizeof(CacheEntryList) == 0x140, "CacheEntryList layout");

    // The realizations of one texture format; the next format's entry is chained.
    class FormatCacheEntry
    {
    public:
        DECLARE_PROCESS_HEAP_DELETE

        FormatCacheEntry();
        ~FormatCacheEntry();

        void GetSetBitmapColorSource(CHwBitmapColorSource::CacheParameters &oParams, CHwBitmapColorSource *&pSource,
                                     CHwBitmapColorSource **ppReusableList);
        bool KeepOnlyFullValidRealizations();

    private:
public:
        DXGI_FORMAT m_fmt;              // +0x00 0 until the first use
        FormatCacheEntry *m_pNext;      // +0x08 owned
        CacheEntryList m_entries;       // +0x10
    };
    static_assert(sizeof(FormatCacheEntry) == 0x150, "FormatCacheEntry layout");

    static HRESULT RetrieveFromBitmapSource(IMILBitmapSource *pBitmap, const CD3DDeviceLevel1 *pDevice,
                                            CBitmap **ppCBitmap, CHwBitmapCache **ppCache);
    static HRESULT GetCache(CD3DDeviceLevel1 *pDevice, CBitmap *pBitmap, IMILResourceCache *pResourceCache,
                            bool fSetResourceRequired, CHwBitmapCache **ppCache);
    static HRESULT GetBitmapColorSource(CD3DDeviceLevel1 *pDevice, IMILBitmapSource *pBitmap, CBitmap *pCBitmap,
                                        CHwBitmapColorSource::CacheParameters &oParams,
                                        const CHwBitmapColorSource::CacheContextParameters &oContext,
                                        CHwBitmapCache *pCache, CHwBitmapColorSource *&pSource,
                                        CHwBitmapColorSource *&pReusableList, IMILResourceCache *pResourceCache);

    void TryForDeviceBitmapOrLastUsedBitmapColorSource(
        const CHwBitmapColorSource::CacheContextParameters &oContext,
        CDelayComputedBounds<CoordinateSpace::RealizationSampling> &rcBounds, CMILBrushBitmap *pBrush,
        CHwBitmapColorSource *&pSource, CHwBitmapColorSource *&pReusableList);
    bool KeepOnlyFullValidRealizations();

    HRESULT CreateColorSourceForTexture(DXGI_FORMAT fmt, UINT uId, DisplayId idDisplay, const CMilRectU &rcValid,
                                        CD3DVidMemOnlyTexture *pTexture, CHwDeviceBitmapColorSource **ppSource);
    HRESULT CreateColorSourceForSharedTexture(DXGI_FORMAT fmt, UINT uId, DisplayId idDisplay, const CMilRectU &rcValid,
                                              CD3DVidMemOnlyTexture *pTexture, void *hShared,
                                              CHwDeviceBitmapColorSource **ppSource);
    HRESULT CreateSharedColorSource(DXGI_FORMAT fmt, UINT uId, DisplayId idDisplay, const CMilRectU &rcValid,
                                    CHwDeviceBitmapColorSource *&pSource, void **const phShared);
    void *GetSharedHandle(UINT uId, DisplayId idDisplay, const CMilRectU &rcRequired, DXGI_FORMAT *pfmt) const;

    // CD3DResource (vtable 0x7FF4E176348)
    void ReleaseD3DResources() override;

    // IMILCacheableResource (vtable 0x7FF4E17B0B8; AddRef/Release/IsValid are adjustor thunks to CD3DResource's)
    ULONG STDMETHODCALLTYPE AddRef() override { return CD3DResource::AddRef(); }
    ULONG STDMETHODCALLTYPE Release() override { return CD3DResource::Release(); }
    HRESULT CacheAddRef() override;
    // 0x7FF4E0C1240 [thunk] CHwBitmapCache::IsValid`adjustor{80}' (compiler-made)
    bool IsValid() override { return CD3DResource::IsValid(); }

    CHwBitmapCache(CBitmap *pBitmap, CD3DDeviceLevel1 *pDevice);    // use GetCache

private:
    ~CHwBitmapCache() override;

    HRESULT ChooseBitmapColorSource(IMILBitmapSource *pBitmap, CHwBitmapColorSource::CacheParameters &oParams,
                                    const CHwBitmapColorSource::CacheContextParameters &oContext,
                                    CHwBitmapColorSource *&pSource, CHwBitmapColorSource *&pReusableList);
    void TryForLastUsedBitmapColorSource(const CHwBitmapColorSource::CacheContextParameters &oContext,
                                         CDelayComputedBounds<CoordinateSpace::RealizationSampling> &rcBounds,
                                         CMILBrushBitmap *pBrush, CHwBitmapColorSource *&pSource,
                                         CHwBitmapColorSource *&pReusableList);
    void TryForDeviceBitmapColorSource(const CHwBitmapColorSource::CacheContextParameters &oContext,
                                       CDelayComputedBounds<CoordinateSpace::RealizationSampling> &rcBounds,
                                       CMILBrushBitmap *pBrush, CHwBitmapColorSource *&pSource);
    void AddDeviceBitmapColorSourcesToReusableList(CHwBitmapColorSource *&pReusableList) const;
    CHwDeviceBitmapColorSource *LookupDeviceBCSInfoById(UINT uId) const;

public:
    CD3DDeviceLevel1 *m_pDevice;                            // +0x58
    CBitmap *m_pBitmap;                                     // +0x60 not AddRef'd (the bitmap owns the cache)
    IMILBitmapSource *m_pCachedSource;                      // +0x68 the source the format entries were made for
    FormatCacheEntry m_formatEntries;                       // +0x70
    CHwDeviceBitmapColorSource *m_pDeviceBitmapSources;     // +0x1C0 the list (linked through +0x148)
    CHwBitmapColorSource *m_pLastUsedSource;                // +0x1C8 AddRef'd
    CHwBitmapColorSource::CacheContextParameters m_lastUsedContext;     // +0x1D0
};
static_assert(offsetof(CHwBitmapCache, m_pDevice) == 0x58, "CHwBitmapCache layout");
static_assert(offsetof(CHwBitmapCache, m_formatEntries) == 0x70, "CHwBitmapCache layout");
static_assert(offsetof(CHwBitmapCache, m_pDeviceBitmapSources) == 0x1C0, "CHwBitmapCache layout");
static_assert(offsetof(CHwBitmapCache, m_lastUsedContext) == 0x1D0, "CHwBitmapCache layout");
static_assert(sizeof(CHwBitmapCache) == 0x220, "CHwBitmapCache layout");
