// docs/CBrushIntermediateRealizer.md, CViewportAlignedIntermediateRealizer.md, CDeviceAlignedIntermediateRealizer.md

#include "CBrushIntermediateRealizer.h"
#include "CDrawingContext.h"
#include "CRectangle.h"
#include "MilMath.h"
#include <math.h>

// 0x7FF4E153D20 CBrushIntermediateRealizer::CBrushIntermediateRealizer
CBrushIntermediateRealizer::CBrushIntermediateRealizer(const BrushContext *pBrushContext, const CMILMatrix *pContentToViewport,
                                                       const CMILMatrix *pViewportToWorld, const MilPointAndSizeD *prcViewport,
                                                       const BrushCachingParameters *pCaching)
{
    m_pBrushContext = pBrushContext;
    m_pContentToViewport = pContentToViewport;
    m_pCaching = pCaching;
    m_pViewportToWorld = pViewportToWorld;
    m_rcViewport.left = (float)prcViewport->X;
    m_rcViewport.top = (float)prcViewport->Y;
    m_rcViewport.right = (float)(prcViewport->Width + prcViewport->X);
    m_rcViewport.bottom = (float)(prcViewport->Height + prcViewport->Y);
}

// 0x7FF4E153D7C CBrushIntermediateRealizer::CreateSurfaceAndContext
// The tile mode is unused: the surface always clamps.
HRESULT CBrushIntermediateRealizer::CreateSurfaceAndContext(UINT uWidth, UINT uHeight, MilTileMode::Enum tileMode, DXGI_FORMAT format,
                                                            bool fAlpha, ColorSpace colorSpace, void **ppSharedHandle,
                                                            IMILRenderTargetBitmap **ppBitmap, CDrawingContext **ppContext)
{
    UNREFERENCED_PARAMETER(tileMode);
    IntermediateRTUsage usage = {m_pBrushContext->fBrushIsUsedFor3D ? 3u : 1u, 0};
    HRESULT hr = m_pBrushContext->pCreator->CreateRenderTargetBitmap(uWidth, uHeight, usage, 0, &format, fAlpha, colorSpace,
                                                                     ppSharedHandle, ppBitmap);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 191);
        return hr;
    }

    D3DCOLORVALUE transparent = {0.0f, 0.0f, 0.0f, 0.0f};
    hr = (*ppBitmap)->Clear(&transparent, nullptr);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 193);
        return hr;
    }

    hr = CDrawingContext::Create(m_pBrushContext->pComposition, ppContext);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 196);
        return hr;
    }

    CMilRectF rcClip(0.0f, 0.0f, (float)uWidth + 0.0f, (float)uHeight + 0.0f);
    hr = (*ppContext)->PushClipRect(rcClip);
    if (FAILED(hr))
        DoStackCapture(hr, 212);
    return hr;
}

// 0x7FF4E152C9C CViewportAlignedIntermediateRealizer::CViewportAlignedIntermediateRealizer
CViewportAlignedIntermediateRealizer::CViewportAlignedIntermediateRealizer(
    const BrushContext *pBrushContext, const CMILMatrix *pContentToViewport, const CMILMatrix *pViewportToWorld,
    const MilPointAndSizeD *prcViewport, const BrushCachingParameters *pCaching, MilTileMode::Enum tileMode, DXGI_FORMAT format,
    bool fAlpha, ColorSpace colorSpace, void **ppSharedHandle)
    : CBrushIntermediateRealizer(pBrushContext, pContentToViewport, pViewportToWorld, prcViewport, pCaching)
{
    m_format = format;
    m_fAlpha = fAlpha;
    m_tileMode = tileMode;
    m_colorSpace = colorSpace;
    m_ppSharedHandle = ppSharedHandle;
}

