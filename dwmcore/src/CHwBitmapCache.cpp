// docs/CHwBitmapCache.md

#include "CHwBitmapCache.h"
#include "CBitmap.h"
#include "CBitmapOfDeviceBitmaps.h"
#include "CD3DDeviceLevel1.h"
#include "CHwDeviceBitmapColorSource.h"
#include "Instrumentation.h"

// ---- CacheEntryList --------------------------------------------------------------------------------------------------

// 0x7FF4E0DC80C CHwBitmapCache::CacheEntryList::CacheEntryList
CHwBitmapCache::CacheEntryList::CacheEntryList() : m_rgEntries(m_rgInline, ARRAYSIZE(m_rgInline))
{
}

// 0x7FF4E0DE2F8 CHwBitmapCache::CacheEntryList::~CacheEntryList
CHwBitmapCache::CacheEntryList::~CacheEntryList()
{
    for (UINT i = 0; i < m_rgEntries.GetCount(); i++)
    {
        if (m_rgEntries[i].pSource)
            m_rgEntries[i].pSource->Release();
    }
}

// 0x7FF4E0C4E10 CHwBitmapCache::CacheEntryList::CheckSizeLayoutMatch
// How entry a serves request b: Match (same layout and display, at least as large, its sub-rectangle covers b's),
// ReplaceEntry (the same, but the entry's sub-rectangle overlaps without covering), ReusableTexels (the same size,
// neither shader-wrapped, a display that serves b) or NoMatch.
CHwBitmapCache::CacheEntryList::SizeLayoutMatch CHwBitmapCache::CacheEntryList::CheckSizeLayoutMatch(
    const CHwBitmapColorSource::CacheSizeLayoutParameters &a, const CHwBitmapColorSource::CacheSizeLayoutParameters &b)
{
    SizeLayoutMatch match = NoMatch;
    if (a.uWidth != b.uWidth || a.uHeight != b.uHeight)
        return match;

    bool fSubRect = a.fOnlyContainsSubRectOfSource;
    if (!fSubRect && (UINT)(a.dlU.eLayout - 2) > 1 && (UINT)(a.dlV.eLayout - 2) > 1 &&
        (UINT)(b.dlU.eLayout - 2) > 1 && (UINT)(b.dlV.eLayout - 2) > 1)
    {
        if (a.idDisplay == DisplayId::None || b.idDisplay == a.idDisplay)
            match = ReusableTexels;
    }

    if (a.idDisplay == b.idDisplay && a.dlU.eLayout == b.dlU.eLayout && a.dlV.eLayout == b.dlV.eLayout &&
        fSubRect == b.fOnlyContainsSubRectOfSource && a.uReserved0C >= b.uReserved0C)
    {
        if (!fSubRect)
            return Match;

        const CMilRectU &ra = a.rcSourceContained;
        const CMilRectU &rb = b.rcSourceContained;
        if (ra.right > ra.left && ra.bottom > ra.top && rb.right > rb.left && rb.bottom > rb.top &&
            ra.right > rb.left && rb.right > ra.left && ra.bottom > rb.top && rb.bottom > ra.top)
        {
            if (rb.right > rb.left && rb.bottom > rb.top &&
                (rb.left < ra.left || rb.top < ra.top || rb.right > ra.right || rb.bottom > ra.bottom))
                return ReplaceEntry;
            return Match;
        }
    }
    return match;
}

