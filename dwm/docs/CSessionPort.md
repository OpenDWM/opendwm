# CSessionPort

The port of this session. Everything that talks to the DWM reaches it here: dwmapi clients, win32k, uxsms and the process itself. It creates the port, decides who may connect, handles the few messages that belong to `dwm.exe`, and passes the rest to `CRedirectionState`. The message table is `dwm.md` §4.

**Base:** `CPortBase`. **Instance:** `CDwmAppHost::s_SessionPort` (`0x10001A300`). **Size:** `0x270`. The next global is at `0x10001A580`, so the remaining `0x10` bytes are alignment (guess).

| Offset | Type | Name | Meaning |
|---|---|---|---|
| `+0x88` | `HWND` | `m_hWndNotify` | Also "initialized": `0xF0000000` needs it |
| `+0x90` | `DWORD` | `m_dwSessionId` | |
| `+0x98` | `ULONG_PTR` | `m_dwServiceProcessId` | uxsms's pid. PORT10, 10240 takeover: winlogon's, this process's parent (`WatchChoice`) |
| `+0xA0` | `HANDLE` | `m_hServiceProcess` | From `SESSION_INIT` |
| `+0xA8` | `HANDLE` | `m_hEvent` | The event of `RegisterSessionPort`, also at `CRedirectionInfo+0x18` |
| `+0xB0` | `CRedirectionState` | `m_redirectionState` | |

Vtable `0x1000148F0`: `0x10000EFAC` deleting destructor, `ProcessConnect`, `ProcessCommand`, `ProcessDisconnect`, `ReplyToSyncMsg`, `WaitForMultipleObjects`.

