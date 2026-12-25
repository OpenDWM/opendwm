# CPresentHistory

**Base:** none · **Embedded in:** `CComposition` at `+0xF8` · **Size:** 0xA0 · **Source:** `export/classes/CPresentHistory.c` ·
**Re-implementation:** `src/CPresentHistory.h/.cpp` (layer 6; the window and SFM sides it calls are layer 10)

## Purpose
The composition's view of the DX present history. Window nodes with redirected DX content register here by surface id. Each frame the
history tokens read from dwmredir's surface manager (`IMilRedirectedGDISurfaceManager::GetPresentHistory`) go to their window, are kept
for later when no window claims them yet, or go to the SFM surface manager (`CSurfaceManager`). It also holds the responses that wait for
a present: async flush replies (`AsyncFlushResponse`) and capture replies (`CaptureBitsResponse`, `CaptureMetaRTBitsResponse`), answered by
`ProcessPostPresentResponse` after the next present.

## Field layout

| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | CComposition * | m_pComposition | set by `CComposition::Initialize` |
| +0x08 | DynArray<DeferredToken> | m_deferredTokens | tokens no window claimed yet |
| +0x28 | RTL_GENERIC_TABLE | m_windows | `TokenToWindowRecord`s by id (`CGenericTableMap<ULONG, ...>`) |
| +0x70 | HRESULT | m_hrPresentHistory | the last `GetPresentHistory` |
| +0x74 | UINT | m_cFlushes | `FlushPresentHistory` calls |
| +0x78 | DynArray<ResponseItem *> | m_postPresentResponses | a reference on each |
| +0x98 | UINT | m_cCaptureFrames | frames since a capture was queued (0: none) |
| +0x9C | UINT | m_cCaptureFlushes | captures abandoned after 8 frames |

`TokenToWindowRecord` (0x10): `+0x00 ULONG id` (the token's high DWORD), `+0x08 CWindowNode *` (no reference).
`DeferredToken` (0x10): `+0x00 ULARGE_INTEGER token`, `+0x08 UINT cAttempts`, `+0x0C` reserved.

## Methods

**0x7FF4E1015EC `CPresentHistory()`**, **0x7FF4E119F48 `~CPresentHistory()`** (`ReleaseResponses`, then empties the table).
**0x7FF4E119F9C `ReleaseResponses()`**: releases and clears each response but keeps the count (only the destructor calls it).

**0x7FF4E0B2E60 `ProcessPresentHistory()`** (from `CCrossThreadComposition::ProcessPresentHistory`, only for a composition registered for
surface notifications):
1. A capture queued more than 8 frames ago is abandoned: `FlushPresentHistory`, `m_cCaptureFlushes++`.
2. Nothing unless the surface manager says `UsingPresentHistory` (line 317).
3. `CSurfaceManager::ProcessUnclaimedTokens` (327), `ProcessDeferredTokens`.
4. Reads tokens in batches into a static 2048-byte buffer (0x7FF4E18C610) until a read returns none or fails. Each token is
   `D3DKMT_PRESENTHISTORYTOKEN` (`+0 Model`, `+4` size). Model 4 (`D3DKMT_PM_REDIRECTED_VISTABLT`, guess: name) is a window token: the 64-bit
   token at `+8` goes to `ProcessPresentHistoryToken`, and if no window takes it, it is deferred with one attempt (369). Other models go to
   `CSurfaceManager::ProcessPresentHistoryToken` (377).
5. `CSurfaceManager::ApplyUpdates`; any token that changed a window schedules a composition pass; a failed read flushes the history.

**0x7FF4E0B2FD0 `ProcessDeferredTokens()`**: retries each deferred token; one still unclaimed after 100 attempts is dropped (swap with the
last). Returns how many changed a window.

**0x7FF4E112978 `ProcessPresentHistoryToken(token, &fProcessed)`**: the window registered for `token.HighPart`,
`CWindowNode::ProcessPresentHistoryToken(token, &fChanged, &fProcessed)`; returns `fChanged`.

**0x7FF4E0C16A0 `AreDxUpdatesOutstanding()`**: `CSurfaceManager::IsUpdatePollingRequired`, else any window's `HasPendingDxUpdates`. The
cross-thread composition then wants another frame.

**0x7FF4E0FBF70 `FlushPresentHistory()`**: `m_cFlushes++`, drops the deferred tokens, calls each window's `FlushPresentHistoryTokens`
(which unregisters its ids, so the loop always takes the first record), and `CSurfaceManager::FlushCaptureResponse`.

**0x7FF4E0B19B8 `ProcessPostPresentResponse()`** (from `CComposition::ProcessPostPresent`, line 1165, and from `Compose` when nothing was
presented, 764): `PresentComplete` on each queued response (761), release, empty the list. Returns the first failure.

**0x7FF4E10EBD8 `QueuePostPresentResponse(r)`**: a zombie partition refuses with `UCEERR_CHANNELSYNCABANDONED` (838); else appends (825)
and adds a reference.

**0x7FF4E10EC54 `AddCaptureBitsResponse(r)`**: only one capture at a time (`E_UNEXPECTED`, 660). Each window adds the response to its
outstanding DX surfaces (`AnyMatchPolicy`, 671); `CSurfaceManager::SetCaptureBitsResponse`; `m_cCaptureFrames = 1`. While a capture
waits, `CComposition::FlushChannels(false)` does not answer sync flushes.

**0x7FF4E11C238 `AddAsyncFlushResponse(channel, flushId, tokenId)`** (`MILCMD_TRANSPORT_ASYNCFLUSH`, `CComposition::Transport_AsyncFlush`):
a new `AsyncFlushResponse` (563; on failure the reply goes out at once with `E_OUTOFMEMORY`); each window adds it to its outstanding DX
surfaces that match `tokenId` (`ProcessTokenMatchPolicy`, 575; a failure is recorded in the response). Then the creation's DX-surface
reference and the creation reference are dropped. When the last DX-surface reference goes (at once when no surface is outstanding), the
response is queued with `QueuePostPresentResponse` and answered after the next present; a zombie partition answers it at once with
`UCEERR_CHANNELSYNCABANDONED` (`ResponseItem.md`).

**0x7FF4E11C3E8 `AsyncFlushCompletion(channel, flushId, hr)`**: posts `MilMessageClass::AsyncFlushReply {flushId, hr}` (628).

**0x7FF4E1156C4 `RegisterForDxUpdates(window, id)`**: fails with the last history error (466; `0x90000005` is not traced). Deferred tokens
of that id the window takes are dropped; then the record is inserted (494, `E_OUTOFMEMORY`).
**0x7FF4E114658 `UnregisterForDxUpdates(id)`**: deletes the record.

## Relationships
- `CComposition` (owner), `CCrossThreadComposition` (`ProcessPresentHistory`, `AreDxUpdatesOutstanding`).
- `IMilRedirectedGDISurfaceManager` / `CMilSurfaceManager` (dwmredir's surface manager, layer 10), `CSurfaceManager` (SFM tokens),
  `CWindowNode` (window tokens, outstanding DX surfaces; layer 10).
- `ResponseItem`, `AsyncFlushResponse`, `CaptureBitsResponse`, `CaptureMetaRTBitsResponse`.

## Tests
`Scheduler_PresentHistoryResponses`: an async flush with no outstanding surface waits for the next `ProcessPostPresent`, then replies
`{flushId, S_OK}` and drops its channel reference; on a zombie partition it is answered at once with `UCEERR_CHANNELSYNCABANDONED`; sync
flushes wait while a capture is outstanding except with `FlushChannels(true)`.
