// docs/CCrossThreadComposition.md.

#include "CCrossThreadComposition.h"
#include "CMilCommandBatch.h"
#include "CPartitionManager.h"
#include "CRenderTargetManager.h"
#include "CWindowManager.h"
#include "CMediaControl.h"
#include "CDirtyRegion2.h"
#include "FRAME_TIME_INFO.h"
#include "CRateInfo.h"
#include "CStatistics.h"
#include "MilMath.h"
#include "NtDll.h"
#include "EtwEvents.h"
#include "platform/KernelFrame.h"
#include <stdlib.h>

// 0x7FF4E101174 CCrossThreadComposition::Create
HRESULT CCrossThreadComposition::Create(MilMarshalType::Enum marshalType,
                                        IMilRedirectedGDISurfaceManager *pSurfaceManager,
                                        CWindowManager *pWindowManager, CWindowManager *pHostWindowManager,
                                        CCrossThreadComposition **ppComposition)
{
    HRESULT hr;
    CCrossThreadComposition *pComposition =
        HeapNewClear<CCrossThreadComposition>(marshalType, pSurfaceManager, pWindowManager, pHostWindowManager);
    if (!pComposition)
        return TraceHR(E_OUTOFMEMORY, 94);

    hr = pComposition->Initialize();
    if (FAILED(hr))
    {
        DoStackCapture(hr, 96);
    }
    else
    {
        *ppComposition = pComposition;
        pComposition->AddRef();
    }
    pComposition->Release();
    return hr;
}

// 0x7FF4E101378 CCrossThreadComposition::CCrossThreadComposition
CCrossThreadComposition::CCrossThreadComposition(MilMarshalType::Enum marshalType,
                                                 IMilRedirectedGDISurfaceManager *pSurfaceManager,
                                                 CWindowManager *pWindowManager, CWindowManager *pHostWindowManager)
    : CComposition(marshalType, pSurfaceManager, pWindowManager, pHostWindowManager)
{
    InitializeSListHead(&m_queue);
    DbgInitialize();
}

// 0x7FF4E1013D4 CCrossThreadComposition::DbgInitialize
void CCrossThreadComposition::DbgInitialize()
{
    m_cDbgFrames = 0;
    m_qpcDbgLastReport.QuadPart = 0;
    if (g_pMediaControl && m_fQpcSupported)
        QueryPerformanceCounter(&m_qpcDbgLastReport);
}

// 0x7FF4E119A00 CCrossThreadComposition::~CCrossThreadComposition
CCrossThreadComposition::~CCrossThreadComposition()
{
    ReleasePendingBatches();
}

// 0x7FF4E0DA7F0 CCrossThreadComposition::SubmitBatch
// The batch goes to the partition. A zombie refuses command batches: the channel is told (PartitionIsZombie, and its
// sync flush is released with the failure) and the batch is freed. The submitter never owns the batch afterwards.
HRESULT CCrossThreadComposition::SubmitBatch(CMilCommandBatch **ppBatch)
{
    HRESULT hr = S_OK;
    CMilCommandBatch *pBatch = *ppBatch;
    PartitionManagerLog(0xD0000000, (DWORD)(ULONG_PTR)pBatch);
    if (!g_pPartitionManager->ScheduleBatchProcessing(this, pBatch))
    {
        IMilServerChannel *pChannel = pBatch->GetChannelPtr();
        if (pChannel)
        {
            MIL_MESSAGE message;
            memset(&message, 0, sizeof(message));
            message.type = MilMessageClass::PartitionIsZombie;
            message.reply.hr = m_hrStatus;
            hr = pChannel->PostMessageToChannel(&message);
            if (FAILED(hr))
                DoStackCapture(hr, 160);
            pBatch->GetChannelPtr()->SignalFinishedFlush(m_hrStatus);
            pBatch->SetChannelPtr(nullptr);
        }
        FreeBatch(pBatch);
    }
    *ppBatch = nullptr;
    return hr;
}

