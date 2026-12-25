# The OpenDWM protocol version

Our `dwmapi.dll` and our `dwm.exe` tell each other, when the client connects to the DWM's session port, which version
of the port's language they speak. Either end can then tell a peer of ours from Windows' own, and one version of ours
from another. (Not to be confused with the kernel's redirection "protocol" of `DwmAsyncNotifyProtocolChange`,
`dwm/docs/dwm.md` §4.)

## 1. Version numbers

A version is `<major>.<minor>`, two 16-bit numbers. The current version is **1.6**.

- **Minor:** a change that a peer of the same major and a lower minor still works with. Both ends use the lower of the
  two minors on a connection (§2), so a newer end must not send what that minor lacks, and must work without what it
  would receive from a newer peer. Up to 65535.
- **Major:** any other change. The minor goes back to 0.
- The version lives in `src/protocol/OpenDwmProtocol.h`, one copy in `dwm/` and one in `dwmapi/`. The two copies must
  stay identical: the superbuild's `protocol_header` test compares them. A version change edits both copies and adds a
  row to §5.

## 2. The handshake

The hello is 8 bytes in `NtConnectPort`'s connection information:

| Offset | Size | Field |
|---|---|---|
| `+0x00` | 4 | Magic: `0x4357444F` (`"ODWC"`) from the client, `0x5357444F` (`"ODWS"`) in the DWM's answer |
| `+0x04` | 2 | Major |
| `+0x06` | 2 | Minor |

A later minor may append fields. Each end reads only the fields it knows. The DWM's port takes up to 64 bytes of
connection information: `NtCreateWaitablePort(..., 64, ...)`, in Windows 7's `dwm.exe` and in ours.

1. **Client** (`CApiPortClient::EnsureConnected`, dwmapi): connects with `{"ODWC", 1, 0}`
   (`CPortClient::ConnectWithInfo`).
2. **DWM** (`CSessionPort::ProcessConnect`, dwm). It runs the admission check first, then reads the hello:
   - **A major it speaks:** it writes `{"ODWS", major, lower minor}` over the hello and accepts. The connection's
     `PORT_CONTEXT` keeps the version at `+0x2C`, in what the original leaves as padding.
   - **Any other major:** it refuses the connection with `ERROR_REVISION_MISMATCH` and does nothing else (§4).
   - **No hello:** this is Windows' own dwmapi, dwminit, uxsms or `dwm.exe` itself. The connection is 0.0.
3. **Kernel:** on an accept, it copies the DWM's answer back into the client's buffer. After a refusal, the client's
   buffer is as it was. Both behaviours are checked by dwmapi's `Protocol_*` host tests on 19045's kernel.
   The accept case is also checked on the 10240 VM (§6). Windows 7's kernel is not checked yet, and our dwmapi depends
   on it there too (step 4).
