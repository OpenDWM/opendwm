// Partitions, scheduling and timing. The partition manager's state machine with fake
// partitions, the worker threads (partition thread and vblank scheduler, paced by a fake vblank), a cross-thread
// connection composed by the vblank scheduler (batch order, round trips, sync flushes, the timing feedback, the
// composed event, a zombie partition and the shutdown), the MROW publication under concurrent readers, MMCSS and the
// present history's responses.

#include "Test.h"
#include "FakeWin7Imports.h"
#include "milcore.h"
#include "CPartitionManager.h"
#include "CPartitionVerticalBlankScheduler.h"
#include "CompositionEngine.h"
#include "CMrowReader.h"
#include "CMmcssTask.h"
#include "CComposition.h"
#include "CSameThreadComposition.h"
#include "CPresentHistory.h"
#include "CaptureBitsResponse.h"
#include "CSurfaceManager.h"
#include "CMilCommandBatch.h"
#include "CMilConnection.h"
#include "CMilChannel.h"
#include "CCrossThreadComposition.h"
#include "CMilCrossThreadTransport.h"
#include "CConnectionContext.h"
#include "CMilServerChannelTable.h"
#include "CWindowManager.h"
#include "IMilRedirectedGDISurfaceManager.h"
#include "Startup.h"
#include "Instrumentation.h"
#include "CRateInfo.h"
#include <string.h>

namespace
{
    void EnsureEngineLock()
    {
        if (!g_csCompositionEngine.IsInitialized())
            g_csCompositionEngine.Init();
    }

    // Polls until pred() or the timeout.
    template <typename Pred>
    bool WaitFor(Pred pred, DWORD ms = 5000)
    {
        for (DWORD i = 0; i < ms; i++)
        {
            if (pred())
                return true;
            Sleep(1);
        }
        return pred();
    }

    // A partition that records what the manager and the workers do with it. Its WaitForVBlank is a fake vblank
    // source: about 60 Hz, with the present statistics of an output that confirms every present at the next vblank.
    class FakePartition : public Partition
    {
    public:
        ULONG AddRef() override { return InterlockedIncrement(&m_cRef); }
        ULONG Release() override { return InterlockedDecrement(&m_cRef); }
        HRESULT Compose(bool *pfPresent, FRAME_TIME_INFO *pFrameTime) override
        {
            InterlockedIncrement(&m_cCompose);
            if (pFrameTime)
                m_fHadFrameTime = true;
            *pfPresent = m_fPresentAfterCompose;
            return m_hrCompose;
        }
        HRESULT WaitForVBlank() override
        {
            if (!m_fFakeVBlank)
                return MILERR_NO_HARDWARE_DEVICE;
            Sleep(16);
            m_cVBlanks++;
            LARGE_INTEGER qpc;
            QueryPerformanceCounter(&qpc);
            m_qpcVBlank = qpc.QuadPart;
            return S_OK;
        }
        bool ForceNewDisplayState() override { return false; }
        HRESULT CheckDeviceState() override { return S_OK; }
        HRESULT Present(CPartitionManager *pManager, FRAME_TIME_INFO *pFrameTime) override
        {
            UNREFERENCED_PARAMETER(pManager);
            UNREFERENCED_PARAMETER(pFrameTime);
            InterlockedIncrement(&m_cPresent);
            return m_hrPresent;
        }
        void FlushChannels(bool fAll) override
        {
            UNREFERENCED_PARAMETER(fAll);
            InterlockedIncrement(&m_cFlush);
        }
        HRESULT GetDesktopPresentStatistics(UINT *pcDisplays, DXGI_FRAME_STATISTICS *pStats) override
        {
            if (!m_fFakeVBlank)
            {
                *pcDisplays = 0;
                return MILERR_NO_HARDWARE_DEVICE;
            }
            *pcDisplays = 1;
            pStats[0].PresentCount = (UINT)m_cPresent;
            pStats[0].PresentRefreshCount = m_cVBlanks;
            pStats[0].SyncRefreshCount = m_cVBlanks;
            pStats[0].SyncQPCTime.QuadPart = m_qpcVBlank;
            pStats[0].SyncGPUTime.QuadPart = 0;
            return S_OK;
        }
        HRESULT GetDesktopLastPresentCount(UINT *pcDisplays, UINT *pPresentCounts) override
        {
            *pcDisplays = 1;
            pPresentCounts[0] = (UINT)m_cPresent;
            return S_OK;
        }
        HRESULT GetDesktopNumberOfDisplays(UINT *pcDisplays) override
        {
            *pcDisplays = 1;
            return S_OK;
        }
        void GetDesktopStats(DIAG_MEM_STATS **ppStats) override { *ppStats = &m_memoryStats; }
        void UsePresentHistory(bool fUse) override { UNREFERENCED_PARAMETER(fUse); }
        HRESULT NotifyPartitionIsZombie() override
        {
            InterlockedIncrement(&m_cZombieNotified);
            return m_hrNotifyZombie;
        }
        void EnqueueBatch(CMilCommandBatch *pBatch) override
        {
            m_pLastBatch = pBatch;
            m_cEnqueued++;
        }
        int GetCompositionDeviceState() override { return 0; }
        HRESULT ProcessPostPresent() override { return S_OK; }
        void Reset() override { m_cReset++; }
        void ActivatePendingBatches() override { m_cActivated++; }
        void ProcessPostCompose(LIST_ENTRY *pUnusedTokens) override { UNREFERENCED_PARAMETER(pUnusedTokens); }

