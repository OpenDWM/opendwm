// docs/CMilVisual.md

#include "CMilComponentTransform3DDuce.h"
#include "CMilVisual.h"
#include "CMilNode.h"
#include "ContentImage.h"
#include "DropShadow.h"
#include "LayerEffects.h"
#include "Lighting.h"
#include "CMilProxyGeometryDuce.h"
#include "ShapeTree.h"
#include "platform/DragRegions.h"
#include "CContentBounder.h"
#include "CDrawingContext.h"
#include "CMilCachedVisualImageDuce.h"
#include "CPreComputeContext.h"
#include "COcclusionContext.h"
#include "CMilSlaveRenderData.h"
#include "CComposition.h"
#include "CDirtyRegion2.h"
#include "CMilGeometryDuce.h"
#include "CMilScheduleManager.h"
#include "CMilSlaveHandleTable.h"
#include "CWindowNode.h"
#include "CMilSlaveRenderData.h"
#include "CMilTransformDuce.h"
#include "CMilTransform3DDuce.h"
#include "CMilEffectGroupDuce.h"
#include "CMilFilterEffectDuce.h"
#include "CMilPrimitiveDuce.h"
#include "CMilPrimitiveGroupDuce.h"
#include "CMilCompositionBrushDuce.h"
#include "CMilCompositionSurfaceBitmapDuce.h"
#include "CMilHwndBitmapDuce.h"
#include "CMilRectangleGeometryDuce.h"
#include "CMilVisualGroupDuce.h"
#include "CMilVisualReferenceControllerDuce.h"
#include "CMilExpressionValue.h"
#include "CGraphWalker.h"
#include "Matrix3D.h"
#include "SharedVisuals.h"
#include "CFloatFPU.h"
#include "ProjectedShadow.h"
#include <math.h>
#include <string.h>

struct CMilVisualTransformLinks
{
    CMilVisualReferenceControllerDuce *pTransformParentRef;
    DynArray<CMilVisual *, 0> transformChildren;
    DynArray<CMilVisualReferenceControllerDuce *, 0> refControllers;
};

namespace
{
CMilVisualTransformLinks *EnsureTransformLinks(CMilVisual *pVisual)
{
    if (!pVisual->m_pTransformLinks)
        pVisual->m_pTransformLinks = HeapNew<CMilVisualTransformLinks>();
    return pVisual->m_pTransformLinks;
}
}

// 0x7FF4E0E1AAC CMilVisual::CMilVisual
// The factory zeroes the object; the opacity starts at 1, the occlusion order at INT_MIN, and the visual renders for
// captures.
CMilVisual::CMilVisual(CComposition *pComposition)
{
    m_pScheduleRecord = nullptr;
    m_visualFlags &= ~MilVisualFlags::ColorTransformRoot;
    m_visualFlags |= MilVisualFlags::RenderForCapture;
    m_alpha = 1.0;
    m_opacity = 1.0f;
    m_pComposition = pComposition;
    m_z = static_cast<int>(0x80000000);
    // PORT10: OpenDWM's modes are the parent's until the visual sets one (D4).
    m_modes.opacityMode = MilVisualModes::c_inheritMode;
    m_modes.backfaceVisibility = MilVisualModes::c_inheritMode;
    m_modes.transformMode = MilVisualModes::c_inheritMode;
    m_borderModes.own = MilVisualBorderModes::c_inherit;
    m_borderModes.effective = MilVisualBorderMode::Hard;
}

// 0x7FF4E0F0D20 CMilVisual::~CMilVisual
CMilVisual::~CMilVisual()
{
    // PORT10: OpenDWM's transform parents (D5c, 19041 CVisualReferenceController): detach our controller notifier first,
    // leave our transform parent's list and composition list, then clear any visuals/controllers pointing to us.
    CMilVisualReferenceControllerDuce *pParentRef = nullptr;
    if (m_pTransformLinks)
    {
        pParentRef = m_pTransformLinks->pTransformParentRef;
        m_pTransformLinks->pTransformParentRef = nullptr;
    }
    UnRegisterNotifier(pParentRef);
    if (m_pTransformParent)
    {
        if (m_pTransformParent->m_pTransformLinks)
            m_pTransformParent->m_pTransformLinks->transformChildren.Remove(this);
        if (m_pComposition)
            m_pComposition->m_transformParentVisuals.Remove(this);
        m_pTransformParent = nullptr;
    }
    if (m_pTransformLinks)
    {
        CMilVisualTransformLinks *pLinks = m_pTransformLinks;
        m_pTransformLinks = nullptr;
        for (UINT i = 0; i < pLinks->transformChildren.GetCount(); ++i)
        {
            CMilVisual *pChild = pLinks->transformChildren[i];
            pChild->m_pTransformParent = nullptr;
            if (pChild->m_pComposition)
                pChild->m_pComposition->m_transformParentVisuals.Remove(pChild);
        }
        for (UINT i = 0; i < pLinks->refControllers.GetCount(); ++i)
            pLinks->refControllers[i]->OnVisualDestroyed();
        pLinks->~CMilVisualTransformLinks();
        WPF::g_pProcessHeap->Free(pLinks);
    }
    UnregisterVisualGroups();
    RemoveAllChildren();
    UnRegisterNotifier(m_pContent);
    UnRegisterNotifier(m_pTransform);
    UnRegisterNotifier(m_pClip);
    // BUG FIX (dwmcore.md §16.1): the original does not unregister the colour transform, which keeps a reference on it
    // and leaves this freed visual in its dependents.
    UnRegisterNotifier(m_pColorTransform);
    // PORT10: OpenDWM's 3D transform, effect, and window background treatment.
    UnRegisterNotifier(m_pTransform3D);
    UnRegisterNotifier(m_pEffect);
    UnRegisterNotifier(m_pBackgroundTreatment);
    if (m_pNode)
    {
        m_pNode->UnRegisterNotifiers();
        WPF::g_pProcessHeap->Free(m_pNode);
    }
    if (m_pAdditionalDirtyRects)
    {
        m_pAdditionalDirtyRects->~DynArray();
        WPF::g_pProcessHeap->Free(m_pAdditionalDirtyRects);
    }
    if (m_pScheduleRecord)
        m_pComposition->GetScheduleManager()->Unschedule(&m_pScheduleRecord);
}

// 0x7FF4E0B5AB0 CMilVisual::IsOfType
namespace
{
// OpenDWM: 10240's CPropertyChangeResource::NotifyVector3PropertyChanged (0x1800839DC, property 24) and
// NotifyVector2PropertyChanged (0x180083A0C, property 25): told when the application has a callback and the property's
// bit in the mask (ShouldNotify 0x1800839B8).
void NotifyPropertyChanged(const CMilVisual *pVisual, UINT property, UINT valueType, const float *pValue)
{
    if (!pVisual->m_notifier.ShouldNotify() || !((pVisual->m_propertyChangeMask >> property) & 1))
        return;
    MIL_MESSAGE message;
    memset(&message, 0, sizeof(message));
    message.type = MilMessageClass::PropertyChange;
    message.propertyChange.property = property;
    message.propertyChange.valueType = valueType;
    memcpy(message.propertyChange.rgf, pValue, GetExpressionTypeChannelCount(valueType) * sizeof(float));
    pVisual->m_notifier.Post(&message);
}
}

// OpenDWM: also a notification resource (10240's CPropertyChangeResource::IsOfType 0x180083A40, types 92 and 93).
bool CMilVisual::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_VISUAL || type == TYPE_NOTIFICATIONRESOURCE;
}

// 0x7FF4E0D72A0 CMilVisual::OnChanged
// A resource of the visual changed: the visual itself propagates the change, the notification walk stops here.
BOOL CMilVisual::OnChanged(NotificationEventArgs::Flags flags)
{
    UNREFERENCED_PARAMETER(flags);
    // PORT10: 19041 CVisual::OnChanged (0x18006E3A0): sync resolved transform parent when CVisualReferenceController
    // updates (0x1B1 typically arrives in the same batch before 0x200 sets the controller's visual).
    if (m_pTransformLinks && m_pTransformLinks->pTransformParentRef)
    {
        CMilVisual *pTarget = m_pTransformLinks->pTransformParentRef->m_pVisual;
        if (pTarget != m_pTransformParent)
            SetTransformParent(pTarget);
    }
    PropagateFlags(this, TRUE, TRUE, FALSE);
    return FALSE;
}

// 0x7FF4E0B4250 CMilVisual::NotifyVisualTreeListeners
// The dependents other than the parent (the visual groups' visuals, cached visual images, ...).
void CMilVisual::NotifyVisualTreeListeners()
{
    UINT cDependents = static_cast<UINT>(m_dependents.GetCount());
    for (UINT i = 0; i < cDependents; i++)
    {
        CMilSlaveResource *pDependent = m_dependents[i];
        if (pDependent != m_pParent)
            pDependent->NotifyOnChanged(NotificationEventArgs::None);
    }
}

// 0x7FF4E0B42A0 CMilVisual::PropagateFlags
// fSubtree marks the visual and its ancestors for the walk; fChanged marks the visual changed and fAdditional its
// additional dirty rects grown, which marks the ancestors' DescendantChanged. The walk up stops at the first ancestor
// that needs nothing new.
void CMilVisual::PropagateFlags(CMilVisual *pVisual, BOOL fSubtree, BOOL fChanged, BOOL fAdditional)
{
    DragRegions::NoteVisualChanged(pVisual);
    pVisual->NotifyVisualTreeListeners();

    bool fDescendantChanged = fAdditional || fChanged;
    for (CMilVisual *pParent = pVisual->GetParent(); pParent; pParent = pParent->GetParent())
    {
        if (!fSubtree || (pParent->m_dirtyFlags & MilVisualDirtyFlags::SubtreeDirty))
        {
            if (!fDescendantChanged)
                break;
            if (pParent->m_dirtyFlags & MilVisualDirtyFlags::DescendantChanged)
                break;
        }
        if (fSubtree)
            pParent->m_dirtyFlags |= MilVisualDirtyFlags::SubtreeDirty;
        if (fDescendantChanged)
            pParent->m_dirtyFlags |= MilVisualDirtyFlags::DescendantChanged;
        pParent->NotifyVisualTreeListeners();
    }

    if (fSubtree)
        pVisual->m_dirtyFlags |= MilVisualDirtyFlags::SubtreeDirty;
    if (fChanged)
        pVisual->m_dirtyFlags |= MilVisualDirtyFlags::Changed;
    if (fAdditional)
        pVisual->m_dirtyFlags |= MilVisualDirtyFlags::AdditionalDirty;
    if (pVisual->m_dirtyFlags & MilVisualDirtyFlags::Changed)
        pVisual->FreeAdditionalDirtyRects();
}

// (inlined in PropagateFlags, CollectAdditionalDirtyRegion and AddAdditionalDirtyRects)
void CMilVisual::FreeAdditionalDirtyRects()
{
    DynArray<MilRectF, 0> *pRects = m_pAdditionalDirtyRects;
    if (pRects)
    {
        pRects->~DynArray();
        WPF::g_pProcessHeap->Free(pRects);
        m_pAdditionalDirtyRects = nullptr;
    }
}

// 0x7FF4E0B6488 CMilVisual::EnterNode
bool CMilVisual::EnterNode()
{
    return EnterResource();
}

// 0x7FF4E0B64B0 CMilVisual::LeaveNode
void CMilVisual::LeaveNode()
{
    LeaveResource();
}

// 0x7FF4E14DB70 CMilVisual::CanEnterNode
bool CMilVisual::CanEnterNode() const
{
    return (m_flags & 6) == 0;
}

