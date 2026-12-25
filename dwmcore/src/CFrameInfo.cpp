// docs/CFrameInfo.md.

#include "CFrameInfo.h"
#include "EtwEvents.h"

// 0x7FF4E11A35C CFrameInfo::~CFrameInfo
CFrameInfo::~CFrameInfo()
{
    for (UINT i = 0; i < m_tokens.GetCount(); i++)
        GpFree(m_tokens[i]);
    m_tokens.SetCount(0);
    m_tokens.ShrinkToSize(sizeof(ConfirmPresentHistoryToken *));
}

// 0x7FF4E0B33D0 CFrameInfo::Clear
// Zeroes everything before the token array, frees the tokens and empties the unused-token list (its entries belong to
// the surfaces).
void CFrameInfo::Clear()
{
    memset(this, 0, offsetof(CFrameInfo, m_tokens));
    if (m_tokens.GetCount())
    {
        for (UINT i = 0; i < m_tokens.GetCount(); i++)
            GpFree(m_tokens[i]);
        m_tokens.SetCount(0);
        m_tokens.ShrinkToSize(sizeof(ConfirmPresentHistoryToken *));
    }
    m_unusedTokens.Flink = &m_unusedTokens;
    m_unusedTokens.Blink = &m_unusedTokens;
}

// 0x7FF4E0B23F0 CFrameInfo::Trace
void CFrameInfo::Trace()
{
    ETW_EVENT(Template_xqxxqxxxxqxxxxxxxxxxqqxqxxxx, EVTDESC_SCHEDULE_FRAMEINFO, m_cFrame, m_presentCounts[0], m_utcFrameTime, m_qpcFrameTime,
              m_refreshesPerFrame, m_cRefreshFrame, m_cRefreshFrameLast, m_utcRenderStart, m_cRefresh, m_dxRefreshCounts[0], m_utcVBlank, m_qpcVBlank,
              m_cRefreshesSinceLast, m_utcStart, m_qpcStart, m_utcRenderEnd, m_renderDuration, m_displayDelay, m_vblankDelta, m_startLateness, m_fValid,
              m_fPresented, m_qpcPresent, m_fRetired, m_qpcConfirmed, m_utcEarlyDeadline, m_utcBudgetDeadline, m_utcLateDeadline);
}
