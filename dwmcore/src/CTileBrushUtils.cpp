// docs/CTileBrushUtils.md, CBrushTypeUtils.md

#include "CTileBrushUtils.h"
#include "CBrushIntermediateRealizer.h"
#include "CDrawingContext.h"
#include "CMilTileBrushDuce.h"
#include "MilMath.h"

// 0x7FF4E0EEAD0 CBrushTypeUtils::GetBrushTransform
// The relative transform (made absolute on the bounds) followed by the transform.
void CBrushTypeUtils::GetBrushTransform(const CMILMatrix *pRelativeTransform, const CMILMatrix *pTransform, const MilPointAndSizeD *prcBounds,
                                        CMILMatrix *pResult)
{
    bool fHaveResult = false;
    if (pRelativeTransform && prcBounds->Width != 0.0 && prcBounds->Height != 0.0)
    {
        MilPointAndSizeF rc;
        rc.X = (float)prcBounds->X;
        rc.Y = (float)prcBounds->Y;
        rc.Width = (float)prcBounds->Width;
        rc.Height = (float)prcBounds->Height;
        ConvertRelativeTransformToAbsolute(&rc, pRelativeTransform, pResult);
        fHaveResult = true;
    }

    if (pTransform)
    {
        if (fHaveResult)
            pResult->Multiply(*pTransform);
        else
            memcpy(pResult, pTransform, sizeof(*pResult));
        fHaveResult = true;
    }

    if (!fHaveResult)
        pResult->SetToIdentity();
}

// 0x7FF4E152764 CBrushTypeUtils::ConvertRelativeTransformToAbsolute
void CBrushTypeUtils::ConvertRelativeTransformToAbsolute(const MilPointAndSizeF *prcBounds, const CMILMatrix *pRelative, CMILMatrix *pResult)
{
    float rWidth = prcBounds->Width;
    float rX = prcBounds->X;
    float rHeight = prcBounds->Height;
    float rY = prcBounds->Y;
    float rHOverW = rHeight / rWidth;
    float rWOverH = rWidth / rHeight;

    pResult->m[0] = pRelative->m[0];
    pResult->m[1] = rHOverW * pRelative->m[1];
    pResult->m[2] = 0.0f;
    pResult->m[3] = 0.0f;
    pResult->m[4] = rWOverH * pRelative->m[4];
    pResult->m[5] = pRelative->m[5];
    pResult->m[6] = 0.0f;
    pResult->m[7] = 0.0f;
    pResult->m[8] = 0.0f;
    pResult->m[9] = 0.0f;
    pResult->m[11] = 0.0f;
    pResult->m[10] = 1.0f;
    pResult->m[12] = ((rWidth * pRelative->m[12] - rX * pRelative->m[0]) - (rY * pRelative->m[4]) * rWOverH) + rX;
    float rM42 = ((rHeight * pRelative->m[13] - (rX * pRelative->m[1]) * rHOverW) - prcBounds->Y * pRelative->m[5]) + prcBounds->Y;
    pResult->m[14] = 0.0f;
    pResult->m[15] = 1.0f;
    pResult->m[13] = rM42;
}

// 0x7FF4E0EE1C0 CTileBrushUtils::GetAbsoluteViewRectangles
void CTileBrushUtils::GetAbsoluteViewRectangles(MilBrushMappingMode::Enum viewportUnits, MilBrushMappingMode::Enum viewboxUnits,
                                                const MilPointAndSizeD *prcBounds, const MilPointAndSizeD *prcContent,
                                                MilPointAndSizeD *prcViewport, MilPointAndSizeD *prcViewbox, int *pfEmpty)
{
    *pfEmpty = 0;
    if ((int)viewportUnits == 1)
        AdjustRelativeRectangle(prcBounds, prcViewport);
    if ((int)viewboxUnits == 1)
        AdjustRelativeRectangle(prcContent, prcViewbox);
    if (prcViewport->Width < 0.0 || prcViewport->Height < 0.0 || prcViewbox->Width < 0.0 || prcViewbox->Height < 0.0)
        *pfEmpty = 1;
}

