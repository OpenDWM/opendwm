// docs/CMetaRenderTarget.md, docs/CMetaIterator.md

#include "CMetaRenderTarget.h"
#include "CBrushRealizer.h"
#include "CContextState.h"
#include "CD3DGlyphRunPainter.h"
#include "CDisplaySet.h"
#include "CMetaBitmapRenderTarget.h"
#include "Instrumentation.h"
#include "MilMath.h"
#include "PrimitiveMesh.h"

// ---- CMetaIterator ------------------------------------------------------------------------------------------------

// 0x7FF4E0BBA78 CMetaIterator::CMetaIterator
// Without fTranslate nothing moves: only the bitmap swap and the display settings work.
CMetaIterator::CMetaIterator(MetaData *pEntries, UINT cEntries, UINT uFirst, bool fTranslate, const CDisplaySet *pDisplaySet,
                             CAliasedClip *pClip,
                             const TMilRect_<float, MilRectF, MilPointAndSizeF, RectUniqueness::NotNeeded> **ppBounds,
                             CMultiOutSpaceMatrix<CoordinateSpace::LocalRenderingHPC> *pMatrix,
                             CContextState *pContextState, IMILBitmapSource **ppBitmap)
{
    CBaseMatrix *pMatrixToMove = nullptr;
    if (fTranslate)
    {
        pMatrixToMove = pMatrix;
        if (!pMatrixToMove && pContextState)
        {
            pMatrixToMove = pContextState->m_f3D ? &pContextState->m_mat3DHomogeneousToDevice : &pContextState->m_worldToDevice;
        }
    }
    m_matrixState.fSaved = false;
    m_matrixState.pMatrix = pMatrixToMove;

    m_fBounds = ppBounds && (*ppBounds)->left < (*ppBounds)->right && (*ppBounds)->top < (*ppBounds)->bottom;
    if (m_fBounds)
    {
        m_rcBounds = **ppBounds;
        *ppBounds = reinterpret_cast<const TMilRect_<float, MilRectF, MilPointAndSizeF, RectUniqueness::NotNeeded> *>(
            &m_rcLocalBounds);
    }
    else
    {
        m_rcBounds.left = 0;
        m_rcBounds.top = 0;
        m_rcBounds.right = 0;
        m_rcBounds.bottom = 0;
    }

    m_clipState.fSaved = false;
    m_clipState.saved.m_fUnclipped = TRUE;
    if (pContextState)
        pClip = &pContextState->m_aliasedClip;
    m_clipState.pClip = fTranslate ? pClip : nullptr;
    m_bitmapState.pMeta = nullptr;
    m_bitmapState.ppBitmap = ppBitmap;
    m_bitmapState.fSaved = false;
    m_pEntries = pEntries;
    m_cEntries = cEntries;
    m_pDisplaySet = pDisplaySet;
    m_uCurrent = uFirst;
    m_pContextState = pContextState;
    m_pMatrixState = &m_matrixState;
    m_pClipState = &m_clipState;
    m_pBitmapState = &m_bitmapState;
}

// 0x7FF4E0BBB94 CMetaIterator::PrepareForIteration
HRESULT CMetaIterator::PrepareForIteration()
{
    if (m_matrixState.pMatrix)
    {
        m_matrixState.rDx = m_matrixState.pMatrix->m[12];
        m_matrixState.rDy = m_matrixState.pMatrix->m[13];
        m_matrixState.fSaved = true;
    }
    else
    {
        m_pMatrixState = nullptr;
    }

    m_fHasBounds = m_fBounds;

    CAliasedClip *pClip = m_clipState.pClip;
    if (!pClip || pClip->m_fUnclipped || pClip->m_rc.left >= pClip->m_rc.right || pClip->m_rc.top >= pClip->m_rc.bottom)
    {
        m_pClipState = nullptr;
    }
    else
    {
        m_clipState.saved = *pClip;
        m_clipState.fSaved = true;
    }

    // A source that is a meta bitmap is swapped per sub-target.
    BitmapState *pState = m_pBitmapState;
    HRESULT hr = S_OK;
    bool fMeta = false;
    if (pState->ppBitmap && *pState->ppBitmap)
    {
        hr = (*pState->ppBitmap)->QueryInterface(IID_CMetaBitmapRenderTarget, reinterpret_cast<void **>(&pState->pMeta));
        if (FAILED(hr))
        {
            pState->pMeta = nullptr;
            if (hr == E_NOINTERFACE)
                hr = S_OK;
            else
                DoStackCapture(hr, 151);
        }
    }
    if (SUCCEEDED(hr))
        fMeta = pState->pMeta != nullptr;

    if (FAILED(hr))
    {
        DoStackCapture(hr, 129);
    }
    else if (fMeta)
    {
        pState->fSaved = true;
    }

    if (FAILED(hr))
        DoStackCapture(hr, 174);
    else if (!fMeta)
        m_pBitmapState = nullptr;
    return hr;
}

