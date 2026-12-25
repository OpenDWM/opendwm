#include "GhostGlobals.h"

#include <evntprov.h>
#include <shlwapi.h>
#include <stddef.h>
#include <string.h>
#include <wchar.h>

#include "CDwmAppHost.h"
#include "CGhostMgr.h"
#include "DwmImports.h"
#include "Globals.h"
#include "platform/WerHang.h"

extern "C" {
NTSTATUS NTAPI NtOpenEvent(HANDLE *phEvent, ACCESS_MASK desiredAccess, OBJECT_ATTRIBUTES *pAttributes);
NTSTATUS NTAPI NtAlpcConnectPort(HANDLE *phPort, UNICODE_STRING *pName, OBJECT_ATTRIBUTES *pAttributes, void *pPortAttributes, ULONG uFlags,
                                 void *pRequiredServerSid, void *pConnectionMessage, SIZE_T *pcbMessage, void *pOutAttributes,
                                 void *pInAttributes, LARGE_INTEGER *pTimeout);
NTSTATUS NTAPI NtAlpcSendWaitReceivePort(HANDLE hPort, ULONG uFlags, void *pSendMessage, void *pSendAttributes, void *pReceiveMessage,
                                         SIZE_T *pcbReceive, void *pReceiveAttributes, LARGE_INTEGER *pTimeout);
NTSTATUS NTAPI RtlAllocateAndInitializeSid(PSID_IDENTIFIER_AUTHORITY pAuthority, UCHAR cSubAuthorities, ULONG u0, ULONG u1, ULONG u2, ULONG u3,
                                           ULONG u4, ULONG u5, ULONG u6, ULONG u7, PSID *ppSid);
PVOID NTAPI RtlFreeSid(PSID pSid);
WCHAR NTAPI RtlUpcaseUnicodeChar(WCHAR wc);
}

int g_nSqmOptedIn = -1;

namespace
{
    const PROCESSINFOCLASS c_processImageFileName = static_cast<PROCESSINFOCLASS>(27);
    const DWORD c_dwEventQueryState = 1;
    const WCHAR c_szWerPort[] = L"\\WindowsErrorReportingServicePort";
    const DWORD c_dwWerMsgHang = 0x10000000;
    const DWORD c_dwWerMsgCancel = 0x10000006;
    const DWORD c_dwWerReplyDone = 0x10000001;
    const DWORD c_dwWerReplyResult = 0x10000002;
    const DWORD c_dwWerReplyDialog = 0x10000005;
    const NTSTATUS c_statusUnsuccessful = static_cast<NTSTATUS>(0xC0000001);
    const NTSTATUS c_statusInvalidParameter = static_cast<NTSTATUS>(0xC000000D);
    const NTSTATUS c_statusServiceNotActive = static_cast<NTSTATUS>(0xC0000080);
    const NTSTATUS c_statusTimedOut = static_cast<NTSTATUS>(0xC0000353);
    const NTSTATUS c_statusInfoLengthMismatch = static_cast<NTSTATUS>(0xC0000004);
    const NTSTATUS c_statusReplyMismatch = static_cast<NTSTATUS>(0xC000021F);
    const NTSTATUS c_statusNotFoundForTrigger = static_cast<NTSTATUS>(0xC0000302);
    const NTSTATUS c_statusTimeout = 0x102;

    // _WERSVC_MSG: 0x458 bytes, an ALPC message.
    struct WERSVC_MSG
    {
        WORD cbData;            // +0x00 0x430
        WORD cbTotal;           // +0x02 0x458
        BYTE rgbHeader[0x24];
        DWORD dwType;           // +0x28
        union
        {
            struct
            {
                DWORD dwProcessId;      // +0x30
                DWORD dwThreadId;       // +0x34
                HWND hWnd;              // +0x38
                WCHAR szDesktop[520];   // +0x40 the name's size is given as 0x208 bytes
                DWORD dwZero;           // +0x450
                DWORD dwTick;           // +0x454
            } hang;
            ULONGLONG ullResult;        // +0x30 in a reply
        };
    };
    static_assert(sizeof(WERSVC_MSG) == 0x458, "WERSVC_MSG layout");
    static_assert(sizeof(WERSVC_MSG) == WerHang::c_cbMessageWin7, "WERSVC_MSG layout");
    static_assert(offsetof(WERSVC_MSG, hang.szDesktop) == 0x40, "WERSVC_MSG layout");
    static_assert(offsetof(WERSVC_MSG, hang.dwTick) == 0x454, "WERSVC_MSG layout");

