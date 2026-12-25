#include "CWindowData.h"
#include "CDesktopManager.h"
#include "CIconicBitmapRegistry.h"
#include "CLivePreview.h"
#include "CResource.h"
#include "CSecondaryWindowRepresentation.h"
#include "CThumbnailData.h"
#include "CThumbnailVisual.h"
#include "CTimelineBase.h"
#include "CTopLevelWindow.h"
#include "CWindowIconic.h"
#include "CWindowList.h"
#include "CWindowSnapshot.h"
#include "Globals.h"
#include "platform/Platform.h"

// Whether a stored scale differs from the target beyond single-precision noise, relative to the target (a zero
// target divides by 1.0, CLivePreview::ms_opacityGlassSheet).
static bool ScaleDiffers(float current, float target)
{
    float divisor = target == 0.0f ? CLivePreview::ms_opacityGlassSheet : target;
    return fabsf((current - target) / divisor) >= c_flTimelineEpsilon;
}

// 0x7FF72FA6C10 CWindowData::CWindowData
// The record is allocated zeroed; the list entry starts as a self-loop (not linked).
CWindowData::CWindowData()
{
    m_pszTitle = m_szTitleInline;
    m_flags0 |= WD0_NCRENDERING;
    m_flip3DPolicy = FLIP3D_POLICY_DEFAULT;
    m_flags1 |= WD1_GDI_OPAQUE;
    m_link.Blink = &m_link;
    m_scaleY = 1.0f;
    m_scaleX = 1.0f;
    m_scaleXAligned = m_scaleX;
    m_scaleYAligned = m_scaleY;
    m_link.Flink = &m_link;
    m_bSourceAlpha = 0xFF;
    m_transitionTarget = TRANSITION_TARGET_NONE;   // PORT10: as 10240's CWindowData::CWindowData
}

// 0x7FF72FA6590 CWindowData::SetTitle
// Copies up to cch characters (StringCchCopy semantics on a cch + 1 buffer). The buffer is the inline one while
// it fits, else a heap block.
HRESULT CWindowData::SetTitle(const WCHAR *pszTitle, int cch)
{
    int cchBuffer = cch + 1;
    HRESULT hr;
    if (m_pszTitle == m_szTitleInline)
    {
        if (cchBuffer > (int)ARRAYSIZE(m_szTitleInline))
        {
            m_pszTitle = (WCHAR *)WPF::g_pProcessHeap->Alloc(2 * (SIZE_T)cchBuffer);
            if (!m_pszTitle)
            {
                // The original leaves the field NULL here; keep a usable buffer instead.
                m_pszTitle = m_szTitleInline;
                MilTrace(E_OUTOFMEMORY, 0x15AD);
                return E_OUTOFMEMORY;
            }
        }
    }
    else if (cchBuffer <= (int)ARRAYSIZE(m_szTitleInline))
    {
        WPF::g_pProcessHeap->Free(m_pszTitle);
        m_pszTitle = m_szTitleInline;
    }
    else
    {
        hr = WPF::g_pProcessHeap->Realloc((void **)&m_pszTitle, 2 * (SIZE_T)cchBuffer);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x15BF);
            return hr;
        }
        if (!m_pszTitle)
        {
            m_pszTitle = m_szTitleInline;
            MilTrace(E_OUTOFMEMORY, 0x15C0);
            return E_OUTOFMEMORY;
        }
    }

    WCHAR *pDest = m_pszTitle;
    hr = S_OK;
    if (cchBuffer <= 0)
    {
        hr = E_INVALIDARG;
    }
    else
    {
        int cchLeft = cchBuffer;
        while (cchLeft && *pszTitle)
        {
            *pDest++ = *pszTitle++;
            cchLeft--;
        }
        if (!cchLeft)
        {
            pDest--;
            hr = HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER);
        }
        *pDest = L'\0';
    }
    if (FAILED(hr))
        MilTrace(hr, 0x15C4);
    return hr;
}

// 0x7FF72FA238C CWindowData::ForceDisconnectClientNode
void CWindowData::ForceDisconnectClientNode()
{
    if (m_pTopLevel)
        m_pTopLevel->ForceDisconnectClientArea();
    if (m_hClientNode)
    {
        MilResource_ReleaseOnChannel(CDesktopManager::s_pDesktopManagerInstance->m_pChannel, m_hClientNode, nullptr);
        m_hClientNode = 0;
    }
}

