// docs/CDiagnosticFeedback.md.

#include "CDiagnosticFeedback.h"
#include "CFloatFPU.h"
#include "CFrameInfo.h"
#include "Partition.h"
#include "Registry.h"
#include "EtwEvents.h"

const UINT CDiagnosticFeedback::c_cpuDiagWeight[10] = { 1, 2, 10, 20, 50, 100, 250, 400, 1000, 2000 };
const UINT CDiagnosticFeedback::c_gpuDiagWeight[3] = { 1, 2, 5 };

// 0x7FF4E17DF80: the render time buckets (100 ns): 4 ms .. 10 s.
static const UINT64 c_rgRenderTimeBuckets[11] = {
    40000, 80000, 160000, 320000, 500000, 1000000, 5000000, 10000000, 20000000, 50000000, 100000000,
};

// 0x7FF4E17F670: how far past the late deadline (100 ns): 16 ms .. 4 s, doubling.
static const UINT64 c_rgPastLateBuckets[9] = {
    160000, 320000, 640000, 1280000, 2560000, 5120000, 10240000, 20480000, 40960000,
};

// 0x7FF4E101CC4 CDiagnosticFeedback::CDiagnosticFeedback
CDiagnosticFeedback::CDiagnosticFeedback()
{
    m_cLate = 0;
    m_lastRetiredFrame = 0;
    memset(&m_stats, 0, sizeof(m_stats));
    m_flushInterval = 0;
    m_nextFlush = 0;
    m_cMinFrames = 0;
    m_cpuThreshold = 0;
    m_gpuThreshold = 0;
    m_cpuIntervalThreshold = 0;
    m_gpuIntervalThreshold = 0;
    m_nextCheck = 0;
    m_nextTrace = 0;
    m_throttleInterval = 0;
    m_cGlitchSamples = 0;
    m_glitchSampleDuration = 0;
    // As the original: the records are zeroed after their construction.
    memset(m_glitchRecords, 0, sizeof(m_glitchRecords));
    memset(m_glitchCounts, 0, sizeof(m_glitchCounts));
}

// 0x7FF4E0E4020 CDiagnosticFeedback::Initialize
// The settings are read with fRead false, so they are always the defaults.
void CDiagnosticFeedback::Initialize(UINT64 now, UINT64 start)
{
    UINT value;
    Flush(now);
    ReadAndClampRegUINT(nullptr, L"DiagStatsTimeCheckInterval", 10, 1000000, 21600, &value, false);
    m_flushInterval = 10000000ull * value;
    ReadAndClampRegUINT(nullptr, L"DiagStatsMinFrames", 100, 1000000, 10000, &value, false);
    m_cMinFrames = value;
    ReadAndClampRegUINT(nullptr, L"DiagGlitchSampleCount", 1, 1000, 10, &m_cGlitchSamples, false);
    ReadAndClampRegUINT(nullptr, L"DiagGlitchSampleDuration", 10, 1000000, 10, &value, false);
    m_glitchSampleDuration = 10000000 * value;
    ReadAndClampRegUINT(nullptr, L"CPUGlitchIndexThreshold", 1, 1000000, 2000, &m_cpuThreshold, false);
    ReadAndClampRegUINT(nullptr, L"CPUGlitchIndexThresholdInterval", 1, 1000000, 1000, &m_cpuIntervalThreshold, false);
    ReadAndClampRegUINT(nullptr, L"GPUGlitchIndexThreshold", 1, 1000000, 1000, &m_gpuThreshold, false);
    ReadAndClampRegUINT(nullptr, L"GPUGlitchIndexThresholdInterval", 1, 1000000, 500, &m_gpuIntervalThreshold, false);
    ReadAndClampRegUINT(nullptr, L"DiagDWMResponsivenessThrottleInterval", 0, 1000000, 3600, &value, false);
    m_throttleInterval = 10000000ull * value;
    m_nextFlush = m_flushInterval;
    m_nextCheck = start;
    m_nextTrace = start;
    memset(&m_stats, 0, sizeof(m_stats));
    m_lastRetiredFrame = 0;
    m_cLate = 0;
    for (UINT i = 0; i < ARRAYSIZE(m_glitchRecords); i++)
    {
        m_glitchCounts[i] = 0;
        m_glitchRecords[i].Initialize(m_cGlitchSamples);
    }
}

