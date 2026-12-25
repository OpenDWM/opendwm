// docs/CMilCompositionSurfaceBitmapDuce.md (OpenDWM; 10240's CCompositionSurfaceBitmap)

#include "CMilCompositionSurfaceBitmapDuce.h"
#include "CMilSlaveHandleTable.h"

#include "CDrawingContext.h"
#include "CEffectList.h"
#include "CMILMatrix.h"
#include "CMilVisual.h"
#include "IMILEffectList.h"
#include "CShape.h"
#include "MilImaging.h"
#include "platform/DCompSurfaces.h"

CMilCompositionSurfaceBitmapDuce::~CMilCompositionSurfaceBitmapDuce()
{
    ReleaseSurface();
}

bool CMilCompositionSurfaceBitmapDuce::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_COMPOSITIONSURFACEBITMAP || type == TYPE_DCOMPCONTENT;
}

void CMilCompositionSurfaceBitmapDuce::ReleaseSurface()
{
    if (m_pSurface)
    {
        DCompSurfaces::RemoveListener(m_pSurface, this);
        DCompSurfaces::Release(m_pSurface);
    }
    m_pSurface = nullptr;
}

// 10240's CCompositionSurfaceBitmap::ProcessUpdate (0x180071270): the surface of the handle (CCompositionSurfaceManager::
// GetOrCreateCompositionSurfaceInfo 0x18006E778), or none for 0. A handle that is no surface fails, as 10240's; its
// failure line is OpenDWM's.
// PORT10: the surfaces are the platform layer's (DCompSurfaces.h); on a build without them every handle fails. A surface
// that shows nothing yet asks the kernel for its buffer, as 10240's UpdateSurfaceInfo (0x1800710F8) does through
// EnsureBitmapRealization (DCompSurfaces::EnsureShown).
HRESULT CMilCompositionSurfaceBitmapDuce::ProcessUpdate(CMilSlaveHandleTable *pTable,
                                                        const MILCMD_COMPOSITIONSURFACEBITMAP *pCmd)
{
    HRESULT hr = S_OK;
    DCompSurfaces::Surface *pSurface = nullptr;
    if (pCmd->hSurface)
    {
        pSurface = DCompSurfaces::Resolve(reinterpret_cast<HANDLE>(pCmd->hSurface));
        if (!pSurface)
            IFCFAIL(UCEERR_MALFORMEDPACKET, 40801);
        hr = DCompSurfaces::AddListener(pSurface, this);
        if (FAILED(hr))
        {
            DCompSurfaces::Release(pSurface);
            IFC(hr, 40802);
        }
    }
    ReleaseSurface();
    m_pSurface = pSurface;
    m_fIgnoreAlpha = pCmd->flags != 0;
    if (pSurface)
        DCompSurfaces::EnsureShown(pSurface, pTable->m_pComposition);
    NotifyOnChanged(NotificationEventArgs::None);
Cleanup:
    return hr;
}

IMILBitmapSource *CMilCompositionSurfaceBitmapDuce::GetBitmapNoRef() const
{
    return m_pSurface ? DCompSurfaces::GetBitmapNoRef(m_pSurface) : nullptr;
}

namespace
{
// The effects that draw a buffer at an opacity: its alpha replaced by 1 when it is opaque (a colour transform: the
// pipeline's colours are premultiplied, so an opaque buffer's colour is its colour at alpha 1, times the opacity), else
// scaled when the opacity is below 1. *ppEffects is nullptr when none are needed.
HRESULT CreateEffects(bool fOpaque, float rOpacity, IMILEffectList **ppEffects)
{
    HRESULT hr = S_OK;
    IMILEffectList *pEffects = nullptr;
    *ppEffects = nullptr;
    if (!fOpaque && !(rOpacity < 1.0f))
        return S_OK;
    IFC(MILCreateEffectList(&pEffects), 41503);
    if (fOpaque)
    {
        MilColorTransform transform = {};
        for (UINT i = 0; i < 3; ++i)
            transform.m[i][i] = rOpacity;
        transform.m[4][3] = rOpacity;           // the alpha: the opacity, whatever the buffer's alpha
        IFC(pEffects->Add(CLSID_MILEffectColorTransform, sizeof(transform), &transform), 41504);
    }
    else
    {
        IFC(pEffects->Add(CLSID_MILEffectAlphaScale, sizeof(rOpacity), &rOpacity), 41505);
    }
    *ppEffects = pEffects;
    pEffects = nullptr;
Cleanup:
    if (pEffects)
        pEffects->Release();
    return hr;
}
}

// 10240's IsOpaque (0x18000AAC0) reads the buffer's alpha mode; its Draw (CDrawingContext) and the primitive group's
// draw list (CPrimitiveGroupDrawListGenerator) draw a bitmap whose flag is set (+450) with the pixel shader that ignores
// alpha. dcomp sets it on a surface of DXGI_ALPHA_MODE_IGNORE, whose buffer is a premultiplied atlas's
// (CAtlasSurfacePool::GetSurfaceProxyNoRef, dcomp 0x18003D98C: the flag is alphaMode != PREMULTIPLIED).
// BUG FIX: the flag was kept and not read, so such a surface was drawn premultiplied (dcompsuite's surface.ignorealpha).
bool CMilCompositionSurfaceBitmapDuce::IsOpaque() const
{
    return m_pSurface && (m_fIgnoreAlpha || DCompSurfaces::IsOpaque(m_pSurface));
}