| Method | Address | Behaviour | Lines |
|---|---|---|---|
| `InitializePort` | `0x100005290` | Below | `0xB2`, `0xB5`, `0xC5`, `0xCE`, `0xD4`, `0xF8`, `0xFF`, `0x102`, `0x105`, `0x10C` |
| `TerminatePort` | `0x10000F18C` | If the thread runs: `StopPortThread`, `UnregisterSessionPort`, `SetClientPort(null)`, even if the stop failed | `0x130` |
| `SetSessionInitInfo` | `0x100005654` | Keeps uxsms's pid and handle, registers `TerminateIfOrphaned` on the handle, once, with no timeout | `0x15A` |
| `TerminateIfOrphaned` | `0x10000F208` | `UnregisterSessionPort`, `Exit(0xD0000450)` | |
| `WatchChoice` | (ours, PORT10) | 10240 takeover only, from `CDwmAppHost::InitializeSessionPort`: `m_dwServiceProcessId` becomes winlogon (`Takeover::Winlogon`: the parent, or a debugger's parent), the sender of dwminit's exit request, and `Takeover::WatchChoice` has `StepAside` run once when dwm.exe's IFEO values no longer name this executable. A watch that fails is logged and the DWM stays: ending it would only have dwminit start it again | |
| `StepAside` | (ours, PORT10) | `ClosePort`, then `Exit(0xD0000450)`; no `UnregisterSessionPort`. Below | |
| `NotifySettingsChange` | `0x100002088` | `0x4000002F` to the own port, with the id and flags as payload | `0x190`, `0x196` |
| `NotifyPolicyChange` | `0x1000059E0` | `0x40000039` to the own port | `0x174`, `0x176` |
| `SwitchRedirectionState` | `0x100002A14` | Sends the input through the port if asked, otherwise `ProcessInput` directly | `0x2D7`, `0x2DB` |
| `InvalidateGraphicsCapabilities`, `IsCompositionCapable`, `IsCompositionActive` | `0x1000067F0`, `0x100006930`, `0x10000F1F4` | Forward to `CRedirectionState` | |
| `WaitForMultipleObjects` | `0x100001020` | `DwmRedirectionManagerWaitForMultipleObjects(1, port)`, so dwmredir's own objects are serviced on this thread between messages | `0x1AE` |
| `ProcessConnect` | `0x100001820` | Below | |
| `ProcessDisconnect` | `0x100006284` | `ProcessClientDisconnect` for the last connection of a process, then `PortCompleteDisconnect` | `0x79` |
| `ReplyToSyncMsg` | `0x1000015C0` | Below | `0x1CD` |
| `ProcessCommand` | `0x10000129C` | Below | `0x208`, `0x238`, `0x258`, `0x269` |

**`InitializePort`.** Creates the event, reads the session id, seeds `rand` from the tick count, and names the port `[\Sessions\<id>]\BaseNamedObjects\Dwm-%04X-ApiPort-%04X`: session 0 has no prefix, the first `rand() % 0xFFFF` is the *second* number. `NtCreateWaitablePort` with connection info 64, message 512, pool `0x2000`. Copies the name out, starts the thread, records `s_dwLpcThreadId`, connects `CRedirectionState`'s client, calls `RegisterSessionPort`. **`DwmStartupEvent` is signalled on every path**, including failure. The original has `s_hWndNotify`, 59 and `s_SessionPort` built in. Its check list is one entry, `0x80070224`, set on first use.

**`ProcessConnect`.** uxsms's pid is always accepted. Anyone else must pass `CheckDesktopByThreadId(ClientId.UniqueThread)`, otherwise `E_ACCESSDENIED`, which is the expected code of the check in `InternalProcessConnect`. The win32k side, `NtUserCheckDesktopByThreadId`, needs the calling process to be the registered DWM, the thread to be in this session, and its GUI thread info to have the same desktop as the caller's. So a thread that is not a GUI thread is refused, and so is one on another desktop. Ours then reads the OpenDWM protocol hello in the connection information. The original ignores it. With a major ours speaks, it answers over the hello and passes the version to `PortCompleteConnect`. Any other major is refused with `ERROR_REVISION_MISMATCH` (`../../docs/protocol.md` §2).

**`ReplyToSyncMsg`.** Verifies the size, and if the thread runs calls `NtReplyPort` on the connection port. `STATUS_PORT_DISCONNECTED` and `STATUS_INVALID_MESSAGE` are not errors: the client has gone. With the thread stopped there is no send, because a deferred reply can outlive the port. `fWriteStopEvent` writes `UdwmProcessLPCMessage_Stop`, for a reply that was deferred. A failed reply skips that event.

**`ProcessCommand`.**
1. Kernel-originated if the top bit of `Type` is set. Below 44 bytes (kernel) or 48 (user): `ERROR_BAD_LENGTH`, line `0x208`, **no reply**, and the stop event with no start event.
2. Start event.
3. Sync (type 1): `0x40000036` to `HandleGhostMsg` with `fSync`; `0x4000003B` below; anything else to the state machine, with a reply afterwards.
4. Async (type 3): `0x4000000A` and `0x4000000B` to `NotifySettingsChange(2)` and `(0x100)`; `0x40000036` to `HandleGhostMsg`; `0xF0000000` to `BeginExit` if `m_hWndNotify` is set and the sender is uxsms, otherwise ignored; anything else to the state machine. PORT10: on the 10240 takeover `0xF0000000` is dwminit's `0x20000001` (`DwmpRequestProcessShutdown`, translated), the sender winlogon; the process exits registered ("At the session's end" below).
5. Other types get only the start and stop events. `RoutePacket` never passes them on, so this is unreachable there.
6. Reply: if the message went async, **skip the stop event** (the eventual reply writes it). Otherwise `ReplyToRequest`, and a reply failure becomes the result unless there already was one.
7. Stop event. `IsOOM(hr)` calls `FatalError(hr, false)`, on both paths.

`0x4000003B`: not kernel-originated, nothing at all happens, no reply. `DataLength != 4`: `ERROR_BAD_LENGTH`, line `0x238`, no reply. Otherwise, if the uxsms handle is signalled, `TerminateIfOrphaned`. Then the reply, through step 6. The reply is the answer to `DwmSyncRequestTerminateOrphan`.

**Lists.** Most checks use `CPortBase::MILINSTRUMENTATIONHRESULTLIST`. `ProcessCommand` has a local list of ten, built on first use: `E_OUTOFMEMORY` twice, `0x80070008`, `0x800705AA`, `0x800705AF`, `0xD000009A`, `0xD000012D`, `0xD0000017`, `0xD0000044`, `0x80070018`. So a rejected message writes no stack capture: `0x80070018` is expected there.

**Bug fixed:** `ProcessDisconnect`, `dwm.md` §10.3.

**Layer boundary.** For this class's tests `HandleGhostMsg`, the `CDwmAppHost` functions and `CRedirectionState`'s four entry points are detoured to the fakes of `tests/FakeDwm.cpp`, on both sides.

Open questions: none.

## StepAside (10240 takeover)

On 10240 dwminit starts OpenDWM through a filtered IFEO `Debugger` value on System32's dwm.exe (`README.md`, "Taking
over"), and the user leaves OpenDWM by taking that value away (`dwmswitch system32`, `vm_takeover.ps1`'s revert). Our
dwm.exe watches the key (`RegNotifyChangeKeyValue` on `Image File Execution Options\dwm.exe` and its subkeys, re-armed
at each change); when no `Debugger` value there names this executable any more, it steps aside, as `TerminateIfOrphaned`
ends the process when uxsms dies on Windows 7, with two differences, both read from 10240's win32kbase:

- **The port stays registered.** `UnregisterSessionPort` reaches `NtUserUnregisterSessionPort` (0x1C00B38B0), which
  calls `xxxDwmProcessShutdown(0)`: the DWM's registration ends and winlogon is never asked for another DWM. Kept
  registered, the DWM's end has win32k ask winlogon for the next one, which is System32's now.
- **The port is closed first.** win32k asks winlogon for the next DWM (message `0x406`, through
  `xxxDwmProcessShutdown(1)`) from `xxxDestroyThreadInfo` (0x1C004F3B0), when the DWM's last GUI thread ends. A
  process's handles are closed after all its threads, so a killed DWM still holds `[\Sessions\<id>]\Windows\DwmApiPort`
  when dwminit starts the next one. That one's `NtCreateWaitablePort` then fails with `STATUS_OBJECT_NAME_COLLISION`.
  Windows' own dwm.exe exits `0xD0000035` without an event (its window exists, so `CDwmAppHost::Shutdown` only posts
  `WM_CLOSE`), and dwminit, finding it already gone, starts no other: no DWM until Windows restarts. `m_hPort` is the
  port's only handle (win32k holds the object by pointer, self-sends borrow the handle), so closing it frees the name.