// 0x7FF72FA6F0C CWindowData::EstablishPixelAlignedScale
// The scale is the desktop DPI scale (1.0 for DPI-aware windows). The aligned scale snaps the client area to whole
// pixels when that changes neither dimension nor the aspect ratio by more than 2%; otherwise it is the plain
// scale. Hex-Rays loses the PixelAligningFactor results and the 2% tests; this follows the asm
// (0x7FF72FCF91E..0x7FF72FCFA58).
void CWindowData::EstablishPixelAlignedScale(bool *pfChanged)
{
    const double c_maxAlignmentError = 0.02;   // 0x7FF72FE49A8
    double sx = 1.0;
    double sy = 1.0;
    bool fChanged = false;
    if (m_dpi.scale != 0.0)     // PORT10: win32k says the window's own (docs/dpi-plan.md)
    {
        sx = m_dpi.scale;
        sy = m_dpi.scale;
    }
    else if (!(m_flags0 & WD0_DPIAWARE))
    {
        sx = CDesktopManager::s_pDesktopManagerInstance->m_dpiScaleX;
        sy = CDesktopManager::s_pDesktopManagerInstance->m_dpiScaleY;
    }

    if (ScaleDiffers(m_scaleX, (float)sx) || ScaleDiffers(m_scaleY, (float)sy))
    {
        m_scaleX = (float)sx;
        m_scaleY = (float)sy;
        fChanged = true;
    }

    if (sx == 1.0 && sy == 1.0)
    {
        if (m_scaleXAligned != 1.0f || m_scaleYAligned != 1.0f)
        {
            m_scaleYAligned = 1.0f;
            m_scaleXAligned = 1.0f;
            fChanged = true;
        }
    }
    else
    {
        int cx = m_rcWindow.right - m_rcWindow.left;
        if (cx < 0)
            cx = 0;
        cx = cx - m_margClientRaw.cxRightWidth - m_margClientRaw.cxLeftWidth;
        int cy = m_rcWindow.bottom - m_rcWindow.top;
        if (cy < 0)
            cy = 0;
        cy = cy - m_margClientRaw.cyBottomHeight - m_margClientRaw.cyTopHeight;
        if (cy && cx)
        {
            double wholeX, fractionX, wholeY, fractionY;
            double alignedX = PixelAligningFactor(sx, cx, &wholeX, &fractionX);
            double alignedY = PixelAligningFactor(sy, cy, &wholeY, &fractionY);
            if (fractionX <= c_maxAlignmentError && fractionY <= c_maxAlignmentError)
            {
                double aspect = (double)cx / (double)cy;
                double aspectError = fabs((aspect - wholeX / wholeY) / aspect);
                if (aspectError <= c_maxAlignmentError)
                {
                    sx = alignedX;
                    sy = alignedY;
                }
            }
            if (ScaleDiffers(m_scaleXAligned, (float)sx) || ScaleDiffers(m_scaleYAligned, (float)sy))
            {
                m_scaleXAligned = (float)sx;
                m_scaleYAligned = (float)sy;
                fChanged = true;
            }
        }
    }
    *pfChanged = fChanged;
}

// 0x7FF72FB02E0 CWindowData::OnWindowSizeUpdated
// Thumbnails shown in this window are re-laid out (CThumbnailVisual dirty bit 0x4000).
HRESULT CWindowData::OnWindowSizeUpdated()
{
    HRESULT hr = m_pTopLevel->OnWindowSizeUpdated();
    if (FAILED(hr))
    {
        MilTrace(hr, 0x126F);
        return hr;
    }
    if (m_pIconic)
    {
        hr = m_pIconic->OnWindowSizeUpdated();
        if (FAILED(hr))
        {
            MilTrace(hr, 0x1274);
            return hr;
        }
    }
    NotifySWROfMarginOrSizeChange(true, true);
    for (UINT i = 0; i < m_thumbsOut.GetCount(); i++)
    {
        CThumbnailVisual *pVisual = m_thumbsOut[i]->m_pVisual;
        if (pVisual)
            pVisual->SetDirtyFlags(0x4000);
    }
    return hr;
}

// 0x7FF72FB0350 CWindowData::NotifySWROfMarginOrSizeChange
HRESULT CWindowData::NotifySWROfMarginOrSizeChange(bool fLive, bool fIconic)
{
    for (UINT i = 0; i < m_swrs.GetCount(); i++)
    {
        CSecondaryWindowRepresentation *pSWR = m_swrs[i];
        if (pSWR->GetSourceWindowData() != this)
            continue;
        WindowRepresentationType type = pSWR->GetRepresentationType();
        if ((fLive && type == WindowRepresentationLive) || (fIconic && type == WindowRepresentationIconic))
            pSWR->OnMarginsOrSizeUpdated();
    }
    return S_OK;
}