        volatile LONG m_cRef = 1;
        volatile LONG m_cCompose = 0;
        volatile LONG m_cPresent = 0;
        volatile LONG m_cFlush = 0;
        volatile LONG m_cZombieNotified = 0;
        UINT m_cEnqueued = 0;
        UINT m_cActivated = 0;
        UINT m_cReset = 0;
        UINT m_cVBlanks = 0;
        LONGLONG m_qpcVBlank = 0;
        CMilCommandBatch *m_pLastBatch = nullptr;
        HRESULT m_hrCompose = S_OK;
        HRESULT m_hrPresent = S_OK;
        HRESULT m_hrNotifyZombie = S_OK;
        bool m_fPresentAfterCompose = false;
        bool m_fHadFrameTime = false;
        bool m_fFakeVBlank = false;
        DIAG_MEM_STATS m_memoryStats = {};
    };

    // A manager with its wait objects but no worker: the test thread takes the work.
    CPartitionManager *CreateIdleManager(MilScheduleType::Enum type)
    {
        CPartitionManager *pManager = HeapNew<CPartitionManager>();
        CHECK(pManager != nullptr);
        CHECK_EQ(pManager->m_lock.Init(), S_OK);
        CHECK_EQ(pManager->UpdateSchedulerType(type), S_OK);
        return pManager;
    }

    CMilCommandBatch *NewBatch(MilBatchKind::Enum kind)
    {
        CMilCommandBatch *pBatch = nullptr;
        CHECK_EQ(AllocBatch(0, &pBatch), S_OK);
        if (pBatch)
            pBatch->m_kind = kind;
        return pBatch;
    }

    DWORD WINAPI ScheduleRenderLater(void *pv)
    {
        Sleep(30);
        void **rgpv = static_cast<void **>(pv);
        static_cast<CPartitionManager *>(rgpv[0])->ScheduleRenderingPass(static_cast<Partition *>(rgpv[1]));
        return 0;
    }
}

// PORT10: the composition numbers its batches as they are queued, and the kernel's order processes them up to a number
// (ProcessBatchesThrough); the rest wait, ahead of the batches queued later. Notification batches show the order (each
// sets or clears the composition's flag). A channel's batch with a transition snapshot is ordered, another is not.
TEST(Scheduler_OrderedBatches)
{
    EnsureEngineLock();
    CPartitionManager *pSaved = g_pPartitionManager;
    CPartitionManager *pManager = CreateIdleManager(MilScheduleType::Thread);
    g_pPartitionManager = pManager;
    CWindowManager *pWindowManager = nullptr;
    CCrossThreadComposition *pComposition = nullptr;
    CHECK_EQ(CWindowManager::Create(nullptr, &pWindowManager), S_OK);
    CHECK_EQ(CCrossThreadComposition::Create(MilMarshalType::CrossThread, nullptr, pWindowManager, nullptr,
                                             &pComposition), S_OK);
    if (pComposition)
    {
        const MilBatchKind::Enum rgKinds[3] = {MilBatchKind::SurfaceNotificationOn,
                                               MilBatchKind::SurfaceNotificationOff,
                                               MilBatchKind::SurfaceNotificationOn};
        CMilCommandBatch *rgpBatches[3] = {};
        for (UINT i = 0; i < 3; ++i)
        {
            rgpBatches[i] = NewBatch(rgKinds[i]);
            CHECK(pManager->ScheduleBatchProcessing(pComposition, rgpBatches[i]));
            CHECK_EQ(rgpBatches[i]->m_sequence, (UINT64)(i + 1));
        }
        CCrossThreadComposition::ProcessBatchesThrough(pComposition, 2);
        CHECK(!pComposition->m_fSurfaceNotification);              // 1 and 2
        CHECK(pComposition->m_pPending == &rgpBatches[2]->m_link);
        CMilCommandBatch *pLater = NewBatch(MilBatchKind::SurfaceNotificationOff);
        CHECK(pManager->ScheduleBatchProcessing(pComposition, pLater));
        CHECK_EQ(pLater->m_sequence, 4ull);
        CCrossThreadComposition::ProcessBatchesThrough(pComposition, 2);   // a number already processed: nothing
        CHECK(!pComposition->m_fSurfaceNotification);
        CCrossThreadComposition::ProcessBatchesThrough(pComposition, 3);
        CHECK(pComposition->m_fSurfaceNotification);               // 3, then 4 waits behind it
        CHECK(pComposition->m_pPending == &pLater->m_link);
        CCrossThreadComposition::ProcessBatchesThrough(pComposition, 10);
        CHECK(!pComposition->m_fSurfaceNotification);
        CHECK(pComposition->m_pPending == nullptr);         // each processed batch was freed
    }
    pManager->Shutdown();
    if (pComposition)
        pComposition->Release();
    if (pWindowManager)
        pWindowManager->Release();
    delete pManager;
    g_pPartitionManager = pSaved;

    CMilChannel *pChannel = nullptr;
    CHECK_EQ(CMilChannel::Create(nullptr, 1, &pChannel), S_OK);
    if (pChannel)
    {
        UINT freeze[2] = {MilCmdCachedVisualImageFreeze, 2};
        CHECK_EQ(pChannel->SendCommand(freeze, sizeof(freeze)), S_OK);
        CHECK(pChannel->m_pRecorder && !pChannel->m_pRecorder->m_fOrdered);
        UINT snapshot[2] = {MilCmdCachedVisualImageSnapshot, 2};
        CHECK_EQ(pChannel->SendCommand(snapshot, sizeof(snapshot)), S_OK);
        CHECK(pChannel->m_pRecorder && pChannel->m_pRecorder->m_fOrdered);
        pChannel->Release();
    }
}