// 0x7FF4E0BDEF4 CMetaIterator::~CMetaIterator
CMetaIterator::~CMetaIterator()
{
    if (m_bitmapState.fSaved)
    {
        (*m_bitmapState.ppBitmap)->Release();
        *m_bitmapState.ppBitmap = m_bitmapState.pMeta ? static_cast<IMILBitmapSource *>(m_bitmapState.pMeta) : nullptr;
        m_bitmapState.pMeta = nullptr;
        m_bitmapState.fSaved = false;
    }
    if (m_clipState.fSaved)
    {
        *m_clipState.pClip = m_clipState.saved;
        m_clipState.fSaved = false;
    }
    if (m_matrixState.fSaved)
    {
        m_matrixState.pMatrix->m[12] = m_matrixState.rDx;
        m_matrixState.pMatrix->m[13] = m_matrixState.rDy;
        m_matrixState.fSaved = false;
    }
}

// 0x7FF4E0C0E5C CMetaIterator::SetupForNextInternalRT
HRESULT CMetaIterator::SetupForNextInternalRT(IRenderTargetInternal **ppTarget)
{
    UINT uIndex = m_uCurrent;
    const MetaData &entry = m_pEntries[uIndex];
    HRESULT hr = S_OK;

    if (m_pMatrixState)
    {
        m_pMatrixState->pMatrix->m[12] = m_pMatrixState->rDx - static_cast<float>(entry.ptOrigin.x);
        m_pMatrixState->pMatrix->m[13] = m_pMatrixState->rDy - static_cast<float>(entry.ptOrigin.y);
    }

    if (m_fHasBounds)
    {
        TMilRect<float, MilRectF, RectUniqueness::NotNeeded> rcDisplay(
            static_cast<float>(entry.rcLocalBounds.left), static_cast<float>(entry.rcLocalBounds.top),
            static_cast<float>(entry.rcLocalBounds.right), static_cast<float>(entry.rcLocalBounds.bottom));
        TMilRect<float, MilRectF, RectUniqueness::NotNeeded> rcLocal(m_rcBounds);
        if (rcLocal.Intersect(rcDisplay))
        {
            rcLocal.left -= static_cast<float>(entry.ptOrigin.x);
            rcLocal.top -= static_cast<float>(entry.ptOrigin.y);
            rcLocal.right -= static_cast<float>(entry.ptOrigin.x);
            rcLocal.bottom -= static_cast<float>(entry.ptOrigin.y);
        }
        m_rcLocalBounds = rcLocal;
    }

    if (m_pClipState)
    {
        const MilRectF &rcSaved = m_pClipState->saved.m_rc;
        float rDx = static_cast<float>(-entry.ptOrigin.x);
        float rDy = static_cast<float>(-entry.ptOrigin.y);
        CAliasedClip clip;
        clip.m_fUnclipped = FALSE;
        clip.m_rc.left = rcSaved.left + rDx;
        clip.m_rc.top = rcSaved.top + rDy;
        clip.m_rc.right = rcSaved.right + rDx;
        clip.m_rc.bottom = rcSaved.bottom + rDy;
        *m_pClipState->pClip = clip;
    }

    if (m_pBitmapState)
    {
        IMILBitmapSource *pBitmap = nullptr;
        const MetaData *pMetaEntries = m_pBitmapState->pMeta->m_pEntries;
        const MetaData &entrySource = pMetaEntries[pMetaEntries[uIndex].uIndexOfRealRT];
        hr = entrySource.pBitmap->GetBitmapSource(&pBitmap);
        if (SUCCEEDED(hr))
        {
            (*m_pBitmapState->ppBitmap)->Release();
            *m_pBitmapState->ppBitmap = pBitmap;
            pBitmap = nullptr;
        }
        else
        {
            DoStackCapture(hr, 192);
        }
        if (pBitmap)
            pBitmap->Release();
        if (FAILED(hr))
        {
            DoStackCapture(hr, 170);
            DoStackCapture(hr, 270);
        }
    }

    if (SUCCEEDED(hr) && m_pContextState)
        m_pContextState->m_pDisplaySettings = m_pDisplaySet->GetDisplaySettings(uIndex);

    if (FAILED(hr))
        DoStackCapture(hr, 213);
    else
        *ppTarget = m_pEntries[m_uCurrent].pInternalRT;
    return hr;
}

// ---- CMetaRenderTarget --------------------------------------------------------------------------------------------