// 0x7FF4E0B83B0 CMilVisual::GetChildrenCount
UINT CMilVisual::GetChildrenCount() const
{
    return static_cast<UINT>(m_children.GetCount());
}

// 0x7FF4E0B8480 CMilVisual::GetChildAt
IGraphNode *CMilVisual::GetChildAt(UINT index)
{
    if (m_children.GetCount() <= index)
        return nullptr;
    CMilVisual *pChild = m_children[index];
    return pChild ? static_cast<IGraphNode *>(pChild) : nullptr;
}

// 0x7FF4E0B7380 CMilVisual::SetZ
void CMilVisual::SetZ(int z)
{
    m_z = z;
}

// 0x7FF4E0BAC90 CMilVisual::IsRenderForCapture
bool CMilVisual::IsRenderForCapture() const
{
    return (m_visualFlags & MilVisualFlags::RenderForCapture) != 0;
}

namespace
{
// PORT10: OpenDWM (docs/LayerEffects.md): the bounds of what CDrawingContext::DrawVisualContents draws of a visual, its
// children brought up to date first as DrawVisual brings them.
HRESULT GetVisualContentsBounds(CComposition *pComposition, CMilVisual *pVisual, CMilRectF *prcBounds)
{
    if (!pVisual || !pVisual->EnterNode())
        return S_OK;
    CPreComputeContext *pPreCompute = nullptr;
    CContentBounder *pBounder = nullptr;
    HRESULT hr = CContentBounder::Create(pComposition, &pBounder);  // the walk's own is in use
    if (SUCCEEDED(hr))
        hr = pVisual->GetContentBounds(pBounder, prcBounds, nullptr);
    if (SUCCEEDED(hr) && pVisual->GetChildrenCount())
        hr = CPreComputeContext::Create(pComposition, &pPreCompute);
    for (UINT i = 0; SUCCEEDED(hr) && i < pVisual->GetChildrenCount(); ++i)
    {
        CMilVisual *pChild = static_cast<CMilVisual *>(pVisual->GetChildAt(i));
        hr = CMilCachedVisualImageDuce::PreComputeHelper(pPreCompute, pChild);
        prcBounds->Union(pChild->m_rcBounds);
    }
    delete pPreCompute;
    delete pBounder;
    pVisual->LeaveNode();
    return TraceHR(hr, 44850);
}
}

// 0x7FF4E0D92F8 CMilVisual::GetContentBounds
// PORT10: a primitive group's bounds are the ones its client gave (10240's CPrimitiveGroup::GetBounds 0x1800562A0); a
// composition-surface bitmap's, its buffer's size; a primitive's, the visual's layout size (D7c); an hwnd bitmap's, its
// window's.
HRESULT CMilVisual::GetContentBounds(CContentBounder *pBounder, CMilRectF *prcBounds, bool *pfFlag)
{
    if (GetNodeKind() == MilNodeSlots::Visual::KindShape)
    {
        *prcBounds = CMilCompositionBrushDuce::GetBounds(m_layout.layoutWidth, m_layout.layoutHeight);
        if (pfFlag)
            *pfFlag = false;
        return S_OK;
    }
    if (GetNodeKind() == MilNodeSlots::Visual::KindRedirect)
    {
        if (pfFlag)
            *pfFlag = false;
        *prcBounds = CMilRectF(0.0f, 0.0f, 0.0f, 0.0f);
        return GetVisualContentsBounds(pBounder->m_pComposition, GetRedirectedVisual(), prcBounds);
    }
    if (const CMilNode *pShadow = GetDropShadow())
    {
        *prcBounds = CMilCompositionBrushDuce::GetBounds(m_layout.layoutWidth, m_layout.layoutHeight);
        prcBounds->Union(DropShadow::GetBounds(*pShadow, *prcBounds));
        if (pfFlag)
            *pfFlag = m_pContent && m_pContent->IsOfType(TYPE_COMPOSITIONBRUSH) &&
                      static_cast<const CMilCompositionBrushDuce *>(m_pContent)->HasBackdropBlur();
        return S_OK;
    }
    if (m_pContent && m_pContent->IsOfType(TYPE_DCOMPCONTENT))
    {
        HRESULT hr = S_OK;
        bool fBlur = false;
        if (m_pContent->IsOfType(TYPE_PRIMITIVEGROUP))
            *prcBounds = static_cast<CMilPrimitiveGroupDuce *>(m_pContent)->GetBounds();
        else if (m_pContent->IsOfType(TYPE_PRIMITIVE))
            *prcBounds = CMilPrimitiveDuce::GetBounds(m_layout.layoutWidth, m_layout.layoutHeight);
        else if (m_pContent->IsOfType(TYPE_COMPOSITIONBRUSH))
        {
            const auto *pBrush = static_cast<const CMilCompositionBrushDuce *>(m_pContent);
            *prcBounds = CMilCompositionBrushDuce::GetBounds(m_layout.layoutWidth, m_layout.layoutHeight);
            fBlur = pBrush->HasBackdropBlur();
        }
        else if (m_pContent->IsOfType(TYPE_HWNDBITMAP))
            hr = static_cast<CMilHwndBitmapDuce *>(m_pContent)->GetBounds(prcBounds);
        else
            *prcBounds = static_cast<CMilCompositionSurfaceBitmapDuce *>(m_pContent)->GetBounds();
        if (pfFlag)
            *pfFlag = fBlur;
        return hr;
    }
    return pBounder->GetContentBounds(m_pContent, prcBounds, pfFlag);
}

// PORT10: OpenDWM (docs/accent-plan.md §10).
bool CMilVisual::HasWindowBackdropContent() const
{
    return m_pContent && m_pContent->IsOfType(TYPE_COMPOSITIONBRUSH) &&
           static_cast<const CMilCompositionBrushDuce *>(m_pContent)->HasWindowBackdrop();
}

// 0x7FF4E0B890C CMilVisual::CollectOcclusion
HRESULT CMilVisual::CollectOcclusion(COcclusionContext *pContext)
{
    HRESULT hr = S_OK;
    if (m_pContent && m_pContent->IsOfType(TYPE_RENDERDATA))
    {
        hr = static_cast<CMilSlaveRenderData *>(m_pContent)->Draw(pContext ? static_cast<IDrawingContext *>(pContext)
                                                                           : nullptr);
        if (FAILED(hr))
            DoStackCapture(hr, 1084);
    }
    // PORT10: OpenDWM's backdrop and acrylic brushes blur what is under them, as glass does.
    else if (m_pContent && m_pContent->IsOfType(TYPE_COMPOSITIONBRUSH) &&
             static_cast<const CMilCompositionBrushDuce *>(m_pContent)->HasBackdropBlur())
    {
        hr = pContext->CollectGlassRectangle(
            CMilCompositionBrushDuce::GetBounds(m_layout.layoutWidth, m_layout.layoutHeight));
        if (FAILED(hr))
            DoStackCapture(hr, 41908);
    }
    return hr;
}

// 0x7FF4E0BEEEC CMilVisual::RenderContent
// PORT10: in the light of the composition lights that are for it (OpenDWM; docs/Lighting.md): drawn as an image first,
// unless its brush is an effect that takes the light itself. A redirect visual's visuals have lights of their own.
HRESULT CMilVisual::RenderContent(CDrawingContext *pContext)
{
    HRESULT hr = S_OK;
    Lighting::Lights lights;
    float rgToVisual[3][3];
    RECT rc;
    CMilRectF rcBounds(-1e6f, -1e6f, 1e6f, 1e6f);
    const CMilVisual *pPrevious = pContext->SetContentVisual(this);
    CContentImage content(pContext), lit(pContext);
    const bool fBrush = m_pContent && m_pContent->IsOfType(TYPE_COMPOSITIONBRUSH);
    if (pContext->IsBounding() || GetNodeKind() == MilNodeSlots::Visual::KindRedirect ||
        (!m_pContent && !GetDropShadow() && GetNodeKind() != MilNodeSlots::Visual::KindShape) ||
        (fBrush && static_cast<const CMilCompositionBrushDuce *>(m_pContent)->TakesLight()) ||
        !Lighting::GetLights(*this, &lights) || !Lighting::GetToVisual(pContext, &rgToVisual))
    {
        hr = RenderUnlitContent(pContext);
        goto Cleanup;
    }
    if (fBrush || GetNodeKind() == MilNodeSlots::Visual::KindShape)
    {
        rcBounds = CMilCompositionBrushDuce::GetBounds(m_layout.layoutWidth, m_layout.layoutHeight);
        if (const CMilNode *pShadow = GetDropShadow())
            rcBounds.Union(DropShadow::GetBounds(*pShadow, rcBounds));
        if (!CContentImage::GetShownRect(pContext, rcBounds, &rc))
            goto Cleanup;
    }
    else if (!CContentImage::ClipToTarget(pContext, rcBounds, &rc))
    {
        goto Cleanup;
    }
    IFC(content.Create(rc), 44852);
    IFC(content.Begin(), 44853);
    hr = RenderUnlitContent(pContext);
    content.End();
    IFC(hr, 44854);
    IFC(lit.Create(rc), 44855);
    IFC(Lighting::Draw(*this, lights, rgToVisual, nullptr, &content.Get(), lit.GetOutput()), 44856);
    IFC(CContentImage::Show(pContext, lit.Get(), pContext->GetContentOpacity()), 44857);
Cleanup:
    pContext->SetContentVisual(pPrevious);
    if (SUCCEEDED(hr))
        hr = ProjectedShadow::Draw(pContext, *this, ProjectedShadow::BelowChildren);
    return hr;
}

// PORT10: or a primitive group's, a composition-surface bitmap's, a primitive's or an hwnd bitmap's (OpenDWM;
// docs/dcomp-plan.md D2d, D2e, D7c), a primitive at the visual's layout size (10240's CVisual::RenderContent 0x180028970:
// its +148).
HRESULT CMilVisual::RenderUnlitContent(CDrawingContext *pContext)
{
    HRESULT hr = S_OK;
    if (GetNodeKind() == MilNodeSlots::Visual::KindShape)
        return TraceHR(ShapeTree::Draw(pContext, *m_pNode, m_layout.layoutWidth, m_layout.layoutHeight), 44784);
    if (GetNodeKind() == MilNodeSlots::Visual::KindRedirect)
        return TraceHR(pContext->DrawVisualContents(GetRedirectedVisual()), 44847);
    if (const CMilNode *pShadow = GetDropShadow())
    {
        const auto *pBrush = m_pContent && m_pContent->IsOfType(TYPE_COMPOSITIONBRUSH)
                                 ? static_cast<const CMilCompositionBrushDuce *>(m_pContent)
                                 : nullptr;
        TraceHR(DropShadow::Draw(pContext, *pShadow, m_layout.layoutWidth, m_layout.layoutHeight, pBrush,
                                 pShadow->Float(MilNodeSlots::DropShadow::Opacity) * pContext->GetContentOpacity()),
                44848);
    }
    if (m_pContent)
    {
        if (m_pContent->IsOfType(TYPE_PRIMITIVEGROUP))
            hr = static_cast<CMilPrimitiveGroupDuce *>(m_pContent)->Draw(pContext);
        else if (m_pContent->IsOfType(TYPE_COMPOSITIONSURFACEBITMAP))
            hr = static_cast<CMilCompositionSurfaceBitmapDuce *>(m_pContent)->Draw(pContext);
        else if (m_pContent->IsOfType(TYPE_PRIMITIVE))
            hr = static_cast<CMilPrimitiveDuce *>(m_pContent)->Draw(pContext, m_layout.layoutWidth,
                                                                       m_layout.layoutHeight);
        else if (m_pContent->IsOfType(TYPE_COMPOSITIONBRUSH))
            hr = static_cast<CMilCompositionBrushDuce *>(m_pContent)->Draw(pContext, m_layout.layoutWidth,
                                                                           m_layout.layoutHeight);
        else if (m_pContent->IsOfType(TYPE_HWNDBITMAP))
            hr = static_cast<CMilHwndBitmapDuce *>(m_pContent)->Draw(pContext);
        else
            hr = static_cast<CMilSlaveRenderData *>(m_pContent)->Draw(pContext);
        if (FAILED(hr))
            DoStackCapture(hr, 1110);
    }
    return hr;
}

