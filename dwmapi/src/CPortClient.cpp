// docs/dwmapi.md section 3.4: CPortClient in this build. Copied from ../dwm/src/CPortClient.cpp and compared with this
// binary function by function.

#include "CPortClient.h"

#include <string.h>

#include "Instrumentation.h"

const LONG CPortClient::MILINSTRUMENTATIONHRESULTLIST[8] = {
    (LONG)0xD000021F, (LONG)0xD0000041, (LONG)0xD0000022, (LONG)0xD0000037,
    (LONG)0xD0000034, (LONG)0xD0000253, (LONG)0xD0000225, (LONG)0xD000009A,
};

#define CHECK_CLIENT_HR(hr, line) \
    MilInstrumentationCheckHR(1, MILINSTRUMENTATIONHRESULTLIST, ARRAYSIZE(MILINSTRUMENTATIONHRESULTLIST), hr, line)

void CPortClient::LayoutCheck()
{
    static_assert(offsetof(CPortClient, m_pfnConnectWithName) == 0x08, "CPortClient layout");
    static_assert(offsetof(CPortClient, m_pfnSendComplexSyncRequest) == 0x20, "CPortClient layout");
    static_assert(offsetof(CPortClient, m_fPortDead) == 0x28, "CPortClient layout");
    static_assert(offsetof(CPortClient, m_hPort) == 0x30, "CPortClient layout");
    static_assert(offsetof(CPortClient, m_fOwnsPort) == 0x38, "CPortClient layout");
    static_assert(offsetof(CPortClient, m_cbClientView) == 0x3C, "CPortClient layout");
    static_assert(offsetof(CPortClient, m_hSection) == 0x40, "CPortClient layout");
    static_assert(offsetof(CPortClient, m_pClientView) == 0x48, "CPortClient layout");
    static_assert(offsetof(CPortClient, m_hHeap) == 0x50, "CPortClient layout");
    static_assert(offsetof(CPortClientRefCounted, m_cRef) == 0x58, "CPortClientRefCounted layout");
}

// 0x7FF70F622BC CPortClient::CPortClient
// The original asks IsWow64Process and stores the same four functions on both paths: on x64 the two families compile to
// one, and the linker kept these names. The view arguments are those of the CApiPortClient that owns the connection
// (0 and NULL on the stack clients that talk to \UxSmsApiPort).
CPortClient::CPortClient(UINT cbClientView, HANDLE hSection)
    : m_fPortDead(0), m_hPort(nullptr), m_fOwnsPort(false), m_cbClientView(cbClientView), m_hSection(hSection),
      m_pClientView(nullptr)
{
    m_hHeap = GetProcessHeap();
    BOOL fWow64 = FALSE;
    IsWow64Process(GetCurrentProcess(), &fWow64);
    m_pfnConnectWithName = &CPortClient::ConnectWithNameNative;
    m_pfnSendSimpleAsyncRequest = &CPortClient::SendSimpleAsyncRequestWow64;
    m_pfnSendComplexAsyncRequest = &CPortClient::SendComplexAsyncRequestWow64;
    m_pfnSendComplexSyncRequest = &CPortClient::SendComplexSyncRequestNative;
}

// 0x7FF70F61FF4 CPortClient::~CPortClient
CPortClient::~CPortClient()
{
    Disconnect();
    if (m_pClientView)
    {
        HeapFree(m_hHeap, 0, m_pClientView);
        m_pClientView = nullptr;
    }
}

// 0x7FF70F61720 CPortClient::CheckStatus
// The two statuses that mean the server has gone: IsConnected then drops the port.
NTSTATUS CPortClient::CheckStatus(NTSTATUS status)
{
    if (status == c_statusPortDisconnected || status == c_statusLpcReplyLost)
        InterlockedCompareExchange(&m_fPortDead, 1, 0);
    return status;
}

// 0x7FF70F62354 CPortClient::ConnectWithName
// The original passes NULL as the connection information whatever the argument, which is what every caller passes.
HRESULT CPortClient::ConnectWithName(const WCHAR *pszPort, const WCHAR *pszConnectionInfo)
{
    return (this->*m_pfnConnectWithName)(pszPort, pszConnectionInfo);
}

// 0x7FF70F62028 CPortClient::Disconnect
void CPortClient::Disconnect()
{
    if (m_fOwnsPort && m_hPort)
    {
        CloseHandle(m_hPort);
        m_fOwnsPort = false;
    }
    m_fPortDead = 0;
    m_hPort = nullptr;
}

// 0x7FF70F616E0 CPortClient::IsConnected
bool CPortClient::IsConnected()
{
    if (m_fPortDead)
        Disconnect();
    return m_hPort != nullptr;
}

