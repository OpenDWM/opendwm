// docs/CDrawingContext.md

#include "CDrawingContext.h"
#include "CArrayBasedCoverageSet.h"
#include "CCapturedGlassColorizationParameters.h"
#include "CComposition.h"
#include "CCompoundShapeNoRef.h"
#include "CContentBounder.h"
#include "CD3DGlyphRunPainter.h"
#include "CEffectList.h"
#include "CGlyphRunResource.h"
#include "CImmediateBrushRealizer.h"
#include "CFilterEffectRenderer.h"
#include "CMilFilterEffectDuce.h"
#include "CMILBrushBitmap.h"
#include "CMILFactory.h"
#include "CMediaControl.h"
#include "CMilBrushDuce.h"
#include "CMilCachedVisualImageDuce.h"
#include "CMilCompositionBrushDuce.h"
#include "CMilGeometry2DDuce.h"
#include "CMilGeometryDuce.h"
#include "CMilImageBrushDuce.h"
#include "CMilImageSource.h"
#include "CMilScene3DDuce.h"
#include "COcclusionContext.h"
#include "CPreComputeContext.h"
#include "CMilTransformDuce.h"
#include "CMilVisual.h"
#include "ContentImage.h"
#include "LayerEffects.h"
#include "CMILMesh3D.h"
#include "CRectangle.h"
#include "CShape.h"
#include "D2DVector3.h"
#include "Matrix3D.h"
#include "MilMath.h"
#include "PrimitiveMesh.h"
#include "PixelConvert.h"
#include "TMilSlaveValue.h"
#include "VectorShape.h"
#include "EtwEvents.h"
#include "ProjectedShadow.h"
#include <math.h>

namespace
{
RECT RoundOutToRect(const CMilRectF &rc)
{
    RECT rcOut = {};
    if (rc.left < rc.right && rc.top < rc.bottom)
    {
        rcOut.left = static_cast<LONG>(floorf(rc.left));
        rcOut.top = static_cast<LONG>(floorf(rc.top));
        rcOut.right = static_cast<LONG>(ceilf(rc.right));
        rcOut.bottom = static_cast<LONG>(ceilf(rc.bottom));
    }
    return rcOut;
}
}

int g_fDirtyRegion_Enabled = 1;
int g_fDirtyRegion_ClearBackBuffer;
int g_fDirtyRegion_ShowDirtyRegions;
int g_fTranslucent_DrawShape;
int g_fUseDebugClearColorIfNoClear;
int g_fTranslucent_DrawBitmap;

// 0x7FF4E195230, cycled by the dirty region overlay (each 0.7 alpha).
static const D3DCOLORVALUE g_DirtyRegionColors[3] = {
    {0.7f, 0.7f, 0.7f, 0.7f},
    {0.7f, 0.0f, 0.7f, 0.7f},
    {0.7f, 0.7f, 0.0f, 0.7f},
};
static UINT g_DirtyRegionColor;     // 0x7FF4E195310

// A shape with no bounds (MILERR_BADNUMBER's neighbour): a draw treats it as nothing to draw.
static const HRESULT MILERR_NOTHING_TO_DRAW = (HRESULT)0x8898000A;
// An infinite clip cannot be a layer.
static const HRESULT MILERR_LAYER_UNBOUNDED = (HRESULT)0x88982F04;

// comisd/ja, then comisd/jb: NaN gives 0.
static inline double ClampOpacity(double r)
{
    if (r > 1.0)
        return 1.0;
    if (!(r >= 0.0))
        return 0.0;
    return r;
}

static inline bool IsNearZero(float r)
{
    return fabs((double)r) < 0.0000011920929f;
}

struct CDrawingContext::PrimitiveBatch
{
    static const UINT c_cMaxVertices = 2048;
    static const UINT c_cMaxIndices = 6144;

    MilVertexXYZDUV2 rgVertices[c_cMaxVertices];
    UINT rgIndices[c_cMaxIndices];
    UINT cVertices;
    UINT cIndices;
    CMilRectF rcTexture;

    IMILBitmapSource *pBitmap;
    bool fMask;
    bool fOpaque;
    MilBitmapSampling sampling;
    MilCompositingMode::Enum compositingMode;
};

static inline float ClampUnit(float v)
{
    return v > 0.0f ? (v < 1.0f ? v : 1.0f) : 0.0f;
}

// Premultiplied sRGB colour packed in D3D10 vertex buffer R8G8B8A8_UNORM channel order (R in low byte, A in high).
static inline DWORD PackPremultipliedSRGBToRGBA8(float r, float g, float b, float a)
{
    const float ca = ClampUnit(a);
    const UINT cr = static_cast<UINT>(ClampUnit(r) * ca * 255.0f + 0.5f);
    const UINT cg = static_cast<UINT>(ClampUnit(g) * ca * 255.0f + 0.5f);
    const UINT cb = static_cast<UINT>(ClampUnit(b) * ca * 255.0f + 0.5f);
    const UINT ua = static_cast<UINT>(ca * 255.0f + 0.5f);
    return cr | (cg << 8) | (cb << 16) | (ua << 24);
}

static inline DWORD SwapRedBlue8(DWORD dwBGRA)
{
    return (dwBGRA & 0xFF00FF00u) | ((dwBGRA >> 16) & 0xFFu) | ((dwBGRA & 0xFFu) << 16);
}

static inline DWORD ScaleRGBA8ByCoverage(DWORD dwColorRGBA, DWORD dwVertexDiffuse)
{
    if (dwVertexDiffuse == 0)
        return 0;
    if (dwVertexDiffuse == 0xFFFFFFFFu)
        return dwColorRGBA;
    const UINT cov = dwVertexDiffuse >> 24;
    const UINT r = ((dwColorRGBA & 0xFFu) * cov + 127u) / 255u;
    const UINT g = (((dwColorRGBA >> 8) & 0xFFu) * cov + 127u) / 255u;
    const UINT b = (((dwColorRGBA >> 16) & 0xFFu) * cov + 127u) / 255u;
    const UINT a = (((dwColorRGBA >> 24) & 0xFFu) * cov + 127u) / 255u;
    return r | (g << 8) | (b << 16) | (a << 24);
}

// 0x7FF4E0E4F30 CDrawingContext::CDrawingContext
CDrawingContext::CDrawingContext(CComposition *pComposition)
    : m_pComposition(pComposition), m_contextState(0)
{
    m_pComposition = pComposition;
    pComposition->GetFactory()->AddRef();
    m_pFactory = pComposition->GetFactory();

    m_renderOptions.matSource.SetToIdentity();
    m_renderOptions.fFlags &= ~1u;
    m_renderOptions.compositingMode = (MilCompositingMode::Enum)0;
    m_renderOptions.fPrefilterEnable = true;
    m_renderOptions.rPrefilterThreshold = 1.4f;
    m_renderOptions.interpolationMode = MilBitmapInterpolationMode::Linear;

    m_pRenderTarget = nullptr;
    m_dwTargetType = 0;
    m_pNullBrush = nullptr;
    m_pWalker = nullptr;
    m_pContentBounder = nullptr;
    m_pPreCompute = nullptr;
    m_pOcclusion = nullptr;
    m_order = 0;
    m_flags = 0;
    m_flags2 = 0;
    m_rContentOpacity = 1.0f;       // PORT10: OpenDWM (D4)
    m_fFacing = true;
    m_prcRedrawRegionDirty = nullptr;   // PORT10: OpenDWM (D7b)
    m_backdropBase = 0;                 // PORT10: OpenDWM (docs/accent-plan.md §10)
    m_pPrimitiveBatch = nullptr;        // PORT10: OpenDWM primitive batching
    m_pMaskAlphaSplatEffects = nullptr;
    m_pOpaqueAlphaOneEffects = nullptr;
    m_pContentVisual = nullptr;         // PORT10: OpenDWM (docs/Lighting.md)

    m_matBase.SetToIdentity();
    m_pComposition->AddRef();

    m_brushContext.Init2D(pComposition);
    m_brushContext3D.Init3D(pComposition);

    m_flags |= 3;
    m_pBitmapBrush = nullptr;
    m_cOutRects = 0;
    m_rInflate = 0.0f;
    for (UINT i = 0; i < 8; i++)
    {
        m_rgOutRects[i].left = m_rgOutRects[i].top = m_rgOutRects[i].right = m_rgOutRects[i].bottom = 0.0f;
    }
    m_flags &= 0x7B;
    m_flags2 |= 1;
}

// 0x7FF4E0E51F4 CDrawingContext::~CDrawingContext
CDrawingContext::~CDrawingContext()
{
    Uninitialize();
    if (m_pComposition)
    {
        m_pComposition->Release();
        m_pComposition = nullptr;
    }
    if (m_pBitmapBrush)
    {
        m_pBitmapBrush->Release();
        m_pBitmapBrush = nullptr;
    }
    if (m_pPreCompute)
        delete m_pPreCompute;
    if (m_pOcclusion)
        delete m_pOcclusion;
    if (m_pMaskAlphaSplatEffects)
    {
        m_pMaskAlphaSplatEffects->Release();
        m_pMaskAlphaSplatEffects = nullptr;
    }
    if (m_pOpaqueAlphaOneEffects)
    {
        m_pOpaqueAlphaOneEffects->Release();
        m_pOpaqueAlphaOneEffects = nullptr;
    }
    if (m_pPrimitiveBatch)
    {
        ResetPrimitiveBatch();
        WPF::g_pProcessHeap->Free(m_pPrimitiveBatch);
        m_pPrimitiveBatch = nullptr;
    }
    if (m_pFactory)
        m_pFactory->Release();
}

// 0x7FF4E0E4E98 CDrawingContext::Create
HRESULT CDrawingContext::Create(CComposition *pComposition, CDrawingContext **ppContext)
{
    void *pv = WPF::g_pProcessHeap->AllocClear(sizeof(CDrawingContext));
    CDrawingContext *pContext = pv ? new (pv) CDrawingContext(pComposition) : nullptr;
    if (!pContext)
    {
        DoStackCapture(E_OUTOFMEMORY, 402);
        return E_OUTOFMEMORY;
    }

    pContext->AddRef();
    HRESULT hr = pContext->Initialize();
    if (FAILED(hr))
    {
        DoStackCapture(hr, 406);
        pContext->Release();
    }
    else
    {
        *ppContext = pContext;
    }
    return hr;
}

// 0x7FF4E0E4D98 CDrawingContext::Initialize
HRESULT CDrawingContext::Initialize()
{
    HRESULT hr = CBrushRealizer::CreateNullBrush(&m_pNullBrush);
    UINT line = 128;
    if (SUCCEEDED(hr))
    {
        void *pv = WPF::g_pProcessHeap->Alloc(sizeof(CGraphIterator));
        m_pWalker = pv ? new (pv) CGraphIterator(CGraphWalker::DirectionEncrypt) : nullptr;
        if (!m_pWalker)
        {
            hr = E_OUTOFMEMORY;
            line = 133;
        }
        else
        {
            hr = CContentBounder::Create(m_pComposition, &m_pContentBounder);
            if (SUCCEEDED(hr))
            {
                m_flags &= ~0x10;
                m_brushContext.pContentBounder = m_pContentBounder;
                m_brushContext3D.pContentBounder = m_pContentBounder;
                return hr;
            }
            line = 136;
        }
    }

    DoStackCapture(hr, line);
    if (m_pNullBrush)
    {
        m_pNullBrush->Release();
        m_pNullBrush = nullptr;
    }
    if (m_pRenderTarget)
    {
        m_pRenderTarget->Release();
        m_pRenderTarget = nullptr;
    }
    if (m_pWalker)
    {
        m_pWalker->~CGraphIterator();
        WPF::g_pProcessHeap->Free(m_pWalker);
        m_pWalker = nullptr;
    }
    if (m_pContentBounder)
        delete m_pContentBounder;
    m_pContentBounder = nullptr;
    m_brushContext.pContentBounder = nullptr;
    m_brushContext3D.pContentBounder = nullptr;
    return hr;
}

// 0x7FF4E0E5300 CDrawingContext::Uninitialize
void CDrawingContext::Uninitialize()
{
    ResetPrimitiveBatch();
    ReleaseLayers();
    if (m_pNullBrush)
    {
        m_pNullBrush->Release();
        m_pNullBrush = nullptr;
    }
    if (m_pRenderTarget)
    {
        m_pRenderTarget->Release();
        m_pRenderTarget = nullptr;
    }
    if (m_pWalker)
    {
        m_pWalker->~CGraphIterator();
        WPF::g_pProcessHeap->Free(m_pWalker);
    }
    m_pWalker = nullptr;
    if (m_pContentBounder)
        delete m_pContentBounder;
    m_pContentBounder = nullptr;
}

// 0x7FF4E149B40 CDrawingContext::IsOfType
bool CDrawingContext::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == (MIL_RESOURCE_TYPE)22;
}

// 0x7FF4E0BADB0 CDrawingContext::IsBounding
BOOL CDrawingContext::IsBounding()
{
    return m_dwTargetType & 0x100;
}

// 0x7FF4E0B5A20 CDrawingContext::ReleaseLayers
void CDrawingContext::ReleaseLayers()
{
    while (!m_layers.IsEmpty())
    {
        CLayer layer = {};
        m_layers.Pop(&layer);
        ChangeRenderTarget(layer.pPreviousTarget);
        if (layer.pPreviousTarget)
            layer.pPreviousTarget->Release();
        if (layer.pClip)
            delete layer.pClip;
        delete layer.pUnder;
    }
}

// 0x7FF4E0B62AC CDrawingContext::DbgReadControlFlags
void CDrawingContext::DbgReadControlFlags()
{
    if (g_pMediaControl)
    {
        const int *pData = reinterpret_cast<const int *>(g_pMediaControl->GetDataPtr());
        g_fDirtyRegion_ShowDirtyRegions = pData[0];
        g_fDirtyRegion_ClearBackBuffer = pData[1];
        g_fDirtyRegion_Enabled = pData[2] == 0;
        g_fTranslucent_DrawBitmap = pData[3];
    }
}

// 0x7FF4E0B70AC CDrawingContext::BeginFrame
HRESULT CDrawingContext::BeginFrame(IMILRenderTarget *pTarget, BOOL fAntiAlias, const CBaseMatrix *pRotation)
{
    IRenderTargetInternal *pInternal = nullptr;
    HRESULT hr = pTarget->QueryInterface(IID_IRenderTargetInternal, reinterpret_cast<void **>(&pInternal));
    if (FAILED(hr))
    {
        DoStackCapture(hr, 194);
        goto Done;
    }

    hr = ChangeRenderTarget(pInternal);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 197);
        goto Done;
    }

    m_renderOptions.interpolationMode = MilBitmapInterpolationMode::Linear;
    m_renderOptions.fPrefilterEnable = fAntiAlias == 0;
    m_contextState.m_pRenderOptions = &m_renderOptions;
    memcpy(&m_matBase, &IdentityMatrix, sizeof(m_matBase));
    if (pRotation)
        m_matBase.SetToMultiplyResult(*pRotation, m_matBase);
    if (m_pComposition)
        m_contextState.m_u1A8 = m_pComposition->GetScheduleManager()->m_now;
    m_flags2 &= 0xF3;

Done:
    if (pInternal)
        pInternal->Release();
    return hr;
}

// 0x7FF4E0B7190 CDrawingContext::ChangeRenderTarget
HRESULT CDrawingContext::ChangeRenderTarget(IRenderTargetInternal *pTarget)
{
    FlushPrimitiveBatch();
    m_flags |= 2;
    if (m_pRenderTarget)
        m_pRenderTarget->Release();
    m_pRenderTarget = pTarget;
    if (pTarget)
        pTarget->AddRef();
    m_dwTargetType = m_pRenderTarget->GetType();
    return S_OK;
}

// 0x7FF4E0B71F8 CDrawingContext::EndFrame
void CDrawingContext::EndFrame(bool fKeepTarget)
{
    FlushPrimitiveBatch();
    m_matrixStack.Clear();
    m_matrixStack.Optimize();
    m_clipStack.Clear();
    m_clipStack.m_stack.Optimize();
    m_stateStack.Clear();
    m_stateStack.Optimize();
    ReleaseLayers();
    m_layers.Clear();
    m_layers.Optimize();
    m_renderOptionsStack.Clear();
    m_renderOptionsStack.Optimize();
    m_subgraphStates.Clear();      // PORT10: OpenDWM (D4)
    m_subgraphStates.Optimize();
    m_rContentOpacity = 1.0f;
    m_fFacing = true;
    if (m_pRenderTarget && !fKeepTarget)
        m_pRenderTarget->EndAndIgnoreAllLayers();
}

// 0x7FF4E0C1FF0 CDrawingContext::GetDirtyRegion
const MilRectF *CDrawingContext::GetDirtyRegion()
{
    return m_pPreCompute ? m_pPreCompute->GetDirtyRegion()->GetDirtyRegion() : nullptr;
}

// 0x7FF4E0C1FD0 CDrawingContext::GetDirtyRegionCount
UINT CDrawingContext::GetDirtyRegionCount()
{
    return m_pPreCompute ? m_pPreCompute->GetDirtyRegion()->GetRegionCount() : 0;
}

// 0x7FF4E0C20E4 CDrawingContext::GetOccludedDirtyRegion
CMilRectF CDrawingContext::GetOccludedDirtyRegion(COcclusionContext *pOcclusion, UINT iCluster, bool *pfVisible)
{
    if (m_pPreCompute)
        return m_pPreCompute->GetDirtyRegion()->GetOccludedDirtyRegion(pOcclusion, iCluster, pOcclusion->m_rGlassInflate, pfVisible);
    return CMilRectF(0.0f, 0.0f, 0.0f, 0.0f);
}

// 0x7FF4E0B6DC0 CDrawingContext::PreCompute
HRESULT CDrawingContext::PreCompute(CMilVisual *pRoot, const CBaseMatrix *pBase, const CMilRectF *prcBounds, UINT cDirty,
                                    const MilRectF *prgDirty, float rThreshold)
{
    HRESULT hr = S_OK;
    if (!m_pPreCompute && m_pComposition)
    {
        hr = CPreComputeContext::Create(m_pComposition, &m_pPreCompute);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 4867);
            goto Failed;
        }
    }
    if (!m_pPreCompute)
        return hr;

    hr = m_pPreCompute->PreCompute(pRoot, pBase, prcBounds, cDirty, prgDirty, rThreshold,
                                   MilBitmapInterpolationMode::Linear, 1);
    if (SUCCEEDED(hr))
        return hr;
    DoStackCapture(hr, 4872);

Failed:
    if (m_pPreCompute)
        delete m_pPreCompute;
    m_pPreCompute = nullptr;
    return hr;
}

// 0x7FF4E0B9180 CDrawingContext::CalculateOcclusion
HRESULT CDrawingContext::CalculateOcclusion(CMilVisual *pRoot, const CBaseMatrix *pBase, const CMilRectF *prcBounds, float rInflate)
{
    HRESULT hr = S_OK;
    UINT line = 4909;
    if (!m_pOcclusion)
        hr = COcclusionContext::Create(&m_pOcclusion);
    if (SUCCEEDED(hr))
    {
        hr = m_pOcclusion->Compute(pRoot, pBase, prcBounds, rInflate);
        if (SUCCEEDED(hr))
            return hr;
        line = 4914;
    }

    DoStackCapture(hr, line);
    if (m_pOcclusion)
        delete m_pOcclusion;
    m_pOcclusion = nullptr;
    return hr;
}

// An event pair around one draw call of a real render pass. The original skips the _Stop on a few failure paths; here it always comes.
class DrawEventScope
{
public:
    DrawEventScope(CDrawingContext *pContext, UINT type) : m_pContext(pContext), m_type(type)
    {
        if (m_type != 1)
            m_pContext->FlushPrimitiveBatch();
        if (!m_pContext->IsBounding())
            ETW_EVENT(Template_qq, EVTDESC_ETWGUID_DRAWEVENT_Start, m_type, m_pContext->m_order);
    }
    ~DrawEventScope()
    {
        if (!m_pContext->IsBounding())
            ETW_EVENT(Template_qq, EVTDESC_ETWGUID_DRAWEVENT_Stop, m_type, m_pContext->m_order);
    }

private:
    CDrawingContext *m_pContext;
    UINT m_type;
};

