// The port classes on real LPC. These are not mocked, because the serialisation they check is LPC's:
// a real connection port, a real port thread, real clients on other threads and in a child process. The fakes are the layers
// above the port (FakeDwm), so each test's handler stands where CRedirectionState::ProcessCommand will be.

#include <windows.h>
#include <stdio.h>
#include <string.h>

#include "CDwmAppHost.h"
#include "CPortClient.h"
#include "CPortMessage.h"
#include "CSessionPort.h"
#include "FakeDwm.h"
#include "Fakes.h"
#include "Test.h"

namespace
{
    const DWORD c_dwTimeout = 10000;
    const ULONG c_uEcho = 0x40000100;       // sync: replies with its payload, each byte inverted
    const ULONG c_uRecord = 0x40000101;     // async: counted
    const ULONG c_uHold = 0x40000102;       // sync: kept and replied to from another thread
    const ULONG c_uSelfSend = 0x40000103;   // async: sends the port a message while being handled
    const ULONG c_uSlow = 0x40000104;       // sync: stays in the handler for a while

    volatile LONG s_cRecorded;
    volatile LONG s_cInHandler;
    volatile LONG s_cOverlaps;
    ULONG s_rguOrder[16];
    volatile LONG s_cOrder;
    BYTE s_rgbPayload[512];
    SHORT s_cbPayload;
    CSessionPort *s_pPort;
    IPortMessage *s_pHeld;
    HANDLE s_hHeld;
    HANDLE s_hExit;
    DWORD s_dwDisconnectedPid;
    volatile LONG s_cDisconnects;
    DWORD s_dwLastThread;

    void NoteOrder(ULONG uCommand)
    {
        LONG i = InterlockedIncrement(&s_cOrder) - 1;
        if (i < ARRAYSIZE(s_rguOrder))
            s_rguOrder[i] = uCommand;
    }

    HRESULT Handler(IPortMessage *pMessage, const PORT_CONTEXT *)
    {
        if (InterlockedIncrement(&s_cInHandler) != 1)
            InterlockedIncrement(&s_cOverlaps);
        s_dwLastThread = GetCurrentThreadId();

        LPC_COMMAND_MESSAGE *pMsg = reinterpret_cast<LPC_COMMAND_MESSAGE *>(pMessage->GetPortMessage());
        NoteOrder(pMsg->uCommand);
        switch (pMsg->uCommand)
        {
        case c_uEcho:
        {
            BYTE *pb = reinterpret_cast<BYTE *>(pMsg + 1);
            for (int i = 0; i < pMsg->header.DataLength - 8; ++i)
                pb[i] = (BYTE)~pb[i];
            pMsg->hr = 0x12345;
            break;
        }

        case c_uRecord:
            s_cbPayload = pMsg->header.TotalLength - sizeof(LPC_COMMAND_MESSAGE);
            memcpy(s_rgbPayload, pMsg + 1, s_cbPayload);
            InterlockedIncrement(&s_cRecorded);
            break;

        case c_uHold:
            pMessage->AddRef();
            pMessage->SetMessageReplyAsync();
            s_pHeld = pMessage;
            SetEvent(s_hHeld);
            break;

        case c_uSelfSend:
            s_pPort->NotifyPolicyChange();
            Sleep(50);      // long enough that an out of order delivery would show
            NoteOrder(0);
            break;

        case c_uSlow:
            Sleep(10);
            break;
        }
        InterlockedDecrement(&s_cInHandler);
        return S_OK;
    }

    HRESULT DisconnectHandler(DWORD dwProcessId)
    {
        s_dwDisconnectedPid = dwProcessId;
        InterlockedIncrement(&s_cDisconnects);
        return S_OK;
    }

    BOOL WINAPI RefuseDesktop(DWORD)
    {
        return FALSE;
    }

    void ExitOnPortThread(const char *, UINT uCode)
    {
        NoteOrder(uCode);
        SetEvent(s_hExit);
        ExitThread(0);
    }

    bool WaitUntil(volatile LONG *pc, LONG c)
    {
        for (DWORD i = 0; i < c_dwTimeout && *pc < c; ++i)
            Sleep(1);
        return *pc >= c;
    }

    // A session port on its own port thread, with the handlers above, for one test.
    struct PortFixture
    {
        CSessionPort *pPort;
        WCHAR szName[59];
        HRESULT hrInit;

