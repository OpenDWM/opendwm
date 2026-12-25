// docs/COcclusionContext.md

#include "COcclusionContext.h"
#include "CCapturedGlassColorizationParameters.h"
#include "CMilBrushDuce.h"
#include "CMilGeometryDuce.h"
#include "CMilImageSource.h"
#include "CMilSlaveRenderData.h"
#include "CMilTransformDuce.h"
#include "CMilVisual.h"
#include "LayerEffects.h"
#include "PixelFormat.h"
#include "EtwEvents.h"

bool g_fOcclusionSupport_DisableOcclusionHint;

COcclusionContext::COcclusionContext()
    : m_pWalker(nullptr), m_pOccluders(nullptr), m_pGlass(nullptr), m_rgCollected(m_rgInlineCollected, 10),
      m_rBoundsArea(0.0f), m_rGlassInflate(0.0f), m_cDisable(0)
{
}

// 0x7FF4E0F6B48 COcclusionContext::Create
HRESULT COcclusionContext::Create(COcclusionContext **ppContext)
{
    void *pv = WPF::g_pProcessHeap->Alloc(sizeof(COcclusionContext));
    COcclusionContext *pContext = pv ? new (pv) COcclusionContext() : nullptr;
    if (!pContext)
    {
        DoStackCapture(E_OUTOFMEMORY, 64);
        return E_OUTOFMEMORY;
    }

    HRESULT hr = pContext->Initialize();
    if (FAILED(hr))
    {
        DoStackCapture(hr, 66);
        delete pContext;
    }
    else
    {
        *ppContext = pContext;
    }
    return hr;
}

// 0x7FF4E0F6C7C COcclusionContext::Initialize
HRESULT COcclusionContext::Initialize()
{
    void *pv = WPF::g_pProcessHeap->Alloc(sizeof(CGraphIterator));
    m_pWalker = pv ? new (pv) CGraphIterator(CGraphWalker::DirectionBackward) : nullptr;
    if (!m_pWalker)
    {
        DoStackCapture(E_OUTOFMEMORY, 35);
        return E_OUTOFMEMORY;
    }

    HRESULT hr = CArrayBasedCoverageSet::Create(&m_pOccluders);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 37);
        return hr;
    }
    hr = CArrayBasedCoverageSet::Create(&m_pGlass);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 38);
        return hr;
    }
    m_pOccluders->Clear();
    m_pGlass->Clear();
    return hr;
}

// 0x7FF4E10C274 COcclusionContext::~COcclusionContext
COcclusionContext::~COcclusionContext()
{
    if (m_pWalker)
    {
        m_pWalker->~CGraphIterator();
        WPF::g_pProcessHeap->Free(m_pWalker);
    }
    if (m_pOccluders)
    {
        m_pOccluders->Release();
        m_pOccluders = nullptr;
    }
    if (m_pGlass)
    {
        m_pGlass->Release();
        m_pGlass = nullptr;
    }
}

// 0x7FF4E0B75BC COcclusionContext::IsOccluded
// An empty rectangle is occluded; otherwise it must be fully covered by the opaque rectangles above `id`.
bool COcclusionContext::IsOccluded(const CMilRectF *prc, int id)
{
    if (!(prc->left < prc->right) || !(prc->top < prc->bottom))
        return true;
    return m_pOccluders->IsFullyCovered(prc, id);
}

// 0x7FF4E0C20C0 COcclusionContext::IsGlassOnTop
bool COcclusionContext::IsGlassOnTop(const CMilRectF *prc, int id)
{
    return m_pGlass->IsPartiallyCovered(prc, id);
}

// 0x7FF4E0C22C0 COcclusionContext::IsGlassIntersectingOccluded
bool COcclusionContext::IsGlassIntersectingOccluded(const CMilRectF *prc)
{
    return m_pGlass->IsIntersectionOccluded(prc, m_pOccluders, m_rGlassInflate);
}

