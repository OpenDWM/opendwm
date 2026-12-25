#include "CGhostProcess.h"

#include "CGhostMgr.h"
#include "DwmImports.h"
#include "GhostGlobals.h"
#include "platform/WerHang.h"

namespace
{
    // The message's wParam: what the WER dialog is told.
    const WPARAM c_wpSetOwner = 6;
    const WPARAM c_wpShow = 7;
    const WPARAM c_wpPosition = 8;
    const UINT c_uOwnerTimeout = 3000;
}

// 0x100008410 CGhostProcess::NotifyHideGhost
BOOL CGhostProcess::NotifyHideGhost(CGhostWindow *pGhost)
{
    BOOL fWasOwner = FALSE;
    m_lock.Acquire();
    if (IsCurrentWerDlgOwner(pGhost))
    {
        ReleaseCurrentWerDlgOwner();
        fWasOwner = TRUE;
    }
    m_lock.Release();
    return fWasOwner;
}

// 0x100008470 CGhostProcess::IsCurrentWerDlgOwner
BOOL CGhostProcess::IsCurrentWerDlgOwner(CGhostWindow *pGhost)
{
    return pGhost && m_pWerDlgOwner == pGhost;
}

// 0x1000084F4 CGhostProcess::RemoveGhostWindow
LONG CGhostProcess::RemoveGhostWindow(CGhostWindow *)
{
    LONG cGhosts = InterlockedDecrement(&m_cGhosts);
    if (cGhosts == 0)
    {
        m_lock.Acquire();
        DestroySiblingFrostWindows();
        if (m_fHangReported)
            CancelHangReporting();
        ReleaseCurrentWerDlgOwner();
        m_lock.Release();
    }
    return cGhosts;
}

// 0x100008530 CGhostProcess::DestroySiblingFrostWindows
BOOL CGhostProcess::DestroySiblingFrostWindows()
{
    m_fSiblingsFrosted = TRUE;
    ULONG cSiblings = m_rgSiblings.GetCount();
    for (ULONG i = cSiblings; i-- > 0;)
    {
        static_cast<CGhostWindow *>(m_rgSiblings.Get(i))->DestroyGhostWindow();
        m_rgSiblings.Remove(i);
    }
    if (m_rgSiblings.GetCount() == 0)
    {
        m_fSiblingsFrosted = FALSE;
        return TRUE;
    }
    return FALSE;
}

// 0x1000085E0 CGhostProcess::ReleaseCurrentWerDlgOwner
BOOL CGhostProcess::ReleaseCurrentWerDlgOwner()
{
    BOOL fReleased = FALSE;
    m_lock.Acquire();
    if (m_pWerDlgOwner)
    {
        SetWerDlgOwnerHwnd(nullptr);
        m_pWerDlgOwner->Release();
        m_pWerDlgOwner = nullptr;
        fReleased = TRUE;
    }
    m_lock.Release();
    return fReleased;
}

// 0x100008DC0 CGhostProcess::CGhostProcess
CGhostProcess::CGhostProcess(DWORD dwProcessId)
    : m_dwProcessId(dwProcessId), m_cGhosts(0), m_fEnding(FALSE), m_fSiblingsFrosted(FALSE), m_pWerDlgOwner(nullptr), m_fHangReported(FALSE),
      m_fWerDlgHidden(TRUE), m_fReportingStarted(FALSE), m_fReportingDone(FALSE), m_hWndWerDlg(nullptr), m_fInWerDlgChange(FALSE)
{
}

// 0x10000A0B4 CGhostProcess::IsValid
// CGhostMgr's array holds the last reference of a process nothing uses any more.
BOOL CGhostProcess::IsValid()
{
    return GetCount() != 1;
}

// 0x10000A248 CGhostProcess::AddGhostWindow
LONG CGhostProcess::AddGhostWindow(CGhostWindow *)
{
    return InterlockedIncrement(&m_cGhosts);
}

// 0x100011EF0 CGhostProcess::~CGhostProcess
CGhostProcess::~CGhostProcess()
{
    ReleaseCurrentWerDlgOwner();
}

