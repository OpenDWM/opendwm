#pragma once

// docs/CScheduleStatistics.md: the vblank scheduler's sliding windows over the retired frames (CPartitionVerticalBlank-
// Scheduler +0x5118): which frames finished early, over budget, late or glitched (CBitRecord), and the time
// statistics. CTuningParameters::AdjustRate reads the windows.

#include "CBitRecord.h"
#include "CStatistics.h"

class CFrameInfo;

class CScheduleStatistics
{
public:
    CScheduleStatistics();
    ~CScheduleStatistics();

    HRESULT Initialize(UINT cSamples);
    HRESULT Reset();
    HRESULT RecordSample(const CFrameInfo *pFrame);
    HRESULT CheckAndRecordGlitch(const CFrameInfo *pFrame, const CFrameInfo *pCurrent, const UINT64 &qpcFrequency,
                                 const UINT64 &qpcRefreshPeriod, bool *pfGlitch);
    void Trace();
    void TraceGlitch(UINT cDisplays, const CFrameInfo *pFrame, const UINT64 &qpcFrequency,
                     const UINT64 &qpcRefreshPeriod);
    void TraceGlitchRecoveryAttempt(UINT64 cRefresh);

    UINT m_cWindow;                             // +0x00 the window size (the tuning's SampleCount)
    UINT64 m_cSamples;                          // +0x08 frames recorded since the last Reset
    CBitRecord m_early;                         // +0x10 rendered before the early deadline
    CBitRecord m_overBudget;                    // +0x30 rendered after the budget deadline
    CBitRecord m_late;                          // +0x50 rendered after the late deadline
    CBitRecord m_glitch;                        // +0x70 displayed later than planned
    UINT64 m_cGlitches;                         // +0x90 (published as cFramesLate)
    CStatistics<unsigned __int64> m_renderDuration;     // +0x098
    CStatistics<unsigned __int64> m_displayDelay;       // +0x118
    CStatistics<unsigned __int64> m_vblankDelta;        // +0x198
    CStatistics<unsigned __int64> m_startLateness;      // +0x218
    CStatistics<unsigned __int64> m_pastEarly;          // +0x298 how far past the early deadline
    CStatistics<unsigned __int64> m_pastBudget;         // +0x318
    CStatistics<unsigned __int64> m_pastLate;           // +0x398
};
static_assert(offsetof(CScheduleStatistics, m_early) == 0x10, "CScheduleStatistics layout");
static_assert(offsetof(CScheduleStatistics, m_glitch) == 0x70, "CScheduleStatistics layout");
static_assert(offsetof(CScheduleStatistics, m_cGlitches) == 0x90, "CScheduleStatistics layout");
static_assert(offsetof(CScheduleStatistics, m_renderDuration) == 0x98, "CScheduleStatistics layout");
static_assert(offsetof(CScheduleStatistics, m_pastLate) == 0x398, "CScheduleStatistics layout");
static_assert(sizeof(CScheduleStatistics) == 0x418, "CScheduleStatistics layout");
