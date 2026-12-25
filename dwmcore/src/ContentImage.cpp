// docs/ContentImage.md (OpenDWM)

#include "ContentImage.h"
#include "CDrawingContext.h"
#include "CMilPrimitiveGroupDuce.h"
#include "IMILRenderTarget.h"
#include "Instrumentation.h"
#include "Matrix3D.h"
#include "PrimitiveMesh.h"

#include <math.h>

namespace
{
const UINT c_destinationIn = 3;             // D2D1_COMPOSITE_MODE

// The image over the primitive, which toImage takes to its texels.
HRESULT Fill(CDrawingContext *pContext, const PrimitiveBuffer::Primitive &primitive, const FilterEffectImage &image,
             const CMILMatrix &toImage, const D3DCOLORVALUE *pMaskColor, float rOpacity,
             MilBitmapInterpolationMode::Enum interpolation = MilBitmapInterpolationMode::NearestNeighbor)
{
    PrimitiveMesh mesh;
    UINT cx = 0, cy = 0;
    if (!CMilPrimitiveGroupDuce::BuildMesh(pContext, primitive, &mesh))
        return S_OK;
    HRESULT hr = image.pBitmap->GetSize(&cx, &cy);
    if (FAILED(hr) || !cx || !cy)
        return TraceHR(hr, 44710);
    const float invX = 1.0f / cx, invY = 1.0f / cy;
    const float rgMap[10] = {toImage.m[0] * invX, toImage.m[1] * invY, toImage.m[4] * invX, toImage.m[5] * invY,
                             toImage.m[12] * invX, toImage.m[13] * invY, 0.0f, 0.0f, 1.0f, 1.0f};
    float rgColor[3] = {1.0f, 1.0f, 1.0f};
    if (pMaskColor)
    {
        const float rgMask[3] = {pMaskColor->r, pMaskColor->g, pMaskColor->b};
        for (UINT i = 0; i < 3; ++i)
            rgColor[i] = rgMask[i] > 0.0f ? (rgMask[i] < 1.0f ? rgMask[i] : 1.0f) : 0.0f;
        rOpacity *= pMaskColor->a;
    }
    const MilBitmapSampling sampling = {interpolation, MilBitmapWrapMode::Extend};
    mesh.SetTextureCoordinates(rgMap, cx, cy);
    return TraceHR(pContext->FillPrimitiveMeshLayer(mesh, image.pBitmap, pMaskColor != nullptr, false, rgColor, rOpacity,
                                                    sampling),
                   44711);
}

// An image's pixels where they lie on the target.
HRESULT ShowPixels(CDrawingContext *pContext, const FilterEffectImage &image, const D3DCOLORVALUE *pMaskColor,
                   float rOpacity)
{
    if (!image.pBitmap)
        return S_OK;
    CMILMatrix identity, toImage;
    identity.SetToIdentity();
    HRESULT hr = pContext->PushTransform(&identity, false);
    if (FAILED(hr))
        return TraceHR(hr, 44715);
    PrimitiveBuffer::Primitive primitive = {};
    primitive.left = static_cast<float>(image.rcBounds.left);
    primitive.top = static_cast<float>(image.rcBounds.top);
    primitive.right = static_cast<float>(image.rcBounds.right);
    primitive.bottom = static_cast<float>(image.rcBounds.bottom);
    primitive.m11 = 1.0f;
    primitive.m22 = 1.0f;
    Matrix3D::SetToTranslation(&toImage, -static_cast<float>(image.ptOrigin.x), -static_cast<float>(image.ptOrigin.y),
                               0.0f);
    hr = Fill(pContext, primitive, image, toImage, pMaskColor, rOpacity);
    pContext->PopTransform();
    return hr;
}
}

CContentImage::CContentImage(CDrawingContext *pContext)
    : m_pContext(pContext), m_output(), m_pPrevious(nullptr), m_rPreviousOpacity(1.0f), m_previousMode(0)
{
}

CContentImage::~CContentImage()
{
    End();
    ReleaseFilterEffectImage(&m_output.image);
    if (m_output.pTarget)
        m_output.pTarget->Release();
}

void CContentImage::GetWorld(CDrawingContext *pContext, CMILMatrix *pMatrix)
{
    CBaseMatrix world;
    pContext->GetWorldToDevice(&world);
    *pMatrix = static_cast<const CMILMatrix &>(world);
}