// 0x7FF4E0B96B0 CMilVisual::CollectAdditionalDirtyRegion
// Adds the rects of the removed children (in page space, clipped) to the dirty region, then drops them.
HRESULT CMilVisual::CollectAdditionalDirtyRegion(
    CDirtyRegion2 *pRegion, const CMatrix<CoordinateSpace::LocalRenderingHPC, CoordinateSpace::PageInPixels> *pMatrix,
    MilBitmapInterpolationMode::Enum interpolationMode, const CRectF<CoordinateSpace::PageInPixels> *prcClip)
{
    UNREFERENCED_PARAMETER(interpolationMode);
    HRESULT hr = S_OK;
    if (m_pAdditionalDirtyRects)
    {
        for (UINT i = 0; i < m_pAdditionalDirtyRects->GetCount(); i++)
        {
            const MilRectF &rcLocal = (*m_pAdditionalDirtyRects)[i];
            CMilRectF rc;
            CMilRectF rcRemoved(rcLocal.left, rcLocal.top, rcLocal.right, rcLocal.bottom);
            if (Matrix3D::IsProjective(*pMatrix))      // PORT10: OpenDWM's perspective
                Matrix3D::TransformBounds(*pMatrix, rcRemoved, &rc);
            else
                pMatrix->Transform2DBoundsConservative(rcRemoved, rc);
            if (prcClip)
                rc.Intersect(*prcClip);
            hr = pRegion->Add(this, &rc);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 1034);
                break;
            }
        }
    }
    FreeAdditionalDirtyRects();
    return hr;
}

// 0x7FF4E0E2110 CMilVisual::ProcessSetOffset
// PORT10: OpenDWM's extended form carries a z (milcore.h).
HRESULT CMilVisual::ProcessSetOffset(CMilSlaveHandleTable *pTable, const MILCMD_VISUAL_SETOFFSET *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    SetOffset(static_cast<float>(pCmd->offsetX), static_cast<float>(pCmd->offsetY), static_cast<float>(pCmd->offsetZ));
    return S_OK;
}

// 0x7FF4E0E2134 CMilVisual::SetOffset
// PORT10: the offset is the layout's (MilVisualLayout), and the walkers' offset (+0x90) follows it. The original stores
// x and y there and propagates when either changed; without a relative offset that is what UpdateLayoutOffset does. A
// change of z alone propagates too, as 10240's CVisual::SetOffset (0x18002B434) does.
void CMilVisual::SetOffset(float x, float y, float z)
{
    if (m_layout.offsetX != x || m_layout.offsetY != y || m_layout.offsetZ != z)
    {
        bool fZChanged = m_layout.offsetZ != z;
        m_layout.offsetX = x;
        m_layout.offsetY = y;
        m_layout.offsetZ = z;
        if (!UpdateLayoutOffset() && fZChanged)
            PropagateFlags(this, TRUE, TRUE, FALSE);
        float rgf[3] = {x, y, z};
        NotifyPropertyChanged(this, MilAnimatedProperty::VisualOffset, MilExpressionType::Vector3, rgf);
    }
}

// OpenDWM: VISUAL_SETSIZE (10240's CVisual::SetSize 0x18002B514).
HRESULT CMilVisual::ProcessSetSize(CMilSlaveHandleTable *pTable, const MILCMD_VISUAL_SETSIZE *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    SetSize(static_cast<float>(pCmd->x), static_cast<float>(pCmd->y));
    return S_OK;
}

// OpenDWM: VISUAL_SETRELATIVEOFFSET (10240's CVisual::SetRelativeOffset 0x180003F88).
HRESULT CMilVisual::ProcessSetRelativeOffset(CMilSlaveHandleTable *pTable, const MILCMD_VISUAL_SETRELATIVEOFFSET *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    SetRelativeOffset(static_cast<float>(pCmd->x), static_cast<float>(pCmd->y));
    return S_OK;
}

// OpenDWM: VISUAL_SETRELATIVESIZE (10240's CVisual::SetRelativeSize 0x18002960C).
HRESULT CMilVisual::ProcessSetRelativeSize(CMilSlaveHandleTable *pTable, const MILCMD_VISUAL_SETRELATIVESIZE *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    SetRelativeSize(static_cast<float>(pCmd->x), static_cast<float>(pCmd->y));
    return S_OK;
}

// OpenDWM
void CMilVisual::SetSize(float width, float height)
{
    if (m_layout.width != width || m_layout.height != height)
    {
        m_layout.width = width;
        m_layout.height = height;
        UpdateLayoutSize();
        float rgf[2] = {width, height};
        NotifyPropertyChanged(this, MilAnimatedProperty::VisualSize, MilExpressionType::Vector2, rgf);
    }
}

// OpenDWM: 10240's 0xB3 (CComposition's dispatcher stores it in the CPropertyChangeResource, +48).
HRESULT CMilVisual::ProcessSetPropertyChangeMask(CMilSlaveHandleTable *pTable,
                                                 const MILCMD_VISUAL_SETPROPERTYCHANGEMASK *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    m_propertyChangeMask = pCmd->mask;
    return S_OK;
}

// OpenDWM: 10240's CNotificationResource::ProcessSetCallbackId (0x180111AA8) of a visual.
HRESULT CMilVisual::ProcessSetCallbackId(IMilServerChannel *pChannel,
                                         const MILCMD_NOTIFICATIONRESOURCE_SETCALLBACKID *pCmd)
{
    m_notifier.SetCallbackId(pChannel, pCmd->callbackId);
    return S_OK;
}

// OpenDWM
void CMilVisual::SetRelativeOffset(float x, float y)
{
    if (m_layout.relativeOffsetX != x || m_layout.relativeOffsetY != y)
    {
        m_layout.relativeOffsetX = x;
        m_layout.relativeOffsetY = y;
        UpdateLayoutOffset();
    }
}

// OpenDWM
void CMilVisual::SetRelativeSize(float width, float height)
{
    if (m_layout.relativeWidth != width || m_layout.relativeHeight != height)
    {
        m_layout.relativeWidth = width;
        m_layout.relativeHeight = height;
        UpdateLayoutSize();
    }
}

// OpenDWM: an animation's value, 10240's CVisual::SetProperty (0x1801050B0) for a float: one coordinate changes, the
// others stay.
HRESULT CMilVisual::SetProperty(UINT property, float value)
{
    switch (property)
    {
    case MilAnimatedProperty::VisualOffsetX:
        SetOffset(value, m_layout.offsetY, m_layout.offsetZ);
        break;
    case MilAnimatedProperty::VisualOffsetY:
        SetOffset(m_layout.offsetX, value, m_layout.offsetZ);
        break;
    case MilAnimatedProperty::VisualOffsetZ:
        SetOffset(m_layout.offsetX, m_layout.offsetY, value);
        break;
    case MilAnimatedProperty::VisualWidth:
        SetSize(value, m_layout.height);
        break;
    case MilAnimatedProperty::VisualHeight:
        SetSize(m_layout.width, value);
        break;
    case MilAnimatedProperty::VisualOpacity:
        SetOpacity(value);
        break;
    case MilAnimatedProperty::VisualRelativeOffsetX:
        SetRelativeOffset(value, m_layout.relativeOffsetY);
        break;
    case MilAnimatedProperty::VisualRelativeOffsetY:
        SetRelativeOffset(m_layout.relativeOffsetX, value);
        break;
    case MilAnimatedProperty::VisualRelativeWidth:
        SetRelativeSize(value, m_layout.relativeHeight);
        break;
    case MilAnimatedProperty::VisualRelativeHeight:
        SetRelativeSize(m_layout.relativeWidth, value);
        break;
    case MilAnimatedProperty::VisualVisible:
        if (((m_options & MilVisualOptions::Hidden) != 0) != (value == 0.0f))
        {
            if (value != 0.0f)
                m_options &= ~MilVisualOptions::Hidden;
            else
                m_options |= MilVisualOptions::Hidden;
            PropagateFlags(this, TRUE, TRUE, FALSE);
        }
        break;
    default:
        return TraceHR(E_INVALIDARG, 40941);
    }
    return S_OK;
}

// OpenDWM: 10240's CVisual::SetProperty (0x1801050B0) for any type: a float above; the size as a vector2, the offset as
// a vector3.
HRESULT CMilVisual::SetProperty(UINT property, UINT valueType, const float *pValue)
{
    if (valueType == MilExpressionType::Scalar)
        return SetProperty(property, *pValue);
    if (valueType == MilExpressionType::Vector2 && property == MilAnimatedProperty::VisualSize)
        SetSize(pValue[0], pValue[1]);
    else if (valueType == MilExpressionType::Vector3 && property == MilAnimatedProperty::VisualOffset)
        SetOffset(pValue[0], pValue[1], pValue[2]);
    else if (valueType == MilExpressionType::Vector3 && property == MilAnimatedProperty::VisualRelativeOffset)
        SetRelativeOffset(pValue[0], pValue[1]);
    else if (valueType == MilExpressionType::Vector2 && property == MilAnimatedProperty::VisualRelativeSize)
        SetRelativeSize(pValue[0], pValue[1]);
    else
        return TraceHR(E_INVALIDARG, 40942);
    return S_OK;
}

// OpenDWM: 10240's CVisual::GetSourcePropertyValue (0x180104730): the opacity, the offset and the size as set (not the
// layout's).
HRESULT CMilVisual::GetSourcePropertyValue(UINT property, CMilExpressionValue *pValue) const
{
    switch (property)
    {
    case MilAnimatedProperty::VisualOpacity:
        pValue->SetScalar(m_opacity);
        return S_OK;
    case MilAnimatedProperty::VisualOffset:
    {
        float rg[3] = {m_layout.offsetX, m_layout.offsetY, m_layout.offsetZ};
        return pValue->Set(MilExpressionType::Vector3, rg);
    }
    case MilAnimatedProperty::VisualSize:
    {
        float rg[2] = {m_layout.width, m_layout.height};
        return pValue->Set(MilExpressionType::Vector2, rg);
    }
    case MilAnimatedProperty::VisualRelativeOffset:
    {
        float rg[3] = {m_layout.relativeOffsetX, m_layout.relativeOffsetY, 0.0f};
        return pValue->Set(MilExpressionType::Vector3, rg);
    }
    case MilAnimatedProperty::VisualRelativeSize:
    {
        float rg[2] = {m_layout.relativeWidth, m_layout.relativeHeight};
        return pValue->Set(MilExpressionType::Vector2, rg);
    }
    case MilAnimatedProperty::VisualVisible:
        pValue->SetScalar((m_options & MilVisualOptions::Hidden) ? 0.0f : 1.0f);
        return S_OK;
    default:
        return TraceHR(E_INVALIDARG, 40943);
    }
}

// OpenDWM: 10240's CVisual::SetOpacity (0x180105068). Unlike Windows 7's (VISUAL_SETALPHA) it never makes a layer: the
// content and each child draw with it (CDrawingContext::GetOpacities).
void CMilVisual::SetOpacity(float opacity)
{
    if (m_opacity != opacity)
    {
        m_opacity = opacity;
        PropagateFlags(this, FALSE, TRUE, FALSE);
    }
}

