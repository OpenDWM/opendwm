// docs/CDesktopHWNDRenderTarget.md

#include "CDesktopHWNDRenderTarget.h"
#include "CDisplaySet.h"
#include "CHwDisplayRenderTarget.h"
#include "Instrumentation.h"
#include "MilMath.h"
#include "PixelConvert.h"
#include "EtwEvents.h"

// m_state values below zero: the window's position must be set before anything is drawn.
static const int c_stateNeedsPosition = static_cast<int>(0x80000002);
static const int c_stateNeedsPositionForSize = static_cast<int>(0x80000003);
static const int c_statePositioned = 1;

// 0x7FF4E160D0C CDesktopHWNDRenderTarget::operator new
void *CDesktopHWNDRenderTarget::operator new(size_t cb, size_t cDisplays)
{
    UNREFERENCED_PARAMETER(cb);
    size_t cbEntries = (sizeof(MetaData) + 4 * sizeof(MilRectF)) * cDisplays;
    if (cbEntries > cDisplays && cbEntries + offsetof(CDesktopHWNDRenderTarget, m_rgEntries) >= cbEntries)
        return WPF::g_pProcessHeap->Alloc(cbEntries + offsetof(CDesktopHWNDRenderTarget, m_rgEntries));
    return nullptr;
}

void CDesktopHWNDRenderTarget::operator delete(void *pv, size_t cDisplays)
{
    UNREFERENCED_PARAMETER(cDisplays);
    WPF::g_pProcessHeap->Free(pv);
}

void CDesktopHWNDRenderTarget::operator delete(void *pv)
{
    WPF::g_pProcessHeap->Free(pv);
}

// 0x7FF4E160D4C CDesktopHWNDRenderTarget::CDesktopHWNDRenderTarget
CDesktopHWNDRenderTarget::CDesktopHWNDRenderTarget(UINT cDisplays, const CDisplaySet *pDisplaySet,
                                                   MilWindowLayerType::Enum windowLayerType)
    : CDesktopRenderTarget(m_rgEntries, cDisplays, pDisplaySet),
      m_windowLayerType(windowLayerType),
      m_transparencyFlags(0),
      m_constantAlpha(255),
      m_colorKey(0)
{
    m_fTrackValidContent = true;
    m_state = c_stateNeedsPosition;
    m_prgInvalidRegions = reinterpret_cast<MilRectF *>(m_pEntries + cDisplays);
    m_rcBounds = CMILSurfaceRect(0, 0, 0, 0);
}

// 0x7FF4E160BD8 CDesktopHWNDRenderTarget::EditMetaData
// Only the first display of each adapter draws: its swap chain serves the whole window.
HRESULT CDesktopHWNDRenderTarget::EditMetaData()
{
    m_fTranslate = false;
    bool *pfSeen = static_cast<bool *>(WPF::g_pProcessHeap->Alloc(m_cEntries));
    if (!pfSeen)
    {
        DoStackCapture(E_OUTOFMEMORY, 152);
        return E_OUTOFMEMORY;
    }
    for (UINT i = 0; i < m_cEntries; i++)
        pfSeen[i] = false;

    for (UINT i = 0; i < m_cEntries; i++)
    {
        if (pfSeen[i])
            continue;
        LUID luid = m_pDisplaySet->Display(i)->GetLuid();
        m_pEntries[i].fEnable = true;
        pfSeen[i] = true;
        for (UINT j = i + 1; j < m_cEntries; j++)
        {
            LUID luidOther = m_pDisplaySet->Display(j)->GetLuid();
            if (luid.LowPart == luidOther.LowPart && luid.HighPart == luidOther.HighPart)
            {
                m_pEntries[j].fEnable = false;
                pfSeen[j] = true;
            }
        }
    }
    WPF::g_pProcessHeap->Free(pfSeen);
    return S_OK;
}