    // The service's trigger: this GUID starts it, and the result says whether it can run.
    const GUID c_guidWerTrigger = {0xE46EEAD8, 0x0C54, 0x4489, {0x98, 0x98, 0x8F, 0xA7, 0x9D, 0x05, 0x9E, 0x0E}};

    struct GHOSTWORKITEM
    {
        GHOSTMSG msg;           // +0x00
        CGhostMgr *pMgr;        // +0x50 holds a reference
        BOOL fSync;             // +0x58
        BOOL fFromHeap;         // +0x5C
    };
    static_assert(sizeof(GHOSTWORKITEM) == 0x60, "GHOSTWORKITEM layout");

    // 0x100012C4C WersvcSendMessage
    // The original takes the port's name and a timeout too, and uses neither.
    // PORT10: the message's size is a parameter, for Windows 10's (WersvcSendMessage below).
    NTSTATUS WersvcSendSized(void *pSend, void *pReceive, USHORT cbMessage)
    {
        HANDLE hPort = nullptr;
        PSID pSid = nullptr;
        NTSTATUS status;

        EVENT_DESCRIPTOR descriptor = {};
        ULONG uResult = EtwEventWriteNoRegistration(&c_guidWerTrigger, &descriptor, 0, nullptr);
        if (uResult == RtlNtStatusToDosError(c_statusNotFoundForTrigger))
            return c_statusServiceNotActive;

        status = static_cast<LONG>(uResult) > 0 ? static_cast<NTSTATUS>((uResult & 0xFFFF) | 0xC0070000) : static_cast<NTSTATUS>(uResult);
        if (status < 0)
            return status;

        UNICODE_STRING name;
        name.Length = sizeof(L"\\KernelObjects\\SystemErrorPortReady") - sizeof(WCHAR);
        name.MaximumLength = sizeof(L"\\KernelObjects\\SystemErrorPortReady");
        name.Buffer = const_cast<WCHAR *>(L"\\KernelObjects\\SystemErrorPortReady");
        OBJECT_ATTRIBUTES attributes = {sizeof(attributes), nullptr, &name, 0, nullptr, nullptr};
        HANDLE hEvent;
        status = NtOpenEvent(&hEvent, SYNCHRONIZE | c_dwEventQueryState, &attributes);
        if (status >= 0)
        {
            LARGE_INTEGER timeout;
            timeout.QuadPart = -150000000;
            status = NtWaitForSingleObject(hEvent, FALSE, &timeout);
            NtClose(hEvent);
        }
        if (status < 0)
            goto Exit;
        if (status == c_statusTimeout)
            return c_statusTimedOut;

        {
            SID_IDENTIFIER_AUTHORITY authority = SECURITY_NT_AUTHORITY;
            status = RtlAllocateAndInitializeSid(&authority, 1, SECURITY_LOCAL_SYSTEM_RID, 0, 0, 0, 0, 0, 0, 0, &pSid);
            if (status < 0)
                goto Exit;

            LARGE_INTEGER timeout;
            timeout.QuadPart = -100000000;
            UNICODE_STRING portName;
            RtlInitUnicodeString(&portName, c_szWerPort);
            OBJECT_ATTRIBUTES portAttributes = {sizeof(portAttributes), nullptr, nullptr, 0, nullptr, nullptr};
            BYTE rgbAttributes[0x48] = {};
            *reinterpret_cast<SIZE_T *>(rgbAttributes + 0x10) = cbMessage;
            status = NtAlpcConnectPort(&hPort, &portName, &portAttributes, rgbAttributes, 0x20000, pSid, nullptr, nullptr, nullptr, nullptr, &timeout);
            if (status < 0)
                goto Exit;
            if (status == c_statusTimeout)
            {
                status = c_statusTimedOut;
                goto Exit;
            }

            memset(pReceive, 0, cbMessage);
            SIZE_T cbReceive = cbMessage;
            static_cast<WORD *>(pReceive)[0] = cbMessage - 0x28;
            static_cast<WORD *>(pReceive)[1] = cbMessage;
            status = NtAlpcSendWaitReceivePort(hPort, 0x20000, pSend, nullptr, pReceive, &cbReceive, nullptr, &timeout);
            if (status >= 0 && status != c_statusTimeout)
                status = cbReceive != cbMessage ? c_statusReplyMismatch : 0;
        }

    Exit:
        if (pSid)
            RtlFreeSid(pSid);
        if (hPort)
            NtClose(hPort);
        return status;
    }