// OpenDWM: 10240's dispatcher for VISUAL_SETOPACITY (CComposition::ProcessCommandBatch, opcode 0x41) calls
// CVisual::SetOpacity (0x180105068), the visual's animated opacity's setter.
HRESULT CMilVisual::ProcessSetOpacity(CMilSlaveHandleTable *pTable, const MILCMD_VISUAL_SETOPACITY *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    SetOpacity(pCmd->opacity);
    return S_OK;
}

// OpenDWM: the layout after the parent or its layout size changed.
void CMilVisual::UpdateLayout()
{
    UpdateLayoutSize();
    UpdateLayoutOffset();
}

// OpenDWM: the walkers' offset (+0x90), offset + relative offset × the parent's layout size (10240's
// CVisual::ComputeLayoutSize 0x180028430, read by GetEffectiveOffset 0x1800DD43C). True when it changed: then the
// visual is dirty, as when the original's SetOffset changes it.
bool CMilVisual::UpdateLayoutOffset()
{
    float parentWidth = m_pParent ? m_pParent->m_layout.layoutWidth : 0.0f;
    float parentHeight = m_pParent ? m_pParent->m_layout.layoutHeight : 0.0f;
    float x = parentWidth * m_layout.relativeOffsetX + m_layout.offsetX;
    float y = parentHeight * m_layout.relativeOffsetY + m_layout.offsetY;
    if (m_offsetX == x && m_offsetY == y)
        return false;
    m_offsetX = x;
    m_offsetY = y;
    PropagateFlags(this, TRUE, TRUE, FALSE);
    return true;
}

// OpenDWM: the layout size, size + relative size × the parent's layout size, at least 0 (10240's
// CVisual::ComputeLayoutSize 0x180028430; a NaN stays). When it changes the visual is dirty (its content may be laid
// out by it) and its children's layouts follow.
void CMilVisual::UpdateLayoutSize()
{
    float parentWidth = m_pParent ? m_pParent->m_layout.layoutWidth : 0.0f;
    float parentHeight = m_pParent ? m_pParent->m_layout.layoutHeight : 0.0f;
    float width = parentWidth * m_layout.relativeWidth + m_layout.width;
    float height = parentHeight * m_layout.relativeHeight + m_layout.height;
    if (width < 0.0f)
        width = 0.0f;
    if (height < 0.0f)
        height = 0.0f;
    if (m_layout.layoutWidth == width && m_layout.layoutHeight == height)
        return;
    m_layout.layoutWidth = width;
    m_layout.layoutHeight = height;
    PropagateFlags(this, TRUE, TRUE, FALSE);
    UINT cChildren = static_cast<UINT>(m_children.GetCount());
    for (UINT i = 0; i < cChildren; i++)
    {
        if (m_children[i])
            m_children[i]->UpdateLayout();
    }
}

// 0x7FF4E0E2258 CMilVisual::ProcessSetRenderOptions
// The options are packed into the state word: flags in bits 0-6, the prefilter override in 7-8, the interpolation
// mode in 9-11 and the fourth option in 12-15.
HRESULT CMilVisual::ProcessSetRenderOptions(CMilSlaveHandleTable *pTable, const MILCMD_VISUAL_SETRENDEROPTIONS *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    DWORD options = m_renderOptions;
    options ^= (options ^ pCmd->flags) & 0x7F;
    options ^= (options ^ (pCmd->interpolationMode << 9)) & 0xE00;
    options ^= (options ^ (pCmd->option10 << 12)) & 0xF000;
    options ^= (options ^ (pCmd->prefilterOverride << 7)) & 0x180;
    m_renderOptions = options;
    PropagateFlags(this, FALSE, TRUE, FALSE);
    return S_OK;
}

// 0x7FF4E0E2330 CMilVisual::ProcessSetContent
// PORT10: OpenDWM's VISUAL_SETCONTENT takes a primitive group or a composition-surface bitmap too, as 10240's takes any
// content (CVisual::ProcessSetContent 0x18002C220).
HRESULT CMilVisual::ProcessSetContent(const CMilSlaveHandleTable *pTable, const MILCMD_VISUAL_SETCONTENT *pCmd)
{
    HRESULT hr;
    CMilSlaveResource *pContent = nullptr;
    if (pCmd->value)
    {
        pContent = pTable->GetResource(pCmd->value, TYPE_RENDERDATA);
        if (!pContent)
            pContent = pTable->GetResource(pCmd->value, TYPE_DCOMPCONTENT);
        if (!pContent)
            IFCFAIL(UCEERR_MALFORMEDPACKET, 591);
    }
    IFC(SetContent(pContent), 595);
Cleanup:
    return hr;
}

// 0x7FF4E0E2380 CMilVisual::SetContent
HRESULT CMilVisual::SetContent(CMilSlaveResource *pContent)
{
    HRESULT hr = S_OK;
    if (pContent != m_pContent)
    {
        hr = RegisterNotifier(pContent);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 225);
        }
        else
        {
            UnRegisterNotifier(m_pContent);
            m_pContent = pContent;
            PropagateFlags(this, TRUE, TRUE, FALSE);
        }
    }
    return hr;
}

// 0x7FF4E0F1464 CMilVisual::ProcessRemoveAllChildren
HRESULT CMilVisual::ProcessRemoveAllChildren(const CMilSlaveHandleTable *pTable,
                                             const MILCMD_VISUAL_REMOVEALLCHILDREN *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    UNREFERENCED_PARAMETER(pCmd);
    RemoveAllChildren();
    PropagateFlags(this, TRUE, TRUE, FALSE);
    return S_OK;
}

// 0x7FF4E0F0DDC CMilVisual::RemoveAllChildren
void CMilVisual::RemoveAllChildren()
{
    SIZE_T cChildren = static_cast<UINT>(m_children.GetCount());
    for (SIZE_T i = 0; i < cChildren; i++)
    {
        CMilVisual *pChild = m_children[i];
        if (pChild)
        {
            pChild->SetParent(nullptr);
            pChild->UpdateLayout();     // PORT10: OpenDWM's layout follows the parent
            pChild->Release();
        }
    }
    m_children.Clear();
}

// 0x7FF4E0F04C8 CMilVisual::ProcessRemoveChild
// Unless the whole visual is redrawn anyway, the child's last bounds stay dirty (inflated by 7 for the effect bits).
// PORT10: OpenDWM's REMOVECHILD of a visual that is not a child does nothing, as 10240's CVisual::RemoveChild
// (0x18002B204) does; the original fails it (E_INVALIDARG at line 299), which no Windows 7 sender relies on.
HRESULT CMilVisual::ProcessRemoveChild(const CMilSlaveHandleTable *pTable, const MILCMD_VISUAL_REMOVECHILD *pCmd)
{
    HRESULT hr;
    CMilVisual *pChild = static_cast<CMilVisual *>(pTable->GetResource(pCmd->value, TYPE_VISUAL));
    if (!pChild)
        IFCFAIL(UCEERR_MALFORMEDPACKET, 629);
    if (pChild->m_pParent != this)
        return S_OK;
    hr = RemoveChildAndInvalidate(pChild);      // traces its own failures, as the original's inline body does

Cleanup:
    return hr;
}

// (the body of ProcessRemoveChild, 0x7FF4E0F04C8, after the child's lookup; also OpenDWM's INSERTCHILDAT of a child
// with another parent)
HRESULT CMilVisual::RemoveChildAndInvalidate(CMilVisual *pChild)
{
    HRESULT hr = S_OK;
    if (!(m_dirtyFlags & MilVisualDirtyFlags::Changed))
    {
        MilRectF rc = pChild->m_rcBounds;
        if (rc.left < rc.right && rc.top < rc.bottom &&
            (m_dirtyFlags & (MilVisualDirtyFlags::HasEffect40 | MilVisualDirtyFlags::HasEffect20)))
        {
            int inflate = static_cast<int>(ceilf(6.8999996f));
            rc.left = rc.left + (0.0f - static_cast<float>(inflate));
            rc.top = rc.top + (0.0f - static_cast<float>(inflate));
            rc.right = rc.right + static_cast<float>(inflate);
            rc.bottom = rc.bottom + static_cast<float>(inflate);
        }
        IFC(AddAdditionalDirtyRects(&rc), 683);
    }

    IFC(RemoveChild(pChild), 689);
    PropagateFlags(this, TRUE, FALSE, FALSE);

Cleanup:
    return hr;
}

// 0x7FF4E0F0618 CMilVisual::RemoveChild
HRESULT CMilVisual::RemoveChild(CMilVisual *pChild)
{
    if (!m_children.Remove(pChild))
    {
        DoStackCapture(E_INVALIDARG, 299);
        return E_INVALIDARG;
    }
    pChild->SetParent(nullptr);
    pChild->UpdateLayout();     // PORT10: OpenDWM's layout follows the parent
    pChild->Release();
    return S_OK;
}

// 0x7FF4E0F0660 CMilVisual::AddAdditionalDirtyRects
// Keeps up to 4 rects; a fifth makes the whole visual dirty instead.
HRESULT CMilVisual::AddAdditionalDirtyRects(const MilRectF *prc)
{
    HRESULT hr = S_OK;
    if (!(prc->right > prc->left && prc->bottom > prc->top))
        return hr;

    if (!m_pAdditionalDirtyRects)
    {
        void *pv = WPF::g_pProcessHeap->Alloc(sizeof(DynArray<MilRectF, 0>));
        m_pAdditionalDirtyRects = pv ? new (pv) DynArray<MilRectF, 0>() : nullptr;
        if (!m_pAdditionalDirtyRects)
        {
            hr = E_OUTOFMEMORY;
            DoStackCapture(hr, 726);
            return hr;
        }
    }

    if (m_pAdditionalDirtyRects->GetCount() >= 4)
    {
        FreeAdditionalDirtyRects();
        PropagateFlags(this, FALSE, TRUE, FALSE);
        return hr;
    }

    hr = m_pAdditionalDirtyRects->Add(*prc);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 744);
        return hr;
    }
    PropagateFlags(this, FALSE, FALSE, TRUE);
    return hr;
}

// 0x7FF4E0DB798 CMilVisual::ProcessInsertChildAt
// PORT10: OpenDWM's INSERTCHILDAT moves a child that has another parent, as 10240's CVisual::InsertChildAt
// (0x18002AF60) does: it leaves its parent first, which keeps its old place dirty as REMOVECHILD does. The original
// refuses such a child (E_INVALIDARG), which no Windows 7 sender relies on; a child of this visual is still refused.
HRESULT CMilVisual::ProcessInsertChildAt(const CMilSlaveHandleTable *pTable, const MILCMD_VISUAL_INSERTCHILDAT *pCmd)
{
    HRESULT hr;
    CMilVisual *pChild = static_cast<CMilVisual *>(pTable->GetResource(pCmd->hChild, TYPE_VISUAL));
    if (!pChild)
        IFCFAIL(UCEERR_MALFORMEDPACKET, 780);
    if (pChild->m_pParent && pChild->m_pParent != this)
        IFC(pChild->m_pParent->RemoveChildAndInvalidate(pChild), 40101);     // OpenDWM's line
    // PORT10: a window node's DirectComposition targets are not in its clients' indices (CWindowNode::GetChildIndex).
    IFC(InsertChildAt(pChild, IsOfType(TYPE_WINDOWNODE) ? static_cast<CWindowNode *>(this)->GetChildIndex(pCmd->index)
                                                       : pCmd->index), 783);
    PropagateFlags(this, TRUE, FALSE, FALSE);
    PropagateFlags(pChild, FALSE, TRUE, FALSE);
Cleanup:
    return hr;
}

