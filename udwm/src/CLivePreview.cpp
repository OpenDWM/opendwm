#include "CLivePreview.h"
#include "CBitmapSource.h"
#include "CCachedVisualImageBrushResource.h"
#include "CDesktopManager.h"
#include "CDrawGeometryInstruction.h"
#include "CLivePreviewTimeline.h"
#include "CResource.h"
#include "CTopLevelWindow.h"
#include "CTopLevelWindow3D.h"
#include "CWindowData.h"
#include "CWindowIconic.h"
#include "CWindowList.h"
#include "Globals.h"
#include "ResourceHelper.h"
#include "UdwmEtw.h"

// 0x7FF72FE2888 CLivePreview::ms_opacityGlassSheet
const float CLivePreview::ms_opacityGlassSheet = 1.0f;
// 0x7FF72FE434C CLivePreview::ms_animationDuration_NormalToGlass
const float CLivePreview::ms_animationDuration_NormalToGlass = 0.2f;
// 0x7FF72FE4350 CLivePreview::ms_animationDuration_InspectorWindow_NormalToGlass
const float CLivePreview::ms_animationDuration_InspectorWindow_NormalToGlass = 0.15f;

// Limits on the windows that get clones.
const UINT c_cMaxPeekWindows = 30;
const UINT c_cMaxPeekClones = 10;

// 0x7FF72FE4560: windows that never get clones (menus, drop shadows, tooltips).
static const WCHAR *const c_rgpszExcludedClasses[3] = { L"#32768", L"SysShadow", L"tooltips_class32" };

const DWORD LIVEPREVIEW_DIRTY_TICK = 0x2000;

#ifdef UDWM_PEEK_TRACE
#include <stdio.h>
#include <stdarg.h>
static void PeekTrace(const char *pszFormat, ...)
{
    FILE *f = fopen("C:\\udwm_test\\peek_trace.log", "a");
    if (!f)
        return;
    va_list args;
    va_start(args, pszFormat);
    vfprintf(f, pszFormat, args);
    va_end(args);
    fclose(f);
}
#endif

// NotifyWinEvent events for the peek's start and end (no SDK names; the values follow EVENT_SYSTEM_DESKTOPSWITCH).
const DWORD c_eventPeekStart = 0x21;
const DWORD c_eventPeekEnd = 0x22;


// ---- Statics, creation, teardown -----------------------------------------------------------------------

// 0x7FF72FC097C CLivePreview::GetAnimationDuration
// Without window animations every fade is 1 ms.
float CLivePreview::GetAnimationDuration(LivePreviewAnimationDuration::Enum duration)
{
    if (!Desk()->m_bMinAnimateEnabled)
        return 0.001f;
    switch (duration)
    {
    case LivePreviewAnimationDuration::NormalToGlass:
    case LivePreviewAnimationDuration::GlassToNormal:
        return ms_animationDuration_NormalToGlass;
    case LivePreviewAnimationDuration::InspectorWindow_NormalToGlass:
    case LivePreviewAnimationDuration::InspectorWindow_GlassToNormal:
        return ms_animationDuration_InspectorWindow_NormalToGlass;
    default:
        return 0.001f;
    }
}

// 0x7FF72FB66C4 CLivePreview::CLivePreview
CLivePreview::CLivePreview()
    : m_idStopRoundTrip((UINT)-1), m_idFirstFrameRoundTrip((UINT)-1)
{
}

// 0x7FF72FC0524 CLivePreview::~CLivePreview
CLivePreview::~CLivePreview()
{
    _ClearAnimationOpaqueVisuals();
    ReleaseInterface(m_pEnvironmentBrush);
    ReleaseInterface(m_pEnvironmentViewport);
    ReleaseInterface(m_pOpacityA);
    ReleaseInterface(m_pOpacityB);
    ReleaseInterface(m_pCloneContainerA);
    ReleaseInterface(m_pCloneContainerB);
    ReleaseInterface(m_pTimeline);
    _ReleasePerMonitorResources();
}

// 0x7FF72FB8A10 CLivePreview::Initialize
HRESULT CLivePreview::Initialize(MIL_CHANNEL__ *const pChannel)
{
    HRESULT hr = CVisual::Initialize(pChannel);
    if (FAILED(hr))
    {
        MilTrace(hr, 117);
        return hr;
    }
    m_pTimeline = HeapNew<CLivePreviewTimeline>();
    if (!m_pTimeline)
    {
        hr = E_OUTOFMEMORY;
        MilTrace(hr, 0x78);
        return hr;
    }
    hr = _EnsureResources();
    if (FAILED(hr))
    {
        MilTrace(hr, 122);
        return hr;
    }
    DisableZBuffer();
    return hr;
}

// 0x7FF72FB6754 CLivePreview::_EnsureResources
HRESULT CLivePreview::_EnsureResources()
{
    MIL_CHANNEL__ *pChannel = m_pVisualRes->GetChannel();
    HRESULT hr = CResource::Create(TYPE_DOUBLERESOURCE, pChannel, &m_pOpacityA);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x4AD);
        return hr;
    }
    hr = CResource::Create(TYPE_DOUBLERESOURCE, pChannel, &m_pOpacityB);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x4AE);
        return hr;
    }
    hr = CVisual::Create(pChannel, &m_pCloneContainerA);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x4B0);
        return hr;
    }
    hr = CVisual::Create(pChannel, &m_pCloneContainerB);
    if (FAILED(hr))
        MilTrace(hr, 0x4B1);
    return hr;
}

// 0x7FF72FBFC60 CLivePreview::_ReleasePerMonitorResources
void CLivePreview::_ReleasePerMonitorResources()
{
    for (UINT i = 0; i < m_monitors.GetCount(); i++)
    {
        LivePreviewResource &resource = m_monitors[i];
        ReleaseInterface(resource.pGeometryA);
        ReleaseInterface(resource.pImageA);
        ReleaseInterface(resource.pBrushA);
        ReleaseInterface(resource.pGeometryB);
        ReleaseInterface(resource.pImageB);
        ReleaseInterface(resource.pBrushB);
        ReleaseInterface(resource.pRegionGeometry);
    }
    m_monitors.Reset();
}

// 0x7FF72FBFCAC CLivePreview::_ClearAnimationOpaqueVisuals
// Takes the peeked windows' visuals out of the scene.
HRESULT CLivePreview::_ClearAnimationOpaqueVisuals()
{
    for (int i = (int)m_opaqueWindows.GetCount() - 1; i >= 0; i--)
    {
        LivePreviewOpaqueWindow &window = m_opaqueWindows[i];
        window.pVisual->StopLivePreviewAnimation();
        HRESULT hr = Desk()->m_pSceneRootVisual->RemoveChild(window.pVisual);
        if (FAILED(hr))
        {
            MilTrace(hr, 0xD4);
            return hr;
        }
        ReleaseInterface(window.pIconic);
    }
    m_opaqueWindows.Reset();
    return S_OK;
}

// 0x7FF72FC1BD0 CLivePreview::_ClearAnimatedVisuals
// Forgets the collected windows and their clones.
void CLivePreview::_ClearAnimatedVisuals()
{
    for (int i = (int)m_windows.GetCount() - 1; i >= 0; i--)
    {
        LivePreviewWindow &window = m_windows[i];
        ReleaseInterface(window.pCloneA);
        ReleaseInterface(window.pCloneB);
        if (window.pWindowData->m_pTopLevel)
            window.pWindowData->m_pTopLevel->StopLivePreviewAnimation();
    }
    m_windows.Reset();
}

// ---- Entry points --------------------------------------------------------------------------------------

