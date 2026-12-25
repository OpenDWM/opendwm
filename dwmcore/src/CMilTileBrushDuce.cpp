// docs/CMilTileBrushDuce.md

#include "CMilTileBrushDuce.h"
#include "CMilTransformDuce.h"
#include "CTileBrushUtils.h"
#include "TMilSlaveValue.h"
#include "CComposition.h"
#include "CSlaveHWndRenderTarget.h"
#include "PixelConvert.h"

// 0x7FF4E0E5A70 CMilTileBrushDuce::CMilTileBrushDuce
CMilTileBrushDuce::CMilTileBrushDuce(CComposition *pComposition) : CMilBrushDuce(pComposition)
{
    m_format = DXGI_FORMAT_UNKNOWN;
    m_sourceModifications = 0;
    m_pIntermediateCache = nullptr;

    CSlaveHWndRenderTarget *pDesktopTarget = pComposition->GetDesktopTargetNoAddRef();
    if (pDesktopTarget)
        pDesktopTarget->GetPixelFormat(&m_format);
}

// (inlined in CMilImageBrushDuce::~CMilImageBrushDuce)
CMilTileBrushDuce::~CMilTileBrushDuce()
{
    if (m_pIntermediateCache)
        delete m_pIntermediateCache;
}

// 0x7FF4E14A9F0 CMilTileBrushDuce::IsOfType
bool CMilTileBrushDuce::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_TILEBRUSH || type == TYPE_BRUSH;
}

// 0x7FF4E0E74E0 CMilTileBrushDuce::ProcessSetSourceModifications
// The colour key comes as two sRGB ARGB values.
HRESULT CMilTileBrushDuce::ProcessSetSourceModifications(const CMilSlaveHandleTable *pTable,
                                                         const MILCMD_TILEBRUSH_SETSOURCEMODIFICATIONS *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    m_sourceModifications = pCmd->sourceModifications;
    Convert_MilColorB_sRGB_To_MilColorF_scRGB(pCmd->colorKeyMin, m_colorKey.m_min);
    Convert_MilColorB_sRGB_To_MilColorF_scRGB(pCmd->colorKeyMax, m_colorKey.m_max);
    return S_OK;
}

// 0x7FF4E0E9A44 CMilTileBrushDuce::FreeRealizationResources
void CMilTileBrushDuce::FreeRealizationResources()
{
    m_realization.SetBitmap(nullptr);
}

// 0x7FF4E14FBEC CMilTileBrushDuce::GetContentToViewboxScale
HRESULT CMilTileBrushDuce::GetContentToViewboxScale(float *pScaleX, float *pScaleY) const
{
    *pScaleX = 1.0f;
    *pScaleY = 1.0f;
    return S_OK;
}

// 0x7FF4E14A9D4 CMilTileBrushDuce::NeedsIntermediateSurfaceRealization
HRESULT CMilTileBrushDuce::NeedsIntermediateSurfaceRealization(const BrushContext *pContext,
                                                               const CMILMatrix *pWorldToSample,
                                                               const CMILMatrix *pViewboxToWorld,
                                                               const MilPointAndSizeD *pViewport,
                                                               MilTileMode::Enum tileMode, BOOL *pfIntermediate,
                                                               BOOL *pfEmpty)
{
    UNREFERENCED_PARAMETER(pContext);
    UNREFERENCED_PARAMETER(pWorldToSample);
    UNREFERENCED_PARAMETER(pViewboxToWorld);
    UNREFERENCED_PARAMETER(pViewport);
    UNREFERENCED_PARAMETER(tileMode);
    *pfIntermediate = TRUE;
    *pfEmpty = FALSE;
    return S_OK;
}

