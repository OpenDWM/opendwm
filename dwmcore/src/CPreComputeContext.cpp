// docs/CPreComputeContext.md

#include "CPreComputeContext.h"
#include "CComposition.h"
#include "CContentBounder.h"
#include "CMilFilterEffectDuce.h"
#include "CMilGeometryDuce.h"
#include "CMilNode.h"
#include "CMilTransformDuce.h"
#include "CMilVisual.h"
#include "LayerEffects.h"
#include "Matrix3D.h"
#include "ProjectedShadow.h"

static inline CMilVisual *VisualOfNode(IGraphNode *pNode)
{
    return pNode ? static_cast<CMilVisual *>(pNode) : nullptr;
}

CPreComputeContext::CPreComputeContext() : m_pWalker(nullptr), m_pContentBounder(nullptr)
{
}

// 0x7FF4E0E4BF0 CPreComputeContext::Create
HRESULT CPreComputeContext::Create(CComposition *pComposition, CPreComputeContext **ppContext)
{
    void *pv = WPF::g_pProcessHeap->Alloc(sizeof(CPreComputeContext));
    CPreComputeContext *pContext = pv ? new (pv) CPreComputeContext() : nullptr;
    if (!pContext)
    {
        DoStackCapture(E_OUTOFMEMORY, 33);
        return E_OUTOFMEMORY;
    }

    HRESULT hr;
    UINT line;
    void *pvWalker = WPF::g_pProcessHeap->Alloc(sizeof(CGraphIterator));
    pContext->m_pWalker = pvWalker ? new (pvWalker) CGraphIterator(CGraphWalker::DirectionEncrypt) : nullptr;
    if (!pContext->m_pWalker)
    {
        hr = E_OUTOFMEMORY;
        line = 37;
    }
    else
    {
        hr = CContentBounder::Create(pComposition, &pContext->m_pContentBounder);
        if (SUCCEEDED(hr))
        {
            *ppContext = pContext;
            return hr;
        }
        line = 40;
    }

    DoStackCapture(hr, line);
    delete pContext;
    return hr;
}

// 0x7FF4E0E53DC CPreComputeContext::~CPreComputeContext
CPreComputeContext::~CPreComputeContext()
{
    if (m_pWalker)
    {
        m_pWalker->~CGraphIterator();
        WPF::g_pProcessHeap->Free(m_pWalker);
    }
    if (m_pContentBounder)
        delete m_pContentBounder;
}