// 0x7FF4E0B6800 CDrawingContext::Render
// fDirty asks for the previous frame's rectangles to be copied forward even with nothing else to draw.
HRESULT CDrawingContext::Render(CMilVisual *pRoot, IMILRenderTarget *pTarget, const D3DCOLORVALUE *pClearColor,
                                const CMilRectF &rcBounds, bool fFullRender, UINT cInvalid, const MilRectF *prgInvalid,
                                int *pfPresentAll, BOOL fUnused, bool fDirty, bool fOcclusion, DWORD dwCreateFlags,
                                const CMilRectF *prcAccumulated, DynArray<MilRectF> *prgAccumulated)
{
    UNREFERENCED_PARAMETER(fUnused);
    HRESULT hr = S_OK;
    UINT line;

    DbgReadControlFlags();
    m_flags &= ~4;
    m_flags2 &= ~2;
    m_cOutRects = 0;
    m_flags |= fOcclusion ? 4 : 0;
    m_rcRender = rcBounds;

    if (!pRoot)
        return hr;

    if (!m_pNullBrush)
    {
        hr = Initialize();
        if (FAILED(hr))
        {
            line = 5313;
            goto Failed;
        }
    }

    if (g_fDirtyRegion_ClearBackBuffer)
    {
        hr = pTarget->Clear(pClearColor, nullptr);
        if (FAILED(hr))
        {
            line = 5318;
            goto Failed;
        }
    }

    ETW_EVENT(Template_x, EVTDESC_MILEVENT_MEDIA_UCE_PRECOMPUTEEVENT_Start, reinterpret_cast<UINT64>(this));
    hr = PreCompute(pRoot, &m_matBase, &rcBounds, cInvalid, prgInvalid, 50000.0f);
    if (FAILED(hr))
    {
        line = 5335;
        goto Failed;
    }
    ETW_EVENT(Template_x, EVTDESC_MILEVENT_MEDIA_UCE_PRECOMPUTEEVENT_Stop, reinterpret_cast<UINT64>(this));
    ETW_EVENT(Template_xqq, EVTDESC_MILEVENT_MEDIA_UCE_RENDEREVENT_Start, reinterpret_cast<UINT64>(this), fFullRender, GetDirtyRegion() ? GetDirtyRegionCount() : 0);

    if (fFullRender || !g_fDirtyRegion_Enabled)
    {
        if (rcBounds.left < rcBounds.right && rcBounds.top < rcBounds.bottom)
        {
            float rInflate = 0.0f;
            if ((pRoot->m_dirtyFlags & 0x40) || (pRoot->m_dirtyFlags & 0x20))
                rInflate = (float)(int)ceilf(6.8999996f);
            if ((m_flags & 4) && g_fDirtyRegion_Enabled)
            {
                hr = CalculateOcclusion(pRoot, &m_matBase, &rcBounds, rInflate);
                if (FAILED(hr))
                {
                    line = 5561;
                    goto Failed;
                }
            }

            m_prcRedrawRegionDirty = &rcBounds;     // PORT10: OpenDWM's redraw regions (D7b)
            hr = DrawVisualTree(pRoot, pClearColor, &rcBounds, 0.0f, false);
            m_prcRedrawRegionDirty = nullptr;
            if (FAILED(hr))
            {
                line = 5568;
                goto Failed;
            }
            m_cOutRects = 1;
            m_rgOutRects[0] = rcBounds;
        }
    }
    else
    {
        const MilRectF *prgDirty = GetDirtyRegion();
        if (prgDirty)
        {
            UINT cDirty = GetDirtyRegionCount();

            // Too much of the target to copy forward: forget the list and copy everything once.
            if (cDirty && prgAccumulated && prcAccumulated)
            {
                bool fReset = false;
                if (cDirty != prgAccumulated->GetCount())
                {
                    fReset = true;
                }
                else
                {
                    float rTotal = (prcAccumulated->bottom - prcAccumulated->top) * (prcAccumulated->right - prcAccumulated->left);
                    float rSum = 0.0f;
                    for (UINT i = 0; i < prgAccumulated->GetCount(); i++)
                    {
                        const MilRectF &rc = (*prgAccumulated)[i];
                        rSum = rSum + (rc.right - rc.left) * (rc.bottom - rc.top);
                    }
                    if (rSum > rTotal * 0.40000001f)
                        fReset = true;
                }

                if (fReset)
                {
                    bool fRatio = cDirty == prgAccumulated->GetCount();
                    prgAccumulated->Reset();
                    hr = prgAccumulated->Add(*prcAccumulated);
                    if (fRatio && FAILED(hr))
                    {
                        line = 5371;
                        goto Failed;
                    }
                    hr = S_OK;
                }
            }

            for (UINT i = 0; i < cDirty; i++)
            {
                CMilRectF rcDirty(prgDirty[i]);
                if (!rcDirty.Intersect(rcBounds))
                {
                    ETW_EVENT(Template_xffff, EVTDESC_MILEVENT_MEDIA_UCE_RENDEREVENT, reinterpret_cast<UINT64>(this), 0.0f, 0.0f, 0.0f, 0.0f);
                    continue;
                }
                ETW_EVENT(Template_xffff, EVTDESC_MILEVENT_MEDIA_UCE_RENDEREVENT, reinterpret_cast<UINT64>(this), rcDirty.left, rcDirty.top, rcDirty.right, rcDirty.bottom);

                float rInflate = 0.0f;
                if ((pRoot->m_dirtyFlags & 0x40) || (pRoot->m_dirtyFlags & 0x20))
                    rInflate = (float)(int)ceilf(6.8999996f);

                if (m_flags & 4)
                {
                    ETW_EVENT(Template_xq, EVTDESC_ETWGUID_OCCLUSIONEVENT_Start, reinterpret_cast<UINT64>(this), i);
                    bool fInflate = false;
                    CMilRectF rcOcclusion = rcDirty;
                    rcOcclusion.left = rcDirty.left - rInflate * 2.0f;
                    rcOcclusion.top = rcOcclusion.top + (0.0f - rInflate * 2.0f);
                    rcOcclusion.right = rcOcclusion.right + rInflate * 2.0f;
                    rcOcclusion.bottom = rcOcclusion.bottom + rInflate * 2.0f;
                    hr = CalculateOcclusion(pRoot, &m_matBase, &rcOcclusion, rInflate);
                    if (FAILED(hr))
                    {
                        line = 5424;
                        goto Failed;
                    }

                    CMilRectF rcVisible = GetOccludedDirtyRegion(m_pOcclusion, i, &fInflate);
                    ETW_EVENT(Template_qdffff, EVTDESC_ETWGUID_DIRTYREGIONEVENT, i, 0, rcVisible.left, rcVisible.top, rcVisible.right, rcVisible.bottom);
                    ETW_EVENT(Template_xq, EVTDESC_ETWGUID_OCCLUSIONEVENT_Stop, reinterpret_cast<UINT64>(this), i);
                    if (rcVisible.left < rcVisible.right && rcVisible.top < rcVisible.bottom && rcVisible.Intersect(rcBounds))
                    {
                        if (prgAccumulated && prgAccumulated->GetCount())
                        {
                            hr = CopyFrontToBackBuffer(pTarget, prgAccumulated, &rcVisible, dwCreateFlags);
                            if (FAILED(hr))
                            {
                                line = 5455;
                                goto Failed;
                            }
                        }
                        if (!fInflate)
                            rInflate = 0.0f;
                        m_prcRedrawRegionDirty = &rcVisible;
                        hr = DrawVisualTree(pRoot, pClearColor, &rcVisible, rInflate, false);
                        m_prcRedrawRegionDirty = nullptr;
                        if (FAILED(hr))
                        {
                            line = 5461;
                            goto Failed;
                        }
                        if (g_fDirtyRegion_ShowDirtyRegions)
                        {
                            hr = DrawRectangleOverlay(&rcVisible);
                            if (FAILED(hr))
                            {
                                line = 5466;
                                goto Failed;
                            }
                        }
                        m_rgOutRects[m_cOutRects++] = rcVisible;
                    }
                }
                else
                {
                    bool fInflated = false;
                    if (rInflate > 0.0f)
                    {
                        fInflated = true;
                        float rLeft = rcDirty.left, rTop = rcDirty.top, rRight = rcDirty.right, rBottom = rcDirty.bottom;
                        rcDirty.left = rLeft + (0.0f - rInflate * 2.0f);
                        rcDirty.top = rTop + (0.0f - rInflate * 2.0f);
                        rcDirty.right = rRight + rInflate * 2.0f;
                        rcDirty.bottom = rBottom + rInflate * 2.0f;
                        rcDirty.Intersect(rcBounds);
                    }
                    if (prgAccumulated && prgAccumulated->GetCount())
                    {
                        hr = CopyFrontToBackBuffer(pTarget, prgAccumulated, &rcDirty, dwCreateFlags);
                        if (FAILED(hr))
                        {
                            line = 5496;
                            goto Failed;
                        }
                    }
                    if (!fInflated)
                        rInflate = 0.0f;
                    m_prcRedrawRegionDirty = &rcDirty;
                    hr = DrawVisualTree(pRoot, pClearColor, &rcDirty, rInflate, false);
                    m_prcRedrawRegionDirty = nullptr;
                    if (FAILED(hr))
                    {
                        line = 5502;
                        goto Failed;
                    }
                    if (g_fDirtyRegion_ShowDirtyRegions)
                    {
                        hr = DrawRectangleOverlay(&rcDirty);
                        if (FAILED(hr))
                        {
                            line = 5506;
                            goto Failed;
                        }
                    }
                    m_rgOutRects[m_cOutRects++] = rcDirty;
                }
            }

            if (prgAccumulated && prgAccumulated->GetCount() && (fDirty || (m_flags2 & 2) || m_cOutRects))
            {
                hr = CopyFrontToBackBufferHelper(pTarget, prgAccumulated, dwCreateFlags);
                if (FAILED(hr))
                {
                    line = 5539;
                    goto Failed;
                }
                prgAccumulated->Reset();
            }
        }
    }

    ETW_EVENT(Template_x, EVTDESC_MILEVENT_MEDIA_UCE_RENDEREVENT_Stop, reinterpret_cast<UINT64>(this));
    *pfPresentAll = !(g_fDirtyRegion_Enabled && !g_fDirtyRegion_ClearBackBuffer);
    return hr;

Failed:
    DoStackCapture(hr, line);
    Uninitialize();
    return hr;
}

// 0x7FF4E0C74EC CDrawingContext::UpdateInvalidRegion
// What of the previous rectangle stays invalid outside prcInvalid; all of it when the piece is too small to save work.
void CDrawingContext::UpdateInvalidRegion(const CMilRectF *prcPrevious, const CMilRectF *prcInvalid, CMilRectF *prgOut, UINT *pcOut)
{
    float rRatio = 0.2f;
    UINT cSides = prcInvalid->left > prcPrevious->left ? 1 : 0;
    if (prcInvalid->top > prcPrevious->top)
        ++cSides;
    if (prcPrevious->right > prcInvalid->right)
        ++cSides;
    if (prcPrevious->bottom > prcInvalid->bottom)
        ++cSides;
    if (cSides == 1)
        rRatio = 0.0f;

    if ((prcInvalid->bottom - prcInvalid->top) * (prcInvalid->right - prcInvalid->left)
        <= (prcPrevious->bottom - prcPrevious->top) * (prcPrevious->right - prcPrevious->left) * rRatio)
    {
        prgOut[0] = *prcPrevious;
        *pcOut = 1;
    }
    else
    {
        *pcOut = prcPrevious->CalculateSubtractionRectangles(*prcInvalid, prgOut, 4);
    }
}

// 0x7FF4E0C3794 CDrawingContext::CopyFrontToBackBuffer
// The parts of the previous frame's rectangles outside what is about to be redrawn are copied from the front buffer.
HRESULT CDrawingContext::CopyFrontToBackBuffer(IMILRenderTarget *pTarget, DynArray<MilRectF> *prgRects, const CMilRectF *prc, DWORD dwFlags)
{
    HRESULT hr = S_OK;
    if (!prc || !(prc->left < prc->right) || !(prc->top < prc->bottom) || !(dwFlags & 0x400) || !(dwFlags & 8) || !prgRects
        || g_fDirtyRegion_ClearBackBuffer)
    {
        return hr;
    }

    MilRectF rgInline[10];
    DynArray<MilRectF> rgCopy(rgInline, 10);

    for (int i = (int)prgRects->GetCount() - 1; i >= 0; i--)
    {
        CMilRectF rcPrevious((*prgRects)[i]);
        if (!(rcPrevious.left < rcPrevious.right) || !(rcPrevious.top < rcPrevious.bottom) || !(prc->right > rcPrevious.left)
            || !(rcPrevious.right > prc->left) || !(prc->bottom > rcPrevious.top) || !(rcPrevious.bottom > prc->top))
        {
            continue;
        }

        if (rcPrevious.left < prc->left || rcPrevious.top < prc->top || prc->right < rcPrevious.right
            || prc->bottom < rcPrevious.bottom)
        {
            CMilRectF rcInvalid(rcPrevious);
            rcInvalid.Intersect(*prc);
            CMilRectF rgPieces[4];
            UINT cPieces = 0;
            UpdateInvalidRegion(&rcPrevious, &rcInvalid, rgPieces, &cPieces);
            for (UINT j = 0; j < cPieces; j++)
                rgCopy.Add(rgPieces[j]);
        }
        prgRects->RemoveAt((UINT)i);
    }

    if (rgCopy.GetCount())
    {
        hr = CopyFrontToBackBufferHelper(pTarget, &rgCopy, dwFlags);
        if (FAILED(hr))
            DoStackCapture(hr, 5142);
    }
    return hr;
}

// 0x7FF4E0C6FB8 CDrawingContext::CopyFrontToBackBufferHelper
// Copies in groups of up to four rectangles.
HRESULT CDrawingContext::CopyFrontToBackBufferHelper(IMILRenderTarget *pTarget, DynArray<MilRectF> *prgRects, DWORD dwFlags)
{
    HRESULT hr = S_OK;
    if (!(dwFlags & 0x400) || !(dwFlags & 8) || !prgRects || g_fDirtyRegion_ClearBackBuffer || !pTarget)
        return hr;

    UINT cRects = prgRects->GetCount();
    for (UINT i = 0; i < cRects;)
    {
        MilRectF rgGroup[4];
        UINT cGroup = 0;
        UINT cPixels = 0;
        ETW_EVENT0(EVTDESC_ETWGUID_COPYFRONTTOBACKBUFFEREVENT_Start);
        while (cGroup < 4 && i + cGroup < cRects)
        {
            rgGroup[cGroup] = (*prgRects)[i + cGroup];
            const MilRectF &rc = rgGroup[cGroup];
            cPixels += (int)(rc.bottom - rc.top) * (int)(rc.right - rc.left);
            ETW_EVENT(Template_ffff, EVTDESC_ETWGUID_COPYFRONTTOBACKBUFFEREVENT, rc.left, rc.top, rc.right, rc.bottom);
            ++cGroup;
        }

        hr = static_cast<IMILRenderTargetHWND *>(pTarget)->CopyFrontToBackBuffer(cGroup, rgGroup);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 5213);
            return hr;
        }
        ETW_EVENT(Template_qq, EVTDESC_ETWGUID_COPYFRONTTOBACKBUFFEREVENT_Stop, cGroup, cPixels);
        i += cGroup;
    }
    return hr;
}

// 0x7FF4E0BE990 CDrawingContext::DrawVisualTree
HRESULT CDrawingContext::DrawVisualTree(CMilVisual *pVisual, const D3DCOLORVALUE *pClearColor, const CMilRectF *prcBounds,
                                        float rInflate, bool fKeepInterpolation)
{
    HRESULT hr = S_OK;
    UINT line;
    bool fSavedFlag = (m_flags & 8) != 0;
    CMilRectF rcClip = *prcBounds;
    m_flags = (m_flags & ~8) | (fKeepInterpolation ? 8 : 0);

    if (rInflate > 0.0f)
    {
        // A layer over the inflated rectangle, clipped to the real one: glass can sample what surrounds it.
        CShape shape;
        rcClip.left = rcClip.left + (0.0f - rInflate * 4.0f);
        rcClip.top = rcClip.top + (0.0f - rInflate * 4.0f);
        rcClip.right = rcClip.right + rInflate * 4.0f;
        rcClip.bottom = rcClip.bottom + rInflate * 4.0f;
        hr = shape.AddRect(*prcBounds, nullptr);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 3978);
            goto Done;
        }
        if (!IsBounding())
            ETW_EVENT(Template_qqqq, EVTDESC_ETWGUID_LAYEREVENT_BeginLayer_Start, (int)rcClip.left, (int)rcClip.top, (int)rcClip.right, (int)rcClip.bottom);
        hr = m_pRenderTarget->BeginLayer(rcClip, &shape, nullptr, 1.0f, nullptr, 0);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 3993);
            goto Done;
        }
        if (!IsBounding())
            ETW_EVENT(Template_qqqq, EVTDESC_ETWGUID_LAYEREVENT_BeginLayer_Stop, (int)rcClip.left, (int)rcClip.top, (int)rcClip.right, (int)rcClip.bottom);
    }

    hr = PushTransform(static_cast<const CMILMatrix *>(&m_matBase), true);
    if (FAILED(hr))
    {
        line = 4006;
        goto Failed;
    }
    hr = PushClipRect(rcClip);
    if (FAILED(hr))
    {
        line = 4014;
        goto Failed;
    }

    if (pClearColor)
    {
        CRectF<CoordinateSpace::PageInPixels> rcTop;
        m_clipStack.Top(&rcTop);
        if ((m_flags & 4) && m_pOcclusion)
        {
            CMilRectF rcTarget;
            m_pRenderTarget->GetBounds(&rcTarget);
            rcTarget.Intersect(rcTop);
            if (m_pOcclusion->IsOccluded(&rcTarget, m_pOcclusion->m_order))
                pClearColor = nullptr;
        }

        if (pClearColor && !IsBounding())
            ETW_EVENT(Template_ffff, EVTDESC_ETWGUID_CLEAREVENT_Start, rcTop.left, rcTop.top, rcTop.right, rcTop.bottom);

        CAliasedClip clip;
        clip.m_fUnclipped = FALSE;
        clip.m_rc = rcTop;
        if (!pClearColor && g_fUseDebugClearColorIfNoClear)
        {
            D3DCOLORVALUE debugColor = {1.0f, 0.0f, 0.0f, 1.0f};
            hr = m_pRenderTarget->Clear(&debugColor, &clip);
            if (FAILED(hr))
            {
                line = 4069;
                goto Failed;
            }
        }
        else
        {
            hr = m_pRenderTarget->Clear(pClearColor, &clip);
            if (FAILED(hr))
            {
                line = 4073;
                goto Failed;
            }
            if (pClearColor && !IsBounding())
                ETW_EVENT0(EVTDESC_ETWGUID_CLEAREVENT_Stop);
        }
    }

    m_rInflate = rInflate;
    m_order = 0;
    {
        // PORT10: OpenDWM's heat map (D7b): a walk that fails between a visual's PreSubgraph and PostSubgraph leaves no
        // heat-map colour to the next.
        const UINT cHeatMapColors = m_heatMapColors.GetCount();
        // PORT10: OpenDWM (docs/accent-plan.md §10): a walk has its own window backdrops (a walk into an intermediate
        // inside a window's); a failed one leaves its capture layers to EndFrame, as it leaves its other layers.
        const UINT cBackdropBase = m_backdropBase;
        m_backdropBase = m_backdropStack.GetCount();
        hr = m_pWalker->Walk(pVisual ? static_cast<IGraphNode *>(pVisual) : nullptr,
                             static_cast<IGraphIteratorSink *>(this));
        while (m_backdropStack.GetCount() > m_backdropBase)
            m_backdropStack.Pop();
        m_backdropBase = cBackdropBase;
        while (m_heatMapColors.GetCount() > cHeatMapColors)
            m_heatMapColors.Pop();
    }
    if (FAILED(hr))
    {
        ResetPrimitiveBatch();
        line = 4087;
        goto Failed;
    }

    hr = FlushPrimitiveBatch();
    if (FAILED(hr))
    {
        line = 42540;
        goto Failed;
    }

    PopClip(1);
    PopTransform();
    if (rInflate > 0.0f)
    {
        if (!IsBounding())
            ETW_EVENT0(EVTDESC_ETWGUID_LAYEREVENT_EndLayer_Start);
        hr = m_pRenderTarget->EndLayer();
        if (FAILED(hr))
        {
            line = 4102;
            goto Failed;
        }
        if (!IsBounding())
            ETW_EVENT0(EVTDESC_ETWGUID_LAYEREVENT_EndLayer_Stop);
    }
    goto Done;

Failed:
    DoStackCapture(hr, line);

Done:
    m_flags &= ~8;
    m_flags |= fSavedFlag ? 8 : 0;
    return hr;
}

// 0x7FF4E0BACA0 CDrawingContext::GetCurrentVisual
CMilVisual *CDrawingContext::GetCurrentVisual() const
{
    IGraphNode *pNode = m_pWalker->GetCurrentNode();
    return pNode ? static_cast<CMilVisual *>(pNode) : nullptr;
}

// 0x7FF4E0BACC0 CDrawingContext::HasEffects
// PORT10: or OpenDWM's filter effect (D4, D7d).
BOOL CDrawingContext::HasEffects(CMilVisual *pVisual, float rAlpha)
{
    return (rAlpha < 1.0f && !IsNearZero(rAlpha - 1.0f)) || pVisual->m_pClip || pVisual->m_pColorTransform ||
           pVisual->GetFilterEffect() || LayerEffects::Has(*pVisual);
}

// OpenDWM: 19041's CDrawingContext::GetEffects (0x180083C20) and PushLocalSpaceClipAndAlphaInternal (0x18007F8A0): what
// the parent leaves to each child, times the child's effect opacity, is a layer's unless the child multiplies; the
// visual's own opacity is its content's and its children's. A content that knows no content opacity (Windows 7's) gets
// all of it from the layer.
void CDrawingContext::GetOpacities(const CMilVisual *pVisual, float rOuter, float *prLayer, float *prContent)
{
    const float rOpacity = static_cast<float>(ClampOpacity(pVisual->m_opacity));
    const float rEffect = GetEffectiveAlpha(pVisual) * rOuter;
    *prLayer = rEffect;
    *prContent = rOpacity;
    if (!pVisual->DrawsWithContentOpacity())
    {
        *prLayer = rEffect * rOpacity;
        *prContent = 1.0f;
    }
    else if (pVisual->HasMultiplyOpacity())
    {
        *prLayer = 1.0f;
        *prContent = rEffect * rOpacity;
    }
}

// 0x7FF4E0BECA0 CDrawingContext::GetEffectiveAlpha
// The visual's opacity, unless a render parameter on an ancestor overrides it: type 0 multiplies, type 2 on the visual
// replaces it (for a capture, or on demand of a type 3 parameter).
float CDrawingContext::GetEffectiveAlpha(const CMilVisual *pVisual)
{
    float rAlpha = (float)ClampOpacity(pVisual->GetLayerOpacity());      // PORT10: with OpenDWM's effect group
    MilVisualRenderParameter *pParameter;

    if (!(pVisual->m_visualFlags & MilVisualFlags::HasContextualizedOpacity))
    {
        if (SUCCEEDED(m_pComposition->GetRenderParameterStack(0)->Top(&pParameter)))
            return rAlpha * (float)ClampOpacity(pParameter->value08);
        return rAlpha;
    }

    bool fReplace = false;
    if (FAILED(m_pComposition->GetRenderParameterStack(3)->Top(&pParameter)))
    {
        if (FAILED(m_pComposition->GetRenderParameterStack(1)->Top(&pParameter)))
            return rAlpha;
        if (!pParameter->uValue10)
            return rAlpha;
        if (pVisual->IsRenderForCapture())
            return rAlpha;
        MilVisualRenderParameter *pReplace = pVisual->FindRenderParameter((MilVisualRenderParameterType::Enum)2, nullptr);
        if (!pReplace)
            return rAlpha;
        return (float)ClampOpacity(pReplace->value);
    }

    if (pParameter->uValue20)
    {
        if (pParameter->uValue20 != 1)
            return rAlpha;
        fReplace = true;
    }
    else if (pVisual->IsRenderForCapture())
    {
        fReplace = true;
    }

    if (fReplace)
    {
        MilVisualRenderParameter *pReplace = pVisual->FindRenderParameter((MilVisualRenderParameterType::Enum)2, nullptr);
        return (float)ClampOpacity(pReplace->value);
    }

    if (IsNearZero(rAlpha - 0.0f))
        return 1.0f;
    return rAlpha;
}

// 0x7FF4E0BACEC CDrawingContext::GetBitmapSource
HRESULT CDrawingContext::GetBitmapSource(CMilSlaveResource *pImage, CMilRectF *prcBounds, IMILBitmapSource **ppBitmap)
{
    HRESULT hr = S_OK;
    *ppBitmap = nullptr;
    if (pImage)
    {
        if (!pImage->IsOfType(TYPE_IMAGESOURCE))
        {
            hr = E_INVALIDARG;
        }
        else
        {
            CMilImageSource *pSource = static_cast<CMilImageSource *>(pImage);
            hr = pSource->GetBitmapSource(ppBitmap);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 4758);
                return hr;
            }
            if (*ppBitmap)
            {
                hr = pSource->GetBounds(nullptr, prcBounds);
                if (FAILED(hr))
                {
                    DoStackCapture(hr, 4761);
                    return hr;
                }
            }
        }
        if (*ppBitmap)
            return hr;
    }
    memset(prcBounds, 0, sizeof(*prcBounds));
    return hr;
}

