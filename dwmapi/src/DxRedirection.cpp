// docs/Globals.md section 9: DX redirection and presentation, the private interface of the D3D runtimes (layer 7).
// Payloads: Messages.h, docs/dwmapi.md section 4.2. These exports mix the two channels: a win32k call and a port
// message, in an order that matters.

#include "DxRedirection.h"

#include "Exports.h"

#include <string.h>

#include "ApiCommon.h"
#include "CApiPortClient.h"
#include "CDwmHwndData.h"
#include "Messages.h"
#include "Registry.h"
#include "Sqm.h"
#include "Win32kPrivate.h"
#include "platform/DxSurface19041.h"
#include "platform/Platform.h"

// 0x7FF70F71080. 1 in the original's .data: a process starts as if #130 had already run, so its first #130 does nothing
// and its first #129 turns composition off.
int g_fEnableRedirectionCurrent = 1;

namespace
{
    const HRESULT c_hrRetry = (HRESULT)0x88980095;                     // the surface is not there yet: wait and ask again
    const HRESULT c_hrDisableComposition = (HRESULT)0x8898009A;        // the DWM asks the caller to turn composition off
    const HRESULT c_hrGdiRedirectionSurface = (HRESULT)0x00263005;     // DWM_S_GDI_REDIRECTION_SURFACE
    const HRESULT c_hrStateInvalid = (HRESULT)0x8007139F;              // HRESULT_FROM_WIN32(ERROR_INVALID_STATE)

    // DwmpDxGetWindowSharedSurface's flags (names guess).
    const DWORD c_dwFlagBltEvent = 0x01;        // signal the window's DX blt event instead of handing out a handle
    const DWORD c_dwFlagSharedOnly = 0x08;      // never share locally
    const DWORD c_dwFlagLocal = 0x10;           // share locally when the surface allows it

    // win32k's surface flag: the surface cannot be shared.
    const DWORD c_dwSurfaceNotShareable = 0x01;

    // The formats the DWM cannot share (D3DFMT/DXGI values as the runtimes pass them).
    bool IsUnshareableFormat(DWORD *pFormat)
    {
        return (int)*pFormat == 2 || ((int)*pFormat > 9 && ((int)*pFormat <= 11 || (int)*pFormat == 24));
    }

    // Negation in 32 bits, as the original's neg (INT_MIN stays INT_MIN).
    LONG Negate(LONG x)
    {
        return (LONG)(0u - (ULONG)x);
    }

#pragma pack(push, 4)
    // DwmpDxBindSwapChain's argument as the runtimes build it (field names guess): 0x28 bytes of header, then the two
    // halves of up to 31 pairs in two arrays.
    struct DX_SWAP_CHAIN_BINDING
    {
        ULONGLONG ull00;            // +0x00
        DWORD dw08;                 // +0x08
        DWORD dw0C;                 // +0x0C
        DWORD dw10;                 // +0x10
        ULONGLONG ull14;            // +0x14
        ULONGLONG ull1C;            // +0x1C
        DWORD cPairs;               // +0x24
        ULONGLONG rgFirst[31];      // +0x28
        ULONGLONG rgSecond[31];     // +0x120
    };
#pragma pack(pop)
    static_assert(offsetof(DX_SWAP_CHAIN_BINDING, cPairs) == 0x24, "DX_SWAP_CHAIN_BINDING layout");
    static_assert(offsetof(DX_SWAP_CHAIN_BINDING, rgSecond) == 0x120, "DX_SWAP_CHAIN_BINDING layout");
    static_assert(sizeof(DX_SWAP_CHAIN_BINDING) == 0x218, "DX_SWAP_CHAIN_BINDING layout");