// 0x100011F30 CGhostProcess::SetErrorReportingHwnd
BOOL CGhostProcess::SetErrorReportingHwnd(HWND hWnd)
{
    if (!GetWindowThreadProcessId(hWnd, nullptr))
        return FALSE;

    HWND hWndGhost = nullptr;
    m_lock.Acquire();
    m_hWndWerDlg = hWnd;
    if (m_pWerDlgOwner)
        hWndGhost = m_pWerDlgOwner->GetGhostHwnd();
    m_lock.Release();
    if (hWndGhost)
        PostMessageW(hWndGhost, c_uMsgWerDlgReady, 0, 0);
    return TRUE;
}

// 0x100011FD0 CGhostProcess::MarkAsCrashedProcess
BOOL CGhostProcess::MarkAsCrashedProcess(HWND hWnd)
{
    BOOL fMarked = FALSE;
    m_lock.Acquire();
    if (!m_fEnding && !m_fReportingStarted && (!m_fHangReported || CancelHangReporting()))
    {
        ReleaseCurrentWerDlgOwner();
        m_fWerDlgHidden = FALSE;
        m_fReportingStarted = TRUE;
        m_fEnding = TRUE;
        fMarked = TRUE;
        m_hWndWerDlg = hWnd;
    }
    m_lock.Release();
    return fMarked;
}

// 0x100012060 CGhostProcess::SetCurrentWerDlgOwner
BOOL CGhostProcess::SetCurrentWerDlgOwner(CGhostWindow *pGhost)
{
    HWND hWndGhost = pGhost->GetGhostHwnd();
    if (hWndGhost && SUCCEEDED(SetWerDlgOwnerHwnd(hWndGhost)))
    {
        pGhost->AddRef();
        if (m_pWerDlgOwner)
            m_pWerDlgOwner->Release();
        m_pWerDlgOwner = pGhost;
        return TRUE;
    }
    if (pGhost == m_pWerDlgOwner)
        ReleaseCurrentWerDlgOwner();
    return FALSE;
}

// 0x1000120DC CGhostProcess::IsCurrentWerDlgOwnerValid
HRESULT CGhostProcess::IsCurrentWerDlgOwnerValid(HWND *phWndOwner)
{
    if (phWndOwner)
        *phWndOwner = nullptr;
    if (m_pWerDlgOwner)
    {
        HWND hWndGhost = m_pWerDlgOwner->GetGhostHwnd();
        if (hWndGhost && GetWindowThreadProcessId(hWndGhost, nullptr))
        {
            if (SUCCEEDED(SetWerDlgOwnerHwnd(hWndGhost)) && phWndOwner)
                *phWndOwner = hWndGhost;
            return !IsWindow(hWndGhost);
        }
        ReleaseCurrentWerDlgOwner();
    }
    return E_FAIL;
}

// 0x100012178 CGhostProcess::WerDlg_SetWindowOwner
HRESULT CGhostProcess::WerDlg_SetWindowOwner(HWND hWndOwner)
{
    if (GetWindow(m_hWndWerDlg, GW_OWNER) == hWndOwner)
        return S_OK;
    // PORT10: Windows 10's dialog leaves its owner to the DWM.
    if (WerHang::IsWin10())
        return WerHang::SetDialogOwner(m_hWndWerDlg, hWndOwner);

    DWORD_PTR dwResult;
    SendMessageTimeoutW(m_hWndWerDlg, CGhostMgr::s_uHangRepMsg, c_wpSetOwner, reinterpret_cast<LPARAM>(hWndOwner), SMTO_NORMAL, c_uOwnerTimeout,
                        &dwResult);
    return GetWindow(m_hWndWerDlg, GW_OWNER) == hWndOwner ? S_OK : E_FAIL;
}

// 0x100012218 CGhostProcess::WerDlg_ShowWindow
HRESULT CGhostProcess::WerDlg_ShowWindow(BOOL fShow)
{
    if (IsWindowVisible(m_hWndWerDlg) ? fShow : !fShow)
        return S_OK;

    // PORT10: Windows 10's dialog has other numbers for its messages, and leaves its place to the DWM too.
    if (WerHang::IsWin10())
        WerHang::ShowDialog(m_hWndWerDlg, CGhostMgr::s_uHangRepMsg, fShow);
    else
        SendMessageW(m_hWndWerDlg, CGhostMgr::s_uHangRepMsg, c_wpShow, static_cast<LPARAM>(fShow));
    if (!IsWindowVisible(m_hWndWerDlg))
        return fShow ? E_FAIL : S_OK;
    return fShow ? S_OK : E_FAIL;
}

