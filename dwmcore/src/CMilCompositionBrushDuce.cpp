// OpenDWM: 19041 Windows.UI.Composition brushes (CMilCompositionBrushDuce.h).

#include "CMilCompositionBrushDuce.h"

#include <math.h>
#include <string.h>

#include "CDrawingContext.h"
#include "CMILMatrix.h"
#include "CMilComponentTransform2DDuce.h"
#include "CMilCompositionSurfaceBitmapDuce.h"
#include "CMilEffectTemplateDuce.h"
#include "CMilExpressionValue.h"
#include "CMilPrimitiveDuce.h"
#include "CMilPrimitiveGroupDuce.h"
#include "CMilPropertyBagDuce.h"
#include "CMilSlaveHandleTable.h"
#include "CMilTransformDuce.h"
#include "CMilVisualSurfaceDuce.h"
#include "ContentImage.h"
#include "EffectGraph.h"
#include "Instrumentation.h"
#include "MilMath.h"
#include "PixelConvert.h"
#include "PrimitiveMesh.h"

namespace
{
const UINT c_edgesAntialiased = 0x03030303;

// How many pixels a unit covers along each axis.
void GetScale(const CMILMatrix &matrix, float *pX, float *pY)
{
    *pX = sqrtf(matrix.m[0] * matrix.m[0] + matrix.m[1] * matrix.m[1]);
    *pY = sqrtf(matrix.m[4] * matrix.m[4] + matrix.m[5] * matrix.m[5]);
}

// A nine-grid's three slices of from..to; insets that do not fit are scaled down together.
void GetSlices(float from, float to, float first, float last, float (&slices)[4])
{
    const float sum = first + last;
    if (sum > to - from && sum > 0.0f)
    {
        const float r = (to - from) / sum;
        first *= r;
        last *= r;
    }
    slices[0] = from;
    slices[1] = from + first;
    slices[2] = to - last;
    slices[3] = to;
}

// A primitive's layer map (PrimitiveBuffer::Layer): the brush's space to the texture's 0..1, and its clamp rectangle.
void SetTextureMap(const BrushTexture &texture, const float (&rgToSource)[6], float (&map)[10])
{
    const CMilRectF &rcClamp = texture.fClamp ? texture.rcClamp : texture.rcSource;
    const float u = texture.texelsX / texture.width, v = texture.texelsY / texture.height;
    map[0] = rgToSource[0] * u;
    map[1] = rgToSource[1] * v;
    map[2] = rgToSource[2] * u;
    map[3] = rgToSource[3] * v;
    map[4] = rgToSource[4] * u + texture.rcSource.left / texture.width;
    map[5] = rgToSource[5] * v + texture.rcSource.top / texture.height;
    map[6] = rcClamp.left / texture.width;
    map[7] = rcClamp.top / texture.height;
    map[8] = rcClamp.right / texture.width;
    map[9] = rcClamp.bottom / texture.height;
}

bool BuildRectMesh(CDrawingContext *pContext, const CMilRectF &rc, UINT edgeFlags, PrimitiveMesh *pMesh)
{
    PrimitiveBuffer::Primitive primitive = {};
    primitive.left = rc.left;
    primitive.top = rc.top;
    primitive.right = rc.right;
    primitive.bottom = rc.bottom;
    primitive.m11 = 1.0f;
    primitive.m22 = 1.0f;
    // A min blend takes the MIN of the premultiplied colour, so an antialiased edge would be black: none, as 19041 leaves
    // what an edge hardly covers. It does so for all that is not opaque (its shaders' MinBlend stage adds 1 - alpha to the
    // colour before the MIN); ours has no shader for that.
    primitive.edgeFlags = pContext->m_renderOptions.compositingMode == MilCompositingMode::DCompMinBlend ? 0 : edgeFlags;
    return CMilPrimitiveGroupDuce::BuildMesh(pContext, primitive, pMesh);
}

// Antialias only outer edges (and the hollow cutout edges when center is hollow) so adjacent nine-grid slices never
// show fractional-pixel seams where they meet. Edge byte shifts match PrimitiveMesh.cpp (top 0, right 8, bottom 16,
// left 24).
UINT NineGridSliceEdgeFlags(UINT row, UINT col, bool fHollow)
{
    UINT flags = 0;
    if (row == 0 || (fHollow && row == 2 && col == 1))
        flags |= 0x00000003;
    if (col == 2 || (fHollow && row == 1 && col == 0))
        flags |= 0x00000300;
    if (row == 2 || (fHollow && row == 0 && col == 1))
        flags |= 0x00030000;
    if (col == 0 || (fHollow && row == 1 && col == 2))
        flags |= 0x03000000;
    return flags;
}
}

// ---------------------------------------------------------------------------------------------------------------------
// CMilCompositionBrushDuce

bool CMilCompositionBrushDuce::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_COMPOSITIONBRUSH || type == TYPE_DCOMPCONTENT;
}

HRESULT CMilCompositionBrushDuce::FillColorRect(CDrawingContext *pContext, const CMilRectF &rc,
                                                const D3DCOLORVALUE &srgbColor, float rOpacity)
{
    if (!(rc.right > rc.left) || !(rc.bottom > rc.top) || !(srgbColor.a > 0.0f) || !(rOpacity > 0.0f))
        return S_OK;
    D3DCOLORVALUE color = Convert_MilColorF_sRGB_To_MilColorF_scRGB(srgbColor);
    color.a *= rOpacity;
    PrimitiveMesh mesh;
    MilBitmapSampling sampling = {};
    if (BuildRectMesh(pContext, rc, c_edgesAntialiased, &mesh))
        return TraceHR(pContext->FillPrimitiveMesh(mesh, nullptr, nullptr, sampling, &color), 44281);
    return S_OK;
}

HRESULT CMilCompositionBrushDuce::FillBounds(CDrawingContext *pContext, const CMilRectF &rc)
{
    const D3DCOLORVALUE white = {1.0f, 1.0f, 1.0f, 1.0f};
    return FillColorRect(pContext, rc, white, 1.0f);
}

void CMilCompositionBrushDuce::GetTransformMatrix(CMilTransformDuce *pTransform, float width, float height,
                                                  CMILMatrix *pMatrix)
{
    const CMILMatrix *pValue = nullptr;
    pMatrix->SetToIdentity();
    if (!pTransform)
        return;
    if (pTransform->IsOfType(TYPE_COMPONENTTRANSFORM2D))
        static_cast<const CMilComponentTransform2DDuce *>(pTransform)->GetMatrixForSize(width, height, pMatrix);
    else if (SUCCEEDED(pTransform->GetMatrix(&pValue)) && pValue)
        *pMatrix = *pValue;
}

HRESULT CMilCompositionBrushDuce::DrawTexture(CDrawingContext *pContext, const CMilRectF &rcDest,
                                              const float (&rgToSource)[6], const BrushTexture &texture,
                                              const MilBitmapSampling &sampling, const D3DCOLORVALUE *pMaskColor,
                                              float rOpacity, UINT edgeFlags)
{
    PrimitiveMesh mesh;
    PrimitiveBuffer::Layer layer = {};
    if (!texture.pBitmap || !BuildRectMesh(pContext, rcDest, edgeFlags, &mesh))
        return S_OK;
    const D3DCOLORVALUE white = {1.0f, 1.0f, 1.0f, 1.0f};
    memcpy(layer.color, pMaskColor ? pMaskColor : &white, sizeof(layer.color));
    SetTextureMap(texture, rgToSource, pMaskColor ? layer.mask : layer.surface);
    return TraceHR(CMilPrimitiveGroupDuce::DrawLayerPrimitive(pContext, mesh, layer, texture.pBitmap, texture.fOpaque,
                                                              pMaskColor != nullptr, rOpacity, sampling),
                   44287);
}

HRESULT CMilCompositionBrushDuce::RenderImage(const CMilCompositionBrushDuce *pBrush, float width, float height,
                                              const RECT &rc, CContentImage *pImage)
{
    HRESULT hr = pImage->Create(rc);
    if (SUCCEEDED(hr) && pBrush->HasBackdropBlur())
        hr = pImage->CopyTarget();      // what the brush reads (and a plain backdrop is)
    if (SUCCEEDED(hr))
        hr = pImage->Begin();
    if (SUCCEEDED(hr))
    {
        hr = pBrush->Draw(pImage->GetContext(), width, height);
        pImage->End();
    }
    return TraceHR(hr, 44745);
}

