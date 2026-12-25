// docs/CScheduleStatistics.md.

#include "CScheduleStatistics.h"
#include "CFrameInfo.h"
#include "EtwEvents.h"

// 0x7FF4E1019A8 CScheduleStatistics::CScheduleStatistics
// m_cGlitches is not set: the scheduler that holds it is allocated zeroed.
CScheduleStatistics::CScheduleStatistics()
{
    m_cWindow = 0;
    m_cSamples = 0;
}

// 0x7FF4E11A3B8 CScheduleStatistics::~CScheduleStatistics
CScheduleStatistics::~CScheduleStatistics()
{
}

// 0x7FF4E0E3BCC CScheduleStatistics::Initialize
// The bit windows round the size up to whole DWORDs and the statistics use the rounded size.
HRESULT CScheduleStatistics::Initialize(UINT cSamples)
{
    HRESULT hr;
    m_cSamples = 0;
    m_cWindow = cSamples;
    IFC(m_early.Initialize(&m_cWindow), 39);
    IFC(m_overBudget.Initialize(&m_cWindow), 40);
    IFC(m_late.Initialize(&m_cWindow), 41);
    IFC(m_glitch.Initialize(&m_cWindow), 42);
    IFC(m_renderDuration.Initialize(m_cWindow), 44);
    IFC(m_displayDelay.Initialize(m_cWindow), 45);
    IFC(m_vblankDelta.Initialize(m_cWindow), 46);
    IFC(m_startLateness.Initialize(m_cWindow), 47);
    IFC(m_pastEarly.Initialize(m_cWindow), 48);
    IFC(m_pastBudget.Initialize(m_cWindow), 49);
    IFC(m_pastLate.Initialize(m_cWindow), 50);
Cleanup:
    return hr;
}

// 0x7FF4E146B9C CScheduleStatistics::Reset
HRESULT CScheduleStatistics::Reset()
{
    HRESULT hr;
    IFC(m_early.Reset(), 67);
    IFC(m_overBudget.Reset(), 68);
    IFC(m_late.Reset(), 69);
    IFC(m_glitch.Reset(), 70);
    m_cSamples = 0;
    m_renderDuration.Reset();
    m_displayDelay.Reset();
    m_vblankDelta.Reset();
    m_startLateness.Reset();
    m_pastEarly.Reset();
    m_pastBudget.Reset();
    m_pastLate.Reset();
Cleanup:
    return hr;
}

// 0x7FF4E0C6B34 CScheduleStatistics::RecordSample
// One composed frame: where its render end fell against the deadlines, and its times.
HRESULT CScheduleStatistics::RecordSample(const CFrameInfo *pFrame)
{
    HRESULT hr;
    UINT64 end = pFrame->m_utcRenderEnd;
    IFC(m_early.RecordSample(end < pFrame->m_utcEarlyDeadline), 159);
    IFC(m_overBudget.RecordSample(end > pFrame->m_utcBudgetDeadline), 160);
    IFC(m_late.RecordSample(end > pFrame->m_utcLateDeadline), 161);
    m_cSamples++;
    IFC(m_renderDuration.RecordSample(pFrame->m_renderDuration), 165);
    IFC(m_displayDelay.RecordSample(pFrame->m_displayDelay), 166);
    IFC(m_startLateness.RecordSample(pFrame->m_startLateness), 167);
    IFC(m_vblankDelta.RecordSample(pFrame->m_vblankDelta), 169);
    IFC(m_pastEarly.RecordSample(end > pFrame->m_utcEarlyDeadline ? end - pFrame->m_utcEarlyDeadline : 0), 176);
    IFC(m_pastBudget.RecordSample(end > pFrame->m_utcBudgetDeadline ? end - pFrame->m_utcBudgetDeadline : 0), 183);
    IFC(m_pastLate.RecordSample(end > pFrame->m_utcLateDeadline ? end - pFrame->m_utcLateDeadline : 0), 190);
Cleanup:
    return hr;
}

// 0x7FF4E0C3990 CScheduleStatistics::CheckAndRecordGlitch
// A retired frame glitched when the first display confirmed it more than half a refresh after its planned QPC time,
// or another display confirmed it at a later refresh than planned.
HRESULT CScheduleStatistics::CheckAndRecordGlitch(const CFrameInfo *pFrame, const CFrameInfo *pCurrent,
                                                  const UINT64 &qpcFrequency, const UINT64 &qpcRefreshPeriod,
                                                  bool *pfGlitch)
{
    bool fGlitch = pFrame->m_qpcConfirmedPerDisplay[0] > pFrame->m_qpcFrameTime + (qpcRefreshPeriod >> 1);
    for (UINT i = 1; !fGlitch && i < pCurrent->m_cDisplays && i < CFrameInfo::c_cMaxDisplays; i++)
        fGlitch = pFrame->m_confirmedRefreshPerDisplay[i] > pFrame->m_dxRefreshCounts[i];

    HRESULT hr = m_glitch.RecordSample(fGlitch);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 128);
    }
    else
    {
        if (fGlitch)
        {
            TraceGlitch(pCurrent->m_cDisplays, pFrame, qpcFrequency, qpcRefreshPeriod);
            m_cGlitches++;
        }
        *pfGlitch = fGlitch;
    }
    return hr;
}

// 0x7FF4E146C80 CScheduleStatistics::Trace
void CScheduleStatistics::Trace()
{
    ETW_EVENT(Template_qqqqx, EVTDESC_SCHEDULE_STATISTICS, m_late.GetSetCount(), m_glitch.GetSetCount(), m_overBudget.GetSetCount(), m_early.GetSetCount(),
              m_cSamples);
}

// 0x7FF4E0F7314 CScheduleStatistics::TraceGlitch
// EVTDESC_SCHEDULE_GLITCH with the frame's times and per-display refresh counts. The event's array is 2048 bytes (128 16-byte items) but the
// original fills and owns only 128 bytes, so it sends what follows on its stack: here the rest is zero (dwmcore.md section 16).
void CScheduleStatistics::TraceGlitch(UINT cDisplays, const CFrameInfo *pFrame, const UINT64 &qpcFrequency,
                                      const UINT64 &qpcRefreshPeriod)
{
    UINT rgCounts[512] = {};
    for (UINT i = 0; i < cDisplays && i < 16; i++)
    {
        rgCounts[i * 2] = pFrame->m_dxRefreshCounts[i];
        rgCounts[i * 2 + 1] = pFrame->m_confirmedRefreshPerDisplay[i];
    }
    UINT64 qpcConfirmed = pFrame->m_qpcConfirmedPerDisplay[0];
    UINT64 divisor = 10 * qpcFrequency;
    ETW_EVENT(Template_xxxxxxxxxxqN16, EVTDESC_SCHEDULE_GLITCH, pFrame->m_cFrame, (pFrame->m_utcStart - pFrame->m_utcVBlank) / 10, pFrame->m_renderDuration / 10,
              pFrame->m_qpcPresent, qpcConfirmed, 10000000 * (qpcConfirmed - pFrame->m_qpcPresent) / divisor, pFrame->m_qpcFrameTime,
              10000000 * (qpcConfirmed - pFrame->m_qpcFrameTime) / divisor, qpcFrequency, qpcRefreshPeriod, cDisplays, rgCounts);
}

// 0x7FF4E0F72D0 CScheduleStatistics::TraceGlitchRecoveryAttempt
void CScheduleStatistics::TraceGlitchRecoveryAttempt(UINT64 cRefresh)
{
    ETW_EVENT(Template_x, EVTDESC_SCHEDULE_GLITCH_RECOVERY_ATTEMPT, cRefresh);
}