// 0x7FF72FA1A00 CWindowData::OnWindowStyleUpdated
void CWindowData::OnWindowStyleUpdated()
{
    if (m_pTopLevel)
        m_pTopLevel->OnWindowStyleUpdated();
    if (m_pIconic)
        m_pIconic->OnWindowStyleUpdated(true);
}

// 0x7FF72FA3154 CWindowData::OnColorizationUpdated
void CWindowData::OnColorizationUpdated()
{
    if (m_pTopLevel)
        m_pTopLevel->OnColorizationUpdated();
    if (m_pIconic)
        m_pIconic->OnColorizationUpdated(true);
}

// 0x7FF72FA3254 CWindowData::OnVisibilityUpdated
HRESULT CWindowData::OnVisibilityUpdated()
{
    CheckOwnedWindowEligibility();
    HRESULT hr = NotifyRepresentationChanged();
    if (FAILED(hr))
    {
        MilTrace(hr, 0x1295);
        return hr;
    }
    if (m_pOwner)
    {
        hr = m_pOwner->NotifyRepresentationChanged();
        if (FAILED(hr))
            MilTrace(hr, 0x1298);
    }
    return hr;
}

// 0x7FF72FDB228 CWindowData::SetInFlip3D
void CWindowData::SetInFlip3D(bool fInFlip3D)
{
    m_flags1 = (BYTE)((m_flags1 & ~WD1_IN_FLIP3D) | (fInFlip3D ? WD1_IN_FLIP3D : 0));
    if (m_pTopLevel)
        m_pTopLevel->OnWindowStyleUpdated();
    if (m_pIconic)
        m_pIconic->OnWindowStyleUpdated(true);
}

// 0x7FF72FC4690 CWindowData::GetOffsetToOwner
POINT CWindowData::GetOffsetToOwner()
{
    POINT pt = { 0, 0 };
    if (m_pOwner)
    {
        pt.x = m_rcVisual.left - m_pOwner->m_rcVisual.left;
        pt.y = m_rcVisual.top - m_pOwner->m_rcVisual.top;
    }
    return pt;
}

// 0x7FF72FC17C0 CWindowData::GetMDIOwner
CWindowData *CWindowData::GetMDIOwner()
{
    HWND hwndOwner = GetWindowMDIOwner(m_hwnd);
    if (!hwndOwner)
        return nullptr;
    return CDesktopManager::s_pDesktopManagerInstance->m_pWindowList->FindWindowDataByHwnd(hwndOwner);
}

// 0x7FF72FC1800 CWindowData::GetWindowRestoreRect
// A minimized window's restore rectangle: the work area when it restores to maximized, else its normal
// position, or the snapshot's rectangle when that is on the same monitor.
HRESULT CWindowData::GetWindowRestoreRect(RECT *prc, bool fUseSnapshotMonitor)
{
    if (!(m_dwStyle & WS_MINIMIZE))
    {
        *prc = m_rcVisual;
        return S_OK;
    }

    WINDOWPLACEMENT wp;
    wp.length = sizeof(wp);
    SetLastError(0);
    if (!GetWindowPlacement(m_hwnd, &wp))
    {
        HRESULT hr = HrFromLastError();
        MilTrace(hr, 5602);
        return hr;
    }
    SetLastError(0);
    HMONITOR hMonitor = MonitorFromRect(&wp.rcNormalPosition, MONITOR_DEFAULTTONEAREST);
    if (!hMonitor)
    {
        HRESULT hr = HrFromLastError();
        MilTrace(hr, 5603);
        return hr;
    }

    if (wp.flags & WPF_RESTORETOMAXIMIZED)
    {
        MONITORINFO mi;
        mi.cbSize = sizeof(mi);
        SetLastError(0);
        if (!GetMonitorInfoW(hMonitor, &mi))
        {
            HRESULT hr = HrFromLastError();
            MilTrace(hr, 5609);
            return hr;
        }
        *prc = mi.rcWork;
        return S_OK;
    }

    *prc = wp.rcNormalPosition;
    if (fUseSnapshotMonitor && m_pSnapshot)
    {
        const RECT &rcSnapshot = m_pSnapshot->m_pData->m_rcVisual;
        HMONITOR hSnapshotMonitor = MonitorFromRect(&rcSnapshot, MONITOR_DEFAULTTONULL);
        if (hSnapshotMonitor && hSnapshotMonitor == hMonitor)
            *prc = rcSnapshot;
    }
    return S_OK;
}