// 0x7FF4E0B611C CPreComputeContext::PreSubgraph
HRESULT CPreComputeContext::PreSubgraph(int *pfVisitChildren)
{
    HRESULT hr = S_OK;
    UINT line;
    CMilVisual *pVisual = VisualOfNode(m_pWalker->GetCurrentNode());
    pVisual->UpdateEffectiveModes();        // PORT10: OpenDWM's visual modes (D4)

    DWORD renderOptions = pVisual->m_renderOptions;
    if (renderOptions & 0x10)
    {
        hr = m_interpolationStack.Push((MilBitmapInterpolationMode::Enum)((renderOptions >> 9) & 7));
        if (FAILED(hr))
        {
            line = 176;
            goto Failed;
        }
    }

    if (!m_dirtyRegion.m_cDisable)
        pVisual->m_visualFlags |= 1;

    {
        BYTE flags = pVisual->m_dirtyFlags;
        BOOL fVisit = (flags & 2) || (flags & 1);
        *pfVisitChildren = fVisit;
        if (fVisit)
        {
            pVisual->m_dirtyFlags &= ~0x40;
            pVisual->m_backdropFlags &= ~MilVisualBackdropFlags::Subtree;     // PORT10: OpenDWM (accent-plan §10)
        }
    }

    // PORT10: a visual whose filter effect spreads pixels (OpenDWM's blur, shadow or transform, D7d) redraws whole when
    // anything under it changes: what it draws anywhere depends on what is drawn around it.
    {
        const CMilFilterEffectDuce *pFilter = pVisual->GetFilterEffect();
        if ((pVisual->m_dirtyFlags & 0x12) && pFilter && pFilter->SpreadsPixels())
            pVisual->m_dirtyFlags |= 4;
        if ((pVisual->m_dirtyFlags & 0x12) && LayerEffects::Has(*pVisual) && LayerEffects::SpreadsPixels(*pVisual))
            pVisual->m_dirtyFlags |= 4;
    }

    if (pVisual->m_dirtyFlags & 4)
    {
        if ((pVisual->m_dirtyFlags & 1) && !m_dirtyRegion.m_cDisable)
        {
            hr = AddToDirtyRegion(pVisual, &pVisual->m_rcBounds);
            if (FAILED(hr))
            {
                line = 209;
                goto Failed;
            }
        }
        m_dirtyRegion.Disable();
    }

    if ((pVisual->m_dirtyFlags & 0x12) && !m_dirtyRegion.m_cDisable)
    {
        // PORT10: OpenDWM's transform parent (D5c): the visual in its transform parent's space (CMilVisual.h).
        {
            CMILMatrix matCorrection;
            if (pVisual->GetTransformParentCorrection(m_pWalker, &matCorrection))
            {
                hr = m_matrixStack.Push(&matCorrection, true);
                if (FAILED(hr))
                {
                    line = 41751;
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
                hr = m_matrixStack.PushProjective(&matOffset);
            }
            else
            {
                float offsetX, offsetY;     // PORT10: pixel snapping (OpenDWM D7b)
                pVisual->GetWalkOffset(&offsetX, &offsetY);
                hr = m_matrixStack.PushOffset(offsetX, offsetY);
            }
            if (FAILED(hr))
            {
                line = 225;
                goto Failed;
            }
        }

        // PORT10: OpenDWM's 3D transforms (CMilVisual.h): the visual's own, its clip, then its effect's.
        if (pVisual->m_pTransform3D)
        {
            CMILMatrix matTransform;
            hr = pVisual->GetOwnTransform3D(&matTransform);
            if (FAILED(hr))
            {
                line = 231;
                goto Failed;
            }
            hr = m_matrixStack.PushProjective(&matTransform);
            if (FAILED(hr))
            {
                line = 232;
                goto Failed;
            }
        }
        else if (CMilTransformDuce *pTransform = pVisual->m_pTransform)
        {
            const CMILMatrix *pMatrix;
            hr = pTransform->GetMatrix(&pMatrix);
            if (FAILED(hr))
            {
                line = 231;
                goto Failed;
            }
            hr = m_matrixStack.Push(pMatrix, true);
            if (FAILED(hr))
            {
                line = 232;
                goto Failed;
            }
        }

        if (pVisual->m_pClip)
        {
            pVisual->PrepareClipForLayout();
            CMilRectF rcClip, rcWorld;
            hr = pVisual->m_pClip->GetBoundsSafe(&rcClip);
            if (FAILED(hr))
            {
                line = 238;
                goto Failed;
            }
            CBaseMatrix matTop;
            m_matrixStack.Top(&matTop);
            if (Matrix3D::IsProjective(matTop))     // PORT10: OpenDWM's perspective
                Matrix3D::TransformBounds(matTop, rcClip, &rcWorld);
            else
                matTop.Transform2DBounds(rcClip, rcWorld);
            hr = static_cast<CBaseClipStack &>(m_clipStack).Push(rcWorld);
            if (FAILED(hr))
            {
                line = 250;
                goto Failed;
            }
        }

        if (pVisual->GetEffectTransform())
        {
            CMILMatrix matEffect;
            hr = pVisual->GetEffectTransform3D(&matEffect);
            if (SUCCEEDED(hr))
                hr = m_matrixStack.PushProjective(&matEffect);
            if (FAILED(hr))
            {
                line = 41754;
                goto Failed;
            }
        }
    }

    if (pVisual->m_dirtyFlags & 1)
    {
        bool fHasBlur = false;
        hr = pVisual->GetContentBounds(m_pContentBounder, &pVisual->m_rcBounds, &fHasBlur);
        if (FAILED(hr))
        {
            line = 270;
            goto Failed;
        }
        if (ProjectedShadow::IsReceiver(*pVisual))      // PORT10: OpenDWM's projected shadows fall on all its size
            pVisual->m_rcBounds.Union(CMilRectF(0.0f, 0.0f, pVisual->m_layout.layoutWidth, pVisual->m_layout.layoutHeight));
        pVisual->m_dirtyFlags &= ~0x20;
        pVisual->m_dirtyFlags |= (fHasBlur ? 1 : 0) << 5;
        // PORT10: OpenDWM (docs/accent-plan.md §10): and whether it draws its window's backdrop.
        pVisual->m_backdropFlags &= ~MilVisualBackdropFlags::Content;
        if (pVisual->HasWindowBackdropContent())
            pVisual->m_backdropFlags |= MilVisualBackdropFlags::Content;
    }
    return hr;

Failed:
    DoStackCapture(hr, line);
    return hr;
}

// 0x7FF4E0B61E0 CPreComputeContext::PostSubgraph
HRESULT CPreComputeContext::PostSubgraph()
{
    HRESULT hr = S_OK;
    UINT line;
    CMilVisual *pParent = VisualOfNode(m_pWalker->GetParentNode());
    CMilVisual *pVisual = VisualOfNode(m_pWalker->GetCurrentNode());

    if (pVisual->m_dirtyFlags & 1)
    {
        // PORT10: OpenDWM's filter effect draws its output where the visual's drawing was (D7d).
        if (pVisual->GetFilterEffect())
            pVisual->GetFilterBounds(&pVisual->m_rcBounds);
        else if (pVisual->GetNodeKind() == MilNodeSlots::Visual::KindLayer)     // and its layer effects theirs
        {
            pVisual->m_rcFilterInput = pVisual->m_rcBounds;
            if (LayerEffects::Has(*pVisual))
                pVisual->m_rcBounds = LayerEffects::GetBounds(*pVisual);
        }
        hr = ConvertInnerToOuterBounds(pVisual, &pVisual->m_rcBounds);
        if (FAILED(hr))
        {
            line = 303;
            goto Failed;
        }
    }

    if (pParent)
    {
        bool fBlur = (pParent->m_dirtyFlags & 0x40) || (pVisual->m_dirtyFlags & 0x40) || (pVisual->m_dirtyFlags & 0x20);
        pParent->m_dirtyFlags &= ~0x40;
        pParent->m_dirtyFlags |= (fBlur ? 1 : 0) << 6;
        // PORT10: OpenDWM (docs/accent-plan.md §10): a visual with its own window background treatment supplies the
        // backdrop for itself and its descendants, so it does not force an outer window node to open a capture layer.
        if (pVisual->m_backdropFlags && !pVisual->HasWindowBackgroundTreatment())
            pParent->m_backdropFlags |= MilVisualBackdropFlags::Subtree;
        if (pParent->m_dirtyFlags & 1)
            pParent->m_rcBounds.Union(pVisual->m_rcBounds);
    }

    if (pVisual->m_dirtyFlags & 0x10)
    {
        CBaseMatrix matTop;
        m_matrixStack.Top(&matTop);

        CRectF<CoordinateSpace::PageInPixels> rcClip;
        const CRectF<CoordinateSpace::PageInPixels> *prcClip = nullptr;
        if (!m_clipStack.m_stack.IsEmpty())
        {
            m_clipStack.Top(&rcClip);
            prcClip = &rcClip;
        }

        MilBitmapInterpolationMode::Enum interpolationMode;
        hr = m_interpolationStack.Top(&interpolationMode);
        if (FAILED(hr))
        {
            line = 346;
            goto Failed;
        }
        hr = pVisual->CollectAdditionalDirtyRegion(
            &m_dirtyRegion,
            reinterpret_cast<const CMatrix<CoordinateSpace::LocalRenderingHPC, CoordinateSpace::PageInPixels> *>(&matTop),
            interpolationMode, prcClip);
        if (FAILED(hr))
        {
            line = 347;
            goto Failed;
        }
    }

    if ((pVisual->m_dirtyFlags & 0x12) && !m_dirtyRegion.m_cDisable)
    {
        if (pVisual->GetEffectTransform())          // PORT10: OpenDWM's effect transform, inside the clip
            m_matrixStack.Pop();
        if (pVisual->m_pTransform || pVisual->m_pTransform3D)  // PORT10: OpenDWM's 3D transform
            m_matrixStack.Pop();
        if (pVisual->m_pClip)
            m_clipStack.Pop();
        if (pVisual->HasOffset())                   // PORT10: OpenDWM's z offset
            m_matrixStack.Pop();
        CMILMatrix matCorrection;                   // PORT10: OpenDWM's transform parent (D5c)
        if (pVisual->GetTransformParentCorrection(m_pWalker, &matCorrection))
            m_matrixStack.Pop();
    }

    if (pVisual->m_dirtyFlags & 4)
    {
        m_dirtyRegion.Enable();
        hr = AddToDirtyRegion(pVisual, &pVisual->m_rcBounds);
        if (FAILED(hr))
        {
            line = 382;
            goto Failed;
        }
    }

    if (pVisual->m_renderOptions & 0x10)
        m_interpolationStack.Pop();
    pVisual->m_dirtyFlags &= 0xE8;
    return hr;

Failed:
    DoStackCapture(hr, line);
    return hr;
}

// 0x7FF4E0B6E70 CPreComputeContext::PreCompute
HRESULT CPreComputeContext::PreCompute(CMilVisual *pRoot, const CBaseMatrix *pBase, const CMilRectF *prcBounds, UINT cDirty,
                                       const MilRectF *prgDirty, float rThreshold,
                                       MilBitmapInterpolationMode::Enum interpolationMode, int fUnused)
{
    UNREFERENCED_PARAMETER(interpolationMode);
    UNREFERENCED_PARAMETER(fUnused);
    HRESULT hr;
    UINT line;

    if (!prcBounds)
    {
        hr = E_FAIL;
        line = 88;
        goto Failed;
    }

    m_interpolationStack.Clear();
    hr = m_interpolationStack.Push(MilBitmapInterpolationMode::Linear);
    if (FAILED(hr))
    {
        line = 92;
        goto Failed;
    }

    m_dirtyRegion.Initialize(prcBounds, rThreshold);
    if (prgDirty)
    {
        for (UINT i = 0; i < cDirty; i++)
        {
            hr = m_dirtyRegion.Add(nullptr, &prgDirty[i]);
            if (FAILED(hr))
            {
                line = 105;
                goto Failed;
            }
        }
    }

    if (pBase)
    {
        hr = m_matrixStack.Push(static_cast<const CMILMatrix *>(pBase), true);
        if (FAILED(hr))
        {
            line = 115;
            goto Failed;
        }
    }

    // PORT10: 19041 non-ancestor transform parents (CTransformParentPreComputeHelper): when a visual's transform
    // parent (or an ancestor of it up to their LCA) moved in a sibling subtree, dirty the visual so this walk updates
    // its bounds and dirty region.
    if (pRoot && pRoot->m_pComposition && (pRoot->m_dirtyFlags & MilVisualDirtyFlags::SubtreeDirty))
    {
        const DynArray<CMilVisual *, 0> &tpVisuals = pRoot->m_pComposition->m_transformParentVisuals;
        const UINT cTp = tpVisuals.GetCount();
        for (UINT pass = 0; pass < cTp; ++pass)
        {
            bool fAny = false;
            for (UINT i = 0; i < cTp; ++i)
            {
                CMilVisual *pVisual = tpVisuals[i];
                if (!(pVisual->m_dirtyFlags & MilVisualDirtyFlags::Changed) && pVisual->IsTransformParentChainDirty())
                {
                    CMilVisual::PropagateFlags(pVisual, TRUE, TRUE, FALSE);
                    fAny = true;
                }
            }
            if (!fAny)
                break;
        }
    }

    hr = m_pWalker->Walk(pRoot ? static_cast<IGraphNode *>(pRoot) : nullptr, this);
    if (FAILED(hr))
    {
        line = 127;
        goto Failed;
    }

    if (pBase)
        m_matrixStack.Pop();
    m_interpolationStack.Pop();
    m_interpolationStack.Optimize();
    goto Done;

Failed:
    DoStackCapture(hr, line);

Done:
    m_matrixStack.Clear();
    return hr;
}

namespace
{
// PORT10: OpenDWM (docs/dcomp-plan.md D4). Bounds through a 3D transform. Through a matrix that keeps the plane in
// itself (a 2D one, or a perspective whose depth the transform mode flattens) they are the projected bounds in the
// parent's plane; through one that takes the plane out of itself (a rotation about x or y kept in depth, a z offset),
// where they land in the parent's plane depends on a perspective above: infinite.
void TransformBounds3D(const CMILMatrix &matrix, CMilRectF *prcBounds)
{
    if (Matrix3D::KeepsPlane(matrix))
        Matrix3D::TransformBounds(matrix, *prcBounds, prcBounds);
    else
        *prcBounds = CMilRectF::sc_rcInfinite;
}

// The visual's own transform, then its offset with a z, as 10240 composes them.
HRESULT ConvertInnerToOuterBounds3D(const CMilVisual *pVisual, CMilRectF *prcBounds)
{
    CMILMatrix matLocal;
    HRESULT hr = pVisual->GetOwnTransform3D(&matLocal);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 41011);
        return hr;
    }
    CMILMatrix matOffset;
    pVisual->GetOffset3D(&matOffset);
    matLocal.Multiply(matOffset);
    TransformBounds3D(matLocal, prcBounds);
    return hr;
}
}