// GetWork's priorities and the partition flags and references through every scheduling call.
TEST(Scheduler_PartitionStateMachine)
{
    EnsureEngineLock();
    CPartitionManager *pSaved = g_pPartitionManager;
    CPartitionManager *pManager = CreateIdleManager(MilScheduleType::Thread);
    g_pPartitionManager = pManager;
    FakePartition a, b;
    Partition *pWork = nullptr;

    // Render work: busy while a worker has it, out of the list once done.
    pManager->ScheduleRenderingPass(&a);
    CHECK_EQ(a.m_state, PartitionState_RenderPending | PartitionState_InActiveList);
    CHECK_EQ(a.m_cRef, 2);
    CHECK_EQ(pManager->GetWork(&pWork), WorkType_Render);
    CHECK(pWork == &a);
    CHECK_EQ(a.m_state, PartitionState_Busy | PartitionState_InActiveList);
    pManager->SchedulePresentAndCompleteProcessing(&a);
    CHECK_EQ(a.m_state, PartitionState_PresentPending | PartitionState_InActiveList);
    CHECK_EQ(pManager->GetWork(&pWork), WorkType_Present);
    CHECK(pWork == &a);
    pManager->CompleteProcessing(&a);
    CHECK_EQ(a.m_state, 0u);
    CHECK_EQ(a.m_cRef, 1);

    // Batches: queued on the partition, and render work at once for the partition thread.
    CMilCommandBatch *pCommands = NewBatch(MilBatchKind::Commands);
    CHECK(pManager->ScheduleBatchProcessing(&a, pCommands));
    CHECK_EQ(a.m_cEnqueued, 1u);
    CHECK(a.m_pLastBatch == pCommands);
    CHECK_EQ(a.m_state, PartitionState_BatchPending | PartitionState_InActiveList);
    pManager->ScheduleCompositionPass(&b);
    CHECK_EQ(pManager->GetWork(&pWork), WorkType_Render);
    CHECK(pWork == &a);
    CHECK_EQ(a.m_state, PartitionState_Busy | PartitionState_InActiveList);
    pManager->RetrievePendingBatches(&a);
    CHECK_EQ(a.m_cActivated, 1u);
    pManager->CompleteProcessing(&a);

    // A composition pass waits for the event (here: another render request a bit later), then becomes render work.
    void *rgpv[2] = { pManager, &a };
    HANDLE hThread = CreateThread(nullptr, 0, ScheduleRenderLater, rgpv, 0, nullptr);
    CHECK_EQ(pManager->GetWork(&pWork), WorkType_Render);
    WaitForSingleObject(hThread, INFINITE);
    CloseHandle(hThread);
    CHECK(pWork == &b || pWork == &a);
    Partition *pOther = pWork == &b ? static_cast<Partition *>(&a) : &b;
    CHECK_EQ(pManager->GetWork(&pWork), WorkType_Render);
    CHECK(pWork == pOther);
    pManager->CompleteProcessing(&a);
    pManager->CompleteProcessing(&b);
    CHECK_EQ(a.m_state, 0u);
    CHECK_EQ(b.m_state, 0u);

    // Zombies: the failure is kept or mapped, the notification comes before any other work and repeats until it
    // works; command batches are refused, attach batches still go through.
    pManager->ScheduleRenderingPass(&b);
    CHECK_EQ(pManager->GetWork(&pWork), WorkType_Render);
    pManager->ZombifyPartitionAndCompleteProcessing(&b, E_FAIL);
    CHECK_EQ(b.m_hrStatus, UCEERR_RENDERTHREADFAILURE);
    CHECK_EQ(b.m_state, PartitionState_Zombie | PartitionState_ZombieNotify | PartitionState_InActiveList);
    pManager->ScheduleRenderingPass(&a);
    b.m_hrNotifyZombie = E_FAIL;
    CHECK_EQ(pManager->GetWork(&pWork), WorkType_Zombie);
    CHECK(pWork == &b);
    pManager->HandleZombiePartition(&b);
    CHECK_EQ(b.m_cZombieNotified, 1);
    CHECK_EQ(b.m_state, PartitionState_Zombie | PartitionState_ZombieNotify | PartitionState_InActiveList);
    b.m_hrNotifyZombie = S_OK;
    CHECK_EQ(pManager->GetWork(&pWork), WorkType_Zombie);
    pManager->HandleZombiePartition(&b);
    CHECK_EQ(b.m_state, PartitionState_Zombie);
    CHECK_EQ(b.m_cRef, 1);
    CHECK_EQ(pManager->GetWork(&pWork), WorkType_Render);
    CHECK(pWork == &a);
    pManager->CompleteProcessing(&a);
    CHECK(!pManager->ScheduleBatchProcessing(&b, pCommands));
    CMilCommandBatch *pAttach = NewBatch(MilBatchKind::AttachChannel);
    CHECK(pManager->ScheduleBatchProcessing(&b, pAttach));
    CHECK(b.m_pLastBatch == pAttach);

    pManager->ZombifyPartitionAndCompleteProcessing(&a, E_OUTOFMEMORY);
    CHECK_EQ(a.m_hrStatus, E_OUTOFMEMORY);
    pManager->ZombifyPartitionAndCompleteProcessing(&a, MILERR_QPC_TIME_WENT_BACKWARD);
    CHECK_EQ(a.m_hrStatus, MILERR_QPC_TIME_WENT_BACKWARD);

    // The stop flag ends GetWork.
    pManager->m_fStopping = true;
    CHECK_EQ(pManager->GetWork(&pWork), WorkType_None);
    CHECK(pWork == nullptr);
    pManager->m_fStopping = false;

    pManager->Shutdown();
    CHECK_EQ(a.m_cRef, 1);
    CHECK_EQ(b.m_cRef, 1);
    delete pManager;
    g_pPartitionManager = pSaved;
    FreeBatch(pCommands);
    FreeBatch(pAttach);
}

