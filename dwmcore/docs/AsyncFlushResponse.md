# AsyncFlushResponse

**Base:** `ResponseItem` → `CMILRefCountBase` · **Size:** 0x30 · **Source:** `export/classes/AsyncFlushResponse.c` · **Re-implementation:**
`src/AsyncFlushResponse.h/.cpp` (layer 6)

## Purpose
The reply to `MILCMD_TRANSPORT_ASYNCFLUSH`: an `AsyncFlushReply` message once the DX surface updates outstanding at the time of the flush
have been presented (`CPresentHistory::AddAsyncFlushResponse`, `ResponseItem.md`).

## Field layout

| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | ResponseItem | | |
| +0x20 | IMilServerChannel * | m_pChannel | a reference, through the channel's batch device |
| +0x28 | UINT | m_flushId | |

## Vtable
`AsyncFlushResponse::vftable` 0x7FF4E1756A8: +0x18 `PresentComplete`, +0x20 `SendFailure`.

## Methods
- **0x7FF4E11C2E4 `AsyncFlushResponse(presentHistory, channel, flushId)`**: references the channel (`GetBatchDevice()->AddRef()`).
- **0x7FF4E11C364 `~AsyncFlushResponse()`**: releases it.
- **0x7FF4E11C3A8 `PresentComplete()`**: `CPresentHistory::AsyncFlushCompletion(channel, flushId, S_OK)`; a failure (73) is sent as a
  failure.
- **0x7FF4E148150 `SendFailure(hr)`**: `AsyncFlushCompletion(channel, flushId, hr)`.

## Message
`MIL_MESSAGE` of class `MilMessageClass::AsyncFlushReply` with `{UINT flushId; HRESULT hr}` (`dwmcore.md` §5).