// 0x7FF4E0B7688 COcclusionContext::DisableOcclusionCollection
void COcclusionContext::DisableOcclusionCollection()
{
    ++m_cDisable;
}

// 0x7FF4E0B88FC COcclusionContext::EnableOcclusionCollection
void COcclusionContext::EnableOcclusionCollection()
{
    --m_cDisable;
}

// 0x7FF4E0B75F4 COcclusionContext::DoesImageOcclude
// A bitmap without alpha occludes unless the draw blends it (flag 2); any image does when the draw declares it opaque
// (flag 1).
HRESULT COcclusionContext::DoesImageOcclude(CMilSlaveResource *pImage, TMILFlagsEnum<MilSourceModification::FlagsEnum> flags,
                                            bool *pfOccludes)
{
    bool fOccludes = false;
    HRESULT hr = S_OK;
    if (pImage)
    {
        bool fCheckFlags = true;
        if (pImage->IsOfType(TYPE_BITMAPSOURCE))
        {
            DXGI_FORMAT format;
            hr = static_cast<IDWMPixelFormat *>(static_cast<CMilImageSource *>(pImage))->GetPixelFormat(&format);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 638);
                *pfOccludes = false;
                return hr;
            }
            if (!HasAlphaChannel(format))
            {
                fOccludes = !(flags & 2);
                fCheckFlags = false;
            }
        }
        if (fCheckFlags && (flags & 1))
            fOccludes = !(flags & 2);
    }
    *pfOccludes = fOccludes;
    return hr;
}

// 0x7FF4E0B8134 COcclusionContext::DrawImage
HRESULT COcclusionContext::DrawImage(CMilSlaveResource *pImage, const MilPointAndSizeD *prc,
                                     TMILFlagsEnum<MilSourceModification::FlagsEnum> flags)
{
    HRESULT hr = S_OK;
    bool fOccludes = false;
    if (!m_cDisable)
    {
        hr = DoesImageOcclude(pImage, flags, &fOccludes);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 685);
            return hr;
        }
        if (fOccludes)
        {
            hr = CollectRectangleForOcclusion(prc);
            if (FAILED(hr))
                DoStackCapture(hr, 691);
        }
    }
    return hr;
}

// 0x7FF4E11B150 COcclusionContext::DrawImage
HRESULT COcclusionContext::DrawImage(CMilSlaveResource *pImage, const MilPointAndSizeD *prc, CMilSlaveResource *pRectAnimations)
{
    HRESULT hr = S_OK;
    if (!pRectAnimations)
    {
        hr = DrawImage(pImage, prc, TMILFlagsEnum<MilSourceModification::FlagsEnum>(0));
        if (FAILED(hr))
            DoStackCapture(hr, 599);
    }
    return hr;
}

// 0x7FF4E11DFA0 COcclusionContext::DrawClippedImage
// The opaque parts of a window: each axis-aligned rectangle of the clip, within the image.
HRESULT COcclusionContext::DrawClippedImage(CMilSlaveResource *pImage, CMilRectF *prc, CShapeBase *pClip,
                                            TMILFlagsEnum<MilSourceModification::FlagsEnum> flags)
{
    HRESULT hr = S_OK;
    bool fOccludes = false;
    if (m_cDisable)
        return hr;

    hr = DoesImageOcclude(pImage, flags, &fOccludes);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 724);
        return hr;
    }
    if (fOccludes)
    {
        for (UINT i = 0; i < pClip->GetFigureCount(); i++)
        {
            const IFigureData &figure = pClip->GetFigure(i);
            if (figure.IsAxisAlignedRectangle())
            {
                CMilRectF rc;
                figure.GetAsWellOrderedRectangle(rc);
                rc.Intersect(*prc);
                hr = CollectRectangleForOcclusion(&rc);
                if (FAILED(hr))
                {
                    DoStackCapture(hr, 744);
                    return hr;
                }
            }
        }
    }
    return hr;
}

