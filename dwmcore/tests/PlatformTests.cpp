// PORT10: the platform layer's import shim on its 10240 path (src/platform/Imports.cpp, docs/win10-plan.md Phase 2).
// The Windows 7 path is what every other test runs, with the fakes bound into its slots.

#include "Test.h"

#include <stdio.h>
#include <string.h>

#include "FakeWin7Imports.h"
#include "CPartitionManager.h"
#include "milcore.h"
#include "Startup.h"
#include "ServerHarness.h"
#include "platform/DCompTargets.h"
#include "platform/Duplication.h"
#include "platform/KernelFrame.h"
#include "platform/Platform.h"
#include "platform/Tokens10240.h"

#include <winternl.h>
#include <d3dkmthk.h>

namespace
{
struct Os10240Scope
{
    Os10240Scope() { Platform::SetOsBuildForTests(Platform::c_build10240); }
    ~Os10240Scope() { BindPlatformFakes(); }
};
}

TEST(Platform_10240_DxClientPathIsOff)
{
    Os10240Scope scope;
    UINT64 hDesktop = 0, hSwapChain = 0x1234;
    SFMDX_SWAPCHAIN_STATS stats = {};
    CHECK(SfmDxSetSwapChainStats(&hDesktop, &stats));          // the desktop's confirmation: nothing to report
    SetLastError(0);
    CHECK(!SfmDxSetSwapChainStats(&hSwapChain, &stats));
    CHECK_EQ(GetLastError(), (DWORD)ERROR_NOT_SUPPORTED);

    UINT cMax = 0;
    SFMDX_SWAPCHAIN_DATA data = {};
    UINT64 access = 0;
    SetLastError(0);
    CHECK(!SfmDxOpenSwapChain(&hSwapChain, &cMax, &data, &access));
    CHECK_EQ(GetLastError(), (DWORD)ERROR_NOT_SUPPORTED);
    CHECK(!SfmDxReleaseSwapChain(&hSwapChain, TRUE));
    CHECK(!SfmDxSetSwapChainBindingStatus(&hSwapChain, TRUE));
    BOOL fBound = TRUE;
    ULONG cPending = 7;
    CHECK(!SfmDxQuerySwapChainBindingStatus(&hSwapChain, &fBound, &cPending));
    SfmDxReportPendingBindingsToDwm();

    UINT cTokens = 9;
    BYTE rgb[64];
    CHECK(DwmGetNotificationTokens(sizeof(rgb), &cTokens, rgb));
    CHECK_EQ(cTokens, 0u);
}

// Phase 4: gdi32 #1007 takes nine arguments on 10240. The shim passes the dirty and visible regions in their places,
// no move regions, and returns the flag (the eighth) in the low 4 bytes of the caller's result, as Windows 7's gdi32.
namespace
{
UINT64 s_idAsked;
void *s_rgpvArgs[7];
BOOL WINAPI FakeGetDirtyRgnWin10(UINT64, UINT64 id, HRGN *phrgnDirty, HRGN *phrgnVisible, HRGN *phrgnMove,
                                 HRGN *phrgnMoveVisible, POINTL *pptMove, int *pfFlag, int *pMoveState)
{
    s_idAsked = id;
    void *rgpv[7] = {phrgnDirty, phrgnVisible, phrgnMove, phrgnMoveVisible, pptMove, pfFlag, pMoveState};
    memcpy(s_rgpvArgs, rgpv, sizeof(rgpv));
    *phrgnDirty = (HRGN)0x11;
    *phrgnVisible = (HRGN)0x22;
    *pfFlag = 1;
    return TRUE;
}
}

TEST(Platform_10240_DirtyRgnTakesNineArguments)
{
    Os10240Scope scope;
    *Platform::SlotForTests("DwmHLSurfGetDirtyRgn") = (void *)&FakeGetDirtyRgnWin10;
    HRGN hrgnDirty = nullptr, hrgnVisible = nullptr;
    UINT64 result = 0xAAAAAAAA00000000ull;
    CHECK(DwmHLSurfGetDirtyRgn(0x1234, 77, &hrgnDirty, &hrgnVisible, &result));
    CHECK_EQ(s_idAsked, 77u);
    CHECK(hrgnDirty == (HRGN)0x11);
    CHECK(hrgnVisible == (HRGN)0x22);
    CHECK(!s_rgpvArgs[2] && !s_rgpvArgs[3] && !s_rgpvArgs[4] && !s_rgpvArgs[6]);
    CHECK(s_rgpvArgs[5] != nullptr);
    CHECK_EQ(result, 0xAAAAAAAA00000001ull);     // 4 bytes written, as Windows 7's gdi32
}

