// docs/CBaseSurfaceRenderTarget.md

#include "CBaseSurfaceRenderTarget.h"
#include "CBrushRealizer.h"
#include "CHwDestinationTexture.h"
#include "CMediaControl.h"
#include "CShape.h"
#include "Instrumentation.h"
#include "MilMath.h"
#include <emmintrin.h>

// 0x7FF4E0EF918 CRenderTargetLayerStack::~CRenderTargetLayerStack
CRenderTargetLayerStack::~CRenderTargetLayerStack()
{
    for (int i = static_cast<int>(GetCount()) - 1; i >= 0; i--)
    {
        CRenderTargetLayer &layer = (*this)[i];
        if (layer.pGeometricMask)
            delete layer.pGeometricMask;
        if (layer.pAlphaMaskBrush)
            layer.pAlphaMaskBrush->Release();
        if (layer.pHwData)
            layer.pHwData->Release();
    }
}

// 0x7FF4E0CDB28 CRenderTargetLayerStack::Push
HRESULT CRenderTargetLayerStack::Push(CRenderTargetLayer **ppLayer)
{
    HRESULT hr = AddMultiple(1, ppLayer);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 74);
        return hr;
    }
    CRenderTargetLayer *pLayer = *ppLayer;
    if (pLayer)
    {
        pLayer->pHwData = nullptr;
        pLayer->pGeometricMask = nullptr;
        pLayer->rOpacity = 1.0f;
        pLayer->pAlphaMaskBrush = nullptr;
    }
    return hr;
}

// 0x7FF4E0CDC18 CRenderTargetLayerStack::Pop
void CRenderTargetLayerStack::Pop()
{
    CRenderTargetLayer &layer = Top();
    if (layer.pGeometricMask)
        delete layer.pGeometricMask;
    if (layer.pAlphaMaskBrush)
        layer.pAlphaMaskBrush->Release();
    if (layer.pHwData)
        layer.pHwData->Release();
    m_cCount--;
}

CBaseSurfaceRenderTarget::CBaseSurfaceRenderTarget(DisplayId id)
    : m_layers(m_rgInlineLayers, ARRAYSIZE(m_rgInlineLayers)), m_displayId(id)
{
}

// 0x7FF4E0CD91C CBaseSurfaceRenderTarget::BeginLayer
// A layer that cannot show anything is only a rectangle on the stack, and so is one that is opaque with no clip, brush
// or flags: drawing goes straight through. (The media control's value at +0x64 turns the opacity of every layer off.)
HRESULT CBaseSurfaceRenderTarget::BeginLayer(const MilRectF &rcBounds, const CShapeBase *pClip,
                                             const CMultiOutSpaceMatrix<CoordinateSpace::LocalRenderingHPC> *pClipTransform,
                                             float rOpacity, CBrushRealizer *pBrush, UINT uFlags)
{
    CRenderTargetLayer *pLayer = nullptr;
    HRESULT hr = m_layers.Push(&pLayer);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 77);
        return hr;
    }

    pLayer->rcPrevSurface = m_rcSurface;
    CMILSurfaceRect rcLayer;
    bool fIntersects = IntersectAliasedBoundsRectFWithSurfaceRect(rcBounds, m_rcSurface, &rcLayer);
    if (!fIntersects || m_rOpacityCutoff > rOpacity)
    {
        pLayer->rcLayer.left = 0;
        pLayer->rcLayer.top = 0;
        pLayer->rcLayer.right = 0;
        pLayer->rcLayer.bottom = 0;
        pLayer->rOpacity = 0;
    }
    else
    {
        pLayer->rcLayer = rcLayer;
        pLayer->rOpacity = rOpacity;
        pLayer->pAlphaMaskBrush = pBrush;
        if (pBrush)
            pBrush->AddRef();
        pLayer->uFlags = uFlags;

        bool fOpaque = m_rOpacityCutoff > 1.0f - rOpacity;
        if (g_pMediaControl && reinterpret_cast<DWORD *>(g_pMediaControl->GetDataPtr())[25])
            fOpaque = true;

        bool fNeedInternal = true;
        if (!pClip)
        {
            if (fOpaque && !pBrush && !uFlags)
                fNeedInternal = false;
        }
        else
        {
            void *pv = WPF::g_pProcessHeap->Alloc(sizeof(CShape));
            pLayer->pGeometricMask = pv ? new (pv) CShape() : nullptr;
            if (!pLayer->pGeometricMask)
            {
                hr = E_OUTOFMEMORY;
                DoStackCapture(hr, 133);
                goto Failed;
            }
            CMilRectF rcClip;
            hr = pClip->GetTightBounds(rcClip);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 138);
                goto Failed;
            }
            bool fClipped = false;
            hr = ClipToSafeDeviceBounds(pClip, pClipTransform, &rcClip, pLayer->pGeometricMask, &fClipped);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 147);
                goto Failed;
            }
            if (!fClipped)
            {
                hr = pLayer->pGeometricMask->AddShapeData(*pClip, pClipTransform);
                if (FAILED(hr))
                {
                    DoStackCapture(hr, 152);
                    goto Failed;
                }
                pLayer->pGeometricMask->m_fillMode = pClip->GetFillMode();
            }
        }

        if (fNeedInternal)
        {
            hr = BeginLayerInternal(pLayer);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 162);
                goto Failed;
            }
        }
    }

    m_rcSurface = pLayer->rcLayer;
    return hr;