// 0x7FF4E0DA874 CCrossThreadComposition::EnqueueBatch
// Under the manager's lock (ScheduleBatchProcessing).
// PORT10: each batch is numbered, and an ordered one (CMilCommandBatch::m_fOrdered) also goes into the kernel's order:
// 10240's dwmcore submits every batch of its channels through the kernel (CChannel::Commit 0x18006C444,
// NtDCompositionSubmitDWMBatch), so they reach its frames among the applications' DirectComposition batches as they were
// submitted. Ours go to this queue, which the frame processes after the kernel's batches: a batch udwm submitted before an
// application's would run after it. For the snapshot of a leaving window that matters (the Action Center empties its tree
// within a frame of its close's tag: udwm docs/CTransitionScheduler.md), so its batch submits its number on our kernel DWM
// channel, and the kernel's list processes it there (KernelFrame, ProcessBatchesThrough).
void CCrossThreadComposition::EnqueueBatch(CMilCommandBatch *pBatch)
{
    UINT64 sequence = ++m_sequence;
    bool fOrdered = pBatch->m_fOrdered;
    pBatch->m_sequence = sequence;
    InterlockedPushEntrySList(&m_queue, &pBatch->m_link);
    PartitionManagerLog(0x90000000, (DWORD)(ULONG_PTR)pBatch);
    if (fOrdered)
        KernelFrame::SubmitOrder(sequence);
}

// 0x7FF4E0B1A44 CCrossThreadComposition::ActivatePendingBatches
// Under the manager's lock (RetrievePendingBatches): the queue, newest first.
// PORT10: reversed here and put after the batches still pending, oldest first. The original replaces the pending list,
// empty here but after a failure, and GetPendingBatches reverses it; batches the kernel's order processed early
// (ProcessBatchesThrough) leave the later ones pending.
void CCrossThreadComposition::ActivatePendingBatches()
{
    SLIST_ENTRY *pQueue = InterlockedFlushSList(&m_queue);
    PartitionManagerLog(pQueue ? 0xC0000000 : 0xB0000000, 0);
    ReverseSList(&pQueue);
    SLIST_ENTRY **ppTail = &m_pPending;
    while (*ppTail)
        ppTail = &(*ppTail)->Next;
    *ppTail = pQueue;
}

// PORT10: not in the original (EnqueueBatch). The kernel's list of this frame reached the DWM batch numbered sequence:
// the batches pending up to it run now, in order, among the applications' batches. Later ones wait for the frame's
// ProcessBatches, after the list. A failure fails the frame (OnBeginComposition), as ProcessBatches' would.
void CCrossThreadComposition::ProcessBatchesThrough(CComposition *pComposition, UINT64 sequence)
{
    CCrossThreadComposition *pThis = static_cast<CCrossThreadComposition *>(pComposition);
    if (FAILED(pThis->m_hrOrdered))
        return;
    pThis->GetPendingBatches();
    while (pThis->m_pPending)
    {
        CMilCommandBatch *pBatch = CONTAINING_RECORD(pThis->m_pPending, CMilCommandBatch, m_link);
        if (pBatch->m_sequence > sequence)
            break;
        PartitionManagerLog(0xF0000000, (DWORD)(ULONG_PTR)pBatch);
        pThis->m_pPending = pThis->m_pPending->Next;
        HRESULT hr = pThis->ProcessPartitionCommand(pBatch, true);
        if (FAILED(hr))
        {
            pThis->m_hrOrdered = TraceHR(hr, 44139);
            return;
        }
    }
}

// 0x7FF4E1195A0 CCrossThreadComposition::ReleasePendingBatches
void CCrossThreadComposition::ReleasePendingBatches()
{
    ProcessBatches(false);
    GetPendingBatches();
    ProcessBatches(false);
}

// 0x7FF4E0B1C80 CCrossThreadComposition::GetPendingBatches
// The queued batches in submission order (PORT10: ActivatePendingBatches reverses them).
void CCrossThreadComposition::GetPendingBatches()
{
    g_pPartitionManager->RetrievePendingBatches(this);
}

// 0x7FF4E0B1D28 CCrossThreadComposition::ProcessBatches
// fProcess false drops command batches (attach and detach still run).
HRESULT CCrossThreadComposition::ProcessBatches(bool fProcess)
{
    HRESULT hr = S_OK;
    ETW_EVENT(Template_x, EVTDESC_MILEVENT_MEDIA_UCE_PROCESSQUEUEEVENT_Start, reinterpret_cast<UINT64>(this));
    while (m_pPending)
    {
        SLIST_ENTRY *pEntry = m_pPending;
        CMilCommandBatch *pBatch = CONTAINING_RECORD(pEntry, CMilCommandBatch, m_link);
        PartitionManagerLog(0xF0000000, (DWORD)(ULONG_PTR)pBatch);
        m_pPending = pEntry->Next;
        hr = ProcessPartitionCommand(pBatch, fProcess);
        if (FAILED(hr))
            return TraceHR(hr, 591);
    }
    ETW_EVENT(Template_x, EVTDESC_MILEVENT_MEDIA_UCE_PROCESSQUEUEEVENT_Stop, reinterpret_cast<UINT64>(this));
    return hr;
}