// 0x7FF4E0EF8B8 CMetaRenderTarget::CMetaRenderTarget
CMetaRenderTarget::CMetaRenderTarget(MetaData *pEntries, UINT cEntries, const CDisplaySet *pDisplaySet)
    : m_cEntries(cEntries), m_pEntries(pEntries), m_fTranslate(false), m_fTrackValidContent(false), m_pDisplaySet(pDisplaySet)
{
    if (pDisplaySet)
        pDisplaySet->AddRef();
    memset(m_pEntries, 0, sizeof(MetaData) * m_cEntries);
}

// 0x7FF4E0EF974 CMetaRenderTarget::~CMetaRenderTarget
// 0x7FF4E1618C0 CMetaRenderTarget::`scalar deleting destructor'
CMetaRenderTarget::~CMetaRenderTarget()
{
    for (UINT i = 0; i < m_cEntries; i++)
    {
        if (m_pEntries[i].pInternalRT)
            m_pEntries[i].pInternalRT->Release();
    }
    if (m_pDisplaySet)
        m_pDisplaySet->Release();
}

// 0x7FF4E0B5970 CMetaRenderTarget::HrFindInterface
// (Inherited by the derived classes' lookups; the binary's unknown-IID branch returns through a null stub.)
HRESULT CMetaRenderTarget::HrFindInterface(REFIID riid, void **ppv)
{
    if (!ppv)
        return E_INVALIDARG;
    if (riid == IID_IMILRenderTarget || riid == IID_IRenderTargetInternal || riid == IID_IDWMPixelFormat)
    {
        *ppv = static_cast<IRenderTargetInternal *>(this);
        return S_OK;
    }
    return E_NOINTERFACE;
}

bool CMetaRenderTarget::FindFirstEnabled(UINT *puIndex) const
{
    for (UINT i = 0; i < m_cEntries; i++)
    {
        if (m_pEntries[i].fEnable)
        {
            *puIndex = i;
            return true;
        }
    }
    return false;
}

// 0x7FF4E0E9B60 CMetaRenderTarget::HasEnabledDeviceIndex
bool CMetaRenderTarget::HasEnabledDeviceIndex(ULONG uIndex)
{
    for (UINT i = 0; i < m_cEntries; i++)
    {
        if (m_pEntries[i].fEnable && m_pEntries[i].pInternalRT->GetRealizationCacheIndex() == uIndex)
            return true;
    }
    return false;
}

// The loop of every drawing method: fn(pTarget) on each enabled sub-target, stopping at the first failure.
template <typename F>
static HRESULT ReplayOnTargets(CMetaIterator &iterator, UINT linePrepare, UINT lineSetup, UINT lineCall, F fn)
{
    HRESULT hr = iterator.PrepareForIteration();
    if (FAILED(hr))
    {
        DoStackCapture(hr, linePrepare);
        return hr;
    }
    do
    {
        IRenderTargetInternal *pTarget = nullptr;
        hr = iterator.SetupForNextInternalRT(&pTarget);
        if (FAILED(hr))
        {
            DoStackCapture(hr, lineSetup);
            return hr;
        }
        hr = fn(pTarget);
        if (FAILED(hr))
        {
            DoStackCapture(hr, lineCall);
            return hr;
        }
    } while (iterator.MoveNext());
    return hr;
}

// 0x7FF4E0BDD98 CMetaRenderTarget::Clear
HRESULT CMetaRenderTarget::Clear(const D3DCOLORVALUE *pColor, const CAliasedClip *pClip)
{
    UINT uFirst;
    if (!FindFirstEnabled(&uFirst))
        return S_OK;

    CAliasedClip clip;
    clip.m_fUnclipped = TRUE;
    if (pClip)
        clip = *pClip;

    HRESULT hr;
    {
        CMetaIterator iterator(m_pEntries, m_cEntries, uFirst, m_fTranslate, m_pDisplaySet, &clip, nullptr, nullptr, nullptr,
                               nullptr);
        hr = ReplayOnTargets(iterator, 413, 419, 422, [&](IRenderTargetInternal *pTarget) {
            HRESULT hrClear = pTarget->Clear(pColor, &clip);
            if (SUCCEEDED(hrClear) && m_fTrackValidContent)
                UpdateValidContentBounds(m_pEntries[iterator.GetCurrentIndex()], clip);
            return hrClear;
        });
    }
    if (FAILED(hr))
        DoStackCapture(hr, 438);
    return hr;
}

// 0x7FF4E0C0D0C CMetaRenderTarget::DrawPath
HRESULT CMetaRenderTarget::DrawPath(CContextState *pContextState, BrushContext *pBrushContext, CShapeBase *pShape,
                                    CBrushRealizer *pStroke, CBrushRealizer *pFill)
{
    HRESULT hr = S_OK;
    UINT uFirst;
    if (FindFirstEnabled(&uFirst))
    {
        CMetaIterator iterator(m_pEntries, m_cEntries, uFirst, m_fTranslate, m_pDisplaySet, nullptr, nullptr, nullptr,
                               pContextState, nullptr);
        hr = ReplayOnTargets(iterator, 785, 791, 797, [&](IRenderTargetInternal *pTarget) {
            return pTarget->DrawPath(pContextState, pBrushContext, pShape, pStroke, pFill);
        });
    }
    if (pStroke)
        pStroke->RestoreMetaIntermediates();
    if (pFill)
        pFill->RestoreMetaIntermediates();
    return hr;
}

