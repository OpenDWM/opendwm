// docs/CPartitionManager.md.

#include "CPartitionManager.h"
#include "CPartitionThread.h"
#include "CPartitionScheduler.h"
#include "CPartitionVerticalBlankScheduler.h"
#include "CMilCommandBatch.h"
#include "CMediaControl.h"
#include "CD3DDeviceManager.h"
#include "CPerformanceCounter.h"
#include "Globals.h"
#include "Registry.h"
#include "Startup.h"
#include "Instrumentation.h"
#include <strsafe.h>

CPartitionManager *g_pPartitionManager;     // 0x7FF4E189130

// 0x7FF4E0FFE8C CPartitionManager::CPartitionManager
CPartitionManager::CPartitionManager()
    : m_threads(nullptr, 0), m_surfacePartitions(nullptr, 0), m_dxgEvents(nullptr, 0)
{
    m_lock.m_fInitialized = false;
    PartitionManagerLog(0x10000000, (DWORD)(ULONG_PTR)this);
    m_hCompositionEvent = nullptr;
    m_hTimer = nullptr;
    m_cWaitHandles = 0;
    m_scheduleType = (MilScheduleType::Enum)0;
    m_activePartitions.Flink = &m_activePartitions;
    m_activePartitions.Blink = &m_activePartitions;
    m_priority = 0x7FFFFFFF;
    m_fStopping = false;
    m_hDxEvent = nullptr;
    m_cTrimPasses = 0;
    m_dwTrimDue = 0;
}

// 0x7FF4E119DCC CPartitionManager::~CPartitionManager
CPartitionManager::~CPartitionManager()
{
    PartitionManagerLog(0x20000000, (DWORD)(ULONG_PTR)this);
    ReleaseSchedulerResources();
    ResetDxgEventArray();
    m_lock.DeInit();
}

// 0x7FF4E1008D0 CPartitionManager::Create
// The binary always stores into g_pPartitionManager (its only caller passes that).
HRESULT CPartitionManager::Create(int priority, void *hDxEvent, MilScheduleType::Enum scheduleType,
                                  CPartitionManager **ppManager)
{
    CPartitionManager *pManager = HeapNew<CPartitionManager>();
    if (!pManager)
        return TraceHR(E_OUTOFMEMORY, 145);
    HRESULT hr = pManager->Initialize(priority, hDxEvent, scheduleType);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 147);
        delete pManager;
    }
    else
    {
        *ppManager = pManager;
    }
    return hr;
}

// 0x7FF4E100968 CPartitionManager::Initialize
// With Avalon.Graphics\EnableDebugControl, the shared "DwmCore-<pid>" performance block (CMediaControl) is created.
HRESULT CPartitionManager::Initialize(int priority, void *hDxEvent, MilScheduleType::Enum scheduleType)
{
    HRESULT hr;
    DWORD fDebugControl = 0;
    HKEY hKey = nullptr;
    g_pMediaControl = nullptr;
    if (SUCCEEDED(GetAvalonRegistrySettingsKey(&hKey, 0)))
    {
        RegReadDWORD(hKey, L"EnableDebugControl", &fDebugControl);
        if (fDebugControl)
        {
            WCHAR szName[64];
            // 0x7FF4E110D90 StringCchPrintfW: strsafe.h's (out of line in the original).
            IFC(StringCchPrintfW(szName, ARRAYSIZE(szName), L"DwmCore-%d", GetCurrentProcessId()), 278);
            CPerformanceCounter::Initialize();
            IFC(CMediaControl::Create(szName, &g_pMediaControl), 282);
        }
    }
    IFC(m_lock.Init(), 285);
    m_hDxEvent = nullptr;
    if (hDxEvent)
    {
        SetLastError(0);
        if (!DuplicateHandle(GetCurrentProcess(), hDxEvent, GetCurrentProcess(), &m_hDxEvent, 0, FALSE,
                             DUPLICATE_SAME_ACCESS))
        {
            IFCFAIL(HrFromLastError(), 306);
        }
    }
    IFC(UpdateSchedulerSettings(priority, scheduleType), 309);

Cleanup:
    if (hKey)
        RegCloseKey(hKey);
    return hr;
}