// The partition thread composes, presents and notifies a zombie; then the vblank scheduler takes over (paced by the
// fake vblank), presents frames, retires them (confirming through SfmDxSetSwapChainStats) and publishes the timing.
TEST(Scheduler_WorkerThreads)
{
    EnsureEngineLock();
    CHECK(g_pPartitionManager == nullptr);
    CHECK_EQ(MilCompositionEngine_InitializePartitionManager(0, nullptr, MilScheduleType::Thread), S_OK);
    if (!g_pPartitionManager)
        return;

    FakePartition f;
    f.m_fPresentAfterCompose = true;
    g_pPartitionManager->ScheduleRenderingPass(&f);
    CHECK(WaitFor([&] { return f.m_cFlush == 1 && f.m_state == 0; }));
    CHECK_EQ(f.m_cCompose, 1);
    CHECK_EQ(f.m_cPresent, 1);
    CHECK(!f.m_fHadFrameTime);
    CMrowReader<_DWM_TIMING_INFO_EX> *pReader = nullptr;
    CHECK_EQ(MilCompositionEngine_GetFeedbackReader(reinterpret_cast<void **>(&pReader)), UCEERR_FEEDBACK_UNSUPPORTED);

    f.m_hrCompose = E_FAIL;
    g_pPartitionManager->ScheduleRenderingPass(&f);
    CHECK(WaitFor([&] { return f.m_cZombieNotified == 1 && f.m_state == PartitionState_Zombie; }));
    CHECK_EQ(f.m_hrStatus, UCEERR_RENDERTHREADFAILURE);

    // The vblank scheduler (as dwm.exe switches to it).
    FakePartition v;
    v.m_fPresentAfterCompose = true;
    v.m_fFakeVBlank = true;
    LONG cConfirmed = g_fakeWin7Imports.cSetSwapChainStats;
    CHECK_EQ(MilCompositionEngine_UpdateSchedulerSettings(0, MilScheduleType::VerticalBlank), S_OK);
    CHECK_EQ(MilCompositionEngine_GetFeedbackReader(reinterpret_cast<void **>(&pReader)), S_OK);
    g_pPartitionManager->ScheduleCompositionPass(&v);
    CHECK(WaitFor([&] { return v.m_cPresent >= 3; }));
    CHECK(v.m_fHadFrameTime);
    CHECK(WaitFor([&] { return g_fakeWin7Imports.cSetSwapChainStats > cConfirmed; }));
    if (pReader)
    {
        const _DWM_TIMING_INFO_EX *pInfo = nullptr;
        CHECK_EQ(pReader->GetReadPointer(TRUE, &pInfo), S_OK);
        UINT64 cFrame = pInfo ? pInfo->info.cFrame : 0;
        UINT64 qpcCompose = pInfo ? pInfo->info.qpcCompose : 0;
        CHECK(pInfo && pInfo->info.cFrame >= 1);
        CHECK(pInfo && pInfo->info.rateRefresh.uiDenominator != 0);
        CHECK(pInfo && pInfo->info.qpcRefreshPeriod != 0);
        CHECK(pInfo && pInfo->info.cFrameSubmitted != 0);
        CHECK_EQ(pReader->ReleaseReadPointer(pInfo), S_OK);
        // Keep the partition busy so the scheduler keeps composing; the published frame moves on.
        CHECK(WaitFor([&] {
            g_pPartitionManager->ScheduleCompositionPass(&v);
            const _DWM_TIMING_INFO_EX *p = nullptr;
            bool fMoved = SUCCEEDED(pReader->GetReadPointer(TRUE, &p)) && p && p->info.cFrame > cFrame &&
                          p->info.qpcCompose > qpcCompose;
            if (p)
                pReader->ReleaseReadPointer(p);
            return fMoved;
        }));
        delete pReader;
    }

    CHECK_EQ(MilCompositionEngine_DeinitializePartitionManager(), S_OK);
    CHECK(g_pPartitionManager == nullptr);
    CHECK_EQ(f.m_cRef, 1);
    CHECK_EQ(v.m_cRef, 1);
}

namespace
{
    // The surface manager dwmredir gives the connection manager (CMilSurfaceManager, layer 10): no present history.
    class FakeSurfaceManager : public IMilRedirectedGDISurfaceManager
    {
    public:
        HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void **ppv) override
        {
            if (riid == IID_IUnknown || riid == IID_IMilRedirectedGDISurfaceManager)
            {
                *ppv = this;
                AddRef();
                return S_OK;
            }
            *ppv = nullptr;
            return E_NOINTERFACE;
        }
        ULONG STDMETHODCALLTYPE AddRef() override { return InterlockedIncrement(&m_cRef); }
        ULONG STDMETHODCALLTYPE Release() override { return InterlockedDecrement(&m_cRef); }
        HRESULT GetPresentHistory(UINT cbBuffer, BYTE *pBuffer, UINT *pcTokens) override
        {
            UNREFERENCED_PARAMETER(cbBuffer);
            UNREFERENCED_PARAMETER(pBuffer);
            *pcTokens = 0;
            return S_OK;
        }
        HRESULT ResetPresentHistory() override { return S_OK; }
        HRESULT UsePresentHistory(bool fUse) override
        {
            m_fUse = fUse;
            return S_OK;
        }
        HRESULT UsingPresentHistory(int *pfUsing) override
        {
            *pfUsing = m_fUse;
            return S_OK;
        }
        HRESULT GetRedirSurface(UINT64 hSurface, IMilRedirectedGDISurface **ppSurface) override
        {
            UNREFERENCED_PARAMETER(hSurface);
            *ppSurface = nullptr;
            return E_NOTIMPL;
        }