// 0x7FF4E0EE954 CTileBrushUtils::CalculateTileBrushMapping
void CTileBrushUtils::CalculateTileBrushMapping(const CMILMatrix *pTransform, const CMILMatrix *pRelativeTransform, MilStretch::Enum stretch,
                                                MilHorizontalAlignment::Enum alignX, MilVerticalAlignment::Enum alignY,
                                                MilBrushMappingMode::Enum viewportUnits, MilBrushMappingMode::Enum viewboxUnits,
                                                const MilPointAndSizeD *prcBounds, const MilPointAndSizeD *prcContent, float rContentScaleX,
                                                float rContentScaleY, MilPointAndSizeD *prcViewport, MilPointAndSizeD *prcViewbox,
                                                CMILMatrix *pContentToViewport, CMILMatrix *pViewportToWorld, CMILMatrix *pContentToWorld,
                                                int *pfEmpty)
{
    *pfEmpty = 0;
    GetAbsoluteViewRectangles(viewportUnits, viewboxUnits, prcBounds, prcContent, prcViewport, prcViewbox, pfEmpty);
    if (*pfEmpty)
        return;

    CMILMatrix matContent, matBrush;
    D2DMatrixScaling(reinterpret_cast<D2DMatrix *>(&matContent), rContentScaleX, rContentScaleY, 1.0f);
    CalculateViewboxToViewportMapping(prcViewport, prcViewbox, stretch, alignX, alignY, &matBrush);
    matContent.Multiply(matBrush);
    CBrushTypeUtils::GetBrushTransform(pRelativeTransform, pTransform, prcBounds, &matBrush);
    pContentToWorld->SetToMultiplyResult(matContent, matBrush);
    if (pContentToViewport)
        memcpy(pContentToViewport, &matContent, sizeof(matContent));
    if (pViewportToWorld)
        memcpy(pViewportToWorld, &matBrush, sizeof(matBrush));
}

// 0x7FF4E0EEB10 CTileBrushUtils::CalculateViewboxToViewportMapping
void CTileBrushUtils::CalculateViewboxToViewportMapping(const MilPointAndSizeD *prcViewport, const MilPointAndSizeD *prcViewbox,
                                                        MilStretch::Enum stretch, MilHorizontalAlignment::Enum alignX,
                                                        MilVerticalAlignment::Enum alignY, CMILMatrix *pResult)
{
    double rScaleX = 1.0, rScaleY = 1.0;
    double rSourceX = 0.0, rSourceY = 0.0, rTargetX = 0.0, rTargetY = 0.0;

    if (stretch != MilStretch::None)
    {
        rScaleX = prcViewport->Width / prcViewbox->Width;
        rScaleY = prcViewport->Height / prcViewbox->Height;
        if (stretch == MilStretch::Uniform)
        {
            if (!(rScaleY <= rScaleX))
                rScaleY = rScaleX;
            rScaleX = rScaleY;
        }
        else if (stretch == MilStretch::UniformToFill)
        {
            if (!(rScaleX <= rScaleY))
                rScaleY = rScaleX;
            rScaleX = rScaleY;
        }
    }

    if (alignX == MilHorizontalAlignment::Left)
    {
        rTargetX = prcViewport->X;
        rSourceX = -prcViewbox->X;
    }
    else if (alignX == MilHorizontalAlignment::Center)
    {
        rTargetX = prcViewport->Width * 0.5 + prcViewport->X;
        rSourceX = -(prcViewbox->Width * 0.5 + prcViewbox->X);
    }
    else if (alignX == MilHorizontalAlignment::Right)
    {
        rTargetX = prcViewport->Width + prcViewport->X;
        rSourceX = -(prcViewbox->Width + prcViewbox->X);
    }

    if (alignY == MilVerticalAlignment::Top)
    {
        rTargetY = prcViewport->Y;
        rSourceY = -prcViewbox->Y;
    }
    else if (alignY == MilVerticalAlignment::Center)
    {
        rTargetY = prcViewport->Height * 0.5 + prcViewport->Y;
        rSourceY = -(prcViewbox->Height * 0.5 + prcViewbox->Y);
    }
    else if (alignY == MilVerticalAlignment::Bottom)
    {
        rTargetY = prcViewport->Height + prcViewport->Y;
        rSourceY = -(prcViewbox->Height + prcViewbox->Y);
    }

    D2DMatrix matrix((float)rScaleX, 0.0f, 0.0f, 0.0f, 0.0f, (float)rScaleY, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f,
                     (float)(rSourceX * rScaleX + rTargetX), (float)(rSourceY * rScaleY + rTargetY), 0.0f, 1.0f);
    memcpy(pResult, &matrix, sizeof(matrix));
}

