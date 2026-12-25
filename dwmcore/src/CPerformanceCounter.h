#pragma once

// docs/CPerformanceCounter.md: a rate counter (events per second over windows of at least m_uMinimumPeriodMs). The
// binary has one instance, g_addedRectStatistics (0x7FF4E1891D0); callers add to m_cEvents directly.

#include "dwmcore.h"

class CPerformanceCounter
{
public:
    explicit CPerformanceCounter(UINT uMinimumPeriodMs);

    static void Initialize();
    UINT GetCurrentRate();

    void AddEvents(UINT c) { m_cEvents += c; }

    UINT m_uMinimumPeriodMs;        // +0x00
    LARGE_INTEGER m_qpcLastSample;  // +0x08
    UINT m_cEvents;                 // +0x10 events since the last sample
    UINT m_uCurrentRate;            // +0x14 the last rate computed

    static BOOL s_qpcSupported;             // 0x7FF4E18FA50
    static LARGE_INTEGER s_qpcFrequency;    // 0x7FF4E195308
};
static_assert(offsetof(CPerformanceCounter, m_cEvents) == 0x10, "CPerformanceCounter layout");

extern CPerformanceCounter g_addedRectStatistics;      // 0x7FF4E1891D0