// 0x7FF70F62EC4 CPortClient::SendSimpleAsyncRequest
// The original sends id 3 whatever the argument: its only caller is DwmpStartupViaUserInit.
HRESULT CPortClient::SendSimpleAsyncRequest(ULONG uCommand)
{
    return (this->*m_pfnSendSimpleAsyncRequest)(uCommand);
}

// 0x7FF70F63900 CPortClient::SendComplexAsyncRequest
HRESULT CPortClient::SendComplexAsyncRequest(ULONG uCommand, const void *pvData, SHORT cbData)
{
    return (this->*m_pfnSendComplexAsyncRequest)(uCommand, pvData, cbData);
}

// 0x7FF70F615EC CPortClient::SendComplexSyncRequest
HRESULT CPortClient::SendComplexSyncRequest(ULONG uCommand, const void *pvData, SHORT cbData, void *pvReply, SHORT cbReply,
                                            LONG *phrReply)
{
    return (this->*m_pfnSendComplexSyncRequest)(uCommand, pvData, cbData, pvReply, cbReply, phrReply);
}

// 0x7FF70F62EE0 CPortClient::SendSimpleAsyncRequestWow64
// Only the id: DataLength 8, TotalLength 0x30, the rest zero.
HRESULT CPortClient::SendSimpleAsyncRequestWow64(ULONG uCommand)
{
    LPC_COMMAND_MESSAGE message;
    memset(&message, 0, sizeof(message));
    message.uCommand = uCommand;
    message.header.DataLength = sizeof(LPC_COMMAND_MESSAGE) - sizeof(PORT_MESSAGE);
    message.header.TotalLength = sizeof(LPC_COMMAND_MESSAGE);

    NTSTATUS status = CheckStatus(NtRequestPort(m_hPort, &message.header));
    if (status < 0)
    {
        HRESULT hr = HrFromNtStatus(status);
        CHECK_CLIENT_HR(hr, 0x31);
        return hr;
    }
    return S_OK;
}

// 0x7FF70F63700 CPortClient::SendComplexAsyncRequestWow64
HRESULT CPortClient::SendComplexAsyncRequestWow64(ULONG uCommand, const void *pvData, SHORT cbData)
{
    if (!pvData)
    {
        CHECK_CLIENT_HR(E_HANDLE, 0x5C);
        return E_HANDLE;
    }

    SHORT cbTotal = (SHORT)(cbData + sizeof(LPC_COMMAND_MESSAGE));
    LPC_COMMAND_MESSAGE *pMessage = static_cast<LPC_COMMAND_MESSAGE *>(HeapAlloc(m_hHeap, HEAP_ZERO_MEMORY, (USHORT)cbTotal));
    if (!pMessage)
    {
        CHECK_CLIENT_HR(E_OUTOFMEMORY, 0x5F);
        return E_OUTOFMEMORY;
    }

    HRESULT hr = S_OK;
    pMessage->uCommand = uCommand;
    pMessage->header.DataLength = cbData + 8;
    pMessage->header.TotalLength = cbTotal;
    LpcVerifyOutgoingPayloadSize(&pMessage->header);
    memcpy(pMessage + 1, pvData, cbData);

    NTSTATUS status = CheckStatus(NtRequestPort(m_hPort, &pMessage->header));
    if (status < 0)
    {
        hr = HrFromNtStatus(status);
        CHECK_CLIENT_HR(hr, 0x69);
    }
    HeapFree(m_hHeap, 0, pMessage);
    return hr;
}