// 0x7FF4E0B81A8 COcclusionContext::CollectRectangleForOcclusion
HRESULT COcclusionContext::CollectRectangleForOcclusion(const MilPointAndSizeD *prc)
{
    CMilRectF rc;
    rc.left = (float)prc->X;
    rc.top = (float)prc->Y;
    rc.right = (float)(prc->X + prc->Width);
    rc.bottom = (float)(prc->Y + prc->Height);
    return CollectRectangleForOcclusion(&rc);
}

// 0x7FF4E0B81FC COcclusionContext::CollectRectangleForOcclusion
// Only a rectangle over a quarter of the computed area counts.
HRESULT COcclusionContext::CollectRectangleForOcclusion(const CMilRectF *prc)
{
    HRESULT hr = S_OK;
    if (prc->left < prc->right && prc->top < prc->bottom)
    {
        CollectedRect collected;
        collected.type = Collected_Occluder;
        collected.rc = *prc;

        CBaseMatrix matTop;
        m_matrixStack.Top(&matTop);
        matTop.Transform2DBounds(collected.rc, collected.rc);

        CRectF<CoordinateSpace::PageInPixels> rcClip;
        m_clipStack.Top(&rcClip);
        collected.rc.Intersect(rcClip);

        if ((collected.rc.bottom - collected.rc.top) * (collected.rc.right - collected.rc.left) > m_rBoundsArea * 0.25f)
        {
            hr = m_rgCollected.Add(collected);
            if (FAILED(hr))
                DoStackCapture(hr, 1238);
            else
                m_fFoundOccluder = TRUE;
        }
    }
    return hr;
}

// 0x7FF4E0B9A34 COcclusionContext::CollectGlassGeometryForOcclusion
HRESULT COcclusionContext::CollectGlassGeometryForOcclusion(CMilGeometryDuce *pGeometry)
{
    CShapeBase *pShape = nullptr;
    CMilRectF rcBounds;

    HRESULT hr = GetGeometryCurrentValue(pGeometry, &pShape);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 1276);
        return hr;
    }
    if (!pShape)
        return hr;

    hr = pShape->GetCachedBounds(rcBounds);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 1280);
        return hr;
    }
    return CollectGlassRectangle(rcBounds);
}

// OpenDWM: the end of the original's CollectGlassGeometryForOcclusion, for a rectangle: a backdrop or acrylic brush is
// glass too (CMilVisual::CollectOcclusion). The rectangle is in the space of the matrix on top.
HRESULT COcclusionContext::CollectGlassRectangle(const CMilRectF &rc)
{
    HRESULT hr = S_OK;
    CollectedRect collected;
    collected.type = Collected_Glass;
    collected.rc = rc;

    CBaseMatrix matTop;
    m_matrixStack.Top(&matTop);
    matTop.Transform2DBounds(collected.rc, collected.rc);

    CRectF<CoordinateSpace::PageInPixels> rcClip;
    m_clipStack.Top(&rcClip);
    if (collected.rc.Intersect(rcClip))
    {
        collected.rc.left = collected.rc.left + (0.0f - m_rGlassInflate);
        collected.rc.top = collected.rc.top + (0.0f - m_rGlassInflate);
        collected.rc.right = collected.rc.right + m_rGlassInflate;
        collected.rc.bottom = collected.rc.bottom + m_rGlassInflate;
        hr = m_rgCollected.Add(collected);
        if (FAILED(hr))
            DoStackCapture(hr, 1295);
    }
    return hr;
}