    // The form NtUserSfmDxBindSwapChain reads: a 0x30-byte head (cPairs at +0x28), then cPairs pairs.
    struct SFM_SWAP_CHAIN_BINDING
    {
        ULONGLONG ull00;            // +0x00
        DWORD dw08;                 // +0x08
        DWORD dw0C;                 // +0x0C
        DWORD dw10;                 // +0x10
        ULONGLONG ull18;            // +0x18
        ULONGLONG ull20;            // +0x20
        DWORD cPairs;               // +0x28 at most 31
        struct
        {
            ULONGLONG ullFirst;
            ULONGLONG ullSecond;
        } rgPairs[31];              // +0x30
    };
    static_assert(offsetof(SFM_SWAP_CHAIN_BINDING, cPairs) == 0x28, "SFM_SWAP_CHAIN_BINDING layout");
    static_assert(offsetof(SFM_SWAP_CHAIN_BINDING, rgPairs) == 0x30, "SFM_SWAP_CHAIN_BINDING layout");
    static_assert(sizeof(SFM_SWAP_CHAIN_BINDING) == 0x220, "SFM_SWAP_CHAIN_BINDING layout");
}

// 0x7FF70F6A348 CreateDxBltEvent
// An auto-reset event DwmDxBltEvent_<id> that did not exist before, with id = (attempt << 32) | the window's low dword.
// An existing name is closed and the next attempt tried; so is a failure with ERROR_INVALID_HANDLE (a name taken by
// another kind of object), and any other failure whose code, with bit 28 set, is not negative (the code carries over
// as the result until the next attempt's formatting succeeds). Lines 0x8B (formatting), 0xA2.
// PORT10: Windows 7's DWM runs as the user, who may open the event by default. A later build's runs as its own account,
// which must be allowed to signal it, or every present waits its full 30 ms. As 10240's 0x180007418 (line 0x49).
HRESULT CreateDxBltEvent(HWND const hwnd, HANDLE *phEvent, ULONGLONG *pullId)
{
    HRESULT hr = S_OK;
    SECURITY_ATTRIBUTES sa = {sizeof(sa), nullptr, FALSE};
    if (!Platform::IsWin7() &&
        FAILED(hr = DwmpAllocateSecurityDescriptor(&sa.lpSecurityDescriptor, SYNCHRONIZE | EVENT_MODIFY_STATE)))
    {
        DoStackCapture(hr, 0x49);
        return hr;
    }
    ULONGLONG ullId = 0;
    HANDLE hEvent = nullptr;
    for (UINT uAttempt = 0; uAttempt < 0x7FFFFFFF;)
    {
        ullId = ((ULONGLONG)uAttempt << 32) | (DWORD)(ULONG_PTR)hwnd;
        WCHAR szName[32];
        hr = StringCchPrintfW(szName, 31, L"%s%I64x", L"DwmDxBltEvent_", ullId);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 0x8B);
            DwmpFreeSecurityDescriptor(sa.lpSecurityDescriptor);
            return hr;
        }
        hEvent = CreateEventW(&sa, FALSE, FALSE, szName);
        DWORD dwError = GetLastError();
        if (hEvent)
        {
            if (dwError == ERROR_ALREADY_EXISTS)
            {
                CloseHandle(hEvent);
                hEvent = nullptr;
            }
        }
        else if (dwError != ERROR_INVALID_HANDLE)
        {
            hr = (HRESULT)(dwError | 0x10000000);
            if (hr < 0)
            {
                DoStackCapture(hr, 0xA2);
                DwmpFreeSecurityDescriptor(sa.lpSecurityDescriptor);
                return hr;
            }
        }
        ++uAttempt;
        if (hEvent)
            break;
    }
    DwmpFreeSecurityDescriptor(sa.lpSecurityDescriptor);
    *phEvent = hEvent;
    *pullId = ullId;
    return hr;
}

// 0x7FF70F67670 UpdateDxBltEvent
// Under s_cs: the window's element (inserted if needed), its event created once, and the surface it is armed for.
// Lines 0x37 (insert), 0x3D (event).
HRESULT UpdateDxBltEvent(HWND hwnd, ULONGLONG ullUpdateId, HANDLE *phEvent, ULONGLONG *pullId)
{
    EnterCriticalSection(CDwmHwndData::s_cs);
    CDwmHwndData *pData;
    HRESULT hr = CDwmHwndData::InsertElement(hwnd, &pData);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 0x37);
    }
    else if (!pData->m_hDxBltEvent &&
             FAILED(hr = CreateDxBltEvent(hwnd, &pData->m_hDxBltEvent, &pData->m_ullDxBltEventId)))
    {
        DoStackCapture(hr, 0x3D);
    }
    else
    {
        pData->m_ullDxUpdateId = ullUpdateId;
        *phEvent = pData->m_hDxBltEvent;
        *pullId = pData->m_ullDxBltEventId;
    }
    LeaveCriticalSection(CDwmHwndData::s_cs);
    return hr;
}

