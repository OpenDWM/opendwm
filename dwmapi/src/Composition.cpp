// docs/Globals.md section 9: the port exports that control or query composition as a whole (layer 5). Payloads:
// Messages.h, docs/dwmapi.md section 4.

#include "Exports.h"

#include <string.h>

#include "ApiCommon.h"
#include "CApiPortClient.h"
#include "Messages.h"
#include "Sqm.h"
#include "Win32kPrivate.h"

DWORD g_dwLivePreviewSequence;

namespace
{
    // The SP1 and RTM sizes of DWM_TIMING_INFO; only the RTM one is public (#138).
    const UINT c_cbTimingInfo = 292;
    const UINT c_cbTimingInfoEx = 316;
}

const LONG c_rgApiListTransport[2] = {(LONG)0x80263001, (LONG)0x8000FFFF};
const LONG c_rgApiListPort[1] = {(LONG)0x80263001};
const LONG c_rgApiListArgs[2] = {(LONG)0x80263001, (LONG)0x80070057};
const LONG c_rgApiListAccess[3] = {(LONG)0x80263001, (LONG)0x80070005, (LONG)0x80070057};
// The original fills its third entry at the first call of DwmpStartOrStopFlip3D, before its one use.
const LONG c_rgApiListFlip3D[3] = {(LONG)0x80263001, (LONG)0x80070005, (LONG)0x80070032};

// 0x7FF70F670DC DwmEnableComposition
// #102: 0x4000001C with the action (0 off, 1 on, 2 off until the process ends: DWM_EC_*). Action above 2: line 0x45;
// send: line 0x4F. Once the request went through, whatever the reply, SQMAppDisablingComposition when opted in.
// ApipEnableComposition's Stop carries the action.
HRESULT WINAPI DwmEnableComposition(UINT uCompositionAction)
{
    HRESULT hr;
    ApiEventStart(ApipEnableComposition_Start);
    if (uCompositionAction > 2)
    {
        hr = E_INVALIDARG;
        DoStackCapture(hr, 0x45);
    }
    else
    {
        DWM_ENABLE_COMPOSITION message = {DWMCMD_ENABLE_COMPOSITION, uCompositionAction};
        LONG hrReply;
        hr = g_PortClient.SendRequest(&message, sizeof(message), &hrReply, nullptr, 0);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 0x4F);
        }
        else
        {
            hr = hrReply;
            if (WinSqmIsOptedIn_CachedInDwm())
                SQMAppDisablingComposition(uCompositionAction);
        }
    }

    if (DwmApiEventEnabled(ApipEnableComposition_Stop))
        Template_qq(Microsoft_Windows_Dwm_ApiHandle, &ApipEnableComposition_Stop, hr, uCompositionAction);
    return hr;
}

// 0x7FF70F67210 DwmpRestartComposition
// #103 (shell32, the theme control panel): 0x4000002A, async; dwm.exe restarts the composition. Line 0x93.
HRESULT WINAPI DwmpRestartComposition()
{
    ApiEventStart(ApipRestartComposition_Start);
    ULONG uCommand = DWMCMD_RESTART_COMPOSITION;
    HRESULT hr = g_PortClient.SendNotification(&uCommand, sizeof(uCommand));
    if (FAILED(hr))
        DoStackCapture(hr, 0x93);
    ApiEventStop(ApipRestartComposition_Stop, hr);
    return hr;
}

// 0x7FF70F68068 DwmpStartOrStopFlip3D
// #105 (explorer): 0x4000002B, the id alone. Line 0x1D. No ETW.
HRESULT WINAPI DwmpStartOrStopFlip3D()
{
    ULONG uCommand = DWMCMD_START_OR_STOP_FLIP3D;
    LONG hrReply;
    HRESULT hr = g_PortClient.SendRequest(&uCommand, sizeof(uCommand), &hrReply, nullptr, 0);
    if (FAILED(hr))
    {
        CheckApiHR(c_rgApiListFlip3D, hr, 0x1D);
        return hr;
    }
    return hrReply;
}

