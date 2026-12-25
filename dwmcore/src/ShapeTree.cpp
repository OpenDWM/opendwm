// docs/ShapeTree.md (OpenDWM)

#include "ShapeTree.h"
#include "CDrawingContext.h"
#include "CMILMatrix.h"
#include "CMilCompositionGradientDuce.h"
#include "CMilGeometryDuce.h"
#include "CMilNode.h"
#include "CMilPrimitiveDuce.h"
#include "CMilTransformDuce.h"
#include "ContentImage.h"
#include "Instrumentation.h"
#include "MilMath.h"
#include "VectorShape.h"

#include <math.h>

namespace
{
const UINT c_cMaxDepth = 64;                // of containers in containers

float GetSmallerScale(const CMILMatrix &matrix)
{
    const float x = sqrtf(matrix.m[0] * matrix.m[0] + matrix.m[1] * matrix.m[1]);
    const float y = sqrtf(matrix.m[4] * matrix.m[4] + matrix.m[5] * matrix.m[5]);
    return x < y ? x : y;
}

// The area, in the space toDevice takes to the target, filled with the brush; a gradient lies over rcGeometry, in the
// space geometryToDevice takes there. The pixels at the area's edge get the part of the brush it covers of them.
HRESULT Fill(CDrawingContext *pContext, const CShapeBase &area, const CMILMatrix &toDevice,
             const CMilCompositionBrushDuce &brush, const CMilRectF &rcGeometry, const CMILMatrix &geometryToDevice,
             float rOpacity)
{
    HRESULT hr = S_OK;
    IMILBitmapSource *pCoverage = nullptr;
    CMilRectF rcArea;
    RECT rc;
    D3DCOLORVALUE color;
    if (VectorShape::GetBounds(area, &toDevice, &rcArea) && CContentImage::ClipToTarget(pContext, rcArea, &rc))
    {
        IFC(VectorShape::CreateCoverage(area, toDevice, rc, &pCoverage), 44771);
        const FilterEffectImage coverage = {pCoverage, {rc.left, rc.top}, rc};
        if (brush.TryGetSolidColor(&color))
        {
            IFC(CContentImage::ShowMask(pContext, coverage, color, rOpacity), 44772);
        }
        else if (brush.IsOfType(TYPE_COMPOSITIONGRADIENT))
        {
            CContentImage image(pContext);
            CMILMatrix toCorner;
            toCorner.SetToIdentity();
            toCorner.m[12] = rcGeometry.left;
            toCorner.m[13] = rcGeometry.top;
            toCorner.SetToMultiplyResult(toCorner, geometryToDevice);
            IFC(image.Create(rc), 44773);
            IFC(static_cast<const CMilCompositionGradientDuce &>(brush).DrawInto(
                    &image, toCorner, rcGeometry.right - rcGeometry.left, rcGeometry.bottom - rcGeometry.top),
                44774);
            IFC(image.DrawBitmap(pCoverage, MilCompositingMode::SourceAlphaMultiply), 44775);
            IFC(CContentImage::Show(pContext, image.Get(), rOpacity), 44776);
        }
    }
Cleanup:
    if (pCoverage)
        pCoverage->Release();
    return hr;
}

// 19041's CSpriteVectorShape::CreateRenderTasks (0x1801ECE14): the fill, then the stroke; each needs a brush, of a colour
// or a gradient. Dashes and their offset are lengths, not thicknesses. A stroke that does not scale is as thick as the
// visual makes it (contextToDevice), whatever the shape's own transforms.
HRESULT DrawSprite(CDrawingContext *pContext, const CMilNode &shape, const CMILMatrix &toDevice,
                   const CMILMatrix &contextToDevice, float rOpacity)
{
    namespace Slots = MilNodeSlots::Shape;
    HRESULT hr = S_OK;
    CShape *pOutline = nullptr;
    CMilGeometryDuce *pGeometry = static_cast<CMilGeometryDuce *>(shape.Reference(Slots::Geometry));
    const auto *pFill = static_cast<const CMilCompositionBrushDuce *>(shape.Reference(Slots::Fill));
    const auto *pStroke = static_cast<const CMilCompositionBrushDuce *>(shape.Reference(Slots::Stroke));
    const float rThickness = shape.Float(Slots::Thickness);
    CMilRectF rcGeometry;
    if (!pGeometry || (!pFill && !pStroke))
        return S_OK;
    IFC(pGeometry->BuildOutline(&pOutline), 44777);
    if (!VectorShape::GetBounds(*pOutline, nullptr, &rcGeometry))
        goto Cleanup;
    if (pFill)
        IFC(Fill(pContext, *pOutline, toDevice, *pFill, rcGeometry, toDevice, rOpacity), 44779);
    if (pStroke && rThickness > 0.0f)
    {
        CShape area;
        CMILMatrix areaToDevice = toDevice;
        float rScale = GetSmallerScale(toDevice);
        const bool fFixed = shape.UInt(Slots::NonScalingStroke) != 0;
        VectorStroke stroke = {rThickness, shape.Float(Slots::MiterLimit), shape.Float(Slots::DashOffset),
                               shape.UInt(Slots::StartCap), shape.UInt(Slots::EndCap), shape.UInt(Slots::DashCap),
                               shape.UInt(Slots::LineJoin),
                               reinterpret_cast<const float *>(shape.ArrayBytes(Slots::Dashes)),
                               shape.ArrayCount(Slots::Dashes) / static_cast<UINT>(sizeof(float)), 1.0f};
        if (fFixed)
        {
            pOutline->Transform(&toDevice);
            areaToDevice.SetToIdentity();
            stroke.rScale = GetSmallerScale(contextToDevice);
            rScale = 1.0f;
        }
        if (rScale > 0.0f)
        {
            IFC(VectorShape::Widen(*pOutline, stroke, 0.1f / rScale, &area), 44780);
            IFC(Fill(pContext, area, areaToDevice, *pStroke, rcGeometry, toDevice, rOpacity), 44781);
        }
    }
Cleanup:
    if (pOutline)
        delete pOutline;
    return hr;
}

HRESULT DrawShapes(CDrawingContext *pContext, const CMilNode &container, UINT slot, const CMILMatrix &toDevice,
                   const CMILMatrix &contextToDevice, float rOpacity, UINT depth)
{
    if (depth == c_cMaxDepth)
        return S_OK;
    for (UINT i = 0; i < container.ArrayCount(slot); ++i)
    {
        const CMilNode &shape = *container.ArrayResource(slot, i)->GetMilNode();
        CMILMatrix shapeToDevice;
        CMilCompositionBrushDuce::GetTransformMatrix(
            static_cast<CMilTransformDuce *>(shape.Reference(MilNodeSlots::Shape::Transform)), 0.0f, 0.0f,
            &shapeToDevice);
        shapeToDevice.SetToMultiplyResult(shapeToDevice, toDevice);
        HRESULT hr = shape.GetSchema().type == TYPE_CONTAINERSHAPE
                         ? DrawShapes(pContext, shape, MilNodeSlots::Shape::Shapes, shapeToDevice, contextToDevice,
                                      rOpacity, depth + 1)
                         : DrawSprite(pContext, shape, shapeToDevice, contextToDevice, rOpacity);
        if (FAILED(hr))
            return TraceHR(hr, 44782);
    }
    return S_OK;
}
}

