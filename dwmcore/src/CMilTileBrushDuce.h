#pragma once

// docs/CMilTileBrushDuce.md: the abstract tile brush (type 0x33): content (an image, in the only subclass
// CMilImageBrushDuce) mapped through a viewbox and viewport, tiled, with source modifications (colour key). Its
// realization is the embedded CMILBrushBitmap (+0x60). The realization methods are layer 9.

#include "CMilBrushDuce.h"
#include "CMILBrushBitmap.h"
#include "CBrushIntermediateCache.h"
#include "CMILMatrix.h"

class CMilTransformDuce;
class CDrawingContext;

class CMilTileBrushDuce : public CMilBrushDuce
{
public:
    explicit CMilTileBrushDuce(CComposition *pComposition);
    ~CMilTileBrushDuce() override;

    // Vtable 0x7FF4E177340.
    bool IsOfType(MIL_RESOURCE_TYPE type) const override;                               // +0x30
    void FreeRealizationResources() override;                                           // +0x70
    HRESULT GetBrushRealizationInternal(const BrushContext *pContext, DXGI_FORMAT format, bool fFlag,
                                        ColorSpace colorSpace, CMILBrush **ppBrush) override;  // +0x78

protected:
    virtual HRESULT DoesContainContent(BOOL *pfContent) const = 0;                      // +0x80

public:
    virtual HRESULT GetContentToViewboxScale(float *pScaleX, float *pScaleY) const;     // +0x88

protected:
    virtual HRESULT GetContentBounds(const BrushContext *pContext, CMilRectF *prcBounds) = 0;  // +0x90
    virtual HRESULT NeedsIntermediateSurfaceRealization(const BrushContext *pContext, const CMILMatrix *pWorldToSample,
                                                        const CMILMatrix *pViewboxToWorld,
                                                        const MilPointAndSizeD *pViewport, MilTileMode::Enum tileMode,
                                                        BOOL *pfIntermediate, BOOL *pfEmpty);  // +0x98
    virtual HRESULT DrawIntoBaseTile(const BrushContext *pContext, CMilRectF *prcBaseTile,
                                     CDrawingContext *pDrawingContext) = 0;              // +0xA0
    virtual HRESULT GetBaseTile(const CMILMatrix *pWorldToSample, const CMILMatrix *pViewboxToWorld,
                                const CMILMatrix *pContentToViewbox, const MilPointAndSizeD *pViewport,
                                MilTileMode::Enum tileMode, IMILBitmapSource **ppBaseTile,
                                CMILMatrix *pBaseTileToX, BOOL *pfEmpty, XSpaceDefinition *pXSpace);  // +0xA8
    virtual HRESULT GetTilePropertyResources(double *pOpacity, CMilSlaveResource **ppOpacityAnimations,
                                             CMilTransformDuce **ppTransform, CMilTransformDuce **ppRelativeTransform,
                                             MilBrushMappingMode::Enum *pViewportUnits,
                                             MilBrushMappingMode::Enum *pViewboxUnits, MilPointAndSizeD *pViewport,
                                             CMilSlaveResource **ppViewportAnimations, MilPointAndSizeD *pViewbox,
                                             CMilSlaveResource **ppViewboxAnimations, MilStretch::Enum *pStretch,
                                             MilTileMode::Enum *pTileMode, MilHorizontalAlignment::Enum *pAlignmentX,
                                             MilVerticalAlignment::Enum *pAlignmentY, double *pCacheMinimum,
                                             double *pCacheMaximum) const = 0;           // +0xB0
    virtual HRESULT GetDxSharedHandleCurrentValue(UINT displayIndex, HANDLE *phShared) const;  // +0xB8
    virtual bool IsCachingEnabled() = 0;                                                // +0xC0

public:
    friend class CTileBrushUtils;

    HRESULT ProcessSetSourceModifications(const CMilSlaveHandleTable *pTable,
                                          const MILCMD_TILEBRUSH_SETSOURCEMODIFICATIONS *pCmd);
    HRESULT GetTilePropertyCurrentValues(UINT displayIndex, float *pOpacity, const CMILMatrix **ppTransform,
                                         const CMILMatrix **ppRelativeTransform, MilBrushMappingMode::Enum *pViewportUnits,
                                         MilBrushMappingMode::Enum *pViewboxUnits, MilPointAndSizeD *pViewport,
                                         MilPointAndSizeD *pViewbox, MilStretch::Enum *pStretch, MilTileMode::Enum *pTileMode,
                                         MilHorizontalAlignment::Enum *pAlignmentX, MilVerticalAlignment::Enum *pAlignmentY,
                                         TMILFlagsEnum<MilSourceModification::FlagsEnum> *pFlags, CColorKey *pColorKey,
                                         double *pCacheMinimum, double *pCacheMaximum, HANDLE *phShared) const;
    void SetupCachingParameters(CMILMatrix &contentToViewport, CMilRectF &rcContent, double &rMinimum, double &rMaximum,
                                BrushCachingParameters &parameters);

    DXGI_FORMAT m_format;                               // +0x30 the desktop target's format at creation
    CColorKey m_colorKey;                               // +0x34
    UINT m_sourceModifications;                         // +0x54 MilSourceModification flags
    CBrushIntermediateCache *m_pIntermediateCache;      // +0x58 owned (layer 9)
    LocalMILObject<CMILBrushBitmap> m_realization;      // +0x60
};
static_assert(offsetof(CMilTileBrushDuce, m_colorKey) == 0x34, "CMilTileBrushDuce layout");
static_assert(offsetof(CMilTileBrushDuce, m_realization) == 0x60, "CMilTileBrushDuce layout");
static_assert(sizeof(CMilTileBrushDuce) == 0x150, "CMilTileBrushDuce layout");
