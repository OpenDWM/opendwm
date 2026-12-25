// docs/CMilPrimitiveDuce.md (OpenDWM; 10240's CPrimitive)

#include "CMilPrimitiveDuce.h"

#include <math.h>

#include "CDrawingContext.h"
#include "CMILMatrix.h"
#include "CMilCompositionSurfaceBitmapDuce.h"
#include "CMilPrimitiveGroupDuce.h"
#include "CMilSlaveHandleTable.h"
#include "PixelConvert.h"
#include "PrimitiveMesh.h"

namespace
{
const UINT c_edgesAntialiased = 0x03030303;     // D2D1_EDGE_FLAGS: every edge antialiased, both halves

// A 3x2 (m11, m12, m21, m22, dx, dy) as a CMILMatrix, and back.
void ToMatrix(const float (&m)[6], CMILMatrix *pMatrix)
{
    pMatrix->SetToIdentity();
    pMatrix->m[0] = m[0];
    pMatrix->m[1] = m[1];
    pMatrix->m[4] = m[2];
    pMatrix->m[5] = m[3];
    pMatrix->m[12] = m[4];
    pMatrix->m[13] = m[5];
}

void To3x2(const CMILMatrix &matrix, float (&m)[6])
{
    m[0] = matrix.m[0];
    m[1] = matrix.m[1];
    m[2] = matrix.m[4];
    m[3] = matrix.m[5];
    m[4] = matrix.m[12];
    m[5] = matrix.m[13];
}
}

CMilPrimitiveDuce::~CMilPrimitiveDuce()
{
    UnRegisterNotifiers();
}

bool CMilPrimitiveDuce::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_PRIMITIVE || type == TYPE_DCOMPCONTENT;
}

void CMilPrimitiveDuce::UnRegisterNotifiers()
{
    ReleaseResources();
}

// 10240's CPrimitive::ReleaseResources (0x180117B88): the surface (and D7f's effect) let go.
void CMilPrimitiveDuce::ReleaseResources()
{
    if (m_pSurface)
        UnRegisterNotifierInternal(m_pSurface);
    m_pSurface = nullptr;
}

// 10240's CPrimitive::ProcessColorStateUpdate (0x180117900): a new colour, or a primitive that showed something else,
// lets its resources go and fills its visual with the colour.
HRESULT CMilPrimitiveDuce::ProcessColorStateUpdate(CMilSlaveHandleTable *pTable,
                                                   const MILCMD_PRIMITIVE_COLORSTATEUPDATE *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    if (m_color.r != pCmd->color.r || m_color.g != pCmd->color.g || m_color.b != pCmd->color.b ||
        m_color.a != pCmd->color.a || m_mode != MilPrimitiveMode::Color)
    {
        ReleaseResources();
        m_mode = MilPrimitiveMode::Color;
        m_color = pCmd->color;
        NotifyOnChanged(NotificationEventArgs::None);
    }
    return S_OK;
}

// 10240's CPrimitive::ProcessSurfaceStateUpdate (0x180117A24): another surface (one the handle does not name is none)
// makes the primitive show it, or nothing; the source rectangle, its matrix, the stretch and the ratios are taken
// either way. The primitive depends on its surface: it draws again when the surface shows something new.
HRESULT CMilPrimitiveDuce::ProcessSurfaceStateUpdate(CMilSlaveHandleTable *pTable,
                                                     const MILCMD_PRIMITIVE_SURFACESTATEUPDATE *pCmd)
{
    HRESULT hr = S_OK;
    CMilCompositionSurfaceBitmapDuce *pSurface = static_cast<CMilCompositionSurfaceBitmapDuce *>(
        pTable->GetResource(pCmd->hSurface, TYPE_COMPOSITIONSURFACEBITMAP));
    if (pSurface != m_pSurface)
    {
        if (pSurface)
            IFC(RegisterNotifier(pSurface), 41961);
        if (m_pSurface)
            UnRegisterNotifierInternal(m_pSurface);
        m_pSurface = pSurface;
        m_mode = pSurface ? MilPrimitiveMode::Surface : MilPrimitiveMode::None;
    }
    m_rcSource = CMilRectF(pCmd->rcSource[0], pCmd->rcSource[1], pCmd->rcSource[2], pCmd->rcSource[3]);
    for (UINT i = 0; i < 6; ++i)
        m_rgSourceToSurface[i] = static_cast<float>(pCmd->matrix[i]);
    m_horizontalRatio = pCmd->horizontalRatio;
    m_verticalRatio = pCmd->verticalRatio;
    m_stretch = pCmd->stretch;
    NotifyOnChanged(NotificationEventArgs::None);
Cleanup:
    return hr;
}

