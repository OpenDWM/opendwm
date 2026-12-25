// docs/CDesktopFullScreenRenderTarget.md

#include "CDesktopFullScreenRenderTarget.h"
#include "CHwDisplayRenderTarget.h"
#include "CSlaveHWndRenderTarget.h"
#include "Instrumentation.h"
#include "MilMath.h"

const IID IID_IDesktopFullScreenInternal = { 0x1159B73B, 0xA295, 0x4C76, { 0xBB, 0x56, 0xC1, 0x8E, 0x28, 0x2A, 0xE0, 0x07 } };

// 0x7FF4E0FD350 CDesktopFullScreenRenderTarget::operator new
// (The size checks of the HWND target's operator new; the binary's is folded or inlined here.)
void *CDesktopFullScreenRenderTarget::operator new(size_t cb, size_t cDisplays)
{
    UNREFERENCED_PARAMETER(cb);
    size_t cbEntries = sizeof(MetaData) * cDisplays;
    if (cbEntries > cDisplays && cbEntries + offsetof(CDesktopFullScreenRenderTarget, m_rgEntries) >= cbEntries)
        return WPF::g_pProcessHeap->Alloc(cbEntries + offsetof(CDesktopFullScreenRenderTarget, m_rgEntries));
    return nullptr;
}

void CDesktopFullScreenRenderTarget::operator delete(void *pv, size_t cDisplays)
{
    UNREFERENCED_PARAMETER(cDisplays);
    WPF::g_pProcessHeap->Free(pv);
}

void CDesktopFullScreenRenderTarget::operator delete(void *pv)
{
    WPF::g_pProcessHeap->Free(pv);
}

// 0x7FF4E0FD460 CDesktopFullScreenRenderTarget::CDesktopFullScreenRenderTarget
CDesktopFullScreenRenderTarget::CDesktopFullScreenRenderTarget(UINT cDisplays, const CDisplaySet *pDisplaySet)
    : CDesktopRenderTarget(m_rgEntries, cDisplays, pDisplaySet)
{
    m_state = 1;
}

// 0x7FF4E0B58E4 CDesktopFullScreenRenderTarget::HrFindInterface
HRESULT CDesktopFullScreenRenderTarget::HrFindInterface(REFIID riid, void **ppv)
{
    if (!ppv)
        return E_INVALIDARG;
    if (riid == IID_IDesktopFullScreenInternal)
    {
        *ppv = static_cast<IDesktopFullScreenInternal *>(this);
        return S_OK;
    }
    return CDesktopRenderTarget::HrFindInterface(riid, ppv);
}

// 0x7FF4E0FCD60 CDesktopFullScreenRenderTarget::EditMetaData
// Every display draws, in desktop coordinates: the meta target moves the drawing unless one display sits at the origin.
HRESULT CDesktopFullScreenRenderTarget::EditMetaData()
{
    for (UINT i = 0; i < m_cEntries; i++)
    {
        MetaData &entry = m_pEntries[i];
        entry.ptOrigin.x = entry.rcDisplay.left;
        entry.ptOrigin.y = entry.rcDisplay.top;
        entry.rcLocalBounds = entry.rcDisplay;
        entry.rcVirtualBounds = entry.rcDisplay;
        entry.fEnable = true;
    }
    if (m_cEntries != 1 || m_pEntries[0].ptOrigin.x || m_pEntries[0].ptOrigin.y)
        m_fTranslate = true;
    return S_OK;
}

// 0x7FF4E0B3BC8 CDesktopFullScreenRenderTarget::CheckPresentationState
HRESULT CDesktopFullScreenRenderTarget::CheckPresentationState(CSlaveHWndRenderTarget *pTarget)
{
    return CheckPresentationStateInternal(pTarget);
}

// 0x7FF4E160BC4 CDesktopFullScreenRenderTarget::CheckPresentationState
HRESULT CDesktopFullScreenRenderTarget::CheckPresentationState()
{
    return CheckPresentationStateInternal(nullptr);
}