// PORT10: OpenDWM (docs/PrimitiveMesh.md): a DirectComposition primitive's mesh or batched span on each enabled
// sub-target, its world moved into the sub-target's coordinates as DrawPath's is (the iterator's context state).
HRESULT CMetaRenderTarget::FillPrimitiveMesh(CContextState *pContextState, const PrimitiveMesh &mesh,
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

HRESULT CMetaRenderTarget::FillPrimitiveMeshSpan(CContextState *pContextState, const PrimitiveMeshSpan &span,
                                                 CBrushRealizer *pFill)
{
    HRESULT hr = S_OK;
    UINT uFirst;
    if (FindFirstEnabled(&uFirst))
    {
        CMetaIterator iterator(m_pEntries, m_cEntries, uFirst, m_fTranslate, m_pDisplaySet, nullptr, nullptr, nullptr,
                               pContextState, nullptr);
        hr = ReplayOnTargets(iterator, 42521, 42522, 42523, [&](IRenderTargetInternal *pTarget) {
            return ::FillPrimitiveMeshSpan(pTarget, pContextState, span, pFill);
        });
    }
    if (pFill)
        pFill->RestoreMetaIntermediates();
    return hr;
}

// 0x7FF4E161B30 CMetaRenderTarget::DrawInfinitePath
HRESULT CMetaRenderTarget::DrawInfinitePath(CContextState *pContextState, BrushContext *pBrushContext, CBrushRealizer *pFill)
{
    HRESULT hr = S_OK;
    UINT uFirst;
    if (FindFirstEnabled(&uFirst))
    {
        CMetaIterator iterator(m_pEntries, m_cEntries, uFirst, m_fTranslate, m_pDisplaySet, nullptr, nullptr, nullptr,
                               pContextState, nullptr);
        hr = ReplayOnTargets(iterator, 859, 865, 869, [&](IRenderTargetInternal *pTarget) {
            return pTarget->DrawInfinitePath(pContextState, pBrushContext, pFill);
        });
    }
    if (pFill)
        pFill->RestoreMetaIntermediates();
    return hr;
}

// 0x7FF4E0C9EF0 CMetaRenderTarget::BlurShapes
HRESULT CMetaRenderTarget::BlurShapes(CContextState *pContextState, CShapeBase *pShape1, CShapeBase *pShape2,
                                      CShapeBase *pShape3, CShapeBase *pShape4,
                                      const CCapturedGlassColorizationParameters *pColorization)
{
    UINT uFirst;
    if (!FindFirstEnabled(&uFirst))
        return S_OK;
    CMetaIterator iterator(m_pEntries, m_cEntries, uFirst, m_fTranslate, m_pDisplaySet, nullptr, nullptr, nullptr,
                           pContextState, nullptr);
    return ReplayOnTargets(iterator, 926, 932, 939, [&](IRenderTargetInternal *pTarget) {
        return pTarget->BlurShapes(pContextState, pShape1, pShape2, pShape3, pShape4, pColorization);
    });
}

// 0x7FF4E0D4300 CMetaRenderTarget::DrawMesh2D
HRESULT CMetaRenderTarget::DrawMesh2D(CContextState *pContextState, CMilGeometry2DDuce *pGeometry, IMILBitmapSource *pBitmap)
{
    UINT uFirst;
    if (!FindFirstEnabled(&uFirst))
        return S_OK;
    CMetaIterator iterator(m_pEntries, m_cEntries, uFirst, m_fTranslate, m_pDisplaySet, nullptr, nullptr, nullptr,
                           pContextState, nullptr);
    return ReplayOnTargets(iterator, 985, 991, 995, [&](IRenderTargetInternal *pTarget) {
        return pTarget->DrawMesh2D(pContextState, pGeometry, pBitmap);
    });
}

// 0x7FF4E0EA184 CMetaRenderTarget::DrawMesh3D
HRESULT CMetaRenderTarget::DrawMesh3D(CContextState *pContextState, BrushContext *pBrushContext, CMILMesh3D *pMesh,
                                      CBrushRealizer *pBrush, IMILEffectList *pEffects)
{
    HRESULT hr = S_OK;
    UINT uFirst;
    if (FindFirstEnabled(&uFirst))
    {
        CMetaIterator iterator(m_pEntries, m_cEntries, uFirst, m_fTranslate, m_pDisplaySet, nullptr, nullptr, nullptr,
                               pContextState, nullptr);
        hr = ReplayOnTargets(iterator, 714, 720, 726, [&](IRenderTargetInternal *pTarget) {
            return pTarget->DrawMesh3D(pContextState, pBrushContext, pMesh, pBrush, pEffects);
        });
    }
    pBrush->RestoreMetaIntermediates();
    return hr;
}

// 0x7FF4E0D54F0 CMetaRenderTarget::DrawGlyphs
// The run's bounds move with each sub-target.
HRESULT CMetaRenderTarget::DrawGlyphs(DrawGlyphsParameters &parameters)
{
    HRESULT hr = S_OK;
    MilRectF rcSaved = parameters.rcBounds;
    const TMilRect_<float, MilRectF, MilPointAndSizeF, RectUniqueness::NotNeeded> *pBounds =
        reinterpret_cast<const TMilRect_<float, MilRectF, MilPointAndSizeF, RectUniqueness::NotNeeded> *>(&rcSaved);
    UINT uFirst;
    if (FindFirstEnabled(&uFirst))
    {
        CMetaIterator iterator(m_pEntries, m_cEntries, uFirst, m_fTranslate, m_pDisplaySet, nullptr, &pBounds, nullptr,
                               parameters.pContextState, nullptr);
        const MilRectF *pLocalBounds = pBounds;
        hr = ReplayOnTargets(iterator, 1044, 1050, 1054, [&](IRenderTargetInternal *pTarget) {
            parameters.rcBounds = *pLocalBounds;
            return pTarget->DrawGlyphs(parameters);
        });
    }
    parameters.pBrushRealizer->RestoreMetaIntermediates();
    parameters.rcBounds = rcSaved;
    return hr;
}

// 0x7FF4E1619E4 CMetaRenderTarget::DrawBitmap
HRESULT CMetaRenderTarget::DrawBitmap(CContextState *pContextState, IMILBitmapSource *pBitmap, IMILEffectList *pEffects)
{
    UINT uFirst;
    if (!FindFirstEnabled(&uFirst))
        return S_OK;
    CMetaIterator iterator(m_pEntries, m_cEntries, uFirst, m_fTranslate, m_pDisplaySet, nullptr, nullptr, nullptr,
                           pContextState, &pBitmap);
    return ReplayOnTargets(iterator, 642, 648, 652, [&](IRenderTargetInternal *pTarget) {
        return pTarget->DrawBitmap(pContextState, pBitmap, pEffects);
    });
}

// 0x7FF4E161D28 CMetaRenderTarget::ColorKey
HRESULT CMetaRenderTarget::ColorKey(IMILBitmapSource *pBitmap, const CColorKey *pColorKey, const MilRectF *prc)
{
    UINT uFirst;
    if (!FindFirstEnabled(&uFirst))
        return S_OK;
    CMetaIterator iterator(m_pEntries, m_cEntries, uFirst, m_fTranslate, m_pDisplaySet, nullptr, nullptr, nullptr, nullptr,
                           &pBitmap);
    return ReplayOnTargets(iterator, 1771, 1776, 1781, [&](IRenderTargetInternal *pTarget) {
        return pTarget->ColorKey(pBitmap, pColorKey, prc);
    });
}

// 0x7FF4E0CD760 CMetaRenderTarget::BeginLayer
// A failure ends the layers begun so far. The clip's matrix is a copy: the iterator moves it.
HRESULT CMetaRenderTarget::BeginLayer(const MilRectF &rcBounds, const CShapeBase *pClip,
                                      const CMultiOutSpaceMatrix<CoordinateSpace::LocalRenderingHPC> *pClipTransform,
                                      float rOpacity, CBrushRealizer *pBrush, UINT uFlags)
{
    HRESULT hr = S_OK;
    UINT uFirst = 0;
    UINT uLast = 0;
    bool fBegun = false;
    if (FindFirstEnabled(&uFirst))
    {
        CMultiOutSpaceMatrix<CoordinateSpace::LocalRenderingHPC> matClip;
        CMultiOutSpaceMatrix<CoordinateSpace::LocalRenderingHPC> *pMatrix = nullptr;
        if (pClip && m_fTranslate)
        {
            if (pClipTransform)
                matClip = *pClipTransform;
            else
                matClip.SetToIdentity();
            pMatrix = &matClip;
            pClipTransform = &matClip;
        }

        const TMilRect_<float, MilRectF, MilPointAndSizeF, RectUniqueness::NotNeeded> *pBounds =
            reinterpret_cast<const TMilRect_<float, MilRectF, MilPointAndSizeF, RectUniqueness::NotNeeded> *>(&rcBounds);
        CMetaIterator iterator(m_pEntries, m_cEntries, uFirst, m_fTranslate, nullptr, nullptr, &pBounds, pMatrix, nullptr,
                               nullptr);
        hr = iterator.PrepareForIteration();
        if (FAILED(hr))
        {
            DoStackCapture(hr, 1214);
        }
        else
        {
            do
            {
                IRenderTargetInternal *pTarget = nullptr;
                hr = iterator.SetupForNextInternalRT(&pTarget);
                if (FAILED(hr))
                {
                    DoStackCapture(hr, 1220);
                    break;
                }
                hr = pTarget->BeginLayer(*pBounds, pClip, pClipTransform, rOpacity, pBrush, uFlags);
                if (FAILED(hr))
                {
                    DoStackCapture(hr, 1227);
                    break;
                }
                fBegun = true;
                uLast = iterator.GetCurrentIndex();
            } while (iterator.MoveNext());
        }
    }

    if (pBrush)
        pBrush->RestoreMetaIntermediates();
    if (FAILED(hr) && fBegun)
    {
        for (UINT i = uFirst; i <= uLast; i++)
        {
            if (m_pEntries[i].fEnable)
                m_pEntries[i].pInternalRT->EndLayer();
        }
    }
    return hr;
}

// 0x7FF4E0CD4E4 CMetaRenderTarget::EndLayer
// All the sub-targets end theirs; the first failure is returned.
HRESULT CMetaRenderTarget::EndLayer()
{
    HRESULT hr = S_OK;
    for (UINT i = 0; i < m_cEntries; i++)
    {
        if (m_pEntries[i].fEnable)
        {
            HRESULT hrEnd = m_pEntries[i].pInternalRT->EndLayer();
            if (FAILED(hrEnd))
                DoStackCapture(hrEnd, 1288);
            if (SUCCEEDED(hr) && FAILED(hrEnd))
                hr = hrEnd;
        }
    }
    return hr;
}

// 0x7FF4E0B64CC CMetaRenderTarget::EndAndIgnoreAllLayers
// Disabled sub-targets too.
void CMetaRenderTarget::EndAndIgnoreAllLayers()
{
    for (UINT i = 0; i < m_cEntries; i++)
    {
        if (m_pEntries[i].pInternalRT)
            m_pEntries[i].pInternalRT->EndAndIgnoreAllLayers();
    }
}

// 0x7FF4E0EADC0 CMetaRenderTarget::Begin3D
HRESULT CMetaRenderTarget::Begin3D(const MilRectF &rcBounds, bool fUseZBuffer, float rZ)
{
    UINT uFirst;
    if (!FindFirstEnabled(&uFirst))
        return S_OK;

    HRESULT hr;
    UINT uLast = uFirst;
    bool fBegun = false;
    {
        const TMilRect_<float, MilRectF, MilPointAndSizeF, RectUniqueness::NotNeeded> *pBounds =
            reinterpret_cast<const TMilRect_<float, MilRectF, MilPointAndSizeF, RectUniqueness::NotNeeded> *>(&rcBounds);
        CMetaIterator iterator(m_pEntries, m_cEntries, uFirst, m_fTranslate, nullptr, nullptr, &pBounds, nullptr, nullptr,
                               nullptr);
        hr = iterator.PrepareForIteration();
        if (FAILED(hr))
        {
            DoStackCapture(hr, 484);
        }
        else
        {
            do
            {
                IRenderTargetInternal *pTarget = nullptr;
                hr = iterator.SetupForNextInternalRT(&pTarget);
                if (FAILED(hr))
                {
                    DoStackCapture(hr, 490);
                    break;
                }
                hr = pTarget->Begin3D(*pBounds, fUseZBuffer, rZ);
                if (FAILED(hr))
                {
                    DoStackCapture(hr, 494);
                    break;
                }
                fBegun = true;
                uLast = iterator.GetCurrentIndex();
            } while (iterator.MoveNext());
        }
    }

    if (FAILED(hr) && fBegun)
    {
        for (UINT i = uFirst; i <= uLast; i++)
        {
            if (m_pEntries[i].fEnable)
                m_pEntries[i].pInternalRT->End3D();
        }
    }
    return hr;
}

// 0x7FF4E0EAF18 CMetaRenderTarget::End3D
HRESULT CMetaRenderTarget::End3D()
{
    HRESULT hr = S_OK;
    for (UINT i = 0; i < m_cEntries; i++)
    {
        if (m_pEntries[i].fEnable)
        {
            HRESULT hrEnd = m_pEntries[i].pInternalRT->End3D();
            if (FAILED(hrEnd))
                DoStackCapture(hrEnd, 549);
            if (SUCCEEDED(hr) && FAILED(hrEnd))
                hr = hrEnd;
        }
    }
    return hr;
}

// 0x7FF4E0E5B2C CMetaRenderTarget::GetPixelFormat
HRESULT CMetaRenderTarget::GetPixelFormat(DXGI_FORMAT *pFormat)
{
    *pFormat = DXGI_FORMAT_UNKNOWN;
    UINT uFirst;
    if (!FindFirstEnabled(&uFirst))
        return S_OK;
    return m_pEntries[uFirst].pInternalRT->GetPixelFormat(pFormat);
}

// 0x7FF4E161C80 CMetaRenderTarget::HasPremultipliedAlpha
BOOL CMetaRenderTarget::HasPremultipliedAlpha()
{
    UINT uFirst;
    if (!FindFirstEnabled(&uFirst))
        return FALSE;
    return m_pEntries[uFirst].pInternalRT->HasPremultipliedAlpha();
}

// 0x7FF4E161CD0 CMetaRenderTarget::GetColorSpace
ColorSpace CMetaRenderTarget::GetColorSpace()
{
    UINT uFirst;
    if (!FindFirstEnabled(&uFirst))
        return ColorSpace_Unknown;
    return m_pEntries[uFirst].pInternalRT->GetColorSpace();
}

// 0x7FF4E161990 CMetaRenderTarget::GetDeviceTransform
// The first enabled sub-target's, else the first one's. (With neither the binary walks off the array.)
const CMILMatrix *CMetaRenderTarget::GetDeviceTransform() const
{
    UINT uIndex = 0;
    if (!FindFirstEnabled(&uIndex))
    {
        uIndex = 0;
        while (!m_pEntries[uIndex].pInternalRT)
            uIndex++;
    }
    return m_pEntries[uIndex].pInternalRT->GetDeviceTransform();
}

// 0x7FF4E10C384 CMetaRenderTarget::GetBits
// The rectangle cut to the bitmap, read from each sub-target that overlaps it.
HRESULT CMetaRenderTarget::GetBits(RECT *prc, IMILBitmap *pBitmap, int x, int y)
{
    int xDest = x > 0 ? x : 0;
    int yDest = y > 0 ? y : 0;
    UINT uWidth = 0, uHeight = 0;
    HRESULT hr = pBitmap->GetSize(&uWidth, &uHeight);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 1360);
        return hr;
    }
    if (static_cast<UINT>(xDest) >= uWidth || static_cast<UINT>(yDest) >= uHeight)
        return hr;

    CMILSurfaceRect rcRead;
    rcRead.left = prc->left;
    rcRead.top = prc->top;
    rcRead.right = static_cast<int>(uWidth) + prc->left - xDest;
    if (prc->right < rcRead.right)
        rcRead.right = prc->right;
    rcRead.bottom = static_cast<int>(uHeight) + prc->bottom - yDest;
    if (prc->bottom < rcRead.bottom)
        rcRead.bottom = prc->bottom;
    if (rcRead.right <= rcRead.left || rcRead.bottom <= rcRead.top)
        return hr;

    for (UINT i = 0; i < m_cEntries; i++)
    {
        const MetaData &entry = m_pEntries[i];
        if (!entry.fEnable)
            continue;
        LONG left = rcRead.left > entry.rcVirtualBounds.left ? rcRead.left : entry.rcVirtualBounds.left;
        LONG top = rcRead.top > entry.rcVirtualBounds.top ? rcRead.top : entry.rcVirtualBounds.top;
        LONG right = rcRead.right < entry.rcVirtualBounds.right ? rcRead.right : entry.rcVirtualBounds.right;
        LONG bottom = rcRead.bottom < entry.rcVirtualBounds.bottom ? rcRead.bottom : entry.rcVirtualBounds.bottom;
        if (right > left && bottom > top)
        {
            RECT rcLocal;
            rcLocal.left = left - entry.ptOrigin.x;
            rcLocal.top = top - entry.ptOrigin.y;
            rcLocal.right = right - entry.ptOrigin.x;
            rcLocal.bottom = bottom - entry.ptOrigin.y;
            hr = entry.pInternalRT->GetBits(&rcLocal, pBitmap, left - rcRead.left + xDest, top - rcRead.top + yDest);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 1428);
                return hr;
            }
        }
    }
    return hr;
}

