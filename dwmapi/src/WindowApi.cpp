// docs/Globals.md section 9: the exports that keep per-window state or carry bulk data: the frame, caption buttons, blur
// behind, iconic bitmaps (layer 6). Payloads: Messages.h, docs/dwmapi.md section 4.

#include "WindowApi.h"

#include "Exports.h"

#include <string.h>

#include "ApiCommon.h"
#include "CApiPortClient.h"
#include "CDwmHwndData.h"
#include "LocalApi.h"
#include "Messages.h"
#include "Win32kPrivate.h"
#include "platform/Platform.h"
#include "protocol/OpenDwmProtocol.h"

namespace
{
    // What GetObjectW returns for a DIB section: sizeof(DIBSECTION).
    const int c_cbDibSection = 104;

    // |x| as the original computes it (cdq, xor, sub): INT_MIN stays INT_MIN.
    LONG Abs32(LONG x)
    {
        ULONG uSign = (ULONG)(x >> 31);
        return (LONG)(((ULONG)x ^ uSign) - uSign);
    }

    // The section size of a cx by cy 32-bpp bitmap: 32 * cx * cy / 8 in 32-bit signed arithmetic, which wraps.
    int IconicBitmapSize(LONG cx, LONG cy)
    {
        return (int)(((ULONG)cy * (ULONG)cx) << 5) / 8;
    }

    // A per-call client with a section of cb bytes (docs/dwmapi.md section 3.1), or null.
    CApiPortClient *NewSectionClient(UINT cb)
    {
        return HeapNew<CApiPortClient>(cb);
    }

    // ~CApiPortClient, then g_pProcessHeap->Free (CApiPortClient's operator delete), as the original.
    void DeleteSectionClient(CApiPortClient *pClient)
    {
        delete pClient;
    }
}

// 0x7FF70F63430 DwmExtendFrameIntoClientArea
// #135: a top-level window (line 0x23); 0x40000019 with the margins, which are not validated (line 0x2E). When the DWM
// accepts, the margins are stored in the window's CDwmHwndData (line 0x37) for DwmDefWindowProc. pMarInset is read
// without a null check, once for the message and once for the element.
HRESULT WINAPI DwmExtendFrameIntoClientArea(HWND hWnd, const MARGINS *pMarInset)
{
    HRESULT hr;
    ApiEventStart(ApiExtendFrameIntoClientArea_Start);
    if (!IsTopLevelWindow(hWnd))
    {
        hr = E_INVALIDARG;
        CheckApiHR(c_rgApiListArgs, hr, 0x23);
    }
    else
    {
        DWM_EXTEND_FRAME_INTO_CLIENT_AREA message = {};
        message.uCommand = DWMCMD_EXTEND_FRAME_INTO_CLIENT_AREA;
        message.margins = *pMarInset;
        message.hwnd = hWnd;
        LONG hrReply = 0;
        hr = g_PortClient.SendRequest(&message, sizeof(message), &hrReply, nullptr, 0);
        if (FAILED(hr))
        {
            CheckApiHR(c_rgApiListArgs, hr, 0x2E);
        }
        else if (SUCCEEDED(hr = hrReply))
        {
            EnterCriticalSection(CDwmHwndData::s_cs);
            CDwmHwndData *pData;
            hr = CDwmHwndData::InsertElement(hWnd, &pData);
            if (FAILED(hr))
                CheckApiHR(c_rgApiListArgs, hr, 0x37);
            else
                pData->m_margins = *pMarInset;
            LeaveCriticalSection(CDwmHwndData::s_cs);
        }
    }
    ApiEventStop(ApiExtendFrameIntoClientArea_Stop, hr);
    return hr;
}

typedef BOOL(WINAPI *PFN_LogicalToPhysicalPoint)(HWND hWnd, POINT *ppt);     // and its ForPerMonitorDPI

