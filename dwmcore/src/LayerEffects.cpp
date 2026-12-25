// docs/LayerEffects.md (OpenDWM)

#include "LayerEffects.h"
#include "CDrawingContext.h"
#include "CMilCompositionBrushDuce.h"
#include "CMilNode.h"
#include "CMilVisual.h"
#include "ContentImage.h"
#include "DropShadow.h"
#include "Instrumentation.h"
#include "Matrix3D.h"

#include <math.h>

namespace Slots = MilNodeSlots::Visual;

namespace
{
const int c_reach = 2048;           // how far outside what shows a layer is drawn at most

const CMilNode *GetShadow(const CMilVisual &visual)
{
    CMilSlaveResource *pShadow = visual.m_pNode->Reference(Slots::Shadow);
    return pShadow ? pShadow->GetMilNode() : nullptr;
}

const CMilEffectBrushDuce *GetEffect(const CMilVisual &visual)
{
    CMilSlaveResource *pEffect = visual.m_pNode->Reference(Slots::Effect);
    return pEffect && pEffect->IsOfType(TYPE_EFFECTBRUSH) ? static_cast<const CMilEffectBrushDuce *>(pEffect) : nullptr;
}

bool InheritsShadow(const CMilNode *pShadow)
{
    return pShadow && pShadow->UInt(MilNodeSlots::DropShadow::SourcePolicy) == 1;
}

bool HasSize(const CMilVisual &visual)
{
    return visual.m_layout.layoutWidth > 0.0f && visual.m_layout.layoutHeight > 0.0f;
}

// The layer's rectangle in the visual's space: its size, or with automatic bounds all it draws.
CMilRectF GetLayerRectangle(const CMilVisual &visual)
{
    return visual.m_pNode->UInt(Slots::AutomaticBounds)
               ? visual.m_rcFilterInput
               : CMilRectF(0.0f, 0.0f, visual.m_layout.layoutWidth, visual.m_layout.layoutHeight);
}

RECT RoundOut(const CMilRectF &rc)
{
    const float c_limit = 1e6f;
    const RECT rcOut = {static_cast<LONG>(floorf(rc.left > -c_limit ? rc.left : -c_limit)),
                        static_cast<LONG>(floorf(rc.top > -c_limit ? rc.top : -c_limit)),
                        static_cast<LONG>(ceilf(rc.right < c_limit ? rc.right : c_limit)),
                        static_cast<LONG>(ceilf(rc.bottom < c_limit ? rc.bottom : c_limit))};
    return rcOut;
}

// The image seen (x, y) further, as inside CContentImage::Begin, where the image's corner is the origin.
FilterEffectImage Moved(const FilterEffectImage &image, int x, int y)
{
    FilterEffectImage moved = image;
    OffsetRect(&moved.rcBounds, x, y);
    moved.ptOrigin.x += x;
    moved.ptOrigin.y += y;
    return moved;
}

bool Holds(const CMilRectF &rc, const CMilRectF &rcInner)
{
    return rcInner.IsEmpty() || (rcInner.left >= rc.left && rcInner.top >= rc.top && rcInner.right <= rc.right &&
                                 rcInner.bottom <= rc.bottom);
}
}

bool LayerEffects::Has(const CMilVisual &visual)
{
    if (visual.GetNodeKind() != Slots::KindLayer || (!HasSize(visual) && !visual.m_pNode->UInt(Slots::AutomaticBounds)))
        return false;
    return GetShadow(visual) || GetEffect(visual);
}

bool LayerEffects::SpreadsPixels(const CMilVisual &visual)
{
    const CMilEffectBrushDuce *pEffect = GetEffect(visual);
    return InheritsShadow(GetShadow(visual)) || (pEffect && pEffect->SpreadsPixels());
}

CMilRectF LayerEffects::GetBounds(const CMilVisual &visual)
{
    CMilRectF rc = GetLayerRectangle(visual);
    if (const CMilNode *pShadow = GetShadow(visual))
    {
        const CMilRectF rcCaster(0.0f, 0.0f, visual.m_layout.layoutWidth, visual.m_layout.layoutHeight);
        rc.Union(DropShadow::GetBounds(*pShadow, InheritsShadow(pShadow) ? rc : rcCaster));
    }
    return rc;
}

RECT LayerEffects::GetLayerRect(CDrawingContext *pContext, const CMilVisual &visual, const RECT &rcShown)
{
    CMILMatrix world;
    CMilRectF rc;
    RECT rcLayer, rcReach = rcShown;
    CContentImage::GetWorld(pContext, &world);
    Matrix3D::TransformBounds(world, GetLayerRectangle(visual), &rc);
    rcLayer = RoundOut(rc);
    if (SpreadsPixels(visual))
        InflateRect(&rcReach, c_reach, c_reach);
    // A layer that shows nowhere still gets a pixel (CDrawingContext::GetFilterEffectLayerRect).
    if (!IntersectRect(&rcLayer, &rcLayer, &rcReach))
        SetRect(&rcLayer, rcShown.left, rcShown.top, rcShown.left + 1, rcShown.top + 1);
    return rcLayer;
}