    NTSTATUS WersvcSendMessage(WERSVC_MSG *pSend, WERSVC_MSG *pReceive)
    {
        if (!WerHang::IsWin10())
            return WersvcSendSized(pSend, pReceive, sizeof(WERSVC_MSG));

        // PORT10: Windows 10's service takes a larger message.
        BYTE rgbSend[WerHang::c_cbMessageWin10];
        BYTE rgbReceive[WerHang::c_cbMessageWin10] = {};
        WerHang::ToMessageWin10(reinterpret_cast<const BYTE *>(pSend), rgbSend);
        NTSTATUS status = WersvcSendSized(rgbSend, rgbReceive, sizeof(rgbSend));
        if (status == 0)
        {
            HANDLE hFirst;
            HANDLE hSecond;
            WerHang::FromReplyWin10(rgbReceive, reinterpret_cast<BYTE *>(pReceive), &hFirst, &hSecond);
            if (hFirst)
                CloseHandle(hFirst);
            if (hSecond)
                CloseHandle(hSecond);
        }
        return status;
    }

    // 0x100013008 GetApplicationName
    // The original also takes the buffer's size, always 260.
    NTSTATUS GetApplicationName(DWORD dwProcessId, WCHAR *pszName)
    {
        pszName[0] = 0;
        ULONG cbInfo = 0;
        HANDLE hProcess = OpenProcess(PROCESS_QUERY_INFORMATION, FALSE, dwProcessId);
        if (!hProcess)
            return c_statusUnsuccessful;

        NTSTATUS status = c_statusUnsuccessful;
        if (NtQueryInformationProcess(hProcess, c_processImageFileName, nullptr, 0, &cbInfo) == c_statusInfoLengthMismatch)
        {
            UNICODE_STRING *pImage = static_cast<UNICODE_STRING *>(LocalAlloc(LMEM_FIXED, cbInfo));
            if (pImage)
            {
                status = NtQueryInformationProcess(hProcess, c_processImageFileName, pImage, cbInfo, nullptr);
                if (status >= 0)
                {
                    // Length is in bytes, and the original counts characters with it. The terminator ends the copy first.
                    WCHAR szPath[260];
                    SIZE_T cchLeft = ARRAYSIZE(szPath);
                    WCHAR *pszDest = szPath;
                    const WCHAR *pszSource = pImage->Buffer;
                    for (ULONG cch = pImage->Length; cch && cchLeft && *pszSource; --cch, --cchLeft)
                        *pszDest++ = *pszSource++;
                    if (!cchLeft)
                    {
                        pszDest[-1] = 0;
                        status = c_statusUnsuccessful;
                    }
                    else
                    {
                        *pszDest = 0;
                        const WCHAR *pszSlash = wcsrchr(szPath, L'\\');
                        StringCchCopyW(pszName, 260, pszSlash ? pszSlash + 1 : szPath);
                        status = 0;
                    }
                }
                LocalFree(pImage);
            }
        }
        CloseHandle(hProcess);
        if (status != 0)
            pszName[0] = 0;
        return status;
    }

    int HashName(const WCHAR *pszName)
    {
        int nHash = 0;
        int nFactor = 31415;
        for (; *pszName; ++pszName)
        {
            int nChar = static_cast<unsigned short>(RtlUpcaseUnicodeChar(*pszName));
            nHash = nHash * nFactor + nChar;
            nFactor *= 27183;
        }
        return nHash;
    }

    void GetSqmApplicationName(DWORD dwProcessId, WCHAR *pszName)
    {
        if (GetApplicationName(dwProcessId, pszName) < 0)
            StringCchCopyW(pszName, 260, L"Unknown");
    }
}

// 0x100004C60 SuperclassGhostsThreadProc
DWORD WINAPI SuperclassGhostsThreadProc(void *pvWndProc)
{
    return SuperclassGhosts(pvWndProc);
}

// 0x100004C68 SuperclassGhosts
DWORD SuperclassGhosts(void *pvWndProc)
{
    HWND hWnd = CreateWindowExW(0, L"Ghost", L"Ghost", 0, 0, 0, 0, 0, nullptr, nullptr, nullptr, nullptr);
    if (!hWnd)
        return GetLastError();

    SetLastError(0);
    SetClassLongPtrW(hWnd, GCLP_WNDPROC, reinterpret_cast<LONG_PTR>(pvWndProc));
    DWORD dwError = GetLastError();
    DestroyWindow(hWnd);
    return dwError;
}