// 0x7FF72FB6220 CLivePreview::Activate
// Starts peeking at hwndPeek (fading every other window to glass), switches to another window while active, or
// fades back (fActivate false). hwndOwner names the window the peek visuals go under (the taskbar's).
HRESULT CLivePreview::Activate(bool fActivate, HWND hwndPeek, HWND hwndOwner, bool fFromTaskbar, UINT mode)
{
    HRESULT hr = S_OK;
    UINT line = 0;
    CWindowList *pList = Desk()->m_pWindowList;
    CWindowData *pWindowData = nullptr;
    if (fActivate)
    {
        pWindowData = pList->FindWindowDataByHwnd(hwndPeek);
        if (!pWindowData)
            pWindowData = pList->FindTabWindowData(hwndPeek);
        if (pWindowData && (pWindowData->m_flags4 & WD4_DISALLOW_PEEK))
            fActivate = false;
    }
    // A minimized window whose restored size is no bigger than its frame has nothing to show.
    if (fActivate && pWindowData && pWindowData->IsMinimized() && !pWindowData->m_pSnapshot
        && !pWindowData->GetMDIOwner())
    {
        WINDOWPLACEMENT wndpl = {};
        wndpl.length = sizeof(wndpl);
        SetLastError(0);
        if (!GetWindowPlacement(pWindowData->m_hwnd, &wndpl))
        {
            hr = HrFromLastError();
            MilTrace(hr, 663);
            goto Cleanup;
        }
        if (!(wndpl.flags & WPF_RESTORETOMAXIMIZED))
        {
            RECT rcFrame = {};
            AdjustWindowRectEx(&rcFrame, pWindowData->m_dwStyle, FALSE, pWindowData->m_dwExStyle);
            LONG cx = wndpl.rcNormalPosition.right - wndpl.rcNormalPosition.left;
            if (cx < 0)
                cx = 0;
            LONG cy = wndpl.rcNormalPosition.bottom - wndpl.rcNormalPosition.top;
            if (cy < 0)
                cy = 0;
            if (rcFrame.left + cx - rcFrame.right <= 0 || rcFrame.top + cy - rcFrame.bottom <= 0)
                fActivate = false;
        }
    }

    if (!fActivate)
    {
        if (!m_fActive)
            return hr;
        if (m_windows.GetCount())
        {
            EtwDescriptorEvent(UdwmLivePreviewAnimation_Start);
            NotifyWinEvent(c_eventPeekEnd, Desk()->m_hwndLivePreviewHook, 0, 0);
        }
        hr = CDesktopManager::EnableLivePreviewInputHooks(false, false);
        if (FAILED(hr))
        {
            line = 725;
        }
        else if (FAILED(hr = _FadeInToNormal()))
        {
            line = 727;
        }
        else
        {
            m_fActive = 0;
        }
    }
    else
    {
        if (pWindowData && (pWindowData->m_flags0 & WD0_SPRITE_DESTROY_PENDING))
            return hr;
        CWindowData *pOwnerData = pList->FindWindowDataByHwnd(hwndOwner);
        if (pOwnerData)
            m_pTargetTopLevel = pOwnerData->m_pTopLevel;
        if (!m_fActive)
        {
            if (!m_windows.GetCount() && FAILED(hr = _CollectWindows()))
            {
                line = 692;
                goto Trace;
            }
            if (FAILED(hr = CDesktopManager::EnableLivePreviewInputHooks(true, !fFromTaskbar)))
            {
                line = 695;
                goto Trace;
            }
            m_mode = mode;
            m_fActive = 1;
            if (FAILED(hr = _FadeOutToGlass(pWindowData)))
            {
                line = 700;
                goto Trace;
            }
            if (m_windows.GetCount())
            {
                EtwDescriptorEvent(UdwmLivePreviewAnimation_Start);
                NotifyWinEvent(c_eventPeekStart, Desk()->m_hwndLivePreviewHook, 0, 0);
            }
        }
        hr = _AnimateOpaqueVisuals(true, pWindowData);
        if (SUCCEEDED(hr))
            return hr;
        line = 710;
    }
Trace:
    if (line)
        MilTrace(hr, line);
Cleanup:
    if (FAILED(hr))
    {
        HRESULT hrClear;
        while (FAILED(hrClear = _ClearAnimationOpaqueVisuals()))
            MilTrace(hrClear, 0x2E0);
        _ClearAnimatedVisuals();
    }
    return hr;
}

// 0x7FF72FA6478 CLivePreview::OnWindowTitleChange
// A peeked window shows its new title.
void CLivePreview::OnWindowTitleChange(const CWindowData *pWindowData)
{
    for (UINT i = 0; i < m_opaqueWindows.GetCount(); i++)
    {
        if (m_opaqueWindows[i].pWindowData == pWindowData)
        {
            m_opaqueWindows[i].pVisual->UpdateTitle(pWindowData->m_pszTitle);
            return;
        }
    }
}

// 0x7FF72FAB960 CLivePreview::OnNotifyRoundTripReply
// The replies to the round trips ValidateVisual requests: the fade's end (the frame is on screen) and its first
// frame. Returns whether the reply was one of these.
bool CLivePreview::OnNotifyRoundTripReply(UINT counter)
{
    if (counter == m_idStopRoundTrip)
    {
        EtwDescriptorEvent(UdwmLivePreviewAnimation_Stop);
        m_idStopRoundTrip = (UINT)-1;
        return true;
    }
    if (counter == m_idFirstFrameRoundTrip)
    {
        if (!GetSystemMetrics(SM_REMOTECONTROL)
            && McGenEventEnabled(PerfTrack_UdwmLivePreviewAnimation_FirstFrameFinished_Info))
            Template_q(&PerfTrack_UdwmLivePreviewAnimation_FirstFrameFinished_Info, m_mode);
        m_idFirstFrameRoundTrip = (UINT)-1;
        return true;
    }
    return false;
}

// 0x7FF72FBC5D4 CLivePreview::OnAlphaChange
// The window's constant alpha also applies to its peek visual and its fading clone.
void CLivePreview::OnAlphaChange(const CWindowData *pWindowData, BYTE alpha)
{
    double opacity = (double)alpha / 255.0;
    for (UINT i = 0; i < m_opaqueWindows.GetCount(); i++)
    {
        if (m_opaqueWindows[i].pWindowData == pWindowData)
        {
            m_opaqueWindows[i].pVisual->SetOpacity(opacity);
            break;
        }
    }
    for (UINT i = 0; i < m_windows.GetCount(); i++)
    {
        if (m_windows[i].pWindowData == pWindowData)
        {
            if (m_windows[i].pCloneA)
                m_windows[i].pCloneA->SetOpacity(opacity);
            break;
        }
    }
}

