# CRedirectionState

The composition lifecycle: the four-state machine of `dwm.md` §5, plus the port messages that `CSessionPort::ProcessCommand` does not handle itself. There is one instance, `CSessionPort::m_redirectionState` at `s_SessionPort+0xB0` (`0x10001A3B0`). Everything here runs on the port thread, except `SendSwitchRedirectionState`, which only sends. No base class, no vtable.

**Size:** `0x1C0`. `CRedirectionInfo` (`docs/CRedirectionInfo.md`) is a member, so its destructor and `CPortClient`'s run from `~CSessionPort`.

| Offset | Type | Name | Meaning |
|---|---|---|---|
| `+0x00` | `int` | `m_state` | 0 `Idle`, 1 `Restarting`, 2 `Ready`, 3 `HasDesktopComposition` |
| `+0x08` | `CPortClient` | `m_client` | Borrowed handle to this process's own port |
| `+0x60` | `CRedirectionInfo` | `m_info` | Its head is `CompositionInfo` |
| `+0x188` | `bool` | `m_fStartedWithoutDisplay` | OpenDWM (cleared by the constructor and read by nothing in the original): composition started with no display attached. Set by `StartDesktopComposition`, cleared by `StopDesktopComposition`; `HandlePolicyOrModeChange` restarts composition once a display is there (`dwm.md` §6, `../../docs/rdp-plan.md` I4) |
| `+0x189` | `bool` | `m_fUdwmStarted` | Ordinal 101 succeeded: teardown calls 102 and 103 only then |
| `+0x18A` | `bool` | `m_fShouldEnableComposition` | The last verdict. `NotifyOnDisqualification` sees the previous one, because the new one is stored after it returns |
| `+0x18C` | `GraphicsCapabilities` | `m_capabilities` | `dwm.md` §7 |
| `+0x1B8` | `bool` | `m_fCapabilitiesValid` | Until `InvalidateGraphicsCapabilities` |
| `+0x1B9` | `bool` | `m_fCompositionCapable` | Verified, or refused by policy (`0x40002338`, `0x40002339`) |
| `+0x1BC` | `UINT` | `m_uEnvironmentChangedMessage` | `DwmRedirectionEnvironmentChangedHint`. Registered here; no code in `dwm.exe` reads it |

## Methods

| Method | Address | Behaviour | Lines |
|---|---|---|---|
| Constructor | `0x100005A90` | | |
| `SetClientPort` | `0x100005BA0` | | |
| `IsCompositionActive` | `0x10000F17C` | State 3 | |
| `InvalidateGraphicsCapabilities` | `0x1000066F0` | | |
| `IsCompositionCapable` | `0x100006940` | `GetGraphicsCapabilities(null)`, then `+0x1B9` | |
| `SendSwitchRedirectionState` | `0x100006D74` | `0x40000024` with `{id, input}`, 8 bytes | `0x613` |
| `ProcessInput` | `0x100002588` | The table in `dwm.md` §5. Turns `0x88980700` into success | `0x7E`, `0x84`, `0x88`, `0x8E`, `0x92`, `0x9B`, `0xA2` |
| `HandlePolicyOrModeChange` | `0x100002618` | Evaluate. OpenDWM: a yes in state 3 restarts (as a no does) when composition started without a display and the new capabilities have one | `0xE3`, `0x100`, `0x10B`, `0x11C`, `0x124` |
| `RestartRedirection` | `0x100002650` | State 2 starts, others restart, state 1 does nothing | `0x16E`, `0x17B` |
| `StartRedirection` | `0x1000026A0` | With a yes verdict. A failed bring-up logs `0x4000232A` and the result becomes `StopRedirection`'s | `0x1A1`, `0x1AF` |
| `RestartTransportAndRedirection` | `0x100006BF8` | `StopRedirection`, post input 3, state 1. If the post fails the state stays as `StopRedirection` left it, 0 | `0x145`, `0x147` |
| `StopRedirection` | `0x100006C4C` | | `0x1D2`, `0x1D9` |
| `StartTransport` | `0x100002A60` | `0x88980415` and `0x88980416` become `0x88980700`; any failure runs `StopTransport` | `0x205`, `0x20E`, `0x213`, `0x219`, `0x230`, `0x239`, `0x246` |
| `StopTransport` | `0x100006DD0` | `DwmShutdownTransport` clears the two handles itself, in dwmredir | `0x266`, `0x26B`, `0x276` |
| `StartDesktopComposition` | `0x10000379C` | Under `s_csRun` | `0x2EF`, `0x2FD`, `0x313`, `0x320`, `0x327`, `0x32F`, `0x33B`, `0x33C` |
| `StopDesktopComposition` | `0x100006A84` | Does not stop on failure | `0x360`, `0x366`, `0x369`, `0x36C` |
| `ShouldEnableComposition` | `0x100002508` | `dwm.md` §6. If `ProcessPotentialOpacityChange` fails, `NotifyOnDisqualification` is skipped and the verdict is no | `0x3EC` |
| `GetGraphicsCapabilities` | `0x100001D50` | Returns `fVerified`. From state 0 it starts and stops the transport itself | |
| `NotifyOnDisqualification` | `0x1000023D8` | Reasons `0x4000232C`, `0x4000232E`, `0x40002338`, `0x40002344` use `LastDisqualifiedCompositionSignature`. Reason 0, opaque recommended and colorization unreadable uses `LastDisqualifiedTransparencySignature` | |
| `HandleProtocolChange` | `0x100001E54` | No change, no effect | `0x662` |
| `ProcessClientDisconnect` | `0x1000063E8` | Each table is released even when another fails; the first failure is returned | `0x637`, `0x640`, `0x646`, `0x64A` |
| `DispatchMilMessage` | `0x100001240` | Above state 2 to dwmredir. Otherwise, or on failure, `DwmRedirectionManagerFailMessage`. `DWM_E_COMPOSITIONDISABLED` is returned as success: that is the sender's answer | `0x5E9`, `0x5F0` |
| `ProcessCommand` | `0x100001410` | `dwm.md` §4 | Below |