// 10240's CPrimitive::GetBounds (0x1800F9D10).
CMilRectF CMilPrimitiveDuce::GetBounds(float width, float height)
{
    return CMilRectF(0.0f, 0.0f, width, height);
}

// 10240's CPrimitive::CalculateDestinationRect (0x18011684C), in its order of operations.
void CMilPrimitiveDuce::CalculateDestinationRect(float sourceWidth, float sourceHeight, float width, float height,
                                                 UINT stretch, float horizontalRatio, float verticalRatio,
                                                 CMilRectF *prcDestination, float (&rgVisualToSource)[6],
                                                 bool *pfIdentity)
{
    const float c_epsilon = 0.0000011920929f;
    float left = 0.0f, top = 0.0f, right = 0.0f, bottom = 0.0f;
    switch (stretch)
    {
    case MilCompositionStretch::None:
        left = horizontalRatio * width - sourceWidth * horizontalRatio;
        top = verticalRatio * height - sourceHeight * verticalRatio;
        right = sourceWidth + left;
        bottom = sourceHeight + top;
        break;
    case MilCompositionStretch::Fill:
        right = width;
        bottom = height;
        break;
    case MilCompositionStretch::Uniform:
    {
        const float aspect = sourceWidth / sourceHeight;
        float fittedWidth = width, fittedHeight = width / aspect;
        if (fittedHeight <= height)
        {
            top = height * verticalRatio - fittedHeight * verticalRatio;
        }
        else
        {
            fittedWidth = height * aspect;
            fittedHeight = height;
            left = width * horizontalRatio - fittedWidth * horizontalRatio;
        }
        right = fittedWidth + left;
        bottom = top + fittedHeight;
        break;
    }
    case MilCompositionStretch::UniformToFill:
    {
        const float aspect = sourceWidth / sourceHeight;
        float filledWidth = width, filledHeight = width / aspect;
        const bool fWidth = !(height > filledHeight);    // the visual's width decides; the height overflows
        if (!fWidth)
        {
            filledHeight = height;
            filledWidth = height * aspect;
        }
        const float overflowLeft = width * horizontalRatio - filledWidth * horizontalRatio;
        const float overflowTop = height * verticalRatio - filledHeight * verticalRatio;
        if (fWidth)
        {
            top = overflowTop;
            right = filledWidth;
            bottom = overflowTop + filledHeight;
        }
        else
        {
            left = overflowLeft;
            right = overflowLeft + filledWidth;
            bottom = filledHeight;
        }
        break;
    }
    default:
        break;
    }

    // From the visual's space to the source's: the destination's corner to the origin, then the source's size over the
    // destination's, when they differ (not for MilCompositionStretch::None).
    float m[6] = {1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f};
    bool fIdentity = true;
    float dx = 0.0f, dy = 0.0f;
    if (fabsf(left) >= c_epsilon || fabsf(top) >= c_epsilon)
    {
        dx = -left + 0.0f;
        dy = -top + 0.0f;
        m[4] = dx;
        m[5] = dy;
        fIdentity = false;
    }
    if (stretch != MilCompositionStretch::None &&
        (fabsf(sourceWidth - width) > c_epsilon || fabsf(sourceHeight - height) > c_epsilon))
    {
        fIdentity = false;
        const float scaleX = sourceWidth / fabsf(right - left);
        const float scaleY = sourceHeight / fabsf(bottom - top);
        m[0] = scaleX;
        m[3] = scaleY;
        m[4] = dx * scaleX;
        m[5] = dy * scaleY;
    }
    for (UINT i = 0; i < 6; ++i)
        rgVisualToSource[i] = m[i];
    *pfIdentity = fIdentity;

    // Cut to the visual.
    if (left <= 0.0f)
        left = 0.0f;
    if (top <= 0.0f)
        top = 0.0f;
    if (width <= right)
        right = width;
    if (height <= bottom)
        bottom = height;
    *prcDestination = CMilRectF(left, top, right, bottom);
}