// 0x7FF4E0C4D00 CHwBitmapCache::CacheEntryList::GetSetBitmapColorSource
// With pSource NULL: looks for an entry that serves the request (it may adjust the request's address modes) and
// collects the entries with reusable texels; with pSource: stores it for the request. An entry with the same layout
// is replaced (and the other ones it overlapped are dropped); else a new entry is added.
void CHwBitmapCache::CacheEntryList::GetSetBitmapColorSource(CHwBitmapColorSource::CacheParameters &oParams,
                                                             CHwBitmapColorSource *&pSource,
                                                             CHwBitmapColorSource **ppReusableList)
{
    CHwBitmapColorSource::CacheSizeLayoutParameters &request = oParams.sizeLayout;
    UINT i = 0;
    SizeLayoutMatch match = NoMatch;

    if (m_rgEntries.GetCount())
    {
        for (; i < m_rgEntries.GetCount(); i++)
        {
            match = CheckSizeLayoutMatch(m_rgEntries[i].key, request);
            if (match >= ReplaceEntry)
                break;
            if (match == ReusableTexels && ppReusableList && m_rgEntries[i].pSource)
                m_rgEntries[i].pSource->AddToReusableRealizationSourceList(*ppReusableList);
        }

        if (match >= ReplaceEntry)
        {
            Entry &entry = m_rgEntries[i];
            if (pSource)
            {
                memcpy(&entry.key, &request, sizeof(entry.key));
                if (entry.pSource)
                    entry.pSource->Release();
                entry.pSource = pSource;
                if (pSource)
                    pSource->AddRef();
            }
            else if (entry.pSource)
            {
                if (match == ReplaceEntry)
                {
                    memcpy(&entry.key, &request, sizeof(entry.key));
                    entry.pSource->Release();
                    entry.pSource = nullptr;
                }
                else if (entry.pSource->IsValid())
                {
                    // The entry serves: the request takes its key (but keeps its address modes).
                    D3D10_TEXTURE_ADDRESS_MODE d3dtaU = request.dlU.d3dta;
                    D3D10_TEXTURE_ADDRESS_MODE d3dtaV = request.dlV.d3dta;
                    memcpy(&request, &entry.key, sizeof(request));
                    request.dlU.d3dta = d3dtaU;
                    request.dlV.d3dta = d3dtaV;
                    pSource = entry.pSource;
                    pSource->AddRef();
                }
                else
                {
                    entry.pSource->Release();
                    entry.pSource = nullptr;
                }
            }

            if (match == ReplaceEntry)
            {
                // Drop the later entries this one now replaces.
                for (UINT j = i + 1; j < m_rgEntries.GetCount(); j++)
                {
                    if (CheckSizeLayoutMatch(m_rgEntries[j].key, request) == ReplaceEntry)
                    {
                        if (m_rgEntries[j].pSource)
                            m_rgEntries[j].pSource->Release();
                        UINT iLast = m_rgEntries.GetCount() - 1;
                        if (j != iLast)
                        {
                            memcpy(&m_rgEntries[j], &m_rgEntries[iLast], sizeof(Entry));
                            j--;
                        }
                        m_rgEntries.SetCount(iLast);
                    }
                }
            }
            return;
        }
    }

    Entry *pEntry;
    if (SUCCEEDED(m_rgEntries.AddMultiple(1, &pEntry)))
    {
        memcpy(&pEntry->key, &request, sizeof(pEntry->key));
        pEntry->pSource = pSource;
        if (pSource)
            pSource->AddRef();
    }
}

// 0x7FF4E116638 CHwBitmapCache::CacheEntryList::KeepOnlyFullValidRealizations
// Keeps at most one full, valid realization (realized again, its bits released); drops the others. Returns whether
// one was kept.
bool CHwBitmapCache::CacheEntryList::KeepOnlyFullValidRealizations()
{
    bool fKept = false;
    for (UINT i = 0; i < m_rgEntries.GetCount(); i++)
    {
        Entry &entry = m_rgEntries[i];
        if (!entry.pSource)
            continue;
        if (entry.key.fOnlyContainsSubRectOfSource || !entry.pSource->IsValid() || fKept)
        {
            entry.pSource->ReleaseReferencesToBits(true);
            if (entry.pSource)
            {
                entry.pSource->Release();
                entry.pSource = nullptr;
            }
        }
        else if (SUCCEEDED(entry.pSource->Realize()))
        {
            entry.pSource->ReleaseReferencesToBits(false);
            fKept = true;
        }
    }
    return fKept;
}

// ---- FormatCacheEntry ------------------------------------------------------------------------------------------------

// 0x7FF4E0DC7E0 CHwBitmapCache::FormatCacheEntry::FormatCacheEntry
CHwBitmapCache::FormatCacheEntry::FormatCacheEntry() : m_fmt(DXGI_FORMAT_UNKNOWN), m_pNext(nullptr)
{
}

// 0x7FF4E0DE2C8 CHwBitmapCache::FormatCacheEntry::~FormatCacheEntry
CHwBitmapCache::FormatCacheEntry::~FormatCacheEntry()
{
    if (m_pNext)
        delete m_pNext;
}