HRESULT CMilCompositionBrushDuce::RenderTexture(CDrawingContext *pContext, float width, float height, float rScaleX,
                                                float rScaleY, BrushTexture *pTexture) const
{
    HRESULT hr = S_OK;
    CContentImage image(pContext);
    CMILMatrix world;
    const float cx = ceilf(width * rScaleX - 0.001f), cy = ceilf(height * rScaleY - 0.001f);
    *pTexture = BrushTexture();
    if (!(cx > 0.0f) || !(cy > 0.0f) || !(cx <= CContentImage::c_cMaxSide) || !(cy <= CContentImage::c_cMaxSide))
        return S_OK;
    const RECT rc = {0, 0, static_cast<LONG>(cx), static_cast<LONG>(cy)};
    pTexture->width = cx;
    pTexture->height = cy;
    pTexture->rcSource = CMilRectF(0.0f, 0.0f, cx, cy);
    pTexture->texelsX = cx / width;
    pTexture->texelsY = cy / height;
    world.SetToIdentity();
    world.m[0] = pTexture->texelsX;
    world.m[5] = pTexture->texelsY;
    IFC(image.Create(rc), 44746);
    IFC(image.Begin(&world), 44747);
    hr = Draw(pContext, width, height);
    image.End();
    IFC(hr, 44748);
    pTexture->pBitmap = image.Get().pBitmap;
    pTexture->pBitmap->AddRef();
Cleanup:
    return hr;
}

// ---------------------------------------------------------------------------------------------------------------------
// CMilColorBrushDuce

bool CMilColorBrushDuce::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_COLORBRUSH || CMilCompositionBrushDuce::IsOfType(type);
}

HRESULT CMilColorBrushDuce::ProcessSetColor(CMilSlaveHandleTable *pTable, const MILCMD_COLORBRUSH_SETCOLOR *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    if (memcmp(&m_color, &pCmd->color, sizeof(m_color)) != 0)
    {
        m_color = pCmd->color;
        NotifyOnChanged(NotificationEventArgs::None);
    }
    return S_OK;
}

HRESULT CMilColorBrushDuce::SetProperty(UINT property, UINT valueType, const float *pValue)
{
    if (property != MilAnimatedProperty::ColorBrushColor || valueType != MilExpressionType::Vector4)
        return TraceHR(E_INVALIDARG, 44282);
    D3DCOLORVALUE color = {pValue[0], pValue[1], pValue[2], pValue[3]};
    if (memcmp(&m_color, &color, sizeof(m_color)) != 0)
    {
        m_color = color;
        NotifyOnChanged(NotificationEventArgs::None);
    }
    return S_OK;
}

HRESULT CMilColorBrushDuce::GetSourcePropertyValue(UINT property, CMilExpressionValue *pValue) const
{
    if (property != MilAnimatedProperty::ColorBrushColor)
        return TraceHR(E_INVALIDARG, 44283);
    float rg[4] = {m_color.r, m_color.g, m_color.b, m_color.a};
    return pValue->Set(MilExpressionType::Vector4, rg);
}

HRESULT CMilColorBrushDuce::Draw(CDrawingContext *pContext, float width, float height) const
{
    const float rOpacity = pContext->GetContentOpacity();
    if (!(width > 0.0f) || !(height > 0.0f) || !(rOpacity > 0.0f))
        return S_OK;
    return FillColorRect(pContext, CMilRectF(0.0f, 0.0f, width, height), m_color, rOpacity);
}

// ---------------------------------------------------------------------------------------------------------------------
// CMilSurfaceBrushDuce

CMilSurfaceBrushDuce::CMilSurfaceBrushDuce(CComposition *pComposition)
    : CMilCompositionBrushDuce(pComposition), m_pSurface(nullptr), m_pGroup(nullptr), m_pVisualSurface(nullptr),
      m_pTransform(nullptr), m_stretch(MilCompositionStretch::Uniform), m_horizontalRatio(0.5f), m_verticalRatio(0.5f),
      m_interpolationMode(MilBitmapInterpolationMode::Linear), m_fSnapToPixels(false)
{
    memset(m_rcSource, 0, sizeof(m_rcSource));
}

CMilSurfaceBrushDuce::~CMilSurfaceBrushDuce()
{
    UnRegisterNotifiers();
}

bool CMilSurfaceBrushDuce::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_SURFACEBRUSH || CMilCompositionBrushDuce::IsOfType(type);
}

void CMilSurfaceBrushDuce::UnRegisterNotifiers()
{
    UnRegisterNotifier(m_pSurface);
    UnRegisterNotifier(m_pGroup);
    UnRegisterNotifier(m_pVisualSurface);
    UnRegisterNotifier(m_pTransform);
}

// 19041's CSurfaceBrush::SetSurface (0x1800A0D3C) takes a composition surface (type 40), a visual surface (200), type 83
// or a primitive group (127): a virtual surface's tiles, as EdgeHTML draws its pages (Search's results). A handle of
// another type is taken as none.
HRESULT CMilSurfaceBrushDuce::ProcessSetSurface(CMilSlaveHandleTable *pTable,
                                                const MILCMD_SURFACEBRUSH_SETSURFACE *pCmd)
{
    HRESULT hr = S_OK;
    CMilCompositionSurfaceBitmapDuce *pSurface = nullptr;
    CMilPrimitiveGroupDuce *pGroup = nullptr;
    CMilVisualSurfaceDuce *pVisualSurface = nullptr;
    if (pCmd->hSurface)
    {
        pSurface = static_cast<CMilCompositionSurfaceBitmapDuce *>(
            pTable->GetResource(pCmd->hSurface, TYPE_COMPOSITIONSURFACEBITMAP));
        if (!pSurface)
            pGroup = static_cast<CMilPrimitiveGroupDuce *>(pTable->GetResource(pCmd->hSurface, TYPE_PRIMITIVEGROUP));
        if (!pSurface && !pGroup)
            pVisualSurface =
                static_cast<CMilVisualSurfaceDuce *>(pTable->GetResource(pCmd->hSurface, TYPE_VISUALSURFACE));
    }
    if (pVisualSurface != m_pVisualSurface)
    {
        if (pVisualSurface)
            IFC(RegisterNotifier(pVisualSurface), 44749);
        UnRegisterNotifier(m_pVisualSurface);
        m_pVisualSurface = pVisualSurface;
    }
    if (pSurface != m_pSurface)
    {
        if (pSurface)
            IFC(RegisterNotifier(pSurface), 44284);
        UnRegisterNotifier(m_pSurface);
        m_pSurface = pSurface;
    }
    if (pGroup != m_pGroup)
    {
        if (pGroup)
            IFC(RegisterNotifier(pGroup), 44605);
        UnRegisterNotifier(m_pGroup);
        m_pGroup = pGroup;
    }
    memcpy(m_rcSource, pCmd->rcSource, sizeof(m_rcSource));
    NotifyOnChanged(NotificationEventArgs::None);
Cleanup:
    return hr;
}

HRESULT CMilSurfaceBrushDuce::ProcessSetStretch(CMilSlaveHandleTable *pTable,
                                                const MILCMD_SURFACEBRUSH_SETSTRETCH *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    if (m_stretch != pCmd->stretch)
    {
        m_stretch = pCmd->stretch;
        NotifyOnChanged(NotificationEventArgs::None);
    }
    return S_OK;
}

HRESULT CMilSurfaceBrushDuce::ProcessSetAlignment(CMilSlaveHandleTable *pTable,
                                                  const MILCMD_SURFACEBRUSH_SETALIGNMENT *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    float &target = pCmd->fVertical ? m_verticalRatio : m_horizontalRatio;
    if (target != pCmd->ratio)
    {
        target = pCmd->ratio;
        NotifyOnChanged(NotificationEventArgs::None);
    }
    return S_OK;
}