// 0x7FF4E0BC0E8 CDrawingContext::PreSubgraph
HRESULT CDrawingContext::PreSubgraph(int *pfVisitChildren)
{
    HRESULT hr = S_OK;
    UINT line;
    CMilVisual *pVisual = GetCurrentVisual();

    pVisual->m_fInSubgraph = 1;
    m_flags2 = (m_flags2 & ~4) | ((pVisual->m_visualFlags << 1) & 4);
    *pfVisitChildren = 1;
    pVisual->m_dirtyFlags &= ~8;

    for (UINT i = 0; i < pVisual->m_renderParameters.GetCount(); i++)
    {
        MilVisualRenderParameter *pParameter = &pVisual->m_renderParameters[i];
        hr = m_pComposition->GetRenderParameterStack(pParameter->type)->Push(pParameter);
        if (FAILED(hr))
        {
            line = 4412;
            goto Failed;
        }
    }

    // PORT10: OpenDWM's heat map (D7b; 10240's PreSubgraph 0x180034000 pushes it the same way): the primitive groups
    // below draw in the visual's colour (GetHeatMapColor).
    if (pVisual->m_options & MilVisualOptions::HeatMap)
    {
        hr = m_heatMapColors.Push(pVisual->m_heatMapColor);
        if (FAILED(hr))
        {
            line = 41903;
            goto Failed;
        }
    }

    {
        // PORT10: OpenDWM's visuals leave part of their opacity to their contents rather than to a layer.
        const SubgraphState state = {m_rContentOpacity, m_fFacing};
        hr = m_subgraphStates.Push(state);
        if (FAILED(hr))
        {
            line = 41241;
            goto Failed;
        }
        float rLayerAlpha;
        GetOpacities(pVisual, state.rContentOpacity, &rLayerAlpha, &m_rContentOpacity);
        float rAlpha = rLayerAlpha * m_rContentOpacity;
        DWORD renderOptions = pVisual->m_renderOptions;
        if (renderOptions & 0x7F)
        {
            MilRenderOptions options;
            options.fields = renderOptions & 0x7F;
            options.edgeMode = (renderOptions >> 7) & 3;
            options.compositingMode = (MilCompositingMode::Enum)((WORD)renderOptions >> 12);
            options.interpolationMode = (MilBitmapInterpolationMode::Enum)((renderOptions >> 9) & 7);
            hr = PushRenderOptions(&options);
            if (FAILED(hr))
            {
                line = 4432;
                goto Failed;
            }
        }

        CMilRectF rcLocal = pVisual->m_rcBounds;
        CMilRectF rcWorld, rcOccluderTest;
        GetClippedWorldSpaceBounds(&rcLocal, &rcWorld, &rcOccluderTest);

        bool fCull = false;
        if ((rcWorld.left >= rcWorld.right || rcWorld.top >= rcWorld.bottom) && g_fDirtyRegion_Enabled)
        {
            fCull = true;
        }
        else if ((m_flags & 4) && g_fDirtyRegion_Enabled && m_pOcclusion)
        {
            if (pVisual->m_z != (int)0x80000000)
                m_order = pVisual->m_z;
            if (m_pOcclusion->IsOccluded(&rcOccluderTest, m_order))
                fCull = true;
        }

        if (fCull || IsNearZero(rAlpha - 0.0f))
        {
            pVisual->m_dirtyFlags |= 8;
            *pfVisitChildren = 0;
        }
        else
        {
            // PORT10: OpenDWM (docs/accent-plan.md §10): capture the backdrop for descendant window-backdrop brushes
            // (19041's host backdrop brush). A visual with VISUAL_SETWINDOWBACKGROUNDTREATMENT (0x1B3) rescopes the
            // backdrop for its subtree (e.g. XAML popups capture the window's content drawn before them); otherwise the
            // outermost TYPE_WINDOWNODE captures what lies behind the top-level window.
            if (pVisual->m_backdropFlags && !IsBounding())
            {
                const bool fTreated = pVisual->HasWindowBackgroundTreatment();
                const bool fWindowNode =
                    m_backdropStack.GetCount() == m_backdropBase && pVisual->IsOfType(TYPE_WINDOWNODE);
                if (fTreated || fWindowNode)
                {
                    const bool fCapture = !fTreated || pVisual->m_pBackgroundTreatment->HasBackdropBlur();
                    if (fCapture)
                    {
                        hr = FlushPrimitiveBatch();
                        if (FAILED(hr))
                        {
                            line = 42541;
                            goto Failed;
                        }
                        hr = m_pRenderTarget->BeginLayer(rcWorld, nullptr, nullptr, 1.0f, nullptr,
                                                         c_uWindowBackdropLayer);
                        if (FAILED(hr))
                        {
                            line = 41905;
                            goto Failed;
                        }
                    }
                    const BackdropScope scope = {pVisual, fCapture};
                    hr = m_backdropStack.Push(scope);
                    if (FAILED(hr))
                    {
                        if (fCapture)
                            m_pRenderTarget->EndLayer();
                        line = 44625;
                        goto Failed;
                    }
                }
            }

            BOOL fEffects = HasEffects(pVisual, rLayerAlpha);
            if (fEffects)
            {
                hr = PushClipRect(rcWorld);
                if (FAILED(hr))
                {
                    line = 4515;
                    goto Failed;
                }
            }

            // PORT10: OpenDWM's transform parent (D5c): the visual in its transform parent's space (CMilVisual.h).
            {
                CMILMatrix matCorrection;
                if (pVisual->GetTransformParentCorrection(m_pWalker, &matCorrection))
                {
                    hr = PushTransform(&matCorrection, true);
                    if (FAILED(hr))
                    {
                        line = 41752;
                        goto Failed;
                    }
                }
            }

            // PORT10: OpenDWM's offset with a z and 3D transform are pushed projectively (CMilVisual.h).
            if (pVisual->HasOffset())
            {
                if (pVisual->m_layout.offsetZ != 0.0f)
                {
                    CMILMatrix matOffset;
                    pVisual->GetOffset3D(&matOffset);
                    hr = PushTransform3D(&matOffset);
                }
                else
                {
                    float offsetX, offsetY;     // PORT10: pixel snapping (OpenDWM D7b)
                    pVisual->GetWalkOffset(&offsetX, &offsetY);
                    hr = PushOffset(offsetX, offsetY);
                }
                if (FAILED(hr))
                {
                    line = 4525;
                    goto Failed;
                }
            }

            // PORT10: OpenDWM's 3D transforms (CMilVisual.h): the visual's own, its clip (PushEffects), then its effect's.
            if (pVisual->m_pTransform3D)
            {
                CMILMatrix matTransform;
                hr = pVisual->GetOwnTransform3D(&matTransform);
                if (FAILED(hr))
                {
                    line = 4531;
                    goto Failed;
                }
                hr = PushTransform3D(&matTransform);
                if (FAILED(hr))
                {
                    line = 4532;
                    goto Failed;
                }
            }
            else if (CMilTransformDuce *pTransform = pVisual->m_pTransform)
            {
                const CMILMatrix *pMatrix;
                hr = pTransform->GetMatrix(&pMatrix);
                if (FAILED(hr))
                {
                    line = 4531;
                    goto Failed;
                }
                hr = PushTransform(pMatrix, true);
                if (FAILED(hr))
                {
                    line = 4532;
                    goto Failed;
                }
            }

            if (fEffects)
            {
                pVisual->PrepareClipForLayout();
                double rOpacity = rLayerAlpha;
                hr = PushEffects(rOpacity, pVisual->m_pClip, nullptr, pVisual->m_pColorTransform,
                                 pVisual->GetFilterEffect(), LayerEffects::Has(*pVisual) ? pVisual : nullptr);
                if (FAILED(hr))
                {
                    line = 4541;
                    goto Failed;
                }
            }

            if (pVisual->GetEffectTransform())
            {
                CMILMatrix matEffect;
                hr = pVisual->GetEffectTransform3D(&matEffect);
                if (SUCCEEDED(hr))
                    hr = PushTransform3D(&matEffect);
                if (FAILED(hr))
                {
                    line = 41753;
                    goto Failed;
                }
            }

            // PORT10: OpenDWM (docs/dcomp-plan.md D4): a hidden back face shows no content (its children decide for
            // themselves); a plane seen in perspective has its content projected.
            const bool fHidden =
                pVisual->m_modes.effectiveBackfaceVisibility == MilVisualBackfaceVisibility::Hidden && IsBackface();
            if (pVisual->IsFacingReference() && IsBackface())
                m_fFacing = !m_fFacing;
            if (fHidden)
                hr = S_OK;
            else if (IsTopProjective() && !IsBounding())
                hr = RenderProjectedContent(pVisual);
            else
                hr = pVisual->RenderContent(this);
            if (FAILED(hr))
            {
                line = 4547;
                goto Failed;
            }
        }
    }
    goto Done;

Failed:
    DoStackCapture(hr, line);

Done:
    pVisual->m_fInSubgraph = 0;
    return hr;
}

// 0x7FF4E0BC8A8 CDrawingContext::PostSubgraph
HRESULT CDrawingContext::PostSubgraph()
{
    HRESULT hr = S_OK;
    CMilVisual *pVisual = GetCurrentVisual();
    m_flags2 = (m_flags2 & ~4) | ((pVisual->m_visualFlags << 1) & 4);

    if (!(pVisual->m_dirtyFlags & 8))
    {
        float rLayerAlpha, rContentOpacity;         // PORT10: OpenDWM's (PreSubgraph)
        GetOpacities(pVisual, m_subgraphStates.GetTopByReference()->rContentOpacity, &rLayerAlpha, &rContentOpacity);
        BOOL fEffects = HasEffects(pVisual, rLayerAlpha);
        hr = ProjectedShadow::Draw(this, *pVisual, ProjectedShadow::AboveChildren);     // PORT10: OpenDWM's
        if (FAILED(hr))
        {
            DoStackCapture(hr, 44913);
            return hr;
        }
        if (pVisual->GetEffectTransform())          // PORT10: OpenDWM's effect transform, inside the clip
            PopTransform();
        if (fEffects)
        {
            hr = PopEffects();
            if (FAILED(hr))
            {
                DoStackCapture(hr, 4592);
                return hr;
            }
        }
        if (pVisual->m_pTransform || pVisual->m_pTransform3D)  // PORT10: OpenDWM's 3D transform
            PopTransform();
        if (pVisual->HasOffset())                   // PORT10: OpenDWM's z offset
            PopTransform();
        CMILMatrix matCorrection;                   // PORT10: OpenDWM's transform parent (D5c)
        if (pVisual->GetTransformParentCorrection(m_pWalker, &matCorrection))
            PopTransform();
        if (fEffects)
            PopClip(1);
    }

    // PORT10: OpenDWM (docs/accent-plan.md §10): the visual's backdrop scope goes with it.
    if (m_backdropStack.GetCount() > m_backdropBase && m_backdropStack.GetTopByReference()->pVisual == pVisual)
    {
        BackdropScope scope = {};
        m_backdropStack.Pop(&scope);
        if (scope.fCaptured)
        {
            hr = FlushPrimitiveBatch();
            if (FAILED(hr))
            {
                DoStackCapture(hr, 42542);
                return hr;
            }
            hr = m_pRenderTarget->EndLayer();
            if (FAILED(hr))
            {
                DoStackCapture(hr, 41906);
                return hr;
            }
        }
    }

    for (UINT i = 0; i < pVisual->m_renderParameters.GetCount(); i++)
    {
        if (!m_pComposition->GetRenderParameterStack(pVisual->m_renderParameters[i].type)->Pop())
        {
            hr = E_FAIL;
            DoStackCapture(hr, 4621);
            return hr;
        }
    }

    if (pVisual->m_options & MilVisualOptions::HeatMap)  // PORT10: OpenDWM's heat map (D7b)
        m_heatMapColors.Pop();

    if (pVisual->m_renderOptions & 0x7F)
        PopRenderOptions();
    SubgraphState state;                            // PORT10: OpenDWM's
    if (m_subgraphStates.Pop(&state))
    {
        m_rContentOpacity = state.rContentOpacity;
        m_fFacing = state.fFacing;
    }

    // PORT10: OpenDWM's redraw regions (D7b), over the visual in its parent's state, as 10240's PostSubgraph draws them.
    if ((pVisual->m_options & MilVisualOptions::RedrawRegions) && m_prcRedrawRegionDirty)
    {
        hr = DrawRedrawRegion(pVisual);
        if (FAILED(hr))
            DoStackCapture(hr, 41904);
    }
    return hr;
}

// 0x7FF4E0BDAB4 CDrawingContext::PushRenderOptions
HRESULT CDrawingContext::PushRenderOptions(const MilRenderOptions *pOptions)
{
    HRESULT hr = m_stateStack.Push(StackState_RenderOptions);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 3741);
        return hr;
    }

    RenderOptionsRecord record = {};
    record.fPrefilterEnable = m_renderOptions.fPrefilterEnable;
    record.interpolationMode = m_renderOptions.interpolationMode;
    record.compositingMode = m_renderOptions.compositingMode;
    record.fFlag20 = (m_flags & 0x20) != 0;
    record.fFlag80 = m_flags >> 7;
    record.fFlag40 = (m_flags & 0x40) != 0;
    record.fClearType = m_flags2 & 1;
    hr = m_renderOptionsStack.Push(record);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 3756);
        m_stateStack.Pop();
        return hr;
    }

    BYTE fields = (BYTE)pOptions->fields;
    if ((fields & 1) && pOptions->edgeMode)
        m_renderOptions.fPrefilterEnable = pOptions->edgeMode != 1;
    if ((fields & 0x10) && !(m_flags & 8) && m_renderOptions.interpolationMode != 6)
        m_renderOptions.interpolationMode = pOptions->interpolationMode;
    if (fields & 0x20)
        m_renderOptions.compositingMode = pOptions->compositingMode;
    if (fields & 2)
        m_flags |= 0x20;
    if (fields & 0x40)
        m_flags |= 0x40;
    if (fields & 4)
        m_flags |= 0x80;
    if (fields & 8)
        m_flags2 &= ~1;
    return hr;
}

// 0x7FF4E0BC998 CDrawingContext::PopRenderOptions
void CDrawingContext::PopRenderOptions()
{
    StackStateType type;
    RenderOptionsRecord record;
    m_stateStack.Pop(&type);
    m_renderOptionsStack.Pop(&record);
    m_flags &= 0x1F;
    m_flags2 &= ~1;
    m_renderOptions.interpolationMode = (MilBitmapInterpolationMode::Enum)record.interpolationMode;
    m_renderOptions.compositingMode = (MilCompositingMode::Enum)record.compositingMode;
    m_renderOptions.fPrefilterEnable = record.fPrefilterEnable != 0;
    m_flags |= 32 * ((record.fFlag20 & 1) | (2 * ((record.fFlag40 & 1) | (2 * record.fFlag80))));
    m_flags2 |= record.fClearType & 1;
}

// 0x7FF4E0BDCC0 CDrawingContext::ApplyRenderState
void CDrawingContext::ApplyRenderState()
{
    if (m_flags & 1)
    {
        m_matrixStack.Top(&m_contextState.m_worldToDevice);
        m_flags &= ~1;
    }
    if (m_flags & 2)
    {
        CRectF<CoordinateSpace::PageInPixels> rcTop;
        m_clipStack.Top(&rcTop);
        CAliasedClip clip;
        clip.m_fUnclipped = FALSE;
        clip.m_rc = rcTop;
        memcpy(&m_contextState.m_aliasedClip, &clip, sizeof(clip));
        m_flags &= ~2;
    }
}

// 0x7FF4E0BE334 CDrawingContext::IsOccluded
bool CDrawingContext::IsOccluded(CMilRectF *prc, int order)
{
    if (!(m_flags & 4) || !m_pOcclusion)
        return false;
    CMilRectF rcLocal = *prc;
    CMilRectF rcWorld, rcOccluderTest;
    GetClippedWorldSpaceBounds(&rcLocal, &rcWorld, &rcOccluderTest);
    return m_pOcclusion->IsOccluded(&rcOccluderTest, order);
}

// 0x7FF4E0BE4A0 CDrawingContext::GetClipBoundsWorld
void CDrawingContext::GetClipBoundsWorld(CMilRectF *prc)
{
    static_cast<CBaseClipStack &>(m_clipStack).Top(prc);
}

// 0x7FF4E0BE3C0 CDrawingContext::GetClippedWorldSpaceBounds
// With occlusion on, the rectangle tested against the occluders is inflated by the blur margin first.
bool CDrawingContext::GetClippedWorldSpaceBounds(const CMilRectF *prcLocal, CMilRectF *prcWorld, CMilRectF *prcOccluderTest)
{
    CBaseMatrix matTop;
    m_matrixStack.Top(&matTop);
    if (Matrix3D::IsProjective(matTop))     // PORT10: OpenDWM's perspective
        Matrix3D::TransformBounds(matTop, *prcLocal, prcWorld);
    else
        matTop.Transform2DBoundsConservative(*prcLocal, *prcWorld);

    CMilRectF rcClip;
    if (m_flags & 4)
    {
        *prcOccluderTest = *prcWorld;
        if (m_rInflate > 0.0f && prcOccluderTest->left < prcOccluderTest->right && prcOccluderTest->top < prcOccluderTest->bottom)
        {
            prcOccluderTest->left = prcOccluderTest->left - m_rInflate;
            prcOccluderTest->top = prcOccluderTest->top - m_rInflate;
            prcOccluderTest->right = prcOccluderTest->right + m_rInflate;
            prcOccluderTest->bottom = prcOccluderTest->bottom + m_rInflate;
        }
        GetClipBoundsWorld(&rcClip);
        rcClip.Intersect(*prcOccluderTest);
        *prcOccluderTest = rcClip;
    }

    GetClipBoundsWorld(&rcClip);
    bool fNonEmpty = rcClip.Intersect(*prcWorld);
    *prcWorld = rcClip;
    if (!(m_flags & 4))
        *prcOccluderTest = rcClip;
    return fNonEmpty;
}

static inline bool RectEqualF(const CMilRectF &a, const CMilRectF &b)
{
    return a.left == b.left && a.top == b.top && a.right == b.right && a.bottom == b.bottom;
}

static inline bool IsNearIntegerF(float v)
{
    return fabsf(v - floorf(v + 0.5f)) < 1e-4f;
}

// 0x7FF4E0BE6FC CDrawingContext::PushClipRect
HRESULT CDrawingContext::PushClipRect(const MilRectF &rc)
{
    CMilRectF rcOld;
    static_cast<CBaseClipStack &>(m_clipStack).Top(&rcOld);
    CMilRectF rcNew(rcOld);
    rcNew.Intersect(CMilRectF(rc));
    const bool fChanged = !RectEqualF(rcOld, rcNew);
    if (fChanged)
    {
        HRESULT hr = FlushPrimitiveBatch();
        if (FAILED(hr))
        {
            DoStackCapture(hr, 42543);
            return hr;
        }
    }
    HRESULT hr = static_cast<CBaseClipStack &>(m_clipStack).Push(rc);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 2262);
        return hr;
    }
    hr = PushClipStackState();
    if (FAILED(hr))
    {
        DoStackCapture(hr, 2274);
        return hr;
    }
    if (fChanged)
        m_flags |= 2;
    return hr;
}

// PORT10: OpenDWM: a primitive group's clip (CMilPrimitiveGroupDuce::Draw; docs/dcomp-plan.md D2d, D4): rc under
// matrix and then the world transform. Axis-aligned in the world (and in the bounds pass), it is a clip rectangle; turned,
// a layer clips to it exactly, as one does to a visual's clip geometry (PushEffects).
HRESULT CDrawingContext::PushPrimitiveClip(const CMilRectF &rc, const CMILMatrix &matrix)
{
    HRESULT hr;
    CBaseMatrix top;
    m_matrixStack.Top(&top);
    CBaseMatrix world;
    world.SetToMultiplyResult(matrix, top);
    if (world.Is2DAxisAlignedPreserving() || IsBounding())
    {
        CMilRectF rcWorld;
        world.Transform2DBoundsConservative(rc, rcWorld);
        return PushClipRect(rcWorld);
    }
    CShape shape;
    IFC(shape.AddRect(rc, &matrix), 41251);
    {
        CLayer layer = {};
        layer.rOpacity = 1.0f;
        layer.pClip = &shape;       // PushLayer keeps a copy
        IFC(PushLayer(&layer), 41252);
    }
Cleanup:
    return hr;
}

// Pops what PushPrimitiveClip pushed: a clip rectangle or a layer.
void CDrawingContext::PopPrimitiveClip()
{
    StackStateType type = StackState_Clip;
    m_stateStack.Top(&type);
    if (type == StackState_Clip)
        PopClip(TRUE);
    else
        PopEffects();
}

// 0x7FF4E0BE750 CDrawingContext::PushClipStackState
HRESULT CDrawingContext::PushClipStackState()
{
    HRESULT hr = m_stateStack.Push(StackState_Clip);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 2336);
        m_clipStack.Pop();
    }
    return hr;
}

// 0x7FF4E0BE898 CDrawingContext::PopClip
void CDrawingContext::PopClip(int fPopState)
{
    CMilRectF rcOld;
    static_cast<CBaseClipStack &>(m_clipStack).Top(&rcOld);
    const UINT cClip = m_clipStack.m_stack.GetCount();
    const CMilRectF rcAfter = cClip >= 2 ? m_clipStack.m_stack.GetData()[cClip - 2] : CMilRectF::sc_rcInfinite;
    const bool fChanged = !RectEqualF(rcOld, rcAfter);
    if (fChanged)
        FlushPrimitiveBatch();
    StackStateType type;
    if (fPopState)
        m_stateStack.Pop(&type);
    m_clipStack.Pop();
    if (fChanged)
        m_flags |= 2;
}

// 0x7FF4E11D670 CDrawingContext::PushExactClip
HRESULT CDrawingContext::PushExactClip(const MilRectF &rc, int fPushState)
{
    CMilRectF rcOld;
    static_cast<CBaseClipStack &>(m_clipStack).Top(&rcOld);
    const bool fChanged = !RectEqualF(rcOld, CMilRectF(rc));
    if (fChanged)
    {
        HRESULT hr = FlushPrimitiveBatch();
        if (FAILED(hr))
        {
            DoStackCapture(hr, 42544);
            return hr;
        }
    }
    HRESULT hr = static_cast<CBaseClipStack &>(m_clipStack).PushExact(rc);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 2304);
        return hr;
    }
    if (fPushState)
    {
        hr = PushClipStackState();
        if (FAILED(hr))
        {
            DoStackCapture(hr, 2310);
            return hr;
        }
    }
    if (fChanged)
        m_flags |= 2;
    return hr;
}

// 0x7FF4E0BE8F0 CDrawingContext::PushTransform
HRESULT CDrawingContext::PushTransform(const CMILMatrix *pMatrix, bool fMultiply)
{
    HRESULT hr = m_matrixStack.Push(pMatrix, fMultiply);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 2500);
        return hr;
    }
    hr = PushTransformStackStateAndInvalidate();
    if (FAILED(hr))
        DoStackCapture(hr, 2503);
    return hr;
}

// 0x7FF4E1491B8 CDrawingContext::PushTransform
HRESULT CDrawingContext::PushTransform(CMilTransformDuce *pTransform)
{
    HRESULT hr;
    if (pTransform)
    {
        const CMILMatrix *pMatrix = nullptr;
        hr = GetMatrixCurrentValue(pTransform, &pMatrix);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 2455);
            return hr;
        }
        hr = PushTransform(pMatrix, true);
        if (FAILED(hr))
            DoStackCapture(hr, 2457);
    }
    else
    {
        hr = PushTransform(&IdentityMatrix, true);
        if (FAILED(hr))
            DoStackCapture(hr, 2447);
    }
    return hr;
}

// 0x7FF4E0BE938 CDrawingContext::PushTransformStackStateAndInvalidate
HRESULT CDrawingContext::PushTransformStackStateAndInvalidate()
{
    HRESULT hr = m_stateStack.Push(StackState_Transform);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 2575);
        m_matrixStack.Pop();
    }
    else
    {
        m_flags |= 1;
    }
    return hr;
}

// 0x7FF4E0C12F8 CDrawingContext::PushOffset
HRESULT CDrawingContext::PushOffset(float dx, float dy)
{
    HRESULT hr = m_matrixStack.PushOffset(dx, dy);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 3717);
        return hr;
    }
    hr = PushTransformStackStateAndInvalidate();
    if (FAILED(hr))
        DoStackCapture(hr, 3720);
    return hr;
}

// 0x7FF4E149240 CDrawingContext::PushTransformPostOffset
HRESULT CDrawingContext::PushTransformPostOffset(float dx, float dy)
{
    HRESULT hr = m_matrixStack.PushPostOffset(dx, dy);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 2547);
        return hr;
    }
    hr = PushTransformStackStateAndInvalidate();
    if (FAILED(hr))
        DoStackCapture(hr, 2550);
    return hr;
}

