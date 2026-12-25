# CDwmAppHost

The process. It owns the main thread and message loop, the hidden notification window, the session port, the eligibility decision, and the event log. All static: no instance, no base class, no vtable. The cross-class story is in `dwm.md`: §2 startup and exit, §3 threads and locks, §6 eligibility.

The WMI class it calls is `CWmiEdidInfo`.

## Statics

| Address | Name | Meaning |
|---|---|---|
| `0x10001A300` | `s_SessionPort` | `CSessionPort`. `CRedirectionState` at `+0xB0` |
| `0x10001B4B0` | `s_ServicePort` | `CPortClient` on `\UxSmsApiPort` |
| `0x10001B498` | `s_SessionInit` | `SESSION_INIT` |
| `0x10001B3A0` | `s_csRun` | `dwm.md` §3 |
| `0x10001A238` | `s_hMutexWait` | Guards `s_rgWaitHandles` |
| `0x10001A2A0` | `s_rgWaitHandles` | `DynArrayUntracked<HANDLE>`. `[0]` and `[1]` are events; `[0]` is the wake event; nothing signals `[1]` |
| `0x10001A1F0` | `s_hInstance` | |
| `0x10001A208` | `s_hWndNotify` | Cleared by `OnClose`. Into `StartupInfo` (OpenDWM): udwm sends it the input on the frames' rings, which win32k drops |
| `0x10001A1F8`, `0x10001A200` | `s_hPowerAcDcNotify`, `s_hPowerPersonalityNotify` | |
| `0x10001A164` | `s_protocolType` | 0 console, `0xFFFF` hibernating, else remote |
| `0x10001A168`, `0x10001A16C` | `s_dwLpcThreadId`, `s_dwMsgThreadId` | Written, used by ghosts |
| `0x10001B3FC`, `0x10001B3F8` | `s_dwPreferences`, `s_dwPolicies` | Masks below |
| `0x10001A170` | `s_compositionAssessmentResult` | 0 failed, 1 only without transparency, 2 with |
| `0x10001A174` | `s_dwLastEventID` | `ReportEventW` drops a repeat |
| `0x10001B404` | `s_dwCompositionDisabledDueToSysmemLimit` | 0, `0x4000233F` (user) or `0x40002340` (system): the event it logs |
| `0x10001B464` | `s_PowerSaveState` | 0 minimum, 1 typical, 2 maximum savings |
| `0x10001B490` | `s_fOnBatteryPower` | |
| `0x10001B698` | `s_ullMostRecentExceededNotification` | `GetTickCount64` of the last `MIL_MESSAGE` 7 |
| `0x10001A148` | `s_fLockingAllocations` | Shared with `StartDesktopComposition` |
| `0x10001A149` | `s_fCapabilityOverriddenByPolicy` | `DisallowComposition` |
| `0x10001A14A` | `s_fIsCompositedTheme` | |
| `0x10001A14B` | `s_fInRemoteSession` | Protocol neither 0 nor `0xFFFF` |
| `0x10001A14C` | `s_fCapabilityOverriddenByDwmHost` | `MIL_MESSAGE` 0xF. Cleared after a successful switch |
| `0x10001A14D` | `s_fRenderThreadFailure` | `MIL_MESSAGE` 0xE. Cleared by `OnDisplayChange` and `Restart` |
| `0x10001A14E` | `s_fProcessingModeChange` | Read only by `CWmiEdidInfo::RecordEdidInfo`, for the SQM record. Left set on failure |
| `0x10001A14F` | `s_fCompositionOnlyStateEnsured` (guess: name) | `EnsureCompositionOnlyState` has succeeded |
| `0x10001A1DC` | `s_fCompositionEnabledByPolicy` | |
| `0x10001B400` | `s_fCompositionDisabledDueToPoorPerformance` | Choice in `CShutdownCompositionUI` |
| `0x10001B408` | `s_fIsStarterEdition` | |
| `0x10001B409`, `0x10001B420` | `s_fAssessmentRecommendsOpaqueBlend`, `s_fPowerStateRecommendsOpaqueBlend` | Into `StartupInfo` |
| `0x10001B6A0` | `s_fIgnoreCompositionTimeExceeded` | |
| `0x10001B6A1` | `s_fDeliberateTermination` | Read by `WinMain`, **written by nothing**, so exit code `0xD00002FE` does not occur in this build |
| `0x10001A250`, `0x10001A270`, `0x10001A580` | `s_sysmemLimitChoicesUI`, `s_resourceBasedShutdownUI`, `s_disabledCompositionUI` | `CTaskDialog.md` |
| `0x10001B520`, `0x10001B658`, `0x10001B660` | Notifications | `CSystrayNotification.md` |