// 0x7FF70F64ABC DwmpIsCompositionCapable
// #106: 0x40000030, the reply in the same buffer; *pfCapable is cleared first. Lines 0x6A (null), 0x74 (send). The
// original leaves the request's +8 (the reply's slot) uninitialized; this one sends 0.
HRESULT WINAPI DwmpIsCompositionCapable(DWORD dwReserved, BOOL *pfCapable)
{
    HRESULT hr;
    ApiEventStart(ApipIsCompositionCapable_Start);
    if (!pfCapable)
    {
        hr = E_INVALIDARG;
        DoStackCapture(hr, 0x6A);
    }
    else
    {
        *pfCapable = FALSE;
        DWM_IS_COMPOSITION_CAPABLE message = {DWMCMD_IS_COMPOSITION_CAPABLE, dwReserved, 0};
        LONG hrReply;
        hr = g_PortClient.SendRequest(&message, sizeof(message), &hrReply, &message, sizeof(message));
        if (FAILED(hr))
        {
            DoStackCapture(hr, 0x74);
        }
        else
        {
            hr = hrReply;
            if (SUCCEEDED(hr))
                *pfCapable = message.fCapable;
        }
    }
    ApiEventStop(ApipIsCompositionCapable_Stop, hr);
    return hr;
}

// 0x7FF70F64B6C DwmpGetGlobalState
// #107 (shell32, the theme control panel): 20 bytes to udwm and back (0x40000035), copied out only on success. Lines
// 0xEC (null), 0xFD (send), 0xFF (reply).
HRESULT WINAPI DwmpGetGlobalState(BYTE *pbState)
{
    HRESULT hr;
    ApiEventStart(ApipGetGlobalState_Start);
    if (!pbState)
    {
        hr = E_INVALIDARG;
        CheckApiHR(c_rgApiListAccess, hr, 0xEC);
    }
    else
    {
        DWM_GLOBAL_STATE message;
        message.uCommand = DWMCMD_GET_GLOBAL_STATE;
        memcpy(message.rgbState, pbState, sizeof(message.rgbState));
        LONG hrReply;
        hr = g_PortClient.SendRequest(&message, sizeof(message), &hrReply, &message, sizeof(message));
        if (FAILED(hr))
            CheckApiHR(c_rgApiListAccess, hr, 0xFD);
        else if (FAILED(hr = hrReply))
            CheckApiHR(c_rgApiListAccess, hr, 0xFF);
        else
            memcpy(pbState, message.rgbState, sizeof(message.rgbState));
    }
    ApiEventStop(ApipGetGlobalState_Stop, hr);
    return hr;
}

// 0x7FF70F64630 DwmpActivateLivePreview
// #113 (explorer, AltTab): 0x4000003D. Mode outside 1..6: E_INVALIDARG with no capture. When activating on a local
// session, the sequence number advances and a Shell-Core PerfTrack event carries it (modes 3 to 5: 0x6A52, the others
// 0x6A51). Lines 0x58 (send), 0x59 (reply). Both events are tpq (fActivate, hwndTarget, mode); the Stop carries no
// HRESULT.
HRESULT WINAPI DwmpActivateLivePreview(BOOL fActivate, HWND hwndTarget, HWND hwndOwner, DWORD dwMode)
{
    if (DwmApiEventEnabled(ApipActivateLivePreview_Start))
        Template_tpq(Microsoft_Windows_Dwm_ApiHandle, &ApipActivateLivePreview_Start, fActivate, hwndTarget, dwMode);

    HRESULT hr;
    int iMode = (int)dwMode;
    if (iMode <= 0 || iMode > 6)
    {
        hr = E_INVALIDARG;
    }
    else
    {
        const EVENT_DESCRIPTOR &perfTrack =
            (iMode >= 3 && iMode <= 5) ? PerfTrack_InspectorWindow_Begin_Info : PerfTrack_InspectorGadget_Begin_Info;
        DWORD dwSequence;
        if (!fActivate || GetSystemMetrics(SM_REMOTECONTROL))
        {
            dwSequence = g_dwLivePreviewSequence;
        }
        else
        {
            dwSequence = ++g_dwLivePreviewSequence;
            if (EtwEnabled(Microsoft_Windows_Shell_Core_Provider_Context, perfTrack))
            {
                Template_q(Microsoft_Windows_Shell_CoreHandle, &perfTrack, dwSequence);
                dwSequence = g_dwLivePreviewSequence;
            }
        }

        DWM_ACTIVATE_LIVE_PREVIEW message = {};
        message.uCommand = DWMCMD_ACTIVATE_LIVE_PREVIEW;
        message.fActivate = fActivate;
        message.hwndTarget = hwndTarget;
        message.hwndOwner = hwndOwner;
        message.dwMode = dwMode;
        message.dwSequence = dwSequence;
        LONG hrReply;
        hr = g_PortClient.SendRequest(&message, sizeof(message), &hrReply, nullptr, 0);
        if (FAILED(hr))
            CheckApiHR(c_rgApiListPort, hr, 0x58);
        else if (FAILED(hr = hrReply))
            CheckApiHR(c_rgApiListPort, hr, 0x59);
    }

    if (DwmApiEventEnabled(ApipActivateLivePreview_Stop))
        Template_tpq(Microsoft_Windows_Dwm_ApiHandle, &ApipActivateLivePreview_Stop, fActivate, hwndTarget, dwMode);
    return hr;
}