// 0x7FF4E0B85EC COcclusionContext::PreSubgraph
HRESULT COcclusionContext::PreSubgraph(int *pfVisitChildren)
{
    HRESULT hr = S_OK;
    IGraphNode *pNode = m_pWalker->GetCurrentNode();
    CMilVisual *pVisual = pNode ? static_cast<CMilVisual *>(pNode) : nullptr;

    const bool fAllowedBefore = m_cDisable == 0;
    bool fAllowed = fAllowedBefore;
    if (!fAllowed)
    {
        DisableOcclusionCollection();
        goto Done;
    }

    *pfVisitChildren = 1;
    pVisual->m_dirtyFlags &= 0x7F;
    if (!(pVisual->m_visualFlags & 1))
    {
        // A visual the pre-compute pass did not see is only worth visiting inside the computed rectangle.
        CRectF<CoordinateSpace::PageInPixels> rcClip;
        m_clipStack.Top(&rcClip);
        CBaseMatrix matTop;
        m_matrixStack.Top(&matTop);
        CMilRectF rcBounds;
        matTop.Transform2DBounds(pVisual->m_rcBounds, rcBounds);
        if (!rcBounds.Intersect(rcClip) || !rcBounds.Intersect(m_rcBounds))
        {
            *pfVisitChildren = 0;
            pVisual->m_dirtyFlags |= 0x80;
            DisableOcclusionCollection();
            goto Done;
        }
    }

    {
        double rAlpha = pVisual->GetRenderOpacity();       // PORT10: with OpenDWM's effect group
        if (rAlpha != 1.0)
        {
            // comisd/ja, then comisd/jb: NaN gives 0.
            double rClamped;
            if (rAlpha > 1.0)
                rClamped = 1.0;
            else if (!(rAlpha >= 0.0))
                rClamped = 0.0;
            else
                rClamped = rAlpha;
            if ((float)rClamped < 1.0f)
            {
                DisableOcclusionCollection();
                goto Done;
            }
        }
    }

    // PORT10: a subtree under OpenDWM's 3D transform, z offset or filter effect occludes nothing (docs/dcomp-plan.md D4),
    // nor one placed in a transform parent's space (D5c), which this pass does not follow.
    if (pVisual->HasTransform3D() || pVisual->m_layout.offsetZ != 0.0f || pVisual->GetFilterEffect() ||
        LayerEffects::Has(*pVisual) || pVisual->HasTransformParent())
    {
        DisableOcclusionCollection();
        goto Done;
    }

    if (CMilTransformDuce *pTransform = pVisual->m_pTransform)
    {
        hr = CheckTransformAllowsOcclusion(pTransform, &fAllowed);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 298);
            goto Done;
        }
        if (!fAllowed)
        {
            DisableOcclusionCollection();
            goto Done;
        }
    }

    if (pVisual->m_pClip)
    {
        pVisual->PrepareClipForLayout();
        hr = CheckClipAllowsOcclusion(pVisual->m_pClip, &fAllowed);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 307);
            goto Done;
        }
        if (!fAllowed)
        {
            DisableOcclusionCollection();
            goto Done;
        }
    }

    {
        UINT line = 0;
        float offsetX, offsetY;             // PORT10: pixel snapping (OpenDWM D7b)
        pVisual->GetWalkOffset(&offsetX, &offsetY);
        if (offsetX != 0.0f || offsetY != 0.0f)
        {
            hr = m_matrixStack.PushOffset(offsetX, offsetY);
            if (FAILED(hr))
                line = 327;
        }
        if (SUCCEEDED(hr) && pVisual->m_pTransform)
        {
            hr = PushTransformInternal(pVisual->m_pTransform);
            if (FAILED(hr))
                line = 332;
        }
        if (SUCCEEDED(hr) && pVisual->m_pClip)
        {
            hr = PushClipInternal(pVisual->m_pClip);
            if (FAILED(hr))
                line = 337;
        }
        if (FAILED(hr))
            DoStackCapture(hr, line);
    }