bool CContentImage::GetShownRect(CDrawingContext *pContext, const CMilRectF &rcLocal, RECT *prc)
{
    SetRectEmpty(prc);
    if (pContext->IsBounding())
        return false;
    CMILMatrix world;
    CMilRectF rc;
    GetWorld(pContext, &world);
    Matrix3D::TransformBounds(world, rcLocal, &rc);
    // An antialiased edge reaches half a pixel further.
    return ClipToTarget(pContext, CMilRectF(rc.left - 0.5f, rc.top - 0.5f, rc.right + 0.5f, rc.bottom + 0.5f), prc);
}

bool CContentImage::ClipToTarget(CDrawingContext *pContext, const CMilRectF &rcDevice, RECT *prc)
{
    CMilRectF rc = rcDevice, rcClip;
    SetRectEmpty(prc);
    pContext->GetClipBoundsWorld(&rcClip);
    if (!rc.Intersect(rcClip))
        return false;
    const float left = floorf(rc.left), top = floorf(rc.top), right = ceilf(rc.right), bottom = ceilf(rc.bottom);
    if (!(right > left) || !(bottom > top) || !(right - left <= c_cMaxSide) || !(bottom - top <= c_cMaxSide))
        return false;
    SetRect(prc, static_cast<int>(left), static_cast<int>(top), static_cast<int>(right), static_cast<int>(bottom));
    return true;
}

HRESULT CContentImage::Create(const RECT &rc)
{
    return CFilterEffectRenderer::CreateOutput(m_pContext, rc, &m_output);
}

HRESULT CContentImage::Begin(const CMILMatrix *pWorld)
{
    const RECT &rc = m_output.image.rcBounds;
    CMILMatrix world, offset, toImage;
    if (pWorld)
        world = *pWorld;
    else
        GetWorld(m_pContext, &world);
    Matrix3D::SetToTranslation(&offset, -static_cast<float>(rc.left), -static_cast<float>(rc.top), 0.0f);
    toImage.SetToMultiplyResult(world, offset);

    IRenderTargetInternal *pPrevious = m_pContext->GetRenderTarget();
    pPrevious->AddRef();
    m_pContext->ChangeRenderTarget(m_output.pTarget);
    HRESULT hr = m_pContext->PushTransform(&toImage, false);
    if (SUCCEEDED(hr))
    {
        hr = m_pContext->PushExactClip(CMilRectF(0.0f, 0.0f, static_cast<float>(rc.right - rc.left),
                                                 static_cast<float>(rc.bottom - rc.top)),
                                       1);
        if (SUCCEEDED(hr))
        {
            m_pPrevious = pPrevious;
            m_rPreviousOpacity = m_pContext->m_rContentOpacity;
            m_previousMode = m_pContext->m_renderOptions.compositingMode;
            m_fPreviousFacing = m_pContext->m_fFacing;
            m_pContext->m_rContentOpacity = 1.0f;
            m_pContext->m_fFacing = true;
            m_pContext->m_renderOptions.compositingMode = MilCompositingMode::SourceOver;
            return S_OK;
        }
        m_pContext->PopTransform();
    }
    m_pContext->ChangeRenderTarget(pPrevious);
    pPrevious->Release();
    return TraceHR(hr, 44712);
}

void CContentImage::End()
{
    if (!m_pPrevious)
        return;
    m_pContext->FlushPrimitiveBatch();
    m_pContext->m_renderOptions.compositingMode = static_cast<MilCompositingMode::Enum>(m_previousMode);
    m_pContext->m_rContentOpacity = m_rPreviousOpacity;
    m_pContext->m_fFacing = m_fPreviousFacing;
    m_pContext->PopClip(1);
    m_pContext->PopTransform();
    m_pContext->ChangeRenderTarget(m_pPrevious);
    m_pPrevious->Release();
    m_pPrevious = nullptr;
}

FilterEffectPass CContentImage::NewPass(FilterEffectShader::Enum shader) const
{
    return NewFilterEffectPass(shader, m_output.image);
}

void CContentImage::SetInput(FilterEffectPass *pPass, UINT slot, const FilterEffectImage &image, UINT flags)
{
    SetFilterEffectInput(pPass, slot, image, flags);
}

HRESULT CContentImage::Draw(const FilterEffectPass &pass)
{
    return TraceHR(DrawFilterEffectPass(m_output.pTarget, pass), 44713);
}

