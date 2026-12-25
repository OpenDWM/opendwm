# CSurfaceManager

**Base:** none (`CSurfaceManager` is a plain object owned by the composition's SFM surface manager, with a `CMILRefCount`-free layout) · **Implements:** none · **Size:** not recovered (the ctor is `CSurfaceManager::CSurfaceManager(void)`, 0x7FF4E10B1A4; the object lives in the composition, `comp->GetSfmSurfaceManager()`)
**Source:** export/classes/CSurfaceManager.c (22 functions). Related: `CMilSurfaceManager.md` (the redirected-GDI surface registry, group 3), `CDxFlipModelSurface.md`, `CLogicalSurfaceHandleMap.md`, `CWindowNode.md`, `CPresentHistory` (group 2).

## Purpose
The DX side of the surface system: it owns the **swap-chain binding** of DX flip-model surfaces (`DxOpenSwapChain`, `DxReleaseSwapChain`, the binding status queries), the list of flip-model surfaces (`AddDxFlipModelSurface` / `RemoveDxFlipModelSurface`, a `DynArrayImpl<0>` at +0x00/+0x10 of the object), and the **present-history tokens** (`D3DKMT_PRESENTHISTORYTOKEN`) that report DX present completions to the composition (`ProcessPresentHistoryToken`, `ProcessUnclaimedTokens`, `CleanupUnclaimedTokens`). It also keeps the capture-bits response (`SetCaptureBitsResponse`, `FlushCaptureResponse`) and the DX blt event ids (`AddDxBltEventId`, `SignalDxBltEvents`).

The DX entry points go to the kernel-mode present layer through `SfmDx*` functions (`SfmDxOpenSwapChain`, …; the import library belongs to gdi32/dxgkrnl, not to dwmcore's own code).

## Field layout (partly recovered)
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | `DynArrayImpl<0>` data | m_flipSurfaces | `CDxFlipModelSurface*` list (8-byte elements); count +0x18 (`this[6]` DWORD = +0x30 is used as the count in `AddDxFlipModelSurface`; the array header at +0x00..+0x1F) |
| +0x78 | `LIST_ENTRY` | m_tokenList | head of the present-history token list (`this+120` in `AddTokensForFrame`) |
| +0xE0 | `DWORD` | m_tokenCount | `this[14]` (count of pending tokens in `ProcessPresentHistoryToken`) |
| +0xE8 | `…` | m_captureResponse | `CaptureBitsResponse*` (`SetCaptureBitsResponse`) |

The offsets of the flip-surface array header are inconsistent between the two uses in the pseudocode (`this+0x18/0x14` and `this[6]`/`this[5]`); see open questions.

## Methods
### 0x7FF4E1116BC `AddDxFlipModelSurface(CDxFlipModelSurface *s)`
Appends `s` to the flip-surface list (`AddMultipleAndSet` on growth, 8-byte element; overflow → `DoStackCapture(hr, line not traced)`). The list is the surface manager's view of all live flip-model surfaces.

### 0x7FF4E111090 `RemoveDxFlipModelSurface(CDxFlipModelSurface *s)`: removes `s` from the list (shift and count-1).

### 0x7FF4E1114D0 `DxOpenSwapChain(UINT64 hShared, _DWM_SWAPCHAIN_INFO *info, UINT *swapChainId)`
Calls `SfmDxOpenSwapChain(&hShared, &…, &…, &…)` (the kernel present layer). On success fills `info`: the DWORD `info+36` (`count` of buffers, ≤ 0x1F), the 8-byte values at `info+0` and `info+20`, the DWORD fields at `info+8/12/16`, and an optional array of up to `count` entries at `info+288` (the back-buffer handles). Failure: `DoStackCapture(hr, 0x325)` or `-2003304304` (`0x88982F10`-family, "not a swap chain"). Callers (`CDxFlipModelSurface::ProcessUpdate`) treat some of these failures as "gone".

### 0x7FF4E111048 `DxReleaseSwapChain(UINT64, bool)` and 0x7FF4E111000 `DxSetSwapChainBindingStatus(UINT64, bool)`, 0x7FF4E1122A0 `DxQuerySwapChainBindingStatus(UINT64, bool *, ULONG *)`: the binding status API of the swap chain (the bool is "bound" or "released"; the query returns the status and a flags word). Thin wrappers over the `SfmDx*` calls.

### 0x7FF4E0B4B6C `ProcessPresentHistoryToken(D3DKMT_PRESENTHISTORYTOKEN *token, CComposition *comp)`
For token types 1, 2, 3, 5 and 6 (`token->Type`): `ProcessPresentHistoryTokenInternal(token, comp, &changed)` (failure → `DoStackCapture(hr, 0x3DB)`); if not `changed` and the token is not claimed, store it in the unclaimed list (`WPF::HrAlloc(size)` then copy the token; the list is `m_tokenList`, count `+0xE0`).

### 0x7FF4E0B4BE0 `ProcessPresentHistoryTokenInternal(token, comp, bool *changed)`: finds the owning window node / flip surface of the token (by its handle), calls their `ProcessPresentHistoryToken` (`CWindowNode`, `CDxFlipModelSurface`), and reports whether something was updated. Body only summarised.

### 0x7FF4E0B2834 `GetUnusedTokens(LIST_ENTRY *out)`: moves the tokens that no frame claimed into `out`. 0x7FF4E110424 `AddTokensForFrame(LIST_ENTRY *frameList)`: links the frame's token list into the manager's list (`this+120`).

### 0x7FF4E0B2C90 `ProcessUnclaimedTokens(CComposition *)`: replays the unclaimed tokens against the composition (each through `ProcessPresentHistoryTokenInternal`).
### 0x7FF4E11955C `CleanupUnclaimedTokens()`: frees the unclaimed token records (`FreeTableData`-style) and empties the list.

### 0x7FF4E0B3010 `ApplyUpdates()`: applies the pending DX updates of the flip-model surfaces (calls `CDxFlipModelSurface::ApplyUpdates` for each).
### 0x7FF4E0B1FC0 `SignalDxBltEvents()`: signals the DX blt event objects registered by `AddDxBltEventId` (0x7FF4E141080). Each is opened by name (`OpenDxBltEvent` 0x7FF4E16B794, `DwmDxBltEvent_<id>`, which dwmapi creates); one that cannot be opened is skipped. OpenDWM: a missing event (`ERROR_FILE_NOT_FOUND`) is an expected result, not a failure, as in 10240's `OpenDxBltEvent` (0x1801490CC): on 10240 a windowed DX swap chain's blt tokens carry event ids no client made an event for (`../../docs/win10-plan.md` §6, 2026-11-25).
### 0x7FF4E14112C `ReleaseCaptureBitsResponse()` / 0x7FF4E10ECC8 `SetCaptureBitsResponse(CaptureBitsResponse *)` / 0x7FF4E0FBFD0 `FlushCaptureResponse()`: the capture-bits response (`CaptureBitsResponse` class, group 2) is held by the surface manager until flushed.
### 0x7FF4E0C1700 `IsUpdatePollingRequired()`: true when some flip-model surface still has pending updates (the frame loop must poll).
### 0x7FF4E0FA558 `RecreateTexturesForFlipModelSurfaces()` / 0x7FF4E0FCB18 `EnsureTexturesForFlipModelSurfaces()`: recreate or ensure the textures of all flip-model surfaces (device lost / first use).
### 0x7FF4E10B1A4 `CSurfaceManager()`: zeroes the lists and the token list head (`LIST_ENTRY` self-links).

## Constants
- `SfmDx*` functions: the kernel present layer (not in dwmcore's code).
- Token types: 1, 2, 3, 5, 6 are routed to `ProcessPresentHistoryTokenInternal`.
- Errors: `DoStackCapture` 0x325 (open), 0x3DB (token), `-2003304304`.

## Relationships
- Owned by: the composition (`comp->GetSfmSurfaceManager()`); the surface manager of partitions (`CMilSurfaceManager`) is separate.
- Users: `CDxFlipModelSurface`, `CWindowNode` (the present tokens), `CComposition` (frame loop).

## Open questions
1. The object layout (the flip-surface array header position, the count fields) must be settled from the asm: the pseudocode uses `this` (data at +0x00, count at +0x18) and `this[6]`/`this[5]` (the count at +0x30 and cap at +0x28) in different functions.
2. `ProcessPresentHistoryTokenInternal`'s matching algorithm and the exact `D3DKMT_PRESENTHISTORYTOKEN` layout are not transcribed.
3. Whether the capture response lives in this object or in `CMilSurfaceManager` (the pseudocode puts it at +0xE8 here).

## Re-implementation (layer 10)

`src/CSurfaceManager.{h,cpp}`: `DWM_SWAPCHAIN_INFO` is 0x218 bytes. Token types: 1 GDI, 2 flip model, 3 blt, 5 capture, 6 GDI sysmem (`GetTokenType`; the name
`TokenType` clashes with a Windows type). `ConfirmPresentHistoryToken` takes 40 bytes.

Type 5 is `D3DKMT_PM_SCREENCAPTUREFENCE`. A GDI read of the screen gives its capture request a key (the request's
`hSection`, which is not a section: `CaptureBitsResponse::GetSection`), and the capture waits here until the fence with
that key (at +8) arrives, or for `m_cMaxCaptureFrames` frames. On 10240 the token adapter passes the fence
(`../../docs/win10-plan.md` §6, 2026-12-12). `Scheduler_CaptureFence` tests this.

Unclaimed tokens are `UnclaimedToken {UINT cAttempts; void *pToken}` records, as 10240's
`CLegacySurfaceManager::UnclaimedToken`. **BUG FIX:** `ProcessUnclaimedTokens` drops a token after 100 frames, as
10240's dwmcore does (`CCrossThreadComposition::PreRender` 0x1800212F0). The original kept each one until
`CleanupUnclaimedTokens`, at the composition's end, so a fence whose capture was answered without it (the capture
failed, or its frames ran out) was retried every frame for good.

`DxSetSwapChainBindingStatus` with handle 0 fails at line 889 with `E_INVALIDARG` during normal running. The call matches the original's code; it is harmless.