Done:
    // BUG FIX: the original collects no glass in a subtree it stops collecting in, so a partial redraw over it had no
    // blur margin and blurred in the last frame's picture. Ours counts such a subtree with a blur in it as glass, all
    // of its bounds, and first, so that it is over the subtree's own changes too. (Nothing is pushed for pVisual yet.)
    if (fAllowedBefore && m_cDisable && !(pVisual->m_dirtyFlags & 0x80) && (pVisual->m_dirtyFlags & 0x60))
    {
        hr = CollectGlassRectangle(pVisual->m_rcBounds);
        if (SUCCEEDED(hr))
            hr = AddCollected();
        if (FAILED(hr))
            DoStackCapture(hr, 41907);
    }
    pVisual->SetZ(m_order);
    pVisual->m_visualFlags &= ~1;
    return hr;
}

// 0x7FF4E0B884C COcclusionContext::PostSubgraph
HRESULT COcclusionContext::PostSubgraph()
{
    HRESULT hr = S_OK;
    IGraphNode *pNode = m_pWalker->GetCurrentNode();
    CMilVisual *pVisual = pNode ? static_cast<CMilVisual *>(pNode) : nullptr;

    if (m_cDisable)
    {
        EnableOcclusionCollection();
    }
    else if (!(pVisual->m_dirtyFlags & 0x80))
    {
        hr = CollectOcclusion(pVisual);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 390);
            return hr;
        }
        if (pVisual->m_pClip)
        {
            hr = Pop();
            if (FAILED(hr))
            {
                DoStackCapture(hr, 397);
                return hr;
            }
        }
        if (pVisual->m_pTransform)
        {
            hr = Pop();
            if (FAILED(hr))
            {
                DoStackCapture(hr, 407);
                return hr;
            }
        }
        float offsetX, offsetY;             // PORT10: pixel snapping (OpenDWM D7b)
        pVisual->GetWalkOffset(&offsetX, &offsetY);
        if (offsetX != 0.0f || offsetY != 0.0f)
            m_matrixStack.Pop();
    }
    return hr;
}

// 0x7FF4E0B8AD4 COcclusionContext::CollectOcclusion
HRESULT COcclusionContext::CollectOcclusion(CMilVisual *pVisual)
{
    HRESULT hr = pVisual->CollectOcclusion(this);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 470);
        m_rgCollected.Reset();
        return hr;
    }
    return AddCollected();
}

// OpenDWM: the end of the original's CollectOcclusion: what was collected goes into the two sets.
HRESULT COcclusionContext::AddCollected()
{
    HRESULT hr = S_OK;
    UINT cCollected = m_rgCollected.GetCount();
    for (UINT i = 0; i < cCollected; i++)
    {
        CollectedRect &collected = m_rgCollected[i];
        int order = m_order;
        m_order = order + 2;
        ETW_EVENT(Template_dffffq, EVTDESC_ETWGUID_OCCLUSIONEVENT, order, collected.rc.left, collected.rc.top, collected.rc.right, collected.rc.bottom,
                  collected.type);
        if (collected.type == Collected_Glass)
        {
            hr = m_pGlass->Add(&collected.rc, order);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 502);
                break;
            }
        }
        else if (collected.type == Collected_Occluder)
        {
            hr = m_pOccluders->Add(&collected.rc, order);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 506);
                break;
            }
        }
    }
    m_rgCollected.Reset();
    return hr;
}

// 0x7FF4E0B9200 COcclusionContext::Compute
HRESULT COcclusionContext::Compute(CMilVisual *pRoot, const CBaseMatrix *pBase, const CMilRectF *prcBounds, float rGlassInflate)
{
    HRESULT hr = S_OK;
    m_rGlassInflate = rGlassInflate;
    m_cDisable = 0;
    m_pOccluders->Clear();
    m_pGlass->Clear();
    m_order = 0;
    m_rBoundsArea = (prcBounds->bottom - prcBounds->top) * (prcBounds->right - prcBounds->left);
    m_rcBounds = *prcBounds;

    if (fabs((double)(m_rBoundsArea - 0.0f)) >= 0.0000011920929f)
    {
        if (pBase)
        {
            hr = m_matrixStack.Push(static_cast<const CMILMatrix *>(pBase), true);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 125);
                goto Done;
            }
        }

        hr = m_pWalker->Walk(pRoot ? static_cast<IGraphNode *>(pRoot) : nullptr, this);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 129);
            goto Done;
        }

        if (pBase)
            m_matrixStack.Pop();
    }