// 0x7FF4E0BEC38 CDrawingContext::PopTransform
void CDrawingContext::PopTransform()
{
    StackStateType type;
    m_stateStack.Pop(&type);
    m_matrixStack.Pop();
    m_flags |= 1;
}

// 0x7FF4E148EEC CDrawingContext::TemporarilySetWorldTransform
void CDrawingContext::TemporarilySetWorldTransform(const CBaseMatrix &matrix)
{
    memcpy(&m_contextState.m_worldToDevice, &matrix, sizeof(CBaseMatrix));
    m_flags |= 1;
}

// 0x7FF4E149294 CDrawingContext::PushNoModificationLayer
HRESULT CDrawingContext::PushNoModificationLayer()
{
    return m_stateStack.Push(StackState_NoModification);
}

// 0x7FF4E1490E8 CDrawingContext::PushClip
HRESULT CDrawingContext::PushClip(CMilGeometryDuce *pGeometry)
{
    double rOpacity = 1.0;
    HRESULT hr = PushEffects(rOpacity, pGeometry, nullptr, nullptr);
    if (FAILED(hr))
        DoStackCapture(hr, 2238);
    return hr;
}

// 0x7FF4E149134 CDrawingContext::PushOpacity
HRESULT CDrawingContext::PushOpacity(const double &rOpacity, CMilSlaveResource *pOpacityAnimations)
{
    double rValue = rOpacity;
    HRESULT hr;
    if (pOpacityAnimations)
    {
        hr = GetDoubleCurrentValue(&rValue, pOpacityAnimations, &rValue);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 2417);
            return hr;
        }
    }
    hr = PushEffects(rValue, nullptr, nullptr, nullptr);
    if (FAILED(hr))
        DoStackCapture(hr, 2420);
    return hr;
}

// 0x7FF4E11D324 CDrawingContext::PushEffects
HRESULT CDrawingContext::PushEffects(const double &rOpacity, CMilGeometryDuce *pClip, const CMilRectF *prcBounds,
                                     CMilSlaveResource *pColorTransform, const CMilFilterEffectDuce *pFilter,
                                     const CMilVisual *pLayerVisual)
{
    UNREFERENCED_PARAMETER(prcBounds);
    double rClamped = ClampOpacity(rOpacity);
    CShapeBase *pShape = nullptr;
    HRESULT hr = S_OK;

    if (pClip)
    {
        hr = pClip->GetShapeData(&pShape);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 2661);
            return hr;
        }
    }

    if (IsBounding())
    {
        if (pShape)
        {
            CMilRectF rcBounds;
            hr = pShape->GetTightBounds(rcBounds, static_cast<const CMILMatrix *>(m_matrixStack.GetTopByReference()), 0.0, false, true);
            if (SUCCEEDED(hr))
            {
                hr = PushClipRect(rcBounds);
                if (FAILED(hr))
                    DoStackCapture(hr, 2688);
            }
            else
            {
                DoStackCapture(hr, 2672);
                if (hr == MILERR_NOTHING_TO_DRAW)
                {
                    hr = PushExactClip(CMilRectF(0.0f, 0.0f, 0.0f, 0.0f), 1);
                    if (FAILED(hr))
                        DoStackCapture(hr, 2684);
                }
            }
        }
        else
        {
            hr = PushNoModificationLayer();
            if (FAILED(hr))
                DoStackCapture(hr, 2694);
        }
        return hr;
    }

    if (pShape || !IsNearZero((float)rClamped - 1.0f) || pColorTransform || pFilter || pLayerVisual)
    {
        // Fast path for integer-pixel axis-aligned rectangular (or empty) clips with no opacity/color-transform/filter:
        // push onto the hardware scissor clip stack instead of capturing/blitting an offscreen BeginLayer/EndLayer.
        // Note: PathGeometryData::IsAxisAlignedRectangle always returns false (Win7 folded stub), whereas
        // GetFigureCount() == 1 && GetFigure(0).IsAxisAlignedRectangle() recognises single-rect region clips too.
        if (pShape && IsNearZero((float)rClamped - 1.0f) && !pColorTransform && !pFilter && !pLayerVisual &&
            !IsTopProjective())
        {
            const UINT cFigures = pShape->GetFigureCount();
            if (cFigures == 0)
            {
                hr = PushExactClip(CMilRectF(0.0f, 0.0f, 0.0f, 0.0f), 1);
                if (FAILED(hr))
                    DoStackCapture(hr, 42562);
                return hr;
            }
            const CBaseMatrix *pTop = m_matrixStack.GetTopByReference();
            const bool fAxisRect = pShape->IsAxisAlignedRectangle() ||
                                   (cFigures == 1 && pShape->GetFigure(0).IsAxisAlignedRectangle());
            if (pTop && pTop->Is2DAxisAlignedPreserving() && fAxisRect)
            {
                CMilRectF rcWorld;
                HRESULT hrBounds =
                    pShape->GetTightBounds(rcWorld, static_cast<const CMILMatrix *>(pTop), 0.0, false, true);
                if (hrBounds == MILERR_NOTHING_TO_DRAW)
                {
                    hr = PushExactClip(CMilRectF(0.0f, 0.0f, 0.0f, 0.0f), 1);
                    if (FAILED(hr))
                        DoStackCapture(hr, 42562);
                    return hr;
                }
                if (SUCCEEDED(hrBounds) && IsNearIntegerF(rcWorld.left) && IsNearIntegerF(rcWorld.top) &&
                    IsNearIntegerF(rcWorld.right) && IsNearIntegerF(rcWorld.bottom))
                {
                    rcWorld.left = floorf(rcWorld.left + 0.5f);
                    rcWorld.top = floorf(rcWorld.top + 0.5f);
                    rcWorld.right = floorf(rcWorld.right + 0.5f);
                    rcWorld.bottom = floorf(rcWorld.bottom + 0.5f);
                    hr = PushClipRect(rcWorld);
                    if (FAILED(hr))
                        DoStackCapture(hr, 42563);
                    return hr;
                }
            }
        }
        CLayer layer = {};
        layer.rOpacity = (float)rClamped;
        layer.pColorTransform = pColorTransform;
        layer.pClip = pShape;
        layer.pFilter = pFilter;        // PORT10: OpenDWM's filter effect (D4, D7d)
        layer.pLayerVisual = pLayerVisual;
        layer.dwFlags = pShape && IsSoftClip(*pShape) ? 0x20 : 0;
        hr = PushLayer(&layer);
        if (FAILED(hr))
            DoStackCapture(hr, 2712);
    }
    else
    {
        hr = PushNoModificationLayer();
        if (FAILED(hr))
            DoStackCapture(hr, 2703);
    }
    return hr;
}

// A layer's geometry clip in world space, a new shape that is the caller's, and rcClip cut to it. *pfEmpty: nothing shows
// through it. PORT10: under OpenDWM's perspective the clip is projected (docs/dcomp-plan.md D4).
HRESULT CDrawingContext::GetLayerClip(const CShapeBase &clip, CMilRectF *prcClip, CShape **ppWorldClip, bool *pfEmpty)
{
    *ppWorldClip = nullptr;
    *pfEmpty = !clip.GetFigureCount();
    if (*pfEmpty)
        return S_OK;

    CShape *pWorldClip = HeapNew<CShape>();
    if (!pWorldClip)
    {
        DoStackCapture(E_OUTOFMEMORY, 3001);
        return E_OUTOFMEMORY;
    }
    HRESULT hr = pWorldClip->AddShapeData(clip, nullptr);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 3003);
        delete pWorldClip;
        return hr;
    }
    pWorldClip->m_fillMode = clip.GetFillMode();
    if (IsTopProjective())
        Matrix3D::ProjectShape(*m_matrixStack.GetTopByReference(), pWorldClip);
    else
        pWorldClip->Transform(m_matrixStack.GetTopByReference());

    CMilRectF rcShape;
    hr = pWorldClip->GetTightBounds(rcShape);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 3023);
        if (hr != MILERR_NOTHING_TO_DRAW)
        {
            delete pWorldClip;
            return hr;
        }
        *pfEmpty = true;
    }
    else if (rcShape.left < rcShape.right && rcShape.top < rcShape.bottom)
    {
        rcShape.right = rcShape.right + 1.0f;
        rcShape.bottom = rcShape.bottom + 1.0f;
        rcShape.left = rcShape.left + (0.0f - 1.0f);
        rcShape.top = rcShape.top + (0.0f - 1.0f);
        *pfEmpty = !prcClip->Intersect(rcShape);
    }
    else
    {
        *pfEmpty = true;
    }
    *ppWorldClip = pWorldClip;
    return S_OK;
}

// PushLayer on the target itself. *pfBegan is false, with S_OK, when the target cannot do the layer. PORT10: pUnder is what
// is under a soft clip (EndSoftClip), else null; the soft clip's layer record keeps pWorldClip and pUnder on success.
HRESULT CDrawingContext::PushTargetLayer(const CLayer &layer, const CMilRectF &rcClip, CShape *pWorldClip,
                                         CContentImage *pUnder, bool *pfBegan)
{
    if (!IsBounding())
        ETW_EVENT(Template_qqqq, EVTDESC_ETWGUID_LAYEREVENT_BeginLayer_Start, (int)rcClip.left, (int)rcClip.top, (int)rcClip.right, (int)rcClip.bottom);
    HRESULT hr = m_pRenderTarget->BeginLayer(rcClip, pUnder ? nullptr : pWorldClip, nullptr, layer.rOpacity, nullptr, 0);
    if (!IsBounding())
        ETW_EVENT(Template_qqqq, EVTDESC_ETWGUID_LAYEREVENT_BeginLayer_Stop, (int)rcClip.left, (int)rcClip.top, (int)rcClip.right, (int)rcClip.bottom);
    *pfBegan = SUCCEEDED(hr);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 3120);
        return S_OK;
    }

    hr = PushExactClip(rcClip, 0);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 3157);
        m_pRenderTarget->EndLayer();
        return hr;
    }
    if (pUnder)
    {
        CLayer softClip = layer;
        softClip.pPreviousTarget = m_pRenderTarget;
        softClip.pClip = pWorldClip;
        softClip.pUnder = pUnder;
        hr = m_layers.Push(softClip);
        if (FAILED(hr))
            DoStackCapture(hr, 45072);
    }
    if (SUCCEEDED(hr))
    {
        hr = m_stateStack.Push(pUnder ? StackState_SoftClipLayer : StackState_Layer);
        if (FAILED(hr))
        {
            if (pUnder)
                m_layers.Pop();
            DoStackCapture(hr, 3164);
        }
    }
    if (FAILED(hr))
    {
        PopClip(0);
        m_pRenderTarget->EndLayer();
        return hr;
    }
    if (pUnder)
        m_pRenderTarget->AddRef();
    return S_OK;
}

// PushLayer into an intermediate target of rcInt, which PopEffects composites back. The layer keeps pWorldClip on success.
HRESULT CDrawingContext::PushIntermediateLayer(CLayer *pLayer, const CMilRectF &rcClip, const MilPointAndSizeL &rcInt,
                                               CShape *pWorldClip, bool fSoftClip)
{
    bool fPushedOffset = false;
    bool fPushedClip = false;
    IMILRenderTargetBitmap *pBitmapTarget = nullptr;
    IRenderTargetInternal *pIntermediate = nullptr;
    // Rendered once per display and shared: a 1x1 stand-in the meta target sizes.
    const bool fPerDisplay = (m_flags2 & 4) != 0;

    DXGI_FORMAT format;
    HRESULT hr = m_pRenderTarget->GetPixelFormat(&format);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 3176);
        return hr;
    }

    {
        IRenderTargetCreator *pCreator = reinterpret_cast<IRenderTargetCreator *>(reinterpret_cast<BYTE *>(m_pRenderTarget) + 8);
        const IntermediateRTUsage usage = {fPerDisplay ? 7u : 1u, 0};
        const UINT width = fPerDisplay ? 1 : (UINT)rcInt.Width;
        const UINT height = fPerDisplay ? 1 : (UINT)rcInt.Height;
        ColorSpace colorSpace = m_pRenderTarget->GetColorSpace();
        bool fAlpha = m_pRenderTarget->HasPremultipliedAlpha() != 0;
        hr = pCreator->CreateRenderTargetBitmap(width, height, usage, 0, &format, fAlpha, colorSpace, nullptr,
                                                &pBitmapTarget);
        if (FAILED(hr))
        {
            DoStackCapture(hr, fPerDisplay ? 3197 : 3218);
            goto Cleanup;
        }
    }
    if (fPerDisplay)
    {
        hr = pBitmapTarget->SetPosition(&rcClip);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 3199);
            goto Cleanup;
        }
    }

    pLayer->dwFlags &= ~(2u | 8u | 0x20u);
    if (!fPerDisplay && !(m_flags2 & 0x10))
        pLayer->dwFlags |= 2;
    if (pLayer->pColorTransform)
        pLayer->dwFlags |= 8;
    if (fSoftClip)
        pLayer->dwFlags |= 0x20;

    if (pLayer->x || pLayer->y)
    {
        hr = PushTransformPostOffset(-(float)pLayer->x, -(float)pLayer->y);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 3255);
            goto Cleanup;
        }
        pLayer->fHasOffset = TRUE;
        fPushedOffset = true;
    }

    hr = PushExactClip(CMilRectF(0.0f, 0.0f, (float)rcInt.Width + 0.0f, (float)rcInt.Height + 0.0f), 0);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 3270);
        goto Cleanup;
    }
    fPushedClip = true;

    hr = pBitmapTarget->QueryInterface(IID_IRenderTargetInternal, reinterpret_cast<void **>(&pIntermediate));
    if (FAILED(hr))
    {
        DoStackCapture(hr, 3275);
        goto Cleanup;
    }
    {
        D3DCOLORVALUE transparent = {0.0f, 0.0f, 0.0f, 0.0f};
        hr = pIntermediate->Clear(&transparent, nullptr);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 3285);
            goto Cleanup;
        }
    }

    pLayer->pPreviousTarget = m_pRenderTarget;
    pLayer->pClip = pWorldClip;
    hr = PushBitmapLayerWorker(pLayer);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 3296);
        goto Cleanup;
    }

    pLayer->pPreviousTarget->AddRef();
    hr = ChangeRenderTarget(pIntermediate);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 3303);
        pLayer->pPreviousTarget->Release();
        StackStateType type;
        m_stateStack.Pop(&type);
        CLayer popped;
        PopBitmapLayerWorker(&popped);
    }

Cleanup:
    if (FAILED(hr))
    {
        if (fPushedOffset)
            PopTransform();
        if (fPushedClip)
            PopClip(0);
    }
    if (pBitmapTarget)
        pBitmapTarget->Release();
    if (pIntermediate)
        pIntermediate->Release();
    return hr;
}

// 0x7FF4E11D450 CDrawingContext::PushLayer
// A layer the target can do itself (no colour transform) goes to BeginLayer. If there is a colour transform, or BeginLayer
// fails, drawing goes into an intermediate target, composited back in PopEffects.
HRESULT CDrawingContext::PushLayer(CLayer *pLayer)
{
    HRESULT hr = FlushPrimitiveBatch();
    if (FAILED(hr))
    {
        DoStackCapture(hr, 42545);
        return hr;
    }

    CMilRectF rcClip;
    m_clipStack.Top(reinterpret_cast<CRectF<CoordinateSpace::PageInPixels> *>(&rcClip));
    if (rcClip.left >= rcClip.right || rcClip.top >= rcClip.bottom)
    {
        hr = PushNoModificationLayer();
        if (FAILED(hr))
            DoStackCapture(hr, 2964);
        return hr;
    }
    if ((CMilRectF::sc_rcInfinite.left >= rcClip.left && rcClip.right >= CMilRectF::sc_rcInfinite.right)
        || (CMilRectF::sc_rcInfinite.top >= rcClip.top && rcClip.bottom >= CMilRectF::sc_rcInfinite.bottom))
    {
        DoStackCapture(MILERR_LAYER_UNBOUNDED, 2974);
        return MILERR_LAYER_UNBOUNDED;
    }

    CShape *pWorldClip = nullptr;
    CContentImage *pUnder = nullptr;
    bool fEmptyClip = false;
    if (pLayer->pClip)
    {
        hr = GetLayerClip(*pLayer->pClip, &rcClip, &pWorldClip, &fEmptyClip);
        if (FAILED(hr))
            return hr;
    }
    if (fEmptyClip)
    {
        hr = PushExactClip(CMilRectF(0.0f, 0.0f, 0.0f, 0.0f), 1);
        if (FAILED(hr))
            DoStackCapture(hr, 3067);
        delete pWorldClip;
        return hr;
    }

    // PORT10: OpenDWM's filter effect (D7d): the layer holds what the effect's graph reads of the drawing.
    if (pLayer->pFilter)
    {
        GetFilterEffectLayerRect(pLayer->pFilter, &rcClip);
    }
    else if (pLayer->pLayerVisual)
    {
        const RECT rcLayer = LayerEffects::GetLayerRect(this, *pLayer->pLayerVisual, RoundOutToRect(rcClip));
        rcClip = CMilRectF(static_cast<float>(rcLayer.left), static_cast<float>(rcLayer.top),
                           static_cast<float>(rcLayer.right), static_cast<float>(rcLayer.bottom));
    }

    MilPointAndSizeL rcInt;
    hr = InflateRectFToPointAndSizeL(rcClip, rcInt);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 3081);
        delete pWorldClip;
        return hr;
    }
    pLayer->x = rcInt.X;
    pLayer->y = rcInt.Y;

    // PORT10: a soft clip (EndSoftClip). Without what is under it, it is clipped as Windows 7 does.
    bool fSoftClip = pWorldClip && (pLayer->dwFlags & 0x20);
    // PORT10: a filter effect is drawn on an intermediate.
    const bool fOnTarget = !pLayer->pColorTransform && !pLayer->pFilter && !pLayer->pLayerVisual;
    if (fSoftClip && fOnTarget)
    {
        const RECT rcUnder = {rcInt.X, rcInt.Y, rcInt.X + rcInt.Width, rcInt.Y + rcInt.Height};
        fSoftClip = SUCCEEDED(CaptureUnderClip(rcUnder, &pUnder));
    }
    ApplyRenderState();

    bool fBegan = false;
    bool fClipKept = false;         // the layer's record has pWorldClip (and pUnder) now
    if (fOnTarget)
    {
        hr = PushTargetLayer(*pLayer, rcClip, pWorldClip, fSoftClip ? pUnder : nullptr, &fBegan);
        fClipKept = fBegan && fSoftClip && SUCCEEDED(hr);
        if (fClipKept)
            pUnder = nullptr;
    }
    if (!fBegan)
    {
        hr = PushIntermediateLayer(pLayer, rcClip, rcInt, pWorldClip, fSoftClip);
        fClipKept = SUCCEEDED(hr);
    }
    if (!fClipKept)
        delete pWorldClip;
    delete pUnder;
    return hr;
}

// 0x7FF4E11D7E8 CDrawingContext::PopLayer
HRESULT CDrawingContext::PopLayer(CLayer *pLayer)
{
    HRESULT hr = S_OK;
    CLayer layer = {};
    layer.rOpacity = 1.0f;
    StackStateType type;
    IMILRenderTargetBitmap *pBitmapTarget = nullptr;
    IMILBitmapSource *pBitmap = nullptr;

    if (!m_stateStack.Pop(&type))
    {
        hr = E_UNEXPECTED;
        DoStackCapture(hr, 3384);
        goto Cleanup;
    }

    if (type == StackState_BitmapLayer)
    {
        hr = FlushPrimitiveBatch();
        if (FAILED(hr))
        {
            DoStackCapture(hr, 42546);
            goto Cleanup;
        }
        PopBitmapLayerWorker(&layer);
        hr = m_pRenderTarget->QueryInterface(IID_IMILRenderTargetBitmap, reinterpret_cast<void **>(&pBitmapTarget));
        if (FAILED(hr))
        {
            DoStackCapture(hr, 3443);
        }
        else
        {
            hr = ChangeRenderTarget(layer.pPreviousTarget);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 3445);
            }
            else
            {
                PopClip(0);
                if (layer.fHasOffset)
                    PopTransform();
                hr = pBitmapTarget->GetBitmapSource(&pBitmap);
                if (FAILED(hr))
                {
                    DoStackCapture(hr, 3460);
                }
                else
                {
                    layer.pBitmap = pBitmap;
                    pBitmap = nullptr;
                }
            }
        }
        if (SUCCEEDED(hr) && pLayer)
            memcpy(pLayer, &layer, sizeof(layer));
        if (layer.pPreviousTarget)
            layer.pPreviousTarget->Release();
    }
    else
    {
        if (type != StackState_NoModification)
            PopClip(0);
        if (type == StackState_Layer || type == StackState_SoftClipLayer)
        {
            hr = FlushPrimitiveBatch();
            if (FAILED(hr))
            {
                DoStackCapture(hr, 42564);
                goto Cleanup;
            }
            if (!IsBounding())
                ETW_EVENT0(EVTDESC_ETWGUID_LAYEREVENT_EndLayer_Start);
            hr = m_pRenderTarget->EndLayer();
            if (FAILED(hr))
                DoStackCapture(hr, 3417);
            else if (!IsBounding())
                ETW_EVENT0(EVTDESC_ETWGUID_LAYEREVENT_EndLayer_Stop);
        }
        if (type == StackState_SoftClipLayer)
        {
            CLayer soft = {};
            m_layers.Pop(&soft);
            if (SUCCEEDED(hr))
                hr = TraceHR(EndSoftClip(*soft.pClip, soft.pUnder), 45073);
            soft.pPreviousTarget->Release();
            delete soft.pClip;
            delete soft.pUnder;
        }
        if (SUCCEEDED(hr) && pLayer)
            memcpy(pLayer, &layer, sizeof(layer));
    }

Cleanup:
    if (pBitmap)
        pBitmap->Release();
    if (pBitmapTarget)
        pBitmapTarget->Release();
    return hr;
}

