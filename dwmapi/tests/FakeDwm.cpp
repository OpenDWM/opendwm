// The fake DWM: real LPC servers (FakeDwm.h).

#include "FakeDwm.h"

#include <stdio.h>
#include <string.h>

#include "Fakes.h"
#include "Test.h"
#include "protocol/OpenDwmProtocol.h"

namespace
{
    const SHORT LPC_REQUEST = 1;
    const SHORT LPC_DATAGRAM = 3;
    const SHORT LPC_PORT_CLOSED = 5;
    const SHORT LPC_CLIENT_DIED = 6;
    const SHORT LPC_CONNECTION_REQUEST = 10;
    const ULONG c_uQuit = 0xFFFFFFFF;
    const SIZE_T c_cbReceive = 0x400;
    const DWORD c_dwDwmProcessId = 0x1234;     // the pid that is the session's DWM, for 0x40000025

    typedef NTSTATUS(NTAPI *PFN_CREATE_PORT)(HANDLE *, OBJECT_ATTRIBUTES *, ULONG, ULONG, ULONG);
    typedef NTSTATUS(NTAPI *PFN_REPLY_WAIT_RECEIVE)(HANDLE, void **, PORT_MESSAGE *, PORT_MESSAGE *);
    typedef NTSTATUS(NTAPI *PFN_ACCEPT)(HANDLE *, void *, PORT_MESSAGE *, BOOLEAN, PORT_VIEW *, REMOTE_PORT_VIEW *);
    typedef NTSTATUS(NTAPI *PFN_COMPLETE)(HANDLE);
    typedef NTSTATUS(NTAPI *PFN_REPLY)(HANDLE, PORT_MESSAGE *);
    typedef NTSTATUS(NTAPI *PFN_REQUEST)(HANDLE, PORT_MESSAGE *);
    typedef NTSTATUS(NTAPI *PFN_CONNECT)(HANDLE *, UNICODE_STRING *, SECURITY_QUALITY_OF_SERVICE *, PORT_VIEW *,
                                         REMOTE_PORT_VIEW *, ULONG *, void *, ULONG *);
    typedef NTSTATUS(NTAPI *PFN_CLOSE)(HANDLE);

    struct Ntdll
    {
        PFN_CREATE_PORT pfnCreatePort;
        PFN_REPLY_WAIT_RECEIVE pfnReplyWaitReceive;
        PFN_ACCEPT pfnAccept;
        PFN_COMPLETE pfnComplete;
        PFN_REPLY pfnReply;
        PFN_REQUEST pfnRequest;
        PFN_CONNECT pfnConnect;
        PFN_CLOSE pfnClose;
    };

    const Ntdll &Nt()
    {
        static Ntdll s_nt;
        if (!s_nt.pfnCreatePort)
        {
            HMODULE h = GetModuleHandleW(L"ntdll.dll");
            s_nt.pfnReplyWaitReceive = (PFN_REPLY_WAIT_RECEIVE)GetProcAddress(h, "NtReplyWaitReceivePort");
            s_nt.pfnAccept = (PFN_ACCEPT)GetProcAddress(h, "NtAcceptConnectPort");
            s_nt.pfnComplete = (PFN_COMPLETE)GetProcAddress(h, "NtCompleteConnectPort");
            s_nt.pfnReply = (PFN_REPLY)GetProcAddress(h, "NtReplyPort");
            s_nt.pfnRequest = (PFN_REQUEST)GetProcAddress(h, "NtRequestPort");
            s_nt.pfnConnect = (PFN_CONNECT)GetProcAddress(h, "NtConnectPort");
            s_nt.pfnClose = (PFN_CLOSE)GetProcAddress(h, "NtClose");
            s_nt.pfnCreatePort = (PFN_CREATE_PORT)GetProcAddress(h, "NtCreatePort");
        }
        return s_nt;
    }

    volatile LONG s_cNames;

