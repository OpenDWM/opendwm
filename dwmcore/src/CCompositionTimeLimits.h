#pragma once

// docs/CCompositionTimeLimits.md: watches the share of time the composition spends rendering. Per check interval
// (15 s), an interval counts as exceeded when the render time is both above a per-frame threshold and above a share
// of the interval; too many exceeded intervals in the window set m_fExceeded, which the next frame hands the
// composition (FRAME_TIME_INFO::m_fTimeLimitExceeded: the CompositionTimeExceeded notification). Fixed defaults (the
// registry names exist but are not read).

#include "CBitRecord.h"

class CCompositionTimeLimits
{
public:
    CCompositionTimeLimits();

    void Initialize(UINT64 start);
    void CheckTimes(UINT64 now, UINT64 renderDuration, UINT64 cFrames);

    UINT64 m_totalRenderTime;           // +0x00 render durations below 30 s, summed
    UINT64 m_nextCheck;                 // +0x08
    UINT64 m_cFramesAtCheck;            // +0x10
    UINT64 m_renderTimeAtCheck;         // +0x18
    CBitRecord m_exceeded;              // +0x20 the exceeded intervals
    bool m_fExceeded;                   // +0x40 consumed by the next frame
    UINT64 m_checkInterval;             // +0x48 "CompositionExceeded_TimeCheckInterval" (ms in the registry)
    UINT64 m_composeTimeThreshold;      // +0x50 "CompositionExceeded_ComposeTimeThreshold" per frame (100 ms)
    UINT m_cTotalPeriods;               // +0x58 "CompositionExceeded_TotalPeriods": the window (8)
    UINT m_cMaxExceededPeriods;         // +0x5C "CompositionExceeded_MaxExceededPeriods" (3)
    float m_percentThreshold;           // +0x60 "CompositionExceeded_PercentCompositionTimeThreshold" (0.35)
};
static_assert(offsetof(CCompositionTimeLimits, m_exceeded) == 0x20, "CCompositionTimeLimits layout");
static_assert(offsetof(CCompositionTimeLimits, m_fExceeded) == 0x40, "CCompositionTimeLimits layout");
static_assert(offsetof(CCompositionTimeLimits, m_percentThreshold) == 0x60, "CCompositionTimeLimits layout");
static_assert(sizeof(CCompositionTimeLimits) == 0x68, "CCompositionTimeLimits layout");