// 0x7FF4E119E30 CPartitionManager::Shutdown
void CPartitionManager::Shutdown()
{
    StopWorkerThreads();
    ReleasePartitions();
    if (m_hDxEvent)
        CloseHandle(m_hDxEvent);
    if (g_pMediaControl)
    {
        delete g_pMediaControl;
        g_pMediaControl = nullptr;
    }
}

// 0x7FF4E119E80 CPartitionManager::ReleasePartitions
void CPartitionManager::ReleasePartitions()
{
    m_lock.Enter();
    while (m_activePartitions.Flink != &m_activePartitions)
    {
        LIST_ENTRY *pEntry = m_activePartitions.Flink;
        m_activePartitions.Flink = pEntry->Flink;
        pEntry->Flink->Blink = &m_activePartitions;
        Partition *pPartition = CONTAINING_RECORD(pEntry, Partition, m_link);
        pPartition->ClearStateFlags(PartitionState_InActiveList);
        pPartition->Release();
    }
    while (m_surfacePartitions.GetCount())
    {
        UINT i = m_surfacePartitions.GetCount() - 1;
        Partition *pPartition = m_surfacePartitions[i];
        if (FAILED(m_surfacePartitions.RemoveAt(i)))
        {
            DoStackCapture(E_INVALIDARG, 929);
            break;
        }
        if (pPartition)
            pPartition->Release();
    }
    m_lock.Leave();
}

// 0x7FF4E0FEF08 CPartitionManager::UpdateSchedulerSettings
// A change replaces the worker. m_priority is never updated, so every call does (as the original, dwmcore.md §16.28).
HRESULT CPartitionManager::UpdateSchedulerSettings(int priority, MilScheduleType::Enum scheduleType)
{
    HRESULT hr = S_OK;
    g_csCompositionEngine.Enter();
    if (m_priority != priority || m_scheduleType != scheduleType)
    {
        hr = UpdateSchedulerType(scheduleType);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 1526);
        }
        else
        {
            hr = CreateWorkerThread(priority);
            if (FAILED(hr))
                DoStackCapture(hr, 1530);
        }
    }
    g_csCompositionEngine.Leave();
    return hr;
}

// 0x7FF4E0FE8B0 CPartitionManager::UpdateSchedulerType
// Stops the old worker and creates the new scheduler's wait objects (the timer scheduler also waits on a 1 ms
// waitable timer).
HRESULT CPartitionManager::UpdateSchedulerType(MilScheduleType::Enum scheduleType)
{
    PartitionManagerLog(0x30000000, scheduleType);
    if (m_hCompositionEvent)
    {
        StopWorkerThreads();
        ReleaseSchedulerResources();
    }
    SetLastError(0);
    m_hCompositionEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (!m_hCompositionEvent)
        return TraceHR(HrFromLastError(), 356);
    m_rgWaitHandles[m_cWaitHandles++] = m_hCompositionEvent;
    m_scheduleType = scheduleType;
    switch (scheduleType)
    {
    case MilScheduleType::Thread:
    case MilScheduleType::VerticalBlank:
        m_hTimer = nullptr;
        return S_OK;
    case MilScheduleType::Timer:
    {
        LARGE_INTEGER dueTime;
        dueTime.QuadPart = 10;
        SetLastError(0);
        m_hTimer = CreateWaitableTimerW(nullptr, FALSE, nullptr);
        if (!m_hTimer)
            return TraceHR(HrFromLastError(), 378);
        SetWaitableTimer(m_hTimer, &dueTime, 10, nullptr, nullptr, FALSE);
        m_rgWaitHandles[m_cWaitHandles++] = m_hTimer;
        return S_OK;
    }
    default:
        return TraceHR(E_UNEXPECTED, 401);
    }
}

// 0x7FF4E0FF5E0 CPartitionManager::ReleaseSchedulerResources
void CPartitionManager::ReleaseSchedulerResources()
{
    if (m_hTimer)
    {
        CloseHandle(m_hTimer);
        m_hTimer = nullptr;
    }
    if (m_hCompositionEvent)
    {
        CloseHandle(m_hCompositionEvent);
        m_hCompositionEvent = nullptr;
    }
    m_cWaitHandles = 0;
}

