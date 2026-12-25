// docs/CHwSurfaceRenderTarget.md

#include "CHwSurfaceRenderTarget.h"
#include "CBitmapOfDeviceBitmaps.h"
#include "CBounds.h"
#include "CBrushRealizer.h"
#include "CCompoundShapeNoRef.h"
#include "CContextState.h"
#include "CD3DDeviceLevel1.h"
#include "CD3DGlyphRunPainter.h"
#include "CD3DSurface.h"
#include "CD3DTexture.h"
#include "CD3DVidMemOnlyTexture.h"
#include "CD3DUseContextGuard.h"
#include "CEffectList.h"
#include "CFigureBase.h"
#include "CFillTessellator.h"
#include "CHwBlurShader.h"
#include "CHwBrush.h"
#include "CHwBrushContext.h"
#include "CHwColorComponentSource.h"
#include "CHwDestinationTexture.h"
#include "CHwDeviceBitmapColorSource.h"
#include "CHwFilterEffectShaders.h"
#include "CHwRenderStateManager.h"
#include "CHwShader.h"
#include "CHwShaderPipeline.h"
#include "CHwTextureRenderTarget.h"
#include "CHwTexturedColorSourceBrush.h"
#include "CImmediateBrushRealizer.h"
#include "CMILBrushBitmap.h"
#include "CMILMesh3D.h"
#include "CMetaBitmapRenderTarget.h"
#include "CMediaControl.h"
#include "CMesh2DGeometryGenerator.h"
#include "PrimitiveMesh.h"
#include "CMilGeometry2DDuce.h"
#include "CParallelogramFigure.h"
#include "CRectangle.h"
#include "CShape.h"
#include "CBitmap.h"
#include "CBufferDispenser.h"
#include "Instrumentation.h"
#include "MILMatrix3x2.h"
#include "MilMath.h"
#include "PixelConvert.h"
#include "PixelFormat.h"
#include "Startup.h"
#include "CDummyRenderTarget.h"
#include "D3DHelpers.h"
#include "ShaderFunctions.h"
#include "EtwEvents.h"

// The D3D10 shaders of a clear (vertex shader 1, pixel shader 0, input layout 0) and of a colour key (3, 2, 0).
static const UINT c_uClearVertexShader = 1;
static const UINT c_uClearPixelShader = 0;
static const UINT c_uColorKeyVertexShader = 3;
static const UINT c_uColorKeyPixelShader = 2;

// The state setters the binary inlines: a D3D10 call only for a new value.
static void SetRasterizerState(CHwRenderStateManager *pManager, ID3D10RasterizerState *pState)
{
    if (pManager->GetRasterizerState() != pState)
        pManager->ForceSetRasterizerState(pState);
}

static void SetInputLayout(CHwRenderStateManager *pManager, ID3D10InputLayout *pLayout)
{
    if (pManager->GetInputLayout() != pLayout)
        pManager->ForceSetInputLayout(pLayout);
}

static void SetShaders(CHwRenderStateManager *pManager, ID3D10VertexShader *pVertexShader, ID3D10PixelShader *pPixelShader)
{
    if (pManager->GetVertexShader() != pVertexShader)
        pManager->ForceSetVertexShader(pVertexShader);
    if (pManager->GetPixelShader() != pPixelShader)
        pManager->ForceSetPixelShader(pPixelShader);
}

// The vertex of the internal quads (XYZ, diffuse, UV, and two unused floats).
struct ClearVertex
{
    float x, y, z;
    DWORD dwDiffuse;
    float u, v;
    float rReserved[2];
};
static_assert(sizeof(ClearVertex) == 0x20, "ClearVertex layout");

// A realizer on the stack (0x7FF4E17A850 LocalMILObject<CImmediateBrushRealizer>): no reference counting.
class CLocalImmediateBrushRealizer : public CImmediateBrushRealizer
{
public:
    ULONG AddRef() override { return 1; }
    ULONG Release() override { return 1; }
};

// 0x7FF4E0EF6E0 CHwSurfaceRenderTarget::CHwSurfaceRenderTarget
// (The format argument is not used.)
CHwSurfaceRenderTarget::CHwSurfaceRenderTarget(CD3DDeviceLevel1 *pDevice, DXGI_FORMAT format, DisplayId id)
    : CBaseSurfaceRenderTarget(id), m_pD3DDevice(pDevice)
{
    UNREFERENCED_PARAMETER(format);
    pDevice->AddRef();
    m_fIn3D = false;
    m_fZBufferEnabled = false;
    m_pD3DTargetSurface = nullptr;
    m_deviceTransform.Scale(g_DesktopDpiX, g_DesktopDpiY);
}

// 0x7FF4E0EF9EC CHwSurfaceRenderTarget::~CHwSurfaceRenderTarget
CHwSurfaceRenderTarget::~CHwSurfaceRenderTarget()
{
    CD3DDeviceLevel1 *pDevice = m_pD3DDevice;
    if (pDevice)
    {
        pDevice->Enter();
        if (m_pD3DTargetSurface)
            m_pD3DTargetSurface->Release();
        pDevice->Leave();
    }
    if (m_pD3DDevice)
        m_pD3DDevice->Release();
}

// 0x7FF4E0ED55C CHwSurfaceRenderTarget::HrFindInterface
HRESULT CHwSurfaceRenderTarget::HrFindInterface(REFIID riid, void **ppv)
{
    return CBaseRenderTarget::HrFindInterface(riid, ppv);
}

// 0x7FF4E0BB9D8 CHwSurfaceRenderTarget::SetAsRenderTarget
void CHwSurfaceRenderTarget::SetAsRenderTarget()
{
    m_pD3DDevice->SetRenderTarget(m_pD3DTargetSurface);
}

// 0x7FF4E0C8634 CHwSurfaceRenderTarget::GetSize
HRESULT CHwSurfaceRenderTarget::GetSize(UINT *puWidth, UINT *puHeight) const
{
    *puWidth = m_uWidth;
    *puHeight = m_uHeight;
    return S_OK;
}

// 0x7FF4E0C8B28 CHwSurfaceRenderTarget::PopulateDestinationTexture
// Copies a rectangle of the target into the texture's level 0 at the given point.
HRESULT CHwSurfaceRenderTarget::PopulateDestinationTexture(const CMILSurfaceRect *prcSource, const POINT *pptDest,
                                                           CD3DTexture *pTexture)
{
    CD3DSurface *pSurface = nullptr;
    CD3DUseContextGuard guard(*m_pD3DDevice);
    HRESULT hr = pTexture->GetD3DSurfaceLevel(0, &pSurface);
    if (FAILED(hr))
        DoStackCapture(hr, 3150);
    else
        m_pD3DDevice->CopySurfaceRect(m_pD3DTargetSurface, prcSource, pSurface, pptDest);
    if (pSurface)
        pSurface->Release();
    return hr;
}

// PORT10: OpenDWM's slicer (docs/magnifier-plan.md §8; 10240's CD3DDeviceLevel1::CopyPixelsToSlicerBitmap
// 0x180133BB8): rcSource of this target into pDestination at ptDest, a GPU copy. Both must be on this target's device.
// The device is flushed after it, so that another device sharing pDestination's texture sees the copy. Either target
// lost: nothing copied.
HRESULT CHwSurfaceRenderTarget::CopyRectTo(const RECT &rcSource, CHwSurfaceRenderTarget *pDestination,
                                           const POINT &ptDest)
{
    if (pDestination->m_pD3DDevice != m_pD3DDevice)
        return TraceHR(E_INVALIDARG, 3170);
    CD3DDeviceLevel1 *pDevice = m_pD3DDevice;
    pDevice->Enter();
    {
        CD3DUseContextGuard guard(*pDevice);
        if (IsValid() && pDestination->IsValid())
        {
            pDevice->CopySurfaceRect(m_pD3DTargetSurface, &rcSource, pDestination->m_pD3DTargetSurface, &ptDest);
            pDevice->GetD3DDeviceNoRef()->Flush();
        }
    }
    pDevice->Leave();
    return S_OK;
}

// 0x7FF4E0C9E2C CHwSurfaceRenderTarget::GetHwDestinationTexture
// A capture layer's saved content when it covers the rectangle, else one from the pool. The binary ignores uInflateX
// and uInflateY: every caller passes 4 and 1.
// PORT10: OpenDWM (docs/accent-plan.md §10): fWindowBackdrop (a bool the binary ignores) asks for the nearest capture
// layer under the layers above it, the backdrop of the window the walk is in. The binary takes the top layer's whenever
// it has flags, which no layer of Windows 7's has; a blur other than a window backdrop's takes a copy of the target.
HRESULT CHwSurfaceRenderTarget::GetHwDestinationTexture(const CMILSurfaceRect &rcDestRect,
                                                        const CMILSurfaceRect *prgSubDestRects, UINT cSubDestRects,
                                                        UINT uInflateX, UINT uInflateY, UINT uInflate,
                                                        bool fWindowBackdrop, CHwDestinationTexture **ppTexture)
{
    for (UINT i = fWindowBackdrop ? m_layers.GetCount() : 0; i > 0; i--)
    {
        CRenderTargetLayer &layer = m_layers[i - 1];
        if (layer.uFlags && layer.pHwData)
        {
            bool fContains = false;
            HRESULT hr = layer.pHwData->Contains(this, rcDestRect, uInflateX, uInflateY, uInflate, &fContains);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 3081);
                return hr;
            }
            if (fContains)
            {
                *ppTexture = layer.pHwData;
                (*ppTexture)->AddRef();
                return hr;
            }
            break;
        }
    }
    HRESULT hr = m_pD3DDevice->GetHwDestinationTexture(this, rcDestRect, prgSubDestRects, cSubDestRects, uInflateX,
                                                       uInflateY, uInflate, ppTexture);
    if (FAILED(hr))
        DoStackCapture(hr, 3121);
    return hr;
}

// 0x7FF4E0BF190 CHwSurfaceRenderTarget::EnsureClip
HRESULT CHwSurfaceRenderTarget::EnsureClip(const CContextState *pContextState)
{
    if (!UpdateCurrentClip(pContextState->m_aliasedClip))
        return S_RENDERTARGET_CLIPPED_OUT;
    HRESULT hr = m_pD3DDevice->SetClipRect(&m_rcCurrentClip);
    if (FAILED(hr))
        DoStackCapture(hr, 2846);
    return hr;
}

// 0x7FF4E0C0B44 CHwSurfaceRenderTarget::EnsureState
HRESULT CHwSurfaceRenderTarget::EnsureState(const CContextState *pContextState)
{
    SetAsRenderTarget();
    HRESULT hr = EnsureClip(pContextState);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 2995);
    }
    else if (hr != S_RENDERTARGET_CLIPPED_OUT)
    {
        m_pD3DDevice->ResetPerPrimitiveResourceUsage();
        if (pContextState->m_f3D)
            Ensure3DState(pContextState);
        else
            Ensure2DState();
    }
    return hr;
}

