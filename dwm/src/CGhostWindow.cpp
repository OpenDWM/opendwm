#include "CGhostWindow.h"

#include <dwmapi.h>
#include <stddef.h>

#include "CGhostMgr.h"
#include "CGhostProcess.h"
#include "DwmImports.h"
#include "GhostGlobals.h"
#include "Globals.h"
#include "platform/Platform.h"

namespace
{
    const UINT c_uMsgFrost = WM_USER;                   // CGhostProcess::s_FrostSiblingsEnumProc
    const UINT c_uMsgDeferredActivate = WM_USER + 6;    // WM_ACTIVATE, after DefWindowProc
    const UINT_PTR c_uFadeTimerId = 100;
    const BYTE c_bFrostedOpacity = 100;
    const BYTE c_bFadeStep = 15;
    const DWORD c_dwHungDcFlags = 0x10001;              // DCX_WINDOW and DCX_USESTYLE, which the SDK does not have
    const DWORD c_dwGhostStyles = 0x86CF0000;
    const DWORD c_dwGhostExStyles = 0x085777FF;
    const DWORD c_dwTitleBarGone = STATE_SYSTEM_INVISIBLE | STATE_SYSTEM_OFFSCREEN;
    const DWORD c_dwCloseButtonGone = STATE_SYSTEM_INVISIBLE | STATE_SYSTEM_UNAVAILABLE;
}

static_assert(offsetof(WINDOWINFO, dwStyle) == 36, "WINDOWINFO layout");

// 0x100009FA0 CGhostWindow::CGhostWindow
CGhostWindow::CGhostWindow(HWND hWndHung, CGhostProcess *pProcess)
    : m_pProcess(pProcess), m_nType(1), m_state(GhostNotCreated), m_fInProcess(FALSE), m_hWndHung(hWndHung), m_hWndGhost(nullptr),
      m_dwGhostThreadId(0), m_hWndTerminateDlg(nullptr), m_hBitmap(nullptr), m_hThumbnail(0), m_fThumbnailRectPending(FALSE),
      m_uFadeTimer(0), m_bOpacity(0xFF), m_cxBitmap(0), m_cyBitmap(0), m_hIconSmall(nullptr), m_hIconBig(nullptr), m_fCanClose(FALSE),
      m_fStartButton(FALSE), m_fTray(FALSE), m_fFrosted(FALSE), m_fInSizeMove(FALSE), m_fMinimized(FALSE), m_fWarningAdded(FALSE)
{
    memset(&m_hungInfo, 0, sizeof(m_hungInfo));
    m_hungInfo.cbSize = sizeof(m_hungInfo);
    m_pProcess->AddRef();
}

// 0x1000080D8 CGhostWindow::~CGhostWindow
CGhostWindow::~CGhostWindow()
{
    if (m_fInProcess)
        RemoveGhostFromProcess();
    if (m_hBitmap)
        DeleteObject(m_hBitmap);
    if (m_hIconSmall)
        DestroyIcon(m_hIconSmall);
    if (m_hIconBig)
        DestroyIcon(m_hIconBig);
    if (m_hWndTerminateDlg)
        DestroyWindow(m_hWndTerminateDlg);
    m_pProcess->Release();
}

// 0x100007DE0 CGhostWindow::s_GhostWndProc
LRESULT CALLBACK CGhostWindow::s_GhostWndProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    CGhostWindow *pThis = reinterpret_cast<CGhostWindow *>(GetWindowLongPtrW(hWnd, 0));
    if (uMsg == WM_CREATE)
    {
        LONG_PTR lpThis = reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW *>(lParam)->lpCreateParams);
        if (lpThis)
        {
            SetWindowLongPtrW(hWnd, 0, lpThis);
            if (GetWindowLongPtrW(hWnd, 0) == lpThis)
                return reinterpret_cast<CGhostWindow *>(lpThis)->GhostWndProcWorker(hWnd, uMsg, wParam, lParam);
        }
        return -1;
    }

    if (pThis)
    {
        if (uMsg == WM_DESTROY)
            SetWindowLongPtrW(hWnd, 0, 0);
        return pThis->GhostWndProcWorker(hWnd, uMsg, wParam, lParam);
    }
    return DefWindowProcW(hWnd, uMsg, wParam, lParam);
}