Done:
    m_matrixStack.Clear();
    m_clipStack.Clear();
    return hr;
}

// 0x7FF4E0BA1F0 COcclusionContext::DrawRectangle
HRESULT COcclusionContext::DrawRectangle(const MilPointAndSizeD &rc, CMilBrushDuce *pBrush, CMilSlaveResource *pRectAnimations)
{
    HRESULT hr = S_OK;
    if (!m_cDisable && !pRectAnimations && pBrush && pBrush->IsConstantOpaque())
    {
        hr = CollectRectangleForOcclusion(&rc);
        if (FAILED(hr))
            DoStackCapture(hr, 783);
    }
    return hr;
}

// 0x7FF4E0B9990 COcclusionContext::DrawGlass
HRESULT COcclusionContext::DrawGlass(CMilGeometryDuce *pGeometry1, CMilGeometryDuce *pGeometry2, CMilGeometryDuce *pGeometry3,
                                     CMilGeometryDuce *pGeometry4, const CCapturedGlassColorizationParameters *pColorization)
{
    HRESULT hr = S_OK;
    UINT line;
    if (pColorization->IsGlassFullyOpaque())
        return hr;

    hr = CollectGlassGeometryForOcclusion(pGeometry1);
    line = 817;
    if (SUCCEEDED(hr))
    {
        hr = CollectGlassGeometryForOcclusion(pGeometry2);
        line = 818;
    }
    if (SUCCEEDED(hr))
    {
        hr = CollectGlassGeometryForOcclusion(pGeometry3);
        line = 819;
    }
    if (SUCCEEDED(hr))
    {
        hr = CollectGlassGeometryForOcclusion(pGeometry4);
        line = 820;
    }
    if (FAILED(hr))
        DoStackCapture(hr, line);
    return hr;
}

// 0x7FF4E14AED0 COcclusionContext::DrawOcclusionRectangle
HRESULT COcclusionContext::DrawOcclusionRectangle(const MilPointAndSizeD &rc)
{
    HRESULT hr = S_OK;
    if (!m_cDisable && !g_fOcclusionSupport_DisableOcclusionHint)
    {
        hr = CollectRectangleForOcclusion(&rc);
        if (FAILED(hr))
            DoStackCapture(hr, 849);
    }
    return hr;
}

// 0x7FF4E10F7B8 COcclusionContext::CheckTransformAllowsOcclusion
HRESULT COcclusionContext::CheckTransformAllowsOcclusion(CMilTransformDuce *pTransform, bool *pfAllows)
{
    const CMILMatrix *pMatrix = nullptr;
    HRESULT hr = pTransform->GetMatrix(&pMatrix);
    if (FAILED(hr))
        DoStackCapture(hr, 917);
    else
        *pfAllows = pMatrix->Is2DAxisAlignedPreserving();
    return hr;
}

// 0x7FF4E14B040 COcclusionContext::CheckClipAllowsOcclusion
HRESULT COcclusionContext::CheckClipAllowsOcclusion(CMilGeometryDuce *pGeometry, bool *pfAllows)
{
    CShapeBase *pShape = nullptr;
    HRESULT hr = pGeometry->GetShapeData(&pShape);
    if (SUCCEEDED(hr))
        *pfAllows = pShape->IsAxisAlignedRectangle();
    else
        DoStackCapture(hr, 1034);
    return hr;
}

