# dwm.exe architecture

Anything that exceeds the bounds of a single class. Facts read from code are unmarked; `(guess)` marks inference. Addresses use each module's IDA image base; those without a module name are dwm.exe's.

---

## 1. Position

`dwm.exe` decides whether the desktop is composed and supervises the modules that do the work. It computes almost nothing itself.

```
uxsms (service) ──CreateProcessAsUser, \UxSmsApiPort──► dwm.exe ◄──session port── dwmapi (every client), win32k (kernel messages)
                                                          │
                     ┌────────────────────────────────────┼─────────────────────────┐
                     ▼ imports                            ▼ LoadLibrary, ordinals   ▼ imports
                  dwmredir ──IDwmRedirectionClient──►  uDWM.dll                  dwmcore (transport channel, tier query)
```

Binaries analysed for this document. win32k and user32 are SP1, as on the VM; `dwm.exe` runs on them unchanged.

| Module | Version | Size | Role here |
|---|---|---|---|
| `dwm.exe` | 6.1.7600.16385 | 120,320 | This project. Byte-identical to the VM's. |
| `dwm.exe.mui` | 6.1.7600.16385 | 16,896 | Strings, dialog, event messages, ETW maps |
| `uxsms.dll` | 6.1.7600.16385 | 38,912 | Parent service |
| `dwmapi.dll` | 6.1.7601.18917 | 82,944 | Client of the session port |
| `dwmredir.dll` | 6.1.7601.17514 | 128,512 | Receives dispatched messages |
| `win32k.sys` | 6.1.7601.24542 | 3,233,280 | Kernel sender |
| `user32.dll` | 6.1.7601.24545 | 1,010,688 | Private entry points |

The contract constant `DwmVersionCheck(0x1EB79ED4)` is the same in RTM and SP1 (`../udwm/docs/udwm.md` §17).

## 2. Process lifetime

**Start.** uxsms keeps one `CSessionAnchor` per session (`CSessionManager::SessionStartup`, on the `3` message that `DwmpStartupViaUserInit` sends from userinit, and for existing sessions when the service starts). `CreateSessionProcessAndRegisterWait` runs
`%SystemRoot%\system32\Dwm.exe` with `CreateProcessAsUserW` on the session user's token, desktop `WinSta0\Default`, flags `0x4000424` (suspended, Unicode environment, default error mode), registers a thread pool wait on the process and resumes it.

**Initialization** (`WinMain`, `CDwmAppHost::Initialize`, in order):
1. `SetErrorMode(0x8001)`, Dwm-Dwm ETW provider.
2. `ImmDisableIME(-1)`, `WerSetFlags(8)`, `HeapSetInformation` (terminate on corruption).
3. Dwm-Udwm and WER trigger providers, `SetUnhandledExceptionFilter(OnUnhandledException)`, `SetProcessShutdownParameters(2, 1)`.
4. Wait-handle list with two events, `s_hMutexWait`.
5. `InitializeWindow`: class `Dwm`, hidden window `DWM Notification Window` (`0xA0000000`), the `CSystrayNotification` parent.
6. `InitializeSessionPort` (below).
7. `CGhostMgr::Initialize`. PORT10: just before it, on 19041-19045, the session's DWM starts the session's display
   broker if `Initialize` succeeded (`src/platform/DisplayBroker.h`; `../../docs/rdp-plan.md` I5). The broker is
   `DispBrokerDesktop.SessionBrokerInstance`, as 19041's uDWM hosts it. win32k forwards the session's monitor
   arrivals and `SetDisplayConfig` calls to it, and without it a WDDM remote session's indirect monitor never gets a
   mode. It runs on a thread of its own in the MTA until `Exit`, whether composition is on or off. A hosted DWM has
   none, because it runs beside Windows' own.
8. `Run`: `OnThemeChanged`, `NotifySettingsChange(11)`, then the message loop. **`OnThemeChanged` starts composition**: `s_fIsCompositedTheme` was false, so it calls `NotifyPolicyChange`, and `0x40000039` runs the first `ProcessModeChange` on the port thread. The reference session shows this order (§11). PORT10: on Windows 10, `Run` waits for that first `ProcessModeChange` to finish (at most 10 s) before the loop, because winlogon starts LogonUI once the DWM is input-idle, as 10240's dwm.exe composes before its loop (`src/platform/StartupGate.h`; `../docs/win10-plan.md` §6, 2026-11-27, Remote Desktop).

**`InitializeSessionPort`:**
1. `CSessionPort::InitializePort` creates the event, seeds `rand` with the tick count and creates `[\Sessions\<id>]\BaseNamedObjects\Dwm-%04X-ApiPort-%04X` with `NtCreateWaitablePort` (connection info 64, message 512, pool 0x2000), starts the port thread at priority 15, connects `CRedirectionState`'s client to the port, and calls `RegisterSessionPort(port, event)`.
2. Win32k's `xxxDwmProcessStartup`: if a DWM is already registered in the session it sends it `0x4000003B`, and fails if that one survives. Otherwise it stores the port and sends `0x40000032` with the session protocol. `s_protocolType` starts at 0 (console), so on the console this message changes nothing; in a remote session it triggers `ProcessModeChange`.
3. `InitializePort` signals `DwmStartupEvent`, for `DwmpStartupViaUserInit`.
4. `\UxSmsApiPort` request 1 sends the port name (118 bytes) and returns `SESSION_INIT`.
5. `SetSessionInitInfo` keeps uxsms's pid and duplicated process handle, and registers `TerminateIfOrphaned` on the handle: if uxsms dies, `dwm.exe` exits `0xD0000450`.

**Ending:**

| Trigger | Path | Exit code |
|---|---|---|
| `0xF0000000` from the uxsms pid | `BeginExit` | `0xC00002FE` |
| 10240 takeover: winlogon's exit request at the session's end (`0x20000001` as `0xF0000000`, ours, PORT10) | `BeginExit`, still registered (`CSessionPort.md`, "At the session's end") | `0xC00002FE` |
| `WM_CLOSE`, `WM_DESTROY`, `WM_QUIT` | `OnClose` (async `Shutdown` input to the state machine), `Run` returns, `Cleanup` | `Run`'s result, or `0xD00002FE` if `s_fDeliberateTermination` |
| uxsms died | `TerminateIfOrphaned` | `0xD0000450` |
| 10240 takeover: dwm.exe's IFEO value no longer names OpenDWM (ours, PORT10: `dwmswitch system32`) | `CSessionPort::StepAside`: the session port closed, still registered, so win32k asks winlogon for the next DWM | `0xD0000450` |
| Fatal error, OOM on the port thread, MIL message 6 | `FatalError`: event `0xC000233C`, `Exit` | The HRESULT |