// 19041's CTreeEffectLayer::RenderLayer (0x180004E48): the shadow (RenderShadow 0x180190638: its colour without its
// opacity), and over it the layer through its effect (RenderEffect 0x1800052F4). A layer with a shadow of a mask or of
// its rectangle and no effect does not show what it holds (as Windows draws it: tools/win10/wucsuite, layer.shadow).
HRESULT LayerEffects::Draw(CDrawingContext *pContext, const CMilVisual &visual, const FilterEffectImage &content,
                           const RECT &rcShown, CContentImage *pOutput)
{
    HRESULT hr = S_OK;
    const CMilNode *pShadow = GetShadow(visual);
    const CMilEffectBrushDuce *pEffect = GetEffect(visual);
    const float width = visual.m_layout.layoutWidth, height = visual.m_layout.layoutHeight;
    const CMilRectF rcLocal = GetLayerRectangle(visual);
    const bool fInherit = InheritsShadow(pShadow);
    CContentImage cut(pContext), blurred(pContext);
    FilterEffectImage layer = content, effect = {};
    CMILMatrix world;
    CMilRectF rcDevice;
    CEffectGraph::Space space;
    CContentImage::GetWorld(pContext, &world);
    Matrix3D::TransformBounds(world, rcLocal, &rcDevice);
    space.scaleX = sqrtf(world.m[0] * world.m[0] + world.m[1] * world.m[1]);
    space.scaleY = sqrtf(world.m[4] * world.m[4] + world.m[5] * world.m[5]);
    space.offsetX = world.m[12];
    space.offsetY = world.m[13];
    space.rcBrush = rcDevice;

    if (!Holds(rcLocal, visual.m_rcFilterInput))
    {
        IFC(cut.Create(content.rcBounds), 44835);
        IFC(cut.Begin(), 44836);
        hr = CContentImage::ShowWithin(pContext, Moved(content, -content.rcBounds.left, -content.rcBounds.top), rcLocal,
                                       1.0f);
        cut.End();
        IFC(hr, 44837);
        layer = cut.Get();
    }
    if (pEffect)
    {
        const RECT rcEffect = GetLayerRect(pContext, visual, rcShown);
        IFC(pEffect->DrawLayer(pContext, width, height, space, rcEffect, layer, &effect), 44838);
        layer = effect;
    }

    IFC(pOutput->Create(rcShown), 44839);
    if (fInherit)
    {
        namespace Shadow = MilNodeSlots::DropShadow;
        const float *pOffset = pShadow->Floats(Shadow::Offset), *pColor = pShadow->Floats(Shadow::Color);
        const float rBlur = pShadow->Float(Shadow::BlurRadius) > 0.0f ? pShadow->Float(Shadow::BlurRadius) : 0.0f;
        const D3DCOLORVALUE color = {pColor[0], pColor[1], pColor[2], pColor[3]};
        const int x = static_cast<int>(floorf(pOffset[0] * world.m[0] + pOffset[1] * world.m[4] + 0.5f));
        const int y = static_cast<int>(floorf(pOffset[0] * world.m[1] + pOffset[1] * world.m[5] + 0.5f));
        FilterEffectImage shadow = layer;
        RECT rc = rcShown;
        OffsetRect(&rc, -x, -y);
        if (rBlur > 0.0f && layer.pBitmap)
        {
            IFC(blurred.Create(rc), 44840);
            IFC(blurred.Blur(layer, rBlur * space.scaleX / 3.0f, rBlur * space.scaleY / 3.0f), 44841);
            shadow = blurred.Get();
        }
        IFC(pOutput->Begin(), 44842);
        hr = CContentImage::ShowMask(pContext, Moved(shadow, x - rcShown.left, y - rcShown.top), color, 1.0f);
    }
    else
    {
        IFC(pOutput->Begin(), 44843);
        if (pShadow)
            hr = DropShadow::Draw(pContext, *pShadow, width, height, nullptr, 1.0f);
    }
    if (SUCCEEDED(hr) && (pEffect || fInherit))
        hr = CContentImage::Show(pContext, Moved(layer, -rcShown.left, -rcShown.top), 1.0f);
    pOutput->End();
    TraceHR(hr, 44844);

Cleanup:
    ReleaseFilterEffectImage(&effect);
    return hr;
}