// 0x100008814 ProcessNameFromPid
// The original has the size 64 built in.
HRESULT ProcessNameFromPid(DWORD dwProcessId, WCHAR *pszName)
{
    pszName[0] = 0;
    HANDLE hProcess = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, dwProcessId);
    if (!hProcess)
        return HRESULT_FROM_WIN32(GetLastError());

    HRESULT hr;
    WCHAR szImage[260];
    DWORD cchImage = ARRAYSIZE(szImage);
    if (QueryFullProcessImageNameW(hProcess, 0, szImage, &cchImage))
        hr = StringCchCopyW(pszName, 64, PathFindFileNameW(szImage));
    else
        hr = HRESULT_FROM_WIN32(GetLastError());
    CloseHandle(hProcess);
    return hr;
}

// 0x1000088D8 GetDesktopName
BOOL GetDesktopName(HANDLE hDesktop, void **ppvName)
{
    if (ppvName)
    {
        *ppvName = nullptr;
        if (hDesktop)
        {
            DWORD cbName = 0;
            GetUserObjectInformationW(hDesktop, UOI_NAME, nullptr, 0, &cbName);
            DWORD cbBuffer = cbName;
            if (cbBuffer)
            {
                *ppvName = HeapAlloc(g_hProcessHeap, 0, cbBuffer);
                if (*ppvName)
                {
                    if (GetUserObjectInformationW(hDesktop, UOI_NAME, *ppvName, cbBuffer, &cbName))
                        return TRUE;
                    HeapFree(g_hProcessHeap, 0, *ppvName);
                    *ppvName = nullptr;
                }
            }
        }
    }
    return FALSE;
}

// 0x100008988 CreateAlphaBitmap
// A bitmap in the format of the screen, or 24 bits if that fails.
HBITMAP CreateAlphaBitmap(LONG cx, LONG cy)
{
    HBITMAP hBitmap = nullptr;
    if (cx <= 0 || cy <= 0)
        return nullptr;

    HDC hdc = GetDC(nullptr);
    if (!hdc)
        return nullptr;

    void *pvBits;
    HBITMAP hCompatible = CreateCompatibleBitmap(hdc, 1, 1);
    if (hCompatible)
    {
        BITMAPINFO *pInfo = static_cast<BITMAPINFO *>(HeapAlloc(g_hProcessHeap, 0, 0x428));
        if (pInfo)
        {
            pInfo->bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
            GetDIBits(hdc, hCompatible, 0, 0, nullptr, pInfo, DIB_RGB_COLORS);
            if (pInfo->bmiHeader.biBitCount > 8)
            {
                if (pInfo->bmiHeader.biCompression == BI_BITFIELDS)
                    GetDIBits(hdc, hCompatible, 0, pInfo->bmiHeader.biHeight, nullptr, pInfo, DIB_RGB_COLORS);
                pInfo->bmiHeader.biWidth = cx;
                pInfo->bmiHeader.biHeight = cy;
                DWORD cbImage = 0;
                if (pInfo->bmiHeader.biCompression != BI_RGB)
                {
                    if (pInfo->bmiHeader.biBitCount == 16)
                        cbImage = 2 * cy * cx;
                    else if (pInfo->bmiHeader.biBitCount == 32)
                        cbImage = 4 * cy * cx;
                }
                pInfo->bmiHeader.biSizeImage = cbImage;
                pInfo->bmiHeader.biClrUsed = 0;
                pInfo->bmiHeader.biClrImportant = 0;
                pvBits = nullptr;
                hBitmap = CreateDIBSection(hdc, pInfo, DIB_RGB_COLORS, &pvBits, nullptr, 0);
            }
            HeapFree(g_hProcessHeap, 0, pInfo);
        }
        DeleteObject(hCompatible);
    }

    if (!hBitmap)
    {
        BITMAPINFO info = {};
        info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth = cx;
        info.bmiHeader.biHeight = cy;
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 24;
        pvBits = nullptr;
        hBitmap = CreateDIBSection(hdc, &info, DIB_RGB_COLORS, &pvBits, nullptr, 0);
    }
    ReleaseDC(nullptr, hdc);
    return hBitmap;
}

