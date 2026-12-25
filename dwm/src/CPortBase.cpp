#include "CPortBase.h"

#include "CPortClient.h"
#include "CPortMessage.h"
#include "Globals.h"
#include "Instrumentation.h"

const LONG CPortBase::MILINSTRUMENTATIONHRESULTLIST[8] = {
    (LONG)0xD0000034, (LONG)0xD0000037, (LONG)0xD0000253, (LONG)0xD000021F,
    E_OUTOFMEMORY,    (LONG)0x800705AA, (LONG)0xD000009A, HRESULT_FROM_WIN32(ERROR_BAD_LENGTH),
};

#define CHECK_PORT_HR(hr, line) \
    MilInstrumentationCheckHR(5, MILINSTRUMENTATIONHRESULTLIST, ARRAYSIZE(MILINSTRUMENTATIONHRESULTLIST), hr, line)

namespace
{
    // PROTOCOL: and CSessionPort::ProcessConnect's refusal of an OpenDWM protocol it does not speak (docs/protocol.md),
    // which the original does not have.
    const LONG c_rgAccessDenied[] = {E_ACCESSDENIED, HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH)};
}

void CPortBase::LayoutCheck()
{
    static_assert(offsetof(CPortBase, m_fThreadRunning) == 0x08, "CPortBase layout");
    static_assert(offsetof(CPortBase, m_hPort) == 0x10, "CPortBase layout");
    static_assert(offsetof(CPortBase, m_hThread) == 0x18, "CPortBase layout");
    static_assert(offsetof(CPortBase, m_rgClients) == 0x20, "CPortBase layout");
    static_assert(offsetof(CPortBase, m_clientMap) == 0x40, "CPortBase layout");
}

// 0x100005EC0 CPortBase::CPortBase
// The table's callbacks carry CRedirectionInfo::PROCESSMAPELEMENT's name in the original: they are the same folded code.
CPortBase::CPortBase() : m_fThreadRunning(0), m_hPort(nullptr), m_hThread(nullptr)
{
    CGenericTableMap<ULONG, CLIENTMAPELEMENT>::Initialize(&m_clientMap);
}

// 0x100010870 CPortBase::~CPortBase
CPortBase::~CPortBase()
{
    if (m_hPort)
    {
        CloseHandle(m_hPort);
        m_hPort = nullptr;
    }
    if (m_hThread)
    {
        CloseHandle(m_hThread);
        m_hThread = nullptr;
    }
    for (;;)
    {
        void *pvRestart = nullptr;
        void *pvElement = RtlEnumerateGenericTableWithoutSplaying(&m_clientMap, &pvRestart);
        if (!pvElement)
            break;
        RtlDeleteElementGenericTable(&m_clientMap, pvElement);
    }
}

// 0x100010A08 CPortBase::WaitForMultipleObjects
HRESULT CPortBase::WaitForMultipleObjects(DWORD *pdwIndex)
{
    *pdwIndex = 0;
    return S_OK;
}

// 0x100005E30 CPortBase::StartPortThread
// The original has this built in as s_SessionPort.
HRESULT CPortBase::StartPortThread(HANDLE hPort, bool)
{
    m_hPort = hPort;
    SetLastError(0);
    m_hThread = CreateThread(nullptr, 0, PortThread, this, 0, nullptr);
    if (!m_hThread)
    {
        HRESULT hr = HrFromLastError();
        CHECK_PORT_HR(hr, 0x6A);
        return hr;
    }
    SetThreadPriority(m_hThread, DwmGetThreadPriority());
    m_fThreadRunning = 1;
    return S_OK;
}

// 0x100005EA0 CPortBase::PortThread
DWORD WINAPI CPortBase::PortThread(void *pv)
{
    HRESULT hr = static_cast<CPortBase *>(pv)->PortThreadInternal();
    if ((hr & 0x1FFF0000) == (FACILITY_WIN32 << 16))
        return HRESULT_CODE(hr);
    return hr;
}

// 0x1000108F4 CPortBase::StopPortThread
// The original has this built in as s_SessionPort.
HRESULT CPortBase::StopPortThread(bool)
{
    CPortClient client(0, nullptr);
    HRESULT hr = client.ConnectWithPort(m_hPort);
    if (FAILED(hr))
    {
        CHECK_PORT_HR(hr, 0x90);
        return hr;
    }
    hr = client.SendSimpleAsyncRequest(0xFFFFFFFF);
    if (FAILED(hr))
    {
        CHECK_PORT_HR(hr, 0x91);
        return hr;
    }
    hr = WaitOnPortThread();
    if (FAILED(hr))
    {
        CHECK_PORT_HR(hr, 0x96);
        return hr;
    }
    m_fThreadRunning = 0;
    return hr;
}

// PORT10: the port's handle closed under its thread, which then ends (CSessionPort::StepAside). m_hPort goes first, so
// that the thread, woken by the close, finds no port.
void CPortBase::ClosePort()
{
    CloseHandle(InterlockedExchangePointer(&m_hPort, nullptr));
}