// Phase 4 and DComp D1: the kernel frame (src/platform/KernelFrame.h) and the token adapter (src/platform/Tokens10240.h)
// with fakes of 10240's system calls. The fakes log each frame call ("B7" BeginFrame of frame 7, "G", "L", "S" the
// batches, legacy tokens and surface updates, "C" ConfirmFrame, "R" RetireFrame, "D" DiscardFrame).
namespace
{
struct KernelFakes
{
    HANDLE hSection;
    BYTE *pView;
    HANDLE hReady;
    HANDLE hConnectionEvent;
    UINT64 nextId;                  // the next frame's id
    const void *pList;              // GetConnectionBatch's answer for the next frame
    bool fTokens;                   // the next GetFrameLegacyTokens writes the three tokens below
    DXGI_FRAME_STATISTICS stats;    // RetireFrame's last
    BYTE rgbInfo[48];               // BeginFrame's last frame info (19041's size; 10240 reads 40)
    HANDLE hThreadRan;              // set by the token thread's fake, once it copied its argument
    UINT cThreadAdapters;           // the token thread's adapter count
    BYTE rgbThreadAdapter[24];      // its first adapter's entry, as 19041's CSM_TOKEN_ADAPTER_INFO
    char szLog[512];
} s_kernel;

void LogCall(char c, UINT64 id)
{
    size_t cch = strlen(s_kernel.szLog);
    if (cch + 24 < sizeof(s_kernel.szLog))
        sprintf_s(s_kernel.szLog + cch, sizeof(s_kernel.szLog) - cch, "%s%c%llu", cch ? " " : "", c, id);
}

NTSTATUS NTAPI FakeOpenSectionAndEvents(HANDLE *phSection, UINT64 *pcb, HANDLE *phReady, HANDLE *phReady2)
{
    HANDLE hProcess = GetCurrentProcess();
    DuplicateHandle(hProcess, s_kernel.hSection, hProcess, phSection, 0, FALSE, DUPLICATE_SAME_ACCESS);
    DuplicateHandle(hProcess, s_kernel.hReady, hProcess, phReady, 0, FALSE, DUPLICATE_SAME_ACCESS);
    *phReady2 = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    *pcb = 4096;
    return 0;
}

struct FakeThreadArgs
{
    HANDLE hStop;
    const BYTE *pAdapters;
    UINT cAdapters;
};

NTSTATUS NTAPI FakeTokenThread(const FakeThreadArgs *pArgs)
{
    if (s_kernel.hThreadRan && !s_kernel.cThreadAdapters)
    {
        s_kernel.cThreadAdapters = pArgs->cAdapters;
        if (pArgs->cAdapters)
            memcpy(s_kernel.rgbThreadAdapter, pArgs->pAdapters, sizeof(s_kernel.rgbThreadAdapter));
        SetEvent(s_kernel.hThreadRan);
    }
    WaitForSingleObject(pArgs->hStop, INFINITE);
    return 0;
}

NTSTATUS NTAPI FakeCreateConnection(HANDLE hEvent, UINT64 *phConnection)
{
    s_kernel.hConnectionEvent = hEvent;
    *phConnection = 0x40;
    return 0;
}

bool s_fManagerAliveAtDestroy;

NTSTATUS NTAPI FakeDestroyConnection(UINT64 hConnection)
{
    LogCall('X', hConnection);
    s_fManagerAliveAtDestroy = g_pPartitionManager != nullptr;
    return 0;
}

NTSTATUS NTAPI FakeBeginFrame(UINT64 hConnection, const void *pInfo, UINT64 *pFrameId)
{
    if (pInfo)
        memcpy(s_kernel.rgbInfo, pInfo, sizeof(s_kernel.rgbInfo));
    *pFrameId = hConnection == 0x40 && pInfo ? s_kernel.nextId++ : 0;
    LogCall('B', *pFrameId);
    return 0;
}

NTSTATUS NTAPI FakeGetConnectionBatch(UINT64 hConnection, const UINT64 *pFrameId, void **ppList)
{
    LogCall('G', hConnection == 0x40 ? *pFrameId : 0);
    *ppList = const_cast<void *>(s_kernel.pList);
    s_kernel.pList = nullptr;
    return 0;
}

NTSTATUS NTAPI FakeGetFrameLegacyTokens(const UINT64 *pFrameId, UINT *pcTokens, int *pfMore)
{
    LogCall('L', *pFrameId);
    *pfMore = 0;
    *pcTokens = 0;
    if (!s_kernel.fTokens)
        return 0;
    s_kernel.fTokens = false;
    BYTE *p = s_kernel.pView;
    UINT rgSysmem[10] = {6, 40, 0xBBBB, 0xBBBB, 0x1111, 0, 0x22, 0, 0x3333, 0};   // binding id, hlsurf, flags, cookie
    memcpy(p, rgSysmem, sizeof(rgSysmem));
    p += 40;
    // hLogicalSurface, hPhysicalSurface, ScrollRect (10,10,20,20), ScrollOffset, 1 dirty rect (1,2,3,4).
    UINT rgGdi[20] = {1, 80, 0xBBBB, 0xBBBB, 0x4444, 0, 0x5555, 0, 10, 10, 20, 20, 0, 5, 1, 1, 2, 3, 4, 0};
    memcpy(p, rgGdi, sizeof(rgGdi));
    p += 80;
    UINT rgFlip[6] = {2, 24, 0, 0, 9, 9};
    memcpy(p, rgFlip, sizeof(rgFlip));
    p += 24;
    // hLogicalSurface, hPhysicalSurface, EventId 0, 2 dirty rects claimed with room for one, (5,6,7,8).
    UINT rgBlt[16] = {3, 64, 0xBBBB, 0xBBBB, 0x6666, 0, 0x7777, 0, 0, 0, 2, 5, 6, 7, 8, 0};
    memcpy(p, rgBlt, sizeof(rgBlt));
    p += 64;
    // A Vista blt token: one ULONGLONG, the update 0x8888 of the window 0x99.
    UINT rgVistaBlt[6] = {4, 24, 0xBBBB, 0xBBBB, 0x8888, 0x99};
    memcpy(p, rgVistaBlt, sizeof(rgVistaBlt));
    p += 24;
    // A screen capture fence: the key 0xD0000CCCC.
    UINT rgFence[6] = {5, 24, 0xBBBB, 0xBBBB, 0xCCCC, 0xD};
    memcpy(p, rgFence, sizeof(rgFence));
    *pcTokens = 6;
    return 0;
}

NTSTATUS NTAPI FakeGetFrameSurfaceUpdates(const UINT64 *pFrameId, UINT *pcUpdates, int *pfMore)
{
    LogCall('S', *pFrameId);
    *pcUpdates = 0;
    *pfMore = 0;
    return 0;
}

NTSTATUS NTAPI FakeConfirmFrame(UINT64 hConnection, const UINT64 *pFrameId)
{
    LogCall('C', hConnection == 0x40 ? *pFrameId : 0);
    return 0;
}

NTSTATUS NTAPI FakeRetireFrame(UINT64 hConnection, const UINT64 *pFrameId, const DXGI_FRAME_STATISTICS *pStats)
{
    LogCall('R', hConnection == 0x40 ? *pFrameId : 0);
    s_kernel.stats = *pStats;
    return 0;
}

NTSTATUS NTAPI FakeDiscardFrame(UINT64 hConnection, const UINT64 *pFrameId)
{
    LogCall('D', hConnection == 0x40 ? *pFrameId : 0);
    return 0;
}

// The fakes bound into the 10240 bindings (or another build's), and a clean kernel frame and token adapter. Both are
// reset at the end.
struct KernelScope
{
    Os10240Scope os;
    explicit KernelScope(DWORD build = Platform::c_build10240)
    {
        Platform::SetOsBuildForTests(build);
        KernelFrame::ResetForTests();       // an earlier test on this backend found no bindings and left it off
        Tokens10240::ResetForTests();
        memset(&s_kernel, 0, sizeof(s_kernel));
        s_kernel.nextId = 7;
        s_kernel.hSection = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, 4096, nullptr);
        s_kernel.pView = static_cast<BYTE *>(MapViewOfFile(s_kernel.hSection, FILE_MAP_WRITE, 0, 0, 4096));
        s_kernel.hReady = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        CHECK(s_kernel.pView != nullptr);
        const struct
        {
            const char *pszName;
            void *pfn;
        } rgFakes[] = {
            {"NtTokenManagerOpenSectionAndEvents", (void *)&FakeOpenSectionAndEvents},
            {"NtTokenManagerThread", (void *)&FakeTokenThread},
            {"NtDCompositionCreateConnection", (void *)&FakeCreateConnection},
            {"NtDCompositionDestroyConnection", (void *)&FakeDestroyConnection},
            {"NtDCompositionGetConnectionBatch", (void *)&FakeGetConnectionBatch},
            {"NtDCompositionBeginFrame", (void *)&FakeBeginFrame},
            {"NtDCompositionGetFrameSurfaceUpdates", (void *)&FakeGetFrameSurfaceUpdates},
            {"NtDCompositionGetFrameLegacyTokens", (void *)&FakeGetFrameLegacyTokens},
            {"NtDCompositionConfirmFrame", (void *)&FakeConfirmFrame},
            {"NtDCompositionRetireFrame", (void *)&FakeRetireFrame},
            {"NtDCompositionDiscardFrame", (void *)&FakeDiscardFrame},
        };
        for (const auto &fake : rgFakes)
        {
            void **ppSlot = Platform::SlotForTests(fake.pszName);
            CHECK(ppSlot != nullptr);
            if (ppSlot)
                *ppSlot = fake.pfn;
        }
    }
    ~KernelScope()
    {
        KernelFrame::ResetForTests();
        Tokens10240::ResetForTests();
        UnmapViewOfFile(s_kernel.pView);
        CloseHandle(s_kernel.hSection);
        CloseHandle(s_kernel.hReady);
    }
};