// 0x7FF4E0C0BB8 CHwSurfaceRenderTarget::Ensure2DState
void CHwSurfaceRenderTarget::Ensure2DState()
{
    SetRasterizerState(m_pD3DDevice->GetRenderStateManager(), m_pD3DDevice->GetRasterizerState(0));
}

// 0x7FF4E0EAD3C CHwSurfaceRenderTarget::Ensure3DState
// BUG FIX: the original culls back faces for every cull mode but 2, D3DCULL_NONE (1) too. Windows 7's scenes only set 2
// and 3; 1 is OpenDWM's planes in perspective (CDrawingContext::DrawProjectedBitmap), whose back shows: rasterizer state
// 0 culls nothing.
void CHwSurfaceRenderTarget::Ensure3DState(const CContextState *pContextState)
{
    m_pD3DDevice->Set3DTransforms(static_cast<const CMILMatrix *>(&pContextState->m_mat3DWorld),
                                  static_cast<const CMILMatrix *>(&pContextState->m_mat3DView),
                                  static_cast<const CMILMatrix *>(&pContextState->m_mat3DProjection),
                                  pContextState->m_mat3DHomogeneousToDevice);
    const UINT cullMode = pContextState->m_cullMode;
    SetRasterizerState(m_pD3DDevice->GetRenderStateManager(),
                       m_pD3DDevice->GetRasterizerState(cullMode == 1 ? 0 : (cullMode == 2 ? 2 : 3)));
}

static DWORD ClampByte(float r)
{
    int v = static_cast<int>(floor(static_cast<double>(r * 255.0f + 0.5f)));
    return v > 255 ? 255 : (v >= 0 ? v : 0);
}

static DWORD GammaByte(float r)
{
    if (r > 0.0f)
        return r >= 1.0f ? 255 : GammaLUT_scRGB_to_sRGB[static_cast<int>(floor(static_cast<double>(r * 3354.0f + 0.5f)))];
    return 0;
}

// 0x7FF4E0C1104 CHwSurfaceRenderTarget::Clear
// The whole target: a device clear. Part of it: a quad through the clear shaders, with blending off.
HRESULT CHwSurfaceRenderTarget::Clear(const D3DCOLORVALUE *pColor, const CAliasedClip *pClip)
{
    CD3DDeviceLevel1 *pDevice = m_pD3DDevice;
    HRESULT hr = S_OK;
    CMILSurfaceRect rcClear;
    pDevice->Enter();
    if (!IsValid() || !pColor || !IntersectCAliasedClipWithSurfaceRect(pClip, m_rcSurface, &rcClear))
    {
        pDevice->Leave();
        return hr;
    }

    CMILSurfaceRect rcFull(0, 0, m_uWidth, m_uHeight);
    SetAsRenderTarget();

    D3DCOLORVALUE color = {};
    DWORD dwColor = 0;
    ColorSpace colorSpace = GetColorSpace();
    if (colorSpace == ColorSpace_sRGB)
    {
        if (HasPremultipliedAlpha())
            color = Convert_MilColorF_scRGB_To_Premultiplied_MilColorF_sRGB(pColor);
        else
            color = Convert_MilColorF_scRGB_To_MilColorF_sRGB(pColor);

        dwColor = ClampByte(color.b) | (ClampByte(color.a) << 24) | ((ClampByte(color.g) | (ClampByte(color.r) << 8)) << 8);
    }
    else if (colorSpace == ColorSpace_scRGB)
    {
        color = *pColor;
        if (HasPremultipliedAlpha())
        {
            color.r *= color.a;
            color.g *= color.a;
            color.b *= color.a;
        }
        dwColor = GammaByte(color.b) | (ClampByte(color.a) << 24) | ((GammaByte(color.g) | (GammaByte(color.r) << 8)) << 8);
    }

    if (rcClear.IsEquivalentTo(rcFull))
    {
        hr = pDevice->Clear(&color);
        if (FAILED(hr))
            DoStackCapture(hr, 241);
        pDevice->Leave();
        return hr;
    }

    CHwRenderStateManager *pStateManager = pDevice->GetRenderStateManager();
    SetInputLayout(pStateManager, pDevice->GetInputLayout(0));
    hr = pDevice->SetClipRect(&rcClear);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 253);
        pDevice->Leave();
        return hr;
    }

    UINT uWidth, uHeight;
    m_pD3DTargetSurface->GetSurfaceSize(&uWidth, &uHeight);
    float rRight = static_cast<float>(static_cast<int>(uWidth + 1));
    float rBottom = static_cast<float>(static_cast<int>(uHeight + 1));
    const ClearVertex rgVertices[4] = {
        { -1.0f, -1.0f, g_fTranslucent_Draw_Scale, dwColor, 0, 0, { 0, 0 } },
        { -1.0f, rBottom, g_fTranslucent_Draw_Scale, dwColor, 0, 0, { 0, 0 } },
        { rRight, -1.0f, g_fTranslucent_Draw_Scale, dwColor, 0, 0, { 0, 0 } },
        { rRight, rBottom, g_fTranslucent_Draw_Scale, dwColor, 0, 0, { 0, 0 } },
    };

    Ensure2DState();
    ID3D10VertexShader *pVertexShader = pDevice->GetCachedVertexShader(c_uClearVertexShader);
    ID3D10PixelShader *pPixelShader = pDevice->GetCachedPixelShader(c_uClearPixelShader);
    SetShaders(pStateManager, pVertexShader, pPixelShader);
    pStateManager->Set2DTransformForVertexShader(0);
    pStateManager->UpdateConstantBuffers();
    pDevice->SetAlphaBlendMode(0, nullptr);
    pDevice->DrawPrimitiveUP(D3D10_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP, rgVertices, 4, sizeof(ClearVertex));
    pDevice->Leave();
    return hr;
}

// 0x7FF4E0EBCC0 CHwSurfaceRenderTarget::Begin3D
// Oddity kept: a bounds rectangle outside the surface enters 3-D with an empty surface rectangle, and without
// Begin3DInternal.
HRESULT CHwSurfaceRenderTarget::Begin3D(const MilRectF &rcBounds, bool fUseZBuffer, float rZ)
{
    UNREFERENCED_PARAMETER(fUseZBuffer);
    UNREFERENCED_PARAMETER(rZ);

    if (m_fIn3D)
    {
        DoStackCapture(MILERR_INVALIDCALL, 347);
        return MILERR_INVALIDCALL;
    }
    m_rcSaved3DSurface = m_rcSurface;
    HRESULT hr = S_OK;
    CMILSurfaceRect rcSurface = m_rcSurface;
    if (IntersectBoundsRectFWithSurfaceRect(*reinterpret_cast<const CRectF<CoordinateSpace::DeviceHPC> *>(&rcBounds),
                                            rcSurface, &m_rcSurface))
    {
        hr = Begin3DInternal();
        if (FAILED(hr))
        {
            DoStackCapture(hr, 360);
            m_rcSurface = m_rcSaved3DSurface;
            return hr;
        }
    }
    m_fIn3D = true;
    return hr;
}

// 0x7FF4E0EBD38 CHwSurfaceRenderTarget::Begin3DInternal
HRESULT CHwSurfaceRenderTarget::Begin3DInternal()
{
    CD3DDeviceLevel1 *pDevice = m_pD3DDevice;
    HRESULT hr = S_OK;
    pDevice->Enter();
    if (IsValid())
    {
        hr = Setup3DRenderTargetAndDepthState();
        if (FAILED(hr))
            DoStackCapture(hr, 441);
    }
    else
    {
        m_rcSurface.left = 0;
        m_rcSurface.top = 0;
        m_rcSurface.right = 0;
        m_rcSurface.bottom = 0;
    }
    pDevice->Leave();
    return hr;
}

// 0x7FF4E0EBDA8 CHwSurfaceRenderTarget::Setup3DRenderTargetAndDepthState
HRESULT CHwSurfaceRenderTarget::Setup3DRenderTargetAndDepthState()
{
    SetAsRenderTarget();
    HRESULT hr = m_pD3DDevice->SetClipRect(&m_rcSurface);
    if (FAILED(hr))
        DoStackCapture(hr, 398);
    return hr;
}

// 0x7FF4E0EBE00 CHwSurfaceRenderTarget::End3D
HRESULT CHwSurfaceRenderTarget::End3D()
{
    if (!m_fIn3D)
    {
        DoStackCapture(MILERR_INVALIDCALL, 467);
        return MILERR_INVALIDCALL;
    }
    m_fIn3D = false;
    m_rcSurface = m_rcSaved3DSurface;
    return S_OK;
}

// 0x7FF4E0BC330 CHwSurfaceRenderTarget::DrawPath
HRESULT CHwSurfaceRenderTarget::DrawPath(CContextState *pContextState, BrushContext *pBrushContext, CShapeBase *pShape,
                                         CBrushRealizer *pStroke, CBrushRealizer *pFill)
{
    return DrawPathInternal(pContextState, &pContextState->m_worldToDevice, pBrushContext, pShape, pStroke, pFill);
}

// 0x7FF4E15F18C CHwSurfaceRenderTarget::DrawInfinitePath
// The surface rectangle, in device space.
HRESULT CHwSurfaceRenderTarget::DrawInfinitePath(CContextState *pContextState, BrushContext *pBrushContext,
                                                 CBrushRealizer *pFill)
{
    CParallelogram shape;
    MilRectF rc;
    rc.left = static_cast<float>(m_rcSurface.left);
    rc.top = static_cast<float>(m_rcSurface.top);
    rc.right = static_cast<float>(m_rcSurface.right);
    rc.bottom = static_cast<float>(m_rcSurface.bottom);
    shape.m_figure.Set(rc);
    return DrawPathInternal(pContextState, nullptr, pBrushContext, &shape, nullptr, pFill);
}

