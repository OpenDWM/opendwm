#pragma once

// docs/CRateInfo.md: the display's refresh rate and the composition rate derived from it (refreshes per frame).
// d:\w7rtm\windows\dwm\core\uce\rateinfo.cpp. Periods are in 100 ns units unless named QPC.

#include "dwmcore.h"
#include "milcore.h"
#include <dxgi.h>

class CTuningParameters;

class CRateInfo
{
public:
    CRateInfo();

    HRESULT Initialize(UINT64 qpcFrequency);
    void AdjustPeriods(const DXGI_FRAME_STATISTICS *pPrevious, const DXGI_FRAME_STATISTICS *pCurrent);
    bool AdjustComposeRate(int delta, CTuningParameters *pTuning);
    void SetHighestLegalRate(CTuningParameters *pTuning);
    void SetRefreshesPerFrame(UINT cRefreshes);
    void Trace();

    UNSIGNED_RATIO m_rateRefresh;       // +0x00 the primary display's refresh rate
    UINT64 m_refreshPeriod;             // +0x08
    UINT64 m_refreshPeriodInitial;      // +0x10 GetPrimaryVBlankRateAndPeriod's
    UINT64 m_qpcRefreshPeriod;          // +0x18 refined from the present statistics (AdjustPeriods)
    UINT m_refreshesPerFrame;           // +0x20
    UNSIGNED_RATIO m_rateCompose;       // +0x24 m_rateRefresh / m_refreshesPerFrame
    UINT64 m_composePeriod;             // +0x30 m_refreshPeriod * m_refreshesPerFrame
    UINT64 m_refreshPeriodCopy;         // +0x38 (set by Initialize, not read)
    UINT64 m_qpcFrequency;              // +0x40
};
static_assert(offsetof(CRateInfo, m_qpcRefreshPeriod) == 0x18, "CRateInfo layout");
static_assert(offsetof(CRateInfo, m_rateCompose) == 0x24, "CRateInfo layout");
static_assert(offsetof(CRateInfo, m_composePeriod) == 0x30, "CRateInfo layout");
static_assert(sizeof(CRateInfo) == 0x48, "CRateInfo layout");

// a / b, in 64 bits: the parts of a client's rate can be any 32-bit value.
struct RATE_QUOTIENT
{
    UINT64 numerator;
    UINT64 denominator;
};

inline RATE_QUOTIENT DivideRates(const UNSIGNED_RATIO &a, const UNSIGNED_RATIO &b)
{
    return {(UINT64)a.uiNumerator * b.uiDenominator, (UINT64)a.uiDenominator * b.uiNumerator};
}

HRESULT GetPrimaryVBlankRateAndPeriod(UNSIGNED_RATIO *pRate, UINT64 *pPeriod);
void MapIntegerToRationalRefreshRate(UINT rate, UNSIGNED_RATIO *pRate);