// 0x7FF4E0C4CA8 CHwBitmapCache::FormatCacheEntry::GetSetBitmapColorSource
// The entry of the request's texture format (the first unused one takes it; a new one is chained when all differ).
void CHwBitmapCache::FormatCacheEntry::GetSetBitmapColorSource(CHwBitmapColorSource::CacheParameters &oParams,
                                                               CHwBitmapColorSource *&pSource,
                                                               CHwBitmapColorSource **ppReusableList)
{
    FormatCacheEntry *pEntry = this;
    while (pEntry->m_fmt != oParams.fmtTexture)
    {
        if (pEntry->m_fmt == DXGI_FORMAT_UNKNOWN)
        {
            pEntry->m_fmt = oParams.fmtTexture;
            break;
        }
        if (!pEntry->m_pNext)
        {
            pEntry->m_pNext = HeapNew<FormatCacheEntry>();
            if (!pEntry->m_pNext)
                return;
        }
        pEntry = pEntry->m_pNext;
    }
    pEntry->m_entries.GetSetBitmapColorSource(oParams, pSource, ppReusableList);
}

// 0x7FF4E1165FC CHwBitmapCache::FormatCacheEntry::KeepOnlyFullValidRealizations
bool CHwBitmapCache::FormatCacheEntry::KeepOnlyFullValidRealizations()
{
    bool fKept = m_entries.KeepOnlyFullValidRealizations();
    if (m_pNext)
        return m_pNext->KeepOnlyFullValidRealizations() && fKept;
    return fKept;
}

// ---- CHwBitmapCache --------------------------------------------------------------------------------------------------

// 0x7FF4E0DDC10 CHwBitmapCache::CHwBitmapCache
CHwBitmapCache::CHwBitmapCache(CBitmap *pBitmap, CD3DDeviceLevel1 *pDevice)
    : m_pDevice(pDevice), m_pBitmap(pBitmap), m_pDeviceBitmapSources(nullptr), m_lastUsedContext(false)
{
    CD3DResource::Init(pDevice->GetResourceManager(), 0);
    m_pCachedSource = nullptr;
    m_pLastUsedSource = nullptr;
}

// 0x7FF4E0DE26C CHwBitmapCache::~CHwBitmapCache
CHwBitmapCache::~CHwBitmapCache()
{
    if (m_pDeviceBitmapSources)
        m_pDeviceBitmapSources->Release();
    if (m_pLastUsedSource)
        m_pLastUsedSource->Release();
}

// 0x7FF4E0DDAF0 CHwCacheablePoolBrush::CacheAddRef (folded)
HRESULT CHwBitmapCache::CacheAddRef()
{
    AddRef();
    return S_OK;
}

// 0x7FF4E0DE340 CHwBitmapCache::ReleaseD3DResources
// The device goes away: every realization is dropped.
void CHwBitmapCache::ReleaseD3DResources()
{
    m_formatEntries.~FormatCacheEntry();
    new (&m_formatEntries) FormatCacheEntry();
    if (m_pLastUsedSource)
    {
        m_pLastUsedSource->Release();
        m_pLastUsedSource = nullptr;
    }
    if (m_pDeviceBitmapSources)
    {
        m_pDeviceBitmapSources->Release();
        m_pDeviceBitmapSources = nullptr;
    }
}

// 0x7FF4E0BFA1C CHwBitmapCache::RetrieveFromBitmapSource
// The bitmap's CBitmap (when it is one) and the cache of the device in its resource cache. A source without a
// resource cache has no cache (S_OK).
HRESULT CHwBitmapCache::RetrieveFromBitmapSource(IMILBitmapSource *pBitmap, const CD3DDeviceLevel1 *pDevice,
                                                 CBitmap **ppCBitmap, CHwBitmapCache **ppCache)
{
    *ppCache = nullptr;
    *ppCBitmap = nullptr;
    IDWMCBitmapThis *pThis = nullptr;
    IMILResourceCache *pResourceCache = nullptr;

    HRESULT hr = pBitmap->QueryInterface(IID_IDWMCBitmapThis, (void **)&pThis);
    if (SUCCEEDED(hr) && pThis)
    {
        hr = pThis->GetDWMCBitmapNoRef(ppCBitmap);
        if (FAILED(hr))
            DoStackCapture(hr, 481);
    }
    if (pThis)
        pThis->Release();

    if (FAILED(hr))
        hr = pBitmap->QueryInterface(IID_IMILResourceCache, (void **)&pResourceCache);
    else
        pResourceCache = *ppCBitmap ? static_cast<IMILResourceCache *>(*ppCBitmap) : nullptr;
    if (FAILED(hr))
        return S_OK;

    ULONG index = pDevice->GetIndex();
    if (index == 0xFFFFFFFF)
    {
        hr = E_FAIL;
    }
    else if (pResourceCache)
    {
        IMILCacheableResource *pResource = nullptr;
        hr = pResourceCache->GetResource(index, &pResource);
        *ppCache = pResource ? static_cast<CHwBitmapCache *>(pResource) : nullptr;
    }
    if (!*ppCBitmap && pResourceCache)
        pResourceCache->Release();
    return hr;
}

