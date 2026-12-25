// docs/CSwRenderTargetGetBounds.md

#include "CSwRenderTargetGetBounds.h"
#include "CBaseRenderTarget.h"
#include "CContextState.h"
#include "CD3DGlyphRunPainter.h"
#include "CImmediateBrushRealizer.h"
#include "CMILMesh3D.h"
#include "CMilGeometry2DDuce.h"
#include "CMilPointAndSize3F.h"
#include "CShapeBase.h"
#include "MilMath.h"

// 0x7FF4E0EFED8 CSwRenderTargetGetBounds::CSwRenderTargetGetBounds
CSwRenderTargetGetBounds::CSwRenderTargetGetBounds() : m_uUniqueness(1)
{
    m_matDeviceTransform.SetToIdentity();
    ResetBounds();
}

// 0x7FF4E0F0130 CSwRenderTargetGetBounds::~CSwRenderTargetGetBounds
CSwRenderTargetGetBounds::~CSwRenderTargetGetBounds()
{
}

// 0x7FF4E0EFFE0 CSwRenderTargetGetBounds::Create
HRESULT CSwRenderTargetGetBounds::Create(CSwRenderTargetGetBounds **ppTarget)
{
    void *pv = WPF::g_pProcessHeap->Alloc(sizeof(CSwRenderTargetGetBounds));
    CSwRenderTargetGetBounds *pTarget = pv ? new (pv) CSwRenderTargetGetBounds() : nullptr;
    if (!pTarget)
    {
        DoStackCapture(E_OUTOFMEMORY, 49);
        return E_OUTOFMEMORY;
    }

    pTarget->AddRef();
    HRESULT hr = pTarget->HrInit();
    if (FAILED(hr))
    {
        DoStackCapture(hr, 53);
        pTarget->Release();
    }
    else
    {
        *ppTarget = pTarget;
    }
    return hr;
}

// 0x7FF4E0F0064 CSwRenderTargetGetBounds::HrInit
HRESULT CSwRenderTargetGetBounds::HrInit()
{
    if (m_uUniqueness++ == 0xFFFFFFFF)
        m_uUniqueness = 1;
    m_matDeviceTransform.SetToIdentity();
    ResetBounds();
    return S_OK;
}

// The empty MilPointAndSizeF rectangle in left/top/right/bottom (inlined in the constructor, HrInit and
// CContentBounder::GetContentBounds).
void CSwRenderTargetGetBounds::ResetBounds()
{
    m_rcBounds = CMilRectF(0.0f, 0.0f, 0.0f, 0.0f);
    m_fHasBlur = false;
}

// 0x7FF4E0D9290 CSwRenderTargetGetBounds::HrFindInterface
HRESULT CSwRenderTargetGetBounds::HrFindInterface(REFIID riid, void **ppv)
{
    if (!ppv)
        return E_INVALIDARG;
    if (riid != IID_IRenderTargetInternal && riid != IID_IMILRenderTarget)
        return E_NOINTERFACE;
    *ppv = static_cast<IRenderTargetInternal *>(this);
    return S_OK;
}

// 0x7FF4E1554CC (folded with CHwSurfaceRenderTarget::GetNumQueuedPresents)
HRESULT CSwRenderTargetGetBounds::GetPixelFormat(DXGI_FORMAT *pFormat)
{
    *pFormat = DXGI_FORMAT_UNKNOWN;
    return S_OK;
}

// 0x7FF4E1554E0 CSwRenderTargetGetBounds::GetBounds
void CSwRenderTargetGetBounds::GetBounds(MilRectF *prcBounds)
{
    *prcBounds = CMilRectF::sc_rcInfinite;
}

// 0x7FF4E0DEA30 CSwRenderTargetGetBounds::AddBounds
void CSwRenderTargetGetBounds::AddBounds(const CMilRectF &rc, const CAliasedClip &clip)
{
    if (!(rc.right >= rc.left) || !(rc.bottom >= rc.top))
        return;

    if (clip.m_fUnclipped)
    {
        m_rcBounds.Union(rc);
    }
    else
    {
        CMilRectF rcClipped(clip.m_rc);
        rcClipped.Intersect(rc);
        m_rcBounds.Union(rcClipped);
    }
}

// 0x7FF4E1554F4 CSwRenderTargetGetBounds::DrawBitmap
HRESULT CSwRenderTargetGetBounds::DrawBitmap(CContextState *pContextState, IMILBitmapSource *pBitmap, IMILEffectList *pEffects)
{
    UNREFERENCED_PARAMETER(pEffects);
    HRESULT hr = S_OK;
    CMilRectF rcSource;
    const BitmapRenderOptions *pOptions = pContextState->m_pRenderOptions;
    if (pOptions->fFlags & 1)
    {
        rcSource.left = (float)pOptions->rcSource.X;
        rcSource.top = (float)pOptions->rcSource.Y;
        rcSource.right = (float)(pOptions->rcSource.X + pOptions->rcSource.Width);
        rcSource.bottom = (float)(pOptions->rcSource.Y + pOptions->rcSource.Height);
    }
    else
    {
        UINT uWidth, uHeight;
        hr = pBitmap->GetSize(&uWidth, &uHeight);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 313);
            return hr;
        }
        rcSource.left = 0.0f;
        rcSource.top = 0.0f;
        rcSource.right = (float)(int)uWidth;
        rcSource.bottom = (float)(int)uHeight;
    }

    CMilRectF rcBounds;
    pContextState->m_worldToDevice.Transform2DBounds(rcSource, rcBounds);
    AddBounds(rcBounds, pContextState->m_aliasedClip);
    return hr;
}