// 0x7FF72FA2718 CLivePreview::OnWindowShowHide
// Keeps the peek in step with windows that appear or disappear while it is up (or fading back). A shown window
// gets its clones in front; *pfInPreview says whether the window is now in the peek.
HRESULT CLivePreview::OnWindowShowHide(CWindowData *pWindowData, bool *pfInPreview, bool fHiding)
{
    HRESULT hr = S_OK;
    UINT cOpaque = m_opaqueWindows.GetCount();
    UINT cWindows = m_windows.GetCount();
    if ((int)cOpaque <= 0 && (int)cWindows <= 0)
        return hr;

    bool fInPreview = false;
    UINT line = 0;
    if (fHiding || !_IsEligibleForLivePreview(pWindowData))
    {
        // Take it out of both lists.
        for (int i = (int)cOpaque - 1; i >= 0; i--)
        {
            if (m_opaqueWindows[i].pWindowData != pWindowData)
                continue;
            CTopLevelWindow *pVisual = m_opaqueWindows[i].pVisual;
            pVisual->StopLivePreviewAnimation();
            hr = Desk()->m_pSceneRootVisual->RemoveChild(pVisual);
            if (FAILED(hr))
            {
                MilTrace(hr, 1458);
                return hr;
            }
            ReleaseInterface(m_opaqueWindows[i].pIconic);
            for (UINT j = (UINT)i; j + 1 < m_opaqueWindows.GetCount(); j++)
                m_opaqueWindows[j] = m_opaqueWindows[j + 1];
            m_opaqueWindows.m_cCount--;
            break;
        }
        int iWindow = (int)cWindows - 1;
        while (iWindow >= 0 && m_windows[iWindow].pWindowData != pWindowData)
            iWindow--;
        if (iWindow < 0)
        {
            if (pfInPreview)
                *pfInPreview = false;
            return hr;
        }
        LivePreviewWindow &window = m_windows[iWindow];
        if (window.pCloneA)
        {
            if (FAILED(hr = m_pCloneContainerA->RemoveChild(window.pCloneA)))
            {
                MilTrace(hr, 1473);
                return hr;
            }
            ReleaseInterface(window.pCloneA);
        }
        if (window.pCloneB)
        {
            if (FAILED(hr = m_pCloneContainerB->RemoveChild(window.pCloneB)))
            {
                MilTrace(hr, 1479);
                return hr;
            }
            ReleaseInterface(window.pCloneB);
        }
        if (pWindowData->m_pTopLevel)
            pWindowData->m_pTopLevel->StopLivePreviewAnimation();
        for (UINT j = (UINT)iWindow; j + 1 < m_windows.GetCount(); j++)
            m_windows[j] = m_windows[j + 1];
        m_windows.m_cCount--;
    }
    else
    {
        WCHAR szClass[260];
        if (!m_fActive || _IsInLivePreview(pWindowData)
            || (GetClassNameW(pWindowData->m_hwnd, szClass, ARRAYSIZE(szClass)) && !_wcsicmp(szClass, L"SysShadow")))
        {
            if (pfInPreview)
                *pfInPreview = false;
            return hr;
        }
        CTopLevelWindow *pTopLevel = pWindowData->m_pTopLevel;
        bool fTrulyMaximized = _IsTrulyMaximized(pWindowData);
        if (FAILED(hr = pTopLevel->RenderRecursive()))
        {
            MilTrace(hr, 1514);
            return hr;
        }
        HMONITOR hMonitor = MonitorFromWindow(pWindowData->m_hwnd, MONITOR_DEFAULTTOPRIMARY);
        if (fTrulyMaximized)
        {
            // The new window's glass sheet replaces the other truly maximized windows' on its monitor. BUG FIX: they
            // keep their fading clones, which the original drops, where the new window does not cover them.
            for (UINT i = 0; i < cWindows; i++)
            {
                LivePreviewWindow &other = m_windows[i];
                if (!other.fTrulyMaximized || other.hMonitor != hMonitor)
                    continue;
                bool fCovered = _IsCoveredBy(other.pWindowData, pWindowData);
                if (other.pCloneA && fCovered)
                {
                    if (FAILED(hr = m_pCloneContainerA->RemoveChild(other.pCloneA)))
                    {
                        MilTrace(hr, 1527);
                        return hr;
                    }
                    ReleaseInterface(other.pCloneA);
                }
                if (other.pCloneB)
                {
                    if (FAILED(hr = m_pCloneContainerB->RemoveChild(other.pCloneB)))
                    {
                        MilTrace(hr, 1533);
                        return hr;
                    }
                    ReleaseInterface(other.pCloneB);
                }
                other.pWindowData->m_flags3 |= WD3_PEEK_NO_CLONE_B | (fCovered ? WD3_PEEK_NO_CLONE_A : 0);
            }
        }

        // The new window goes in front (index 0).
        LivePreviewWindow *pNew = nullptr;
        hr = m_windows.AddMultiple(1, &pNew);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x1B5);
            MilTrace(hr, 1546);
            return hr;
        }
        for (UINT j = m_windows.GetCount() - 1; j > 0; j--)
            m_windows[j] = m_windows[j - 1];
        LivePreviewWindow &window = m_windows[0];
        window.pWindowData = pWindowData;
        window.pCloneA = nullptr;
        window.pCloneB = nullptr;
        window.fTrulyMaximized = fTrulyMaximized;
        window.hMonitor = hMonitor;

        fInPreview = true;
        if (m_cWindows < c_cMaxPeekWindows)
        {
            BYTE &flags = pWindowData->m_flags3;
            flags &= ~WD3_PEEK_NO_CLONE_B;
            if (pWindowData->m_pClipResource)
                flags |= WD3_PEEK_NO_CLONE_B;
            if (m_cClones >= c_cMaxPeekClones)
                flags |= WD3_PEEK_NO_CLONE_A;
            else
                m_cClones++;
            if (!(flags & WD3_PEEK_NO_CLONE_B) || !(flags & WD3_PEEK_NO_CLONE_A))
            {
                if (!(flags & WD3_PEEK_NO_CLONE_A))
                {
                    CTopLevelWindow *pClone = nullptr;
                    if (FAILED(hr = pTopLevel->CloneVisualTreeForLivePreview(false, true, &pClone)))
                        line = 1571;
                    else if (FAILED(hr = pClone->RenderRecursive()))
                        line = 1572;
                    else if (FAILED(hr = m_pCloneContainerA->InsertChildBefore(pClone, nullptr)))
                        line = 1573;
                    m_windows[0].pCloneA = pClone;
                    if (line)
                    {
                        MilTrace(hr, line);
                        return hr;
                    }
                }
                if (!(flags & WD3_PEEK_NO_CLONE_B))
                {
                    CTopLevelWindow *pClone = nullptr;
                    if (FAILED(hr = pTopLevel->CloneVisualTreeForLivePreview(true, false, &pClone)))
                        line = 1584;
                    else if (FAILED(hr = pClone->RenderRecursive()))
                        line = 1585;
                    else if (FAILED(hr = m_pCloneContainerB->InsertChildBefore(pClone, nullptr)))
                        line = 1586;
                    m_windows[0].pCloneB = pClone;
                    if (line)
                    {
                        MilTrace(hr, line);
                        return hr;
                    }
                }
                m_cWindows++;
            }
        }
        else
        {
            pWindowData->m_flags3 |= WD3_PEEK_NO_CLONE_A | WD3_PEEK_NO_CLONE_B;
            if (pfInPreview)
                *pfInPreview = fInPreview;
            return hr;
        }
    }

    hr = _UpdateResources();
    if (FAILED(hr))
    {
        MilTrace(hr, 1606);
        return hr;
    }
    if (pfInPreview)
        *pfInPreview = fInPreview;
    return hr;
}

// 0x7FF72FD0EF8 CLivePreview::_IsInLivePreview
bool CLivePreview::_IsInLivePreview(const CWindowData *pWindowData)
{
    for (int i = (int)m_windows.GetCount() - 1; i >= 0; i--)
    {
        if (m_windows[i].pWindowData == pWindowData)
            return true;
    }
    return false;
}

// ---- Collection --------------------------------------------------------------------------------------

