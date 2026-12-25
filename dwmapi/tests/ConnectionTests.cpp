// Our connection on real LPC, where no comparison with the original is possible or needed:
// the translation table, many threads on one client while the server restarts, and the reference count.

#include <windows.h>
#include <stdio.h>
#include <string.h>

#include "CApiPortClient.h"
#include "FakeDwm.h"
#include "Fakes.h"
#include "OrigDwmapi.h"
#include "Test.h"

namespace
{
    CPortClientRefCounted *ConnectionOf(CApiPortClient &client)
    {
        return *reinterpret_cast<CPortClientRefCounted **>(reinterpret_cast<BYTE *>(&client) + 0x18);
    }

    void ResetPortClient()
    {
        g_PortClient.~CApiPortClient();
        new (&g_PortClient) CApiPortClient(0);
    }
}

TEST(Real_TranslateTable)
{
    const ULONG rgNoDwm[] = {0xD0000022, 0xD0000034, 0xD0000037, 0xD0000041, 0xD000021F, 0xD0000225, 0xD0000253};
    for (ULONG hr : rgNoDwm)
        CHECK_EQ(CApiPortClient::Translate((HRESULT)hr), (HRESULT)0x80263001);
    const ULONG rgOther[] = {0, 1, 0x80070057, 0xC0000037, 0xD0000035, 0xD000002F, 0x10000037};
    for (ULONG hr : rgOther)
        CHECK_EQ(CApiPortClient::Translate((HRESULT)hr), (HRESULT)hr);
}

TEST(Real_ConcurrentSendsWhileServerRestarts)
{
    FakeDwm::Shims shims;
    if (!FakeDwm::StartBoth())
        return;
    FakeDwm::g_uxsms.m_fLog = FakeDwm::g_session.m_fLog = false;
    ResetPortClient();

    static const int c_cThreads = 8;
    static const int c_cSends = 150;
    static volatile LONG s_cOk, s_cNoDwm, s_cOther;
    static volatile LONG s_fStop;
    s_cOk = s_cNoDwm = s_cOther = 0;
    s_fStop = 0;

    auto worker = [](void *) -> DWORD
    {
        for (int i = 0; i < c_cSends; ++i)
        {
            BYTE rgb[32] = {};
            *reinterpret_cast<ULONG *>(rgb) = 0x40000100;
            LONG hrReply = 0;
            BYTE rgbReply[32];
            HRESULT hr = (i & 3) == 3 ? g_PortClient.SendNotification(rgb, 16)
                                      : g_PortClient.SendRequest(rgb, sizeof(rgb), &hrReply, rgbReply, sizeof(rgbReply));
            if (hr == S_OK)
                InterlockedIncrement(&s_cOk);
            else if (hr == (HRESULT)0x80263001)
                InterlockedIncrement(&s_cNoDwm);
            else
            {
                if (InterlockedIncrement(&s_cOther) < 5)
                    printf("  unexpected 0x%08X\n", hr);
            }
        }
        return 0;
    };

    HANDLE rgThreads[c_cThreads];
    for (HANDLE &h : rgThreads)
        h = CreateThread(nullptr, 0, worker, nullptr, 0, nullptr);

    // Restart the session port a few times while they send.
    for (int i = 0; i < 5; ++i)
    {
        Sleep(15);
        FakeDwm::g_session.Stop();
        Sleep(5);
        FakeDwm::g_session.Start();
    }

    DWORD dwWait = WaitForMultipleObjects(c_cThreads, rgThreads, TRUE, 60000);
    CHECK_EQ(dwWait, WAIT_OBJECT_0);
    for (HANDLE h : rgThreads)
        CloseHandle(h);

    CHECK_EQ(s_cOk + s_cNoDwm + s_cOther, c_cThreads * c_cSends);
    CHECK_EQ(s_cOther, 0);
    CHECK(s_cOk > 0);

    // Nobody holds the lock, and only the client itself holds the connection.
    CHECK(TryEnterCriticalSection(g_PortClient.Lock()));
    LeaveCriticalSection(g_PortClient.Lock());
    CPortClientRefCounted *pConnection = ConnectionOf(g_PortClient);
    if (pConnection)
        CHECK_EQ(pConnection->m_cRef, 1);

    // And it still works.
    BYTE rgb[8] = {};
    *reinterpret_cast<ULONG *>(rgb) = 0x40000100;
    LONG hrReply = 0;
    CHECK_EQ(g_PortClient.SendRequest(rgb, sizeof(rgb), &hrReply, nullptr, 0), S_OK);

    ResetPortClient();
    FakeDwm::StopBoth();
}

TEST(Real_DisconnectReachesServer)
{
    FakeDwm::Shims shims;
    if (!FakeDwm::StartBoth())
        return;
    FakeDwm::g_uxsms.m_fLog = FakeDwm::g_session.m_fLog = false;

    // The per-call clients: each connects, sends and disconnects on its own.
    for (int i = 0; i < 3; ++i)
    {
        CApiPortClient *pClient = HeapNew<CApiPortClient>(0x1000u);
        void *pv = nullptr;
        CHECK_EQ(pClient->LockExtraDataPointer(0x1000, &pv), S_OK);
        memset(pv, 0x5A, 0x1000);
        BYTE rgb[8] = {};
        *reinterpret_cast<ULONG *>(rgb) = 0x40000100;
        LONG hrReply = 0;
        CHECK_EQ(pClient->SendRequest(rgb, sizeof(rgb), &hrReply, nullptr, 0), S_OK);
        LeaveCriticalSection(pClient->Lock());
        pClient->~CApiPortClient();
        WPF::g_pProcessHeap->Free(pClient);
    }
    CHECK(FakeDwm::g_session.WaitForDisconnects(3));
    CHECK_EQ(FakeDwm::g_session.m_cConnects, 3);
    FakeDwm::StopBoth();
}

TEST(Real_PortClientDirect)
{
    FakeDwm::Shims shims;
    if (!FakeDwm::StartBoth())
        return;
    FakeDwm::g_uxsms.m_fLog = FakeDwm::g_session.m_fLog = false;

    CPortClient client(0, nullptr);
    CHECK(!client.IsConnected());
    CHECK_EQ(client.ConnectWithName(FakeDwm::g_session.Name(), nullptr), S_OK);
    CHECK(client.IsConnected());

    BYTE rgb[16];
    for (int i = 0; i < 16; ++i)
        rgb[i] = (BYTE)i;
    BYTE rgbReply[16] = {};
    LONG hrReply = 0x1111;
    CHECK_EQ(client.SendComplexSyncRequest(0x40000100, rgb, 16, rgbReply, 16, &hrReply), S_OK);
    CHECK_EQ(hrReply, S_OK);
    CHECK_EQ(rgbReply[5], (BYTE)~5);
    CHECK_EQ(client.SendComplexAsyncRequest(0x40000101, nullptr, 8), E_HANDLE);

    // The server goes: the next send finds the port disconnected, and IsConnected drops it.
    FakeDwm::g_session.Stop();
    HRESULT hr = client.SendComplexSyncRequest(0x40000100, rgb, 16, rgbReply, 16, &hrReply);
    CHECK(hr == (HRESULT)0xD0000037 || hr == (HRESULT)0xD0000253);
    CHECK(!client.IsConnected());
    FakeDwm::StopBoth();
}
