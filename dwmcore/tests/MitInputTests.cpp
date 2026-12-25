// PORT10: the Master Input Thread (src/platform/MitInput.h; docs/win10-19041-plan.md §8.5) against fakes of win32u's MIT
// system calls: which builds have one, the wait for CoreMessagingRegistrar, and the contract with udwm: its hit test
// reached from inside win32k's dispatch on the input thread, the cursor update, and no call once MilInput_Stop returns.

#include "Test.h"
#include "milcore.h"
#include "WPF.h"
#include "platform/InteractionInput.h"

#include "FakeWin7Imports.h"
#include "platform/MitInput.h"
#include "platform/Platform.h"

namespace
{
struct FakeMit
{
    PFN_MilInputHitTest pfnHitTest;     // what NtMITActivateInputProcessing was given
    HANDLE hIocp;
    HANDLE hCursorUpdate;               // the copy NtMITGetCursorUpdateHandle hands out (the thread closes it)
    DWORD threadId;
    volatile LONG cSetCallbacks, cActivate, cDispatch, cDeactivate;
    BOOL fLastHit;
    UINT lastPurpose, lastIndex;
};
FakeMit g_mit;
volatile LONG g_cClientHits, g_cClientActive;

BOOL WINAPI FakeSetInputCallbacks(void *pfnDeviceCallback)
{
    (void)pfnDeviceCallback;
    g_mit.threadId = GetCurrentThreadId();
    InterlockedIncrement(&g_mit.cSetCallbacks);
    return TRUE;
}

HANDLE WINAPI FakeGetCursorUpdateHandle()
{
    return g_mit.hCursorUpdate;
}

BOOL WINAPI FakeActivate(PFN_MilInputHitTest pfnHitTest, HANDLE *phIocp)
{
    g_mit.pfnHitTest = pfnHitTest;
    g_mit.hIocp = CreateIoCompletionPort(INVALID_HANDLE_VALUE, nullptr, 0, 1);
    *phIocp = g_mit.hIocp;
    InterlockedIncrement(&g_mit.cActivate);
    return g_mit.hIocp != nullptr;
}

// win32k calls the hit-test callback from inside the dispatch of a completion, on the input thread.
LONG WINAPI FakeDispatch(UINT purpose, UINT index)
{
    BYTE rgbRequest[144] = {};
    BYTE rgbResult[120] = {};
    g_mit.fLastHit = g_mit.pfnHitTest(rgbRequest, rgbResult);
    g_mit.lastPurpose = purpose;
    g_mit.lastIndex = index;
    InterlockedIncrement(&g_mit.cDispatch);
    return 0;
}

BOOL WINAPI FakeDeactivate()
{
    InterlockedIncrement(&g_mit.cDeactivate);
    return TRUE;
}

BOOL WINAPI ClientHitTest(const void *pRequest, void *pResult)
{
    (void)pRequest;
    (void)pResult;
    InterlockedIncrement(&g_cClientHits);
    return TRUE;
}

void WINAPI ClientActive()
{
    InterlockedIncrement(&g_cClientActive);
}

MitInput::RegistrarWaitState RegistrarRunning(void *pvCtx)
{
    (void)pvCtx;
    return MitInput::RegistrarRunning;
}

bool WaitForCount(volatile LONG *pCount, LONG target)
{
    for (int i = 0; i < 500 && *pCount < target; ++i)
        Sleep(10);
    return *pCount >= target;
}
}

