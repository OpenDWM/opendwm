#pragma once

// docs/CTuningParameters.md: one tuning scheme of the vblank scheduler (0: default, 1: "MoveSize", 2: "Video"; the
// defaults are the original's .rdata table, TuningSchemes.inc). The percentages become sample-count thresholds for
// CScheduleStatistics' windows, which AdjustRate compares to slow the composition down (more refreshes per frame) or to
// speed it up again. Packed: the rates sit at odd offsets. Each tunable is followed by a flag that lets
// HKLM\Software\Microsoft\Windows\DWM\Schedule[\<name>] override it.

#include "dwmcore.h"
#include "milcore.h"

class CRateInfo;
class CFrameInfo;
class CScheduleStatistics;

#pragma pack(push, 1)
class CTuningParameters
{
public:
    void Initialize(const CRateInfo *pRateInfo);
    void ReadRegistry();
    void ComputeThresholds(const CRateInfo *pRateInfo);
    void ComputeFrameDeadlines(CFrameInfo *pFrame) const;
    bool AdjustRate(UINT64 now, CScheduleStatistics *pStatistics, CRateInfo *pRateInfo);
    bool IsLegalRate(const UNSIGNED_RATIO &rate) const;
    void Trace();

    UINT m_scheme;                          // +0x000 TUNING_SCHEME
    WCHAR m_szName[260];                    // +0x004 the scheme's registry subkey (empty: the Schedule key itself)
    UINT m_cSamples;                        // +0x20C "SampleCount": the statistics window
    bool m_fRegSamples;                     // +0x210
    BYTE m_reserved211[7];
    UINT64 m_lateDeadlineMargin;            // +0x218 (0 in every scheme)
    float m_budgetPercent;                  // +0x220 "BudgetPercent" of the compose period
    bool m_fRegBudgetPercent;               // +0x224
    BYTE m_reserved225[3];
    UINT64 m_budget;                        // +0x228 the render budget (ComputeThresholds)
    float m_earlyDeadlineFactor;            // +0x230 "EarlyDeadlineFactor"
    bool m_fRegEarlyDeadlineFactor;         // +0x234
    BYTE m_reserved235[3];
    float m_earlyFactor;                    // +0x238 the early deadline as a share of the budget (ComputeThresholds)
    BYTE m_reserved23C;
    UNSIGNED_RATIO m_rateMax;               // +0x23D "FrameRateMax" (0: the refresh rate)
    bool m_fRegRateMax;                     // +0x245
    UNSIGNED_RATIO m_rateMin;               // +0x246 "FrameRateMin"
    bool m_fRegRateMin;                     // +0x24E
    BYTE m_reserved24F;
    float m_glitchThresholdPercent;         // +0x250 "GlitchThresholdPercent"
    bool m_fRegGlitchThresholdPercent;      // +0x254
    BYTE m_reserved255[3];
    UINT m_cGlitchThreshold;                // +0x258 more glitches (or late frames) slow down
    float m_budgetThresholdPercent;         // +0x25C "BudgetThresholdPercent"
    bool m_fRegBudgetThresholdPercent;      // +0x260
    BYTE m_reserved261[3];
    UINT m_cBudgetThreshold;                // +0x264 more frames over budget slow down
    float m_earlyThresholdPercent;          // +0x268 "EarlyThresholdPercent"
    bool m_fRegEarlyThresholdPercent;       // +0x26C
    BYTE m_reserved26D[3];
    UINT m_cEarlyThreshold;                 // +0x270 at least this many early frames may speed up
    float m_lateAllowedPercent;             // +0x274 "LateAllowedPercent"
    bool m_fRegLateAllowedPercent;          // +0x278
    BYTE m_reserved279[3];
    UINT m_cLateAllowed;                    // +0x27C ... with at most this many over budget
    float m_glitchAllowedPercent;           // +0x280 "GlitchAllowedPercent"
    bool m_fRegGlitchAllowedPercent;        // +0x284
    BYTE m_reserved285[3];
    UINT m_cGlitchAllowed;                  // +0x288 ... and at most this many glitches
    BYTE m_reserved28C[4];
    UINT64 m_settlingPeriod;                // +0x290 "SettlingPeriod" (seconds in the registry): no change before
    bool m_fRegSettlingPeriod;              // +0x298
    BYTE m_reserved299[3];
    UINT m_cOutstandingFlipLimit;           // +0x29C "OutstandingFlipLimit" (not read in this binary)
    bool m_fRegOutstandingFlipLimit;        // +0x2A0
    BYTE m_reserved2A1[3];
    UINT m_cSamplesBeforeSpeedup;           // +0x2A4 "SamplesBeforeSpeedup"
    bool m_fRegSamplesBeforeSpeedup;        // +0x2A8
    UNSIGNED_RATIO m_rateMaxEffective;      // +0x2A9 Initialize: m_rateMax, or the refresh rate
    UNSIGNED_RATIO m_rateMinEffective;      // +0x2B1
    bool m_fReadRegistry;                   // +0x2B9 cleared after the first Initialize
    BYTE m_reserved2BA[6];
};
#pragma pack(pop)
static_assert(offsetof(CTuningParameters, m_cSamples) == 0x20C, "CTuningParameters layout");
static_assert(offsetof(CTuningParameters, m_budget) == 0x228, "CTuningParameters layout");
static_assert(offsetof(CTuningParameters, m_rateMax) == 0x23D, "CTuningParameters layout");
static_assert(offsetof(CTuningParameters, m_rateMin) == 0x246, "CTuningParameters layout");
static_assert(offsetof(CTuningParameters, m_cGlitchThreshold) == 0x258, "CTuningParameters layout");
static_assert(offsetof(CTuningParameters, m_cGlitchAllowed) == 0x288, "CTuningParameters layout");
static_assert(offsetof(CTuningParameters, m_settlingPeriod) == 0x290, "CTuningParameters layout");
static_assert(offsetof(CTuningParameters, m_cSamplesBeforeSpeedup) == 0x2A4, "CTuningParameters layout");
static_assert(offsetof(CTuningParameters, m_rateMaxEffective) == 0x2A9, "CTuningParameters layout");
static_assert(offsetof(CTuningParameters, m_fReadRegistry) == 0x2B9, "CTuningParameters layout");
static_assert(sizeof(CTuningParameters) == 0x2C0, "CTuningParameters layout");

// The original's defaults of the three schemes (TuningSchemes.inc).
const BYTE *GetTuningSchemeDefaults(UINT scheme);
