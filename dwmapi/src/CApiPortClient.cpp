// docs/CApiPortClient.md, docs/dwmapi.md sections 3 and 5.

#include "CApiPortClient.h"

#include "CDwmHwndData.h"
#include "Instrumentation.h"
#include "Registry.h"
#include "platform/Platform.h"
#include "protocol/OpenDwmProtocol.h"

const WCHAR c_szUxSmsApiPort[] = L"\\UxSmsApiPort";

const LONG CApiPortClient::MILINSTRUMENTATIONHRESULTLIST[1] = {(LONG)0x80263001};

// The CRT constructs these four in this order (docs/Globals.md section 1.1) and destroys them in reverse at a
// FreeLibrary's detach. CDwmHwndData's statics are defined here, around the clients, to keep the order in one place.
CDwmCS CDwmHwndData::s_cs;
CApiPortClient g_PortClientWithData(c_cbTimingInfoExtraData);
CApiPortClient g_PortClient(0);
CGenericTableMap<unsigned __int64, CDwmHwndData> CDwmHwndData::s_dwmHwndDataMap;

namespace
{
    const HRESULT c_hrNotConnected = (HRESULT)0x80263001;      // DWM_E_COMPOSITIONDISABLED
    const HRESULT c_hrPortDisconnected = (HRESULT)0xD0000037;  // STATUS_PORT_DISCONNECTED as an HRESULT
    const ULONG c_uRequestPortName = 2;                         // uxsms: the session's DWM port name
    const SHORT c_cbPortName = 118;                             // its request and reply

    void CheckApiHR(HRESULT hr, UINT line)
    {
        MilInstrumentationCheckHR(1, CApiPortClient::MILINSTRUMENTATIONHRESULTLIST,
                                  ARRAYSIZE(CApiPortClient::MILINSTRUMENTATIONHRESULTLIST), hr, line);
    }

    static_assert(offsetof(PEB, SessionId) == 0x2C0, "PEB layout");

    // PORT10: the DWM's port on builds after Windows 7, [\Sessions\<id>]\Windows\DwmApiPort, named from the PEB's
    // session id as 10240's own dwmapi does (CApiPortClient::EnsureConnected, 10240 dwmapi 0x180002188).
    HRESULT GetApiPortName(WCHAR *pszName, SIZE_T cchName)
    {
        ULONG ulSessionId = NtCurrentTeb()->ProcessEnvironmentBlock->SessionId;
        if (ulSessionId)
            return StringCchPrintfW(pszName, cchName, L"\\Sessions\\%lu\\Windows\\DwmApiPort", ulSessionId);
        return StringCchPrintfW(pszName, cchName, L"\\Windows\\DwmApiPort");
    }

    // PROTOCOL: connects to the DWM's port with our hello (docs/protocol.md) and keeps the connection only with a DWM
    // of ours that answers with a major we speak; *pwMinor is the connection's minor. A DWM that does not answer is
    // Windows' own, which our dwmapi never runs with: for us there is no DWM there. A DWM of ours that does not speak
    // our major refuses the connection. On failure the caller releases pClient, which closes the port.
    HRESULT ConnectToDwm(CPortClient *pClient, const WCHAR *pszPort, USHORT *pwMinor)
    {
        OpenDwmProtocol::HELLO hello = {OpenDwmProtocol::c_dwClientMagic, OpenDwmProtocol::c_wMajor,
                                        OpenDwmProtocol::c_wMinor};
        ULONG cbHello = sizeof(hello);
        HRESULT hr = CApiPortClient::Translate(pClient->ConnectWithInfo(pszPort, &hello, &cbHello));
        if (FAILED(hr))
            return hr;

        OpenDwmProtocol::HELLO answer;
        if (OpenDwmProtocol::ReadHello(&hello, cbHello, OpenDwmProtocol::c_dwServerMagic, &answer) &&
            OpenDwmProtocol::IsMajorSupported(answer.wMajor))
        {
            *pwMinor = answer.wMinor;
            return S_OK;
        }
        return c_hrNotConnected;
    }
}