// 0x100007E90 CGhostWindow::GhostWndProcWorker
LRESULT CGhostWindow::GhostWndProcWorker(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    switch (uMsg)
    {
    case WM_DESTROY:
        CleanupGhost();
        return 0;

    case WM_SIZE:
        if (wParam == SIZE_MINIMIZED)
        {
            m_fMinimized = TRUE;
        }
        else if (wParam == SIZE_RESTORED || wParam == SIZE_MAXIMIZED)
        {
            m_fMinimized = FALSE;
            if (m_fThumbnailRectPending)
                UpdateThumbnailRect();
        }
        return 0;

    case WM_ACTIVATE:
    {
        GHOSTSTATE state = GetState();
        WORD wState = LOWORD(wParam);
        if (wState == WA_INACTIVE)
        {
            if (state == GhostActive)
                HandleActivate(WA_INACTIVE, reinterpret_cast<HWND>(lParam));
        }
        else if ((wState == WA_ACTIVE || wState == WA_CLICKACTIVE) && (state == GhostActive || state == GhostCreating))
        {
            PostMessageW(hWnd, c_uMsgDeferredActivate, wParam, lParam);
        }
        break;
    }

    case WM_PAINT:
    {
        PAINTSTRUCT paint;
        HDC hdc = BeginPaint(hWnd, &paint);
        if (hdc)
            PaintGhost(hdc, &paint.rcPaint);
        EndPaint(hWnd, &paint);
        return 0;
    }

    case WM_CLOSE:
        if (GetState() == GhostActive)
        {
            if (m_pProcess->HasErrorReportingStarted())
            {
                if (SUCCEEDED(ShowErrorReportingDlg(WerDlgShow)))
                    m_pProcess->FlashWerDlg();
            }
            else
            {
                HandleClose();
            }
        }
        return 0;

    case WM_ERASEBKGND:
    {
        RECT rc;
        if (GetClientRect(hWnd, &rc))
        {
            FillRect(reinterpret_cast<HDC>(wParam), &rc, static_cast<HBRUSH>(GetStockObject(m_hThumbnail ? BLACK_BRUSH : WHITE_BRUSH)));
            return 1;
        }
        return 0;
    }

    case WM_SHOWWINDOW:
        if (!wParam && GetState() == GhostActive)
            m_pProcess->NotifyHideGhost(this);
        return 0;

    case WM_WINDOWPOSCHANGING:
        if (lParam)
        {
            WINDOWPOS *pPos = reinterpret_cast<WINDOWPOS *>(lParam);
            if (!m_fMinimized)
                pPos->flags |= SWP_NOSIZE;
            if (m_fTray && GetState() == GhostActive)
                pPos->flags |= SWP_NOZORDER;
        }
        break;

    case WM_WINDOWPOSCHANGED:
        if (lParam && !m_fMinimized && (reinterpret_cast<WINDOWPOS *>(lParam)->flags & SWP_SHOWWINDOW) && m_fThumbnailRectPending)
            UpdateThumbnailRect();
        break;

    case WM_KEYDOWN:
    case WM_LBUTTONDOWN:
    case WM_RBUTTONDOWN:
        if (GetState() == GhostActive)
        {
            if (m_pProcess->HasErrorReportingStarted())
            {
                ShowErrorReportingDlg(WerDlgShow);
                m_pProcess->FlashWerDlg();
            }
            else
            {
                HandleButtonOrKeyDown(uMsg, wParam, lParam);
            }
        }
        break;

    case WM_SYSCOMMAND:
        switch (wParam & ~static_cast<WPARAM>(0xF))
        {
        case SC_SIZE:
        case SC_MAXIMIZE:
            return 0;
        case SC_MOVE:
            if (IsWindowRectGreaterOrEqualToWorkArea(hWnd) && IsZoomed(hWnd))
                return 0;
            break;
        case SC_MINIMIZE:
            m_fMinimized = TRUE;
            break;
        case SC_RESTORE:
            if (!IsIconic(hWnd))
                return 0;
            break;
        }
        break;

    case WM_TIMER:
        if (wParam == m_uFadeTimer)
        {
            if (m_bOpacity <= c_bFrostedOpacity)
            {
                KillTimer(hWnd, c_uFadeTimerId);
                m_uFadeTimer = 0;
            }
            else
            {
                BYTE bNext = static_cast<BYTE>(m_bOpacity - c_bFadeStep);
                DWM_THUMBNAIL_PROPERTIES properties = {};
                properties.dwFlags = DWM_TNP_OPACITY;
                m_bOpacity = bNext > c_bFrostedOpacity ? bNext : c_bFrostedOpacity;
                properties.opacity = m_bOpacity;
                DwmUpdateThumbnailProperties(m_hThumbnail, &properties);
            }
        }
        return 0;

    case WM_ENTERSIZEMOVE:
        m_fInSizeMove = TRUE;
        return 0;

    case WM_EXITSIZEMOVE:
        m_fInSizeMove = FALSE;
        if (GetState() == GhostActive && ShowErrorReportingDlg(WerDlgShow) == S_OK)
            m_pProcess->FrostSiblings();
        return 0;

    case c_uMsgFrost:
        if (GetState() == GhostActive)
            FrostBitmap();
        return 0;

    case c_uMsgDeferredActivate:
        if (GetState() == GhostActive && !m_fMinimized)
        {
            if (m_pProcess->HasErrorReportingStarted())
            {
                if (LOWORD(wParam) == WA_ACTIVE || LOWORD(wParam) == WA_CLICKACTIVE)
                    ShowErrorReportingDlg(WerDlgShow);
            }
            else
            {
                HandleActivate(LOWORD(wParam), reinterpret_cast<HWND>(lParam));
            }
        }
        return 0;

    case c_uMsgWerDlgReady:
        if (GetState() == GhostActive && ShowErrorReportingDlg(WerDlgShowAndReport) == S_OK)
            m_pProcess->FrostSiblings();
        return 0;

    default:
        if (GetState() == GhostActive && CGhostMgr::s_uHangRepMsg && uMsg == CGhostMgr::s_uHangRepMsg)
        {
            OnWerDlgMsg(wParam, lParam);
            return 0;
        }
        break;
    }
    return DefWindowProcW(hWnd, uMsg, wParam, lParam);
}

