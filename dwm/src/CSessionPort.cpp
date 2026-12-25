#include "CSessionPort.h"

#include <stdlib.h>
#include <string.h>

#include "CDwmAppHost.h"
#include "CEventHandle.h"
#include "CPortClient.h"
#include "CPortMessage.h"
#include "Etw.h"
#include "Globals.h"
#include "Instrumentation.h"
#include "platform/Hosted.h"
#include "platform/Takeover.h"
#include "protocol/OpenDwmProtocol.h"

extern "C" {
BOOL WINAPI RegisterSessionPort(HANDLE hPort, HANDLE hEvent);
BOOL WINAPI UnregisterSessionPort();
BOOL WINAPI CheckDesktopByThreadId(DWORD dwThreadId);
HRESULT WINAPI DwmRedirectionManagerWaitForMultipleObjects(DWORD cHandles, HANDLE *phHandles, DWORD *pdwIndex);
}

namespace
{
    const ULONG c_uWallpaperChanged = 0x4000000A;
    const ULONG c_uShadowsChanged = 0x4000000B;
    const ULONG c_uSettingsChange = 0x4000002F;
    const ULONG c_uGhostMessage = 0x40000036;
    const ULONG c_uPolicyChange = 0x40000039;
    const ULONG c_uTerminateOrphan = 0x4000003B;
    const ULONG c_uExitRequest = 0xF0000000;
    const DWORD c_cchName = 59;

    void WriteLpcEvent(const EVENT_DESCRIPTOR &descriptor, ULONG uCommand)
    {
        if (EtwEnabled(Microsoft_Windows_Dwm_Udwm_Provider_Context, descriptor))
            Template_q(Microsoft_Windows_Dwm_UdwmHandle, &descriptor, uCommand);
    }
}

#define CHECK_PORT_HR(hr, line) \
    MilInstrumentationCheckHR(5, MILINSTRUMENTATIONHRESULTLIST, ARRAYSIZE(MILINSTRUMENTATIONHRESULTLIST), hr, line)

void CSessionPort::LayoutCheck()
{
    static_assert(offsetof(CSessionPort, m_hWndNotify) == 0x88, "CSessionPort layout");
    static_assert(offsetof(CSessionPort, m_dwSessionId) == 0x90, "CSessionPort layout");
    static_assert(offsetof(CSessionPort, m_dwServiceProcessId) == 0x98, "CSessionPort layout");
    static_assert(offsetof(CSessionPort, m_hServiceProcess) == 0xA0, "CSessionPort layout");
    static_assert(offsetof(CSessionPort, m_hEvent) == 0xA8, "CSessionPort layout");
    static_assert(offsetof(CSessionPort, m_redirectionState) == 0xB0, "CSessionPort layout");
}

// Part of 0x100005A48, the dynamic initializer of s_SessionPort. The fields are zero there because the object is static.
CSessionPort::CSessionPort()
    : m_hWndNotify(nullptr), m_dwSessionId(0), m_dwServiceProcessId(0), m_hServiceProcess(nullptr), m_hEvent(nullptr)
{
}

// 0x10000EFAC CSessionPort::`vector deleting destructor'
CSessionPort::~CSessionPort()
{
    if (m_hEvent)
    {
        CloseHandle(m_hEvent);
        m_hEvent = nullptr;
    }
}