HRESULT CMilSurfaceBrushDuce::ProcessSetTransform(CMilSlaveHandleTable *pTable,
                                                  const MILCMD_SURFACEBRUSH_SETTRANSFORM *pCmd)
{
    HRESULT hr = S_OK;
    CMilTransformDuce *pTransform = nullptr;
    if (pCmd->hTransform)
    {
        pTransform = static_cast<CMilTransformDuce *>(pTable->GetResource(pCmd->hTransform, TYPE_TRANSFORM));
        if (!pTransform)
            return TraceHR(UCEERR_MALFORMEDPACKET, 44285);
    }
    if (pTransform != m_pTransform)
    {
        if (pTransform)
            IFC(RegisterNotifier(pTransform), 44286);
        UnRegisterNotifier(m_pTransform);
        m_pTransform = pTransform;
        NotifyOnChanged(NotificationEventArgs::None);
    }
Cleanup:
    return hr;
}

HRESULT CMilSurfaceBrushDuce::ProcessSetInterpolation(CMilSlaveHandleTable *pTable,
                                                      const MILCMD_SURFACEBRUSH_SETINTERPOLATION *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    if (m_interpolationMode != pCmd->mode)
    {
        m_interpolationMode = pCmd->mode;
        NotifyOnChanged(NotificationEventArgs::None);
    }
    return S_OK;
}

// 19041's SURFACEBRUSH_SETSNAPTOPIXELS (0x181).
HRESULT CMilSurfaceBrushDuce::ProcessSetSnapToPixels(CMilSlaveHandleTable *pTable,
                                                     const MILCMD_SURFACEBRUSH_SETSNAPTOPIXELS *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    const bool fSnap = pCmd->fSnap != 0;
    if (m_fSnapToPixels != fSnap)
    {
        m_fSnapToPixels = fSnap;
        NotifyOnChanged(NotificationEventArgs::None);
    }
    return S_OK;
}

// 19041's CSurfaceBrush::SetProperty (0x1801EEA40).
HRESULT CMilSurfaceBrushDuce::SetProperty(UINT property, UINT valueType, const float *pValue)
{
    if (valueType != MilExpressionType::Scalar)
        return TraceHR(E_INVALIDARG, 45002);
    if (property == MilAnimatedProperty::SurfaceBrushSnapToPixels)
    {
        MILCMD_SURFACEBRUSH_SETSNAPTOPIXELS cmd = {MilCmdSurfaceBrushSetSnapToPixels, 0, *pValue != 0.0f};
        return ProcessSetSnapToPixels(nullptr, &cmd);
    }
    if (property != MilAnimatedProperty::SurfaceBrushHorizontalRatio &&
        property != MilAnimatedProperty::SurfaceBrushVerticalRatio)
        return TraceHR(E_INVALIDARG, 45003);
    MILCMD_SURFACEBRUSH_SETALIGNMENT cmd = {};
    cmd.fVertical = property == MilAnimatedProperty::SurfaceBrushVerticalRatio;
    cmd.ratio = *pValue;
    return ProcessSetAlignment(nullptr, &cmd);
}

HRESULT CMilSurfaceBrushDuce::GetSourcePropertyValue(UINT property, CMilExpressionValue *pValue) const
{
    switch (property)
    {
    case MilAnimatedProperty::SurfaceBrushHorizontalRatio: pValue->SetScalar(m_horizontalRatio); return S_OK;
    case MilAnimatedProperty::SurfaceBrushVerticalRatio: pValue->SetScalar(m_verticalRatio); return S_OK;
    case MilAnimatedProperty::SurfaceBrushSnapToPixels: pValue->SetScalar(m_fSnapToPixels ? 1.0f : 0.0f); return S_OK;
    default: return TraceHR(E_INVALIDARG, 45004);
    }
}

// The size a brush lays out, in the source's units: a source rectangle's, else a bitmap's or a visual surface's. False:
// nothing to show.
bool CMilSurfaceBrushDuce::GetSourceSize(float *pWidth, float *pHeight) const
{
    *pWidth = *pHeight = 0.0f;
    if (m_pVisualSurface)
    {
        *pWidth = m_pVisualSurface->GetSize()[0];
        *pHeight = m_pVisualSurface->GetSize()[1];
    }
    else if (m_rcSource[2] > m_rcSource[0] && m_rcSource[3] > m_rcSource[1])
    {
        *pWidth = static_cast<float>(m_rcSource[2] - m_rcSource[0]);
        *pHeight = static_cast<float>(m_rcSource[3] - m_rcSource[1]);
    }
    else if (IMILBitmapSource *pBitmap = m_pSurface ? m_pSurface->GetBitmapNoRef() : nullptr)
    {
        UINT cx = 0, cy = 0;
        if (SUCCEEDED(pBitmap->GetSize(&cx, &cy)))
        {
            *pWidth = static_cast<float>(cx);
            *pHeight = static_cast<float>(cy);
        }
    }
    return *pWidth > 0.0f && *pHeight > 0.0f;
}

// 19041's CSurfaceBrush::ComputeLayout (0x1800871D0), without the brush's transform.
bool CMilSurfaceBrushDuce::GetLayout(float width, float height, BrushLayout *pLayout) const
{
    float (&m)[6] = pLayout->rgVisualToSource;
    bool fIdentity;
    if (!GetSourceSize(&pLayout->sourceWidth, &pLayout->sourceHeight))
        return false;
    CMilPrimitiveDuce::CalculateDestinationRect(pLayout->sourceWidth, pLayout->sourceHeight, width, height, m_stretch,
                                                m_horizontalRatio, m_verticalRatio, &pLayout->rcShown, m, &fIdentity);
    if (!(pLayout->rcShown.right > pLayout->rcShown.left) || !(pLayout->rcShown.bottom > pLayout->rcShown.top) ||
        !(m[0] > 0.0f) || !(m[3] > 0.0f))
        return false;
    pLayout->rcWhole = CMilRectF(-m[4] / m[0], -m[5] / m[3], (pLayout->sourceWidth - m[4]) / m[0],
                                 (pLayout->sourceHeight - m[5]) / m[3]);
    return true;
}

// The bitmap that has the source, at about rScaleX by rScaleY pixels a unit where it is drawn for the purpose.
HRESULT CMilSurfaceBrushDuce::GetTexture(float rScaleX, float rScaleY, BrushTexture *pTexture) const
{
    IMILBitmapSource *pBitmap = nullptr;
    UINT cx = 0, cy = 0;
    *pTexture = BrushTexture();
    if (m_pVisualSurface)
    {
        HRESULT hr = m_pVisualSurface->GetBitmap(rScaleX, rScaleY, &pBitmap);
        if (FAILED(hr))
            return TraceHR(hr, 44740);
    }
    else if (m_pSurface)
    {
        pBitmap = m_pSurface->GetBitmapNoRef();
        if (pBitmap)
            pBitmap->AddRef();
    }
    if (!pBitmap)
        return S_OK;
    if (FAILED(pBitmap->GetSize(&cx, &cy)) || !cx || !cy)
    {
        pBitmap->Release();
        return S_OK;
    }
    pTexture->pBitmap = pBitmap;
    pTexture->width = static_cast<float>(cx);
    pTexture->height = static_cast<float>(cy);
    pTexture->texelsX = pTexture->texelsY = 1.0f;
    pTexture->rcSource = CMilRectF(0.0f, 0.0f, pTexture->width, pTexture->height);
    if (m_pVisualSurface)
    {
        pTexture->texelsX = pTexture->width / m_pVisualSurface->GetSize()[0];
        pTexture->texelsY = pTexture->height / m_pVisualSurface->GetSize()[1];
        return S_OK;
    }
    pTexture->fOpaque = m_pSurface->IsOpaque();
    if (m_rcSource[2] > m_rcSource[0] && m_rcSource[3] > m_rcSource[1])
        pTexture->rcSource = CMilRectF(static_cast<float>(m_rcSource[0]), static_cast<float>(m_rcSource[1]),
                                       static_cast<float>(m_rcSource[2]), static_cast<float>(m_rcSource[3]));
    return S_OK;
}

MilBitmapSampling CMilSurfaceBrushDuce::GetSampling() const
{
    const MilBitmapSampling sampling = {static_cast<MilBitmapInterpolationMode::Enum>(m_interpolationMode),
                                        MilBitmapWrapMode::Extend};
    return sampling;
}

