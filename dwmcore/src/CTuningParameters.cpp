// docs/CTuningParameters.md.

#include "CTuningParameters.h"
#include "CRateInfo.h"
#include "CFrameInfo.h"
#include "CScheduleStatistics.h"
#include "CStatistics.h"
#include "Registry.h"

#include "TuningSchemes.inc"
#include "EtwEvents.h"

const BYTE *GetTuningSchemeDefaults(UINT scheme)
{
    return c_rgTuningSchemeDefaults[scheme];
}

static float RatioToFloat(const UNSIGNED_RATIO &rate)
{
    return (float)rate.uiNumerator / (float)rate.uiDenominator;
}

// 0x7FF4E0E3830 CTuningParameters::Initialize
// The rate limits default to the refresh rate; a minimum above the maximum wins.
void CTuningParameters::Initialize(const CRateInfo *pRateInfo)
{
    if (m_fReadRegistry)
    {
        ReadRegistry();
        m_fReadRegistry = false;
    }
    m_rateMaxEffective = m_rateMax;
    if (!m_rateMaxEffective.uiNumerator)
        m_rateMaxEffective = pRateInfo->m_rateRefresh;
    m_rateMinEffective = m_rateMin;
    if (!m_rateMinEffective.uiNumerator)
        m_rateMinEffective = pRateInfo->m_rateRefresh;
    if (RatioToFloat(m_rateMinEffective) > RatioToFloat(m_rateMaxEffective))
        m_rateMaxEffective = m_rateMinEffective;
}

// 0x7FF4E0FA130 CTuningParameters::ReadRegistry
// Only the values whose flag is set are read (in the defaults: FrameRateMin); the rest keep the defaults.
void CTuningParameters::ReadRegistry()
{
    HKEY hKey = nullptr;
    HKEY hSubKey = nullptr;
    RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"Software\\Microsoft\\Windows\\DWM\\Schedule", 0, KEY_READ, &hKey);
    if (!hKey)
        return;
    if (m_szName[0])
        RegOpenKeyExW(hKey, m_szName, 0, KEY_READ, &hSubKey);
    HKEY hRead = hSubKey ? hSubKey : hKey;

    ReadAndClampRegUINT(hRead, L"SampleCount", 32, 1000, m_cSamples, &m_cSamples, m_fRegSamples);
    ReadAndClampRegFloat(hRead, L"BudgetPercent", 0.05f, 1.0f, m_budgetPercent, &m_budgetPercent,
                         m_fRegBudgetPercent);
    ReadAndClampRegFloat(hRead, L"EarlyDeadlineFactor", 0.05f, 1.0f, m_earlyDeadlineFactor, &m_earlyDeadlineFactor,
                         m_fRegEarlyDeadlineFactor);
    ReadAndClampRegFloat(hRead, L"GlitchAllowedPercent", 0.0f, 1.0f, m_glitchAllowedPercent, &m_glitchAllowedPercent,
                         m_fRegGlitchAllowedPercent);
    ReadAndClampRegFloat(hRead, L"LateAllowedPercent", 0.0f, 1.0f, m_lateAllowedPercent, &m_lateAllowedPercent,
                         m_fRegLateAllowedPercent);
    ReadAndClampRegFloat(hRead, L"GlitchThresholdPercent", 0.05f, 1.0f, m_glitchThresholdPercent,
                         &m_glitchThresholdPercent, m_fRegGlitchThresholdPercent);
    ReadAndClampRegFloat(hRead, L"BudgetThresholdPercent", 0.05f, 1.0f, m_budgetThresholdPercent,
                         &m_budgetThresholdPercent, m_fRegBudgetThresholdPercent);
    ReadAndClampRegFloat(hRead, L"EarlyThresholdPercent", 0.1f, 1.0f, m_earlyThresholdPercent,
                         &m_earlyThresholdPercent, m_fRegEarlyThresholdPercent);

    UINT rate = m_rateMax.uiNumerator;
    ReadAndClampRegUINT(hRead, L"FrameRateMax", 0, 200, rate, &rate, m_fRegRateMax);
    if (m_rateMax.uiNumerator != rate)
    {
        m_rateMax.uiNumerator = rate;
        m_rateMax.uiDenominator = 1;
    }
    rate = m_rateMin.uiNumerator;
    ReadAndClampRegUINT(hRead, L"FrameRateMin", 0, 200, rate, &rate, m_fRegRateMin);
    if (m_rateMin.uiNumerator != rate)
    {
        m_rateMin.uiNumerator = rate;
        m_rateMin.uiDenominator = 1;
    }

    ReadAndClampRegUINT(hRead, L"OutstandingFlipLimit", 0, 16, m_cOutstandingFlipLimit, &m_cOutstandingFlipLimit,
                        m_fRegOutstandingFlipLimit);
    ReadAndClampRegUINT(hRead, L"SamplesBeforeSpeedup", 0, m_cSamples, m_cSamplesBeforeSpeedup,
                        &m_cSamplesBeforeSpeedup, m_fRegSamplesBeforeSpeedup);

    // In seconds; the value read replaces the low DWORD of the quotient (as the original, dwmcore.md §16.25).
    UINT64 seconds = m_settlingPeriod / 10000000;
    ReadAndClampRegUINT(hRead, L"SettlingPeriod", 10, 3000, (UINT)seconds, reinterpret_cast<UINT *>(&seconds),
                        m_fRegSettlingPeriod);
    m_settlingPeriod = 10000000 * seconds;

    if (hRead)
        RegCloseKey(hRead);
    if (hRead != hKey)
        RegCloseKey(hKey);
}

