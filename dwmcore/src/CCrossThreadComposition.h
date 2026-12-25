#pragma once

// docs/CCrossThreadComposition.md: the composition of a connection whose batches are processed on the partition's
// thread. The submitting threads push batches onto a lock-free list (EnqueueBatch, through
// CPartitionManager::ScheduleBatchProcessing); the frame takes them in submission order (OnBeginComposition). After the
// frame it answers round trips, keeps the dependent partitions and the memory report up to date.

#include "CComposition.h"

class CCrossThreadComposition : public CComposition
{
public:
    static HRESULT Create(MilMarshalType::Enum marshalType, IMilRedirectedGDISurfaceManager *pSurfaceManager,
                          CWindowManager *pWindowManager, CWindowManager *pHostWindowManager,
                          CCrossThreadComposition **ppComposition);

    CCrossThreadComposition(MilMarshalType::Enum marshalType, IMilRedirectedGDISurfaceManager *pSurfaceManager,
                            CWindowManager *pWindowManager, CWindowManager *pHostWindowManager);
    ~CCrossThreadComposition() override;

    // Vtable {for CMILRefCountBase} 0x7FF4E176100.
    void ScheduleCompositionPass() override;                    // +0x18
    HRESULT OnBeginComposition() override;                      // +0x20
    HRESULT OnEndComposition() override;                        // +0x28
    void OnShutdownComposition() override;                      // +0x30
    HRESULT OnZombieComposition() override;                     // +0x38
    HRESULT ProcessPresentHistory() override;                   // +0x40

    // Vtable {for Partition} 0x7FF4E176150.
    void EnqueueBatch(CMilCommandBatch *pBatch) override;       // +0x78
    void Reset() override;                                      // +0x90
    void ActivatePendingBatches() override;                     // +0x98

    // IMilBatchDevice (vtable 0x7FF4E17E798)
    HRESULT SubmitBatch(CMilCommandBatch **ppBatch) override;

protected:
    void ReleasePendingBatches();
    void GetPendingBatches();
    HRESULT ProcessBatches(bool fProcess);

private:
    void DbgInitialize();
    void DbgEndPerformanceDataCollection(LARGE_INTEGER qpcStart);
    void TryReleaseNonResidentVideoMemoryResources();
    void CheckCompositionTimeExceeded();
    bool ProcessRoundTripRequest();
    HRESULT ProcessMemoryUsage();
    BOOL GetProcessMemoryInfoInternal(HANDLE hProcess, UINT64 *pcbWorkingSet);
    void BeginKernelFrame();            // PORT10: not in the original (platform/KernelFrame.h)

public:
    // The original's m_queue is at +0x310; OpenDWM's CComposition is larger, and the offsets below it are not kept.
    SLIST_HEADER m_queue;               // batches from the client threads (InterlockedPushEntrySList)
    SLIST_ENTRY *m_pPending;            // the batches taken from the queue, oldest first
    UINT m_lastMemoryPercent;           // the last MemoryUsage notification's
    UINT64 m_utcLastMemoryCheck;        // every 5 s
    UINT64 m_utcLastVideoMemoryRelease; // every 900 s
    UINT m_cDbgFrames;                  // with CMediaControl: frames since the last report
    LARGE_INTEGER m_qpcDbgLastReport;
    LARGE_INTEGER m_qpcDbgFrameStart;
    LONGLONG m_dbgComposeTime;          // ms composing since the last report
    // PORT10: OpenDWM's (EnqueueBatch, ProcessBatchesThrough).
    UINT64 m_sequence;                  // the last batch's sequence number (under the manager's lock)
    HRESULT m_hrOrdered;                // a failure of a batch processed in the kernel's order, for the frame

    // PORT10: the batches up to the one numbered sequence, now (KernelFrame: its DWM batch header in the kernel's list).
    static void ProcessBatchesThrough(CComposition *pComposition, UINT64 sequence);
};