// 0x7FF4E0DDB08 CHwBitmapCache::GetCache
// The bitmap's cache for the device, made and stored on first use. Without fSetResourceRequired a cache the bitmap
// would not store is still returned.
HRESULT CHwBitmapCache::GetCache(CD3DDeviceLevel1 *pDevice, CBitmap *pBitmap, IMILResourceCache *pResourceCache,
                                 bool fSetResourceRequired, CHwBitmapCache **ppCache)
{
    HRESULT hr;
    UINT line;
    ULONG index = pDevice->GetIndex();
    CHwBitmapCache *pCache = nullptr;

    if (index == 0xFFFFFFFF)
    {
        hr = E_FAIL;
        line = 708;
        goto Error;
    }
    if (pBitmap)
    {
        pResourceCache = static_cast<IMILResourceCache *>(pBitmap);
    }
    else if (!pResourceCache)
    {
        hr = E_NOTIMPL;
        line = 727;
        goto Error;
    }

    {
        IMILCacheableResource *pResource = nullptr;
        hr = pResourceCache->GetResource(index, &pResource);
        if (FAILED(hr))
        {
            line = 742;
            goto Error;
        }
        pCache = pResource ? static_cast<CHwBitmapCache *>(pResource) : nullptr;
    }

    if (!pCache)
    {
        pCache = HeapNew<CHwBitmapCache>(pBitmap, pDevice);
        if (!pCache)
        {
            hr = E_OUTOFMEMORY;
            line = 760;
            goto Error;
        }
        pCache->AddRef();
        hr = pResourceCache->SetResource(index, static_cast<IMILCacheableResource *>(pCache));
        if (FAILED(hr))
        {
            DoStackCapture(hr, 767);
            if (fSetResourceRequired)
                goto Cleanup;
            hr = S_OK;
        }
    }
    *ppCache = pCache;
    pCache = nullptr;
    goto Cleanup;

Error:
    DoStackCapture(hr, line);
    return hr;

Cleanup:
    if (pCache)
        pCache->Release();
    return hr;
}

// 0x7FF4E0C4B50 CHwBitmapCache::GetBitmapColorSource
// From the bitmap's cache (made when needed); without one a new, uncached source.
HRESULT CHwBitmapCache::GetBitmapColorSource(CD3DDeviceLevel1 *pDevice, IMILBitmapSource *pBitmap, CBitmap *pCBitmap,
                                             CHwBitmapColorSource::CacheParameters &oParams,
                                             const CHwBitmapColorSource::CacheContextParameters &oContext,
                                             CHwBitmapCache *pCache, CHwBitmapColorSource *&pSource,
                                             CHwBitmapColorSource *&pReusableList, IMILResourceCache *pResourceCache)
{
    HRESULT hr;
    if (pCache)
    {
        pCache->AddRef();
    }
    else
    {
        hr = GetCache(pDevice, pCBitmap, pResourceCache, false, &pCache);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 230);
            pReusableList = nullptr;
            hr = CHwBitmapColorSource::Create(pDevice, pCBitmap, oParams, false, &pSource);
            if (FAILED(hr))
                DoStackCapture(hr, 249);
            goto Cleanup;
        }
    }

    hr = pCache->ChooseBitmapColorSource(pBitmap, oParams, oContext, pSource, pReusableList);
    if (FAILED(hr))
        DoStackCapture(hr, 239);

Cleanup:
    if (pCache)
        pCache->Release();
    return hr;
}