// 0x7FF4E0D94B8 CPreComputeContext::ConvertInnerToOuterBounds
HRESULT CPreComputeContext::ConvertInnerToOuterBounds(CMilVisual *pVisual, CMilRectF *prcBounds)
{
    HRESULT hr = S_OK;
    // PORT10: OpenDWM's effect transform first, inside the clip (CMilVisual.h).
    if (pVisual->GetEffectTransform())
    {
        CMILMatrix matEffect;
        hr = pVisual->GetEffectTransform3D(&matEffect);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 41012);
            return hr;
        }
        TransformBounds3D(matEffect, prcBounds);
    }

    if (pVisual->m_pClip)
    {
        pVisual->PrepareClipForLayout();
        CMilRectF rcClip;
        hr = pVisual->m_pClip->GetBoundsSafe(&rcClip);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 461);
            return hr;
        }
        prcBounds->Intersect(rcClip);
    }

    // PORT10: OpenDWM's transform parent (D5c): where the visual lands in its parent's space depends on the transforms of
    // its ancestors up to its transform parent, which change without the visual: infinite, which their clips bound.
    if (pVisual->HasTransformParent())
    {
        if (prcBounds->left < prcBounds->right && prcBounds->top < prcBounds->bottom)
            *prcBounds = CMilRectF::sc_rcInfinite;
        return hr;
    }

    if (pVisual->m_pTransform3D || pVisual->m_layout.offsetZ != 0.0f)
        return ConvertInnerToOuterBounds3D(pVisual, prcBounds);     // PORT10
    if (CMilTransformDuce *pTransform = pVisual->m_pTransform)
    {
        const CMILMatrix *pMatrix;
        hr = pTransform->GetMatrix(&pMatrix);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 475);
            return hr;
        }
        pMatrix->Transform2DBounds(*prcBounds, *prcBounds);
    }

    float offsetX, offsetY;                 // PORT10: pixel snapping (OpenDWM D7b)
    pVisual->GetWalkOffset(&offsetX, &offsetY);
    float left = offsetX + prcBounds->left;
    float right = offsetX + prcBounds->right;
    float top = offsetY + prcBounds->top;
    float bottom = offsetY + prcBounds->bottom;
    prcBounds->left = left;
    prcBounds->top = top;
    prcBounds->right = right;
    prcBounds->bottom = bottom;
    if (right < left || bottom < top)
        *prcBounds = CMilRectF::sc_rcInfinite;
    return hr;
}

// 0x7FF4E0D95C8 CPreComputeContext::AddToDirtyRegion
HRESULT CPreComputeContext::AddToDirtyRegion(CMilVisual *pVisual, const CMilRectF *prc)
{
    CBaseMatrix matTop;
    m_matrixStack.Top(&matTop);

    CMilRectF rcWorld;
    if (Matrix3D::IsProjective(matTop))     // PORT10: OpenDWM's perspective
        Matrix3D::TransformBounds(matTop, *prc, &rcWorld);
    else
        matTop.Transform2DBoundsConservative(*prc, rcWorld);
    if (!m_clipStack.m_stack.IsEmpty())
    {
        CRectF<CoordinateSpace::PageInPixels> rcClip;
        m_clipStack.Top(&rcClip);
        rcWorld.Intersect(rcClip);
    }

    HRESULT hr = m_dirtyRegion.Add(pVisual, &rcWorld);
    if (FAILED(hr))
        DoStackCapture(hr, 438);
    return hr;
}