// 0x100007F90 CGhostWindow::GetState
GHOSTSTATE CGhostWindow::GetState() const
{
    return m_state;
}

// 0x100007FC0 CGhostWindow::SetState
GHOSTSTATE CGhostWindow::SetState(GHOSTSTATE state)
{
    GHOSTSTATE stateOld = m_state;
    m_state = state;
    return stateOld;
}

// 0x1000083BC CGhostWindow::CleanupGhost
void CGhostWindow::CleanupGhost()
{
    m_hWndGhost = nullptr;
    SetState(GhostDestroyed);
    m_pProcess->NotifyHideGhost(this);
    if (m_fInProcess)
        RemoveGhostFromProcess();
    PostThreadMessageW(GetCurrentThreadId(), 0, 0, 0);
}

// 0x1000084BC CGhostWindow::RemoveGhostFromProcess
BOOL CGhostWindow::RemoveGhostFromProcess()
{
    m_fInProcess = FALSE;
    m_pProcess->RemoveGhostWindow(this);
    return !m_fInProcess;
}

// 0x100008720 CGhostWindow::PaintGhost
void CGhostWindow::PaintGhost(HDC hdc, const RECT *prcPaint)
{
    BOOL fFill;
    if (m_hThumbnail)
    {
        fFill = m_fFrosted;
    }
    else
    {
        fFill = TRUE;
        HDC hdcBitmap;
        if (m_hBitmap && (hdcBitmap = CreateCompatibleDC(hdc)) != nullptr)
        {
            HGDIOBJ hOld = SelectObject(hdcBitmap, m_hBitmap);
            BOOL fCopied = BitBlt(hdc, 0, 0, m_cxBitmap, m_cyBitmap, hdcBitmap, 0, 0, SRCCOPY);
            SelectObject(hdcBitmap, hOld);
            DeleteDC(hdcBitmap);
            if (fCopied)
                fFill = FALSE;
        }
    }
    if (fFill)
        FillRect(hdc, prcPaint, static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH)));
}