// 0x7FF70F63BEC DwmpDxGetWindowSharedSurface
// #100 (d3d9, ddraw, dxgi, Magnification): the window's redirection surface for a present.
//
// Locally, when the caller allows it (flag 0x10 without 8), presents to the window are not queued, the format can be
// shared, and win32k's surface is shareable and on the caller's adapter: the answer is DWM_S_GDI_REDIRECTION_SURFACE
// with win32k's surface and format, and the handle win32k gave, or under flag 1 the window's DX blt event's id (the
// event is waited on for 30 ms when it is already armed for this surface). Otherwise, after a SqmVistaBlt with the
// reason, 0x80000001 to the DWM, which answers with the surface, format and handle (reply tag 0x80000002).
//
// No surface yet (locally, or 0x88980095 from the DWM): wait on DwmComposedEvent_<id> (reopened when the composition
// changed) up to 100 ms, or 5 ms without one, and start again with the attempt number one higher. 0x8898009A from the
// DWM turns composition off (DwmEnableComposition(0)). The result goes through the MIL table, and every failure but
// DWM_E_COMPOSITIONDISABLED and 0x80263005 becomes S_OK with *phSurface 0 (docs/dwmapi.md sections 7.4, 12.3). The
// original's Stop event reads *phSurface even when it is null (docs/dwmapi.md section 12.1). Lines 0xBC, 0xBD (nulls),
// 0xFC (win32k), 0x11F (event), 0x193 (send), 0x1B3 (DwmEnableComposition), 0x1C6 (tag).
HRESULT WINAPI DwmpDxGetWindowSharedSurface(HWND hwnd, ULONGLONG luidAdapter, ULONGLONG ullReserved, DWORD dwFlags,
                                            DWORD *pFormat, ULONGLONG *phSurface, ULONGLONG *pullHandle)
{
    ApiEventStart(ApipDxGetWindowSharedSurface_Start);
    HRESULT hr = S_OK;
    DWORD cAttempts = 0;
    UINT uCompositionId = DwmQueryCompositionId();
    HANDLE hComposedEvent = nullptr;
    ULONGLONG ullSurfaceHandle = 0;     // DwmGetDxSharedSurface's last out-parameter
    ULONGLONG luidSurface = 0;
    DWORD dwSurfaceFlags = 0;
    ULONGLONG ullHandle = 0;            // what *pullHandle gets

    if (!pFormat)
    {
        hr = E_INVALIDARG;
        DoStackCapture(hr, 0xBC);
    }
    else if (!phSurface)
    {
        hr = E_INVALIDARG;
        DoStackCapture(hr, 0xBD);
    }
    else
    {
        DWM_DX_GET_WINDOW_SHARED_SURFACE request = {};
        request.luidAdapter = luidAdapter;
        request.hwnd = hwnd;
        request.ullReserved = ullReserved;
        request.dwFormat = *pFormat;
        DWM_DX_SHARED_SURFACE_REPLY reply = {};
        *phSurface = 0;
        LONG hrReply = 0;
        bool fQueuedPresent = false;
        HANDLE hBltEvent = nullptr;
        ULONGLONG ullBltEventId = 0;
        ULONGLONG ullArmedUpdateId = 0;
        request.uCommand = DWMCMD_DX_GET_WINDOW_SHARED_SURFACE;
        request.dwFlags = dwFlags;

        EnterCriticalSection(CDwmHwndData::s_cs);
        if (CDwmHwndData *pData = CDwmHwndData::FindElement(hwnd))
        {
            fQueuedPresent = pData->m_fQueuedPresent;
            hBltEvent = pData->m_hDxBltEvent;
            ullBltEventId = pData->m_ullDxBltEventId;
            ullArmedUpdateId = pData->m_ullDxUpdateId;
        }
        LeaveCriticalSection(CDwmHwndData::s_cs);

        for (;;)
        {
            request.dwAttempt = cAttempts++;

            bool fAsk = true;
            if (Platform::IsDxSurfaceLocal())
            {
                // PORT10: 19041 and later never ask the DWM.
                fAsk = false;
                hrReply = Platform::GetSharedSurface19041(hwnd, luidAdapter, dwFlags, &reply);
                reply.uTag = DWMCMD_DX_SHARED_SURFACE_REPLY;
            }
            else if (!fQueuedPresent && (dwFlags & c_dwFlagLocal) && !(dwFlags & c_dwFlagSharedOnly) &&
                !IsUnshareableFormat(pFormat))
            {
                dwSurfaceFlags = 0;
                SetLastError(0);
                if (!DwmGetDxSharedSurface(hwnd, &reply.ullSurface, &luidSurface, &reply.dwFormat, &dwSurfaceFlags,
                                           &ullSurfaceHandle))
                {
                    hr = HrFromLastError();
                    DoStackCapture(hr, 0xFC);
                }
                if (SUCCEEDED(hr) && !(dwSurfaceFlags & c_dwSurfaceNotShareable) && luidAdapter == luidSurface)
                {
                    fAsk = false;
                    if (dwFlags & c_dwFlagBltEvent)
                    {
                        if (reply.ullSurface)
                        {
                            if (hBltEvent && ullArmedUpdateId == reply.ullSurface)
                            {
                                WaitForSingleObject(hBltEvent, 30);
                            }
                            else if (FAILED(hr = UpdateDxBltEvent(hwnd, reply.ullSurface, &hBltEvent, &ullBltEventId)))
                            {
                                DoStackCapture(hr, 0x11F);
                                ullHandle = 0;
                                break;
                            }
                            reply.ullHandle = ullBltEventId;
                        }
                    }
                    else
                    {
                        reply.ullHandle = ullSurfaceHandle;
                    }

                    if (reply.ullSurface)
                    {
                        // Answered locally: on as if the DWM had replied.
                        reply.uTag = DWMCMD_DX_SHARED_SURFACE_REPLY;
                        hrReply = c_hrGdiRedirectionSurface;
                    }
                    else
                    {
                        hrReply = c_hrRetry;
                    }
                }
            }

            if (fAsk)
            {
                if (WinSqmIsOptedIn_CachedInDwm())
                {
                    VistaBltReason reason;
                    if (!(dwFlags & c_dwFlagLocal) && (dwFlags & c_dwFlagSharedOnly))
                        reason = VistaBltSharedOnly;
                    else if (!(dwFlags & c_dwFlagLocal))
                        reason = VistaBltNotRequested;
                    else if (dwFlags & c_dwFlagSharedOnly)
                        reason = VistaBltBothFlags;
                    else if (IsUnshareableFormat(pFormat))
                        reason = VistaBltFormat;
                    else if (FAILED(hr))
                        reason = VistaBltNoSurface;
                    else if (dwSurfaceFlags & c_dwSurfaceNotShareable)
                        reason = VistaBltNotShareable;
                    else if (luidAdapter == luidSurface)
                        reason = VistaBltSameAdapter;
                    else
                        reason = VistaBltOtherAdapter;
                    SqmVistaBlt(reason);
                }

                hr = g_PortClient.SendRequest(&request, sizeof(request), &hrReply, &reply, sizeof(reply));
                if (FAILED(hr))
                {
                    DoStackCapture(hr, 0x193);
                    ullHandle = 0;
                    break;
                }
                if (hrReply == c_hrDisableComposition && FAILED(hr = DwmEnableComposition(DWM_EC_DISABLECOMPOSITION)))
                {
                    DoStackCapture(hr, 0x1B3);
                    ullHandle = 0;
                    break;
                }
            }

            if (hrReply != c_hrRetry)
            {
                if (hComposedEvent)
                    CloseHandle(hComposedEvent);
                if (hrReply < 0)
                {
                    ullHandle = 0;
                    hr = hrReply;
                }
                else if (reply.uTag != DWMCMD_DX_SHARED_SURFACE_REPLY)
                {
                    hr = E_UNEXPECTED;
                    DoStackCapture(hr, 0x1C6);
                    ullHandle = 0;
                }
                else
                {
                    ullHandle = reply.ullHandle;
                    *phSurface = reply.ullSurface;
                    *pFormat = reply.dwFormat;
                    hr = hrReply;
                }
                break;
            }

            // No surface yet: wait for the next composed frame.
            if (uCompositionId != DwmQueryCompositionId() && hComposedEvent)
            {
                CloseHandle(hComposedEvent);
                hComposedEvent = nullptr;
            }
            if (!hComposedEvent)
            {
                uCompositionId = DwmQueryCompositionId();
                OpenComposedEvent(uCompositionId, SYNCHRONIZE, &hComposedEvent);
            }
            if (hComposedEvent)
                WaitForSingleObject(hComposedEvent, 100);
            else
                Sleep(5);
        }
    }

    if (pullHandle)
        *pullHandle = ullHandle;
    if (DwmApiEventEnabled(ApipDxGetWindowSharedSurface_Stop))
    {
        Template_qpxxqqxp(Microsoft_Windows_Dwm_ApiHandle, &ApipDxGetWindowSharedSurface_Stop, hr, hwnd, luidAdapter,
                          ullReserved, dwFlags, cAttempts, ullHandle, (const void *)(phSurface ? *phSurface : 0));
    }
    hr = TranslateMilError(hr);
    if (FAILED(hr) && hr != c_hrCompositionDisabled && hr != (HRESULT)0x80263005)
    {
        hr = S_OK;
        if (phSurface)
            *phSurface = 0;
    }
    return hr;
}