// 0x7FF4E0FEFA0 CPartitionManager::CreateWorkerThread
// The vblank scheduler must be the only worker. A worker that fails to start is deleted.
HRESULT CPartitionManager::CreateWorkerThread(int priority)
{
    HRESULT hr = S_OK;
    CPartitionThread *pThread = nullptr;
    m_lock.Enter();
    if (m_fStopping)
        goto Cleanup;
    switch (m_scheduleType)
    {
    case MilScheduleType::Thread:
        pThread = HeapNewClear<CPartitionThread>(this, priority);
        break;
    case MilScheduleType::Timer:
    {
        CPartitionScheduler *pScheduler = HeapNewClear<CPartitionScheduler>(this, priority);
        if (pScheduler)
            pScheduler->m_schedulerType = MilScheduleType::Timer;
        pThread = pScheduler;
        break;
    }
    case MilScheduleType::VerticalBlank:
        if (m_threads.GetCount())
            IFCFAIL(UCEERR_NO_MULTIPLE_WORKER_THREADS, 480);
        pThread = HeapNewClear<CPartitionVerticalBlankScheduler>(this, priority);
        break;
    default:
        IFCFAIL(E_UNEXPECTED, 486);
    }
    if (!pThread)
        IFCFAIL(E_OUTOFMEMORY, 489);

    hr = pThread->Initialize();
    if (FAILED(hr))
    {
        DoStackCapture(hr, 491);
        delete pThread;
        goto Cleanup;
    }
    hr = pThread->StartThread();
    if (FAILED(hr))
    {
        DoStackCapture(hr, 493);
        delete pThread;
        goto Cleanup;
    }
    hr = m_threads.Add(pThread);
    if (FAILED(hr))
    {
        // As the original: the thread is already running.
        DoStackCapture(hr, 495);
        delete pThread;
    }

Cleanup:
    m_lock.Leave();
    return hr;
}

// 0x7FF4E0FF628 CPartitionManager::StopWorkerThreads
// Wakes the worker with the stop flag set and, when there is one worker, waits for its thread (dwmcore.md §16.30).
void CPartitionManager::StopWorkerThreads()
{
    HANDLE hThread = INVALID_HANDLE_VALUE;
    m_lock.Enter();
    m_fStopping = true;
    if (m_threads.GetCount() == 1)
        hThread = m_threads[0]->GetThreadHandle();
    m_lock.Leave();
    SetEvent(m_hCompositionEvent);
    if (hThread != INVALID_HANDLE_VALUE)
    {
        WaitForSingleObject(hThread, INFINITE);
        CloseHandle(hThread);
    }
    m_fStopping = false;
}

// 0x7FF4E0FF6AC CPartitionManager::ThreadStopped
// The worker's thread ends: its object is removed and deleted.
void CPartitionManager::ThreadStopped(CPartitionThread *pThread)
{
    m_lock.Enter();
    m_threads.Remove(pThread);
    if (pThread)
        delete pThread;
    m_lock.Leave();
}

// 0x7FF4E0B11B8 CPartitionManager::SetPartitionState
// A partition with work (PartitionState_HasWork) is linked in the active list with a reference.
void CPartitionManager::SetPartitionState(Partition *pPartition, DWORD clear, DWORD set)
{
    m_lock.Enter();
    pPartition->AddRef();
    pPartition->ClearStateFlags(clear);
    pPartition->SetStateFlags(set);
    DWORD state = pPartition->m_state;
    if ((state & PartitionState_HasWork) == 0)
    {
        if (state & PartitionState_InActiveList)
        {
            pPartition->ClearStateFlags(PartitionState_InActiveList);
            pPartition->m_link.Blink->Flink = pPartition->m_link.Flink;
            pPartition->m_link.Flink->Blink = pPartition->m_link.Blink;
            pPartition->Release();
            PartitionManagerLog(0x80000000, (DWORD)(ULONG_PTR)pPartition);
        }
    }
    else if (!(state & PartitionState_InActiveList))
    {
        pPartition->AddRef();
        LIST_ENTRY *pLast = m_activePartitions.Blink;
        pPartition->m_link.Flink = &m_activePartitions;
        pPartition->m_link.Blink = pLast;
        pLast->Flink = &pPartition->m_link;
        m_activePartitions.Blink = &pPartition->m_link;
        pPartition->SetStateFlags(PartitionState_InActiveList);
        PartitionManagerLog(0x70000000, (DWORD)(ULONG_PTR)pPartition);
    }
    PartitionManagerLog(0x60000000, pPartition->m_state);
    pPartition->Release();
    m_lock.Leave();
}