// 0x100009044 CGhostWindow::CreateGhostWindow
BOOL CGhostWindow::CreateGhostWindow()
{
    if (GetState() == GhostNotCreated && GetWindowInfo(m_hWndHung, &m_hungInfo))
    {
        TITLEBARINFO titleBar = {};
        POINT rgPoint[2];
        memcpy(rgPoint, &m_hungInfo.rcWindow, sizeof(rgPoint));
        BOOL fNoCaption = FALSE;
        // PORT10: later builds give our per-monitor-aware dwm.exe pixels, which 10240's LogicalToPhysicalPoint would scale
        // once more for a window of another awareness (docs/dpi-plan.md).
        if (Platform::IsWin7())
        {
            LogicalToPhysicalPoint(m_hWndHung, &rgPoint[0]);
            LogicalToPhysicalPoint(m_hWndHung, &rgPoint[1]);
        }

        WCHAR szTitle[256];
        InternalGetWindowText(m_hWndHung, szTitle, ARRAYSIZE(szTitle));
        DWORD dwStyle = m_hungInfo.dwStyle & c_dwGhostStyles;
        DWORD dwExStyle = m_hungInfo.dwExStyle & c_dwGhostExStyles;
        titleBar.cbSize = sizeof(titleBar);
        if (GetTitleBarInfo(m_hWndHung, &titleBar))
        {
            if (titleBar.rgstate[0] & c_dwTitleBarGone)
                fNoCaption = TRUE;
            else if (!(titleBar.rgstate[5] & c_dwCloseButtonGone))
                m_fCanClose = TRUE;
        }

        HWND hWndOwner = reinterpret_cast<HWND>(GetWindowLongPtrW(m_hWndHung, GWLP_HWNDPARENT));
        HWND hWndParent = hWndOwner ? GhostWindowFromHungWindow(hWndOwner) : nullptr;
        m_hWndGhost = CreateWindowExW(dwExStyle, L"Ghost", szTitle, dwStyle, rgPoint[0].x, rgPoint[0].y, rgPoint[1].x - rgPoint[0].x,
                                      rgPoint[1].y - rgPoint[0].y, hWndParent, nullptr, nullptr, this);
        if (m_hWndGhost)
        {
            m_dwGhostThreadId = GetWindowThreadProcessId(m_hWndGhost, nullptr);
            if (CGhostMgr::s_uHangRepMsg)
                ChangeWindowMessageFilterEx(m_hWndGhost, CGhostMgr::s_uHangRepMsg, MSGFLT_ALLOW, nullptr);
            SetState(GhostCreating);
            if (fNoCaption)
            {
                int nStyle = static_cast<int>(GetWindowLongPtrW(m_hWndGhost, GWL_STYLE));
                if (nStyle & WS_CAPTION)
                {
                    SetWindowLongPtrW(m_hWndGhost, GWL_STYLE, nStyle & ~WS_CAPTION);
                    SetWindowPos(m_hWndGhost, nullptr, 0, 0, 0, 0, SWP_NOSIZE | SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED | SWP_NOOWNERZORDER);
                }
            }
            GetHungWindowStuff();
            if (RegisterGhost(m_hWndGhost, m_hWndHung) && GetState() == GhostCreating)
            {
                SetState(GhostActive);
                return TRUE;
            }
        }
    }
    DestroyGhostWindow();
    return FALSE;
}

