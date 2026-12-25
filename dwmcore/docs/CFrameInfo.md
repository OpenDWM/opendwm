# CFrameInfo

**Base:** none · **Size:** 0x468 (16 in `CPartitionVerticalBlankScheduler` +0xC0) · **Source:** `export/classes/CFrameInfo.c`
(3 functions) · **Re-implementation:** `src/CFrameInfo.h/.cpp` (layer 6)

## Purpose
One frame of the vblank scheduler's ring: when it was started, which refresh it targets and when it should be displayed, its
deadlines and render time, whether it was composed, presented and retired, the displays' present statistics and confirmations,
and the present-history tokens of its content.

## Field layout

| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x000 | UINT64 | m_cFrame | frame number |
| +0x008 | UINT[16] | m_presentCounts | the desktop's present count per display ([0]: cDXPresent) |
| +0x048 | UINT64 | m_utcFrameTime | when it should be displayed |
| +0x050 | UINT64 | m_qpcFrameTime | |
| +0x058 | UINT | m_refreshesPerFrame | |
| +0x060 | UINT64 | m_cRefreshFrame | the target refresh |
| +0x068 | UINT64 | m_cRefreshFrameLast | target - 1 |
| +0x070 | UINT64 | m_utcRenderStart | presented once the clock reaches it |
| +0x078 | UINT64 | m_cRefresh | refresh count at the start |
| +0x080 | UINT[16] | m_dxRefreshCounts | ([0]: cDXRefresh) |
| +0x0C0 | UINT64 | m_qpcVBlank | |
| +0x0C8 | UINT64 | m_utcVBlank | |
| +0x0D0 | UINT64 | m_cRefreshesSinceLast | |
| +0x0D8 | UINT64 | m_qpcStart | |
| +0x0E0 | UINT64 | m_utcStart | |
| +0x0E8 | UINT64 | m_utcRenderEnd | |
| +0x0F0 | UINT64 | m_renderDuration | |
| +0x0F8 | UINT64 | m_displayDelay | |
| +0x100 | UINT64 | m_vblankDelta | |
| +0x108 | UINT64 | m_startLateness | start - vblank |
| +0x110 | bool | m_fValid | composed |
| +0x111 | bool | m_fPresented | |
| +0x118 | UINT64 | m_qpcPresent | |
| +0x120 | bool | m_fRetired | |
| +0x128 | UINT64 | m_qpcConfirmed | |
| +0x130 | UINT64[16] | m_qpcConfirmedPerDisplay | |
| +0x1B0 | UINT[16] | m_confirmedRefreshPerDisplay | |
| +0x1F0 | bool[16] | m_fConfirmedPerDisplay | |
| +0x200 | bool | m_fResetIndices | the rate changed: renumber |
| +0x201 | bool | m_fWaitFailed | `WaitForVBlank` slept |
| +0x208 | UINT | m_cDisplays | |
| +0x210 | DXGI_FRAME_STATISTICS[16] | m_stats | |
| +0x410 | HRESULT | m_hrPresent | |
| +0x414 | bool | m_fPresentFlag | the frame-time's `m_fNewScheme` after `Present` |
| +0x418 | UINT | m_deviceState | after `Present` |
| +0x420 | UINT64 | m_utcEarlyDeadline | `CTuningParameters::ComputeFrameDeadlines` |
| +0x428 | UINT64 | m_utcBudgetDeadline | |
| +0x430 | UINT64 | m_utcLateDeadline | |
| +0x438 | DynArray<ConfirmPresentHistoryToken *> | m_tokens | heap copies (GpFree) |
| +0x458 | LIST_ENTRY | m_unusedTokens | tokens the composition did not use |

`ConfirmPresentHistoryToken` (40 bytes): +0x00 kind (0 swap-chain buffer, 1 GDI surface), +0x08 the buffer's present id or the
HLSURF, +0x10 the swap chain handle or the update id, +0x18 its link in an unused-token list.

## Methods
**0x7FF4E0B33D0 `Clear()`**: zeroes 0x438 bytes, frees the tokens, empties the list (its entries are not freed).
**0x7FF4E11A35C `~CFrameInfo()`**: frees the tokens. **0x7FF4E0B23F0 `Trace()`**: `EVTDESC_SCHEDULE_FRAMEINFO` (layer 11).