bool IsHandleOpen(HANDLE h)
{
    DWORD dwFlags = 0;
    return GetHandleInformation(h, &dwFlags) != FALSE;
}

bool LogIs(const char *psz)
{
    if (strcmp(s_kernel.szLog, psz) == 0)
        return true;
    printf("  frame calls: \"%s\", expected \"%s\"\n", s_kernel.szLog, psz);
    return false;
}
}

// One frame holds six tokens in 10240's form (16-byte header): a GDI_SYSMEM one (40 bytes), a REDIRECTED_GDI one, a
// flip one, a REDIRECTED_BLT one, a REDIRECTED_VISTABLT one and a SCREENCAPTUREFENCE one. gdi32 #1011 returns the first
// in Windows 7's 32-byte form, D3DKMTGetPresentHistory the others with an 8-byte header, and the flip token is
// dropped. The tokens are those of the frames begun so far: reading them begins none.
TEST(Platform_10240_TokenAdapter)
{
    KernelScope scope;

    // The partition manager's wake-up: the "tokens ready" event, a new handle each time.
    HANDLE hEvent = nullptr;
    CHECK_EQ(D3DKMTGetPresentQueueEvent(0, &hEvent), 0);
    CHECK(hEvent != nullptr && hEvent != s_kernel.hReady);
    SetEvent(s_kernel.hReady);
    CHECK_EQ(WaitForSingleObject(hEvent, 0), (DWORD)WAIT_OBJECT_0);
    CloseHandle(hEvent);

    s_kernel.fTokens = true;
    KernelFrame::Timing timing = {};
    KernelFrame::Begin(nullptr, timing, nullptr);    // no frame record: the frame ends at once
    CHECK(LogIs("B7 G7 L7 S7 C7 D7"));

    BYTE rgb[2048] = {};
    UINT cTokens = 99;
    CHECK(DwmGetNotificationTokens(sizeof(rgb), &cTokens, rgb));
    CHECK_EQ(cTokens, 1u);
    UINT rgExpected[8] = {6, 32, 0x1111, 0, 0x22, 0, 0x3333, 0};
    CHECK(memcmp(rgb, rgExpected, sizeof(rgExpected)) == 0);

    D3DKMT_GETPRESENTHISTORY history = {};
    history.ProvidedSize = sizeof(rgb);
    history.pTokens = reinterpret_cast<D3DKMT_PRESENTHISTORYTOKEN *>(rgb);
    CHECK_EQ(D3DKMTGetPresentHistory(&history), 0);
    CHECK_EQ(history.NumTokens, 4u);
    CHECK_EQ(history.WrittenSize, 64u + 56u + 16u + 16u);
    // Windows 7's form: no scroll fields; the scrolled rectangle is a second dirty rectangle.
    UINT rgGdi[15] = {1, 64, 0x4444, 0, 0x5555, 0, 2, 1, 2, 3, 4, 10, 10, 20, 20};
    CHECK(memcmp(rgb, rgGdi, sizeof(rgGdi)) == 0);
    // The blt token's union as it came, with the rectangles it holds.
    UINT rgBlt[14] = {3, 56, 0x6666, 0, 0x7777, 0, 0, 0, 1, 5, 6, 7, 8, 0};
    CHECK(memcmp(rgb + 64, rgBlt, sizeof(rgBlt)) == 0);
    // The Vista blt token's ULONGLONG at +8, as Windows 7's CPresentHistory reads a window token.
    UINT rgVistaBlt[4] = {4, 16, 0x8888, 0x99};
    CHECK(memcmp(rgb + 64 + 56, rgVistaBlt, sizeof(rgVistaBlt)) == 0);
    // The fence's key at +8, where Windows 7's CSurfaceManager matches it with the waiting capture's.
    UINT rgFence[4] = {5, 16, 0xCCCC, 0xD};
    CHECK(memcmp(rgb + 64 + 56 + 16, rgFence, sizeof(rgFence)) == 0);

    // Nothing pending, and no frame is begun for it.
    cTokens = 99;
    CHECK(DwmGetNotificationTokens(sizeof(rgb), &cTokens, rgb));
    CHECK_EQ(cTokens, 0u);
    CHECK(LogIs("B7 G7 L7 S7 C7 D7"));
}