// 0x7FF4E11D724 CDrawingContext::PopEffects
HRESULT CDrawingContext::PopEffects()
{
    IMILEffectList *pEffects = nullptr;
    CLayer layer = {};
    layer.rOpacity = 1.0f;

    HRESULT hr = PopLayer(&layer);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 2744);
    }
    else if (layer.pBitmap)
    {
        UINT line;
        // PORT10: OpenDWM's filter effect (D7d): the layer shows the effect's output; nothing when its graph cannot be
        // drawn (traced and counted), as 10240's.
        if (layer.pFilter)
        {
            RenderFilterEffect(&layer);
            if (!layer.pBitmap)
                goto Done;
        }
        if (layer.pLayerVisual)
        {
            RenderLayerEffects(&layer);
            if (!layer.pBitmap)
                goto Done;
        }

        hr = MILCreateEffectList(&pEffects);
        if (FAILED(hr))
        {
            line = 2756;
            goto Failed;
        }

        if (layer.pColorTransform)
        {
            BYTE rgParams[100];
            memcpy(rgParams, reinterpret_cast<BYTE *>(layer.pColorTransform) + 0x20, sizeof(rgParams));
            hr = pEffects->Add(CLSID_MILEffectColorTransform, sizeof(rgParams), rgParams);
            if (FAILED(hr))
            {
                line = 2767;
                goto Failed;
            }
        }

        if (!IsNearZero(layer.rOpacity - 1.0f) && !(layer.rOpacity >= 1.0f))
        {
            float rOpacity = layer.rOpacity;
            hr = pEffects->Add(CLSID_MILEffectAlphaScale, sizeof(rOpacity), &rOpacity);
            if (FAILED(hr))
            {
                line = 2778;
                goto Failed;
            }
        }

        if (layer.dwFlags & 0x20)       // PORT10: a soft clip
        {
            CMilRectF rcClip, rcLayer;
            CLayer unclipped = layer;
            m_clipStack.Top(reinterpret_cast<CRectF<CoordinateSpace::PageInPixels> *>(&rcClip));
            hr = GetBitmapSourceBounds(layer.pBitmap, &rcLayer);
            rcLayer = CMilRectF(rcLayer.left + layer.x, rcLayer.top + layer.y, rcLayer.right + layer.x,
                                rcLayer.bottom + layer.y);
            if (SUCCEEDED(hr) && rcLayer.Intersect(rcClip) &&
                SUCCEEDED(CaptureUnderClip(RoundOutToRect(rcLayer), &layer.pUnder)))
            {
                unclipped.pClip = nullptr;
            }
            hr = DrawLayer(&unclipped, pEffects);
            if (SUCCEEDED(hr) && layer.pUnder)
                hr = EndSoftClip(*layer.pClip, layer.pUnder);
        }
        else
        {
            hr = DrawLayer(&layer, pEffects);
        }
        if (FAILED(hr))
        {
            line = 2781;
            goto Failed;
        }
        goto Done;

    Failed:
        DoStackCapture(hr, line);

    Done:
        if (pEffects)
            pEffects->Release();
    }

    if (layer.pBitmap)
        layer.pBitmap->Release();
    if (layer.pClip)
        delete layer.pClip;
    delete layer.pUnder;
    return hr;
}

// 0x7FF4E1492BC CDrawingContext::DrawLayer
HRESULT CDrawingContext::DrawLayer(const CLayer *pLayer, IMILEffectList *pEffects)
{
    if (!pLayer->pBitmap)
        return S_OK;

    HRESULT hr = FlushPrimitiveBatch();
    if (FAILED(hr))
    {
        DoStackCapture(hr, 42547);
        return hr;
    }
    LocalMILObject<CMILBrushBitmap> brush;
    MilBitmapInterpolationMode::Enum savedInterpolation = m_renderOptions.interpolationMode;
    CBaseMatrix matrix;
    matrix.SetToIdentity();
    if (pLayer->fHasOffset)
        matrix.SetTranslation((float)pLayer->x, (float)pLayer->y);

    ApplyRenderState();
    m_renderOptions.interpolationMode = MilBitmapInterpolationMode::NearestNeighbor;
    TemporarilySetWorldTransform(IdentityMatrix);

    {
        CMILBrushBitmapLocalSetterWrapper wrapper(&brush, pLayer->pBitmap, TMILFlagsEnum<MilSourceModification::FlagsEnum>(0),
                                                  nullptr, (MilBitmapWrapMode::Enum)0, &matrix, XSpaceIsWorldSpace);
        CParallelogram parallelogram;
        CShapeBase *pShape = pLayer->pClip;
        hr = S_OK;
        if (!pShape)
        {
            CMilRectF rcBitmap;
            hr = GetBitmapSourceBounds(pLayer->pBitmap, &rcBitmap);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 3606);
            }
            else
            {
                parallelogram.m_figure.Set(rcBitmap);
                parallelogram.m_figure.Transform(&matrix);
                pShape = &parallelogram;
            }
        }

        if (SUCCEEDED(hr))
        {
            // (g_LockAndReadLayer's debug read of the bitmap is left out.)
            LocalMILObject<CImmediateBrushRealizer> realizer;
            realizer.SetMILBrush(static_cast<CMILBrush *>(&brush), pEffects, false);
            hr = m_pRenderTarget->DrawPath(&m_contextState, &m_brushContext, pShape, nullptr, &realizer);
            if (FAILED(hr))
                DoStackCapture(hr, 3645);
        }
    }

    m_renderOptions.interpolationMode = savedInterpolation;
    ApplyRenderState();
    return hr;
}

// 0x7FF4E149560 CDrawingContext::Pop
HRESULT CDrawingContext::Pop()
{
    StackStateType type;
    HRESULT hr = m_stateStack.Top(&type);
    if (FAILED(hr))
        DoStackCapture(hr, 3885);

    if (type == StackState_Clip)
    {
        PopClip(1);
    }
    else if (type == StackState_Transform)
    {
        PopTransform();
    }
    else if (type <= StackState_Layer || type == StackState_SoftClipLayer)
    {
        hr = PopEffects();
        if (FAILED(hr))
            DoStackCapture(hr, 3905);
    }
    else if (type == StackState_RenderOptions)
    {
        PopRenderOptions();
    }
    else
    {
        m_stateStack.Pop(&type);
    }
    return hr;
}

// 0x7FF4E149614 CDrawingContext::PushBitmapLayerWorker
HRESULT CDrawingContext::PushBitmapLayerWorker(CLayer *pLayer)
{
    pLayer->dwFlags = (pLayer->dwFlags & ~4u) | (((m_flags >> 4) & 1) << 2);
    m_flags &= ~0x10;
    m_flags |= (pLayer->dwFlags & 2) ? 0x10 : 0;
    pLayer->dwFlags = (pLayer->dwFlags & ~0x10u) | (((m_flags >> 2) & 1) << 4);
    m_flags &= ~4;
    m_flags |= (~pLayer->dwFlags & 8) ? 4 : 0;

    HRESULT hr = m_layers.Push(*pLayer);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 4253);
    }
    else
    {
        hr = m_stateStack.Push(StackState_BitmapLayer);
        if (SUCCEEDED(hr))
            return hr;
        DoStackCapture(hr, 4254);
        m_layers.Pop();
    }
    m_flags = (m_flags & ~0x10) | (((pLayer->dwFlags & 4) >> 2) << 4);
    return hr;
}

// 0x7FF4E149720 CDrawingContext::PopBitmapLayerWorker
HRESULT CDrawingContext::PopBitmapLayerWorker(CLayer *pLayer)
{
    CLayer layer = {};
    layer.rOpacity = 1.0f;
    m_layers.Pop(&layer);
    m_flags &= ~0x10;
    m_flags |= (layer.dwFlags & 4) ? 0x10 : 0;
    m_flags = (m_flags & ~4) | ((layer.dwFlags & 0x10) ? 4 : 0);
    memcpy(pLayer, &layer, sizeof(layer));
    return S_OK;
}

// 0x7FF4E0BE4B4 CDrawingContext::FillShapeWithBitmap
HRESULT CDrawingContext::FillShapeWithBitmap(IMILBitmapSource *pBitmap, const CBaseMatrix *pMatrix, CShapeBase *pShape,
                                             IMILEffectList *pEffects, TMILFlagsEnum<MilSourceModification::FlagsEnum> flags,
                                             CColorKey *pColorKey, MilBitmapWrapMode::Enum wrapMode)
{
    DrawEventScope drawEvent(this, 1);
    HRESULT hr = FlushPrimitiveBatch();
    if (FAILED(hr))
    {
        DoStackCapture(hr, 42548);
        return hr;
    }
    if (!m_pBitmapBrush)
    {
        hr = CMILBrushBitmap::Create(nullptr, nullptr, &m_pBitmapBrush);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 1778);
            return hr;
        }
    }

    ApplyRenderState();
    {
        CMILBrushBitmapLocalSetterWrapper wrapper(m_pBitmapBrush, pBitmap, flags, pColorKey, wrapMode, pMatrix, XSpaceIsWorldSpace);
        LocalMILObject<CImmediateBrushRealizer> realizer;
        realizer.SetMILBrush(m_pBitmapBrush ? static_cast<CMILBrush *>(m_pBitmapBrush) : nullptr, pEffects, false);
        hr = m_pRenderTarget->DrawPath(&m_contextState, nullptr, pShape, nullptr, &realizer);
        if (FAILED(hr))
            DoStackCapture(hr, 1806);
    }
    return hr;
}

// PORT10: OpenDWM (docs/PrimitiveMesh.md, docs/dcomp-plan.md D7c-edges): the world-to-device transform a primitive's
// mesh is built for (PrimitiveMesh::Build): the top of the matrix stack, as ApplyRenderState gives the render target.
void CDrawingContext::GetWorldToDevice(CBaseMatrix *pMatrix)
{
    m_matrixStack.Top(pMatrix);
}

// PORT10: OpenDWM (docs/dcomp-plan.md D7c-edges): the border mode in force on the visual drawn (CMilVisual::
// HasHardBorders), which 10240 pushes with the visual's render options (CDrawingContext::PushRenderOptionsInternal
// 0x180040380, its +248). Outside a walk, soft.
bool CDrawingContext::HasHardBorders() const
{
    IGraphNode *pNode = m_pWalker ? m_pWalker->GetCurrentNode() : nullptr;
    return pNode && static_cast<CMilVisual *>(pNode)->HasHardBorders();
}

bool CDrawingContext::CanBatchPrimitive(const CBaseMatrix &matWorld) const
{
    if ((m_dwTargetType & 0x100) != 0 || !m_pRenderTarget)
        return false;
    if (m_dwTargetType != 1024 && !m_pRenderTarget->GetMetaRenderTarget())
        return false;
    if (m_pRenderTarget->GetColorSpace() != ColorSpace_sRGB)
        return false;
    if (Matrix3D::IsProjective(matWorld))
        return false;
    return true;
}

void CDrawingContext::ResetPrimitiveBatch()
{
    if (!m_pPrimitiveBatch)
        return;
    if (m_pPrimitiveBatch->pBitmap)
    {
        m_pPrimitiveBatch->pBitmap->Release();
        m_pPrimitiveBatch->pBitmap = nullptr;
    }
    m_pPrimitiveBatch->cVertices = 0;
    m_pPrimitiveBatch->cIndices = 0;
}

HRESULT CDrawingContext::EnsureMaskAlphaSplatEffects(IMILEffectList **ppEffects)
{
    if (!m_pMaskAlphaSplatEffects)
    {
        IMILEffectList *pEffects = nullptr;
        HRESULT hr = MILCreateEffectList(&pEffects);
        if (FAILED(hr))
            return TraceHR(hr, 42550);
        MilColorTransform transform = {};
        transform.m[3][0] = 1.0f;
        transform.m[3][1] = 1.0f;
        transform.m[3][2] = 1.0f;
        transform.m[3][3] = 1.0f;
        hr = pEffects->Add(CLSID_MILEffectColorTransform, sizeof(transform), &transform);
        if (FAILED(hr))
        {
            pEffects->Release();
            return TraceHR(hr, 42551);
        }
        m_pMaskAlphaSplatEffects = pEffects;
    }
    *ppEffects = m_pMaskAlphaSplatEffects;
    return S_OK;
}

HRESULT CDrawingContext::EnsureOpaqueAlphaOneEffects(IMILEffectList **ppEffects)
{
    if (!m_pOpaqueAlphaOneEffects)
    {
        IMILEffectList *pEffects = nullptr;
        HRESULT hr = MILCreateEffectList(&pEffects);
        if (FAILED(hr))
            return TraceHR(hr, 42552);
        MilColorTransform transform = {};
        transform.m[0][0] = 1.0f;
        transform.m[1][1] = 1.0f;
        transform.m[2][2] = 1.0f;
        transform.m[4][3] = 1.0f;
        hr = pEffects->Add(CLSID_MILEffectColorTransform, sizeof(transform), &transform);
        if (FAILED(hr))
        {
            pEffects->Release();
            return TraceHR(hr, 42553);
        }
        m_pOpaqueAlphaOneEffects = pEffects;
    }
    *ppEffects = m_pOpaqueAlphaOneEffects;
    return S_OK;
}

HRESULT CDrawingContext::FlushPrimitiveBatch()
{
    if (!m_pPrimitiveBatch || !m_pPrimitiveBatch->cIndices)
        return S_OK;

    PrimitiveBatch *pBatch = m_pPrimitiveBatch;
    const UINT cVertices = pBatch->cVertices;
    const UINT cIndices = pBatch->cIndices;
    const CMilRectF rcTexture = pBatch->rcTexture;
    IMILBitmapSource *pBitmap = pBatch->pBitmap;
    const bool fMask = pBatch->fMask;
    const bool fOpaque = pBatch->fOpaque;
    const MilBitmapSampling sampling = pBatch->sampling;
    const MilCompositingMode::Enum compositingMode = pBatch->compositingMode;

    pBatch->cVertices = 0;
    pBatch->cIndices = 0;
    pBatch->pBitmap = nullptr;

    HRESULT hr = S_OK;
    if (!m_pRenderTarget)
    {
        if (pBitmap)
            pBitmap->Release();
        return S_OK;
    }

    ApplyRenderState();
    const CBaseMatrix savedWorldToDevice = m_contextState.m_worldToDevice;
    const MilBitmapInterpolationMode::Enum savedInterp = m_renderOptions.interpolationMode;
    const MilCompositingMode::Enum savedComp = m_renderOptions.compositingMode;
    m_contextState.m_worldToDevice.SetToIdentity();
    m_renderOptions.compositingMode = compositingMode;

    PrimitiveMeshSpan span;
    span.pVertices = pBatch->rgVertices;
    span.cVertices = cVertices;
    span.pIndices = pBatch->rgIndices;
    span.cIndices = cIndices;
    span.rcTexture = rcTexture;

    if (!pBitmap)
    {
        const D3DCOLORVALUE white = {1.0f, 1.0f, 1.0f, 1.0f};
        LocalMILObject<CImmediateBrushRealizer> realizer;
        realizer.SetSolidColorBrush(&white);
        hr = ::FillPrimitiveMeshSpan(m_pRenderTarget, &m_contextState, span, &realizer);
    }
    else
    {
        IMILEffectList *pEffects = nullptr;
        if (fMask)
            hr = EnsureMaskAlphaSplatEffects(&pEffects);
        else if (fOpaque)
            hr = EnsureOpaqueAlphaOneEffects(&pEffects);
        if (SUCCEEDED(hr) && !m_pBitmapBrush)
            hr = CMILBrushBitmap::Create(nullptr, nullptr, &m_pBitmapBrush);
        if (SUCCEEDED(hr))
        {
            m_renderOptions.interpolationMode = sampling.interpolationMode;
            CMILBrushBitmapLocalSetterWrapper wrapper(m_pBitmapBrush, pBitmap,
                                                      TMILFlagsEnum<MilSourceModification::FlagsEnum>(0), nullptr,
                                                      sampling.wrapMode, &IdentityMatrix, XSpaceIsWorldSpace);
            LocalMILObject<CImmediateBrushRealizer> realizer;
            realizer.SetMILBrush(m_pBitmapBrush, pEffects, false);
            hr = ::FillPrimitiveMeshSpan(m_pRenderTarget, &m_contextState, span, &realizer);
        }
    }

    m_contextState.m_worldToDevice = savedWorldToDevice;
    m_renderOptions.interpolationMode = savedInterp;
    m_renderOptions.compositingMode = savedComp;
    if (pBitmap)
        pBitmap->Release();
    return TraceHR(hr, 42554);
}

HRESULT CDrawingContext::AppendPrimitiveToBatch(const PrimitiveMesh &mesh, IMILBitmapSource *pBitmap, bool fMask,
                                                bool fOpaque, const MilBitmapSampling &sampling, DWORD dwColorRGBA)
{
    if (!mesh.cVertices || !mesh.cIndices)
        return S_OK;

    // Pre-transform vertices into world-to-device space and cull against the active clip rectangle.
    const CBaseMatrix *pTop = m_matrixStack.GetTopByReference();
    const float *m = pTop ? pTop->m : IdentityMatrix.m;
    MilVertexXYZDUV2 rgTransformed[PrimitiveMesh::c_cMaxVertices];
    float minX = 0.0f, minY = 0.0f, maxX = 0.0f, maxY = 0.0f;
    for (UINT i = 0; i < mesh.cVertices; ++i)
    {
        const MilVertexXYZDUV2 &src = mesh.rgVertices[i];
        MilVertexXYZDUV2 &dst = rgTransformed[i];
        const float x = src.x * m[0] + src.y * m[4] + m[12];
        const float y = src.x * m[1] + src.y * m[5] + m[13];
        if (i == 0)
        {
            minX = maxX = x;
            minY = maxY = y;
        }
        else
        {
            if (x < minX) minX = x;
            if (x > maxX) maxX = x;
            if (y < minY) minY = y;
            if (y > maxY) maxY = y;
        }
        dst.x = x;
        dst.y = y;
        dst.z = src.z;
        dst.diffuse = ScaleRGBA8ByCoverage(dwColorRGBA, src.diffuse);
        dst.u = src.u;
        dst.v = src.v;
        dst.u2 = src.u2;
        dst.v2 = src.v2;
    }

    const CMilRectF *prcClip = m_clipStack.m_stack.GetTopByReference();
    if (prcClip && (maxX <= prcClip->left - 1.0f || minX >= prcClip->right + 1.0f ||
                    maxY <= prcClip->top - 1.0f || minY >= prcClip->bottom + 1.0f))
        return S_OK;

    if (!m_pPrimitiveBatch)
    {
        m_pPrimitiveBatch = static_cast<PrimitiveBatch *>(WPF::g_pProcessHeap->AllocClear(sizeof(PrimitiveBatch)));
        if (!m_pPrimitiveBatch)
            return TraceHR(E_OUTOFMEMORY, 42555);
    }

    PrimitiveBatch *pBatch = m_pPrimitiveBatch;
    const MilCompositingMode::Enum compMode = m_renderOptions.compositingMode;
    if (pBatch->cIndices)
    {
        const bool fSameKey = pBatch->pBitmap == pBitmap && pBatch->fMask == fMask && pBatch->fOpaque == fOpaque &&
                              pBatch->compositingMode == compMode &&
                              (!pBitmap || (pBatch->sampling.interpolationMode == sampling.interpolationMode &&
                                            pBatch->sampling.wrapMode == sampling.wrapMode));
        if (!fSameKey || pBatch->cVertices + mesh.cVertices > PrimitiveBatch::c_cMaxVertices ||
            pBatch->cIndices + mesh.cIndices > PrimitiveBatch::c_cMaxIndices)
        {
            HRESULT hr = FlushPrimitiveBatch();
            if (FAILED(hr))
                return hr;
        }
    }

    const UINT uBaseVertex = pBatch->cVertices;
    if (uBaseVertex == 0)
    {
        pBatch->pBitmap = pBitmap;
        if (pBitmap)
            pBitmap->AddRef();
        pBatch->fMask = fMask;
        pBatch->fOpaque = fOpaque;
        pBatch->sampling = sampling;
        pBatch->compositingMode = compMode;
        if (pBitmap)
            mesh.GetTextureBounds(&pBatch->rcTexture);
        else
            pBatch->rcTexture = CMilRectF(0.0f, 0.0f, 0.0f, 0.0f);
    }
    else if (pBitmap)
    {
        CMilRectF rcTex;
        mesh.GetTextureBounds(&rcTex);
        if (rcTex.left < pBatch->rcTexture.left) pBatch->rcTexture.left = rcTex.left;
        if (rcTex.top < pBatch->rcTexture.top) pBatch->rcTexture.top = rcTex.top;
        if (rcTex.right > pBatch->rcTexture.right) pBatch->rcTexture.right = rcTex.right;
        if (rcTex.bottom > pBatch->rcTexture.bottom) pBatch->rcTexture.bottom = rcTex.bottom;
    }

    memcpy(pBatch->rgVertices + uBaseVertex, rgTransformed, mesh.cVertices * sizeof(MilVertexXYZDUV2));
    UINT *pDstIndices = pBatch->rgIndices + pBatch->cIndices;
    for (UINT i = 0; i < mesh.cIndices; ++i)
        pDstIndices[i] = mesh.rgIndices[i] + uBaseVertex;
    pBatch->cVertices += mesh.cVertices;
    pBatch->cIndices += mesh.cIndices;
    return S_OK;
}

// PORT10: OpenDWM (docs/PrimitiveMesh.md, docs/dcomp-plan.md D7c-edges): a DirectComposition primitive's mesh, filled
// with pBitmap sampled at the mesh's texture coordinates (its pixels) as `sampling` says, through pEffects, or without
// a bitmap with *pColor; either times the vertices' coverage. The bounds pass takes the mesh's bounds as a rectangle.
HRESULT CDrawingContext::FillPrimitiveMesh(const PrimitiveMesh &mesh, IMILBitmapSource *pBitmap,
                                           IMILEffectList *pEffects, const MilBitmapSampling &sampling,
                                           const D3DCOLORVALUE *pColor)
{
    DrawEventScope drawEvent(this, 1);
    HRESULT hr = S_OK;
    const D3DCOLORVALUE white = {1.0f, 1.0f, 1.0f, 1.0f};
    if (IsBounding())
    {
        CMilRectF rc;
        mesh.GetBounds(&rc);
        CShape shape;
        IFC(shape.AddRect(rc, nullptr), 42531);
        ApplyRenderState();
        LocalMILObject<CImmediateBrushRealizer> realizer;
        realizer.SetSolidColorBrush(&white);
        IFC(m_pRenderTarget->DrawPath(&m_contextState, nullptr, &shape, nullptr, &realizer), 42532);
        goto Cleanup;
    }
    if (!pEffects)
    {
        const CBaseMatrix *pTop = m_matrixStack.GetTopByReference();
        if (CanBatchPrimitive(pTop ? *pTop : IdentityMatrix))
        {
            if (!pBitmap)
            {
                const D3DCOLORVALUE *pc = pColor ? pColor : &white;
                if (!(pc->a > 0.0f) && m_renderOptions.compositingMode == MilCompositingMode::SourceOver)
                    return S_OK;
                const DWORD dwColor = SwapRedBlue8(Convert_MilColorF_scRGB_To_Premultiplied_MilColorB_sRGB(pc));
                return AppendPrimitiveToBatch(mesh, nullptr, false, false, sampling, dwColor);
            }
            return AppendPrimitiveToBatch(mesh, pBitmap, false, false, sampling, 0xFFFFFFFFu);
        }
    }
    IFC(FlushPrimitiveBatch(), 42530);
    if (!pBitmap)
    {
        ApplyRenderState();
        LocalMILObject<CImmediateBrushRealizer> realizer;
        realizer.SetSolidColorBrush(pColor ? pColor : &white);
        IFC(::FillPrimitiveMesh(m_pRenderTarget, &m_contextState, mesh, &realizer), 42533);
        goto Cleanup;
    }
    if (!m_pBitmapBrush)
        IFC(CMILBrushBitmap::Create(nullptr, nullptr, &m_pBitmapBrush), 42534);
    {
        const MilBitmapInterpolationMode::Enum saved = m_renderOptions.interpolationMode;
        m_renderOptions.interpolationMode = sampling.interpolationMode;
        ApplyRenderState();
        {
            CMILBrushBitmapLocalSetterWrapper wrapper(m_pBitmapBrush, pBitmap,
                                                      TMILFlagsEnum<MilSourceModification::FlagsEnum>(0), nullptr,
                                                      sampling.wrapMode, &IdentityMatrix, XSpaceIsWorldSpace);
            LocalMILObject<CImmediateBrushRealizer> realizer;
            realizer.SetMILBrush(m_pBitmapBrush, pEffects, false);
            hr = ::FillPrimitiveMesh(m_pRenderTarget, &m_contextState, mesh, &realizer);
        }
        m_renderOptions.interpolationMode = saved;
        IFC(hr, 42535);
    }
Cleanup:
    return hr;
}