// 0x7FF70F63C30 DwmpDxUpdateWindowSharedSurface
// #101 (d3d9, ddraw, dxgi): a present to the shared surface. Under flag 4 the dirty rectangle is clipped to the monitor
// (moved into window coordinates), or emptied if either rectangle cannot be had. win32k is hinted unless presents to
// the window are queued; then 0x80000003, async (line 0x23E). The original's Stop event reads the caller's rectangle
// even when it is null, ours zeroes then (docs/dwmapi.md section 12.1). The result goes through the MIL table.
HRESULT WINAPI DwmpDxUpdateWindowSharedSurface(HWND hwnd, ULONGLONG ullUpdateId, DWORD dwFlags, HMONITOR hMonitor,
                                               const RECT *prcDirty)
{
    ApiEventStart(ApipDxUpdateWindowSharedSurface_Start);
    DWM_DX_UPDATE_WINDOW_SHARED_SURFACE message = {};
    message.ullUpdateId = ullUpdateId;
    message.uCommand = DWMCMD_DX_UPDATE_WINDOW_SHARED_SURFACE;
    message.hwnd = hwnd;
    message.dwFlags = dwFlags;
    const RECT rcDirty = prcDirty ? *prcDirty : RECT();
    message.rcDirty = rcDirty;
    if (dwFlags & 4)
    {
        MONITORINFO mi;
        mi.cbSize = sizeof(mi);
        RECT rcWindow;
        if (GetMonitorInfoW(hMonitor, &mi) && GetWindowRect(hwnd, &rcWindow))
        {
            OffsetRect(&mi.rcMonitor, Negate(rcWindow.left), Negate(rcWindow.top));
            IntersectRect(&message.rcDirty, &message.rcDirty, &mi.rcMonitor);
        }
        else
        {
            memset(&message.rcDirty, 0, sizeof(message.rcDirty));
        }
    }

    bool fQueuedPresent = false;
    EnterCriticalSection(CDwmHwndData::s_cs);
    if (CDwmHwndData *pData = CDwmHwndData::FindElement(hwnd))
        fQueuedPresent = pData->m_fQueuedPresent;
    LeaveCriticalSection(CDwmHwndData::s_cs);
    if (!fQueuedPresent)
        DwmHintDxUpdate(hwnd, &message.rcDirty);

    HRESULT hr = g_PortClient.SendNotification(&message, sizeof(message));
    if (FAILED(hr))
        DoStackCapture(hr, 0x23E);
    if (DwmApiEventEnabled(ApipDxUpdateWindowSharedSurface_Stop))
    {
        Template_qpqqqq(Microsoft_Windows_Dwm_ApiHandle, &ApipDxUpdateWindowSharedSurface_Stop, hr, hwnd,
                        rcDirty.left, rcDirty.top, rcDirty.right, rcDirty.bottom);
    }
    return TranslateMilError(hr);
}