// 0x7FF72FA21C0 CWindowData::ClearSnapshot
// Owned windows that are not minimized lose theirs too. fUnused only feeds a redundant test in the binary.
void CWindowData::ClearSnapshot(bool fNotify, bool fUnused)
{
    UNREFERENCED_PARAMETER(fUnused);
    if (!m_pSnapshot)
        return;

    ReleaseInterface(m_pSnapshot);
    for (UINT i = 0; i < m_ownedWindows.GetCount(); i++)
    {
        CWindowData *pOwned = m_ownedWindows[i];
        if (!pOwned->IsMinimized())
            pOwned->ClearSnapshot(fNotify, false);
    }
    if (fNotify)
        NotifyRepresentationChanged();
}

// 0x7FF72FB4218 CWindowData::SnapshotWindow
// Snapshots this window (or, when it has no representation, its first live owned window), then the live
// owned windows. Ghosted (hung) windows keep what they have.
HRESULT CWindowData::SnapshotWindow()
{
    HRESULT hr = S_OK;
    if (m_flags0 & WD0_GHOST)
        return hr;

    ClearSnapshot(false, false);
    CWindowData *pSource = nullptr;
    WindowRepresentationType type = GetIdealWindowRepresentationType();
    if (type == WindowRepresentationLive)
    {
        pSource = this;
    }
    else if (type == WindowRepresentationNone)
    {
        for (UINT i = 0; i < m_ownedWindows.GetCount(); i++)
        {
            if (m_ownedWindows[i]->GetIdealWindowRepresentationType() == WindowRepresentationLive)
            {
                pSource = m_ownedWindows[i];
                break;
            }
        }
    }
    if (pSource)
    {
        hr = CWindowSnapshot::Create(pSource->m_pTopLevel, &m_pSnapshot);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x1582);
            return hr;
        }
    }

    NotifyRepresentationChanged();
    for (UINT i = 0; i < m_ownedWindows.GetCount(); i++)
    {
        CWindowData *pOwned = m_ownedWindows[i];
        if (pOwned->GetIdealWindowRepresentationType() == WindowRepresentationLive)
        {
            hr = pOwned->SnapshotWindow();
            if (FAILED(hr))
            {
                MilTrace(hr, 0x1590);
                break;
            }
        }
    }
    return hr;
}

// 0x7FF72FABA44 CWindowData::GetIdealWindowRepresentationType
WindowRepresentationType CWindowData::GetIdealWindowRepresentationType() const
{
    if (m_pSnapshot)
        return WindowRepresentationSnapshot;
    return HasNonTrivialRepresentation() ? WindowRepresentationLive : WindowRepresentationNone;
}

// 0x7FF72FABA78 CWindowData::HasNonTrivialRepresentation
// A visible (or already destroyed) window with content; a minimized one only when it is bigger than the
// minimized-window size.
bool CWindowData::HasNonTrivialRepresentation() const
{
    if (m_pSnapshot)
        return true;
    if (!m_pTopLevel || !(IsVisible() || !m_pWindow) || !(m_pGdiSurface || (m_flags1 & WD1_DXCONTENT)))
        return false;
    if (!IsMinimized())
        return true;

    int cx = m_rcWindow.right - m_rcWindow.left;
    int cxMinimized = GetSystemMetrics(SM_CXMINIMIZED);
    if (cx < 0)
        cx = 0;
    if (cx > cxMinimized)
        return true;
    int cy = m_rcWindow.bottom - m_rcWindow.top;
    int cyMinimized = GetSystemMetrics(SM_CYMINIMIZED);
    if (cy < 0)
        cy = 0;
    return cy > cyMinimized;
}