// 0x7FF4E0C4BF0 CHwBitmapCache::ChooseBitmapColorSource
// A cached source of the parameters, or a new one (a copy target when there are reusable texels). The source becomes
// the last used one with its context, unless prefiltering without mip-mapping made it context-specific.
HRESULT CHwBitmapCache::ChooseBitmapColorSource(IMILBitmapSource *pBitmap,
                                                CHwBitmapColorSource::CacheParameters &oParams,
                                                const CHwBitmapColorSource::CacheContextParameters &oContext,
                                                CHwBitmapColorSource *&pSource, CHwBitmapColorSource *&pReusableList)
{
    HRESULT hr = S_OK;
    pSource = nullptr;
    pReusableList = nullptr;

    if (m_pCachedSource != pBitmap)
    {
        if (m_pCachedSource)
        {
            m_formatEntries.~FormatCacheEntry();
            new (&m_formatEntries) FormatCacheEntry();
        }
        m_pCachedSource = pBitmap;
    }

    m_formatEntries.GetSetBitmapColorSource(oParams, pSource, &pReusableList);
    if (m_pDeviceBitmapSources)
        AddDeviceBitmapColorSourcesToReusableList(pReusableList);

    if (!pSource)
    {
        bool fCreateAsRenderTarget = false;
        if (pReusableList)
            fCreateAsRenderTarget = (pReusableList->m_desc.BindFlags & D3D10_BIND_RENDER_TARGET) != 0;
        hr = CHwBitmapColorSource::Create(m_pDevice, m_pBitmap, oParams, fCreateAsRenderTarget, &pSource);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 961);
            return hr;
        }
        m_formatEntries.GetSetBitmapColorSource(oParams, pSource, nullptr);
    }

    if (m_pLastUsedSource == pSource)
    {
        m_lastUsedContext.wrapMode = oContext.wrapMode;
    }
    else
    {
        if (m_pLastUsedSource)
            m_pLastUsedSource->Release();
        if (!oContext.fPrefilterEnable || DoesUseMipMapping(oContext.interpolationMode))
        {
            m_pLastUsedSource = pSource;
            memcpy(&m_lastUsedContext, &oContext, sizeof(m_lastUsedContext));
            pSource->AddRef();
        }
        else
        {
            m_pLastUsedSource = nullptr;
        }
    }
    return hr;
}

// 0x7FF4E0C11C0 CHwBitmapCache::TryForDeviceBitmapOrLastUsedBitmapColorSource
void CHwBitmapCache::TryForDeviceBitmapOrLastUsedBitmapColorSource(
    const CHwBitmapColorSource::CacheContextParameters &oContext,
    CDelayComputedBounds<CoordinateSpace::RealizationSampling> &rcBounds, CMILBrushBitmap *pBrush,
    CHwBitmapColorSource *&pSource, CHwBitmapColorSource *&pReusableList)
{
    pSource = nullptr;
    if (m_pDeviceBitmapSources)
    {
        TryForDeviceBitmapColorSource(oContext, rcBounds, pBrush, pSource);
        if (pSource)
            return;
    }
    TryForLastUsedBitmapColorSource(oContext, rcBounds, pBrush, pSource, pReusableList);
}

// 0x7FF4E0C5298 CHwBitmapCache::TryForLastUsedBitmapColorSource
// The last used source serves when the context is the same (brush, its uniqueness, sampling, target format, alpha,
// colour space, wrap mode, colour key, display) and it covers what the primitive samples.
void CHwBitmapCache::TryForLastUsedBitmapColorSource(const CHwBitmapColorSource::CacheContextParameters &oContext,
                                                     CDelayComputedBounds<CoordinateSpace::RealizationSampling> &rcBounds,
                                                     CMILBrushBitmap *pBrush, CHwBitmapColorSource *&pSource,
                                                     CHwBitmapColorSource *&pReusableList)
{
    UNREFERENCED_PARAMETER(pBrush);
    CHwBitmapColorSource *pLast = m_pLastUsedSource;
    if (!pLast)
        return;

    const CHwBitmapColorSource::CacheContextParameters &last = m_lastUsedContext;
    if (oContext.uBrushUniqueness != last.uBrushUniqueness || last.fPrefilterEnable != oContext.fPrefilterEnable)
        return;
    if (DoesUseMipMapping(oContext.interpolationMode) != DoesUseMipMapping(last.interpolationMode) ||
        last.pBrush != oContext.pBrush || last.fmtTarget != oContext.fmtTarget ||
        last.fTargetHasAlpha != oContext.fTargetHasAlpha || last.targetColorSpace != oContext.targetColorSpace ||
        last.wrapMode != oContext.wrapMode)
        return;
    if (last.fColorKey != oContext.fColorKey || (last.fColorKey == true && !(last.colorKey == oContext.colorKey)))
        return;
    if (pLast->m_idAssociatedDisplay != DisplayId::None && oContext.idTargetDisplay != pLast->m_idAssociatedDisplay)
        return;

    CHwBitmapColorSource::RequiredBoundsCheck eCheck = CHwBitmapColorSource::CheckRequired;
    if (m_pBitmap && m_pBitmap->SourceState() == CBitmap::SourceState_DeviceBitmaps)
        eCheck = CHwBitmapColorSource::CheckCachedAndUpdate;
    if (pLast->CheckRequiredRealizationBounds(rcBounds, oContext.interpolationMode, oContext.wrapMode, eCheck))
    {
        pSource = pLast;
        pSource->AddRef();
        if (m_pDeviceBitmapSources)
            AddDeviceBitmapColorSourcesToReusableList(pReusableList);
    }
}