// 0x7FF4E0BC36C CHwSurfaceRenderTarget::DrawPathInternal
// The stroke realizer is not used: the DWM only fills.
HRESULT CHwSurfaceRenderTarget::DrawPathInternal(const CContextState *pContextState, const CBaseMatrix *pMatrix,
                                                 BrushContext *pBrushContext, CShapeBase *pShape, CBrushRealizer *pStroke,
                                                 CBrushRealizer *pFill)
{
    UNREFERENCED_PARAMETER(pStroke);

    CD3DDeviceLevel1 *pDevice = m_pD3DDevice;
    HRESULT hr = S_OK;
    pDevice->Enter();
    {
        CD3DUseContextGuard guard(*m_pD3DDevice);
        CBaseMatrix matWorldToSample = pContextState->m_worldToDevice;
        if (IsValid())
        {
            DXGI_FORMAT format;
            hr = GetPixelFormat(&format);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 1314);
            }
            else
            {
                bool fPremultiplied = HasPremultipliedAlpha() != FALSE;
                ColorSpace colorSpace = GetColorSpace();
                if (pFill)
                {
                    hr = pFill->EnsureRealization(m_pD3DDevice->GetIndex(), m_displayId, pBrushContext,
                                                  pContextState, format, fPremultiplied, colorSpace, this);
                    if (FAILED(hr))
                    {
                        DoStackCapture(hr, 1333);
                    }
                    else
                    {
                        CMilRectF rcBounds;
                        hr = pShape->GetTightBounds(rcBounds);
                        if (FAILED(hr))
                        {
                            DoStackCapture(hr, 1336);
                        }
                        else
                        {
                            if (pBrushContext && pBrushContext->m_fHasMetaTransform)
                                matWorldToSample.SetToMultiplyResult(
                                    matWorldToSample, *static_cast<const CBaseMatrix *>(&pBrushContext->m_matMetaToSubTarget));
                            hr = FillPath(pContextState, pBrushContext, pShape, pMatrix, &rcBounds, pFill, matWorldToSample);
                            if (FAILED(hr))
                                DoStackCapture(hr, 1350);
                        }
                    }
                }
            }
            if (hr == MILERR_NONINVERTIBLEMATRIX || hr == MILERR_BADNUMBER)
                hr = S_OK;
        }
    }
    pDevice->Leave();
    return hr;
}

// 0x7FF4E0BC530 CHwSurfaceRenderTarget::FillPath
// Geometry that a transform takes outside what the rasterizer can hold is clipped first.
HRESULT CHwSurfaceRenderTarget::FillPath(const CContextState *pContextState, BrushContext *pBrushContext,
                                         const CShapeBase *pShape, const CBaseMatrix *pMatrix, const MilRectF *prcBounds,
                                         CBrushRealizer *pFill, const CBaseMatrix &matWorldToSample)
{
    UNREFERENCED_PARAMETER(pBrushContext);

    CD3DUseContextGuard guard(*m_pD3DDevice);
    IMILEffectList *pEffects = nullptr;
    CShape shapeClipped;
    CMilRectF rcClipped;
    bool fClipped = false;
    HRESULT hr = ClipToSafeDeviceBounds(pShape, pMatrix, prcBounds, &shapeClipped, &fClipped);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 989);
    }
    else
    {
        if (fClipped)
        {
            pShape = &shapeClipped;
            pMatrix = nullptr;
            shapeClipped.GetTightBounds(rcClipped);
            prcBounds = &rcClipped;
        }

        CMILBrush *pBrush = pFill->GetRealizedBrushNoRef(false);
        hr = pFill->GetRealizedEffectsNoRef(&pEffects);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 1002);
        }
        else if (pBrush)
        {
            hr = EnsureState(pContextState);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 1024);
            }
            else if (hr == S_RENDERTARGET_CLIPPED_OUT)
            {
                return S_OK;
            }
            else
            {
                hr = FillPathWithBrush(pContextState, pShape, pMatrix, prcBounds, pBrush, matWorldToSample, pEffects);
                if (FAILED(hr))
                    DoStackCapture(hr, 1037);
            }
        }
    }
    if (hr == MILERR_NONINVERTIBLEMATRIX || hr == MILERR_BADNUMBER)
        hr = S_OK;
    return hr;
}

// 0x7FF4E0BCF80 CHwSurfaceRenderTarget::FillPathWithBrush
HRESULT CHwSurfaceRenderTarget::FillPathWithBrush(const CContextState *pContextState, const CShapeBase *pShape,
                                                  const CBaseMatrix *pMatrix, const MilRectF *prcBounds, CMILBrush *pBrush,
                                                  const CBaseMatrix &matWorldToSample, IMILEffectList *pEffects)
{
    HRESULT hr = S_OK;
    CHwBrush *pHwBrush = nullptr;
    CFillTessellator *pTessellator = nullptr;
    BYTE rgDispenser[0x240];
    CBufferDispenser dispenser(rgDispenser, sizeof(rgDispenser));
    CMilRectF rcShapeBounds;
    CMILSurfaceRect rcTargetBounds;
    D2DVector2 vecDDXY = {};
    D2DVector2 *pvecDDXY = nullptr;

    if (prcBounds->left >= prcBounds->right || prcBounds->top >= prcBounds->bottom)
    {
        rcShapeBounds = CMilRectF(0, 0, 0, 0);
    }
    else
    {
        CParallelogram parallelogram;
        parallelogram.m_figure.Set(*prcBounds);
        if (pMatrix)
            parallelogram.m_figure.Transform(pMatrix);
        hr = parallelogram.GetCachedBounds(rcShapeBounds);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 1102);
            goto Cleanup;
        }
    }

    if (!IntersectBoundsRectFWithSurfaceRect(*reinterpret_cast<const CRectF<CoordinateSpace::DeviceHPC> *>(&rcShapeBounds),
                                             m_rcCurrentClip, &rcTargetBounds))
    {
        goto Cleanup;
    }

    {
        ETW_EVENT(Template_ffff, EVTDESC_ETWGUID_DRAWEVENT, rcShapeBounds.left, rcShapeBounds.top, rcShapeBounds.right, rcShapeBounds.bottom);
        IMILBitmapSource *pBitmap = nullptr;
        BrushTypes brushType = pBrush->GetType();
        if (brushType == BrushBitmap)
            pBitmap = static_cast<CMILBrushBitmap *>(pBrush)->m_pBitmap;

        if (pContextState->m_pRenderOptions->interpolationMode == 6 && brushType == BrushBitmap)
        {
            pvecDDXY = &vecDDXY;
            UINT uWidth;
            UINT uHeight;
            hr = pBitmap->GetSize(&uWidth, &uHeight);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 1150);
                goto Cleanup;
            }
            CalcEstimatedDDXY(static_cast<float>(static_cast<int>(uWidth)) * matWorldToSample.m[0],
                              static_cast<float>(static_cast<int>(uHeight)) * matWorldToSample.m[5], &vecDDXY);
        }

        DXGI_FORMAT format;
        bool fPremultiplied;
        ColorSpace colorSpace;
        if (pBitmap)
        {
            hr = DXGIFormatFromIBitmapSource(pBitmap, &format, &fPremultiplied, &colorSpace);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 1175);
                goto Cleanup;
            }
        }
        else
        {
            format = DXGI_FORMAT_B8G8R8A8_UNORM;
            fPremultiplied = true;
            colorSpace = ColorSpace_sRGB;
        }

        CHwBrushContext context;
        context.m_pContextState = pContextState;
        context.m_pmatWorldToSampleSpace =
            reinterpret_cast<const CMatrix<CoordinateSpace::BaseSampling, CoordinateSpace::DeviceHPC> *>(&matWorldToSample);
        context.m_fmtTarget = format;
        context.m_fTargetHasAlpha = fPremultiplied;
        context.m_targetColorSpace = colorSpace;
        context.m_displayId = m_displayId;
        context.m_iCanFallback = 1;
        memcpy(context.m_reserved24, &rcTargetBounds, sizeof(rcTargetBounds));
        context.m_rcSamplingBoundsWorld.left = static_cast<float>(rcTargetBounds.left) + g_fTranslucent_Draw_Scale;
        context.m_rcSamplingBoundsWorld.top = static_cast<float>(rcTargetBounds.top) + g_fTranslucent_Draw_Scale;
        context.m_rcSamplingBoundsWorld.right = static_cast<float>(rcTargetBounds.right) - g_fTranslucent_Draw_Scale;
        context.m_rcSamplingBoundsWorld.bottom = static_cast<float>(rcTargetBounds.bottom) - g_fTranslucent_Draw_Scale;
        context.m_pvecSuperSampleStep = pvecDDXY;

        hr = m_pD3DDevice->DeriveHWBrush(pBrush, context, &pHwBrush);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 1221);
            goto Cleanup;
        }

        hr = pShape->SetupFillTessellator(pMatrix, &dispenser, &pTessellator);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 1225);
            goto Cleanup;
        }
        if (pTessellator)
        {
            hr = AcceleratedFillPath(pContextState->m_pRenderOptions->compositingMode, pTessellator, pHwBrush, pEffects,
                                     &context, nullptr, true);
            if (FAILED(hr))
                DoStackCapture(hr, 1240);
        }
        else
        {
            hr = S_OK;
        }
    }

Cleanup:
    if (pHwBrush)
        pHwBrush->Release();
    if (pTessellator)
        delete pTessellator;
    return hr;
}

// 0x7FF4E0BD300 CHwSurfaceRenderTarget::AcceleratedFillPath
HRESULT CHwSurfaceRenderTarget::AcceleratedFillPath(MilCompositingMode::Enum compositingMode,
                                                    IGeometryGenerator *pGenerator, CHwBrush *pBrush,
                                                    IMILEffectList *pEffects, const CHwBrushContext *pContext,
                                                    const CMILSurfaceRect *prcOutside, bool fNeedInside)
{
    HRESULT hr = ShaderAcceleratedFillPath(compositingMode, pGenerator, pBrush, pEffects, pContext, prcOutside, fNeedInside);
    if (FAILED(hr))
        DoStackCapture(hr, 843);
    return hr;
}

// 0x7FF4E0BD344 CHwSurfaceRenderTarget::ShaderAcceleratedFillPath
HRESULT CHwSurfaceRenderTarget::ShaderAcceleratedFillPath(MilCompositingMode::Enum compositingMode,
                                                          IGeometryGenerator *pGenerator, CHwBrush *pBrush,
                                                          IMILEffectList *pEffects, const CHwBrushContext *pContext,
                                                          const CMILSurfaceRect *prcOutside, bool fNeedInside)
{
    CHwShaderPipeline pipeline(this, true);
    if (g_LockAndReadFillPathSurface)
        m_pD3DDevice->ReadTexture(m_pD3DTargetSurface->GetTextureNoRef());
    HRESULT hr = pipeline.InitializeForRendering(compositingMode, pGenerator, nullptr,
                                                 pBrush ? static_cast<IHwPrimaryColorSource *>(pBrush) : nullptr, pEffects,
                                                 pContext, prcOutside, fNeedInside);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 893);
    }
    else
    {
        hr = pipeline.Execute();
        if (FAILED(hr))
        {
            DoStackCapture(hr, 895);
        }
        else if (g_LockAndReadFillPathSurface)
        {
            m_pD3DDevice->ReadTexture(m_pD3DTargetSurface->GetTextureNoRef());
        }
    }
    pipeline.ReleaseExpensiveResources();
    return hr;
}

