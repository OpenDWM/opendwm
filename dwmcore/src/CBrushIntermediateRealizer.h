#pragma once

// docs/CBrushIntermediateRealizer.md, CViewportAlignedIntermediateRealizer.md, CDeviceAlignedIntermediateRealizer.md: make the
// surface a tile brush renders its content into. The viewport-aligned realizer keeps the tile's own axes, so the surface can be
// tiled and cached; the device-aligned one lines up with the pixels and only covers what is drawn.

#include "CBrushIntermediateCache.h"
#include "CMILMatrix.h"
#include "CBrushRealizer.h"
#include "IMILRenderTarget.h"
#include "milcore.h"

class CDrawingContext;

class CBrushIntermediateRealizer
{
public:
    CBrushIntermediateRealizer(const BrushContext *pBrushContext, const CMILMatrix *pContentToViewport,
                               const CMILMatrix *pViewportToWorld, const MilPointAndSizeD *prcViewport,
                               const BrushCachingParameters *pCaching);

protected:
    HRESULT CreateSurfaceAndContext(UINT uWidth, UINT uHeight, MilTileMode::Enum tileMode, DXGI_FORMAT format, bool fAlpha,
                                    ColorSpace colorSpace, void **ppSharedHandle, IMILRenderTargetBitmap **ppBitmap,
                                    CDrawingContext **ppContext);

    const BrushContext *m_pBrushContext;        // +0x00
    const CMILMatrix *m_pContentToViewport;     // +0x08
    const CMILMatrix *m_pViewportToWorld;       // +0x10
    const BrushCachingParameters *m_pCaching;   // +0x18
    CMilRectF m_rcViewport;                     // +0x20
};
static_assert(sizeof(CBrushIntermediateRealizer) == 0x30, "CBrushIntermediateRealizer layout");

class CViewportAlignedIntermediateRealizer : public CBrushIntermediateRealizer
{
public:
    CViewportAlignedIntermediateRealizer(const BrushContext *pBrushContext, const CMILMatrix *pContentToViewport,
                                         const CMILMatrix *pViewportToWorld, const MilPointAndSizeD *prcViewport,
                                         const BrushCachingParameters *pCaching, MilTileMode::Enum tileMode, DXGI_FORMAT format,
                                         bool fAlpha, ColorSpace colorSpace, void **ppSharedHandle);

    HRESULT Realize(IMILBitmapSource **ppBitmap, IMILRenderTargetBitmap **ppTarget, CDrawingContext **ppContext,
                    CMILMatrix *pSurfaceToWorld, int *pfEmpty);

private:
    void CalculateIdealSurfaceSpaceBaseTile(const CMILMatrix *pViewportScale, const CMILMatrix *pViewportRest,
                                            const CMILMatrix *pWorldScale, const CMILMatrix *pWorld, int *pfEmpty,
                                            MilRectF *prcTile, MilRectF *prcVisible);
    void CalculateSurfaceSizeAndMapping(MilRectF *prcTile, MilRectF *prcVisible, int *pfEmpty, UINT *puWidth, UINT *puHeight,
                                        CMILMatrix *pIdealToSurface, MilPoint2F *pptOffset);
    void CalculateSurfaceSizeAndMapping1D(UINT tileMode, float rTileMin, float rTileMax, float rVisibleMin, float rVisibleMax,
                                          int *pfEmpty, UINT *puSize, float *prScale, float *prTranslate, float *prOffset);
    void AdjustSurfaceSizeAndMapping1D(UINT uOtherSize, UINT *puSize, float *prScale, float *prTranslate);
    HRESULT CreateSurfaceAndContext(const CMILMatrix *pContentToViewport, const CMILMatrix *pViewportScale,
                                    const CMILMatrix *pWorldScale, const CMILMatrix *pIdealToSurface, UINT uWidth, UINT uHeight,
                                    IMILRenderTargetBitmap **ppTarget, CDrawingContext **ppContext);
    void CalculateSurfaceToWorldMapping(const CMILMatrix *pSurfaceToIdeal, const CMILMatrix *pViewportRest,
                                        const CMILMatrix *pWorldScale, CMILMatrix *pSurfaceToWorld);

    MilTileMode::Enum m_tileMode;   // +0x30
    DXGI_FORMAT m_format;           // +0x34
    bool m_fAlpha;                  // +0x38
    ColorSpace m_colorSpace;        // +0x3C
    void **m_ppSharedHandle;        // +0x40
};
static_assert(sizeof(CViewportAlignedIntermediateRealizer) == 0x48, "CViewportAlignedIntermediateRealizer layout");

class CDeviceAlignedIntermediateRealizer : public CBrushIntermediateRealizer
{
public:
    CDeviceAlignedIntermediateRealizer(const BrushContext *pBrushContext, const CMILMatrix *pContentToViewport,
                                       const CMILMatrix *pViewportToWorld, const MilPointAndSizeD *prcViewport, DXGI_FORMAT format,
                                       bool fAlpha, ColorSpace colorSpace, void **ppSharedHandle);

    HRESULT Realize(IMILRenderTargetBitmap **ppTarget, CDrawingContext **ppContext, CMILMatrix *pSurfaceToDevice, int *pfEmpty);

private:
    void CalculateSurfaceSizeAndMapping(MilRectF *prc, UINT *puWidth, UINT *puHeight, CMILMatrix *pDeviceToSurface);
    void CalculateSurfaceSizeAndMapping1D(float rMin, float rMax, UINT *puSize, float *prScale, float *prTranslate);
    static void AdjustSurfaceSizeAndMappingForMaxIntermediateSize1D(UINT *puSize, float *prScale, float *prTranslate);

    DXGI_FORMAT m_format;       // +0x30
    bool m_fAlpha;              // +0x34
    ColorSpace m_colorSpace;    // +0x38
    void **m_ppSharedHandle;    // +0x40
};
static_assert(sizeof(CDeviceAlignedIntermediateRealizer) == 0x48, "CDeviceAlignedIntermediateRealizer layout");
