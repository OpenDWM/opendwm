// docs/LayerEffects.md (OpenDWM)

#include "DropShadow.h"
#include "CDrawingContext.h"
#include "CMilCompositionBrushDuce.h"
#include "CMilNode.h"
#include "ContentImage.h"
#include "Instrumentation.h"
#include "Matrix3D.h"

#include <math.h>

namespace Slots = MilNodeSlots::DropShadow;

CMilRectF DropShadow::GetBounds(const CMilNode &shadow, const CMilRectF &rcCaster)
{
    const float *pOffset = shadow.Floats(Slots::Offset);
    const float rBlur = shadow.Float(Slots::BlurRadius) > 0.0f ? shadow.Float(Slots::BlurRadius) : 0.0f;
    if (rcCaster.IsEmpty())
        return CMilRectF(0.0f, 0.0f, 0.0f, 0.0f);
    return CMilRectF(rcCaster.left + pOffset[0] - rBlur, rcCaster.top + pOffset[1] - rBlur,
                     rcCaster.right + pOffset[0] + rBlur, rcCaster.bottom + pOffset[1] + rBlur);
}

// 19041's CDropShadow::Draw (0x180015D30) and its ShadowIntermediates (GenerateMaskIntermediate 0x18001F5F0,
// GenerateBlurIntermediate 0x18000F6C8: a Gaussian blur of a third of the radius). The offset's z is not used (guess: it
// would show in a perspective only). 19041 blurs at the visual's own size and stretches the result; ours is blurred at
// the size it is seen in, upright and then turned under a transform that is not a scale.
HRESULT DropShadow::Draw(CDrawingContext *pContext, const CMilNode &shadow, float width, float height,
                         const CMilCompositionBrushDuce *pContent, float rOpacity)
{
    const CMilRectF rcCaster(0.0f, 0.0f, width, height);
    const float *pOffset = shadow.Floats(Slots::Offset), *pColor = shadow.Floats(Slots::Color);
    const D3DCOLORVALUE color = {pColor[0], pColor[1], pColor[2], pColor[3]};
    const float rBlur = shadow.Float(Slots::BlurRadius) > 0.0f ? shadow.Float(Slots::BlurRadius) : 0.0f;
    const auto *pMask = shadow.UInt(Slots::SourcePolicy) == 1
                            ? pContent
                            : static_cast<const CMilCompositionBrushDuce *>(shadow.Reference(Slots::Mask));
    CMILMatrix offset;

    if (!(width > 0.0f) || !(height > 0.0f) || !(rOpacity * color.a > 0.0f))
        return S_OK;
    if (pContext->IsBounding())
        return CMilCompositionBrushDuce::FillBounds(pContext, GetBounds(shadow, rcCaster));

    Matrix3D::SetToTranslation(&offset, pOffset[0], pOffset[1], 0.0f);
    HRESULT hr = pContext->PushTransform(&offset, true);
    if (FAILED(hr))
        return TraceHR(hr, 44828);
    hr = DrawShape(pContext, width, height, rcCaster, nullptr, pMask, rBlur, color, rOpacity);
    pContext->PopTransform();
    return hr;
}

HRESULT DropShadow::DrawShape(CDrawingContext *pContext, float width, float height, const CMilRectF &rcCaster,
                              CMilGeometryDuce *pClip, const CMilCompositionBrushDuce *pMask, float rBlur,
                              const D3DCOLORVALUE &color, float rOpacity)
{
    HRESULT hr = S_OK;
    const D3DCOLORVALUE white = {1.0f, 1.0f, 1.0f, 1.0f};
    CContentImage mask(pContext), blurred(pContext);
    const FilterEffectImage *pImage = &mask.Get();
    CMILMatrix world, upright;
    CMilRectF rcMask;
    RECT rc, rcCasterPixels;
    float rScaleX, rScaleY, rDeviationX, rDeviationY;
    bool fUpright;

    CContentImage::GetWorld(pContext, &world);
    const CMilRectF rcDrawn(rcCaster.left - rBlur, rcCaster.top - rBlur, rcCaster.right + rBlur, rcCaster.bottom + rBlur);
    if (!CContentImage::GetShownRect(pContext, rcDrawn, &rc))
        goto Cleanup;

    rScaleX = sqrtf(world.m[0] * world.m[0] + world.m[1] * world.m[1]);
    rScaleY = sqrtf(world.m[4] * world.m[4] + world.m[5] * world.m[5]);
    fUpright = world.m[1] == 0.0f && world.m[4] == 0.0f && world.m[0] > 0.0f && world.m[5] > 0.0f &&
               !Matrix3D::IsProjective(world);
    upright = world;
    if (!fUpright)
    {
        const float cx = (rcDrawn.right - rcDrawn.left) * rScaleX, cy = (rcDrawn.bottom - rcDrawn.top) * rScaleY;
        if (!(cx > 0.0f) || !(cy > 0.0f) || !(cx < CContentImage::c_cMaxSide - 2) || !(cy < CContentImage::c_cMaxSide - 2))
            goto Cleanup;
        upright.SetToIdentity();
        upright.m[0] = rScaleX;
        upright.m[5] = rScaleY;
        SetRect(&rc, static_cast<int>(floorf(rcDrawn.left * rScaleX)), static_cast<int>(floorf(rcDrawn.top * rScaleY)),
                static_cast<int>(ceilf(rcDrawn.right * rScaleX)), static_cast<int>(ceilf(rcDrawn.bottom * rScaleY)));
    }

    // What of the caster the blur reads.
    rDeviationX = rBlur * rScaleX / 3.0f;
    rDeviationY = rBlur * rScaleY / 3.0f;
    upright.Transform2DBounds(rcCaster, rcMask);
    SetRect(&rcCasterPixels, static_cast<int>(floorf(rcMask.left)), static_cast<int>(floorf(rcMask.top)),
            static_cast<int>(ceilf(rcMask.right)), static_cast<int>(ceilf(rcMask.bottom)));
    {
        RECT rcRead = rc;
        InflateRect(&rcRead, static_cast<int>(ceilf(3.0f * rDeviationX)), static_cast<int>(ceilf(3.0f * rDeviationY)));
        if (!IntersectRect(&rcRead, &rcRead, &rcCasterPixels))
            goto Cleanup;
        IFC(mask.Create(rcRead), 44829);
        IFC(mask.Begin(&upright), 44830);
        if (pClip)
            hr = pContext->PushClip(pClip);
        if (SUCCEEDED(hr))
        {
            CMILMatrix identity;
            identity.SetToIdentity();
            hr = pMask ? pContext->PushPrimitiveClip(rcCaster, identity) : S_OK;
            if (SUCCEEDED(hr))
            {
                hr = pMask ? pMask->Draw(pContext, width, height)
                           : CMilCompositionBrushDuce::FillColorRect(pContext, rcCaster, white, 1.0f);
                if (pMask)
                    pContext->PopPrimitiveClip();
            }
            if (pClip)
                pContext->PopEffects();
        }
        mask.End();
        IFC(hr, 44831);
    }
    if (rBlur > 0.0f)
    {
        IFC(blurred.Create(rc), 44832);
        IFC(blurred.Blur(mask.Get(), rDeviationX, rDeviationY), 44833);
        pImage = &blurred.Get();
    }
    if (fUpright)
        hr = CContentImage::ShowMask(pContext, *pImage, color, rOpacity);
    else
        hr = CContentImage::ShowScaledMask(pContext, *pImage, rScaleX, rScaleY, color, rOpacity);
    IFC(hr, 44834);

Cleanup:
    return hr;
}
