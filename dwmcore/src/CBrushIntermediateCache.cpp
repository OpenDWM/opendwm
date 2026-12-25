// docs/CBrushIntermediateCache.md

#include "CBrushIntermediateCache.h"
#include "CBitmapOfDeviceBitmaps.h"
#include "Instrumentation.h"
#include "MilMath.h"

// 0x7FF4E153818 CBrushIntermediateCache::Create
HRESULT CBrushIntermediateCache::Create(CBrushIntermediateCache **ppCache)
{
    void *pv = WPF::g_pProcessHeap->Alloc(sizeof(CBrushIntermediateCache));
    CBrushIntermediateCache *pCache = pv ? new (pv) CBrushIntermediateCache() : nullptr;
    *ppCache = pCache;
    if (!pCache)
    {
        DoStackCapture(E_OUTOFMEMORY, 58);
        return E_OUTOFMEMORY;
    }
    return S_OK;
}

CBrushIntermediateCache::~CBrushIntermediateCache()
{
    if (m_pBitmap)
        m_pBitmap->Release();
}

void CBrushIntermediateCache::Invalidate()
{
    m_uAdapterIndex = 0xFFFFFFFF;
    if (m_pBitmap)
    {
        m_pBitmap->Release();
        m_pBitmap = nullptr;
    }
}

// 0x7FF4E153880 CBrushIntermediateCache::StoreIntermediate
void CBrushIntermediateCache::StoreIntermediate(IMILBitmapSource *pBitmap, UINT uAdapterIndex, CachedBrushRealizationState &state)
{
    if (m_pBitmap)
        m_pBitmap->Release();
    m_pBitmap = pBitmap;
    if (pBitmap)
        pBitmap->AddRef();
    m_uAdapterIndex = uAdapterIndex;
    memcpy(&m_state, &state, sizeof(m_state));
}

// 0x7FF4E1538F0 CBrushIntermediateCache::FindIntermediate
void CBrushIntermediateCache::FindIntermediate(UINT uAdapterIndex, const BrushCachingParameters *pParameters,
                                               const CMILMatrix *pViewboxScale, const CMILMatrix &worldScale,
                                               const CMILMatrix &surfaceToIdeal, const CMilRectF &rcSurface,
                                               IMILBitmapSource **ppBitmap, CachedBrushRealizationState *pState)
{
    *ppBitmap = nullptr;
    CalculateCachedBrushRealizationState(pParameters->rcBaseTile, rcSurface, pViewboxScale, worldScale, surfaceToIdeal, pState);

    IMILBitmapSource *pValid = nullptr;
    FindValidIntermediate(uAdapterIndex, &pValid);
    if (pValid)
    {
        if (CanIntermediateBeReused(pState->rcBaseTile, pState->rcSurface, pParameters->rThresholdMinimum,
                                    pParameters->rThresholdMaximum))
        {
            *ppBitmap = pValid;
            pValid = nullptr;
            memcpy(pState, &m_state, sizeof(m_state));
        }
        if (pValid)
            pValid->Release();
    }
}

// 0x7FF4E1539E0 CBrushIntermediateCache::FindValidIntermediate
void CBrushIntermediateCache::FindValidIntermediate(UINT uAdapterIndex, IMILBitmapSource **ppBitmap)
{
    *ppBitmap = nullptr;
    IMILBitmapSource *pBitmap = nullptr;
    if (!m_uAdapterIndex)
    {
        pBitmap = m_pBitmap;
    }
    else if (m_uAdapterIndex == uAdapterIndex)
    {
        // The source is the CBitmapOfDeviceBitmaps's IMILBitmap (+0x10).
        CBitmapOfDeviceBitmaps *pDeviceBitmaps = reinterpret_cast<CBitmapOfDeviceBitmaps *>(reinterpret_cast<BYTE *>(m_pBitmap) - 0x10);
        if (m_pBitmap && pDeviceBitmaps->HasValidUnrestrictedDeviceBitmaps())
            pBitmap = m_pBitmap;
    }
    if (pBitmap)
    {
        *ppBitmap = pBitmap;
        pBitmap->AddRef();
    }
}

// 0x7FF4E153A48 CBrushIntermediateCache::CalculateCachedBrushRealizationState
void CBrushIntermediateCache::CalculateCachedBrushRealizationState(const CMilRectF &rcBaseTile, const CMilRectF &rcSurface,
                                                                   const CMILMatrix *pViewboxScale, const CMILMatrix &worldScale,
                                                                   const CMILMatrix &surfaceToIdeal,
                                                                   CachedBrushRealizationState *pState)
{
    CMilRectF rc;
    if (pViewboxScale)
        pViewboxScale->Transform2DBounds(rcBaseTile, rc);
    else
        rc = rcBaseTile;
    worldScale.Transform2DBounds(rc, pState->rcBaseTile);
    surfaceToIdeal.Transform2DBounds(rcSurface, pState->rcSurface);
    pState->rcTexture = rcSurface;
}

// 0x7FF4E153AB0 CBrushIntermediateCache::CanIntermediateBeReused
// Both sizes within the thresholds, and the requested surface where the stored one's would land.
bool CBrushIntermediateCache::CanIntermediateBeReused(CMilRectF &rcBaseTile, CMilRectF &rcSurface, float rMinimum, float rMaximum)
{
    float rWidth = rcBaseTile.right - rcBaseTile.left;
    if (!IsDimensionWithinCachingThreshold(m_state.rcBaseTile.right - m_state.rcBaseTile.left, rWidth, rMinimum, rMaximum))
        return false;
    float rBottom = rcBaseTile.bottom;
    if (!IsDimensionWithinCachingThreshold(m_state.rcBaseTile.bottom - m_state.rcBaseTile.top, rBottom - rcBaseTile.top, rMinimum,
                                           rMaximum))
    {
        return false;
    }

    float rScaleX = rWidth / (m_state.rcBaseTile.right - m_state.rcBaseTile.left);
    float rScaleY = (rBottom - rcBaseTile.top) / (m_state.rcBaseTile.bottom - m_state.rcBaseTile.top);
    CMilRectF rcExpected;
    rcExpected.left = (m_state.rcSurface.left - m_state.rcBaseTile.left) * rScaleX + rcBaseTile.left;
    rcExpected.right = (m_state.rcSurface.right - m_state.rcBaseTile.left) * rScaleX + rcBaseTile.left;
    rcExpected.top = (m_state.rcSurface.top - m_state.rcBaseTile.top) * rScaleY + rcBaseTile.top;
    rcExpected.bottom = (m_state.rcSurface.bottom - m_state.rcBaseTile.top) * rScaleY + rcBaseTile.top;
    return AreTransformedRectanglesClose(&rcExpected, &rcSurface, nullptr, 0.001953125f) != 0;
}

// 0x7FF4E153BD0 CBrushIntermediateCache::IsDimensionWithinCachingThreshold
bool CBrushIntermediateCache::IsDimensionWithinCachingThreshold(float rCached, float rRequested, float rMinimum, float rMaximum)
{
    float rRatio = rRequested / rCached;
    bool fOutside = rRatio >= 1.0f ? rMaximum < rRatio : rRatio < rMinimum;
    return !fOutside;
}