// The engine's end (ReleasePartitionManager) stops the floor: the connection is destroyed and its event closed, and the
// next frame opens a new one, as 10240's dwmcore does with each engine. Stopping a floor that does not run calls nothing.
TEST(Platform_10240_KernelFrameStopAndRestart)
{
    KernelScope scope;
    KernelFrame::Timing timing = {};
    HANDLE hFirst = KernelFrame::ConnectionEvent();
    CHECK(hFirst != nullptr);
    KernelFrame::Begin(nullptr, timing, nullptr);
    KernelFrame::Stop();
    CHECK(LogIs("B7 G7 L7 S7 C7 D7 X64"));
    CHECK(!IsHandleOpen(hFirst));
    KernelFrame::Stop();
    CHECK(LogIs("B7 G7 L7 S7 C7 D7 X64"));

    KernelFrame::Begin(nullptr, timing, nullptr);
    CHECK(LogIs("B7 G7 L7 S7 C7 D7 X64 B8 G8 L8 S8 C8 D8"));
    HANDLE hSecond = KernelFrame::ConnectionEvent();
    CHECK(hSecond != nullptr && hSecond == s_kernel.hConnectionEvent);
}

// The engine's release stops the floor while the partition manager still exists: the decoder may hold the desktop
// composition's last reference, and that composition's destructor reaches the manager (on the VM, stopping after the
// delete crashed in CPartitionManager::RetrievePendingBatches).
TEST(Platform_10240_KernelFrameStopsBeforeTheManagerGoes)
{
    KernelScope scope;
    if (!g_csCompositionEngine.IsInitialized())
        g_csCompositionEngine.Init();
    CHECK(g_pPartitionManager == nullptr);
    CHECK_EQ(MilCompositionEngine_InitializePartitionManager(0, nullptr, MilScheduleType::Thread), S_OK);
    CHECK(KernelFrame::ConnectionEvent() != nullptr);
    s_fManagerAliveAtDestroy = false;
    CHECK_EQ(MilCompositionEngine_DeinitializePartitionManager(), S_OK);
    CHECK(g_pPartitionManager == nullptr);
    CHECK(LogIs("X64"));
    CHECK(s_fManagerAliveAtDestroy);
}

// The frame cycle keyed by the scheduler's frame records: confirmed when presented, retired with the statistics, or
// discarded (after ConfirmFrame) when it has nothing to present. RetireFrame releases older frames in the kernel.
TEST(Platform_10240_KernelFrameCycle)
{
    KernelScope scope;
    int rgFrames[4];        // stand-ins for CFrameInfo records
    KernelFrame::Timing timing = {1000, 1100, 60, 1};

    // The connection's event is the one the kernel was given, for the partition manager's wait.
    HANDLE hConnectionEvent = KernelFrame::ConnectionEvent();
    CHECK(hConnectionEvent != nullptr && hConnectionEvent == s_kernel.hConnectionEvent);
    CHECK(KernelFrame::TokensReadyEvent() != nullptr);

    KernelFrame::Begin(&rgFrames[0], timing, nullptr);
    KernelFrame::Confirm(&rgFrames[0]);         // presented
    KernelFrame::Begin(&rgFrames[1], timing, nullptr);
    KernelFrame::Discard(&rgFrames[1]);         // nothing to present
    KernelFrame::Begin(&rgFrames[2], timing, nullptr);
    KernelFrame::Confirm(&rgFrames[2]);
    KernelFrame::Confirm(&rgFrames[2]);         // once only
    DXGI_FRAME_STATISTICS stats = {};
    stats.PresentCount = 3;
    stats.PresentRefreshCount = 581424;
    stats.SyncRefreshCount = 581424;
    stats.SyncQPCTime.QuadPart = 33168188720;
    KernelFrame::Retire(&rgFrames[2], stats);   // the kernel releases frame 7 too
    CHECK(LogIs("B7 G7 L7 S7 C7 B8 G8 L8 S8 C8 D8 B9 G9 L9 S9 C9 R9"));
    CHECK(memcmp(&s_kernel.stats, &stats, sizeof(stats)) == 0);

    // Frame 7 is gone: retiring or discarding it again calls nothing.
    s_kernel.szLog[0] = 0;
    KernelFrame::Retire(&rgFrames[0], stats);
    KernelFrame::Discard(&rgFrames[0]);
    CHECK(LogIs(""));

    // A record reused before its frame ended ends that frame first; one retired unconfirmed is confirmed first.
    KernelFrame::Begin(&rgFrames[3], timing, nullptr);
    KernelFrame::Begin(&rgFrames[3], timing, nullptr);
    KernelFrame::Retire(&rgFrames[3], stats);
    CHECK(LogIs("B10 G10 L10 S10 C10 D10 B11 G11 L11 S11 C11 R11"));
}

