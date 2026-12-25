#pragma once

// docs/CPartitionThread.md: a worker thread of CPartitionManager (MilScheduleType::Thread): it takes work from
// GetWork and composes, presents or retires the partition. CPartitionScheduler and CPartitionVerticalBlankScheduler
// derive from it and replace or extend the loop.

#include "WPF.h"
#include "milcore.h"

class CPartitionManager;
class Partition;
template <typename T> class CMrowReader;
struct _DWM_TIMING_INFO_EX;

// The tuning schemes (CTuningParameters): 0 the default, 1 "MoveSize", 2 "Video".
enum TUNING_SCHEME
{
    TUNING_SCHEME_DEFAULT = 0,
    TUNING_SCHEME_MOVESIZE = 1,
    TUNING_SCHEME_VIDEO = 2,
};

class CPartitionThread
{
public:
    DECLARE_PROCESS_HEAP_DELETE

    CPartitionThread(CPartitionManager *pManager, int priority);

    // Vtable (CPartitionThread::`vftable' 0x7FF4E17A900).
    virtual HRESULT Initialize() { return S_OK; }                                   // +0x00 0x7FF4E0B44A8
    virtual ~CPartitionThread();                                                    // +0x08
    virtual HRESULT GetFeedbackReader(CMrowReader<_DWM_TIMING_INFO_EX> **ppReader); // +0x10
    virtual void RequestTuningSchemeChange(TUNING_SCHEME scheme, bool fEnable)     // +0x18 0x7FF4E0B44CC
    {
        UNREFERENCED_PARAMETER(scheme);
        UNREFERENCED_PARAMETER(fEnable);
    }
    virtual HRESULT GetComposedEventId(UINT *pId)                                   // +0x20 0x7FF4E0B44A8
    {
        UNREFERENCED_PARAMETER(pId);
        return S_OK;
    }
protected:
    virtual DWORD Run();                                                            // +0x28

public:
    HRESULT StartThread();
    HANDLE GetThreadHandle() const { return m_hThread; }

protected:
    static DWORD WINAPI ThreadMain(void *pv);
    void RenderPartition(Partition *pPartition);
    void PresentPartition(Partition *pPartition);

public:
    HANDLE m_hThread;                   // +0x08 closed by CPartitionManager::StopWorkerThreads
    DWORD m_threadId;                   // +0x10
    int m_priority;                     // +0x14 SetThreadPriority
    CPartitionManager *m_pManager;      // +0x18
};
static_assert(offsetof(CPartitionThread, m_pManager) == 0x18, "CPartitionThread layout");
static_assert(sizeof(CPartitionThread) == 0x20, "CPartitionThread layout");