// 0x7FF4E0F6FF0 CCrossThreadComposition::ScheduleCompositionPass
void CCrossThreadComposition::ScheduleCompositionPass()
{
    g_pPartitionManager->ScheduleCompositionPass(this);
}

// 0x7FF4E0B1CD8 CCrossThreadComposition::OnBeginComposition
HRESULT CCrossThreadComposition::OnBeginComposition()
{
    TryReleaseNonResidentVideoMemoryResources();
    CheckCompositionTimeExceeded();
    if (g_pMediaControl && m_fQpcSupported)
    {
        m_qpcDbgFrameStart.QuadPart = 0;
        QueryPerformanceCounter(&m_qpcDbgFrameStart);
    }
    // PORT10: the kernel's DirectComposition frame (platform/KernelFrame.h; docs/dcomp-plan.md §5.2), begun by the
    // composition that reads the present history, before its own clients' batches, as 10240's dwmcore begins it here
    // (0x1800219F0). Its legacy tokens are then read by ProcessPresentHistory. Nothing on Windows 7.
    if (m_fSurfaceNotification)
        BeginKernelFrame();
    if (FAILED(m_hrOrdered))
    {
        HRESULT hr = m_hrOrdered;
        m_hrOrdered = S_OK;
        return TraceHR(hr, 44140);
    }
    GetPendingBatches();
    return TraceHR(ProcessBatches(true), 315);
}

// PORT10: not in the original (OnBeginComposition). The frame's times come from the vblank scheduler's frame record; a
// pass without one (another scheduler) gets a kernel frame that ends at once.
void CCrossThreadComposition::BeginKernelFrame()
{
    KernelFrame::Timing timing = {};
    const CFrameInfo *pFrame = m_pFrame ? m_pFrame->m_pFrame : nullptr;
    if (pFrame)
    {
        timing.qpcVBlank = pFrame->m_qpcVBlank;
        timing.qpcFrameTime = pFrame->m_qpcFrameTime;
    }
    if (m_pFrame && m_pFrame->m_pRateInfo)
    {
        timing.rateNumerator = m_pFrame->m_pRateInfo->m_rateCompose.uiNumerator;
        timing.rateDenominator = m_pFrame->m_pRateInfo->m_rateCompose.uiDenominator;
    }
    KernelFrame::Begin(pFrame, timing, this, &CCrossThreadComposition::ProcessBatchesThrough);
}

// 0x7FF4E0C1720 CCrossThreadComposition::OnEndComposition
// Another pass is scheduled while animations, DX updates or round trips wait.
HRESULT CCrossThreadComposition::OnEndComposition()
{
    HRESULT hr;
    bool fRoundTrips = ProcessRoundTripRequest();
    if (m_scheduleManager.GetNextActivityTimeout() != INFINITE || AreAnimateUpdatesRequired() ||
        m_presentHistory.AreDxUpdatesOutstanding() || fRoundTrips)
    {
        g_pPartitionManager->ScheduleCompositionPass(this);
    }
    IFC(m_pWindowManager->UpdateDependentPartitions(this), 370);
    if (m_pHostWindowManager)
        IFC(m_pHostWindowManager->UpdateDependentPartitions(this), 378);
    IFC(ProcessMemoryUsage(), 381);
Cleanup:
    DbgEndPerformanceDataCollection(m_qpcDbgFrameStart);
    return hr;
}

// 0x7FF4E144EE0 CCrossThreadComposition::OnShutdownComposition
void CCrossThreadComposition::OnShutdownComposition()
{
    ReleasePendingBatches();
}

// 0x7FF4E144EEC CCrossThreadComposition::OnZombieComposition
// The batches are dropped.
HRESULT CCrossThreadComposition::OnZombieComposition()
{
    GetPendingBatches();
    return TraceHR(ProcessBatches(false), 430);
}

// 0x7FF4E0B1A10 CCrossThreadComposition::ProcessPresentHistory
// Only a composition registered for surface notifications (batch kind 4) reads the present history.
HRESULT CCrossThreadComposition::ProcessPresentHistory()
{
    if (!m_fSurfaceNotification)
        return S_OK;
    return TraceHR(m_presentHistory.ProcessPresentHistory(), 453);
}