bool CMilSurfaceBrushDuce::HasTransform(float width, float height, CMILMatrix *pMatrix) const
{
    GetTransformMatrix(m_pTransform, width, height, pMatrix);
    return !pMatrix->IsIdentity();
}

// The source stretched and aligned into the visual; under the brush's transform the whole of it, clipped to the visual
// (CSurfaceBrush::GetBrushParameters 0x1800565B0). SnapToPixels moves its corner to a whole device pixel. pMaskColor:
// the colour times the source's alpha.
HRESULT CMilSurfaceBrushDuce::DrawSurface(CDrawingContext *pContext, float width, float height,
                                          const D3DCOLORVALUE *pMaskColor, float rOpacity) const
{
    HRESULT hr = S_OK;
    BrushLayout layout;
    BrushTexture texture = {};
    CMILMatrix brushToVisual, world, toDevice;
    CMilRectF rcDest;
    bool fClip = false, fTransform = false;
    float rScaleX, rScaleY;
    if (!GetLayout(width, height, &layout))
        return S_OK;
    if (pContext->IsBounding())
        return FillBounds(pContext, HasTransform(width, height, &brushToVisual) ? GetBounds(width, height)
                                                                               : layout.rcShown);

    rcDest = layout.rcShown;
    CContentImage::GetWorld(pContext, &world);
    toDevice = world;
    if (HasTransform(width, height, &brushToVisual) || m_fSnapToPixels)
    {
        IFC(pContext->PushPrimitiveClip(GetBounds(width, height), IdentityMatrix), 44741);
        fClip = true;
        toDevice.SetToMultiplyResult(brushToVisual, world);
        if (m_fSnapToPixels)
        {
            const float left = layout.rcWhole.left, top = layout.rcWhole.top;
            const float x = left * toDevice.m[0] + top * toDevice.m[4] + toDevice.m[12];
            const float y = left * toDevice.m[1] + top * toDevice.m[5] + toDevice.m[13];
            toDevice.m[12] += floorf(x + 0.5f) - x;
            toDevice.m[13] += floorf(y + 0.5f) - y;
        }
        IFC(pContext->PushTransform(&toDevice, false), 44742);
        fTransform = true;
        rcDest = layout.rcWhole;
    }
    GetScale(toDevice, &rScaleX, &rScaleY);
    IFC(GetTexture(rScaleX / layout.rgVisualToSource[0], rScaleY / layout.rgVisualToSource[3], &texture), 44743);
    IFC(DrawTexture(pContext, rcDest, layout.rgVisualToSource, texture, GetSampling(), pMaskColor, rOpacity,
                    c_edgesAntialiased),
        44744);
Cleanup:
    if (texture.pBitmap)
        texture.pBitmap->Release();
    if (fTransform)
        pContext->PopTransform();
    if (fClip)
        pContext->PopPrimitiveClip();
    return hr;
}

// A primitive group as the surface, as 19041 draws it (CSurfaceBrush::GetBrushParameters 0x1800565B0, through a
// CPrimitiveGroupDrawListBrush): the surface is the brush's source rectangle in the group's space (ComputeLayout
// 0x1800871D0), stretched, aligned and transformed onto the visual as a buffer is, and the group is drawn through that
// mapping, clipped to the rectangle and to the visual. An empty source rectangle shows nothing.
HRESULT CMilSurfaceBrushDuce::DrawGroup(CDrawingContext *pContext, float width, float height) const
{
    HRESULT hr = S_OK;
    const float left = static_cast<float>(m_rcSource[0]);
    const float top = static_cast<float>(m_rcSource[1]);
    BrushLayout layout;
    CMILMatrix brushToVisual, surfaceToVisual;
    if (!GetLayout(width, height, &layout))
        return S_OK;
    surfaceToVisual.SetToIdentity();
    surfaceToVisual.m[0] = 1.0f / layout.rgVisualToSource[0];
    surfaceToVisual.m[5] = 1.0f / layout.rgVisualToSource[3];
    surfaceToVisual.m[12] = layout.rcWhole.left - left * surfaceToVisual.m[0];
    surfaceToVisual.m[13] = layout.rcWhole.top - top * surfaceToVisual.m[5];
    GetTransformMatrix(m_pTransform, width, height, &brushToVisual);
    surfaceToVisual.SetToMultiplyResult(surfaceToVisual, brushToVisual);

    bool fVisualClip = false, fTransform = false, fSourceClip = false;
    IFC(pContext->PushPrimitiveClip(GetBounds(width, height), IdentityMatrix), 44606);
    fVisualClip = true;
    IFC(pContext->PushTransform(&surfaceToVisual, true), 44607);
    fTransform = true;
    IFC(pContext->PushPrimitiveClip(
            CMilRectF(left, top, left + layout.sourceWidth, top + layout.sourceHeight), IdentityMatrix),
        44608);
    fSourceClip = true;
    IFC(m_pGroup->Draw(pContext), 44609);
Cleanup:
    if (fSourceClip)
        pContext->PopPrimitiveClip();
    if (fTransform)
        pContext->PopTransform();
    if (fVisualClip)
        pContext->PopPrimitiveClip();
    return hr;
}

HRESULT CMilSurfaceBrushDuce::Draw(CDrawingContext *pContext, float width, float height) const
{
    const float rOpacity = pContext->GetContentOpacity();
    if (!(width > 0.0f) || !(height > 0.0f) || !(rOpacity > 0.0f))
        return S_OK;
    return m_pGroup ? DrawGroup(pContext, width, height) : DrawSurface(pContext, width, height, nullptr, rOpacity);
}

// ---------------------------------------------------------------------------------------------------------------------
// CMilNineGridBrushDuce

CMilNineGridBrushDuce::CMilNineGridBrushDuce(CComposition *pComposition)
    : CMilCompositionBrushDuce(pComposition), m_pSource(nullptr), m_left(0.0f), m_leftScale(1.0f), m_top(0.0f),
      m_topScale(1.0f), m_right(0.0f), m_rightScale(1.0f), m_bottom(0.0f), m_bottomScale(1.0f),
      m_fIsCenterHollow(false)
{
}

CMilNineGridBrushDuce::~CMilNineGridBrushDuce()
{
    UnRegisterNotifiers();
}

bool CMilNineGridBrushDuce::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_NINEGRIDBRUSH || CMilCompositionBrushDuce::IsOfType(type);
}

void CMilNineGridBrushDuce::UnRegisterNotifiers()
{
    UnRegisterNotifier(m_pSource);
}

bool CMilNineGridBrushDuce::HasBackdropBlur() const
{
    return m_pSource && m_pSource->HasBackdropBlur();
}

bool CMilNineGridBrushDuce::HasWindowBackdrop() const
{
    return m_pSource && m_pSource->HasWindowBackdrop();
}

HRESULT CMilNineGridBrushDuce::ProcessSetSource(CMilSlaveHandleTable *pTable,
                                                const MILCMD_NINEGRIDBRUSH_SETSOURCE *pCmd)
{
    HRESULT hr = S_OK;
    CMilCompositionBrushDuce *pSource = nullptr;
    if (pCmd->hSource)
    {
        pSource = static_cast<CMilCompositionBrushDuce *>(
            pTable->GetResource(pCmd->hSource, TYPE_COMPOSITIONBRUSH));
        if (!pSource)
            return TraceHR(UCEERR_MALFORMEDPACKET, 44290);
    }
    if (pSource != m_pSource)
    {
        if (pSource)
            IFC(RegisterNotifier(pSource), 44291);
        UnRegisterNotifier(m_pSource);
        m_pSource = pSource;
        NotifyOnChanged(NotificationEventArgs::None);
    }
Cleanup:
    return hr;
}

// 19041 CNineGridBrush::TryGetInsetFieldPointer (0x1800CB28C): 0/1 bottom, 3/4 left, 5/6 right, 8/9 top.
HRESULT CMilNineGridBrushDuce::ProcessSetInset(CMilSlaveHandleTable *pTable, const MILCMD_NINEGRIDBRUSH_SETINSET *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    if (FAILED(SetProperty(pCmd->propId, MilExpressionType::Scalar, &pCmd->value)))
        return TraceHR(UCEERR_MALFORMEDPACKET, 44292);
    return S_OK;
}