        PortFixture()
        {
            s_cRecorded = s_cInHandler = s_cOverlaps = s_cOrder = s_cDisconnects = 0;
            s_dwDisconnectedPid = 0;
            s_pHeld = nullptr;
            FakeDwm::g_pfnProcessCommand = Handler;
            FakeDwm::g_pfnClientDisconnect = DisconnectHandler;

            pPort = HeapNew<CSessionPort>();
            s_pPort = pPort;
            hrInit = pPort->InitializePort((HWND)1, szName, ARRAYSIZE(szName));
        }

        ~PortFixture()
        {
            pPort->TerminatePort();
            delete pPort;
        }

        void Stop() { CHECK_EQ(pPort->TerminatePort(), S_OK); }
    };

    struct ThreadArgs
    {
        const WCHAR *pszName;
        int cSends;
        HRESULT hr;
    };

    DWORD WINAPI SendSlowly(void *pv)
    {
        ThreadArgs *pArgs = static_cast<ThreadArgs *>(pv);
        CPortClient client(0, nullptr);
        pArgs->hr = client.ConnectWithName(pArgs->pszName, nullptr);
        for (int i = 0; SUCCEEDED(pArgs->hr) && i < pArgs->cSends; ++i)
        {
            DWORD dw = 0;
            LONG hrReply = E_FAIL;
            pArgs->hr = client.SendComplexSyncRequest(c_uSlow, &dw, sizeof(dw), nullptr, 0, &hrReply);
        }
        return 0;
    }

    DWORD WINAPI ReplyToHeld(void *)
    {
        Sleep(100);
        HRESULT hr = s_pHeld->ReplyToRequest();
        CHECK_EQ(hr, S_OK);
        s_pHeld->Release();     // the last reference: frees it, on this thread
        return 0;
    }
}

// The child of Real_ClientDeath: connects, and dies with the connection open.
int RunLpcClientChild(const char *pszPortName)
{
    WCHAR szName[64];
    MultiByteToWideChar(CP_ACP, 0, pszPortName, -1, szName, ARRAYSIZE(szName));
    CPortClient client(0, nullptr);
    if (FAILED(client.ConnectWithName(szName, nullptr)))
        return 1;
    DWORD dw = 0;
    if (FAILED(client.SendComplexAsyncRequest(c_uRecord, &dw, sizeof(dw))))
        return 2;
    TerminateProcess(GetCurrentProcess(), 0);
    return 3;
}

TEST(Real_PortIsCreatedWithItsName)
{
    PortFixture fixture;
    CHECK_EQ(fixture.hrInit, S_OK);
    CHECK(wcsstr(fixture.szName, L"\\BaseNamedObjects\\Dwm-") != nullptr);
    CHECK(wcsstr(fixture.szName, L"-ApiPort-") != nullptr);
}

TEST(Real_ConnectSyncReply)
{
    PortFixture fixture;
    CPortClient client(0, nullptr);
    CHECK_EQ(client.ConnectWithName(fixture.szName, nullptr), S_OK);
    CHECK(client.IsConnected());

    BYTE rgb[8] = {1, 2, 3, 4, 5, 6, 7, 8}, rgbReply[8] = {};
    LONG hrReply = E_FAIL;
    CHECK_EQ(client.SendComplexSyncRequest(c_uEcho, rgb, sizeof(rgb), rgbReply, sizeof(rgbReply), &hrReply), S_OK);
    CHECK_EQ(hrReply, 0x12345);
    for (int i = 0; i < 8; ++i)
        CHECK_EQ(rgbReply[i], (BYTE)~rgb[i]);
    CHECK(s_dwLastThread != GetCurrentThreadId());
    CHECK_EQ(s_dwLastThread, CDwmAppHost::s_dwLpcThreadId);
}