// 0x7FF70F641E0 DwmDefWindowProc
// #116: the caption buttons of a window whose frame was extended. WM_NCHITTEST (without a capture) and WM_NCLBUTTONDOWN,
// with composition on and margins stored for the window: if the window's frame top is its client top and the point is
// within the top margin (or the margin is negative), udwm is asked (0x40000017, the point in physical coordinates). For
// WM_NCHITTEST an answer of HTMINBUTTON, HTMAXBUTTON, HTCLOSE or HTHELP is the result, and the mouse is tracked to its
// leaving the non-client area. WM_NCMOUSELEAVE and WM_MOUSELEAVE tell udwm (0x4000001A, async). Returns whether the
// message was handled. No checks of its own, no captures, no ETW.
BOOL WINAPI DwmDefWindowProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam, LRESULT *plResult)
{
    BOOL fHandled = FALSE;
    BOOL fEnabled;
    if (msg == WM_NCHITTEST || msg == WM_NCLBUTTONDOWN)
    {
        if (FAILED(DwmIsCompositionEnabled(&fEnabled)) || !fEnabled || (msg == WM_NCHITTEST && GetCapture()))
            return FALSE;

        MARGINS margins = {};
        EnterCriticalSection(CDwmHwndData::s_cs);
        CDwmHwndData *pData = CDwmHwndData::FindElement(hWnd);
        if (pData)
            margins = pData->m_margins;
        LeaveCriticalSection(CDwmHwndData::s_cs);

        WINDOWINFO wi;
        wi.cbSize = sizeof(wi);
        memset(&wi.rcWindow, 0, sizeof(wi) - offsetof(WINDOWINFO, rcWindow));
        if (!pData || !GetWindowInfo(hWnd, &wi))
            return FALSE;

        POINT pt = {(SHORT)LOWORD(lParam), (SHORT)HIWORD(lParam)};
        POINT ptClient = {wi.rcClient.left, wi.rcClient.top};
        // PORT10: the DWM takes pixels; the comparisons below are in the window's own coordinates (19041's dwmapi likewise).
        POINT ptScreen = pt;
        PFN_LogicalToPhysicalPoint pfnToPhysical =
            PLATFORM_CALL(LogicalToPhysicalPointForPerMonitorDPI, PFN_LogicalToPhysicalPoint);
        if (pfnToPhysical)
        {
            pfnToPhysical(hWnd, &ptScreen);
        }
        else if (!IsProcessDPIAware())
        {
            LogicalToPhysicalPoint(hWnd, &pt);
            LogicalToPhysicalPoint(hWnd, &ptClient);
            ptScreen = pt;
        }
        if (wi.rcWindow.top != wi.rcClient.top)
            return FALSE;
        if (margins.cyTopHeight >= 0 && pt.y > (LONG)((ULONG)margins.cyTopHeight + (ULONG)ptClient.y))
            return FALSE;

        DWM_HIT_TEST_QUERY message = {};
        message.uCommand = DWMCMD_HIT_TEST_QUERY;
        message.pt = ptScreen;
        message.hwnd = hWnd;
        message.msg = msg;
        message.wParam = wParam;
        message.lParam = lParam;
        message.iReserved = -2;
        LONG hrReply;
        if (FAILED(g_PortClient.SendRequest(&message, sizeof(message), &hrReply, &message, sizeof(message))) ||
            FAILED(hrReply) || !message.fHandled || msg != WM_NCHITTEST)
        {
            return FALSE;
        }

        // The code as an unsigned 64-bit value: the original compares it as such.
        ULONGLONG ullHitTest = message.dwHitTest;
        if (ullHitTest >= HTMINBUTTON && (ullHitTest <= HTMAXBUTTON || (ullHitTest > 0x13 && ullHitTest <= HTHELP)))
        {
            fHandled = TRUE;
            TRACKMOUSEEVENT tme;
            tme.cbSize = sizeof(tme);
            memset(&tme.dwFlags, 0, sizeof(tme) - offsetof(TRACKMOUSEEVENT, dwFlags));
            tme.dwFlags = TME_LEAVE | TME_NONCLIENT;
            tme.hwndTrack = hWnd;
            TrackMouseEvent(&tme);
            *plResult = (LRESULT)ullHitTest;
        }
    }
    else if (msg == WM_NCMOUSELEAVE || msg == WM_MOUSELEAVE)
    {
        if (SUCCEEDED(DwmIsCompositionEnabled(&fEnabled)) && fEnabled)
        {
            DWM_MOUSE_LEAVE_WINDOW message = {DWMCMD_MOUSE_LEAVE_WINDOW, hWnd};
            g_PortClient.SendNotification(&message, sizeof(message));
        }
    }
    return fHandled;
}

// 0x7FF70F624B0 DwmEnableBlurBehindWindow
// #122: a top-level window, and flags non-zero and within DWM_BB_ENABLE | DWM_BB_BLURREGION |
// DWM_BB_TRANSITIONONMAXIMIZED (line 0x63). The region (under DWM_BB_BLURREGION) goes as its RGNDATA in the section of a
// per-call client (lines 0x7B allocation, 0x7E section, 0x82 GetRegionData); a null or empty region goes on g_PortClient
// with no data, fHasRegion telling the two apart. 0x40000020: line 0x8B. A null pointer is freed on every path
// (docs/dwmapi.md section 12.7).
HRESULT WINAPI DwmEnableBlurBehindWindow(HWND hWnd, const DWM_BLURBEHIND *pBlurBehind)
{
    CApiPortClient *pClient = &g_PortClient;
    bool fOwnClient = false;
    void *pvRegionData = nullptr;
    HRESULT hr = S_OK;
    ApiEventStart(ApiEnableBlurBehindWindow_Start);

    DWORD dwFlags;
    if (!IsTopLevelWindow(hWnd) || !pBlurBehind || !(dwFlags = pBlurBehind->dwFlags) || (dwFlags & ~7u))
    {
        hr = E_INVALIDARG;
        CheckApiHR(c_rgApiListArgs, hr, 0x63);
    }
    else
    {
        HRGN hRgn = (dwFlags & DWM_BB_BLURREGION) ? pBlurBehind->hRgnBlur : nullptr;
        DWM_ENABLE_BLUR_BEHIND_WINDOW message = {};
        message.uCommand = DWMCMD_ENABLE_BLUR_BEHIND_WINDOW;
        message.fEnable = pBlurBehind->fEnable;
        message.fHasRegion = hRgn != nullptr;
        message.fTransitionOnMaximized = pBlurBehind->fTransitionOnMaximized;
        message.hwnd = hWnd;
        message.dwFlags = dwFlags;

        bool fSend = true;
        DWORD cbRegion;
        if (hRgn && (cbRegion = GetRegionData(hRgn, 0, nullptr)) != 0)
        {
            pClient = NewSectionClient(cbRegion);
            if (!pClient)
            {
                hr = E_OUTOFMEMORY;
                CheckApiHR(c_rgApiListArgs, hr, 0x7B);
                fSend = false;
            }
            else
            {
                fOwnClient = true;
                hr = pClient->LockExtraDataPointer(cbRegion, &pvRegionData);
                if (FAILED(hr))
                {
                    CheckApiHR(c_rgApiListArgs, hr, 0x7E);
                    fSend = false;
                }
                else if (!GetRegionData(hRgn, cbRegion, static_cast<RGNDATA *>(pvRegionData)))
                {
                    hr = E_INVALIDARG;
                    CheckApiHR(c_rgApiListArgs, hr, 0x82);
                    fSend = false;
                }
            }
        }
        if (fSend)
        {
            LONG hrReply;
            hr = pClient->SendRequest(&message, sizeof(message), &hrReply, nullptr, 0);
            if (FAILED(hr))
                CheckApiHR(c_rgApiListArgs, hr, 0x8B);
            else
                hr = hrReply;
        }
    }

    WPF::g_pProcessHeap->Free(nullptr);
    if (pvRegionData)
        LeaveCriticalSection(pClient->Lock());
    if (fOwnClient && pClient)
        DeleteSectionClient(pClient);
    ApiEventStop(ApiEnableBlurBehindWindow_Stop, hr);
    return hr;
}