// 0x7FF4E0DB830 CMilVisual::InsertChildAt
// A visual has one parent: inserting a parented child fails.
HRESULT CMilVisual::InsertChildAt(CMilVisual *pChild, UINT index)
{
    HRESULT hr;
    if (pChild->m_pParent)
        IFCFAIL(E_INVALIDARG, 274);
    IFC(m_children.InsertAt(pChild, index), 277);
    pChild->AddRef();
    pChild->SetParent(this);
    pChild->UpdateLayout();     // PORT10: OpenDWM's layout follows the parent
Cleanup:
    return hr;
}

// 0x7FF4E14DC58 CMilVisual::ProcessSetColorTransform
HRESULT CMilVisual::ProcessSetColorTransform(CMilSlaveHandleTable *pTable, const MILCMD_VISUAL_SETCOLORTRANSFORM *pCmd)
{
    HRESULT hr = S_OK;
    CMilSlaveResource *pColorTransform = nullptr;
    if (pCmd->value)
    {
        pColorTransform = pTable->GetResource(pCmd->value, TYPE_COLORTRANSFORMRESOURCE);
        if (!pColorTransform)
            IFCFAIL(UCEERR_MALFORMEDPACKET, 811);
    }
    if (pColorTransform != m_pColorTransform)
    {
        IFC(RegisterNotifier(pColorTransform), 818);
        UnRegisterNotifier(m_pColorTransform);
        m_pColorTransform = pColorTransform;
        PropagateFlags(this, FALSE, TRUE, FALSE);
    }
Cleanup:
    return hr;
}

// 0x7FF4E10BB9C CMilVisual::ProcessSetAlpha
HRESULT CMilVisual::ProcessSetAlpha(CMilSlaveHandleTable *pTable, const MILCMD_VISUAL_SETALPHA *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    m_alpha = pCmd->alpha;
    PropagateFlags(this, FALSE, TRUE, FALSE);
    return S_OK;
}

// 0x7FF4E10F060 CMilVisual::ProcessSetTransform
// PORT10: OpenDWM's VISUAL_SETTRANSFORM takes a 3D transform too (docs/dcomp-plan.md §4), as 10240's does: it is kept
// in m_pTransform3D, and the walkers push it as a 4x4 (GetTransform3D). A 2D transform without a 3D one on the visual or
// its effect takes the original's path.
HRESULT CMilVisual::ProcessSetTransform(const CMilSlaveHandleTable *pTable, const MILCMD_VISUAL_SETTRANSFORM *pCmd)
{
    HRESULT hr = S_OK;
    CMilTransformDuce *pTransform = nullptr;
    CMilTransform3DDuce *pTransform3D = nullptr;
    if (pCmd->value)
    {
        pTransform = static_cast<CMilTransformDuce *>(pTable->GetResource(pCmd->value, TYPE_TRANSFORM));
        if (!pTransform)
        {
            pTransform3D = static_cast<CMilTransform3DDuce *>(pTable->GetResource(pCmd->value, TYPE_TRANSFORM3D));
            if (!pTransform3D)
                IFCFAIL(UCEERR_MALFORMEDPACKET, 447);
        }
    }
    if (pTransform != m_pTransform)
    {
        IFC(RegisterNotifier(pTransform), 454);
        UnRegisterNotifier(m_pTransform);
        m_pTransform = pTransform;
        PropagateFlags(this, TRUE, TRUE, FALSE);
    }
    if (pTransform3D != m_pTransform3D)
    {
        IFC(RegisterNotifier(pTransform3D), 40111);     // OpenDWM's lines
        UnRegisterNotifier(m_pTransform3D);
        m_pTransform3D = pTransform3D;
        PropagateFlags(this, TRUE, TRUE, FALSE);
    }
Cleanup:
    return hr;
}

// OpenDWM: VISUAL_SETEFFECT (10240's CVisual::ProcessSetEffect 0x18002C020): an effect group, a 3D transform, a filter
// effect (10240's CEffect, type 7) or none.
HRESULT CMilVisual::ProcessSetEffect(CMilSlaveHandleTable *pTable, const MILCMD_VISUAL_SETEFFECT *pCmd)
{
    HRESULT hr = S_OK;
    CMilSlaveResource *pEffect = nullptr;
    if (pCmd->value)
    {
        pEffect = pTable->GetResource(pCmd->value, TYPE_EFFECTGROUP);
        if (!pEffect)
            pEffect = CMilTransform3DDuce::Find(pTable, pCmd->value);
        if (!pEffect)
            pEffect = pTable->GetResource(pCmd->value, TYPE_FILTEREFFECT);
        if (!pEffect)
            IFCFAIL(UCEERR_MALFORMEDPACKET, 40121);
    }
    if (pEffect != m_pEffect)
    {
        IFC(RegisterNotifier(pEffect), 40122);
        UnRegisterNotifier(m_pEffect);
        m_pEffect = pEffect;
        PropagateFlags(this, TRUE, TRUE, FALSE);
    }
Cleanup:
    return hr;
}

// OpenDWM (CMilVisual.h)
const CMilFilterEffectDuce *CMilVisual::GetFilterEffect() const
{
    return m_pEffect && m_pEffect->IsOfType(TYPE_FILTEREFFECT) ? static_cast<const CMilFilterEffectDuce *>(m_pEffect)
                                                                : nullptr;
}

const CMilNode *CMilVisual::GetDropShadow() const
{
    if (!m_pNode || GetNodeKind() == MilNodeSlots::Visual::KindLayer)
        return nullptr;
    CMilSlaveResource *pShadow = m_pNode->Reference(MilNodeSlots::Visual::Shadow);
    return pShadow ? pShadow->GetMilNode() : nullptr;
}

CMilVisual *CMilVisual::GetRedirectedVisual() const
{
    return static_cast<CMilVisual *>(m_pNode->Reference(MilNodeSlots::Visual::Source));
}

// Each visual's transform, then its offset, then its parent's (row vectors; the walkers push them from the root down).
// The transform-parent correction is left out.
bool CMilVisual::GetLocalToRoot(CMILMatrix *pMatrix) const
{
    pMatrix->SetToIdentity();
    for (const CMilVisual *p = this; p; p = p->m_pParent)
    {
        CMILMatrix local;
        if (FAILED(p->GetTransform3D(&local)))
            return false;
        CMILMatrix offset;
        p->GetOffset3D(&offset);
        local.Multiply(offset);
        pMatrix->Multiply(local);
    }
    return !Matrix3D::IsProjective(*pMatrix);
}

// Effect space is the target's pixels, its origin the visual's origin there in whole pixels (CDrawingContext::
// GetFilterEffectSpace); the root's space stands for the target's here. Under a perspective the bounds stay the
// drawing's (guess: a plane in perspective is drawn through an intermediate, not with its effect's spread).
void CMilVisual::GetFilterBounds(CMilRectF *prc)
{
    m_rcFilterInput = *prc;
    const CMilFilterEffectDuce *pEffect = GetFilterEffect();
    CMILMatrix toRoot;
    if (!pEffect || !GetLocalToRoot(&toRoot))
        return;
    float x = floorf(toRoot.m[12] + 0.5f), y = floorf(toRoot.m[13] + 0.5f);
    CMilRectF rcContent(0.0f, 0.0f, 0.0f, 0.0f), rcOutput;
    if (!prc->IsEmpty())
    {
        toRoot.Transform2DBounds(*prc, rcContent);
        rcContent = CMilRectF(rcContent.left - x, rcContent.top - y, rcContent.right - x, rcContent.bottom - y);
    }
    if (!pEffect->GetBounds(rcContent, &rcOutput) || rcOutput.IsEmpty())
    {
        *prc = CMilRectF(0.0f, 0.0f, 0.0f, 0.0f);
        return;
    }
    CMILMatrix toLocal(toRoot);
    if (rcOutput.IsInfinite() || !toLocal.Invert())
    {
        *prc = CMilRectF::sc_rcInfinite;
        return;
    }
    rcOutput = CMilRectF(rcOutput.left + x, rcOutput.top + y, rcOutput.right + x, rcOutput.bottom + y);
    toLocal.Transform2DBounds(rcOutput, *prc);
}

bool CMilVisual::HasOffset() const
{
    float x, y;
    GetWalkOffset(&x, &y);
    return x != 0.0f || y != 0.0f || m_layout.offsetZ != 0.0f;
}

// OpenDWM (D7b): 10240's CVisual::CalcEffectiveTransform (0x18002B870) rounds the translation of a pixel-snapping
// visual's local transform (its effect, transform, then offset) to whole units, halves up. The walkers push the
// transform, then this offset, so the offset is moved to where the product's translation is that whole number: with t
// the transform's translation and w its m44, offset' = (round(t + w * offset) - t) / w. A transform whose m44 is 0
// keeps the offset as it is.
void CMilVisual::GetWalkOffset(float *pX, float *pY) const
{
    *pX = m_offsetX;
    *pY = m_offsetY;
    if (!(m_options & MilVisualOptions::PixelSnapping))
        return;
    CMILMatrix transform;
    if (!HasTransform() || FAILED(GetTransform3D(&transform)))
        transform.SetToIdentity();
    const float w = transform.m[15];
    if (!(w != 0.0f))
        return;
    const float x = static_cast<float>(CFloatFPU::RoundHalvesUp(transform.m[12] + w * m_offsetX));
    const float y = static_cast<float>(CFloatFPU::RoundHalvesUp(transform.m[13] + w * m_offsetY));
    *pX = (x - transform.m[12]) / w;
    *pY = (y - transform.m[13]) / w;
}

// OpenDWM: 10240's CVisual::ProcessSetOptions (0x18002C188): transparency for input (+90 bit 0x04) and pixel snapping
// (+90 bit 0x10; a change moves the visual, CVisual::OnInnerTransformChanged).
HRESULT CMilVisual::ProcessSetOptions(CMilSlaveHandleTable *pTable, const MILCMD_VISUAL_SETOPTIONS *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    const BYTE previous = m_options;
    m_options = static_cast<BYTE>((m_options & ~(MilVisualOptions::TransparentForInput | MilVisualOptions::PixelSnapping)) |
                                  (pCmd->fTransparentForInput ? MilVisualOptions::TransparentForInput : 0) |
                                  (pCmd->fPixelSnapping ? MilVisualOptions::PixelSnapping : 0));
    if ((previous ^ m_options) & MilVisualOptions::PixelSnapping)
        PropagateFlags(this, TRUE, TRUE, FALSE);
    return S_OK;
}

// OpenDWM: 19041's CVisual::ProcessSetVisible (0x1801AE5D4).
HRESULT CMilVisual::ProcessSetVisible(CMilSlaveHandleTable *pTable, const MILCMD_VISUAL_SETVISIBLE *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    const BYTE previous = m_options;
    m_options = pCmd->fVisible ? static_cast<BYTE>(m_options & ~MilVisualOptions::Hidden)
                               : static_cast<BYTE>(m_options | MilVisualOptions::Hidden);
    if ((previous ^ m_options) & MilVisualOptions::Hidden)
        PropagateFlags(this, TRUE, TRUE, FALSE);
    return S_OK;
}

// OpenDWM: 19041's CSpriteVisual::ProcessSetBrush (0x1800CD4E8): attaches a composition brush as m_pContent.
HRESULT CMilVisual::ProcessSetBrush(CMilSlaveHandleTable *pTable, const MILCMD_SPRITEVISUAL_SETBRUSH *pCmd)
{
    CMilSlaveResource *pBrush = nullptr;
    if (pCmd->hBrush)
    {
        pBrush = pTable->GetResource(pCmd->hBrush, TYPE_COMPOSITIONBRUSH);
        if (!pBrush)
            return TraceHR(UCEERR_MALFORMEDPACKET, 44255);
    }
    return SetContent(pBrush);
}