        volatile LONG m_cRef = 1;
        bool m_fUse = false;
    };

    CConnectionContext *ServerContextOf(HMIL_CONNECTION__ *pConnection)
    {
        CMilConnection *pMilConnection = reinterpret_cast<CMilConnection *>(pConnection);
        return static_cast<CMilCrossThreadTransport *>(pMilConnection->GetTransport())->GetConnectionContext();
    }

    // Waits for the next message of a class (others are skipped); false after the timeout.
    bool NextMessage(MIL_CHANNEL__ *pChannel, MilMessageClass::Enum type, MIL_MESSAGE *pMessage, DWORD ms = 5000)
    {
        for (DWORD i = 0; i < ms; i++)
        {
            int fRetrieved = 0;
            if (FAILED(MilComposition_PeekNextMessage(pChannel, pMessage, sizeof(*pMessage), &fRetrieved)))
                return false;
            if (fRetrieved)
            {
                if (pMessage->type == type)
                    return true;
                continue;
            }
            Sleep(1);
        }
        return false;
    }
}

// A cross-thread connection composed by the vblank scheduler (no desktop target: the scheduler paces itself):
// batches in submission order, round trips answered after frames, sync flushes, the composed event, then a zombie
// partition that tells its channel and refuses batches, and the shutdown.
TEST(Scheduler_CrossThreadVBlankComposition)
{
    EnsureEngineLock();
    CHECK_EQ(MilCompositionEngine_InitializePartitionManager(0, nullptr, MilScheduleType::Thread), S_OK);
    CHECK_EQ(MilCompositionEngine_UpdateSchedulerSettings(0, MilScheduleType::VerticalBlank), S_OK);
    FakeSurfaceManager surfaceManager;
    HMIL_CONNECTIONMANAGER__ *pManager = nullptr;
    CHECK_EQ(MilTransport_InitializeConnectionManager(&surfaceManager, &pManager), S_OK);
    MIL_TRANSPORT_PARAMETERS parameters = {};
    parameters.type = 1;
    parameters.marshalType = MilMarshalType::CrossThread;
    parameters.fIsDwm = TRUE;
    HMIL_CONNECTION__ *pConnection = nullptr;
    CHECK_EQ(MilTransport_Create(pManager, &parameters, sizeof(parameters), &pConnection), S_OK);
    MIL_CHANNEL__ *pChannel = nullptr;
    CHECK_EQ(MilConnection_CreateChannel(pConnection, nullptr, &pChannel), S_OK);
    if (!pChannel)
        return;

    // The channel gets the composition's notifications (round-trip replies among them), as udwm's does.
    MILCMD_PARTITION_REGISTERFORNOTIFICATIONS registration = { MilCmdPartitionRegisterForNotifications, TRUE };
    CHECK_EQ(MilResource_SendCommand(&registration, sizeof(registration), pChannel), S_OK);
    CHECK_EQ(MilChannel_CommitChannel(pChannel), S_OK);
    MIL_MESSAGE status;
    CHECK(NextMessage(pChannel, MilMessageClass::RenderStatusChange, &status));

    // Round trips in eight batches: answered in order, after frames.
    const UINT c_cRoundTrips = 8;
    for (UINT i = 0; i < c_cRoundTrips; i++)
    {
        MILCMD_TRANSPORT_ROUNDTRIPREQUEST cmd = { MilCmdTransportRoundTripRequest, 100 + i };
        CHECK_EQ(MilResource_SendCommand(&cmd, sizeof(cmd), pChannel), S_OK);
        CHECK_EQ(MilChannel_CommitChannel(pChannel), S_OK);
    }
    // Each is answered once. As the original, not necessarily in order: answering the first waiting record skips
    // the one that moves into its slot until the next frame (CCrossThreadComposition::ProcessRoundTripRequest).
    UINT answered = 0;
    for (UINT i = 0; i < c_cRoundTrips; i++)
    {
        MIL_MESSAGE message;
        CHECK(NextMessage(pChannel, MilMessageClass::RoundTripReply, &message));
        UINT id = message.roundTripReply.requestId;
        CHECK(id >= 100 && id < 100 + c_cRoundTrips && !(answered & (1u << (id - 100))));
        if (id >= 100 && id < 100 + c_cRoundTrips)
            answered |= 1u << (id - 100);
    }
    CHECK_EQ(answered, (1u << c_cRoundTrips) - 1);
    CHECK_EQ(MilComposition_SyncFlush(pChannel), S_OK);

    // The composed event dwm.exe creates is pulsed after every frame.
    g_fakeWin7Imports.compositionId = 0x6E;
    HANDLE hComposed = CreateEventW(nullptr, TRUE, FALSE, L"DwmComposedEvent_6e");
    UINT id = 0;
    CHECK_EQ(MilCompositionEngine_GetComposedEventId(&id), S_OK);
    CHECK_EQ(id, 0x6Eu);
    MILCMD_TRANSPORT_ROUNDTRIPREQUEST cmd = { MilCmdTransportRoundTripRequest, 7 };
    bool fPulsed = false;
    for (UINT i = 0; i < 20 && !fPulsed; i++)
    {
        MilResource_SendCommand(&cmd, sizeof(cmd), pChannel);
        MilChannel_CommitChannel(pChannel);
        fPulsed = WaitForSingleObject(hComposed, 200) == WAIT_OBJECT_0;
    }
    CHECK(fPulsed);
    CloseHandle(hComposed);

    // The composition becomes a zombie: the channel is told, and later batches are refused with the same message.
    CConnectionContext *pContext = ServerContextOf(pConnection);
    SERVER_CHANNEL_HANDLE_ENTRY *pEntry = nullptr;
    CHECK_EQ(pContext->m_channelTable.GetServerChannelTableEntry(1, &pEntry), S_OK);
    CComposition *pComposition = pEntry ? pEntry->pComposition : nullptr;
    CHECK(pComposition != nullptr);
    if (pComposition)
    {
        CHECK(WaitFor([&] { return (pComposition->m_state & PartitionState_HasWork) == 0; }));
        g_pPartitionManager->ZombifyPartitionAndCompleteProcessing(pComposition, E_OUTOFMEMORY);
        SetEvent(g_pPartitionManager->m_hCompositionEvent);
        MIL_MESSAGE message;
        CHECK(NextMessage(pChannel, MilMessageClass::PartitionIsZombie, &message));
        CHECK_EQ(message.reply.hr, E_OUTOFMEMORY);
        CHECK(WaitFor([&] { return pComposition->m_state == PartitionState_Zombie; }));
        CHECK_EQ(MilResource_SendCommand(&cmd, sizeof(cmd), pChannel), S_OK);
        CHECK_EQ(MilChannel_CommitChannel(pChannel), S_OK);
        CHECK(NextMessage(pChannel, MilMessageClass::PartitionIsZombie, &message));
        CHECK_EQ(message.reply.hr, E_OUTOFMEMORY);
    }

    CHECK_EQ(MilConnection_DestroyChannel(pChannel), S_OK);
    CHECK_EQ(MilTransport_DisconnectTransport(pConnection), S_OK);
    CHECK_EQ(MilTransport_ShutDownConnectionManager(pManager), S_OK);
    CHECK_EQ(MilCompositionEngine_DeinitializePartitionManager(), S_OK);
    CHECK(g_pPartitionManager == nullptr);
    CHECK(surfaceManager.m_fUse);
    CHECK_EQ(surfaceManager.m_cRef, 1);
}

