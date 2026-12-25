# CWin32Redirection

One static method per message, 35 of them: each reads its payload, fires `RedirDwmUpdate` if it has one, and calls `g_windowManager`. No state, no object. `src/CWin32Redirection.h`, with the payloads in `src/RedirectionCommands.h`.

**Most are `void`,** because win32k is not waiting for any answer: a handler that fails has its result dropped here, and the message counts as handled. The result only exists where a sender can see it: through `phr`, which the sync routers point at the reply, `+0x2C`.

## Events

The third field of `RedirDwmUpdate` is the message id. The second is the port's `MessageId`. The first is:

| Field | Methods |
|---|---|
| The HWND | `NotifyActivationChange`, `NotifyChildClipRgnChange`, `NotifyOwnerChange`, `SetWindowAttribute`, `SnapshotWindow`, `NotifyExtendFrameIntoClientAreaRequest`, `NotifyBlurBehindWindowRequest`, `DxUpdateWindowSharedSurface`, `DxUpdateWindowRedirBltSurface`, `DxSetContentHostingInfo`, and `CreateSprite`, from its `+0x0C` |
| `+0x0C` of the message | `NotifyGhostChange`: the second HWND, not the first |
| 0 | `DestroySprite`, `DirtySprite`, `ZorderSprite`, `UpdateSprite`, `ShowSprite` |

No event: `NotifyChildCreate`, `Link`, `Unlink`, `Destroy`, `MoveSize`, `StyleChange`, `SetTuningScheme`, `DxBindSwapChain`, the three `SFM*`, `RecreateDisplaySet`, `CaptureScreenBits`, `DxGetWindowSharedSurface`, `DwmGetCompositionTimingInfo`, `DwmSetPresentParameters`, `DxModifyFrameDuration`, `DxSetFrameDuration`.

## Methods

Each forwards, with its fields in the order of `CMilWindowManager`'s method, unless noted.

| Address | Method | Notes |
|---|---|---|
| `0x7FF71985440` | `CreateSprite` | The flags by value, the RECT and window info by pointer into the message |
| `0x7FF719839D8` | `DestroySprite` | |
| `0x7FF7198C7E0` | `DirtySprite` | Passes the whole command |
| `0x7FF719832A0` | `ZorderSprite` | |
| `0x7FF71983F60` | `UpdateSprite` | Rebuilds a 44-byte `tagMINIWINDOWINFO` on the stack: the two RECTs, the two styles, and a last field of 0. Passes it only if `+0x10` is not 0 |
| `0x7FF71982E68` | `ShowSprite` | |
| `0x7FF719833B0` | `NotifyActivationChange` | |
| `0x7FF71982678` | `NotifyChildCreate` | PORT10: passes 0 for the ex style 2 Windows 7's message lacks |
| (ours) | `NotifyChildCreateEx` | PORT10: OpenDWM's `0x4F000023`, Windows 7's message and the window's ex style 2 at `+52` |
| `0x7FF719823F0` | `NotifyChildLink` | |
| `0x7FF71981F98` | `NotifyChildUnlink` | |
| `0x7FF719837E0` | `NotifyChildDestroy` | |
| `0x7FF7198185C` | `NotifyChildMoveSize` | Passes the whole command |
| `0x7FF71981780` | `NotifyChildStyleChange` | |
| `0x7FF71984450` | `NotifyChildClipRgnChange` | |
| `0x7FF71981B10` | `NotifyOwnerChange` | |
| `0x7FF719940A0` | `NotifyGhostChange` | |
| `0x7FF719845E4` | `SetWindowAttribute` | The HWND at `+8`. The result, which may be `E_NOTIMPL`, through `phr` |
| `0x7FF7198CE98` | `SetTuningScheme` | Both forms. `fEnable` as `!= 0` |
| `0x7FF71989160` | `DxBindSwapChain` | |
| `0x7FF719941C0`, `0x7FF719941DC`, `0x7FF71994200` | `SFMCreateLogicalSurface`, `SFMDestroyLogicalSurface`, `SFMLogicalSurfaceUpdateClip` | |
| `0x7FF71994128` | `SnapshotWindow` | |
| `0x7FF719941AC` | `RecreateDisplaySet` | |
| `0x7FF71987FA0` | `CaptureScreenBits` | Over the request, so a union. A format of 0 becomes 88, `B8G8R8X8`. The capture's own failure wins over success. The reply id is `0x80000007`, and format and section are 0 on failure |
| `0x7FF71987828` | `NotifyExtendFrameIntoClientAreaRequest` | |
| `0x7FF71986234` | `NotifyBlurBehindWindowRequest` | See below |
| `0x7FF719899F8` | `DxGetWindowSharedSurface` | Over the request. Failure: checked at `0x454`, list `0x7FF71997C08`, and the reply is left as the request but for the event id, written in all cases |
| `0x7FF7198A1B0`, `0x7FF7199421C`, `0x7FF71994324` | `DxUpdateWindowSharedSurface`, `DxUpdateWindowRedirBltSurface`, `DxSetContentHostingInfo` | Checks `0x4A2`, `0x4D1`, `0x4FB`, list `0x7FF71998FE8`. Their result is dropped by the router, so async senders never see it |
| `0x7FF71983D20` | `DwmGetCompositionTimingInfo` | 316 bytes into the port view; `0x8007000B` if it has no room |
| `0x7FF719943FC` | `DwmSetPresentParameters` | The reply id `0x8000000E` and `cBuffer`. Check `0x55A`, list `0x7FF7199CB10` |
| `0x7FF719944F0`, `0x7FF71994510` | `DxModifyFrameDuration`, `DxSetFrameDuration` | The first passes `+0x0C` as `fRelative` and `+0x10` as the duration (dwmapi writes them so); layer 4 had the names swapped, which a pass-through by position could not show |

**The blur region** is the one place a sender's pointer-free data needs validation. If `+0x14` is set, the view must exist, hold the 32-byte header, have `nCount <= 0xFFFF`, and hold `16 * (nCount + 2)` bytes, else `0x8007000B`. The manager reads from the view after that, in place: the sender shares the memory, so `nCount` could change between check and use (a read of `Candidate 8`, `dwmredir.md` §11).

## Tests

`Diff4_GatewayExhaustive` detours each manager method on both sides, and compares every argument, with each pointer given as its offset into the message. So each field's offset and width is proved, without a window. `Diff4_GatewayPortView` is the view's bounds. `Diff4_CaptureScreenBits` the capture, undetoured.