// 0x7FF4E10F870 COcclusionContext::PushTransformInternal
HRESULT COcclusionContext::PushTransformInternal(CMilTransformDuce *pTransform)
{
    const CMILMatrix *pMatrix = nullptr;
    HRESULT hr = pTransform->GetMatrix(&pMatrix);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 944);
        return hr;
    }
    hr = m_matrixStack.Push(pMatrix, true);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 946);
        return hr;
    }
    hr = m_pushStack.Push(PushType_Transform);
    if (FAILED(hr))
        DoStackCapture(hr, 947);
    return hr;
}

// 0x7FF4E14B094 COcclusionContext::PushClipInternal
HRESULT COcclusionContext::PushClipInternal(CMilGeometryDuce *pGeometry)
{
    CShapeBase *pShape = nullptr;
    HRESULT hr = pGeometry->GetShapeData(&pShape);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 1077);
        return hr;
    }

    CBaseMatrix matTop;
    m_matrixStack.Top(&matTop);
    CMilRectF rc;
    pShape->GetFigure(0).GetAsWellOrderedRectangle(rc);
    matTop.Transform2DBounds(rc, rc);

    hr = static_cast<CBaseClipStack &>(m_clipStack).Push(rc);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 1088);
        return hr;
    }
    hr = m_pushStack.Push(PushType_Clip);
    if (FAILED(hr))
        DoStackCapture(hr, 1089);
    return hr;
}

// 0x7FF4E10F950 COcclusionContext::PopTransform
void COcclusionContext::PopTransform()
{
    PushType type;
    m_pushStack.Pop(&type);
    m_matrixStack.Pop();
}

// 0x7FF4E14B168 COcclusionContext::PopClip
void COcclusionContext::PopClip()
{
    PushType type;
    m_pushStack.Pop(&type);
    m_clipStack.Pop();
}

// 0x7FF4E10F8F0 COcclusionContext::Pop
HRESULT COcclusionContext::Pop()
{
    HRESULT hr = S_OK;
    if (m_cDisable)
    {
        EnableOcclusionCollection();
        return hr;
    }

    PushType type = PushType_Clip;
    hr = m_pushStack.Top(&type);
    if (FAILED(hr))
        DoStackCapture(hr, 1148);
    if (type != PushType_Clip)
        PopTransform();
    else
        PopClip();
    return hr;
}

// 0x7FF4E14AF14 COcclusionContext::PushTransform
HRESULT COcclusionContext::PushTransform(CMilTransformDuce *pTransform)
{
    HRESULT hr = S_OK;
    bool fAllows = false;
    if (m_cDisable || !pTransform)
    {
        DisableOcclusionCollection();
        return hr;
    }

    hr = CheckTransformAllowsOcclusion(pTransform, &fAllows);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 878);
        return hr;
    }
    if (!fAllows)
    {
        DisableOcclusionCollection();
        return hr;
    }
    hr = PushTransformInternal(pTransform);
    if (FAILED(hr))
        DoStackCapture(hr, 882);
    return hr;
}

// 0x7FF4E14AFA8 COcclusionContext::PushClip
HRESULT COcclusionContext::PushClip(CMilGeometryDuce *pGeometry)
{
    HRESULT hr = S_OK;
    bool fAllows = false;
    if (m_cDisable || !pGeometry)
    {
        DisableOcclusionCollection();
        return hr;
    }

    hr = CheckClipAllowsOcclusion(pGeometry, &fAllows);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 995);
        return hr;
    }
    if (!fAllows)
    {
        DisableOcclusionCollection();
        return hr;
    }
    hr = PushClipInternal(pGeometry);
    if (FAILED(hr))
        DoStackCapture(hr, 999);
    return hr;
}

// 0x7FF4E14B240 COcclusionContext::PushOpacity
HRESULT COcclusionContext::PushOpacity(const double &rOpacity, CMilSlaveResource *pOpacityAnimations)
{
    UNREFERENCED_PARAMETER(rOpacity);
    UNREFERENCED_PARAMETER(pOpacityAnimations);
    DisableOcclusionCollection();
    return S_OK;
}