// 0x7FF4E160E00 CDesktopHWNDRenderTarget::ResizeSubRT
HRESULT CDesktopHWNDRenderTarget::ResizeSubRT(UINT uDisplay, UINT uWidth, UINT uHeight)
{
    HRESULT hr = E_FAIL;
    MetaData &entry = m_pEntries[uDisplay];
    entry.rcValidContent = CMILSurfaceRect(0, 0, 0, 0);

    CHwDisplayRenderTarget *pDisplayRT = entry.pDisplayRT;
    if (pDisplayRT)
        hr = static_cast<IRenderTargetHWNDInternal *>(pDisplayRT)->Resize(uWidth, uHeight);
    if (pDisplayRT && SUCCEEDED(hr))
    {
        IRenderTargetHWNDInternal *pInternal = pDisplayRT;
        if (entry.pHwndInternal != pInternal)
        {
            entry.pInternalRT->Release();
            entry.pInternalRT = pDisplayRT;
            pDisplayRT->AddRef();
            entry.pHwndInternal = pInternal;
            entry.fEnable = false;
            ETW_EVENT(Template_q, EVTDESC_ETWGUID_SWFALLBACK, 1);
        }
        if (!entry.fEnable)
        {
            entry.pHwndInternal->UpdatePresentProperties(m_transparencyFlags, m_constantAlpha, m_colorKey);
            entry.fEnable = true;
        }
    }
    else
    {
        entry.fEnable = false;
    }
    return hr;
}

// 0x7FF4E160F48 CDesktopHWNDRenderTarget::SetPosition
// 28.4 rounding, as in the window code. A new size resizes the swap chains; a failure sets everything empty.
HRESULT CDesktopHWNDRenderTarget::SetPosition(const MilRectF *prc)
{
    HRESULT hr = S_OK;
    int left = 0, top = 0, right = 0, bottom = 0;
    if (m_state == c_stateDesktopDisplayLost)
    {
        hr = MILERR_DISPLAYSTATEINVALID;
        DoStackCapture(hr, 405);
    }
    else
    {
        left = (static_cast<int>(floor(static_cast<double>(prc->left * 16.0f + 0.5f))) + 7) >> 4;
        top = (static_cast<int>(floor(static_cast<double>(prc->top * 16.0f + 0.5f))) + 7) >> 4;
        right = (static_cast<int>(floor(static_cast<double>(prc->right * 16.0f + 0.5f))) + 7) >> 4;
        bottom = (static_cast<int>(floor(static_cast<double>(prc->bottom * 16.0f + 0.5f))) + 7) >> 4;
    }

    CMILSurfaceRect rcPosition(left, top, right, bottom);
    if (!rcPosition.IsEquivalentTo(m_rcPosition))
    {
        int cx = right - left;
        int cy = bottom - top;
        bool fResize = cx != m_rcPosition.right - m_rcPosition.left || cy != m_rcPosition.bottom - m_rcPosition.top;

        for (UINT i = 0; i < m_cEntries;)
        {
            MetaData &entry = m_pEntries[i];
            if (!entry.fEnable)
            {
                entry.pHwndInternal->Resize(0, 0);
                i++;
                continue;
            }

            CMILSurfaceRect rcLocal(0, 0, cx, cy);
            entry.ptOrigin.x = 0;
            entry.ptOrigin.y = 0;
            entry.rcLocalBounds = rcLocal;
            entry.rcVirtualBounds = rcLocal;

            if (fResize)
            {
                HRESULT hrResize = ResizeSubRT(i, cx, cy);
                if (FAILED(hrResize))
                {
                    hr = hrResize;
                    m_state = (hrResize == MILERR_DISPLAYSTATEINVALID || hrResize == MILERR_NO_HARDWARE_DEVICE)
                                  ? c_stateDesktopDisplayLost
                                  : c_stateNeedsPosition;
                    DoStackCapture(hrResize, 509);
                    // All over again, with nothing.
                    rcPosition = CMILSurfaceRect(0, 0, 0, 0);
                    cx = 0;
                    cy = 0;
                    i = 0;
                    continue;
                }
            }
            if (entry.fEnable)
                entry.pHwndInternal->Reserved00(nullptr);
            i++;
        }

        if (fResize)
        {
            m_rcBounds.right = cx;
            m_rcBounds.bottom = cy;
        }
        m_rcPosition = rcPosition;
        if (FAILED(hr))
            return hr;
    }

    if (m_state < 0)
        m_state = c_statePositioned;
    return hr;
}