// MitInput must wait for CoreMessagingRegistrar (SERVICE_RUNNING) before NtMITSetInputCallbacks, so that early-boot DWM
// startup does not hit win32kbase!UserSetMITInputCallbacks's KeBugCheck(0x164), and must give up cleanly when stopped
// or when the registrar service is missing or disabled.
TEST(Platform_15063_MitInputWaitsForRegistrar)
{
    struct FakeRegistrar
    {
        int polls;
        int readyAt;
        MitInput::RegistrarWaitState terminalState;
        HANDLE hSignalOnPoll;
        int signalAt;

        static MitInput::RegistrarWaitState Query(void *pv)
        {
            FakeRegistrar *p = static_cast<FakeRegistrar *>(pv);
            ++p->polls;
            if (p->hSignalOnPoll && p->polls == p->signalAt)
                SetEvent(p->hSignalOnPoll);
            if (p->readyAt > 0 && p->polls >= p->readyAt)
                return p->terminalState;
            return MitInput::RegistrarNotReady;
        }
    };

    HANDLE hStop = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    CHECK(hStop != nullptr);

    // 1. Already running (e.g. DWM switch after boot): succeeds on the first poll.
    FakeRegistrar r1 = {0, 1, MitInput::RegistrarRunning, nullptr, 0};
    CHECK(MitInput::WaitForRegistrarForTests(FakeRegistrar::Query, &r1, hStop, 1));
    CHECK_EQ(r1.polls, 1);

    // 2. Boot delay: NotReady for several polls, then Running -> waits and succeeds.
    FakeRegistrar r2 = {0, 4, MitInput::RegistrarRunning, nullptr, 0};
    CHECK(MitInput::WaitForRegistrarForTests(FakeRegistrar::Query, &r2, hStop, 1));
    CHECK_EQ(r2.polls, 4);

    // 3. Registrar disabled or absent -> aborts immediately (never proceed to NtMITSetInputCallbacks).
    FakeRegistrar r3 = {0, 1, MitInput::RegistrarUnavailable, nullptr, 0};
    CHECK(!MitInput::WaitForRegistrarForTests(FakeRegistrar::Query, &r3, hStop, 1));
    CHECK_EQ(r3.polls, 1);

    // 4. Stop signaled during wait -> exits promptly and returns false.
    FakeRegistrar r4 = {0, 0, MitInput::RegistrarNotReady, hStop, 2};
    CHECK(!MitInput::WaitForRegistrarForTests(FakeRegistrar::Query, &r4, hStop, 5000));
    CHECK_EQ(r4.polls, 2);

    // 5. Stop already signaled before entry -> returns false without polling.
    FakeRegistrar r5 = {0, 1, MitInput::RegistrarRunning, nullptr, 0};
    CHECK(!MitInput::WaitForRegistrarForTests(FakeRegistrar::Query, &r5, hStop, 1));
    CHECK_EQ(r5.polls, 0);

    CloseHandle(hStop);
}

// The input thread outside the session DWM (a test is not the Window Manager's account): 15063's design.
TEST(Platform_15063_MitInput)
{
    // Windows 7 and 10240 have no input thread: udwm shapes the frames' input with SetWindowRgnEx there.
    Platform::SetOsBuildForTests(Platform::c_buildWin7Sp1);
    CHECK(!MilInput_Start(ClientHitTest, nullptr, ClientActive));
    Platform::SetOsBuildForTests(Platform::c_build10240);
    CHECK(!MilInput_Start(ClientHitTest, nullptr, ClientActive));
    MilInput_Stop();
    MilInput_RequestCursorUpdate();

    Platform::SetOsBuildForTests(Platform::c_build19041);
    struct
    {
        const char *pszName;
        void *pfn;
    } rgFakes[] = {
        {"NtMITSetInputCallbacks", (void *)&FakeSetInputCallbacks},
        {"NtMITActivateInputProcessing", (void *)&FakeActivate},
        {"NtMITDispatchCompletion", (void *)&FakeDispatch},
        {"NtMITDeactivateInputProcessing", (void *)&FakeDeactivate},
        {"NtMITGetCursorUpdateHandle", (void *)&FakeGetCursorUpdateHandle},
    };
    bool fBound = true;
    for (UINT i = 0; i < ARRAYSIZE(rgFakes); ++i)
    {
        void **ppSlot = Platform::SlotForTests(rgFakes[i].pszName);
        CHECK(ppSlot != nullptr);
        if (ppSlot)
            *ppSlot = rgFakes[i].pfn;
        else
            fBound = false;
    }
    if (!fBound)
    {
        BindPlatformFakes();
        return;
    }

    ZeroMemory(&g_mit, sizeof(g_mit));
    g_cClientHits = 0;
    g_cClientActive = 0;
    HANDLE hCursorUpdate = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    DuplicateHandle(GetCurrentProcess(), hCursorUpdate, GetCurrentProcess(), &g_mit.hCursorUpdate, 0, FALSE,
                    DUPLICATE_SAME_ACCESS);
    MitInput::SetRegistrarQueryForTests(RegistrarRunning, nullptr);

    // One caller at a time; active on a thread of its own.
    CHECK(MilInput_Start(ClientHitTest, nullptr, ClientActive));
    CHECK(!MilInput_Start(ClientHitTest, nullptr, ClientActive));
    CHECK(WaitForCount(&g_cClientActive, 1));
    CHECK_EQ(g_mit.cSetCallbacks, 1);
    CHECK_EQ(g_mit.cActivate, 1);
    CHECK(g_mit.threadId != 0 && g_mit.threadId != GetCurrentThreadId());

    // A completion's dispatch, in which win32k asks for a hit test: the caller's answer.
    CHECK(PostQueuedCompletionStatus(g_mit.hIocp, 0, 7, reinterpret_cast<LPOVERLAPPED>(1)));
    CHECK(WaitForCount(&g_mit.cDispatch, 1));
    CHECK(g_mit.fLastHit);
    CHECK_EQ(g_mit.lastPurpose, 1u);
    CHECK_EQ(g_mit.lastIndex, 7u);
    CHECK_EQ(g_cClientHits, 1);

    MilInput_RequestCursorUpdate();
    CHECK(WaitForSingleObject(hCursorUpdate, 0) == WAIT_OBJECT_0);

    // Stop ends 15063's thread (input processing deactivated); nothing reaches the caller after it.
    MilInput_Stop();
    CHECK_EQ(g_mit.cDeactivate, 1);
    BYTE rgbRequest[144] = {};
    BYTE rgbResult[120] = {};
    CHECK(!g_mit.pfnHitTest(rgbRequest, rgbResult));
    CHECK_EQ(g_cClientHits, 1);
    MilInput_RequestCursorUpdate();
    CHECK(WaitForSingleObject(hCursorUpdate, 0) == WAIT_TIMEOUT);

    // A new caller starts a new thread (without a cursor-update event: the first thread closed its copy).
    g_mit.hCursorUpdate = nullptr;
    CHECK(MilInput_Start(ClientHitTest, nullptr, ClientActive));
    CHECK(WaitForCount(&g_cClientActive, 2));
    CHECK_EQ(g_mit.cActivate, 2);
    MilInput_Stop();
    CHECK_EQ(g_mit.cDeactivate, 2);

    MitInput::SetRegistrarQueryForTests(nullptr, nullptr);
    CloseHandle(hCursorUpdate);
    BindPlatformFakes();
}