// 0x7FF4E15EE80 CHwSurfaceRenderTarget::DrawBitmap
// The bitmap (or the options' source rectangle) as a rectangle through a scratch brush.
HRESULT CHwSurfaceRenderTarget::DrawBitmap(CContextState *pContextState, IMILBitmapSource *pBitmap,
                                           IMILEffectList *pEffects)
{
    CD3DDeviceLevel1 *pDevice = m_pD3DDevice;
    HRESULT hr = S_OK;
    pDevice->Enter();
    {
        CD3DUseContextGuard guard(*m_pD3DDevice);
        CParallelogram shape;
        if (IsValid())
        {
            CMILBrushBitmap *pBrush = nullptr;
            hr = m_pD3DDevice->GetScratchDrawBitmapBrushNoAddRef(&pBrush);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 540);
            }
            else
            {
                MilRectF rcBounds;
                const BitmapRenderOptions *pOptions = pContextState->m_pRenderOptions;
                if (pOptions->fFlags & 1)
                {
                    float left = static_cast<float>(pOptions->rcSource.X);
                    float top = static_cast<float>(pOptions->rcSource.Y);
                    rcBounds.left = left;
                    rcBounds.top = top;
                    rcBounds.right = static_cast<float>(pOptions->rcSource.Width) + left;
                    rcBounds.bottom = static_cast<float>(pOptions->rcSource.Height) + top;
                }
                else
                {
                    hr = GetBitmapSourceBounds(pBitmap, &rcBounds);
                    if (FAILED(hr))
                        DoStackCapture(hr, 561);
                }

                if (SUCCEEDED(hr))
                {
                    ETW_EVENT(Template_xqq, EVTDESC_ETWGUID_BITMAPEVENT, reinterpret_cast<UINT64>(pBitmap), (int)(rcBounds.right - rcBounds.left),
                              (int)(rcBounds.bottom - rcBounds.top));
                    shape.m_figure.Set(rcBounds);
                    hr = EnsureState(pContextState);
                    if (FAILED(hr))
                    {
                        DoStackCapture(hr, 574);
                    }
                    else if (hr != S_RENDERTARGET_CLIPPED_OUT)
                    {
                        CMILBrushBitmapLocalSetterWrapper setter(pBrush, pBitmap, MilSourceModification::None, nullptr,
                                                                 MilBitmapWrapMode::Extend, &pContextState->m_worldToDevice,
                                                                 XSpaceIsSampleSpace);
                        CLocalImmediateBrushRealizer realizer;
                        realizer.SetMILBrush(pBrush, pEffects, true);
                        hr = FillPath(pContextState, nullptr, &shape, &pContextState->m_worldToDevice, &rcBounds, &realizer,
                                      pContextState->m_worldToDevice);
                        if (FAILED(hr))
                            DoStackCapture(hr, 625);
                    }
                }
            }
            if (hr == MILERR_NONINVERTIBLEMATRIX || hr == MILERR_BADNUMBER || hr == S_RENDERTARGET_CLIPPED_OUT)
                hr = S_OK;
        }
    }
    pDevice->Leave();
    return hr;
}

// 0x7FF4E0D4770 CHwSurfaceRenderTarget::DrawMesh2D
HRESULT CHwSurfaceRenderTarget::DrawMesh2D(CContextState *pContextState, CMilGeometry2DDuce *pGeometry,
                                           IMILBitmapSource *pBitmap)
{
    CD3DDeviceLevel1 *pDevice = m_pD3DDevice;
    HRESULT hr = S_OK;
    CHwBrush *pHwBrush = nullptr;
    pDevice->Enter();
    {
        CD3DUseContextGuard guard(*m_pD3DDevice);
        pContextState->m_fUsesWorldSpace = true;
        if (IsValid())
        {
            hr = EnsureState(pContextState);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 1561);
            }
            else if (hr == S_RENDERTARGET_CLIPPED_OUT)
            {
                hr = S_OK;
            }
            else
            {
                if (EventEnabled(Microsoft_Windows_Dwm_CoreHandle, &EVTDESC_ETWGUID_DRAWEVENT))
                {
                    CRectF<CoordinateSpace::LocalRenderingHPC> rcGeometry;
                    MilRectF rcDevice;
                    pGeometry->GetGeometryBounds(&rcGeometry);
                    pContextState->m_worldToDevice.Transform2DBounds(rcGeometry, rcDevice);
                    ETW_EVENT(Template_ffff, EVTDESC_ETWGUID_DRAWEVENT, rcDevice.left, rcDevice.top, rcDevice.right, rcDevice.bottom);
                }
                CMILBrushBitmap *pBrush = nullptr;
                DXGI_FORMAT format;
                hr = m_pD3DDevice->GetScratchDrawBitmapBrushNoAddRef(&pBrush);
                if (FAILED(hr))
                {
                    DoStackCapture(hr, 1578);
                }
                else if (FAILED(hr = GetPixelFormat(&format)))
                {
                    DoStackCapture(hr, 1588);
                }
                else
                {
                    bool fPremultiplied = HasPremultipliedAlpha() != FALSE;
                    ColorSpace colorSpace = GetColorSpace();
                    CMILBrushBitmapLocalSetterWrapper setter(pBrush, pBitmap, MilSourceModification::None, nullptr,
                                                             MilBitmapWrapMode::Extend, &IdentityMatrix,
                                                             XSpaceIsWorldSpace);
                    CHwBrushContext context;
                    context.m_pContextState = pContextState;
                    context.m_pmatWorldToSampleSpace =
                        reinterpret_cast<const CMatrix<CoordinateSpace::BaseSampling, CoordinateSpace::DeviceHPC> *>(
                            &IdentityMatrix);
                    context.m_fmtTarget = format;
                    context.m_fTargetHasAlpha = fPremultiplied;
                    context.m_targetColorSpace = colorSpace;
                    context.m_displayId = m_displayId;
                    context.m_iCanFallback = 1;
                    context.m_pvecSuperSampleStep = nullptr;
                    CRectF<CoordinateSpace::BaseSampling> rcTexture;
                    pGeometry->GetTextureBounds(&rcTexture);
                    memcpy(&context.m_rcSamplingBoundsWorld, &rcTexture, sizeof(rcTexture));

                    hr = m_pD3DDevice->DeriveHWBrush(pBrush, context, &pHwBrush);
                    if (FAILED(hr))
                    {
                        DoStackCapture(hr, 1621);
                    }
                    else
                    {
                        const CBaseMatrix &mat = pContextState->m_worldToDevice;
                        MILMatrix3x2 mat2D;
                        mat2D.m_11 = mat.m[0];
                        mat2D.m_12 = mat.m[1];
                        mat2D.m_21 = mat.m[4];
                        mat2D.m_22 = mat.m[5];
                        mat2D.m_dx = mat.m[12];
                        mat2D.m_dy = mat.m[13];
                        CMesh2DGeometryGenerator generator(m_pD3DDevice, pGeometry, &mat2D);
                        hr = AcceleratedFillPath(pContextState->m_pRenderOptions->compositingMode, &generator, pHwBrush,
                                                 nullptr, &context, nullptr, true);
                        if (FAILED(hr))
                            DoStackCapture(hr, 1641);
                    }
                }
            }
        }
        pContextState->m_fUsesWorldSpace = false;
        if (pHwBrush)
            pHwBrush->Release();
    }
    pDevice->Leave();
    return hr;
}

// PORT10: OpenDWM (docs/PrimitiveMesh.md, docs/dcomp-plan.md D7c-edges): a DirectComposition primitive's mesh (or a
// batched span of meshes sharing pipeline state), as DrawMesh2D fills a mesh (the vertices' world positions through the
// world-to-device transform, the brush times their diffuse colour, the brush's bitmap sampled at their texture
// coordinates: its pixels, the brush's matrix being the identity), with the fill's brush and effects as DrawPath
// realizes and takes them (FillPathWithBrush's brush context).
HRESULT CHwSurfaceRenderTarget::FillPrimitiveMesh(CContextState *pContextState, const PrimitiveMesh &mesh,
                                                  CBrushRealizer *pFill)
{
    PrimitiveMeshSpan span;
    span.pVertices = mesh.rgVertices;
    span.cVertices = mesh.cVertices;
    span.pIndices = mesh.rgIndices;
    span.cIndices = mesh.cIndices;
    mesh.GetTextureBounds(&span.rcTexture);
    return FillPrimitiveMeshSpan(pContextState, span, pFill);
}

HRESULT CHwSurfaceRenderTarget::FillPrimitiveMeshSpan(CContextState *pContextState, const PrimitiveMeshSpan &span,
                                                      CBrushRealizer *pFill)
{
    CD3DDeviceLevel1 *pDevice = m_pD3DDevice;
    HRESULT hr = S_OK;
    pDevice->Enter();
    {
        CD3DUseContextGuard guard(*m_pD3DDevice);
        pContextState->m_fUsesWorldSpace = true;
        if (IsValid() && span.cIndices)
            hr = FillPrimitiveMeshSpanEntered(pContextState, span, pFill);
        pContextState->m_fUsesWorldSpace = false;
    }
    pDevice->Leave();
    if (hr == MILERR_NONINVERTIBLEMATRIX || hr == MILERR_BADNUMBER)
        hr = S_OK;
    return hr;
}

HRESULT CHwSurfaceRenderTarget::FillPrimitiveMeshSpanEntered(CContextState *pContextState, const PrimitiveMeshSpan &span,
                                                             CBrushRealizer *pFill)
{
    HRESULT hr = S_OK;
    CHwBrush *pHwBrush = nullptr;
    IMILEffectList *pEffects = nullptr;
    CMILBrush *pBrush = nullptr;
    DXGI_FORMAT format = DXGI_FORMAT_B8G8R8A8_UNORM;
    bool fPremultiplied = true;
    ColorSpace colorSpace = ColorSpace_sRGB;
    CHwBrushContext context;
    MILMatrix3x2 mat2D;
    const CBaseMatrix &mat = pContextState->m_worldToDevice;

    IFC(GetPixelFormat(&format), 42511);
    IFC(pFill->EnsureRealization(m_pD3DDevice->GetIndex(), m_displayId, nullptr, pContextState, format,
                                 HasPremultipliedAlpha() != FALSE, GetColorSpace(), this),
        42512);
    pBrush = pFill->GetRealizedBrushNoRef(false);
    IFC(pFill->GetRealizedEffectsNoRef(&pEffects), 42513);
    if (!pBrush)
        goto Cleanup;
    IFC(EnsureState(pContextState), 42514);
    if (hr == S_RENDERTARGET_CLIPPED_OUT)
    {
        hr = S_OK;
        goto Cleanup;
    }

    format = DXGI_FORMAT_B8G8R8A8_UNORM;
    if (pBrush->GetType() == BrushBitmap)
        IFC(DXGIFormatFromIBitmapSource(static_cast<CMILBrushBitmap *>(pBrush)->m_pBitmap, &format, &fPremultiplied,
                                        &colorSpace),
            42515);
    context.m_pContextState = pContextState;
    context.m_pmatWorldToSampleSpace =
        reinterpret_cast<const CMatrix<CoordinateSpace::BaseSampling, CoordinateSpace::DeviceHPC> *>(&IdentityMatrix);
    context.m_fmtTarget = format;
    context.m_fTargetHasAlpha = fPremultiplied;
    context.m_targetColorSpace = colorSpace;
    context.m_displayId = m_displayId;
    context.m_iCanFallback = 1;
    context.m_pvecSuperSampleStep = nullptr;
    memcpy(&context.m_rcSamplingBoundsWorld, &span.rcTexture, sizeof(span.rcTexture));
    IFC(m_pD3DDevice->DeriveHWBrush(pBrush, context, &pHwBrush), 42516);

    mat2D.m_11 = mat.m[0];
    mat2D.m_12 = mat.m[1];
    mat2D.m_21 = mat.m[4];
    mat2D.m_22 = mat.m[5];
    mat2D.m_dx = mat.m[12];
    mat2D.m_dy = mat.m[13];
    {
        CPrimitiveMeshGenerator generator(m_pD3DDevice, span, mat2D);
        IFC(AcceleratedFillPath(pContextState->m_pRenderOptions->compositingMode, &generator, pHwBrush, pEffects,
                                &context, nullptr, true),
            42517);
    }

Cleanup:
    if (pHwBrush)
        pHwBrush->Release();
    return hr;
}