`MILINSTRUMENTATIONHRESULTLIST` (`0x1000153A8`) is `{0xD0000022, 0xD0000034}`, what the port's NTSTATUS failures look like while it closes. `Initialize` and `InitializeSessionPort` pass a static `{0x80070224}`, `WinMain` `{0xD00002FE, 0xD0000022, 0xD0000034, 0x80070224}`, and `VerifyDisplayModesViaMIL` `{0x88980406}`.

**`DwordRegistrySetting`** (16 bytes): name, flag, default.

| Table | Value | Flag | Default |
|---|---|---|---|
| `0x100014A40`, HKCU first | `Composition` | `0x01` | 1 |
| | `UseDPIScaling` | `0x02` | 1 |
| | `AnimationsShiftKey` | `0x04` | 0 |
| | `DisableDynamicShutdownUI` | `0x20` | 0 |
| | `DisableLockingMemory` | `0x40` | 0 |
| `0x100014B60`, HKLM first | `DisallowAnimations` | `0x01` | 0 |
| | `DisallowColorizationColorChanges` | `0x02` | 0 |
| | `DisallowComposition` | `0x04` | 0 |
| | `DisallowFlip3D` | `0x08` | 0 |
| | `DefaultColorizationColorState` | `0x10` | 0 |

`ReadRegistrySettings` reads each value from the first key that has it as `REG_DWORD`. A value of another type counts as absent, in that key only.

## `MIL_MESSAGE`

60 bytes, packed to 4. Fields this class reads:

| Type | Off | Meaning |
|---|---|---|
| 4 tier | `+0x10` | 0: `OnTriggeredInfoNotification` reevaluates, on the console |
| | `+0x14` | 0: no tier (`0x4000232F`) |
| | `+0x18` | Major version, below 2 is `0x40002330` |
| | `+0x20`, `+0x24` | Max texture |
| | `+0x28`, `+0x2C` | Capable when remote, on the console |
| | `+0x30` | Bits per pixel |
| | `+0x34`, `+0x38` | Into the assessment |
| 6, 0xE | `+0x08` | HRESULT |
| 0xC | `+0x08` | Percent of physical memory: `MilMsgSysMemUsageData` starts here |

`../dwmcore/src/milcore.h` calls `+0x0C` the tier and `+0x10`.. `MilGraphicsAccelerationCaps`. The names here follow what `dwm.exe` does with each field.

## Methods

Lines are the `MilInstrumentationCheckHR` arguments.

**Process**