// 0x100009390 CGhostWindow::GetHungWindowStuff
BOOL CGhostWindow::GetHungWindowStuff()
{
    BOOL fResult = FALSE;
    BOOL fComposition = FALSE;
    BOOL fCopy = TRUE;

    m_fStartButton = IsStartButtonWindow(m_hWndHung);
    m_fTray = IsTrayWindow(m_hWndHung);
    DwmIsCompositionEnabled(&fComposition);
    if (fComposition && !m_fStartButton && SUCCEEDED(DwmpRegisterThumbnail(m_hWndGhost, m_hWndHung, TRUE, 0, &m_hThumbnail)))
    {
        DWM_THUMBNAIL_PROPERTIES properties = {};
        properties.dwFlags = DWM_TNP_OPACITY | DWM_TNP_VISIBLE;
        properties.opacity = 0xFF;
        properties.fVisible = TRUE;
        if (SUCCEEDED(DwmUpdateThumbnailProperties(m_hThumbnail, &properties)))
        {
            m_fThumbnailRectPending = TRUE;
            fResult = TRUE;
            goto Icons;
        }
    }

    RECT rcClient;
    if (!IsIconic(m_hWndHung) && GetExtendedClientRect(m_hWndHung, m_hungInfo.dwStyle, m_hungInfo.dwExStyle, &rcClient))
    {
        m_cxBitmap = rcClient.right - rcClient.left;
        m_cyBitmap = rcClient.bottom - rcClient.top;
        m_hBitmap = CreateAlphaBitmap(m_cxBitmap, m_cyBitmap);
        if (m_hBitmap)
        {
            const BOOL fStartButton = m_fStartButton;
            HDC hdcHung = GetDCEx(fStartButton ? nullptr : m_hWndHung, nullptr, c_dwHungDcFlags);
            if (hdcHung)
            {
                HRGN hrgnVisible = nullptr;
                if (!fComposition && !fStartButton)
                {
                    hrgnVisible = CreateRectRgn(0, 0, 0, 0);
                    if (hrgnVisible)
                    {
                        RECT rcBox;
                        if (!GetRandomRgn(hdcHung, hrgnVisible, SYSRGN) || GetRgnBox(hrgnVisible, &rcBox) == NULLREGION)
                        {
                            fCopy = FALSE;
                        }
                        else
                        {
                            OffsetRgn(hrgnVisible, -m_hungInfo.rcWindow.left, -m_hungInfo.rcWindow.top);
                            HRGN hrgnUpdate = CreateRectRgn(0, 0, 0, 0);
                            if (hrgnUpdate)
                            {
                                if (GetUpdateRgn(m_hWndHung, hrgnUpdate, FALSE) != NULLREGION)
                                {
                                    OffsetRgn(hrgnUpdate, m_hungInfo.rcClient.left - m_hungInfo.rcWindow.left,
                                              m_hungInfo.rcClient.top - m_hungInfo.rcWindow.top);
                                    if (CombineRgn(hrgnVisible, hrgnVisible, hrgnUpdate, RGN_DIFF) == NULLREGION)
                                        fCopy = FALSE;
                                }
                                DeleteObject(hrgnUpdate);
                            }
                        }
                    }
                }

                if (fCopy)
                {
                    HDC hdcBitmap = CreateCompatibleDC(hdcHung);
                    if (hdcBitmap)
                    {
                        HGDIOBJ hOld = SelectObject(hdcBitmap, m_hBitmap);
                        if (hrgnVisible)
                        {
                            RECT rcFill = {0, 0, m_cxBitmap, m_cyBitmap};
                            FillRect(hdcBitmap, &rcFill, GetSysColorBrush(COLOR_WINDOW));
                            OffsetRgn(hrgnVisible, -rcClient.left, -rcClient.top);
                            SelectClipRgn(hdcBitmap, hrgnVisible);
                        }
                        if (fStartButton)
                            OffsetRect(&rcClient, m_hungInfo.rcWindow.left, m_hungInfo.rcWindow.top);
                        fResult = BitBlt(hdcBitmap, 0, 0, m_cxBitmap, m_cyBitmap, hdcHung, rcClient.left, rcClient.top, SRCCOPY | CAPTUREBLT);
                        SelectObject(hdcBitmap, hOld);
                        DeleteDC(hdcBitmap);
                    }
                }

                if (hrgnVisible)
                    DeleteObject(hrgnVisible);
                ReleaseDC(m_hWndHung, hdcHung);
            }
            if (!fResult)
            {
                DeleteObject(m_hBitmap);
                m_hBitmap = nullptr;
            }
        }
    }

Icons:
    m_hIconSmall = InternalGetWindowIcon(m_hWndHung, ICON_SMALL);
    if (m_hIconSmall)
        SendMessageW(m_hWndGhost, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(m_hIconSmall));
    m_hIconBig = InternalGetWindowIcon(m_hWndHung, ICON_BIG);
    if (m_hIconBig)
        SendMessageW(m_hWndGhost, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(m_hIconBig));
    return fResult;
}