// 0x7FF4E152CF8 CViewportAlignedIntermediateRealizer::Realize
HRESULT CViewportAlignedIntermediateRealizer::Realize(IMILBitmapSource **ppBitmap, IMILRenderTargetBitmap **ppTarget,
                                                      CDrawingContext **ppContext, CMILMatrix *pSurfaceToWorld, int *pfEmpty)
{
    HRESULT hr = S_OK;
    IMILBitmapSource *pCacheable = nullptr;
    UINT uAdapterIndex = m_pBrushContext->uAdapterIndex;
    *pfEmpty = 0;
    if (uAdapterIndex == 0xFFFFFFFF)
        uAdapterIndex = 0;
    *ppTarget = nullptr;
    *ppContext = nullptr;
    if (ppBitmap)
        *ppBitmap = nullptr;

    CMILMatrix matWorldScale, matWorldRest, matViewportScale, matViewportRest;
    int fInvertible;
    m_pBrushContext->matWorldToSample.DecomposeMatrixIntoScaleAndRest(&matWorldScale, &matWorldRest, &fInvertible);
    if (fInvertible && m_pViewportToWorld)
        m_pViewportToWorld->DecomposeMatrixIntoScaleAndRest(&matViewportScale, &matViewportRest, &fInvertible);
    if (!fInvertible)
    {
        *pfEmpty = 1;
        return hr;
    }

    const CMILMatrix *pViewportScale = m_pViewportToWorld ? &matViewportScale : nullptr;
    const CMILMatrix *pViewportRest = m_pViewportToWorld ? &matViewportRest : nullptr;

    CMilRectF rcTile, rcVisible;
    CalculateIdealSurfaceSpaceBaseTile(pViewportScale, pViewportRest, &matWorldScale, &m_pBrushContext->matWorldToSample, pfEmpty,
                                       &rcTile, &rcVisible);
    if (*pfEmpty)
        return hr;

    UINT uWidth, uHeight;
    CMILMatrix matIdealToSurface;
    MilPoint2F ptOffset;
    CalculateSurfaceSizeAndMapping(&rcTile, &rcVisible, pfEmpty, &uWidth, &uHeight, &matIdealToSurface, &ptOffset);
    if (*pfEmpty)
        return hr;

    CMILMatrix matSurfaceToIdeal;
    matSurfaceToIdeal.SetToInverseOfTranslateOrScale(matIdealToSurface);
    MatrixPrependTranslate2D(&matSurfaceToIdeal, -ptOffset.X, -ptOffset.Y);
    CalculateSurfaceToWorldMapping(&matSurfaceToIdeal, pViewportRest, &matWorldScale, pSurfaceToWorld);

    CMilRectF rcSurface(0.0f, 0.0f, (float)(int)uWidth, (float)(int)uHeight);
    CachedBrushRealizationState state;
    if (m_pCaching)
    {
        m_pCaching->pCache->FindIntermediate(uAdapterIndex, m_pCaching, pViewportScale, matWorldScale, matSurfaceToIdeal, rcSurface,
                                             ppBitmap, &state);
    }

    if (ppBitmap && *ppBitmap)
    {
        // The stored surface has its own mapping.
        CBaseMatrix matAdjust;
        matAdjust.InferAffineMatrix(state.rcTexture, rcSurface);
        pSurfaceToWorld->PreMultiply(matAdjust);
        *ppTarget = nullptr;
        *ppContext = nullptr;
        return hr;
    }

    {
        UINT line;
        hr = CreateSurfaceAndContext(m_pContentToViewport, pViewportScale, &matWorldScale, &matIdealToSurface, uWidth, uHeight, ppTarget,
                                     ppContext);
        if (FAILED(hr))
        {
            line = 264;
            goto Failed;
        }

        if (m_pCaching)
        {
            hr = (*ppTarget)->GetCacheableBitmapSource(&pCacheable);
            if (FAILED(hr))
            {
                line = 269;
                goto Failed;
            }
            m_pCaching->pCache->StoreIntermediate(pCacheable, uAdapterIndex, state);
        }
        goto Done;

    Failed:
        DoStackCapture(hr, line);
    }

Done:
    if (FAILED(hr))
    {
        if (*ppTarget)
        {
            (*ppTarget)->Release();
            *ppTarget = nullptr;
        }
        if (*ppContext)
        {
            (*ppContext)->Release();
            *ppContext = nullptr;
        }
        if (ppBitmap && *ppBitmap)
        {
            (*ppBitmap)->Release();
            *ppBitmap = nullptr;
        }
    }
    if (pCacheable)
        pCacheable->Release();
    return hr;
}

