# The Flip3D policy on Windows 10 build 10240 ("fix 4")

What was found on 2026-11-14 about the taskbar in Flip3D, and what a fix has to decide. Steps 1 and 3 of §6 were
implemented on 2026-12-09, on every build (§8); step 2 then settled itself on 10240, where explorer asks for a policy
of its own (§9). The findings log entries are in `win10-plan.md` §6 (2026-11-14, "Cause 4"; 2026-12-09); this file is
the long form.

Sources: the 10240 binaries in `shared/dll/win10_10240/`, the Windows 7 ones in `shared/dll/`, and the 10240 VM
running OpenDWM with the stock explorer. Guesses are marked `(guess)`.

## 1. The symptom

In Flip3D on 10240 the taskbar is either visible or hidden, depending on what happened before:

| Situation | Taskbar in Flip3D |
|---|---|
| The DWM restarted while explorer was running | Visible (seen on the VM, several restarts) |
| Explorer started after the DWM (a sign-in, an explorer restart) | Hidden (the user's report; not re-run after the other fixes) |

Neither is deliberate. The stack has no Flip3D policy for the taskbar on 10240 at all; in the first case it reads one
out of unrelated bytes.

## 2. Where Windows 7 keeps the policy

- A window's Flip3D policy is a kernel window attribute on Windows 7: `WCA_FLIP3D_POLICY`, number 8, set through
  `DwmSetWindowAttribute(DWMWA_FLIP3D_POLICY)`. Values: 0 default, 1 exclude below, 2 exclude above.
- win32k stores it in the window's composition info. Windows 7's is 12 bytes (`NtUserGetWindowCompositionInfo`
  win32k `0xFFFFF97FFF0ED65C`, `_GetWindowCompositionInfo` `0xFFFFF97FFF15F000`):

  | Offset | Field |
  |---|---|
  | `+0` | flags |
  | `+4` | NC rendering policy |
  | `+8` | Flip3D policy |

- dwmredir reads the 12 bytes when it learns of a window (`CMilWindowContext::NotifyCreateWindow`) and afterwards
  follows the attribute message (attribute 8, `SetFlip3DPolicy`). udwm asks `IDwmWindow::GetFlip3DPolicy`.
- udwm's Flip3D uses it in two places (`udwm/src/CFlip3D.cpp`): `QualifiesForView` takes only windows with the default
  policy into the stack, and `ShouldBeHidden` hides only windows with the default policy while the view is up. A
  window with any other policy is therefore left on screen and out of the stack.

## 3. What 10240 has instead

- **No Flip3D policy.** Windows 8 removed the attribute, with Flip3D: the dwmapi of 9200 and 9600
  (`shared/dll/win8_9200/`, `win8_9600/`) already has no number for `DWMWA_FLIP3D_POLICY` and moves every later one
  down by one, as 10240's does (`Messages10240.inl`, the attribute map). 10240's own dwmapi answers
  `DWMWA_FLIP3D_POLICY` with `E_INVALIDARG` (`DwmSetWindowAttribute` `0x1800017D0` has no case 8). Since fix 1 ours
  did the same on 10240; since 2026-12-09 it keeps the policy itself, on every build (§8).
- **The composition info is 40 bytes**, and `+8` is now the accent policy. `SetWindowCompositionAccentPolicy`
  (win32kfull `0x1C00EF258`) compares and stores the caller's 16-byte `ACCENT_POLICY` at `+8` of the info, then sends
  attribute 19 to the DWM. `_GetWindowCompositionInfo` (`0x1C00633E4`) clears `+8..+0x27` for a window that has none.

  | Offset | Field | The taskbar on the VM |
  |---|---|---|
  | `+0` | flags (13 bits; `0x001`–`0x200` as on Windows 7) | `0x50110` |
  | `+4` | NC rendering policy | 0 |
  | `+8` | accent state | 2 |
  | `+0xC` | accent flags | `0x13` |
  | `+0x10` | accent gradient colour | `0xD9000000` |
  | `+0x14` | accent animation id | 0 |

  Every other window listed on the VM (Task Manager, Process Explorer, Progman, a WinForms window) had zeros from
  `+8` on.
- **The accent state** selects the background the DWM draws behind the window. 10240's udwm
  (`CAccent::UpdateAccentPolicy` `0x180036BAC`) treats 2 and 3 together and builds a blur-behind for 3 and a colour
  fill otherwise; the other states were not traced. The usual names (1 gradient, 2 transparent gradient, 3 blur
  behind) are from memory, not from the 10240 binaries.

## 4. Why the taskbar's state depends on the order

- `Os::GetWindowCompositionInfoWin7` (`dwmredir/src/platform/Os.cpp`) hands 10240 a 40-byte buffer and copies back the
  first 12 bytes. So `WINDOW_COMPOSITION_INFO::flip3dPolicy` receives the accent state.
- **DWM restart with explorer running:** the taskbar already has its accent policy when dwmredir creates the window's
  context, so the policy reads 2, "exclude above". Flip3D leaves the taskbar on screen.
- **Explorer started after the DWM:** the context is created before explorer sets the accent, so the policy reads 0.
  The accent then arrives as attribute 19, which the translator drops (the map ends at 17), and nothing writes the
  field again. Flip3D hides the taskbar with every other window. `(guess)` for the exact order of explorer's calls;
  the result is the user's observation.
- Accent state 3 would read as policy 3, which is not a Flip3D policy. Flip3D would still treat the window as
  "not default" (left on screen, not in the stack).
- No window can end up with a wrong policy through an attribute message: 10240's 8 (extended frame bounds) maps to
  Windows 7's 9, which dwmredir has no setter for.

## 5. What is not known

- Whether Windows 7's explorer sets a Flip3D policy on its taskbar, and which. Windows 7's `explorer.exe` is not in
  `shared/dll/`. 10240's sets "exclude below" in `CTray::_OnCreate` (§9); Windows 7's goes through our dwmapi too,
  so our stack shows whatever it asks for either way.
- Whether any 10240 window other than the shell's has an accent policy at DWM start in practice. Any that does is
  left out of Flip3D today.
- What 10240's own DWM does with these windows is moot: it has no Flip3D.

## 6. What a fix has to decide

1. **Stop the misread** (not a decision): on later builds dwmredir must not take `+8` as a Flip3D policy. The field
   starts at the default for every window. **Done 2026-12-09** (§8).
2. **Who gives the taskbar a policy.** After step 1 the taskbar is hidden in Flip3D on 10240, unless explorer asks for
   a policy through our dwmapi (§8). Options were:
   - The platform layer gives the shell's tray window "exclude above" (dwmredir or udwm, keyed by build; the tray is
     known by class, or as the window explorer names in its Peek and show-desktop calls).
   - Leave it hidden.

   **Settled on 10240 by explorer itself (2026-12-09, §9):** started with our dwmapi, 10240's explorer gives its
   taskbars "exclude below", and Flip3D shows them under the view. Before §8 the call failed (`E_INVALIDARG`), which
   is why "its explorer sets none" (`win10-plan.md` §6, 2026-11-14) seemed true. Nothing needs adding.