// 0x7FF4E0E8068 CSwRenderTargetGetBounds::DrawMesh3D
HRESULT CSwRenderTargetGetBounds::DrawMesh3D(CContextState *pContextState, BrushContext *pBrushContext, CMILMesh3D *pMesh,
                                             CBrushRealizer *pBrush, IMILEffectList *pEffects)
{
    UNREFERENCED_PARAMETER(pBrushContext);
    UNREFERENCED_PARAMETER(pBrush);
    UNREFERENCED_PARAMETER(pEffects);

    CMultiOutSpaceMatrix<CoordinateSpace::Local3D> matLocalToDevice;
    CombineContextState3DTransforms(pContextState, &matLocalToDevice);

    CMilPointAndSize3F box;
    HRESULT hr = pMesh->GetBounds(&box);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 362);
        return hr;
    }

    CMilRectF rcBounds;
    CalcProjectedBounds(static_cast<const CBaseMatrix &>(matLocalToDevice), &box, &rcBounds, nullptr);
    AddBounds(rcBounds, pContextState->m_aliasedClip);
    return hr;
}

// 0x7FF4E0DF2AC CSwRenderTargetGetBounds::DrawPath
HRESULT CSwRenderTargetGetBounds::DrawPath(CContextState *pContextState, BrushContext *pBrushContext, CShapeBase *pShape,
                                           CBrushRealizer *pStroke, CBrushRealizer *pFill)
{
    UNREFERENCED_PARAMETER(pBrushContext);
    HRESULT hr = S_OK;
    if (pStroke || pFill)
    {
        CMilRectF rcBounds;
        hr = pShape->GetTightBoundsNoBadNumber(rcBounds, &static_cast<const CMILMatrix &>(pContextState->m_worldToDevice),
                                               0.001, true, true);
        if (FAILED(hr))
            DoStackCapture(hr, 407);
        else
            AddBounds(rcBounds, pContextState->m_aliasedClip);
    }
    return hr;
}

// 0x7FF4E0DF32C CSwRenderTargetGetBounds::BlurShapes
HRESULT CSwRenderTargetGetBounds::BlurShapes(CContextState *pContextState, CShapeBase *pShape1, CShapeBase *pShape2,
                                             CShapeBase *pShape3, CShapeBase *pShape4,
                                             const CCapturedGlassColorizationParameters *pColorization)
{
    UNREFERENCED_PARAMETER(pColorization);
    HRESULT hr = S_OK;
    LocalMILObject<CImmediateBrushRealizer> realizer;
    CShapeBase *rgpShapes[4] = {pShape1, pShape2, pShape3, pShape4};
    bool fDrew = false;
    for (UINT i = 0; i < 4; i++)
    {
        if (!rgpShapes[i])
            continue;
        hr = DrawPath(pContextState, nullptr, rgpShapes[i], nullptr, &realizer);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 464);
            return hr;
        }
        fDrew = true;
    }
    m_fHasBlur |= fDrew;
    return hr;
}

// 0x7FF4E0DFB7C CSwRenderTargetGetBounds::DrawMesh2D
HRESULT CSwRenderTargetGetBounds::DrawMesh2D(CContextState *pContextState, CMilGeometry2DDuce *pGeometry, IMILBitmapSource *pBitmap)
{
    UNREFERENCED_PARAMETER(pBitmap);
    CRectF<CoordinateSpace::LocalRenderingHPC> rcBounds;
    pGeometry->GetGeometryBounds(&rcBounds);
    AddBounds(rcBounds, pContextState->m_aliasedClip);
    return S_OK;
}

// 0x7FF4E0F16A8 CSwRenderTargetGetBounds::DrawGlyphs
HRESULT CSwRenderTargetGetBounds::DrawGlyphs(DrawGlyphsParameters &parameters)
{
    if (parameters.pBrushRealizer)
        AddBounds(static_cast<const CMilRectF &>(parameters.rcBounds), parameters.pContextState->m_aliasedClip);
    return S_OK;
}

// 0x7FF4E155604 CSwRenderTargetGetBounds::GetBits
HRESULT CSwRenderTargetGetBounds::GetBits(RECT *prc, IMILBitmap *pBitmap, int x, int y)
{
    UNREFERENCED_PARAMETER(prc);
    UNREFERENCED_PARAMETER(pBitmap);
    UNREFERENCED_PARAMETER(x);
    UNREFERENCED_PARAMETER(y);
    DoStackCapture(E_NOTIMPL, 643);
    return E_NOTIMPL;
}