// PORT10: 10240's 0x180001130 DwmpUpdateAccentBlurRect (#159). The part of hwnd its accent covers, in window pixels;
// an empty rectangle takes the clip away (docs/accent-plan.md section 3, flag 0x200). 10240's explorer sends it for the
// taskbar thumbnails, whose window spans the screen's width, after each accent of state 3
// (CTaskListThumbnailWnd::_UpdateDwmBlurRegion). A null rectangle: E_INVALIDARG (line 0xF6). 10240 sends 0x4000006C;
// ours OpenDWM 1.3's 0x4F00001B, which a DWM of an earlier protocol lacks: E_NOTIMPL then, as the stub before it. As
// 10240's, the result is the send's (line 0xFD), not the DWM's reply. Any build: the DWM answers it whether or not a
// window has an accent.
HRESULT WINAPI DwmpUpdateAccentBlurRect(HWND hwnd, const RECT *prc)
{
    HRESULT hr;
    if (!prc)
    {
        hr = E_INVALIDARG;
        DoStackCapture(hr, 0xF6);
        return hr;
    }
    DWM_UPDATE_ACCENT_BLUR_RECT message = {};
    message.uCommand = DWMCMD_OPENDWM_UPDATE_ACCENT_BLUR_RECT;
    message.hwnd = hwnd;
    message.rc = *prc;
    LONG hrReply;
    hr = g_PortClient.SendRequest(&message, sizeof(message), &hrReply, nullptr, 0,
                                  OpenDwmProtocol::c_wMinorAccentBlurRect);
    if (FAILED(hr))
        DoStackCapture(hr, 0xFD);
    return hr;
}

// PORT10: 10240's 0x180004630 DwmpTransitionWindowWithRects (#141). The transition (animation) the DWM plays for hwnd,
// through win32k: user32's SetWindowCompositionTransition, a system call. win32k refuses a window that is not top-level
// (ERROR_INVALID_HANDLE), the second rectangle without the first or the fourth without the third
// (ERROR_INVALID_PARAMETER), and sends the composing DWM 0x4000002B. Its failure is HRESULT_FROM_WIN32 of the last
// error, so one without an error is S_OK, as 10240's. Without the call (Windows 7): E_NOTIMPL, the stub's result. Our
// DWM plays the transition when a storyboard with the target ends (DwmpBeginTransitionRequest, docs/dwmapi-stubs-plan.md
// section 3.2). 10240's ApipTransitionWindow events are not written.
HRESULT WINAPI DwmpTransitionWindowWithRects(HWND hwnd, DWORD dwTarget, const RECT *prc1, const RECT *prc2,
                                             const RECT *prc3, const RECT *prc4, const RECT *prc5)
{
    typedef BOOL(WINAPI *PFN_SetWindowCompositionTransition)(HWND hwnd, DWORD dwTarget, const RECT *prc1,
                                                              const RECT *prc2, const RECT *prc3, const RECT *prc4,
                                                              const RECT *prc5);
    PFN_SetWindowCompositionTransition pfnSet =
        PLATFORM_CALL(SetWindowCompositionTransition, PFN_SetWindowCompositionTransition);
    if (!pfnSet)
        return E_NOTIMPL;
    if (pfnSet(hwnd, dwTarget, prc1, prc2, prc3, prc4, prc5))
        return S_OK;
    return HRESULT_FROM_WIN32(GetLastError());
}

// PORT10: 10240's 0x180004600 DwmpTransitionWindow (#139): #141 without rectangles.
HRESULT WINAPI DwmpTransitionWindow(HWND hwnd, DWORD dwTarget)
{
    return DwmpTransitionWindowWithRects(hwnd, dwTarget, nullptr, nullptr, nullptr, nullptr, nullptr);
}

// PORT10: 10240's 0x18000AE30 DwmTransitionOwnedWindow (#180), public from Windows 8 on. hwnd must be a top-level window
// of this process with an owner, else E_INVALIDARG; then #139 with the target's low 12 bits and 0x80000000 (an owned
// window's transition; DWMTRANSITION_OWNEDWINDOW_NULL, -1, becomes 0x80000FFF). 10240's ApiTransitionOwnedWindow events
// are not written.
HRESULT WINAPI DwmTransitionOwnedWindow(HWND hwnd, DWMTRANSITION_OWNEDWINDOW_TARGET target)
{
    DWORD dwProcessId = 0;
    GetWindowThreadProcessId(hwnd, &dwProcessId);
    if (dwProcessId != GetCurrentProcessId() || !GetWindow(hwnd, GW_OWNER) || GetAncestor(hwnd, GA_ROOT) != hwnd)
        return E_INVALIDARG;
    return DwmpTransitionWindow(hwnd, ((DWORD)target & 0xFFF) | 0x80000000);
}

// PORT10: 10240's 0x18000AF10 DwmpBeginTransitionRequestWithGUIDEx (#148). A storyboard begins: the DWM notes the
// windows tagged with its targets (#139, #141), and animates those that change before #140 ends it (docs/dwmapi-stubs-
// plan.md section 3.2). The result is the DWM's: E_INVALIDARG for a storyboard it does not play, or with animations
// off. 10240 sends 0x40000047; ours OpenDWM 1.4's 0x4F00001C in the same layout, which a DWM of an earlier protocol
// lacks: E_NOTIMPL then, as the stub before it. A failed send: line 0x35, as 10240's. On success pGuidClock receives the
// storyboard's animation clock (10240's animation clock coordinator; GUID_NULL from OpenDWM, which has none). 10240's
// ApipStartTransition events are not written.
HRESULT WINAPI DwmpBeginTransitionRequestWithGUIDEx(int iStoryboard, const GUID *pGuid, GUID *pGuidClock)
{
    DWM_BEGIN_TRANSITION message = {};
    message.uCommand = DWMCMD_OPENDWM_BEGIN_TRANSITION;
    message.iStoryboard = iStoryboard;
    if (pGuid)
        message.guid = *pGuid;
    QueryPerformanceCounter(&message.liTime);
    LONG hrReply;
    HRESULT hr = g_PortClient.SendRequest(&message, sizeof(message), &hrReply, &message, sizeof(message),
                                          OpenDwmProtocol::c_wMinorTransitions);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 0x35);
        return hr;
    }
    hr = hrReply;
    if (SUCCEEDED(hr) && pGuidClock)
        *pGuidClock = message.guidClock;
    return hr;
}