4. **Client:** keeps the connection when the answer has a major it speaks. Otherwise (a refusal, another major, or no
   answer: Windows' own DWM, §3) it closes the connection and returns what it returns when there is no DWM:
   `DWM_E_COMPOSITIONDISABLED`. This is the same on every build.

## 3. Who talks to whom

Version 1 *is* Windows 7's session-port language (`dwm/docs/dwm.md` §4), so:

| Our DWM | Windows' own dwmapi (no hello) | Our dwmapi (hello 1.0) |
|---|---|---|
| On Windows 7 | Windows 7's language, as always | Answered 1.0. The same language |
| On 10240 | Translated from 10240's ids and layouts (`docs/win10-plan.md`, K1 and K6) | Answered 1.0. Its messages skip the translator (`NtReplyWaitReceivePort` shim, `dwm/src/platform/Imports.cpp`) |

- **Windows' own dwmapi stays a peer of our DWM**, on every build (decision of 2026-11-15). 32-bit applications, and
  applications on a system without our dwmapi, reach our DWM only through it. A protocol change keeps the first column
  working.
- **Windows' own DWM is never a peer of our dwmapi** (root `CLAUDE.md`, "No mixed stacks"). It does not answer the
  hello, so our dwmapi has no DWM there (`DWM_E_COMPOSITIONDISABLED`), on every build. Until 2026-11-15 our dwmapi kept
  such a connection on Windows 7, where that DWM's language is version 1's.

After Windows 7 there is no uxsms, so our dwmapi connects straight to the DWM's fixed name,
`[\Sessions\<id>]\Windows\DwmApiPort`, with the session id from the PEB, as 10240's own dwmapi does.

## 4. Unsupported versions

Today:

- **DWM:** refuses a major it does not speak and shows nothing.
- **Client:** sees `DWM_E_COMPOSITIONDISABLED`. Applications behave as if composition were off.
- **Client:** if a DWM of ours accepts but answers with a major the client does not speak, the client closes the
  connection itself, with the same result.

Planned (`docs/open.md`): a dialog in the DWM telling the user which versions met, from
`CSessionPort::ProcessConnect`. The client cannot learn the DWM's version from a refusal (§2, step 3), so the dialog belongs to the DWM.

## 5. Versions

| Version | Date | Change |
|---|---|---|
| 1.0 | 2026-11-13 | The handshake. The language is Windows 7's, unchanged |
| 1.1 | 2026-11-20 | Two requests of OpenDWM's own, in the layouts of 10240's dwmapi (`docs/dcomp-plan.md` D5): `0x4F000014` QueryWindowThumbnailSourceSize (24 bytes: the window at +4, the client-area flag at +0xC, the reply's SIZE at +0x10; 10240's #162) and `0x4F000016` UpdateSharedVirtualDesktopVisual (52 bytes, the windows in the request's section; 10240's #164). Our dwmapi sends them only on a connection of 1.1 or later; on 1.0 the APIs return `E_NOTIMPL`. The translator gives Windows' own 10240 dwmapi the same requests (its `0x40000023` and `0x40000052`) |
| 1.2 | 2026-12-09 | `DWMWA_FLIP3D_POLICY` on every build (`docs/flip3d-policy-10240.md` §8). Our dwmapi no longer gives the policy to win32k: it keeps it in a property of the window, integer atom `0x4F01`, value the policy (absent for the default), and sends OpenDWM's datagram `0x4F00001A` Flip3DPolicyChange (12 bytes: the window at +4, no policy) on a connection of 1.2 or later. Our DWM reads the property again when told, and for each window it learns of, so the policy outlives a DWM restart. The datagram changes nothing the sender could not change with `SetProp`. On 1.1 or with no DWM the call still succeeds: the property is the state. A DWM of 1.1 never reads it, so with our dwmapi of 1.2 a policy has no effect there, even on Windows 7, where the 1.1 dwmapi gave it to win32k |
| 1.3 | 2026-12-11 | One request of OpenDWM's own, in the layout of 10240's dwmapi (`docs/accent-plan.md` §3, flag `0x200`): `0x4F00001B` UpdateAccentBlurRect (28 bytes: the window at +4, a `RECT` in window pixels at +0xC, no reply payload; 10240's #159 `DwmpUpdateAccentBlurRect`). udwm clips the window's accent to the rectangle unless flag `0x10` clips it to the window region; an empty one takes the clip away. 10240's explorer sends it for the taskbar thumbnails, whose window spans the screen's width. Our dwmapi sends it only on a connection of 1.3 or later; on 1.2 or earlier the API returns `E_NOTIMPL`, as the stub before it, and the accent covers the whole window. As 10240's, the API returns the send's result, not the DWM's reply. The translator gives Windows' own 10240 dwmapi the same request (its `0x4000006C`) |
| 1.4 | 2026-12-11 | 10240's transition storyboards (`docs/dwmapi-stubs-plan.md` §3.2, `udwm/docs/CTransitionScheduler.md`), two messages of OpenDWM's own in the layouts of 10240's dwmapi: the request `0x4F00001C` BeginTransition (48 bytes: the storyboard at +4, its GUID at +8, the clock's GUID at +0x18, a `QueryPerformanceCounter` time at +0x28; the reply is the same 48 bytes, the clock's GUID filled in, `GUID_NULL` from OpenDWM; the result is the DWM's, `E_INVALIDARG` for a storyboard it does not play or with animations off; 10240's #138, #145, #148) and the datagram `0x4F00001D` EndTransition (8 bytes: the storyboard at +4; 10240's #140). Our dwmapi sends them only on a connection of 1.4 or later; on 1.3 or earlier the APIs return `E_NOTIMPL`, as the stubs before them. The translator gives Windows' own 10240 dwmapi the same messages (its `0x40000047` and `0x40000048`). The kernel's transition target of a window (10240's `0x4000002B`, 96 bytes) reaches udwm as OpenDWM's `0x4F00001E` in the same layout: a kernel message, not part of this protocol |
| 1.5 | 2026-12-12 | Three groups of 10240's private APIs (`docs/dwmapi-stubs-plan.md` §3.1, §3.2, §3.4), four messages of OpenDWM's own in the layouts of 10240's dwmapi. The request `0x4F00001F` EnableDDASupport (4 bytes; 10240's #143): the DWM renders all of its next frame (dwmredir sends MIL `0x4F50`, `dwmcore/docs/dwmcore.md` §5). The request `0x4F000020` TransitionBitmap (64 bytes: the window at +4, the target at +0xC, two rectangles at +0x10 and +0x20, the bitmap's rectangle at +0x30, its PBGRA pixels in the request's section; 10240's #144): udwm keeps target `0x16`'s bitmap, the gutter it draws beside a playing window whose target has flag `0x10000` (left) or `0x8000` (right), and accepts the others without keeping them; as 10240's, the API returns the send's result. The request `0x4F000021` SetImmersiveIconicColor (16 bytes: the window at +4, the colour at +0xC; 10240's #160 without a bitmap; the result is the DWM's) and the datagram `0x4F000022` SetImmersiveIconicNotifyWindow (12 bytes: the window at +4; 10240's #161), both from the shell's process only (`udwm/docs/CIconicBitmapRegistry.md`). #160 with a logo sends Windows 7's `0x4000003E` SetIconicThumbnail with the logo on its plate, also on a connection of 1.5 or later only. The DWM asks the shell's notify window for an immersive window's logo with `WM_DWMSENDICONICTHUMBNAIL`, the window in wParam and the plate's side in both words of lParam. Our dwmapi sends them only on a connection of 1.5 or later; on 1.4 or earlier the APIs return `E_NOTIMPL`, as the stubs before them. The translator gives Windows' own 10240 dwmapi the same messages (its `0x4000004A`, `0x40000069`, `0x40000055` and `0x40000054`). Not part of this protocol: the kernel's ChildCreate reaches dwmredir as OpenDWM's `0x4F000023` (56 bytes: Windows 7's 52 and the window's ExStyle2 at +0x34), which tells udwm which windows are immersive (`0x400000`) |
| 1.6 | 2026-12-23 | No new message. `0x40000027` SetColorizationParameters after Windows 7: Windows 10's callers put `EnableWindowColorization` and `ColorizationGlassAttribute` where Windows 7 has the reflection intensity and the opaque blend, so udwm keeps its own of those two. Our dwmapi saves the seven values in the calling user's registry before it sends them (unless its second argument, the flag at +0x20, is set), as Windows 10's does. udwm saves nothing: it reads the signed-in user's values again, because LogonUI and winlogon send SYSTEM's, and takes the message's five colour values only when the flag is set. On Windows 7 nothing changes. With a peer of 1.5 it still works, but a 1.5 client's colours last until the next sign-in, and a 1.5 DWM takes the glass attribute as "opaque" |

## 6. Code and tests

- Sites carry a `// PROTOCOL:` comment.
  - **dwm:** `src/protocol/OpenDwmProtocol.h`, `LpcTypes.h` (`PORT_CONTEXT`), `CPortBase::PortCompleteConnect` and
    its expected-code list, `CSessionPort::ProcessConnect`, and `src/platform/Imports.cpp` (the 10240 pass-through).
  - **dwmapi:** `src/protocol/OpenDwmProtocol.h`, `CPortClient::ConnectWithInfo`, and
    `CApiPortClient::EnsureConnected` / `ConnectToDwm`, which keep the connection's minor (`m_wProtocolMinor`), and
    `CApiPortClient::SendRequest` and `SendNotification`, which send nothing of a later minor (1.1: `Messages.h`,
    `Thumbnails.cpp`; 1.2: `Messages.h`, `LocalApi.cpp`; 1.3 to 1.5: `Messages.h`, `WindowApi.cpp`).
  - **udwm (1.1, 1.3 to 1.5):** `DwmMessages.h` and `CWindowList::ProcessSyncDwmMessage` (1.3: `CWindowList::UpdateAccentBlurRect`,
    `CWindowData::m_rcAccentBlur`; 1.4: `CWindowList::BeginTransition`, and `ProcessAsyncDwmMessage`, which takes the
    end from any process, with `CWindowList::EndTransition`; both reach `CTransitionScheduler`; 1.5:
    `CWindowList::TransitionBitmap` with `CTransitionScheduler::TransitionBitmap`, `CWindowList::SetIconicBitmapBackgroundColor`,
    and `ProcessAsyncDwmMessage`'s notify window, with `CIconicBitmapRegistry::SetImmersiveNotifyWindow`); **dwm:**
    `Messages10240.inl`'s rows for 10240's `0x40000023`, `0x40000052`, `0x4000006C`, `0x40000047`, `0x40000048`,
    `0x4000004A`, `0x40000069`, `0x40000055` and `0x40000054`.
  - **dwmredir (1.5):** `RedirectionCommands.h` (`c_uOpenDwmEnableDDASupport`), `Exports.cpp` (`DwmProcessSyncRequest`),
    `CMilWindowManager::RenderDesktopForDDA`, `DuceHelper::Composition_ForceRender`; **dwmcore:** `MilCmdPartitionForceRender`,
    `CComposition::Partition_ForceRender`.
  - **dwmredir (1.2):** `RedirectionCommands.h` (the id, the payload and the atom: a copy of dwmapi's), `Exports.cpp`
    (`DwmProcessAsyncMessage`), `CMilWindowManager::Flip3DPolicyChange` and `CMilWindowContext`
    (`m_flip3dPolicyProperty`, `NotifyCreateWindow`, `GetFlip3DWindowPolicy`, `RefreshFlip3DPolicyProperty`).
- Tests.
  - **dwm:** `Translate10240_OpenDwmClientPassesThrough` checks the 10240 pass-through.
  - **dwmapi:** `tests/ProtocolTests.cpp`, on real LPC (1.1: `Protocol_11_*`, each request on 1.1 and refused on 1.0;
    1.2: `Protocol_12_Flip3DPolicy`, the property and the datagram on 1.2, the property alone on 1.1 and with no DWM,
    Windows 7's refusals; 1.3: `Protocol_13_AccentBlurRect`, the request on 1.3, nothing sent on 1.2; 1.4:
    `Protocol_14_Transitions`, the begin's bytes and its clock, the end's datagram, nothing sent on 1.3; 1.5:
    `Protocol_15_ShellRequests`, each request's bytes, the logo's plate, the shell-only refusals, nothing sent on 1.4).
  - **dwm (1.3):** `Translate10240_AccentBlurRect`. **udwm (1.3):** `CWindowList_AccentBlurRect`,
    `CTopLevelWindow_AccentBlurRect`. **dwm (1.4):** `Translate10240_Transitions`. **udwm (1.4):**
    `tests/TransitionTests.cpp` (`CTransitionScheduler_*`). **dwm (1.5):** `Translate10240_ShellRequests`. **dwmredir
    (1.5):** `Protocol_15_ChildCreateExStyle2AndForceRender`. **dwmcore (1.5):** `Redirection_PartitionForceRender`. **udwm
    (1.5):** `CTransitionScheduler_Gutter`, `CIconicBitmapRegistry_ImmersiveLogo`. The differential tests see the original's form of the connect:
    the `NtConnectPort` shim records our hello apart, in `FakeDwm::g_hello`.
  - **dwmredir (1.2):** `Protocol_12_Flip3DPolicy`, on a real window: the property read at creation and when told,
    ahead of win32k's attribute, nothing told when the policy seen does not change, and 10240's `+8` not taken.
  - **1.6:** dwmapi `Platform_Windows10_CallerColorization`, udwm `CWindowList_SetColorizationWindows10`, dwm
    `Translate10240_SetColorization` and `Translate19041Tests.cpp`'s request table.
  - **Superbuild:** `protocol_header`.
- **10240 VM (2026-11-13):** the takeover run `proto1` (`shared/takeover10/proto1/`).
  - **Our DWM:** `dwmapiprobe64` with our dwmapi beside it connected at 1.0. `dwm.log` shows 32 of its messages
    `-> OpenDWM 1.0`, none translated. Every port export the probe reached under its right ordinal succeeded: frame
    extension, blur behind (with a region in the view), thumbnails, `DwmFlush`, MMCSS, timing info, colorization,
    composition capability and DX redirection.
  - **Clients without a hello, same session:** 10240's own dwmapi (32-bit PowerShell) and the 107,520-byte dwmapi in
    `System32` (64-bit) both still succeeded, through the translator.
  - **Windows' own protocol-less DWM:** after the revert, the same probe found the session's DWM (our 11-08 build, which
    does not answer) to be no DWM. All 46 of its port calls returned `DWM_E_COMPOSITIONDISABLED`, in about a second for
    the whole probe.
  - The probe binds every export by Windows 7's ordinal. In the portable table, Windows 7's *named* exports have other
    ordinals (#116, #149 and #150 are retired aliases or 10240 stubs there), so the probe's lines for those exports do
    not reach them.
  - Not checked: Windows 7.
- **10240 VM (2026-12-12, 1.5, build 2026.24):** a probe called #143, #144, #160 and #161 through our dwmapi and through
  Windows' own (`System32\dwmapi.dll.orig`, app-local), under our DWM: both gave `S_OK` for #143 and for #144 (the gutter and
  another target), and `E_INVALIDARG` for #144 without a bitmap and for #160/#161 outside the shell's process. The DWM
  kept running.