namespace
{
    struct MrowTest
    {
        CLocalMrowWriter<_DWM_TIMING_INFO_EX> *pWriter = nullptr;
        volatile LONG fStop = 0;
        volatile LONG cTorn = 0;
        volatile LONG cBackwards = 0;
        volatile LONG cReads = 0;
    };

    void FillRow(_DWM_TIMING_INFO_EX *pRow, UINT counter)
    {
        BYTE *pb = reinterpret_cast<BYTE *>(pRow);
        memcpy(pb, &counter, sizeof(counter));
        for (UINT i = sizeof(counter); i < sizeof(*pRow); i++)
            pb[i] = (BYTE)(counter + i);
    }

    bool SameRowCounter(const _DWM_TIMING_INFO_EX *pRow, UINT counter)
    {
        UINT value;
        memcpy(&value, pRow, sizeof(value));
        return value == counter;
    }

    DWORD WINAPI MrowReaderThread(void *pv)
    {
        MrowTest *pTest = static_cast<MrowTest *>(pv);
        CMrowReader<_DWM_TIMING_INFO_EX> *pReader = nullptr;
        if (FAILED(pTest->pWriter->GetReader(&pReader)))
            return 1;
        UINT last = 0;
        while (!pTest->fStop)
        {
            const _DWM_TIMING_INFO_EX *pRow = nullptr;
            if (SUCCEEDED(pReader->GetReadPointer(TRUE, &pRow)) && pRow)
            {
                const BYTE *pb = reinterpret_cast<const BYTE *>(pRow);
                UINT counter;
                memcpy(&counter, pb, sizeof(counter));
                for (UINT i = sizeof(counter); i < sizeof(*pRow); i++)
                {
                    if (pb[i] != (BYTE)(counter + i))
                    {
                        InterlockedIncrement(&pTest->cTorn);
                        break;
                    }
                }
                if (counter < last)
                    InterlockedIncrement(&pTest->cBackwards);
                last = counter;
                pReader->ReleaseReadPointer(pRow);
                InterlockedIncrement(&pTest->cReads);
            }
        }
        delete pReader;
        return 0;
    }
}

// One writer publishing as fast as it can, three readers checking every row they get: never torn, never older than
// one they saw.
TEST(Scheduler_MrowNoTornRows)
{
    MrowTest test;
    _DWM_TIMING_INFO_EX row;
    FillRow(&row, 0);
    CHECK_EQ(CLocalMrowWriter<_DWM_TIMING_INFO_EX>::Create(&row, &test.pWriter), S_OK);
    if (!test.pWriter)
        return;
    HANDLE rgThreads[3];
    for (UINT i = 0; i < ARRAYSIZE(rgThreads); i++)
        rgThreads[i] = CreateThread(nullptr, 0, MrowReaderThread, &test, 0, nullptr);
    DWORD start = GetTickCount();
    UINT counter = 1;
    while (GetTickCount() - start < 500)
    {
        FillRow(&row, counter++);
        CHECK_EQ(test.pWriter->UpdateData(&row), S_OK);
    }
    test.fStop = 1;
    WaitForMultipleObjects(ARRAYSIZE(rgThreads), rgThreads, TRUE, INFINITE);
    for (UINT i = 0; i < ARRAYSIZE(rgThreads); i++)
        CloseHandle(rgThreads[i]);
    printf("    %u rows written, %ld read\n", counter, test.cReads);
    CHECK_EQ(test.cTorn, 0);
    CHECK_EQ(test.cBackwards, 0);
    CHECK(test.cReads > 0);

    // The last row is what a new reader gets.
    CMrowReader<_DWM_TIMING_INFO_EX> *pReader = nullptr;
    CHECK_EQ(test.pWriter->GetReader(&pReader), S_OK);
    const _DWM_TIMING_INFO_EX *pRow = nullptr;
    CHECK_EQ(pReader->GetReadPointer(TRUE, &pRow), S_OK);
    CHECK(pRow && SameRowCounter(pRow, counter - 1));
    pReader->ReleaseReadPointer(pRow);
    delete pReader;
    delete test.pWriter;
}