void ShapeTree::GetViewBoxMatrix(const CMilNode *pViewBox, float width, float height, CMILMatrix *pMatrix)
{
    namespace Slots = MilNodeSlots::ViewBox;
    const float c_epsilon = 0.0000011920929f;
    pMatrix->SetToIdentity();
    if (!pViewBox)
        return;
    const float *pOffset = pViewBox->Floats(Slots::Offset), *pSize = pViewBox->Floats(Slots::Size);
    if (!(fabsf(pSize[0]) > c_epsilon) || !(fabsf(pSize[1]) > c_epsilon))
        return;
    CMilRectF rcShown;
    float rgUnused[6];
    bool fUnused;
    CMilPrimitiveDuce::CalculateDestinationRect(pSize[0], pSize[1], width, height, pViewBox->UInt(Slots::Stretch),
                                                pViewBox->Float(Slots::HorizontalAlignment),
                                                pViewBox->Float(Slots::VerticalAlignment), &rcShown, rgUnused, &fUnused);
    // 19041's CViewBox::GetRealization (0x1801F1310) maps the box to what the visual shows of the stretched one, so an
    // overflowing box (none, uniform to fill) is squeezed into the visual rather than cut.
    pMatrix->m[0] = (rcShown.right - rcShown.left) / pSize[0];
    pMatrix->m[5] = (rcShown.bottom - rcShown.top) / pSize[1];
    pMatrix->m[12] = rcShown.left - pOffset[0] * pMatrix->m[0];
    pMatrix->m[13] = rcShown.top - pOffset[1] * pMatrix->m[5];
}

HRESULT ShapeTree::Draw(CDrawingContext *pContext, const CMilNode &visual, float width, float height)
{
    const float rOpacity = pContext->GetContentOpacity();
    const CMilRectF rcVisual(0.0f, 0.0f, width, height);
    if (!(width > 0.0f) || !(height > 0.0f) || !(rOpacity > 0.0f) || !visual.ArrayCount(MilNodeSlots::Visual::Shapes))
        return S_OK;
    if (pContext->IsBounding())
        return CMilCompositionBrushDuce::FillBounds(pContext, rcVisual);

    CMilSlaveResource *pViewBox = visual.Reference(MilNodeSlots::Visual::ViewBox);
    CMILMatrix world, toDevice;
    HRESULT hr = pContext->PushPrimitiveClip(rcVisual, IdentityMatrix);
    if (FAILED(hr))
        return TraceHR(hr, 44783);
    CContentImage::GetWorld(pContext, &world);
    GetViewBoxMatrix(pViewBox ? pViewBox->GetMilNode() : nullptr, width, height, &toDevice);
    toDevice.SetToMultiplyResult(toDevice, world);
    hr = DrawShapes(pContext, visual, MilNodeSlots::Visual::Shapes, toDevice, world, rOpacity, 0);
    pContext->PopPrimitiveClip();
    return hr;
}