// PORT10: 10240's 0x18000AF00 DwmpBeginTransitionRequestWithGUID (#145).
HRESULT WINAPI DwmpBeginTransitionRequestWithGUID(int iStoryboard, const GUID *pGuid)
{
    return DwmpBeginTransitionRequestWithGUIDEx(iStoryboard, pGuid, nullptr);
}

// PORT10: 10240's 0x18000AEF0 DwmpBeginTransitionRequest (#138).
HRESULT WINAPI DwmpBeginTransitionRequest(int iStoryboard)
{
    return DwmpBeginTransitionRequestWithGUIDEx(iStoryboard, nullptr, nullptr);
}

// PORT10: 10240's 0x18000B050 DwmpEndTransitionRequest (#140). The storyboard ends: the DWM animates its windows. Async,
// so the result is the send's (line 0x91, as 10240's). 10240 sends 0x40000048; ours OpenDWM 1.4's 0x4F00001D in the
// same layout (E_NOTIMPL on an earlier protocol). 10240's ApipEndTransition events are not written.
HRESULT WINAPI DwmpEndTransitionRequest(int iStoryboard)
{
    DWM_END_TRANSITION message = {};
    message.uCommand = DWMCMD_OPENDWM_END_TRANSITION;
    message.iStoryboard = iStoryboard;
    HRESULT hr = g_PortClient.SendNotification(&message, sizeof(message), OpenDwmProtocol::c_wMinorTransitions);
    if (FAILED(hr))
        DoStackCapture(hr, 0x91);
    return hr;
}

// PORT10: 10240's 0x180008C50 DwmpEnableDDASupport (#143). Desktop Duplication's clients get a whole frame: the DWM
// renders all of its next frame (10240's dwm.exe hands the request to dwmredir's RenderDesktopForDDA, which forces a
// render). 10240 sends 0x4000004A; ours OpenDWM 1.5's 0x4F00001F, which a DWM of an earlier protocol lacks: E_NOTIMPL
// then, as the stub before it. A failed send: line 0xE2; then the DWM's result (line 0xE4), as 10240's.
HRESULT WINAPI DwmpEnableDDASupport()
{
    DWM_ENABLE_DDA_SUPPORT message = {DWMCMD_OPENDWM_ENABLE_DDA_SUPPORT};
    LONG hrReply = S_OK;
    HRESULT hr = g_PortClient.SendRequest(&message, sizeof(message), &hrReply, nullptr, 0,
                                          OpenDwmProtocol::c_wMinorEnableDDASupport);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 0xE2);
        return hr;
    }
    hr = hrReply;
    if (FAILED(hr))
        DoStackCapture(hr, 0xE4);
    return hr;
}

namespace
{
    // Whether this is the shell's process (the process of GetShellWindow's window), which alone may give the DWM the
    // immersive windows' pictures (10240's DwmpSetImmersiveIconic and DwmpSetImmersiveIconicNotifyWindow).
    bool IsShellProcess()
    {
        HWND hwndShell = GetShellWindow();
        if (!hwndShell)
            return false;
        DWORD dwProcessId = 0;
        GetWindowThreadProcessId(hwndShell, &dwProcessId);
        return dwProcessId == GetCurrentProcessId();
    }

    // Whether a count fits a signed 32-bit int (10240's checks, which then use the count as an int).
    bool FitsInt32(LONGLONG value)
    {
        return value >= -0x80000000LL && value <= 0x7FFFFFFFLL;
    }
}

// PORT10: 10240's 0x18000B100 DwmpTransitionBitmap (#144). A bitmap the DWM draws in a transition (docs/dwmapi-stubs-
// plan.md section 3.2; udwm/docs/CTransitionScheduler.md): with target 0x16, the divider it draws beside the windows a
// storyboard moves that are tagged 0x10000 (left edge) or 0x8000 (right edge); with another target, a bitmap of hwnd's
// for that target, with two rectangles. hbm: a 32-bpp DIB section with dsBmih.biClrUsed 0 (lines 0xAF, 0xB9), whose
// pixel count and byte count fit an int (lines 0xC2, 0xC3), and both rectangles (line 0xDE). The pixels go in the
// section of a per-call client (lines 0xC7, 0xC8, 0xC9). 10240 sends 0x40000069; ours OpenDWM 1.5's 0x4F000020
// (E_NOTIMPL on an earlier protocol). As 10240's, the result is the send's (line 0xD9), not the DWM's reply.
HRESULT WINAPI DwmpTransitionBitmap(HWND hwnd, HBITMAP hbm, DWORD dwTarget, const RECT *prc1, const RECT *prc2)
{
    HRESULT hr;
    if (!hbm)
    {
        hr = E_INVALIDARG;
        DoStackCapture(hr, 0xAF);
        return hr;
    }
    DIBSECTION ds;
    memset(&ds, 0, sizeof(ds));
    if (GetObjectW(hbm, c_cbDibSection, &ds) != c_cbDibSection || ds.dsBm.bmBitsPixel != 32 || ds.dsBmih.biClrUsed != 0)
    {
        hr = E_INVALIDARG;
        DoStackCapture(hr, 0xB9);
        return hr;
    }
    SIZE size = {Abs32(ds.dsBm.bmWidth), Abs32(ds.dsBm.bmHeight)};
    LONGLONG cPixels = (LONGLONG)size.cx * size.cy;
    if (!FitsInt32(cPixels))
    {
        hr = HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
        DoStackCapture(hr, 0xC2);
        return hr;
    }
    LONGLONG cbPixels = 4 * (LONGLONG)(int)cPixels;
    if (!FitsInt32(cbPixels))
    {
        hr = HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
        DoStackCapture(hr, 0xC3);
        return hr;
    }
    if ((int)cbPixels <= 0 || !prc1 || !prc2)
    {
        hr = E_INVALIDARG;
        DoStackCapture(hr, 0xDE);
        return hr;
    }

    CApiPortClient *pClient = NewSectionClient((UINT)cbPixels);
    if (!pClient)
    {
        hr = E_OUTOFMEMORY;
        DoStackCapture(hr, 0xC7);
        return hr;
    }
    void *pvPixels = nullptr;
    hr = pClient->LockExtraDataPointer((UINT)cbPixels, &pvPixels);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 0xC8);
    }
    else if (FAILED(hr = CopyIconicBitmap(hbm, &size, (UINT)cbPixels, pvPixels)))
    {
        DoStackCapture(hr, 0xC9);
    }
    else
    {
        DWM_TRANSITION_BITMAP message = {};
        message.uCommand = DWMCMD_OPENDWM_TRANSITION_BITMAP;
        message.hwnd = hwnd;
        message.dwTarget = dwTarget;
        message.rc1 = *prc1;
        message.rc2 = *prc2;
        message.rcBitmap.right = size.cx;
        message.rcBitmap.bottom = size.cy;
        LONG hrReply;
        hr = pClient->SendRequest(&message, sizeof(message), &hrReply, nullptr, 0,
                                  OpenDwmProtocol::c_wMinorTransitionBitmap);
        if (FAILED(hr))
            DoStackCapture(hr, 0xD9);
    }
    if (pvPixels)
        LeaveCriticalSection(pClient->Lock());
    DeleteSectionClient(pClient);
    return hr;
}