// More frames than the table holds: the oldest is discarded to make room.
TEST(Platform_10240_KernelFrameOldestMakesRoom)
{
    KernelScope scope;
    int rgFrames[5];
    KernelFrame::Timing timing = {};
    for (int &frame : rgFrames)
        KernelFrame::Begin(&frame, timing, nullptr);
    CHECK(strstr(s_kernel.szLog, "C7 D7 B11") != nullptr);
    s_kernel.szLog[0] = 0;
    KernelFrame::Discard(&rgFrames[0]);         // already ended
    KernelFrame::Discard(&rgFrames[4]);
    CHECK(LogIs("C11 D11"));
}

// The header list (DComp10240.inl): a channel opened and closed, an application batch whose items are walked, its
// PARTITION_SYNCHRONIZEs answered (at once, or when the frame is confirmed), a malformed item ending the batch.
TEST(Platform_10240_KernelFrameBatches)
{
    KernelScope scope;
    HANDLE hNow = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    HANDLE hLater = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    HANDLE hAfterMalformed = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    HANDLE hNowCopy = nullptr, hLaterCopy = nullptr;
    HANDLE hProcess = GetCurrentProcess();
    DuplicateHandle(hProcess, hNow, hProcess, &hNowCopy, 0, FALSE, DUPLICATE_SAME_ACCESS);
    DuplicateHandle(hProcess, hLater, hProcess, &hLaterCopy, 0, FALSE, DUPLICATE_SAME_ACCESS);

    // The handles of this process that dropped commands carry at +12: a shared section (0xFB, 24 bytes), a composition
    // surface (0x90, 24) and an input sink (0xA5, 20); a 0xFB of another size is not read.
    HANDLE rgOwned[3], hWrongSize = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    for (HANDLE &h : rgOwned)
        h = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    const UINT rgOwnedItems[3][2] = {{24, 0xFB}, {24, 0x90}, {20, 0xA5}};

    // Items: a 12-byte command (opcode 0x34), two PARTITION_SYNCHRONIZEs {20, 0x11, event, flag}, the handle carriers,
    // then a malformed item and a PARTITION_SYNCHRONIZE after it.
    BYTE rgbBatch[12 + 20 + 20 + 24 + 24 + 20 + 28 + 8 + 20] = {};
    UINT rgCommand[3] = {12, 0x34, 5};
    memcpy(rgbBatch, rgCommand, sizeof(rgCommand));
    BYTE *p = rgbBatch + 12;
    HANDLE rgh[2] = {hNow, hLater};
    for (UINT i = 0; i < 2; ++i, p += 20)
    {
        UINT rgHead[2] = {20, 0x11};
        memcpy(p, rgHead, sizeof(rgHead));
        memcpy(p + 8, &rgh[i], sizeof(HANDLE));
        memcpy(p + 16, &i, sizeof(i));          // flag: 0, then 1
    }
    for (UINT i = 0; i < 3; ++i)
    {
        memcpy(p, rgOwnedItems[i], sizeof(rgOwnedItems[i]));
        memcpy(p + 12, &rgOwned[i], sizeof(HANDLE));
        p += rgOwnedItems[i][0];
    }
    UINT rgWrongSize[2] = {28, 0xFB};
    memcpy(p, rgWrongSize, sizeof(rgWrongSize));
    memcpy(p + 12, &hWrongSize, sizeof(HANDLE));
    p += 28;
    UINT rgBad[2] = {6, 0x11};                  // not a multiple of 4: the batch ends here
    memcpy(p, rgBad, sizeof(rgBad));
    p += 8;
    UINT rgHead[2] = {20, 0x11};
    memcpy(p, rgHead, sizeof(rgHead));
    memcpy(p + 8, &hAfterMalformed, sizeof(HANDLE));

    // UCE_RDP_HEADERs: channel 3 opened, its batch, channel 3 closed.
    struct Header
    {
        UINT type, size;
        const void *pNext;
        UINT channel, reserved;
        const void *pData;
        UINT cbData, reserved2;
    } rgHeaders[3] = {};
    static_assert(sizeof(Header) == 40, "UCE_RDP_HEADER");
    rgHeaders[0] = {5, 40, &rgHeaders[1], 3, 0, nullptr, 0, 0};
    rgHeaders[1] = {7, 40, &rgHeaders[2], 3, 0, rgbBatch, (UINT)sizeof(rgbBatch), 0};
    rgHeaders[2] = {6, 40, nullptr, 3, 0, nullptr, 0, 0};
    s_kernel.pList = rgHeaders;

    int frame;
    KernelFrame::Timing timing = {};
    KernelFrame::Begin(&frame, timing, nullptr);
    CHECK(!IsHandleOpen(hNow));                 // set and closed at once
    CHECK_EQ(WaitForSingleObject(hNowCopy, 0), (DWORD)WAIT_OBJECT_0);
    CHECK(IsHandleOpen(hLater));                // waits for the frame
    CHECK_EQ(WaitForSingleObject(hLaterCopy, 0), (DWORD)WAIT_TIMEOUT);
    CHECK(IsHandleOpen(hAfterMalformed));       // never read
    for (HANDLE h : rgOwned)
        CHECK(!IsHandleOpen(h));
    CHECK(IsHandleOpen(hWrongSize));
    CloseHandle(hWrongSize);
    KernelFrame::Confirm(&frame);
    CHECK(!IsHandleOpen(hLater));
    CHECK_EQ(WaitForSingleObject(hLaterCopy, 0), (DWORD)WAIT_OBJECT_0);

    CloseHandle(hNowCopy);
    CloseHandle(hLaterCopy);
    CloseHandle(hAfterMalformed);
}

