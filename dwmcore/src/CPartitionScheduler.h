#pragma once

// docs/CPartitionScheduler.md: the clock of the timed schedulers (MilScheduleType::Timer, and the base of the vblank
// scheduler): QueryPerformanceCounter converted to a 100 ns "UTC" time since the scheduler started.

#include "CPartitionThread.h"

class CPartitionScheduler : public CPartitionThread
{
public:
    CPartitionScheduler(CPartitionManager *pManager, int priority);
    ~CPartitionScheduler() override;

    // Vtable (CPartitionScheduler::`vftable' 0x7FF4E176520): CPartitionThread's, then:
    HRESULT Initialize() override;                  // +0x00
protected:
    virtual HRESULT UpdateTimes();                  // +0x30
    virtual HRESULT ResetStartTime();               // +0x38

    HRESULT GetQPCTime(UINT64 *pQpc);
    HRESULT GetAbsoluteTime(UINT64 *pTime);
    void QPCToUTCTime(const UINT64 *pQpc, UINT64 *pUtc);
    void UTCToQPCTime(const UINT64 *pUtc, UINT64 *pQpc);

public:
    UINT64 m_utcStart;                  // +0x20 the clock's origin
    UINT64 m_utcNow;                    // +0x28 at the last UpdateTimes
    UINT64 m_elapsed;                   // +0x30 m_utcNow - m_utcStart
    UINT64 m_cPresented;                // +0x38 frames presented (the vblank scheduler)
    UINT64 m_qpcStart;                  // +0x40
    UINT64 m_qpcNow;                    // +0x48 the last QPC sample
    UINT64 m_qpcPrevious;               // +0x50
    UINT64 m_qpcFrequency;              // +0x58
    UINT m_schedulerType;               // +0x60 MilScheduleType (FRAME_TIME_INFO::m_schedulerType)
    UINT m_cQpcWentBackward;            // +0x64
};
static_assert(offsetof(CPartitionScheduler, m_utcStart) == 0x20, "CPartitionScheduler layout");
static_assert(offsetof(CPartitionScheduler, m_cPresented) == 0x38, "CPartitionScheduler layout");
static_assert(offsetof(CPartitionScheduler, m_qpcFrequency) == 0x58, "CPartitionScheduler layout");
static_assert(offsetof(CPartitionScheduler, m_schedulerType) == 0x60, "CPartitionScheduler layout");
static_assert(sizeof(CPartitionScheduler) == 0x68, "CPartitionScheduler layout");