// 0x7FF4E16124C CDesktopHWNDRenderTarget::GetInvalidRegions
// What the window shows that nothing has been drawn on: the bands around the valid content, which then grows over them.
HRESULT CDesktopHWNDRenderTarget::GetInvalidRegions(const MilRectF **pprcInvalid, UINT *pcRects)
{
    UINT cRects = 0;
    MilRectF *prgRects = m_prgInvalidRegions;
    for (UINT i = 0; i < m_cEntries; i++)
    {
        MetaData &entry = m_pEntries[i];
        if (!entry.fEnable)
            continue;

        const CMILSurfaceRect &rcVirtual = entry.rcVirtualBounds;
        CMILSurfaceRect &rcValid = entry.rcValidContent;
        if (rcVirtual.right <= rcVirtual.left || rcVirtual.bottom <= rcVirtual.top)
            continue;
        if (rcVirtual.left >= rcValid.left && rcVirtual.top >= rcValid.top && rcVirtual.right <= rcValid.right &&
            rcVirtual.bottom <= rcValid.bottom)
        {
            continue;
        }

        const CMILSurfaceRect &rcLocal = entry.rcLocalBounds;
        LONG left = rcLocal.left > rcValid.left ? rcLocal.left : rcValid.left;
        LONG top = rcLocal.top > rcValid.top ? rcLocal.top : rcValid.top;
        LONG right = rcLocal.right < rcValid.right ? rcLocal.right : rcValid.right;
        LONG bottom = rcLocal.bottom < rcValid.bottom ? rcLocal.bottom : rcValid.bottom;
        if (right <= left || bottom <= top)
        {
            left = 0;
            top = 0;
            right = 0;
            bottom = 0;
        }

        const auto AddRect = [&](LONG l, LONG t, LONG r, LONG b) {
            MilRectF &rc = prgRects[cRects++];
            rc.left = static_cast<float>(l);
            rc.top = static_cast<float>(t);
            rc.right = static_cast<float>(r);
            rc.bottom = static_cast<float>(b);
        };

        if (right <= left || bottom <= top)
        {
            AddRect(rcLocal.left, rcLocal.top, rcLocal.right, rcLocal.bottom);
            ExtendBaseByAdjacentSectionsOfRect(rcLocal, rcValid, rcValid);
        }
        else
        {
            if (rcLocal.left < left)
            {
                AddRect(rcLocal.left, rcLocal.top, left, rcLocal.bottom);
                rcValid.left = rcLocal.left;
                rcValid.top = rcLocal.top;
                rcValid.bottom = rcLocal.bottom;
            }
            if (rcLocal.top < top)
            {
                AddRect(left, rcLocal.top, right, top);
                rcValid.top = rcLocal.top;
                rcValid.left = rcLocal.left;
                rcValid.right = rcLocal.right;
            }
            if (rcLocal.bottom > bottom)
            {
                AddRect(left, bottom, right, rcLocal.bottom);
                rcValid.bottom = rcLocal.bottom;
                rcValid.left = rcLocal.left;
                rcValid.right = rcLocal.right;
            }
            if (rcLocal.right > right)
            {
                AddRect(right, rcLocal.top, rcLocal.right, rcLocal.bottom);
                rcValid.right = rcLocal.right;
                rcValid.top = rcLocal.top;
                rcValid.bottom = rcLocal.bottom;
            }
        }
    }
    *pcRects = cRects;
    *pprcInvalid = prgRects;
    return S_OK;
}

// 0x7FF4E161574 CDesktopHWNDRenderTarget::GetIntersectionWithDisplay
void CDesktopHWNDRenderTarget::GetIntersectionWithDisplay(UINT uDisplay, RECT *prc)
{
    if (uDisplay >= m_cEntries)
    {
        prc->left = 0;
        prc->top = 0;
        prc->right = 0;
        prc->bottom = 0;
        return;
    }
    *prc = m_pEntries[uDisplay].rcDisplay;
    if (m_rcPosition.left > prc->left)
        prc->left = m_rcPosition.left;
    if (m_rcPosition.top > prc->top)
        prc->top = m_rcPosition.top;
    if (m_rcPosition.right < prc->right)
        prc->right = m_rcPosition.right;
    if (m_rcPosition.bottom < prc->bottom)
        prc->bottom = m_rcPosition.bottom;
    if (prc->right <= prc->left || prc->bottom <= prc->top)
    {
        prc->left = 0;
        prc->top = 0;
        prc->right = 0;
        prc->bottom = 0;
    }
}