// 0x7FF72FAD474 CWindowData::GetIdealWindowRepresentation
// With fForceLive the result is a live or snapshot representation of this window.
void CWindowData::GetIdealWindowRepresentation(bool fForceLive, CWindowRepresentation *pRepresentation)
{
    pRepresentation->m_type = WindowRepresentationNone;
    pRepresentation->m_pWindowData = this;
    if ((m_flags1 & WD1_FORCE_ICONIC) && !fForceLive)
        pRepresentation->m_type = WindowRepresentationIconic;
    if (!pRepresentation->m_type)
        pRepresentation->m_type = GetIdealWindowRepresentationType();
    if (!pRepresentation->m_type)
    {
        if (!fForceLive)
        {
            for (UINT i = 0; i < m_ownedWindows.GetCount(); i++)
            {
                CWindowData *pOwned = m_ownedWindows[i];
                pRepresentation->m_type = pOwned->GetIdealWindowRepresentationType();
                if (pRepresentation->m_type)
                {
                    pRepresentation->m_pWindowData = pOwned;
                    break;
                }
            }
        }
        if (!pRepresentation->m_type)
            pRepresentation->m_type = WindowRepresentationIconic;
    }
    if (fForceLive && pRepresentation->m_type == WindowRepresentationIconic)
        pRepresentation->m_type = WindowRepresentationLive;
}

// 0x7FF72FAD62C CWindowData::GetRepresentationWindowData
CWindowData *CWindowData::GetRepresentationWindowData(WindowRepresentationType type)
{
    switch (type)
    {
    case WindowRepresentationLive:
        return this;
    case WindowRepresentationSnapshot:
        return m_pSnapshot->m_pData;
    case WindowRepresentationIconic:
        return m_pIconic->m_pIconicData;
    default:
        return nullptr;
    }
}

void FreeWindowData(CWindowData *pWindowData)
{
    if (pWindowData->m_pszTitle != pWindowData->m_szTitleInline)
        WPF::g_pProcessHeap->Free(pWindowData->m_pszTitle);
    pWindowData->~CWindowData();
    WPF::g_pProcessHeap->Free(pWindowData);
}

// 0x7FF72FAD61C CWindowRepresentation::GetRepresentationWindowData
CWindowData *CWindowRepresentation::GetRepresentationWindowData() const
{
    return m_pWindowData->GetRepresentationWindowData(m_type);
}

// Appends to m_swrs (the inlined DynArray add with its overflow check, lines 0xB0/0xBB).
static HRESULT AddSWR(DynArray<CSecondaryWindowRepresentation *> &swrs, CSecondaryWindowRepresentation *pSWR)
{
    if (swrs.GetCount() + 1 < swrs.GetCount())
    {
        MilTrace(HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW), 0xB0);
        return HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
    }
    HRESULT hr = swrs.Add(pSWR);
    if (FAILED(hr))
        MilTrace(hr, 0xBB);
    return hr;
}

// 0x7FF72FAD9A8 CWindowData::AddSecondaryWindowRepresentationToPrimary
HRESULT CWindowData::AddSecondaryWindowRepresentationToPrimary(CSecondaryWindowRepresentation *pSWR)
{
    return AddSWR(m_swrs, pSWR);
}

// 0x7FF72FADB4C CWindowData::AddSecondaryWindowRepresentation
// A live representation makes this window track its owned windows (the first one) or tells the new SWR about
// the eligible ones; an iconic one creates or references the iconic representation.
HRESULT CWindowData::AddSecondaryWindowRepresentation(CSecondaryWindowRepresentation *pSWR,
                                                      WindowRepresentationType type, bool fAddToList)
{
    HRESULT hr = S_OK;
    if (fAddToList)
    {
        hr = AddSWR(m_swrs, pSWR);
        if (FAILED(hr))
        {
            MilTrace(hr, 4822);
            return hr;
        }
    }

    switch (type)
    {
    case WindowRepresentationLive:
        if (++m_cPrimaryRefs == 1)
        {
            TrackOwnedWindows(true);
            return hr;
        }
        for (UINT i = 0; i < m_ownedWindows.GetCount(); i++)
        {
            CWindowData *pOwned = m_ownedWindows[i];
            if (pOwned->m_flags2 & WD2_IN_OWNER_SWR)
            {
                hr = pSWR->OnEligibleOwnedWindowAddedOrRemoved(pOwned, true);
                if (FAILED(hr))
                {
                    MilTrace(hr, 4842);
                    return hr;
                }
            }
        }
        return hr;

    case WindowRepresentationSnapshot:
        return hr;

    case WindowRepresentationIconic:
        if (m_pIconic)
        {
            m_pIconic->AddRef();
            return hr;
        }
        hr = CWindowIconic::Create(this, &m_pIconic, false);
        if (FAILED(hr))
            MilTrace(hr, 4851);
        return hr;

    default:
        hr = E_UNEXPECTED;
        MilTrace(hr, 4864);
        return hr;
    }
}