// 0x7FF4E0B1294 CPartitionManager::GetWork
// Hands out a partition that is not busy: a zombie to notify first, then render work, then present work. With none,
// the worker waits as its scheduler type says, and the partitions with batches or composition passes become render
// work. WorkType_None once the manager stops.
WorkType CPartitionManager::GetWork(Partition **ppPartition)
{
    WorkType work = WorkType_None;
    *ppPartition = nullptr;
    ResetEvent(m_hCompositionEvent);
    while (!m_fStopping)
    {
        Partition *pRender = nullptr;
        Partition *pPresent = nullptr;
        Partition *pZombie = nullptr;
        bool fBatches = false;
        bool fCompose = false;

        m_lock.Enter();
        for (LIST_ENTRY *pEntry = m_activePartitions.Flink; pEntry != &m_activePartitions; pEntry = pEntry->Flink)
        {
            Partition *pPartition = CONTAINING_RECORD(pEntry, Partition, m_link);
            DWORD state = pPartition->m_state;
            if (state & PartitionState_Busy)
                continue;
            if (state & PartitionState_PresentPending)
            {
                if (!pPresent)
                    pPresent = pPartition;
            }
            else if (state & PartitionState_RenderPending)
            {
                if (!pRender)
                    pRender = pPartition;
            }
            else if (state & PartitionState_BatchPending)
            {
                fBatches = true;
            }
            else if (state & PartitionState_ComposePending)
            {
                fCompose = true;
            }
            else if ((state & PartitionState_ZombieNotify) && !pZombie)
            {
                pZombie = pPartition;
            }
        }
        if (pZombie)
        {
            pZombie->SetStateFlags(PartitionState_Busy);
            *ppPartition = pZombie;
            work = WorkType_Zombie;
        }
        else if (pRender)
        {
            pRender->ClearStateFlags(PartitionState_BatchPending | PartitionState_ComposePending |
                                     PartitionState_RenderPending);
            pRender->SetStateFlags(PartitionState_Busy);
            *ppPartition = pRender;
            work = WorkType_Render;
        }
        else if (pPresent)
        {
            pPresent->ClearStateFlags(PartitionState_PresentPending);
            pPresent->SetStateFlags(PartitionState_Busy);
            *ppPartition = pPresent;
            work = WorkType_Present;
        }
        m_lock.Leave();
        if (*ppPartition)
            return work;

        DWORD activate;
        if (m_scheduleType == MilScheduleType::Thread)
        {
            if (fBatches)
            {
                activate = PartitionState_BatchPending;
            }
            else
            {
                ScheduleLogicalSurfaceUpdateAndRender(fCompose ? 16 : INFINITE);
                activate = PartitionState_ComposePending;
            }
        }
        else
        {
            if (m_scheduleType == MilScheduleType::Timer)
            {
                UINT cHandles = m_cWaitHandles;
                const HANDLE *pHandles = &m_rgWaitHandles[0];
                if (g_uMilPerfInstrumentationFlags & 1)
                    cHandles--;
                if (fBatches)
                {
                    pHandles = &m_rgWaitHandles[1];
                    cHandles--;
                }
                if (cHandles)
                    WaitForMultipleObjects(cHandles, pHandles, TRUE, INFINITE);
            }
            else if (!fBatches && !fCompose)
            {
                ScheduleLogicalSurfaceUpdateAndRender(INFINITE);
            }
            activate = PartitionState_BatchPending | PartitionState_ComposePending;
        }
        ActivateDeferredPartitions(activate);
    }
    return work;
}