// 0x7FF4E0F4B54 CHwBitmapCache::TryForDeviceBitmapColorSource
// A device bitmap's texture that serves the primitive: the single contributor to the sampled area (by texels, then by
// the float bounds), or for other bitmaps any device source whose cached texels cover it.
void CHwBitmapCache::TryForDeviceBitmapColorSource(const CHwBitmapColorSource::CacheContextParameters &oContext,
                                                   CDelayComputedBounds<CoordinateSpace::RealizationSampling> &rcBounds,
                                                   CMILBrushBitmap *pBrush, CHwBitmapColorSource *&pSource)
{
    UNREFERENCED_PARAMETER(pBrush);
    CHwDeviceBitmapColorSource *pContributor = nullptr;

    if (m_pBitmap->SourceState() == CBitmap::SourceState_DeviceBitmaps)
    {
        CBitmapOfDeviceBitmaps *pDeviceBitmap = static_cast<CBitmapOfDeviceBitmaps *>(m_pBitmap);
        CMilRectU rcMinimum;
        if (!CHwBitmapColorSource::ComputeMinimumRealizationBounds(
                pDeviceBitmap ? static_cast<IMILBitmapSource *>(pDeviceBitmap->GetIMILBitmap()) : nullptr, rcBounds,
                oContext, &rcMinimum))
            return;

        // The float bounds (the binary leaves the inverse matrix's first values there when they cannot be computed).
        MILMatrix3x2 matInverse = {};
        if (!rcBounds.m_fComputed)
        {
            const CBaseMatrix &m = rcBounds.m_pmatBitmapToXSpace->matBitmapSpaceToXSpace;
            if (matInverse.SetInverse(m.m[0], m.m[1], m.m[4], m.m[5], m.m[12], m.m[13]))
            {
                matInverse.Transform2DBounds(rcBounds.m_rcXSpaceBounds, rcBounds.m_rcBounds);
                rcBounds.m_fComputed = true;
            }
        }
        CMilRectF rcFloat;
        if (rcBounds.m_fComputed)
            memcpy(&rcFloat, &rcBounds.m_rcBounds, sizeof(MilRectF));
        else
            memcpy(&rcFloat, &matInverse, sizeof(MilRectF));

        if (!pDeviceBitmap->GetSingleContributorToRealizationAreaNoRef(rcMinimum, pContributor) &&
            !pDeviceBitmap->GetSingleContributorToRealizationAreaNoRef(rcFloat, pContributor))
            return;
    }

    for (CHwDeviceBitmapColorSource *p = m_pDeviceBitmapSources; p; p = p->m_pNext)
    {
        if (p->m_idAssociatedDisplay != DisplayId::None && oContext.idTargetDisplay != p->m_idAssociatedDisplay)
            continue;
        if (pContributor)
        {
            if (p != pContributor)
                continue;
        }
        else if (!p->CheckRequiredRealizationBounds(rcBounds, oContext.interpolationMode, oContext.wrapMode,
                                                    CHwBitmapColorSource::CheckPossibleRealization))
        {
            continue;
        }
        // PORT10: the primitive's address modes (OpenDWM's extend modes, D7c); a source that cannot wrap as asked
        // leaves the bitmap to a realization of its own.
        if (!p->SetWrapModeForUse(oContext.wrapMode))
            continue;
        pSource = p;
        p->AddRef();
        return;
    }
}

// 0x7FF4E15B920 CHwBitmapCache::AddDeviceBitmapColorSourcesToReusableList
void CHwBitmapCache::AddDeviceBitmapColorSourcesToReusableList(CHwBitmapColorSource *&pReusableList) const
{
    for (CHwDeviceBitmapColorSource *p = m_pDeviceBitmapSources; p; p = p->m_pNext)
    {
        if (p->IsValid())
            p->AddToReusableRealizationSourceList(pReusableList);
    }
}