// 0x7FF4E0C3A44 CDiagnosticFeedback::UpdateLateCount
void CDiagnosticFeedback::UpdateLateCount(UINT cLate)
{
    m_cLate = cLate;
}

// 0x7FF4E0C3CA0 CDiagnosticFeedback::RetireFrame
// A newer frame confirmed more than a compose period after its present: how many periods late.
void CDiagnosticFeedback::RetireFrame(UINT frame, UINT64 period, UINT64 delay)
{
    if (m_lastRetiredFrame < frame && delay > period)
    {
        m_lastRetiredFrame = frame;
        m_cLate = (UINT)(delay / period);
    }
}

// 0x7FF4E0C6EE0 CDiagnosticFeedback::RecordStatistics
void CDiagnosticFeedback::RecordStatistics(CFrameInfo *pFrame, DIAG_MEM_STATS *pStats)
{
    bool fCounted = false;
    for (UINT i = 0; !fCounted; i++)
    {
        if (pFrame->m_renderDuration <= c_rgRenderTimeBuckets[i])
        {
            m_stats.renderTimeHistogram[i]++;
            fCounted = true;
        }
        if (i + 1 >= ARRAYSIZE(c_rgRenderTimeBuckets))
        {
            if (!fCounted)
                m_stats.renderTimeOverflow++;
            break;
        }
    }

    if (pFrame->m_utcRenderEnd > pFrame->m_utcLateDeadline)
    {
        UINT64 pastLate = pFrame->m_utcRenderEnd - pFrame->m_utcLateDeadline;
        fCounted = false;
        for (UINT i = 0; !fCounted; i++)
        {
            if (pastLate <= c_rgPastLateBuckets[i])
            {
                m_glitchCounts[i]++;
                fCounted = true;
            }
            if (i + 1 >= ARRAYSIZE(c_rgPastLateBuckets))
            {
                if (!fCounted)
                    m_glitchCounts[9]++;
                break;
            }
        }
    }

    if (m_cLate)
    {
        m_stats.cLateFrames++;
        if (m_cLate == 1)
            m_glitchCounts[10]++;
        else if (m_cLate == 2)
            m_glitchCounts[11]++;
        else
            m_glitchCounts[12]++;
        m_cLate = 0;
    }

    if (pStats->memoryPercent > m_stats.maxMemoryPercent)
        m_stats.maxMemoryPercent = pStats->memoryPercent;
    if (pStats->value0 > m_stats.maxValue0)
        m_stats.maxValue0 = pStats->value0;
    m_stats.cFrames++;

    if (pFrame->m_utcRenderEnd > m_nextFlush)
        Flush(pFrame->m_utcRenderEnd);
    if (pFrame->m_utcRenderEnd > m_nextCheck)
        CheckResponsiveness(pFrame->m_utcRenderEnd);
}

// 0x7FF4E0D6CF8 CDiagnosticFeedback::CheckResponsiveness
// Every sample duration: the counts of the sample enter their windows; a weighted sum over the threshold (this sample,
// else the windows) reports DWMResponsiveness (at most once per throttle interval) and restarts the windows.
void CDiagnosticFeedback::CheckResponsiveness(UINT64 now)
{
    UINT cpuSample = 0;
    UINT cpuWindow = 0;
    for (UINT i = 0; i < 10; i++)
    {
        m_glitchRecords[i].RecordSample(m_glitchCounts[i]);
        UINT weight = c_cpuDiagWeight[i];
        cpuWindow += weight * m_glitchRecords[i].GetSum();
        cpuSample += m_glitchCounts[i] * weight;
        m_glitchCounts[i] = 0;
    }
    UINT gpuSample = 0;
    UINT gpuWindow = 0;
    for (UINT i = 0; i < 3; i++)
    {
        m_glitchRecords[10 + i].RecordSample(m_glitchCounts[10 + i]);
        UINT weight = c_gpuDiagWeight[i];
        gpuSample += m_glitchCounts[10 + i] * weight;
        gpuWindow += m_glitchRecords[10 + i].GetSum() * weight;
        m_glitchCounts[10 + i] = 0;
    }

    ResponsivenessReason reason;
    bool fCpu;
    bool fGpu;
    if (cpuSample > m_cpuIntervalThreshold || gpuSample > m_gpuIntervalThreshold)
    {
        reason = ResponsivenessReason_Interval;
        fCpu = cpuSample > m_cpuIntervalThreshold;
        fGpu = gpuSample > m_gpuIntervalThreshold;
    }
    else if (cpuWindow > m_cpuThreshold || gpuWindow > m_gpuThreshold)
    {
        reason = ResponsivenessReason_Accumulated;
        fCpu = cpuWindow > m_cpuThreshold;
        fGpu = gpuWindow > m_gpuThreshold;
    }
    else
    {
        m_nextCheck = now + m_glitchSampleDuration;
        return;
    }

    int diagnosis = fCpu ? ResponsivenessDiagnosis_Cpu : ResponsivenessDiagnosis_None;
    if (fGpu)
        diagnosis = 3 - (diagnosis != ResponsivenessDiagnosis_Cpu);
    if (now > m_nextTrace)
    {
        TraceDWMResponsiveness(reason, (ResponsivenessDiagnosis)diagnosis);
        m_nextTrace += m_throttleInterval;
    }
    m_stats.cResponsivenessEvents++;
    for (UINT i = 0; i < ARRAYSIZE(m_glitchRecords); i++)
        m_glitchRecords[i].Reset();
    m_nextCheck = now + m_glitchSampleDuration;
}