// 0x7FF72FC0B50 CLivePreview::_IsEligibleForLivePreview
// A visible, framed, non-minimized window on the virtual screen, other than the desktop and DWM's own.
// PORT10: and not cloaked, as 10240's (0x180069E18).
bool CLivePreview::_IsEligibleForLivePreview(const CWindowData *pWindowData)
{
    if (pWindowData->m_flags2 & WD2_EXCLUDED_FROM_PEEK)
        return false;
    if (!pWindowData->m_pTopLevel)
        return false;
    if (!(pWindowData->m_flags0 & WD0_VISIBLE) || (pWindowData->m_flags0 & WD0_SPRITE_DESTROY_PENDING)
        || pWindowData->IsMinimized() || pWindowData->IsCloaked())
        return false;
    HWND hwnd = pWindowData->m_hwnd;
    CDesktopManager *pDesk = Desk();
    if (!hwnd || hwnd == GetDesktopWindow() || hwnd == pDesk->m_hwndLivePreviewHook || hwnd == pDesk->m_hwndFlip3DHook)
        return false;
    RECT rc = pWindowData->m_pTopLevel->GetLivePreviewWindowRect(true);
    RECT rcDesktop = { pDesk->m_vsLeft, pDesk->m_vsTop, pDesk->m_vsLeft + pDesk->m_vsWidth,
                       pDesk->m_vsTop + pDesk->m_vsHeight };
    RECT rcVisible;
    if (!IntersectRect(&rcVisible, &rc, &rcDesktop))
        return false;
    return rc.right - rc.left > 0 && rc.bottom - rc.top > 0;
}

// 0x7FF72FD0E4C CLivePreview::_IsTrulyMaximized
// Maximized and at least as large as its monitor's work area.
bool CLivePreview::_IsTrulyMaximized(const CWindowData *pWindowData)
{
    if (!(pWindowData->m_flags1 & WD1_MAXIMIZED))
        return false;
    HMONITOR hMonitor = MonitorFromWindow(pWindowData->m_hwnd, MONITOR_DEFAULTTONULL);
    if (!hMonitor)
        return false;
    MONITORINFO mi = {};
    mi.cbSize = sizeof(mi);
    if (!GetMonitorInfoW(hMonitor, &mi))
        return false;
    const RECT &rc = pWindowData->m_rcVisual;
    LONG cxWork = mi.rcWork.right - mi.rcWork.left;
    LONG cyWork = mi.rcWork.bottom - mi.rcWork.top;
    LONG cx = rc.right - rc.left;
    LONG cy = rc.bottom - rc.top;
    return (cx < 0 ? 0 : cx) >= (cxWork < 0 ? 0 : cxWork) && (cy < 0 ? 0 : cy) >= (cyWork < 0 ? 0 : cyWork);
}

// Part of _CollectWindows (inlined in the binary): nothing of the window shows behind pFront.
// BUG FIX: the original compares the two window rectangles, as if all of pFront were opaque, so a window seen through
// the glass of the one in front of it vanished at once instead of fading.
bool CLivePreview::_IsCoveredBy(const CWindowData *pWindowData, const CWindowData *pFront)
{
    RECT rcWindow = pWindowData->m_pTopLevel->GetLivePreviewWindowRect(false);
    RECT rcOpaque = pFront->m_pTopLevel->GetOpaqueRect();
    RECT rcCovered;
    return IntersectRect(&rcCovered, &rcWindow, &rcOpaque) && EqualRect(&rcCovered, &rcWindow);
}

// 0x7FF72FC2260 CLivePreview::_CollectWindows
// Lists every eligible window, top to bottom, and decides which clones it gets: at most 30 windows and 10 fading
// clones; none for special classes; one truly maximized glass sheet per monitor; no fading clone for a window covered
// by one in front of it; no glass clone for windows without a full caption.
HRESULT CLivePreview::_CollectWindows()
{
    HRESULT hr = S_OK;
    LIST_ENTRY *pHead = &Desk()->m_pWindowList->m_listHead;
    m_cWindows = 0;
    m_cClones = 0;
    for (LIST_ENTRY *pLink = pHead->Blink; pLink != pHead; pLink = pLink->Blink)
    {
        CWindowData *pWindowData = (CWindowData *)pLink;
#ifdef UDWM_PEEK_TRACE
        {
            WCHAR szClass[64] = {};
            GetClassNameW(pWindowData->m_hwnd, szClass, 64);
            RECT rc = pWindowData->m_pTopLevel ? pWindowData->m_pTopLevel->GetLivePreviewWindowRect(true) : RECT();
            PeekTrace("window %p '%ls' eligible %d f0 %02X f2 %02X style %08X top %p rc %d,%d,%d,%d\n",
                      pWindowData->m_hwnd, szClass, _IsEligibleForLivePreview(pWindowData), pWindowData->m_flags0,
                      pWindowData->m_flags2, pWindowData->m_dwStyle, pWindowData->m_pTopLevel, rc.left, rc.top,
                      rc.right, rc.bottom);
        }
#endif
        if (!pWindowData || !_IsEligibleForLivePreview(pWindowData))
            continue;
        BYTE &flags = pWindowData->m_flags3;
        flags &= ~(WD3_PEEK_NO_CLONE_A | WD3_PEEK_NO_CLONE_B);
        bool fTrulyMaximized = _IsTrulyMaximized(pWindowData);
        HMONITOR hMonitor = MonitorFromWindow(pWindowData->m_hwnd, MONITOR_DEFAULTTONULL);
        if (m_cWindows >= c_cMaxPeekWindows)
        {
            flags |= WD3_PEEK_NO_CLONE_A | WD3_PEEK_NO_CLONE_B;
        }
        else
        {
            if (!fTrulyMaximized)
            {
                WCHAR szClass[260];
                if (GetClassNameW(pWindowData->m_hwnd, szClass, ARRAYSIZE(szClass)))
                {
                    for (UINT i = 0; i < ARRAYSIZE(c_rgpszExcludedClasses); i++)
                    {
                        if (!_wcsicmp(c_rgpszExcludedClasses[i], szClass))
                        {
                            flags |= WD3_PEEK_NO_CLONE_A | WD3_PEEK_NO_CLONE_B;
                            break;
                        }
                    }
                }
                if (!(flags & WD3_PEEK_NO_CLONE_B)
                    && (pWindowData->m_pClipResource || (pWindowData->m_dwExStyle & WS_EX_TOOLWINDOW)
                        || (pWindowData->m_dwStyle & WS_CAPTION) != WS_CAPTION))
                    flags |= WD3_PEEK_NO_CLONE_B;
            }
            else if (!hMonitor)
            {
                flags |= WD3_PEEK_NO_CLONE_A | WD3_PEEK_NO_CLONE_B;
            }
            else
            {
                // One glass sheet per monitor is enough for the truly maximized windows. BUG FIX: the original leaves
                // out the fading clone too; this window may show through the front one's glass (_IsCoveredBy).
                for (UINT i = 0; i < m_windows.GetCount(); i++)
                {
                    if (m_windows[i].hMonitor == hMonitor && _IsTrulyMaximized(m_windows[i].pWindowData))
                    {
                        flags |= WD3_PEEK_NO_CLONE_B;
                        break;
                    }
                }
            }

            for (UINT i = 0; i < m_windows.GetCount() && !(flags & WD3_PEEK_NO_CLONE_A); i++)
            {
                const CWindowData *pFront = m_windows[i].pWindowData;
                if (!(pFront->m_flags3 & WD3_PEEK_NO_CLONE_A) && _IsCoveredBy(pWindowData, pFront))
                    flags |= WD3_PEEK_NO_CLONE_A;
            }
            if (!(flags & WD3_PEEK_NO_CLONE_A) || !(flags & WD3_PEEK_NO_CLONE_B))
            {
                m_cWindows++;
                if (!(flags & WD3_PEEK_NO_CLONE_A))
                {
                    if (m_cClones >= c_cMaxPeekClones)
                        flags |= WD3_PEEK_NO_CLONE_A;
                    else
                        m_cClones++;
                }
            }
        }

#ifdef UDWM_PEEK_TRACE
        PeekTrace("  -> flags3 %02X max %d mon %p\n", pWindowData->m_flags3, fTrulyMaximized, hMonitor);
#endif
        LivePreviewWindow window = { pWindowData, nullptr, nullptr, fTrulyMaximized, hMonitor };
        hr = m_windows.Add(window);
        if (FAILED(hr))
        {
            MilTrace(hr, 0xBB);
            MilTrace(hr, 0x188);
            return hr;
        }
    }
    return hr;
}