// PORT10: 10240's 0x18000A3C0 DwmpSetImmersiveIconic (#160). The shell's picture of an immersive window, for when the
// DWM shows the window without its content (its iconic representation; docs/dwmapi-stubs-plan.md section 3.4,
// udwm/docs/CIconicBitmapRegistry.md). The DWM asks the shell's notify window (#161) with WM_DWMSENDICONICTHUMBNAIL, the
// window in wParam and the side of the square it wants in both words of lParam; the shell answers with this. Only the
// shell's process may call it, for a window (line 0x322).
// - Without a bitmap, the colour alone: 0x4F000021 (10240's 0x40000055; line 0x385).
// - With one (a 32-bpp DIB section with dsBmih.biClrUsed 0, line 0x337), the bitmap is drawn unscaled and centred on a
//   plate of the colour 2 pixels larger each way, or cxPlate + 2 wide when cxPlate is wider than the bitmap (lines 0x33D,
//   0x34A, 0x361), and the plate goes as Windows 7's 0x4000003E SetIconicThumbnail (10240's 0x40000039; lines 0x36C,
//   0x36E, 0x370, 0x37B). The DWM takes the plate's first pixel as the window's colour.
// Either is sent only on a connection of 1.5 or later (E_NOTIMPL before). The result is the DWM's. Start p (hwnd), Stop qp
// (hr, hwnd): DwmSetIconicThumbnail's events, as 10240's.
HRESULT WINAPI DwmpSetImmersiveIconic(HWND hwnd, HBITMAP hbmLogo, COLORREF crColor, int cxPlate)
{
    HRESULT hr = S_OK;
    if (DwmApiEventEnabled(ApiSetIconicThumbnail_Start))
        Template_p(Microsoft_Windows_Dwm_ApiHandle, &ApiSetIconicThumbnail_Start, hwnd);

    if (!hwnd || !IsShellProcess())
    {
        hr = E_INVALIDARG;
        DoStackCapture(hr, 0x322);
    }
    else if (!hbmLogo)
    {
        DWM_SET_IMMERSIVE_ICONIC_COLOR message = {};
        message.uCommand = DWMCMD_OPENDWM_SET_IMMERSIVE_ICONIC_COLOR;
        message.hwnd = hwnd;
        message.crColor = crColor;
        LONG hrReply;
        hr = g_PortClient.SendRequest(&message, sizeof(message), &hrReply, nullptr, 0,
                                      OpenDwmProtocol::c_wMinorImmersiveIconic);
        if (FAILED(hr))
            DoStackCapture(hr, 0x385);
        else
            hr = hrReply;
    }
    else
    {
        DIBSECTION ds;
        memset(&ds, 0, sizeof(ds));
        int cbObject = GetObjectW(hbmLogo, c_cbDibSection, &ds);
        LONG cxLogo = ds.dsBm.bmWidth;
        LONG cyLogo = ds.dsBm.bmHeight;
        SIZE size = {Abs32(cxLogo) + 2, Abs32(cyLogo) + 2};
        if (cxPlate && cxPlate > cxLogo)
        {
            size.cx = cxPlate + 2;
            // BUG FIX: 10240 multiplies by the width over the height (MulDiv(cxPlate, cx, cy)), which turns a logo
            // that is not square the other way. The shell's logos are square (guess), where both agree.
            size.cy = MulDiv(cxPlate, cyLogo, cxLogo) + 2;
        }
        HDC hdc = nullptr;
        HDC hdcLogo = nullptr;
        HBITMAP hbmPlate = nullptr;
        HGDIOBJ hbmOld = nullptr;
        if (cbObject != c_cbDibSection || ds.dsBm.bmBitsPixel != 32 || ds.dsBmih.biClrUsed != 0)
        {
            hr = E_INVALIDARG;
            DoStackCapture(hr, 0x337);
        }
        else if (!(hdc = CreateCompatibleDC(nullptr)))
        {
            hr = E_OUTOFMEMORY;
            DoStackCapture(hr, 0x33D);
        }
        else
        {
            BITMAPINFO bmi;
            memset(&bmi, 0, sizeof(bmi));
            bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
            bmi.bmiHeader.biWidth = size.cx;
            bmi.bmiHeader.biHeight = size.cy;
            bmi.bmiHeader.biPlanes = 1;
            bmi.bmiHeader.biBitCount = 32;
            hbmPlate = CreateDIBSection(hdc, &bmi, DIB_RGB_COLORS, nullptr, nullptr, 0);
            if (!hbmPlate)
            {
                hr = E_OUTOFMEMORY;
                DoStackCapture(hr, 0x34A);
            }
            else
            {
                hbmOld = SelectObject(hdc, hbmPlate);
                // The plate: one opaque pixel of the colour, stretched.
                BYTE rgbPixel[4] = {GetBValue(crColor), GetGValue(crColor), GetRValue(crColor), 0xFF};
                bmi.bmiHeader.biWidth = 1;
                bmi.bmiHeader.biHeight = 1;
                StretchDIBits(hdc, 0, 0, size.cx, size.cy, 0, 0, 1, 1, rgbPixel, &bmi, DIB_RGB_COLORS, SRCCOPY);
                hdcLogo = CreateCompatibleDC(hdc);
                if (!hdcLogo)
                {
                    hr = E_OUTOFMEMORY;
                    DoStackCapture(hr, 0x361);
                }
            }
        }

        if (SUCCEEDED(hr))
        {
            HGDIOBJ hbmLogoOld = SelectObject(hdcLogo, hbmLogo);
            BLENDFUNCTION blend = {AC_SRC_OVER, 0, 0xFF, AC_SRC_ALPHA};
            GdiAlphaBlend(hdc, (size.cx - cxLogo) / 2, (size.cy - cyLogo) / 2, cxLogo, cyLogo, hdcLogo, 0, 0, cxLogo,
                          cyLogo, blend);
            SelectObject(hdcLogo, hbmLogoOld);

            CApiPortClient *pClient = &g_PortClient;
            bool fOwnClient = false;
            void *pvPixels = nullptr;
            int cbPixels = IconicBitmapSize(size.cx, size.cy);
            if (cbPixels > 0)
            {
                pClient = NewSectionClient((UINT)cbPixels);
                if (!pClient)
                {
                    hr = E_OUTOFMEMORY;
                    DoStackCapture(hr, 0x36C);
                }
                else
                {
                    fOwnClient = true;
                    hr = pClient->LockExtraDataPointer((UINT)cbPixels, &pvPixels);
                    if (FAILED(hr))
                        DoStackCapture(hr, 0x36E);
                    else if (FAILED(hr = CopyIconicBitmap(hbmPlate, &size, (UINT)cbPixels, pvPixels)))
                        DoStackCapture(hr, 0x370);
                }
            }
            if (SUCCEEDED(hr))
            {
                DWM_SET_ICONIC_THUMBNAIL message = {};
                message.uCommand = DWMCMD_SET_ICONIC_THUMBNAIL;
                message.hwnd = hwnd;
                message.cx = size.cx;
                message.cy = size.cy;
                LONG hrReply;
                hr = pClient->SendRequest(&message, sizeof(message), &hrReply, nullptr, 0,
                                          OpenDwmProtocol::c_wMinorImmersiveIconic);
                if (FAILED(hr))
                    DoStackCapture(hr, 0x37B);
                else
                    hr = hrReply;
            }
            if (pvPixels)
                LeaveCriticalSection(pClient->Lock());
            if (fOwnClient)
                DeleteSectionClient(pClient);
        }

        // BUG FIX: 10240 selects the plate DC's old bitmap into the logo's DC.
        if (hdc)
        {
            if (hbmOld)
                SelectObject(hdc, hbmOld);
            DeleteDC(hdc);
        }
        if (hbmPlate)
            DeleteObject(hbmPlate);
        if (hdcLogo)
            DeleteDC(hdcLogo);
    }

    if (DwmApiEventEnabled(ApiSetIconicThumbnail_Stop))
        Template_qp(Microsoft_Windows_Dwm_ApiHandle, &ApiSetIconicThumbnail_Stop, hr, hwnd);
    return hr;
}