// 0x7FF4E0EA564 CHwSurfaceRenderTarget::DrawMesh3D
HRESULT CHwSurfaceRenderTarget::DrawMesh3D(CContextState *pContextState, BrushContext *pBrushContext, CMILMesh3D *pMesh,
                                           CBrushRealizer *pBrush, IMILEffectList *pEffects)
{
    UNREFERENCED_PARAMETER(pEffects);

    CD3DDeviceLevel1 *pDevice = m_pD3DDevice;
    HRESULT hr = S_OK;
    CHwShader *pShader = nullptr;
    pDevice->Enter();
    {
        CD3DUseContextGuard guard(*m_pD3DDevice);
        if (m_rcSurface.right <= m_rcSurface.left || m_rcSurface.bottom <= m_rcSurface.top ||
            (g_pMediaControl && reinterpret_cast<DWORD *>(g_pMediaControl->GetDataPtr())[29]))
        {
            pDevice->Leave();
            return hr;
        }

        DXGI_FORMAT format;
        hr = GetPixelFormat(&format);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 704);
        }
        else
        {
            bool fPremultiplied = HasPremultipliedAlpha() != FALSE;
            ColorSpace colorSpace = GetColorSpace();
            hr = pBrush->EnsureRealization(m_pD3DDevice->GetIndex(), m_displayId, pBrushContext,
                                           pContextState, format, fPremultiplied, colorSpace, this);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 718);
            }
            else
            {
                hr = EnsureState(pContextState);
                if (FAILED(hr))
                {
                    DoStackCapture(hr, 720);
                }
                else if (hr == S_RENDERTARGET_CLIPPED_OUT)
                {
                    hr = S_OK;
                    pDevice->Leave();
                    return hr;
                }
                else
                {
                    D2DVector2 vecDDXY = {};
                    D2DVector2 *pvecDDXY = pContextState->m_pRenderOptions->interpolationMode == 6 ? &vecDDXY : nullptr;
                    CMatrix<CoordinateSpace::BaseSampling, CoordinateSpace::IdealSampling> matTextureToIdeal;
                    CMILSurfaceRect rcBounds;
                    CRectF<CoordinateSpace::BaseSampling> rcTexture;
                    bool fVisible = false;
                    hr = ApplyProjectedMeshTo2DState(pContextState, pMesh, m_rcCurrentClip, &matTextureToIdeal, &rcBounds,
                                                     &fVisible, &rcTexture, pvecDDXY);
                    if (FAILED(hr))
                    {
                        DoStackCapture(hr, 755);
                    }
                    else if (fVisible)
                    {
                        CHwBrushContext context;
                        context.m_pContextState = pContextState;
                        context.m_pmatWorldToSampleSpace =
                            reinterpret_cast<const CMatrix<CoordinateSpace::BaseSampling, CoordinateSpace::DeviceHPC> *>(
                                &matTextureToIdeal);
                        context.m_fmtTarget = format;
                        context.m_fTargetHasAlpha = fPremultiplied;
                        context.m_targetColorSpace = colorSpace;
                        context.m_displayId = m_displayId;
                        context.m_iCanFallback = 0;
                        memcpy(&context.m_rcSamplingBoundsWorld, &rcTexture, sizeof(rcTexture));
                        context.m_pvecSuperSampleStep = pvecDDXY;
                        hr = m_pD3DDevice->DeriveHWShader(pBrush, context, &pShader);
                        if (FAILED(hr))
                        {
                            DoStackCapture(hr, 778);
                        }
                        else
                        {
                            hr = pShader->DrawMesh3D(m_pD3DDevice, this, pMesh,
                                                     *reinterpret_cast<const CMilRectL *>(&rcBounds), pContextState,
                                                     m_fZBufferEnabled);
                            if (FAILED(hr))
                                DoStackCapture(hr, 785);
                        }
                    }
                }
            }
        }
        if (hr == MILERR_NONINVERTIBLEMATRIX)
            hr = S_OK;
        if (pShader)
            pShader->Release();
    }
    pDevice->Leave();
    return hr;
}

// 0x7FF4E0CB260 CHwSurfaceRenderTarget::BlurShapes
// Up to four shapes (the glass of a window's frame) blurred as one.
HRESULT CHwSurfaceRenderTarget::BlurShapes(CContextState *pContextState, CShapeBase *pShape1, CShapeBase *pShape2,
                                           CShapeBase *pShape3, CShapeBase *pShape4,
                                           const CCapturedGlassColorizationParameters *pColorization)
{
    CD3DDeviceLevel1 *pDevice = m_pD3DDevice;
    HRESULT hr = S_OK;
    pDevice->Enter();
    {
        CD3DUseContextGuard guard(*m_pD3DDevice);
        if (IsValid())
        {
            CMILSurfaceRect rcUnion(0, 0, 0, 0);
            ETW_EVENT0(EVTDESC_ETWGUID_BLUR_Start);
            CShapeBase *rgpShapes[4] = { pShape1, pShape2, pShape3, pShape4 };
            CMILSurfaceRect rgRects[4];
            CMilRectF rgBounds[4];
            const CBaseMatrix &matWorldToDevice = pContextState->m_worldToDevice;

            hr = EnsureState(pContextState);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 1469);
            }
            else if (hr == S_RENDERTARGET_CLIPPED_OUT)
            {
                hr = S_OK;
            }
            else
            {
                for (UINT i = 0; i < 4; i++)
                {
                    if (rgpShapes[i])
                    {
                        hr = rgpShapes[i]->GetTightBounds(rgBounds[i]);
                        if (FAILED(hr))
                        {
                            DoStackCapture(hr, 1488);
                            break;
                        }
                        MilRectF rcDevice;
                        matWorldToDevice.Transform2DBounds(rgBounds[i], rcDevice);
                        if (IntersectBoundsRectFWithSurfaceRect(
                                *reinterpret_cast<const CRectF<CoordinateSpace::DeviceHPC> *>(&rcDevice), m_rcCurrentClip,
                                &rgRects[i]))
                        {
                            rcUnion.Union(rgRects[i]);
                        }
                    }
                    else
                    {
                        rgBounds[i] = CMilRectF(0, 0, 0, 0);
                        rgRects[i] = CMILSurfaceRect(0, 0, 0, 0);
                    }
                }

                if (SUCCEEDED(hr) && rcUnion.right > rcUnion.left && rcUnion.bottom > rcUnion.top)
                {
                    ETW_EVENT(Template_ffff, EVTDESC_ETWGUID_DRAWEVENT, (float)rcUnion.left, (float)rcUnion.top, (float)rcUnion.right, (float)rcUnion.bottom);
                    hr = HighQualityBlurShapes(pContextState, rcUnion, rgpShapes, rgRects, matWorldToDevice, pColorization);
                    if (FAILED(hr))
                        DoStackCapture(hr, 1522);
                }
            }
            ETW_EVENT0(EVTDESC_ETWGUID_BLUR_Stop);
        }
    }
    pDevice->Leave();
    return hr;
}

// The source pixels the first pass of a blurred rectangle reads, and what a draw call more is worth in them (256 x 256).
static const __int64 c_blurDrawCost = 0x10000;
static __int64 BlurCost(const CMILSurfaceRect &rc)
{
    const int c_margin = 2 * CHwBlurShader::c_uRadius;
    return (__int64)(rc.right - rc.left + c_margin) * (rc.bottom - rc.top + c_margin);
}

// OpenDWM: the parts of the shapes' bounds (prgRects, 4) that the shape's figures are in, at most
// CHwBlurShader::c_cMaxPieces, figures near each other in one: what DwmEnableBlurBehindWindow's region leaves out between
// its parts need not be blurred (the original blurs all of the bounds). 0 when all of the bounds cost no more.
UINT CHwSurfaceRenderTarget::GetBlurPieces(const CShapeBase &shape, const CMILSurfaceRect *prgRects,
                                           const CBaseMatrix &matWorldToDevice, CMILSurfaceRect *prgPieces) const
{
    UINT cPieces = 0, cRects = 0;
    __int64 costOfAll = c_blurDrawCost, costOfPieces = 0;
    for (UINT i = 0; i < 4; i++)
    {
        if (!prgRects[i].IsEmpty())
        {
            costOfAll += BlurCost(prgRects[i]);
            cRects++;
        }
    }
    const UINT cFigures = shape.GetFigureCount();
    if (cFigures <= cRects)
        return 0;

    for (UINT i = 0; i < cFigures; i++)
    {
        CBounds bounds;
        CMilRectF rcFigure, rcDevice;
        if (FAILED(CFigureBase(shape.GetFigure(i)).UpdateBounds(bounds, nullptr)) || FAILED(bounds.SetRect(rcFigure)) ||
            rcFigure.left != rcFigure.left)      // NaN
        {
            return 0;
        }
        matWorldToDevice.Transform2DBounds(rcFigure, rcDevice);
        CMILSurfaceRect rc;
        if (!IntersectBoundsRectFWithSurfaceRect(*reinterpret_cast<const CRectF<CoordinateSpace::DeviceHPC> *>(&rcDevice),
                                                 m_rcCurrentClip, &rc))
        {
            continue;
        }

        // Into the piece it enlarges least, when that costs no more than a draw of its own.
        UINT iBest = 0;
        __int64 bestGrowth = 0;
        for (UINT j = 0; j < cPieces; j++)
        {
            CMILSurfaceRect rcUnion = prgPieces[j];
            rcUnion.Union(rc);
            __int64 growth = BlurCost(rcUnion) - BlurCost(prgPieces[j]);
            if (j == 0 || growth < bestGrowth)
            {
                bestGrowth = growth;
                iBest = j;
            }
        }
        if (cPieces && (bestGrowth <= c_blurDrawCost + BlurCost(rc) || cPieces == CHwBlurShader::c_cMaxPieces))
            prgPieces[iBest].Union(rc);
        else
            prgPieces[cPieces++] = rc;
    }
    for (UINT i = 0; i < cPieces; i++)
        costOfPieces += c_blurDrawCost + BlurCost(prgPieces[i]);
    return costOfPieces < costOfAll ? cPieces : 0;
}

