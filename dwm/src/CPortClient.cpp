#include "CPortClient.h"

#include <string.h>

#include "Globals.h"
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
}

// 0x100002180 CPortClient::CPortClient
// The original asks IsWow64Process and stores the same four functions on both paths: on x64 the two families compile to
// one, and the linker kept these names. Every caller passes 0 and NULL, so the original has them built in.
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

// 0x100002120 CPortClient::~CPortClient
CPortClient::~CPortClient()
{
    Disconnect();
    if (m_pClientView)
    {
        HeapFree(m_hHeap, 0, m_pClientView);
        m_pClientView = nullptr;
    }
}

// 0x100001D2C CPortClient::CheckStatus
// The two statuses that mean the server has gone: IsConnected then drops the port.
NTSTATUS CPortClient::CheckStatus(NTSTATUS status)
{
    if (status == c_statusPortDisconnected || status == c_statusLpcReplyLost)
        InterlockedCompareExchange(&m_fPortDead, 1, 0);
    return status;
}

// 0x1000044A8 CPortClient::ConnectWithName
// The original has its only caller's arguments built in, and this as s_ServicePort.
HRESULT CPortClient::ConnectWithName(const WCHAR *pszPort, const WCHAR *pszConnectionInfo)
{
    return (this->*m_pfnConnectWithName)(pszPort, pszConnectionInfo);
}

// 0x100002064 CPortClient::ConnectWithPort
// Uses a port this process already has, which is how the process sends to itself. The handle stays the owner's.
HRESULT CPortClient::ConnectWithPort(HANDLE hPort)
{
    m_hPort = hPort;
    return S_OK;
}

// 0x100002154 CPortClient::Disconnect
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

// 0x100005BE4 CPortClient::IsConnected
bool CPortClient::IsConnected()
{
    if (m_fPortDead)
        Disconnect();
    return m_hPort != nullptr;
}

// 0x100003A84 CPortClient::SendSimpleAsyncRequest
HRESULT CPortClient::SendSimpleAsyncRequest(ULONG uCommand)
{
    return (this->*m_pfnSendSimpleAsyncRequest)(uCommand);
}

// 0x100002074 CPortClient::SendComplexAsyncRequest
// The original has cbData built in: every caller passes 8.
HRESULT CPortClient::SendComplexAsyncRequest(ULONG uCommand, const void *pvData, SHORT cbData)
{
    return (this->*m_pfnSendComplexAsyncRequest)(uCommand, pvData, cbData);
}

// 0x1000044D0 CPortClient::SendComplexSyncRequest
// The original has its only caller's arguments built in, and this as s_ServicePort.
HRESULT CPortClient::SendComplexSyncRequest(ULONG uCommand, const void *pvData, SHORT cbData, void *pvReply, SHORT cbReply,
                                            LONG *phrReply)
{
    return (this->*m_pfnSendComplexSyncRequest)(uCommand, pvData, cbData, pvReply, cbReply, phrReply);
}

// 0x10000371C CPortClient::SendSimpleAsyncRequestWow64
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

// 0x100002220 CPortClient::SendComplexAsyncRequestWow64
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

// 0x100004520 CPortClient::SendComplexSyncRequestNative
// One buffer holds the request and the reply. It is never under 0x2B0 bytes, the kernel's largest reply.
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
            if ((USHORT)pMessage->header.DataLength == cbReply + 8)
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

// 0x10000465C CPortClient::ConnectWithNameNative
HRESULT CPortClient::ConnectWithNameNative(const WCHAR *pszPort, const WCHAR *pszConnectionInfo)
{
    UNICODE_STRING name;
    RtlInitUnicodeString(&name, pszPort);

    SECURITY_QUALITY_OF_SERVICE qos;
    qos.Length = sizeof(qos);
    qos.ImpersonationLevel = SecurityIdentification;
    qos.ContextTrackingMode = SECURITY_DYNAMIC_TRACKING;
    qos.EffectiveOnly = TRUE;

    WCHAR szConnectionInfo[96];
    ULONG cbConnectionInfo = 0;
    if (pszConnectionInfo)
    {
        cbConnectionInfo = 94 * sizeof(WCHAR);
        HRESULT hr = StringCchCopyW(szConnectionInfo, 94, pszConnectionInfo);
        if (FAILED(hr))
        {
            CHECK_CLIENT_HR(hr, 0xF5);
            return hr;
        }
    }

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
    NTSTATUS status = NtConnectPort(&m_hPort, &name, &qos, pClientView, nullptr, nullptr,
                                    pszConnectionInfo ? szConnectionInfo : nullptr, &cbConnectionInfo);
    if (status < 0)
    {
        HRESULT hr = HrFromNtStatus(status);
        CHECK_CLIENT_HR(hr, 0x113);
        return hr;
    }
    m_fOwnsPort = true;
    return S_OK;
}