// 0x7FF4E161900 CMetaRenderTarget::UpdateValidContentBounds
// Unclipped: everything. Clipped: the valid rectangle grows to the display's edge where the clip passes it.
void CMetaRenderTarget::UpdateValidContentBounds(MetaData &entry, const CAliasedClip &clip)
{
    if (clip.m_fUnclipped)
    {
        entry.rcValidContent = entry.rcLocalBounds;
        return;
    }
    MilRectF rc = clip.m_rc;
    CMILSurfaceRect rcClip;
    if (IntersectAliasedBoundsRectFWithSurfaceRect(rc, entry.rcValidContent, &rcClip))
    {
        if (rcClip.left < entry.rcLocalBounds.left)
            entry.rcValidContent.left = entry.rcLocalBounds.left;
        if (rcClip.top < entry.rcLocalBounds.top)
            entry.rcValidContent.top = entry.rcLocalBounds.top;
        if (rcClip.right > entry.rcLocalBounds.right)
            entry.rcValidContent.right = entry.rcLocalBounds.right;
        if (rcClip.bottom > entry.rcLocalBounds.bottom)
            entry.rcValidContent.bottom = entry.rcLocalBounds.bottom;
    }
}

// 0x7FF4E161E7C CMetaRenderTarget::GetNumQueuedPresents
// The largest of the sub-targets.
HRESULT CMetaRenderTarget::GetNumQueuedPresents(UINT *pcPresents)
{
    HRESULT hr = S_OK;
    UINT cMax = 0;
    *pcPresents = 0;
    for (UINT i = 0; i < m_cEntries; i++)
    {
        if (m_pEntries[i].fEnable)
        {
            UINT c = 0;
            hr = m_pEntries[i].pInternalRT->GetNumQueuedPresents(&c);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 1816);
                return hr;
            }
            if (c > cMax)
                cMax = c;
        }
    }
    *pcPresents = cMax;
    return hr;
}