// 0x7FF4E0CB494 CHwSurfaceRenderTarget::HighQualityBlurShapes
// At feature level 10.0 the target itself is sampled. Below that a copy of the area is needed.
// PORT10: OpenDWM (docs/accent-plan.md §10): a window backdrop's blur samples the window's capture layer at any level
// (GetHwDestinationTexture; a copy of the target when there is none).
HRESULT CHwSurfaceRenderTarget::HighQualityBlurShapes(const CContextState *pContextState, const CMILSurfaceRect &rcBounds,
                                                      CShapeBase **ppShapes, const CMILSurfaceRect *prgRects,
                                                      const CBaseMatrix &matWorldToDevice,
                                                      const CCapturedGlassColorizationParameters *pColorization)
{
    CCompoundShapeNoRef shape;
    CHwBlurShader *pShader = nullptr;
    CD3DSurface *pSurface = nullptr;
    CHwDestinationTexture *pTexture = nullptr;
    BlurParameters parameters;

    HRESULT hr = shape.SetShapeDatasNoRef(ppShapes, 4);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 1691);
        return hr;
    }
    if (shape.IsEmpty())
        return hr;

    if (m_pD3DDevice->GetCaps().m_featureLevel >= D3D10_FEATURE_LEVEL_10_0 && !pContextState->m_fWindowBackdrop)
    {
        UINT uWidth, uHeight;
        m_pD3DTargetSurface->GetSurfaceSize(&uWidth, &uHeight);
        parameters.pSource = m_pD3DTargetSurface;
        parameters.vecOrigin.x = 0;
        parameters.vecOrigin.y = 0;
        parameters.vecTexelSize.x = 1.0f / static_cast<float>(static_cast<int>(uWidth));
        parameters.vecTexelSize.y = 1.0f / static_cast<float>(static_cast<int>(uHeight));
        parameters.matDeviceToBuffer.m_11 = parameters.vecTexelSize.x;
        parameters.matDeviceToBuffer.m_12 = 0;
        parameters.matDeviceToBuffer.m_21 = 0;
        parameters.matDeviceToBuffer.m_22 = parameters.vecTexelSize.y;
        parameters.matDeviceToBuffer.m_dx = 0;
        parameters.matDeviceToBuffer.m_dy = 0;
    }
    else
    {
        hr = GetHwDestinationTexture(rcBounds, prgRects, 4, 4, 1, static_cast<UINT>(ceilf(6.8999996f)),
                                     pContextState->m_fWindowBackdrop, &pTexture);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 1722);
            goto Cleanup;
        }
        hr = pTexture->GetTextureNoRef()->GetD3DSurfaceLevel(0, &pSurface);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 1725);
            goto Cleanup;
        }
        parameters.pSource = pSurface;
        parameters.vecOrigin = pTexture->m_vecOrigin;
        parameters.vecTexelSize = pTexture->m_vecTexelSize;
        parameters.matDeviceToBuffer = pTexture->GetXSpaceToTextureUV();
    }

    hr = m_pD3DDevice->GetHwGaussianBlurShader(&pShader);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 1733);
        goto Cleanup;
    }
    {
        DXGI_FORMAT format;
        hr = GetPixelFormat(&format);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 1738);
            goto Cleanup;
        }
        CMILSurfaceRect rgPieces[CHwBlurShader::c_cMaxPieces];
        UINT cPieces = GetBlurPieces(shape, prgRects, matWorldToDevice, rgPieces);
        hr = pShader->BlurFirstStageIntoIntermediate(format, GetColorSpace(), prgRects, pColorization, parameters, this,
                                                     rgPieces, cPieces);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 1749);
            goto Cleanup;
        }
    }
    hr = EnsureState(pContextState);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 1755);
        goto Cleanup;
    }
    {
        CMilRectL rcRender(rcBounds.left, rcBounds.top, rcBounds.right, rcBounds.bottom);
        hr = HwShaderFillPath(pContextState, pShader, &shape, &matWorldToDevice, rcRender);
        if (FAILED(hr))
            DoStackCapture(hr, 1761);
    }

Cleanup:
    if (pTexture)
        pTexture->Release();
    if (pShader)
        pShader->Release();
    if (pSurface)
        pSurface->Release();
    return hr;
}

// 0x7FF4E0CB77C CHwSurfaceRenderTarget::HwShaderFillPath
HRESULT CHwSurfaceRenderTarget::HwShaderFillPath(const CContextState *pContextState, CHwShader *pShader,
                                                 const CShapeBase *pShape, const CBaseMatrix *pMatrix,
                                                 const CMilRectL &rcBounds)
{
    UNREFERENCED_PARAMETER(pContextState);

    CFillTessellator *pTessellator = nullptr;
    BYTE rgTessellator[0x240];
    BYTE rgScratch[0x280];
    CBufferDispenser dispenserTessellator(rgTessellator, sizeof(rgTessellator));
    CBufferDispenser dispenserScratch(rgScratch, sizeof(rgScratch));
    HRESULT hr = pShape->SetupFillTessellator(pMatrix, &dispenserTessellator, &pTessellator);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 1809);
    }
    else if (pTessellator)
    {
        hr = pShader->DrawHwVertexBuffer(m_pD3DDevice, this, pTessellator, &dispenserScratch, rcBounds, 0, m_fZBufferEnabled);
        if (FAILED(hr))
            DoStackCapture(hr, 1830);
    }
    if (hr == S_NOTHING_TO_FILL)
        hr = S_OK;
    if (pTessellator)
        delete pTessellator;
    return hr;
}

// 0x7FF4E0CD580 CHwSurfaceRenderTarget::BeginLayerInternal
// Saves the content under the layer. A layer through an opaque rectangular clip needs only the bands around it.
HRESULT CHwSurfaceRenderTarget::BeginLayerInternal(CRenderTargetLayer *pLayer)
{
    CD3DDeviceLevel1 *pDevice = m_pD3DDevice;
    HRESULT hr = S_OK;
    pDevice->Enter();
    {
        CD3DUseContextGuard guard(*m_pD3DDevice);
        if (IsValid())
        {
            ETW_EVENT0(EVTDESC_ETWGUID_LAYER_Start);
            bool fTranslucent = !(m_rOpacityCutoff > 1.0f - pLayer->rOpacity);
            UINT cRects = 0;
            bool fWholeLayer = true;
            CMILSurfaceRect rgRects[4];
            DXGI_FORMAT format;

            if (pLayer->pAlphaMaskBrush)
            {
                hr = E_NOTIMPL;
                DoStackCapture(hr, 2207);
                goto Done;
            }
            hr = GetPixelFormat(&format);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 2213);
                goto Done;
            }
            if (fTranslucent)
            {
                if (HasLowPrecisionAlphaChannel(format))
                {
                    hr = E_NOTIMPL;
                    DoStackCapture(hr, 2216);
                    goto Done;
                }
            }
            else if (!HasPremultipliedAlpha())
            {
                bool fPartial = GetPartialLayerCaptureRects(pLayer, rgRects, &cRects);
                fWholeLayer = !fPartial;
                if (fPartial && !cRects)
                    goto Done;
            }

            // OpenDWM: a capture is for a blur, which takes every fourth texel: at a multiple of 4, the same ones whatever
            // part of the window is redrawn (as HighQualityBlurShapes aligns its own copies).
            hr = m_pD3DDevice->GetHwDestinationTexture(this, pLayer->rcLayer, fWholeLayer ? nullptr : rgRects,
                                                       fWholeLayer ? 0 : cRects, pLayer->uFlags ? 4 : 1, 1, pLayer->uFlags,
                                                       &pLayer->pHwData);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 2259);
                goto Done;
            }
            if (g_LockAndReadLayer)
            {
                m_pD3DDevice->ReadTexture(m_pD3DTargetSurface->GetTextureNoRef());
                m_pD3DDevice->ReadTexture(pLayer->pHwData->GetTextureNoRef()->GetTextureNoRef());
            }
        }
    Done:
        ETW_EVENT0(EVTDESC_ETWGUID_LAYER_Stop);
    }
    pDevice->Leave();
    return hr;
}