// 0x10000A158 CGhostWindow::DestroyGhostWindow
BOOL CGhostWindow::DestroyGhostWindow()
{
    switch (GetState())
    {
    case GhostNotCreated:
        SetState(GhostDestroyed);
        break;

    case GhostCreating:
    case GhostActive:
        SetState(GhostDestroying);
        // fall through
    case GhostDestroying:
        if (DestroyWindow(m_hWndGhost) && GetState() != GhostDestroyed)
            CleanupGhost();
        break;

    case GhostDestroyed:
        break;

    default:
        return GetState() == GhostDestroyed;
    }

    if (m_dwGhostThreadId)
        PostThreadMessageW(m_dwGhostThreadId, 0, 0, 0);
    return GetState() == GhostDestroyed;
}

// 0x10000A1E0 CGhostWindow::RegisterGhost
BOOL CGhostWindow::RegisterGhost(HWND hWndGhost, HWND hWndHung)
{
    BOOL fRegistered = RegisterGhostWindow(hWndGhost, hWndHung);
    if (fRegistered)
        AddGhostToProcess();
    return fRegistered;
}

// 0x10000A220 CGhostWindow::AddGhostToProcess
BOOL CGhostWindow::AddGhostToProcess()
{
    m_fInProcess = TRUE;
    m_pProcess->AddGhostWindow(this);
    return m_fInProcess;
}

// 0x1000113C0 CGhostWindow::GetGhostHwnd
HWND CGhostWindow::GetGhostHwnd()
{
    return GetState() == GhostActive ? m_hWndGhost : nullptr;
}

// 0x1000113E4 CGhostWindow::HandleButtonOrKeyDown
BOOL CGhostWindow::HandleButtonOrKeyDown(UINT, WPARAM, LPARAM)
{
    FrostBitmap();
    if (ShowErrorReportingDlg(m_fCanClose ? WerDlgShow : WerDlgShowAndReport) == S_OK)
        m_pProcess->FrostSiblings();
    return TRUE;
}

// 0x100011428 CGhostWindow::HandleActivate
BOOL CGhostWindow::HandleActivate(WORD wState, HWND hWndOther)
{
    if (wState == WA_INACTIVE)
    {
        if ((!hWndOther || GetWindow(hWndOther, GW_OWNER) != m_hWndGhost) && !m_pProcess->IsInWerDlgChange())
        {
            HWND hWndHung = HungWindowFromGhostWindow(hWndOther);
            DWORD dwProcessId;
            if ((!hWndHung || !GetWindowThreadProcessId(hWndHung, &dwProcessId) || dwProcessId != m_pProcess->GetProcessId()) &&
                ShowErrorReportingDlg(WerDlgHide) == S_OK)
            {
                m_pProcess->UnfrostSiblings();
            }
        }
    }
    else if (wState == WA_ACTIVE || wState == WA_CLICKACTIVE)
    {
        AddWarningText();
        if (ShowErrorReportingDlg(WerDlgShow) == S_OK)
            m_pProcess->FrostSiblings();
    }
    return TRUE;
}

// 0x1000114F0 CGhostWindow::HandleClose
BOOL CGhostWindow::HandleClose()
{
    HRESULT hr = E_FAIL;
    if (!IsErrorReportingDlgVisible())
    {
        hr = ShowErrorReportingDlg(WerDlgShowAndReport);
        if (hr == S_OK)
            m_pProcess->FrostSiblings();
        if (SUCCEEDED(hr))
            return TRUE;
    }
    if (m_pProcess->EndProcess(m_hWndHung))
        hr = S_OK;
    return SUCCEEDED(hr);
}

// 0x100011560 CGhostWindow::OnWerDlgMsg
BOOL CGhostWindow::OnWerDlgMsg(WPARAM wParam, LPARAM lParam)
{
    if (GetState() == GhostActive)
    {
        switch (wParam)
        {
        case 2:
        case 4:
        case 5:
            return m_pProcess->HandleWerDlgMsg(wParam, lParam);

        case 3:
            if (!m_pProcess->HasErrorReportingStarted())
                return HandleActivate(WA_INACTIVE, reinterpret_cast<HWND>(lParam));
            break;
        }
    }
    return FALSE;
}