// 0x7FF4E0B17C0 CPartitionManager::ActivateDeferredPartitions
void CPartitionManager::ActivateDeferredPartitions(DWORD flags)
{
    m_lock.Enter();
    for (LIST_ENTRY *pEntry = m_activePartitions.Flink; pEntry != &m_activePartitions; pEntry = pEntry->Flink)
    {
        Partition *pPartition = CONTAINING_RECORD(pEntry, Partition, m_link);
        if (!(pPartition->m_state & PartitionState_Busy) && (pPartition->m_state & flags))
            pPartition->SetStateFlags(PartitionState_RenderPending);
    }
    m_lock.Leave();
}

// 0x7FF4E0C3DD8 CPartitionManager::ScheduleLogicalSurfaceUpdateAndRender
// Waits for work. With the DX event (dwmredir's), also for it and the attached DX events: when one of those is
// signaled, or the wait times out, the partitions registered for surface notifications get a composition pass.
void CPartitionManager::ScheduleLogicalSurfaceUpdateAndRender(DWORD dwMilliseconds)
{
    if (!m_hDxEvent)
    {
        WaitForWork(1, &m_hCompositionEvent);
        return;
    }
    HANDLE rgHandles[2 + 16];
    rgHandles[0] = m_hCompositionEvent;
    rgHandles[1] = m_hDxEvent;
    UINT cEvents = m_dxgEvents.GetCount();
    // BUG FIX (dwmcore.md §16.24): the original copies every attached event into its 16 slots.
    if (cEvents > 16)
        cEvents = 16;
    for (UINT i = cEvents; i > 0; i--)
        rgHandles[2 + i - 1] = m_dxgEvents[i - 1];
    DWORD dwResult = dwMilliseconds == INFINITE
                         ? WaitForWork(cEvents + 2, rgHandles)
                         : WaitForMultipleObjects(cEvents + 2, rgHandles, FALSE, dwMilliseconds);
    if (dwResult != WAIT_OBJECT_0)
    {
        for (UINT i = 0; i < m_surfacePartitions.GetCount(); i++)
            ScheduleCompositionPass(m_surfacePartitions[i]);
    }
}

static const UINT c_cTrimPasses = 4;
static const DWORD c_msTrimDelay = 5000;
static const DWORD c_msTrimQuiet = 150;

void CPartitionManager::ScheduleTrim()
{
    m_cTrimPasses = c_cTrimPasses;
    m_dwTrimDue = GetTickCount() + c_msTrimDelay;
}

// OpenDWM: waits for work without a time limit, and meanwhile returns the memory drawing left behind
// (CD3DDeviceLevel1::TrimMemory): from 5 seconds after the first work since the last time, in the first pauses of 150
// ms, so a blinking caret does not put it off and an animation does. While textures still wait for their next user it
// tries again 5 seconds later; the passes after the last one went get its memory back from the driver. Then the thread
// sleeps until there is work.
DWORD CPartitionManager::WaitForWork(UINT cHandles, const HANDLE *prgHandles)
{
    if (!m_cTrimPasses)
        ScheduleTrim();
    for (;;)
    {
        DWORD dwTimeout = INFINITE;
        if (m_cTrimPasses)
        {
            int msLeft = (int)(m_dwTrimDue - GetTickCount());
            dwTimeout = msLeft > (int)c_msTrimQuiet ? msLeft : c_msTrimQuiet;
        }
        DWORD dwResult = WaitForMultipleObjects(cHandles, prgHandles, FALSE, dwTimeout);
        if (dwResult != WAIT_TIMEOUT)
            return dwResult;
        if (CD3DDeviceManager::TrimMemory())
            ScheduleTrim();
        else
            m_cTrimPasses--;
    }
}

// 0x7FF4E0B1950 CPartitionManager::RetrievePendingBatches
// The partition moves its queued batches to its pending list (the queue's flag goes with them).
void CPartitionManager::RetrievePendingBatches(Partition *pPartition)
{
    m_lock.Enter();
    pPartition->ActivatePendingBatches();
    pPartition->ClearStateFlags(PartitionState_BatchPending);
    m_lock.Leave();
}