// 0x100005290 CSessionPort::InitializePort
// The original has hWndNotify built in as s_hWndNotify, cchPortName as 59 and this as s_SessionPort. DwmStartupEvent is
// signalled whether or not the port came up, so that DwmpStartupViaUserInit does not wait for nothing.
HRESULT CSessionPort::InitializePort(HWND hWndNotify, WCHAR *pszPortName, DWORD cchPortName)
{
    static const LONG s_rgExpected[] = {(LONG)0x80070224};

    WCHAR szObjectName[c_cchName] = {};
    WCHAR szPortName[c_cchName] = {};
    CEventHandle startupEvent;
    HRESULT hr;
    NTSTATUS status;
    UINT line;
    UNICODE_STRING name;
    OBJECT_ATTRIBUTES attributes;
    int iLow, iHigh;

    m_hWndNotify = hWndNotify;

    SetLastError(0);
    m_hEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (!m_hEvent)
    {
        hr = HrFromLastError();
        line = 0xB2;
        goto Failed;
    }

    SetLastError(0);
    if (!ProcessIdToSessionId(GetCurrentProcessId(), &m_dwSessionId))
    {
        hr = HrFromLastError();
        line = 0xB5;
        goto Failed;
    }

    srand(GetTickCount());
    if (m_dwSessionId)
    {
        hr = StringCchPrintfW(szObjectName, c_cchName, L"\\Sessions\\%d", m_dwSessionId);
        if (FAILED(hr))
        {
            line = 0xC5;
            goto Failed;
        }
    }

    iLow = rand() % 0xFFFF;
    iHigh = rand() % 0xFFFF;
    hr = StringCchPrintfW(szPortName, c_cchName, L"\\BaseNamedObjects\\Dwm-%04X-ApiPort-%04X", iHigh, iLow);
    if (FAILED(hr))
    {
        line = 0xCE;
        goto Failed;
    }

    hr = StringCchCatW(szObjectName, c_cchName, szPortName);
    if (FAILED(hr))
    {
        line = 0xD4;
        goto Failed;
    }

    // PORT10: takeover on 10240 (docs/win10-plan.md, Phase 4). 10240's dwmapi and dwminit connect to a fixed name,
    // [\Sessions\<id>]\Windows\DwmApiPort, without asking uxsms, and this process runs as DWM-n, whose default DACL
    // would shut every user process out: the name and the security are 10240 dwmredir's.
    if (Takeover::IsTakeover())
    {
        PSECURITY_DESCRIPTOR psd = nullptr;
        hr = Takeover::GetApiPortName(m_dwSessionId, szObjectName, c_cchName);
        if (SUCCEEDED(hr))
            hr = Takeover::CreateApiPortSecurity(&psd);
        if (FAILED(hr))
        {
            line = 0xF8;
            goto Failed;
        }
        RtlInitUnicodeString(&name, szObjectName);
        InitializeObjectAttributes(&attributes, &name, 0, nullptr, psd);
        status = NtCreateWaitablePort(&m_hPort, &attributes, 64, c_cbMaxMessage, 0x2000);
        LocalFree(psd);
        Hosted::Log(L"session port %s: 0x%08X", szObjectName, status);
    }
    else
    {
        RtlInitUnicodeString(&name, szObjectName);
        InitializeObjectAttributes(&attributes, &name, 0, nullptr, nullptr);
        status = NtCreateWaitablePort(&m_hPort, &attributes, 64, c_cbMaxMessage, 0x2000);
    }
    if (status < 0)
    {
        hr = HrFromNtStatus(status);
        line = 0xF8;
        goto Failed;
    }

    hr = StringCchCopyW(pszPortName, cchPortName, szObjectName);
    if (FAILED(hr))
    {
        line = 0xFF;
        goto Failed;
    }

    hr = StartPortThread(m_hPort, true);
    if (FAILED(hr))
    {
        line = 0x102;
        goto Failed;
    }

    SetLastError(0);
    CDwmAppHost::s_dwLpcThreadId = GetThreadId(m_hThread);
    if (!CDwmAppHost::s_dwLpcThreadId)
    {
        hr = HrFromLastError();
        line = 0x105;
        goto Failed;
    }

    m_redirectionState.SetClientPort(m_hPort);
    m_redirectionState.SetSessionEvent(m_hEvent);
    SetLastError(0);
    if (!RegisterSessionPort(m_hPort, m_hEvent))
    {
        hr = HrFromLastError();
        line = 0x10C;
        goto Failed;
    }
    goto Done;

Failed:
    MilInstrumentationCheckHR(5, s_rgExpected, ARRAYSIZE(s_rgExpected), hr, line);

Done:
    if (SUCCEEDED(startupEvent.Open(L"DwmStartupEvent", EVENT_MODIFY_STATE)))
        startupEvent.Set();
    return hr;
}