// 19041's CNineGridBrush::TryGetInsetFieldPointer (0x1800CB28C).
float *CMilNineGridBrushDuce::TryGetInset(UINT property)
{
    switch (property)
    {
    case 0: return &m_bottom;
    case 1: return &m_bottomScale;
    case 3: return &m_left;
    case 4: return &m_leftScale;
    case 5: return &m_right;
    case 6: return &m_rightScale;
    case 8: return &m_top;
    case 9: return &m_topScale;
    default: return nullptr;
    }
}

// 19041's CNineGridBrush::SetProperty (0x1801DA720).
HRESULT CMilNineGridBrushDuce::SetProperty(UINT property, UINT valueType, const float *pValue)
{
    float *pField = valueType == MilExpressionType::Scalar ? TryGetInset(property) : nullptr;
    if (!pField)
        return TraceHR(E_INVALIDARG, 45000);
    if (*pField != *pValue)
    {
        *pField = *pValue;
        NotifyOnChanged(NotificationEventArgs::None);
    }
    return S_OK;
}

HRESULT CMilNineGridBrushDuce::GetSourcePropertyValue(UINT property, CMilExpressionValue *pValue) const
{
    const float *pField = const_cast<CMilNineGridBrushDuce *>(this)->TryGetInset(property);
    if (!pField)
        return TraceHR(E_INVALIDARG, 45001);
    pValue->SetScalar(*pField);
    return S_OK;
}

HRESULT CMilNineGridBrushDuce::ProcessSetHollow(CMilSlaveHandleTable *pTable,
                                                const MILCMD_NINEGRIDBRUSH_SETHOLLOW *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    bool fHollow = pCmd->fHollow != 0;
    if (m_fIsCenterHollow != fHollow)
    {
        m_fIsCenterHollow = fHollow;
        NotifyOnChanged(NotificationEventArgs::None);
    }
    return S_OK;
}

HRESULT CMilNineGridBrushDuce::Draw(CDrawingContext *pContext, float width, float height) const
{
    return DrawGrid(pContext, width, height, nullptr, pContext->GetContentOpacity());
}

// 19041's CNineGridBrush::GetBrushParameters (0x180006F00) and CNineGridDrawListBrush::Initialize (0x18000771C): the grid
// divides the rectangle its source brush lays its surface out in, or the whole visual for a source without one. The
// source's insets are texels of the bitmap it is drawn from, the destination's are times their scales. A surface under a brush transform
// draws nothing. pMaskColor: the colour times the grid's alpha.
HRESULT CMilNineGridBrushDuce::DrawGrid(CDrawingContext *pContext, float width, float height,
                                        const D3DCOLORVALUE *pMaskColor, float rOpacity) const
{
    HRESULT hr = S_OK;
    if (!m_pSource || !(width > 0.0f) || !(height > 0.0f) || !(rOpacity > 0.0f))
        return S_OK;

    BrushLayout layout = {};
    layout.sourceWidth = width;
    layout.sourceHeight = height;
    layout.rcShown = GetBounds(width, height);
    layout.rgVisualToSource[0] = layout.rgVisualToSource[3] = 1.0f;
    const CMilSurfaceBrushDuce *pLayoutBrush = m_pSource->GetLayoutBrush();
    CMILMatrix matrix;
    if (pLayoutBrush && (pLayoutBrush->HasTransform(width, height, &matrix) ||
                         !pLayoutBrush->GetLayout(width, height, &layout)))
        return S_OK;
    const CMilRectF rcDest = layout.rcShown;
    const float (&map)[6] = layout.rgVisualToSource;
    const float rgInsets[4] = {m_left, m_right, m_top, m_bottom};
    const float rgScales[4] = {m_leftScale, m_rightScale, m_topScale, m_bottomScale};
    float dx[4], dy[4], sx[4], sy[4];
    GetSlices(rcDest.left, rcDest.right, rgInsets[0] * rgScales[0], rgInsets[1] * rgScales[1], dx);
    GetSlices(rcDest.top, rcDest.bottom, rgInsets[2] * rgScales[2], rgInsets[3] * rgScales[3], dy);

    if (m_pSource->IsOfType(TYPE_COLORBRUSH) || pContext->IsBounding())
    {
        D3DCOLORVALUE color = {1.0f, 1.0f, 1.0f, 1.0f};
        if (!pContext->IsBounding())
        {
            color = static_cast<const CMilColorBrushDuce *>(m_pSource)->m_color;
            if (pMaskColor)
            {
                const float alpha = color.a;
                color = *pMaskColor;
                color.a *= alpha;
            }
        }
        if (!m_fIsCenterHollow)
            return FillColorRect(pContext, rcDest, color, rOpacity);
        // 4 non-overlapping border strips around the hollow center.
        const CMilRectF rgStrips[4] = {
            CMilRectF(dx[0], dy[0], dx[3], dy[1]),
            CMilRectF(dx[0], dy[2], dx[3], dy[3]),
            CMilRectF(dx[0], dy[1], dx[1], dy[2]),
            CMilRectF(dx[2], dy[1], dx[3], dy[2]),
        };
        for (const CMilRectF &rc : rgStrips)
        {
            hr = FillColorRect(pContext, rc, color, rOpacity);
            if (FAILED(hr))
                return hr;
        }
        return S_OK;
    }

    BrushTexture texture = {};
    MilBitmapSampling sampling = {MilBitmapInterpolationMode::Linear, MilBitmapWrapMode::Extend};
    float rScaleX, rScaleY;
    CContentImage::GetWorld(pContext, &matrix);
    GetScale(matrix, &rScaleX, &rScaleY);
    if (pLayoutBrush == m_pSource && !pLayoutBrush->m_pGroup)
    {
        IFC(pLayoutBrush->GetTexture(rScaleX / map[0], rScaleY / map[3], &texture), 44750);
        sampling = pLayoutBrush->GetSampling();
    }
    else
    {
        IFC(m_pSource->RenderTexture(pContext, layout.sourceWidth, layout.sourceHeight, rScaleX / map[0],
                                     rScaleY / map[3], &texture),
            44751);
    }
    if (!texture.pBitmap)
        goto Cleanup;
    GetSlices(rcDest.left * map[0] + map[4], rcDest.right * map[0] + map[4], rgInsets[0] / texture.texelsX,
              rgInsets[1] / texture.texelsX, sx);
    GetSlices(rcDest.top * map[3] + map[5], rcDest.bottom * map[3] + map[5], rgInsets[2] / texture.texelsY,
              rgInsets[3] / texture.texelsY, sy);
    for (UINT row = 0; row < 3; ++row)
    {
        for (UINT col = 0; col < 3; ++col)
        {
            const CMilRectF rcSlice(dx[col], dy[row], dx[col + 1], dy[row + 1]);
            const float width1 = sx[col + 1] - sx[col], height1 = sy[row + 1] - sy[row];
            if ((m_fIsCenterHollow && row == 1 && col == 1) || !(rcSlice.right > rcSlice.left) ||
                !(rcSlice.bottom > rcSlice.top) || !(width1 > 0.0f) || !(height1 > 0.0f))
                continue;
            const float mx = width1 / (rcSlice.right - rcSlice.left), my = height1 / (rcSlice.bottom - rcSlice.top);
            const float rgMap[6] = {mx, 0.0f, 0.0f, my, sx[col] - rcSlice.left * mx, sy[row] - rcSlice.top * my};
            BrushTexture slice = texture;       // sampled within the slice
            slice.rcClamp = CMilRectF(texture.rcSource.left + sx[col] * texture.texelsX,
                                      texture.rcSource.top + sy[row] * texture.texelsY,
                                      texture.rcSource.left + sx[col + 1] * texture.texelsX,
                                      texture.rcSource.top + sy[row + 1] * texture.texelsY);
            slice.fClamp = true;
            IFC(DrawTexture(pContext, rcSlice, rgMap, slice, sampling, pMaskColor, rOpacity,
                            NineGridSliceEdgeFlags(row, col, m_fIsCenterHollow)),
                44752);
        }
    }
Cleanup:
    if (texture.pBitmap)
        texture.pBitmap->Release();
    return hr;
}