HRESULT CDrawingContext::FillPrimitiveMeshLayer(const PrimitiveMesh &mesh, IMILBitmapSource *pBitmap, bool fMask,
                                                bool fOpaque, const float (&rgColor)[3], float alpha,
                                                const MilBitmapSampling &sampling)
{
    if (!pBitmap || !(alpha > 0.0f))
        return S_OK;
    if (IsBounding())
        return FillPrimitiveMesh(mesh, pBitmap, nullptr, sampling, nullptr);
    const CBaseMatrix *pTop = m_matrixStack.GetTopByReference();
    if (CanBatchPrimitive(pTop ? *pTop : IdentityMatrix))
    {
        const DWORD dwColor = PackPremultipliedSRGBToRGBA8(rgColor[0], rgColor[1], rgColor[2], alpha);
        return AppendPrimitiveToBatch(mesh, pBitmap, fMask, fOpaque, sampling, dwColor);
    }

    // Fallback for non-sRGB targets, projective transforms, or non-hardware targets: build the colour transform.
    HRESULT hr = S_OK;
    IMILEffectList *pEffects = nullptr;
    const bool fTint = rgColor[0] < 1.0f || rgColor[1] < 1.0f || rgColor[2] < 1.0f;
    if (fMask || fTint || fOpaque || alpha < 1.0f)
        IFC(MILCreateEffectList(&pEffects), 42556);
    if (fMask || fTint || fOpaque)
    {
        MilColorTransform transform = {};
        for (UINT i = 0; i < 3; ++i)
        {
            if (fMask)
                transform.m[3][i] = rgColor[i] * alpha;
            else
                transform.m[i][i] = rgColor[i] * alpha;
        }
        if (fOpaque)
            transform.m[4][3] = alpha;
        else
            transform.m[3][3] = alpha;
        IFC(pEffects->Add(CLSID_MILEffectColorTransform, sizeof(transform), &transform), 42557);
    }
    else if (alpha < 1.0f)
    {
        IFC(pEffects->Add(CLSID_MILEffectAlphaScale, sizeof(alpha), &alpha), 42558);
    }
    IFC(FillPrimitiveMesh(mesh, pBitmap, pEffects, sampling, nullptr), 42559);
Cleanup:
    if (pEffects)
        pEffects->Release();
    return hr;
}

// 0x7FF4E0C411C CDrawingContext::DrawBitmap
HRESULT CDrawingContext::DrawBitmap(IMILBitmapSource *pBitmap, const MilRectF *prcSource, const MilRectF *prcDest, int order,
                                    TMILFlagsEnum<MilSourceModification::FlagsEnum> flags)
{
    DrawEventScope drawEvent(this, 0);
    HRESULT hr = S_OK;
    IMILEffectList *pEffects = nullptr;
    if (prcDest->right - prcDest->left >= 2.220446e-16f && prcDest->bottom - prcDest->top >= 2.220446e-16f)
    {
        if (g_fTranslucent_DrawBitmap)
        {
            float rScale = g_fTranslucent_Draw_Scale;
            hr = MILCreateEffectList(&pEffects);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 1379);
                return hr;
            }
            hr = pEffects->Add(CLSID_MILEffectAlphaScale, sizeof(rScale), &rScale);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 1380);
                pEffects->Release();
                return hr;
            }
        }

        hr = DrawBitmapWithPartialOcclusion(pBitmap, prcSource, prcDest, pEffects, order, flags);
        if (FAILED(hr))
            DoStackCapture(hr, 1388);
        if (pEffects)
            pEffects->Release();
    }
    return hr;
}

// 0x7FF4E0C4214 CDrawingContext::DrawBitmapWithPartialOcclusion
// Under an axis-aligned transform, only what is not occluded is drawn, in up to four pieces in world space.
HRESULT CDrawingContext::DrawBitmapWithPartialOcclusion(IMILBitmapSource *pBitmap, const MilRectF *prcSource,
                                                        const MilRectF *prcDest, IMILEffectList *pEffects, int order,
                                                        TMILFlagsEnum<MilSourceModification::FlagsEnum> flags)
{
    HRESULT hr = S_OK;
    bool fPushed = false;
    CCompoundShapeNoRef compound;
    CParallelogram rectangle;
    CParallelogram rgPieces[4];
    CMilRectF rcSource(*prcSource), rcDest(*prcDest);
    CBaseMatrix matAffine;
    matAffine.InferAffineMatrix(rcSource, rcDest);

    CBaseMatrix matWorld;
    const CBaseMatrix *pFillMatrix = &matAffine;
    CShapeBase *pFillShape = &rectangle;
    bool fDraw = true;

    if ((m_flags & 4) && m_pOcclusion && m_contextState.m_worldToDevice.Is2DAxisAlignedPreserving())
    {
        CParallelogram *rgpPieces[4] = {&rgPieces[0], &rgPieces[1], &rgPieces[2], &rgPieces[3]};
        CBaseMatrix matTop;
        m_matrixStack.Top(&matTop);
        matWorld.SetToMultiplyResult(matAffine, matTop);

        CMilRectF rcWorld, rcClip;
        matTop.Transform2DBounds(rcDest, rcWorld);
        GetClipBoundsWorld(&rcClip);
        rcWorld.Intersect(rcClip);
        if (rcWorld.left >= rcWorld.right || rcWorld.top >= rcWorld.bottom)
            return hr;

        bool fReduced = false;
        UINT cPieces = 0;
        hr = m_pOcclusion->m_pOccluders->ComputeVisibleRegion(&rcWorld, order, m_pOcclusion->m_rGlassInflate, &fReduced, rgpPieces, &cPieces);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 1533);
            return hr;
        }

        if (fReduced)
        {
            if (!cPieces)
                return hr;

            hr = PushTransform(&IdentityMatrix, false);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 1561);
                return hr;
            }
            fPushed = true;

            hr = compound.SetShapeDatasNoRef(reinterpret_cast<CShapeBase **>(rgpPieces), cPieces);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 1565);
                PopTransform();
                return hr;
            }
            pFillMatrix = &matWorld;
            pFillShape = &compound;
            fDraw = true;
        }
    }

    if (pFillShape == &rectangle)
        rectangle.m_figure.Set(rcDest);

    hr = FillShapeWithBitmap(pBitmap, pFillMatrix, pFillShape, pEffects, flags, nullptr, (MilBitmapWrapMode::Enum)0);
    if (FAILED(hr))
        DoStackCapture(hr, 1591);
    if (fPushed)
        PopTransform();
    return hr;
}

// 0x7FF4E148F30 CDrawingContext::DrawBitmap
HRESULT CDrawingContext::DrawBitmap(CMilSlaveResource *pBitmap)
{
    return DrawBitmap(pBitmap, (MilBitmapWrapMode::Enum)0);
}

// 0x7FF4E148F3C CDrawingContext::DrawBitmap
HRESULT CDrawingContext::DrawBitmap(CMilSlaveResource *pBitmap, MilBitmapWrapMode::Enum wrapMode)
{
    DrawEventScope drawEvent(this, 0);
    IMILBitmapSource *pSource = nullptr;
    CParallelogram parallelogram;
    CMilRectF rcBounds;
    HRESULT hr = GetBitmapSource(pBitmap, &rcBounds, &pSource);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 1867);
    }
    else
    {
        parallelogram.m_figure.Set(rcBounds);
        if (!pSource)
            return hr;
        hr = FillShapeWithBitmap(pSource, &IdentityMatrix, &parallelogram, nullptr,
                                 TMILFlagsEnum<MilSourceModification::FlagsEnum>(0), nullptr, wrapMode);
        if (FAILED(hr))
            DoStackCapture(hr, 1888);
    }
    if (pSource)
        pSource->Release();
    return hr;
}

// 0x7FF4E11B000 CDrawingContext::DrawImage
HRESULT CDrawingContext::DrawImage(CMilSlaveResource *pImage, const MilPointAndSizeD *prc, CMilSlaveResource *pRectAnimations)
{
    DrawEventScope drawEvent(this, 4);
    IMILBitmapSource *pBitmap = nullptr;
    MilPointAndSizeD rc;
    HRESULT hr = GetRectCurrentValue(prc, pRectAnimations, &rc);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 1293);
        return hr;
    }

    {
        CMilRectF rcDest;
        rcDest.left = (float)rc.X;
        rcDest.top = (float)rc.Y;
        rcDest.right = (float)(rc.Width + rc.X);
        rcDest.bottom = (float)(rc.Height + rc.Y);

        CMilRectF rcSource;
        hr = GetBitmapSource(pImage, &rcSource, &pBitmap);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 1301);
        }
        else
        {
            if (!pBitmap)
                return hr;
            hr = DrawBitmap(pBitmap, &rcSource, &rcDest, m_order, TMILFlagsEnum<MilSourceModification::FlagsEnum>(0));
            if (FAILED(hr))
                DoStackCapture(hr, 1308);
        }
    }
    if (pBitmap)
        pBitmap->Release();
    return hr;
}

// 0x7FF4E0CBB10 CDrawingContext::GetBrushRealizer
// With no brush the null brush, and for a bounds target always the null brush: it only asks whether there is one.
HRESULT CDrawingContext::GetBrushRealizer(CMilSlaveResource *pBrush, const BrushContext *pBrushContext, CBrushRealizer **ppRealizer)
{
    HRESULT hr = S_OK;
    CBrushRealizer *pRealizer = nullptr;
    if (IsBounding())
    {
        if (pBrush)
        {
            pRealizer = m_pNullBrush;
            pRealizer->AddRef();
        }
    }
    else if (!pBrush)
    {
        pRealizer = m_pNullBrush;
        pRealizer->AddRef();
    }
    else
    {
        CMilBrushDuce *pBrushDuce;
        hr = GetTypeSpecificResource<CMilBrushDuce>(pBrush, TYPE_BRUSH, &pBrushDuce);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 4727);
            return hr;
        }
        hr = pBrushDuce->GetRealizer(pBrushContext, &pRealizer);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 4732);
            return hr;
        }
    }
    *ppRealizer = pRealizer;
    return hr;
}

// 0x7FF4E0D67A0 CDrawingContext::DrawRectangle
HRESULT CDrawingContext::DrawRectangle(const MilPointAndSizeD &rc, CMilBrushDuce *pBrush, CMilSlaveResource *pRectAnimations)
{
    DrawEventScope drawEvent(this, 2);
    MilPointAndSizeD rcValue;
    HRESULT hr = GetRectCurrentValue(&rc, pRectAnimations, &rcValue);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 661);
        return hr;
    }

    if (rcValue.Width >= 0.0 && rcValue.Height >= 0.0)
    {
        CRectangle rectangle;
        CMilRectF rcFloat;
        rcFloat.left = (float)rcValue.X;
        rcFloat.top = (float)rcValue.Y;
        rcFloat.right = (float)(rcValue.Width + rcValue.X);
        rcFloat.bottom = (float)(rcValue.Height + rcValue.Y);
        hr = rectangle.m_figure.Set(rcFloat, 0.0f);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 339);
            DoStackCapture(hr, 668);
            return hr;
        }
        hr = DrawShape(&rectangle, pBrush);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 675);
            return hr;
        }
    }
    return hr;
}

// 0x7FF4E1497EC CDrawingContext::DrawRectangle
HRESULT CDrawingContext::DrawRectangle(D3DCOLORVALUE *pColor, MilPointAndSizeF *prc)
{
    HRESULT hr = FlushPrimitiveBatch();
    if (FAILED(hr))
    {
        DoStackCapture(hr, 42549);
        return hr;
    }
    CShape shape;
    ApplyRenderState();
    hr = shape.AddRectangle(prc->X, prc->Y, prc->Width, prc->Height);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 4655);
        return hr;
    }

    LocalMILObject<CImmediateBrushRealizer> realizer;
    realizer.SetSolidColorBrush(pColor);
    hr = m_pRenderTarget->DrawPath(&m_contextState, nullptr, &shape, nullptr, &realizer);
    if (FAILED(hr))
        DoStackCapture(hr, 4665);
    return hr;
}

// 0x7FF4E149904 CDrawingContext::DrawRectangleOverlay
HRESULT CDrawingContext::DrawRectangleOverlay(CMilRectF *prc)
{
    MilPointAndSizeF rc;
    rc.X = prc->left;
    rc.Y = prc->top;
    rc.Width = prc->right - prc->left;
    rc.Height = prc->bottom - prc->top;
    D3DCOLORVALUE color = g_DirtyRegionColors[g_DirtyRegionColor];
    HRESULT hr = DrawRectangle(&color, &rc);
    if (SUCCEEDED(hr))
        g_DirtyRegionColor = (g_DirtyRegionColor + 1) % 3;
    else
        DoStackCapture(hr, 5704);
    return hr;
}

// PORT10: OpenDWM: 10240's CDrawingContext::RedrawVisual (0x1800F5304; docs/dcomp-plan.md D7b), called by PostSubgraph
// (10240: 0x1800DC4F0) for a visual of redraw-region mode while Render redraws a dirty rectangle of the frame. What of
// that rectangle the visual covers is filled with the frame's redraw-region colour (CComposition::
// CurrentRedrawRegionColor): its bounds in the world, clipped as its parent clips, rounded out to whole pixels. The
// visual's own transform, clip and layer are already popped, so the fill is over its content, in its parent's.
HRESULT CDrawingContext::DrawRedrawRegion(CMilVisual *pVisual)
{
    CMilRectF rcLocal = pVisual->m_rcBounds;
    CMilRectF rcWorld, rcOccluderTest;
    if (!GetClippedWorldSpaceBounds(&rcLocal, &rcWorld, &rcOccluderTest))
        return S_OK;
    CMilRectF rcFill(floorf(rcWorld.left), floorf(rcWorld.top), ceilf(rcWorld.right), ceilf(rcWorld.bottom));
    if (!rcFill.Intersect(*m_prcRedrawRegionDirty))
        return S_OK;

    const D3DCOLORVALUE color = m_pComposition->CurrentRedrawRegionColor();
    D3DCOLORVALUE fill = Convert_MilColorF_sRGB_To_MilColorF_scRGB(color);
    MilPointAndSizeF rc = {rcFill.left, rcFill.top, rcFill.right - rcFill.left, rcFill.bottom - rcFill.top};
    CMILMatrix matIdentity;
    matIdentity.SetToIdentity();
    HRESULT hr = PushTransform(&matIdentity, false);    // the world's pixels
    if (FAILED(hr))
    {
        DoStackCapture(hr, 41901);
        return hr;
    }
    hr = DrawRectangle(&fill, &rc);
    PopTransform();
    if (FAILED(hr))
        DoStackCapture(hr, 41902);
    return hr;
}

// 0x7FF4E0D86E0 CDrawingContext::DrawGeometry
HRESULT CDrawingContext::DrawGeometry(CMilBrushDuce *pBrush, CMilGeometryDuce *pGeometry)
{
    DrawEventScope drawEvent(this, 3);
    CShapeBase *pShape = nullptr;
    HRESULT hr = GetGeometryCurrentValue(pGeometry, &pShape);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 1005);
    }
    else if (pShape)
    {
        hr = DrawShape(pShape, pBrush);
        if (FAILED(hr))
            DoStackCapture(hr, 1014);
    }
    if (hr == MILERR_NOTHING_TO_DRAW)
        hr = S_OK;
    return hr;
}

// 0x7FF4E0CBF44 CDrawingContext::DrawShape
HRESULT CDrawingContext::DrawShape(CShapeBase *pShape, CMilBrushDuce *pBrush)
{
    HRESULT hr = S_OK;
    bool fPushedOpacity = false;

    if (IsBounding())
    {
        hr = FillAndStrokeShapeForBounds(pShape, pBrush);
        if (FAILED(hr))
            DoStackCapture(hr, 1066);
    }
    else
    {
        if (g_fTranslucent_DrawShape)
        {
            double rOpacity = 0.5;
            hr = PushOpacity(rOpacity, nullptr);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 1075);
                goto Done;
            }
            fPushedOpacity = true;
        }

        if (pBrush)
        {
            CMilRectF rcBounds;
            MilPointAndSizeD rcParams;
            if (pBrush->NeedsBounds(&m_brushContext))
            {
                hr = pShape->GetTightBoundsNoBadNumber(rcBounds, nullptr, 0.0, false, true);
                if (FAILED(hr))
                {
                    DoStackCapture(hr, 1088);
                    goto Pop;
                }
                rcParams.X = rcBounds.left;
                rcParams.Y = rcBounds.top;
                rcParams.Width = rcBounds.right - rcBounds.left;
                rcParams.Height = rcBounds.bottom - rcBounds.top;
            }
            else
            {
                rcBounds = CMilRectF(0.0f, 0.0f, 0.0f, 0.0f);
                rcParams.X = 0.0;
                rcParams.Y = 0.0;
                rcParams.Width = -1.0;
                rcParams.Height = -1.0;
            }

            hr = FillOrStrokeShape(pShape, &rcParams, &rcBounds, pBrush);
            if (FAILED(hr))
                DoStackCapture(hr, 1103);
        }

    Pop:
        if (fPushedOpacity)
        {
            HRESULT hrPop = Pop();
            if (FAILED(hrPop) && SUCCEEDED(hr))
                hr = hrPop;
        }
    }

Done:
    if (hr == MILERR_NOTHING_TO_DRAW)
        hr = S_OK;
    return hr;
}

// 0x7FF4E0CC080 CDrawingContext::FillOrStrokeShape
HRESULT CDrawingContext::FillOrStrokeShape(CShapeBase *pShape, const MilPointAndSizeD *prcParams, const CMilRectF *prcBounds,
                                           CMilSlaveResource *pBrush)
{
    HRESULT hr = S_OK;
    CBrushRealizer *pRealizer = nullptr;
    if (prcBounds->right < prcBounds->left || prcBounds->bottom < prcBounds->top)
        return hr;

    hr = GetBrushRealizer(pBrush, &m_brushContext, &pRealizer);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 1182);
    }
    else
    {
        m_brushContext.rcBoundsD = *prcParams;
        m_brushContext.rcBounds = *prcBounds;
        hr = m_pRenderTarget->DrawPath(&m_contextState, &m_brushContext, pShape, nullptr, pRealizer);
        if (SUCCEEDED(hr))
            CheckForDrawingWithProtectedImageBrush(pBrush);
        else
            DoStackCapture(hr, 1197);
    }

    if (pRealizer)
    {
        pRealizer->FreeRealizationResources();
        pRealizer->Release();
    }
    return hr;
}

// 0x7FF4E0CC19C CDrawingContext::CheckForDrawingWithProtectedImageBrush
bool CDrawingContext::CheckForDrawingWithProtectedImageBrush(CMilSlaveResource *pBrush)
{
    if (pBrush->IsOfType(TYPE_IMAGEBRUSH) && static_cast<CMilImageBrushDuce *>(pBrush)->m_fProtectedContent)
    {
        m_flags2 |= 8;
        return true;
    }
    return false;
}

// 0x7FF4E0E3170 CDrawingContext::FillAndStrokeShapeForBounds
HRESULT CDrawingContext::FillAndStrokeShapeForBounds(CShapeBase *pShape, CMilBrushDuce *pBrush)
{
    CBrushRealizer *pRealizer = nullptr;
    HRESULT hr = GetBrushRealizer(pBrush, &m_brushContext, &pRealizer);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 1233);
    }
    else
    {
        hr = m_pRenderTarget->DrawPath(&m_contextState, nullptr, pShape, nullptr, pRealizer);
        if (FAILED(hr))
            DoStackCapture(hr, 1240);
    }
    if (pRealizer)
    {
        pRealizer->FreeRealizationResources();
        pRealizer->Release();
    }
    return hr;
}

// 0x7FF4E0D3C94 CDrawingContext::DrawMesh2D
HRESULT CDrawingContext::DrawMesh2D(CMilGeometry2DDuce *pGeometry, CMilImageSource *pImage)
{
    DrawEventScope drawEvent(this, 7);
    HRESULT hr = S_OK;
    IMILBitmapSource *pBitmap = nullptr;
    if (!pGeometry || !pImage)
        return hr;

    UINT cVertices = pGeometry->GetVertexCount();
    UINT cIndices = pGeometry->GetIndexCount();
    if (cVertices && cIndices)
    {
        hr = pImage->GetBitmapSource(&pBitmap);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 2099);
        }
        else
        {
            if (!pBitmap)
                return hr;
            hr = m_pRenderTarget->DrawMesh2D(&m_contextState, pGeometry, pBitmap);
            if (FAILED(hr))
                DoStackCapture(hr, 2105);
        }
    }
    if (pBitmap)
        pBitmap->Release();
    return hr;
}

// 0x7FF4E0D4C70 CDrawingContext::DrawGlyphRun
HRESULT CDrawingContext::DrawGlyphRun(CMilBrushDuce *pBrush, CGlyphRunResource *pGlyphRun)
{
    DrawEventScope drawEvent(this, 5);
    HRESULT hr = S_OK;
    CBrushRealizer *pRealizer = nullptr;
    if (!pGlyphRun || !pGlyphRun->m_cRealizations)
        return hr;

    CRectF<CoordinateSpace::LocalRenderingHPC> rcBounds;
    pGlyphRun->GetBounds(&rcBounds, &m_contextState.m_worldToDevice);
    if (!(rcBounds.left < rcBounds.right) || !(rcBounds.top < rcBounds.bottom))
        return hr;

    hr = GetBrushRealizer(pBrush, &m_brushContext, &pRealizer);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 1951);
    }
    else
    {
        DrawGlyphsParameters parameters;
        parameters.pContextState = &m_contextState;
        parameters.pBrushContext = &m_brushContext;
        parameters.pGlyphRun = pGlyphRun;
        parameters.pBrushRealizer = pRealizer;
        m_brushContext.rcBoundsD.X = rcBounds.left;
        m_brushContext.rcBoundsD.Y = rcBounds.top;
        m_brushContext.rcBoundsD.Width = rcBounds.right - rcBounds.left;
        m_brushContext.rcBoundsD.Height = rcBounds.bottom - rcBounds.top;
        m_brushContext.rcBounds = rcBounds;
        parameters.fClearType = (m_flags2 & 1) != 0;

        CMilRectF rcDevice;
        m_contextState.m_worldToDevice.Transform2DBounds(rcBounds, rcDevice);
        if (rcDevice.left < rcDevice.right && rcDevice.top < rcDevice.bottom)
        {
            if (!IsBounding())
            {
                rcDevice.left = rcDevice.left + (0.0f - g_fTranslucent_Draw_Scale);
                rcDevice.right = rcDevice.right + g_fTranslucent_Draw_Scale;
                rcDevice.top = rcDevice.top + (0.0f - g_fTranslucent_Draw_Scale);
                rcDevice.bottom = rcDevice.bottom + g_fTranslucent_Draw_Scale;
            }
            ETW_EVENT(Template_ffff, EVTDESC_ETWGUID_DRAWEVENT, rcDevice.left, rcDevice.top, rcDevice.right, rcDevice.bottom);
            parameters.rcBounds = rcDevice;
            hr = m_pRenderTarget->DrawGlyphs(parameters);
            if (FAILED(hr))
                DoStackCapture(hr, 1988);
        }
    }

    if (pRealizer)
    {
        pRealizer->FreeRealizationResources();
        pRealizer->Release();
    }
    return hr;
}