// 0x10000F18C CSessionPort::TerminatePort
HRESULT CSessionPort::TerminatePort()
{
    HRESULT hr = S_OK;
    if (m_fThreadRunning)
    {
        hr = StopPortThread(true);
        if (FAILED(hr))
            CHECK_PORT_HR(hr, 0x130);
        UnregisterSessionPort();
        m_redirectionState.SetClientPort(nullptr);
    }
    return hr;
}

// 0x100005654 CSessionPort::SetSessionInitInfo
// The original has init built in as s_SessionInit.
HRESULT CSessionPort::SetSessionInitInfo(const SESSION_INIT &init)
{
    m_dwServiceProcessId = init.dwServiceProcessId;
    m_hServiceProcess = init.hServiceProcess;

    HANDLE hWait;
    SetLastError(0);
    if (!RegisterWaitForSingleObject(&hWait, m_hServiceProcess, TerminateIfOrphaned, nullptr, INFINITE,
                                     WT_EXECUTEONLYONCE))
    {
        HRESULT hr = HrFromLastError();
        CHECK_PORT_HR(hr, 0x15A);
        return hr;
    }
    return S_OK;
}

// 0x10000F208 CSessionPort::TerminateIfOrphaned
void CALLBACK CSessionPort::TerminateIfOrphaned(void *, BOOLEAN)
{
    UnregisterSessionPort();
    CDwmAppHost::Exit(0xD0000450);
}

// PORT10: takeover (docs/win10-plan.md section 6, 2026-12-12, "the IFEO launcher replaced"). On 10240 dwminit, in
// winlogon, starts this process (through the filtered IFEO value tools/win10/dwmswitch.ps1 writes), and winlogon takes
// uxsms's place: it sends dwminit's exit request (Messages10240.inl, 0x20000001 as Windows 7's 0xF0000000), the one
// sender that request is believed from. And as uxsms's end ends Windows 7's DWM, the end of OpenDWM's choice ends this
// one: when the IFEO value no longer names it, it steps aside (StepAside). A watch that fails is logged and this DWM
// stays: ending it would only have dwminit start it again.
void CSessionPort::WatchChoice()
{
    m_dwServiceProcessId = Takeover::Winlogon();
    const HRESULT hr = Takeover::WatchChoice(StepAside, this);
    Hosted::Log(L"winlogon %u; IFEO watch hr 0x%08X", (DWORD)m_dwServiceProcessId, hr);
}

// PORT10: TerminateIfOrphaned on 10240, with two differences. The port stays registered: UnregisterSessionPort would
// end the registration without asking winlogon for another DWM (10240 win32kbase NtUserUnregisterSessionPort
// 0x1C00B38B0 calls xxxDwmProcessShutdown(0)), and the next DWM is the one dwminit starts now, System32's. And the port
// is closed first. win32k asks for the next DWM when this process's last GUI thread ends (xxxDestroyThreadInfo
// 0x1C004F3B0, xxxDwmProcessShutdown(1)), before the process's handles are closed, and the next DWM creates
// [\Sessions\<id>]\Windows\DwmApiPort, a name this port keeps until its last handle is closed: Windows' own DWM then
// failed with STATUS_OBJECT_NAME_COLLISION and dwminit started no other (docs/win10-plan.md section 6, 2026-11-21).
// m_hPort is the port's only handle (win32k holds the object by pointer).
void CALLBACK CSessionPort::StepAside(void *pv, BOOLEAN)
{
    static_cast<CSessionPort *>(pv)->ClosePort();
    CDwmAppHost::Exit(0xD0000450);
}