`Exit` logs event `0x40002331` with the code, unregisters ETW and calls `ExitProcess`. PORT10: it first stops the
display broker (at most 3 s), so that the session's next DWM can start its own. `OnEndSession` logs the same event with `0x40010004`.

**uxsms's reaction** (`CSessionAnchor::HandleProcessExit`): it does **not** restart `dwm.exe` if the process lived under 60 seconds, or exited with `0xC00002FE`, `0x40010004` or `0xC0000142`. Otherwise it restarts it, with `SESSION_INIT+0` = 1 (a restart). Once the rule has stopped it, nothing restarts it until `uxsms` itself restarts. So **a `dwm.exe` that keeps failing early leaves the session on Basic rather than looping**, which makes VM swaps safe. On session end uxsms sends `0xF0000000`, waits 10 seconds, then calls `TerminateProcess`.

`IsPrivilegedLpcClient`: a client of `\UxSmsApiPort` is privileged if it is the session's DWM or a child of it. Only privileged clients may send request 1, and only once per process start. The port's security allows connect to everyone.

## 3. Threads and locks

| Thread | Created by | Runs |
|---|---|---|
| Main | process | Message loop, `NotifyWndProc`, UI completion through wait handles |
| Port | `CPortBase::StartPortThread`, priority 15 | Every port message: state machine, `ProcessModeChange`, dispatch into dwmredir and udwm |
| Orphan wait | `RegisterWaitForSingleObject` | `TerminateIfOrphaned` (10240 takeover: `StepAside`, on a change to dwm.exe's IFEO key) |
| Thread pool | `QueueUserWorkItem` | `GhostLPCThreadProc` |
| Superclass | `CGhostMgr::Initialize` | Exits after `SuperclassGhosts` |
| Ghost, one per desktop, at most 64 | `CGhostThread::CreateWorkerThread` | Ghost windows of that desktop |
| Dialog, one per active dialog | `CThreadHandle`, `CTaskDialog::RawThreadProc` | `TaskDialogIndirect` |
| udwm event thread, dwmcore threads | those modules | `../udwm/docs/udwm.md` §3, `../dwmcore/docs/dwmcore.md` §9 |

**The port is the process's work queue.** Other threads do not change composition state directly. They connect a stack `CPortClient` to the process's own port and send a message: `NotifySettingsChange` (`0x4000002F`), `NotifyPolicyChange` (`0x40000039`), `SendSwitchRedirectionState` (`0x40000024`), `StopPortThread` (`0xFFFFFFFF`). The handlers check that the sender's pid is this process. Conversely, the port thread reaches the main thread by `PostMessageW` to `s_hWndNotify`:

| Message | Handler | Purpose |
|---|---|---|
| `0x400` | `OnTaskbarNotify` | Tray icon callback |
| `0x401` | `OnRegisterPowerNotification` | Power setting registration, on the window's thread |
| `0x402`, `0x403`, `0x404` | `OnNotifyAppDisabledComposition`, `OnRemoveDisabledNotification`, `OnNotifySettingsChangeDisabled` | UI |
| `0x405`, `0x406` | `OnReportEvent` | Event log, with and without a dword |

**Locks:**
- `s_csRun` (`CDwmCS`) guards composition state: `ProcessModeChange`, `ShouldEnableComposition`, `StartDesktopComposition`, `VerifyDisplayModesViaMIL`, `ProcessRequestEnableChange`, `OnTriggeredInfoNotification`. It is taken around the whole bring-up, so calling into udwm happens with it held.
- `s_hMutexWait` guards `s_rgWaitHandles`. `WaitForAndProcessEvent` holds it while parked in `MsgWaitForMultipleObjectsEx`, and releases it when any wait handle signals. `AddWaitHandle` and `RemoveAndCloseWaitHandle` get it by signalling handle 0 with `SignalObjectAndWait`, which wakes the main thread so that it lets go. Handle 1 is created the same way, but nothing signals it.
- `CLock` per ghost object. Observed order: `CGhostMgr`, then `CGhostThread` or `CGhostProcess`.
- No path takes `s_csRun` from a ghost lock. (Reading of the call sites.)

## 4. Session port

Each port message is a `PORT_MESSAGE` (40 bytes) followed by a command header, and there are **two header forms**. The top bit of `u2.s2.Type` means kernel-originated and cannot be forged from user mode, so it is the authentication.

| Sender | `Type` | `+0x28` | `+0x2C` | Payload | Minimum `TotalLength` |
|---|---|---|---|---|---|
| User | 1 or 3 | Id | HRESULT in the reply | `+0x30`, starting with a copy of the id | 48 |
| Kernel | `0x8001` or `0x8003` | Id | Payload starts here | | 44 |

`Type` 1 is sync (`LPC_REQUEST`), 3 async (`LPC_DATAGRAM`), 5 disconnect, 10 connect. A connect from our dwmapi carries the OpenDWM protocol hello, which ours answers and the original ignores (`../docs/protocol.md`). Total size at most 512 (`LpcVerifyOutgoingPayloadSize`). Kernel senders use `LpcRequestWaitReplyPort` with **no timeout** (ghosts), so a sync message that gets no reply blocks its thread until the port dies. `DwmSyncFlushLPCQueue` and `DwmSyncRequestTerminateOrphan` use the `Ex` form, which also returns on alert or timeout.

**Messages `dwm.exe` handles itself:**

| Id | Kind | Sender | Payload | Handler | Check |
|---|---|---|---|---|---|
| `0x4000000A` | Async, kernel | `xxxSetDeskWallpaper` | | `NotifySettingsChange(2)` | |
| `0x4000000B` | Async, kernel | `DwmAsyncNotifyWindowShadowChange` | | `NotifySettingsChange(0x100)` | |
| `0x4000000D` | Sync | `DwmGetTransportAttributes` | Reply 12 bytes | `ProcessRedirectionGetTransportAttributes` | Data 12 |
| `0x4000001B` | Sync, kernel | `DwmSyncFlushLPCQueue` | | Empty reply: the reply is the point, it proves earlier messages were handled | Data 4 |
| `0x4000001C` | Sync | `DwmEnableComposition` | Action | `ProcessRequestEnableChange(pid, action)` | Data 16 |
| `0x4000001C` | Async, kernel | `DwmAsyncRequestEnableChange` | Action | `ProcessRequestEnableChange(4, action)`: pid 4 stands for the kernel | Kernel, data 8 |
| `0x40000024` | Async | Self | Input | `ProcessInput` | Own pid, data 16, input < 6 |
| `0x4000002A` | Async | `DwmpRestartComposition` | | `CDwmAppHost::Restart` | |
| `0x4000002D` | Sync | `DwmEnableMMCSS` | Enable | `EnableMMCSS` and `PlayingVideo` | Data 16 |
| `0x40000030` | Sync | `DwmpIsCompositionCapable` | Reply dword | `IsCompositionCapable` | Data 20 |
| `0x40000032` | Async, kernel | `DwmAsyncNotifyProtocolChange` | Protocol | `HandleProtocolChange` | Kernel, data 8 |
| `0x40000033` | Async, kernel | `xxxUserPowerStateCalloutWorker` | | `DwmRedirectionManagerShouldRemainOnHibernate`, else `HandleProtocolChange(0xFFFF)` | Kernel, data 4 |
| `0x40000036` | Sync or async, kernel | `xxxSendSyncGHOSTINFO`, `SendAsyncSGHOSTINFO` | `GHOSTINFO` | `HandleGhostMsg` | |
| `0x40000039` | Async | Self | | `ProcessModeChange` | Own pid |
| `0x4000003A` | Async, kernel | `xxxResetDisplayDevice` (10240: `0x40000036`, translated) | | `OnDisplayChange` | Kernel |
| `0x4000003B` | Sync, kernel | `DwmSyncRequestTerminateOrphan` | | If the uxsms handle is signalled, `TerminateIfOrphaned`; replies otherwise | Data 4 |
| `0x40000046` | Async, kernel | **None found** in these win32k, dwmredir or dwmapi builds | HRESULT | `OnTriggeredInfoNotification` as MIL message 6 (fatal) | Kernel, data 8 |
| `0xF0000000` | Async | uxsms (10240: winlogon's sync `0x20000001`, `DwmpRequestProcessShutdown`, translated after an S_OK reply) | | `BeginExit` | Sender is uxsms's pid (10240: winlogon's) |
| `0xFFFFFFFF` | Async | Self | | Disconnects every client, ends the port thread | Own pid |

**Messages `dwm.exe` sends that end elsewhere** (through its own port, to udwm's `ProcessAsyncDwmMessage`): `0x40000022` `StartupBegin`, `0x40000023` `StartupEnd`, `0x4000002E` `ModeChange`, `0x4000002F` `SettingsChange` (with flags, below).

**Everything else** goes to `DwmRedirectionManagerDispatchMessage` if the state is above `Ready` (state > 2), or `DwmRedirectionManagerFailMessage` with `DWM_E_COMPOSITIONDISABLED` (`0x80263001`) otherwise (`CRedirectionState::DispatchMilMessage`). For sync messages `CSessionPort::ProcessCommand` replies through `ReplyToRequest` unless `SetMessageReplyAsync` was called. `dwm.exe` routes these, it does not understand them; they are in `../udwm/docs/CWindowList.md`. Dwmapi's mapping fills the names udwm listed as open (`../udwm/docs/udwm.md` §5):

| Id | dwmapi function | Id | dwmapi function |
|---|---|---|---|
| `0x40000017` | `DwmDefWindowProc` | `0x40000028` | `DwmpGetColorizationParameters` |
| `0x40000019` | `DwmExtendFrameIntoClientArea` | `0x4000002B` | `DwmpStartOrStopFlip3D` |
| `0x4000001A` | `DwmDefWindowProc` | `0x40000035` | `DwmpGetGlobalState` |
| `0x4000001D` | `DwmpRegisterThumbnail` | `0x4000003D` | `DwmpActivateLivePreview` |
| `0x4000001E` | `DwmUpdateThumbnailProperties` | `0x4000003E` | `DwmSetIconicThumbnail` |
| `0x4000001F` | `DwmUnregisterThumbnail` | `0x40000040` | `DwmpQueryThumbnailType` |
| `0x40000020` | `DwmEnableBlurBehindWindow` | `0x40000041` | `DwmSetIconicLivePreviewBitmap` |
| `0x40000021` | `DwmQueryThumbnailSourceSize` | `0x40000042` | `DwmInvalidateIconicBitmaps` |
| `0x40000027` | `DwmpSetColorizationParameters` | | |

From dwmapi's side (`../dwmapi/docs/dwmapi.md` §4, which has every payload and reply layout): `0x40000019` and `0x40000020` go to dwmredir's
`DwmProcessSyncRequest`, not udwm, and the **`0x8000xxxx` family** (`0x80000001`, `3`, `4`, `5`, `0x8000000C`, `D`, `F`, `0x10`, `0x11`: the DX
redirection exports, `DwmGetCompositionTimingInfo`, `DwmSetPresentParameters`, the frame durations, `DwmFlush`) all take this "everything else"
path to dwmredir's `DwmProcessSyncRequest` and `DwmProcessAsyncMessage`, which check each `DataLength` exactly. `0x4000000F`, `0x80000002` and
`0x8000000E` are reply tags, not ids. `0x40000025` (`DwmpIsSessionDWM`) is sent to `\UxSmsApiPort`, never to this port. Every size dwmapi
sends matches its receiver's check.

`tools/msgids.py` regenerates the full cross-reference, including win32k's `DwmAsync*`; dwmapi's copy also knows the `0x8000xxxx` family.

`NotifySettingsChange` values (`DwmRedirectionNotifySettingsChanges`): 11 from `Run`, 3 settings, 4 theme (when composition stays), 8 system colors, 0x10 with 0x20 or 0x40 for opacity (assessment, power), `0x81` display change, 2 wallpaper, `0x100` shadows. udwm interprets them (`../udwm/docs/CWindowList.md`).

**Connect.** `CSessionPort::ProcessConnect` accepts the uxsms pid, or any process for which `CheckDesktopByThreadId` passes, meaning a GUI thread in this session, on the same desktop as the port thread (`NtUserCheckDesktopByThreadId`). `PORT_CONTEXT` is 0x30 bytes, and `+0x08` is the `REMOTE_PORT_VIEW` handed to dwmredir (after Windows 7, a message's own ALPC view takes its place: `CPortBase.md`). `CPortBase` counts connections per pid, and `ProcessDisconnect` runs `ProcessClientDisconnect` when a pid's last one goes, which is what releases that process's overrides.

**`IPortMessage` contract.** dwmredir calls slots 0 `AddRef`, 8 `Release`, 0x10 `GetPortMessage`, 0x18 `ReplyToRequest`, 0x20 `SetMessageReplyAsync`, and `AsyncFlushQueue` keeps the message past the dispatch. `CPortMessage` is 0x228 bytes: `IPortMessage` vtable, `CMILRefCountBase` part at `+8`, `+0x18` async flag, `+0x20` port, `+0x28` the 512-byte buffer. After each message the port thread calls `ReuseMessage`: if the reply went async it releases the object and allocates another.

**Rejected messages get no reply.** A sync message below the minimum length, and a `0x4000003B` that is not from the kernel or has the wrong size, return without a reply, so the sender waits until the port dies. Only a client that breaks the protocol gets there, and it blocks only itself. Kept.

## 5. Lifecycle

States and inputs are the original's names, from the ETW maps (§9).

| State | Name | Meaning |
|---|---|---|
| 0 | `Idle` | No transport |
| 1 | `Restarting` | Torn down, waiting for its own input 3 |
| 2 | `Ready` | Transport and channel up, not composing. Also how the device is queried. |
| 3 | `HasDesktopComposition` | udwm running, kernel redirection on |

`ProcessInput(input)` first checks `s_fIsStarterEdition`: on Starter every input is a no-op. Otherwise:

| Input | 0 Idle | 1 Restarting | 2 Ready | 3 HasDesktopComposition |
|---|---|---|---|---|
| 0 `HintPolicyOrModeChanged` | Evaluate | No-op | Evaluate | Evaluate |
| 1 `HintTransportChanged` | Restart: state 1 | No-op | Restart: stop transport, state 1 | Restart: stop all, state 1 |
| 2 `StartRedirection` | Evaluate unless overridden | No-op | Evaluate unless overridden | No-op unless overridden, then evaluate |
| 3 `RedirectionStopped` | Evaluate | State 0, evaluate | State 0 without teardown, evaluate | State 0 without teardown, evaluate |
| 4 `Shutdown` | No-op | No-op | Stop transport | Stop composition and transport |
| 5 `HintRequestEnableChange` | As input 2 | As input 2 | As input 2 | As input 2 |

"Overridden" means an application or the kernel holds composition off (`IsDesktopCompositionOverridden`: the `+0x40` table is not empty).

**Evaluate** (`HandlePolicyOrModeChange`), no-op in state 1:
1. In state 0, `StartTransport`, reaching state 2.
2. `ShouldEnableComposition` stores the verdict at `+0x18A`.
3. Verdict yes in state 3: event `UdwmRefreshDesktopComposition_Info`, send `0x4000002E`. Composition stays, and udwm re-reads settings. OpenDWM: not when composition started without a display and one is there now (`+0x188`, §6): step 4 restarts it.
4. Otherwise `RestartRedirection`: in state 2, `StartRedirection` (bring-up if the verdict is yes); in state 3, `RestartTransportAndRedirection`, so **turning composition off goes through a full restart**.
5. If still in state 2, `StopTransport`. A session that is not composing therefore idles in state 0, not 2.

**Restart** (`RestartTransportAndRedirection`): `StopRedirection`, post input 3 to its own port, state 1. Input 3 arrives after everything already queued has drained, and only then does evaluation run. That is the purpose of state 1.

**Bring-up** (`StartDesktopComposition`, under `s_csRun`):
1. Build `StartupInfo` (§7), set `CRedirectionInfo+0x20`.
2. `MilCompositionEngine_UpdateSchedulerSettings(15, 3)`.
3. Console only: `D3DKMTSetProcessSchedulingPriorityClass(5)`.
4. `EnsurexDWM`: `uDWM.dll` from dwm.exe's folder (the original: by name), ordinals 101-103, kept loaded.
5. `CTaskDialog::Deactivate(s_disabledCompositionUI)`.
6. Ordinal 101 `DwmClientStartup`.
7. `DwmRedirectionManagerLockMemoryAllocations`: off if `DisableLockingMemory`, on for the console only.
8. `KernelRedirectionStartup`: send `0x40000022`, `DwmStartRedirection(1)`, send `0x40000023`. This runs on the port thread, so both messages queue behind the current one: the reference session shows udwm handling them after state 3.
9. State 3. OpenDWM: `+0x188` = no display at the verdict (§6).

Failure of any step: `StopDesktopComposition(true)` (skips the kernel shutdown), result `0x88980700`, and `StartRedirection` logs `0x4000232A` and calls `StopRedirection`, whose result replaces the failure.

**Teardown** (`StopDesktopComposition(fSkipKernel)`): `DwmStopRedirection`; if udwm started: ordinal 102, `DwmRedirectionManagerShutdown`, ordinal 103; clear `+0x20`; state 2; console only: `SetProcessWorkingSetSize(50 pages, 345 pages)` and priority class 2. Teardown does not stop on failure: it keeps the first HRESULT and continues.

**Transport.** `StartTransport`: `DwmInitializeTransport`, `MilConnection_CreateChannel`, `MilConnection_HandleSfmEventOnPartition`, state 2, event. `0x88980415` and `0x88980416` from it become `0x88980700` quietly. `StopTransport` reverses it. `GetGraphicsCapabilities` can start the transport temporarily from state 0 to query the device. OpenDWM (`../../docs/rdp-plan.md` D8): always the local transport, `StartupInfo+0x10` clear. Windows 7's refused a remote session whose `IsRemotingEnabled` was false (`0x88980416`, line `0x205`) and otherwise set `+0x10` for dwmredir's TS transport, the client composing.

**Overrides and counts** (`CRedirectionInfo`, tables of `{pid, count}`): `+0x40` composition overrides, `+0x88` MMCSS, `+0xD0` video. The action values of `ProcessRequestEnableChange`: 1 releases one count; others add one, and 0 also shows the notification. Input 5 is asked for when a new process enters the table while composing, and when the table empties (`docs/CRedirectionInfo.md`). On disconnect all of a pid's counts go at once.

## 6. Eligibility

Two stages. The first is cheap and policy only; the second asks the hardware and is cached.

**`ProcessModeChange`** (under `s_csRun`) rereads `Software\Microsoft\Windows\DWM` and the policy key, and sets `s_fCompositionEnabledByPolicy`. The first match stops the checks:

| # | Condition | Event | Result |
|---|---|---|---|
| 1 | Policy `DisallowComposition`, or MIL message 0xF | `0x40002334` | No |
| 2 | `s_fCompositionDisabledDueToPoorPerformance` (PORT10: set on Windows 7 only) | `0x4000233A` | No |
| 3 | `s_dwCompositionDisabledDueToSysmemLimit` | Its value, `0x4000233F` (user) or `0x40002340` (system) | No |
| 4 | No composited theme (`OpenThemeData(DWMWindow)`) | `0x4000232B` | No |
| 5 | Preference `Composition` is 0 | `0x4000233B` | No |
| 6 | `s_protocolType == 0xFFFF` | None | No, silently. Only `0x40000033` sets this: hibernating, unless dwmredir asks to remain |
| 7 | `s_fRenderThreadFailure` | `0x4000232A` | No |
| 8 | `SM_STARTER` | None | Yes, sets `s_fIsStarterEdition` (and the state machine then ignores every input) |
| 9 | `EnsureCompositionOnlyState` fails (`DwmVersionCheck`) | | Error |

Then it records `s_fInRemoteSession` and calls `SwitchRedirectionState`: input 1 if the remote state changed, else 0.

**`ShouldEnableComposition`:** no if overridden (`0x40002335`) or not enabled by policy. Otherwise `GetGraphicsCapabilities`, cached in `CRedirectionState+0x18C` until `InvalidateGraphicsCapabilities`. If the reason is a mirror driver while composing, the settings-change UI is posted. If the opaque recommendation changed, `ProcessPotentialOpacityChange` and `0x4000233D`. `NotifyOnDisqualification` shows the tray notification when the signature differs from the registry's `LastDisqualified*Signature`.

**`VerifyGraphicsCapabilities`**, the stages of ETW map `Verify_Capabilities`:

| Stage | Check, in order | Reason |
|---|---|---|
| 1 `DisplayModeViaGdi` | For each attached device (`EnumDisplayDevicesW(..., 2)`): state flag `0x2000000` | `0x4000232A` |
| | Mirroring driver (flag 8) | `0x40002333` |
| | `dmFields` lacks `0x5C0000` | `0x40002336` |
| | Not 32 bpp | `0x4000232C` |
| | Console, flag `0x800000` missing (WDDM); OpenDWM: not for the session's remote display (below) | `0x4000232F` |
| | `dmDisplayFrequency <= 10` | `0x4000232E` |
| | OpenDWM: no attached device at all passes (below); Windows 7 failed it with the caller's `0x4000232A` | |
| 2 `RemotingPolicy` | Remote only: `IsRemotingEnabled` (OpenDWM: without the WPF channel, D7) and `VerifyRemotingPolicy` | `0x40002337` |
| 3, 4 | OpenDWM: skipped with no display; verified, reason 0, `+0x00` set, no opaque recommendation, max texture 0 | |
| 3 `DisplayModeViaMil` | Channel command 9, tier reply `MIL_MESSAGE` 4. Message 6 or anything else | `0x4000232A` |
| | No tier | `0x4000232F` |
| | Tier major < 2 | `0x40002330` |
| | Bit depth not 32 | Event `0x4000232C`, reason `0x4000232A` |
| | Capability bit for console or remote missing | `0x4000232D` |
| | Largest display exceeds the max texture | `0x40002344` |
| 4 `GraphicsAssesment` | `CompositionPolicy` (`DwmpGetAssessmentUsage`) | Below |
| 5 `AllVerified` | | |

**A session without a display (OpenDWM, `../../docs/rdp-plan.md` Q7, I4; every build).** 19041's WDDM remote
display, RdpIdd, makes a session's monitor only once the session's DWM has started, as Windows 10's `dwm.exe` does at
once, without a display check. Windows 7's stage 1 waited for an attached display (event 9002), so the session stayed
black. Now no attached display passes stages 1-5 without asking dwmcore (which has no tier without a display; it paces
the empty partition by sleeping to the estimated vsync and creates the desktop target once there is a display).
Composition starts with a maximum texture size of 0, and `CRedirectionState+0x188` records it; the display's arrival
(`0x4000003A`, `OnDisplayChange`) re-checks, and `HandlePolicyOrModeChange` restarts composition once instead of
refreshing it, so udwm starts again with the display's limits (`StartupInfo`, read once). An attached display that
fails a check still refuses.

**A remote session (OpenDWM, `../../docs/rdp-plan.md` D4, D7, D8).** dwmcore composes a remote session's desktop off
screen and hands it to rdsdwmdr, on Windows 7 as on 10240; the transport is always the local one. The session's display
is the build's remote display driver (`src/platform/RemoteDisplay.h`, the same table as dwmcore's, kept equal by the
superbuild's `remote_display_*` tests; Windows 7: "RDPDD Chained DD", 10240 and 19041-19045: "RDPUDD Chained DD"),
which is no WDDM device, so stage 1 does not ask it for `0x800000` (Windows 7's remote protocol never did); every other
check of the stages stays, 32 bpp included. Windows 7 keeps stage 2 (D7), without the WPF channel. 10240's win32k sends
no protocol change (Windows 7's `0x40000032`, `DwmAsyncNotifyProtocolChange`), so a remote session there stays on the
console protocol: no stage 2 and no remote branch of the lifecycle, which is D7's rule for Windows 10 builds (no remote
rules; the general switches above still turn composition off).

Assessment: `DoAssessment` calls `DwmpGetAssessment` with `+8` = 1, and again with 0 if that fails or scores 0. `s_compositionAssessmentResult` = 0 fail, 1 passed on the second call, 2 passed on the first. The field `+8` is "with transparency" (guess, from `c_dragMovePolynomials` and the 2× in `CheckVideoMemory`).

| `CompositionPolicy` | Remote | Assessment | Result |
|---|---|---|---|
| 0 Auto | Any | | Passes when remote |
| 0 | Console | Fail | `0x40002338` |
| 0 | Console | Pass | Passes; opaque if it passed only without transparency |
| 1 Forbid | Any | | `0x40002339` |
| 2 Force | Any | | Passes |

`IsCompositionCapable` also counts as capable for `0x40002338` and `0x40002339`: the hardware could, by policy it does not.

**Runtime triggers** (`OnTriggeredInfoNotification`, the `StartupInfo+0x28` callback; also called from port message `0x40000046`):

| `MIL_MESSAGE` | Action |
|---|---|
| 4 Tier change | If remote or tier 0: invalidate, `ProcessModeChange` |
| 6 Fatal | `FatalError` |
| 7 Composition time exceeded | Unless ignored or `DisableDynamicShutdownUI`: show `CShutdownCompositionUI`. PORT10: Windows 7 only; later builds do nothing |
| 0xC System memory | `HandleSysmemUsageNotification`, thresholds in percent: above 30 disable; above 25 stop locking (`0x40002341`); below 22.5 lock again (`0x40002342`) |
| 0xE Render thread status | `s_fRenderThreadFailure = hr < 0`, `ProcessModeChange`; PORT10: on Windows 10 a failure is tried again later (`src/platform/CompositionRetry.h`) |
| 0xF Host override | `s_fCapabilityOverriddenByDwmHost`, `ProcessModeChange` |

**Power** (`OnPowerBroadcast`): on battery with the power saver scheme recommends opaque, `ProcessPotentialOpacityChange(0x40)`.

## 7. Contracts

`StartupInfo` and `CompositionInfo`: `../udwm/docs/CDesktopManager.md`. `MIL_MESSAGE`: `../dwmcore/src/milcore.h`.

**`GHOSTINFO`** (36 bytes, unaligned, at `+0x2C` of a 0x50-byte kernel message):

| Off | Type | Meaning |
|---|---|---|
| +0x00 | DWORD | Request: 1 hung window, 2 crashed window (sync), 3 sibling frost, 4 WER dialog |
| +0x04 | HWND | The window |
| +0x0C | DWORD | Owning pid |
| +0x10 | DWORD | Owning tid |
| +0x14 | HWND | Second window (`SetErrorReportingHwnd`, `MarkAsCrashedProcess`) |
| +0x1C | QWORD | Reply for sync requests: at `+0x48` of the message |

`GHOSTMSG` is that message. The sync form uses a 0x2B0-byte kernel buffer, hence the same minimum in `CPortClient::SendComplexSyncRequestNative`.

**`SESSION_INIT`** (16 bytes): `+0` restart flag (1 after uxsms restarted the DWM), `+4` uxsms pid, `+8` uxsms process handle duplicated into `dwm.exe` with `SYNCHRONIZE`.

**`GraphicsCapabilities`** (0x2C bytes, at `CRedirectionState+0x18C`):

| Off | Meaning |
|---|---|
| +0x00 | Display modes acceptable; after assessment, transparency possible |
| +0x01 | Assessment recommends opaque |
| +0x04, +0x08 | Largest display: width, height |
| +0x0C, +0x10 | Max texture: width, height (`StartupInfo+0x18`, `+0x1C`) |
| +0x14 | Display count |
| +0x18 | Total pixels, also the disqualification signature |
| +0x1C, +0x20 | From the tier reply, into the assessment (`+0x20`, `+0x24`) |
| +0x24 | Verified |
| +0x28 | Reason (§6) |

**`_DWM_ASSESSMENT_INPUT`** (0x28 bytes, dwmapi `Assessor`; settled from dwmapi's side in its layer 4, `../dwmapi/docs/Assessor.md`): `+0` size (at least 0x28), `+4` version 0, `+8` transparency (guess for the name: it selects the drag-move polynomials and adds two display-sized surfaces to the video memory need), `+0xC` display count (above 1 selects the multi-display polynomials), `+0x10` total pixels, `+0x14` bytes per pixel (4), `+0x18` width, `+0x1C` height, `+0x20` a bandwidth (guess for the meaning: divided by 1000, then measured in MB against the drag-move cost at 30 frames per second), `+0x24` video memory in bytes (half of it must hold three desktops). Every field is read as unsigned.

**Private user32 entry points** (all exported by name on Windows 7):

| Function | Signature (from win32k's `NtUser*`) |
|---|---|
| `RegisterSessionPort` | `BOOL(HANDLE port, HANDLE event)` |
| `UnregisterSessionPort` | `BOOL(void)`, caller must be the registered process |
| `DwmStartRedirection` | `BOOL(BOOL)`, called with 1 |
| `DwmStopRedirection` | `BOOL(void)` |
| `CheckDesktopByThreadId` | `BOOL(DWORD tid)`, caller must be the registered process |
| `OpenThreadDesktop` | `HDESK(DWORD tid, DWORD flags, BOOL inherit, ACCESS_MASK)`, called with 0, FALSE, 3 |
| `RegisterGhostWindow` | `BOOL(HWND ghost, HWND hung)` |
| `RegisterFrostWindow` | `BOOL(HWND frost, HWND hung)` |
| `GhostWindowFromHungWindow`, `HungWindowFromGhostWindow` | `HWND(HWND)` |
| `RegisterErrorReportingDialog` | `BOOL(HWND, DWORD pid)` |
| `InternalGetWindowIcon` | `HICON(HWND, UINT)`, called with 0 and 1 |

`EndTask` and `InternalGetWindowText` are in the SDK. `0x88980700` means "composition will not run": `ProcessInput` turns it into success, and the Starter path traces it. It has no name in the current `winerror.h`.

**Names that are contracts:** class `Dwm`, class `Ghost`, event `DwmStartupEvent`, registered messages `DwmRedirectionEnvironmentChangedHint` and `WerHangRepMessage`, event source `Desktop Window Manager`, process name.

## 8. Resources

`dwm.exe` carries `MUI`, `WEVT_TEMPLATE`, version and manifest. The version block is OpenDWM's (`src/dwm.rc`, `../tools/version.py`); the other three are the original's, byte for byte. **Everything translatable stays in the satellite**, for multi-language support. The `RT_MUI` block (240 bytes) has the same checksums as `dwm.exe.mui`'s, `2cfe50dd…` and `cf11b006…`, and fallback location 2.

`tools/vmprobe/muiprobe` showed on the VM how the loader treats a rebuilt EXE: with that resource it finds strings, dialog and messages, with the satellite beside it or with none beside it (then from another location, System32's by name (guess)). Without the resource all three fail with error 1813. **So our EXE keeps `RT_MUI` byte for byte, and adds no strings of its own.** Literals in `/src` are only those the binary has: `L"Unknown"`, `L"(null)"`, `L"Dwm"`, and so on. Only the en-US satellite could be tested: the VM has no other language installed.

| Ids | User |
|---|---|
| 1100 | `CTaskDialog` window title (guess) |
| 1200-1205 | `CShutdownCompositionUI` |
| 1300-1306 | `CDisabledCompositionUI` (`0x515` 1301, `0x518` 1304, link 1306) |
| 1310-1312 | `CDisabledCompositionNotification` (`0x51E`..`0x520`) |
| 1400-1402, 1410-1412 | `CSysmemLimitNotification` |
| 1430-1434 | `CSysmemLimitChoicesUI` |
| 1450-1452, 1460-1462 | `CDisqualifiedNotification` |
| 2000, 2001 | uxsms service name and description (guess: its registration points at this file) |
| 3000, 3001 | Flip 3D shortcut text (guess: shell) |
| Dialog 1000 | `CGhostWindow::ShowTerminateDlg` |
| Messages `0x4000232A`..`0x40002344`, `0xC000233C` | Event log |
| Messages `0xD0000001`.. | ETW maps |

`CGhostWindow::AddWarningText`'s `0x2EE` is not here: it is user32's own string, loaded with `GetModuleHandleW(L"user32.dll")`.

Tray icon ids: 9900, 9901 system memory, 9905 disabled, 9906 disqualified.

## 9. ETW

| Provider | GUID | Manifest in |
|---|---|---|
| `Microsoft-Windows-Dwm-Dwm` | `bc2eeeec-b77a-4a52-b6a4-dffb1b1370cb` | `dwm.exe` |
| `Microsoft-Windows-Dwm-Udwm` | `98583af0-fc93-4e71-96d5-9f8da716c6b8` | `uDWM.dll`, which also writes to it |
| WER trigger | `e46eead8-0c54-4489-9898-8fa79d059e0e` | |

Every event: level 4, keyword `0x8000000000000001`.

| Provider | Id | Event | Payload |
|---|---|---|---|
| Dwm | 1 | `RedirectionStateAndInput` | State, input |
| Dwm | 2 | `RedirectionStateOutput` | State |
| Dwm | 3 | `TraceGraphicsCapabilities` | Stage, passed |
| Dwm | 4 | `CompositionOverriden` | Bool |
| Dwm | 5 | `CompositionEnabledByPolicy` | Bool |
| Dwm | 6 | `RemotingCaps` | Five dwords |
| Udwm | 3, 4 | `UdwmProcessLPCMessage_Start/Stop` | Message id |
| Udwm | 5 | `UdwmProcessModeChange_Info` | Width, height, bpp |
| Udwm | 6, 7 | `UdwmEstablishTransport_Start/Stop` | |
| Udwm | 10, 11 | `UdwmEstablishDesktopComposition_Start/Stop` | |
| Udwm | 12, 13 | `UdwmEstablishKernelRedirection_Start/Stop` | |
| Udwm | 14 | `UdwmRefreshDesktopComposition_Info` | |

Together these give every state transition, every message handled and every verdict stage, in order, so they are the reference for comparing with the original (`plan.md`, Testing).

## 10. Known bugs

1. **Sync ghost request gets no reply when there is no manager.** `HandleGhostMsg` (`0x100009C50`): when `CGhostMgr::GetInstance` returns null it exits without replying (checked in the asm). That happens in shutdown (`s_bInShutdown`), or always if `CGhostMgr::Initialize` failed, whose result `WinMain` ignores. Request 2 (crashed window) is sent with `LpcRequestWaitReplyPort`, so the kernel caller waits until the port dies. Fix: reply when `fSync` and there is no manager. Layer 7.

2. **`CDynamicCountedObjectArray`'s destructor releases the slots, not the objects.** `CDynamicArray::Iterate` (`0x10000A100`) calls back with the address of each element, and `CReleaseCountedObjectCB::Callback` (`0x100010FFC`) passes that address straight to `CCountedObject::Release` (checked in the asm: `mov rcx, rdx`). So no object is released, and the `lock xadd` decrements the dword 8 bytes past the slot, which is the low half of the next slot or, for the last element of a full array, 4 bytes of whatever follows the heap block. Reaching 0 there would call through the slot as a vtable, but a heap pointer's low half is not 1, and the zeroed tail goes to -1. The effect: objects still in an array when its owner dies are leaked (`CGhostThread`, `CGhostProcess`, `CGhostMgr`), and with 16, 32, ... elements the heap block's neighbour is damaged. Owners take a reference in `Add` and drop it in `Remove`, so releasing here balances. Fix: dereference the slot. `Diff_CountedArrayDestructorBugIsFixed` shows both behaviours. Layer 7 is where a release at this point first has an effect, so its shutdown test must cover it.

3. **A failed client disconnect keeps the connection.** `CSessionPort::ProcessDisconnect` (`0x100006284`, checked in the asm: `js` to the check, then straight to the epilogue) skips `PortCompleteDisconnect` when `CRedirectionState::ProcessClientDisconnect` fails. The `PORT_CONTEXT`, its communication port and its place in `m_rgClients` stay, although the pid has already left the count table. At shutdown `InternalProcessCommand` loops `while (count) disconnect(first)`, so the stale entry is disconnected again, and if that keeps failing the port thread never leaves the loop and `StopPortThread` never returns. `ProcessClientDisconnect` returns the first failure of the override, MMCSS and video tables or of `ProcessInput`, so this is reachable. Fix: complete the disconnect whatever the result. `Diff_ProcessDisconnectBugIsFixed` shows both behaviours. The HRESULT is still returned, and `InternalProcessDisconnect` ignores it.

4. **A capability query in `Restarting` poisons the cache.** `CRedirectionState::GetGraphicsCapabilities` (`0x100001D50`, checked in the asm) has no channel in state 1, so it stores reason `0x4000232A` and sets `m_fCapabilitiesValid`. `0x4000003A` and `0x40000032` invalidate the cache while their `ProcessModeChange` does nothing in state 1, and only `0x40000030` (`DwmpIsCompositionCapable`) reaches `GetGraphicsCapabilities` there. So a display change, then that query, both ahead of the queued input 3, makes input 3 evaluate the kept failure: composition stays off on a working device until the next invalidation. The reference session shows mode changes arriving in `Restarting` during an adapter restart. Fix: the same answer to the caller, without marking it valid in state 1. `Diff_CapabilitiesInRestartingBugIsFixed` shows both behaviours.

5. **The mirror-driver text never shows.** `CDisabledCompositionUI::SetInfo` (`0x10000F7EC`, checked in the asm: `test r8d, r8d`, `jnz` to the end) stores the reason only when it is 0, and `CRedirectionState`'s path for a mirror driver calls `OnNotifySettingsChangeDisabled` with reason 1. So `m_reason` stays 0 and `ThreadProc`'s branch to string 1303 is dead: the user reads 1302, about a program, or stale details of the last program in `m_szInfo`. Fix: store the reason. `Diff_MirrorDriverReasonBugIsFixed` shows both behaviours.

6. **`Activate` leaks the last thread of a dialog nothing waits for.** `CTaskDialog::Activate` (`0x10000F6EC`) clears `m_hThread` without closing it. The shutdown and system memory dialogs have closed theirs by then, through `RemoveAndCloseWaitHandle`, but `s_disabledCompositionUI` is not in the wait list, so each reopening leaks one thread handle. Fix: close it. `Diff_ActivateClosesTheOldThread` shows both behaviours.

7. **A failed `0x40000023` leaves the kernel's redirection on.** `StartDesktopComposition` unwinds with `StopDesktopComposition(true)`, which skips `DwmStopRedirection`. If `DwmStartRedirection` succeeded and the send of `0x40000023` then failed, redirection stays on with udwm gone. Fix: `KernelRedirectionStartup` ends it.

8. **`EnsurexDWM` keeps a `uDWM.dll` without its exports.** The next attempt then skips the lookups and calls through a null pointer (`docs/CRedirectionInfo.md`). Fix: unload it.

**Looked at, not bugs:**
- `RestartTransportAndRedirection` leaves state 0, not 1, if posting input 3 fails: nothing then ends a restart, but the next input evaluates from state 0, so this recovers. Kept.
- `ProcessRequestEnableChange` looks up its table before taking `s_csRun`, but only the port thread writes that table. Kept.
- `NotifySettingsChange` failures are dropped by most callers. A lost notification costs a repaint; kept.
- `OnDisplayChange` leaves `s_fProcessingModeChange` set on failure. Kept.
- `CSessionPort::ProcessCommand` writes a stop event with no start event for a message that is too short. Kept: the ETW sequence is compared with the original's.
- A failed `NtReplyWaitReceivePort` retries at once, so a port that failed for good would spin. The port is only closed after the thread stops. Kept.
- `CWmiInstance::GetCore` returns S_OK with `*ppData` unset if the query with no buffer returns 0, and both readers then dereference null. WMI cannot return success for a size of 0: the block always has a `WNODE_SINGLE_INSTANCE` header. Kept.
- `CWmiEdidInfo::GetEdidModes` checks the preferred index against the count, but `GetCore` only checks room for one mode, so a table whose count exceeds its data would be read past the block. The table comes whole from one provider (guess), and this runs only for opted-in users. Kept.

## 11. Reference session

`tools/vmprobe/dwmsession.sh` drives one scripted session under ETW, and `dwmsessiondiff.py` reduces it to the supervisor's events. On the genuine stack (Microsoft's `dwm.exe`, `uDWM.dll`, `dwmcore.dll`) three runs gave the same 151 events in the same order, so this level has no noise to tolerate. `tools/vmprobe/reference/session-genuine.txt` is the reference.

The session: `uxsms` restart, `DwmEnableComposition` off and on, display mode change and back, adapter restart, kill `dwm.exe` when older than 60 seconds, kill it again when younger, `uxsms` restart.

What it showed beyond the reading of the code:
- Startup order on the console: `0xF0000000` to the old process, `0x40000032` (no state event), `0x40000039`, then the state machine.
- `DwmEnableComposition(off)`: `HasDesktopComposition` → `Restarting` (full teardown) → `Idle` with input 3: the transport comes up, the override stops it, and it idles. Enable goes `Idle` → `HasDesktopComposition` directly.
- A mode change with composition on is `HasDesktopComposition` → the same, with udwm's `Refresh`: no teardown.
- The adapter restart passes through a transient display set that fails `DisplayModeViaGdi`, so composition restarts, and `HintPolicyOrModeChanged` inputs arriving in `Restarting` do nothing until input 3 drains them.
- uxsms restarted the process killed at over 60 seconds and left the one killed at under 60 seconds dead (no `Dwm.exe` in the guest, all three runs), until `uxsms` itself was restarted.

**The noise was understated.** Those three runs happened to agree. Later runs on the genuine stack differ in two places, so the comparison has to allow both, and `dwm.exe` does not cause either:
- `0x4000000A` and the `0x4000002F` after it: how many arrive depends on the shell, and two genuine runs of `dwmsession2.sh` differed by one pair.
- `0x4000003A` per adapter restart: 3 or 4 on the genuine `dwm.exe` (`dwmadapter.sh`, six restarts: 3 3 4 4 4 3), and likewise on ours (3 4 4 4 4 4). Each brings its `HintPolicyOrModeChanged` in `Restarting`.

`tools/vmprobe/dwmsession2.sh` adds theme off and on (`net stop themes`), `DwmEnableComposition` from a process that exits holding it, 16 bpp and back, and the Winlogon desktop (`tsdiscon`, then `tscon` as SYSTEM). `reference/session2-genuine.txt` and `session2-client.txt` are its results on the genuine stack. `EnableTheming` is no use for the theme step: it does not bring the theme back, on any `dwm.exe`. `tsdiscon` and `tscon` bring `0x40000032` protocol messages, so that step also covers the protocol path on a real session.

Our `uDWM.dll` has no ETW manifest, so `tracerpt` does not decode the Dwm-Udwm provider on that stack. Compare only the Dwm-Dwm events there.

## Open questions

- `0x40000046` has no sender in these builds. Implemented as routed.
- Exact names of the `_DWM_ASSESSMENT_INPUT` fields marked as guesses. Layer 5 compared them by value against the original, not their meaning; nothing in `dwm.exe` settles the names.