// 0x7FF70F67928 DwmpDxUpdateWindowRedirectionBltSurface
// #133 (Magnification): win32k is hinted unless flag 0x40; then 0x80000004, async (line 0x280). The original's Stop event
// reads the rectangle even when it is null, ours zeroes then (docs/dwmapi.md section 12.1). The result goes through the
// MIL table.
HRESULT WINAPI DwmpDxUpdateWindowRedirectionBltSurface(HWND hwnd, ULONGLONG ull1, ULONGLONG ull2, ULONGLONG ull3,
                                                       ULONGLONG ull4, DWORD dwFlags, const RECT *prcDirty)
{
    ApiEventStart(ApipDxUpdateWindowRedirectionBltSurface_Start);
    DWM_DX_UPDATE_WINDOW_REDIRECTION_BLT_SURFACE message = {};
    message.dwFlags = dwFlags;
    message.uCommand = DWMCMD_DX_UPDATE_WINDOW_REDIRECTION_BLT_SURFACE;
    message.hwnd = hwnd;
    message.rgull[0] = ull1;
    message.rgull[1] = ull2;
    message.rgull[2] = ull3;
    message.rgull[3] = ull4;
    message.rcDirty = prcDirty ? *prcDirty : RECT();
    if (!(dwFlags & 0x40))
        DwmHintDxUpdate(hwnd, &message.rcDirty);

    HRESULT hr = g_PortClient.SendNotification(&message, sizeof(message));
    if (FAILED(hr))
        DoStackCapture(hr, 0x280);
    if (DwmApiEventEnabled(ApipDxUpdateWindowRedirectionBltSurface_Stop))
    {
        Template_qpqqqq(Microsoft_Windows_Dwm_ApiHandle, &ApipDxUpdateWindowRedirectionBltSurface_Stop, hr, hwnd,
                        message.rcDirty.left, message.rcDirty.top, message.rcDirty.right, message.rcDirty.bottom);
    }
    return TranslateMilError(hr);
}