// 10240's CPrimitive::Draw (0x180117290) through CDrawingContext::DrawPrimitiveMesh (0x1800F303C): a visual of no size
// draws nothing; a colour fills the visual (when its alpha is above 0), a surface the destination its stretch gives;
// both at the content opacity (OpenDWM's multiply opacity, D4; 10240's opacity stack: none at 0), each edge antialiased
// (DrawPrimitiveMesh's edge flags, c_edgesAntialiased). D7f's effects are not drawn yet.
HRESULT CMilPrimitiveDuce::Draw(CDrawingContext *pContext, float width, float height) const
{
    HRESULT hr = S_OK;
    const float rOpacity = pContext->GetContentOpacity();
    if (!(width > 0.0f) || !(height > 0.0f) || !(rOpacity > 0.0f))
        return S_OK;
    switch (m_mode)
    {
    case MilPrimitiveMode::Color:
        if (m_color.a > 0.0f)
        {
            D3DCOLORVALUE color = Convert_MilColorF_sRGB_To_MilColorF_scRGB(m_color);
            color.a *= rOpacity;
            PrimitiveBuffer::Primitive primitive = {};
            primitive.right = width;
            primitive.bottom = height;
            primitive.m11 = 1.0f;
            primitive.m22 = 1.0f;
            primitive.edgeFlags = c_edgesAntialiased;
            PrimitiveMesh mesh;
            MilBitmapSampling sampling = {};
            if (CMilPrimitiveGroupDuce::BuildMesh(pContext, primitive, &mesh))
                IFC(pContext->FillPrimitiveMesh(mesh, nullptr, nullptr, sampling, &color), 41962);
        }
        break;
    case MilPrimitiveMode::Surface:
        IFC(DrawSurface(pContext, width, height, rOpacity), 41963);
        break;
    default:
        break;
    }
Cleanup:
    return hr;
}