// 0x7FF72FACF0C CWindowData::RemoveSecondaryWindowRepresentation
void CWindowData::RemoveSecondaryWindowRepresentation(CSecondaryWindowRepresentation *pSWR,
                                                      WindowRepresentationType type, bool fRemoveFromList)
{
    if (fRemoveFromList)
        m_swrs.Remove(pSWR);

    if (type == WindowRepresentationLive)
    {
        --m_cPrimaryRefs;
        for (UINT i = m_ownedWindows.GetCount(); i > 0; i--)
        {
            CWindowData *pOwned = m_ownedWindows[i - 1];
            if (pOwned->m_flags2 & WD2_IN_OWNER_SWR)
                pSWR->OnEligibleOwnedWindowAddedOrRemoved(pOwned, false);
        }
        if (!m_cPrimaryRefs)
            TrackOwnedWindows(false);
    }
    else if (type == WindowRepresentationIconic)
    {
        if (!m_pIconic->Release())
        {
            CDesktopManager::s_pDesktopManagerInstance->m_pIconicRegistry->IconicRepresentationDestroyed(this);
            m_pIconic = nullptr;
        }
    }
}

// 0x7FF72FACED0 CWindowData::RemoveSecondaryWindowRepresentation
// An SWR attached here but showing another window is also dropped from this list.
void CWindowData::RemoveSecondaryWindowRepresentation(CSecondaryWindowRepresentation *pSWR)
{
    CWindowRepresentation rep = pSWR->m_rep;
    if (rep.m_pWindowData != this)
        m_swrs.Remove(pSWR);
    // BUG FIX (udwm.md §16.16): an SWR whose Initialize failed before its first OnRepresentationUpdated has no
    // representation yet; the original dereferences the NULL record here.
    if (rep.m_pWindowData)
        rep.m_pWindowData->RemoveSecondaryWindowRepresentation(pSWR, rep.m_type, true);
}

// 0x7FF72FADAC4 CWindowData::ChangeSecondaryWindowRepresentation
// pOldRepresentation is where the SWR was; its current m_rep is where it goes. The list on this (the primary)
// record is left alone.
HRESULT CWindowData::ChangeSecondaryWindowRepresentation(CSecondaryWindowRepresentation *pSWR,
                                                         CWindowRepresentation *pOldRepresentation)
{
    CWindowRepresentation rep = pSWR->m_rep;
    CWindowData *pOld = pOldRepresentation->m_pWindowData;
    bool fMoved = pOld != rep.m_pWindowData;
    if (pOld)
        pOld->RemoveSecondaryWindowRepresentation(pSWR, pOldRepresentation->m_type,
                                                  pOld != rep.m_pWindowData && pOld != this);

    HRESULT hr = rep.m_pWindowData->AddSecondaryWindowRepresentation(pSWR, rep.m_type,
                                                                     fMoved && rep.m_pWindowData != this);
    if (FAILED(hr))
        MilTrace(hr, 0x1387);
    return hr;
}

// Opcode 26 on an image brush: the layered window's source modifications (colour key).
struct MILCMD_BRUSH_SOURCEMODIFICATIONS
{
    UINT Type;
    HMIL_RESOURCE Handle;
    UINT Flags;             // MilSourceModification
    COLORREF ColorKey;      // RGB, valid with MilSourceModification::ColorKey
    DWORD ColorKeyArgb;     // the same with an opaque alpha
};
static_assert(sizeof(MILCMD_BRUSH_SOURCEMODIFICATIONS) == 0x14, "MILCMD_BRUSH_SOURCEMODIFICATIONS");
const UINT MilCmdBrushSourceModifications = 26;