    // The bytes of a message from the id on, in hex.
    void AddMessage(const char *pszLabel, const char *pszKind, const LPC_COMMAND_MESSAGE *pMsg)
    {
        char sz[2 * 600 + 1];
        int cb = pMsg->header.TotalLength - (int)sizeof(PORT_MESSAGE);
        if (cb < 0)
            cb = 0;
        if (cb > 600)
            cb = 600;
        const BYTE *pb = reinterpret_cast<const BYTE *>(&pMsg->uCommand);
        for (int i = 0; i < cb; ++i)
            sprintf_s(sz + 2 * i, 3, "%02X", pb[i]);
        sz[2 * cb] = 0;
        Fakes::Add("%s %s data=%d total=%d %s", pszLabel, pszKind, pMsg->header.DataLength, pMsg->header.TotalLength,
                   sz);
    }

    bool DefaultUxSms(FakeDwm::Server *pServer, LPC_COMMAND_MESSAGE *pMsg, void *, SIZE_T)
    {
        BYTE *pbPayload = reinterpret_cast<BYTE *>(pMsg + 1);
        switch (pMsg->uCommand)
        {
        case 2:
        {
            memset(pbPayload, 0, 118);
            FakeDwm::g_session.CopyName(reinterpret_cast<WCHAR *>(pbPayload), 59);
            pMsg->hr = S_OK;
            pMsg->header.DataLength = 118 + 8;
            pMsg->header.TotalLength = (SHORT)(118 + sizeof(LPC_COMMAND_MESSAGE));
            return true;
        }

        case 0x40000025:
        {
            DWORD dwProcessId = reinterpret_cast<DWORD *>(pbPayload)[1];
            reinterpret_cast<DWORD *>(pbPayload)[1] = dwProcessId == c_dwDwmProcessId;
            pMsg->hr = S_OK;
            pMsg->header.DataLength = 16;
            pMsg->header.TotalLength = 16 + sizeof(PORT_MESSAGE);
            return true;
        }

        case 3:     // a datagram: DwmStartupEvent stays as it is
            return false;
        }

        UNREFERENCED_PARAMETER(pServer);
        pMsg->hr = E_NOTIMPL;
        pMsg->header.DataLength = 8;
        pMsg->header.TotalLength = sizeof(LPC_COMMAND_MESSAGE);
        return true;
    }

    bool DefaultSession(FakeDwm::Server *pServer, LPC_COMMAND_MESSAGE *pMsg, void *pvView, SIZE_T cbView)
    {
        FakeDwm::Script &script = FakeDwm::g_script;
        if (script.fRecordView)
        {
            if (pvView)
            {
                const BYTE *pb = static_cast<const BYTE *>(pvView);
                Fakes::Add("%s view size=0x%IX %02X%02X%02X%02X%02X%02X%02X%02X%02X%02X%02X%02X%02X%02X%02X%02X",
                           pServer->Label(), cbView, pb[0], pb[1], pb[2], pb[3], pb[4], pb[5], pb[6], pb[7], pb[8], pb[9],
                           pb[10], pb[11], pb[12], pb[13], pb[14], pb[15]);
            }
            else
            {
                Fakes::Add("%s no view", pServer->Label());
            }
        }

        int cbPayload = pMsg->header.DataLength - 8;
        BYTE *pb = reinterpret_cast<BYTE *>(pMsg + 1);
        for (int i = 0; i < cbPayload; ++i)
            pb[i] ^= 0xFF;
        pMsg->hr = S_OK;
        pMsg->header.DataLength = (SHORT)(cbPayload + 8);
        pMsg->header.TotalLength = (SHORT)(cbPayload + sizeof(LPC_COMMAND_MESSAGE));
        return true;
    }
}

FakeDwm::Script FakeDwm::g_script;
FakeDwm::Server FakeDwm::g_uxsms("uxsms", DefaultUxSms);
FakeDwm::Server FakeDwm::g_session("session", DefaultSession);
FakeDwm::HelloRecord FakeDwm::g_hello;