// 0x7FF70F6826C DwmEnableMMCSS
// #123: 0x4000002D. Line 0x25. The Stop event carries the DWM's code; the caller gets it through the MIL table.
HRESULT WINAPI DwmEnableMMCSS(BOOL fEnableMMCSS)
{
    LONG hrReply = 0;
    ApiEventStart(ApiEnableMMCSS_Start);
    DWM_ENABLE_MMCSS message = {DWMCMD_ENABLE_MMCSS, fEnableMMCSS};
    HRESULT hr = g_PortClient.SendRequest(&message, sizeof(message), &hrReply, nullptr, 0);
    if (SUCCEEDED(hr))
        hr = hrReply;
    else
        DoStackCapture(hr, 0x25);
    ApiEventStop(ApiEnableMMCSS_Stop, hr);
    return TranslateMilError(hr);
}

// 0x7FF70F618A4 DwmpGetCompositionTimingInfoEx
// #132 (Magnification): cbSize 292 or 316, else 0x88980090 (line 0x2C). 0x8000000C with the window; the DWM writes
// DWM_TIMING_INFO into g_PortClientWithData's section, which stays locked from LockExtraDataPointer to the copy. On
// success cbSize bytes are copied out and cbSize is restored. Lines 0x25 (null), 0x35 (lock), 0x3A (send). The Stop
// event carries the untranslated code; the caller gets it through the MIL table.
HRESULT WINAPI DwmpGetCompositionTimingInfoEx(HWND hwnd, DWM_TIMING_INFO *pTimingInfo)
{
    void *pvView = nullptr;
    UINT cbSize = 0;
    HRESULT hr;
    ApiEventStart(ApiGetCompositionTimingInfo_Start);
    if (!pTimingInfo)
    {
        hr = E_INVALIDARG;
        DoStackCapture(hr, 0x25);
    }
    else if ((cbSize = pTimingInfo->cbSize) != c_cbTimingInfoEx && cbSize != c_cbTimingInfo)
    {
        hr = c_hrBadLength;
        DoStackCapture(hr, 0x2C);
    }
    else
    {
        DWM_GET_COMPOSITION_TIMING_INFO message = {DWMCMD_GET_COMPOSITION_TIMING_INFO, hwnd};
        LONG hrReply;
        hr = g_PortClientWithData.LockExtraDataPointer(c_cbTimingInfoExtraData, &pvView);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 0x35);
        }
        else if (FAILED(hr = g_PortClientWithData.SendRequest(&message, sizeof(message), &hrReply, nullptr, 0)))
        {
            DoStackCapture(hr, 0x3A);
        }
        else
        {
            hr = hrReply;
            if (SUCCEEDED(hr))
                memcpy(pTimingInfo, pvView, cbSize);
        }
    }

    ApiEventStop(ApiGetCompositionTimingInfo_Stop, hr);
    if (pvView)
        LeaveCriticalSection(g_PortClientWithData.Lock());
    if (SUCCEEDED(hr))
        pTimingInfo->cbSize = cbSize;
    return TranslateMilError(hr);
}