// PORT10: 10240's 0x1800046D0 DwmpSetImmersiveIconicNotifyWindow (#161). The window of the shell's that the DWM asks for
// the immersive windows' pictures (DwmpSetImmersiveIconic). Only the shell's process may call it, for a window (line
// 0x2E5). Async, so the result is the send's (line 0x2EC), as 10240's. 10240 sends 0x40000054; ours OpenDWM 1.5's
// 0x4F000022 (E_NOTIMPL on an earlier protocol).
HRESULT WINAPI DwmpSetImmersiveIconicNotifyWindow(HWND hwnd)
{
    HRESULT hr;
    if (!hwnd || !IsShellProcess())
    {
        hr = E_INVALIDARG;
        DoStackCapture(hr, 0x2E5);
        return hr;
    }
    DWM_SET_IMMERSIVE_ICONIC_NOTIFY_WINDOW message = {};
    message.uCommand = DWMCMD_OPENDWM_SET_IMMERSIVE_ICONIC_NOTIFY_WINDOW;
    message.hwnd = hwnd;
    hr = g_PortClient.SendNotification(&message, sizeof(message), OpenDwmProtocol::c_wMinorImmersiveIconic);
    if (FAILED(hr))
        DoStackCapture(hr, 0x2EC);
    return hr;
}

// 0x7FF70F644C0 DwmInvalidateIconicBitmaps
// #143: a window of this process (line 0x24E); 0x40000042 (line 0x257). Start p (hwnd), Stop qp (hr, hwnd).
HRESULT WINAPI DwmInvalidateIconicBitmaps(HWND hwnd)
{
    HRESULT hr;
    if (DwmApiEventEnabled(ApiInvalidateIconicBitmaps_Start))
        Template_p(Microsoft_Windows_Dwm_ApiHandle, &ApiInvalidateIconicBitmaps_Start, hwnd);

    bool fValid = false;
    if (hwnd)
    {
        DWORD dwCurrentProcessId = GetCurrentProcessId();
        DWORD dwProcessId = 0;
        fValid = GetWindowThreadProcessId(hwnd, &dwProcessId) && dwProcessId == dwCurrentProcessId;
    }
    if (!fValid)
    {
        hr = E_INVALIDARG;
        CheckApiHR(c_rgApiListArgs, hr, 0x24E);
    }
    else
    {
        DWM_INVALIDATE_ICONIC_BITMAPS message = {DWMCMD_INVALIDATE_ICONIC_BITMAPS, hwnd};
        LONG hrReply;
        hr = g_PortClient.SendRequest(&message, sizeof(message), &hrReply, nullptr, 0);
        if (FAILED(hr))
            CheckApiHR(c_rgApiListArgs, hr, 0x257);
        else
            hr = hrReply;
    }

    if (DwmApiEventEnabled(ApiInvalidateIconicBitmaps_Stop))
        Template_qp(Microsoft_Windows_Dwm_ApiHandle, &ApiInvalidateIconicBitmaps_Stop, hr, hwnd);
    return hr;
}