// ---------------------------------------------------------------------------------------------------------------------
// CMilMaskBrushDuce

CMilMaskBrushDuce::~CMilMaskBrushDuce()
{
    UnRegisterNotifiers();
}

bool CMilMaskBrushDuce::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_MASKBRUSH || CMilCompositionBrushDuce::IsOfType(type);
}

void CMilMaskBrushDuce::UnRegisterNotifiers()
{
    UnRegisterNotifier(m_pSource);
    UnRegisterNotifier(m_pMask);
}

bool CMilMaskBrushDuce::HasBackdropBlur() const
{
    return m_pSource && m_pSource->HasBackdropBlur();
}

bool CMilMaskBrushDuce::HasWindowBackdrop() const
{
    return m_pSource && m_pSource->HasWindowBackdrop();
}

HRESULT CMilMaskBrushDuce::ProcessSetSource(CMilSlaveHandleTable *pTable, const MILCMD_MASKBRUSH_SETSOURCE *pCmd)
{
    HRESULT hr = S_OK;
    CMilCompositionBrushDuce *pSource = nullptr;
    if (pCmd->hSource)
    {
        pSource = static_cast<CMilCompositionBrushDuce *>(
            pTable->GetResource(pCmd->hSource, TYPE_COMPOSITIONBRUSH));
        if (!pSource)
            return TraceHR(UCEERR_MALFORMEDPACKET, 44293);
    }
    if (pSource != m_pSource)
    {
        if (pSource)
            IFC(RegisterNotifier(pSource), 44294);
        UnRegisterNotifier(m_pSource);
        m_pSource = pSource;
        NotifyOnChanged(NotificationEventArgs::None);
    }
Cleanup:
    return hr;
}

HRESULT CMilMaskBrushDuce::ProcessSetMask(CMilSlaveHandleTable *pTable, const MILCMD_MASKBRUSH_SETMASK *pCmd)
{
    HRESULT hr = S_OK;
    CMilCompositionBrushDuce *pMask = nullptr;
    if (pCmd->hMask)
    {
        pMask = static_cast<CMilCompositionBrushDuce *>(
            pTable->GetResource(pCmd->hMask, TYPE_COMPOSITIONBRUSH));
        if (!pMask)
            return TraceHR(UCEERR_MALFORMEDPACKET, 44295);
    }
    if (pMask != m_pMask)
    {
        if (pMask)
            IFC(RegisterNotifier(pMask), 44296);
        UnRegisterNotifier(m_pMask);
        m_pMask = pMask;
        NotifyOnChanged(NotificationEventArgs::None);
    }
Cleanup:
    return hr;
}

HRESULT CMilMaskBrushDuce::Draw(CDrawingContext *pContext, float width, float height) const
{
    const float rOpacity = pContext->GetContentOpacity();
    if (!m_pSource || !(width > 0.0f) || !(height > 0.0f) || !(rOpacity > 0.0f))
        return S_OK;
    if (pContext->IsBounding())
        return FillBounds(pContext, GetBounds(width, height));
    if (!m_pMask)
        return m_pSource->Draw(pContext, width, height);
    if (m_pSource->IsTransparent(pContext, width, height))
        return S_OK;

    // A colour through one surface, and a surface through another, are drawn at once.
    D3DCOLORVALUE color;
    const bool fColor = m_pSource->TryGetSolidColor(&color);
    const auto *pMaskSurface = m_pMask->IsOfType(TYPE_SURFACEBRUSH)
                                   ? static_cast<const CMilSurfaceBrushDuce *>(m_pMask) : nullptr;
    const auto *pSourceSurface = m_pSource->IsOfType(TYPE_SURFACEBRUSH)
                                     ? static_cast<const CMilSurfaceBrushDuce *>(m_pSource) : nullptr;
    if (fColor && pMaskSurface && !pMaskSurface->m_pGroup)
        return pMaskSurface->DrawSurface(pContext, width, height, &color, rOpacity);
    if (fColor && m_pMask->IsOfType(TYPE_NINEGRIDBRUSH))
        return static_cast<const CMilNineGridBrushDuce *>(m_pMask)->DrawGrid(pContext, width, height, &color, rOpacity);
    CMILMatrix matrix;
    if (pSourceSurface && pMaskSurface && pSourceSurface->m_pSurface && pMaskSurface->m_pSurface &&
        !pSourceSurface->HasTransform(width, height, &matrix) && !pMaskSurface->HasTransform(width, height, &matrix))
        return DrawSurfaceThroughSurface(pContext, width, height, *pSourceSurface, *pMaskSurface, rOpacity);

    // Any others: each as an image over the pixels that show, one times the other's alpha.
    HRESULT hr = S_OK;
    RECT rc;
    if (!CContentImage::GetShownRect(pContext, GetBounds(width, height), &rc))
        return S_OK;
    CContentImage source(pContext), mask(pContext);
    IFC(RenderImage(m_pSource, width, height, rc, &source), 44760);
    IFC(RenderImage(m_pMask, width, height, rc, &mask), 44761);
    IFC(source.MultiplyByAlpha(mask.Get()), 44762);
    IFC(CContentImage::Show(pContext, source.Get(), rOpacity), 44763);
Cleanup:
    return hr;
}

HRESULT CMilMaskBrushDuce::DrawSurfaceThroughSurface(CDrawingContext *pContext, float width, float height,
                                                     const CMilSurfaceBrushDuce &source,
                                                     const CMilSurfaceBrushDuce &mask, float rOpacity)
{
    HRESULT hr = S_OK;
    BrushLayout sourceLayout, maskLayout;
    BrushTexture sourceTexture = {}, maskTexture = {};
    if (!source.GetLayout(width, height, &sourceLayout) || !mask.GetLayout(width, height, &maskLayout))
        return S_OK;
    CMilRectF rc = sourceLayout.rcShown;
    PrimitiveMesh mesh;
    PrimitiveBuffer::Layer layer = {};
    if (!rc.Intersect(maskLayout.rcShown) || !BuildRectMesh(pContext, rc, c_edgesAntialiased, &mesh))
        return S_OK;
    IFC(source.GetTexture(1.0f, 1.0f, &sourceTexture), 44764);
    IFC(mask.GetTexture(1.0f, 1.0f, &maskTexture), 44765);
    if (!sourceTexture.pBitmap || !maskTexture.pBitmap)
        goto Cleanup;
    for (UINT i = 0; i < 4; ++i)
        layer.color[i] = 1.0f;
    SetTextureMap(sourceTexture, sourceLayout.rgVisualToSource, layer.surface);
    SetTextureMap(maskTexture, maskLayout.rgVisualToSource, layer.mask);
    IFC(CMilPrimitiveGroupDuce::DrawMaskedPrimitive(pContext, mesh, layer, sourceTexture.pBitmap, sourceTexture.fOpaque,
                                                    source.GetSampling(), maskTexture.pBitmap,
                                                    mask.GetSampling(), rOpacity),
        44297);
Cleanup:
    if (sourceTexture.pBitmap)
        sourceTexture.pBitmap->Release();
    if (maskTexture.pBitmap)
        maskTexture.pBitmap->Release();
    return hr;
}

// ---------------------------------------------------------------------------------------------------------------------
// CMilBackdropBrushDuce

bool CMilBackdropBrushDuce::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_BACKDROPBRUSH || CMilCompositionBrushDuce::IsOfType(type);
}

HRESULT CMilBackdropBrushDuce::Draw(CDrawingContext *pContext, float width, float height) const
{
    const float rOpacity = pContext->GetContentOpacity();
    // What lies under the brush in its own window is there already; RenderImage starts from it for what reads it.
    if (!HasWindowBackdrop() || !(width > 0.0f) || !(height > 0.0f) || !(rOpacity > 0.0f))
        return S_OK;
    return pContext->DrawBackdropBlur(CMilRectF(0.0f, 0.0f, width, height), nullptr, rOpacity, true);
}

// ---------------------------------------------------------------------------------------------------------------------
// CMilWindowBackdropBrushDuce

bool CMilWindowBackdropBrushDuce::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_WINDOWBACKDROPBRUSH || CMilBackdropBrushDuce::IsOfType(type);
}

