#pragma once

// docs/FRAME_TIME_INFO.md: what the vblank scheduler hands the partition for one Compose or Present (on the stack;
// CPartitionVerticalBlankScheduler::UpdateFrameTimeInfo fills it). The composition keeps a pointer to it while it
// composes (CComposition +0x1E8); the content collects present-history tokens in it.

#include "CFrameInfo.h"
#include "milcore.h"

class CRateInfo;

struct FRAME_TIME_INFO
{
    FRAME_TIME_INFO() : m_tokens(nullptr, 0)
    {
        m_unusedTokens.Flink = &m_unusedTokens;
        m_unusedTokens.Blink = &m_unusedTokens;
    }
    ~FRAME_TIME_INFO();

    HRESULT AddTokenForRenderContent(const ConfirmPresentHistoryToken *pToken);
    void SwapArrayTokens(DynArray<ConfirmPresentHistoryToken *, 0> &tokens);
    void GetListUnusedTokens(LIST_ENTRY *pList);

    UINT m_schedulerType;                   // +0x00 MilScheduleType of the scheduler (3)
    CFrameInfo *m_pFrame;                   // +0x08
    CRateInfo *m_pRateInfo;                 // +0x10
    _DWM_TIMING_INFO_EX *m_pTimingInfo;     // +0x18 the published timing
    UINT m_refreshesPerFrame;               // +0x20
    bool m_fTimeLimitExceeded;              // +0x24 CCompositionTimeLimits found the composition too slow
    bool m_fNewScheme;                      // +0x25 in: the scheduler's "dirty" flag; out: the composition wants a reset
    bool m_fReset;                          // +0x26 the scheduler was reset
    DynArray<ConfirmPresentHistoryToken *, 0> m_tokens;    // +0x28 the tokens of the composed content (GpFree'd)
    LIST_ENTRY m_unusedTokens;              // +0x48
};
static_assert(offsetof(FRAME_TIME_INFO, m_pTimingInfo) == 0x18, "FRAME_TIME_INFO layout");
static_assert(offsetof(FRAME_TIME_INFO, m_fTimeLimitExceeded) == 0x24, "FRAME_TIME_INFO layout");
static_assert(offsetof(FRAME_TIME_INFO, m_tokens) == 0x28, "FRAME_TIME_INFO layout");
static_assert(offsetof(FRAME_TIME_INFO, m_unusedTokens) == 0x48, "FRAME_TIME_INFO layout");
static_assert(sizeof(FRAME_TIME_INFO) == 0x58, "FRAME_TIME_INFO layout");
