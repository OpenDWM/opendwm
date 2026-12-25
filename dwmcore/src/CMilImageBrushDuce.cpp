// docs/CMilImageBrushDuce.md

#include "CMilImageBrushDuce.h"
#include "CDrawingContext.h"
#include "CMilCachedVisualImageDuce.h"
#include "CMilSlaveHandleTable.h"

// 0x7FF4E0E5984 CMilImageBrushDuce::~CMilImageBrushDuce
CMilImageBrushDuce::~CMilImageBrushDuce()
{
    UnRegisterNotifiers();
}

// 0x7FF4E0C7B1C CMilImageBrushDuce::IsOfType
bool CMilImageBrushDuce::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_IMAGEBRUSH || type == TYPE_TILEBRUSH || type == TYPE_BRUSH;
}

// 0x7FF4E0E55F0 CMilImageBrushDuce::UnRegisterNotifiers
void CMilImageBrushDuce::UnRegisterNotifiers()
{
    UnRegisterNotifier(m_pTransform);
    UnRegisterNotifier(m_pRelativeTransform);
    UnRegisterNotifier(m_pImageSource);
    UnRegisterNotifier(m_pOpacityAnimations);
    UnRegisterNotifier(m_pViewportAnimations);
    UnRegisterNotifier(m_pViewboxAnimations);
}

// 0x7FF4E0BA48C CMilImageBrushDuce::NeedsBounds (the folded `return true`)
bool CMilImageBrushDuce::NeedsBounds(const BrushContext *pContext) const
{
    UNREFERENCED_PARAMETER(pContext);
    return true;
}

// 0x7FF4E0CBE30 CMilImageBrushDuce::FreeRealizationResources
// Only a realization of dynamic content is dropped.
void CMilImageBrushDuce::FreeRealizationResources()
{
    if (m_fDynamicContent)
        CMilTileBrushDuce::FreeRealizationResources();
}

// 0x7FF4E0EE2C8 CMilImageBrushDuce::DoesContainContent
HRESULT CMilImageBrushDuce::DoesContainContent(BOOL *pfContent) const
{
    *pfContent = FALSE;
    if (m_pImageSource && m_pImageSource->HasContent())
        *pfContent = TRUE;
    return S_OK;
}

// 0x7FF4E0EE424 CMilImageBrushDuce::GetContentToViewboxScale
// 96 / dpi of the image source; a dpi that is (about) 0 or negative counts as 96.
HRESULT CMilImageBrushDuce::GetContentToViewboxScale(float *pScaleX, float *pScaleY) const
{
    double dpiX = 0.0;
    double dpiY = 0.0;
    HRESULT hr = m_pImageSource->GetResolution(&dpiX, &dpiY);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 234);
        return hr;
    }

    // The tolerance is 96 * 2^-24 (the float at 0x7FF4E18CF04).
    const float rTolerance = static_cast<float>(fabs(96.0)) * 5.96046448e-08f;
    float x = static_cast<float>(dpiX);
    float y = static_cast<float>(dpiY);
    if (rTolerance >= static_cast<float>(fabs(static_cast<double>(x))) || 0.0f > x)
        x = 96.0f;
    if (rTolerance >= static_cast<float>(fabs(static_cast<double>(y))) || 0.0f > y)
        y = 96.0f;
    *pScaleX = 96.0f / x;
    *pScaleY = 96.0f / y;
    return hr;
}