// 0x100009640 GetExtendedClientRect
// The client rectangle without the frame, relative to the window, with the scroll bars.
BOOL GetExtendedClientRect(HWND hWnd, DWORD dwStyle, DWORD dwExStyle, RECT *prc)
{
    BOOL fResult = FALSE;
    RECT rcWindow;
    if (GetWindowRect(hWnd, &rcWindow))
    {
        RECT rcFrame = {0, 0, 0, 0};
        OffsetRect(&rcWindow, -rcWindow.left, -rcWindow.top);
        if (AdjustWindowRectEx(&rcFrame, dwStyle, FALSE, dwExStyle))
        {
            fResult = TRUE;
            prc->left = rcWindow.left - rcFrame.left;
            prc->right = rcWindow.right - rcFrame.right;
            prc->top = rcWindow.top - rcFrame.top;
            prc->bottom = rcWindow.bottom - rcFrame.bottom;
        }
        if (dwStyle & WS_VSCROLL)
            prc->right += GetSystemMetrics(SM_CXVSCROLL);
        if (dwStyle & WS_HSCROLL)
            prc->bottom += GetSystemMetrics(SM_CYHSCROLL);
    }
    return fResult;
}

// 0x100009A80 Cached_WinSqmIsOptedIn
BOOL Cached_WinSqmIsOptedIn()
{
    if (g_nSqmOptedIn == -1)
        g_nSqmOptedIn = WinSqmIsOptedIn() != 0;
    return g_nSqmOptedIn;
}

// 0x100009AB0 IsStartButtonWindow
BOOL IsStartButtonWindow(HWND hWnd)
{
    if (GetPropW(hWnd, L"StartButtonTag"))
        return IsTrayWindow(GetWindow(hWnd, GW_OWNER)) != FALSE;
    return FALSE;
}

// 0x100009B10 IsTrayWindow
BOOL IsTrayWindow(HWND hWnd)
{
    WCHAR szClass[64];
    if (GetClassNameW(hWnd, szClass, ARRAYSIZE(szClass)))
        return lstrcmpiW(szClass, L"Shell_TrayWnd") == 0;
    return FALSE;
}

// 0x100009C50 HandleGhostMsg
void HandleGhostMsg(PORT_MESSAGE *pMsg, BOOL fSync)
{
    CGhostMgr *pMgr = CGhostMgr::GetInstance();
    if (!pMgr)
    {
        // BUG FIX (dwm.md section 10.1): the original returns here, and a sync request's sender waits until the port dies.
        if (fSync)
            ReplyToSyncGhostMsg(reinterpret_cast<GHOSTMSG *>(pMsg));
        return;
    }

    GHOSTWORKITEM *pItem = static_cast<GHOSTWORKITEM *>(WPF::g_pProcessHeap->Alloc(sizeof(GHOSTWORKITEM)));
    if (pItem)
    {
        memcpy(&pItem->msg, pMsg, sizeof(pItem->msg));
        pItem->pMgr = pMgr;
        pItem->fSync = fSync;
        pItem->fFromHeap = TRUE;
        if (QueueUserWorkItem(GhostLPCThreadProc, pItem, WT_EXECUTEDEFAULT))
            return;
        WPF::g_pProcessHeap->Free(pItem);
    }

    GHOSTWORKITEM item;
    memcpy(&item.msg, pMsg, sizeof(item.msg));
    item.fFromHeap = FALSE;
    item.pMgr = pMgr;
    item.fSync = fSync;
    GhostLPCThreadProc(&item);
}

// 0x100009CF8 GhostLPCThreadProc
// The original clears fSync and then tests it, for a reply that cannot happen: HandleRequest has replied.
DWORD WINAPI GhostLPCThreadProc(void *pvParameter)
{
    GHOSTWORKITEM *pItem = static_cast<GHOSTWORKITEM *>(pvParameter);
    pItem->pMgr->HandleRequest(&pItem->msg.info, pItem->fSync ? &pItem->msg : nullptr, nullptr);
    pItem->pMgr->Release();
    if (pItem->fFromHeap)
        WPF::g_pProcessHeap->Free(pItem);
    return 0;
}

// 0x10000E2E8 ReplyToSyncGhostMsg
BOOL ReplyToSyncGhostMsg(GHOSTMSG *pMsg)
{
    return SUCCEEDED(CDwmAppHost::ReplyToSessionPortMsg(&pMsg->header));
}