void CApiPortClient::LayoutCheck()
{
    static_assert(offsetof(CApiPortClient, m_cbExtraData) == 0x00, "CApiPortClient layout");
    static_assert(offsetof(CApiPortClient, m_pvExtraData) == 0x08, "CApiPortClient layout");
    static_assert(offsetof(CApiPortClient, m_hSection) == 0x10, "CApiPortClient layout");
    static_assert(offsetof(CApiPortClient, m_pClient) == 0x18, "CApiPortClient layout");
    static_assert(offsetof(CApiPortClient, m_cs) == 0x20, "CApiPortClient layout");
    static_assert(offsetof(CApiPortClient, m_fDestroyed) == 0x48, "CApiPortClient layout");
    static_assert(offsetof(CApiPortClient, m_wProtocolMinor) == 0x4A, "CApiPortClient layout");
}

// 0x7FF70F61210 CApiPortClient::CApiPortClient
CApiPortClient::CApiPortClient(UINT cbExtraData)
    : m_cbExtraData(cbExtraData), m_pvExtraData(nullptr), m_hSection(nullptr), m_pClient(nullptr)
{
    InitializeCriticalSection(&m_cs);
    m_fDestroyed = false;
    m_wProtocolMinor = 0;
}

// 0x7FF70F63DFC CApiPortClient::~CApiPortClient
// Drops the connection and the section under the lock, and marks the client destroyed, so that a call racing with the
// process detach fails instead of reconnecting.
CApiPortClient::~CApiPortClient()
{
    EnterCriticalSection(&m_cs);
    Disconnect();
    ReleaseExtraDataSection();
    m_fDestroyed = true;
    LeaveCriticalSection(&m_cs);
    DeleteCriticalSection(&m_cs);
}

// 0x7FF70F61750 CApiPortClient::Translate
// The statuses that mean "no DWM to talk to" (the port is absent, refuses, or has gone) become
// DWM_E_COMPOSITIONDISABLED. Everything else passes through.
HRESULT CApiPortClient::Translate(HRESULT hr)
{
    switch ((ULONG)hr)
    {
    case 0xD0000022:    // STATUS_ACCESS_DENIED
    case 0xD0000034:    // STATUS_OBJECT_NAME_NOT_FOUND
    case 0xD0000037:    // STATUS_PORT_DISCONNECTED
    case 0xD0000041:    // STATUS_PORT_CONNECTION_REFUSED
    case 0xD000021F:    // STATUS_REMOTE_DISCONNECT
    case 0xD0000225:    // STATUS_NOT_FOUND
    case 0xD0000253:    // STATUS_LPC_REPLY_LOST
        return c_hrNotConnected;
    }
    return hr;
}

// 0x7FF70F616B0 CApiPortClient::IsConnected
bool CApiPortClient::IsConnected()
{
    return m_pClient ? m_pClient->IsConnected() : false;
}

// 0x7FF70F61FD0 CApiPortClient::Disconnect
void CApiPortClient::Disconnect()
{
    if (m_pClient)
    {
        m_pClient->Release();
        m_pClient = nullptr;
    }
}

