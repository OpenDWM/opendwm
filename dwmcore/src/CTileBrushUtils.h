#pragma once

// docs/CTileBrushUtils.md, CBrushTypeUtils.md: the mapping of a tile brush (viewbox to viewport to world) and the intermediate
// its content is rendered into when it cannot be sampled directly.

#include "CBrushIntermediateCache.h"
#include "CBrushRealizer.h"
#include "CMILBrushBitmap.h"
#include "CMILMatrix.h"
#include "IMILRenderTarget.h"
#include "milcore.h"

class CDrawingContext;
class CMilTileBrushDuce;

class CBrushTypeUtils
{
public:
    static void GetBrushTransform(const CMILMatrix *pRelativeTransform, const CMILMatrix *pTransform, const MilPointAndSizeD *prcBounds,
                                  CMILMatrix *pResult);
    static void ConvertRelativeTransformToAbsolute(const MilPointAndSizeF *prcBounds, const CMILMatrix *pRelative, CMILMatrix *pResult);
};

class CTileBrushUtils
{
public:
    static void CalculateTileBrushMapping(const CMILMatrix *pTransform, const CMILMatrix *pRelativeTransform, MilStretch::Enum stretch,
                                          MilHorizontalAlignment::Enum alignX, MilVerticalAlignment::Enum alignY,
                                          MilBrushMappingMode::Enum viewportUnits, MilBrushMappingMode::Enum viewboxUnits,
                                          const MilPointAndSizeD *prcBounds, const MilPointAndSizeD *prcContent, float rContentScaleX,
                                          float rContentScaleY, MilPointAndSizeD *prcViewport, MilPointAndSizeD *prcViewbox,
                                          CMILMatrix *pContentToViewport, CMILMatrix *pViewportToWorld, CMILMatrix *pContentToWorld,
                                          int *pfEmpty);
    static void CalculateViewboxToViewportMapping(const MilPointAndSizeD *prcViewport, const MilPointAndSizeD *prcViewbox,
                                                  MilStretch::Enum stretch, MilHorizontalAlignment::Enum alignX,
                                                  MilVerticalAlignment::Enum alignY, CMILMatrix *pResult);
    static HRESULT GetIntermediateBaseTile(CMilTileBrushDuce *pBrush, const BrushContext *pBrushContext, const CMILMatrix *pContentToViewport,
                                           const CMILMatrix *pViewportToWorld, const MilPointAndSizeD *prcViewport,
                                           const BrushCachingParameters *pCaching, MilTileMode::Enum tileMode, DXGI_FORMAT format, bool fAlpha,
                                           ColorSpace colorSpace, void **ppSharedHandle, IMILBitmapSource **ppBaseTile, CMILMatrix *pBaseTileToX,
                                           int *pfEmpty, XSpaceDefinition *pXSpace);
    static HRESULT CreateTileBrushIntermediate(const BrushContext *pBrushContext, const CMILMatrix *pContentToViewport,
                                               const CMILMatrix *pViewportToWorld, const MilPointAndSizeD *prcViewport,
                                               const BrushCachingParameters *pCaching, MilTileMode::Enum tileMode, DXGI_FORMAT format, bool fAlpha,
                                               ColorSpace colorSpace, void **ppSharedHandle, IMILBitmapSource **ppBitmap,
                                               IMILRenderTargetBitmap **ppTarget, CDrawingContext **ppContext, CMILMatrix *pSurfaceToX,
                                               int *pfEmpty, XSpaceDefinition *pXSpace);

private:
    static void GetAbsoluteViewRectangles(MilBrushMappingMode::Enum viewportUnits, MilBrushMappingMode::Enum viewboxUnits,
                                          const MilPointAndSizeD *prcBounds, const MilPointAndSizeD *prcContent, MilPointAndSizeD *prcViewport,
                                          MilPointAndSizeD *prcViewbox, int *pfEmpty);
};