// 0x7FF72FAF010 CWindowData::CreateOrUpdateGDIClientAreaBrush
// An image brush over the GDI surface's client area (or the whole monitor for the desktop window), stretched
// to fill. The viewbox is inset by 0.6 px on each edge so bilinear filtering does not pull in the frame. Without
// a GDI surface *ppBrush is released and set to NULL.
HRESULT CWindowData::CreateOrUpdateGDIClientAreaBrush(const CResource *pOpacity, CResource **ppBrush)
{
    HRESULT hr = S_OK;
    CResource *pBrush = nullptr;
    if (m_pGdiSurface)
    {
        MILCMD_IMAGEBRUSH cmd;
        memset(&cmd, 0, sizeof(cmd));
        cmd.Type = MilCmdImageBrush;
        cmd.Opacity = 1.0;
        cmd.Viewport.Width = 1.0;
        cmd.Viewport.Height = 1.0;
        cmd.hOpacityAnimations = GetHandle(pOpacity);
        cmd.ViewportUnits = BrushMappingModeRelativeToBoundingBox;

        RECT rc;
        if (!(m_flags0 & WD0_GHOST) && CDesktopManager::AdjustDesktopWindowSize(m_hwnd, &rc))
        {
            int dy = -GetSystemMetrics(SM_YVIRTUALSCREEN);
            OffsetRect(&rc, -GetSystemMetrics(SM_XVIRTUALSCREEN), dy);
        }
        else
        {
            int cx = m_rcWindow.right - m_rcWindow.left;
            if (cx < 0)
                cx = 0;
            int cy = m_rcWindow.bottom - m_rcWindow.top;
            if (cy < 0)
                cy = 0;
            int x = 0, y = 0;
            int right, bottom;
            if (m_flags3 & WD3_DEVICE_BITMAP)
            {
                x = m_margClientRaw.cxLeftWidth;
                y = m_margClientRaw.cyTopHeight;
                right = cx - m_margClientRaw.cxRightWidth;
                bottom = cy - m_margClientRaw.cyBottomHeight;
            }
            else
            {
                right = cx - m_margClientRaw.cxRightWidth - m_margClientRaw.cxLeftWidth;
                bottom = cy - m_margClientRaw.cyBottomHeight - m_margClientRaw.cyTopHeight;
            }
            rc.left = m_margGlassScaled[0] + x;
            rc.right = right - m_margGlassScaled[1];
            rc.top = m_margGlassScaled[2] + y;
            rc.bottom = bottom - m_margGlassScaled[3];
        }

        int cx = rc.right - rc.left;
        if (cx < 0)
            cx = 0;
        int cy = rc.bottom - rc.top;
        if (cy < 0)
            cy = 0;
        float width = (float)cx - 1.2f;
        float height = (float)cy - 1.2f;
        cmd.Viewbox.X = (float)rc.left + 0.6f;
        cmd.Viewbox.Y = (float)rc.top + 0.6f;
        cmd.Viewbox.Width = width <= 0.0f ? 0.0f : width;
        cmd.Viewbox.Height = height <= 0.0f ? 0.0f : height;
        cmd.Stretch = 1;        // fill
        cmd.AlignmentX = 1;     // center
        cmd.AlignmentY = 1;
        cmd.hImageSource = m_pGdiSurface->GetHandle();

        pBrush = *ppBrush;
        if (pBrush)
        {
            pBrush->AddRef();
        }
        else
        {
            hr = CResource::Create(TYPE_IMAGEBRUSH, CDesktopManager::s_pDesktopManagerInstance->m_pChannel, &pBrush);
            if (FAILED(hr))
            {
                MilTrace(hr, 0x1219);
                goto Cleanup;
            }
        }

        hr = pBrush->Send(&cmd, sizeof(cmd));
        if (FAILED(hr))
        {
            MilTrace(hr, 0x121C);
            goto Cleanup;
        }

        MILCMD_BRUSH_SOURCEMODIFICATIONS cmdSource = { MilCmdBrushSourceModifications, 0, (UINT)m_sourceModifications,
                                                       0, 0 };
        if (m_sourceModifications & MilSourceModification::ColorKey)
        {
            cmdSource.ColorKey = m_crColorKey & 0xFFFFFF;
            cmdSource.ColorKeyArgb = m_crColorKey | 0xFF000000;
        }
        hr = pBrush->Send(&cmdSource, sizeof(cmdSource));
        if (FAILED(hr))
        {
            MilTrace(hr, 0x1232);
            goto Cleanup;
        }
    }

    ReplaceInterface(*ppBrush, pBrush);

Cleanup:
    ReleaseInterface(pBrush);
    return hr;
}

// 0x7FF72FA1368 CWindowData::CheckOwnedWindowEligibility
// An owned window is part of its owner's live SWRs while the owner tracks its owned windows and it qualifies.
void CWindowData::CheckOwnedWindowEligibility()
{
    bool fEligible = m_pOwner && (m_pOwner->m_flags2 & WD2_TRACKS_OWNED) && ShouldBeIncludedInOwnerSWR();
    bool fIncluded = (m_flags2 & WD2_IN_OWNER_SWR) != 0;
    if (fIncluded != fEligible)
        UpdateOwnerLists(!fIncluded);
}