// OpenDWM: 19041's CVisual::ProcessSetWindowBackgroundTreatment (0x1800C0A24): attaches a composition brush that
// scopes descendant window-backdrop brushes (TYPE_WINDOWBACKDROPBRUSH) to what lies under this visual (accent-plan §10).
HRESULT CMilVisual::ProcessSetWindowBackgroundTreatment(CMilSlaveHandleTable *pTable,
                                                        const MILCMD_VISUAL_SETWINDOWBACKGROUNDTREATMENT *pCmd)
{
    HRESULT hr = S_OK;
    CMilCompositionBrushDuce *pBrush = nullptr;
    if (pCmd->hBrush)
    {
        pBrush = static_cast<CMilCompositionBrushDuce *>(pTable->GetResource(pCmd->hBrush, TYPE_COMPOSITIONBRUSH));
        if (!pBrush)
            return TraceHR(UCEERR_MALFORMEDPACKET, 44623);
    }
    if (pBrush != m_pBackgroundTreatment)
    {
        if (pBrush)
        {
            hr = RegisterNotifier(pBrush);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 44624);
                return hr;
            }
        }
        UnRegisterNotifier(m_pBackgroundTreatment);
        m_pBackgroundTreatment = pBrush;
        PropagateFlags(this, TRUE, TRUE, FALSE);
    }
    return S_OK;
}

CMilNode *CMilVisual::GetMilNode()
{
    if (!m_pNode)
    {
        m_pNode = static_cast<CMilNode *>(WPF::g_pProcessHeap->Alloc(sizeof(CMilNode)));
        if (m_pNode)
            m_pNode->Init(*MilNodeSchema::Find(TYPE_VISUAL), this);
    }
    return m_pNode;
}

UINT CMilVisual::GetNodeKind() const
{
    return m_pNode ? m_pNode->UInt(MilNodeSlots::Visual::Kind) : MilNodeSlots::Visual::KindNone;
}

// 19041's CDrawingContext::GetEffects (0x180083C20): and a visual that preserves 3D, and one without children, whose
// shapes then show through each other, or its shadow through its content. (Windows' primitives in one group do so too;
// ours keep the layer.)
bool CMilVisual::HasMultiplyOpacity() const
{
    return m_modes.effectiveOpacityMode == MilVisualOpacityMode::Multiply ||
           m_modes.effectiveTransformMode == MilVisualTransformMode::Preserve3D ||
           (!m_children.GetCount() && !(m_pContent && m_pContent->IsOfType(TYPE_PRIMITIVEGROUP)));
}

bool CMilVisual::DrawsWithContentOpacity() const
{
    if (IsOfType(TYPE_WINDOWNODE))      // it draws its images itself, without a content
        return false;
    return !m_pContent || m_pContent->IsOfType(TYPE_COMPOSITIONBRUSH) || m_pContent->IsOfType(TYPE_PRIMITIVEGROUP) ||
           m_pContent->IsOfType(TYPE_PRIMITIVE) || m_pContent->IsOfType(TYPE_COMPOSITIONSURFACEBITMAP);
}

void CMilVisual::PrepareClipForLayout() const
{
    if (m_pClip && m_pClip->IsOfType(TYPE_PROXYGEOMETRY))
        static_cast<CMilProxyGeometryDuce *>(m_pClip)->SetLayoutSize(m_layout.layoutWidth, m_layout.layoutHeight);
    if (m_pClip && m_pClip->IsOfType(TYPE_RECTANGLEGEOMETRY))
        static_cast<CMilRectangleGeometryDuce *>(m_pClip)->SetInsetLayoutSize(m_layout.layoutWidth,
                                                                              m_layout.layoutHeight);
}

// OpenDWM: 10240's CVisual::ProcessSetHeatMapMode (0x180104B48; dcomp's IDCompositionVisualDebug::EnableHeatMap,
// DisableHeatMap): on, with its colour, or off (the colour kept); the visual draws again either way.
HRESULT CMilVisual::ProcessSetHeatMapMode(CMilSlaveHandleTable *pTable, const MILCMD_VISUAL_SETHEATMAPMODE *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    if (pCmd->fEnable)
    {
        m_options |= MilVisualOptions::HeatMap;
        m_heatMapColor = pCmd->color;
    }
    else
    {
        m_options &= ~MilVisualOptions::HeatMap;
    }
    PropagateFlags(this, TRUE, TRUE, FALSE);
    return S_OK;
}

// OpenDWM: 10240's CVisual::ProcessSetRedrawRegionMode (0x180104B94; IDCompositionVisualDebug::EnableRedrawRegions,
// DisableRedrawRegions): the visual draws again when the mode changes. (10240 also counts such visuals, to turn off a
// dirty-region optimisation of its own that OpenDWM's dirty region does not have.)
HRESULT CMilVisual::ProcessSetRedrawRegionMode(CMilSlaveHandleTable *pTable,
                                               const MILCMD_VISUAL_SETREDRAWREGIONMODE *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    const BYTE previous = m_options;
    if (pCmd->fEnable)
        m_options |= MilVisualOptions::RedrawRegions;
    else
        m_options &= ~MilVisualOptions::RedrawRegions;
    if (previous != m_options)
        PropagateFlags(this, TRUE, TRUE, FALSE);
    return S_OK;
}

bool CMilVisual::HasTransform() const
{
    return m_pTransform || HasTransform3D();
}

bool CMilVisual::HasTransform3D() const
{
    return m_pTransform3D || GetEffectTransform();
}

// The effect's 3D transform, then the visual's (10240's CVisual::CalcEffectiveTransform 0x18002B870).
HRESULT CMilVisual::GetTransform3D(CMILMatrix *pMatrix) const
{
    CMILMatrix own;
    HRESULT hr = GetEffectTransform3D(pMatrix);
    if (SUCCEEDED(hr))
        hr = GetOwnTransform3D(&own);
    if (SUCCEEDED(hr))
        pMatrix->Multiply(own);
    return hr;
}

HRESULT CMilVisual::GetOwnTransform3D(CMILMatrix *pMatrix) const
{
    HRESULT hr = S_OK;
    pMatrix->SetToIdentity();
    if (m_pTransform)
    {
        const CMILMatrix *pTransform = nullptr;
        IFC(m_pTransform->GetMatrix(&pTransform), 41102);
        *pMatrix = *pTransform;
    }
    else if (m_pTransform3D)
    {
        if (m_pTransform3D->IsOfType(TYPE_COMPONENTTRANSFORM3D))
            IFC(static_cast<CMilComponentTransform3DDuce *>(m_pTransform3D)
                    ->GetRealization(m_layout.layoutWidth, m_layout.layoutHeight, pMatrix), 45024);
        else
            IFC(m_pTransform3D->GetRealization(pMatrix), 41103);
    }
Cleanup:
    return hr;
}

HRESULT CMilVisual::GetEffectTransform3D(CMILMatrix *pMatrix) const
{
    HRESULT hr = S_OK;
    pMatrix->SetToIdentity();
    if (CMilSlaveResource *pEffect = GetEffectTransform())
    {
        IFC(CMilTransform3DDuce::GetMatrixOf(pEffect, pMatrix), 41101);
        // 10240 drops the effect's depth unless the transform mode keeps it: the effect times diag(1, 1, 0, 1).
        if (m_modes.effectiveTransformMode == MilVisualTransformMode::FlattenEffect)
        {
            pMatrix->m[2] = 0.0f;
            pMatrix->m[6] = 0.0f;
            pMatrix->m[10] = 0.0f;
            pMatrix->m[14] = 0.0f;
        }
    }
Cleanup:
    return hr;
}

void CMilVisual::GetOffset3D(CMILMatrix *pMatrix) const
{
    float x, y;
    GetWalkOffset(&x, &y);
    Matrix3D::SetToTranslation(pMatrix, x, y, m_layout.offsetZ);
}

namespace
{
// The compositing mode for a composite mode: DirectComposition's own blends (BlendModeType's DComp states).
DWORD CompositingModeOf(UINT compositeMode)
{
    switch (compositeMode)
    {
    case MilVisualCompositeMode::DestinationInvert:
        return MilCompositingMode::DCompDestinationInvert;
    case MilVisualCompositeMode::MinBlend:
        return MilCompositingMode::DCompMinBlend;
    default:
        return MilCompositingMode::SourceOver;
    }
}

// Windows 7's render options (CMilVisual.md): flags 0x10 and 0x20 say that bits 9-11 hold an interpolation mode and bits
// 12-15 a compositing mode.
const DWORD c_optionInterpolation = 0x10;
const DWORD c_optionCompositing = 0x20;
const DWORD c_maskInterpolation = 0xE00;
const DWORD c_maskCompositing = 0xF000;
}

// OpenDWM: VISUAL_SETMODES (10240's CVisual::ProcessSetRenderOptions 0x18002C0C0, with D4's modes). The interpolation and
// composite modes become Windows 7's render options, which the walks already push; the opacity, backface, transform and
// border modes are OpenDWM's (m_modes, m_borderModes). A mode without its flag is the parent's, so the subtree changes
// with it; so are a composite mode of 5 (the kernel's for DCOMPOSITION_COMPOSITE_MODE_INHERIT) and a border mode of
// 0xFFFFFFFF, as 10240's CDrawingContext::PushRenderOptionsInternal (0x180040380) skips them; a border mode other than 0
// is hard, as it takes it for AppendRect's antialias mode.
HRESULT CMilVisual::ProcessSetModes(CMilSlaveHandleTable *pTable, const MILCMD_VISUAL_SETMODES *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    DWORD options = m_renderOptions & ~(c_optionInterpolation | c_optionCompositing | c_maskInterpolation | c_maskCompositing);
    if (pCmd->flags & MilVisualModeFlags::Interpolation)
        options |= c_optionInterpolation | ((pCmd->interpolationMode << 9) & c_maskInterpolation);
    if ((pCmd->flags & MilVisualModeFlags::Composite) && pCmd->compositeMode != MilVisualCompositeMode::Inherit)
        options |= c_optionCompositing | ((CompositingModeOf(pCmd->compositeMode) << 12) & c_maskCompositing);
    m_renderOptions = options;
    m_modes.opacityMode = pCmd->flags & MilVisualModeFlags::Opacity ? static_cast<BYTE>(pCmd->opacityMode)
                                                                     : MilVisualModes::c_inheritMode;
    m_modes.backfaceVisibility = pCmd->flags & MilVisualModeFlags::Backface ? static_cast<BYTE>(pCmd->backfaceVisibility)
                                                                            : MilVisualModes::c_inheritMode;
    m_modes.transformMode = pCmd->flags & MilVisualModeFlags::TransformMode ? static_cast<BYTE>(pCmd->transformMode)
                                                                            : MilVisualModes::c_inheritMode;
    if (!(pCmd->flags & MilVisualModeFlags::Border) || pCmd->borderMode == 0xFFFFFFFF)
        m_borderModes.own = MilVisualBorderModes::c_inherit;
    else
        m_borderModes.own = pCmd->borderMode ? MilVisualBorderMode::Hard : MilVisualBorderMode::Soft;
    PropagateFlags(this, TRUE, TRUE, FALSE);
    return S_OK;
}