// 0x1000109A4 CPortBase::WaitOnPortThread
HRESULT CPortBase::WaitOnPortThread()
{
    if (WaitForSingleObject(m_hThread, INFINITE) == WAIT_OBJECT_0)
        return S_OK;

    // Unlike HrFromLastError, a failed wait that left no last error stays S_OK.
    HRESULT hr = HRESULT_FROM_WIN32(GetLastError());
    if (FAILED(hr))
        CHECK_PORT_HR(hr, 0xB7);
    return hr;
}

// 0x10000106C CPortBase::PortThreadInternal
// One message object at a time, replaced when dwmredir keeps it. Only the shutdown message or a failed allocation ends the
// loop, and ClosePort: a failure to wait or to receive tries again at once.
HRESULT CPortBase::PortThreadInternal()
{
    HRESULT hr = S_OK;
    int fContinue = 1;
    CPortMessage *pMessage = nullptr;
    do
    {
        if (!pMessage)
        {
            hr = CPortMessage::Create(this, &pMessage);
            if (FAILED(hr))
            {
                CHECK_PORT_HR(hr, 0x263);
                break;
            }
        }

        DWORD dwIndex = 0;
        hr = WaitForMultipleObjects(&dwIndex);
        // PORT10: closed (ClosePort). Waiting again would fail, and the assertion's breakpoint would crash the process
        // while it exits.
        if (!m_hPort)
            break;
        if (FAILED(hr))
        {
            CHECK_PORT_HR(hr, 0x270);
            AssertW(nullptr, L"false", L"CPortBase::PortThreadInternal", L"d:\\w7rtm\\windows\\dwm\\dwm\\lib\\portbase.cpp",
                    0x276);
        }

        void *pvContext = nullptr;
        if (dwIndex == 0 && NtReplyWaitReceivePort(m_hPort, &pvContext, nullptr, pMessage->GetPortMessage()) >= 0)
        {
            RoutePacket(pMessage, static_cast<PORT_CONTEXT *>(pvContext), fContinue);
            if (!pMessage->ReuseMessage())
            {
                pMessage->Release();
                pMessage = nullptr;
            }
        }
    } while (fContinue);

    if (pMessage)
        pMessage->Release();
    return hr;
}

// 0x100001120 CPortBase::RoutePacket
HRESULT CPortBase::RoutePacket(CPortMessage *pMessage, PORT_CONTEXT *pContext, int &fContinue)
{
    HRESULT hr = S_OK;
    switch (pMessage->GetPortMessage()->Type & c_wLpcTypeMask)
    {
    case LPC_REQUEST:
        hr = ProcessCommand(pMessage, pContext);
        if (FAILED(hr))
            CHECK_PORT_HR(hr, 0x232);
        break;

    case LPC_DATAGRAM:
        hr = InternalProcessCommand(pMessage, pContext, fContinue);
        if (FAILED(hr))
            CHECK_PORT_HR(hr, 0x239);
        break;

    case LPC_PORT_CLOSED:
        InternalProcessDisconnect(pContext);
        break;

    case LPC_CONNECTION_REQUEST:
        InternalProcessConnect(pMessage);
        break;
    }
    return hr;
}

// 0x1000014E0 CPortBase::InternalProcessCommand
// 0xFFFFFFFF from this process disconnects everyone and ends the loop. It is not passed on.
HRESULT CPortBase::InternalProcessCommand(CPortMessage *pMessage, const PORT_CONTEXT *pContext, int &fContinue)
{
    HRESULT hr = S_OK;
    PORT_MESSAGE *pMsg = pMessage->GetPortMessage();
    DWORD dwProcessId = (DWORD)(ULONG_PTR)pMsg->ClientId.UniqueProcess;
    if (dwProcessId == GetCurrentProcessId() && reinterpret_cast<LPC_COMMAND_MESSAGE *>(pMsg)->uCommand == 0xFFFFFFFF)
    {
        while (m_rgClients.GetCount())
            InternalProcessDisconnect(m_rgClients[0]);
        fContinue = 0;
    }
    if (fContinue)
    {
        hr = ProcessCommand(pMessage, pContext);
        if (FAILED(hr))
            CHECK_PORT_HR(hr, 0x18C);
    }
    return hr;
}