// ---- Fades ---------------------------------------------------------------------------------------------

// 0x7FF72FC0B94 CLivePreview::_HideExistingVisuals
// The windows themselves hide (glass) or show again once the fade back has finished (normal).
HRESULT CLivePreview::_HideExistingVisuals(bool fGlass)
{
    HRESULT hr = S_OK;
    for (UINT i = 0; i < m_windows.GetCount(); i++)
    {
        CTopLevelWindow *pTopLevel = m_windows[i].pWindowData->m_pTopLevel;
        if (!pTopLevel)
            continue;
        hr = pTopLevel->StartLivePreviewAnimation(fGlass ? LivePreviewAnimation::FlippedHide
                                                         : LivePreviewAnimation::FlippedShow);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x2F1);
            return hr;
        }
    }
    return hr;
}

// 0x7FF72FC238C CLivePreview::_FadeOutToGlass
// The first fade builds the clone tree (the live preview goes into the scene under the target) and the
// per-monitor resources; every fade restarts the timeline towards glass.
HRESULT CLivePreview::_FadeOutToGlass(const CWindowData *pTarget)
{
    HRESULT hr = _HideExistingVisuals(true);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x43F);
        return hr;
    }
    if (!m_pCloneContainerA->m_children.GetCount())
    {
        if (FAILED(hr = Desk()->m_pSceneRootVisual->InsertChildBefore(this, m_pTargetTopLevel)))
        {
            MilTrace(hr, 0x443);
            return hr;
        }
        for (int i = (int)m_windows.GetCount() - 1; i >= 0; i--)
        {
            LivePreviewWindow &window = m_windows[i];
            CWindowData *pWindowData = window.pWindowData;
            CTopLevelWindow *pTopLevel = pWindowData->m_pTopLevel;
            if (!(pWindowData->m_flags3 & WD3_PEEK_NO_CLONE_A) && (!pTarget || pWindowData->m_hwnd != pTarget->m_hwnd))
            {
                CTopLevelWindow *pClone = nullptr;
                if (FAILED(hr = pTopLevel->CloneVisualTreeForLivePreview(false, true, &pClone)))
                {
                    MilTrace(hr, 0x44E);
                    return hr;
                }
                hr = m_pCloneContainerA->AddChild(pClone, true);
                window.pCloneA = pClone;
                if (FAILED(hr))
                {
                    MilTrace(hr, 0x44F);
                    return hr;
                }
            }
            if (!(pWindowData->m_flags3 & WD3_PEEK_NO_CLONE_B) && !window.fTrulyMaximized)
            {
                CTopLevelWindow *pClone = nullptr;
                if (FAILED(hr = pTopLevel->CloneVisualTreeForLivePreview(true, false, &pClone)))
                {
                    MilTrace(hr, 0x458);
                    return hr;
                }
                hr = m_pCloneContainerB->AddChild(pClone, true);
                window.pCloneB = pClone;
                if (FAILED(hr))
                {
                    MilTrace(hr, 0x459);
                    return hr;
                }
            }
        }
        if (FAILED(hr = _UpdateResources()))
        {
            MilTrace(hr, 0x45F);
            return hr;
        }
        if (FAILED(hr = _UpdateInstructions()))
        {
            MilTrace(hr, 0x460);
            return hr;
        }
        if (FAILED(hr = m_pCloneContainerB->RenderRecursive()))
        {
            MilTrace(hr, 0x462);
            return hr;
        }
        if (FAILED(hr = m_pCloneContainerA->RenderRecursive()))
        {
            MilTrace(hr, 0x463);
            return hr;
        }
    }
    CTopLevelWindow3D::SetHighSchedulerPriority(true);
    m_state = LivePreviewAnimation::NormalToGlass;
    m_pTimeline->RestartTimeline(LivePreviewAnimation::NormalToGlass,
                                 GetAnimationDuration(LivePreviewAnimationDuration::NormalToGlass));
    CDesktopManager::UnregisterForGlobalTimeChangeNotification(this);
    CDesktopManager::RegisterForGlobalTimeChangeNotification(this);
    return hr;
}

// 0x7FF72FC1C20 CLivePreview::_FadeInToNormal
HRESULT CLivePreview::_FadeInToNormal()
{
    m_state = LivePreviewAnimation::GlassToNormal;
    m_pTimeline->RestartTimeline(LivePreviewAnimation::GlassToNormal,
                                 GetAnimationDuration(LivePreviewAnimationDuration::GlassToNormal));
    CDesktopManager::UnregisterForGlobalTimeChangeNotification(this);
    CDesktopManager::RegisterForGlobalTimeChangeNotification(this);
    HRESULT hr = _HideExistingVisuals(false);
    if (FAILED(hr))
        MilTrace(hr, 0x48F);
    else
        CTopLevelWindow3D::SetHighSchedulerPriority(true);
    return hr;
}

// 0x7FF72FC1C88 CLivePreview::_CleanupClonedVisualTree
HRESULT CLivePreview::_CleanupClonedVisualTree()
{
    HRESULT hr = m_pCloneContainerA->RemoveAllChildren();
    if (FAILED(hr))
    {
        MilTrace(hr, 0x55C);
        return hr;
    }
    if (FAILED(hr = m_pCloneContainerB->RemoveAllChildren()))
    {
        MilTrace(hr, 0x55D);
        return hr;
    }
    hr = m_pCloneContainerB->ClearInstructions();
    if (FAILED(hr))
        MilTrace(hr, 0x55E);
    return hr;
}

// 0x7FF72FC0BE8 CLivePreview::OnGlobalTimeUpdated
HRESULT CLivePreview::OnGlobalTimeUpdated()
{
    SetDirtyFlags(LIVEPREVIEW_DIRTY_TICK);
    return S_OK;
}

// 0x7FF72FC0DDC CLivePreview::ValidateVisual
// One tick of the fade: both opacities, and the teardown once the fade back has finished.
HRESULT CLivePreview::ValidateVisual()
{
    HRESULT hr = CVisual::ValidateVisual();
    if (FAILED(hr))
    {
        MilTrace(hr, 0x4FB);
        return hr;
    }
    if (!(m_dirtyFlags & LIVEPREVIEW_DIRTY_TICK))
        return hr;

    CDesktopManager *pDesk = Desk();
    if (!m_cFrames && m_state == LivePreviewAnimation::NormalToGlass
        && EtwEventEnabled(Microsoft_Windows_Dwm_UdwmHandle, &PerfTrack_UdwmLivePreviewAnimation_FirstFrameFinished_Info)
        && !GetSystemMetrics(SM_REMOTECONTROL))
        pDesk->SendRoundTripRequest(&m_idFirstFrameRoundTrip);
    if (m_pTimeline->IsFinished())
    {
        if (m_windows.GetCount() && EtwEventEnabled(Microsoft_Windows_Dwm_UdwmHandle, &UdwmLivePreviewAnimation_Stop))
            pDesk->SendRoundTripRequest(&m_idStopRoundTrip);
        if (m_state == LivePreviewAnimation::GlassToNormal)
        {
            _ClearAnimatedVisuals();
            if (FAILED(hr = _CleanupClonedVisualTree()))
            {
                MilTrace(hr, 0x512);
                return hr;
            }
            if (FAILED(hr = _ClearAnimationOpaqueVisuals()))
            {
                MilTrace(hr, 0x513);
                return hr;
            }
            _ReleasePerMonitorResources();
            if (FAILED(hr = ClearInstructions()))
            {
                MilTrace(hr, 0x51A);
                return hr;
            }
        }
        CTopLevelWindow3D::SetHighSchedulerPriority(false);
        m_cFrames = 0;
        CDesktopManager::UnregisterForGlobalTimeChangeNotification(this);
    }
    else
    {
        m_cFrames++;
    }

    MILCMD_DOUBLERESOURCE cmd = { MilCmdDoubleResource, 0, m_pTimeline->GetCurrentOpacity() };
    if (FAILED(hr = m_pOpacityA->Send(&cmd, sizeof(cmd))))
    {
        MilTrace(hr, 0x52D);
        return hr;
    }
    cmd.Value = 1.0 - cmd.Value;
    if (FAILED(hr = m_pOpacityB->Send(&cmd, sizeof(cmd))))
    {
        MilTrace(hr, 0x530);
        return hr;
    }
    m_dirtyFlags &= ~LIVEPREVIEW_DIRTY_TICK;
    return hr;
}