TEST(Real_ConnectRefusedByDesktopCheck)
{
    PortFixture fixture;
    Fakes::Scoped refuse("USER32.dll", "CheckDesktopByThreadId", (void *)&RefuseDesktop);
    CPortClient client(0, nullptr);
    HRESULT hr = client.ConnectWithName(fixture.szName, nullptr);
    CHECK(FAILED(hr));
    CHECK_EQ(hr, (LONG)0xD0000041); // STATUS_PORT_CONNECTION_REFUSED with the NT facility bit
    CHECK(!client.IsConnected() || hr != S_OK);
    CHECK_EQ(s_cDisconnects, 0);

    // uxsms's pid passes without the check.
    SESSION_INIT init = {0, GetCurrentProcessId(), GetCurrentProcess()};
    CPortClient service(0, nullptr);
    *reinterpret_cast<ULONG_PTR *>(reinterpret_cast<BYTE *>(fixture.pPort) + 0x98) = init.dwServiceProcessId;
    CHECK_EQ(service.ConnectWithName(fixture.szName, nullptr), S_OK);
}

TEST(Real_AsyncMessage)
{
    PortFixture fixture;
    CPortClient client(0, nullptr);
    CHECK_EQ(client.ConnectWithName(fixture.szName, nullptr), S_OK);
    CHECK_EQ(client.SendSimpleAsyncRequest(c_uRecord), S_OK);
    CHECK(WaitUntil(&s_cRecorded, 1));
    CHECK_EQ(s_cbPayload, 0);

    DWORD rgdw[2] = {c_uRecord, 0xABCD};
    CHECK_EQ(client.SendComplexAsyncRequest(c_uRecord, rgdw, sizeof(rgdw)), S_OK);
    CHECK(WaitUntil(&s_cRecorded, 2));
    CHECK_EQ(s_cbPayload, 8);
    CHECK_EQ(*reinterpret_cast<DWORD *>(s_rgbPayload + 4), 0xABCD);
}

TEST(Real_PayloadsUpToTheLimit)
{
    PortFixture fixture;
    CPortClient client(0, nullptr);
    CHECK_EQ(client.ConnectWithName(fixture.szName, nullptr), S_OK);

    static const SHORT s_rgcb[] = {4, 8, 64, 300, 464};
    BYTE rgb[464], rgbReply[464];
    for (int i = 0; i < ARRAYSIZE(rgb); ++i)
        rgb[i] = (BYTE)(i * 7);
    LONG cRecorded = 0;
    for (SHORT cb : s_rgcb)
    {
        CHECK_EQ(client.SendComplexAsyncRequest(c_uRecord, rgb, cb), S_OK);
        CHECK(WaitUntil(&s_cRecorded, ++cRecorded));
        CHECK_EQ(s_cbPayload, cb);
        CHECK(memcmp(s_rgbPayload, rgb, cb) == 0);

        LONG hrReply = E_FAIL;
        CHECK_EQ(client.SendComplexSyncRequest(c_uEcho, rgb, cb, rgbReply, cb, &hrReply), S_OK);
        CHECK_EQ(hrReply, 0x12345);
        CHECK_EQ(rgbReply[cb - 1], (BYTE)~rgb[cb - 1]);
    }
}

TEST(Real_ShortMessageIsRejected)
{
    PortFixture fixture;
    CPortClient client(0, nullptr);
    CHECK_EQ(client.ConnectWithName(fixture.szName, nullptr), S_OK);

    // The port handle of a client that a test cannot reach through CPortClient's interface.
    HANDLE hPort = *reinterpret_cast<HANDLE *>(reinterpret_cast<BYTE *>(&client) + 0x30);
    LPC_COMMAND_MESSAGE message = {};
    message.header.DataLength = 4;
    message.header.TotalLength = 44;
    message.uCommand = c_uRecord;
    CHECK(NtRequestPort(hPort, &message.header) >= 0);

    CHECK_EQ(client.SendSimpleAsyncRequest(c_uRecord), S_OK);       // behind the short one, so it has been handled
    CHECK(WaitUntil(&s_cRecorded, 1));
    CHECK_EQ(s_cOrder, 1);                                          // the handler never saw the short one
}

