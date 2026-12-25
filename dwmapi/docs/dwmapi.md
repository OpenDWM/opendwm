# dwmapi.dll architecture

`dwmapi.dll` 6.1.7601.18917 (`win7sp1_gdr.150709-0600`), x64, image base `0x7FF70F60000`, 82,944 bytes, SHA-1
`5e7a213d68c2906d68100c97fb31d02fdd61eb8e` (the same file as the VM's `System32\dwmapi.dll`). Addresses are this module's unless
another module is named. Per-function detail is in `Globals.md`. This file holds what crosses function boundaries: channels,
exports, the connection, the message table, the error translation and the contracts with the peers.

## 1. Position

The DLL validates arguments and translates them into one of three channels. It renders nothing, keeps almost no state, and runs inside
every caller, under the caller's loader lock at attach and detach.

| Peer | Version | Role | Contract |
|---|---|---|---|
| `dwm.exe` | RTM 16385 | Server of the session port; handles some ids itself (`../dwm/docs/dwm.md` §4) | Connect check, ids, `DataLength`, reply HRESULT at `+0x2C` |
| uDWM | RTM 16385 | Receives the dispatched `0x4000xxxx` DWMCMDs (`../udwm/docs/CWindowList.md`) | Payload and reply sizes, §4 |
| dwmredir | SP1 17514 | Receives the `0x8000xxxx` family and `0x40000019`/`0x40000020`: `DwmProcessSyncRequest` (dwmredir `0x7FF71983114`), `DwmProcessAsyncMessage` (`0x7FF7198482C`) | Exact `DataLength` per id, the port view |
| uxsms | RTM 16385 | Owner of `\UxSmsApiPort`: messages 2, 3 and `0x40000025` (`CServicePort::ProcessCommand`, uxsms `0x7FF706E11B0`) | §3, §4 |
| win32k | SP1 | Behind the private user32 and gdi32 entry points (§6) | Window composition attributes, DX surfaces |
| Callers | | Load this DLL (§2.3) | The export table, signatures, error codes |

## 2. Exports

### 2.1 Table

55 ordinals, 100 to 154; 26 named, 29 NONAME. Two **alias classes** share one body each. Every ordinal must keep its number: the private ones
are imported by ordinal. `tools/pe.py <dll> exports` prints this table from a binary (aliases share an address);
`tools/gen_portable_exports.py --dll <dll>` fails on any difference from the portable table (Windows 7's, 10240's and 19041's
merged; the script's docstring has the rules). In the portable table, the later builds' exports are stubs (`src/platform/Stubs.cpp`) except those the script's `PORTABLE` names:
`DwmpCreateSharedThumbnailVisual` (#147), `DwmpQueryWindowThumbnailSourceSize` (#162),
`DwmpCreateSharedVirtualDesktopVisual` (#163), `DwmpUpdateSharedVirtualDesktopVisual` (#164),
`DwmpUpdateAccentBlurRect` (#159), `DwmpTransitionWindow` (#139), `DwmpTransitionWindowWithRects` (#141),
`DwmpUpdateDesktopThumbnail` (#142), `DwmTransitionOwnedWindow` (10240's #180, a name), `DwmpBeginTransitionRequest` (#138),
`DwmpEndTransitionRequest` (#140), `DwmpBeginTransitionRequestWithGUID` (#145),
`DwmpBeginTransitionRequestWithGUIDEx` (#148), `DwmpEnableDDASupport` (#143), `DwmpTransitionBitmap` (#144, NONAME),
`DwmpSetImmersiveIconic` (#160), `DwmpSetImmersiveIconicNotifyWindow` (#161), `DwmpAllocateSecurityDescriptor` (#136) and
`DwmpFreeSecurityDescriptor` (#137), and 19041's `DwmpResetColorizationParameters` (#168),
`DwmpCreateSessionShutdownEvent` (#170) and `DwmGetUnmetTabRequirements` (`Globals.md` §9). 10240's 16 stubs left, and the plan for each:
`../../docs/dwmapi-stubs-plan.md`. 19041 adds 17 (its NONAME #165–#182 but those two, and `DwmpUpdateProxyWindowForCapture`;
the plan's §6, and `../../docs/win10-19041-plan.md` §7 Q9).

| # | Name (NONAME: the symbol) | Address | Signature (from the code) | Channel |
|---|---|---|---|---|
| 100 | *DwmpDxGetWindowSharedSurface* | `0x7FF70F63BEC` | `(HWND, ULONGLONG luidAdapter, ULONGLONG, DWORD dwFlags, DWORD *pFormat, ULONGLONG *phSurface, ULONGLONG *pOut)` (guess for the names) | win32k `DwmGetDxSharedSurface` and port `0x80000001` |
| 101 | *DwmpDxUpdateWindowSharedSurface* | `0x7FF70F63C30` | `(HWND, ULONGLONG, DWORD dwFlags, HMONITOR, const RECT *prcDirty)` | win32k `DwmHintDxUpdate`, port `0x80000003` async |
| 102 | `DwmEnableComposition` | `0x7FF70F670DC` | `(UINT uCompositionAction)` | port `0x4000001C` |
| 103 | *DwmpRestartComposition* | `0x7FF70F67210` | `(void)` | port `0x4000002A` async |
| 104 | *DwmpSetColorizationColor* | `0x7FF70F670D0` | retired: returns `E_NOTIMPL` | none |
| 105 | *DwmpStartOrStopFlip3D* | `0x7FF70F68068` | `(void)` | port `0x4000002B` |
| 106 | *DwmpIsCompositionCapable* | `0x7FF70F64ABC` | `(DWORD, BOOL *pfCapable)` | port `0x40000030` |
| 107 | *DwmpGetGlobalState* | `0x7FF70F64B6C` | `(BYTE state[20])`, in and out | port `0x40000035` |
| 108 | (alias of 104) | `0x7FF70F670D0` | `E_NOTIMPL` | none |
| 109, 110, 112 | (alias of 111) | `0x7FF70F68110` | retired: returns `DWM_E_COMPOSITIONDISABLED` | none |
| 111 | `DwmAttachMilContent` | `0x7FF70F68110` | retired, as 109 | none |
| 113 | *DwmpActivateLivePreview* | `0x7FF70F64630` | `(DWORD fActivate, HWND, HWND, DWORD mode 1..6)` | port `0x4000003D` |
| 114 | *DwmpQueryThumbnailType* | `0x7FF70F68980` | `(DWORD hThumbnail, DWORD *pType)` | port `0x40000040` |
| 115 | *DwmpStartupViaUserInit* | `0x7FF70F62FBC` | `(DWORD dwTimeoutMs)` | uxsms message 3 |
| 116 | `DwmDefWindowProc` | `0x7FF70F641E0` | public | port `0x40000017` sync, `0x4000001A` async |
| 117 | `DwmDetachMilContent` | `0x7FF70F68110` | retired, as 109 | none |
| 118 | *DwmpGetAssessment* | `0x7FF70F62984` | `(_DWM_ASSESSMENT_INPUT *, BOOL *pfComposition)` | local |
| 119 | *DwmpGetAssessmentUsage* | `0x7FF70F62BFC` | `(DWORD dwReserved = 0, DWORD *pUsage)` | local (registry) |
| 120 | *DwmpSetAssessmentUsage* | `0x7FF70F66CAC` | `(DWORD dwReserved = 0, DWORD usage <= 2)` | local (registry) |
| 121 | *DwmpIsSessionDWM* | `0x7FF70F6875C` | `(DWORD pid, BOOL *pfIsSessionDwm)` | uxsms `0x40000025` |
| 122 | `DwmEnableBlurBehindWindow` | `0x7FF70F624B0` | public | port `0x40000020` + region in a section |
| 123 | `DwmEnableMMCSS` | `0x7FF70F6826C` | public | port `0x4000002D` |
| 124 | *DwmpRegisterThumbnail* | `0x7FF70F648A0` | `(HWND dst, HWND src, DWORD, DWORD, HTHUMBNAIL *)` | port `0x4000001D` |
| 125 | *DwmpDxBindSwapChain* | `0x7FF70F67CA0` | `(HWND, const binding *, ULONGLONG *phSwapChain)`: the `0x218`-byte binding converted to win32k's `0x220`-byte aligned form, at most 31 pairs (`Globals.md` §9) | win32k `SfmDxBindSwapChain` |
| 126 | *DwmpDxUnbindSwapChain* | `0x7FF70F67DA0` | `(ULONGLONG)` | win32k `SfmDxReleaseSwapChain` |
| 127 | *DwmpGetColorizationParameters* | `0x7FF70F62D14` | `(DWORD params[7])` | port `0x40000028`, registry fallback |
| 128 | *DwmpDxgiIsThreadDesktopComposited* | `0x7FF70F67E3C` | `(BOOL *)` | win32k `IsThreadDesktopComposited` |
| 129 | *DwmpDxgiDisableRedirection* | `0x7FF70F67E00` | `(BOOL)` | `DwmEnableComposition(f ? 2 : 0)` |
| 130 | *DwmpDxgiEnableRedirection* | `0x7FF70F645B0` | `(void)` | `DwmEnableComposition(1)` |
| 131 | *DwmpSetColorizationParameters* | `0x7FF70F66EF0` | `(const DWORD params[7], DWORD)` | port `0x40000027` |
| 132 | *DwmpGetCompositionTimingInfoEx* | `0x7FF70F618A4` | `(HWND, DWM_TIMING_INFO *)`, `cbSize` 292 or 316 | port `0x8000000C` + reply in `g_PortClientWithData`'s section |
| 133 | *DwmpDxUpdateWindowRedirectionBltSurface* | `0x7FF70F67928` | `(HWND, ULONGLONG, ULONGLONG, ULONGLONG, ULONGLONG, DWORD dwFlags, const RECT *)` | win32k `DwmHintDxUpdate`, port `0x80000004` async |
| 134 | *DwmpDxSetContentHostingInformation* | `0x7FF70F67B28` | `(ULONGLONG, DWORD)` | port `0x80000005` async |
| 135 | `DwmExtendFrameIntoClientArea` | `0x7FF70F63430` | public | port `0x40000019` |
| 136 | `DwmFlush` | `0x7FF70F672F8` | public | port `0x80000011` |
| 137 | `DwmGetColorizationColor` | `0x7FF70F66DD4` | public | through #127 |
| 138 | `DwmGetCompositionTimingInfo` | `0x7FF70F6186C` | public; `cbSize` must be 292 | through #132 |
| 139 | `DwmGetGraphicsStreamClient` | `0x7FF70F68110` | retired, as 109 | none |
| 140 | `DwmGetGraphicsStreamTransformHint` | `0x7FF70F68110` | retired, as 109 | none |
| 141 | `DwmGetTransportAttributes` | `0x7FF70F6811C` | public | port `0x4000000D`, gdi32 `GdiEntry13` |
| 142 | `DwmGetWindowAttribute` | `0x7FF70F610AC` | public | win32k `GetWindowCompositionAttribute` |
| 143 | `DwmInvalidateIconicBitmaps` | `0x7FF70F644C0` | public | port `0x40000042` |
| 144 | `DwmIsCompositionEnabled` | `0x7FF70F61010` | public | win32k `IsThreadDesktopComposited` |
| 145 | `DwmModifyPreviousDxFrameDuration` | `0x7FF70F686E0` | public | port `0x8000000F` async |
| 146 | `DwmQueryThumbnailSourceSize` | `0x7FF70F649E8` | public | port `0x40000021` |
| 147 | `DwmRegisterThumbnail` | `0x7FF70F68860` | public | `DwmpRegisterThumbnail(dst, src, 0, 0, ph)` |
| 148 | `DwmSetDxFrameDuration` | `0x7FF70F68684` | public | port `0x80000010` async |
| 149 | `DwmSetIconicLivePreviewBitmap` | `0x7FF70F690B8` | public | port `0x40000041` + bitmap in a section |
| 150 | `DwmSetIconicThumbnail` | `0x7FF70F68C68` | public | port `0x4000003E` + bitmap in a section |
| 151 | `DwmSetPresentParameters` | `0x7FF70F683DC` | public | port `0x8000000D` |
| 152 | `DwmSetWindowAttribute` | `0x7FF70F61248` | public | win32k `SetWindowCompositionAttribute` |
| 153 | `DwmUnregisterThumbnail` | `0x7FF70F647F4` | public | port `0x4000001F` |
| 154 | `DwmUpdateThumbnailProperties` | `0x7FF70F627F0` | public | port `0x4000001E` |

The NONAME symbols are IDA's names from the public PDB. `0x7FF70F68110` is named `DwmGetGraphicsStreamClient` and serves seven ordinals.

### 2.2 Retired exports

`0x7FF70F68110` returns `0x80263001` (`DWM_E_COMPOSITIONDISABLED`) for #109 to #112, #117, #139, #140. `0x7FF70F670D0` returns
`0x80004001` (`E_NOTIMPL`) for #104 and #108. Neither reads its arguments. On x64 the argument count does not matter. On x86 these are
stdcall and pop their arguments: `dwmapiprobe` does not call them in its x86 build.

### 2.3 Who imports what (VM, `System32` and the Windows folder, scanned 2026-11-06)

A string search for `dwmapi.dll` over the VM's `System32`, `C:\Windows` and `Program Files` found 85 binaries. Their import tables
(normal and delay-load) give the static importers. Private ordinals:

| Ordinal | Imported by (x64) |
|---|---|
| #100 | `d3d9.dll`, `ddraw.dll`, `dxgi.dll`, `Magnification.dll` |
| #101 | `d3d9.dll`, `ddraw.dll`, `dxgi.dll` |
| #102 by ordinal | `RDVGHelper.exe` (the named export, imported by number) |
| #103 | `shell32.dll`, `themeui.dll` (delay) |
| #105 | `explorer.exe` |
| #106 | `shell32.dll` (delay), `themecpl.dll`, `themeui.dll` (delay) |
| #107 | `shell32.dll` (delay), `themecpl.dll` |
| #113 | `explorer.exe`, `AltTab.dll` |
| #114 | `explorer.exe` |
| #115 | `userinit.exe` (delay) |
| #118, #119 | `dwm.exe` (delay; `dwm_orig.exe` too) |
| #120 | `shell32.dll`, `themeui.dll` (delay) |
| #124 | `dwm.exe` (delay), `explorer.exe`, `AltTab.dll` |
| #125, #126 | `d3d9.dll`, `dxgi.dll` |
| #127 | `explorer.exe`, `shell32.dll` (delay), `themecpl.dll`, `themeui.dll` (delay) |
| #128 | `d3d9.dll`, `ddraw.dll`, `dxgi.dll` |
| #129, #130 | `d3d9.dll`, `ddraw.dll` |
| #131 | `shell32.dll` (delay), `themecpl.dll`, `themeui.dll` (delay) |
| #132, #133, #134 | `Magnification.dll` |
| none found | #104, #108 to #112, #117, #121 (`DwmpIsSessionDWM`), and the retired names #139, #140. A dynamic `GetProcAddress` by ordinal would not show. |

Other findings from the scan:
- `kernel32.dll` contains the names of the 23 public exports of the Vista set: it holds the delay-load failure stubs that callers which
  delay-load dwmapi fall back to (`DelayLoadFailureHook`). `dbgeng.dll` and `iertutil.dll` carry similar lists.
- `ieframe.dll` (IE 10/11) delay-imports `DwmTetherContact` and `DwmRenderGesture`, which this DLL does not export: the delay load fails
  and kernel32's stub answers. Not a contract of this DLL.
- `evr.dll` (Media Foundation) loads dwmapi dynamically and looks up `DwmEnableMMCSS`, `DwmGetCompositionTimingInfo`,
  `DwmIsCompositionEnabled`, `DwmModifyPreviousDxFrameDuration` and `DwmSetPresentParameters` by name.
- Public-only importers include `uxtheme.dll`, `dui70.dll`, `UIRibbon.dll`, `ExplorerFrame.dll`, `SndVol.exe` (thumbnails), `StikyNot.exe`
  and `Dxpserver.exe` (iconic bitmaps), `UIAnimation.dll` (timing info), `mshtml.dll` (`DwmFlush`).

### 2.4 KnownDLLs

The VM's `KnownDLLs` does not list `dwmapi`. A copy beside an executable is loaded instead of `System32`'s, so app-local testing works
(proved in §13).

## 3. Connection

### 3.1 The two clients

`CApiPortClient` (`0x50` bytes) is a lazily connected, lock-protected holder of a reference-counted `CPortClient`:

| Offset | Type | Name | Meaning |
|---|---|---|---|
| `+0x00` | `UINT` | `m_cbExtraData` | Size of the extra-data section; 0 for none |
| `+0x08` | `void *` | `m_pvExtraData` | The section's view in this process |
| `+0x10` | `HANDLE` | `m_hSection` | |
| `+0x18` | `CPortClientRefCounted *` | `m_pClient` | The connection; null until the first send |
| `+0x20` | `CRITICAL_SECTION` | `m_cs` | |
| `+0x48` | `bool` | `m_fDestroyed` | Set by the destructor; every later send returns `0x80263001` |

Two globals are built by the CRT: `g_PortClient` (`0x7FF70F6E0C0`, no section) and `g_PortClientWithData` (`0x7FF70F6E7C0`, a `0x13C`-byte
section, used only by `DwmpGetCompositionTimingInfoEx`). Their `atexit` destructors run at process detach. Three exports also build a
**per-call** `CApiPortClient` on the heap with a section sized to their data: blur behind (the region), and the two iconic bitmap calls
(`cx * cy * 4`). Each such call connects, sends and disconnects on its own.

`CPortClientRefCounted` is `CPortClient` (`0x58` bytes, the class of `../dwm/docs/CPortClient.md`) with a reference count at `+0x58`
(`0x60` bytes, from the process heap). In this build the constructor's arguments are real: `+0x3C` the view size and `+0x40` the
section, which `ConnectWithNameNative` turns into a 48-byte `PORT_VIEW` (`Length` 48, `SectionHandle`, `SectionOffset` 0, `ViewSize`).

### 3.2 Connecting (`CApiPortClient::EnsureConnected`, `0x7FF70F61640`)

Called under `m_cs`, which it **releases during the connect**:
1. If `IsConnected()` (a `CPortClient` whose port is alive), done.
2. `Disconnect()`: drop the old client's reference.
3. Allocate a `CPortClientRefCounted(m_cbExtraData, m_hSection)` with one reference. Allocation failure: `E_OUTOFMEMORY`, line `0xF1`.
4. Leave `m_cs`. On a stack `CPortClient`: `ConnectWithName(L"\\UxSmsApiPort")` (line `0x120`), then the sync request **id 2** with a
   118-byte buffer for both request and reply (line `0x129`). The reply's HRESULT (line `0x12A`) is checked, then the buffer is a
   zero-terminated port name (uxsms `CSessionAnchor::LpcRequestPortName`, reply `DataLength` 126). Connect the new client to it (line `0x12D`).
   Each status goes through `Translate` first.
5. Re-enter `m_cs`. If everything succeeded and **no other thread installed a client meanwhile**, install this one. Otherwise drop it.
   So two threads can connect at once, and the loser's connection is closed.

The session port's connect check is `dwm.exe`'s `CSessionPort::ProcessConnect` (`../dwm/docs/dwm.md` §4): a GUI thread on the port
thread's desktop. QoS is identification, dynamic tracking, effective only. The original sends no connection information (`ConnectWithName`
passes null).

Ours departs from step 4 in two ways:

- **Port name (PORT10):** after Windows 7 there is no uxsms. The name is fixed, `[\Sessions\<id>]\Windows\DwmApiPort`, with the PEB's
  session id, as 10240's own dwmapi builds it (10240 `CApiPortClient::EnsureConnected` `0x180002188`).
- **Hello (PROTOCOL):** the connect carries our OpenDWM protocol hello (`CPortClient::ConnectWithInfo`). The DWM's answer decides
  whether the connection is kept (`ConnectToDwm`, `../../docs/protocol.md` §2–§3). A connection that is not kept fails with
  `DWM_E_COMPOSITIONDISABLED` and the same line `0x12D`.

### 3.3 Sending (`SendRequest` `0x7FF70F614A4`, `SendNotification` `0x7FF70F637E8`)

```
enter m_cs
fWasConnected = IsConnected()
if m_fDestroyed: return 0x80263001
loop:
    hr = EnsureConnected()                      fail: line 0xA1 (sync) / 0x6E (async), return hr
    client = m_pClient; AddRef
    leave m_cs
    hr = client->SendComplexSyncRequest(id = payload[0], payload, cb, reply, cbReply, &hrReply)    line 0xB1 / 0x78
    Release (deletes on the last reference)
    enter m_cs
    if hr != 0xD0000037 (port disconnected): break
    if fWasConnected-- <= 0: break              the retry happens once, and only if the client was connected on entry
hr = Translate(hr)                              line 0xBA / 0x81
sync: if hr >= 0: *phrReply = Translate(hrReply)
leave m_cs
```

- **The id is the payload's first dword.** Every payload starts with its own id, and `CPortClient` writes it again at `+0x28`.
- **Reconnect rule.** A send that finds the port dead (`STATUS_PORT_DISCONNECTED`, `0xC0000037 | 0x10000000`) is retried once on a fresh
  connection, and only when the client was connected at entry. A first call with the DWM absent fails without retry. `dwmapiprobe restart`
  shows it: after `DwmpRestartComposition` the next `DwmFlush` reconnects and returns `S_OK`. Only that status is retried: a server
  that dies **while** a sync request waits gives `STATUS_LPC_REPLY_LOST` on Windows 10's LPC (`0xD0000253`, translated to `0x80263001`,
  no retry), and the next call reconnects because the port was marked dead (`Diff_ServerDiesDuringCall`, both sides). The status Windows
  7 gives in that case was not observed.
- **`SendNotification` is specialized**: it ignores `this` and always uses `g_PortClient` (LTCG kept one copy). Every caller passes
  `g_PortClient`.
- **PROTOCOL: a message of a later minor is not sent.** Both functions take an optional minimum OpenDWM protocol minor; on a connection of a
  lower one they return `E_NOTIMPL` after `EnsureConnected`, without sending (`../../docs/protocol.md`; requests of 1.1, the datagram of
  1.2).
- **The extra-data lock is recursive.** `LockExtraDataPointer` (§5) returns with `m_cs` held, so the send's "leave" does not release it,
  and **the lock is held across the send** for the section users. The caller leaves `m_cs` after it is done with the view.

### 3.4 `CPortClient` in this build

Same class as `../dwm`'s, compiled separately (SP1). Differences from `../dwm/docs/CPortClient.md`:
- The constructor takes `(cbView, hSection)` for real, see §3.1.
- `SendSimpleAsyncRequest` is specialized to id 3 (its only caller is `DwmpStartupViaUserInit`).
- `SendComplexSyncRequestNative` (`0x7FF70F61368`) allocates `max(cbRequest, cbReply) + 48`, at least `0x2B0` bytes, with `HeapAlloc`
  on `GetProcessHeap()`. It copies the reply only if the reply's HRESULT has its top bit clear, a reply buffer was given and
  `DataLength == cbReply + 8`, otherwise `ERROR_BAD_LENGTH` (line `0xBA`). Over 512 bytes `AssertW` fires (`lpcshared.h`, line `0x162`) and
  the send goes ahead. Lines `0xA8` (allocation), `0xB2` (send).
- `MILINSTRUMENTATIONHRESULTLIST` (`0x7FF70F6BB30`): `0xD000021F`, `0xD0000041`, `0xD0000022`, `0xD0000037`, `0xD0000034`, `0xD0000253`,
  `0xD0000225`, `0xD000009A`, as in dwm.exe. `CApiPortClient`'s (`0x7FF70F6BB50`) is `0x80263001` alone.

### 3.5 Message form

```
+0x00  PORT_MESSAGE (0x28): u1.s1.DataLength = cb + 8, u1.s1.TotalLength = cb + 48, u2.s2.Type set by the kernel
+0x28  DWORD  id                    written by CPortClient
+0x2C  HRESULT                      0 in the request; the server's result in the reply
+0x30  payload (cb bytes)           starts with the id again
```

### 3.6 The uxsms channel

Three exports talk to `\UxSmsApiPort` directly, on a stack `CPortClient`, without a session port:
- `EnsureConnected`: **message 2** (sync), 118-byte name buffer.
- `DwmpIsSessionDWM` (#121): **`0x40000025`** (sync), payload `{0x40000025, pid}` (8 bytes), reply 8 bytes, `+4` is a BOOL: uxsms compares
  the pid with its session's DWM pid (`CServicePort::ProcessIsSessionDWM`, uxsms `0x7FF706E4E8C`, which requires `DataLength` 16).
- `DwmpStartupViaUserInit` (#115): creates the event `DwmStartupEvent` (auto-reset, unsignalled), sends **message 3** (async, simple:
  only the id, `DataLength` 8), and waits on the event for its argument in milliseconds. uxsms accepts message 3 only on a connection
  with no session anchor and starts the sender's session (`ProcessSessionStartup`). With the DWM already running the wait times out:
  `0x80070102` (`dwmapiprobe startup`).

### 3.7 Process detach

`DllMain(DLL_PROCESS_DETACH)` unregisters both ETW providers. The CRT then runs the `atexit` list in reverse: the generic table is emptied,
then `~CApiPortClient` for both globals (each enters `m_cs`, drops the client, unmaps and closes the section, sets `m_fDestroyed`, leaves,
deletes the lock), then `DeleteCriticalSection(&CDwmHwndData::s_cs)`. The WinEvent hook is not removed at detach. All of this happens only
on `FreeLibrary`: at process exit (`lpReserved != NULL`) the entry point `_DllMainStartup` returns at once, because `g_fAlwaysDetach` is never
set, so neither `DllMain` nor the CRT's detach runs, as in the sister DLLs. The port handles die with the process.

## 4. Message table

Sizes are the `cb` dwmapi passes (the payload, id included); `DataLength` on the wire is `cb + 8`. "Checked" is what the receiver requires,
read from its code. Every size below matches its receiver. Offsets are payload offsets (add `0x30` for the message).

### 4.1 `0x4000xxxx`: DWMCMDs

| Id | Sender | Kind | Request (`cb`) | Reply | Receiver | Checked |
|---|---|---|---|---|---|---|
| `0x4000000D` | `DwmGetTransportAttributes` | sync | id (4) | 12: `+0` `0x4000000F` (a reply tag, not a message), `+4` fIsConnected, `+8` unused | dwm `CRedirectionInfo::ProcessRedirectionGetTransportAttributes` | data 12 |
| `0x40000017` | `DwmDefWindowProc` | sync | 52: `+4` hwnd, `+0xC` msg, `+0x10` POINT (physical), `+0x18` wParam, `+0x20` lParam, `+0x28` -2, `+0x2C`, `+0x30` | 52, same buffer: `+0x2C` hit-test code, `+0x30` handled | udwm `CWindowList::ProcessSyncDwmMessage` HitTestQuery | 52 |
| `0x40000019` | `DwmExtendFrameIntoClientArea` | sync | 28: `+4` hwnd, `+0xC` MARGINS | none | dwmredir `DwmProcessSyncRequest` → `NotifyExtendFrameIntoClientAreaRequest` | data 36 |
| `0x4000001A` | `DwmDefWindowProc` (`WM_NCMOUSELEAVE`, `WM_MOUSELEAVE`) | async | 12: `+4` hwnd | | udwm `ProcessAsyncDwmMessage` MouseLeaveWindow | 12 |
| `0x4000001C` | `DwmEnableComposition` | sync | 8: `+4` action (0..2) | none | dwm `CRedirectionState::ProcessCommand` | data 16 |
| `0x4000001D` | `DwmpRegisterThumbnail` | sync | 36: `+4` id (counter), `+8` pid, `+0xC` hwndDst, `+0x14` hwndSrc, `+0x1C`, `+0x20` | none | udwm RegisterThumbnail | 36 |
| `0x4000001E` | `DwmUpdateThumbnailProperties` | sync | 57: `+4` id, `+8` pid, `+0xC` the first 45 bytes of `DWM_THUMBNAIL_PROPERTIES` | none | udwm UpdateThumbnailProperties | 57 |
| `0x4000001F` | `DwmUnregisterThumbnail` | sync | 12: `+4` id, `+8` pid | none | udwm UnregisterThumbnail | 12 |
| `0x40000020` | `DwmEnableBlurBehindWindow` | sync | 28: `+4` hwnd, `+0xC` dwFlags, `+0x10` fEnable, `+0x14` fHasRegion, `+0x18` fTransitionOnMaximized; region data in the view | none | dwmredir `DwmProcessSyncRequest` → `NotifyBlurBehindWindowRequest` (gets the view) | data 36 |
| `0x40000021` | `DwmQueryThumbnailSourceSize` | sync | 20: `+4` id, `+8` pid | 20: `+0xC` SIZE | udwm QueryThumbnailSourceSize | 20 |
| `0x40000025` | `DwmpIsSessionDWM` | sync, **uxsms** | 8: `+4` pid | 8: `+4` BOOL | uxsms `CServicePort::ProcessIsSessionDWM` | data 16 |
| `0x40000027` | `DwmpSetColorizationParameters` | sync | 36: `+4` 7 dwords, `+0x20` the second argument | none | udwm SetColorizationParameters | 36 |
| `0x40000028` | `DwmpGetColorizationParameters` | sync | 32: id, 28 zero bytes | 32: `+4` 7 dwords | udwm GetColorizationParameters | 32 |
| `0x4000002A` | `DwmpRestartComposition` | async | id (4) | | dwm `CDwmAppHost::Restart` | |
| `0x4000002B` | `DwmpStartOrStopFlip3D` | sync | id (4) | none | udwm PostStartOrStopFlip3D | 4 |
| `0x4000002D` | `DwmEnableMMCSS` | sync | 8: `+4` fEnable | none | dwm `EnableMMCSS` | data 16 |
| `0x40000030` | `DwmpIsCompositionCapable` | sync | 12: `+4` argument, `+8` uninitialized stack in the original (0 in `/src`) | 12: `+8` BOOL | dwm `IsCompositionCapable` | data 20 |
| `0x40000035` | `DwmpGetGlobalState` | sync | 24: `+4` 20 bytes in | 24: `+4` 20 bytes out | udwm GetGlobalState | 24 |
| `0x4000003D` | `DwmpActivateLivePreview` | sync | 32: `+4` fActivate, `+8` hwnd, `+0x10` hwnd, `+0x18` mode, `+0x1C` a per-process sequence number | none | udwm PostActivateLivePreview | 32 |
| `0x4000003E` | `DwmSetIconicThumbnail` | sync | 24: `+4` hwnd, `+0xC` cx, `+0x10` cy, `+0x14` dwSITFlags; pixels in the view | none | udwm SetIconicThumbnail | 24 |
| `0x40000040` | `DwmpQueryThumbnailType` | sync | 16: `+4` id, `+8` pid, `+0xC` 0 | 16: `+0xC` type | udwm QueryThumbnailType | 16 |
| `0x40000041` | `DwmSetIconicLivePreviewBitmap` | sync | 32: `+4` hwnd, `+0xC` cx, `+0x10` cy, `+0x14` POINT, `+0x1C` dwSITFlags; pixels in the view | none | udwm SetIconicLivePreviewBitmap | 32 |
| `0x40000042` | `DwmInvalidateIconicBitmaps` | sync | 12: `+4` hwnd | none | udwm InvalidateIconicBitmaps | 12 |

HWNDs and 64-bit values sit at 4-byte-aligned, unaligned-for-8 offsets (`+4`, `+0xC`): the payloads are packed. The thumbnail id on the
wire is the low dword of the `HTHUMBNAIL`, which is the value of a process-wide counter (`InterlockedIncrement(0x7FF70F6E144)`), paired
with the pid. A 32-bit dwmapi sends 4-byte handles: its `DwmpActivateLivePreview` gets `ERROR_BAD_LENGTH` from the x64 udwm (§13).

### 4.2 `0x8000xxxx`: DX redirection and presentation

All received by dwmredir: sync ones in `DwmProcessSyncRequest`, async ones in `DwmProcessAsyncMessage`. Each requires an exact `DataLength`,
else `ERROR_BAD_LENGTH`.

| Id | Sender | Kind | Request (`cb`) | Reply | Receiver (dwmredir) | Checked |
|---|---|---|---|---|---|---|
| `0x80000001` | `DwmpDxGetWindowSharedSurface` | sync | 40: `+4` hwnd, `+0xC` luid, `+0x14` ULONGLONG, `+0x1C` format, `+0x20` flags, `+0x24` attempt number | 28: `+0` `0x80000002` (reply tag), `+4` format, `+8` surface handle, `+0x10` handle, `+0x18` | `CWin32Redirection::DxGetWindowSharedSurface` | data 48, reply data 36 |
| `0x80000003` | `DwmpDxUpdateWindowSharedSurface` | async | 40: `+4` hwnd, `+0xC` ULONGLONG, `+0x14` flags, `+0x18` RECT | | `DxUpdateWindowSharedSurface` | data 48 |
| `0x80000004` | `DwmpDxUpdateWindowRedirectionBltSurface` | async | 64: `+4` hwnd, `+0xC`, `+0x14`, `+0x1C`, `+0x24` four ULONGLONGs, `+0x2C` flags, `+0x30` RECT | | `DxUpdateWindowRedirBltSurface` | data 72 |
| `0x80000005` | `DwmpDxSetContentHostingInformation` | async | 16: `+4` ULONGLONG, `+0xC` dword | | `DxSetContentHostingInfo` | data 24 |
| `0x8000000C` | `DwmpGetCompositionTimingInfoEx` | sync | 12: `+4` hwnd | none in the message: the server writes `DWM_TIMING_INFO` into the port view (`g_PortClientWithData`'s section) | `CWin32Redirection::DwmGetCompositionTimingInfo` | data 20 |
| `0x8000000D` | `DwmSetPresentParameters` | sync | 52: `+4` hwnd, `+0xC` `DWM_PRESENT_PARAMETERS` (40) | 8: `+0` `0x8000000E` (reply tag), `+4` cBuffer | `CWin32Redirection::DwmSetPresentParameters` | data 60, reply data 16 |
| `0x8000000F` | `DwmModifyPreviousDxFrameDuration` | async | 20: `+4` hwnd, `+0xC` fRelative, `+0x10` cRefreshes | | `DxModifyFrameDuration` | data 28 |
| `0x80000010` | `DwmSetDxFrameDuration` | async | 16: `+4` hwnd, `+0xC` cRefreshes | | `DxSetFrameDuration` | data 24 |
| `0x80000011` | `DwmFlush` | sync | id (4) | none; the reply is deferred until the next frame | `CMilWindowManager::AsyncFlush` | data 12 |

`0x80000002`, `0x8000000E` and `0x4000000F` are reply tags: dwmapi checks them (`0x8000FFFF` `E_UNEXPECTED` on a mismatch, lines `0x1C6`,
`0xBE`, `0x84`). They are not message ids. Ids `0x80000006` to `0x8000000B` exist in dwmredir but come from win32k or dwmredir itself.

### 4.3 What `msgids.py` shows

`python -I tools/msgids.py dwmapi` lists every id above. `python -I tools/msgids.py dwm uxsms dwmredir udwm dwmcore` gives the receivers.
`0x8000003D` in uxsms is unrelated (a status). Ids in the `0x8000` family collide with NTSTATUS warnings in other modules, so only the
dwmapi side is authoritative.

## 5. Extra-data sections

A `CApiPortClient` with `m_cbExtraData != 0` owns a pagefile-backed section of that size (`NtCreateSection(SECTION_MAP_READ|WRITE,
size, PAGE_READWRITE, SEC_COMMIT)`, line `0x1A3`), mapped read-write into this process (`ViewUnmap`, line `0x1B4`), created on the first
`LockExtraDataPointer`. The same section is the `PORT_VIEW` of the client's connection, so the server sees it as the `REMOTE_PORT_VIEW` of
the message (`dwm.exe` hands `PORT_CONTEXT+0x08` to dwmredir). A failure unmaps and closes it.

`LockExtraDataPointer(cb, &pv)` (`0x7FF70F617C0`): enters `m_cs`; `cb > m_cbExtraData` is `E_INVALIDARG` (line `0x15E`, lock released);
otherwise ensures the section (line `0x161`) and returns its address **with `m_cs` still held** on success. There is no unlock function:
each caller calls `LeaveCriticalSection(&client->m_cs)` itself after the send, if it got a pointer.

| User | Client | Size | Direction |
|---|---|---|---|
| `DwmpGetCompositionTimingInfoEx` | `g_PortClientWithData` | `0x13C` (316, the SP1 `DWM_TIMING_INFO`) | server → client; `cbSize` bytes are copied out if the reply HRESULT succeeds |
| `DwmEnableBlurBehindWindow` | per call | `GetRegionData(hRgn, 0, NULL)` | client → server: `RGNDATA` |
| `DwmSetIconicThumbnail`, `DwmSetIconicLivePreviewBitmap` | per call | `cx * cy * 4` | client → server: top-down 32-bpp BGRA from `CopyIconicBitmap` |

The per-call clients are destroyed after the send (`~CApiPortClient` and a heap free), so their connection and section live for one call.

## 6. win32k calls

| Entry point | Import | Used by | Arguments (from the call sites) |
|---|---|---|---|
| `IsThreadDesktopComposited` | user32 | #144, #128 | `()` → BOOL |
| `GetWindowCompositionAttribute` | user32 | #142 | `(HWND, WINDOWCOMPOSITIONATTRIBDATA *)`: `{DWORD Attrib; PVOID pvData (+8); DWORD cbData (+0x10)}` |
| `SetWindowCompositionAttribute` | user32 | #152 | same |
| `DwmGetDxSharedSurface` | user32 | #100 | `(HWND, ULONGLONG *phSurface, ULONGLONG *pluid, DWORD *pFormat, DWORD *pFlags, ULONGLONG *pHandle)`, BOOL: user32 asks `NtUserHwndQueryRedirectionInfo` and writes each non-null out-pointer on success. Flag 1 of `*pFlags`: not shareable |
| `DwmHintDxUpdate` | user32 #1554 (by ordinal) | #101, #133 | `(HWND, const RECT *)`: `NtUserHwndSetRedirectionInfo(hwnd, 4, the rectangle or an empty one)`; dwmapi ignores the result |
| `SfmDxBindSwapChain` | user32 | #125 | `(HWND, const binding *, ULONGLONG *phSwapChain)`, BOOL. `NtUserSfmDxBindSwapChain` copies the `0x30`-byte head (count at `+0x28`), then `16 * count` bytes of pairs, and writes the handle on success. `HRESULT_FROM_WIN32(ERROR_INVALID_STATE)` (`0x8007139F`) is returned as `0x80263001` |
| `SfmDxReleaseSwapChain` | user32 | #126 | `(ULONGLONG *phSwapChain, NULL)`, BOOL; the kernel reads the handle through the pointer |
| `IsTopLevelWindow` | user32 | #122, #124, #135 | `(HWND)` → BOOL |
| `GdiEntry13` | gdi32 | #141 | `()` → the display uniqueness value (`pDwGeneration`) |
| `DwmQueryCompositionId` | gdi32 #1005 (by ordinal) | #100 | `()` → the composition id that names `DwmComposedEvent_%x` |

A BOOL failure becomes `HRESULT_FROM_WIN32(GetLastError())`, and `0x88980003` (a MIL "Win32 call failed without an error code", guess) when
the last error is 0.

## 7. Error translation

1. **`CApiPortClient::Translate`** (`0x7FF70F61750`), on every transport status and every reply HRESULT: `0xD0000022`, `0xD0000034`, `0xD0000037`,
   `0xD0000041`, `0xD000021F`, `0xD0000225`, `0xD0000253` (the NTSTATUSes of an absent, refused or dead port, `| 0x10000000`) become
   `0x80263001` `DWM_E_COMPOSITIONDISABLED`. Everything else passes.
2. **NTSTATUS folding**: `CPortClient` and the section code return `status | 0x10000000`.
3. **The MIL table** (one table, inlined in #132, #100, #101, #123, #133, #134, #151):

   | From | To |
   |---|---|
   | `0x88980090` | `0x80070018` `HRESULT_FROM_WIN32(ERROR_BAD_LENGTH)` |
   | `0x88980091`, `0x88980095`, `0x88982F0C` | `0x80263003` |
   | `0x88980092` | `0x80263002` |
   | `0x88980094` | `0x80263004` |
   | `0x8898009E` | `0x80263005` |

   `DwmGetCompositionTimingInfo` (#138) checks `cbSize == 292` itself and returns **`0x88980090` untranslated** (line `0x66`); only the Ex
   translates. Observed in §13.
4. **`DwmpDxGetWindowSharedSurface`** additionally turns every failure except `0x80263001` and `0x80263005` into `S_OK` (and zeroes
   `*phSurface`), so null out-pointers "succeed".
5. **Win32 errors** of the user32/gdi32 calls: `HRESULT_FROM_WIN32(GetLastError())`, with `0x88980003` for a zero last error, except in
   `Dwm{Get,Set}WindowAttribute` (#142, #152), which return a zero or negative last error as it is: **`S_OK` when win32k failed without
   setting one** (`Diff_WindowAttributes`).

## 8. Window attributes (`DWMWA_To_WCS`, `0x7FF70F61060`)

`Dwm{Get,Set}WindowAttribute` map the `DWMWINDOWATTRIBUTE` to a `WINDOWCOMPOSITIONATTRIB` and call win32k; nothing goes to the port.
A null `pvAttribute`, `cbAttribute < 4` or an unmapped value is `E_INVALIDARG` before win32k; the size checks per attribute are win32k's.

| DWMWA | Value | WCA |
|---|---|---|
| `NCRENDERING_ENABLED` | 1 | 1 |
| `NCRENDERING_POLICY` | 2 | 2 |
| `TRANSITIONS_FORCEDISABLED` | 3 | 3 |
| `ALLOW_NCPAINT` | 4 | 4 |
| `CAPTION_BUTTON_BOUNDS` | 5 | 5 |
| `NONCLIENT_RTL_LAYOUT` | 6 | 6 |
| `FORCE_ICONIC_REPRESENTATION` | 7 | 7 |
| `FLIP3D_POLICY` | 8 | 8 (the get only, below) |
| `EXTENDED_FRAME_BOUNDS` | 9 | 9 |
| `HAS_ICONIC_BITMAP` | 10 | 10 |
| `DISALLOW_PEEK` | 11 | 17 |
| `EXCLUDED_FROM_PEEK` | 12 | 14 |
| (private) | `0x10000` | 11 |
| (private) | `0x10001` | 12 |
| (private) | `0x10002` | 13 |

0, 13 to `0xFFFF` and `0x10003` and above are `E_INVALIDARG`. On the VM (composition on) `get` succeeds for 1, 5, 9 and `0x10002`; a null
HWND gives `0x80070006`.

**`FLIP3D_POLICY`'s set** (`// PROTOCOL:` 1.2, `LocalApi.cpp` `SetFlip3DPolicy`, the same on every build) never reaches win32k. After the
buffer checks, a window that is not top-level is `0x80070006` (Windows 7's win32k's answer); otherwise the policy goes into a property of
the window (integer atom `0x4F01`, removed for the default), and OpenDWM 1.2's datagram `0x4F00001A` `{id, hwnd}` (12 bytes,
`DWM_FLIP3D_POLICY_CHANGE`) tells the DWM to read it again, on a connection of 1.2 or later. The send's result is ignored: the property is
the state, and the DWM reads it for every window it learns of. Its get stays win32k's (`E_INVALIDARG` for every window on Windows 7).
Why, and what still differs from Windows 7: `../../docs/flip3d-policy-10240.md` §8.

**After Windows 7** (`// PORT10:`, `src/platform/Attributes.{h,cpp}`). win32k numbers the attributes by build: Windows 8 removed the Flip3D
policy, moved the later ones down by one and added its own. `Platform::WindowAttributeToKernel` is `DWMWA_To_WCS` on Windows 7 and a table
per build otherwise (`Attributes<build>.inl`, each listed with its build range); a build without a table maps nothing. 10240's table is its
own dwmapi's map (`DwmGetWindowAttribute` `0x180001360`, `DwmSetWindowAttribute` `0x1800017D0`):

| DWMWA | 1 to 7 | 8 | 9 | 10 | 11 | 12 | 13 `CLOAK` | 14 `CLOAKED` | 15 `FREEZE_REPRESENTATION` | `0x10000` | `0x10001` | `0x10002` |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 10240 WCA | 1 to 7 | `E_INVALIDARG` | 8 | 9 | 16 | 13 | 17 | 18 | 20 | 10 | 11 | 12 |

19041–19045's table (`Attributes19041.inl`; 19041's `DwmSetWindowAttribute` `0x180003530`, `DwmGetWindowAttribute`
`0x180004980`) is 10240's plus 16 `PASSIVE_UPDATE_MODE` → 25 and 20 `USE_IMMERSIVE_DARK_MODE` → 26; 17 to 19 (the tab shell's)
are `E_INVALIDARG`, as there. win32k keeps both new values; our DWM draws neither (the translator has no Windows 7 counterpart for
kernel attributes 23 to 26, `../../docs/win10-19041-plan.md` §7 Q7).

Not rebuilt: 10240's `DwmSetWindowAttribute` sets 15 only on a shell-managed window, not at all in bands 7 and 13, and calls `DwmFlush`
after it. With Windows 7's numbers on 10240, `DISALLOW_PEEK` (17) cloaked the window and `EXCLUDED_FROM_PEEK` (14) failed
(`../docs/win10-plan.md` §6, 2026-11-14).

## 9. Threads and locks

- Each `CApiPortClient`'s `m_cs`: held while reading or replacing `m_pClient`, **released during the connect and the send**, except that a
  section user holds it (recursively) across the send (§5). Concurrent sends on `g_PortClient` therefore run in parallel on one LPC
  connection; concurrent timing-info calls are serialised.
- The connection is reference-counted (`+0x58`, interlocked). A thread that sends keeps its own reference, so a reconnect by another thread
  does not free a client in use.
- `CDwmHwndData::s_cs` (`0x7FF70F6E048`) guards the per-window table (`s_dwmHwndDataMap`, an `RTL_GENERIC_TABLE` keyed by HWND, `0x38`-byte
  elements) and the SQM once-flags. `EnsureWindowCleanupHook` **leaves `s_cs` to call `SetWinEventHook`** and re-checks afterwards, so the hook
  is installed by whichever thread first inserts an element. It is an in-context hook (`WINEVENT_INCONTEXT`, module `g_hDwmApiInstance`) on
  `EVENT_OBJECT_DESTROY`, for this process, so the callback runs on the thread that destroys the window. It is removed when the table becomes
  empty.
- `DllMain` does no work beyond registration; the clients connect lazily on the first API call, never under the loader lock.

## 10. Local policy

- **`CompositionPolicy`** (`HKCU`, then `HKLM`, `Software\Microsoft\Windows\DWM`, `RegGetValueW` with `RRF_RT_REG_DWORD | RRF_ZEROONFAILURE`):
  `DwmpGetAssessmentUsage` returns it when it is at most 2, else 0. `DwmpSetAssessmentUsage` writes it to HKCU with `RegCreateKeyExW`
  (`E_FAIL` on any error). The registry helpers have the names built in (LTCG): `DwmRegGetDword` and `DwmRegSetDword` ignore their name
  arguments.
- **Assessment** (`Assessor`, `DwmpGetAssessment` #118): local arithmetic on `_DWM_ASSESSMENT_INPUT` (at least `0x28` bytes, `+4` must be 0),
  the drag-move polynomials and video and system memory checks. `dwm.exe`'s `DoAssessment` is the caller (`../dwm/docs/dwm.md` §7).
- **Colorization**: `DwmpGetColorizationParameters` asks the DWM, and on any failure reads, in this order, `ColorizationColor` into
  `params[0]`, `ColorizationColorBalance` into `[2]`, `ColorizationAfterglow` into `[1]`, `ColorizationAfterglowBalance` into `[3]`,
  `ColorizationBlurBalance` into `[4]`, `ColorizationGlassReflectionIntensity` into `[5]` and `ColorizationOpaqueBlend` into `[6]`, from
  `HKCU\Software\Microsoft\Windows\DWM` (the first failure stops the read). `DwmGetColorizationColor` blends them in floats
  (`DwmpCalculateColorizationColor`, Rec. 709 luminance weights; `Globals.md` §8) into an ARGB value and returns `params[6]` as
  `pfOpaqueBlend`. After Windows 7, #127 and #131 work on the calling user's registry with Windows 10's last two parameters
  (`Globals.md` §8.1).
- **`DisableInstrumentationBreaking`** (`HKLM\Software\Microsoft\Avalon.Graphics`, `KEY_READ`): `MilInstrumentationBreak` would assert
  only if `g_fDisableInstrumentationBreaks` is clear and the value exists as a `REG_DWORD` equal to 0. `DllMain` sets the flag
  (`MilDisableInstrumentationBreaks`) at attach, so this DLL never breaks and never reads the value.
- **`GDIProcessHandleQuota`** (`HKLM\Software\Microsoft\Windows NT\CurrentVersion\Windows`, default 10000): `CheckGUIHandleQuota` decides
  between `E_OUTOFMEMORY` and `0x88980003` when `CreateCompatibleDC` fails.

## 11. ETW and SQM

**Providers** (registered by `DllMain` through `McGenEventRegister`, unregistered at detach):

| Provider | GUID | Handle |
|---|---|---|
| `Microsoft-Windows-Dwm-Api` | `{92ae46d7-6d9c-4727-9ed5-e49af9c24cbf}` | `0x7FF70F6E818` |
| `Microsoft-Windows-Shell-Core` | `{30336ed4-e327-447c-9de0-51b652c86108}` | `0x7FF70F6E810` |

The enabled check is inlined at every site: `context.IsEnabled && (context.Level >= 4 || context.Level == 0) && (MatchAnyKeyword &
0x8000000000000001) && (MatchAllKeyword & 0x8000000000000001) == MatchAllKeyword` (context `0x7FF70F6E780`: `+0x24` enabled, `+0x28` level,
`+0x10`/`+0x18` keywords, as written by `McGenControlCallbackV2`).

**Dwm-Api events** (channel 16, level 4, keyword `0x8000000000000001`, version 0; opcode 1 Start, 2 Stop). Start events carry no data unless
noted; Stop events carry the HRESULT (`q`) unless noted.

| Ids | Task | Name | Writer | Payload |
|---|---|---|---|---|
| 1, 2 | 1 | `ApiEnableBlurBehindWindow` | #122 | |
| 3, 4 | 2 | `ApiExtendFrameIntoClientArea` | #135 | |
| 5, 6 | 3 | `ApiGetColorizationColor` | **#127** (`DwmpGetColorizationParameters`, not #137) | |
| 7, 8 | 4 | `ApiGetCompositionTimingInfo` | #132 | |
| 15, 16 | 8 | `ApiRegisterThumbnail` | #147 | |
| 17, 18 | 9 | `ApiUnregisterThumbnail` | #153 | |
| 19, 20 | 10 | `ApiUpdateThumbnailProperties` | #154 | |
| 21, 22 | 11 | `ApiSetPresentParameters` | #151 | |
| 23, 24 | 12 | `ApiEnableMMCSS` | #123 | |
| 25, 26 | 13 | `ApiFlush` | #136 | |
| 27, 28 | 14 | `ApiSetIconicThumbnail` | #150 | Start `p` hwnd; Stop `qp` hr, hwnd |
| 41, 42 | 21 | `ApipSetColorizationColor` | **#131** (`DwmpSetColorizationParameters`) | |
| 43, 44 | 22 | `ApipStartupViaUserInit` | #115 | |
| 45, 46 | 23 | `ApipDxGetWindowSharedSurface` | #100 | Stop `qpxxqqxp`: hr, hwnd, luid, arg3, flags, attempts, handle, `*phSurface` |
| 47, 48 | 24 | `ApipDxUpdateWindowSharedSurface` | #101 | Stop `qpqqqq`: hr, hwnd, the RECT's four values |
| 49, 50 | 25 | `ApipEnableComposition` | #102 | Stop `qq`: hr, action |
| 51, 52 | 26 | `ApipQueryThumbnailSourceSize` | #146 | |
| 55, 56 | 28 | `ApipRestartComposition` | #103 | |
| 57, 58 | 29 | `ApipIsCompositionCapable` | #106 | |
| 59, 60 | 30 | `ApipGetAssessment` | #118 | |
| 61, 62 | 31 | `ApipGetAssessmentUsage` | #119 | |
| 63, 64 | 32 | `ApipSetAssessmentUsage` | #120 | |
| 69, 70 | 35 | `ApipGetGlobalState` | #107 | |
| 73, 74 | 37 | `ApipActivateLivePreview` | #113 | Start and Stop `tpq`: fActivate, hwnd, mode (the Stop carries no HRESULT) |
| 75, 76 | 38 | `ApiSetIconicLivePreviewBitmap` | #149 | Start `p`; Stop `qp` |
| 77, 78 | 39 | `ApiInvalidateIconicBitmaps` | #143 | Start `p`; Stop `qp` |
| 79, 80 | 40 | `ApipDxUpdateWindowRedirectionBltSurface` | #133 | Stop `qpqqqq` |
| 81, 82 | 41 | `ApipDxSetContentHostingInformation` | #134 | Stop `qpq` |

Exports without events: #144, #128, #142, #152, #116, #124, #114, #105, #121, #125, #126, #129, #130, #137, #138, #141, #145, #148, the retired
ones. The `Template_*` writers have the handle and sometimes the descriptor built in (`Template_qq` always writes `ApipEnableComposition_Stop`,
`Template_qpq` always `ApipDxSetContentHostingInformation_Stop`, `Template_qpxxqqxp` always `ApipDxGetWindowSharedSurface_Stop`).

**Shell-Core events** (keyword `0x8001000002010000`, level 4): `DwmpActivateLivePreview` writes id `0x6A52` (27218, task `0x6A53`) when
activating with a mode of 3 to 5, and id `0x6A51` (27217) for modes 1, 2 and 6, each with a `q` payload: a per-process counter
(`0x7FF70F6E164`), unless `fActivate` is 0 or `GetSystemMetrics(SM_REMOTECONTROL)` is set. IDA names the descriptors
`PerfTrack_InspectorWindow_Begin_Info` / `PerfTrack_InspectorGadget_Begin_Info` (COMDAT-folded names, guess).

**SQM** (only when `WinSqmIsOptedIn`, cached per process):
- `SQMAppDisablingComposition` (from #102, after the request): data point 3336 for action 0 and 3337 for action 2, a stream of three strings
  `{exe name, "(null)", "(null)"}`.
- `SqmVistaBlt(reason)` (from #100 when it falls back to a blt): data point 12878, `{exe name, "(null)", reason}`, once per reason per process
  (flags at `0x7FF70F711D8`, under `s_cs`). Reasons 0 to 7 (Globals.md).

## 12. Known bugs

Each is kept unless noted. `/src` reproduces them; a fix needs a `// BUG FIX (dwmapi.md §12.n)` comment and must not change a payload.
**Layer 8 review (2026-11-07): every item below is kept** (but 1, fixed 2026-12-24), none fixed: each is either part of the observable contract or harmless, and a
fix would make our DLL differ from the oracle (`dwmapiprobe`, the ETW sequence) where callers can see it.

1. **ETW Stop events dereference out-pointers unconditionally.** #100 reads `*phSurface` (`a6`), and #101 and #133 read the four values of
   their `RECT *` (`a5`, `a7`), in the Stop event, after the argument checks. With a null pointer the call returns normally when nobody traces
   `Microsoft-Windows-Dwm-Api`, and **crashes with an access violation when the provider is enabled** (`dwmapiprobe` crashed at exactly this call
   in three traced runs, and passed it untraced). Callers are the D3D runtimes, which always pass these pointers. **Fixed
   2026-12-24**: ours writes zeroes for a null pointer.
2. **#138 returns an internal MIL code.** `DwmGetCompositionTimingInfo` with `cbSize != 292` returns `0x88980090`, not the translated
   `0x80070018` that #132 returns for the same input. Kept: it is the observable result.
3. **#100 turns errors into success** (§7.4). Kept: the D3D runtimes rely on it to fall back to a blt.
4. **`DwmUpdateThumbnailProperties` truncates.** It sends 45 of the 48 bytes of `DWM_THUMBNAIL_PROPERTIES`: the last three bytes of
   `fSourceClientAreaOnly` are not sent, so udwm sees only its low byte. udwm checks 57 bytes. Kept: the size is the contract.
5. **HTHUMBNAIL truncation.** Thumbnail handles are 64-bit, but only the low dword goes on the wire (#146, #153, #154, #114). The counter
   never exceeds 32 bits in practice. Kept.
6. **`LockExtraDataPointer` has no unlock.** Callers leave `m_cs` themselves, and only if the pointer is non-null. A failing
   `LockExtraDataPointer` leaves the lock correctly; a send failure after a successful lock also does. No defect found, but `/src` must keep the
   pattern exactly.
7. **`DwmEnableBlurBehindWindow` frees a null pointer** through `WPF::g_pProcessHeap->Free(NULL)` on every path (a leftover of an inlined
   smart pointer). Harmless; kept for the trace.
8. **`DwmpDxGetWindowSharedSurface` leaks the composed event** on three failure paths. The retry loop keeps `DwmComposedEvent_<id>` open
   between passes and closes it when an answer arrives, but a pass that ends at line `0x11F` (the blt event), `0x193` (the send) or
   `0x1B3` (`DwmEnableComposition`) returns without closing it. Only after at least one retry, and only on failure: one handle per such
   call. Kept (the handle count is observable, and a D3D runtime that hits it falls back to a blt and does not retry in a loop).
9. **`CreateDxBltEvent` carries a positive "error" between attempts.** A `CreateEventW` failure other than `ERROR_INVALID_HANDLE` whose code
   with bit 28 set is not negative (every Win32 error) moves on to the next name with that value as the result; the next successful
   formatting overwrites it, so the caller still gets `S_OK` with the next free name. Harmless; kept.
10. **`DwmSetIconicLivePreviewBitmap` sizes the section in 32-bit arithmetic** (`32 * cx * cy / 8`, signed), so a bitmap of `2^26`
    pixels or more gets a wrapped size: `CopyIconicBitmap`'s own check (64-bit) then refuses it with `E_INVALIDARG`, or, if the wrapped size
    is not positive, the request goes out with no pixels. Such a DIB section cannot be created in practice. Kept.

## 13. Reference runs (`tools/vmprobe/dwmapiprobe.cpp`)

Run on the VM on 2026-11-06 with the **genuine** `dwm.exe`, uDWM, dwmcore and dwmredir (`*_orig` copies swapped in by
`tools/vmprobe/dwmapistack.cmd`, then the sister builds put back, byte-identical), phases `basic off write shell`, traced with
`tools/vmprobe/dwmapietw.cmd`:

| Run | dwmapi | Output | Dwm-Api events of the probe |
|---|---|---|---|
| 1, 2, 3 | `System32` (x64) | 374 lines, identical | 502, identical after renaming handles (`dwmapietwdiff.py`) |
| app-local | genuine copy beside the probe | identical to run 1 | identical to run 1 |
| x86 | `SysWOW64` | identical to x64 for the exports both builds call, except #113 → `0x80070018` (§4.1) | not traced |
| `startup restart` | `System32` | #115 `0x80070102` (timeout); #103 `S_OK`; the next #144 and #136 succeed (reconnect) | |

**Noise**: window handles in the ETW payloads (`v1`, `v2`, ... after renaming), the pid on the first line of the output. Nothing else
varied. Results worth knowing: #107 rejects an all-zero input (`E_INVALIDARG`, from udwm); #124 with a non-zero third argument is
`E_INVALIDARG`; `DwmSetIconicThumbnail` rejects bitmaps larger than the ideal size (200 × 200 scaled by DPI and the work area's aspect)
while `DwmSetIconicLivePreviewBitmap` accepts them; with composition off every port call returns `0x80263001`.

**Layer 3, app-local (2026-11-06).** Our Release `dwmapi.dll` beside the probe in `C:\dwm_test\dwmapi_l3`, and the same probe with no copy
beside it (`C:\dwm_test\dwmapi_l3g`, so `System32`'s genuine DLL), phases `basic startup`, with the VM's usual stack (the sister builds; nothing
swapped). 180 lines each. #115 (`0x80070102`, the timeout), #121 (`0xD0000022` with `u=0`: the connect to `\UxSmsApiPort` is denied to
this caller, genuine and ours alike, so the request itself was not exercised on the VM; `0x80070057` for null) and the retired ordinals are identical; the other 159 differing lines are the exports still stubbed (`E_NOTIMPL`).

**Layers 4 and 5, app-local (2026-11-07).** Our Release `dwmapi.dll` beside the probe in `C:\dwm_test\dwmapi_l5`, the genuine one
through `C:\dwm_test\dwmapi_l5g` (no copy), with the VM's usual stack (nothing swapped).
- Launched as the layer 3 runs were (`vmrun runProgramInGuest`, not interactive), the probe is not on the composed desktop: #144 says
  `f=0` and every port call is `0x80263001` on both sides. Phases `basic off write shell`: 373 lines each, and every line of the layer 2
  to 5 exports is identical; the 16 ordinals that differ are layers 6 and 7 (stubs).
- Launched with `vmrun runProgramInGuest -interactive`, the probe runs on the user's composed desktop and the real `dwm.exe` and udwm
  answer (#141 `connected=1`; #107 `E_INVALIDARG` for the all-zero state, as in the reference). Phases `basic off write shell`: the layer
  4 and 5 lines of the `basic` and `off` phases are identical. After `off`, **the genuine run gets `0x80263001` from every port call for the
  rest of the process** (#131, #105, #113) and ours gets `S_OK`, in both orders of the two runs. The cause is the layer 7 stubs: at the end
  of each phase the probe calls #130 and #129(FALSE), which in the genuine DLL send `DwmEnableComposition(1)` then `(0)` (an extra pair of
  toggles before the probe's own `DwmEnableComposition(1)`), and in ours return `E_NOTIMPL` and send nothing. Phases `write shell startup`
  alone, which never reach #129 and #130: 21 lines each, identical. Settled in layer 7 (below): the genuine flag starts set, so its
  #130 sends nothing and its #129 sends `DwmEnableComposition(0)`.
- ETW (`dwmapietw.cmd` started and stopped elevated, the probe interactive in between, phases `write shell startup basic`): 266 events of
  the genuine probe, 138 of ours. Without the events of the layer 6 and 7 exports (ids 1 to 4, 21, 22, 27, 28, 45 to 48, 75 to 82) the
  sequences are identical, payloads included, except the last: the genuine #129 writes an `ApipEnableComposition` pair (49, 50 with
  action 0) through its internal `DwmEnableComposition(0)`.

**Layers 6 and 7, app-local (2026-11-07).** Our Release `dwmapi.dll` beside `dwmapiprobe64.exe` and `dwmdx.exe` (`../dwmredir`'s DX client)
in `C:\dwm_test\dwmapi_l7`, the same two executables alone in `C:\dwm_test\dwmapi_l7g` (so `System32`'s genuine DLL), the VM's usual stack
(nothing swapped), both launched with `vmrun -interactive` (the composed desktop).
- `dwmapiprobe64`, phases `basic off write shell`: 375 lines each, identical apart from the first (the module's path and the pid). Every
  layer 6 and 7 export answers as the genuine one does against the real udwm and dwmredir (#135, #122, #150, #149 and #143 `S_OK` where
  they should be; #116; #151; #100, #101, #133, #125). The difference after the `off` phase that layer 5 saw is gone: #129 and #130 are
  real.
- ETW around each run (`dwmapietw.cmd`): **the first run differed**: ours wrote one more `ApipEnableComposition` pair, action 1, at the
  probe's #130. The original's `g_fEnableRedirectionCurrent` is **1 in `.data`** (`Globals.md` §13), so a process's first #130 sends nothing
  and its first #129 turns composition off; ours started at 0. Fixed, and `Diff_DxgiRedirection` now starts from each side's untouched
  initial state (it fails with the old value). Rerun: 502 events each, **0 differences** (`dwmapietwdiff.py`), the same count as the
  layer 0 reference.
- `dwmdx` with D3D9, D3D10.1, D3D9Ex flip ex and D3D9Ex discard, scenarios `plain`, `resize` (30), `glass`, `present`, `child` and
  `timing` (19 runs per side): every run presents with 0 failures on both DLLs, and every `DwmSetPresentParameters` succeeds; the logs
  differ only in frame numbers. Traced D3D9 and D3D9Ex runs write the same kinds of `ApipDxGetWindowSharedSurface` and
  `ApipDxUpdateWindowSharedSurface` events with the same payloads (flags `0x11`, the local blt-event path), apart from the shared surface's
  handle value and, once, the number of passes of #100's retry loop (3 in a genuine run): both depend on the moment, not on the DLL.

**Layer 8, system-wide (2026-11-07).** After a VM snapshot, `dwmapiswap.cmd install`: our Release
DLL (SHA-1 `55c7b0f5...`) is `System32\dwmapi.dll`, the genuine one `System32\dwmapi_orig.dll`; autologon on, reboot. The VM boots, logs on
and composes; 14 processes load our DLL, `dwm.exe`, explorer, taskhost, vmtoolsd and the session's applications among them. The rest of the
stack is the sister projects' builds. `tools/vmprobe/dwmapil8.sh` ran the same session before the swap (genuine) and after (ours):
- `../dwm`'s `dwmsession2.sh` (uxsms restart, themes off and on, a composition hold, 16 and 32 bpp, the Winlogon desktop): `dwm.exe`'s
  trace **78 events each, identical** (`dwmsessiondiff.py`), `dwmclient`'s output identical.
- `../udwm`'s `layer6probe thumb` and `layer7probe peek`, `flip3d`, `stress 3`: identical results; only window handles, export
  addresses and `dwm.exe`'s pid and memory differ (a fresh `dwm.exe` after the reboot).
- `dwmapiprobe64` (`basic off write shell`) loading System32's DLL: identical apart from the pid. `dwmdx` with D3D9, D3D10.1, D3D9Ex: 0
  failures on both.
- **Restart with live callers** (`tools/vmprobe/dwmapirestart.sh`): `dwm.exe` killed while a D3D9Ex client presents; uxsms starts a new one.
  The client presented 1,981 frames with 0 failures across it; Aero Peek and Flip 3D through explorer (its own connection, #113 and #105)
  work afterwards, with the client's content live in Flip 3D; a new `dwmclient` succeeds; `dwmapiprobe`'s `restart` phase reconnects.
- **Personalization**: composition off and on three times (`dwmdrive basic`): Windows 7 Basic, then Aero again. The window colour through
  #131 (`tools/vmprobe/dwmapicolor.ps1`, the calls the control panel makes) is refused with `0x80263001` by **both** DLLs (the genuine one
  loaded beside a copy of `powershell.exe`): the refusal comes from the DWM side of the sister stack, not from dwmapi; nothing changed.
- **Soak** (`tools/vmprobe/dwmapisoak.sh 30`, `build/vm/l8/soak.txt`): a D3D9Ex client presented for 32 minutes (113,165 presents, 0
  failures) while each minute ran Peek, Flip 3D, a thumbnail probe, `dwmclient` and `dwmapiprobe basic` (identical to the genuine run's
  basic phase). Explorer: 714 to 721 handles, private bytes 26.8 to 27.3 MB, no trend; the D3D client: 94 handles, 19.2 MB, flat;
  `dwm.exe` (the sister build): 163 to 170 handles over the 30 minutes.
- `../dwm`'s `dwmlong.sh`: logoff, reboot, 120 DPI, 96 DPI: composition and `dwmclient` succeed after each; only the DWM's exit events
  (9009) in the logs. Hibernation was not tested.
- **The matrix** (`tools/vmprobe/dwmapimatrix.sh`, compared by `dwmapimatrixdiff.py`; `build/vm/l8/matrix`): on the sister stack and on the
  genuine stack (`dwm.exe`, uDWM, dwmcore, dwmredir genuine), each script once with the genuine `dwmapi.dll` and once with ours, uxsms and
  explorer restarted between so that every process of the session uses the DLL under test: `dwmapil8.sh`, `../dwm`'s `dwmghost.sh` and
  `dwmui.sh` (RVAs `5B20`/`BEF0` in the sister `dwm.exe`, checked by byte match, `1DAC`/`784C` in the genuine one), `../dwmredir`'s
  `dwmredirsession.sh` and `dwmdxsession.sh quick`. On both stacks: `dwm.exe`'s session trace identical (78 events on the sister stack, 111
  on the genuine one, at equal conditions), `dwmclient`, `dwmapiprobe`, the udwm probes, `dwmdx`, the ghost and DWM-notification logs
  identical; the redir and DX session logs identical apart from `dwm.exe`'s handle counts (within the ±2 handles and ±1 GDI object that
  vary between any two runs, with either DLL ahead) and the event log's history; the screenshots differ only by the clock, the DX clients'
  frame numbers and colours, the cascaded position of a console window and the VM's own startup dialogs. No application crashed apart
  from `dwmghost.exe`'s deliberate crash in every stage. Two harness limits: session 2's Winlogon step names session 1, so it fails when the
  user's session has another id (after a logoff), with either DLL; and the matrix's scripts share output names, so the first run of one
  stage lost three logs and was run again (the script now renames them).
- `../dwmredir`'s `dwmsoak9.sh`, 30 minutes on the sister stack with each DLL (`build/vm/l8/soak9`): three DX clients (D3D9, D3D11 in a
  child, D3D9Ex flip ex with glass) present throughout with 0 failures (58,891 / 58,940 / 118,070 presents with ours, 58,875 / 58,903 /
  118,106 with the genuine DLL) while the three projects' GDI and shell drivers take turns; `dwm.exe` holds 147 handles from minute 5 to 29
  with ours and drifts from 149 to 155-157 with the genuine DLL; private bytes about 72 MB with both. No new crash.

## Open questions

- The meaning of the 20 bytes of `DwmpGetGlobalState` and of `DwmpRegisterThumbnail`'s third and fourth arguments: read them from udwm's
  handlers in layer 5.
- The x86 prototypes of the private DX entry points (out of scope; the 32-bit DLL stays genuine).
- Whether anything calls #121 (`DwmpIsSessionDWM`): no static importer on the VM.