// A contact for interaction trackers (platform/InteractionInput.h). It is the application's until it gives it away: what
// it moved since then counts, what it moved before does not.
TEST(InteractionInput_Contact)
{
    InteractionInput *p = HeapNew<InteractionInput>(static_cast<CComposition *>(nullptr));
    InteractionInput::Motion motion;
    const float rgCenter[2] = {50.0f, 60.0f}, rgVelocity[2] = {0.5f, -1.0f};
    const UINT c_touch = MilInteractionInput::Touch;
    p->SetConfiguration(c_touch, MilInteractionInput::PositionX | MilInteractionInput::PositionY);

    CHECK(!p->Take(&motion));
    p->OnContactDown(7, c_touch);
    p->OnMovement(1000, 5.0f, 1.0f, 1.0f, rgCenter, rgVelocity, 0.0f, 0);
    p->OnMovement(2000, 10.0f, 2.0f, 1.5f, rgCenter, rgVelocity, 0.0f, 0);
    CHECK(!p->IsTaken());
    CHECK(!p->Take(&motion));               // the window's still
    CHECK(!p->Capture(8, 0, p));            // not a contact of this one
    CHECK(p->Capture(7, 1500, p));
    CHECK(p->IsTaken());
    CHECK(p->Take(&motion));
    CHECK(motion.fContact && motion.fManipulating && !motion.fEnded);
    CHECK_EQ(motion.input, c_touch);
    CHECK_EQ(motion.rgTranslation[0], 10.0f);
    CHECK_EQ(motion.rgTranslation[1], 2.0f);
    CHECK_EQ(motion.scale, 1.5f);

    // Added up from one Take to the next; the velocity is the last one's.
    p->OnMovement(3000, 1.0f, 0.0f, 2.0f, rgCenter, rgVelocity, 0.0f, 0);
    p->OnMovement(4000, 2.0f, 4.0f, 1.0f, rgCenter, rgVelocity, 0.0f, 0);
    CHECK(p->Take(&motion));
    CHECK_EQ(motion.rgTranslation[0], 3.0f);
    CHECK_EQ(motion.rgTranslation[1], 4.0f);
    CHECK_EQ(motion.scale, 2.0f);
    CHECK_EQ(motion.rgVelocity[1], -1.0f);

    // A second finger: the contact ends when both are up, and that is told once.
    p->OnContactDown(9, c_touch);
    p->OnContactUp(7);
    CHECK(p->Take(&motion));
    CHECK(motion.fContact && !motion.fEnded);
    p->OnContactUp(9);
    CHECK(p->Take(&motion));
    CHECK(!motion.fContact && motion.fEnded);
    CHECK(!p->Take(&motion));

    // Down again: a new one, not given away yet. One that moves along no axis that is looked for stays the window's.
    p->OnContactDown(7, c_touch);
    CHECK(!p->IsTaken());
    CHECK(p->Capture(7, 0, p));
    p->OnRefused();
    CHECK(!p->IsTaken());
    p->Take(&motion);
    CHECK(motion.fRefused);
    p->OnContactUp(7);
    p->Take(&motion);

    // The wheel moves it at once.
    p->OnWheel(0.0f, -48.0f, 1.0f, rgCenter);
    p->OnWheel(0.0f, -48.0f, 1.0f, rgCenter);
    CHECK(p->Take(&motion));
    CHECK(motion.fWheel && !motion.fContact);
    CHECK_EQ(motion.rgWheelTranslation[1], -96.0f);
    CHECK(!p->Take(&motion));
    p->Release();
}