// 0x7FF4E0E3280 CCrossThreadComposition::Reset
// The scheduler was reset: every waiting round trip is answered.
void CCrossThreadComposition::Reset()
{
    for (UINT i = 0; i < m_roundTrips.GetCount(); i++)
    {
        ROUNDTRIP_RECORD &record = m_roundTrips[i];
        if (record.state == 1 || record.state == 2)
        {
            MIL_MESSAGE message;
            memset(&message, 0, sizeof(message));
            message.type = MilMessageClass::RoundTripReply;
            message.roundTripReply.requestId = record.requestId;
            NotifyHelper(&message);
        }
        ETW_EVENT(Template_qqx, EVTDESC_SCHEDULE_ROUNDTRIPREQUEST_STATE, record.state, record.requestId, record.frame);
        record.state = 0;
        record.frame = 0;
    }
    m_roundTrips.SetCount(0);
    m_roundTrips.ShrinkToSize(sizeof(ROUNDTRIP_RECORD));
}

// 0x7FF4E0B1A84 CCrossThreadComposition::TryReleaseNonResidentVideoMemoryResources
// With the vblank scheduler, every 900 s.
void CCrossThreadComposition::TryReleaseNonResidentVideoMemoryResources()
{
    static const UINT64 c_interval = 9000000000ull;     // 0x7FF4E1891A8 (a lazily set static in the original)
    if (m_schedulerType == MilScheduleType::VerticalBlank)
    {
        if (!m_utcLastVideoMemoryRelease)
            m_utcLastVideoMemoryRelease = m_utcFrameStart;
        if (m_utcFrameStart - m_utcLastVideoMemoryRelease >= c_interval)
        {
            m_pRenderTargetManager->TryReleaseNonResidentVideoMemoryResources();
            m_utcLastVideoMemoryRelease = m_utcFrameStart;
        }
    }
}

// 0x7FF4E0B1ADC CCrossThreadComposition::CheckCompositionTimeExceeded
// Tells the clients when the scheduler found the composition too slow, and takes the frame's times.
void CCrossThreadComposition::CheckCompositionTimeExceeded()
{
    FRAME_TIME_INFO *pFrameTime = m_pFrame;
    if (!pFrameTime)
        return;
    if (pFrameTime->m_fTimeLimitExceeded && m_renderingStatus == RenderingStatus0)
    {
        MIL_MESSAGE message;
        memset(&message, 0, sizeof(message));
        message.type = MilMessageClass::CompositionExceeded;
        NotifyHelper(&message);
    }
    m_utcFrameStart = m_pFrame->m_pFrame->m_utcStart;
    m_qpcFrameStart = m_pFrame->m_pFrame->m_qpcStart;
    m_schedulerType = m_pFrame->m_schedulerType;
}

// 0x7FF4E0C1570 CCrossThreadComposition::ProcessRoundTripRequest
// A new round trip waits for the frame after the one being composed (confirmed, while the output is enabled but not
// rendering; else submitted); it is answered once that frame is confirmed or skipped, or at once without frame timing.
// Returns whether some still wait. As the original (dwmcore.md §16.29): after answering the first one, the next is
// looked at a frame later.
bool CCrossThreadComposition::ProcessRoundTripRequest()
{
    bool fWaiting = false;
    for (UINT i = 0; i < m_roundTrips.GetCount(); i++)
    {
        ROUNDTRIP_RECORD *pRecord = &m_roundTrips[i];
        ROUNDTRIP_RECORD traced = {};
        bool fAnswered = false;
        if (pRecord->state == 1)
        {
            pRecord->state = 2;
            if (m_pFrame)
            {
                const DWM_TIMING_INFO &info = m_pFrame->m_pTimingInfo->info;
                UINT64 frame = m_renderingStatus == RenderingStatus1 ? info.cFrameConfirmed : info.cFrameSubmitted;
                pRecord->frame = frame + 1;
            }
        }
        else if (pRecord->state == 2)
        {
            bool fDone = !m_pFrame;
            if (!fDone)
            {
                const DWM_TIMING_INFO &info = m_pFrame->m_pTimingInfo->info;
                UINT64 frame = pRecord->frame;
                fDone = info.cFrameConfirmed >= frame || (info.cFrame > frame && info.cFrameSubmitted < frame) ||
                        m_pFrame->m_schedulerType != MilScheduleType::VerticalBlank;
            }
            if (fDone)
            {
                MIL_MESSAGE message;
                memset(&message, 0, sizeof(message));
                message.type = MilMessageClass::RoundTripReply;
                message.roundTripReply.requestId = pRecord->requestId;
                NotifyHelper(&message);
                pRecord->state = 0;
                pRecord->frame = 0;
                traced = *pRecord;
                fAnswered = true;
                m_roundTrips.RemoveAt(i);
                if (i)
                    i--;
            }
        }
        if (!fAnswered)
            traced = *pRecord;
        ETW_EVENT(Template_qqx, EVTDESC_SCHEDULE_ROUNDTRIPREQUEST_STATE, traced.state, traced.requestId, traced.frame);
        // pRecord now holds the record that moved into its slot, if any.
        fWaiting |= pRecord->state == 2;
    }
    return fWaiting;
}