void FakeDwm::ResetHello()
{
    memset(&g_hello, 0, sizeof(g_hello));
}

void FakeDwm::ResetScript()
{
    memset(&g_script, 0, sizeof(g_script));
    g_script.fAnswerHello = true;
    g_script.wAnswerMajor = OpenDwmProtocol::c_wMajor;
    g_script.wAnswerMinor = OpenDwmProtocol::c_wMinor;
}

FakeDwm::Server::Server(const char *pszLabel, PFN_HANDLER pfnHandler)
    : m_cConnects(0), m_cConnectRequests(0), m_cDisconnects(0), m_cMessages(0), m_fRefuse(false), m_fLog(true), m_pszLabel(pszLabel),
      m_pfnHandler(pfnHandler), m_hPort(nullptr), m_hThread(nullptr), m_fStopping(false)
{
    m_szName[0] = 0;
    memset(m_rgConnections, 0, sizeof(m_rgConnections));
}

bool FakeDwm::Server::CreatePort()
{
    DWORD dwSession = 0;
    ProcessIdToSessionId(GetCurrentProcessId(), &dwSession);
    WCHAR szPrefix[32] = L"";
    if (dwSession)
        swprintf_s(szPrefix, L"\\Sessions\\%u", dwSession);
    WCHAR szName[ARRAYSIZE(m_szName)];
    swprintf_s(szName, L"%s\\BaseNamedObjects\\DwmApiTest-%S-%u-%ld", szPrefix, m_pszLabel, GetCurrentProcessId(),
               InterlockedIncrement(&s_cNames));

    UNICODE_STRING name;
    RtlInitUnicodeString(&name, szName);
    OBJECT_ATTRIBUTES attributes;
    InitializeObjectAttributes(&attributes, &name, 0, nullptr, nullptr);
    NTSTATUS status = Nt().pfnCreatePort(&m_hPort, &attributes, 64, c_cbMaxMessage, 0x2000);
    if (status < 0)
    {
        printf("  FakeDwm: NtCreatePort %ls failed 0x%08lX\n", szName, status);
        m_hPort = nullptr;
        return false;
    }
    wcscpy_s(m_szName, szName);
    return true;
}

bool FakeDwm::Server::Start()
{
    if (m_hThread)
        return true;
    if (!CreatePort())
        return false;

    m_fStopping = false;
    m_hThread = CreateThread(nullptr, 0, ThreadProc, this, 0, nullptr);
    return m_hThread != nullptr;
}

void FakeDwm::Server::Stop()
{
    if (!m_hThread)
        return;

    // A datagram from this process with id 0xFFFFFFFF, on a connection of its own (direct ntdll calls: the shims and the
    // fakes must not see it).
    m_fStopping = true;
    UNICODE_STRING name;
    RtlInitUnicodeString(&name, m_szName);
    SECURITY_QUALITY_OF_SERVICE qos = {sizeof(qos), SecurityIdentification, SECURITY_DYNAMIC_TRACKING, TRUE};
    HANDLE hPort = nullptr;
    ULONG cbInfo = 0;
    if (Nt().pfnConnect(&hPort, &name, &qos, nullptr, nullptr, nullptr, nullptr, &cbInfo) >= 0)
    {
        LPC_COMMAND_MESSAGE message = {};
        message.uCommand = c_uQuit;
        message.header.DataLength = 8;
        message.header.TotalLength = sizeof(message);
        Nt().pfnRequest(hPort, &message.header);
    }
    WaitForSingleObject(m_hThread, INFINITE);
    if (hPort)
        Nt().pfnClose(hPort);
    CloseHandle(m_hThread);
    m_hThread = nullptr;
}

bool FakeDwm::Server::WaitForMessages(LONG cMessages, DWORD dwTimeout)
{
    DWORD dwStart = GetTickCount();
    while (m_cMessages < cMessages)
    {
        if (GetTickCount() - dwStart > dwTimeout)
            return false;
        Sleep(1);
    }
    return true;
}

