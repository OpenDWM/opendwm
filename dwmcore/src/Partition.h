#pragma once

// docs/Partition.md: the scheduler's view of a composition (CComposition +0x10). CPartitionManager keeps the partitions
// with work in its active list and changes their state flags; the worker threads drive them through this vtable.

#include "WPF.h"
#include <dxgi.h>

class CPartitionManager;
class CMilCommandBatch;
struct FRAME_TIME_INFO;
struct DIAG_MEM_STATS;

// Partition+0x1C. The "has work" bits (0xAF) keep a partition in the manager's active list.
enum PartitionState : DWORD
{
    PartitionState_BatchPending     = 0x01,     // batches queued (ScheduleBatchProcessing)
    PartitionState_ComposePending   = 0x02,     // a composition pass is wanted (ScheduleCompositionPass)
    PartitionState_RenderPending    = 0x04,     // picked by GetWork as render work
    PartitionState_PresentPending   = 0x08,     // picked by GetWork as present work
    PartitionState_InActiveList     = 0x10,
    PartitionState_Busy             = 0x20,     // a worker owns it
    PartitionState_Zombie           = 0x40,     // failed for good: batches are refused, Compose zombifies
    PartitionState_ZombieNotify     = 0x80,     // the failure has not been handled yet (GetWork's zombie work)
    PartitionState_HasWork          = 0xAF,
};

// What CPartitionManager::GetWork hands a worker.
enum WorkType
{
    WorkType_None = 0,          // stop
    WorkType_Render = 1,
    WorkType_Present = 2,
    WorkType_Zombie = 3,
};

// The DIAG_MEM_STATS the composition keeps for the diagnostics (CComposition +0x1F0).
struct DIAG_MEM_STATS
{
    UINT value0;                // +0x00 (not set in this binary) the largest is kept by CDiagnosticFeedback
    UINT memoryPercent;         // +0x04 the process's share of the physical memory (CCrossThreadComposition)
};

class Partition
{
public:
    DECLARE_PROCESS_HEAP_DELETE

    Partition() : m_hrStatus(S_OK), m_state(0)
    {
        m_link.Flink = nullptr;
        m_link.Blink = nullptr;
    }

    // Vtable (CComposition::`vftable'{for `Partition'} 0x7FF4E176250).
    virtual ULONG AddRef() = 0;                                                             // +0x00
    virtual ULONG Release() = 0;                                                            // +0x08
    virtual ~Partition() {}                                                                 // +0x10
    virtual HRESULT Compose(bool *pfPresent, FRAME_TIME_INFO *pFrameTime) = 0;              // +0x18
    virtual HRESULT WaitForVBlank() = 0;                                                    // +0x20
    virtual bool ForceNewDisplayState() = 0;                                                // +0x28
    virtual HRESULT CheckDeviceState() = 0;                                                 // +0x30
    virtual HRESULT Present(CPartitionManager *pManager, FRAME_TIME_INFO *pFrameTime) = 0;  // +0x38
    virtual void FlushChannels(bool fAll) = 0;                                              // +0x40
    virtual HRESULT GetDesktopPresentStatistics(UINT *pcDisplays, DXGI_FRAME_STATISTICS *pStats) = 0;   // +0x48
    virtual HRESULT GetDesktopLastPresentCount(UINT *pcDisplays, UINT *pPresentCounts) = 0;             // +0x50
    virtual HRESULT GetDesktopNumberOfDisplays(UINT *pcDisplays) = 0;                       // +0x58
    virtual void GetDesktopStats(DIAG_MEM_STATS **ppStats) = 0;                             // +0x60
    virtual void UsePresentHistory(bool fUse) = 0;                                          // +0x68
    virtual HRESULT NotifyPartitionIsZombie() = 0;                                          // +0x70
    virtual void EnqueueBatch(CMilCommandBatch *pBatch) = 0;                                // +0x78
    virtual int GetCompositionDeviceState() = 0;                                            // +0x80 MilCompositionDeviceState
    virtual HRESULT ProcessPostPresent() = 0;                                               // +0x88
    virtual void Reset() {}                                                                 // +0x90 0x7FF4E0B44CC
    virtual void ActivatePendingBatches() = 0;                                              // +0x98
    virtual void ProcessPostCompose(LIST_ENTRY *pUnusedTokens) = 0;                         // +0xA0

    bool HasState(DWORD flags) const { return (m_state & flags) != 0; }

private:
    friend class CPartitionManager;
    void ClearStateFlags(DWORD flags);
    void SetStateFlags(DWORD flags);

public:
    LIST_ENTRY m_link;          // +0x08 CPartitionManager's active list
    HRESULT m_hrStatus;         // +0x18 the failure of a zombie; FlushChannels signals it to the flushing channels
    DWORD m_state;              // +0x1C PartitionState
};
static_assert(offsetof(Partition, m_link) == 0x08, "Partition layout");
static_assert(offsetof(Partition, m_hrStatus) == 0x18, "Partition layout");
static_assert(offsetof(Partition, m_state) == 0x1C, "Partition layout");
static_assert(sizeof(Partition) == 0x20, "Partition layout");

// 0x7FF4E0B113C: a 1024-entry ring of (kind | value) words, a debugging aid of the partition code.
void PartitionManagerLog(DWORD kind, DWORD value);
extern volatile LONG g_PartitionManagerLogIndex;    // 0x7FF4E189044
extern DWORD g_PartitionManagerLog[1024];           // 0x7FF4E18B5E0
