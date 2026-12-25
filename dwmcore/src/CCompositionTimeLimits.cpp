// docs/CCompositionTimeLimits.md.

#include "CCompositionTimeLimits.h"
#include "CStatistics.h"
#include "Registry.h"

// 0x7FF4E101C58 CCompositionTimeLimits::CCompositionTimeLimits
CCompositionTimeLimits::CCompositionTimeLimits()
{
    m_totalRenderTime = 0;
    m_nextCheck = 0;
    m_cFramesAtCheck = 0;
    m_renderTimeAtCheck = 0;
    m_fExceeded = false;
    m_checkInterval = 0;
    m_composeTimeThreshold = 0;
    m_cTotalPeriods = 0;
    m_cMaxExceededPeriods = 0;
    m_percentThreshold = 0;
}

// 0x7FF4E0E38E0 CCompositionTimeLimits::Initialize
// The settings are read with fRead false, so they are always the defaults.
void CCompositionTimeLimits::Initialize(UINT64 start)
{
    UINT value = 0;
    m_cFramesAtCheck = 0;
    m_totalRenderTime = 0;
    m_renderTimeAtCheck = 0;
    m_nextCheck = 0;
    m_percentThreshold = 0;
    ReadAndClampRegUINT(nullptr, L"CompositionExceeded_TotalPeriods", 1, 1000000, 8, &value, false);
    m_cTotalPeriods = value;
    ReadAndClampRegUINT(nullptr, L"CompositionExceeded_MaxExceededPeriods", 0, 1000000, 3, &m_cMaxExceededPeriods,
                        false);
    ReadAndClampRegUINT(nullptr, L"CompositionExceeded_ComposeTimeThreshold", 0, 1000000, 100, &value, false);
    m_composeTimeThreshold = 10000ull * value;
    ReadAndClampRegUINT(nullptr, L"CompositionExceeded_TimeCheckInterval", 0, 1000000, 15000, &value, false);
    m_checkInterval = 10000ull * value;
    ReadAndClampRegFloat(nullptr, L"CompositionExceeded_PercentCompositionTimeThreshold", 0.005f, 1.0f, 0.35f,
                         &m_percentThreshold, false);
    m_nextCheck = start;
    m_exceeded.Initialize(&m_cTotalPeriods);
}

// 0x7FF4E0B23A0 CCompositionTimeLimits::CheckTimes
void CCompositionTimeLimits::CheckTimes(UINT64 now, UINT64 renderDuration, UINT64 cFrames)
{
    if (renderDuration < 300000000)
        m_totalRenderTime += renderDuration;
    if (now <= m_nextCheck)
        return;

    if (m_cFramesAtCheck)
    {
        UINT64 renderTime = m_totalRenderTime - m_renderTimeAtCheck;
        bool fOverFrames = renderTime > (cFrames - m_cFramesAtCheck) * m_composeTimeThreshold;
        float interval = UInt64ToFloatLegacy(m_checkInterval - m_nextCheck + now);
        bool fOverShare = UInt64ToFloatLegacy(renderTime) > interval * m_percentThreshold;
        m_exceeded.RecordSample(fOverFrames && fOverShare);
        if (m_exceeded.GetSetCount() > m_cMaxExceededPeriods)
        {
            m_fExceeded = true;
            m_exceeded.Reset();
        }
    }
    m_cFramesAtCheck = cFrames;
    m_renderTimeAtCheck = m_totalRenderTime;
    m_nextCheck = now + m_checkInterval;
}