// 0x7FF4E155628 CMilTileBrushDuce::GetBaseTile (the folded `return E_NOTIMPL`)
HRESULT CMilTileBrushDuce::GetBaseTile(const CMILMatrix *pWorldToSample, const CMILMatrix *pViewboxToWorld,
                                       const CMILMatrix *pContentToViewbox, const MilPointAndSizeD *pViewport,
                                       MilTileMode::Enum tileMode, IMILBitmapSource **ppBaseTile,
                                       CMILMatrix *pBaseTileToX, BOOL *pfEmpty, XSpaceDefinition *pXSpace)
{
    UNREFERENCED_PARAMETER(pWorldToSample);
    UNREFERENCED_PARAMETER(pViewboxToWorld);
    UNREFERENCED_PARAMETER(pContentToViewbox);
    UNREFERENCED_PARAMETER(pViewport);
    UNREFERENCED_PARAMETER(tileMode);
    UNREFERENCED_PARAMETER(ppBaseTile);
    UNREFERENCED_PARAMETER(pBaseTileToX);
    UNREFERENCED_PARAMETER(pfEmpty);
    UNREFERENCED_PARAMETER(pXSpace);
    return E_NOTIMPL;
}

// 0x7FF4E0EE1A8 CMilTileBrushDuce::GetDxSharedHandleCurrentValue
HRESULT CMilTileBrushDuce::GetDxSharedHandleCurrentValue(UINT displayIndex, HANDLE *phShared) const
{
    UNREFERENCED_PARAMETER(displayIndex);
    *phShared = nullptr;
    return S_OK;
}

// 0x7FF4E0EE6E0 CMilTileBrushDuce::GetTilePropertyCurrentValues
HRESULT CMilTileBrushDuce::GetTilePropertyCurrentValues(UINT displayIndex, float *pOpacity, const CMILMatrix **ppTransform,
                                                        const CMILMatrix **ppRelativeTransform, MilBrushMappingMode::Enum *pViewportUnits,
                                                        MilBrushMappingMode::Enum *pViewboxUnits, MilPointAndSizeD *pViewport,
                                                        MilPointAndSizeD *pViewbox, MilStretch::Enum *pStretch, MilTileMode::Enum *pTileMode,
                                                        MilHorizontalAlignment::Enum *pAlignmentX, MilVerticalAlignment::Enum *pAlignmentY,
                                                        TMILFlagsEnum<MilSourceModification::FlagsEnum> *pFlags, CColorKey *pColorKey,
                                                        double *pCacheMinimum, double *pCacheMaximum, HANDLE *phShared) const
{
    double rOpacity;
    CMilSlaveResource *pOpacityAnimations, *pViewportAnimations, *pViewboxAnimations;
    CMilTransformDuce *pTransform, *pRelativeTransform;
    MilPointAndSizeD rcViewport, rcViewbox;
    HRESULT hr = GetTilePropertyResources(&rOpacity, &pOpacityAnimations, &pTransform, &pRelativeTransform, pViewportUnits, pViewboxUnits,
                                          &rcViewport, &pViewportAnimations, &rcViewbox, &pViewboxAnimations, pStretch, pTileMode,
                                          pAlignmentX, pAlignmentY, pCacheMinimum, pCacheMaximum);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 609);
        return hr;
    }

    hr = GetBrushOpacity(rOpacity, pOpacityAnimations, pOpacity);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 615);
        return hr;
    }
    hr = GetMatrixCurrentValue(pTransform, ppTransform);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 618);
        return hr;
    }
    hr = GetMatrixCurrentValue(pRelativeTransform, ppRelativeTransform);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 621);
        return hr;
    }
    hr = GetRectCurrentValue(&rcViewport, pViewportAnimations, pViewport);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 626);
        return hr;
    }
    hr = GetRectCurrentValue(&rcViewbox, pViewboxAnimations, pViewbox);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 631);
        return hr;
    }

    *pFlags = TMILFlagsEnum<MilSourceModification::FlagsEnum>(m_sourceModifications);
    memcpy(pColorKey, &m_colorKey, sizeof(m_colorKey));
    hr = GetDxSharedHandleCurrentValue(displayIndex, phShared);
    if (FAILED(hr))
        DoStackCapture(hr, 638);
    return hr;
}