// 0x7FF4E1530F0 CViewportAlignedIntermediateRealizer::CalculateIdealSurfaceSpaceBaseTile
void CViewportAlignedIntermediateRealizer::CalculateIdealSurfaceSpaceBaseTile(const CMILMatrix *pViewportScale,
                                                                              const CMILMatrix *pViewportRest,
                                                                              const CMILMatrix *pWorldScale, const CMILMatrix *pWorld,
                                                                              int *pfEmpty, MilRectF *prcTile, MilRectF *prcVisible)
{
    const BrushContext *pContext = m_pBrushContext;
    CMilRectF rcVisible = pContext->rcBounds;
    const CMilRectF &rcInfinite = CMilRectF::sc_rcInfinite;
    CBaseMatrix matInverse;
    CMilRectF rc;

    if ((rcInfinite.left < pContext->rcClip.left || pContext->rcClip.right < rcInfinite.right)
        && (rcInfinite.top < pContext->rcClip.top || pContext->rcClip.bottom < rcInfinite.bottom))
    {
        if (!matInverse.Invert(*pWorld))
        {
            *pfEmpty = 1;
            return;
        }
        matInverse.Transform2DBounds(pContext->rcClip, rc);
        if (!rcVisible.Intersect(rc))
        {
            *pfEmpty = 1;
            return;
        }
    }

    if (pViewportRest)
    {
        if (!matInverse.Invert(*pViewportRest))
        {
            *pfEmpty = 1;
            return;
        }
        matInverse.Transform2DBounds(rcVisible, rcVisible);
    }

    if (pViewportScale)
        pViewportScale->Transform2DBounds(m_rcViewport, rc);
    else
        rc = m_rcViewport;

    pWorldScale->Transform2DBounds(rc, *prcTile);
    pWorldScale->Transform2DBounds(rcVisible, *prcVisible);

    // jp/jnz: a NaN edge divides by itself.
    float rDivisor = prcTile->left != 0.0f ? prcTile->left : 1.0f;
    float rRatio = (float)fabs((double)((prcTile->right - prcTile->left) / rDivisor));
    if (0.0000011920929f > rRatio)
    {
        *pfEmpty = 1;
        return;
    }
    rDivisor = prcTile->top != 0.0f ? prcTile->top : 1.0f;
    rRatio = (float)fabs((double)((prcTile->bottom - prcTile->top) / rDivisor));
    if (0.0000011920929f > rRatio)
        *pfEmpty = 1;
}

// 0x7FF4E153308 CViewportAlignedIntermediateRealizer::CalculateSurfaceSizeAndMapping
void CViewportAlignedIntermediateRealizer::CalculateSurfaceSizeAndMapping(MilRectF *prcTile, MilRectF *prcVisible, int *pfEmpty,
                                                                          UINT *puWidth, UINT *puHeight, CMILMatrix *pIdealToSurface,
                                                                          MilPoint2F *pptOffset)
{
    pIdealToSurface->SetToIdentity();
    CalculateSurfaceSizeAndMapping1D(0, prcTile->left, prcTile->right, prcVisible->left, prcVisible->right, pfEmpty, puWidth,
                                     &pIdealToSurface->m[0], &pIdealToSurface->m[12], &pptOffset->X);
    if (*pfEmpty)
        return;
    CalculateSurfaceSizeAndMapping1D(0, prcTile->top, prcTile->bottom, prcVisible->top, prcVisible->bottom, pfEmpty, puHeight,
                                     &pIdealToSurface->m[5], &pIdealToSurface->m[13], &pptOffset->Y);
    if (*pfEmpty)
        return;
    AdjustSurfaceSizeAndMapping1D(*puHeight, puWidth, &pIdealToSurface->m[0], &pIdealToSurface->m[12]);
    AdjustSurfaceSizeAndMapping1D(*puWidth, puHeight, &pIdealToSurface->m[5], &pIdealToSurface->m[13]);
}

// Rounds with saturation (cvttss2si with the range checks the binary inlines).
static inline int SaturatedInt(float r, float (*pfnRound)(float))
{
    if (r < -2147483600.0f)
        return (int)0x80000000;
    if (r >= 2147483600.0f)
        return 0x7FFFFFFF;
    return (int)pfnRound(r);
}

// 0x7FF4E15345C CViewportAlignedIntermediateRealizer::CalculateSurfaceSizeAndMapping1D
// The surface is the tile scaled to whole pixels, then cut to the pixels the visible span needs.
void CViewportAlignedIntermediateRealizer::CalculateSurfaceSizeAndMapping1D(UINT tileMode, float rTileMin, float rTileMax,
                                                                            float rVisibleMin, float rVisibleMax, int *pfEmpty,
                                                                            UINT *puSize, float *prScale, float *prTranslate,
                                                                            float *prOffset)
{
    UNREFERENCED_PARAMETER(tileMode);
    float rWidth = rTileMax - rTileMin;
    if (rWidth < 0.0f)
        rWidth = 0.0f;

    int size = SaturatedInt(rWidth, ceilf);
    if (size <= 1)
        size = 1;
    *puSize = (UINT)size;
    *prScale = (float)size / rWidth;
    *prTranslate = -(((float)size / rWidth) * rTileMin);
    *prOffset = 0.0f;

    float rTranslate = *prTranslate;
    float rMax = *prScale * rVisibleMax + *prTranslate;
    float rMin = *prScale * rVisibleMin + *prTranslate;
    int first = SaturatedInt(rMin - g_fTranslucent_Draw_Scale, floorf);
    int last = SaturatedInt(rMax + g_fTranslucent_Draw_Scale, floorf);

    if (first < 0x7FFFFFFF - size && first > size - 0x7FFFFFFF && last < 0x7FFFFFFF - size && last > size - 0x7FFFFFFF)
    {
        if (!(rMin >= 0.0f) || first < 0)
            first = 0;
        if (!((float)size > rMax) || last >= size)
            last = size - 1;
        if (first >= size || last < 0)
        {
            *pfEmpty = 1;
        }
        else
        {
            *puSize = (UINT)(last - first + 1);
            *prTranslate = rTranslate - (float)first;
        }
    }
}