| Method | Address | Behaviour | Lines |
|---|---|---|---|
| `Initialize` | `0x100005024` | `dwm.md` §2. `ImmDisableIME(-1)`, `WerSetFlags(8)`, heap termination, two ETW providers, the exception filter, `SetProcessShutdownParameters(2, 1)`, the wait list, the mutex, the window, the port | 91, 94, 97, 108, 111, 114, 115, 118, 119, 122, 127, 130 |
| `InitializeWindow` | `0x100003FC8` | Class `Dwm`; window `DWM Notification Window`, style `0xA0000000` (`WS_POPUP \| WS_MINIMIZE`). When `CreateWindowExW` sets no error, the code comes from `CheckGUIHandleQuota(1, E_OUTOFMEMORY, MILERR_WIN32ERROR)` | 159, 173 |
| `InitializeSessionPort` | `0x10000550C` | Port name in a 59-character buffer, request 1 on `\UxSmsApiPort` with 118 bytes, reply 16 bytes. The reply's HRESULT starts as `E_FAIL` | 654, 667, 677, `0x2AC`, 686 |
| `Run` | `0x1000019B0` | `OnThemeChanged`, `NotifySettingsChange(11)`, then pump and `WaitForAndProcessEvent`. On `WM_QUIT` with the window still there, `OnClose`. Ends on a failed wait | `0x3F4` |
| `WaitForAndProcessEvent` | `0x100001A28` | Takes the mutex, `MsgWaitForMultipleObjectsEx(..., 0x4FF, MWMO_INPUTAVAILABLE)` holding it. Index 0: nothing. Index `count`: messages. An index past that: `FatalError(E_UNEXPECTED, true)`. A dialog's thread: exit code, remove, process. Any other handle: nothing. `WAIT_FAILED` with no last error is success | 877, 895, 897, 901, 903 |
| `AddWaitHandle` | `0x10000E5E4` | `SignalObjectAndWait(handle[0], mutex)`, add, release. With `handle[0]` null, a plain wait | |
| `RemoveAndCloseWaitHandle` | `0x10000E674` | The same, then remove and close. Called on the main thread with the mutex already held, so `[0]` stays signalled and the next wait returns at once | |
| `Cleanup` | `0x10000E7BC` | Takes the active shutdown and disabled dialogs' threads out of the list (so they are not closed here), `CTaskDialog::Cleanup` on both, closes the rest, unregisters two providers, `TerminatePort`. `s_sysmemLimitChoicesUI` is left alone | |
| `OnClose` | `0x10000E960` | Under `s_csRun`, once: async `Shutdown` input, unregisters power, destroys the window, `PostQuitMessage(0)` | |
| `BeginExit` | `0x10000E9E0` | `Exit(0xC00002FE)` | |
| `Exit` | `0x10000EA00` | Event `0x40002331` with the code, unregisters Dwm-Dwm, `ExitProcess`. PORT10: first stops the session's display broker on 19041-19045 (`src/platform/DisplayBroker.h`, `dwm.md` §2) | |
| `FatalError` | `0x10000EA40` | `MilUnexpectedError` if asked, event `0xC000233C`, `Exit` | |
| `OnUnhandledException` | `0x10000E450` | `0x8898009F` with an OOM HRESULT in `ExceptionInformation[0]`: `FatalError`. Otherwise `MilUnexpectedError(E_UNEXPECTED)`, continue the search | |

**Eligibility** (`dwm.md` §6 has the tables)