// 0x7FF72FD0DF4 CLivePreview::ValidateVisualPostSubgraph
HRESULT CLivePreview::ValidateVisualPostSubgraph()
{
    HRESULT hr = S_OK;
    if (m_dirtyFlags & VISUAL_DIRTY_RENDERDATA)
    {
        hr = UpdateRenderData();
        if (SUCCEEDED(hr))
            m_dirtyFlags &= ~VISUAL_DIRTY_RENDERDATA;
        else
            MilTrace(hr, 0x540);
    }
    return hr;
}

// ---- The peeked windows --------------------------------------------------------------------------------

// 0x7FF72FD0A20 CLivePreview::_FindLivePreviewWindow
CTopLevelWindow *CLivePreview::_FindLivePreviewWindow(HWND hwnd)
{
    for (int i = (int)m_opaqueWindows.GetCount() - 1; i >= 0; i--)
    {
        if (m_opaqueWindows[i].hwnd == hwnd)
            return m_opaqueWindows[i].pVisual;
    }
    return nullptr;
}

// 0x7FF72FC1250 CLivePreview::_StartAnimateOpaqueVisuals
// The peeked window (and what belongs to it) fades in, the others shown before fade out. fSnap: the first window
// of a peek appears at once.
HRESULT CLivePreview::_StartAnimateOpaqueVisuals(const CWindowData *pWindowData, bool fSnap)
{
    HRESULT hr = S_OK;
    HWND hwnd = pWindowData->m_hwnd;
    CWindowData *pOwner = const_cast<CWindowData *>(pWindowData)->GetMDIOwner();
    HWND hwndOwner = pOwner ? pOwner->m_hwnd : (HWND)-1;
    for (int i = (int)m_opaqueWindows.GetCount() - 1; i >= 0; i--)
    {
        LivePreviewOpaqueWindow &window = m_opaqueWindows[i];
        if (fSnap)
        {
            if (FAILED(hr = window.pVisual->UpdateOpacity()))
            {
                MilTrace(hr, 0x203);
                return hr;
            }
        }
        else if (window.hwnd == hwnd || window.hwnd == hwndOwner || window.hwndPeek == hwnd
                 || window.hwndPeek == hwndOwner)
        {
            if (window.state == LivePreviewWindowState::Glass)
            {
                if (FAILED(hr = window.pVisual->StartLivePreviewAnimation(LivePreviewAnimation::GlassToNormal)))
                {
                    MilTrace(hr, 0x20F);
                    return hr;
                }
                window.state = LivePreviewWindowState::Normal;
            }
        }
        else if (window.state == LivePreviewWindowState::Normal)
        {
            if (FAILED(hr = window.pVisual->StartLivePreviewAnimation(LivePreviewAnimation::NormalToGlass)))
            {
                MilTrace(hr, 0x218);
                return hr;
            }
            window.state = LivePreviewWindowState::Glass;
        }
    }
    return hr;
}

// 0x7FF72FC148C CLivePreview::_AnimateOpaqueVisuals
// Shows the peeked window: its live-preview visual goes under the target (for a tab, after its owner's, which
// is shown too and takes the tab's title).
HRESULT CLivePreview::_AnimateOpaqueVisuals(bool fPeek, CWindowData *pWindowData)
{
    HRESULT hr = S_OK;
    if (!fPeek || !pWindowData)
        return hr;
    UINT cOpaque = m_opaqueWindows.GetCount();
    bool fFirst = cOpaque == 0;
    LivePreviewWindowState::Enum state = cOpaque ? LivePreviewWindowState::Glass : LivePreviewWindowState::Normal;
    bool fFound = false;
    for (int i = (int)cOpaque - 1; i >= 0; i--)
    {
        if (m_opaqueWindows[i].hwnd == pWindowData->m_hwnd)
        {
            fFound = true;
            break;
        }
    }
    CTopLevelWindow *pOwnerVisual = nullptr;
    if (pWindowData->m_flags1 & WD1_FORCE_ICONIC)
    {
        CWindowData *pOwner = pWindowData->GetMDIOwner();
        if (pOwner)
        {
            if (!fFound)
            {
                hr = _SetupWindowPreview(pOwner, pOwner->m_hwnd, true, state, m_pTargetTopLevel, true);
                if (FAILED(hr))
                {
                    MilTrace(hr, 0x249);
                    return hr;
                }
            }
            pOwnerVisual = _FindLivePreviewWindow(pOwner->m_hwnd);
            if (pOwnerVisual)
                pOwnerVisual->UpdateTitle(pWindowData->m_pszTitle);
        }
    }
    if (!fFound)
    {
        hr = _SetupWindowPreview(pWindowData, pWindowData->m_hwnd, false, state,
                                 pOwnerVisual ? pOwnerVisual : m_pTargetTopLevel, !pOwnerVisual);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x257);
            return hr;
        }
    }
    OnWindowTitleChange(pWindowData);
    hr = _StartAnimateOpaqueVisuals(pWindowData, !fFound && fFirst);
    if (FAILED(hr))
        MilTrace(hr, 0x25C);
    return hr;
}

// 0x7FF72FC15B4 CLivePreview::_SetupWindowPreview
// Puts a window's live-preview visual into the scene next to pSibling, and does the same for its owned windows.
HRESULT CLivePreview::_SetupWindowPreview(CWindowData *pWindowData, HWND hwndPeek, bool fSkipIfPresent,
                                          LivePreviewWindowState::Enum state, CVisual *pSibling, bool fInsertBefore)
{
    if (fSkipIfPresent && _FindLivePreviewWindow(pWindowData->m_hwnd))
        return S_OK;
    CTopLevelWindow *pVisual = nullptr;
    CWindowIconic *pIconic = nullptr;
    HRESULT hr = CTopLevelWindow::GetLivePreviewVisual(pWindowData, &pVisual, &pIconic);
    UINT line = 0;
    if (FAILED(hr))
    {
        line = 442;
    }
    else
    {
        CVisual *pScene = Desk()->m_pSceneRootVisual;
        hr = fInsertBefore ? pScene->InsertChildBefore(pVisual, pSibling) : pScene->InsertChildAfter(pVisual, pSibling);
        if (FAILED(hr))
        {
            line = fInsertBefore ? 446 : 450;
        }
        else
        {
            LivePreviewOpaqueWindow window = { pVisual, pWindowData, pIconic, pWindowData->m_hwnd, hwndPeek, state };
            hr = m_opaqueWindows.Add(window);
            if (FAILED(hr))
            {
                MilTrace(hr, 0xBB);
                MilTrace(hr, 0x1CF);
                // BUG FIX: the original leaves the visual in the scene with nothing tracking it.
                pScene->RemoveChild(pVisual);
                ReleaseInterface(pIconic);
            }
            else
            {
                // BUG FIX: the original also releases the iconic visual when the owned windows fail, though the
                // entry now owns it (released again by _ClearAnimationOpaqueVisuals).
                pIconic = nullptr;
                hr = _SetupOwneePreview(pWindowData, hwndPeek, state);
                if (FAILED(hr))
                    line = 465;
            }
        }
    }
    if (line)
    {
        MilTrace(hr, line);
        ReleaseInterface(pIconic);
    }
    ReleaseInterface(pVisual);
    return hr;
}