// 0x7FF70F67B28 DwmpDxSetContentHostingInformation
// #134 (Magnification): 0x80000005, async (line 0x2A9). Stop qpq (hr, the first argument, the second). The result goes
// through the MIL table.
HRESULT WINAPI DwmpDxSetContentHostingInformation(ULONGLONG ullHost, DWORD dwInfo)
{
    ApiEventStart(ApipDxSetContentHostingInformation_Start);
    DWM_DX_SET_CONTENT_HOSTING_INFORMATION message;
    message.uCommand = DWMCMD_DX_SET_CONTENT_HOSTING_INFORMATION;
    message.ullHost = ullHost;
    message.dwInfo = dwInfo;
    HRESULT hr = g_PortClient.SendNotification(&message, sizeof(message));
    if (FAILED(hr))
        DoStackCapture(hr, 0x2A9);
    if (DwmApiEventEnabled(ApipDxSetContentHostingInformation_Stop))
    {
        Template_qpq(Microsoft_Windows_Dwm_ApiHandle, &ApipDxSetContentHostingInformation_Stop, hr,
                     (const void *)ullHost, dwInfo);
    }
    return TranslateMilError(hr);
}

// 0x7FF70F67CA0 DwmpDxBindSwapChain
// #125 (d3d9, dxgi): the binding converted to win32k's aligned form (at most 31 pairs) and bound. ERROR_INVALID_STATE
// is DWM_E_COMPOSITIONDISABLED. Line 0x2DC. The original leaves the form's padding and unused pairs uninitialized;
// win32k reads the head and cPairs pairs only.
HRESULT WINAPI DwmpDxBindSwapChain(HWND hwnd, const void *pBinding, ULONGLONG *phSwapChain)
{
    HRESULT hr = S_OK;
    const DX_SWAP_CHAIN_BINDING *pIn = static_cast<const DX_SWAP_CHAIN_BINDING *>(pBinding);
    SFM_SWAP_CHAIN_BINDING binding;
    memset(&binding, 0, sizeof(binding));
    binding.ull00 = pIn->ull00;
    binding.dw08 = pIn->dw08;
    binding.dw0C = pIn->dw0C;
    binding.dw10 = pIn->dw10;
    binding.ull18 = pIn->ull14;
    binding.ull20 = pIn->ull1C;
    binding.cPairs = pIn->cPairs < 31 ? pIn->cPairs : 31;
    for (UINT i = 0; i < binding.cPairs; ++i)
    {
        binding.rgPairs[i].ullFirst = pIn->rgFirst[i];
        binding.rgPairs[i].ullSecond = pIn->rgSecond[i];
    }
    SetLastError(0);
    if (!SfmDxBindSwapChain(hwnd, &binding, phSwapChain))
    {
        hr = HrFromLastError();
        DoStackCapture(hr, 0x2DC);
        if (hr == c_hrStateInvalid)
            hr = c_hrCompositionDisabled;
    }
    return hr;
}