// 0x7FF4E161F24 CMetaRenderTarget::ReadTexture
HRESULT CMetaRenderTarget::ReadTexture()
{
    HRESULT hr = S_OK;
    for (UINT i = 0; i < m_cEntries; i++)
    {
        if (m_pEntries[i].fEnable)
        {
            hr = m_pEntries[i].pInternalRT->ReadTexture();
            if (FAILED(hr))
            {
                DoStackCapture(hr, 1897);
                break;
            }
        }
    }
    return hr;
}

// 0x7FF4E0EDB00 CMetaRenderTarget::CreateRenderTargetBitmap
HRESULT CMetaRenderTarget::CreateRenderTargetBitmap(UINT uWidth, UINT uHeight, IntermediateRTUsage usage, DWORD dwFlags,
                                                    DXGI_FORMAT *pFormat, bool fAlpha, ColorSpace colorSpace,
                                                    void **ppSharedHandle, IMILRenderTargetBitmap **ppBitmap)
{
    UNREFERENCED_PARAMETER(ppSharedHandle);

    *ppBitmap = nullptr;
    CMetaBitmapRenderTarget *pTarget = nullptr;
    HRESULT hr = CMetaBitmapRenderTarget::Create(uWidth, uHeight, m_cEntries, m_pEntries, m_pDisplaySet, usage, dwFlags,
                                                 *pFormat, fAlpha, colorSpace, nullptr, nullptr, nullptr, &pTarget);
    if (FAILED(hr))
        DoStackCapture(hr, 1121);
    else
        *ppBitmap = pTarget ? static_cast<IMILRenderTargetBitmap *>(pTarget) : nullptr;
    return hr;
}