// 0x7FF4E0C8EE0 CDrawingContext::DrawGlass
// Inside a layer, or for opaque glass, the four sheets are filled with a colour. Otherwise they are blurred, reduced
// to their visible pieces when the occluders allow it.
HRESULT CDrawingContext::DrawGlass(CMilGeometryDuce *pGeometry1, CMilGeometryDuce *pGeometry2, CMilGeometryDuce *pGeometry3,
                                   CMilGeometryDuce *pGeometry4, const CCapturedGlassColorizationParameters *pColorization)
{
    DrawEventScope drawEvent(this, 6);
    HRESULT hr;
    bool fPushed = false;
    CShapeBase *rgpShapes[4];

    hr = GetGeometryCurrentValue(pGeometry1, &rgpShapes[0]);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 764);
        return hr;
    }
    hr = GetGeometryCurrentValue(pGeometry2, &rgpShapes[1]);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 765);
        return hr;
    }
    hr = GetGeometryCurrentValue(pGeometry3, &rgpShapes[2]);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 766);
        return hr;
    }
    hr = GetGeometryCurrentValue(pGeometry4, &rgpShapes[3]);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 767);
        return hr;
    }

    bool fOpaque = (m_flags & 0x10) != 0 || pColorization->IsGlassFullyOpaque();
    if ((m_flags & 8) || fOpaque)
    {
        LocalMILObject<CImmediateBrushRealizer> realizer;
        D3DCOLORVALUE color;
        pColorization->GetEffectivescRGBBlendColor(fOpaque, &color);
        realizer.SetSolidColorBrush(&color);

        CCompoundShapeNoRef compound;
        hr = compound.SetShapeDatasNoRef(rgpShapes, 4);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 948);
            return hr;
        }
        if (!compound.m_fIsEmpty)
        {
            hr = m_pRenderTarget->DrawPath(&m_contextState, nullptr, &compound, nullptr, &realizer);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 956);
                return hr;
            }
        }
    }
    else
    {
        // Each sheet gives at most ten pieces.
        CParallelogram rgPieces[4][10];
        CParallelogram *rgpPieces[4][10];
        for (UINT i = 0; i < 4; i++)
        {
            for (UINT j = 0; j < 10; j++)
                rgpPieces[i][j] = &rgPieces[i][j];
        }
        CCompoundShapeNoRef rgCompound[4];
        CShapeBase *rgpBlur[4] = {rgpShapes[0], rgpShapes[1], rgpShapes[2], rgpShapes[3]};

        CBaseMatrix matTop;
        m_matrixStack.Top(&matTop);
        if (m_pOcclusion && (m_flags & 4) && matTop.Is2DAxisAlignedPreserving())
        {
            UINT rgcPieces[4];
            bool fReduced = false;
            UINT i;
            for (i = 0; i < 4; i++)
            {
                rgcPieces[i] = 0;
                CShapeBase *pShape = rgpShapes[i];
                if (pShape && pShape->GetFigureCount())
                {
                    if (pShape->GetFigureCount() > 5)
                    {
                        fReduced = false;
                        break;
                    }
                    hr = m_pOcclusion->m_pOccluders->ComputeVisibleGlassRegion(
                        pShape, 5, static_cast<const CMILMatrix *>(&matTop), m_order, m_pOcclusion->m_rGlassInflate,
                        rgpPieces[i], &rgcPieces[i], &fReduced);
                    if (FAILED(hr))
                    {
                        DoStackCapture(hr, 869);
                        return hr;
                    }
                    if (!fReduced)
                        break;
                }
            }

            if (fReduced)
            {
                for (i = 0; i < 4; i++)
                {
                    if (rgcPieces[i])
                    {
                        hr = rgCompound[i].SetShapeDatasNoRef(reinterpret_cast<CShapeBase **>(rgpPieces[i]), rgcPieces[i]);
                        if (FAILED(hr))
                        {
                            DoStackCapture(hr, 891);
                            return hr;
                        }
                        rgpBlur[i] = &rgCompound[i];
                    }
                    else
                    {
                        rgpBlur[i] = nullptr;
                    }
                }

                hr = PushTransform(&IdentityMatrix, false);
                if (FAILED(hr))
                {
                    DoStackCapture(hr, 903);
                    return hr;
                }
                fPushed = true;
                ApplyRenderState();
            }
        }

        hr = m_pRenderTarget->BlurShapes(&m_contextState, rgpBlur[0], rgpBlur[1], rgpBlur[2], rgpBlur[3], pColorization);
        if (FAILED(hr))
            DoStackCapture(hr, 914);
    }

    if (fPushed)
        PopTransform();
    return hr;
}

// OpenDWM: 19041 Acrylic/backdrop blur drawn with Windows 7's glass blur (docs/win10-19041-plan.md §4 Decision #2), as
// udwm draws an accent of state 3 without its environment map (docs/accent-plan.md section 9, decided 2026-12-18; udwm
// CTopLevelWindow::UpdateAccent): tinted, the brush's colour at its alpha (opaque when transparency is off) over the
// blur, as state 3 with flag 2; untinted, an active window's glass in the user's colorization. udwm sends the glass
// (CComposition::Composition_SetBackdropGlass); until it does, an untinted backdrop is a quarter of dark grey.
// rOpacity, the content's opacity, scales the tint; the blur stays. fWindow (19041's host backdrop brush): the blur is of
// what lies behind the window the walk is in, which the target keeps from the window's PreSubgraph on (section 10).
HRESULT CDrawingContext::DrawBackdropBlur(const CMilRectF &rc, const D3DCOLORVALUE *pTint, float rOpacity, bool fWindow)
{
    if (!(rc.right > rc.left) || !(rc.bottom > rc.top) || !(rOpacity > 0.0f))
        return S_OK;

    HRESULT hr = FlushPrimitiveBatch();
    if (FAILED(hr))
        return TraceHR(hr, 44330);

    CRectangle rect;
    MilRectF milRc = {rc.left, rc.top, rc.right, rc.bottom};
    hr = rect.m_figure.Set(milRc, 0.0f);
    if (FAILED(hr))
        return TraceHR(hr, 44331);

    const MILCMD_COMPOSITION_SETBACKDROPGLASS *pGlass = m_pComposition->GetBackdropGlass();
    CCapturedGlassColorizationParameters colorization = {};
    D3DCOLORVALUE glassScRGB, afterglowScRGB = {0.0f, 0.0f, 0.0f, 0.0f};
    float glassWeight, afterglowWeight = 0.0f, blurWeight;
    if (pTint)
    {
        glassScRGB = Convert_MilColorF_sRGB_To_MilColorF_scRGB(*pTint);
        glassWeight = pGlass && pGlass->fOpaqueBlend ? 1.0f : pTint->a;
        blurWeight = 1.0f - glassWeight;
    }
    else if (pGlass)
    {
        glassScRGB = pGlass->glassColor;
        afterglowScRGB = pGlass->afterglowColor;
        glassWeight = pGlass->colorBalance;
        afterglowWeight = pGlass->afterglowBalance;
        blurWeight = pGlass->blurBalance;
    }
    else
    {
        glassScRGB = D3DCOLORVALUE{0.1f, 0.1f, 0.1f, 0.25f};
        glassWeight = 0.25f;
        blurWeight = 0.75f;
    }
    // Clamped as CMilSlaveRenderData::DrawGlass clamps a record's balances; what the content's opacity takes off the
    // colours goes to the blur.
    const float c_maxWeight = 1.2f;
    glassWeight = glassWeight > 0.0f ? (glassWeight < c_maxWeight ? glassWeight : c_maxWeight) : 0.0f;
    afterglowWeight = afterglowWeight > 0.0f ? (afterglowWeight < c_maxWeight ? afterglowWeight : c_maxWeight) : 0.0f;
    blurWeight = blurWeight > 0.0f ? (blurWeight < c_maxWeight ? blurWeight : c_maxWeight) : 0.0f;
    const float opacity = rOpacity < 1.0f ? rOpacity : 1.0f;
    colorization.m_glassWeight = glassWeight * opacity;
    colorization.m_afterglowWeight = afterglowWeight * opacity;
    colorization.m_opacityTerm = blurWeight * opacity + (1.0f - opacity);
    colorization.SetscRGBGlassColor(&glassScRGB);
    colorization.SetscRGBAfterglowColor(&afterglowScRGB);

    const BackdropScope *pScope =
        (fWindow && m_backdropStack.GetCount() > m_backdropBase) ? m_backdropStack.GetTopByReference() : nullptr;
    const CMilColorBrushDuce *pSolidBackdrop =
        (pScope && !pScope->fCaptured && pScope->pVisual->m_pBackgroundTreatment &&
         pScope->pVisual->m_pBackgroundTreatment->IsOfType(TYPE_COLORBRUSH))
            ? static_cast<const CMilColorBrushDuce *>(pScope->pVisual->m_pBackgroundTreatment)
            : nullptr;

    ApplyRenderState();
    bool fOpaque = (m_flags & 0x10) != 0 || colorization.IsGlassFullyOpaque();
    if ((m_flags & 8) || IsBounding() || fOpaque || pSolidBackdrop)
    {
        LocalMILObject<CImmediateBrushRealizer> realizer;
        D3DCOLORVALUE color;
        if (pSolidBackdrop && !((m_flags & 8) || IsBounding() || fOpaque))
        {
            const D3DCOLORVALUE bg = Convert_MilColorF_sRGB_To_MilColorF_scRGB(pSolidBackdrop->m_color);
            const float lum = bg.r * 0.2126f + bg.g * 0.7152f + bg.b * 0.0722f;
            color.r = bg.r * colorization.m_opacityTerm + lum * colorization.m_afterglowScRGB[0] +
                      colorization.m_glassScRGB[0];
            color.g = bg.g * colorization.m_opacityTerm + lum * colorization.m_afterglowScRGB[1] +
                      colorization.m_glassScRGB[1];
            color.b = bg.b * colorization.m_opacityTerm + lum * colorization.m_afterglowScRGB[2] +
                      colorization.m_glassScRGB[2];
            color.a = 1.0f;
        }
        else
        {
            colorization.GetEffectivescRGBBlendColor(fOpaque, &color);
        }
        realizer.SetSolidColorBrush(&color);
        hr = m_pRenderTarget->DrawPath(&m_contextState, nullptr, &rect, nullptr, &realizer);
        if (FAILED(hr))
            return TraceHR(hr, 44332);
    }
    else
    {
        // A window backdrop's blur samples the innermost active capture layer (with none, what is drawn so far).
        m_contextState.m_fWindowBackdrop = pScope && pScope->fCaptured;
        hr = m_pRenderTarget->BlurShapes(&m_contextState, &rect, nullptr, nullptr, nullptr, &colorization);
        m_contextState.m_fWindowBackdrop = false;
        if (FAILED(hr))
            return TraceHR(hr, 44333);
    }
    return S_OK;
}

// 0x7FF4E0E8B0C CDrawingContext::DrawScene3D
HRESULT CDrawingContext::DrawScene3D(CMilScene3DDuce *pScene)
{
    DrawEventScope drawEvent(this, 8);
    HRESULT hr = S_OK;
    if (pScene)
    {
        hr = pScene->RenderScene3D(this, m_pRenderTarget, &m_contextState);
        if (FAILED(hr))
            DoStackCapture(hr, 2031);
    }
    return hr;
}

// 0x7FF4E0E8A04 CDrawingContext::Begin3D
HRESULT CDrawingContext::Begin3D(const CMilRectF &rcViewport, const CMilRectF &rcBounds)
{
    HRESULT hr = FlushPrimitiveBatch();
    if (FAILED(hr))
    {
        DoStackCapture(hr, 42560);
        return hr;
    }
    CMilRectF rcDevice;
    const CBaseMatrix *pTop = m_matrixStack.GetTopByReference();
    if (pTop)
        pTop->Transform2DBounds(rcBounds, rcDevice);
    else
        rcDevice = rcBounds;
    if (rcDevice.right < rcDevice.left || rcDevice.bottom < rcDevice.top)
        rcDevice = CMilRectF::sc_rcInfinite;

    ApplyRenderState();
    CalcHomogeneousClipTo2D(rcViewport, m_contextState.m_worldToDevice, m_contextState.m_mat3DHomogeneousToDevice);
    m_contextState.m_lightData.Reset(false);

    hr = m_pRenderTarget->Begin3D(rcDevice, (m_flags >> 7) == 0, 0.0f);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 350);
    }
    else
    {
        m_contextState.m_f3D = true;
        m_contextState.m_u144 = 4;
        m_contextState.m_worldMatrix.SetToIdentity();
    }
    return hr;
}

// 0x7FF4E0E75BC CDrawingContext::End3D
HRESULT CDrawingContext::End3D()
{
    HRESULT hr = S_OK;
    if (m_contextState.m_f3D)
    {
        m_contextState.m_f3D = false;
        hr = m_pRenderTarget->End3D();
        if (FAILED(hr))
            DoStackCapture(hr, 383);
    }
    return hr;
}

// 0x7FF4E0EB1E0 CDrawingContext::Get3DBrushContext
void CDrawingContext::Get3DBrushContext(const CMilRectF &rcBounds, const CMILMatrix *pMatrix, BrushContext **ppContext)
{
    m_brushContext3D.rcBoundsD.X = rcBounds.left;
    m_brushContext3D.rcBoundsD.Y = rcBounds.top;
    m_brushContext3D.rcBoundsD.Width = rcBounds.right - rcBounds.left;
    m_brushContext3D.rcBoundsD.Height = rcBounds.bottom - rcBounds.top;
    memcpy(&m_brushContext3D.matWorldToSample, pMatrix, sizeof(m_brushContext3D.matWorldToSample));
    m_brushContext3D.rcBounds = rcBounds;
    *ppContext = &m_brushContext3D;
}

// 0x7FF4E112458 CDrawingContext::DrawVisual
// A visual of another tree, walked by a fresh context with this one's transform and options.
HRESULT CDrawingContext::DrawVisual(CMilVisual *pVisual)
{
    HRESULT hr = FlushPrimitiveBatch();
    if (FAILED(hr))
    {
        DoStackCapture(hr, 42561);
        return hr;
    }
    CPreComputeContext *pPreCompute = nullptr;
    CDrawingContext *pContext = nullptr;
    if (!pVisual)
        return hr;

    UINT line;
    hr = CPreComputeContext::Create(m_pComposition, &pPreCompute);
    if (FAILED(hr))
    {
        line = 2150;
        goto Failed;
    }

    hr = CMilCachedVisualImageDuce::PreComputeHelper(pPreCompute, pVisual);
    if (FAILED(hr))
    {
        line = 2152;
        goto Failed;
    }

    hr = CDrawingContext::Create(m_pComposition, &pContext);
    if (FAILED(hr))
    {
        line = 2154;
        goto Failed;
    }

    hr = pContext->BeginFrame(m_pRenderTarget, FALSE, nullptr);
    if (FAILED(hr))
    {
        line = 2159;
        goto Failed;
    }

    {
        CBaseMatrix matTop;
        m_matrixStack.Top(&matTop);
        hr = pContext->PushTransform(static_cast<const CMILMatrix *>(&matTop), true);
        if (FAILED(hr))
        {
            line = 2166;
            goto Failed;
        }

        pContext->m_renderOptions.fPrefilterEnable = m_renderOptions.fPrefilterEnable;
        pContext->m_renderOptions.interpolationMode = m_renderOptions.interpolationMode;
        pContext->m_renderOptions.compositingMode = m_renderOptions.compositingMode;
        pContext->m_flags = (pContext->m_flags & 0x1F) | (m_flags & 0xE0);
        pContext->m_flags2 = (pContext->m_flags2 & ~1) | (m_flags2 & 1);

        CMilRectF rcBounds;
        if (Matrix3D::IsProjective(matTop))     // PORT10: OpenDWM's perspective
            Matrix3D::TransformBounds(matTop, pVisual->m_rcBounds, &rcBounds);
        else
            matTop.Transform2DBounds(pVisual->m_rcBounds, rcBounds);
        // PORT10: only where this context shows; the other one has no clip of its own.
        CMilRectF rcClip;
        GetClipBoundsWorld(&rcClip);
        if (!rcBounds.Intersect(rcClip))
        {
            pContext->EndFrame(true);
            goto Done;
        }
        hr = pContext->DrawVisualTree(pVisual, nullptr, &rcBounds, 0.0f, true);
        if (FAILED(hr))
        {
            line = 2187;
            goto Failed;
        }

        pContext->EndFrame(true);
        if (pContext->m_flags2 & 8)
            m_flags2 |= 8;
        goto Done;
    }

Failed:
    DoStackCapture(hr, line);

Done:
    if (pPreCompute)
        delete pPreCompute;
    if (pContext)
        pContext->Release();
    return hr;
}

// PORT10: OpenDWM (docs/LayerEffects.md): what a redirect visual or a visual surface shows of another visual: its content
// and its children in its clip and effects, without its own offset, transforms and opacity, as 19041's CRedirectedVisualContent::Draw (0x1800DC29C) draws a
// tree of which it is the root. Not in the original.
HRESULT CDrawingContext::DrawVisualContents(CMilVisual *pVisual)
{
    if (!pVisual || !pVisual->EnterNode())
        return S_OK;                        // none, or it holds the visual that shows it
    pVisual->PrepareClipForLayout();
    HRESULT hr = PushEffects(1.0, pVisual->m_pClip, nullptr, nullptr, pVisual->GetFilterEffect(),
                             LayerEffects::Has(*pVisual) ? pVisual : nullptr);
    if (SUCCEEDED(hr))
    {
        hr = pVisual->RenderContent(this);
        for (UINT i = 0; SUCCEEDED(hr) && i < pVisual->GetChildrenCount(); ++i)
            hr = DrawVisual(static_cast<CMilVisual *>(pVisual->GetChildAt(i)));
        PopEffects();
    }
    pVisual->LeaveNode();
    return TraceHR(hr, 44849);
}

// ---------------------------------------------------------------------------------------------------------------------
// PORT10: OpenDWM (docs/dcomp-plan.md D4): DirectComposition's perspective. Not in the original.

namespace
{
// An intermediate a projected content is drawn into: its pixels per unit of the visual's plane, and its largest side.
const float c_rMinProjectedScale = 1.0f / 16.0f;
const float c_rMaxProjectedScale = 4.0f;
const float c_rMaxIntermediateSide = 2048.0f;

// About how many target pixels a unit of rc covers where it covers the most: the longest of its projected edges over its
// side. A plane reaching behind the eye keeps its own units.
float ProjectedScale(const CBaseMatrix &matWorld, const CMilRectF &rc)
{
    MilPoint2F rgCorners[4];
    if (!Matrix3D::TransformRectToQuad(matWorld, rc, rgCorners))
        return 1.0f;
    float rScale = 0.0f;
    for (UINT i = 0; i < 4; ++i)
    {
        const MilPoint2F &a = rgCorners[i];
        const MilPoint2F &b = rgCorners[(i + 1) % 4];
        float rSide = i % 2 ? rc.bottom - rc.top : rc.right - rc.left;
        float rEdge = sqrtf((b.X - a.X) * (b.X - a.X) + (b.Y - a.Y) * (b.Y - a.Y)) / rSide;
        rScale = rEdge > rScale ? rEdge : rScale;
    }
    return rScale;
}

// The projection of Windows 7's 3D path that maps the target's pixels in rcViewport to clip space with a constant depth:
// with it, a mesh's world matrix is its plane's world transform itself (Begin3D maps clip space back to rcViewport).
void SetToTargetToClip(D2DMatrix *pMatrix, const CMilRectF &rcViewport)
{
    float rWidth = rcViewport.right - rcViewport.left;
    float rHeight = rcViewport.bottom - rcViewport.top;
    D2DMatrixIdentity(pMatrix);
    pMatrix->m[0] = 2.0f / rWidth;
    pMatrix->m[5] = -2.0f / rHeight;
    pMatrix->m[10] = 0.0f;
    pMatrix->m[12] = -1.0f - 2.0f * rcViewport.left / rWidth;
    pMatrix->m[13] = 1.0f + 2.0f * rcViewport.top / rHeight;
    pMatrix->m[14] = 0.5f;
}
}

bool CDrawingContext::IsTopProjective() const
{
    const CBaseMatrix *pTop = m_matrixStack.GetTopByReference();
    return pTop && Matrix3D::IsProjective(*pTop);
}

// 19041's walk (0x18007C2FB) compares the plane's side with the nearest reference's (CMilVisual::IsFacingReference), the
// user's above the root. 10240's CVisual::IsBackfaced (0x1801048AC) looks at the effect's 3D transform alone, which
// leaves out only a plane its own transform turns.
bool CDrawingContext::IsBackface() const
{
    const CBaseMatrix *pTop = m_matrixStack.GetTopByReference();
    return pTop && Matrix3D::IsFacingUser(*pTop) != m_fFacing;
}

// A visual's 3D transform or offset with a z (CBaseMatrixStack::PushProjective).
HRESULT CDrawingContext::PushTransform3D(const CMILMatrix *pMatrix)
{
    HRESULT hr = m_matrixStack.PushProjective(pMatrix);
    if (FAILED(hr))
        return TraceHR(hr, 41201);
    hr = PushTransformStackStateAndInvalidate();
    if (FAILED(hr))
        TraceHR(hr, 41202);
    return hr;
}

// The content of a visual whose plane is seen in perspective. Windows 7's 2D pipeline does not divide by w, so the content
// is drawn into an intermediate in its own plane, at about the pixel density it gets on the target, and the intermediate
// is drawn as the plane's quadrilateral by Windows 7's 3D mesh path (Flip3D's), which divides for each pixel. The visual's
// clip and opacity apply around it as for any visual (PushEffects; the clip is projected in PushLayer).
HRESULT CDrawingContext::RenderProjectedContent(CMilVisual *pVisual)
{
    CMilRectF rcContent;
    bool fBlur = false;
    HRESULT hr = pVisual->GetContentBounds(m_pContentBounder, &rcContent, &fBlur);
    if (FAILED(hr))
        return TraceHR(hr, 41211);
    if (rcContent.IsEmpty() || rcContent.IsInfinite())
        return S_OK;

    CBaseMatrix matWorld;
    m_matrixStack.Top(&matWorld);
    CMilRectF rcVisible, rcClip;
    Matrix3D::TransformBounds(matWorld, rcContent, &rcVisible);
    GetClipBoundsWorld(&rcClip);
    if (!rcVisible.Intersect(rcClip))
        return S_OK;

    float rWidth = rcContent.right - rcContent.left;
    float rHeight = rcContent.bottom - rcContent.top;
    float rScale = ProjectedScale(matWorld, rcContent);
    rScale = rScale < c_rMinProjectedScale ? c_rMinProjectedScale : rScale;
    rScale = rScale > c_rMaxProjectedScale ? c_rMaxProjectedScale : rScale;
    float rLargestSide = rWidth > rHeight ? rWidth : rHeight;
    if (rLargestSide * rScale > c_rMaxIntermediateSide)
        rScale = c_rMaxIntermediateSide / rLargestSide;
    UINT cx = static_cast<UINT>(ceilf(rWidth * rScale));
    UINT cy = static_cast<UINT>(ceilf(rHeight * rScale));
    if (!cx || !cy)
        return S_OK;

    CMILMatrix matToIntermediate;
    matToIntermediate.SetToIdentity();
    matToIntermediate.m[0] = rScale;
    matToIntermediate.m[5] = rScale;
    matToIntermediate.m[12] = -rcContent.left * rScale;
    matToIntermediate.m[13] = -rcContent.top * rScale;
    IMILBitmapSource *pBitmap = nullptr;
    hr = RenderContentToIntermediate(pVisual, matToIntermediate, cx, cy, &pBitmap);
    if (SUCCEEDED(hr))
        hr = DrawProjectedBitmap(pBitmap, rcContent, rScale, matWorld, rcVisible);
    if (pBitmap)
        pBitmap->Release();
    return hr;
}