// 0x7FF4E0B3BD4 CDesktopFullScreenRenderTarget::CheckPresentationStateInternal
// Occluded when all the displays are. A display that comes back has its area invalidated.
HRESULT CDesktopFullScreenRenderTarget::CheckPresentationStateInternal(CSlaveHWndRenderTarget *pTarget)
{
    UINT cOccluded = 0;
    HRESULT hrResult = S_OK;
    for (UINT i = 0; i < m_cEntries; i++)
    {
        MetaData &entry = m_pEntries[i];
        HRESULT hr = entry.pHwndInternal->CheckPresentationState();
        if (FAILED(hr))
        {
            DoStackCapture(hr, 349);
            return hr;
        }
        if (hr == DXGI_STATUS_OCCLUDED)
        {
            cOccluded++;
            entry.fOccluded = true;
        }
        else if (hr == DXGI_STATUS_UNOCCLUDED)
        {
            if (pTarget)
            {
                RECT rc = entry.rcVirtualBounds;
                pTarget->InvalidateRect(&rc);
            }
        }
        else
        {
            if (entry.fOccluded)
            {
                entry.fOccluded = false;
                if (pTarget)
                {
                    RECT rc = entry.rcVirtualBounds;
                    pTarget->InvalidateRect(&rc);
                }
            }
            hrResult = hr;
        }
    }
    if (cOccluded == m_cEntries)
        return DXGI_STATUS_OCCLUDED;
    return hrResult;
}

// 0x7FF4E0C7160 CDesktopFullScreenRenderTarget::CopyFrontToBackBuffer
// Up to four rectangles (the binary's arrays), each display's part in its coordinates.
HRESULT CDesktopFullScreenRenderTarget::CopyFrontToBackBuffer(UINT cRects, const MilRectF *prgRects)
{
    HRESULT hr = S_OK;
    CMILSurfaceRect rgBounds[4];
    UINT cBounds = 0;
    for (UINT i = 0; i < cRects; i++)
    {
        CMILSurfaceRect rcSurface = m_rcBounds;
        if (IntersectAliasedBoundsRectFWithSurfaceRect(prgRects[i], rcSurface, &rgBounds[cBounds]))
            cBounds++;
    }
    if (!cBounds)
        return hr;

    for (UINT i = 0; i < m_cEntries; i++)
    {
        const MetaData &entry = m_pEntries[i];
        CMILSurfaceRect rgLocal[4];
        UINT cLocal = 0;
        for (UINT j = 0; j < cBounds; j++)
        {
            CMILSurfaceRect rc = rgBounds[j];
            if (entry.rcVirtualBounds.left > rc.left)
                rc.left = entry.rcVirtualBounds.left;
            if (entry.rcVirtualBounds.top > rc.top)
                rc.top = entry.rcVirtualBounds.top;
            if (entry.rcVirtualBounds.right < rc.right)
                rc.right = entry.rcVirtualBounds.right;
            if (entry.rcVirtualBounds.bottom < rc.bottom)
                rc.bottom = entry.rcVirtualBounds.bottom;
            if (rc.right > rc.left && rc.bottom > rc.top)
            {
                rc.left -= entry.ptOrigin.x;
                rc.top -= entry.ptOrigin.y;
                rc.right -= entry.ptOrigin.x;
                rc.bottom -= entry.ptOrigin.y;
                rgLocal[cLocal++] = rc;
            }
        }
        if (cLocal)
        {
            hr = entry.pHwndInternal->CopyFrontToBackBuffer(cLocal, rgLocal);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 309);
                break;
            }
        }
    }
    return hr;
}

// 0x7FF4E0F7068 CDesktopFullScreenRenderTarget::InvalidateOccludedRTs
// (Disabled displays do not count; occluded when nothing else is enabled.)
HRESULT CDesktopFullScreenRenderTarget::InvalidateOccludedRTs(CSlaveHWndRenderTarget *pTarget)
{
    HRESULT hr = DXGI_STATUS_OCCLUDED;
    for (UINT i = 0; i < m_cEntries; i++)
    {
        const MetaData &entry = m_pEntries[i];
        if (entry.fEnable)
        {
            if (entry.fOccluded)
            {
                RECT rc = entry.rcVirtualBounds;
                pTarget->InvalidateRect(&rc);
            }
            else
            {
                hr = S_OK;
            }
        }
    }
    return hr;
}

// 0x7FF4E0FDC58 CDesktopFullScreenRenderTarget::ReleaseResourcesForDisplayChange
void CDesktopFullScreenRenderTarget::ReleaseResourcesForDisplayChange()
{
    for (UINT i = 0; i < m_cEntries; i++)
    {
        if (m_pEntries[i].fEnable && m_pEntries[i].pDisplayRT)
            m_pEntries[i].pDisplayRT->ReleaseResourcesForDisplayChange();
    }
}

// 0x7FF4E160B8C CDesktopFullScreenRenderTarget::GetIntersectionWithDisplay
void CDesktopFullScreenRenderTarget::GetIntersectionWithDisplay(UINT uDisplay, RECT *prc)
{
    UNREFERENCED_PARAMETER(uDisplay);
    prc->left = 0;
    prc->top = 0;
    prc->right = 0;
    prc->bottom = 0;
}

// Defined inline in the header:
// 0x7FF4E1742F4 CDesktopFullScreenRenderTarget::GetInvalidRegions