// 0x7FF70F61640 CApiPortClient::EnsureConnected
// Called with m_cs held, which it leaves during the connect (docs/dwmapi.md section 3.2). uxsms is asked for the session
// port's name (request 2, a 118-byte buffer both ways) on a stack client, and the new client connects to that name with
// this client's section as its view. A client that another thread installed meanwhile wins; this one is dropped.
// PORT10: after Windows 7 the name is fixed and uxsms is not asked. PROTOCOL: the connect carries our hello, and the
// DWM's answer decides whether the connection is kept (ConnectToDwm).
HRESULT CApiPortClient::EnsureConnected()
{
    if (IsConnected())
        return S_OK;

    // The stack client's lifetime is explicit: the original destroys it after re-entering m_cs, before installing the
    // new client.
    alignas(CPortClient) BYTE rgbUxSms[sizeof(CPortClient)];
    CPortClient *pUxSms = new (rgbUxSms) CPortClient(0, nullptr);
    Disconnect();

    HRESULT hr;
    CPortClientRefCounted *pClient = HeapNew<CPortClientRefCounted>(m_cbExtraData, m_hSection);
    if (!pClient)
    {
        hr = E_OUTOFMEMORY;
        CheckApiHR(hr, 0xF1);
        pUxSms->~CPortClient();
        return hr;
    }

    LeaveCriticalSection(&m_cs);

    // The original sends this buffer uninitialized: uxsms reads only the id (docs/dwmapi.md section 3.6).
    WCHAR szPort[64] = {};
    LONG hrReply;
    if (!Platform::IsWin7())
    {
        // PORT10: later builds have no uxsms; their DWM's port has a fixed name (GetApiPortName).
        hr = GetApiPortName(szPort, ARRAYSIZE(szPort));
    }
    else
    {
        hr = Translate(pUxSms->ConnectWithName(c_szUxSmsApiPort, nullptr));
        if (FAILED(hr))
        {
            CheckApiHR(hr, 0x120);
        }
        else
        {
            hr = Translate(pUxSms->SendComplexSyncRequest(c_uRequestPortName, szPort, c_cbPortName, szPort,
                                                          c_cbPortName, &hrReply));
            if (FAILED(hr))
            {
                CheckApiHR(hr, 0x129);
            }
            else
            {
                hr = Translate(hrReply);
                if (FAILED(hr))
                    CheckApiHR(hr, 0x12A);
            }
        }
    }
    USHORT wMinor = 0;
    if (SUCCEEDED(hr))
    {
        // PROTOCOL: the original connects with no connection information (docs/protocol.md).
        hr = ConnectToDwm(pClient, szPort, &wMinor);
        if (FAILED(hr))
            CheckApiHR(hr, 0x12D);
    }

    EnterCriticalSection(&m_cs);
    pUxSms->~CPortClient();

    if (SUCCEEDED(hr) && !m_pClient)
    {
        m_pClient = pClient;
        m_wProtocolMinor = wMinor;
        pClient = nullptr;
    }
    if (pClient)
        pClient->Release();
    return hr;
}

// 0x7FF70F614A4 CApiPortClient::SendRequest
// docs/dwmapi.md section 3.3. The lock is left during the send, so sends on one client run in parallel; the sender keeps
// its own reference. A send that finds the port disconnected is retried once on a new connection, and only if the
// client was connected when the call began. PROTOCOL: a request of a later protocol minor than the connection's is not
// sent (E_NOTIMPL), on each connection the loop makes.
HRESULT CApiPortClient::SendRequest(const void *pvPayload, SHORT cbPayload, LONG *phrReply, void *pvReply,
                                    SHORT cbReply, USHORT wMinProtocolMinor)
{
    HRESULT hr = c_hrNotConnected;
    EnterCriticalSection(&m_cs);
    int cRetries = IsConnected();
    if (!m_fDestroyed)
    {
        HRESULT hrSend;
        LONG hrReply;
        for (;;)
        {
            hr = EnsureConnected();
            if (FAILED(hr))
            {
                CheckApiHR(hr, 0xA1);
                LeaveCriticalSection(&m_cs);
                return hr;
            }
            if (m_wProtocolMinor < wMinProtocolMinor)
            {
                LeaveCriticalSection(&m_cs);
                return E_NOTIMPL;
            }

            CPortClientRefCounted *pClient = m_pClient;
            pClient->AddRef();
            LeaveCriticalSection(&m_cs);

            hrSend = pClient->SendComplexSyncRequest(*static_cast<const ULONG *>(pvPayload), pvPayload, cbPayload,
                                                     pvReply, cbReply, &hrReply);
            if (FAILED(hrSend))
                CheckApiHR(hrSend, 0xB1);
            pClient->Release();

            EnterCriticalSection(&m_cs);
            if (hrSend != c_hrPortDisconnected)
                break;
            if (cRetries-- <= 0)
                break;
        }

        hr = Translate(hrSend);
        if (FAILED(hr))
            CheckApiHR(hr, 0xBA);
        else
            *phrReply = Translate(hrReply);
    }
    LeaveCriticalSection(&m_cs);
    return hr;
}