// PORT10: OpenDWM's ordered batches (CCrossThreadComposition::EnqueueBatch). SubmitOrder puts a sequence number on our
// DWM channel once the frame runs, and the frame's list calls back at each DWM batch that carries one, in the list's
// order (the value is the header's data field); a target's reference (0) does not.
namespace
{
UINT64 s_rgOrdered[4];
UINT s_cOrdered;
UINT64 s_rgSubmitted[4];
UINT s_cSubmitted;

LONG NTAPI FakeCreateOrderChannel(UINT *pChannel)
{
    *pChannel = 9;
    return 0;
}

LONG NTAPI FakeSubmitOrder(UINT dwmChannel, UINT64 batch)
{
    CHECK_EQ(dwmChannel, 9u);
    if (s_cSubmitted < 4)
        s_rgSubmitted[s_cSubmitted++] = batch;
    return 0;
}

void RecordOrdered(CComposition *, UINT64 sequence)
{
    if (s_cOrdered < 4)
        s_rgOrdered[s_cOrdered++] = sequence;
}
}

TEST(Platform_10240_OrderedBatches)
{
    KernelScope scope;
    void **ppCreate = Platform::SlotForTests("ZwDCompositionCreateDwmChannel");
    void **ppSubmit = Platform::SlotForTests("ZwDCompositionSubmitDWMBatch");
    CHECK(ppCreate && ppSubmit);
    if (!ppCreate || !ppSubmit)
        return;
    void *pSavedCreate = *ppCreate;
    void *pSavedSubmit = *ppSubmit;
    *ppCreate = (void *)&FakeCreateOrderChannel;
    *ppSubmit = (void *)&FakeSubmitOrder;
    DCompTargets::Reset();
    s_cOrdered = 0;
    s_cSubmitted = 0;

    CHECK(!KernelFrame::SubmitOrder(3));            // the frame does not run yet
    KernelFrame::Timing timing = {};
    KernelFrame::Begin(nullptr, timing, nullptr);   // starts it; this frame ends at once
    CHECK(KernelFrame::SubmitOrder(3));
    CHECK(KernelFrame::SubmitOrder(5));
    CHECK(!KernelFrame::SubmitOrder(0));
    CHECK_EQ(s_cSubmitted, 2u);
    CHECK_EQ(s_rgSubmitted[0], 3ull);
    CHECK_EQ(s_rgSubmitted[1], 5ull);

    struct Header
    {
        UINT type, size;
        const void *pNext;
        UINT channel, reserved;
        const void *pData;
        UINT cbData, reserved2;
    } rgHeaders[3] = {};
    static_assert(sizeof(Header) == 40, "UCE_RDP_HEADER");
    rgHeaders[0] = {8, 40, &rgHeaders[1], 9, 0, reinterpret_cast<const void *>(5), 0, 0};
    rgHeaders[1] = {8, 40, &rgHeaders[2], 9, 0, nullptr, 0, 0};       // a target's reference
    rgHeaders[2] = {8, 40, nullptr, 9, 0, reinterpret_cast<const void *>(3), 0, 0};
    {
        TestServer::Server server;
        if (server.fReady)
        {
            s_kernel.pList = rgHeaders;
            int frame;
            KernelFrame::Begin(&frame, timing, server.pComposition, &RecordOrdered);
            KernelFrame::Discard(&frame);
            CHECK_EQ(s_cOrdered, 2u);
            CHECK_EQ(s_rgOrdered[0], 5ull);
            CHECK_EQ(s_rgOrdered[1], 3ull);
        }
    }

    DCompTargets::Reset();
    *ppCreate = pSavedCreate;
    *ppSubmit = pSavedSubmit;
}

// Windows 7: the kernel frame never runs, and the scheduler's calls do nothing.
TEST(Platform_Win7_KernelFrameIsInert)
{
    Platform::SetOsBuildForTests(Platform::c_buildWin7Sp1);
    KernelFrame::ResetForTests();
    int frame;
    KernelFrame::Timing timing = {};
    KernelFrame::Begin(&frame, timing, nullptr);
    KernelFrame::Confirm(&frame);
    DXGI_FRAME_STATISTICS stats = {};
    KernelFrame::Retire(&frame, stats);
    KernelFrame::Discard(&frame);
    CHECK(!KernelFrame::Start());
    CHECK(KernelFrame::ConnectionEvent() == nullptr);
    CHECK(KernelFrame::TokensReadyEvent() == nullptr);
    KernelFrame::ResetForTests();
    BindPlatformFakes();
}