bool CMilCompositionSurfaceBitmapDuce::IsSwapChain() const
{
    return m_pSurface && DCompSurfaces::IsSwapChain(m_pSurface);
}

void CMilCompositionSurfaceBitmapDuce::GetShownPart(CMilRectF *prcSource, CMILMatrix *pBufferToSurface) const
{
    if (m_pSurface)
    {
        DCompSurfaces::GetShownPart(m_pSurface, prcSource, pBufferToSurface);
        return;
    }
    *prcSource = CMilRectF(0.0f, 0.0f, 0.0f, 0.0f);
    pBufferToSurface->SetToIdentity();
}

CMilRectF CMilCompositionSurfaceBitmapDuce::GetBounds() const
{
    CMilRectF rcBounds(0.0f, 0.0f, 0.0f, 0.0f);
    if (m_pSurface)
    {
        CMilRectF rcSource;
        CMILMatrix transform;
        DCompSurfaces::GetShownPart(m_pSurface, &rcSource, &transform);
        if (!rcSource.IsEmpty())
            transform.Transform2DBounds(rcSource, rcBounds);
    }
    return rcBounds;
}

// As a visual's content (10240's CCompositionSurfaceBitmap::Draw 0x18000AE60, without its size preferences, stretch and
// direct flip): the shown part of the buffer, through the surface's transform (its source rectangle, rotation and
// matrix, DCompSurfaces::GetShownPart).
// PORT10: as a window's FlipEx content (docs/win10-plan.md §4), the surface (GetBounds) is stretched over *prcDest, as
// Windows 7's window node stretches a flip-model surface over the client area (CWindowNode::RenderContent), and only
// pClip's part of it is drawn.
HRESULT CMilCompositionSurfaceBitmapDuce::Draw(CDrawingContext *pContext, const CMilRectF *prcDest, CShapeBase *pClip)
{
    HRESULT hr = S_OK;
    IMILEffectList *pEffects = nullptr;
    IMILBitmapSource *pBitmap = GetBitmapNoRef();
    float rOpacity = pContext->GetContentOpacity();     // OpenDWM's multiply opacity (D4)
    CMilRectF rcSource, rcSurface;
    CMILMatrix bufferToTarget;
    CShape shown, clipped;
    if (!pBitmap || !(rOpacity > 0.0f))
        goto Cleanup;
    DCompSurfaces::GetShownPart(m_pSurface, &rcSource, &bufferToTarget);
    if (rcSource.IsEmpty())
        goto Cleanup;
    if (prcDest)
    {
        bufferToTarget.Transform2DBounds(rcSource, rcSurface);
        if (rcSurface.IsEmpty() || prcDest->IsEmpty())
            goto Cleanup;
        CMILMatrix surfaceToDest;
        surfaceToDest.SetToIdentity();
        surfaceToDest.SetTranslation(-rcSurface.left, -rcSurface.top);
        surfaceToDest.Scale((prcDest->right - prcDest->left) / (rcSurface.right - rcSurface.left),
                            (prcDest->bottom - prcDest->top) / (rcSurface.bottom - rcSurface.top));
        surfaceToDest.Translate(prcDest->left, prcDest->top);
        bufferToTarget.Multiply(surfaceToDest);
    }
    IFC(shown.AddRect(rcSource, &bufferToTarget), 40811);
    if (pClip)
        IFC(CShapeBase::Combine(&shown, pClip, MilCombineMode::Intersect, &clipped, nullptr, nullptr, 0.25, false), 41502);
    IFC(CreateEffects(IsOpaque(), rOpacity, &pEffects), 41501);
    IFC(pContext->FillShapeWithBitmap(pBitmap, &bufferToTarget, pClip ? &clipped : &shown, pEffects,
                                      TMILFlagsEnum<MilSourceModification::FlagsEnum>(), nullptr,
                                      static_cast<MilBitmapWrapMode::Enum>(0)),
        40812);
Cleanup:
    if (pEffects)
        pEffects->Release();
    return hr;
}

// 10240's CCompositionSurfaceBitmap::NotifyUpdate (0x180070C60): a new picture is a change of the bitmap; a part that
// changed redraws that part of the visuals that show it (its region, through the surface's transform).
void CMilCompositionSurfaceBitmapDuce::OnSurfaceUpdated(const CMilRectF *prcDirty)
{
    if (!prcDirty)
    {
        NotifyOnChanged(NotificationEventArgs::None);
        return;
    }
    CMilRectF rcSource, rcDirty(*prcDirty), rcContent(0.0f, 0.0f, 0.0f, 0.0f);
    CMILMatrix bufferToSurface;
    DCompSurfaces::GetShownPart(m_pSurface, &rcSource, &bufferToSurface);
    rcDirty.Intersect(rcSource);
    if (!rcDirty.IsEmpty())
        bufferToSurface.Transform2DBounds(rcDirty, rcContent);
    CMilVisual::InvalidateContentRect(this, rcContent);
}