// 0x7FF4E0B19A4 CPartitionManager::CompleteProcessing
void CPartitionManager::CompleteProcessing(Partition *pPartition)
{
    SetPartitionState(pPartition, PartitionState_Busy, 0);
}

// 0x7FF4E0B3D24 CPartitionManager::ScheduleCompositionPass
void CPartitionManager::ScheduleCompositionPass(Partition *pPartition)
{
    SetPartitionState(pPartition, 0, PartitionState_ComposePending);
    SetEvent(m_hCompositionEvent);
}

// 0x7FF4E141BEC CPartitionManager::ScheduleRenderingPass
void CPartitionManager::ScheduleRenderingPass(Partition *pPartition)
{
    SetPartitionState(pPartition, 0, PartitionState_RenderPending);
    SetEvent(m_hCompositionEvent);
}

// 0x7FF4E0DA150 CPartitionManager::ScheduleBatchProcessing
// Queues a batch on the partition (Partition::EnqueueBatch). A zombie refuses command batches (the caller keeps
// them); attach, detach and the notification batches still go through.
bool CPartitionManager::ScheduleBatchProcessing(Partition *pPartition, CMilCommandBatch *pBatch)
{
    bool fQueued = true;
    m_lock.Enter();
    if ((pPartition->m_state & PartitionState_Zombie) && pBatch->m_kind == MilBatchKind::Commands)
    {
        fQueued = false;
    }
    else
    {
        // The first batch set the event, and GetWork does not wait while an idle partition has one. (The original sets
        // it for every batch.)
        bool fPending = (pPartition->m_state & PartitionState_BatchPending) != 0;
        pPartition->EnqueueBatch(pBatch);
        SetPartitionState(pPartition, 0, PartitionState_BatchPending);
        if (!fPending)
            SetEvent(m_hCompositionEvent);
    }
    m_lock.Leave();
    return fQueued;
}

// 0x7FF4E141C1C CPartitionManager::SchedulePresentAndCompleteProcessing
void CPartitionManager::SchedulePresentAndCompleteProcessing(Partition *pPartition)
{
    SetPartitionState(pPartition, PartitionState_Busy, PartitionState_PresentPending);
}

// 0x7FF4E141C34 CPartitionManager::ZombifyPartitionAndCompleteProcessing
// Out of memory and a QPC that went backwards keep their HRESULT; anything else is an unexpected render-thread
// failure. The partition drops all pending work and becomes a zombie with a notification pending.
void CPartitionManager::ZombifyPartitionAndCompleteProcessing(Partition *pPartition, HRESULT hr)
{
    if (hr == E_OUTOFMEMORY)
    {
        pPartition->m_hrStatus = E_OUTOFMEMORY;
    }
    else if (IsOOM(hr))
    {
        pPartition->m_hrStatus = hr;
    }
    else if (hr == MILERR_QPC_TIME_WENT_BACKWARD)
    {
        pPartition->m_hrStatus = MILERR_QPC_TIME_WENT_BACKWARD;
    }
    else
    {
        MilUnexpectedError(hr, L"The render thread failed unexpectedly.");
        pPartition->m_hrStatus = UCEERR_RENDERTHREADFAILURE;
    }
    SetPartitionState(pPartition,
                      PartitionState_BatchPending | PartitionState_ComposePending | PartitionState_RenderPending |
                          PartitionState_PresentPending | PartitionState_Busy,
                      PartitionState_Zombie | PartitionState_ZombieNotify);
}

// 0x7FF4E141CB8 CPartitionManager::HandleZombiePartition
// The partition tells its channels; once that worked the notification is done (the zombie state stays).
void CPartitionManager::HandleZombiePartition(Partition *pPartition)
{
    HRESULT hr = pPartition->NotifyPartitionIsZombie();
    SetPartitionState(pPartition, SUCCEEDED(hr) ? (DWORD)PartitionState_HasWork : (DWORD)PartitionState_Busy, 0);
}