// 0x7FF70F6186C DwmGetCompositionTimingInfo
// #138: only the RTM size (292), else 0x88980090 untranslated (line 0x66, docs/dwmapi.md section 12.2); then #132.
// Lines 0x63 (null), 0x6A (#132). No ETW of its own.
HRESULT WINAPI DwmGetCompositionTimingInfo(HWND hwnd, DWM_TIMING_INFO *pTimingInfo)
{
    HRESULT hr;
    if (!pTimingInfo)
    {
        hr = E_INVALIDARG;
        DoStackCapture(hr, 0x63);
    }
    else if (pTimingInfo->cbSize != c_cbTimingInfo)
    {
        hr = c_hrBadLength;
        DoStackCapture(hr, 0x66);
    }
    else if (FAILED(hr = DwmpGetCompositionTimingInfoEx(hwnd, pTimingInfo)))
    {
        DoStackCapture(hr, 0x6A);
    }
    return hr;
}

// 0x7FF70F672F8 DwmFlush
// #136: 0x80000011, the id alone; the DWM replies at the next frame. Lines 0xB8 (send), 0xBA (reply).
HRESULT WINAPI DwmFlush()
{
    LONG hrReply = 0;
    ApiEventStart(ApiFlush_Start);
    ULONG uCommand = DWMCMD_FLUSH;
    HRESULT hr = g_PortClient.SendRequest(&uCommand, sizeof(uCommand), &hrReply, nullptr, 0);
    if (FAILED(hr))
        DoStackCapture(hr, 0xB8);
    else if (FAILED(hr = hrReply))
        DoStackCapture(hr, 0xBA);
    ApiEventStop(ApiFlush_Stop, hr);
    return hr;
}

// 0x7FF70F6811C DwmGetTransportAttributes
// #141: 0x4000000D; the reply must carry the tag 0x4000000F (else E_UNEXPECTED, line 0x84). *pfIsRemoting is always
// FALSE, the generation is gdi32's display uniqueness value. pfIsConnected is not checked for null. A failed reply is
// returned with no capture. Lines 0x66, 0x67 (null), 0x75 (send). No ETW.
HRESULT WINAPI DwmGetTransportAttributes(BOOL *pfIsRemoting, BOOL *pfIsConnected, DWORD *pDwGeneration)
{
    HRESULT hr;
    if (!pfIsRemoting)
    {
        hr = E_INVALIDARG;
        CheckApiHR(c_rgApiListTransport, hr, 0x66);
        return hr;
    }
    if (!pDwGeneration)
    {
        hr = E_INVALIDARG;
        CheckApiHR(c_rgApiListTransport, hr, 0x67);
        return hr;
    }

    LONG hrReply = 0;
    ULONG uCommand = DWMCMD_GET_TRANSPORT_ATTRIBUTES;
    DWM_TRANSPORT_ATTRIBUTES_REPLY reply;
    hr = g_PortClient.SendRequest(&uCommand, sizeof(uCommand), &hrReply, &reply, sizeof(reply));
    if (FAILED(hr))
    {
        CheckApiHR(c_rgApiListTransport, hr, 0x75);
        return hr;
    }
    hr = hrReply;
    if (FAILED(hr))
        return hr;
    if (reply.uTag != DWMCMD_TRANSPORT_ATTRIBUTES_REPLY)
    {
        hr = E_UNEXPECTED;
        CheckApiHR(c_rgApiListTransport, hr, 0x84);
        return hr;
    }
    *pfIsRemoting = FALSE;
    *pfIsConnected = reply.fIsConnected;
    *pDwGeneration = GdiEntry13();
    return hr;
}
