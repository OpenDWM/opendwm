#pragma once

// docs/CFrameInfo.md: one record of the vblank scheduler's 16-frame ring (CPartitionVerticalBlankScheduler +0xC0, 0x468
// bytes each). Times are "UTC" (100 ns, CPartitionScheduler's clock) or QPC; counts are vblank (refresh) counts. A
// frame is composed (m_fValid), presented (m_fPresented), then retired once every display confirmed the present.

#include "DynArray.h"
#include <dxgi.h>

// A token to confirm when the frame's present is retired (FRAME_TIME_INFO::AddTokenForRenderContent; the DX and GDI
// surfaces of layer 10 add them). 40 bytes.
struct ConfirmPresentHistoryToken
{
    UINT kind;                  // +0x00 0: a swap chain buffer (SfmDxSetSwapChainStats), 1: a GDI surface (DwmHLsurfSetUpdatedId)
    UINT reserved04;
    UINT64 value;               // +0x08 kind 0: the buffer's present id (DWORD); kind 1: the HLSURF
    UINT64 handle;              // +0x10 kind 0: the swap chain handle; kind 1: the update id (its address is passed)
    LIST_ENTRY link;            // +0x18 FRAME_TIME_INFO's unused-token list
};
static_assert(sizeof(ConfirmPresentHistoryToken) == 40, "ConfirmPresentHistoryToken layout");

class CFrameInfo
{
public:
    static const UINT c_cMaxDisplays = 16;

    CFrameInfo() : m_tokens(nullptr, 0) {}
    ~CFrameInfo();

    void Clear();
    void Trace();

    UINT64 m_cFrame;                        // +0x000 frame number
    UINT m_presentCounts[16];               // +0x008 the desktop's present count per display ([0]: cDXPresent)
    UINT64 m_utcFrameTime;                  // +0x048 when the frame is meant to be displayed
    UINT64 m_qpcFrameTime;                  // +0x050 the same in QPC
    UINT m_refreshesPerFrame;               // +0x058 CRateInfo's at the frame's start
    UINT64 m_cRefreshFrame;                 // +0x060 the vblank the frame targets
    UINT64 m_cRefreshFrameLast;             // +0x068 m_cRefreshFrame - 1
    UINT64 m_utcRenderStart;                // +0x070 the frame is rendered once the clock reaches it
    UINT64 m_cRefresh;                      // +0x078 vblank count at the frame's start
    UINT m_dxRefreshCounts[16];             // +0x080 ([0]: cDXRefresh)
    UINT64 m_qpcVBlank;                     // +0x0C0 the last vblank
    UINT64 m_utcVBlank;                     // +0x0C8
    UINT64 m_cRefreshesSinceLast;           // +0x0D0 vblanks since the previous frame's
    UINT64 m_qpcStart;                      // +0x0D8 the clock at the frame's start (UpdateTimes)
    UINT64 m_utcStart;                      // +0x0E0
    UINT64 m_utcRenderEnd;                  // +0x0E8 after Render
    UINT64 m_renderDuration;                // +0x0F0 m_utcRenderEnd - m_utcStart
    UINT64 m_displayDelay;                  // +0x0F8 compose period + m_utcVBlank - m_utcStart
    UINT64 m_vblankDelta;                   // +0x100 m_utcVBlank - the previous frame's
    UINT64 m_startLateness;                 // +0x108 m_utcStart - m_utcVBlank
    bool m_fValid;                          // +0x110 composed (rendered)
    bool m_fPresented;                      // +0x111
    UINT64 m_qpcPresent;                    // +0x118
    bool m_fRetired;                        // +0x120
    UINT64 m_qpcConfirmed;                  // +0x128 the latest confirmation
    UINT64 m_qpcConfirmedPerDisplay[16];    // +0x130
    UINT m_confirmedRefreshPerDisplay[16];  // +0x1B0
    bool m_fConfirmedPerDisplay[16];        // +0x1F0
    bool m_fResetIndices;                   // +0x200 the rate changed: the next frame starts a new numbering
    bool m_fWaitFailed;                     // +0x201 WaitForVBlank slept instead
    BYTE m_reserved202[6];
    UINT m_cDisplays;                       // +0x208 entries in m_stats
    DXGI_FRAME_STATISTICS m_stats[16];      // +0x210 the desktop's present statistics per display
    HRESULT m_hrPresent;                    // +0x410
    bool m_fPresentFlag;                    // +0x414 FRAME_TIME_INFO::m_fNewScheme after Present
    UINT m_deviceState;                     // +0x418 the partition's MilCompositionDeviceState after Present
    UINT64 m_utcEarlyDeadline;              // +0x420 CTuningParameters::ComputeFrameDeadlines
    UINT64 m_utcBudgetDeadline;             // +0x428
    UINT64 m_utcLateDeadline;               // +0x430
    DynArray<ConfirmPresentHistoryToken *, 0> m_tokens;    // +0x438 the tokens of the frame's content (GpFree'd)
    LIST_ENTRY m_unusedTokens;              // +0x458 the tokens the composition did not use
};
static_assert(offsetof(CFrameInfo, m_utcFrameTime) == 0x48, "CFrameInfo layout");
static_assert(offsetof(CFrameInfo, m_cRefreshFrame) == 0x60, "CFrameInfo layout");
static_assert(offsetof(CFrameInfo, m_dxRefreshCounts) == 0x80, "CFrameInfo layout");
static_assert(offsetof(CFrameInfo, m_qpcVBlank) == 0xC0, "CFrameInfo layout");
static_assert(offsetof(CFrameInfo, m_fValid) == 0x110, "CFrameInfo layout");
static_assert(offsetof(CFrameInfo, m_qpcPresent) == 0x118, "CFrameInfo layout");
static_assert(offsetof(CFrameInfo, m_qpcConfirmedPerDisplay) == 0x130, "CFrameInfo layout");
static_assert(offsetof(CFrameInfo, m_confirmedRefreshPerDisplay) == 0x1B0, "CFrameInfo layout");
static_assert(offsetof(CFrameInfo, m_fConfirmedPerDisplay) == 0x1F0, "CFrameInfo layout");
static_assert(offsetof(CFrameInfo, m_cDisplays) == 0x208, "CFrameInfo layout");
static_assert(offsetof(CFrameInfo, m_stats) == 0x210, "CFrameInfo layout");
static_assert(offsetof(CFrameInfo, m_hrPresent) == 0x410, "CFrameInfo layout");
static_assert(offsetof(CFrameInfo, m_utcEarlyDeadline) == 0x420, "CFrameInfo layout");
static_assert(offsetof(CFrameInfo, m_tokens) == 0x438, "CFrameInfo layout");
static_assert(offsetof(CFrameInfo, m_unusedTokens) == 0x458, "CFrameInfo layout");
static_assert(sizeof(CFrameInfo) == 0x468, "CFrameInfo layout");