// 0x1000122A0 CGhostProcess::WerDlg_PositionWindow
HRESULT CGhostProcess::WerDlg_PositionWindow()
{
    if (WerHang::IsWin10())
        return WerHang::PlaceDialog(m_hWndWerDlg, CGhostMgr::s_uHangRepMsg);
    return SendMessageW(m_hWndWerDlg, CGhostMgr::s_uHangRepMsg, c_wpPosition, 0) ? S_OK : E_FAIL;
}

// 0x1000122DC CGhostProcess::SetWerDlgOwnerHwnd
HRESULT CGhostProcess::SetWerDlgOwnerHwnd(HWND hWndOwner)
{
    if (!m_hWndWerDlg)
        return S_FALSE;

    HRESULT hr = E_FAIL;
    if (IsWindow(m_hWndWerDlg))
    {
        hr = WerDlg_SetWindowOwner(hWndOwner);
        if (SUCCEEDED(hr) && !hWndOwner && !m_fEnding && !m_fReportingStarted)
            WerDlg_ShowWindow(FALSE);
    }
    return hr;
}

// 0x100012354 CGhostProcess::CallReportHang
BOOL CGhostProcess::CallReportHang(HWND hWnd)
{
    m_lock.Acquire();
    DWORD dwProcessId;
    if (!m_hWndWerDlg && !m_fHangReported && !m_fEnding && !m_fReportingStarted && IsHungAppWindow(hWnd) &&
        GetWindowThreadProcessId(hWnd, &dwProcessId) && dwProcessId == m_dwProcessId && SUCCEEDED(ReportHangInternal(hWnd, 0, nullptr)))
    {
        m_fHangReported = TRUE;
    }
    BOOL fReported = m_fHangReported;
    m_lock.Release();
    return fReported;
}

// 0x1000123F4 CGhostProcess::CancelHangReporting
BOOL CGhostProcess::CancelHangReporting()
{
    if (!m_fEnding && SUCCEEDED(::CancelHangReporting(m_dwProcessId)))
    {
        m_hWndWerDlg = nullptr;
        m_fHangReported = FALSE;
        if (m_fReportingStarted)
            m_fEnding = TRUE;
        return TRUE;
    }
    return FALSE;
}

// 0x100012440 CGhostProcess::FrostSiblings
BOOL CGhostProcess::FrostSiblings()
{
    m_lock.Acquire();
    if (!m_fSiblingsFrosted)
    {
        m_fSiblingsFrosted = TRUE;
        EnumWindows(s_FrostSiblingsEnumProc, reinterpret_cast<LPARAM>(this));
    }
    m_lock.Release();
    return m_fSiblingsFrosted;
}

// 0x100012490 CGhostProcess::UnfrostSiblings
BOOL CGhostProcess::UnfrostSiblings()
{
    m_lock.Acquire();
    if (!m_fEnding && !m_fReportingStarted && m_fSiblingsFrosted)
    {
        m_fSiblingsFrosted = FALSE;
        ULONG cSiblings = m_rgSiblings.GetCount();
        ULONG i = cSiblings - 1;
        do
        {
            if (!cSiblings)
                break;
            static_cast<CGhostWindow *>(m_rgSiblings.Get(i))->DestroyGhostWindow();
            m_rgSiblings.Remove(i);
            --cSiblings;
            --i;
        } while (!m_fSiblingsFrosted);
    }
    m_lock.Release();
    return !m_fSiblingsFrosted;
}