// 0x100002088 CSessionPort::NotifySettingsChange
HRESULT CSessionPort::NotifySettingsChange(DWORD dwFlags)
{
    CPortClient client(0, nullptr);
    HRESULT hr = client.ConnectWithPort(m_hPort);
    if (FAILED(hr))
    {
        CHECK_PORT_HR(hr, 0x190);
        return hr;
    }

    DWORD rgdw[2] = {c_uSettingsChange, dwFlags};
    hr = client.SendComplexAsyncRequest(c_uSettingsChange, rgdw, sizeof(rgdw));
    if (FAILED(hr))
        CHECK_PORT_HR(hr, 0x196);
    return hr;
}

// 0x1000059E0 CSessionPort::NotifyPolicyChange
HRESULT CSessionPort::NotifyPolicyChange()
{
    CPortClient client(0, nullptr);
    HRESULT hr = client.ConnectWithPort(m_hPort);
    if (FAILED(hr))
    {
        CHECK_PORT_HR(hr, 0x174);
        return hr;
    }

    hr = client.SendSimpleAsyncRequest(c_uPolicyChange);
    if (FAILED(hr))
        CHECK_PORT_HR(hr, 0x176);
    return hr;
}

// 0x100002A14 CSessionPort::SwitchRedirectionState
// fAsync sends the input through the port, for threads other than the port thread.
HRESULT CSessionPort::SwitchRedirectionState(RedirectionStateSwitchInput::Enum input, bool fAsync)
{
    HRESULT hr;
    if (fAsync)
    {
        hr = m_redirectionState.SendSwitchRedirectionState(input);
        if (FAILED(hr))
            CHECK_PORT_HR(hr, 0x2D7);
    }
    else
    {
        hr = m_redirectionState.ProcessInput(input);
        if (FAILED(hr))
            CHECK_PORT_HR(hr, 0x2DB);
    }
    return hr;
}

// 0x1000067F0 CSessionPort::InvalidateGraphicsCapabilities
void CSessionPort::InvalidateGraphicsCapabilities()
{
    m_redirectionState.InvalidateGraphicsCapabilities();
}

// 0x100006930 CSessionPort::IsCompositionCapable
bool CSessionPort::IsCompositionCapable()
{
    return m_redirectionState.IsCompositionCapable();
}

// 0x10000F1F4 CSessionPort::IsCompositionActive
bool CSessionPort::IsCompositionActive()
{
    return m_redirectionState.IsCompositionActive();
}

// 0x100001020 CSessionPort::WaitForMultipleObjects
HRESULT CSessionPort::WaitForMultipleObjects(DWORD *pdwIndex)
{
    HANDLE hPort = m_hPort;
    HRESULT hr = DwmRedirectionManagerWaitForMultipleObjects(1, &hPort, pdwIndex);
    if (FAILED(hr))
        CHECK_PORT_HR(hr, 0x1AE);
    return hr;
}

