#pragma once

// docs/CBrushIntermediateCache.md: the intermediate surface a tile brush keeps between frames (CMilTileBrushDuce +0x58), and
// the state it was rendered in. It can be reused while the requested surface is close to the stored one.

#include "MilImaging.h"
#include "CMILMatrix.h"
#include "TMilRect.h"
#include "WPF.h"

class CBrushIntermediateCache;

// How a tile brush asks for caching.
struct BrushCachingParameters
{
    CBrushIntermediateCache *pCache;    // +0x00
    CMilRectF rcBaseTile;               // +0x08 in world sampling space
    float rThresholdMinimum;            // +0x18 clamped to [0, 1]
    float rThresholdMaximum;            // +0x1C at least 1
};
static_assert(sizeof(BrushCachingParameters) == 0x20, "BrushCachingParameters layout");

struct CachedBrushRealizationState
{
    CMilRectF rcBaseTile;   // +0x00 in surface ideal space
    CMilRectF rcSurface;    // +0x10 the surface's rectangle in the same space
    CMilRectF rcTexture;    // +0x20 the surface in pixels
};
static_assert(sizeof(CachedBrushRealizationState) == 0x30, "CachedBrushRealizationState layout");

class CBrushIntermediateCache
{
public:
    DECLARE_PROCESS_HEAP_DELETE

    static HRESULT Create(CBrushIntermediateCache **ppCache);

    virtual ~CBrushIntermediateCache();     // Vtable 0x7FF4E182CE8.

    void StoreIntermediate(IMILBitmapSource *pBitmap, UINT uAdapterIndex, CachedBrushRealizationState &state);
    void FindIntermediate(UINT uAdapterIndex, const BrushCachingParameters *pParameters, const CMILMatrix *pViewboxScale,
                          const CMILMatrix &worldScale, const CMILMatrix &surfaceToIdeal, const CMilRectF &rcSurface,
                          IMILBitmapSource **ppBitmap, CachedBrushRealizationState *pState);
    // Inlined in the callers: forgets the intermediate.
    void Invalidate();

private:
    CBrushIntermediateCache() : m_pBitmap(nullptr), m_uAdapterIndex(0xFFFFFFFF) {}

    void FindValidIntermediate(UINT uAdapterIndex, IMILBitmapSource **ppBitmap);
    void CalculateCachedBrushRealizationState(const CMilRectF &rcBaseTile, const CMilRectF &rcSurface,
                                              const CMILMatrix *pViewboxScale, const CMILMatrix &worldScale,
                                              const CMILMatrix &surfaceToIdeal, CachedBrushRealizationState *pState);
    bool CanIntermediateBeReused(CMilRectF &rcBaseTile, CMilRectF &rcSurface, float rMinimum, float rMaximum);
    static bool IsDimensionWithinCachingThreshold(float rCached, float rRequested, float rMinimum, float rMaximum);

public:
    IMILBitmapSource *m_pBitmap;            // +0x08
    UINT m_uAdapterIndex;                   // +0x10 0: any
    CachedBrushRealizationState m_state;    // +0x14
};
static_assert(sizeof(CBrushIntermediateCache) == 72, "CBrushIntermediateCache layout");