TEST(Real_DeferredReplyFromAnotherThread)
{
    PortFixture fixture;
    s_hHeld = CreateEventW(nullptr, TRUE, FALSE, nullptr);

    CPortClient client(0, nullptr), other(0, nullptr);
    CHECK_EQ(client.ConnectWithName(fixture.szName, nullptr), S_OK);
    CHECK_EQ(other.ConnectWithName(fixture.szName, nullptr), S_OK);

    HANDLE hThread = CreateThread(nullptr, 0, ReplyToHeld, nullptr, 0, nullptr);
    DWORD dw = 7;
    LONG hrReply = E_FAIL;

    // The second client runs while the first still waits: the port thread has moved on, to a new message object.
    struct Later
    {
        static DWORD WINAPI Send(void *pv)
        {
            WaitForSingleObject(s_hHeld, c_dwTimeout);
            return static_cast<CPortClient *>(pv)->SendSimpleAsyncRequest(c_uRecord);
        }
    };
    HANDLE hSender = CreateThread(nullptr, 0, Later::Send, &other, 0, nullptr);
    CHECK_EQ(client.SendComplexSyncRequest(c_uHold, &dw, sizeof(dw), nullptr, 0, &hrReply), S_OK);
    CHECK(WaitUntil(&s_cRecorded, 1));
    CHECK_EQ(WaitForSingleObject(hThread, c_dwTimeout), WAIT_OBJECT_0);
    CHECK_EQ(WaitForSingleObject(hSender, c_dwTimeout), WAIT_OBJECT_0);
    CloseHandle(hThread);
    CloseHandle(hSender);
    CloseHandle(s_hHeld);
}

TEST(Real_DisconnectCountsPerProcess)
{
    PortFixture fixture;
    CPortClient first(0, nullptr), second(0, nullptr);
    CHECK_EQ(first.ConnectWithName(fixture.szName, nullptr), S_OK);
    CHECK_EQ(second.ConnectWithName(fixture.szName, nullptr), S_OK);

    // Only the last connection of a process reports that the process has gone. A message behind each disconnect shows
    // that it was handled.
    CPortClient witness(0, nullptr);
    CHECK_EQ(witness.ConnectWithName(fixture.szName, nullptr), S_OK);
    first.Disconnect();
    second.Disconnect();
    CHECK_EQ(witness.SendSimpleAsyncRequest(c_uRecord), S_OK);
    CHECK(WaitUntil(&s_cRecorded, 1));
    CHECK_EQ(s_cDisconnects, 0);

    witness.Disconnect();
    CHECK(WaitUntil(&s_cDisconnects, 1));
    CHECK_EQ(s_dwDisconnectedPid, GetCurrentProcessId());
}

TEST(Real_ClientDeath)
{
    PortFixture fixture;

    char szExe[MAX_PATH], szName[64], szCommand[MAX_PATH + 128];
    GetModuleFileNameA(nullptr, szExe, ARRAYSIZE(szExe));
    WideCharToMultiByte(CP_ACP, 0, fixture.szName, -1, szName, ARRAYSIZE(szName), nullptr, nullptr);
    sprintf_s(szCommand, "\"%s\" --lpc-client %s", szExe, szName);

    STARTUPINFOA si = {sizeof(si)};
    PROCESS_INFORMATION pi = {};
    CHECK(CreateProcessA(szExe, szCommand, nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi));
    CHECK_EQ(WaitForSingleObject(pi.hProcess, c_dwTimeout), WAIT_OBJECT_0);
    CHECK(WaitUntil(&s_cRecorded, 1));
    CHECK(WaitUntil(&s_cDisconnects, 1));
    CHECK_EQ(s_dwDisconnectedPid, pi.dwProcessId);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
}

TEST(Real_ShutdownWithClientsConnected)
{
    PortFixture fixture;
    CPortClient client(0, nullptr), other(0, nullptr);
    CHECK_EQ(client.ConnectWithName(fixture.szName, nullptr), S_OK);
    CHECK_EQ(other.ConnectWithName(fixture.szName, nullptr), S_OK);

    fixture.Stop();
    CHECK_EQ(s_cDisconnects, 1);        // one process, however many connections
    CHECK_EQ(s_dwDisconnectedPid, GetCurrentProcessId());

    HRESULT hr = client.SendSimpleAsyncRequest(c_uRecord);
    CHECK_EQ(hr, (LONG)0xD0000037);     // STATUS_PORT_DISCONNECTED with the NT facility bit
    CHECK(!client.IsConnected());
    CHECK_EQ(s_cRecorded, 0);

    // A second stop finds the thread gone.
    CHECK_EQ(fixture.pPort->TerminatePort(), S_OK);
}