// 0x100001820 CSessionPort::ProcessConnect
// uxsms may always connect. Anyone else needs a thread on this thread's desktop (dwm.md section 4). The original has the
// failure without a check: InternalProcessConnect expects it. An admitted client then says, or not, which OpenDWM
// protocol it speaks (below).
HRESULT CSessionPort::ProcessConnect(CPortMessage *pMessage, bool *pfConnected)
{
    PORT_MESSAGE *pMsg = pMessage->GetPortMessage();
    *pfConnected = false;

    ULONG_PTR dwProcessId = (DWORD)(ULONG_PTR)pMsg->ClientId.UniqueProcess;
    if (dwProcessId != m_dwServiceProcessId && !CheckDesktopByThreadId((DWORD)(ULONG_PTR)pMsg->ClientId.UniqueThread))
        return E_ACCESSDENIED;

    // PROTOCOL: our dwmapi's hello, in the connection information (docs/protocol.md); the original ignores it. The
    // answer goes over it, and the kernel copies it back to the client with the accept.
    USHORT wProtocolMajor = 0, wProtocolMinor = 0;
    BYTE *pbInfo = reinterpret_cast<BYTE *>(pMsg) + sizeof(PORT_MESSAGE);
    OpenDwmProtocol::HELLO hello;
    if (OpenDwmProtocol::ReadHello(pbInfo, (USHORT)pMsg->DataLength, OpenDwmProtocol::c_dwClientMagic, &hello))
    {
        if (!OpenDwmProtocol::IsMajorSupported(hello.wMajor))
        {
            // A protocol this DWM does not speak (a newer dwmapi): refused (docs/protocol.md, "Unsupported versions").
            return HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH);
        }
        OpenDwmProtocol::HELLO answer = OpenDwmProtocol::AnswerHello(hello);
        memcpy(pbInfo, &answer, sizeof(answer));
        wProtocolMajor = answer.wMajor;
        wProtocolMinor = answer.wMinor;
    }

    HRESULT hr = PortCompleteConnect(pMsg, reinterpret_cast<void *>(dwProcessId), wProtocolMajor, wProtocolMinor);
    if (SUCCEEDED(hr))
        *pfConnected = true;
    return hr;
}

// 0x100006284 CSessionPort::ProcessDisconnect
HRESULT CSessionPort::ProcessDisconnect(PORT_CONTEXT *pContext, bool fLastOfProcess)
{
    HRESULT hr = S_OK;
    if (fLastOfProcess)
    {
        hr = m_redirectionState.ProcessClientDisconnect((DWORD)(ULONG_PTR)pContext->pvClient);
        if (FAILED(hr))
            CHECK_PORT_HR(hr, 0x79);
    }
    // BUG FIX (dwm.md §10.3): the original returns here on failure, which keeps the context and its port.
    PortCompleteDisconnect(pContext);
    return hr;
}

// 0x1000015C0 CSessionPort::ReplyToSyncMsg
// After the port thread has stopped a deferred reply goes nowhere, and a client that died is not an error.
HRESULT CSessionPort::ReplyToSyncMsg(PORT_MESSAGE *pMsg, bool fWriteStopEvent)
{
    LpcVerifyOutgoingPayloadSize(pMsg);
    if (m_fThreadRunning)
    {
        NTSTATUS status = NtReplyPort(m_hPort, pMsg);
        if (status < 0 && status != c_statusPortDisconnected && status != c_statusInvalidMessage)
        {
            HRESULT hr = HrFromNtStatus(status);
            CHECK_PORT_HR(hr, 0x1CD);
            return hr;
        }
    }
    if (fWriteStopEvent)
        WriteLpcEvent(UdwmProcessLPCMessage_Stop, reinterpret_cast<LPC_COMMAND_MESSAGE *>(pMsg)->uCommand);
    return S_OK;
}