// 0x7FF70F61368 CPortClient::SendComplexSyncRequestNative
// One buffer holds the request and the reply. It is never under 0x2B0 bytes, the kernel's largest message. The reply
// is copied only when its HRESULT succeeds, a reply buffer was given and the reply has exactly cbReply bytes after the
// id and HRESULT; otherwise ERROR_BAD_LENGTH (line 0xBA). *phrReply is the server's HRESULT either way.
HRESULT CPortClient::SendComplexSyncRequestNative(ULONG uCommand, const void *pvData, SHORT cbData, void *pvReply,
                                                  SHORT cbReply, LONG *phrReply)
{
    USHORT cbAlloc = (USHORT)((cbData > cbReply ? cbData : cbReply) + sizeof(LPC_COMMAND_MESSAGE));
    if (cbAlloc < c_cbMinSyncBuffer)
        cbAlloc = c_cbMinSyncBuffer;

    LPC_COMMAND_MESSAGE *pMessage = static_cast<LPC_COMMAND_MESSAGE *>(HeapAlloc(m_hHeap, HEAP_ZERO_MEMORY, cbAlloc));
    if (!pMessage)
    {
        CHECK_CLIENT_HR(E_OUTOFMEMORY, 0xA8);
        return E_OUTOFMEMORY;
    }

    HRESULT hr = S_OK;
    pMessage->uCommand = uCommand;
    pMessage->header.DataLength = cbData + 8;
    pMessage->header.TotalLength = (SHORT)(cbData + sizeof(LPC_COMMAND_MESSAGE));
    LpcVerifyOutgoingPayloadSize(&pMessage->header);
    memcpy(pMessage + 1, pvData, cbData);

    NTSTATUS status = CheckStatus(NtRequestWaitReplyPort(m_hPort, &pMessage->header, &pMessage->header));
    if (status < 0)
    {
        hr = HrFromNtStatus(status);
        CHECK_CLIENT_HR(hr, 0xB2);
    }
    else
    {
        if (pMessage->hr >= 0 && pvReply && cbReply)
        {
            if (pMessage->header.DataLength == cbReply + 8)
            {
                memcpy(pvReply, pMessage + 1, cbReply);
            }
            else
            {
                hr = HRESULT_FROM_WIN32(ERROR_BAD_LENGTH);
                CHECK_CLIENT_HR(hr, 0xBA);
            }
        }
        *phrReply = pMessage->hr;
    }
    HeapFree(m_hHeap, 0, pMessage);
    return hr;
}

// 0x7FF70F62064 CPortClient::ConnectWithNameNative
// QoS: identification, dynamic tracking, effective only. The connection information (never given in this DLL) would be
// copied into a 94-character buffer by an inlined StringCchCopyW (line 0xF5). The client view, created at the first
// connect of a client with a view size, is passed only when it has a section.
HRESULT CPortClient::ConnectWithNameNative(const WCHAR *pszPort, const WCHAR *pszConnectionInfo)
{
    WCHAR szConnectionInfo[96];
    ULONG cbConnectionInfo = 0;
    if (pszConnectionInfo)
    {
        const SIZE_T c_cchConnectionInfo = 94;
        cbConnectionInfo = c_cchConnectionInfo * sizeof(WCHAR);
        WCHAR *pchDest = szConnectionInfo;
        const WCHAR *pchSrc = pszConnectionInfo;
        SIZE_T cchLeft = c_cchConnectionInfo;
        while (cchLeft && *pchSrc)
        {
            *pchDest++ = *pchSrc++;
            --cchLeft;
        }
        if (!cchLeft)
        {
            *--pchDest = 0;
            HRESULT hr = HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER);
            CHECK_CLIENT_HR(hr, 0xF5);
            return hr;
        }
        *pchDest = 0;
    }
    return ConnectWithInfo(pszPort, pszConnectionInfo ? szConnectionInfo : nullptr, &cbConnectionInfo);
}

// PROTOCOL: the second half of ConnectWithNameNative, the connect itself, with any connection information (docs/
// protocol.md). The original has it inline, after the copy of the string.
HRESULT CPortClient::ConnectWithInfo(const WCHAR *pszPort, void *pvInfo, ULONG *pcbInfo)
{
    UNICODE_STRING name;
    RtlInitUnicodeString(&name, pszPort);

    SECURITY_QUALITY_OF_SERVICE qos;
    qos.Length = sizeof(qos);
    qos.ImpersonationLevel = SecurityIdentification;
    qos.ContextTrackingMode = SECURITY_DYNAMIC_TRACKING;
    qos.EffectiveOnly = TRUE;

    if (!m_pClientView && m_cbClientView)
    {
        m_pClientView = static_cast<PORT_VIEW *>(HeapAlloc(m_hHeap, HEAP_ZERO_MEMORY, sizeof(PORT_VIEW)));
        if (!m_pClientView)
        {
            CHECK_CLIENT_HR(E_OUTOFMEMORY, 0x102);
            return E_OUTOFMEMORY;
        }
        m_pClientView->Length = sizeof(PORT_VIEW);
        m_pClientView->SectionOffset = 0;
        m_pClientView->ViewSize = m_cbClientView;
        m_pClientView->SectionHandle = m_hSection;
    }

    PORT_VIEW *pClientView = m_pClientView && m_pClientView->SectionHandle ? m_pClientView : nullptr;
    NTSTATUS status = NtConnectPort(&m_hPort, &name, &qos, pClientView, nullptr, nullptr, pvInfo, pcbInfo);
    if (status < 0)
    {
        HRESULT hr = HrFromNtStatus(status);
        CHECK_CLIENT_HR(hr, 0x113);
        return hr;
    }
    m_fOwnsPort = true;
    return S_OK;
}