// 0x7FF70F67DA0 DwmpDxUnbindSwapChain
// #126 (d3d9, dxgi). Line 0x2F6.
HRESULT WINAPI DwmpDxUnbindSwapChain(ULONGLONG ullSwapChain)
{
    HRESULT hr = S_OK;
    SetLastError(0);
    if (!SfmDxReleaseSwapChain(&ullSwapChain, nullptr))
    {
        hr = HrFromLastError();
        DoStackCapture(hr, 0x2F6);
    }
    return hr;
}

// 0x7FF70F67E00 DwmpDxgiDisableRedirection
// #129 (d3d9, ddraw): undoes #130, turning composition off (fRestore: until the process ends, DWM_EC 2) if this process
// turned it on through #130, or has not called #129 yet (the flag starts set). No checks, no captures of its own, no ETW
// of its own.
HRESULT WINAPI DwmpDxgiDisableRedirection(BOOL fRestore)
{
    HRESULT hr = S_OK;
    if (g_fEnableRedirectionCurrent)
    {
        hr = DwmEnableComposition(fRestore ? 2 : DWM_EC_DISABLECOMPOSITION);
        if (SUCCEEDED(hr))
            g_fEnableRedirectionCurrent = 0;
    }
    return hr;
}

// 0x7FF70F645B0 DwmpDxgiEnableRedirection
// #130 (d3d9, ddraw): DwmEnableComposition(DWM_EC_ENABLECOMPOSITION) once, remembered for #129; nothing until a #129 has
// cleared the flag, which starts set.
HRESULT WINAPI DwmpDxgiEnableRedirection()
{
    HRESULT hr = S_OK;
    if (!g_fEnableRedirectionCurrent)
    {
        hr = DwmEnableComposition(DWM_EC_ENABLECOMPOSITION);
        if (SUCCEEDED(hr))
            g_fEnableRedirectionCurrent = 1;
    }
    return hr;
}