// 0x7FF4E153650 CViewportAlignedIntermediateRealizer::AdjustSurfaceSizeAndMapping1D
void CViewportAlignedIntermediateRealizer::AdjustSurfaceSizeAndMapping1D(UINT uOtherSize, UINT *puSize, float *prScale, float *prTranslate)
{
    UINT uLimit = 2046;
    if (*puSize > 0x7FE)
    {
        if (uOtherSize > 0x7FE)
            uLimit = 2048;
        UINT uSize = *puSize;
        *puSize = uLimit;
        float rRatio = (float)(int)uLimit / (float)(int)uSize;
        *prScale = rRatio * *prScale;
        *prTranslate = rRatio * *prTranslate;
    }
}

// 0x7FF4E1536A4 CViewportAlignedIntermediateRealizer::CreateSurfaceAndContext
HRESULT CViewportAlignedIntermediateRealizer::CreateSurfaceAndContext(const CMILMatrix *pContentToViewport,
                                                                      const CMILMatrix *pViewportScale, const CMILMatrix *pWorldScale,
                                                                      const CMILMatrix *pIdealToSurface, UINT uWidth, UINT uHeight,
                                                                      IMILRenderTargetBitmap **ppTarget, CDrawingContext **ppContext)
{
    HRESULT hr = CBrushIntermediateRealizer::CreateSurfaceAndContext(uWidth, uHeight, m_tileMode, m_format, m_fAlpha, m_colorSpace,
                                                                     m_ppSharedHandle, ppTarget, ppContext);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 1057);
        return hr;
    }

    CMILMatrix matContentToSurface;
    memcpy(&matContentToSurface, pContentToViewport, sizeof(matContentToSurface));
    if (pViewportScale)
        matContentToSurface.Multiply(*pViewportScale);
    matContentToSurface.Multiply(*pWorldScale);
    matContentToSurface.Multiply(*pIdealToSurface);
    hr = (*ppContext)->PushTransform(&matContentToSurface, true);
    if (FAILED(hr))
        DoStackCapture(hr, 1086);
    return hr;
}

// 0x7FF4E1537B0 CViewportAlignedIntermediateRealizer::CalculateSurfaceToWorldMapping
void CViewportAlignedIntermediateRealizer::CalculateSurfaceToWorldMapping(const CMILMatrix *pSurfaceToIdeal, const CMILMatrix *pViewportRest,
                                                                          const CMILMatrix *pWorldScale, CMILMatrix *pSurfaceToWorld)
{
    memcpy(pSurfaceToWorld, pSurfaceToIdeal, sizeof(*pSurfaceToWorld));
    CBaseMatrix matInverse;
    matInverse.Invert(*pWorldScale);
    pSurfaceToWorld->Multiply(matInverse);
    if (pViewportRest)
        pSurfaceToWorld->Multiply(*pViewportRest);
}

// 0x7FF4E15287C CDeviceAlignedIntermediateRealizer::CDeviceAlignedIntermediateRealizer
CDeviceAlignedIntermediateRealizer::CDeviceAlignedIntermediateRealizer(const BrushContext *pBrushContext, const CMILMatrix *pContentToViewport,
                                                                       const CMILMatrix *pViewportToWorld, const MilPointAndSizeD *prcViewport,
                                                                       DXGI_FORMAT format, bool fAlpha, ColorSpace colorSpace,
                                                                       void **ppSharedHandle)
    : CBrushIntermediateRealizer(pBrushContext, pContentToViewport, pViewportToWorld, prcViewport, nullptr)
{
    m_fAlpha = fAlpha;
    m_colorSpace = colorSpace;
    m_format = format;
    m_ppSharedHandle = ppSharedHandle;
}