// 0x1000115D8 CGhostWindow::UpdateThumbnailRect
BOOL CGhostWindow::UpdateThumbnailRect()
{
    POINT ptClient = {0, 0};
    RECT rcWindow;
    if (GetWindowRect(m_hWndGhost, &rcWindow) && ClientToScreen(m_hWndGhost, &ptClient))
    {
        DWM_THUMBNAIL_PROPERTIES properties = {};
        int dx = ptClient.x - rcWindow.left;
        int dy = ptClient.y - rcWindow.top;
        SIZE sizeSource;
        // PORT10: 10240's win32k gives a ghost the DPI awareness of its hung window (xxxShowGhostWindow 0x1C0106E50), so
        // the ghost's rectangle is in that window's coordinates. The source's size is in pixels: the ghost keeps its own.
        const bool fHungWindowDpi = !Platform::IsWin7() && Platform::GetOsBuild() < Platform::c_build19041;
        if (fHungWindowDpi || FAILED(DwmQueryThumbnailSourceSize(m_hThumbnail, &sizeSource)))
        {
            properties.rcDestination.right = rcWindow.right - rcWindow.left;
            properties.rcDestination.bottom = rcWindow.bottom - rcWindow.top;
        }
        else
        {
            properties.rcDestination.right = sizeSource.cx;
            properties.rcDestination.bottom = sizeSource.cy;
            if (rcWindow.right - rcWindow.left != sizeSource.cx || rcWindow.bottom - rcWindow.top != sizeSource.cy)
                SetWindowPos(m_hWndGhost, nullptr, 0, 0, sizeSource.cx, sizeSource.cy,
                             SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOSENDCHANGING);
        }
        OffsetRect(&properties.rcDestination, -dx, -dy);
        properties.dwFlags = DWM_TNP_RECTDESTINATION;
        if (SUCCEEDED(DwmUpdateThumbnailProperties(m_hThumbnail, &properties)))
            m_fThumbnailRectPending = FALSE;
    }
    return !m_fThumbnailRectPending;
}

// 0x100011730 CGhostWindow::ShowErrorReportingDlg
HRESULT CGhostWindow::ShowErrorReportingDlg(WERDLGSHOW show)
{
    if (GetState() != GhostActive)
        return S_FALSE;
    if (show == WerDlgShowAndReport)
        m_pProcess->CallReportHang(m_hWndHung);

    switch (show)
    {
    case WerDlgHide:
    case WerDlgTransfer:
        return m_pProcess->ShowWerDlg(this, show);

    case WerDlgShow:
    case WerDlgShowAndReport:
        if (m_pProcess->HasErrorReportingStarted() || !m_fInSizeMove)
        {
            HRESULT hr = m_pProcess->ShowWerDlg(this, show);
            if (FAILED(hr) && show == WerDlgShowAndReport && m_nType == 1)
                return ShowTerminateDlg();
            return hr;
        }
        return S_FALSE;
    }
    return E_FAIL;
}

// 0x1000117E4 CGhostWindow::IsErrorReportingDlgVisible
BOOL CGhostWindow::IsErrorReportingDlgVisible()
{
    if (m_hWndTerminateDlg)
        return IsWindowVisible(m_hWndTerminateDlg);
    return m_pProcess->IsWerDlgVisible();
}

// 0x100011810 CGhostWindow::FrostBitmap
BOOL CGhostWindow::FrostBitmap()
{
    BOOL fResult = FALSE;
    if (m_fFrosted || m_fStartButton || m_fTray)
        return FALSE;

    m_fFrosted = TRUE;
    if (m_hThumbnail)
    {
        m_uFadeTimer = SetTimer(m_hWndGhost, c_uFadeTimerId, 20, nullptr);
        if (m_uFadeTimer)
        {
            fResult = TRUE;
        }
        else
        {
            DWM_THUMBNAIL_PROPERTIES properties = {};
            properties.dwFlags = DWM_TNP_OPACITY;
            properties.opacity = c_bFrostedOpacity;
            fResult = SUCCEEDED(DwmUpdateThumbnailProperties(m_hThumbnail, &properties));
        }
    }
    else
    {
        if (!m_hBitmap)
            return FALSE;
        HDC hdcFrost = CreateCompatibleDC(nullptr);
        if (!hdcFrost)
            return FALSE;

        HBITMAP hBitmapFrost = CreateAlphaBitmap(m_cxBitmap, m_cyBitmap);
        if (hBitmapFrost)
        {
            HGDIOBJ hOld = SelectObject(hdcFrost, hBitmapFrost);
            RECT rc = {0, 0, m_cxBitmap, m_cyBitmap};
            if (FillRect(hdcFrost, &rc, static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH))))
            {
                HDC hdcSource = CreateCompatibleDC(nullptr);
                if (hdcSource)
                {
                    HGDIOBJ hOldSource = SelectObject(hdcSource, m_hBitmap);
                    const BLENDFUNCTION blend = {AC_SRC_OVER, 0, c_bFrostedOpacity, 0};
                    fResult = GdiAlphaBlend(hdcFrost, 0, 0, m_cxBitmap, m_cyBitmap, hdcSource, 0, 0, m_cxBitmap, m_cyBitmap, blend);
                    SelectObject(hdcSource, hOldSource);
                    DeleteDC(hdcSource);
                }
            }
            SelectObject(hdcFrost, hOld);
            if (fResult)
            {
                DeleteObject(m_hBitmap);
                m_hBitmap = hBitmapFrost;
            }
            else
            {
                DeleteObject(hBitmapFrost);
            }
        }
        DeleteDC(hdcFrost);
    }

    if (fResult)
    {
        InvalidateRect(m_hWndGhost, nullptr, FALSE);
        UpdateWindow(m_hWndGhost);
    }
    return fResult;
}