// OpenDWM: VISUAL_SETMODESTODEFAULT (10240's CVisual::ProcessSetModesToDefault 0x180003FDC): linear interpolation, source
// over, layer opacity, hard borders (10240 sets the border flag with 1), a backface visibility the visual set visible
// again; the transform mode stays.
HRESULT CMilVisual::ProcessSetModesToDefault(CMilSlaveHandleTable *pTable, const MILCMD_VISUAL_SETMODESTODEFAULT *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    UNREFERENCED_PARAMETER(pCmd);
    m_renderOptions = (m_renderOptions & ~(c_maskInterpolation | c_maskCompositing)) | c_optionInterpolation |
                      c_optionCompositing | (MilBitmapInterpolationMode::Linear << 9) | (MilCompositingMode::SourceOver << 12);
    m_modes.opacityMode = MilVisualOpacityMode::Layer;
    m_borderModes.own = MilVisualBorderMode::Hard;
    if (m_modes.backfaceVisibility != MilVisualModes::c_inheritMode)
        m_modes.backfaceVisibility = MilVisualBackfaceVisibility::Visible;
    PropagateFlags(this, TRUE, TRUE, FALSE);
    return S_OK;
}

// OpenDWM (docs/dcomp-plan.md D5a; SharedVisuals.h): udwm's thumbnail visual in an application's DirectComposition tree.
// A handle that names no visual leaves the visual where it is, and the command succeeds.
HRESULT CMilVisual::ProcessAttachToSharedVisual(CMilSlaveHandleTable *pTable,
                                                const MILCMD_VISUAL_ATTACHTOSHAREDVISUAL *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    SharedVisuals::Attach(this, reinterpret_cast<HANDLE>(pCmd->hShared));
    return S_OK;
}

HRESULT CMilVisual::ProcessDetachFromSharedVisual(CMilSlaveHandleTable *pTable,
                                                  const MILCMD_VISUAL_DETACHFROMSHAREDVISUAL *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    UNREFERENCED_PARAMETER(pCmd);
    SharedVisuals::Detach(this);
    return S_OK;
}

// PORT10: OpenDWM: 10240's VISUAL_SETTRANSFORMPARENT (CVisual::ProcessSetTransformParent 0x18002BF4C) and 19041's
// (0x1800D5650, which wraps the target visual in a CVisualReferenceController and adds byte +12 for non-ancestor
// transform parents).
HRESULT CMilVisual::ProcessSetTransformParent(CMilSlaveHandleTable *pTable, const MILCMD_VISUAL_SETTRANSFORMPARENT *pCmd)
{
    HRESULT hr = S_OK;
    CMilVisual *pTransformParent = nullptr;
    CMilVisualReferenceControllerDuce *pRef = nullptr;
    if (pCmd->hParent)
    {
        pTransformParent = static_cast<CMilVisual *>(pTable->GetResource(pCmd->hParent, TYPE_VISUAL));
        if (!pTransformParent)
        {
            pRef = static_cast<CMilVisualReferenceControllerDuce *>(
                pTable->GetResource(pCmd->hParent, TYPE_VISUALREFERENCECONTROLLER));
            if (pRef)
                pTransformParent = pRef->m_pVisual;
        }
    }
    CMilVisualReferenceControllerDuce *pOldRef = m_pTransformLinks ? m_pTransformLinks->pTransformParentRef : nullptr;
    if (pRef != pOldRef)
    {
        if (pRef)
        {
            CMilVisualTransformLinks *pLinks = EnsureTransformLinks(this);
            if (!pLinks)
                return TraceHR(E_OUTOFMEMORY, 44612);
            hr = RegisterNotifier(pRef);
            if (FAILED(hr))
                return TraceHR(hr, 44613);
            pLinks->pTransformParentRef = pRef;
        }
        else if (m_pTransformLinks)
        {
            m_pTransformLinks->pTransformParentRef = nullptr;
        }
        UnRegisterNotifier(pOldRef);
    }
    const bool fAllowNonAncestor = pCmd->fAllowNonAncestor != 0;
    const bool fFlagChanged = (m_fTransformParentAllowNonAncestor != fAllowNonAncestor);
    m_fTransformParentAllowNonAncestor = fAllowNonAncestor;
    const bool fTargetChanged = (pTransformParent != m_pTransformParent);
    SetTransformParent(pTransformParent);
    if (fFlagChanged && !fTargetChanged && m_pTransformParent)
        PropagateFlags(this, TRUE, TRUE, FALSE);
    return hr;
}

HRESULT CMilVisual::AttachReferenceController(CMilVisualReferenceControllerDuce *pRef)
{
    CMilVisualTransformLinks *pLinks = EnsureTransformLinks(this);
    if (!pLinks)
        return E_OUTOFMEMORY;
    return pLinks->refControllers.Add(pRef);
}

void CMilVisual::DetachReferenceController(CMilVisualReferenceControllerDuce *pRef)
{
    if (m_pTransformLinks)
        m_pTransformLinks->refControllers.Remove(pRef);
}

// 10240 marks the visual as its transform changed (CVisual::PropagateFlags, OnOuterTransformChanged); 19041 also keeps
// it in CComposition's transform-parented list (CVisual::ManageTransformParentChildList 0x18009FCB4).
void CMilVisual::SetTransformParent(CMilVisual *pTransformParent)
{
    if (pTransformParent == m_pTransformParent)
        return;
    const bool fHadParent = m_pTransformParent != nullptr;
    if (m_pTransformParent && m_pTransformParent->m_pTransformLinks)
        m_pTransformParent->m_pTransformLinks->transformChildren.Remove(this);
    m_pTransformParent = nullptr;
    if (pTransformParent)
    {
        CMilVisualTransformLinks *pLinks = EnsureTransformLinks(pTransformParent);
        if (pLinks && SUCCEEDED(pLinks->transformChildren.Add(this)))
        {
            m_pTransformParent = pTransformParent;
            if (!fHadParent && m_pComposition)
                m_pComposition->m_transformParentVisuals.Add(this);
        }
        else if (fHadParent && m_pComposition)
        {
            m_pComposition->m_transformParentVisuals.Remove(this);
        }
    }
    else if (fHadParent && m_pComposition)
    {
        m_pComposition->m_transformParentVisuals.Remove(this);
    }
    PropagateFlags(this, TRUE, TRUE, FALSE);
}

namespace
{
const UINT c_cMaxTransformParentDepth = 128;

bool ContainsVisual(const CMilVisual *const *rgp, UINT count, const CMilVisual *p)
{
    for (UINT i = 0; i < count; ++i)
    {
        if (rgp[i] == p)
            return true;
    }
    return false;
}

bool IsTreeAncestor(const CMilVisual *pVisual, const CMilVisual *pCandidate)
{
    UINT depth = 0;
    for (const CMilVisual *p = pVisual->m_pParent; p && depth < c_cMaxTransformParentDepth; p = p->m_pParent, ++depth)
    {
        if (p == pCandidate)
            return true;
    }
    return false;
}

const CMilVisual *EffectiveTransformParent(const CMilVisual *p)
{
    const CMilVisual *tp = p->m_pTransformParent;
    if (tp && tp != p && (p->m_fTransformParentAllowNonAncestor || IsTreeAncestor(p, tp)))
        return tp;
    return p->m_pParent;
}

bool IsInsideWalkerTree(const CGraphWalker *pWalker, const CMilVisual *pNode)
{
    if (!pWalker)
        return true;
    UINT depth = 0;
    for (const CMilVisual *p = pNode; p && depth < c_cMaxTransformParentDepth; p = p->m_pParent, ++depth)
    {
        if (pWalker->IsOnPath(static_cast<const IGraphNode *>(p)))
            return true;
    }
    return false;
}

bool GetVisualLocalMatrix(const CMilVisual *p, CMILMatrix *pLocal)
{
    if (p->GetFilterEffect())
        return false;
    if (FAILED(p->GetTransform3D(pLocal)))
        return false;
    CMILMatrix offset;
    p->GetOffset3D(&offset);
    pLocal->Multiply(offset);
    if (Matrix3D::IsProjective(*pLocal))
        return false;
    return true;
}

// Finds the effective-parent chains from pVisual->m_pParent (rgFrom) and pVisual->m_pTransformParent (rgTo) up to
// their lowest common ancestor rgFrom[*piCommon]. Returns false if the transform parent is invalid, ancestor-only but
// not an ancestor on the walk path, orphaned in another tree, or forms a cycle (19041 CTransformParentPreComputeHelper).
bool FindTransformParentChains(const CMilVisual *pVisual, const CGraphWalker *pWalker,
                               const CMilVisual *(&rgFrom)[c_cMaxTransformParentDepth], UINT *pcFrom,
                               const CMilVisual *(&rgTo)[c_cMaxTransformParentDepth], UINT *pcTo, UINT *piCommon)
{
    const CMilVisual *tp = pVisual->m_pTransformParent;
    if (!tp || tp == pVisual || !pVisual->m_pParent || tp == pVisual->m_pParent)
        return false;
    if (!pVisual->m_fTransformParentAllowNonAncestor)
    {
        if (pWalker && !pWalker->IsOnPath(static_cast<const IGraphNode *>(tp)))
            return false;
        if (!IsTreeAncestor(pVisual, tp))
            return false;
    }

    UINT cFrom = 0;
    const CMilVisual *u = pVisual->m_pParent;
    while (u && cFrom < c_cMaxTransformParentDepth)
    {
        if (u == pVisual || ContainsVisual(rgFrom, cFrom, u))
            break;
        rgFrom[cFrom++] = u;
        const CMilVisual *next = EffectiveTransformParent(u);
        if (next == pVisual || ContainsVisual(rgFrom, cFrom, next))
            next = u->m_pParent;
        u = next;
    }

    UINT cTo = 0;
    const CMilVisual *w = tp;
    while (w && cTo < c_cMaxTransformParentDepth)
    {
        if (w == pVisual || ContainsVisual(rgTo, cTo, w))
            return false;
        for (UINT i = 0; i < cFrom; ++i)
        {
            if (rgFrom[i] == w)
            {
                if (!IsInsideWalkerTree(pWalker, w))
                    return false;
                *pcFrom = cFrom;
                *pcTo = cTo;
                *piCommon = i;
                return true;
            }
        }
        rgTo[cTo++] = w;
        w = EffectiveTransformParent(w);
    }
    return false;
}
}

// The correction matrix M_to * M_from^-1 taking the walker's stack from m_pParent's space to m_pTransformParent's
// space via their lowest common ancestor: for an ancestor transform parent M_to is identity and this reduces to
// M_from^-1; for a non-ancestor (e.g. a XAML popup tracking a sibling scroll container) it applies M_to * M_from^-1.
bool CMilVisual::GetTransformParentCorrection(const CGraphWalker *pWalker, CMILMatrix *pCorrection) const
{
    const CMilVisual *rgFrom[c_cMaxTransformParentDepth];
    const CMilVisual *rgTo[c_cMaxTransformParentDepth];
    UINT cFrom = 0, cTo = 0, iCommon = 0;
    if (!FindTransformParentChains(this, pWalker, rgFrom, &cFrom, rgTo, &cTo, &iCommon))
        return false;

    CMILMatrix matFrom;
    matFrom.SetToIdentity();
    for (UINT i = 0; i < iCommon; ++i)
    {
        CMILMatrix local;
        if (!GetVisualLocalMatrix(rgFrom[i], &local))
            return false;
        matFrom.Multiply(local);
    }
    CMILMatrix matTo;
    matTo.SetToIdentity();
    for (UINT i = 0; i < cTo; ++i)
    {
        CMILMatrix local;
        if (!GetVisualLocalMatrix(rgTo[i], &local))
            return false;
        matTo.Multiply(local);
    }
    if (!matFrom.Invert())
        return false;
    matTo.Multiply(matFrom);
    *pCorrection = matTo;
    return true;
}