// The visual's content drawn into a new cx x cy intermediate of the target's format, cleared, through matToIntermediate
// (the visual's plane to the intermediate's pixels). The context's target, transform and clip are its own again after.
HRESULT CDrawingContext::RenderContentToIntermediate(CMilVisual *pVisual, const CMILMatrix &matToIntermediate, UINT cx,
                                                     UINT cy, IMILBitmapSource **ppBitmap)
{
    IMILRenderTargetBitmap *pBitmapTarget = nullptr;
    IRenderTargetInternal *pIntermediate = nullptr;
    IRenderTargetInternal *pPrevious = nullptr;
    HRESULT hr = CreateIntermediate(cx, cy, &pBitmapTarget, &pIntermediate);
    if (FAILED(hr))
    {
        TraceHR(hr, 41221);
        goto Cleanup;
    }

    pPrevious = m_pRenderTarget;
    pPrevious->AddRef();
    ChangeRenderTarget(pIntermediate);
    hr = PushTransform(&matToIntermediate, false);
    if (SUCCEEDED(hr))
    {
        hr = PushExactClip(CMilRectF(0.0f, 0.0f, static_cast<float>(cx), static_cast<float>(cy)), 1);
        if (SUCCEEDED(hr))
        {
            hr = pVisual->RenderContent(this);
            PopClip(1);
        }
        PopTransform();
    }
    ChangeRenderTarget(pPrevious);
    if (SUCCEEDED(hr))
        hr = pBitmapTarget->GetBitmapSource(ppBitmap);
    if (FAILED(hr))
        TraceHR(hr, 41222);

Cleanup:
    if (pPrevious)
        pPrevious->Release();
    if (pIntermediate)
        pIntermediate->Release();
    if (pBitmapTarget)
        pBitmapTarget->Release();
    return hr;
}

// pBitmap over rc of the visual's plane as matWorld projects it: a quad mesh of rc's corners, with texture coordinates
// in the bitmap's pixels (rc's corners are at (0, 0) and rc's size times rScale), drawn by Windows 7's 3D path in
// rcVisible's viewport with a projection that makes matWorld the mesh's world matrix. Nothing is culled: the back face
// is the visual's own test (IsBackface).
HRESULT CDrawingContext::DrawProjectedBitmap(IMILBitmapSource *pBitmap, const CMilRectF &rc, float rScale,
                                             const CBaseMatrix &matWorld, const CMilRectF &rcVisible)
{
    IMILMesh3D *pIMesh = nullptr;
    HRESULT hr = CMILMesh3D::Create(nullptr, 4, 6, &pIMesh);
    if (FAILED(hr))
        return TraceHR(hr, 41231);
    CMILMesh3D *pMesh = static_cast<CMILMesh3D *>(pIMesh);
    float u = (rc.right - rc.left) * rScale;
    float v = (rc.bottom - rc.top) * rScale;
    const D2DVector3 rgPositions[4] = {D2DVector3(rc.left, rc.top, 0.0f), D2DVector3(rc.right, rc.top, 0.0f),
                                       D2DVector3(rc.right, rc.bottom, 0.0f), D2DVector3(rc.left, rc.bottom, 0.0f)};
    const D2DVector2 rgCoordinates[4] = {{0.0f, 0.0f}, {u, 0.0f}, {u, v}, {0.0f, v}};
    const UINT rgIndices[6] = {0, 1, 2, 0, 2, 3};
    hr = pMesh->CopyPositionsFrom(rgPositions, sizeof(rgPositions));
    if (SUCCEEDED(hr))
        hr = pMesh->CopyTextureCoordinatesFrom(rgCoordinates, sizeof(rgCoordinates));
    if (SUCCEEDED(hr))
        hr = pMesh->CopyIndicesFrom(rgIndices, sizeof(rgIndices));
    if (FAILED(hr))
    {
        pMesh->Release();
        return TraceHR(hr, 41232);
    }

    // Windows 7's scenes start from the context's 3D state (CModelWalker takes its world matrix, which Windows 7 leaves
    // at the identity, as the scene's base): it is put back as it was.
    const D2DMatrix matSavedWorld = m_contextState.m_mat3DWorld;
    const D2DMatrix matSavedView = m_contextState.m_mat3DView;
    const D2DMatrix matSavedProjection = m_contextState.m_mat3DProjection;
    const UINT savedCullMode = m_contextState.m_cullMode;
    CMILMatrix matIdentity;
    matIdentity.SetToIdentity();
    hr = PushTransform(&matIdentity, false);
    if (SUCCEEDED(hr))
    {
        hr = Begin3D(rcVisible, rcVisible);
        if (SUCCEEDED(hr))
        {
            m_contextState.m_mat3DWorld = matWorld;
            D2DMatrixIdentity(&m_contextState.m_mat3DView);
            SetToTargetToClip(&m_contextState.m_mat3DProjection, rcVisible);
            m_contextState.m_cullMode = 1;

            CMILSurfaceRect rcClip;
            CMatrix<CoordinateSpace::BaseSampling, CoordinateSpace::IdealSampling> matTextureToIdeal;
            CRectF<CoordinateSpace::BaseSampling> rcTexture;
            bool fVisible = false;
            if (IntersectCAliasedClipWithSurfaceRect(&m_contextState.m_aliasedClip, CMILSurfaceRect::sc_rcInfinite, &rcClip))
                hr = ApplyProjectedMeshTo2DState(&m_contextState, pMesh, rcClip, &matTextureToIdeal, nullptr, &fVisible,
                                                 &rcTexture, nullptr);
            if (SUCCEEDED(hr) && fVisible)
            {
                BrushContext *pBrushContext = nullptr;
                Get3DBrushContext(rcTexture, reinterpret_cast<const CMILMatrix *>(&matTextureToIdeal), &pBrushContext);
                LocalMILObject<CMILBrushBitmap> brush;
                CMILBrushBitmapLocalSetterWrapper wrapper(&brush, pBitmap, TMILFlagsEnum<MilSourceModification::FlagsEnum>(0),
                                                          nullptr, static_cast<MilBitmapWrapMode::Enum>(0), &matIdentity,
                                                          XSpaceIsSampleSpace);
                LocalMILObject<CImmediateBrushRealizer> realizer;
                realizer.SetMILBrush(static_cast<CMILBrush *>(&brush), nullptr, false);
                hr = m_pRenderTarget->DrawMesh3D(&m_contextState, pBrushContext, pMesh, &realizer, nullptr);
            }
            HRESULT hrEnd = End3D();
            if (SUCCEEDED(hr))
                hr = hrEnd;
            m_contextState.m_mat3DWorld = matSavedWorld;
            m_contextState.m_mat3DView = matSavedView;
            m_contextState.m_mat3DProjection = matSavedProjection;
            m_contextState.m_cullMode = savedCullMode;
        }
        PopTransform();
    }
    if (FAILED(hr))
        TraceHR(hr, 41233);
    pMesh->Release();
    return hr;
}

// ---------------------------------------------------------------------------------------------------------------------
// PORT10: OpenDWM's intermediates (docs/dcomp-plan.md D4, D7d): a cleared intermediate of the target's format, or the one
// given, for a plane in perspective, a masked primitive and the filter effects' passes.

HRESULT CDrawingContext::CreateIntermediate(UINT cx, UINT cy, IMILRenderTargetBitmap **ppBitmapTarget,
                                            IRenderTargetInternal **ppTarget, DXGI_FORMAT format)
{
    IMILRenderTargetBitmap *pBitmapTarget = nullptr;
    IRenderTargetInternal *pTarget = nullptr;
    HRESULT hr = format == DXGI_FORMAT_UNKNOWN ? m_pRenderTarget->GetPixelFormat(&format) : S_OK;
    if (SUCCEEDED(hr))
    {
        IRenderTargetCreator *pCreator =
            reinterpret_cast<IRenderTargetCreator *>(reinterpret_cast<BYTE *>(m_pRenderTarget) + 8);
        IntermediateRTUsage usage = {1 | 8, 0};     // cleared below
        hr = pCreator->CreateRenderTargetBitmap(cx, cy, usage, 0, &format, m_pRenderTarget->HasPremultipliedAlpha() != 0,
                                                m_pRenderTarget->GetColorSpace(), nullptr, &pBitmapTarget);
    }
    if (SUCCEEDED(hr))
        hr = pBitmapTarget->QueryInterface(IID_IRenderTargetInternal, reinterpret_cast<void **>(&pTarget));
    if (SUCCEEDED(hr))
    {
        D3DCOLORVALUE transparent = {0.0f, 0.0f, 0.0f, 0.0f};
        hr = pTarget->Clear(&transparent, nullptr);
    }
    if (SUCCEEDED(hr))
    {
        *ppBitmapTarget = pBitmapTarget;
        *ppTarget = pTarget;
        return hr;
    }
    if (pTarget)
        pTarget->Release();
    if (pBitmapTarget)
        pBitmapTarget->Release();
    return hr;
}

// ---------------------------------------------------------------------------------------------------------------------
// PORT10: OpenDWM's layer effects (docs/LayerEffects.md): the layer becomes what shows of the visual, as below.
void CDrawingContext::RenderLayerEffects(CLayer *pLayer)
{
    CMilRectF rcClip;
    UINT cx = 0, cy = 0;
    CContentImage output(this);
    m_clipStack.Top(reinterpret_cast<CRectF<CoordinateSpace::PageInPixels> *>(&rcClip));
    const RECT rcShown = RoundOutToRect(rcClip);
    if (SUCCEEDED(pLayer->pBitmap->GetSize(&cx, &cy)))
    {
        const FilterEffectImage content = {pLayer->pBitmap,
                                           {pLayer->x, pLayer->y},
                                           {pLayer->x, pLayer->y, pLayer->x + static_cast<LONG>(cx),
                                            pLayer->y + static_cast<LONG>(cy)}};
        HRESULT hr = LayerEffects::Draw(this, *pLayer->pLayerVisual, content, rcShown, &output);
        if (SUCCEEDED(hr))
            output.Get().pBitmap->AddRef();
        pLayer->pBitmap->Release();
        pLayer->pBitmap = SUCCEEDED(hr) ? output.Get().pBitmap : nullptr;
        pLayer->x = rcShown.left;
        pLayer->y = rcShown.top;
        pLayer->fHasOffset = TRUE;
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// PORT10: OpenDWM's soft clips. Windows 10 antialiases a clip that is not an upright rectangle in its visual's space
// (one the visual turns is aliased: wucsuite's clip.inset.turned), unless the visual's borders are hard (10240's
// CDrawingContext::UseAntialiasingForCpuClipping 0x18003CB2C). Windows 7 puts what was under a
// layer back outside its clip in whole pixels (CHwSurfaceRenderTarget::EndLayerInternal), and still does for its own
// visuals, whose borders are hard: a soft clip's layer is drawn unclipped, and what was under it is put back in each pixel
// by the part of it the clip does not cover.
bool CDrawingContext::IsSoftClip(const CShapeBase &clip) const
{
    const bool fUpright = clip.IsAxisAlignedRectangle() ||
                          (clip.GetFigureCount() == 1 && clip.GetFigure(0).IsAxisAlignedRectangle());
    return m_pWalker && m_pWalker->GetCurrentNode() && !HasHardBorders() && !fUpright;
}

HRESULT CDrawingContext::CaptureUnderClip(const RECT &rc, CContentImage **ppUnder)
{
    HRESULT hr = S_OK;
    CContentImage *pUnder = HeapNew<CContentImage>(this);
    if (!pUnder)
        IFCFAIL(E_OUTOFMEMORY, 45074);
    IFC(pUnder->Create(rc), 45075);
    IFC(pUnder->CopyTarget(), 45076);
    *ppUnder = pUnder;
    pUnder = nullptr;
Cleanup:
    delete pUnder;
    return hr;
}

// The target's pixels times the clip's coverage, and what was there times the rest.
HRESULT CDrawingContext::EndSoftClip(const CShapeBase &worldClip, CContentImage *pUnder)
{
    HRESULT hr = S_OK;
    IMILBitmapSource *pCoverage = nullptr;
    const RECT rc = pUnder->Get().rcBounds;
    const MilCompositingMode::Enum savedMode = m_renderOptions.compositingMode;
    const bool fSavedFacing = m_fFacing;
    CMILMatrix identity;
    identity.SetToIdentity();
    m_fFacing = true;
    IFC(VectorShape::CreateCoverage(worldClip, identity, rc, &pCoverage), 45077);
    IFC(pUnder->DrawBitmap(pCoverage, MilCompositingMode::SourceInverseAlphaMultiply), 45078);
    {
        const FilterEffectImage coverage = {pCoverage, {rc.left, rc.top}, rc};
        m_renderOptions.compositingMode = MilCompositingMode::SourceAlphaMultiply;
        IFC(CContentImage::Show(this, coverage, 1.0f), 45079);
        m_renderOptions.compositingMode = MilCompositingMode::SourceAdd;
        IFC(CContentImage::Show(this, pUnder->Get(), 1.0f), 45080);
        IFC(FlushPrimitiveBatch(), 45081);
    }
Cleanup:
    m_renderOptions.compositingMode = savedMode;
    m_fFacing = fSavedFacing;
    if (pCoverage)
        pCoverage->Release();
    return hr;
}

// PORT10: OpenDWM's filter effects (docs/FilterEffects.md, D7d). A visual's filter effect is drawn on its layer: the
// layer holds what the effect's graph reads of the visual's drawing (PushLayer, GetFilterEffectLayerRect), the graph is
// evaluated on it (CFilterEffectRenderer) and its output drawn in its place (PopEffects, RenderFilterEffect).

// Effect space is the target's pixels (10240 draws an effect under the identity: CDrawingContext::FillEffect
// 0x1800095E0), its origin the visual's origin there in whole pixels (guess: 10240's is its layer's corner,
// CDrawingContext::PushFilterEffectLayer). rcContent: where the visual and its children drew (CMilVisual::
// m_rcFilterInput, from the pre-compute walk), in effect space. Under a perspective, the plane's affine part stands for
// it.
void CDrawingContext::GetFilterEffectSpace(const CMilVisual *pVisual, POINT *pptOrigin, CMilRectF *prcContent) const
{
    const CBaseMatrix &top = *m_matrixStack.GetTopByReference();
    float x = floorf(top.m[12] + 0.5f), y = floorf(top.m[13] + 0.5f);
    pptOrigin->x = static_cast<LONG>(x);
    pptOrigin->y = static_cast<LONG>(y);
    *prcContent = CMilRectF(0.0f, 0.0f, 0.0f, 0.0f);
    if (!pVisual->m_rcFilterInput.IsEmpty())
    {
        CMilRectF rc;
        top.Transform2DBounds(pVisual->m_rcFilterInput, rc);
        *prcContent = CMilRectF(rc.left - x, rc.top - y, rc.right - x, rc.bottom - y);
    }
}

// *prc, the target's pixels that show, becomes what the effect's graph reads of the visual's drawing for them, within
// where it drew. A graph that reads none of it still gets a pixel, for the layer its output is drawn from.
void CDrawingContext::GetFilterEffectLayerRect(const CMilFilterEffectDuce *pFilter, CMilRectF *prc) const
{
    POINT ptOrigin;
    CMilRectF rcContent, rcNeeded;
    GetFilterEffectSpace(GetCurrentVisual(), &ptOrigin, &rcContent);
    float x = static_cast<float>(ptOrigin.x), y = static_cast<float>(ptOrigin.y);
    CMilRectF rcShown(prc->left - x, prc->top - y, prc->right - x, prc->bottom - y);
    if (!pFilter->GetContentNeeded(rcShown, &rcNeeded) || !rcNeeded.Intersect(rcContent) || rcNeeded.IsEmpty())
        rcNeeded = CMilRectF(rcShown.left, rcShown.top, rcShown.left + 1.0f, rcShown.top + 1.0f);
    *prc = CMilRectF(rcNeeded.left + x, rcNeeded.top + y, rcNeeded.right + x, rcNeeded.bottom + y);
}

// The layer's bitmap (its texel (0, 0) at the layer's x and y) is the graph's drawing; the effect's output over the
// pixels that show (the clip, as when the layer was pushed) replaces it, at its own place. A graph that cannot be drawn
// leaves no bitmap (CFilterEffectRenderer traces and counts it).
void CDrawingContext::RenderFilterEffect(CLayer *pLayer)
{
    POINT ptOrigin;
    CMilRectF rcContent, rcClip;
    UINT cx = 0, cy = 0;
    FilterEffectImage content = {};
    FilterEffectImage output = {};
    GetFilterEffectSpace(GetCurrentVisual(), &ptOrigin, &rcContent);
    m_clipStack.Top(reinterpret_cast<CRectF<CoordinateSpace::PageInPixels> *>(&rcClip));
    if (SUCCEEDED(pLayer->pBitmap->GetSize(&cx, &cy)))
    {
        const RECT rcLayer = {pLayer->x - ptOrigin.x, pLayer->y - ptOrigin.y,
                              pLayer->x - ptOrigin.x + static_cast<LONG>(cx),
                              pLayer->y - ptOrigin.y + static_cast<LONG>(cy)};
        const RECT rcDrawn = RoundOutToRect(rcContent);
        content.pBitmap = pLayer->pBitmap;
        content.ptOrigin.x = rcLayer.left;
        content.ptOrigin.y = rcLayer.top;
        if (!IntersectRect(&content.rcBounds, &rcLayer, &rcDrawn))
            SetRectEmpty(&content.rcBounds);
        const RECT rcShown = RoundOutToRect(CMilRectF(rcClip.left - ptOrigin.x, rcClip.top - ptOrigin.y,
                                                      rcClip.right - ptOrigin.x, rcClip.bottom - ptOrigin.y));
        CFilterEffectRenderer renderer(this);
        if (FAILED(renderer.Render(pLayer->pFilter, content, rcShown, &output)))
            ReleaseFilterEffectImage(&output);
    }
    pLayer->pBitmap->Release();
    pLayer->pBitmap = output.pBitmap;
    pLayer->x = ptOrigin.x + output.ptOrigin.x;
    pLayer->y = ptOrigin.y + output.ptOrigin.y;
    pLayer->fHasOffset = TRUE;
}

// ---------------------------------------------------------------------------------------------------------------------
// PORT10: OpenDWM (docs/dcomp-plan.md §10, "Start's account picture"): a primitive whose layer samples a surface and a
// mask, both varying over it (XAML's image in an ellipse). 10240's compositor samples both in one pass
// (CDrawListPrimitiveBuilder::AppendRect 0x180016A30: the surface's texel times the colour times the mask's alpha);
// Windows 7's pipeline samples one texture a pass and has no alpha-mask layer (CHwSurfaceRenderTarget::
// BeginLayerInternal refuses one). So the mesh is filled into a cleared intermediate over the target pixels it covers,
// at the same place in the pixel grid, maskMesh (the same mesh at the mask's texture coordinates, its coverage full) is
// drawn over it with SourceAlphaMultiply (each pixel times the mask's alpha: g_pBlendModes' AlphaMask, ZERO and
// SRC_ALPHA), and the intermediate is drawn onto the target with the context's own options at a whole-pixel offset. A
// part larger than an intermediate may be (c_rMaxIntermediateSide) is not drawn.
HRESULT CDrawingContext::FillMeshWithBitmapThroughMask(const PrimitiveMesh &mesh, IMILBitmapSource *pBitmap,
                                                       const MilBitmapSampling &bitmapSampling,
                                                       IMILEffectList *pEffects, const PrimitiveMesh &maskMesh,
                                                       IMILBitmapSource *pMask, const MilBitmapSampling &maskSampling)
{
    HRESULT hr = S_OK;
    IMILRenderTargetBitmap *pBitmapTarget = nullptr;
    IRenderTargetInternal *pIntermediate = nullptr;
    IRenderTargetInternal *pPrevious = nullptr;
    IMILBitmapSource *pResult = nullptr;
    const BitmapRenderOptions savedOptions = m_renderOptions;
    const TMILFlagsEnum<MilSourceModification::FlagsEnum> noFlags(0);
    PrimitiveMesh fullMask;
    CBaseMatrix matWorld;
    CMilRectF rcWorld, rcDevice, rcClip;
    float left, top;
    UINT cx, cy;

    if (IsBounding())
    {
        hr = FillPrimitiveMesh(mesh, pBitmap, pEffects, bitmapSampling, nullptr);
        goto Cleanup;
    }
    m_matrixStack.Top(&matWorld);
    mesh.GetBounds(&rcWorld);
    Matrix3D::TransformBounds(matWorld, rcWorld, &rcDevice);
    GetClipBoundsWorld(&rcClip);
    if (!rcDevice.Intersect(rcClip))
        goto Cleanup;
    left = floorf(rcDevice.left);
    top = floorf(rcDevice.top);
    if (!(ceilf(rcDevice.right) - left <= c_rMaxIntermediateSide) ||
        !(ceilf(rcDevice.bottom) - top <= c_rMaxIntermediateSide))
        goto Cleanup;
    cx = static_cast<UINT>(ceilf(rcDevice.right) - left);
    cy = static_cast<UINT>(ceilf(rcDevice.bottom) - top);
    if (!cx || !cy)
        goto Cleanup;
    IFC(CreateIntermediate(cx, cy, &pBitmapTarget, &pIntermediate), 41762);

    fullMask = maskMesh;
    fullMask.SetCoverageFull();
    pPrevious = m_pRenderTarget;
    pPrevious->AddRef();
    ChangeRenderTarget(pIntermediate);
    {
        CMILMatrix matToIntermediate, matOffset;
        Matrix3D::SetToTranslation(&matOffset, -left, -top, 0.0f);
        matToIntermediate.SetToMultiplyResult(matWorld, matOffset);
        hr = PushTransform(&matToIntermediate, false);
        if (SUCCEEDED(hr))
        {
            const CMilRectF rcIntermediate(0.0f, 0.0f, static_cast<float>(cx), static_cast<float>(cy));
            hr = PushExactClip(rcIntermediate, 1);
            if (SUCCEEDED(hr))
            {
                // The mask over the fill's pixels: what lies outside the mesh is clear already, and its antialiased
                // edges keep the coverage the fill gave them.
                m_renderOptions.compositingMode = MilCompositingMode::SourceOver;
                hr = FillPrimitiveMesh(mesh, pBitmap, pEffects, bitmapSampling, nullptr);
                if (SUCCEEDED(hr))
                {
                    m_renderOptions.compositingMode = MilCompositingMode::SourceAlphaMultiply;
                    hr = FillPrimitiveMesh(fullMask, pMask, nullptr, maskSampling, nullptr);
                }
                if (SUCCEEDED(hr))
                    hr = FlushPrimitiveBatch();
                m_renderOptions = savedOptions;
                PopClip(1);
            }
            PopTransform();
        }
    }
    ChangeRenderTarget(pPrevious);
    if (FAILED(hr))
    {
        TraceHR(hr, 41763);
        goto Cleanup;
    }
    IFC(pBitmapTarget->GetBitmapSource(&pResult), 41764);

    {
        CMILMatrix matToTarget, matIdentity;
        Matrix3D::SetToTranslation(&matToTarget, left, top, 0.0f);
        matIdentity.SetToIdentity();
        CShape whole;
        IFC(whole.AddRect(CMilRectF(0.0f, 0.0f, static_cast<float>(cx), static_cast<float>(cy)), nullptr), 41765);
        IFC(PushTransform(&matToTarget, false), 41766);
        hr = FillShapeWithBitmap(pResult, &matIdentity, &whole, nullptr, noFlags, nullptr, MilBitmapWrapMode::Extend);
        PopTransform();
        IFC(hr, 41767);
    }

Cleanup:
    if (pResult)
        pResult->Release();
    if (pPrevious)
        pPrevious->Release();
    if (pIntermediate)
        pIntermediate->Release();
    if (pBitmapTarget)
        pBitmapTarget->Release();
    return hr;
}