// 0x7FF72FC1720 CLivePreview::_SetupOwneePreview
// Owned windows that are visible (or have a snapshot) are shown with their owner.
HRESULT CLivePreview::_SetupOwneePreview(const CWindowData *pWindowData, HWND hwndPeek,
                                         LivePreviewWindowState::Enum state)
{
    HRESULT hr = S_OK;
    for (UINT i = 0; i < pWindowData->m_ownedWindows.GetCount(); i++)
    {
        CWindowData *pOwned = pWindowData->m_ownedWindows[i];
        if ((pOwned->m_flags2 & WD2_EXCLUDED_FROM_PEEK) || (!(pOwned->m_flags0 & WD0_VISIBLE) && !pOwned->m_pSnapshot))
            continue;
        hr = _SetupWindowPreview(pOwned, hwndPeek, true, state, m_pTargetTopLevel, true);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x1A1);
            return hr;
        }
    }
    return hr;
}

// ---- Glass resources -----------------------------------------------------------------------------------

// 0x7FF72FC24AC CLivePreview::_UpdateInstructions
// Per monitor: container A's image and container B's image (each through its opacity), and the environment map
// in the glass windows' region under container B.
HRESULT CLivePreview::_UpdateInstructions()
{
    HRESULT hr = ClearInstructions();
    if (FAILED(hr))
    {
        MilTrace(hr, 0x2FE);
        return hr;
    }
    if (FAILED(hr = m_pCloneContainerB->ClearInstructions()))
    {
        MilTrace(hr, 0x2FF);
        return hr;
    }
    for (UINT i = 0; i < m_monitors.GetCount(); i++)
    {
        LivePreviewResource &resource = m_monitors[i];
        CDrawGeometryInstruction *pInstruction = nullptr;
        if (resource.fHasA)
        {
            if (FAILED(hr = CDrawGeometryInstruction::Create(resource.pBrushA, resource.pGeometryA, &pInstruction)))
            {
                MilTrace(hr, 0x309);
                return hr;
            }
            hr = AddInstruction(pInstruction);
            ReleaseInterface(pInstruction);
            if (FAILED(hr))
            {
                MilTrace(hr, 0x30A);
                return hr;
            }
        }
        if (resource.fHasB)
        {
            if (FAILED(hr = CDrawGeometryInstruction::Create(resource.pBrushB, resource.pGeometryB, &pInstruction)))
            {
                MilTrace(hr, 0x314);
                return hr;
            }
            hr = AddInstruction(pInstruction);
            ReleaseInterface(pInstruction);
            if (FAILED(hr))
            {
                MilTrace(hr, 0x315);
                return hr;
            }
            if (FAILED(hr = CDrawGeometryInstruction::Create(m_pEnvironmentBrush, resource.pRegionGeometry,
                                                              &pInstruction)))
            {
                MilTrace(hr, 0x31B);
                return hr;
            }
            hr = m_pCloneContainerB->AddInstruction(pInstruction);
            ReleaseInterface(pInstruction);
            if (FAILED(hr))
            {
                MilTrace(hr, 0x31C);
                return hr;
            }
        }
    }
    return hr;
}

// 0x7FF72FC2558 CLivePreview::_UpdateResources
// The first call creates the environment-map brush (over the virtual screen) and one resource set per monitor.
HRESULT CLivePreview::_UpdateResources()
{
    HRESULT hr = S_OK;
    if (m_monitors.GetCount())
    {
        for (UINT i = 0; i < m_monitors.GetCount(); i++)
        {
            if (FAILED(hr = _UpdateResourcesForMonitor(&m_monitors[i])))
            {
                MilTrace(hr, 1057);
                return hr;
            }
        }
        return hr;
    }
    hr = CTopLevelWindow::s_pbsEnvironmentMap->CreateOrUpdateImageBrush(&m_pEnvironmentBrush, &m_pEnvironmentViewport,
                                                                       nullptr, MilStretch::Fill);
    if (FAILED(hr))
    {
        MilTrace(hr, 1034);
        return hr;
    }
    CDesktopManager *pDesk = Desk();
    MILCMD_RECTRESOURCE viewport = {};
    viewport.Type = MilCmdRectResource;
    viewport.Value.X = (double)pDesk->m_vsLeft;
    viewport.Value.Y = (double)pDesk->m_vsTop;
    viewport.Value.Width = (double)pDesk->m_vsWidth;
    viewport.Value.Height = (double)pDesk->m_vsHeight;
    if (FAILED(hr = m_pEnvironmentViewport->Send(&viewport, sizeof(viewport))))
    {
        MilTrace(hr, 1045);
        return hr;
    }
    SetLastError(0);
    if (!EnumDisplayMonitors(nullptr, nullptr, s_UpdateResourcesForMonitor, (LPARAM)this))
    {
        hr = HrFromLastError();
        MilTrace(hr, 1051);
    }
    return hr;
}

// 0x7FF72FC2690 CLivePreview::s_UpdateResourcesForMonitor
BOOL CALLBACK CLivePreview::s_UpdateResourcesForMonitor(HMONITOR hMonitor, HDC hdc, RECT *prcMonitor, LPARAM lParam)
{
    UNREFERENCED_PARAMETER(hMonitor);
    UNREFERENCED_PARAMETER(hdc);
    CLivePreview *pThis = (CLivePreview *)lParam;
    LivePreviewResource resource = {};
    CopyRect(&resource.rcMonitor, prcMonitor);
    HRESULT hr = pThis->_UpdateResourcesForMonitor(&resource);
    if (FAILED(hr))
    {
        MilTrace(hr, 1016);
    }
    else
    {
        HRESULT hrAdd = pThis->m_monitors.Add(resource);
        if (FAILED(hrAdd))
            MilTrace(hrAdd, 187);
    }
    return SUCCEEDED(hr);
}

