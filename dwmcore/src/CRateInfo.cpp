// docs/CRateInfo.md.

#include "CRateInfo.h"
#include "CTuningParameters.h"
#include "MilMath.h"
#include "Instrumentation.h"
#include "EtwEvents.h"

// 0x7FF4E101738 CRateInfo::CRateInfo
CRateInfo::CRateInfo()
{
    m_qpcFrequency = 1;
    m_rateRefresh.uiNumerator = 0;
    m_rateRefresh.uiDenominator = 1;
    m_rateCompose.uiNumerator = 0;
    m_rateCompose.uiDenominator = 1;
    m_refreshPeriod = 0;
    m_qpcRefreshPeriod = 0;
    m_refreshesPerFrame = 0;
    m_composePeriod = 0;
}

// 0x7FF4E0E3720 CRateInfo::Initialize
HRESULT CRateInfo::Initialize(UINT64 qpcFrequency)
{
    HRESULT hr = GetPrimaryVBlankRateAndPeriod(&m_rateRefresh, &m_refreshPeriodInitial);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 43);
    }
    else
    {
        UINT64 period = m_refreshPeriodInitial;
        m_refreshesPerFrame = 1;
        m_qpcFrequency = qpcFrequency;
        m_rateCompose = m_rateRefresh;
        m_refreshPeriod = period;
        m_refreshPeriodCopy = period;
        m_composePeriod = period;
        m_qpcRefreshPeriod = ConvertTime(period, 10000000, qpcFrequency);
    }
    return hr;
}

// 0x7FF4E0B3D60 CRateInfo::AdjustPeriods
// Measures the refresh period between two present statistics; a measurement within 2% of the current one replaces it.
void CRateInfo::AdjustPeriods(const DXGI_FRAME_STATISTICS *pPrevious, const DXGI_FRAME_STATISTICS *pCurrent)
{
    LONGLONG qpcPrevious = pPrevious->SyncQPCTime.QuadPart;
    if (qpcPrevious <= 0 || pCurrent->SyncQPCTime.QuadPart <= qpcPrevious)
        return;

    UINT64 elapsed = (UINT64)(pCurrent->SyncQPCTime.QuadPart - qpcPrevious);
    UINT64 cDelta;
    if (pCurrent->SyncRefreshCount < pPrevious->SyncRefreshCount)
        cDelta = (UINT64)(UINT)(0xFFFFFFFF - pPrevious->SyncRefreshCount) + (UINT)(pCurrent->SyncRefreshCount + 1);
    else
        cDelta = pCurrent->SyncRefreshCount - pPrevious->SyncRefreshCount;
    if (cDelta == 0)
        AssertW(nullptr, L"cDelta > 0", L"CRateInfo::AdjustPeriods", L"d:\\w7rtm\\windows\\dwm\\core\\uce\\rateinfo.cpp",
                0xA6);

    UINT64 cRounded = (elapsed + (m_qpcRefreshPeriod >> 1)) / m_qpcRefreshPeriod;
    if (cRounded > cDelta)
        cDelta = cRounded;
    UINT64 measured = elapsed / cDelta;
    UINT64 current = m_qpcRefreshPeriod;
    UINT64 low = measured < current ? measured : current;
    UINT64 high = measured > current ? measured : current;
    if (high - low < 2 * current / 100)
    {
        m_qpcRefreshPeriod = measured;
        m_refreshPeriod = ConvertTime(measured, m_qpcFrequency, 10000000);
        m_composePeriod = m_refreshesPerFrame * m_refreshPeriod;
    }
}

// 0x7FF4E0C6AE8 CRateInfo::AdjustComposeRate
// Renders every (refreshes per frame + delta) refreshes when the tuning allows that rate. Returns whether it changed.
bool CRateInfo::AdjustComposeRate(int delta, CTuningParameters *pTuning)
{
    UINT cOld = m_refreshesPerFrame;
    UINT cNew = cOld + delta;
    if (cNew != cOld && cNew != 0)
    {
        UNSIGNED_RATIO rate;
        rate.uiNumerator = m_rateRefresh.uiNumerator;
        rate.uiDenominator = cNew * m_rateRefresh.uiDenominator;
        if (!pTuning || pTuning->IsLegalRate(rate))
        {
            Trace();
            m_rateCompose = rate;
            SetRefreshesPerFrame(cNew);
        }
    }
    return m_refreshesPerFrame != cOld;
}

// 0x7FF4E0E3B48 CRateInfo::SetHighestLegalRate
// The fewest refreshes per frame that keep the frame rate at or below the tuning's maximum.
void CRateInfo::SetHighestLegalRate(CTuningParameters *pTuning)
{
    UINT numerator = m_rateRefresh.uiNumerator * pTuning->m_rateMaxEffective.uiDenominator;
    UINT denominator = m_rateRefresh.uiDenominator * pTuning->m_rateMaxEffective.uiNumerator;
    float ratio = ceilf((float)numerator / (float)denominator);
    SetRefreshesPerFrame((UINT)(__int64)ratio);
}