bool FakeDwm::Server::WaitForDisconnects(LONG cDisconnects, DWORD dwTimeout)
{
    DWORD dwStart = GetTickCount();
    while (m_cDisconnects < cDisconnects)
    {
        if (GetTickCount() - dwStart > dwTimeout)
            return false;
        Sleep(1);
    }
    return true;
}

void FakeDwm::Server::ResetCounts()
{
    m_cConnects = 0;
    m_cDisconnects = 0;
    m_cMessages = 0;
}

DWORD WINAPI FakeDwm::Server::ThreadProc(void *pv)
{
    static_cast<Server *>(pv)->Run();
    return 0;
}

void FakeDwm::Server::Accept(PORT_MESSAGE *pMsg)
{
    // As our dwm.exe's CSessionPort::ProcessConnect: the answer over the hello, before the accept.
    BYTE *pbInfo = reinterpret_cast<BYTE *>(pMsg + 1);
    OpenDwmProtocol::HELLO hello;
    if (this == &g_session && g_script.fAnswerHello && !m_fRefuse &&
        OpenDwmProtocol::ReadHello(pbInfo, (USHORT)pMsg->DataLength, OpenDwmProtocol::c_dwClientMagic, &hello))
    {
        OpenDwmProtocol::HELLO answer = {OpenDwmProtocol::c_dwServerMagic, g_script.wAnswerMajor, g_script.wAnswerMinor};
        memcpy(pbInfo, &answer, sizeof(answer));
    }

    if (m_fRefuse && !m_fStopping)
    {
        // Recorded while the client still waits in NtConnectPort: the answer releases it.
        if (m_fLog)
            Fakes::Add("%s refuse", m_pszLabel);
        HANDLE hPort = nullptr;
        Nt().pfnAccept(&hPort, nullptr, pMsg, FALSE, nullptr, nullptr);
        if (hPort)
            Nt().pfnClose(hPort);
        return;
    }

    Connection *pConnection = nullptr;
    for (Connection &connection : m_rgConnections)
    {
        if (!connection.fInUse)
        {
            pConnection = &connection;
            break;
        }
    }
    if (!pConnection)
    {
        HANDLE hPort = nullptr;
        Nt().pfnAccept(&hPort, nullptr, pMsg, FALSE, nullptr, nullptr);
        if (hPort)
            Nt().pfnClose(hPort);
        printf("  FakeDwm: too many connections\n");
        return;
    }

    memset(pConnection, 0, sizeof(*pConnection));
    pConnection->view.Length = sizeof(REMOTE_PORT_VIEW);
    NTSTATUS status = Nt().pfnAccept(&pConnection->hPort, pConnection, pMsg, TRUE, nullptr, &pConnection->view);
    if (status < 0)
    {
        printf("  FakeDwm: NtAcceptConnectPort failed 0x%08lX\n", status);
        return;
    }
    pConnection->fInUse = true;
    // Recorded before NtCompleteConnectPort, which releases the client's NtConnectPort.
    if (!m_fStopping)
    {
        InterlockedIncrement(&m_cConnects);
        if (m_fLog)
            Fakes::Add("%s connect view=0x%IX", m_pszLabel, pConnection->view.ViewBase ? pConnection->view.ViewSize : 0);
    }
    Nt().pfnComplete(pConnection->hPort);
}

void FakeDwm::Server::CloseAll()
{
    for (Connection &connection : m_rgConnections)
    {
        if (connection.fInUse)
        {
            Nt().pfnClose(connection.hPort);
            connection.fInUse = false;
        }
    }
    Nt().pfnClose(m_hPort);
    m_hPort = nullptr;
}