// 0x7FF4E0EE310 CMilImageBrushDuce::GetTilePropertyResources
HRESULT CMilImageBrushDuce::GetTilePropertyResources(double *pOpacity, CMilSlaveResource **ppOpacityAnimations,
                                                     CMilTransformDuce **ppTransform,
                                                     CMilTransformDuce **ppRelativeTransform,
                                                     MilBrushMappingMode::Enum *pViewportUnits,
                                                     MilBrushMappingMode::Enum *pViewboxUnits,
                                                     MilPointAndSizeD *pViewport,
                                                     CMilSlaveResource **ppViewportAnimations,
                                                     MilPointAndSizeD *pViewbox,
                                                     CMilSlaveResource **ppViewboxAnimations,
                                                     MilStretch::Enum *pStretch, MilTileMode::Enum *pTileMode,
                                                     MilHorizontalAlignment::Enum *pAlignmentX,
                                                     MilVerticalAlignment::Enum *pAlignmentY, double *pCacheMinimum,
                                                     double *pCacheMaximum) const
{
    *pOpacity = m_opacity;
    *ppOpacityAnimations = m_pOpacityAnimations;
    *ppTransform = m_pTransform;
    *ppRelativeTransform = m_pRelativeTransform;
    *pViewportUnits = m_viewportUnits;
    *pViewboxUnits = m_viewboxUnits;
    *pViewport = m_viewport;
    *ppViewportAnimations = m_pViewportAnimations;
    *pViewbox = m_viewbox;
    *ppViewboxAnimations = m_pViewboxAnimations;
    *pStretch = m_stretch;
    *pTileMode = m_tileMode;
    *pAlignmentX = m_alignmentX;
    *pAlignmentY = m_alignmentY;
    *pCacheMinimum = m_cacheInvalidationThresholdMinimum;
    *pCacheMaximum = m_cacheInvalidationThresholdMaximum;
    return S_OK;
}

// 0x7FF4E0EF450 CMilImageBrushDuce::IsCachingEnabled
bool CMilImageBrushDuce::IsCachingEnabled()
{
    return m_cachingHint == MilCachingHint::Cache;
}

// 0x7FF4E0E56B0 CMilImageBrushDuce::ProcessUpdate
HRESULT CMilImageBrushDuce::ProcessUpdate(CMilSlaveHandleTable *pTable, const MILCMD_IMAGEBRUSH *pCmd)
{
    HRESULT hr = S_OK;
    MILCMD_IMAGEBRUSH cmd = *pCmd;

    UnRegisterNotifiers();

    m_opacity = cmd.opacity;
    if (cmd.hOpacityAnimations)
    {
        m_pOpacityAnimations =
            static_cast<CMilSlaveDouble *>(pTable->GetResource(cmd.hOpacityAnimations, TYPE_DOUBLERESOURCE));
        if (!m_pOpacityAnimations)
            IFCFAIL(UCEERR_MALFORMEDPACKET, 2582);
    }
    else
    {
        m_pOpacityAnimations = nullptr;
    }

    if (cmd.hTransform)
    {
        m_pTransform = static_cast<CMilTransformDuce *>(pTable->GetResource(cmd.hTransform, TYPE_TRANSFORM));
        if (!m_pTransform)
            IFCFAIL(UCEERR_MALFORMEDPACKET, 2602);
    }
    else
    {
        m_pTransform = nullptr;
    }

    if (cmd.hRelativeTransform)
    {
        m_pRelativeTransform =
            static_cast<CMilTransformDuce *>(pTable->GetResource(cmd.hRelativeTransform, TYPE_TRANSFORM));
        if (!m_pRelativeTransform)
            IFCFAIL(UCEERR_MALFORMEDPACKET, 2622);
    }
    else
    {
        m_pRelativeTransform = nullptr;
    }

    m_viewportUnits = static_cast<MilBrushMappingMode::Enum>(cmd.viewportUnits);
    m_viewboxUnits = static_cast<MilBrushMappingMode::Enum>(cmd.viewboxUnits);
    m_viewport = cmd.viewport;
    if (cmd.hViewportAnimations)
    {
        m_pViewportAnimations =
            static_cast<CMilSlaveRect *>(pTable->GetResource(cmd.hViewportAnimations, TYPE_RECTRESOURCE));
        if (!m_pViewportAnimations)
            IFCFAIL(UCEERR_MALFORMEDPACKET, 2644);
    }
    else
    {
        m_pViewportAnimations = nullptr;
    }

    m_viewbox = cmd.viewbox;
    if (cmd.hViewboxAnimations)
    {
        m_pViewboxAnimations =
            static_cast<CMilSlaveRect *>(pTable->GetResource(cmd.hViewboxAnimations, TYPE_RECTRESOURCE));
        if (!m_pViewboxAnimations)
            IFCFAIL(UCEERR_MALFORMEDPACKET, 2664);
    }
    else
    {
        m_pViewboxAnimations = nullptr;
    }

    m_stretch = static_cast<MilStretch::Enum>(cmd.stretch);
    m_tileMode = static_cast<MilTileMode::Enum>(cmd.tileMode);
    m_alignmentX = static_cast<MilHorizontalAlignment::Enum>(cmd.alignmentX);
    m_alignmentY = static_cast<MilVerticalAlignment::Enum>(cmd.alignmentY);
    m_cachingHint = static_cast<MilCachingHint::Enum>(cmd.cachingHint);
    m_cacheInvalidationThresholdMinimum = cmd.cacheInvalidationThresholdMinimum;
    m_cacheInvalidationThresholdMaximum = cmd.cacheInvalidationThresholdMaximum;
    if (cmd.hImageSource)
    {
        m_pImageSource = static_cast<CMilImageSource *>(pTable->GetResource(cmd.hImageSource, TYPE_IMAGESOURCE));
        if (!m_pImageSource)
            IFCFAIL(UCEERR_MALFORMEDPACKET, 2691);
    }
    else
    {
        m_pImageSource = nullptr;
    }

    IFC(RegisterNotifiers(pTable), 2701);

Cleanup:
    if (FAILED(hr))
        UnRegisterNotifiers();
    NotifyOnChanged(NotificationEventArgs::None);
    return hr;
}