// 0x7FF4E0CE36C CHwSurfaceRenderTarget::EndLayerInternal
// Draws the saved content back: outside the clip with SourceCopy (a shape's complement), and with the inverse of the
// layer's opacity as an alpha scale over what the layer drew.
// BUG FIX: the original draws it back with SourceOverNonPremultiplied, whose alpha (SRC_ALPHA, INV_SRC_ALPHA) leaves
// s^2 + (1 - s) where s is the scale: 0.75 over an opaque target for a half-transparent layer. The colour is right over
// an opaque target only, so a second translucent layer over the first came out too strong (blue at half opacity over
// red at half opacity: blue at 0.625). Ours keeps the target's alpha (SourceOverNonPremultipliedColor), which the
// layer's content left as it should be; the colours are the original's.
HRESULT CHwSurfaceRenderTarget::EndLayerInternal()
{
    HRESULT hr = S_OK;
    CFillTessellator *pTessellator = nullptr;
    BYTE rgDispenser[0x240];
    CBufferDispenser dispenser(rgDispenser, sizeof(rgDispenser));
    CD3DUseContextGuard guard(*m_pD3DDevice);
    CD3DDeviceLevel1 *pDevice = m_pD3DDevice;
    CRenderTargetLayer &layer = m_layers.Top();
    if (layer.uFlags)
        return hr;

    pDevice->Enter();
    {
        CHwTexturedColorSourceBrush brush(m_pD3DDevice, layer.pHwData);
        if (g_LockAndReadLayer)
        {
            m_pD3DDevice->ReadTexture(layer.pHwData->GetTextureNoRef()->GetTextureNoRef());
            m_pD3DDevice->ReadTexture(m_pD3DTargetSurface->GetTextureNoRef());
        }

        float rLeft = static_cast<float>(layer.rcLayer.left);
        float rTop = static_cast<float>(layer.rcLayer.top);
        float rRight = static_cast<float>(layer.rcLayer.right);
        float rBottom = static_cast<float>(layer.rcLayer.bottom);
        MilRectF rcLayer = { rLeft, rTop, rRight, rBottom };

        DXGI_FORMAT format;
        hr = GetPixelFormat(&format);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 2351);
        }
        else
        {
            bool fPremultiplied = HasPremultipliedAlpha() != FALSE;
            ColorSpace colorSpace = GetColorSpace();

            CContextState contextState(1);
            CHwBrushContext context;
            context.m_pContextState = &contextState;
            context.m_pmatWorldToSampleSpace =
                reinterpret_cast<const CMatrix<CoordinateSpace::BaseSampling, CoordinateSpace::DeviceHPC> *>(&IdentityMatrix);
            context.m_fmtTarget = format;
            context.m_fTargetHasAlpha = fPremultiplied;
            context.m_targetColorSpace = colorSpace;
            context.m_displayId = m_displayId;
            context.m_iCanFallback = 0;
            context.m_rcSamplingBoundsWorld.left = rLeft + g_fTranslucent_Draw_Scale;
            context.m_rcSamplingBoundsWorld.top = rTop + g_fTranslucent_Draw_Scale;
            context.m_rcSamplingBoundsWorld.right = rRight - g_fTranslucent_Draw_Scale;
            context.m_rcSamplingBoundsWorld.bottom = rBottom - g_fTranslucent_Draw_Scale;
            context.m_pvecSuperSampleStep = nullptr;

            CShape shapeLayer;
            hr = shapeLayer.AddRect(rcLayer, nullptr);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 2380);
            }
            else if (IsValid())
            {
                SetAsRenderTarget();
                hr = m_pD3DDevice->SetClipRect(&m_rcCurrentClip);
                if (FAILED(hr))
                {
                    DoStackCapture(hr, 2398);
                }
                else
                {
                    Ensure2DState();
                    bool fTranslucent = m_rOpacityCutoff <= 1.0f - layer.rOpacity;
                    if (layer.pGeometricMask)
                    {
                        CShape &shapeOutside = m_pD3DDevice->m_rgScratchShapes[0];
                        shapeOutside.Reset(true);
                        hr = CShapeBase::Combine(&shapeLayer, layer.pGeometricMask, MilCombineMode::Xor, &shapeOutside,
                                                 nullptr, nullptr, 0.25, false);
                        if (FAILED(hr))
                        {
                            DoStackCapture(hr, 2422);
                            goto Done;
                        }
                        hr = shapeOutside.SetupFillTessellator(nullptr, &dispenser, &pTessellator);
                        if (FAILED(hr))
                        {
                            DoStackCapture(hr, 2426);
                            goto Done;
                        }
                        if (pTessellator)
                        {
                            hr = AcceleratedFillPath(MilCompositingMode::SourceCopy, pTessellator, &brush, nullptr, &context,
                                                     nullptr, true);
                            if (FAILED(hr))
                            {
                                DoStackCapture(hr, 2451);
                                goto Done;
                            }
                        }
                        else
                        {
                            hr = S_OK;
                        }
                    }

                    if (fTranslucent)
                    {
                        float rScale = 1.0f - layer.rOpacity;
                        if (pTessellator)
                        {
                            delete pTessellator;
                            pTessellator = nullptr;
                        }
                        CEffectList effects;
                        hr = effects.Add(CLSID_MILEffectAlphaScale, sizeof(rScale), &rScale);
                        if (FAILED(hr))
                        {
                            DoStackCapture(hr, 2485);
                        }
                        else
                        {
                            hr = shapeLayer.SetupFillTessellator(nullptr, &dispenser, &pTessellator);
                            if (FAILED(hr))
                            {
                                DoStackCapture(hr, 2491);
                            }
                            else
                            {
                                hr = AcceleratedFillPath(MilCompositingMode::SourceOverNonPremultipliedColor,
                                                         pTessellator, &brush, &effects, &context, nullptr, true);
                                if (FAILED(hr))
                                    DoStackCapture(hr, 2504);
                            }
                        }
                    }
                }
            }
        }
    Done:;
    }
    pDevice->Leave();
    if (pTessellator)
        delete pTessellator;
    return hr;
}

// 0x7FF4E0D58A0 CHwSurfaceRenderTarget::DrawGlyphs
HRESULT CHwSurfaceRenderTarget::DrawGlyphs(DrawGlyphsParameters &parameters)
{
    CD3DDeviceLevel1 *pDevice = m_pD3DDevice;
    HRESULT hr = S_OK;
    pDevice->Enter();
    {
        CD3DUseContextGuard guard(*m_pD3DDevice);
        if (IsValid())
        {
            DXGI_FORMAT format;
            hr = GetPixelFormat(&format);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 1888);
            }
            else
            {
                bool fPremultiplied = HasPremultipliedAlpha() != FALSE;
                ColorSpace colorSpace = GetColorSpace();
                bool fClearType = parameters.fClearType && parameters.pContextState->m_pDisplaySettings->fClearTypeOn;
                hr = parameters.pBrushRealizer->EnsureRealization(m_pD3DDevice->GetIndex(), m_displayId,
                                                                  parameters.pBrushContext, parameters.pContextState, format,
                                                                  fPremultiplied, colorSpace, this);
                if (FAILED(hr))
                {
                    DoStackCapture(hr, 1916);
                }
                else if (parameters.pBrushRealizer->GetRealizedBrushNoRef(false))
                {
                    hr = EnsureState(parameters.pContextState);
                    if (FAILED(hr))
                    {
                        DoStackCapture(hr, 1933);
                    }
                    else if (hr == S_RENDERTARGET_CLIPPED_OUT)
                    {
                        hr = S_OK;
                    }
                    else
                    {
                        CD3DGlyphRunPainter painter;
                        hr = painter.Paint(parameters, fClearType, m_pD3DDevice, format, fPremultiplied, colorSpace,
                                           m_displayId);
                        if (FAILED(hr))
                            DoStackCapture(hr, 1954);
                    }
                }
            }
            if (hr == MILERR_NONINVERTIBLEMATRIX || hr == MILERR_BADNUMBER)
                hr = S_OK;
        }
    }
    pDevice->Leave();
    return hr;
}

// 0x7FF4E0E3370 CHwSurfaceRenderTarget::GetRealizationCacheIndex
UINT CHwSurfaceRenderTarget::GetRealizationCacheIndex()
{
    return m_pD3DDevice->GetIndex();
}

// 0x7FF4E1554CC CHwSurfaceRenderTarget::GetNumQueuedPresents
HRESULT CHwSurfaceRenderTarget::GetNumQueuedPresents(UINT *pcPresents)
{
    *pcPresents = 0;
    return S_OK;
}

// 0x7FF4E15F740 CHwSurfaceRenderTarget::GetDisplayId
HRESULT CHwSurfaceRenderTarget::GetDisplayId(DisplayId *pId)
{
    *pId = m_displayId;
    return S_OK;
}

// 0x7FF4E10C9DC CHwSurfaceRenderTarget::GetBits
HRESULT CHwSurfaceRenderTarget::GetBits(RECT *prc, IMILBitmap *pBitmap, int x, int y)
{
    CD3DDeviceLevel1 *pDevice = m_pD3DDevice;
    HRESULT hr = S_OK;
    pDevice->Enter();
    {
        CD3DUseContextGuard guard(*m_pD3DDevice);
        if (IsValid())
        {
            hr = m_pD3DTargetSurface->CopyPixelsToBitmap(*reinterpret_cast<const CMilRectU *>(prc), 0, nullptr, pBitmap, x, y);
            if (FAILED(hr))
                DoStackCapture(hr, 2577);
        }
    }
    pDevice->Leave();
    return hr;
}

// 0x7FF4E0ED5F8 CHwSurfaceRenderTarget::CreateRenderTargetBitmap
// An intermediate on the target's device. While the target is lost, the dummy target stands in.
HRESULT CHwSurfaceRenderTarget::CreateRenderTargetBitmap(UINT uWidth, UINT uHeight, IntermediateRTUsage usage,
                                                         DWORD dwFlags, DXGI_FORMAT *pFormat, bool fAlpha,
                                                         ColorSpace colorSpace, void **ppSharedHandle,
                                                         IMILRenderTargetBitmap **ppBitmap)
{
    UNREFERENCED_PARAMETER(dwFlags);

    CD3DDeviceLevel1 *pDevice = m_pD3DDevice;
    HRESULT hr = S_OK;
    pDevice->Enter();
    *ppBitmap = nullptr;
    if (uWidth > 0x1000000 || uHeight > 0x1000000)
    {
        hr = E_INVALIDARG;
        DoStackCapture(hr, 2011);
        pDevice->Leave();
        return hr;
    }
    if (!IsValid())
    {
        *ppBitmap = g_DummyRenderTarget.AsBitmap();
        pDevice->Leave();
        return hr;
    }

    DisplayId id = (usage.flags & 4) ? m_displayId : DisplayId::None;

    DXGI_FORMAT format = *pFormat;
    bool fFormatSupported = format == DXGI_FORMAT_R32G32B32A32_FLOAT || format == DXGI_FORMAT_R16G16B16A16_FLOAT ||
                            format == DXGI_FORMAT_R16G16B16A16_UNORM || format == DXGI_FORMAT_R10G10B10A2_UNORM ||
                            format == DXGI_FORMAT_R8G8B8A8_UNORM || format == DXGI_FORMAT_R8_UNORM ||
                            format == DXGI_FORMAT_B8G8R8A8_UNORM || format == DXGI_FORMAT_B8G8R8X8_UNORM;
    if (!fFormatSupported)
    {
        hr = GetPixelFormat(pFormat);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 2094);
            pDevice->Leave();
            return hr;
        }
        fAlpha = fAlpha && HasAlphaChannel(*pFormat);
    }
    if (HasLowPrecisionAlphaChannel(*pFormat) && (usage.flags & 1))
        GetHighPrecisionAlphaFormat(pFormat);

    {
        CHwTextureRenderTarget *pTarget = nullptr;
        hr = CHwTextureRenderTarget::Create(uWidth, uHeight, m_pD3DDevice, id, pFormat, fAlpha, colorSpace, ppSharedHandle,
                                            &pTarget, (usage.flags & 8) != 0);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 2140);
        }
        else
        {
            *ppBitmap = pTarget ? static_cast<IMILRenderTargetBitmap *>(pTarget) : nullptr;
            if (g_pMediaControl)
                InterlockedIncrement(reinterpret_cast<volatile LONG *>(g_pMediaControl->GetDataPtr()) + 21);
        }
    }
    pDevice->Leave();
    return hr;
}

