#pragma once

// docs/CPartitionManager.md: the process's partition scheduler (g_pPartitionManager). Partitions with work are in the
// active list; the worker (one scheduler object, or partition threads) takes work with GetWork. Every state change of
// a partition goes through SetPartitionState under the manager's lock. The composition event (+0xB0) wakes the worker.

#include "CCriticalSection.h"
#include "DynArray.h"
#include "Partition.h"
#include "milcore.h"
#include "CPartitionThread.h"

class CMilCommandBatch;

class CPartitionManager
{
public:
    DECLARE_PROCESS_HEAP_DELETE

    static HRESULT Create(int priority, void *hDxEvent, MilScheduleType::Enum scheduleType,
                          CPartitionManager **ppManager);

    CPartitionManager();
    ~CPartitionManager();

    void Shutdown();
    HRESULT UpdateSchedulerSettings(int priority, MilScheduleType::Enum scheduleType);
    HRESULT UpdateSchedulerType(MilScheduleType::Enum scheduleType);
    HRESULT CreateWorkerThread(int priority);
    void ThreadStopped(CPartitionThread *pThread);

    WorkType GetWork(Partition **ppPartition);
    void RetrievePendingBatches(Partition *pPartition);
    void CompleteProcessing(Partition *pPartition);
    void ScheduleCompositionPass(Partition *pPartition);
    void ScheduleRenderingPass(Partition *pPartition);
    bool ScheduleBatchProcessing(Partition *pPartition, CMilCommandBatch *pBatch);
    void SchedulePresentAndCompleteProcessing(Partition *pPartition);
    void ZombifyPartitionAndCompleteProcessing(Partition *pPartition, HRESULT hr);
    void HandleZombiePartition(Partition *pPartition);
    void ScheduleLogicalSurfaceUpdateAndRender(DWORD dwMilliseconds);
    DWORD WaitForWork(UINT cHandles, const HANDLE *prgHandles);
    void ScheduleTrim();

    HRESULT RegisterPartitionForSurfaceNotification(Partition *pPartition);
    HRESULT UnRegisterPartitionForSurfaceNotification(Partition *pPartition);
    HRESULT AttachDxgEvent(HANDLE hEvent);
    void ResetDxgEventArray();
    void RequestTuningSchemeChange(TUNING_SCHEME scheme, bool fEnable);
    HRESULT GetFeedbackReader(CMrowReader<_DWM_TIMING_INFO_EX> **ppReader);
    HRESULT GetComposedEventId(UINT *pId);

private:
    HRESULT Initialize(int priority, void *hDxEvent, MilScheduleType::Enum scheduleType);
    void SetPartitionState(Partition *pPartition, DWORD clear, DWORD set);
    void ActivateDeferredPartitions(DWORD flags);
    void StopWorkerThreads();
    void ReleaseSchedulerResources();
    void ReleasePartitions();

public:
    LIST_ENTRY m_activePartitions;                  // +0x00 through Partition::m_link; a reference on each
    CCriticalSection m_lock;                        // +0x10
    bool m_fStopping;                               // +0x40 StopWorkerThreads: GetWork returns WorkType_None
    DynArray<CPartitionThread *, 0> m_threads;      // +0x48 the worker (one scheduler, or partition threads)
    DynArray<Partition *, 0> m_surfacePartitions;   // +0x68 a reference on each; woken by the DX events
    DynArray<HANDLE, 0> m_dxgEvents;                // +0x88 duplicated (AttachDxgEvent)
    HANDLE m_hTimer;                                // +0xA8 MilScheduleType::Timer: 1 ms periodic waitable timer
    HANDLE m_hCompositionEvent;                     // +0xB0 auto-reset; SetEvent when work is scheduled
    HANDLE m_hDxEvent;                              // +0xB8 duplicated from MilCompositionEngine_InitializePartitionManager
    HANDLE m_rgWaitHandles[2];                      // +0xC0 the timer scheduler's wait: the event, the timer
    UINT m_cWaitHandles;                            // +0xD0
    int m_priority;                                 // +0xD4 the workers' thread priority (0x7FFFFFFF: none yet)
    MilScheduleType::Enum m_scheduleType;           // +0xD8
    UINT m_cTrimPasses;                             // +0xDC OpenDWM: WaitForWork's passes to come
    DWORD m_dwTrimDue;                              // +0xE0 OpenDWM: the GetTickCount of the first
};
static_assert(offsetof(CPartitionManager, m_lock) == 0x10, "CPartitionManager layout");
static_assert(offsetof(CPartitionManager, m_fStopping) == 0x40, "CPartitionManager layout");
static_assert(offsetof(CPartitionManager, m_threads) == 0x48, "CPartitionManager layout");
static_assert(offsetof(CPartitionManager, m_surfacePartitions) == 0x68, "CPartitionManager layout");
static_assert(offsetof(CPartitionManager, m_dxgEvents) == 0x88, "CPartitionManager layout");
static_assert(offsetof(CPartitionManager, m_hTimer) == 0xA8, "CPartitionManager layout");
static_assert(offsetof(CPartitionManager, m_hCompositionEvent) == 0xB0, "CPartitionManager layout");
static_assert(offsetof(CPartitionManager, m_rgWaitHandles) == 0xC0, "CPartitionManager layout");
static_assert(offsetof(CPartitionManager, m_scheduleType) == 0xD8, "CPartitionManager layout");
static_assert(sizeof(CPartitionManager) == 0xE8, "CPartitionManager layout");

extern CPartitionManager *g_pPartitionManager;      // 0x7FF4E189130
