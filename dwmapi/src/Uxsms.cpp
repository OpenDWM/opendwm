// docs/Globals.md section 10, docs/dwmapi.md section 3.6: the exports that talk to \UxSmsApiPort directly, each on its
// own stack CPortClient, without a session port behind it.

#include "Exports.h"

#include "CApiPortClient.h"
#include "CEventHandle.h"
#include "Etw.h"
#include "Instrumentation.h"

namespace
{
    const ULONG c_uStartSession = 3;                // uxsms: start the sender's session (ProcessSessionStartup)
    const ULONG c_uIsSessionDwm = 0x40000025;       // uxsms: CServicePort::ProcessIsSessionDWM

    // uxsms 0x40000025: the request and its reply (DataLength 16 both ways).
    struct IS_SESSION_DWM_REQUEST
    {
        ULONG uCommand;         // +0x00 0x40000025
        DWORD dwProcessId;      // +0x04
    };
    static_assert(sizeof(IS_SESSION_DWM_REQUEST) == 8, "IS_SESSION_DWM_REQUEST layout");

    struct IS_SESSION_DWM_REPLY
    {
        ULONG uCommand;         // +0x00 (guess: the id echoed back; not read)
        BOOL fIsSessionDwm;     // +0x04
    };
    static_assert(sizeof(IS_SESSION_DWM_REPLY) == 8, "IS_SESSION_DWM_REPLY layout");
}

// 0x7FF70F62FBC DwmpStartupViaUserInit
// #115 userinit's: asks uxsms to start this session's DWM and waits up to dwTimeoutMs for DwmStartupEvent, which the
// DWM sets when it has started. With the DWM already running the wait times out (0x80070102). Each failure is
// captured (lines 0x1C connect, 0x1F event, 0x22 send, 0x25 wait). Results are not translated.
HRESULT WINAPI DwmpStartupViaUserInit(DWORD dwTimeoutMs)
{
    CPortClient client(0, nullptr);
    CEventHandle startupEvent;

    if (DwmApiEventEnabled(ApipStartupViaUserInit_Start))
        TemplateEventDescriptor(Microsoft_Windows_Dwm_ApiHandle, &ApipStartupViaUserInit_Start);

    HRESULT hr = client.ConnectWithName(c_szUxSmsApiPort, nullptr);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 0x1C);
    }
    else if (FAILED(hr = startupEvent.Create(FALSE, FALSE, L"DwmStartupEvent")))
    {
        DoStackCapture(hr, 0x1F);
    }
    else if (FAILED(hr = client.SendSimpleAsyncRequest(c_uStartSession)))
    {
        DoStackCapture(hr, 0x22);
    }
    else if (FAILED(hr = startupEvent.Wait(dwTimeoutMs)))
    {
        DoStackCapture(hr, 0x25);
    }

    if (DwmApiEventEnabled(ApipStartupViaUserInit_Stop))
        Template_q(Microsoft_Windows_Dwm_ApiHandle, &ApipStartupViaUserInit_Stop, hr);
    return hr;
}

// 0x7FF70F6875C DwmpIsSessionDWM
// #121: whether dwProcessId is this session's DWM, as uxsms knows it. *pfIsSessionDwm is cleared first and set only from
// a successful reply. The reply's HRESULT is returned as it is. Lines 0x42 (null), 0x46 (connect), 0x59 (send), 0x5B
// (reply). No ETW.
HRESULT WINAPI DwmpIsSessionDWM(DWORD dwProcessId, BOOL *pfIsSessionDwm)
{
    CPortClient client(0, nullptr);
    HRESULT hr;
    if (!pfIsSessionDwm)
    {
        hr = E_INVALIDARG;
        DoStackCapture(hr, 0x42);
        return hr;
    }

    *pfIsSessionDwm = FALSE;
    hr = client.ConnectWithName(c_szUxSmsApiPort, nullptr);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 0x46);
        return hr;
    }

    LONG hrReply = 0;
    IS_SESSION_DWM_REQUEST request = {c_uIsSessionDwm, dwProcessId};
    IS_SESSION_DWM_REPLY reply;
    hr = client.SendComplexSyncRequest(c_uIsSessionDwm, &request, sizeof(request), &reply, sizeof(reply), &hrReply);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 0x59);
        return hr;
    }

    hr = hrReply;
    if (FAILED(hr))
    {
        DoStackCapture(hr, 0x5B);
        return hr;
    }
    *pfIsSessionDwm = reply.fIsSessionDwm;
    return hr;
}