// 0x7FF4E0E5884 CMilImageBrushDuce::RegisterNotifiers
HRESULT CMilImageBrushDuce::RegisterNotifiers(CMilSlaveHandleTable *pTable)
{
    UNREFERENCED_PARAMETER(pTable);
    HRESULT hr;
    IFC(RegisterNotifier(m_pTransform), 2725);
    IFC(RegisterNotifier(m_pRelativeTransform), 2726);
    IFC(RegisterNotifier(m_pImageSource), 2727);
    IFC(RegisterNotifier(m_pOpacityAnimations), 2728);
    IFC(RegisterNotifier(m_pViewportAnimations), 2729);
    IFC(RegisterNotifier(m_pViewboxAnimations), 2730);
Cleanup:
    return hr;
}

// 0x7FF4E0CC1FC CMilImageBrushDuce::HasRealizationContextChanged
BOOL CMilImageBrushDuce::HasRealizationContextChanged(const BrushContext *pContext) const
{
    return m_fDynamicContent
        || ((int)m_viewportUnits == 1
            && (pContext->rcBoundsD.X != m_rcLastRealizationBounds.X || pContext->rcBoundsD.Y != m_rcLastRealizationBounds.Y
                || pContext->rcBoundsD.Width != m_rcLastRealizationBounds.Width
                || pContext->rcBoundsD.Height != m_rcLastRealizationBounds.Height));
}

// 0x7FF4E0EED14 CMilImageBrushDuce::GetBrushRealizationInternal
HRESULT CMilImageBrushDuce::GetBrushRealizationInternal(const BrushContext *pContext, DXGI_FORMAT format, bool fFlag,
                                                        ColorSpace colorSpace, CMILBrush **ppBrush)
{
    HRESULT hr = CMilTileBrushDuce::GetBrushRealizationInternal(pContext, format, fFlag, colorSpace, ppBrush);
    if (FAILED(hr))
        DoStackCapture(hr, 70);
    else if (!m_fDynamicContent)
        m_rcLastRealizationBounds = pContext->rcBoundsD;
    return hr;
}