// 0x7FF4E0C15D0 CCrossThreadComposition::ProcessMemoryUsage
// The DWM's own composition (vblank scheduler, cross-thread connection) reports its working set every 5 s when it
// moved by more than 2% of the physical memory.
HRESULT CCrossThreadComposition::ProcessMemoryUsage()
{
    HRESULT hr = S_OK;
    if (m_schedulerType != MilScheduleType::VerticalBlank || m_marshalType != MilMarshalType::CrossThread)
        return hr;
    if (!m_utcLastMemoryCheck)
        m_utcLastMemoryCheck = m_utcFrameStart;
    if (m_utcFrameStart - m_utcLastMemoryCheck < 50000000)
        return hr;
    m_utcLastMemoryCheck = m_utcFrameStart;

    UINT64 cbWorkingSet = 0;
    SetLastError(0);
    if (GetProcessMemoryInfoInternal(GetCurrentProcess(), &cbWorkingSet))
    {
        float used = UInt64ToFloatLegacy(cbWorkingSet);
        float total = UInt64ToFloatLegacy(GetTotalSysmemAvailable());
        float percent = (used / total) * 100.0f;
        int value = (int)(__int64)percent;
        m_memoryStats.memoryPercent = value;
        if (abs(value - (int)m_lastMemoryPercent) > 2)
        {
            MIL_MESSAGE message;
            memset(&message, 0, sizeof(message));
            message.type = MilMessageClass::MemoryUsage;
            message.memoryUsage.percent = value;
            message.memoryUsage.cbTotal = GetTotalSysmemAvailable();
            NotifyHelper(&message);
            m_lastMemoryPercent = value;
        }
    }
    else
    {
        hr = HrFromLastError();
        DoStackCapture(hr, 833);
    }
    return hr;
}

// 0x7FF4E0C68F8 CCrossThreadComposition::GetProcessMemoryInfoInternal
// The working set from ProcessVmCounters (GetProcessMemoryInfo without psapi).
BOOL CCrossThreadComposition::GetProcessMemoryInfoInternal(HANDLE hProcess, UINT64 *pcbWorkingSet)
{
    NTSTATUS status;
    if (pcbWorkingSet)
    {
        BYTE counters[0x60];
        status = NtQueryInformationProcess(hProcess, (PROCESSINFOCLASS)3, counters, sizeof(counters), nullptr);
        if (status >= 0)
        {
            *pcbWorkingSet = *reinterpret_cast<const UINT64 *>(counters + 0x20);    // VM_COUNTERS::WorkingSetSize
            return TRUE;
        }
    }
    else
    {
        status = (NTSTATUS)0xC000000D;      // STATUS_INVALID_PARAMETER
    }
    SetLastError(RtlNtStatusToDosError(status));
    return FALSE;
}

// 0x7FF4E0C17D4 CCrossThreadComposition::DbgEndPerformanceDataCollection
// With CMediaControl: the frame rate and the share of the time spent composing, once a second.
void CCrossThreadComposition::DbgEndPerformanceDataCollection(LARGE_INTEGER qpcStart)
{
    if (g_pMediaControl && m_fQpcSupported)
    {
        m_cDbgFrames++;
        LARGE_INTEGER now;
        QueryPerformanceCounter(&now);
        LONGLONG frequency = m_qpcFrequency.QuadPart;
        LONGLONG elapsedMs = 1000 * (now.QuadPart - m_qpcDbgLastReport.QuadPart) / frequency;
        m_dbgComposeTime += 1000 * (now.QuadPart - qpcStart.QuadPart) / frequency;
        if (elapsedMs > 1000)
        {
            CMediaControlFile *pData = g_pMediaControl->GetDataPtr();
            InterlockedExchange(reinterpret_cast<volatile LONG *>(&pData->dwFrameRate),
                                1000 * m_cDbgFrames / (UINT)elapsedMs);
            InterlockedExchange(reinterpret_cast<volatile LONG *>(&pData->dwComposeTimePercent),
                                (LONG)(100 * m_dbgComposeTime / elapsedMs));
            m_cDbgFrames = 0;
            m_dbgComposeTime = 0;
            m_qpcDbgLastReport = now;
        }
    }
    CDirtyRegion2::UpdatePerFrameStatistics();
}