// 19041-19045 bind the frame and surface system calls by name from win32u.dll (Bindings.inl, the _ALSO lines); 10240's
// lines are dcomp.dll ordinals, which bind on 10240 itself only, and Windows 7 has neither.
TEST(Platform_19041_FrameCallsAreWin32uNames)
{
    HMODULE hWin32u = LoadLibraryW(L"win32u.dll");
    FARPROC pfnWin32u = hWin32u ? GetProcAddress(hWin32u, "NtDCompositionBeginFrame") : nullptr;
    FARPROC pfnValidate = hWin32u ? GetProcAddress(hWin32u, "NtValidateCompositionSurfaceHandle") : nullptr;
    FARPROC pfnBinding = hWin32u ? GetProcAddress(hWin32u, "NtQueryCompositionSurfaceBinding") : nullptr;
    FARPROC pfnHandles = hWin32u ? GetProcAddress(hWin32u, "NtOpenCompositionSurfaceSwapChainHandleInfo") : nullptr;
    FARPROC pfnRealization = hWin32u ? GetProcAddress(hWin32u, "NtQueryCompositionSurfaceRenderingRealization") : nullptr;
    Platform::SetOsBuildForTests(Platform::c_build19041);
    CHECK(Platform::IsBindingForBuild(Platform::Bind_DCompositionBeginFrame));
    CHECK(Platform::Resolve(Platform::Bind_DCompositionBeginFrame) == pfnWin32u);
    CHECK(Platform::Resolve(Platform::Bind_ValidateCompositionSurfaceHandle) == pfnValidate);
    CHECK(Platform::Resolve(Platform::Bind_QueryCompositionSurfaceBinding) == pfnBinding);
    CHECK(Platform::Resolve(Platform::Bind_OpenCompositionSurfaceSwapChainHandleInfo) == pfnHandles);
    CHECK(Platform::Resolve(Platform::Bind_QueryCompositionSurfaceRenderingRealization) == pfnRealization);
    Platform::SetOsBuildForTests(Platform::c_build10240);
    CHECK(Platform::IsBindingForBuild(Platform::Bind_DCompositionBeginFrame));
    if (Platform::GetRealOsBuild() != Platform::c_build10240)
        CHECK(Platform::Resolve(Platform::Bind_DCompositionBeginFrame) == nullptr);
    Platform::SetOsBuildForTests(Platform::c_buildWin7Sp1);
    CHECK(!Platform::IsBindingForBuild(Platform::Bind_DCompositionBeginFrame));
    CHECK(Platform::Resolve(Platform::Bind_DCompositionBeginFrame) == nullptr);
    BindPlatformFakes();
}

// 19041's frame structures (docs/win10-19041-plan.md §7 Q2): BeginFrame gets the 48-byte frame info, with the
// capabilities a 10.1 device has at +28..+43, and the token thread each adapter as a 24-byte {LUID, no render fence, 0}.
// The frame cycle is 10240's. 10240 reads the info's first 40 bytes, the same values.
TEST(Platform_19041_KernelFrame)
{
    KernelScope scope(Platform::c_build19041);
    s_kernel.hThreadRan = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    CHECK(KernelFrame::Start());
    int frame;
    KernelFrame::Timing timing = {1000, 1100, 60, 1};
    KernelFrame::Begin(&frame, timing, nullptr);
    KernelFrame::Confirm(&frame);
    DXGI_FRAME_STATISTICS stats = {};
    KernelFrame::Retire(&frame, stats);
    CHECK(LogIs("B7 G7 L7 S7 C7 R7"));
    UINT64 rgqpc[2];
    memcpy(rgqpc, s_kernel.rgbInfo, sizeof(rgqpc));
    CHECK(rgqpc[0] == 1000 && rgqpc[1] == 1100);
    UINT rgInfo[8];
    memcpy(rgInfo, s_kernel.rgbInfo + 16, sizeof(rgInfo));
    UINT rgExpected[8] = {0, 60, 1, 0x9100, 0xA100, 0, 1, 0};
    CHECK(memcmp(rgInfo, rgExpected, sizeof(rgExpected)) == 0);

    CHECK_EQ(WaitForSingleObject(s_kernel.hThreadRan, 5000), (DWORD)WAIT_OBJECT_0);
    CHECK(s_kernel.cThreadAdapters >= 1u);
    // The first entry is the first display's adapter, one of DXGI's.
    bool fFound = false;
    IDXGIFactory *pFactory = nullptr;
    if (SUCCEEDED(CreateDXGIFactory(__uuidof(IDXGIFactory), reinterpret_cast<void **>(&pFactory))))
    {
        IDXGIAdapter *pAdapter = nullptr;
        for (UINT i = 0; !fFound && SUCCEEDED(pFactory->EnumAdapters(i, &pAdapter)); ++i)
        {
            DXGI_ADAPTER_DESC desc = {};
            fFound = SUCCEEDED(pAdapter->GetDesc(&desc)) &&
                     memcmp(s_kernel.rgbThreadAdapter, &desc.AdapterLuid, sizeof(LUID)) == 0;
            pAdapter->Release();
        }
        pFactory->Release();
    }
    CHECK(fFound);
    BYTE rgbZero[16] = {};
    CHECK(memcmp(s_kernel.rgbThreadAdapter + 8, rgbZero, sizeof(rgbZero)) == 0);
    KernelFrame::ResetForTests();
    CloseHandle(s_kernel.hThreadRan);
    s_kernel.hThreadRan = nullptr;
}

// Windows 7 has no Desktop Duplication: a display's output gets none (platform/Duplication.h).
// A window's surface is shown whole once bound only where the OS's own dwmcore keeps no valid region (19041-19045,
// Tokens10240::SurfaceIsShownWhenNamed). Windows 7 and 10240 keep waiting for the surface's tokens.
TEST(Platform_19041_SurfaceIsShownWhenNamed)
{
    const DWORD rgTokens[] = {Platform::c_buildWin7Rtm, Platform::c_buildWin7Sp1, Platform::c_build10240,
                              Platform::c_build19041 - 1};
    for (UINT i = 0; i < ARRAYSIZE(rgTokens); ++i)
    {
        Platform::SetOsBuildForTests(rgTokens[i]);
        CHECK(!Tokens10240::SurfaceIsShownWhenNamed());
    }
    const DWORD rgShown[] = {Platform::c_build19041, Platform::c_build19045};
    for (UINT i = 0; i < ARRAYSIZE(rgShown); ++i)
    {
        Platform::SetOsBuildForTests(rgShown[i]);
        CHECK(Tokens10240::SurfaceIsShownWhenNamed());
    }
    BindPlatformFakes();
}