bool CMilVisual::IsTransformParentChainDirty() const
{
    const CMilVisual *rgFrom[c_cMaxTransformParentDepth];
    const CMilVisual *rgTo[c_cMaxTransformParentDepth];
    UINT cFrom = 0, cTo = 0, iCommon = 0;
    if (!FindTransformParentChains(this, nullptr, rgFrom, &cFrom, rgTo, &cTo, &iCommon))
        return false;
    for (UINT i = 0; i < cTo; ++i)
    {
        if (rgTo[i]->m_dirtyFlags & MilVisualDirtyFlags::Changed)
            return true;
    }
    return false;
}

namespace
{
BYTE ModeInForce(BYTE own, BYTE parent)
{
    return own != MilVisualModes::c_inheritMode ? own : parent;
}
}

// OpenDWM: 10240 keeps the transform mode in force on the visual (CVisual +100), from its pre-compute walk; so do we, and
// the opacity, backface and border modes too (10240 pushes the border mode with the render options while it draws). A
// mode's change marks the subtree (ProcessSetModes), which the walk then visits. Above the root the border mode is hard:
// 10240's CDrawingContext::BeginFrame (0x18003ED40) starts every frame with it (+0xF8 = 1), so a tree that sets none draws
// aliased edges (dcompsuite's border.default, 2026-12-05).
void CMilVisual::UpdateEffectiveModes()
{
    static const MilVisualModes s_rootModes = {};
    const MilVisualModes &parent = m_pParent ? m_pParent->m_modes : s_rootModes;
    m_modes.effectiveOpacityMode = ModeInForce(m_modes.opacityMode, parent.effectiveOpacityMode);
    m_modes.effectiveBackfaceVisibility = ModeInForce(m_modes.backfaceVisibility, parent.effectiveBackfaceVisibility);
    m_modes.effectiveTransformMode = ModeInForce(m_modes.transformMode, parent.effectiveTransformMode);
    const BYTE parentBorder = m_pParent ? m_pParent->m_borderModes.effective : static_cast<BYTE>(MilVisualBorderMode::Hard);
    m_borderModes.effective = m_borderModes.own != MilVisualBorderModes::c_inherit ? m_borderModes.own : parentBorder;
}

// OpenDWM: 10240 keeps a content's dirty region (CPrimitiveGroup's, a composition surface bitmap's) for the visuals that
// show it to redraw (CResource::NotifyOnChanged with a region). Ours gives them the region's rectangle as an additional
// dirty rectangle, in the content's space, which is the visual's own; past four of those the visual redraws whole.
void CMilVisual::InvalidateContentRect(CMilSlaveResource *pContent, const MilRectF &rc)
{
    if (!(rc.right > rc.left && rc.bottom > rc.top))
        return;
    for (UINT i = 0; i < pContent->m_dependents.GetCount(); ++i)
    {
        CMilSlaveResource *pDependent = pContent->m_dependents[i];
        CMilVisual *pVisual =
            pDependent->IsOfType(TYPE_VISUAL) ? static_cast<CMilVisual *>(pDependent) : nullptr;
        if (pVisual && pVisual->m_pContent == pContent)
            pVisual->AddAdditionalDirtyRects(&rc);
        else
            pDependent->NotifyOnChanged(NotificationEventArgs::None);
    }
}

// OpenDWM: whether the visual's side is what those of its subtree are compared with (19041's walk, 0x18007C2FB: an
// effect's plane, or a plane of its own among those that preserve 3D).
bool CMilVisual::IsFacingReference() const
{
    if (m_pEffect)
        return true;
    return m_pTransform3D && m_pParent &&
           m_pParent->m_modes.effectiveTransformMode == MilVisualTransformMode::Preserve3D &&
           (m_modes.effectiveTransformMode == MilVisualTransformMode::Preserve3D || !m_children.GetCount());
}

// OpenDWM: the visual's opacity times its effect group's (10240's CVisual::GetEffectAlpha 0x1800DD3A8).
double CMilVisual::GetRenderOpacity() const
{
    return m_opacity * GetLayerOpacity();
}

double CMilVisual::GetLayerOpacity() const
{
    if (m_options & MilVisualOptions::Hidden)
        return 0.0;
    if (!m_pEffect || !m_pEffect->IsOfType(TYPE_EFFECTGROUP))
        return m_alpha;
    return m_alpha * static_cast<const CMilEffectGroupDuce *>(m_pEffect)->GetOpacity();
}

// OpenDWM (10240's CVisual::GetTransform3DEffectNoRef 0x1800288A0): a 3D or 2D transform (CMilTransform3DDuce::Find).
CMilSlaveResource *CMilVisual::GetEffectTransform() const
{
    if (!m_pEffect || m_pEffect->IsOfType(TYPE_FILTEREFFECT))
        return nullptr;
    if (m_pEffect->IsOfType(TYPE_EFFECTGROUP))
        return static_cast<CMilEffectGroupDuce *>(m_pEffect)->m_pTransform;
    return m_pEffect;
}

// 0x7FF4E14DB80 CMilVisual::ProcessSetClip
HRESULT CMilVisual::ProcessSetClip(CMilSlaveHandleTable *pTable, const MILCMD_VISUAL_SETCLIP *pCmd)
{
    HRESULT hr;
    CMilGeometryDuce *pClip = nullptr;
    if (pCmd->value)
    {
        pClip = static_cast<CMilGeometryDuce *>(pTable->GetResource(pCmd->value, TYPE_GEOMETRY));
        if (!pClip)
            IFCFAIL(UCEERR_MALFORMEDPACKET, 504);
    }
    IFC(SetClip(pClip), 508);
Cleanup:
    return hr;
}

// 0x7FF4E14DBE0 CMilVisual::SetClip
HRESULT CMilVisual::SetClip(CMilGeometryDuce *pClip)
{
    HRESULT hr = S_OK;
    if (pClip != m_pClip)
    {
        hr = RegisterNotifier(pClip);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 524);
        }
        else
        {
            UnRegisterNotifier(m_pClip);
            m_pClip = pClip;
            PropagateFlags(this, TRUE, TRUE, FALSE);
        }
    }
    return hr;
}

// 0x7FF4E1021E4 CMilVisual::ProcessSetColorTransformRoot
HRESULT CMilVisual::ProcessSetColorTransformRoot(CMilSlaveHandleTable *pTable,
                                                 const MILCMD_VISUAL_SETCOLORTRANSFORMROOT *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    m_visualFlags ^= (m_visualFlags ^ (pCmd->value != 0 ? MilVisualFlags::ColorTransformRoot : 0)) &
                     MilVisualFlags::ColorTransformRoot;
    return S_OK;
}

// 0x7FF4E116A58 CMilVisual::ProcessSetRenderForCapture
HRESULT CMilVisual::ProcessSetRenderForCapture(CMilSlaveHandleTable *pTable,
                                               const MILCMD_VISUAL_SETRENDERFORCAPTURE *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    m_visualFlags ^= (m_visualFlags ^ (pCmd->value != 0 ? MilVisualFlags::RenderForCapture : 0)) &
                     MilVisualFlags::RenderForCapture;
    return S_OK;
}

// 0x7FF4E116AC4 CMilVisual::ProcessSetContextualizedOpacity
HRESULT CMilVisual::ProcessSetContextualizedOpacity(CMilSlaveHandleTable *pTable,
                                                    const MILCMD_VISUAL_SETCONTEXTUALIZEDOPACITY *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    m_visualFlags ^= (m_visualFlags ^ (pCmd->value != 0 ? MilVisualFlags::HasContextualizedOpacity : 0)) &
                     MilVisualFlags::HasContextualizedOpacity;
    return S_OK;
}

// 0x7FF4E1169E8 CMilVisual::FindRenderParameter
MilVisualRenderParameter *CMilVisual::FindRenderParameter(MilVisualRenderParameterType::Enum type, UINT *pIndex) const
{
    for (UINT i = 0; i < m_renderParameters.GetCount(); i++)
    {
        MilVisualRenderParameter *pParameter = &m_renderParameters[i];
        if (pParameter->type == static_cast<UINT>(type))
        {
            if (pIndex)
                *pIndex = i;
            return pParameter;
        }
    }
    return nullptr;
}

// 0x7FF4E116958 CMilVisual::ProcessAddRenderParameter
// A parameter of a type the visual has replaces it.
HRESULT CMilVisual::ProcessAddRenderParameter(CMilSlaveHandleTable *pTable, const MILCMD_VISUAL_ADDRENDERPARAMETER *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    HRESULT hr = S_OK;
    MilVisualRenderParameter *pExisting =
        FindRenderParameter(static_cast<MilVisualRenderParameterType::Enum>(pCmd->parameter.type), nullptr);
    if (pExisting)
    {
        memcpy(pExisting, &pCmd->parameter, sizeof(*pExisting));
        return hr;
    }
    hr = m_renderParameters.Add(pCmd->parameter);
    if (FAILED(hr))
        DoStackCapture(hr, 861);
    return hr;
}

// 0x7FF4E14DD00 CMilVisual::AddRenderParameter
HRESULT CMilVisual::AddRenderParameter(const MilVisualRenderParameter *pParameter)
{
    HRESULT hr = S_OK;
    MilVisualRenderParameter *pExisting =
        FindRenderParameter(static_cast<MilVisualRenderParameterType::Enum>(pParameter->type), nullptr);
    if (pExisting)
    {
        memcpy(pExisting, pParameter, sizeof(*pExisting));
        return hr;
    }
    hr = m_renderParameters.Add(*pParameter);
    if (FAILED(hr))
        DoStackCapture(hr, 897);
    return hr;
}

// 0x7FF4E14DDD0 CMilVisual::ProcessRemoveRenderParameter
// An absent parameter returns 1, which ends the batch without an error (dwmcore.md §16.8, kept).
HRESULT CMilVisual::ProcessRemoveRenderParameter(CMilSlaveHandleTable *pTable,
                                                 const MILCMD_VISUAL_REMOVERENDERPARAMETER *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    UINT index;
    if (!FindRenderParameter(static_cast<MilVisualRenderParameterType::Enum>(pCmd->value), &index))
        return 1;
    HRESULT hr = m_renderParameters.RemoveAt(index);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 930);
        return hr;
    }
    return S_OK;
}

// 0x7FF4E14DE24 CMilVisual::RemoveRenderParameter
HRESULT CMilVisual::RemoveRenderParameter(const MilVisualRenderParameter *pParameter)
{
    UINT index;
    if (!FindRenderParameter(static_cast<MilVisualRenderParameterType::Enum>(pParameter->type), &index))
        return 1;
    HRESULT hr = m_renderParameters.RemoveAt(index);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 961);
        return hr;
    }
    return S_OK;
}

// 0x7FF4E14DE74 CMilVisual::RegisterVisualGroup
HRESULT CMilVisual::RegisterVisualGroup(CMilVisualGroupDuce *pGroup)
{
    HRESULT hr = S_OK;
    if (m_visualGroups.Find(pGroup) >= m_visualGroups.GetCount())
    {
        hr = m_visualGroups.Add(pGroup);
        if (FAILED(hr))
            DoStackCapture(hr, 1163);
    }
    return hr;
}

// 0x7FF4E14DF24 CMilVisual::UnregisterVisualGroup
HRESULT CMilVisual::UnregisterVisualGroup(CMilVisualGroupDuce *pGroup)
{
    m_visualGroups.Remove(pGroup);
    return S_OK;
}

// 0x7FF4E0F0CE0 CMilVisual::UnregisterVisualGroups
void CMilVisual::UnregisterVisualGroups()
{
    for (UINT i = 0; i < m_visualGroups.GetCount(); i++)
        m_visualGroups[i]->RemoveVisual(this);
}