// 0x100011A90 CGhostWindow::AddWarningText
// String 0x2EE of user32 is " (Not Responding)".
BOOL CGhostWindow::AddWarningText()
{
    if (!m_fWarningAdded)
    {
        WCHAR szTitle[256];
        WCHAR szWarning[256];
        if (GetWindowTextW(m_hWndGhost, szTitle, ARRAYSIZE(szTitle)) &&
            LoadStringW(GetModuleHandleW(L"user32.dll"), 0x2EE, szWarning, ARRAYSIZE(szWarning)) &&
            SUCCEEDED(StringCchCatW(szTitle, ARRAYSIZE(szTitle), szWarning)))
        {
            m_fWarningAdded = SetWindowTextW(m_hWndGhost, szTitle);
        }
    }
    return m_fWarningAdded;
}

// 0x100011B54 CGhostWindow::s_TerminateDlgProc
INT_PTR CALLBACK CGhostWindow::s_TerminateDlgProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    CGhostWindow *pThis = reinterpret_cast<CGhostWindow *>(GetWindowLongPtrW(hWnd, GWLP_USERDATA));
    if (uMsg == WM_INITDIALOG)
    {
        pThis = reinterpret_cast<CGhostWindow *>(lParam);
        if (!pThis)
            return 0;
        SetWindowLongPtrW(hWnd, GWLP_USERDATA, lParam);
    }

    if (pThis)
    {
        if (uMsg == WM_DESTROY)
            SetWindowLongPtrW(hWnd, GWLP_USERDATA, 0);
        return pThis->TerminateDlgProcWorker(hWnd, uMsg, wParam);
    }
    return 0;
}

// 0x100011C00 CGhostWindow::TerminateDlgProcWorker
LRESULT CGhostWindow::TerminateDlgProcWorker(HWND hWnd, UINT uMsg, WPARAM wParam)
{
    switch (uMsg)
    {
    case WM_DESTROY:
        m_hWndTerminateDlg = nullptr;
        return 0;

    case WM_INITDIALOG:
        return 1;

    case WM_COMMAND:
        if (LOWORD(wParam) == IDOK)
            m_pProcess->EndProcess(m_hWndHung);
        else if (LOWORD(wParam) != IDCANCEL)
            return 0;
        DestroyWindow(hWnd);
        return 1;
    }
    return 0;
}

// 0x100011C70 CGhostWindow::ShowTerminateDlg
HRESULT CGhostWindow::ShowTerminateDlg()
{
    HRESULT hr = E_FAIL;
    if (!m_hWndTerminateDlg)
    {
        m_hWndTerminateDlg = CreateDialogParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1000), m_hWndGhost, s_TerminateDlgProc,
                                                reinterpret_cast<LPARAM>(this));
        if (!m_hWndTerminateDlg)
            hr = HRESULT_FROM_WIN32(GetLastError());
    }
    if (m_hWndTerminateDlg && ShowWindow(m_hWndTerminateDlg, SW_SHOW))
        return S_OK;
    return hr;
}