// 0x7FF70F683DC DwmSetPresentParameters
// #151: the parameters are copied into the message before anything else (no null check), then cbSize must be 40
// (0x88980090, line 0x8E). With fQueue: a source rate with both parts non-zero (line 0x98), or a sampling below 2,
// signed (line 0x9F), and a non-zero refresh count (line 0xA3); and at least two buffers (line 0xA9). 0x8000000D (line
// 0xB1); the reply must carry the tag 0x8000000E (line 0xBE) and gives cBuffer back. On success fQueue is recorded in
// the window's CDwmHwndData (line 0xCC), for #100 and #101. The result goes through the MIL table.
HRESULT WINAPI DwmSetPresentParameters(HWND hwnd, DWM_PRESENT_PARAMETERS *pPresentParams)
{
    DWM_SET_PRESENT_PARAMETERS message = {};
    message.uCommand = DWMCMD_SET_PRESENT_PARAMETERS;
    DWM_PRESENT_PARAMETERS_REPLY reply;
    reply.uTag = DWMCMD_PRESENT_PARAMETERS_REPLY;
    reply.cBuffer = 0;
    message.hwnd = hwnd;
    memcpy(&message.params, pPresentParams, sizeof(message.params));
    ApiEventStart(ApiSetPresentParameters_Start);

    HRESULT hr;
    UINT line = 0;
    if (pPresentParams->cbSize != sizeof(DWM_PRESENT_PARAMETERS))
    {
        hr = c_hrBadLength;
        line = 0x8E;
    }
    else if (pPresentParams->fQueue && pPresentParams->fUseSourceRate &&
             (!pPresentParams->rateSource.uiDenominator || !pPresentParams->rateSource.uiNumerator))
    {
        hr = E_INVALIDARG;
        line = 0x98;
    }
    else if (pPresentParams->fQueue && !pPresentParams->fUseSourceRate && (int)pPresentParams->eSampling >= 2)
    {
        hr = E_INVALIDARG;
        line = 0x9F;
    }
    else if (pPresentParams->fQueue && !pPresentParams->fUseSourceRate && !pPresentParams->cRefreshesPerFrame)
    {
        hr = E_INVALIDARG;
        line = 0xA3;
    }
    else if (pPresentParams->fQueue && pPresentParams->cBuffer < 2)
    {
        hr = E_INVALIDARG;
        line = 0xA9;
    }
    else
    {
        LONG hrReply;
        hr = g_PortClient.SendRequest(&message, sizeof(message), &hrReply, &reply, sizeof(reply));
        if (FAILED(hr))
        {
            line = 0xB1;
        }
        else if (SUCCEEDED(hr = hrReply))
        {
            if (reply.uTag != DWMCMD_PRESENT_PARAMETERS_REPLY)
            {
                hr = E_UNEXPECTED;
                line = 0xBE;
            }
            else
            {
                pPresentParams->cBuffer = reply.cBuffer;
                EnterCriticalSection(CDwmHwndData::s_cs);
                CDwmHwndData *pData;
                hr = CDwmHwndData::InsertElement(hwnd, &pData);
                if (FAILED(hr))
                    DoStackCapture(hr, 0xCC);
                else
                    pData->m_fQueuedPresent = pPresentParams->fQueue != FALSE;
                LeaveCriticalSection(CDwmHwndData::s_cs);
            }
        }
    }
    if (line)
        DoStackCapture(hr, line);

    ApiEventStop(ApiSetPresentParameters_Stop, hr);
    return TranslateMilError(hr);
}

// 0x7FF70F68684 DwmSetDxFrameDuration
// #148 (evr): 0x80000010, async (line 0xEB). No checks, no ETW.
HRESULT WINAPI DwmSetDxFrameDuration(HWND hwnd, INT cRefreshes)
{
    DWM_SET_DX_FRAME_DURATION message = {};
    message.uCommand = DWMCMD_SET_DX_FRAME_DURATION;
    message.hwnd = hwnd;
    message.cRefreshes = cRefreshes;
    HRESULT hr = g_PortClient.SendNotification(&message, sizeof(message));
    if (FAILED(hr))
        DoStackCapture(hr, 0xEB);
    return hr;
}

// 0x7FF70F686E0 DwmModifyPreviousDxFrameDuration
// #145 (evr): 0x8000000F, async (line 0x109). No checks, no ETW.
HRESULT WINAPI DwmModifyPreviousDxFrameDuration(HWND hwnd, INT cRefreshes, BOOL fRelative)
{
    DWM_MODIFY_PREVIOUS_DX_FRAME_DURATION message = {};
    message.uCommand = DWMCMD_MODIFY_PREVIOUS_DX_FRAME_DURATION;
    message.hwnd = hwnd;
    message.fRelative = fRelative;
    message.cRefreshes = cRefreshes;
    HRESULT hr = g_PortClient.SendNotification(&message, sizeof(message));
    if (FAILED(hr))
        DoStackCapture(hr, 0x109);
    return hr;
}
