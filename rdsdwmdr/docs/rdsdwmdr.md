# rdsdwmdr: architecture

Reference: 10240's `rdsdwmdr.dll` 10.0.10240.21161 (57,856 bytes, 161 functions, image base `0x180000000`). Decisions
and the cross-version picture: `../../docs/rdp-plan.md`. Facts read from code are unmarked; guesses say `(guess)`.

## 1. What it does

In a remote session the display is the remote display driver's device, not a GPU output: 10240's and 19041-19045's
"RDPUDD Chained DD" (19041 gives it a session only under the policy `fEnableWddmDriver` = 0), Windows 7's "RDPDD
Chained DD" (`../../docs/rdp-plan.md` §4.1, steps 1 and 7). dwmcore composes the desktop into a texture as
usual, copies the dirty rectangles into a section, and hands the section to rdsdwmdr (`DwmIndirectCreate`). On every
present dwmcore calls `UpdateSurface`; rdsdwmdr then:

1. sends a start of frame to the driver (escape 0x101C), where the build has the escapes;
2. replays the screen-to-screen moves inside the display DC (`BitBlt` display to display, each clipped to its region);
3. copies the dirty region from the section's DIB into the display DC (`BitBlt`, clipped to the region), or the whole
   surface when the start of frame found a reconnected session;
4. sends an end of frame.

There is no vblank: a thread per surface ticks every `DWMFRAMEINTERVAL` milliseconds (31 by default) and sets an event,
which `WaitForUpdateSync` waits on and the statistics count.

Classes: `DWMIndirect` (one surface; `docs/DWMIndirect.md`), `RdsDWMDirectUpdateProcessor` (the frame protocol, one per
process; `docs/RdsDWMDirectUpdateProcessor.md`), `RdsDWMDirectDriverIO` (the escapes; `docs/RdsDWMDirectDriverIO.md`).
Free functions: `docs/Globals.md`.

Not here yet (`../../docs/rdp-plan.md` D2): RemoteApp's window surfaces (`IDWMRemotingIndirectEx::UpdateSurfaceEx`,
`RdpDWMDirectWindowContext`, `RdsDWMDirectUpdateProcessor::ProcessSurfaceUpdates` and its helpers, the version 2
escapes, termsrv's ACE on the window sections) and the two connection properties only RemoteApp and the traces read.

## 2. The contract with dwmcore (ours)

`src/RemotingIndirect.h`; dwmcore keeps a copy. Taken from 10240 (`../../docs/rdp-plan.md` D3).

**Exports** (by name; dwmcore loads the DLL from its own folder and uses `GetProcAddress`):

| # | Export | Original | What |
|---|---|---|---|
| 1 | `HRESULT DwmIndirectCreate(DWMIndirectCreateContext, IDWMRemotingIndirect **)` | `0x180001D90` | A surface. The context is passed by value (32 bytes: by reference to a copy in the x64 ABI). |
| 2 | `HRESULT DwmIndirectOutput(PCWSTR device, DXGI_MODE_DESC *)` | `0x180001C00` | The mode of the DXGI output named `device`: 60 Hz, `B8G8R8A8_UNORM`, progressive, centred; width and height untouched. `DXGI_ERROR_NOT_FOUND` when no adapter has it (BUG FIX: the original says `S_OK`). |
| 3 | `void DwmIndirectSetDebugFlag(DWORD)` | `0x180001BE0` | Nonzero turns the debug rectangles on (`docs/Globals.md` §2). |