// 0x7FF4E161628 CDesktopHWNDRenderTarget::UpdatePresentProperties
// A layered window takes them through SetLayeredWindowAttributes (alpha flag 1, colour key flag 4); an unlayered one has
// none. The rounding is the binary's: a bias that leaves the value in the float's mantissa.
HRESULT CDesktopHWNDRenderTarget::UpdatePresentProperties(DWORD transparencyFlags, float rConstantAlpha,
                                                          const D3DCOLORVALUE &colorKey)
{
    HRESULT hr = S_OK;
    if (m_windowLayerType == MilWindowLayerType::NotLayered)
        return hr;

    float rAlpha = 1.0f;
    m_transparencyFlags = transparencyFlags;
    if (rConstantAlpha <= 1.0f)
    {
        rAlpha = 0.0f;
        if (rConstantAlpha >= 0.0f)
            rAlpha = rConstantAlpha;
    }
    float rBiased = rAlpha * 255.0f + 6291456.25f;
    int iBits;
    memcpy(&iBits, &rBiased, sizeof(iBits));
    m_constantAlpha = static_cast<BYTE>(static_cast<int>(static_cast<UINT>(iBits) << 10) >> 11);

    UINT color = Convert_MilColorF_scRGB_To_Premultiplied_MilColorB_sRGB(&colorKey);
    m_colorKey = ((color & 0xFF) << 16) | ((color >> 16) & 0xFF) | (((color >> 8) & 0xFF) << 8);

    if (m_windowLayerType == MilWindowLayerType::SystemManagedLayer)
    {
        DWORD dwAttributes = 0;
        if (transparencyFlags & 1)
            dwAttributes = LWA_ALPHA;
        if (transparencyFlags & 4)
            dwAttributes |= LWA_COLORKEY;
        SetLastError(0);
        if (!SetLayeredWindowAttributes(m_hwnd, m_colorKey, m_constantAlpha, dwAttributes))
        {
            hr = HRESULT_FROM_WIN32(GetLastError());
            if (SUCCEEDED(hr))
                hr = MILERR_WIN32ERROR;
            DoStackCapture(hr, 896);
        }
    }
    else
    {
        for (UINT i = 0; i < m_cEntries; i++)
        {
            if (m_pEntries[i].fEnable)
                m_pEntries[i].pHwndInternal->UpdatePresentProperties(m_transparencyFlags, m_constantAlpha, m_colorKey);
        }
    }
    return hr;
}

// 0x7FF4E161778 CDesktopHWNDRenderTarget::Present
// A lost display empties the window's targets. A size mismatch asks for a new position.
HRESULT CDesktopHWNDRenderTarget::Present(const RECT *prc)
{
    HRESULT hr = CDesktopRenderTarget::Present(prc);
    if (FAILED(hr))
        DoStackCapture(hr, 952);

    if (hr == MILERR_DISPLAYSTATEINVALID || hr == MILERR_NO_HARDWARE_DEVICE)
    {
        MilRectF rcEmpty = { 0, 0, 0, 0 };
        SetPosition(&rcEmpty);
    }
    else if (hr == HRESULT_FROM_WIN32(ERROR_INCORRECT_SIZE))
    {
        m_state = c_stateNeedsPositionForSize;
        DoStackCapture(hr, 982);
        return hr;
    }
    if (FAILED(hr))
        DoStackCapture(hr, 982);
    return hr;
}

// 0x7FF4E1617F0 CDesktopHWNDRenderTarget::CheckPresentationState
HRESULT CDesktopHWNDRenderTarget::CheckPresentationState()
{
    DoStackCapture(E_NOTIMPL, 1058);
    return E_NOTIMPL;
}