void FakeDwm::Server::Run()
{
    alignas(8) BYTE rgbMessage[c_cbReceive];
    LPC_COMMAND_MESSAGE *pMsg = reinterpret_cast<LPC_COMMAND_MESSAGE *>(rgbMessage);
    for (;;)
    {
        memset(rgbMessage, 0, sizeof(rgbMessage));
        void *pvContext = nullptr;
        NTSTATUS status = Nt().pfnReplyWaitReceive(m_hPort, &pvContext, nullptr, &pMsg->header);
        if (status < 0)
            continue;

        Connection *pConnection = static_cast<Connection *>(pvContext);
        switch (pMsg->header.Type & 0xFF)
        {
        case LPC_CONNECTION_REQUEST:
            Accept(&pMsg->header);
            InterlockedIncrement(&m_cConnectRequests);
            break;

        case LPC_PORT_CLOSED:
        case LPC_CLIENT_DIED:
            if (pConnection && pConnection->fInUse)
            {
                Nt().pfnClose(pConnection->hPort);
                pConnection->fInUse = false;
            }
            if (!m_fStopping)
                InterlockedIncrement(&m_cDisconnects);
            break;

        case LPC_DATAGRAM:
            if (pMsg->uCommand == c_uQuit && (DWORD)(ULONG_PTR)pMsg->header.ClientId.UniqueProcess == GetCurrentProcessId() &&
                m_fStopping)
            {
                CloseAll();
                return;
            }
            // fall through
        case LPC_REQUEST:
        {
            bool fRequest = (pMsg->header.Type & 0xFF) == LPC_REQUEST;
            if (m_fLog)
                AddMessage(m_pszLabel, fRequest ? "request" : "datagram", pMsg);
            void *pvView = pConnection ? pConnection->view.ViewBase : nullptr;
            SIZE_T cbView = pConnection ? pConnection->view.ViewSize : 0;
            bool fReply = m_pfnHandler(this, pMsg, pvView, cbView);
            InterlockedIncrement(&m_cMessages);
            if (fRequest && fReply)
                Nt().pfnReply(m_hPort, &pMsg->header);
            break;
        }
        }
    }
}

bool FakeDwm::StartBoth()
{
    ResetScript();
    g_uxsms.m_fRefuse = g_session.m_fRefuse = false;
    g_uxsms.m_fLog = g_session.m_fLog = true;
    bool fOk = g_uxsms.Start() && g_session.Start();
    g_uxsms.ResetCounts();
    g_session.ResetCounts();
    if (!fOk)
        ++g_cFailures;
    return fOk;
}

void FakeDwm::StopBoth()
{
    g_session.Stop();
    g_uxsms.Stop();
}

