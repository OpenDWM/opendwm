// docs/CPerformanceCounter.md

#include "CPerformanceCounter.h"

BOOL CPerformanceCounter::s_qpcSupported;
LARGE_INTEGER CPerformanceCounter::s_qpcFrequency;

// 0x7FF4E1073CC sub_7FF4E1073CC (static initializer)
CPerformanceCounter g_addedRectStatistics(1000);

// 0x7FF4E1073E0 CPerformanceCounter::CPerformanceCounter
CPerformanceCounter::CPerformanceCounter(UINT uMinimumPeriodMs)
{
    m_uMinimumPeriodMs = uMinimumPeriodMs;
    if (s_qpcSupported)
        QueryPerformanceCounter(&m_qpcLastSample);
    m_uCurrentRate = 0;
    m_cEvents = 0;
}

// 0x7FF4E154A38 CPerformanceCounter::Initialize
void CPerformanceCounter::Initialize()
{
    s_qpcSupported = QueryPerformanceFrequency(&s_qpcFrequency);
}

// 0x7FF4E154A5C CPerformanceCounter::GetCurrentRate
// Publishes a new rate once more than m_uMinimumPeriodMs have passed since the last sample.
UINT CPerformanceCounter::GetCurrentRate()
{
    if (!s_qpcSupported)
        return m_uCurrentRate;

    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    LONGLONG ms = 1000 * (now.QuadPart - m_qpcLastSample.QuadPart) / s_qpcFrequency.QuadPart;
    if (ms <= (LONGLONG)m_uMinimumPeriodMs)
        return m_uCurrentRate;

    m_qpcLastSample = now;
    UINT rate = (UINT)((ULONGLONG)(1000 * m_cEvents) / (ULONGLONG)ms);
    m_cEvents = 0;
    m_uCurrentRate = rate;
    return rate;
}
