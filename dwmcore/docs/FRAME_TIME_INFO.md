# FRAME_TIME_INFO

**Base:** none · **Size:** 0x58 (on the stack of `CPartitionVerticalBlankScheduler::ProcessFrame` / `PresentFrame`) · **Source:**
`export/classes/FRAME_TIME_INFO.c` (4 functions) · **Re-implementation:** `src/FRAME_TIME_INFO.h/.cpp` (layer 6)

## Purpose
What the vblank scheduler hands a partition for one `Compose` or `Present`. The composition keeps it in `CComposition::m_pFrame`
(+0x1E8) meanwhile; its content adds present-history tokens; flags go back and forth.

## Field layout

| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | UINT | m_schedulerType | 3 (copied into `CComposition::m_schedulerType`) |
| +0x08 | CFrameInfo * | m_pFrame | |
| +0x10 | CRateInfo * | m_pRateInfo | |
| +0x18 | _DWM_TIMING_INFO_EX * | m_pTimingInfo | the published timing (round trips wait on its frame counts) |
| +0x20 | UINT | m_refreshesPerFrame | |
| +0x24 | bool | m_fTimeLimitExceeded | `CCompositionTimeLimits` (CompositionExceeded notification) |
| +0x25 | bool | m_fNewScheme | in: the scheduler's dirty flag; out: the composition wants a reset (rendering status 1, or 2 with round trips) |
| +0x26 | bool | m_fReset | the scheduler was reset |
| +0x28 | DynArray<ConfirmPresentHistoryToken *> | m_tokens | |
| +0x48 | LIST_ENTRY | m_unusedTokens | |

## Methods
**0x7FF4E110920 `AddTokenForRenderContent(token)`**: a heap copy appended (47 / 55). **0x7FF4E0B2358 `SwapArrayTokens(tokens)`**:
exchanges storage, capacity and count with the frame's array. **0x7FF4E0B238C `GetListUnusedTokens(list)`**: moves the unused
tokens to an empty list. **0x7FF4E0B2C20 `~FRAME_TIME_INFO()`**: frees the tokens.