// 0x7FF4E15F230 CHwSurfaceRenderTarget::ColorKey
// Replaces colours in a range with the given bitmap (the BGRA8 target only): the DWM's full-screen video overlay.
HRESULT CHwSurfaceRenderTarget::ColorKey(IMILBitmapSource *pBitmap, const CColorKey *pColorKey, const MilRectF *prc)
{
    CD3DDeviceLevel1 *pDevice = m_pD3DDevice;
    HRESULT hr = S_OK;
    CBitmap *pCBitmap = nullptr;
    pDevice->Enter();
    if (IsValid())
    {
        DXGI_FORMAT format;
        hr = GetPixelFormat(&format);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 2672);
            goto Done;
        }
        if (format != DXGI_FORMAT_B8G8R8A8_UNORM)
        {
            hr = E_UNEXPECTED;
            DoStackCapture(hr, 2675);
            goto Done;
        }

        {
            IDWMCBitmapThis *pThis = nullptr;
            hr = pBitmap->QueryInterface(IID_IDWMCBitmapThis, reinterpret_cast<void **>(&pThis));
            if (SUCCEEDED(hr) && pThis)
            {
                hr = pThis->GetDWMCBitmapNoRef(&pCBitmap);
                if (FAILED(hr))
                    DoStackCapture(hr, 481);
            }
            if (pThis)
                pThis->Release();
            if (FAILED(hr))
            {
                DoStackCapture(hr, 2681);
                goto Done;
            }
        }

        if (pCBitmap->SourceState() != CBitmap::SourceState_DeviceBitmaps)
        {
            hr = E_INVALIDARG;
            DoStackCapture(hr, 2685);
            goto Done;
        }

        {
            TMilRect<UINT, MilRectU, RectUniqueness::NotNeeded> rcSource(
                static_cast<UINT>(static_cast<int>(prc->left)), static_cast<UINT>(static_cast<int>(prc->top)),
                static_cast<UINT>(static_cast<int>(prc->right)), static_cast<UINT>(static_cast<int>(prc->bottom)));
            CHwDeviceBitmapColorSource *pSource = nullptr;
            if (!static_cast<CBitmapOfDeviceBitmaps *>(pCBitmap)->GetSingleContributorToRealizationAreaNoRef(rcSource, pSource))
            {
                hr = E_INVALIDARG;
                DoStackCapture(hr, 2701);
                goto Done;
            }

            CD3DTexture *pTexture = pSource->m_pVidMemOnlyTexture;
            UINT uTargetWidth, uTargetHeight, uTextureWidth, uTextureHeight;
            m_pD3DTargetSurface->GetSurfaceSize(&uTargetWidth, &uTargetHeight);
            pTexture->GetTextureSize(&uTextureWidth, &uTextureHeight);

            CMILSurfaceRect rcClip(0, 0, uTargetWidth, uTargetHeight);
            float u0 = prc->left / static_cast<float>(static_cast<int>(uTextureWidth));
            float u1 = prc->right / static_cast<float>(static_cast<int>(uTextureWidth));
            float v0 = prc->top / static_cast<float>(static_cast<int>(uTextureHeight));
            float v1 = prc->bottom / static_cast<float>(static_cast<int>(uTextureHeight));

            SetAsRenderTarget();
            CHwRenderStateManager *pStateManager = m_pD3DDevice->GetRenderStateManager();
            SetInputLayout(pStateManager, m_pD3DDevice->GetInputLayout(0));
            hr = m_pD3DDevice->SetClipRect(&rcClip);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 2742);
                goto Done;
            }

            const ClearVertex rgVertices[4] = {
                { prc->left, prc->top, g_fTranslucent_Draw_Scale, 0, u0, v0, { 0, 0 } },
                { prc->left, prc->bottom, g_fTranslucent_Draw_Scale, 0, u0, v1, { 0, 0 } },
                { prc->right, prc->top, g_fTranslucent_Draw_Scale, 0, u1, v0, { 0, 0 } },
                { prc->right, prc->bottom, g_fTranslucent_Draw_Scale, 0, u1, v1, { 0, 0 } },
            };

            Ensure2DState();
            ID3D10VertexShader *pVertexShader = m_pD3DDevice->GetCachedVertexShader(c_uColorKeyVertexShader);
            ID3D10PixelShader *pPixelShader = m_pD3DDevice->GetCachedPixelShader(c_uColorKeyPixelShader);
            pStateManager->SetPixelShaderConstantF(0, reinterpret_cast<const float *>(pColorKey), 1);
            pStateManager->SetPixelShaderConstantF(1, reinterpret_cast<const float *>(pColorKey) + 4, 1);
            m_pD3DDevice->SetTexture(0, pTexture);
            SetShaders(pStateManager, pVertexShader, pPixelShader);
            pStateManager->Set2DTransformForVertexShader(0);
            pStateManager->UpdateConstantBuffers();
            m_pD3DDevice->SetAlphaBlendMode(0, nullptr);
            m_pD3DDevice->DrawPrimitiveUP(D3D10_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP, rgVertices, 4, sizeof(ClearVertex));
            m_pD3DDevice->ReleaseUseOfRenderTarget(m_pD3DTargetSurface);
            if (g_LockAndReadCopyOfTexture)
                m_pD3DDevice->ReadTexture(m_pD3DTargetSurface->GetTextureNoRef());
        }
    }
Done:
    pDevice->Leave();
    return hr;
}

// ---------------------------------------------------------------------------------------------------------------------
// PORT10: OpenDWM's filter effects (docs/FilterEffects.md): a pass of an effect's shader into this target.

// An input's texture on this device and its constants. The bitmap is one of device textures (an intermediate, a
// composition surface's buffer) or a meta intermediate, whose part for this target's adapter and display is taken (as
// CBrushRealizer::ReplaceBrushMetaIntermedateWithInternalIntermediate does for a brush), its texels moved by that part's
// origin. One that is no texture of this device fails the pass, and its effect draws nothing.
HRESULT CHwSurfaceRenderTarget::GetFilterEffectInput(const FilterEffectInput &input,
                                                     FilterEffectInputConstants *pConstants,
                                                     ID3D10ShaderResourceView **ppView)
{
    HRESULT hr = S_OK;
    IMILBitmapSource *pBitmap = input.pBitmap;
    IMILBitmapSource *pPartBitmap = nullptr;
    CMetaBitmapRenderTarget *pMeta = nullptr;
    IDWMCBitmapThis *pThis = nullptr;
    CBitmap *pCBitmap = nullptr;
    CHwDeviceBitmapColorSource *pSource = nullptr;
    CD3DSurface *pLevel = nullptr;
    CBaseMatrix matPart;
    UINT cxBitmap = 0, cyBitmap = 0, cx = 0, cy = 0;

    *ppView = nullptr;
    if (!pBitmap)
        return S_OK;
    matPart.SetToIdentity();
    if (SUCCEEDED(pBitmap->QueryInterface(IID_CMetaBitmapRenderTarget, reinterpret_cast<void **>(&pMeta))))
    {
        IMILRenderTargetBitmap *pPart = nullptr;
        IFC(pMeta->GetCompatibleSubRenderTargetNoRef(GetRealizationCacheIndex(), m_displayId, &pPart, &matPart), 42301);
        IFC(pPart->GetBitmapSource(&pPartBitmap), 42302);
        pBitmap = pPartBitmap;
    }
    IFC(pBitmap->QueryInterface(IID_IDWMCBitmapThis, reinterpret_cast<void **>(&pThis)), 42303);
    IFC(pThis->GetDWMCBitmapNoRef(&pCBitmap), 42304);
    IFC(pBitmap->GetSize(&cxBitmap, &cyBitmap), 42305);
    if (pCBitmap->SourceState() != CBitmap::SourceState_DeviceBitmaps ||
        !static_cast<CBitmapOfDeviceBitmaps *>(pCBitmap)->GetSingleContributorToRealizationAreaNoRef(
            CMilRectU(0, 0, cxBitmap, cyBitmap), pSource) ||
        pSource->m_pDevice != m_pD3DDevice)
    {
        IFCFAIL(E_INVALIDARG, 42306);
    }
    IFC(pSource->m_pVidMemOnlyTexture->GetD3DSurfaceLevel(0, &pLevel), 42307);
    pSource->m_pVidMemOnlyTexture->GetTextureSize(&cx, &cy);
    *ppView = pLevel->GetShaderResourceViewNoRef();     // the texture's, which the bitmap holds

    {
        float dx = matPart.m[12], dy = matPart.m[13];
        const float(&m)[2][3] = input.rgMap;
        const float rgMapU[4] = {m[0][0], m[0][1], m[0][2] - dx, 0.0f};
        const float rgMapV[4] = {m[1][0], m[1][1], m[1][2] - dy, 0.0f};
        CMilRectF rcValid(static_cast<float>(input.rcValid.left) - dx, static_cast<float>(input.rcValid.top) - dy,
                          static_cast<float>(input.rcValid.right) - dx, static_cast<float>(input.rcValid.bottom) - dy);
        if (!rcValid.Intersect(CMilRectF(0.0f, 0.0f, static_cast<float>(cx), static_cast<float>(cy))))
            rcValid = CMilRectF(0.0f, 0.0f, 0.0f, 0.0f);
        memcpy(pConstants->mapU, rgMapU, sizeof(rgMapU));
        memcpy(pConstants->mapV, rgMapV, sizeof(rgMapV));
        pConstants->valid[0] = rcValid.left;
        pConstants->valid[1] = rcValid.top;
        pConstants->valid[2] = rcValid.right;
        pConstants->valid[3] = rcValid.bottom;
        pConstants->texelSize[0] = 1.0f / cx;
        pConstants->texelSize[1] = 1.0f / cy;
        pConstants->flags[0] = input.flags;
    }

Cleanup:
    if (pLevel)
        pLevel->Release();
    if (pThis)
        pThis->Release();
    if (pPartBitmap)
        pPartBitmap->Release();
    if (pMeta)
        pMeta->Release();
    return hr;
}

HRESULT CHwSurfaceRenderTarget::DrawFilterEffectPass(const FilterEffectPass &pass)
{
    HRESULT hr = S_OK;
    CD3DDeviceLevel1 *pDevice = m_pD3DDevice;
    CHwFilterEffectShaders *pShaders = nullptr;
    FilterEffectConstants constants = {};
    ID3D10ShaderResourceView *rgpViews[2] = {};

    pDevice->Enter();
    IFC(pDevice->GetFilterEffectShaders(&pShaders), 42311);
    constants.origin[0] = static_cast<float>(pass.ptOrigin.x);
    constants.origin[1] = static_cast<float>(pass.ptOrigin.y);
    memcpy(constants.params, pass.params, sizeof(constants.params));
    for (UINT i = 0; i < pass.cInputs; ++i)
        IFC(GetFilterEffectInput(pass.rgInputs[i], &constants.inputs[i], &rgpViews[i]), 42312);

    SetAsRenderTarget();
    Ensure2DState();
    hr = pShaders->Draw(pass, constants, rgpViews, m_uWidth, m_uHeight);
    pDevice->ReleaseUseOfRenderTarget(m_pD3DTargetSurface);
    if (FAILED(hr))
        DoStackCapture(hr, 42313);

Cleanup:
    pDevice->Leave();
    return hr;
}
