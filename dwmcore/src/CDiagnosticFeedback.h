#pragma once

// docs/CDiagnosticFeedback.md: the vblank scheduler's diagnostics for the Diagnostics provider
// (Microsoft-Windows-DesktopWindowManager-Diag): histograms of the render times, how far frames missed their late
// deadline (the "CPU glitch index") and how many presents were outstanding (the "GPU glitch index"), periodic DiagStats
// and DWMResponsiveness events. The settings come from fixed defaults (the registry names exist but are not read).

#include "CRecord.h"

class CFrameInfo;
struct DIAG_MEM_STATS;

// The counters a DiagStats event reports (0x88 bytes).
struct _DIAGSTATS
{
    UINT64 renderTimeHistogram[11];     // +0x00 render durations up to c_rgRenderTimeBuckets[i]
    UINT64 renderTimeOverflow;          // +0x58
    UINT64 cLateFrames;                 // +0x60 frames retired with presents outstanding
    UINT reserved68;                    // +0x68
    UINT cResponsivenessEvents;         // +0x6C
    UINT maxMemoryPercent;              // +0x70 DIAG_MEM_STATS::memoryPercent
    UINT maxValue0;                     // +0x74 DIAG_MEM_STATS::value0
    UINT64 cFrames;                     // +0x78
    UINT64 duration;                    // +0x80 the period the counters cover (Flush)
};
static_assert(sizeof(_DIAGSTATS) == 0x88, "_DIAGSTATS layout");

enum ResponsivenessReason
{
    ResponsivenessReason_Accumulated = 1,   // over the glitch-index thresholds
    ResponsivenessReason_Interval = 2,      // over the per-interval thresholds
};

enum ResponsivenessDiagnosis
{
    ResponsivenessDiagnosis_None = 0,
    ResponsivenessDiagnosis_Cpu = 1,
    ResponsivenessDiagnosis_Gpu = 2,
    ResponsivenessDiagnosis_CpuAndGpu = 3,
};

class CDiagnosticFeedback
{
public:
    CDiagnosticFeedback();

    void Initialize(UINT64 now, UINT64 start);
    void UpdateLateCount(UINT cLate);
    void RetireFrame(UINT frame, UINT64 period, UINT64 delay);
    void RecordStatistics(CFrameInfo *pFrame, DIAG_MEM_STATS *pStats);
    void CheckResponsiveness(UINT64 now);
    void Flush(UINT64 now);
    void TraceDiagStats(_DIAGSTATS *pStats);
    void TraceDWMResponsiveness(ResponsivenessReason reason, ResponsivenessDiagnosis diagnosis);

    static const UINT c_cpuDiagWeight[10];      // 0x7FF4E17E1F0
    static const UINT c_gpuDiagWeight[3];       // 0x7FF4E17E218

    UINT m_cLate;                       // +0x000 refreshes the last retired frame was late, or presents outstanding
    UINT m_lastRetiredFrame;            // +0x004
    _DIAGSTATS m_stats;                 // +0x008
    UINT64 m_flushInterval;             // +0x090 "DiagStatsTimeCheckInterval" (6 hours)
    UINT64 m_nextFlush;                 // +0x098
    UINT64 m_cMinFrames;                // +0x0A0 "DiagStatsMinFrames": fewer frames are not reported
    CRecord<UINT> m_glitchRecords[13];  // +0x0A8 windows of m_glitchCounts: 10 CPU, 3 GPU
    UINT m_glitchCounts[13];            // +0x318 this sample: [0..9] past the late deadline, [10..12] 1, 2, 3+ late
    UINT m_cpuThreshold;                // +0x34C "CPUGlitchIndexThreshold"
    UINT m_gpuThreshold;                // +0x350 "GPUGlitchIndexThreshold"
    UINT m_cpuIntervalThreshold;        // +0x354 "CPUGlitchIndexThresholdInterval"
    UINT m_gpuIntervalThreshold;        // +0x358 "GPUGlitchIndexThresholdInterval"
    UINT64 m_nextCheck;                 // +0x360
    UINT64 m_nextTrace;                 // +0x368
    UINT64 m_throttleInterval;          // +0x370 "DiagDWMResponsivenessThrottleInterval" (1 hour)
    UINT m_cGlitchSamples;              // +0x378 "DiagGlitchSampleCount": the windows' size
    UINT m_glitchSampleDuration;        // +0x37C "DiagGlitchSampleDuration" (10 s)
};
static_assert(offsetof(CDiagnosticFeedback, m_flushInterval) == 0x90, "CDiagnosticFeedback layout");
static_assert(offsetof(CDiagnosticFeedback, m_glitchRecords) == 0xA8, "CDiagnosticFeedback layout");
static_assert(offsetof(CDiagnosticFeedback, m_glitchCounts) == 0x318, "CDiagnosticFeedback layout");
static_assert(offsetof(CDiagnosticFeedback, m_cpuThreshold) == 0x34C, "CDiagnosticFeedback layout");
static_assert(offsetof(CDiagnosticFeedback, m_nextCheck) == 0x360, "CDiagnosticFeedback layout");
static_assert(offsetof(CDiagnosticFeedback, m_cGlitchSamples) == 0x378, "CDiagnosticFeedback layout");
static_assert(sizeof(CDiagnosticFeedback) == 0x380, "CDiagnosticFeedback layout");