// 0x7FF4E0FF880 CPartitionManager::RegisterPartitionForSurfaceNotification
// Called for batch kind 4 on the partition's thread; a reference on the partition.
HRESULT CPartitionManager::RegisterPartitionForSurfaceNotification(Partition *pPartition)
{
    HRESULT hr = S_OK;
    if (pPartition)
    {
        hr = g_pPartitionManager->m_surfacePartitions.Add(pPartition);
        if (FAILED(hr))
            DoStackCapture(hr, 1469);
        else
            pPartition->AddRef();
    }
    return hr;
}

// 0x7FF4E11A940 CPartitionManager::UnRegisterPartitionForSurfaceNotification
HRESULT CPartitionManager::UnRegisterPartitionForSurfaceNotification(Partition *pPartition)
{
    if (pPartition && g_pPartitionManager->m_surfacePartitions.Remove(pPartition))
        pPartition->Release();
    return S_OK;
}

// 0x7FF4E0FD1F8 CPartitionManager::AttachDxgEvent
// Keeps a duplicate of an event the logical-surface wait also waits on.
HRESULT CPartitionManager::AttachDxgEvent(HANDLE hEvent)
{
    HRESULT hr;
    HANDLE hDuplicate = nullptr;
    SetLastError(0);
    if (!DuplicateHandle(GetCurrentProcess(), hEvent, GetCurrentProcess(), &hDuplicate, 0, FALSE,
                         DUPLICATE_SAME_ACCESS))
    {
        hr = HrFromLastError();
        DoStackCapture(hr, 1440);
    }
    else
    {
        hr = g_pPartitionManager->m_dxgEvents.Add(hDuplicate);
        if (SUCCEEDED(hr))
            hDuplicate = nullptr;
        else
            DoStackCapture(hr, 1442);
    }
    if (hDuplicate)
        CloseHandle(hDuplicate);
    return hr;
}

// 0x7FF4E0FB780 CPartitionManager::ResetDxgEventArray
void CPartitionManager::ResetDxgEventArray()
{
    for (UINT i = m_dxgEvents.GetCount(); i > 0; i--)
        CloseHandle(m_dxgEvents[i - 1]);
    m_dxgEvents.SetCount(0);
    m_dxgEvents.ShrinkToSize(sizeof(HANDLE));
}

// 0x7FF4E0E45DC CPartitionManager::RequestTuningSchemeChange
// Forwarded to the worker (only the vblank scheduler has schemes).
void CPartitionManager::RequestTuningSchemeChange(TUNING_SCHEME scheme, bool fEnable)
{
    CPartitionManager *pManager = g_pPartitionManager;
    if (pManager->m_threads.GetCount())
        pManager->m_threads[0]->RequestTuningSchemeChange(scheme, fEnable);
}

// 0x7FF4E0FB3AC CPartitionManager::GetFeedbackReader
HRESULT CPartitionManager::GetFeedbackReader(CMrowReader<_DWM_TIMING_INFO_EX> **ppReader)
{
    HRESULT hr;
    CPartitionManager *pManager = g_pPartitionManager;
    pManager->m_lock.Enter();
    if (!pManager->m_threads.GetCount())
    {
        hr = WINCODEC_ERR_NOTINITIALIZED;
        DoStackCapture(hr, 180);
    }
    else
    {
        hr = TraceHR(pManager->m_threads[0]->GetFeedbackReader(ppReader), 176);
    }
    pManager->m_lock.Leave();
    return hr;
}

// 0x7FF4E112B14 CPartitionManager::GetComposedEventId
HRESULT CPartitionManager::GetComposedEventId(UINT *pId)
{
    HRESULT hr;
    CPartitionManager *pManager = g_pPartitionManager;
    pManager->m_lock.Enter();
    if (!pManager->m_threads.GetCount())
    {
        hr = WINCODEC_ERR_NOTINITIALIZED;
        DoStackCapture(hr, 209);
    }
    else
    {
        hr = TraceHR(pManager->m_threads[0]->GetComposedEventId(pId), 205);
    }
    pManager->m_lock.Leave();
    return hr;
}