// 0x7FF4E14B34C CTileBrushUtils::GetIntermediateBaseTile
HRESULT CTileBrushUtils::GetIntermediateBaseTile(CMilTileBrushDuce *pBrush, const BrushContext *pBrushContext,
                                                 const CMILMatrix *pContentToViewport, const CMILMatrix *pViewportToWorld,
                                                 const MilPointAndSizeD *prcViewport, const BrushCachingParameters *pCaching,
                                                 MilTileMode::Enum tileMode, DXGI_FORMAT format, bool fAlpha, ColorSpace colorSpace,
                                                 void **ppSharedHandle, IMILBitmapSource **ppBaseTile, CMILMatrix *pBaseTileToX,
                                                 int *pfEmpty, XSpaceDefinition *pXSpace)
{
    IMILBitmapSource *pBitmap = nullptr;
    IMILRenderTargetBitmap *pTarget = nullptr;
    CDrawingContext *pContext = nullptr;
    UINT line;

    HRESULT hr = CreateTileBrushIntermediate(pBrushContext, pContentToViewport, pViewportToWorld, prcViewport, pCaching, tileMode, format,
                                             fAlpha, colorSpace, ppSharedHandle, &pBitmap, &pTarget, &pContext, pBaseTileToX, pfEmpty, pXSpace);
    if (FAILED(hr))
    {
        line = 385;
        goto Failed;
    }
    if (*pfEmpty)
        goto Done;

    if (!pBitmap)
    {
        CMilRectF rcBaseTile;
        hr = pTarget->GetBitmapSource(&pBitmap);
        if (FAILED(hr))
        {
            line = 404;
            goto Failed;
        }
        hr = GetBitmapSourceBounds(pBitmap, &rcBaseTile);
        if (FAILED(hr))
        {
            line = 407;
            goto Failed;
        }
        hr = pContext->BeginFrame(pTarget, FALSE, nullptr);
        if (FAILED(hr))
        {
            line = 415;
            goto Failed;
        }
        hr = pBrush->DrawIntoBaseTile(pBrushContext, &rcBaseTile, pContext);
        if (FAILED(hr))
        {
            line = 419;
            goto Failed;
        }
        pContext->EndFrame(false);
    }
    *ppBaseTile = pBitmap;
    pBitmap = nullptr;
    goto Done;

Failed:
    DoStackCapture(hr, line);

Done:
    if (pTarget)
        pTarget->Release();
    if (pContext)
        pContext->Release();
    if (pBitmap)
        pBitmap->Release();
    return hr;
}

// 0x7FF4E14B580 CTileBrushUtils::CreateTileBrushIntermediate
HRESULT CTileBrushUtils::CreateTileBrushIntermediate(const BrushContext *pBrushContext, const CMILMatrix *pContentToViewport,
                                                     const CMILMatrix *pViewportToWorld, const MilPointAndSizeD *prcViewport,
                                                     const BrushCachingParameters *pCaching, MilTileMode::Enum tileMode, DXGI_FORMAT format,
                                                     bool fAlpha, ColorSpace colorSpace, void **ppSharedHandle, IMILBitmapSource **ppBitmap,
                                                     IMILRenderTargetBitmap **ppTarget, CDrawingContext **ppContext, CMILMatrix *pSurfaceToX,
                                                     int *pfEmpty, XSpaceDefinition *pXSpace)
{
    HRESULT hr;
    if (pBrushContext->fBrushIsUsedFor3D || pCaching)
    {
        CViewportAlignedIntermediateRealizer realizer(pBrushContext, pContentToViewport, pViewportToWorld, prcViewport, pCaching, tileMode,
                                                      format, fAlpha, colorSpace, ppSharedHandle);
        hr = realizer.Realize(ppBitmap, ppTarget, ppContext, pSurfaceToX, pfEmpty);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 566);
            return hr;
        }
        *pXSpace = XSpaceIsWorldSpace;
        return hr;
    }

    if (ppBitmap)
        *ppBitmap = nullptr;
    CDeviceAlignedIntermediateRealizer realizer(pBrushContext, pContentToViewport, pViewportToWorld, prcViewport, format, fAlpha, colorSpace,
                                                ppSharedHandle);
    hr = realizer.Realize(ppTarget, ppContext, pSurfaceToX, pfEmpty);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 545);
        return hr;
    }
    *pXSpace = XSpaceIsSampleSpace;
    return hr;
}