// 0x100010F70 IsWindowRectGreaterOrEqualToWorkArea
BOOL IsWindowRectGreaterOrEqualToWorkArea(HWND hWnd)
{
    HMONITOR hMonitor = MonitorFromWindow(hWnd, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO info;
    info.cbSize = sizeof(info);
    RECT rc;
    if (GetMonitorInfoW(hMonitor, &info) && GetWindowRect(hWnd, &rc) && rc.right - rc.left >= info.rcWork.right - info.rcWork.left)
        return rc.bottom - rc.top >= info.rcWork.bottom - info.rcWork.top;
    return FALSE;
}

// 0x1000131B4 ReportHangInternal
// The result is an NTSTATUS, compared as a HRESULT by its one caller. The last two parameters are 0 there and unused.
HRESULT ReportHangInternal(HWND hWnd, DWORD, const WCHAR *)
{
    DWORD dwProcessId;
    DWORD dwThreadId = GetWindowThreadProcessId(hWnd, &dwProcessId);
    WCHAR szName[260] = L"";
    WinSqmIncrementDWORD(nullptr, 0x6F9, 1);

    NTSTATUS status;
    if (!dwThreadId)
    {
        status = c_statusInvalidParameter;
    }
    else
    {
        WERSVC_MSG send = {};
        WERSVC_MSG reply;
        send.cbData = sizeof(WERSVC_MSG) - 0x28;
        send.cbTotal = sizeof(WERSVC_MSG);
        send.dwType = c_dwWerMsgHang;
        send.hang.dwProcessId = dwProcessId;
        send.hang.dwThreadId = dwThreadId;
        send.hang.hWnd = hWnd;
        send.hang.dwTick = GetTickCount();
        send.hang.szDesktop[0] = 0;

        DWORD cbNeeded;
        HDESK hDesktop = GetThreadDesktop(GetCurrentThreadId());
        if (!hDesktop || !GetUserObjectInformationW(hDesktop, UOI_NAME, send.hang.szDesktop, 0x208, &cbNeeded))
            send.hang.szDesktop[0] = 0;
        send.hang.dwZero = 0;

        status = WersvcSendMessage(&send, &reply);
        if (status < 0)
        {
            if (status == c_statusTimedOut || status == c_statusServiceNotActive)
                WinSqmIncrementDWORD(nullptr, 0x18D4, 1);
        }
        else if (status == c_statusTimeout)
        {
            WinSqmIncrementDWORD(nullptr, 0x18D4, 1);
        }
        else
        {
            WinSqmIncrementDWORD(nullptr, 0x18D5, 1);
            switch (reply.dwType)
            {
            case c_dwWerReplyDone:
                status = 0;
                break;

            case c_dwWerReplyResult:
                status = static_cast<NTSTATUS>(reply.ullResult);
                if (status >= 0)
                    status = c_statusUnsuccessful;
                break;

            case c_dwWerReplyDialog:
                if (reply.ullResult)
                {
                    RegisterErrorReportingDialog(reinterpret_cast<HWND>(reply.ullResult), dwProcessId);
                    status = 0;
                }
                break;

            default:
                status = c_statusUnsuccessful;
                break;
            }
        }
    }

    GetSqmApplicationName(dwProcessId, szName);
    SQM_STREAM_ENTRY rgEntries[3] = {};
    rgEntries[0].dwType = 1;
    rgEntries[0].dwValue = HashName(szName);
    rgEntries[1].dwType = 1;
    rgEntries[1].dwValue = 0;
    rgEntries[2].dwType = 1;
    rgEntries[2].dwValue = static_cast<DWORD>(status) | 0x10000000;
    WinSqmAddToStream(nullptr, 0x7CA, 3, rgEntries);
    return status;
}

// 0x1000134B4 CancelHangReporting
NTSTATUS CancelHangReporting(DWORD dwProcessId)
{
    WinSqmIncrementDWORD(nullptr, 0x6FA, 1);

    WERSVC_MSG send = {};
    WERSVC_MSG reply;
    send.cbData = sizeof(WERSVC_MSG) - 0x28;
    send.cbTotal = sizeof(WERSVC_MSG);
    send.dwType = c_dwWerMsgCancel;
    send.hang.dwProcessId = dwProcessId;
    NTSTATUS status = WersvcSendMessage(&send, &reply);
    if (status >= 0 && status != c_statusTimeout)
        status = 0;

    WCHAR szName[260] = L"";
    GetSqmApplicationName(dwProcessId, szName);
    SQM_STREAM_ENTRY rgEntries[2] = {};
    rgEntries[0].dwType = 1;
    rgEntries[0].dwValue = HashName(szName);
    rgEntries[1].dwType = 1;
    rgEntries[1].dwValue = static_cast<DWORD>(status) | 0x10000000;
    WinSqmAddToStream(nullptr, 0x7C9, 2, rgEntries);
    return status;
}
