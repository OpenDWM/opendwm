// docs/CPartitionScheduler.md.

#include "CPartitionScheduler.h"
#include "MilMath.h"
#include "milcore.h"
#include "Instrumentation.h"

static const HRESULT s_rgQpcIgnore[] = { MILERR_QPC_TIME_WENT_BACKWARD };    // 0x7FF4E1823DC

static HRESULT TraceQpcHR(HRESULT hr, UINT line)
{
    if (FAILED(hr))
        MilInstrumentationCheckHR(MILINSTRUMENTATION_STACKCAPTURE, s_rgQpcIgnore, ARRAYSIZE(s_rgQpcIgnore), hr, line);
    return hr;
}

// 0x7FF4E1016EC CPartitionScheduler::CPartitionScheduler
// The other fields are zero (the object is allocated zeroed) until Initialize.
CPartitionScheduler::CPartitionScheduler(CPartitionManager *pManager, int priority)
    : CPartitionThread(pManager, priority)
{
    m_qpcFrequency = 1;
    m_schedulerType = MilScheduleType::Thread;
}

// 0x7FF4E11A540 CPartitionScheduler::~CPartitionScheduler
CPartitionScheduler::~CPartitionScheduler()
{
}

// 0x7FF4E101E38 CPartitionScheduler::Initialize
HRESULT CPartitionScheduler::Initialize()
{
    m_elapsed = 0;
    m_utcStart = 0;
    m_cPresented = 0;
    m_utcNow = 0;
    m_qpcStart = 0;
    m_qpcNow = 0;
    m_qpcPrevious = 0;
    m_qpcFrequency = 1;
    SetLastError(0);
    if (!QueryPerformanceFrequency(reinterpret_cast<LARGE_INTEGER *>(&m_qpcFrequency)))
        return TraceQpcHR(HrFromLastError(), 66);
    SetLastError(0);
    if (!QueryPerformanceCounter(reinterpret_cast<LARGE_INTEGER *>(&m_qpcStart)))
        return TraceQpcHR(HrFromLastError(), 68);
    m_qpcNow = m_qpcStart;
    HRESULT hr = GetAbsoluteTime(&m_utcNow);
    if (FAILED(hr))
        return TraceQpcHR(hr, 72);
    m_elapsed = 0;
    m_utcStart = m_utcNow;
    return hr;
}

// 0x7FF4E0B2848 CPartitionScheduler::UpdateTimes
HRESULT CPartitionScheduler::UpdateTimes()
{
    UINT64 now;
    HRESULT hr = GetAbsoluteTime(&now);
    if (FAILED(hr))
    {
        TraceQpcHR(hr, 142);
    }
    else
    {
        m_utcNow = now;
        m_elapsed = now - m_utcStart;
    }
    return hr;
}

// 0x7FF4E144028 CPartitionScheduler::ResetStartTime
HRESULT CPartitionScheduler::ResetStartTime()
{
    HRESULT hr = GetAbsoluteTime(&m_utcStart);
    if (FAILED(hr))
    {
        TraceQpcHR(hr, 164);
    }
    else
    {
        m_elapsed = 0;
        m_utcNow = m_utcStart;
    }
    return hr;
}

// 0x7FF4E0B2010 CPartitionScheduler::GetQPCTime
// A counter that went backwards is refused (MILERR_QPC_TIME_WENT_BACKWARD; *pQpc stays the last sample).
HRESULT CPartitionScheduler::GetQPCTime(UINT64 *pQpc)
{
    *pQpc = m_qpcNow;
    LARGE_INTEGER counter;
    SetLastError(0);
    if (!QueryPerformanceCounter(&counter))
        return TraceQpcHR(HrFromLastError(), 191);
    UINT64 now = (UINT64)counter.QuadPart;
    if (now < m_qpcNow)
    {
        m_cQpcWentBackward++;
        return TraceQpcHR(MILERR_QPC_TIME_WENT_BACKWARD, 201);
    }
    m_qpcPrevious = m_qpcNow;
    m_qpcNow = now;
    *pQpc = now;
    return S_OK;
}

// 0x7FF4E0B2890 CPartitionScheduler::GetAbsoluteTime
// The time of the last good QPC sample, even when this one failed.
HRESULT CPartitionScheduler::GetAbsoluteTime(UINT64 *pTime)
{
    UINT64 qpc;
    HRESULT hr = GetQPCTime(&qpc);
    if (FAILED(hr))
        TraceQpcHR(hr, 95);
    QPCToUTCTime(&m_qpcNow, pTime);
    return hr;
}

// 0x7FF4E0B28E0 CPartitionScheduler::QPCToUTCTime
void CPartitionScheduler::QPCToUTCTime(const UINT64 *pQpc, UINT64 *pUtc)
{
    *pUtc = ConvertTime(*pQpc - m_qpcStart, m_qpcFrequency, 10000000);
    *pUtc = m_utcStart + *pUtc;
}

// 0x7FF4E0B3990 CPartitionScheduler::UTCToQPCTime
void CPartitionScheduler::UTCToQPCTime(const UINT64 *pUtc, UINT64 *pQpc)
{
    *pQpc = ConvertTime(*pUtc - m_utcStart, 10000000, m_qpcFrequency);
    *pQpc = m_qpcStart + *pQpc;
}