// The surface's part in its destination, through the primitive group's surface fill (CMilPrimitiveGroupDuce::
// DrawLayerPrimitive: a white layer, so the texels as they are, an opaque buffer's alpha taken as 1). Each point of the
// destination samples the surface where the visual-to-source transform, then the source-to-surface one, take it. A swap
// chain's source is the part of its buffer shown, through its transform (10240: CalculateSwapChainContentSize
// 0x180116CC8); another surface's, the command's source rectangle and matrix.
HRESULT CMilPrimitiveDuce::DrawSurface(CDrawingContext *pContext, float width, float height, float rOpacity) const
{
    const CMilCompositionSurfaceBitmapDuce *pSurface = m_pSurface;
    IMILBitmapSource *pBitmap = pSurface ? pSurface->GetBitmapNoRef() : nullptr;
    if (!pBitmap)
        return S_OK;

    HRESULT hr = S_OK;
    CMILMatrix sourceToSurface;     // from the source's space to the surface's 0..1
    float sourceWidth, sourceHeight;
    if (pSurface->IsSwapChain())
    {
        UINT bufferWidth = 0, bufferHeight = 0;
        CMilRectF rcShown, rcContent;
        CMILMatrix bufferToContent;
        IFC(pBitmap->GetSize(&bufferWidth, &bufferHeight), 41964);
        pSurface->GetShownPart(&rcShown, &bufferToContent);
        if (rcShown.IsEmpty() || !bufferWidth || !bufferHeight)
            goto Cleanup;
        bufferToContent.Transform2DBounds(rcShown, rcContent);
        sourceWidth = rcContent.right - rcContent.left;
        sourceHeight = rcContent.bottom - rcContent.top;
        // The source's origin is the content's corner; then back to the buffer's pixels, then to its 0..1.
        CMILMatrix contentToBuffer = bufferToContent, toCorner, toUnit;
        if (!contentToBuffer.Invert())
            goto Cleanup;
        toCorner.SetToIdentity();
        toCorner.m[12] = rcContent.left;
        toCorner.m[13] = rcContent.top;
        toUnit.SetToIdentity();
        toUnit.m[0] = 1.0f / static_cast<float>(bufferWidth);
        toUnit.m[5] = 1.0f / static_cast<float>(bufferHeight);
        sourceToSurface.SetToMultiplyResult(toCorner, contentToBuffer);
        sourceToSurface.SetToMultiplyResult(sourceToSurface, toUnit);
    }
    else
    {
        sourceWidth = m_rcSource.right - m_rcSource.left;
        sourceHeight = m_rcSource.bottom - m_rcSource.top;
        ToMatrix(m_rgSourceToSurface, &sourceToSurface);
    }
    if (!(sourceWidth > 0.0f) || !(sourceHeight > 0.0f))
        goto Cleanup;

    {
        float rgVisualToSource[6];
        bool fIdentity;
        CMilRectF rcDestination;
        CalculateDestinationRect(sourceWidth, sourceHeight, width, height, m_stretch, m_horizontalRatio,
                                 m_verticalRatio, &rcDestination, rgVisualToSource, &fIdentity);
        if (!(rcDestination.right > rcDestination.left) || !(rcDestination.bottom > rcDestination.top))
            goto Cleanup;

        CMILMatrix visualToSource, visualToSurface;
        ToMatrix(rgVisualToSource, &visualToSource);
        visualToSurface.SetToMultiplyResult(visualToSource, sourceToSurface);

        PrimitiveBuffer::Primitive primitive = {};
        primitive.left = rcDestination.left;
        primitive.top = rcDestination.top;
        primitive.right = rcDestination.right;
        primitive.bottom = rcDestination.bottom;
        primitive.m11 = 1.0f;
        primitive.m22 = 1.0f;
        primitive.edgeFlags = c_edgesAntialiased;
        PrimitiveMesh mesh;
        if (!CMilPrimitiveGroupDuce::BuildMesh(pContext, primitive, &mesh))
            goto Cleanup;
        PrimitiveBuffer::Layer layer = {};
        for (UINT i = 0; i < 4; ++i)
            layer.color[i] = 1.0f;
        float rgVisualToSurface[6];
        To3x2(visualToSurface, rgVisualToSurface);
        for (UINT i = 0; i < 6; ++i)
            layer.surface[i] = rgVisualToSurface[i];
        layer.surface[8] = 1.0f;    // the clamp rectangle: the whole surface
        layer.surface[9] = 1.0f;
        // Sampled as the visual's render options say, clamped (10240's DrawPrimitiveMesh 0x1800F303C).
        MilBitmapSampling sampling;
        sampling.interpolationMode = pContext->GetInterpolationMode();
        sampling.wrapMode = MilBitmapWrapMode::Extend;
        IFC(CMilPrimitiveGroupDuce::DrawLayerPrimitive(pContext, mesh, layer, pBitmap, pSurface->IsOpaque(), false, rOpacity,
                                                       sampling),
            41965);
    }
Cleanup:
    return hr;
}