// 0x10000176C CPortBase::InternalProcessConnect
void CPortBase::InternalProcessConnect(CPortMessage *pMessage)
{
    PORT_MESSAGE *pMsg = pMessage->GetPortMessage();
    DWORD dwProcessId = (DWORD)(ULONG_PTR)pMsg->ClientId.UniqueProcess;
    bool fConnected = false;
    HRESULT hr = ProcessConnect(pMessage, &fConnected);
    if (FAILED(hr))
    {
        MilInstrumentationCheckHR(5, c_rgAccessDenied, ARRAYSIZE(c_rgAccessDenied), hr, 0xE9);
    }
    else
    {
        CLIENTMAPELEMENT element = {dwProcessId, 1};
        CLIENTMAPELEMENT *pElement = static_cast<CLIENTMAPELEMENT *>(RtlLookupElementGenericTable(&m_clientMap, &element));
        if (pElement)
        {
            ++pElement->cConnections;
        }
        else if (!RtlInsertElementGenericTable(&m_clientMap, &element, sizeof(element), nullptr))
        {
            hr = E_OUTOFMEMORY;
            MilInstrumentationCheckHR(5, c_rgAccessDenied, ARRAYSIZE(c_rgAccessDenied), hr, 0x106);
        }
    }

    if (SUCCEEDED(hr))
        return;

    if (fConnected)
    {
        InternalProcessDisconnect(m_rgClients[m_rgClients.GetCount() - 1]);
    }
    else
    {
        // A refused client still gets an answer, or it would wait.
        HANDLE hPort = nullptr;
        NtAcceptConnectPort(&hPort, nullptr, pMsg, FALSE, nullptr, nullptr);
        if (hPort)
            CloseHandle(hPort);
    }
}

// 0x100006368 CPortBase::InternalProcessDisconnect
void CPortBase::InternalProcessDisconnect(PORT_CONTEXT *pContext)
{
    bool fLastOfProcess = true;
    DWORD dwKey = pContext->dwProcessId;
    CLIENTMAPELEMENT *pElement = static_cast<CLIENTMAPELEMENT *>(RtlLookupElementGenericTable(&m_clientMap, &dwKey));
    if (pElement)
    {
        if (pElement->cConnections-- == 1)
        {
            dwKey = pElement->dwProcessId;
            RtlDeleteElementGenericTable(&m_clientMap, &dwKey);
        }
        else
        {
            fLastOfProcess = false;
        }
    }
    ProcessDisconnect(pContext, fLastOfProcess);
}

// Inlined in the original, in PortCompleteConnect's failure path and in PortCompleteDisconnect.
void CPortBase::RemoveClient(PORT_CONTEXT *pContext)
{
    UINT cClients = m_rgClients.GetCount();
    UINT i = 0;
    while (i < cClients && m_rgClients[i] != pContext)
        ++i;
    if (i < cClients)
    {
        for (; i + 1 < cClients; ++i)
            m_rgClients[i] = m_rgClients[i + 1];
        --m_rgClients.m_cCount;
    }
}

// 0x1000018AC CPortBase::PortCompleteConnect
HRESULT CPortBase::PortCompleteConnect(PORT_MESSAGE *pMsg, void *pvClient, USHORT wProtocolMajor, USHORT wProtocolMinor)
{
    static const LONG s_rgExpected[] = {
        E_OUTOFMEMORY,    E_OUTOFMEMORY,    (LONG)0x80070008, (LONG)0x800705AA, (LONG)0x800705AF,
        (LONG)0xD000009A, (LONG)0xD000012D, (LONG)0xD0000017, (LONG)0xD0000044, (LONG)0xD000000B,
    };

    PORT_CONTEXT *pContext = static_cast<PORT_CONTEXT *>(WPF::g_pProcessHeap->Alloc(sizeof(PORT_CONTEXT)));
    if (!pContext)
    {
        MilInstrumentationCheckHR(5, s_rgExpected, ARRAYSIZE(s_rgExpected), E_OUTOFMEMORY, 0x1BE);
        return E_OUTOFMEMORY;
    }

    pContext->pvClient = pvClient;
    pContext->view.Length = sizeof(REMOTE_PORT_VIEW);
    pContext->dwProcessId = (DWORD)(ULONG_PTR)pMsg->ClientId.UniqueProcess;
    // PROTOCOL: set before the accept, which lets the client send (docs/protocol.md). The original leaves this padding.
    pContext->wProtocolMajor = wProtocolMajor;
    pContext->wProtocolMinor = wProtocolMinor;

    bool fAdded = false;
    HRESULT hr = m_rgClients.Add(pContext);
    if (FAILED(hr))
    {
        MilInstrumentationCheckHR(5, s_rgExpected, ARRAYSIZE(s_rgExpected), hr, 0x1C5);
    }
    else
    {
        fAdded = true;
        NTSTATUS status = NtAcceptConnectPort(&pContext->hPort, pContext, pMsg, TRUE, nullptr, &pContext->view);
        if (status < 0)
        {
            hr = HrFromNtStatus(status);
            MilInstrumentationCheckHR(5, s_rgExpected, ARRAYSIZE(s_rgExpected), hr, 0x1CD);
        }
        else
        {
            NtCompleteConnectPort(pContext->hPort);
        }
    }

    if (FAILED(hr))
    {
        if (fAdded)
            RemoveClient(pContext);
        WPF::g_pProcessHeap->Free(pContext);
    }
    return hr;
}

// 0x1000062E0 CPortBase::PortCompleteDisconnect
void CPortBase::PortCompleteDisconnect(PORT_CONTEXT *pContext)
{
    RemoveClient(pContext);
    if (pContext->hPort)
    {
        CloseHandle(pContext->hPort);
        pContext->hPort = nullptr;
    }
    WPF::g_pProcessHeap->Free(pContext);
}