**`DWMIndirectCreateContext`** (32 bytes): `+0x00 HANDLE hSection` (4 × cx × |cy| bytes, 32 bpp; rdsdwmdr owns the handle
from the call on, success or failure: the original closed it only once `Init` had stored it), `+0x08` not read (10240's
dwmcore leaves it uninitialized), `+0x10 PCWSTR pszDevice` (copied, at most 31 characters), `+0x18 INT cx`, `+0x1C INT cy`
(negative: top-down; 10240's dwmcore passes a positive height for a new section and a negative one for a reused one).

**`IDWMRemotingIndirect`** `{44f8e9e3-6c7f-421a-b550-57b481d1b531}` (vtable `0x18000B580`):

| Slot | Method | What |
|---|---|---|
| +0x00..+0x10 | `IUnknown` | `QueryInterface` answers `IUnknown` and this interface. The original also answers `IDWMRemotingIndirectEx` `{de78dc76-ffe1-49c7-5429-123f83110000}` when it has an update processor; ours does not (D2). |
| +0x18 | `UpdateSurface(HRGN dirty, const DWMIndirectMoveMetaData *, UINT)` | §1. Always `S_OK`. A null region copies nothing (the frame's escapes still go out). |
| +0x20 | `GetLastUpdateCount(UINT *)` | Updates so far. |
| +0x28 | `GetUpdateStatistics(DWMIndirectUpdateStatistics *)` | §2 below; `S_OK` also for null. |
| +0x30 | `WaitForUpdateSync()` | `ResetEvent`, then waits (no timeout) for the next tick. 10240's dwmcore calls it as `WaitForVBlank`. |
| +0x38 | `UpdateSurfaceEx(const void *, UINT)` | RemoteApp's: `E_NOTIMPL` (D2). |

**`DWMIndirectMoveMetaData`** (32 bytes): `+0x00 RECT rcSource`, `+0x10 POINT ptDelta` (the destination is the source
moved by it), `+0x18 HRGN hrgnClip` (or null).

**`DWMIndirectUpdateStatistics`** (24 bytes; 10240's dwmcore copies it into `DXGI_FRAME_STATISTICS`): `+0x00
PresentCount` (updates), `+0x04 PresentRefreshCount` (the tick count at the last update), `+0x08 SyncRefreshCount`
(ticks), `+0x10 LARGE_INTEGER SyncQPCTime` (`QueryPerformanceCounter` at the last tick; also its `SyncGPUTime`).

## 3. The OS contract (kept)

**The display DC.** 10240: gdi32 #2000 `CreateDCExW(L"DISPLAY", device, NULL, NULL, 1)` (gdi32 `0x18004C3D0`: with flag
bit 0 set it is `bCreateDCW(..., 1)`, whose flag reaches the ninth argument of win32kbase's `NtGdiOpenDCW`
`0x1C0054170`, and 10240's `hdcOpenDCW` `0x1C00543E0` then takes the device's own DC, `GreCreateDisplayDC`, instead of
`UserGetMonitorDC`, the desktop window's). Windows 7: `CreateICW(device, device, NULL, NULL)` (`../../docs/rdp-plan.md`
step 6). Windows 7's `NtGdiOpenDCW` has eight arguments, and its `hdcOpenDCW` (`0xFFFFF97FFF2154E8` in win32k.sys)
answers a direct DC asked for with `bDisplay` (gdi32 sets it for every `\\.\DISPLAY` name) with `UserGetMonitorDC`, a DC
of the desktop window, which the DWM redirects: blits into it are composed instead of reaching RDPDD. Any other request
gets `GreCreateDisplayDC(hdev, 0, 0)`, a direct DC on the device whatever type was asked for, so an information context
is that DC; its blits reached the client while the session was composed. Elsewhere `CreateDCW(device, device, NULL,
NULL)`.

**The shown desktop** (Windows 7; `Platform::ShowsComposedDesktop`). Windows 7 composes only the DWM's own desktop:
win32k marks a desktop composed when the DWM starts its redirection there (`zzzComposeDesktop`), and the secure desktop
of a UAC prompt, Winlogon's, the screen saver's and a disconnected session's are not. While one of those is the input
desktop, win32k draws it on the display itself (`xxxSwitchDesktop` tells only the driver, `GreDesktopSwitch` →
`DrvRenderHint` 0x10002/0x10003, and RDPDD ignores it without the composed-desktop capability). On the console the
DWM's presents are occluded meanwhile and it presents a whole frame after; our copies are plain GDI blits, which
nothing stops, and dwmcore sends no update for a desktop that has not changed. So rdsdwmdr copies nothing while the
input desktop is not the DWM's (`OpenInputDesktop` fails, as for the secure desktop, or its `UOI_NAME` differs from
the calling thread's desktop), and copies the whole surface from its sync thread once it is again (`docs/DWMIndirect.md`
`CheckShownDesktop`). Seen in the VM (2026-11-28): after a UAC prompt, only the windows that repainted came back;
with the rule, the whole desktop. Later builds compose every desktop (OpenDWM's desktop switch, `../../docs/win10-plan.md`
§6): always true.

**`DwmCreatedBitmapRemotingOutput`.** gdi32 #1014 on 10240 (`0x18004C400`, `NtGdiDwmCreatedBitmapRemotingOutput`), called
once a surface is ready: win32kfull `GreDwmCreatedBitmapRemotingOutput` (`0x1C011EEA4`) passes it to dxgkrnl's mode
change callback when the caller is the session's DWM and the session is remote. Not on Windows 7 (#1014 is
`AddFontMemResourceEx` there).

**The escapes** (10240 and 19041-19045, whose rdsdwmdr sends the same payloads; `Platform::HasFrameEscapes`). Each one
goes through a DC of its own: `CreateDCW(device, device, NULL, NULL)` (or `CreateDCW(L"DISPLAY", NULL, ...)` without a
device), `ExtEscape(hdc, 0x101C, 36, payload, 0, NULL)`, `DeleteDC`. `device` is the first display device whose string
is "RDPUDD Chained DD" (`GetRDPMirrorDeviceName`). `ExtEscape` > 0 is success; 0 is `E_NOTIMPL`; < 0 is the last error
(or `E_FAIL`). The driver answers `QueryEscSupport` for 0x101C with 0 even though it takes the escape
(`../../docs/rdp-plan.md` step 1).

The frame messages, version 1, 36 bytes, little-endian (`RdsDWMDirectFrameEscape`):

| Offset | Start of frame | End of frame |
|---|---|---|
| +0x00 | `0x24` | `0x24` |
| +0x04 | `0x8FAF5E92` | `0x8FAF5E92` |
| +0x08 | 1 (version) | 1 |
| +0x0C | 1 (start) | 0 (end) |
| +0x10 | frame number (1 for the first, +1 per started frame, per process) | the same frame number |
| +0x14 | probe mode: 1 check reconnect, 2 acknowledge reconnect (0 none, never sent) | 0 |
| +0x18 | 1 | 1 (the caller's; meaning not known) |
| +0x1C | QWORD 0 | QWORD: the DWM's display DC handle |

A start of frame is always sent with "check reconnect"; the driver fails it once after the session was reconnected
(guess: and otherwise takes it). The processor then sends the same frame's start again with "acknowledge reconnect" and
reports the reconnect, and the surface sends its whole content. A frame whose end failed stays open: the next update
sends no start, only an end.

The version 2 messages (RemoteApp: window surface created 10, destroyed 11, mapped to a window 18, updated, moved) are
not implemented.

**Registry**, `HKLM\SYSTEM\CurrentControlSet\Control\Terminal Server\WinStations`, read by every new surface:
`DWMFRAMEINTERVAL` (DWORD, ms; the tick sleeps one less) and `DwmDirectRenderingFlags` (DWORD; replaces the debug flags).

## 4. Threads

dwmcore's render thread calls everything except the sync thread's tick. The update processor is a process-wide object
without a lock, as in the original: the render thread is its only user. The sync fields (tick count and time, the tick
count at the last update) are under the surface's critical section. OpenDWM's sync thread also copies into the display
DC (Windows 7's whole surface after another desktop, §3), so the display DC is under a second lock, `m_csOutput`,
which `UpdateSurface` holds for the whole update.