Failed:
    m_layers.Pop();
    return hr;
}

// 0x7FF4E0CDB80 CBaseSurfaceRenderTarget::EndLayer
// A device loss or a bad number while the content is put back is not a failure.
HRESULT CBaseSurfaceRenderTarget::EndLayer()
{
    HRESULT hr = S_OK;
    CRenderTargetLayer &layer = m_layers.Top();
    if (layer.pHwData)
    {
        m_rcCurrentClip = layer.rcLayer;
        hr = EndLayerInternal();
        if (FAILED(hr))
            DoStackCapture(hr, 233);
        if (hr == MILERR_NONINVERTIBLEMATRIX || hr == MILERR_BADNUMBER)
            hr = S_OK;
    }
    m_rcSurface = layer.rcPrevSurface;
    m_layers.Pop();
    return hr;
}

// 0x7FF4E0B6530 CBaseSurfaceRenderTarget::EndAndIgnoreAllLayers
void CBaseSurfaceRenderTarget::EndAndIgnoreAllLayers()
{
    while (m_layers.GetCount())
        m_layers.Pop();
    m_rcSurface.left = 0;
    m_rcSurface.top = 0;
    m_rcSurface.right = m_uWidth;
    m_rcSurface.bottom = m_uHeight;
}

// 0x7FF4E0CDE90 CBaseSurfaceRenderTarget::GetPartialLayerCaptureRects
// For an opaque layer clipped to an axis-aligned rectangle only the bands outside the rectangle need saving (at most
// four). False: the whole layer must be saved.
bool CBaseSurfaceRenderTarget::GetPartialLayerCaptureRects(CRenderTargetLayer *pLayer, CMILSurfaceRect *prgRects,
                                                           UINT *pcRects)
{
    if (pLayer->uFlags || !pLayer->pGeometricMask || !(m_rOpacityCutoff > 1.0f - pLayer->rOpacity) ||
        !pLayer->pGeometricMask->IsAxisAlignedRectangle())
    {
        return false;
    }

    MilRectF rcInner;
    pLayer->pGeometricMask->GetFigure(0).GetAsWellOrderedRectangle(rcInner);

    // Inward rounding (cvtss2si, then a correction): left and top up, right and bottom down.
    LONG left = _mm_cvtss_si32(_mm_set_ss(rcInner.left));
    if (static_cast<float>(left) < rcInner.left)
        left++;
    LONG top = _mm_cvtss_si32(_mm_set_ss(rcInner.top));
    if (static_cast<float>(top) < rcInner.top)
        top++;
    LONG right = _mm_cvtss_si32(_mm_set_ss(rcInner.right));
    if (rcInner.right < static_cast<float>(right))
        right--;
    LONG bottom = _mm_cvtss_si32(_mm_set_ss(rcInner.bottom));
    if (rcInner.bottom < static_cast<float>(bottom))
        bottom--;

    if (right <= left || bottom <= top)
        return false;

    const CMILSurfaceRect &rcLayer = pLayer->rcLayer;
    if (rcLayer.left > left)
        left = rcLayer.left;
    if (rcLayer.top > top)
        top = rcLayer.top;
    if (rcLayer.right < right)
        right = rcLayer.right;
    if (rcLayer.bottom < bottom)
        bottom = rcLayer.bottom;
    if (right <= left || bottom <= top)
        return false;

    UINT cRects = 0;
    if (top > rcLayer.top)
    {
        prgRects[0] = CMILSurfaceRect(rcLayer.left, rcLayer.top, rcLayer.right, top);
        cRects = 1;
    }
    if (left > rcLayer.left)
    {
        prgRects[cRects] = CMILSurfaceRect(rcLayer.left, top, left, bottom);
        cRects++;
    }
    if (rcLayer.right > right)
    {
        if (cRects < 4)
            prgRects[cRects] = CMILSurfaceRect(right, top, rcLayer.right, bottom);
        cRects++;
    }
    if (rcLayer.bottom > bottom)
    {
        if (cRects < 4)
            prgRects[cRects] = CMILSurfaceRect(rcLayer.left, bottom, rcLayer.right, rcLayer.bottom);
        cRects++;
    }
    *pcRects = cRects;
    return true;
}