// 0x7FF4E1528C4 CDeviceAlignedIntermediateRealizer::Realize
HRESULT CDeviceAlignedIntermediateRealizer::Realize(IMILRenderTargetBitmap **ppTarget, CDrawingContext **ppContext,
                                                    CMILMatrix *pSurfaceToDevice, int *pfEmpty)
{
    HRESULT hr = S_OK;
    CBaseMatrix matViewportToDevice;
    matViewportToDevice.SetToMultiplyResult(*m_pViewportToWorld, m_pBrushContext->matWorldToSample);

    CParallelogram parallelogram;
    parallelogram.m_figure.Set(m_rcViewport);
    parallelogram.m_figure.Transform(&matViewportToDevice);

    CMilRectF rcBounds;
    m_pBrushContext->matWorldToSample.Transform2DBounds(m_pBrushContext->rcBounds, rcBounds);
    CMilRectF rcSurface = rcBounds;
    if (rcSurface.Intersect(m_pBrushContext->rcClip))
    {
        parallelogram.m_figure.GetBounds(rcBounds);
        if (rcSurface.Intersect(rcBounds))
        {
            UINT uWidth, uHeight;
            CMILMatrix matDeviceToSurface;
            CalculateSurfaceSizeAndMapping(&rcSurface, &uWidth, &uHeight, &matDeviceToSurface);
            pSurfaceToDevice->SetToInverseOfTranslateOrScale(matDeviceToSurface);

            CMILMatrix matContentToSurface;
            matContentToSurface.SetToMultiplyResult(*m_pContentToViewport, matViewportToDevice);
            matContentToSurface.Multiply(matDeviceToSurface);

            hr = CreateSurfaceAndContext(uWidth, uHeight, (MilTileMode::Enum)0, m_format, m_fAlpha, m_colorSpace, m_ppSharedHandle,
                                         ppTarget, ppContext);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 172);
                return hr;
            }
            hr = (*ppContext)->PushTransform(&matContentToSurface, true);
            if (FAILED(hr))
                DoStackCapture(hr, 174);
            return hr;
        }
    }

    *pfEmpty = 1;
    return hr;
}

// 0x7FF4E152B14 CDeviceAlignedIntermediateRealizer::CalculateSurfaceSizeAndMapping
void CDeviceAlignedIntermediateRealizer::CalculateSurfaceSizeAndMapping(MilRectF *prc, UINT *puWidth, UINT *puHeight, CMILMatrix *pDeviceToSurface)
{
    pDeviceToSurface->SetToIdentity();
    CalculateSurfaceSizeAndMapping1D(prc->left, prc->right, puWidth, &pDeviceToSurface->m[0], &pDeviceToSurface->m[12]);
    CalculateSurfaceSizeAndMapping1D(prc->top, prc->bottom, puHeight, &pDeviceToSurface->m[5], &pDeviceToSurface->m[13]);
    AdjustSurfaceSizeAndMappingForMaxIntermediateSize1D(puWidth, &pDeviceToSurface->m[0], &pDeviceToSurface->m[12]);
    AdjustSurfaceSizeAndMappingForMaxIntermediateSize1D(puHeight, &pDeviceToSurface->m[5], &pDeviceToSurface->m[13]);
}

// 0x7FF4E152BD8 CDeviceAlignedIntermediateRealizer::CalculateSurfaceSizeAndMapping1D
void CDeviceAlignedIntermediateRealizer::CalculateSurfaceSizeAndMapping1D(float rMin, float rMax, UINT *puSize, float *prScale, float *prTranslate)
{
    int first = (int)rMin;
    if (rMin < (float)first)
        --first;
    int last = (int)rMax;
    if ((float)last < rMax)
        ++last;
    int size = last - first;
    *puSize = size > 1 ? (UINT)size : 1;
    *prScale = 1.0f;
    *prTranslate = -(float)first;
}

// 0x7FF4E152C58 CDeviceAlignedIntermediateRealizer::AdjustSurfaceSizeAndMappingForMaxIntermediateSize1D
void CDeviceAlignedIntermediateRealizer::AdjustSurfaceSizeAndMappingForMaxIntermediateSize1D(UINT *puSize, float *prScale, float *prTranslate)
{
    if (*puSize > 0x800)
    {
        UINT uSize = *puSize;
        *puSize = 2048;
        float rRatio = 2048.0f / (float)(int)uSize;
        *prScale = rRatio * *prScale;
        *prTranslate = rRatio * *prTranslate;
    }
}