3. **Whether applications can set a policy on 10240.** The kernel has nowhere to keep it. A route of our own would be
   a session-port message from our dwmapi to our DWM, which is a protocol change (`docs/protocol.md`), and the policy
   would be lost at a DWM restart unless dwmapi or the DWM re-sends it. Without that, `DWMWA_FLIP3D_POLICY` stays
   `E_INVALIDARG` on 10240, as from Windows' own dwmapi. **Done 2026-12-09**, without a re-send: the policy lives on
   the window, where every DWM start finds it (§8).
4. **The accent policy itself** is separate: drawing it would be a new feature in udwm (Windows 7's has no such
   visual), fed by attribute 19 and, after a restart, by the same `+8..+0x17` bytes. Step 1 does not depend on it.
   Planned in `docs/accent-plan.md`.

## 7. Where the code is

| What | Where |
|---|---|
| The copy of the shared 8 bytes | `dwmredir/src/platform/Os.cpp`, `Os::GetWindowCompositionInfoWin7` |
| The fields and their reader | `dwmredir/src/CMilWindowContext.h` (`WINDOW_COMPOSITION_INFO::flip3dPolicy`, win32k's; `m_flip3dPolicyProperty`, the property's), `CMilWindowContext::NotifyCreateWindow`, `GetFlip3DWindowPolicy`, `SetFlip3DPolicy`, `RefreshFlip3DPolicyProperty` |
| The datagram | `dwmredir/src/RedirectionCommands.h`, `Exports.cpp` (`DwmProcessAsyncMessage`), `CMilWindowManager::Flip3DPolicyChange` |
| The attribute map (19, the accent policy, to OpenDWM's `0x50`: `docs/accent-plan.md`) | `dwm/src/platform/Messages10240.inl`, `c_rgAttributes10240` |
| Flip3D's use of the policy | `udwm/src/CFlip3D.cpp`, `QualifiesForView`, `ShouldBeHidden` |
| dwmapi's set of `DWMWA_FLIP3D_POLICY` | `dwmapi/src/LocalApi.cpp` (`SetFlip3DPolicy`), `Messages.h` (the id, the payload, the atom) |
| dwmapi's get of `DWMWA_FLIP3D_POLICY` | win32k's on Windows 7 (`DWMWA_To_WCS`); `dwmapi/src/platform/Attributes10240.inl` has no row for 8 |

## 8. The implementation (2026-12-09)

Steps 1 and 3 of §6, as one path on every build: the same code runs on Windows 7 and on 10240, and nothing in it asks
which build it is. Protocol 1.2 (`docs/protocol.md` §5).

**dwmapi** (`DwmSetWindowAttribute`, `LocalApi.cpp`). `DWMWA_FLIP3D_POLICY` never reaches win32k:

1. A null buffer or fewer than 4 bytes: `E_INVALIDARG`, as before.
2. A window that is not top-level, or no window: `HRESULT_FROM_WIN32(ERROR_INVALID_HANDLE)`, Windows 7's result (its
   win32k's `NtUserSetWindowCompositionAttribute` `0xFFFFF97FFF0EDB40` answers `STATUS_INVALID_HANDLE`).
3. The policy goes into a property of the window: integer atom `0x4F01`, the value as the property's data. The default
   (0) removes the property. Any value is taken, as by Windows 7's win32k, which checks none.
4. The datagram `0x4F00001A` `{id, hwnd}` tells the DWM, on a connection of 1.2 or later. Its result is ignored: the
   property is the state, so the call succeeds with no DWM running (as on Windows 7, where win32k stored the policy
   whether or not the desktop was composed) or with a DWM of 1.1.

The get is unchanged: win32k's on Windows 7, whose win32k answers it for no window (`E_INVALIDARG`), and
`E_INVALIDARG` before win32k on 10240, as from 10240's dwmapi.

**dwmredir.** A window has two sources, and `CMilWindowContext::GetFlip3DWindowPolicy` merges them: the property
(`m_flip3dPolicyProperty`, at `+0x184`, the original's padding) when it is not the default, else win32k's attribute
(`m_compositionInfo.flip3dPolicy`). win32k's comes from Windows' own dwmapi, so only from Windows 7's 32-bit
applications (`SysWOW64\dwmapi.dll` stays Windows'). The context reads the property in `NotifyCreateWindow`, so a
window keeps its policy across a DWM restart, and again in `RefreshFlip3DPolicyProperty` when the datagram names it
(`CMilWindowManager::Flip3DPolicyChange`). When the merged policy changes, the client hears
`Flip3DWindowPolicyChange`, as from win32k's attribute; udwm needed no change. A datagram for a window without a
context does nothing: its context reads the property when it is made.

user32's `GetPropW` reads through the kernel on both builds (Windows 7 user32 `0x78C38780`, 10240 `0x18001B070`:
`NtUserGetProp`, after a handle check that falls back to the kernel when the window's desktop heap is not mapped), so
the DWM reads any window's property, whatever its process or desktop.

On later builds, `Os::GetWindowCompositionInfoWin7` copies back only the flags and the NC rendering policy, and writes
the default Flip3D policy: 10240's `+8..+0x17` is the accent policy, which it gives the window's context apart
(`docs/accent-plan.md` §6 step 3, 2026-12-09). The datagram
carries no policy, so a sender can do nothing with it that `SetProp` would not already let it do.

**What still differs from Windows 7** (all from the code; none seen in practice):

- `SetPropW` refuses some windows of other processes with `ERROR_ACCESS_DENIED` (`0x80070005`; win32k `NtUserSetProp`,
  Windows 7 `0xFFFFF97FFF0E4A2C`, 10240 `0x1C0062600`), where Windows 7's attribute was set, or refused as
  `0x80070006`. Which processes `(guess)`: those UIPI keeps from a window of a higher integrity level, which Windows 7
  refused too, with the other code.
- dwmapi reads the policy's DWORD in the caller's process. An unreadable buffer faults there; Windows 7's win32k
  returned an error.
- The policy is a property anyone allowed to can see (`EnumProps`) and remove. A removal without our dwmapi is seen at
  the next datagram for the window or the next DWM start.
- On 10240, 32-bit applications load 10240's own `SysWOW64\dwmapi.dll`, which answers `E_INVALIDARG`: they get no
  policy.
- A DWM of 1.1 never reads the property (`docs/protocol.md` §5).

**Tests.** dwmapi `Protocol_12_Flip3DPolicy` (both builds: the property and the datagram's bytes on 1.2, the default
removing the property, a larger buffer, Windows 7's refusals with nothing written or sent, the property alone on 1.1
and with no DWM); `Diff_WindowAttributes` leaves out the set of 8 that passes the checks, the one case that no longer
goes to win32k. dwmredir `Protocol_12_Flip3DPolicy` (a real window: the property read at creation and when told,
ahead of win32k's attribute and back to it, nothing told when the merged policy stays, a wrong size, an unknown window,
10240's `+8` not taken). The tape replays of our build now run it as Windows 7 (`TapeReplay.cpp`, `RtlGetVersion`):
they had run it as the build of the PC they ran on, whose path had copied the 12 bytes and so matched the tapes by accident.

## 9. On the 10240 VM (2026-12-09)

Build 2026.8, all six modules, with our dwmapi in `System32`. The probe was a magenta WinForms window that sets the
policy through `System32`'s dwmapi; Flip3D was opened sticky and captured with GDI inside the guest.

- **Results, as on Windows 7:**
  - the get: `E_INVALIDARG`;
  - a null buffer or 3 bytes: `E_INVALIDARG`;
  - a child window: `0x80070006`, with no property written;
  - "exclude above": `S_OK`, property 2.
- **Live, through the datagram:** Flip3D draws the window flat in its place above the view; the taskbar (no policy
  yet) is hidden.
- **After a DWM restart:** the same, from the property alone.
- **Back to the default:** the window is a card in the stack again.
- **Flip3D needs two qualifying windows** (`CFlip3D::EnterViewEncrypted`, as Windows 7's). With only the probe window
  open and excluded, the view does not open at all: test with a second window.
- **Explorer:** restarted so it loads our dwmapi, it gives `Shell_TrayWnd` "exclude below" (property 1), kept across
  the next DWM restart. Flip3D then shows the taskbar under the view instead of hiding it.

**Where explorer sets it** (`shared/dll/win10_10240/explorer/explorer.exe`, 10.0.10240.21072, the guest's; `.i64` with
its public PDB). Of explorer's 27 calls of `DwmSetWindowAttribute`, two set `DWMWA_FLIP3D_POLICY`, both to 1
("exclude below"), once, when the window is made:

| Window | Function | Call |
|---|---|---|
| The taskbar, `Shell_TrayWnd` | `CTray::_OnCreate` (its `WM_CREATE`) | `0x14005DCE3` |
| Each other monitor's taskbar, `Shell_SecondaryTrayWnd` | `CSecondaryTray::_CreateSecondaryTray` | `0x140178089` |

Nothing sets it again later. So a taskbar made while explorer had another dwmapi (Windows' own, or ours before 1.2)
has no policy until explorer starts again. The other calls set `FORCE_ICONIC_REPRESENTATION` (7), `EXCLUDED_FROM_PEEK`
(12, the taskbars, the thumbnails, the Start and search hosts) and `CLOAK` (13, the immersive tray's show and hide).

On Windows 7 the code takes the same path, and the host tests run it as Windows 7. No check on a real Windows 7 is
recorded.