The other direction, a killed DWM followed by ours, is `Takeover::WaitForPreviousDwm` (`WinMain`): before the port,
ours waits (at most 20 s) for every other dwm.exe of its session to be gone.

**At the session's end** dwminit's `DwmpTerminateSessionProcess` (0x1800030E0) sends `0x20000001`, waits 300 ms, then
terminates the process it started. The DWM composes on until that request ("Signing out", "Restarting"), as Windows'
own does; then the exit request above (`0xF0000000`, from winlogon). A reboot ends it before any request.

**It exits registered**, as Windows' own does (19041's and 10240's `dwm.exe` never unregister). Until build 150 ours
called `UnregisterSessionPort` first, so that win32k would ask winlogon for no other DWM. On 19041 that kept the process
and its session for ever ("Down" in `qwinsta`). win32k ends the system input thread (dwmcore's `platform/MitInput.cpp`)
in `xxxDestroyThreadInfo` → `UserDeactivateMITInputProcessing` → win32kfull `EditionDeactivateMitInput` (0x1C0109FF0),
which sets `gbDITInHitTest` and calls `IOCPDispatcher::Close` (win32kbase 0x1C00AFB30). `Close` leaves the user lock and
takes it again, and while `gbDITInHitTest` is set every process but the DWM (`g_pepDwm`) waits there for
`EditionDeactivateMitInput` to finish: the thread waited for itself, and winlogon for the process
(`WaitForDwmExit`, no time limit). `NtUserUnregisterSessionPort` is what cleared `g_pepDwm`
(`xxxDwmProcessShutdown`). Registered, it is cleared by the process's last GUI thread, after the input thread's end.

Until 2026-12-12 the `Debugger` value named an IFEO launcher (`tools/win10/tape10/dwmlaunch.cpp`), and this DWM
followed the launcher's end instead (`ExitWithLauncher`; `docs/win10-plan.md` §6).