TEST(Platform_Win7_NoDesktopDuplication)
{
    Platform::SetOsBuildForTests(Platform::c_buildWin7Sp1);
    IDXGIFactory *pFactory = nullptr;
    IDXGIAdapter *pAdapter = nullptr;
    IDXGIOutput *pOutput = nullptr;
    if (SUCCEEDED(CreateDXGIFactory(__uuidof(IDXGIFactory), reinterpret_cast<void **>(&pFactory))) &&
        SUCCEEDED(pFactory->EnumAdapters(0, &pAdapter)) && SUCCEEDED(pAdapter->EnumOutputs(0, &pOutput)))
        CHECK(DesktopDuplication::Create(pOutput) == nullptr);
    else
        printf("    no display output: skipped\n");
    if (pOutput)
        pOutput->Release();
    if (pAdapter)
        pAdapter->Release();
    if (pFactory)
        pFactory->Release();
    BindPlatformFakes();
}

// Desktop Duplication is enabled from build 8102 (Windows 8 Developer Preview) and up.
TEST(Platform_8102_DesktopDuplicationBuildGate)
{
    static const GUID kIidOutputDwm = {0x6f66a9a0, 0xbece, 0x4ee8, {0xb1, 0x1b, 0x99, 0x0e, 0xb3, 0x8e, 0xd9, 0x76}};
    struct FakeOutput : IUnknown
    {
        LONG cRef = 1;
        UINT cQiDwm = 0;
        HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void **ppv) override
        {
            if (IsEqualGUID(riid, kIidOutputDwm))
            {
                ++cQiDwm;
                AddRef();
                *ppv = this;
                return S_OK;
            }
            *ppv = nullptr;
            return E_NOINTERFACE;
        }
        ULONG STDMETHODCALLTYPE AddRef() override { return static_cast<ULONG>(InterlockedIncrement(&cRef)); }
        ULONG STDMETHODCALLTYPE Release() override { return static_cast<ULONG>(InterlockedDecrement(&cRef)); }
    } fake;

    IDXGIOutput *pFake = reinterpret_cast<IDXGIOutput *>(&fake);
    const DWORD rgDisabled[] = {Platform::c_buildWin7Rtm, Platform::c_buildWin7Sp1, Platform::c_build8102 - 1};
    for (UINT i = 0; i < ARRAYSIZE(rgDisabled); ++i)
    {
        Platform::SetOsBuildForTests(rgDisabled[i]);
        CHECK(DesktopDuplication::Create(pFake) == nullptr);
    }
    CHECK_EQ(fake.cQiDwm, 0u);
    CHECK_EQ(fake.cRef, 1L);

    const DWORD rgEnabled[] = {Platform::c_build8102, Platform::c_build10240, Platform::c_build19041,
                               Platform::c_build19045};
    for (UINT i = 0; i < ARRAYSIZE(rgEnabled); ++i)
    {
        Platform::SetOsBuildForTests(rgEnabled[i]);
        DesktopDuplication *pDup = DesktopDuplication::Create(pFake);
        CHECK(pDup != nullptr);
        delete pDup;
        CHECK_EQ(fake.cRef, 1L);
    }
    CHECK_EQ(fake.cQiDwm, static_cast<UINT>(ARRAYSIZE(rgEnabled)));

    if (Platform::GetRealOsBuild() >= Platform::c_build8102)
    {
        IDXGIFactory *pFactory = nullptr;
        IDXGIAdapter *pAdapter = nullptr;
        IDXGIOutput *pOutput = nullptr;
        if (SUCCEEDED(CreateDXGIFactory(__uuidof(IDXGIFactory), reinterpret_cast<void **>(&pFactory))) &&
            SUCCEEDED(pFactory->EnumAdapters(0, &pAdapter)) && SUCCEEDED(pAdapter->EnumOutputs(0, &pOutput)))
        {
            Platform::SetOsBuildForTests(Platform::c_build8102 - 1);
            CHECK(DesktopDuplication::Create(pOutput) == nullptr);
            Platform::SetOsBuildForTests(Platform::c_build8102);
            DesktopDuplication *pDup = DesktopDuplication::Create(pOutput);
            CHECK(pDup != nullptr);
            delete pDup;
            Platform::SetOsBuildForTests(Platform::c_build19041);
            pDup = DesktopDuplication::Create(pOutput);
            CHECK(pDup != nullptr);
            delete pDup;
        }
        if (pOutput)
            pOutput->Release();
        if (pAdapter)
            pAdapter->Release();
        if (pFactory)
            pFactory->Release();
    }
    BindPlatformFakes();
}

TEST(Platform_Win7_MissingBindingFailsWithProcNotFound)
{
    Platform::SetOsBuildForTests(Platform::c_buildWin7Sp1);
    *Platform::SlotForTests("SfmDxOpenSwapChain") = nullptr;
    UINT64 hSwapChain = 1, access = 0;
    UINT cMax = 0;
    SFMDX_SWAPCHAIN_DATA data = {};
    SetLastError(0);
    CHECK(!SfmDxOpenSwapChain(&hSwapChain, &cMax, &data, &access));
    CHECK_EQ(GetLastError(), (DWORD)ERROR_PROC_NOT_FOUND);
    BindPlatformFakes();
}