namespace
{
    // Every connect: \UxSmsApiPort goes to g_uxsms; the servers' names are recorded by label.
    NTSTATUS NTAPI ShimNtConnectPort(HANDLE *pPortHandle, UNICODE_STRING *pPortName, SECURITY_QUALITY_OF_SERVICE *pQos,
                                     PORT_VIEW *pClientView, REMOTE_PORT_VIEW *pServerView, ULONG *pcbMaxMessage,
                                     void *pvConnectionInfo, ULONG *pcbConnectionInfo)
    {
        WCHAR szName[128] = {};
        size_t cb = pPortName->Length < sizeof(szName) - sizeof(WCHAR) ? pPortName->Length : sizeof(szName) - sizeof(WCHAR);
        memcpy(szName, pPortName->Buffer, cb);
        const WCHAR *pszTarget = szName;
        WCHAR szUxSmsTarget[128];
        char szLabel[160];
        if (wcscmp(szName, L"\\UxSmsApiPort") == 0)
        {
            FakeDwm::g_uxsms.CopyName(szUxSmsTarget, ARRAYSIZE(szUxSmsTarget));
            pszTarget = szUxSmsTarget;
            strcpy_s(szLabel, "\\UxSmsApiPort");
        }
        else if (wcsstr(szName, L"\\BaseNamedObjects\\DwmApiTest-session-"))
        {
            // Every incarnation of the session port: a restart changes the name.
            strcpy_s(szLabel, "<session>");
        }
        else if (wcsstr(szName, L"\\Windows\\DwmApiPort"))
        {
            // PORT10: the DWM's fixed name after Windows 7 goes to g_session too, never to this machine's DWM.
            FakeDwm::g_session.CopyName(szUxSmsTarget, ARRAYSIZE(szUxSmsTarget));
            pszTarget = szUxSmsTarget;
            strcpy_s(szLabel, "<DwmApiPort>");
        }
        else if (wcsstr(szName, L"\\BaseNamedObjects\\DwmApiTest-uxsms-"))
        {
            strcpy_s(szLabel, "<uxsms>");
        }
        else
        {
            sprintf_s(szLabel, "%ls", szName);
        }

        UNICODE_STRING target;
        RtlInitUnicodeString(&target, pszTarget);
        // The server that will answer, if one of ours: wait until it has recorded the request, because the client may be
        // released before the server's record (ALPC completes the connection in NtAcceptConnectPort).
        FakeDwm::Server *pServer =
            strcmp(szLabel, "<session>") == 0 || strcmp(szLabel, "<DwmApiPort>") == 0 ? &FakeDwm::g_session
            : (pszTarget != szName || strcmp(szLabel, "<uxsms>") == 0)                 ? &FakeDwm::g_uxsms
                                                                                       : nullptr;
        // PROTOCOL: our client's hello is recorded apart (g_hello), and left out of the line below.
        OpenDwmProtocol::HELLO hello;
        bool fHello = pcbConnectionInfo && OpenDwmProtocol::ReadHello(pvConnectionInfo, *pcbConnectionInfo,
                                                                      OpenDwmProtocol::c_dwClientMagic, &hello);
        if (fHello)
        {
            FakeDwm::HelloRecord &record = FakeDwm::g_hello;
            ++record.cSent;
            record.cbSent = *pcbConnectionInfo;
            memcpy(record.rgbSent, pvConnectionInfo, sizeof(record.rgbSent));
            wcscpy_s(record.szPort, szName);
        }
        LONG cBefore = pServer ? pServer->m_cConnectRequests : 0;
        NTSTATUS status = Nt().pfnConnect(pPortHandle, &target, pQos, pClientView, pServerView, pcbMaxMessage,
                                          pvConnectionInfo, pcbConnectionInfo);
        if (fHello)
        {
            FakeDwm::HelloRecord &record = FakeDwm::g_hello;
            record.cbBack = *pcbConnectionInfo;
            memcpy(record.rgbBack, pvConnectionInfo, sizeof(record.rgbBack));
        }
        if (pServer && status != (NTSTATUS)0xC0000034)
        {
            DWORD dwStart = GetTickCount();
            while (pServer->m_cConnectRequests == cBefore && GetTickCount() - dwStart < 2000)
                Sleep(0);
        }
        char szView[64] = "none";
        if (pClientView)
        {
            sprintf_s(szView, "len=%lu section=%d offset=%lu size=0x%IX", pClientView->Length,
                      pClientView->SectionHandle != nullptr, pClientView->SectionOffset, pClientView->ViewSize);
        }
        Fakes::Add("NtConnectPort %s qos=%lu/%d/%d/%d view={%s} server=%p max=%p info=%p/%lu -> 0x%08lX", szLabel,
                   pQos->Length, pQos->ImpersonationLevel, pQos->ContextTrackingMode, pQos->EffectiveOnly, szView,
                   pServerView, pcbMaxMessage, fHello ? nullptr : pvConnectionInfo,
                   fHello || !pcbConnectionInfo ? 0 : *pcbConnectionInfo, status);
        return status;
    }
}

FakeDwm::Shims::Shims()
{
    m_pfnOwn = Fakes::SetOwnImport("NtConnectPort", (void *)&ShimNtConnectPort);
    if (!m_pfnOwn)
    {
        printf("  FakeDwm: no NtConnectPort import in this executable\n");
        ++g_cFailures;
    }
}

FakeDwm::Shims::~Shims()
{
    if (m_pfnOwn)
        Fakes::SetOwnImport("NtConnectPort", m_pfnOwn);
}