// ---------------------------------------------------------------------------------------------------------------------
// CMilEffectBrushDuce

CMilEffectBrushDuce::CMilEffectBrushDuce(CComposition *pComposition)
    : CMilCompositionBrushDuce(pComposition), m_pPropertySet(nullptr), m_pTemplate(nullptr)
{
    memset(m_rgpInputs, 0, sizeof(m_rgpInputs));
}

CMilEffectBrushDuce::~CMilEffectBrushDuce()
{
    UnRegisterNotifiers();
}

bool CMilEffectBrushDuce::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_EFFECTBRUSH || CMilCompositionBrushDuce::IsOfType(type);
}

void CMilEffectBrushDuce::UnRegisterNotifiers()
{
    for (UINT i = 0; i < c_cMaxInputs; ++i)
        UnRegisterNotifier(m_rgpInputs[i]);
    UnRegisterNotifier(m_pPropertySet);
    UnRegisterNotifier(m_pTemplate);
}

bool CMilEffectBrushDuce::HasBackdropBlur() const
{
    for (UINT i = 0; i < c_cMaxInputs; ++i)
    {
        if (m_rgpInputs[i] && m_rgpInputs[i]->HasBackdropBlur())
            return true;
    }
    return false;
}

bool CMilEffectBrushDuce::HasWindowBackdrop() const
{
    for (UINT i = 0; i < c_cMaxInputs; ++i)
    {
        if (m_rgpInputs[i] && m_rgpInputs[i]->HasWindowBackdrop())
            return true;
    }
    return false;
}

const CMilSurfaceBrushDuce *CMilEffectBrushDuce::GetLayoutBrush() const
{
    return m_rgpInputs[0] ? m_rgpInputs[0]->GetLayoutBrush() : nullptr;
}

bool CMilEffectBrushDuce::TryGetSolidColor(D3DCOLORVALUE *pColor) const
{
    return !GetGraph() && !HasBackdropBlur() && TryGetTintColor(pColor);
}

bool CMilEffectBrushDuce::TryGetTintColor(D3DCOLORVALUE *pColor) const
{
    if (!m_pPropertySet)
        return false;
    CMilExpressionValue val;
    if (SUCCEEDED(m_pPropertySet->GetSourcePropertyValue(0, &val)) && val.fValid &&
        val.type == MilExpressionType::Vector4)
    {
        pColor->r = val.rgf[0];
        pColor->g = val.rgf[1];
        pColor->b = val.rgf[2];
        pColor->a = val.rgf[3];
        return true;
    }
    return false;
}

HRESULT CMilEffectBrushDuce::ProcessSetInput(CMilSlaveHandleTable *pTable, const MILCMD_EFFECTBRUSH_SETINPUT *pCmd)
{
    HRESULT hr = S_OK;
    if (pCmd->index >= c_cMaxInputs)
        return TraceHR(UCEERR_MALFORMEDPACKET, 44298);
    CMilCompositionBrushDuce *pBrush = nullptr;
    if (pCmd->hBrush)
    {
        pBrush = static_cast<CMilCompositionBrushDuce *>(
            pTable->GetResource(pCmd->hBrush, TYPE_COMPOSITIONBRUSH));
        if (!pBrush)
            return TraceHR(UCEERR_MALFORMEDPACKET, 44299);
    }
    if (pBrush != m_rgpInputs[pCmd->index])
    {
        if (pBrush)
            IFC(RegisterNotifier(pBrush), 44300);
        UnRegisterNotifier(m_rgpInputs[pCmd->index]);
        m_rgpInputs[pCmd->index] = pBrush;
        NotifyOnChanged(NotificationEventArgs::None);
    }
Cleanup:
    return hr;
}

HRESULT CMilEffectBrushDuce::ProcessSetPropertySet(CMilSlaveHandleTable *pTable,
                                                   const MILCMD_EFFECTBRUSH_SETPROPERTYSET *pCmd)
{
    HRESULT hr = S_OK;
    CMilPropertyBagDuce *pBag = nullptr;
    if (pCmd->hPropertySet)
    {
        pBag = static_cast<CMilPropertyBagDuce *>(pTable->GetResource(pCmd->hPropertySet, TYPE_PROPERTYBAG));
        if (!pBag)
            return TraceHR(UCEERR_MALFORMEDPACKET, 44325);
    }
    if (pBag != m_pPropertySet)
    {
        if (pBag)
            IFC(RegisterNotifier(pBag), 44326);
        UnRegisterNotifier(m_pPropertySet);
        m_pPropertySet = pBag;
        NotifyOnChanged(NotificationEventArgs::None);
    }
Cleanup:
    return hr;
}

HRESULT CMilEffectBrushDuce::ProcessSetTemplate(CMilSlaveHandleTable *pTable,
                                                const MILCMD_EFFECTBRUSH_SETTEMPLATE *pCmd)
{
    HRESULT hr = S_OK;
    CMilEffectTemplateDuce *pTemplate = nullptr;
    if (pCmd->hTemplate)
    {
        pTemplate = static_cast<CMilEffectTemplateDuce *>(pTable->GetResource(pCmd->hTemplate, TYPE_EFFECTTEMPLATE));
        if (!pTemplate)
            return TraceHR(UCEERR_MALFORMEDPACKET, 44818);
    }
    if (pTemplate != m_pTemplate)
    {
        if (pTemplate)
            IFC(RegisterNotifier(pTemplate), 44819);
        UnRegisterNotifier(m_pTemplate);
        m_pTemplate = pTemplate;
        NotifyOnChanged(NotificationEventArgs::None);
    }
Cleanup:
    return hr;
}

// Acrylic, a backdrop through a blur, stays Windows 7's glass (docs/win10-19041-plan.md §4 Decision #2), as does whatever
// reads what lies behind the window.
const CEffectGraph *CMilEffectBrushDuce::GetGraph() const
{
    const CEffectGraph *pGraph = m_pTemplate ? m_pTemplate->m_pGraph : nullptr;
    if (!pGraph || HasWindowBackdrop() || (HasBackdropBlur() && pGraph->HasType(CEffectGraph::GaussianBlur)))
        return nullptr;
    return pGraph;
}

struct CMilEffectBrushDuce::GraphClient : CEffectGraph::Client
{
    const CMilEffectBrushDuce &brush;
    CDrawingContext *pContext;
    float width, height;
    const FilterEffectImage *pContent;      // a layer's; nullptr: a brush's drawing

    GraphClient(const CMilEffectBrushDuce &effectBrush, CDrawingContext *pDrawingContext, float cx, float cy,
                const FilterEffectImage *pLayer = nullptr)
        : brush(effectBrush), pContext(pDrawingContext), width(cx), height(cy), pContent(pLayer)
    {
    }

    HRESULT DrawInput(UINT index, const RECT &rc, FilterEffectImage *pImage) override
    {
        HRESULT hr = S_OK;
        const CMilCompositionBrushDuce *pInput = brush.m_rgpInputs[index];
        CContentImage image(pContext);
        *pImage = FilterEffectImage();
        if (!pInput)
        {
            if (pContent && pContent->pBitmap)
            {
                *pImage = *pContent;
                pImage->pBitmap->AddRef();
            }
            return S_OK;
        }
        IFC(RenderImage(pInput, width, height, rc, &image), 44822);
        *pImage = image.Get();
        pImage->pBitmap->AddRef();
    Cleanup:
        return hr;
    }