// 0x7FF70F637E8 CApiPortClient::SendNotification
// SendRequest's loop for an async message. The original uses g_PortClient whatever this is (LTCG kept one copy), and
// every caller passes g_PortClient. PROTOCOL: the same gate as SendRequest's.
HRESULT CApiPortClient::SendNotification(void *pvPayload, SHORT cbPayload, USHORT wMinProtocolMinor)
{
    HRESULT hr = c_hrNotConnected;
    EnterCriticalSection(&m_cs);
    int cRetries = IsConnected();
    if (!m_fDestroyed)
    {
        HRESULT hrSend;
        for (;;)
        {
            hr = EnsureConnected();
            if (FAILED(hr))
            {
                CheckApiHR(hr, 0x6E);
                LeaveCriticalSection(&m_cs);
                return hr;
            }
            if (m_wProtocolMinor < wMinProtocolMinor)
            {
                LeaveCriticalSection(&m_cs);
                return E_NOTIMPL;
            }

            CPortClientRefCounted *pClient = m_pClient;
            pClient->AddRef();
            LeaveCriticalSection(&m_cs);

            hrSend = pClient->SendComplexAsyncRequest(*static_cast<const ULONG *>(pvPayload), pvPayload, cbPayload);
            if (FAILED(hrSend))
                CheckApiHR(hrSend, 0x78);
            pClient->Release();

            EnterCriticalSection(&m_cs);
            if (hrSend != c_hrPortDisconnected)
                break;
            if (cRetries-- <= 0)
                break;
        }

        hr = Translate(hrSend);
        if (FAILED(hr))
            CheckApiHR(hr, 0x81);
    }
    LeaveCriticalSection(&m_cs);
    return hr;
}

// 0x7FF70F617C0 CApiPortClient::LockExtraDataPointer
// Enters m_cs and keeps it on success (docs/dwmapi.md section 5).
HRESULT CApiPortClient::LockExtraDataPointer(UINT cb, void **ppv)
{
    EnterCriticalSection(&m_cs);
    HRESULT hr;
    if (cb > m_cbExtraData)
    {
        hr = E_INVALIDARG;
        CheckApiHR(hr, 0x15E);
        LeaveCriticalSection(&m_cs);
        return hr;
    }

    hr = EnsureExtraDataSection();
    if (FAILED(hr))
    {
        CheckApiHR(hr, 0x161);
        LeaveCriticalSection(&m_cs);
        return hr;
    }
    *ppv = m_pvExtraData;
    return hr;
}

// 0x7FF70F61830 CApiPortClient::EnsureExtraDataSection
// A pagefile-backed section of m_cbExtraData bytes, mapped read-write here; the connection passes it to the server as its
// view. A failure unmaps and closes what was made (lines 0x1A3, 0x1B4).
HRESULT CApiPortClient::EnsureExtraDataSection()
{
    if (!m_cbExtraData || m_pvExtraData)
        return S_OK;

    LARGE_INTEGER size;
    size.QuadPart = m_cbExtraData;
    NTSTATUS status = NtCreateSection(&m_hSection, SECTION_MAP_READ | SECTION_MAP_WRITE, nullptr, &size, PAGE_READWRITE,
                                      SEC_COMMIT, nullptr);
    UINT line;
    if (status < 0)
    {
        line = 0x1A3;
    }
    else
    {
        SIZE_T cbView = 0;
        LARGE_INTEGER offset;
        offset.QuadPart = 0;
        status = NtMapViewOfSection(m_hSection, GetCurrentProcess(), &m_pvExtraData, 0, 0, &offset, &cbView, ViewUnmap,
                                    0, PAGE_READWRITE);
        if (status >= 0)
            return S_OK;
        line = 0x1B4;
    }

    HRESULT hr = HrFromNtStatus(status);
    CheckApiHR(hr, line);
    ReleaseExtraDataSection();
    return hr;
}

// 0x7FF70F63E54 CApiPortClient::ReleaseExtraDataSection
void CApiPortClient::ReleaseExtraDataSection()
{
    EnterCriticalSection(&m_cs);
    if (m_pvExtraData)
    {
        NtUnmapViewOfSection(GetCurrentProcess(), m_pvExtraData);
        m_pvExtraData = nullptr;
    }
    if (m_hSection)
    {
        CloseHandle(m_hSection);
        m_hSection = nullptr;
    }
    LeaveCriticalSection(&m_cs);
}