// 0x10000129C CSessionPort::ProcessCommand
// A message that fails a check here gets no reply, even a sync one: its sender waits until the port dies (dwm.md section 4).
HRESULT CSessionPort::ProcessCommand(CPortMessage *pMessage, const PORT_CONTEXT *pContext)
{
    static const LONG s_rgExpected[] = {
        E_OUTOFMEMORY,    E_OUTOFMEMORY,    (LONG)0x80070008, (LONG)0x800705AA, (LONG)0x800705AF,
        (LONG)0xD000009A, (LONG)0xD000012D, (LONG)0xD0000017, (LONG)0xD0000044, HRESULT_FROM_WIN32(ERROR_BAD_LENGTH),
    };

    LPC_COMMAND_MESSAGE *pMsg = reinterpret_cast<LPC_COMMAND_MESSAGE *>(pMessage->GetPortMessage());
    HRESULT hr = S_OK;
    bool fReply = false;
    bool fDispatch = false;
    const bool fKernel = (pMsg->header.Type & 0x8000) != 0;

    if (pMsg->header.TotalLength < (fKernel ? c_cbMinKernelMessage : c_cbMinUserMessage))
    {
        hr = HRESULT_FROM_WIN32(ERROR_BAD_LENGTH);
        MilInstrumentationCheckHR(5, s_rgExpected, ARRAYSIZE(s_rgExpected), hr, 0x208);
    }
    else
    {
        WriteLpcEvent(UdwmProcessLPCMessage_Start, pMsg->uCommand);

        const SHORT wType = pMsg->header.Type & c_wLpcTypeMask;
        if (wType == LPC_REQUEST)
        {
            if (pMsg->uCommand == c_uGhostMessage)
            {
                HandleGhostMsg(&pMsg->header, TRUE);
            }
            else if (pMsg->uCommand == c_uTerminateOrphan)
            {
                if (fKernel)
                {
                    if (pMsg->header.DataLength != 4)
                    {
                        hr = HRESULT_FROM_WIN32(ERROR_BAD_LENGTH);
                        MilInstrumentationCheckHR(5, s_rgExpected, ARRAYSIZE(s_rgExpected), hr, 0x238);
                    }
                    else
                    {
                        if (m_hServiceProcess && WaitForSingleObject(m_hServiceProcess, 0) == WAIT_OBJECT_0)
                            TerminateIfOrphaned(nullptr, FALSE);
                        fReply = true;
                    }
                }
            }
            else
            {
                fReply = true;
                fDispatch = true;
            }
        }
        else if (wType == LPC_DATAGRAM)
        {
            switch (pMsg->uCommand)
            {
            case c_uWallpaperChanged:
                NotifySettingsChange(2);
                break;

            case c_uShadowsChanged:
                NotifySettingsChange(0x100);
                break;

            case c_uGhostMessage:
                HandleGhostMsg(&pMsg->header, FALSE);
                break;

            case c_uExitRequest:
                if (m_hWndNotify && (ULONG_PTR)(DWORD)(ULONG_PTR)pMsg->header.ClientId.UniqueProcess == m_dwServiceProcessId)
                {
                    // PORT10: from 10240 on the request is winlogon's, at the session's end (WatchChoice). The process
                    // exits as win32k's DWM, still registered, as Windows' own does.
                    // BUG FIX: ours unregistered first until build 150. On 19041 the system input thread's end then
                    // waited for itself in win32k (EditionDeactivateMitInput 0x1C0109FF0 -> IOCPDispatcher::Close
                    // 0x1C00AFB30, which only the registered DWM passes), and neither the process nor the session ended.
                    CDwmAppHost::BeginExit();
                }
                break;

            default:
                fDispatch = true;
                break;
            }
        }

        if (fDispatch)
        {
            hr = m_redirectionState.ProcessCommand(pMessage, pContext);
            if (FAILED(hr))
                MilInstrumentationCheckHR(5, s_rgExpected, ARRAYSIZE(s_rgExpected), hr, 0x258);
        }

        if (fReply)
        {
            // Who took the reply writes the stop event: CPortMessage::ReplyToRequest.
            if (pMessage->IsReplyAsync())
            {
                if (IsOOM(hr))
                    CDwmAppHost::FatalError(hr, false);
                return hr;
            }

            HRESULT hrReply = pMessage->ReplyToRequest();
            if (FAILED(hrReply))
                MilInstrumentationCheckHR(5, s_rgExpected, ARRAYSIZE(s_rgExpected), hrReply, 0x269);
            if (SUCCEEDED(hr) && FAILED(hrReply))
                hr = hrReply;
        }
    }

    WriteLpcEvent(UdwmProcessLPCMessage_Stop, pMsg->uCommand);
    if (IsOOM(hr))
        CDwmAppHost::FatalError(hr, false);
    return hr;
}