// MMCSS: joining "Window Manager" on the calling thread, a change of task, and leaving it.
TEST(Scheduler_MmcssTask)
{
    DWM_MMTASK task1 = {};
    DWM_MMTASK task2 = {};
    wcscpy_s(task1.szTaskName, L"Window Manager");
    wcscpy_s(task2.szTaskName, L"Window Manager");
    CHECK(AreEqualMmTask(&task1, &task2));
    CHECK(AreEqualMmTask(nullptr, nullptr));
    CHECK(!AreEqualMmTask(&task1, nullptr));
    wcscpy_s(task2.szTaskName, L"Games");
    CHECK(!AreEqualMmTask(&task1, &task2));
    task1.taskIndex = task2.taskIndex = 5;
    CHECK(AreEqualMmTask(&task1, &task2));
    task1.taskIndex = task2.taskIndex = 0;

    CMmcssTask mmcss;
    CHECK_EQ(mmcss.Set(&task1), S_OK);
    CHECK(mmcss.m_pTask != nullptr);
    CHECK(mmcss.m_pTask && mmcss.m_pTask->hTask != nullptr);
    CHECK(mmcss.m_hAvrt != nullptr);
    CHECK_EQ(mmcss.Set(&task1), S_OK);
    mmcss.Revert();
    CHECK(mmcss.m_pTask && mmcss.m_pTask->hTask == nullptr);
    // As the original: Revert keeps the task index, which MMCSS no longer accepts (here ERROR_INVALID_TASK_INDEX).
    if (mmcss.m_pTask)
        mmcss.m_pTask->taskIndex = 0;
    CHECK_EQ(mmcss.Apply(), S_OK);
    CHECK(mmcss.m_pTask && mmcss.m_pTask->hTask != nullptr);
    DWM_MMTASK none = {};
    CHECK_EQ(mmcss.Set(&none), S_OK);
    CHECK(mmcss.m_pTask == nullptr);
    // An unknown task cannot be joined: it is dropped, Set still succeeds.
    DWM_MMTASK bogus = {};
    wcscpy_s(bogus.szTaskName, L"No Such Task 9");
    CHECK_EQ(mmcss.Set(&bogus), S_OK);
    CHECK(mmcss.m_pTask == nullptr);
}

namespace
{
    class RecordingChannel : public IMilServerChannel
    {
    public:
        HRESULT PostMessageToChannel(const MIL_MESSAGE *pMessage) override
        {
            if (m_cMessages < ARRAYSIZE(m_rgMessages))
                m_rgMessages[m_cMessages] = *pMessage;
            m_cMessages++;
            return S_OK;
        }
        void SignalFinishedFlush(HRESULT hr) override
        {
            m_cFlushes++;
            m_hrFlush = hr;
        }
        CMilSlaveHandleTable *GetChannelTable() override { return nullptr; }
        CComposition *GetComposition() override { return nullptr; }
        void SetServerSideFlushEvent(HANDLE hEvent) override { UNREFERENCED_PARAMETER(hEvent); }
        MilMarshalType::Enum GetMarshalType() override { return MilMarshalType::SameThread; }
        ULONG AddRef() override { return ++m_cRef; }
        ULONG Release() override { return --m_cRef; }
        HRESULT SubmitBatch(CMilCommandBatch **ppBatch) override
        {
            UNREFERENCED_PARAMETER(ppBatch);
            return E_NOTIMPL;
        }

        LONG m_cRef = 1;
        UINT m_cFlushes = 0;
        HRESULT m_hrFlush = S_OK;
        MIL_MESSAGE m_rgMessages[8];
        UINT m_cMessages = 0;
    };
}

// The async flush waits for the next present (no window has outstanding DX updates); a zombie answers it with
// UCEERR_CHANNELSYNCABANDONED at once. Sync flushes wait while a capture is outstanding.
TEST(Scheduler_PresentHistoryResponses)
{
    CWindowManager *pWindowManager = nullptr;
    CSameThreadComposition *pComposition = nullptr;
    CHECK_EQ(CWindowManager::Create(nullptr, &pWindowManager), S_OK);
    CHECK_EQ(CSameThreadComposition::Create(MilMarshalType::SameThread, nullptr, pWindowManager, nullptr,
                                            &pComposition),
             S_OK);
    if (!pComposition)
        return;
    CPresentHistory &history = pComposition->m_presentHistory;
    RecordingChannel channel;

    CHECK_EQ(history.AddAsyncFlushResponse(&channel, 7, 0), S_OK);
    CHECK_EQ(channel.m_cMessages, 0u);
    CHECK_EQ(history.m_postPresentResponses.GetCount(), 1u);
    CHECK_EQ(channel.m_cRef, 2);
    CHECK_EQ(pComposition->ProcessPostPresent(), S_OK);
    CHECK_EQ(channel.m_cMessages, 1u);
    CHECK_EQ(channel.m_rgMessages[0].type, MilMessageClass::AsyncFlushReply);
    CHECK_EQ(channel.m_rgMessages[0].asyncFlushReply.flushId, 7u);
    CHECK_EQ(channel.m_rgMessages[0].asyncFlushReply.hr, S_OK);
    CHECK_EQ(history.m_postPresentResponses.GetCount(), 0u);
    CHECK_EQ(channel.m_cRef, 1);

    pComposition->m_state |= PartitionState_Zombie;
    CHECK_EQ(history.AddAsyncFlushResponse(&channel, 8, 0), S_OK);
    CHECK_EQ(channel.m_cMessages, 2u);
    CHECK_EQ(channel.m_rgMessages[1].asyncFlushReply.flushId, 8u);
    CHECK_EQ(channel.m_rgMessages[1].asyncFlushReply.hr, UCEERR_CHANNELSYNCABANDONED);
    CHECK_EQ(channel.m_cRef, 1);
    pComposition->m_state &= ~PartitionState_Zombie;

    // FlushChannels: deferred while a capture waits, except with fAll.
    pComposition->m_flushChannels.Add(&channel);
    channel.AddRef();
    history.m_cCaptureFrames = 1;
    pComposition->FlushChannels(false);
    CHECK_EQ(channel.m_cFlushes, 0u);
    pComposition->FlushChannels(true);
    CHECK_EQ(channel.m_cFlushes, 1u);
    CHECK_EQ(channel.m_cRef, 1);
    history.m_cCaptureFrames = 0;

    pComposition->Release();
    pWindowManager->Release();
}