// 0x7FF72FA26BC CWindowData::CheckOwnedWindowEligibilityForOwner
void CWindowData::CheckOwnedWindowEligibilityForOwner()
{
    CheckOwnedWindowEligibility();
    for (UINT i = 0; i < m_ownedWindows.GetCount(); i++)
        m_ownedWindows[i]->CheckOwnedWindowEligibility();
}

// 0x7FF72FAB74C CWindowData::TrackOwnedWindows
void CWindowData::TrackOwnedWindows(bool fTrack)
{
    if (fTrack == ((m_flags2 & WD2_TRACKS_OWNED) != 0))
        return;

    m_flags2 ^= WD2_TRACKS_OWNED;
    if (fTrack)
    {
        CheckOwnedWindowEligibilityForOwner();
    }
    else
    {
        for (UINT i = 0; i < m_ownedWindows.GetCount(); i++)
            m_ownedWindows[i]->m_flags2 &= ~WD2_IN_OWNER_SWR;
    }
}

// 0x7FF72FAB7AC CWindowData::ShouldBeIncludedInOwnerSWR
// Visible, captionless, not a tool window, redirected, and inside its owner.
bool CWindowData::ShouldBeIncludedInOwnerSWR() const
{
    if (!IsVisible())
        return false;
    if ((m_dwStyle & WS_CAPTION) == WS_CAPTION)
        return false;
    if (m_dwExStyle & WS_EX_TOOLWINDOW)
        return false;
    if (!m_hSprite)
        return false;
    return m_pOwner && ContainsRect(m_pOwner->m_rcVisual, m_rcVisual);
}

// 0x7FF72FA23BC CWindowData::UpdateOwnerLists
// Tells the owner's live SWRs. Only called with an owner (docs/CWindowData.md, open question 4).
void CWindowData::UpdateOwnerLists(bool fIncluded)
{
    m_flags2 = (BYTE)((m_flags2 & ~WD2_IN_OWNER_SWR) | (fIncluded ? WD2_IN_OWNER_SWR : 0));
    CWindowData *pOwner = m_pOwner;
    for (UINT i = 0; i < pOwner->m_swrs.GetCount(); i++)
    {
        CSecondaryWindowRepresentation *pSWR = pOwner->m_swrs[i];
        if (pSWR->GetSourceWindowData() == pOwner && pSWR->GetRepresentationType() == WindowRepresentationLive)
            pSWR->OnEligibleOwnedWindowAddedOrRemoved(this, fIncluded);
    }
}

// 0x7FF72FA2680 CWindowData::NotifyRepresentationChanged
// Iterates over a copy: the SWRs may move between records while they update.
HRESULT CWindowData::NotifyRepresentationChanged()
{
    HRESULT hr = S_OK;
    if (!m_swrs.GetCount())
        return hr;

    DynArray<CSecondaryWindowRepresentation *> copy;
    copy.AddMultipleAndSet(sizeof(CSecondaryWindowRepresentation *), m_swrs.GetCount(), m_swrs.GetData());
    for (UINT i = 0; i < copy.GetCount(); i++)
    {
        hr = copy[i]->OnRepresentationUpdated();
        if (FAILED(hr))
        {
            MilTrace(hr, 0x14A8);
            break;
        }
    }
    return hr;
}

// PORT10: not in the original. 10240's CWindowData::IsImmersiveWindow (udwm 0x180017EE0) also counts the windows of
// the immersive bands, which the stream does not carry. The ExStyle2 bit comes with OpenDWM's ChildCreate (dwmredir); on
// Windows 7 it means nothing.
bool CWindowData::IsImmersiveWindow() const
{
    return !Platform::IsWin7() && m_pWindow && (m_pWindow->GetExStyle2() & c_dwExStyle2Immersive) != 0;
}

// 0x7FF72FABAE4 CWindowData::IsSimpleClientArea
// The client area can be drawn as a plain brush: no DX or protected content, no thumbnails in it, no clip
// (except for the shell window), and a cross-thread channel.
bool CWindowData::IsSimpleClientArea()
{
    if (m_flags1 & WD1_DXCONTENT)
        return false;
    if ((m_flags4 & WD4_PROTECTED_CONTENT) || m_thumbsOut.GetCount()
        || (m_pClipResource && m_hwnd != CDesktopManager::s_pDesktopManagerInstance->m_pWindowList->m_hwndShell))
        return false;
    return CDesktopManager::s_pDesktopManagerInstance->m_marshalType == MilMarshalType::CrossThread;
}