// 0x7FF4E0E37A0 CDiagnosticFeedback::Flush
// Reports the counters when enough frames were seen, then starts the next period.
void CDiagnosticFeedback::Flush(UINT64 now)
{
    if (m_stats.cFrames > m_cMinFrames)
    {
        m_stats.duration = now + m_flushInterval - m_nextFlush;
        TraceDiagStats(&m_stats);
        memset(&m_stats, 0, sizeof(m_stats));
    }
    m_nextFlush += m_flushInterval;
}

// 0x7FF4E146EEC CDiagnosticFeedback::TraceDiagStats
// A 64-bit counter through float (signed conversion plus 2^64), rounded as the binary inlines it.
static int RoundCounter(UINT64 value)
{
    float f = static_cast<float>(static_cast<__int64>(value));
    if (static_cast<__int64>(value) < 0)
        f += 18446744073709551616.0f;
    UINT bits;
    memcpy(&bits, &f, sizeof(bits));
    return (bits & 0x7FFFFFFF) > 0x497FFFF0 ? CFloatFPU::LargeRound(f) : CFloatFPU::SmallRound(f);
}

// DesktopWindowManager_DiagStats: the counters as rates per 1000 s of frames, the frame count in tens of thousands, the period in hours.
void CDiagnosticFeedback::TraceDiagStats(_DIAGSTATS *pStats)
{
    if (!EventEnabled(Microsoft_Windows_DesktopWindowManager_DiagHandle, &DesktopWindowManager_DiagStats))
        return;

    int cFrames = RoundCounter(pStats->cFrames / 10000);
    int hours = RoundCounter(pStats->duration / 36000000000ull);
    UINT rgRates[13];
    const UINT64 *pCounter = pStats->renderTimeHistogram;
    for (UINT i = 0; i < 13; i++)
        rgRates[i] = static_cast<UINT>((10000000 * pCounter[i]) / pStats->cFrames);

    if (EtwDiagEnabled(DesktopWindowManager_DiagStats))
    {
        Template_qqqqqqqqqqqqqqqqqqq(Microsoft_Windows_DesktopWindowManager_DiagHandle, &DesktopWindowManager_DiagStats, rgRates[0], rgRates[1], rgRates[2],
                                     rgRates[3], rgRates[4], rgRates[5], rgRates[6], rgRates[7], rgRates[8], rgRates[9], rgRates[10], rgRates[11], rgRates[12],
                                     pStats->reserved68, pStats->cResponsivenessEvents, pStats->maxMemoryPercent, pStats->maxValue0, cFrames, hours);
    }
}

// 0x7FF4E147168 CDiagnosticFeedback::TraceDWMResponsiveness
void CDiagnosticFeedback::TraceDWMResponsiveness(ResponsivenessReason reason, ResponsivenessDiagnosis diagnosis)
{
    if (EtwDiagEnabled(DesktopWindowManager_DWMResponsiveness))
        Template_qq(Microsoft_Windows_DesktopWindowManager_DiagHandle, &DesktopWindowManager_DWMResponsiveness, reason, diagnosis);
}