**`ProcessCommand`'s lines,** decimal because that is how Hex-Rays shows the shared failure path:

| Id | Kind | Length | Handler | Access |
|---|---|---|---|---|
| `0x4000000D` | Sync | 1405 | | |
| `0x4000001B` | Sync | 1464 | | |
| `0x4000001C` | Sync | 1415 | 1424, input 1428 | |
| `0x4000002D` | Sync | 1446 | | |
| `0x40000030` | Sync | 1435 | | |
| Other | Sync | | 1472 | |
| `0x4000001C` | Async | 1342 | 1355, input 1361 | `0x556` |
| `0x40000024` | Async | 1273, range 1280 | 1283 | `0x507` |
| `0x40000032` | Async | 1309 | 1312 | Dropped without a check |
| `0x40000033` | Async | 1327 | `0x532`, 1334 | Dropped without a check |
| `0x40000039` | Async | | 1294 | `0x512` |
| `0x4000003A` | Async | | 1319 | Dropped without a check |
| `0x40000046` | Async | 1373 | 1382 | `0x56A` |
| Other | Async | | 1394 | |

**Expected-code lists** (they suppress the capture record, so the differential tests detour `MilInstrumentationCheckHR` to compare them):

| List | Values | Used by |
|---|---|---|
| `0x1000156B0` | `0x88980700` | `ProcessInput`, `HandlePolicyOrModeChange`, `RestartRedirection`, `StartRedirection`, `RestartTransportAndRedirection` |
| `0x100014D00` | `0x88980415`, `0x88980416`, `0x88980700` | `StartTransport` |
| `0x10001B418` | `0x88980700`, `0x8007001F` | `StartDesktopComposition` |
| `0x10001B258` | `0x80070032`, `0x88980701` | Ordinal 101 only |

The second elements of the last two lists are filled in at first use in the original, because they come from `HRESULT_FROM_WIN32`. In `/src` they are constants.

**Reimplementation notes.** `/src` initializes three values the original leaves on the stack: the signature when `DwmRegGetPreferenceDword` finds nothing, the marshal type when `MilChannel_GetMarshalType` fails, and `fRemain` when `DwmRedirectionManagerShouldRemainOnHibernate` fails (not read on that path). Where the original compares garbage, `/src` compares 0.

**Relationships.** `CSessionPort` routes here. `CDwmAppHost` holds the verdict logic, and `ProcessModeChange` (layer 5) feeds inputs 0 and 1 in through `SwitchRedirectionState`.

Open questions: none.