// 0x7FF70F68AA0 CopyIconicBitmap
// The bitmap's pixels into pv as a top-down 32-bpp DIB of size->cx by size->cy (biSize 44, as the original passes it).
// cb must hold cx * cy * 4 bytes (line 0x14A). If no pixel has a non-zero alpha, every alpha becomes 0xFF. Lines 0x14D
// (CreateCompatibleDC: the GDI quota decides between E_OUTOFMEMORY and MILERR_WIN32ERROR when there is no last error),
// 0x15A (GetDIBits).
HRESULT CopyIconicBitmap(HBITMAP hbm, SIZE *pSize, UINT cb, void *pv)
{
    HRESULT hr = S_OK;
    if ((ULONGLONG)((LONGLONG)(int)((ULONG)pSize->cx * (ULONG)pSize->cy) * 4) > (ULONGLONG)cb)
    {
        hr = E_INVALIDARG;
        DoStackCapture(hr, 0x14A);
        return hr;
    }

    SetLastError(0);
    HDC hdc = CreateCompatibleDC(nullptr);
    if (!hdc)
    {
        LONG error = (LONG)GetLastError();
        hr = HResultFromWin32(error);
        if (hr >= 0)
            hr = CheckGUIHandleQuota(GR_GDIOBJECTS, E_OUTOFMEMORY, c_hrWin32Error);
        DoStackCapture(hr, 0x14D);
        return hr;
    }

    BITMAPINFO bmi;
    memset(&bmi, 0, sizeof(bmi));
    bmi.bmiHeader.biCompression = BI_RGB;
    bmi.bmiHeader.biWidth = pSize->cx;
    bmi.bmiHeader.biSize = sizeof(BITMAPINFO);
    bmi.bmiHeader.biHeight = -pSize->cy;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    SetLastError(0);
    if (!GetDIBits(hdc, hbm, 0, pSize->cy, pv, &bmi, DIB_RGB_COLORS))
    {
        hr = HrFromLastError();
        DoStackCapture(hr, 0x15A);
    }
    else
    {
        BYTE *pb = static_cast<BYTE *>(pv);
        bool fAlpha = false;
        for (LONG y = 0; y < pSize->cy && !fAlpha; ++y)
        {
            for (LONG x = 0; !fAlpha && x < pSize->cx; ++x)
            {
                fAlpha = pb[3] != 0;
                pb += 4;
            }
        }
        if (!fAlpha && pSize->cy > 0)
        {
            pb = static_cast<BYTE *>(pv);
            for (ULONGLONG y = (ULONG)pSize->cy; y; --y)
            {
                if (pSize->cx > 0)
                {
                    for (ULONGLONG x = (ULONG)pSize->cx; x; --x)
                    {
                        pb[3] = 0xFF;
                        pb += 4;
                    }
                }
            }
        }
    }
    DeleteDC(hdc);
    return hr;
}

// 0x7FF70F68C68 DwmSetIconicThumbnail
// #150: a window of this process and a bitmap (line 0x1A0); the ideal size (E_FAIL if it cannot be had, line 0x1AB); a
// 32-bpp DIB section with dsBmih.biClrUsed 0 no larger than the ideal size (line 0x1B4). The pixels go in the section of
// a per-call client (lines 0x1BA allocation, 0x1BC section, 0x1BE copy); a bitmap of no pixels goes on g_PortClient.
// 0x4000003E: line 0x1CA. Start p (hwnd), Stop qp (hr, hwnd).
HRESULT WINAPI DwmSetIconicThumbnail(HWND hwnd, HBITMAP hbmp, DWORD dwSITFlags)
{
    HRESULT hr = S_OK;
    if (DwmApiEventEnabled(ApiSetIconicThumbnail_Start))
        Template_p(Microsoft_Windows_Dwm_ApiHandle, &ApiSetIconicThumbnail_Start, hwnd);

    CApiPortClient *pClient = &g_PortClient;
    bool fOwnClient = false;
    void *pvPixels = nullptr;
    bool fValid = false;
    if (hwnd && hbmp)
    {
        DWORD dwCurrentProcessId = GetCurrentProcessId();
        DWORD dwProcessId = 0;
        fValid = GetWindowThreadProcessId(hwnd, &dwProcessId) && dwProcessId == dwCurrentProcessId;
    }
    if (!fValid)
    {
        hr = E_INVALIDARG;
        CheckApiHR(c_rgApiListArgs, hr, 0x1A0);
    }
    else
    {
        // The original reads the DIBSECTION into an uninitialized buffer; the size it uses is only trusted once
        // GetObjectW has returned all of it.
        DIBSECTION ds;
        memset(&ds, 0, sizeof(ds));
        int cbObject = GetObjectW(hbmp, c_cbDibSection, &ds);
        SIZE size = {Abs32(ds.dsBm.bmWidth), Abs32(ds.dsBm.bmHeight)};
        SIZE sizeIdeal;
        if (!DwmGetIdealIconicThumbnailSize(&sizeIdeal))
        {
            hr = E_FAIL;
            CheckApiHR(c_rgApiListArgs, hr, 0x1AB);
        }
        else if (cbObject != c_cbDibSection || size.cx > sizeIdeal.cx || size.cy > sizeIdeal.cy ||
                 ds.dsBm.bmBitsPixel != 32 || ds.dsBmih.biClrUsed != 0)
        {
            hr = E_INVALIDARG;
            CheckApiHR(c_rgApiListArgs, hr, 0x1B4);
        }
        else
        {
            bool fSend = true;
            int cbPixels = IconicBitmapSize(size.cx, size.cy);
            if (cbPixels > 0)
            {
                pClient = NewSectionClient((UINT)cbPixels);
                if (!pClient)
                {
                    hr = E_OUTOFMEMORY;
                    CheckApiHR(c_rgApiListArgs, hr, 0x1BA);
                    fSend = false;
                }
                else
                {
                    fOwnClient = true;
                    hr = pClient->LockExtraDataPointer((UINT)cbPixels, &pvPixels);
                    if (FAILED(hr))
                    {
                        CheckApiHR(c_rgApiListArgs, hr, 0x1BC);
                        fSend = false;
                    }
                    else if (FAILED(hr = CopyIconicBitmap(hbmp, &size, (UINT)cbPixels, pvPixels)))
                    {
                        CheckApiHR(c_rgApiListArgs, hr, 0x1BE);
                        fSend = false;
                    }
                }
            }
            if (fSend)
            {
                DWM_SET_ICONIC_THUMBNAIL message = {};
                message.uCommand = DWMCMD_SET_ICONIC_THUMBNAIL;
                message.cy = size.cy;
                message.hwnd = hwnd;
                message.cx = size.cx;
                message.dwSITFlags = dwSITFlags;
                LONG hrReply;
                hr = pClient->SendRequest(&message, sizeof(message), &hrReply, nullptr, 0);
                if (FAILED(hr))
                    CheckApiHR(c_rgApiListArgs, hr, 0x1CA);
                else
                    hr = hrReply;
            }
            if (pvPixels)
                LeaveCriticalSection(pClient->Lock());
            if (fOwnClient && pClient)
                DeleteSectionClient(pClient);
        }
    }

    if (DwmApiEventEnabled(ApiSetIconicThumbnail_Stop))
        Template_qp(Microsoft_Windows_Dwm_ApiHandle, &ApiSetIconicThumbnail_Stop, hr, hwnd);
    return hr;
}