// CSessionPort::StepAside closes the port under its thread. The thread ends: it neither spins nor asserts.
TEST(Real_ClosedPortEndsTheThread)
{
    PortFixture fixture;
    CPortClient client(0, nullptr);
    CHECK_EQ(client.ConnectWithName(fixture.szName, nullptr), S_OK);
    CHECK_EQ(client.SendSimpleAsyncRequest(c_uRecord), S_OK);
    CHECK(WaitUntil(&s_cRecorded, 1));

    HANDLE hThread = *reinterpret_cast<HANDLE *>(reinterpret_cast<BYTE *>(fixture.pPort) + 0x18);
    fixture.pPort->ClosePort();
    CHECK_EQ(WaitForSingleObject(hThread, c_dwTimeout), WAIT_OBJECT_0);
}

TEST(Real_TwoThreadsAreHandledSerially)
{
    PortFixture fixture;
    ThreadArgs args = {fixture.szName, 20, E_FAIL}, args2 = {fixture.szName, 20, E_FAIL};
    HANDLE rgh[2] = {CreateThread(nullptr, 0, SendSlowly, &args, 0, nullptr),
                     CreateThread(nullptr, 0, SendSlowly, &args2, 0, nullptr)};
    CHECK_EQ(WaitForMultipleObjects(2, rgh, TRUE, 3 * c_dwTimeout), WAIT_OBJECT_0);
    CloseHandle(rgh[0]);
    CloseHandle(rgh[1]);
    CHECK_EQ(args.hr, S_OK);
    CHECK_EQ(args2.hr, S_OK);
    CHECK_EQ(s_cOverlaps, 0);
    CHECK(s_cOrder >= 40);
}

TEST(Real_MessageToOwnPortWaitsForTheCurrentOne)
{
    PortFixture fixture;
    CPortClient client(0, nullptr);
    CHECK_EQ(client.ConnectWithName(fixture.szName, nullptr), S_OK);
    CHECK_EQ(client.SendSimpleAsyncRequest(c_uSelfSend), S_OK);
    CHECK(WaitUntil(&s_cOrder, 3));
    CHECK_EQ(s_rguOrder[0], c_uSelfSend);
    CHECK_EQ(s_rguOrder[1], 0);                 // the end of the handler
    CHECK_EQ(s_rguOrder[2], 0x40000039);        // only then the policy change it sent
}

TEST(Real_SettingsChangeAndSwitchThroughOwnPort)
{
    PortFixture fixture;
    CHECK_EQ(fixture.pPort->NotifySettingsChange(0x81), S_OK);
    CHECK_EQ(fixture.pPort->SwitchRedirectionState(RedirectionStateSwitchInput::Shutdown, true), S_OK);
    CHECK(WaitUntil(&s_cOrder, 2));
    CHECK_EQ(s_rguOrder[0], 0x4000002F);
    CHECK_EQ(s_rguOrder[1], 0x40000024);
}

TEST(Real_ExitRequestFromTheService)
{
    PortFixture fixture;
    s_hExit = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    FakeDwm::PFN_EXIT pfnOld = FakeDwm::g_pfnExit;
    FakeDwm::g_pfnExit = ExitOnPortThread;

    CPortClient client(0, nullptr);
    CHECK_EQ(client.ConnectWithName(fixture.szName, nullptr), S_OK);

    // Not from uxsms: ignored.
    CHECK_EQ(client.SendSimpleAsyncRequest(0xF0000000), S_OK);
    CHECK_EQ(client.SendSimpleAsyncRequest(c_uRecord), S_OK);
    CHECK(WaitUntil(&s_cRecorded, 1));
    CHECK_EQ(s_cOrder, 1);

    *reinterpret_cast<ULONG_PTR *>(reinterpret_cast<BYTE *>(fixture.pPort) + 0x98) = GetCurrentProcessId();
    CHECK_EQ(client.SendSimpleAsyncRequest(0xF0000000), S_OK);
    CHECK_EQ(WaitForSingleObject(s_hExit, c_dwTimeout), WAIT_OBJECT_0);
    CHECK_EQ(s_rguOrder[1], 0xC00002FE);

    // ExitOnPortThread ended the port thread, so TerminatePort must not wait for it.
    *reinterpret_cast<int *>(reinterpret_cast<BYTE *>(fixture.pPort) + 8) = 0;
    FakeDwm::g_pfnExit = pfnOld;
    CloseHandle(s_hExit);
}