// 0x7FF4E0E9574 CMilImageBrushDuce::GetContentBounds
HRESULT CMilImageBrushDuce::GetContentBounds(const BrushContext *pContext, CMilRectF *prcBounds)
{
    HRESULT hr = m_pImageSource->GetBounds(pContext->pContentBounder, prcBounds);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 293);
        return hr;
    }

    float rScaleX, rScaleY;
    hr = GetContentToViewboxScale(&rScaleX, &rScaleY);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 295);
        return hr;
    }
    prcBounds->right = rScaleX * prcBounds->right;
    prcBounds->bottom = rScaleY * prcBounds->bottom;
    return hr;
}

// 0x7FF4E0EF340 CMilImageBrushDuce::NeedsIntermediateSurfaceRealization
// With a bitmap, none. Without one, content that is a bitmap has nothing to show, and a cached visual image is drawn into
// an intermediate.
HRESULT CMilImageBrushDuce::NeedsIntermediateSurfaceRealization(const BrushContext *pContext,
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
    IMILBitmapSource *pBitmap = nullptr;
    *pfIntermediate = FALSE;
    *pfEmpty = FALSE;

    HRESULT hr = GetBitmapCurrentValue(m_pImageSource, &pBitmap);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 342);
    }
    else
    {
        if (m_pImageSource && m_pImageSource->IsOfType(TYPE_CACHEDVISUALIMAGE))
            m_fProtectedContent = static_cast<CMilCachedVisualImageDuce *>(m_pImageSource)->m_fProtectedContent;
        else
            m_fProtectedContent = false;

        if (!pBitmap)
        {
            if (m_pImageSource->IsBitmapContent())
                *pfIntermediate = TRUE;
            else
                *pfEmpty = TRUE;
        }
    }
    if (pBitmap)
        pBitmap->Release();
    return hr;
}

// 0x7FF4E152704 CMilImageBrushDuce::DrawIntoBaseTile
HRESULT CMilImageBrushDuce::DrawIntoBaseTile(const BrushContext *pContext, CMilRectF *prcBaseTile,
                                             CDrawingContext *pDrawingContext)
{
    UNREFERENCED_PARAMETER(pContext);
    UNREFERENCED_PARAMETER(prcBaseTile);
    pDrawingContext->ApplyRenderState();
    HRESULT hr = m_pImageSource->Draw(pDrawingContext, (MilBitmapWrapMode::Enum)0);
    if (SUCCEEDED(hr))
        m_fDynamicContent = TRUE;
    else
        DoStackCapture(hr, 498);
    return hr;
}

// 0x7FF4E0EE518 CMilImageBrushDuce::GetBaseTile
HRESULT CMilImageBrushDuce::GetBaseTile(const CMILMatrix *pWorldToSample, const CMILMatrix *pViewboxToWorld,
                                        const CMILMatrix *pContentToViewbox, const MilPointAndSizeD *pViewport,
                                        MilTileMode::Enum tileMode, IMILBitmapSource **ppBaseTile,
                                        CMILMatrix *pBaseTileToX, BOOL *pfEmpty, XSpaceDefinition *pXSpace)
{
    UNREFERENCED_PARAMETER(pWorldToSample);
    UNREFERENCED_PARAMETER(pViewport);
    UNREFERENCED_PARAMETER(tileMode);
    *ppBaseTile = nullptr;
    *pfEmpty = TRUE;
    HRESULT hr = GetBitmapCurrentValue(m_pImageSource, ppBaseTile);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 426);
    }
    else
    {
        *pfEmpty = FALSE;
        *pXSpace = XSpaceIsWorldSpace;
        pBaseTileToX->SetToMultiplyResult(*pViewboxToWorld, *pContentToViewbox);
        m_fDynamicContent = m_pImageSource ? m_pImageSource->IsDynamic() : FALSE;
    }
    return hr;
}
