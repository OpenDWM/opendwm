#pragma once

// docs/CMilImageBrushDuce.md: a tile brush whose content is an image source (a bitmap, a cached visual image, a GDI
// sprite or a flip chain).

#include "CMilTileBrushDuce.h"
#include "CMilImageSource.h"
#include "CMilTransformDuce.h"
#include "TMilSlaveValue.h"

class CMilImageBrushDuce : public CMilTileBrushDuce
{
public:
    explicit CMilImageBrushDuce(CComposition *pComposition) : CMilTileBrushDuce(pComposition) {}
    ~CMilImageBrushDuce() override;

    // Vtable 0x7FF4E177410.
    bool IsOfType(MIL_RESOURCE_TYPE type) const override;                               // +0x30
    void UnRegisterNotifiers() override;                                                // +0x38
    BOOL HasRealizationContextChanged(const BrushContext *pContext) const override;     // +0x58
    bool NeedsBounds(const BrushContext *pContext) const override;                      // +0x68
    void FreeRealizationResources() override;                                           // +0x70
    HRESULT GetBrushRealizationInternal(const BrushContext *pContext, DXGI_FORMAT format, bool fFlag,
                                        ColorSpace colorSpace, CMILBrush **ppBrush) override;  // +0x78

protected:
    HRESULT DoesContainContent(BOOL *pfContent) const override;                         // +0x80

public:
    HRESULT GetContentToViewboxScale(float *pScaleX, float *pScaleY) const override;    // +0x88

protected:
    HRESULT GetContentBounds(const BrushContext *pContext, CMilRectF *prcBounds) override;     // +0x90
    HRESULT NeedsIntermediateSurfaceRealization(const BrushContext *pContext, const CMILMatrix *pWorldToSample,
                                                const CMILMatrix *pViewboxToWorld, const MilPointAndSizeD *pViewport,
                                                MilTileMode::Enum tileMode, BOOL *pfIntermediate,
                                                BOOL *pfEmpty) override;                // +0x98
    HRESULT DrawIntoBaseTile(const BrushContext *pContext, CMilRectF *prcBaseTile,
                             CDrawingContext *pDrawingContext) override;                // +0xA0
    HRESULT GetBaseTile(const CMILMatrix *pWorldToSample, const CMILMatrix *pViewboxToWorld,
                        const CMILMatrix *pContentToViewbox, const MilPointAndSizeD *pViewport,
                        MilTileMode::Enum tileMode, IMILBitmapSource **ppBaseTile, CMILMatrix *pBaseTileToX,
                        BOOL *pfEmpty, XSpaceDefinition *pXSpace) override;             // +0xA8
    HRESULT GetTilePropertyResources(double *pOpacity, CMilSlaveResource **ppOpacityAnimations,
                                     CMilTransformDuce **ppTransform, CMilTransformDuce **ppRelativeTransform,
                                     MilBrushMappingMode::Enum *pViewportUnits,
                                     MilBrushMappingMode::Enum *pViewboxUnits, MilPointAndSizeD *pViewport,
                                     CMilSlaveResource **ppViewportAnimations, MilPointAndSizeD *pViewbox,
                                     CMilSlaveResource **ppViewboxAnimations, MilStretch::Enum *pStretch,
                                     MilTileMode::Enum *pTileMode, MilHorizontalAlignment::Enum *pAlignmentX,
                                     MilVerticalAlignment::Enum *pAlignmentY, double *pCacheMinimum,
                                     double *pCacheMaximum) const override;              // +0xB0
    bool IsCachingEnabled() override;                                                   // +0xC0

public:
    HRESULT ProcessUpdate(CMilSlaveHandleTable *pTable, const MILCMD_IMAGEBRUSH *pCmd);
    HRESULT RegisterNotifiers(CMilSlaveHandleTable *pTable);

    BOOL m_fDynamicContent;                     // +0x150 the last realization's content can change (IsDynamic, or
                                                // drawn into the base tile)
    bool m_fProtectedContent;                      // +0x154 (guess) the cached visual image's byte +0xA2
    MilPointAndSizeD m_rcLastRealizationBounds; // +0x158
    double m_opacity;                           // +0x178
    CMilSlaveDouble *m_pOpacityAnimations;      // +0x180
    CMilTransformDuce *m_pTransform;            // +0x188
    CMilTransformDuce *m_pRelativeTransform;    // +0x190
    MilBrushMappingMode::Enum m_viewportUnits;  // +0x198
    MilBrushMappingMode::Enum m_viewboxUnits;   // +0x19C
    MilPointAndSizeD m_viewport;                // +0x1A0
    CMilSlaveRect *m_pViewportAnimations;       // +0x1C0
    MilPointAndSizeD m_viewbox;                 // +0x1C8
    CMilSlaveRect *m_pViewboxAnimations;        // +0x1E8
    MilStretch::Enum m_stretch;                 // +0x1F0
    MilTileMode::Enum m_tileMode;               // +0x1F4
    MilHorizontalAlignment::Enum m_alignmentX;  // +0x1F8
    MilVerticalAlignment::Enum m_alignmentY;    // +0x1FC
    MilCachingHint::Enum m_cachingHint;         // +0x200
    double m_cacheInvalidationThresholdMinimum; // +0x208
    double m_cacheInvalidationThresholdMaximum; // +0x210
    CMilImageSource *m_pImageSource;            // +0x218
};
static_assert(offsetof(CMilImageBrushDuce, m_fDynamicContent) == 0x150, "CMilImageBrushDuce layout");
static_assert(offsetof(CMilImageBrushDuce, m_opacity) == 0x178, "CMilImageBrushDuce layout");
static_assert(offsetof(CMilImageBrushDuce, m_viewport) == 0x1A0, "CMilImageBrushDuce layout");
static_assert(offsetof(CMilImageBrushDuce, m_cachingHint) == 0x200, "CMilImageBrushDuce layout");
static_assert(offsetof(CMilImageBrushDuce, m_pImageSource) == 0x218, "CMilImageBrushDuce layout");
static_assert(sizeof(CMilImageBrushDuce) == 0x220, "CMilImageBrushDuce layout");