// 0x7FF70F690B8 DwmSetIconicLivePreviewBitmap
// #149: a window of this process and a bitmap (line 0x1FA); a 32-bpp DIB section with dsBmih.biClrUsed 0, of any size
// (line 0x203). The pixels as #150 (lines 0x20D, 0x20F, 0x211); the client point, or (0, 0) without one. 0x40000041:
// line 0x226. Start p (hwnd), Stop qp (hr, hwnd).
HRESULT WINAPI DwmSetIconicLivePreviewBitmap(HWND hwnd, HBITMAP hbmp, POINT *pptClient, DWORD dwSITFlags)
{
    HRESULT hr = S_OK;
    if (DwmApiEventEnabled(ApiSetIconicLivePreviewBitmap_Start))
        Template_p(Microsoft_Windows_Dwm_ApiHandle, &ApiSetIconicLivePreviewBitmap_Start, hwnd);

    CApiPortClient *pClient = &g_PortClient;
    bool fOwnClient = false;
    void *pvPixels = nullptr;
    bool fValid = false;
    if (hwnd && hbmp)
    {
        DWORD dwCurrentProcessId = GetCurrentProcessId();
        DWORD dwProcessId = 0;
        fValid = GetWindowThreadProcessId(hwnd, &dwProcessId) && dwProcessId == dwCurrentProcessId;
    }
    DIBSECTION ds;
    memset(&ds, 0, sizeof(ds));
    if (!fValid)
    {
        hr = E_INVALIDARG;
        CheckApiHR(c_rgApiListArgs, hr, 0x1FA);
    }
    else if (GetObjectW(hbmp, c_cbDibSection, &ds) != c_cbDibSection || ds.dsBm.bmBitsPixel != 32 ||
             ds.dsBmih.biClrUsed != 0)
    {
        hr = E_INVALIDARG;
        CheckApiHR(c_rgApiListArgs, hr, 0x203);
    }
    else
    {
        SIZE size = {Abs32(ds.dsBm.bmWidth), Abs32(ds.dsBm.bmHeight)};
        bool fSend = true;
        int cbPixels = IconicBitmapSize(size.cx, size.cy);
        if (cbPixels > 0)
        {
            pClient = NewSectionClient((UINT)cbPixels);
            if (!pClient)
            {
                hr = E_OUTOFMEMORY;
                CheckApiHR(c_rgApiListArgs, hr, 0x20D);
                fSend = false;
            }
            else
            {
                fOwnClient = true;
                hr = pClient->LockExtraDataPointer((UINT)cbPixels, &pvPixels);
                if (FAILED(hr))
                {
                    CheckApiHR(c_rgApiListArgs, hr, 0x20F);
                    fSend = false;
                }
                else if (FAILED(hr = CopyIconicBitmap(hbmp, &size, (UINT)cbPixels, pvPixels)))
                {
                    CheckApiHR(c_rgApiListArgs, hr, 0x211);
                    fSend = false;
                }
            }
        }
        if (fSend)
        {
            DWM_SET_ICONIC_LIVE_PREVIEW_BITMAP message = {};
            message.uCommand = DWMCMD_SET_ICONIC_LIVE_PREVIEW_BITMAP;
            message.cy = size.cy;
            message.dwSITFlags = dwSITFlags;
            message.hwnd = hwnd;
            message.cx = size.cx;
            if (pptClient)
                message.ptClient = *pptClient;
            LONG hrReply;
            hr = pClient->SendRequest(&message, sizeof(message), &hrReply, nullptr, 0);
            if (FAILED(hr))
                CheckApiHR(c_rgApiListArgs, hr, 0x226);
            else
                hr = hrReply;
        }
        if (pvPixels)
            LeaveCriticalSection(pClient->Lock());
        if (fOwnClient && pClient)
            DeleteSectionClient(pClient);
    }

    if (DwmApiEventEnabled(ApiSetIconicLivePreviewBitmap_Stop))
        Template_qp(Microsoft_Windows_Dwm_ApiHandle, &ApiSetIconicLivePreviewBitmap_Stop, hr, hwnd);
    return hr;
}