// 0x7FF4E1165F0 CHwBitmapCache::KeepOnlyFullValidRealizations
bool CHwBitmapCache::KeepOnlyFullValidRealizations()
{
    return m_formatEntries.KeepOnlyFullValidRealizations();
}

// 0x7FF4E10F2EC CHwBitmapCache::LookupDeviceBCSInfoById
CHwDeviceBitmapColorSource *CHwBitmapCache::LookupDeviceBCSInfoById(UINT uId) const
{
    CHwDeviceBitmapColorSource *p = m_pDeviceBitmapSources;
    while (p && p->m_uId != uId)
        p = p->m_pNext;
    return p;
}

// 0x7FF4E10F2C4 CHwBitmapCache::GetSharedHandle
// The shared texture of a device source for the display that holds the required texels.
void *CHwBitmapCache::GetSharedHandle(UINT uId, DisplayId idDisplay, const CMilRectU &rcRequired,
                                      DXGI_FORMAT *pfmt) const
{
    CHwDeviceBitmapColorSource *p = LookupDeviceBCSInfoById(uId);
    if (p && p->m_idAssociatedDisplay == idDisplay)
    {
        if (rcRequired.right <= rcRequired.left || rcRequired.bottom <= rcRequired.top ||
            (rcRequired.left >= p->m_rcPrefilteredBitmap.left && rcRequired.top >= p->m_rcPrefilteredBitmap.top &&
             rcRequired.right <= p->m_rcPrefilteredBitmap.right && rcRequired.bottom <= p->m_rcPrefilteredBitmap.bottom))
        {
            *pfmt = p->m_desc.Format;
            return p->m_hSharedHandle;
        }
    }
    return nullptr;
}

// 0x7FF4E0EE0CC CHwBitmapCache::CreateColorSourceForTexture
HRESULT CHwBitmapCache::CreateColorSourceForTexture(DXGI_FORMAT fmt, UINT uId, DisplayId idDisplay,
                                                    const CMilRectU &rcValid, CD3DVidMemOnlyTexture *pTexture,
                                                    CHwDeviceBitmapColorSource **ppSource)
{
    HRESULT hr = CHwDeviceBitmapColorSource::CreateForTexture(m_pDevice, m_pBitmap, fmt, idDisplay, uId, rcValid,
                                                              pTexture, ppSource);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 1197);
        return hr;
    }
    (*ppSource)->m_pNext = m_pDeviceBitmapSources;
    m_pDeviceBitmapSources = *ppSource;
    (*ppSource)->AddRef();
    return hr;
}

// 0x7FF4E15B96C CHwBitmapCache::CreateColorSourceForSharedTexture
HRESULT CHwBitmapCache::CreateColorSourceForSharedTexture(DXGI_FORMAT fmt, UINT uId, DisplayId idDisplay,
                                                          const CMilRectU &rcValid, CD3DVidMemOnlyTexture *pTexture,
                                                          void *hShared, CHwDeviceBitmapColorSource **ppSource)
{
    HRESULT hr = CHwDeviceBitmapColorSource::CreateForSharedTexture(m_pDevice, m_pBitmap, fmt, idDisplay, uId,
                                                                    rcValid, pTexture, hShared, ppSource);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 1249);
        return hr;
    }
    (*ppSource)->m_pNext = m_pDeviceBitmapSources;
    m_pDeviceBitmapSources = *ppSource;
    (*ppSource)->AddRef();
    return hr;
}

// 0x7FF4E10F4FC CHwBitmapCache::CreateSharedColorSource
HRESULT CHwBitmapCache::CreateSharedColorSource(DXGI_FORMAT fmt, UINT uId, DisplayId idDisplay,
                                                const CMilRectU &rcValid, CHwDeviceBitmapColorSource *&pSource,
                                                void **const phShared)
{
    HRESULT hr = CHwDeviceBitmapColorSource::CreateWithSharedHandle(m_pDevice, m_pBitmap, fmt, idDisplay, uId,
                                                                    rcValid, &pSource, phShared);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 1147);
        return hr;
    }
    pSource->m_pNext = m_pDeviceBitmapSources;
    m_pDeviceBitmapSources = pSource;
    pSource->AddRef();
    return hr;
}