    bool GetInputTexture(UINT index, const CEffectGraph::Space &space, FilterEffectInput *pInput) override
    {
        const CMilCompositionBrushDuce *pBrush = brush.m_rgpInputs[index];
        if (!pBrush || !pBrush->IsOfType(TYPE_SURFACEBRUSH))
            return false;
        const auto *pSurfaceBrush = static_cast<const CMilSurfaceBrushDuce *>(pBrush);
        BrushLayout layout;
        BrushTexture texture;
        CMILMatrix matrix;
        if (pSurfaceBrush->m_pGroup || pSurfaceBrush->HasTransform(width, height, &matrix) ||
            !pSurfaceBrush->GetLayout(width, height, &layout) ||
            FAILED(pSurfaceBrush->GetTexture(space.scaleX / layout.rgVisualToSource[0],
                                             space.scaleY / layout.rgVisualToSource[3], &texture)) ||
            !texture.pBitmap)
            return false;
        const float mx = layout.rgVisualToSource[0] * texture.texelsX, my = layout.rgVisualToSource[3] * texture.texelsY;
        pInput->pBitmap = texture.pBitmap;
        pInput->rgMap[0][0] = mx / space.scaleX;
        pInput->rgMap[0][2] = texture.rcSource.left + layout.rgVisualToSource[4] * texture.texelsX -
                              space.offsetX * mx / space.scaleX;
        pInput->rgMap[1][1] = my / space.scaleY;
        pInput->rgMap[1][2] = texture.rcSource.top + layout.rgVisualToSource[5] * texture.texelsY -
                              space.offsetY * my / space.scaleY;
        SetRect(&pInput->rcValid, static_cast<int>(texture.rcSource.left), static_cast<int>(texture.rcSource.top),
                static_cast<int>(texture.rcSource.right), static_cast<int>(texture.rcSource.bottom));
        return true;
    }

    HRESULT DrawLight(const CEffectGraph::Space &space, const Lighting::SceneAmounts &amounts,
                      const FilterEffectImage *pNormals, const FilterEffectOutput &output) override
    {
        const CMilVisual *pVisual = pContext->GetContentVisual();
        Lighting::Lights lights;
        if (!pVisual || !Lighting::GetLights(*pVisual, &lights))
        {
            // NoLightAccumulator: white.
            FilterEffectPass pass = NewFilterEffectPass(FilterEffectShader::Flood, output.image);
            for (float &component : pass.params[0])
                component = 1.0f;
            return DrawFilterEffectPass(output.pTarget, pass);
        }
        const float rgToVisual[3][3] = {{1.0f / space.scaleX, 0.0f, -space.offsetX / space.scaleX},
                                        {0.0f, 1.0f / space.scaleY, -space.offsetY / space.scaleY},
                                        {0.0f, 0.0f, 1.0f}};
        return Lighting::Draw(*pVisual, lights, rgToVisual, &amounts, pNormals, output);
    }

    bool GetEvenLight(const Lighting::SceneAmounts &amounts, float (*pColor)[4]) override
    {
        const CMilVisual *pVisual = pContext->GetContentVisual();
        Lighting::Lights lights = {};
        const bool fLit = pVisual && Lighting::GetLights(*pVisual, &lights);
        if (fLit && lights.cLights)
            return false;
        for (UINT i = 0; i < 4; ++i)
            (*pColor)[i] = fLit && i < 3 ? lights.ambient[i] * amounts.ambient : 1.0f;
        return true;
    }

    bool GetProperty(UINT property, CMilExpressionValue *pValue) override
    {
        return brush.m_pPropertySet && SUCCEEDED(brush.m_pPropertySet->GetSourcePropertyValue(property, pValue));
    }
};

bool CMilEffectBrushDuce::IsTransparent(CDrawingContext *pContext, float width, float height) const
{
    const CEffectGraph *pGraph = GetGraph();
    if (!pGraph)
        return false;
    GraphClient client(*this, pContext, width, height);
    return pGraph->IsTransparent(pContext, &client, CEffectGraph::Space());
}

HRESULT CMilEffectBrushDuce::DrawGraph(CDrawingContext *pContext, float width, float height,
                                       const CEffectGraph &graph) const
{
    const CMilRectF rcBrush = GetBounds(width, height);
    const float rOpacity = pContext->GetContentOpacity();
    if (pContext->IsBounding())
        return FillBounds(pContext, rcBrush);
    HRESULT hr = S_OK;
    CMILMatrix world;
    CContentImage::GetWorld(pContext, &world);
    if (world.m[1] != 0.0f || world.m[4] != 0.0f || !(world.m[0] > 0.0f) || !(world.m[5] > 0.0f) ||
        world.m[3] != 0.0f || world.m[7] != 0.0f || world.m[15] != 1.0f)
    {
        // Turned: drawn upright, then as an image.
        BrushTexture texture = {};
        const MilBitmapSampling sampling = {MilBitmapInterpolationMode::Linear, MilBitmapWrapMode::Extend};
        const float rgIdentity[6] = {1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f};
        float rScaleX, rScaleY;
        GetScale(world, &rScaleX, &rScaleY);
        hr = RenderTexture(pContext, width, height, rScaleX, rScaleY, &texture);
        if (SUCCEEDED(hr))
            hr = DrawTexture(pContext, rcBrush, rgIdentity, texture, sampling, nullptr, rOpacity, c_edgesAntialiased);
        if (texture.pBitmap)
            texture.pBitmap->Release();
        return TraceHR(hr, 44823);
    }
    RECT rc;
    if (!CContentImage::GetShownRect(pContext, rcBrush, &rc))
        return S_OK;
    const CEffectGraph::Space space = {world.m[0], world.m[5], world.m[12], world.m[13],
                                       CMilRectF(world.m[12], world.m[13], width * world.m[0] + world.m[12],
                                                 height * world.m[5] + world.m[13])};
    GraphClient client(*this, pContext, width, height);
    FilterEffectImage image = {};
    IFC(graph.Draw(pContext, &client, space, rc, &image), 44824);
    IFC(CContentImage::ShowWithin(pContext, image, rcBrush, rOpacity), 44825);
Cleanup:
    ReleaseFilterEffectImage(&image);
    return hr;
}

HRESULT CMilEffectBrushDuce::DrawLayer(CDrawingContext *pContext, float width, float height,
                                       const CEffectGraph::Space &space, const RECT &rc, const FilterEffectImage &content,
                                       FilterEffectImage *pOutput) const
{
    if (const CEffectGraph *pGraph = GetGraph())
    {
        GraphClient client(*this, pContext, width, height, &content);
        return TraceHR(pGraph->Draw(pContext, &client, space, rc, pOutput), 44846);
    }
    *pOutput = content;
    if (content.pBitmap)
        content.pBitmap->AddRef();
    return S_OK;
}

bool CMilEffectBrushDuce::TakesLight() const
{
    const CEffectGraph *pGraph = GetGraph();
    return pGraph && pGraph->HasType(CEffectGraph::SceneLighting);
}

bool CMilEffectBrushDuce::SpreadsPixels() const
{
    const CEffectGraph *pGraph = GetGraph();
    return pGraph && pGraph->SpreadsPixels();
}

// Per docs/win10-19041-plan.md §4 Decision #2: Acrylic (backdrop brush inputs) is drawn as Windows 7's glass blur,
// tinted with property 0's Color from m_pPropertySet when present. Non-backdrop tinted effect brushes (XAML's reveal /
// fallback acrylic brushes whose input 0 is the 256x256 procedural noise texture and property 0 is the tint color) draw
// their tint color when non-transparent, never the raw noise texture. Other effect brushes draw input 0. That is for a
// brush without a graph; one with a graph draws it, but for acrylic (GetGraph).
HRESULT CMilEffectBrushDuce::Draw(CDrawingContext *pContext, float width, float height) const
{
    const float rOpacity = pContext->GetContentOpacity();
    if (!(width > 0.0f) || !(height > 0.0f) || !(rOpacity > 0.0f))
        return S_OK;
    if (const CEffectGraph *pGraph = GetGraph())
    {
        return !pContext->IsBounding() && IsTransparent(pContext, width, height)
                   ? S_OK : DrawGraph(pContext, width, height, *pGraph);
    }

    if (HasBackdropBlur())
    {
        D3DCOLORVALUE tint;
        bool fTint = TryGetTintColor(&tint);
        return pContext->DrawBackdropBlur(CMilRectF(0.0f, 0.0f, width, height), fTint ? &tint : nullptr, rOpacity,
                                          HasWindowBackdrop());
    }
    D3DCOLORVALUE tint;
    if (TryGetTintColor(&tint))
        return tint.a > 0.0f ? FillColorRect(pContext, CMilRectF(0.0f, 0.0f, width, height), tint, rOpacity) : S_OK;
    if (m_rgpInputs[0])
        return m_rgpInputs[0]->Draw(pContext, width, height);
    return S_OK;
}