// A GDI read of the screen names a key, and its capture waits for the capture fence with that key (a present-history
// token): the fence sends the reply to the next present. A fence no capture waits for is kept as an unclaimed token,
// tried each frame, and dropped after 100 frames (BUG FIX: the original kept it until the composition ended).
TEST(Scheduler_CaptureFence)
{
    CWindowManager *pWindowManager = nullptr;
    CSameThreadComposition *pComposition = nullptr;
    CHECK_EQ(CWindowManager::Create(nullptr, &pWindowManager), S_OK);
    CHECK_EQ(CSameThreadComposition::Create(MilMarshalType::SameThread, nullptr, pWindowManager, nullptr,
                                            &pComposition),
             S_OK);
    if (!pComposition)
        return;
    CPresentHistory &history = pComposition->m_presentHistory;
    CSurfaceManager *pManager = pComposition->GetSfmSurfaceManager();
    pManager->CleanupUnclaimedTokens();

    // As CComposition::Target_CaptureBits does: the capture keyed 0xD0000CCCC waits (no target: it is never answered
    // here, and the composition's end releases it).
    MilPointAndSizeL rect = {0, 0, 1, 1};
    CaptureBitsResponse *pResponse =
        HeapNew<CaptureBitsResponse>(&history, nullptr, nullptr, rect, DXGI_FORMAT_B8G8R8X8_UNORM, 0xD0000CCCCull);
    CHECK(pResponse != nullptr);
    if (!pResponse)
        return;
    CHECK_EQ(history.AddCaptureBitsResponse(pResponse), S_OK);
    pResponse->ReleaseDxSurfaceReference();
    pResponse->Release();
    CHECK(pManager->m_pCaptureResponse == pResponse);
    CHECK_EQ(history.m_postPresentResponses.GetCount(), 0u);

    // Another capture's fence is not this one's.
    UINT rgOther[4] = {5, 16, 0xEEEE, 0};
    CHECK_EQ(pManager->ProcessPresentHistoryToken(reinterpret_cast<_D3DKMT_PRESENTHISTORYTOKEN *>(rgOther), pComposition),
             S_OK);
    CHECK(pManager->m_pCaptureResponse == pResponse);
    CHECK_EQ(pManager->m_unclaimedTokens.GetCount(), 1u);

    // Its own fence: the reply waits for the next present only.
    UINT rgFence[4] = {5, 16, 0xCCCC, 0xD};
    CHECK_EQ(pManager->ProcessPresentHistoryToken(reinterpret_cast<_D3DKMT_PRESENTHISTORYTOKEN *>(rgFence), pComposition),
             S_OK);
    CHECK(pManager->m_pCaptureResponse == nullptr);
    CHECK_EQ(history.m_postPresentResponses.GetCount(), 1u);
    CHECK_EQ(pManager->m_unclaimedTokens.GetCount(), 1u);

    // The other fence is tried 100 more frames, then dropped.
    for (UINT i = 0; i < 100; i++)
        CHECK_EQ(pManager->ProcessUnclaimedTokens(pComposition), S_OK);
    CHECK_EQ(pManager->m_unclaimedTokens.GetCount(), 1u);
    CHECK_EQ(pManager->ProcessUnclaimedTokens(pComposition), S_OK);
    CHECK_EQ(pManager->m_unclaimedTokens.GetCount(), 0u);

    history.m_cCaptureFrames = 0;
    pComposition->Release();
    pWindowManager->Release();
}

// A flip chain's rate comes from the client. The original divided rates in 32 bits, where this one's denominator is 0.
TEST(Scheduler_DivideRatesOfAnyClient)
{
    const UNSIGNED_RATIO refresh = {60, 1};
    const RATE_QUOTIENT film = DivideRates(refresh, UNSIGNED_RATIO{30, 1});
    CHECK_EQ(film.numerator / film.denominator, 2ull);

    const RATE_QUOTIENT slow = DivideRates(refresh, UNSIGNED_RATIO{4, 0x40000000});
    CHECK_EQ(slow.numerator, 60ull * 0x40000000);
    CHECK_EQ(slow.denominator, 4ull);

    const RATE_QUOTIENT fast = DivideRates(UNSIGNED_RATIO{60, 4}, UNSIGNED_RATIO{0x40000000, 1});
    CHECK_EQ(fast.numerator, 60ull);
    CHECK_EQ(fast.denominator, 0x100000000ull);
}