// 0x7FF4E0E3F30 CTuningParameters::ComputeThresholds
// The percentages of the sample window as counts, the render budget for the compose period, and the early deadline's
// share of it (the more refreshes per frame, the larger).
void CTuningParameters::ComputeThresholds(const CRateInfo *pRateInfo)
{
    UINT cRefreshes = pRateInfo->m_refreshesPerFrame;
    float samples = (float)m_cSamples;
    m_earlyFactor = ((float)(UINT)(cRefreshes - 1) * m_earlyDeadlineFactor) / (float)cRefreshes;
    m_cEarlyThreshold = (UINT)(__int64)(samples * m_earlyThresholdPercent);
    m_cBudgetThreshold = (UINT)(__int64)(samples * m_budgetThresholdPercent);
    m_cGlitchThreshold = (UINT)(__int64)(samples * m_glitchThresholdPercent);
    m_budget = FloatToUInt64Legacy(UInt64ToFloatLegacy(pRateInfo->m_composePeriod) * m_budgetPercent);
    m_cLateAllowed = (UINT)(__int64)(samples * m_lateAllowedPercent);
    m_cGlitchAllowed = (UINT)(__int64)(samples * m_glitchAllowedPercent);
}

// 0x7FF4E0B3444 CTuningParameters::ComputeFrameDeadlines
void CTuningParameters::ComputeFrameDeadlines(CFrameInfo *pFrame) const
{
    UINT64 start = pFrame->m_utcStart;
    pFrame->m_utcBudgetDeadline = start + m_budget;
    pFrame->m_utcEarlyDeadline = start + FloatToUInt64Legacy(UInt64ToFloatLegacy(m_budget) * m_earlyFactor);
    pFrame->m_utcLateDeadline = start + pFrame->m_displayDelay - m_lateDeadlineMargin;
}

// 0x7FF4E0C31B0 CTuningParameters::AdjustRate
// After the settling period: too many glitches, late or over-budget frames add a refresh per frame; enough early frames
// (with few over budget and few glitches, after SamplesBeforeSpeedup samples) remove one. A change restarts the
// statistics.
bool CTuningParameters::AdjustRate(UINT64 now, CScheduleStatistics *pStatistics, CRateInfo *pRateInfo)
{
    bool fChanged = false;
    if (now > m_settlingPeriod)
    {
        int delta = 0;
        UINT cGlitches = pStatistics->m_glitch.GetSetCount();
        UINT cLate = pStatistics->m_late.GetSetCount();
        if (cLate > cGlitches)
            cGlitches = cLate;
        UINT cOverBudget = pStatistics->m_overBudget.GetSetCount();
        if (cGlitches > m_cGlitchThreshold || cOverBudget > m_cBudgetThreshold)
        {
            delta = 1;
        }
        else if (pStatistics->m_early.GetSetCount() >= m_cEarlyThreshold &&
                 pStatistics->m_cSamples >= m_cSamplesBeforeSpeedup && cOverBudget <= m_cLateAllowed &&
                 cGlitches <= m_cGlitchAllowed)
        {
            delta = -1;
        }
        fChanged = pRateInfo->AdjustComposeRate(delta, this);
        if (fChanged)
        {
            ComputeThresholds(pRateInfo);
            Trace();
            pStatistics->Trace();
            pStatistics->Reset();
        }
    }
    return fChanged;
}

// 0x7FF4E14739C CTuningParameters::IsLegalRate
bool CTuningParameters::IsLegalRate(const UNSIGNED_RATIO &rate) const
{
    float value = RatioToFloat(rate);
    return value >= RatioToFloat(m_rateMinEffective) && RatioToFloat(m_rateMaxEffective) >= value;
}

// 0x7FF4E101790 CTuningParameters::Trace
void CTuningParameters::Trace()
{
    ETW_EVENT(Template_qqqq, EVTDESC_SCHEDULE_TUNINGPARAMS, m_cGlitchThreshold, m_cBudgetThreshold, m_cEarlyThreshold, m_cSamplesBeforeSpeedup);
}