// 0x7FF72FC2754 CLivePreview::_UpdateResourcesForMonitor
// Cached visual images of both containers over the windows' bounds on this monitor, each in an image brush
// through its opacity, and the region of the glass windows.
HRESULT CLivePreview::_UpdateResourcesForMonitor(LivePreviewResource *pResource)
{
    HRESULT hr = S_OK;
    SetRectEmpty(&pResource->rcA);
    SetRectEmpty(&pResource->rcB);
    SetRectEmpty(&pResource->rcRegion);
    pResource->hrgnRegion = CreateRectRgn(0, 0, 0, 0);
    for (UINT i = 0; i < m_windows.GetCount(); i++)
    {
        const CTopLevelWindow *pTopLevel = m_windows[i].pWindowData->m_pTopLevel;
        if (pTopLevel && FAILED(hr = _UpdateResourcesForMonitorHelper(pTopLevel, pResource)))
        {
            MilTrace(hr, 0x374);
            // BUG FIX: the original keeps the region (and leaks it) on this path.
            DeleteObject(pResource->hrgnRegion);
            pResource->hrgnRegion = nullptr;
            return hr;
        }
    }
    pResource->fHasA = !IsRectEmpty(&pResource->rcA);
    pResource->fHasB = !IsRectEmpty(&pResource->rcB);

    MIL_CHANNEL__ *pChannel = m_pVisualRes->GetChannel();
    struct Group
    {
        bool fHas;
        const RECT *prc;
        CResource **ppGeometry;
        CResource **ppImage;
        CResource **ppBrush;
        CVisual *pContainer;
        CResource *pOpacity;
        UINT lines[6];
    };
    const Group groups[2] = {
        { pResource->fHasA, &pResource->rcA, &pResource->pGeometryA, &pResource->pImageA, &pResource->pBrushA,
          m_pCloneContainerA, m_pOpacityA, { 0x389, 0x38D, 0x396, 0x39B, 0x3A0, 0x3AC } },
        { pResource->fHasB, &pResource->rcB, &pResource->pGeometryB, &pResource->pImageB, &pResource->pBrushB,
          m_pCloneContainerB, m_pOpacityB, { 0x3BA, 0x3BE, 0x3C7, 0x3CC, 0x3D1, 0x3DD } },
    };
    for (UINT g = 0; g < 2 && SUCCEEDED(hr); g++)
    {
        const Group &group = groups[g];
        if (!group.fHas)
            continue;
        const RECT &rc = *group.prc;
        LONG cx = rc.right - rc.left < 0 ? 0 : rc.right - rc.left;
        LONG cy = rc.bottom - rc.top < 0 ? 0 : rc.bottom - rc.top;
        UINT line = 0;
        if (FAILED(hr = ResourceHelper::CreateRectangleGeometry(rc.left, rc.top, cx, cy, group.ppGeometry)))
        {
            line = group.lines[0];
        }
        else if (!*group.ppImage && FAILED(hr = CResource::Create(TYPE_CACHEDVISUALIMAGE, pChannel, group.ppImage)))
        {
            line = group.lines[1];
        }
        else
        {
            MILCMD_CACHEDVISUALIMAGE image = {};
            image.Type = MilCmdCachedVisualImage;
            image.ViewBox.X = (double)rc.left;
            image.ViewBox.Y = (double)rc.top;
            image.ViewBox.Width = (double)cx;
            image.ViewBox.Height = (double)cy;
            image.hVisual = GetHandle(group.pContainer->m_pVisualRes);
            UINT freeze[2] = { MilCmdCachedVisualImageFreeze, 0 };
            if (FAILED(hr = (*group.ppImage)->Send(&image, sizeof(image))))
            {
                line = group.lines[2];
            }
            else if (FAILED(hr = (*group.ppImage)->Send(freeze, sizeof(freeze))))
            {
                line = group.lines[3];
            }
            else if (!*group.ppBrush
                     && FAILED(hr = CCachedVisualImageBrushResource::Create(
                                   TYPE_IMAGEBRUSH, pChannel, (CCachedVisualImageBrushResource **)group.ppBrush)))
            {
                line = group.lines[4];
            }
            else
            {
                MILCMD_IMAGEBRUSH brush = {};
                brush.Type = MilCmdImageBrush;
                brush.Viewport.Width = 1.0;
                brush.Viewport.Height = 1.0;
                brush.Viewbox.Width = 1.0;
                brush.Viewbox.Height = 1.0;
                brush.hOpacityAnimations = group.pOpacity->GetHandle();
                brush.ViewportUnits = BrushMappingModeRelativeToBoundingBox;
                brush.ViewboxUnits = BrushMappingModeRelativeToBoundingBox;
                brush.hImageSource = (*group.ppImage)->GetHandle();
                if (FAILED(hr = (*group.ppBrush)->Send(&brush, sizeof(brush))))
                    line = group.lines[5];
            }
        }
        if (line)
            MilTrace(hr, line);
    }
    if (SUCCEEDED(hr) && pResource->fHasB)
    {
        hr = ResourceHelper::CreateGeometryFromHRGN(pResource->hrgnRegion, &pResource->pRegionGeometry);
        if (FAILED(hr))
            MilTrace(hr, 0x3E2);
    }
    // BUG FIX: the original keeps (and leaks) the region when one of the sends fails.
    if (pResource->hrgnRegion)
    {
        DeleteObject(pResource->hrgnRegion);
        pResource->hrgnRegion = nullptr;
    }
    return hr;
}

// 0x7FF72FD0A74 CLivePreview::_UpdateResourcesForMonitorHelper
// Adds one window to a monitor's bounds: rcA (fading clone), rcB (glass clone) and, for glass clones, its rounded
// shape (cut to the monitor) to the region.
HRESULT CLivePreview::_UpdateResourcesForMonitorHelper(const CTopLevelWindow *pTopLevel, LivePreviewResource *pResource)
{
    HRESULT hr = S_OK;
    BYTE flags = pTopLevel->m_pWindowData->m_flags3;
    RECT rcWindow = pTopLevel->GetLivePreviewWindowRect(true);
    BOOL fOnMonitor = IntersectRect(&rcWindow, &rcWindow, &pResource->rcMonitor);
    if (fOnMonitor && !(flags & WD3_PEEK_NO_CLONE_A))
        UnionRect(&pResource->rcA, &pResource->rcA, &rcWindow);
    if (flags & WD3_PEEK_NO_CLONE_B)
        return hr;
    if (fOnMonitor)
        UnionRect(&pResource->rcB, &pResource->rcB, &rcWindow);

    RECT rcShape = pTopLevel->GetLivePreviewWindowRect(false);
    RECT rcClipped, rcUnion;
    if (!IntersectRect(&rcClipped, &rcShape, &pResource->rcMonitor))
        return hr;
    if (!UnionRect(&rcUnion, &pResource->rcRegion, &rcClipped) || EqualRect(&rcUnion, &pResource->rcRegion))
        return hr;
    UnionRect(&pResource->rcRegion, &pResource->rcRegion, &rcClipped);

    // GDI's coordinate limits (2^27).
    auto clamp = [](LONG v) { return v < -134217728 ? -134217728 : v > 0x7FFFFFF ? 0x7FFFFFF : v; };
    int cEllipse = 2 * pTopLevel->GetCornerRadius();
    SetLastError(0);
    HRGN hrgnShape = CreateRoundRectRgn(clamp(rcShape.left), clamp(rcShape.top), clamp(rcShape.right + 1),
                                        clamp(rcShape.bottom + 1), cEllipse, cEllipse);
    if (!hrgnShape)
    {
        hr = HrFromLastErrorCheckQuota();
        MilTrace(hr, 0x34C);
        return hr;
    }
    // The part off this monitor is cut away.
    if (UnionRect(&rcUnion, &rcClipped, &rcShape) && !EqualRect(&rcUnion, &rcShape))
    {
        SetLastError(0);
        HRGN hrgnMonitor = CreateRectRgn(clamp(rcClipped.left), clamp(rcClipped.top), clamp(rcClipped.right),
                                         clamp(rcClipped.bottom));
        if (!hrgnMonitor)
        {
            hr = HrFromLastErrorCheckQuota();
            MilTrace(hr, 0x352);
            DeleteObject(hrgnShape);    // BUG FIX: leaked in the original
            return hr;
        }
        SetLastError(0);
        if (!CombineRgn(hrgnShape, hrgnShape, hrgnMonitor, RGN_AND))
        {
            hr = HrFromLastError();
            MilTrace(hr, 851);
            DeleteObject(hrgnMonitor);  // BUG FIX: both leaked in the original
            DeleteObject(hrgnShape);
            return hr;
        }
        DeleteObject(hrgnMonitor);
    }
    SetLastError(0);
    if (!CombineRgn(pResource->hrgnRegion, pResource->hrgnRegion, hrgnShape, RGN_OR))
    {
        hr = HrFromLastError();
        MilTrace(hr, 856);
    }
    DeleteObject(hrgnShape);            // BUG FIX: the original leaks it when CombineRgn fails
    return hr;
}