// PORT10: OpenDWM's filter effects (docs/FilterEffects.md): the pass on each enabled sub-target, moved into its own
// coordinates (its origin in this target's). A sub-target sees its own part of the pass's inputs only, so an effect that
// reads across displays (a blur over a display's edge) is cut there.
HRESULT CMetaRenderTarget::DrawFilterEffectPass(const FilterEffectPass &pass)
{
    for (UINT i = 0; i < m_cEntries; ++i)
    {
        const MetaData &entry = m_pEntries[i];
        if (!entry.fEnable)
            continue;
        FilterEffectPass part = pass;
        if (m_fTranslate)
        {
            part.ptOrigin.x += entry.ptOrigin.x;
            part.ptOrigin.y += entry.ptOrigin.y;
            OffsetRect(&part.rcTarget, -entry.ptOrigin.x, -entry.ptOrigin.y);
        }
        HRESULT hr = ::DrawFilterEffectPass(entry.pInternalRT, part);
        if (FAILED(hr))
            return TraceHR(hr, 42321);
    }
    return S_OK;
}

// PORT10: OpenDWM's (docs/EffectGraph.md): the pixels rc into an intermediate made on this target, sub-target by
// sub-target (each to the intermediate's of its display).
HRESULT CMetaRenderTarget::CopyPixels(const RECT &rc, CMetaRenderTarget *pCopy)
{
    for (UINT i = 0; i < m_cEntries && i < pCopy->m_cEntries; ++i)
    {
        const MetaData &entry = m_pEntries[i];
        if (!entry.fEnable || !pCopy->m_pEntries[i].fEnable)
            continue;
        RECT rcPart = rc;
        if (m_fTranslate)
            OffsetRect(&rcPart, -entry.ptOrigin.x, -entry.ptOrigin.y);
        HRESULT hr = CopyTargetPixels(entry.pInternalRT, rcPart, pCopy->m_pEntries[i].pInternalRT);
        if (FAILED(hr))
            return TraceHR(hr, 44827);
    }
    return S_OK;
}