| Method | Address | Behaviour | Lines |
|---|---|---|---|
| `ProcessModeChange` | `0x10000289C` | First match stops the checks. A failed `EnsureCompositionOnlyState` skips the switch and leaves `s_fCompositionEnabledByPolicy` as it was | `0x22E`, `0x24D` |
| `ReadRegistrySettings` | `0x100002758` | Original has 5 built in | |
| `RereadRegistrySettings` | (ours) | PORT10: both `ReadRegistrySettings` calls under `s_csRun`, nothing else. The receive shim calls it when winlogon hands over or takes back the user's keys (`../../docs/win10-plan.md` §6) | |
| `EnsureCompositionOnlyState` | `0x100002D48` | Once: `DwmVersionCheck(0x1EB79ED4)`, posts `0x401` | `0x3BE` |
| `VerifyGraphicsCapabilities` | `0x100002BE0` | The stages. Clears `+0x00` unless the assessment ran. Failure logs the reason. Stage 5. OpenDWM: with no display (`+0x14` = 0) stages 3 and 4 are skipped: verified, reason 0, `+0x00` set, max texture 0 (`dwm.md` §6, `../../docs/rdp-plan.md` I4) | |
| `VerifyDisplayModesViaGDI` | `0x100002CA0` | Stage 1. The size fields are written whatever happened. A display counts towards them before its depth check. No attached display was a failure with the reason the caller set; OpenDWM passes it (`../../docs/rdp-plan.md` Q7, I4: RdpIdd's monitor arrives only once the DWM has started). OpenDWM: the session's remote display (`src/platform/RemoteDisplay.h`, the build's remote display driver by device string) passes the console's WDDM check (`../../docs/rdp-plan.md` step 4) | |
| `VerifyDisplayModesViaMIL` | `0x100003438` | Stage 3. Under `s_csRun`. The command is `{9, 1}`, 8 bytes | `0xA4`, `0xA5`, `0xB7`, `0xC0`, `0xC6`, `0xCA`, `0xCF` |
| `VerifyGraphicsAssesment` | `0x100003320` | Stage 4. Sic. `DoAssessment` always runs, to store the result, even when policy decides. A policy above 2 keeps `0x4000232A` | |
| `DoAssessment` | `0x10000362C` | Hex-Rays shows `return 0`, read from the asm: `dwm.md` §6 | |
| `IsRemotingEnabled` | `0x10000DEC0` | Not RemoteApps, client allows DWM and themes. Four `WinStationGetConnectionProperty` calls, each result accepted only if it is exactly 1 and the value's type is 1. Event `RemotingCaps`. OpenDWM (`../../docs/rdp-plan.md` D7): the WPF channel, the first property, is still read and traced but no longer decides (Windows 7 required it: it said whether the client could draw Windows 7's remoted scene) | |
| `VerifyRemotingPolicy` | `0x10000E080` | `WinStationQueryInformationW` class `0x26`, 4 bytes. Stage 2 | |
| `SQMMirrorDriverName` | `0x10000E128` | Data point `0xD14`, the name cut to 63 characters, `(null)` if empty | |
| `IsCompositionCapable`, `IsCompositionActive` | `0x1000068F0`, `0x10000E414` | Through the port | |
| `IsCompositionBackOnSchedule` | `0x10000E428` | 75 seconds since the last notification | |
| `Restart` | `0x10000E5B0` | Clears the three disable reasons, invalidates, `ProcessModeChange` | |

**Events**

| Method | Address | Behaviour | Lines |
|---|---|---|---|
| `NotifyWndProc` | `0x100001B40` | `dwm.md` §3. `WM_CREATE` and `WM_HOTKEY` return 0 without `DefWindowProcW` | |
| `OnSettingChange` | `0x100001CD4` | `NotifySettingsChange(3)` for action 6 or 42 with any section, or 47 with `devices` | |
| `OnTriggeredInfoNotification` | `0x100001DAC` | `dwm.md` §6, under `s_csRun` | 233, 237, 243, 271, 301, 311 |
| `OnPowerBroadcast` | `0x100001E78` | Always `TRUE`. Opaque means on battery with maximum savings | |
| `OnRegisterPowerNotification` | `0x1000058F0` | Runs on the window's thread, for each handle not yet registered | `0x223`, `0x22B` |
| `OnThemeChanged` | `0x10000597C` | Composited before and after: `NotifySettingsChange(4)`. Otherwise `NotifyPolicyChange`. PORT10: the theme is opened through `src/platform/ThemeSource` (System backend: the original `OpenThemeData`/`CloseThemeData`). With the File backend, a `WM_THEMECHANGED` while composited returns early unless the backend or our theme file's path, size or write time changed (`../udwm/docs/udwm.md` §18). The receive shim also posts a `WM_THEMECHANGED` when the user's keys change, because the theme settings are the user's | `0x2DB`, `0x2DF` |
| `OnDisplayChange` | `0x100006750` | Clears the render failure, event `UdwmProcessModeChange_Info`, invalidates, `0x81`, `ProcessModeChange`. Its parameter is unused | `0x19C`, `0x19E` |
| `OnEndSession` | `0x10000EA80` | Logs `0x40002331` with `0x40010004` | |
| `HandleSysmemUsageNotification` | `0x10000A668` | Above 30 percent disable. Locking and above 25 stop locking. Not locking, below 22.5 and allowed: lock | `0x17F` |
| `ProcessPotentialOpacityChange` | `0x10000E4A0` | While composing | `0x26E` |
| `ProcessModalUIThreadResult` | `0x10000E308` | 1202 turn off, 1204 ignore | `0x61` |
| `ProcessSysmemLimitUIChoice` | `0x10000E370` | 1430 | `0x80` |
| `DisableDueToSysmemLimit` | `0x10000E3BC` | | `0x9D` |

**Reporting**

| Method | Address | Behaviour |
|---|---|---|
| `ReportEventAsync` | `0x100007C90` | Posts `0x405`, or `0x406` with the dword. `wParam` is `id << 16 \| 4` from the low word of the id, so only `0x4000xxxx` ids survive |
| `OnReportEvent` | `0x100007CE0` | Puts `0x40000000` back |
| `ReportEventW` | `0x100007D14` | One registration per event. The last id is stored only if the source registered |
| `ReportEventWithDword` | `0x10000E534` | `0x%x` as the one string |

`OnTaskbarNotify` (`0x10000EAB0`) gives a tray message to the notification that owns the icon. `OnNotifyAppDisabledComposition` (`0x10000EC2C`) reads the program and publisher with `SHGetSignatureInfo`, logs `0x40002332`, and with wParam set fills the dialog and shows the balloon. `OnRemoveDisabledNotification` (`0x10000EE94`), `OnNotifySettingsChangeDisabled` (`0x10000EED0`).

## Open questions

- Why `[1]` of the wait list exists. Both events are created alike, and only `[0]` is signalled.
- The name of `0x10001A14F`.