// 0x7FF4E14FB70 CMilTileBrushDuce::SetupCachingParameters
void CMilTileBrushDuce::SetupCachingParameters(CMILMatrix &contentToViewport, CMilRectF &rcContent, double &rMinimum, double &rMaximum,
                                               BrushCachingParameters &parameters)
{
    parameters.pCache = m_pIntermediateCache;
    contentToViewport.Transform2DBounds(rcContent, parameters.rcBaseTile);
    float rMin = (float)rMinimum;
    float rMax = (float)rMaximum;
    if (rMin < 0.0f)
        rMin = 0.0f;
    if (rMin > 1.0f)
        rMin = 1.0f;
    if (rMax < 1.0f)
        rMax = 1.0f;
    parameters.rThresholdMinimum = rMin;
    parameters.rThresholdMaximum = rMax;
}

// 0x7FF4E0EED70 CMilTileBrushDuce::GetBrushRealizationInternal
HRESULT CMilTileBrushDuce::GetBrushRealizationInternal(const BrushContext *pContext, DXGI_FORMAT format, bool fFlag,
                                                       ColorSpace colorSpace, CMILBrush **ppBrush)
{
    HRESULT hr;
    UINT line;
    const CMILMatrix *pTransform = nullptr, *pRelativeTransform = nullptr;
    CColorKey colorKey;
    CMilRectF rcContent(0.0f, 0.0f, 0.0f, 0.0f);
    IMILBitmapSource *pBaseTile = nullptr;
    int fEmpty = 0;
    BOOL fContent = FALSE;
    bool fDropCache = true;

    float rOpacity;
    MilBrushMappingMode::Enum viewportUnits, viewboxUnits;
    MilPointAndSizeD rcViewport, rcViewbox, rcContentD = {};
    MilStretch::Enum stretch;
    MilTileMode::Enum tileMode;
    MilHorizontalAlignment::Enum alignX;
    MilVerticalAlignment::Enum alignY;
    TMILFlagsEnum<MilSourceModification::FlagsEnum> sourceFlags;
    double rCacheMinimum, rCacheMaximum;
    HANDLE hShared = nullptr;
    float rScaleX, rScaleY;
    CMILMatrix matContentToViewport, matViewportToWorld, matContentToWorld, matBaseTileToX;
    BOOL fIntermediate = FALSE;
    XSpaceDefinition xSpace;

    hr = DoesContainContent(&fContent);
    if (FAILED(hr))
    {
        line = 146;
        goto Failed;
    }
    if (!fContent)
    {
        *ppBrush = nullptr;
        goto Done;
    }

    hr = GetTilePropertyCurrentValues(pContext->uAdapterIndex, &rOpacity, &pTransform, &pRelativeTransform, &viewportUnits, &viewboxUnits,
                                      &rcViewport, &rcViewbox, &stretch, &tileMode, &alignX, &alignY, &sourceFlags, &colorKey,
                                      &rCacheMinimum, &rCacheMaximum, &hShared);
    if (FAILED(hr))
    {
        line = 172;
        goto Failed;
    }

    if (format == DXGI_FORMAT_UNKNOWN)
        format = m_format;

    hr = GetContentToViewboxScale(&rScaleX, &rScaleY);
    if (FAILED(hr))
    {
        line = 187;
        goto Failed;
    }

    if ((int)viewboxUnits == 1 || IsCachingEnabled())
    {
        hr = GetContentBounds(pContext, &rcContent);
        if (FAILED(hr))
        {
            line = 198;
            goto Failed;
        }
        if (!(rcContent.left < rcContent.right) || !(rcContent.top < rcContent.bottom))
        {
            *ppBrush = nullptr;
            goto Done;
        }
        rcContentD.X = rcContent.left;
        rcContentD.Y = rcContent.top;
        rcContentD.Width = (double)rcContent.right - rcContentD.X;
        rcContentD.Height = (double)rcContent.bottom - rcContentD.Y;
    }

    CTileBrushUtils::CalculateTileBrushMapping(pTransform, pRelativeTransform, stretch, alignX, alignY, viewportUnits, viewboxUnits,
                                               &pContext->rcBoundsD, &rcContentD, rScaleX, rScaleY, &rcViewport, &rcViewbox,
                                               &matContentToViewport, &matViewportToWorld, &matContentToWorld, &fEmpty);
    if (fEmpty)
    {
        *ppBrush = nullptr;
        goto Done;
    }

    {
        BOOL fEmptyBrush = FALSE;
        hr = NeedsIntermediateSurfaceRealization(pContext, &matContentToViewport, &matViewportToWorld, &rcViewport, tileMode, &fIntermediate,
                                                 &fEmptyBrush);
        if (FAILED(hr))
        {
            line = 249;
            goto Failed;
        }
        fEmpty = fEmptyBrush;
    }
    if (fEmpty)
    {
        *ppBrush = nullptr;
        goto Done;
    }

    if (!fIntermediate)
    {
        BOOL fEmptyBrush = FALSE;
        hr = GetBaseTile(&pContext->matWorldToSample, &matContentToViewport, &matViewportToWorld, &rcViewport, tileMode, &pBaseTile,
                         &matBaseTileToX, &fEmptyBrush, &xSpace);
        if (FAILED(hr))
        {
            line = 332;
            goto Failed;
        }
        fEmpty = fEmptyBrush;
        if (fEmpty)
        {
            *ppBrush = nullptr;
            goto Done;
        }
    }
    else
    {
        BrushCachingParameters caching = {};
        bool fCaching = IsCachingEnabled();
        if (fCaching)
        {
            if (!m_pIntermediateCache)
            {
                hr = CBrushIntermediateCache::Create(&m_pIntermediateCache);
                if (FAILED(hr))
                {
                    line = 270;
                    goto Failed;
                }
            }
            SetupCachingParameters(matContentToViewport, rcContent, rCacheMinimum, rCacheMaximum, caching);
            if (IsDirty())
                m_pIntermediateCache->Invalidate();
        }

        hr = CTileBrushUtils::GetIntermediateBaseTile(this, pContext, &matContentToViewport, &matViewportToWorld, &rcViewport,
                                                      IsCachingEnabled() ? &caching : nullptr, tileMode, format, fFlag, colorSpace,
                                                      hShared ? &hShared : nullptr, &pBaseTile, &matBaseTileToX, &fEmpty, &xSpace);
        if (FAILED(hr))
        {
            line = 306;
            goto Failed;
        }
        if (fEmpty)
        {
            *ppBrush = nullptr;
            goto Done;
        }
        if (IsCachingEnabled())
            fDropCache = false;
    }

    hr = m_realization.SetBitmap(pBaseTile);
    if (FAILED(hr))
    {
        line = 352;
        goto Failed;
    }
    m_realization.SetBitmapToXSpaceTransform(&matBaseTileToX, xSpace);
    hr = m_realization.SetWrapMode((MilBitmapWrapMode::Enum)0, nullptr);
    if (FAILED(hr))
    {
        line = 359;
        goto Failed;
    }
    hr = m_realization.SetSourceModifications(sourceFlags, &colorKey.m_min, &colorKey.m_max);
    if (FAILED(hr))
    {
        line = 363;
        goto Failed;
    }
    m_realization.m_opacity = rOpacity;
    *ppBrush = static_cast<CMILBrush *>(&m_realization);
    goto Done;

Failed:
    DoStackCapture(hr, line);

Done:
    if (fDropCache && m_pIntermediateCache)
        m_pIntermediateCache->Invalidate();
    if (pBaseTile)
        pBaseTile->Release();
    return hr;
}