// 0x7FF4E0E3BB4 CRateInfo::SetRefreshesPerFrame
void CRateInfo::SetRefreshesPerFrame(UINT cRefreshes)
{
    if (cRefreshes != m_refreshesPerFrame)
    {
        m_refreshesPerFrame = cRefreshes;
        m_rateCompose = m_rateRefresh;
        m_rateCompose.uiDenominator *= cRefreshes;
        m_composePeriod = cRefreshes * m_refreshPeriod;
        Trace();
    }
}

// 0x7FF4E10176C CRateInfo::Trace
void CRateInfo::Trace()
{
    ETW_EVENT(Template_nxxqnx, EVTDESC_SCHEDULE_RATEINFO, &m_rateRefresh, m_refreshPeriod, m_qpcRefreshPeriod, m_refreshesPerFrame, &m_rateCompose,
              m_composePeriod);
}

// ---------------------------------------------------------------------------------------------------------------------
// The primary display's refresh rate (Globals.md 6.7; d:\w7rtm\windows\dwm\common\shared\utils.cpp).

// 0x7FF4E0E45A8 MapIntegerToRationalRefreshRate
// The NTSC rates the display settings round down (59 Hz is 60000/1001).
void MapIntegerToRationalRefreshRate(UINT rate, UNSIGNED_RATIO *pRate)
{
    static const struct
    {
        UINT rate;
        UNSIGNED_RATIO ratio;
    } s_rgRates[] = {   // 0x7FF4E17EDA0
        { 23, { 24000, 1001 } },
        { 29, { 30000, 1001 } },
        { 47, { 48000, 1001 } },
        { 59, { 60000, 1001 } },
        { 71, { 72000, 1001 } },
        { 119, { 120000, 1001 } },
    };

    pRate->uiNumerator = rate;
    pRate->uiDenominator = 1;
    for (UINT i = 0; i < ARRAYSIZE(s_rgRates); i++)
    {
        if (rate < s_rgRates[i].rate)
            break;
        if (rate == s_rgRates[i].rate)
            *pRate = s_rgRates[i].ratio;
    }
}

// 0x7FF4E0E44DC GetDisplayRefreshRate (sub_7FF4E0E44DC in the export; guess: name)
// The refresh rate of a display mode of the primary display (ENUM_CURRENT_SETTINGS or ENUM_REGISTRY_SETTINGS); an
// interlaced mode counts its fields.
static bool GetDisplayRefreshRate(DWORD iModeNum, UNSIGNED_RATIO *pRate)
{
    DEVMODEW devMode;
    memset(&devMode, 0, sizeof(devMode));
    devMode.dmSize = sizeof(DEVMODEW);
    if (EnumDisplaySettingsW(nullptr, iModeNum, &devMode) && (devMode.dmFields & DM_DISPLAYFREQUENCY) &&
        devMode.dmDisplayFrequency >= 10)
    {
        MapIntegerToRationalRefreshRate(devMode.dmDisplayFrequency, pRate);
        if (devMode.dmDisplayFlags & DM_INTERLACED)
            pRate->uiNumerator *= 2;
        return true;
    }
    return false;
}

// 0x7FF4E0E4440 GetPrimaryVBlankRateAndPeriod
// 60 Hz when the settings say nothing; a rate outside 20..300 Hz is refused.
HRESULT GetPrimaryVBlankRateAndPeriod(UNSIGNED_RATIO *pRate, UINT64 *pPeriod)
{
    // 0x8898009C is not in the SDK's winerror.h (guess: an invalid refresh rate).
    const HRESULT hrBadRate = (HRESULT)0x8898009C;

    UNSIGNED_RATIO rate;
    rate.uiNumerator = 60;
    rate.uiDenominator = 1;
    if (!GetDisplayRefreshRate(ENUM_CURRENT_SETTINGS, &rate))
        GetDisplayRefreshRate(ENUM_REGISTRY_SETTINGS, &rate);
    if (!rate.uiDenominator)
        AssertW(nullptr, L"rate.uiDenominator > 0", L"GetPrimaryVBlankRateAndPeriod",
                L"d:\\w7rtm\\windows\\dwm\\common\\shared\\utils.cpp", 0xA4);
    UINT hz = rate.uiNumerator / rate.uiDenominator;
    if (hz < 20 || hz > 300)
        return TraceHR(hrBadRate, 172);
    *pPeriod = 10000000 * (UINT64)rate.uiDenominator / rate.uiNumerator;
    *pRate = rate;
    return S_OK;
}