// 0x100012538 CGhostProcess::ShowWerDlg
HRESULT CGhostProcess::ShowWerDlg(CGhostWindow *pGhost, WERDLGSHOW show)
{
    HRESULT hr = S_FALSE;
    BOOL fAct = FALSE;
    BOOL fShow = FALSE;
    BOOL fPosition = FALSE;

    m_lock.Acquire();
    if (!m_hWndWerDlg)
    {
        if (m_fHangReported)
        {
            SetCurrentWerDlgOwner(pGhost);
            if (show == WerDlgShowAndReport)
                m_fWerDlgHidden = FALSE;
        }
        else
        {
            hr = E_FAIL;
        }
    }
    else if (!IsWindow(m_hWndWerDlg))
    {
        hr = E_FAIL;
    }
    else if (m_fReportingDone)
    {
    }
    else if (m_fEnding || m_fReportingStarted)
    {
        fAct = TRUE;
        fShow = TRUE;
        if (show == WerDlgShowAndReport || !IsWerDlgVisible() || FAILED(IsCurrentWerDlgOwnerValid(nullptr)))
        {
            SetCurrentWerDlgOwner(pGhost);
            fPosition = TRUE;
        }
    }
    else if (!m_fWerDlgHidden || show == WerDlgShowAndReport || show == WerDlgTransfer)
    {
        if (show == WerDlgShowAndReport)
            m_fWerDlgHidden = FALSE;

        BOOL fOwner = IsCurrentWerDlgOwner(pGhost);
        switch (show)
        {
        case WerDlgHide:
            if (fOwner)
                fAct = TRUE;
            break;

        case WerDlgTransfer:
            fAct = TRUE;
            break;

        case WerDlgShowAndReport:
            fPosition = TRUE;
            // fall through
        case WerDlgShow:
            if (!fOwner)
            {
                fPosition = TRUE;
                if (!SetCurrentWerDlgOwner(pGhost))
                    break;
            }
            fAct = TRUE;
            fShow = TRUE;
            if (!IsWerDlgVisible())
                fPosition = TRUE;
            break;
        }
    }
    m_lock.Release();

    if (fAct && ShowAndPositionWerDlg(fShow, fPosition))
        return S_OK;
    return hr;
}

// 0x1000126BC CGhostProcess::IsWerDlgVisible
BOOL CGhostProcess::IsWerDlgVisible()
{
    BOOL fVisible = FALSE;
    m_lock.Acquire();
    if (m_hWndWerDlg)
        fVisible = IsWindowVisible(m_hWndWerDlg);
    m_lock.Release();
    return fVisible;
}

// 0x100012710 CGhostProcess::HasErrorReportingStarted
BOOL CGhostProcess::HasErrorReportingStarted()
{
    m_lock.Acquire();
    BOOL fStarted = m_fReportingStarted;
    m_lock.Release();
    return fStarted;
}

// 0x100012748 CGhostProcess::ShowAndPositionWerDlg
BOOL CGhostProcess::ShowAndPositionWerDlg(BOOL fShow, BOOL fPosition)
{
    BOOL fAct = FALSE;
    BOOL fShown = FALSE;
    HWND hWndOwner = nullptr;

    m_fInWerDlgChange = TRUE;
    m_lock.Acquire();
    if (m_hWndWerDlg && IsWindow(m_hWndWerDlg))
    {
        if (!fShow)
        {
            fAct = TRUE;
        }
        else
        {
            HRESULT hr = IsCurrentWerDlgOwnerValid(&hWndOwner);
            if (SUCCEEDED(hr) && hWndOwner)
                fAct = TRUE;
        }
        if (m_fEnding || m_fReportingStarted)
            fAct = fShow != FALSE;
    }
    m_lock.Release();

    if (fAct)
    {
        // PORT10: from Windows 10 on the dialog is placed once it is visible (dwmghost ShowAndPositionWerDlg, 10240
        // 0x180008834), when the DWM has its frame.
        const BOOL fPlace = fShow && fPosition && hWndOwner;
        if (fPlace && !WerHang::IsWin10())
            WerDlg_PositionWindow();
        if (SUCCEEDED(WerDlg_ShowWindow(fShow)))
            fShown = TRUE;
        if (fPlace && fShown && WerHang::IsWin10())
            WerDlg_PositionWindow();
    }
    m_fInWerDlgChange = FALSE;
    return fShown;
}

// 0x100012830 CGhostProcess::FlashWerDlg
BOOL CGhostProcess::FlashWerDlg()
{
    BOOL fFlashed = FALSE;
    HWND hWnd = nullptr;
    m_lock.Acquire();
    if (m_hWndWerDlg && IsWindowVisible(m_hWndWerDlg))
        hWnd = m_hWndWerDlg;
    m_lock.Release();

    if (hWnd)
    {
        if (!IsWindowEnabled(hWnd))
            EnumWindows(s_FindWerDlgOwnerEnumProc, reinterpret_cast<LPARAM>(&hWnd));
        if (hWnd)
        {
            FLASHWINFO info = {};
            info.dwFlags = FLASHW_ALL;
            info.cbSize = sizeof(info);
            info.hwnd = hWnd;
            if (!SystemParametersInfoW(SPI_GETFOREGROUNDFLASHCOUNT, 0, &info.uCount, 0))
                info.uCount = 3;
            UINT uBlink = GetCaretBlinkTime();
            info.dwTimeout = uBlink ? uBlink >> 3 : 62;
            fFlashed = FlashWindowEx(&info);
            MessageBeep(MB_OK);
            SetForegroundWindow(hWnd);
        }
    }
    return fFlashed;
}