HRESULT CContentImage::CopyTarget()
{
    HRESULT hr = m_pContext->FlushPrimitiveBatch();
    if (SUCCEEDED(hr))
        hr = CopyTargetPixels(m_pContext->GetRenderTarget(), m_output.image.rcBounds, m_output.pTarget);
    return TraceHR(hr, 44826);
}

HRESULT CContentImage::Blur(const FilterEffectImage &image, float rDeviationX, float rDeviationY)
{
    return TraceHR(CFilterEffectRenderer::DrawBlur(m_pContext, rDeviationX, rDeviationY, false, nullptr, image, m_output),
                   44845);
}

HRESULT CContentImage::MultiplyByAlpha(const FilterEffectImage &image)
{
    FilterEffectPass pass = NewPass(FilterEffectShader::Sample);
    pass.compositeMode = c_destinationIn;
    SetInput(&pass, 0, image);
    return Draw(pass);
}

HRESULT CContentImage::DrawBitmap(IMILBitmapSource *pBitmap, UINT compositingMode)
{
    CMILMatrix world;
    const RECT &rc = m_output.image.rcBounds;
    Matrix3D::SetToTranslation(&world, static_cast<float>(rc.left), static_cast<float>(rc.top), 0.0f);
    HRESULT hr = Begin(&world);
    if (SUCCEEDED(hr))
    {
        FilterEffectImage image = {pBitmap, {}, {0, 0, rc.right - rc.left, rc.bottom - rc.top}};
        m_pContext->m_renderOptions.compositingMode = static_cast<MilCompositingMode::Enum>(compositingMode);
        hr = Show(m_pContext, image, 1.0f);
        End();
    }
    return TraceHR(hr, 44714);
}

HRESULT CContentImage::Show(CDrawingContext *pContext, const FilterEffectImage &image, float rOpacity)
{
    return ShowPixels(pContext, image, nullptr, rOpacity);
}

HRESULT CContentImage::ShowMask(CDrawingContext *pContext, const FilterEffectImage &image, const D3DCOLORVALUE &color,
                                float rOpacity)
{
    return ShowPixels(pContext, image, &color, rOpacity);
}

HRESULT CContentImage::ShowScaledMask(CDrawingContext *pContext, const FilterEffectImage &image, float rScaleX,
                                      float rScaleY, const D3DCOLORVALUE &color, float rOpacity)
{
    if (!image.pBitmap)
        return S_OK;
    CMILMatrix toImage;
    toImage.SetToIdentity();
    toImage.m[0] = rScaleX;
    toImage.m[5] = rScaleY;
    toImage.m[12] = -static_cast<float>(image.ptOrigin.x);
    toImage.m[13] = -static_cast<float>(image.ptOrigin.y);
    PrimitiveBuffer::Primitive primitive = {};
    primitive.left = image.rcBounds.left / rScaleX;
    primitive.top = image.rcBounds.top / rScaleY;
    primitive.right = image.rcBounds.right / rScaleX;
    primitive.bottom = image.rcBounds.bottom / rScaleY;
    primitive.m11 = 1.0f;
    primitive.m22 = 1.0f;
    primitive.edgeFlags = 0x03030303;
    return Fill(pContext, primitive, image, toImage, &color, rOpacity, MilBitmapInterpolationMode::Linear);
}

HRESULT CContentImage::ShowWithin(CDrawingContext *pContext, const FilterEffectImage &image, const CMilRectF &rcLocal,
                                  float rOpacity)
{
    if (!image.pBitmap)
        return S_OK;
    CMILMatrix world, offset, toImage;
    GetWorld(pContext, &world);
    Matrix3D::SetToTranslation(&offset, -static_cast<float>(image.ptOrigin.x), -static_cast<float>(image.ptOrigin.y),
                               0.0f);
    toImage.SetToMultiplyResult(world, offset);
    PrimitiveBuffer::Primitive primitive = {};
    primitive.left = rcLocal.left;
    primitive.top = rcLocal.top;
    primitive.right = rcLocal.right;
    primitive.bottom = rcLocal.bottom;
    primitive.m11 = 1.0f;
    primitive.m22 = 1.0f;
    primitive.edgeFlags = 0x03030303;
    return Fill(pContext, primitive, image, toImage, nullptr, rOpacity);
}