// 0x100012950 CGhostProcess::EndProcess
BOOL CGhostProcess::EndProcess(HWND hWnd)
{
    m_lock.Acquire();
    if (!m_fEnding)
    {
        if (m_fHangReported)
            CancelHangReporting();
        if (!m_fEnding)
            m_fEnding = EndTask(hWnd, FALSE, TRUE);
    }
    m_lock.Release();
    return m_fEnding;
}

// 0x1000129BC CGhostProcess::s_FrostSiblingsEnumProc
BOOL CALLBACK CGhostProcess::s_FrostSiblingsEnumProc(HWND hWnd, LPARAM lParam)
{
    CGhostProcess *pThis = reinterpret_cast<CGhostProcess *>(lParam);
    DWORD dwProcessId;
    if (pThis->m_fSiblingsFrosted && IsWindowVisible(hWnd) && GetWindowThreadProcessId(hWnd, &dwProcessId) &&
        dwProcessId == pThis->m_dwProcessId)
    {
        HWND hWndGhost = GhostWindowFromHungWindow(hWnd);
        if (hWndGhost)
            PostMessageW(hWndGhost, WM_USER, 0, 0);
        else if ((GetWindowLongW(hWnd, GWL_STYLE) & WS_CAPTION) == WS_CAPTION)
            pThis->CreateSiblingFrostWindow(hWnd);
    }
    return pThis->m_fSiblingsFrosted;
}

// 0x100012A54 CGhostProcess::s_FindWerDlgOwnerEnumProc
BOOL CALLBACK CGhostProcess::s_FindWerDlgOwnerEnumProc(HWND hWnd, LPARAM lParam)
{
    HWND *phWnd = reinterpret_cast<HWND *>(lParam);
    if (IsWindowVisible(hWnd) && GetWindow(hWnd, GW_OWNER) == *phWnd)
    {
        *phWnd = hWnd;
        return FALSE;
    }
    return TRUE;
}

// 0x100012AA8 CGhostProcess::CreateSiblingFrostWindow
BOOL CGhostProcess::CreateSiblingFrostWindow(HWND hWnd)
{
    BOOL fCreated = FALSE;
    CGhostMgr *pMgr = CGhostMgr::GetInstance();
    if (pMgr)
    {
        GHOSTINFO info = {};
        info.dwRequest = GhostRequestSiblingFrost;
        info.hWnd = hWnd;
        info.dwThreadId = GetWindowThreadProcessId(hWnd, &info.dwProcessId);
        CGhostWindow *pGhost;
        if (info.dwThreadId && info.dwProcessId == m_dwProcessId && pMgr->HandleRequest(&info, nullptr, &pGhost))
        {
            fCreated = m_rgSiblings.Add(pGhost) != FALSE;
            pGhost->Release();
        }
        pMgr->Release();
    }
    return fCreated;
}

// 0x100012B74 CGhostProcess::HandleWerDlgMsg
BOOL CGhostProcess::HandleWerDlgMsg(WPARAM wParam, LPARAM)
{
    switch (wParam)
    {
    case 2:
        m_lock.Acquire();
        m_fReportingStarted = TRUE;
        m_fWerDlgHidden = FALSE;
        FrostSiblings();
        m_lock.Release();
        return ShowAndPositionWerDlg(TRUE, FALSE);

    case 4:
        if (!m_fReportingStarted)
        {
            m_lock.Acquire();
            m_fWerDlgHidden = TRUE;
            UnfrostSiblings();
            m_lock.Release();
        }
        return TRUE;

    case 5:
        m_lock.Acquire();
        m_fReportingDone = TRUE;
        m_fEnding = TRUE;
        m_lock.Release();
        break;
    }
    return FALSE;
}
