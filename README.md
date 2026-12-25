# OpenDWM

An open-source compositor for Windows, built on the internals of the Windows 7 Desktop Window Manager. Found at https://github.com/OpenDWM/opendwm

## Disclaimer

This project has been made almost entirely by Claude Opus and Gemini Neon, with essentially zero human involvement in the code produced, whether in writing or verification. As such, there may be inaccuracies in the documentation produced, as well as odd coding habits in the code generated. It is recommended that this code be tested and modified by LLMs rather than humans for larger modifications.

OpenDWM is currently in an alpha state and is provided with zero warranty, merely as a public alpha test. Things may be broken, and features may be excluded.

## Overview

OpenDWM is an open-source compositor for Windows, built on the internals of the Windows 7 Desktop Window Manager. `rdsdwmdr` is sourced from Windows 10 1507 and is what makes composition over RDP possible including on Windows 7, which is something its stock DWM doesn't support for Windows versions after 7.

This software currently only runs on Windows 7, Windows 10 1507, and Windows 10 2004-22H2 for the time being. Support for all versions between these, as well as for Windows 11, is planned. Currently, running OpenDWM on any version other than the aforementioned ones will most likely result in a black screen.

The visuals and metrics are based on Windows 7, as the initial goal of the project, which has been achieved, is to bring a 1-to-1 reconstruction of Windows 7's look to Windows 10. The only way to change the metrics currently is to modify the code. In the future, similarly to [Aero Window Manager](https://github.com/Dulappy/aero-window-manager), a whole suite of options will be available. The way this will be handled for maximum customizability is yet to be decided.

An x86 build is not yet available, however it is planned for the near future in order for both `system32`'s and `SysWOW64`'s `dwmapi.dll` to be replaceable, as well as OpenDWM to be able to run on x86 systems, of course.

## How to run

Everything required to run OpenDWM is provided in the released files, including the modified .msstyles file for your ease of use. In steps for **Windows 10**:

1) Download the files to `C:\OpenDWM\` or any other path of your choice.
2) Run a Command Prompt as Administrator in your directory of choice, and execute `dwmswitch opendwm`. Your screen should flash black for around a second, and should come back to a Windows 7 frame.
3) If you'd like to run a full OpenDWM stack (recommended for proper Flip3D support in Windows Explorer, especially with Explorer7, as well as future additional features), you must rename dwmapi.dll in `system32` and put OpenDWM's dwmapi.dll in its place, without removing the one in OpenDWM's installation directory. 32-bit applications will still use Windows' stock dwmapi, since OpenDWM does not yet build for x86. You will need to log out and log back in for this change to take effect. **NOTE:** This may trigger the anti-cheat system in certain games.
4) Additionally and optionally, if you want to guarantee that OpenDWM will display all its (admittedly extremely rare) dialogs correctly, you want to copy the .mui files for your own language into OpenDWM's root.

Alternatively, you can replace all DWM files in `system32` with OpenDWM's, however this is **NOT RECOMMENDED** on versions of Windows where DWM is always running, since even a Windows Update could potentially brick your system.

On Windows 7, simply disable DWM using `net stop uxsms`, replace the files in `system32`, and run `net stop uxsms` to re-enable DWM. A faulty DWM won't brick your system on Windows 7. This can be automated using `tools/win10/win7stack.cmd`.

### Notes

- It is recommended that you use a separate `.msstyles` file for OpenDWM (generated using `/tools/win10/port_msstyles.py`, since on Windows 8+ an AMAP is needed to load a theme), which is provided alongside the binaries, instead of modifying the system theme directly. By modifying the system theme, you guarantee that Windows 10's stock DWM would no longer run without a full theme change. Do this at your own risk (`/tools/win10/merge_msstyles.py` will create such theme).
- To switch back, simply repeat the installation steps, but run `dwmswitch system32` instead. If you've replaced `dwmapi.dll`, you will also need to restore that.
- If somehow OpenDWM has rendered your system unusable, there's a simple way to regain access since OpenDWM relies on IFEO for the installation process, and the only thing redirecting windows to OpenDWM is a single registry key. Safe mode won't work, only recovery mode (WinPE) will. In steps:
  1) In a Command Prompt, under WinPE, run `reg load HKLM\fuck D:\Windows\System32\config\SOFTWARE`. If that doesn't work, check what drive letter your main Windows installation is mounted as and modify the command accordingly.
  2) Run `reg delete "HKLM\fuck\Microsoft\Windows NT\CurrentVersion\Image File Execution Options\dwm.exe" /f` in the same Command Prompt.
  3) Reboot into Windows.
- Later versions of Windows 10 often reset a few colorization options back to their defaults. Use the Windhawk mod found in `/tools/wh/prevent-colorization-balance-reset.wh.cpp` to counteract this.
- Currently, it seems that OpenDWM does not work with games that require Vanguard (e.g. League of Legends). Fortnite, which uses Easy Anti-Cheat, seems to work when using the stock `dwmapi.dll`.

## Status

- **Windows 7 x64:** complete. Remote sessions are composed too.
- **Windows 10 x64, builds 10240 (1507) and 19041-19045 (2004 to 22H2):** the stack runs as the session's DWM, tested in
  VMs only (10240 and LTSC 2021, build 19044). It draws Windows 7's frames, glass and animations from the Windows 7
  theme, and works with:
  - GDI, USER and DirectX windows, flip-model swap chains included;
  - DirectComposition: Start, Settings, Action Center, Task View, the sign-in and lock screens, UWP and Win32
    applications;
  - Flip3D, Aero Peek, thumbnails, virtual desktops, the magnifier and ghost windows;
  - accent policies (acrylic is drawn as Windows 7's glass), Desktop Duplication, Remote Desktop, and monitors of
    different scale.
- **Other builds:** not supported. The kernel's messages are only understood on the builds above.
- **What is missing**, chiefly:
  - 16 of 10240's `dwmapi` exports, which fail at once instead of blocking
    ([`docs/dwmapi-stubs-plan.md`](docs/dwmapi-stubs-plan.md));
  - on 19041-19045, screen capture through `Windows.Graphics.Capture` and 3D composition scenes;
  - a 32-bit `dwmapi.dll`: 32-bit applications reach our DWM through Windows' own.

[`docs/open.md`](docs/open.md) lists every known bug, gap and untested case.

## The stack

```
            applications ── dwmapi.dll ──┐ (LPC port)                                   win32k.sys
                                         ▼                                                 │ (redirection messages)
 dwm.exe ── process host, session port, composition policy                                 │
   ├── uDWM.dll     ── window manager: frames, glass, thumbnails, Flip3D, Peek, Snap       │
   ├── dwmredir.dll ── redirection: shadows win32k's windows and sprites as MIL resources ◄┘
   └── dwmcore.dll  ── composition engine: MIL resource graph, render passes, Direct3D
         └── rdsdwmdr.dll ── the output of a Remote Desktop session
```

| Folder | Binary | Original version | Role |
|---|---|---|---|
| [`dwm/`](dwm/README.md) | `dwm.exe` | 6.1.7600.16385 (RTM) | The supervisor process. Decides whether the desktop should be composed, loads and unloads the three DLLs below it, runs the per-session LPC port, shows the "composition is off" UI, and hosts ghost windows for hung applications. |
| [`udwm/`](udwm/README.md) | `uDWM.dll` | 7600 (RTM) | The user-mode window manager. Builds the visual tree that dwmcore renders: window frames and glass, thumbnails, Flip3D, Aero Peek, the Snap transition, and the magnifier. |
| [`dwmredir/`](dwmredir/README.md) | `dwmredir.dll` | 6.1.7601.17514 (SP1) | The redirection layer. Turns win32k's stream of window, sprite, and surface messages into dwmcore window nodes and bitmaps, paces DX clients, and handles Alt+PrintScreen. |
| [`dwmcore/`](dwmcore/README.md) | `dwmcore.dll` | 6.1.7601.18917 (SP1) | The composition engine (MIL). Runs the channel and command protocol, the resource graph, the render pass, geometry and tessellation, imaging, and the Direct3D 9/10 device layer. It is the largest module. |
| [`dwmapi/`](dwmapi/README.md) | `dwmapi.dll` | 6.1.7601.18917 (SP1) | The client library: the public `Dwm*` API, the private ordinals that Windows itself uses, and the connection to the DWM's session port. |
| [`rdsdwmdr/`](rdsdwmdr/README.md) | `rdsdwmdr.dll` | 10.0.10240.21161 (Windows 10) | The Remote Desktop output: copies the composed desktop into a remote session's display, framed by the remote display driver's escapes where the build has them. Windows 7's DWM has no such module; this one is re-implemented from Windows 10 10240's and serves Windows 7 too ([`docs/rdp-plan.md`](docs/rdp-plan.md)). |

You can find `version.ini` in `/shared/`. `./config` is for VM configs. The rest of the folders are pretty self-explanatory. You'll need to place a few extra non-redistributable files in some folders to build. That is explained in the section below.

## How to build

Requirements:
- Windows
- Visual Studio 2022 with the x64 C++ toolset and a Windows 10/11 SDK
- CMake 3.20 or newer
- Python 3
- `msvcrt.lib` in `/shared/`, found in the [Windows Driver Kit](https://www.microsoft.com/en-us/download/details.aspx?id=11800), present at `<installation path>\7600.16385.1\lib\Crt\amd64\msvcrt.lib` after installation.
- Windows 7's original `aero.msstyles` in `/themes/`, alongside the language files of your choice.

### Everything at once (from this folder)

```
cmake --preset vs2022-x64          # configures into build/
cmake --build --preset release     # builds all six projects (debug: --preset debug)
ctest --preset release             # runs every project's test suite (only for testing)
```
For debugging a takeover (`vm_takeover.ps1 -Debug`), `build-dbg/` holds the same Release stack with PDBs:

```
cmake -S . -B build-dbg -G "Visual Studio 17 2022" -A x64 -C tools/win10/debuginfo.cmake
cmake --build build-dbg --config Release
```
The top-level `CMakeLists.txt` is a superbuild. It configures each project as an `ExternalProject` in its own
directory, `build/<project>/`, with no dependencies between them (add `--parallel` to build them concurrently). The
modules link to each other only through import libraries generated from their own `src/import/*.def` files, so the
build order does not matter. When the build finishes, the six binaries are copied together into `build/bin/<Config>/`,
ready to copy to a VM, with `theme/aero.msstyles` next to them (the Windows 7 theme, ported for Windows 10's loader by
`tools/win10/port_msstyles.py`).

All six binaries carry one version, `<yyyy>.<build>.0.0 (odwm_<stage>.<yyyymmdd>-<hhmm>)`, for example
`2026.5.0.0 (odwm_alpha.20261208-1830)`. Every superbuild raises the build number by one, before any project builds,
and stamps the local time. The year is the stamp's. The build number, the stage (`alpha`, `beta`, `rel`), the stamp and
the other shared values of the version block (CompanyName, LegalCopyright, ProductName) are in `shared/version.ini`, read
by `tools/version.py`. A project built on its own takes the version as it is, and without `shared/version.ini` these
values are empty. Each binary keeps its original's FileDescription. The `version_block` test checks the six staged
binaries against `shared/version.ini`.

### One project at a time

Each project is still a standalone CMake project, and the superbuild changes nothing inside it:

```
cd dwmcore
cmake --preset vs2022-x64          # configures into dwmcore/build/
cmake --build --preset release
ctest --test-dir build -C Release
```

Options for the configure step:

| Option | Default | Effect |
|---|---|---|
| `DWM7_BUILD_TESTS` | `ON` | Forwarded to each project as `<PROJECT>_BUILD_TESTS`. |
| `DWM7_WDK_LIB_DIR` | `shared/` | Location of the WDK 7.1 `msvcrt.lib`, forwarded as `<PROJECT>_WDK_LIB_DIR`. |
| `DWM7_SHARED_DLL_DIR` | `shared/dll/` | Location of the original binaries, forwarded as `<PROJECT>_SHARED_DLL_DIR`. |
| `DWM7_EXTRA_CMAKE_ARGS` | empty | A list of extra `-D` arguments, forwarded to every project. `tools/win10/debuginfo.cmake` sets it for `build-dbg/` (below). |

## How each module is verified (this section is mainly useful for LLMs)

The projects share one approach. Their READMEs and `docs/plan.md` give the details.

- **Static checks.** `static_assert`s pin every structure layout. `tools/extract_rsrc.py check` compares the
  resources with the original's (all but the version block, which is OpenDWM's), and dwmapi's export table, which
  applications import, is checked against Windows 7's, 10240's and 19041's. `tools/check_coverage.py` lists any
  function of the original that no `/src` comment names.
- **Host tests.** Behaviour tests with their own expectations, on fakes of the OS, on any modern x64 Windows. Where
  what a function computes is what users or applications get (rendering math, colours, dialog and balloon content,
  dwmapi's local results, the composition policy), a test maps the *original* binary into the test process and
  compares the values. Our internal calls and state are not compared with the original's.
- **On Windows 7.** Scripted sessions on a Windows 7 x64 VM, with the genuine stack and ours installed in turn,
  compared by ETW traces and screenshots (`tools/vmprobe/` in each project).
- **For Windows 10.** `tools/win10/audit_imports.py` resolves every import and runtime binding of the binaries against
  the system DLLs of each build it is for (`docs/imports.md`). Recorded 10240 and 19041 session tapes are translated
  and their grammar checked offline. Hosted and takeover runs in the VMs produce screenshots and logs, and probe
  applications (`dcompsuite`, `wucsuite`, `dpiprobe` and others) are compared with Windows' own DWM.

What these tests pin is Windows 7's user-facing behaviour, odd cases included, because that is what users see. The code
departs from it to fix a bug in the original or to drop Windows 7-only behaviour the project does not need. Each
departure is commented with what the original did and why (`// BUG FIX` for fixes), and pinned by a test.

When a deliberate change makes a test inapplicable, the test is narrowed or removed; it is not a reason to keep an
internal design.

## Command line

`dwm.exe` accepts two switches beyond the original's. Without them it behaves as the
original does.

| Switch | Effect |
|---|---|
| `--probe [report]` | Checks that the stack can start on this OS, then exits: it loads `dwmcore.dll`, `dwmredir.dll` and `uDWM.dll` from its own folder, binds the platform layer, and opens the `DWMWindow` theme class. It writes a UTF-16 report, by default `dwmprobe.txt` next to `dwm.exe`. The exit code is 0 when everything this OS needs is present. It registers nothing and creates no windows. |
| `--hosted` | Hosted mode: the stack composes into a top-level window over the genuine DWM, instead of becoming the session's compositor. For development on Windows 10. |

## Logs

The originals write no logs; they report through ETW and the event log, as ours still do. The stack adds
plain-text logs on Windows 10 only. Each process appends to its file and never truncates it.

| Mode | Files | When |
|---|---|---|
| Takeover | `<LogDir>\dwm.log`, `<LogDir>\udwm.log`, `<LogDir>\dwmcore.log` | Only when `HKLM\SOFTWARE\OpenDWM\LogDir` is set and the `DWM-n` account can write to it. `dwm.log` has dwm.exe's startup, session-port and exit events and its failed checks. `udwm.log` has every failed check, with its line and caller. `dwmcore.log` has the GDI-content adapter's state and counts, and the first 3,000 failed checks. |
| Hosted | `C:\opendwm\hosted.log`, `C:\opendwm\udwm.log` | Always in hosted mode. The paths are fixed. |

## Registry

### Values OpenDWM adds

These are the only registry values that are new in OpenDWM. **No binary creates or writes them.** You set them
yourself, or `vm_takeover.ps1` sets `LogDir`.

**The theme, for each user:** `HKCU\Software\Microsoft\Windows\DWM`, then the same key under `HKLM` for users without
the value, and for the sign-in screen. The DWM reads them when it starts, when a user signs in or out, and when the
system announces a theme change (`WM_THEMECHANGED`). It does not watch the key: after changing a value, sign out and in
or restart the DWM.

| Value | Type | Read by | Meaning |
|---|---|---|---|
| `ThemeBackend` | `REG_DWORD` | `dwm.exe`, `uDWM.dll` | Where the DWM's theme (the `DWMWindow` class: frames, buttons, glass) comes from. `1`: the system theme, through `OpenThemeData` like the original. Any other value, or no value: a `.msstyles` file, loaded through uxtheme's private loader. Only builds whose uxtheme the audit has checked read this value: 10240 and 19041-19045. Every other build, Windows 7 included, always uses the system theme. On Windows 10 the system theme is Windows 10's, so the file is the default. |
| `ThemeFile` | `REG_SZ` | `dwm.exe`, `uDWM.dll` | The `.msstyles` that the file backend loads. If the value is missing or empty, the file is `<folder of dwm.exe>\theme\aero.msstyles`, which the superbuild stages. On Windows 10 the file must have been through `tools/win10/port_msstyles.py`, which adds the `AMAP`/`BCMAP` resources that Windows 10's theme loader requires (uxtheme itself is never patched). The `DWM-n` account must also be able to read it, which it usually cannot in a user's profile: if the file does not load, composition stays off for that user. The theme reloads only if the backend, this path, or the file's size or write time differs from the loaded one. |

**Logs and diagnostics:** `HKLM\SOFTWARE\OpenDWM`. A value is read once per process, so a change takes effect when the
DWM restarts, unless its row says otherwise.

| Value | Type | Read by | Meaning |
|---|---|---|---|
| `LogDir` | `REG_SZ` | `dwm.exe`, `uDWM.dll`, `dwmcore.dll` (Windows 10 only) | The directory where the takeover logs go (see [Logs](#logs)). If the value is missing, nothing is logged. The directory must already exist. |
| `DumpDComp` | `REG_DWORD` | `dwmcore.dll` (Windows 10 only) | A diagnostic: each time the value changes, the DirectComposition trees are written to `dwmcore.log`. Read about once a second; needs `LogDir`. |
| `TraceDComp` | `REG_DWORD` | `dwmcore.dll` (Windows 10 only) | A diagnostic: when it changes to *n*, the next *n* DirectComposition transform, binding and manipulation commands are logged. Read about once a second; needs `LogDir`. |
| `TraceDCompAtStart` | `REG_DWORD` | `dwmcore.dll` (Windows 10 only) | The same for the first *n* commands after the DWM's start. |

To set them by hand (the last one in an elevated prompt):

```
reg add HKCU\Software\Microsoft\Windows\DWM /v ThemeFile /t REG_SZ /d C:\opendwm\theme\aero.msstyles /f
reg add HKCU\Software\Microsoft\Windows\DWM /v ThemeBackend /t REG_DWORD /d 2 /f
reg add HKLM\SOFTWARE\OpenDWM /v LogDir /t REG_SZ /d C:\opendwm\logs /f
```

To remove them, delete the two theme values (the rest of that key is Windows' own) and the key `HKLM\SOFTWARE\OpenDWM`.

### Values the takeover script sets (Windows 10 VMs)

`vm_takeover.ps1` sets these values in the guest and undoes the first two rows itself; `dwmswitch` sets and removes
the first row's too. To see what is set, use
`reg query`. If a run was interrupted, delete the values by hand **in the order shown**.

| Key | Value | Why | Removed |
|---|---|---|---|
| `HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion\Image File Execution Options\dwm.exe` | `UseFilter` (`REG_DWORD`) = `1`; subkey `OpenDWM`: `FilterFullPath` (`REG_SZ`) = `C:\Windows\System32\dwm.exe`, `Debugger` (`REG_SZ`) = `C:\opendwm\dwm.exe` (with `-Debug`, a `cdb` command line) | Makes Windows start our `dwm.exe` whenever dwminit starts System32's. Our DWM watches the key and exits when no `Debugger` value there names it. `tools/win10/tape10/tape10_session.ps1` sets a plain `Debugger` = `C:\opendwm\tape10\dwmlaunch.exe` instead, to record the genuine DWM's traffic. | First, always: `reg delete "HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion\Image File Execution Options\dwm.exe\OpenDWM" /f`, then the same key without `\OpenDWM`, `/v UseFilter /f`. Our DWM then ends itself; if it does not, `taskkill /f /im dwm.exe`. |
| `HKLM\Software\Microsoft\Windows\DWM` | `DisableSessionTermination` (`REG_DWORD`) = `1` | A Windows 10 setting that dwminit reads, not one of ours. Without it, 7 DWM crashes within 60 s end the session or fall back to the basic display driver. | Second, and only once the genuine `C:\Windows\System32\dwm.exe` runs again: `reg delete HKLM\Software\Microsoft\Windows\DWM /v DisableSessionTermination /f`. Deleting it while dwminit is still counting our exits once left the VM with no DWM at all. `-KeepSettings` keeps it. |
| `HKLM\SOFTWARE\OpenDWM` | `LogDir` (`REG_SZ`) = `C:\opendwm\logs` | Turns on the takeover logs. | Never. It is harmless while the genuine DWM runs, because only our binaries read it. |

### Windows 7 values the stack still reads and writes

Everything else is the originals' own registry use, kept as on Windows 7: the same keys, values, defaults and order of
`HKCU` and `HKLM` lookups. The last table is the exception: it comes from Windows 10's `rdsdwmdr.dll`. Every value is a
`REG_DWORD`; for an on/off value, `1` is on and `0` is off.

**Preferences:** `Software\Microsoft\Windows\DWM`, in `HKCU`, then in `HKLM` for users without the value.

| Value | Module | Meaning |
|---|---|---|
| `Composition` | dwm.exe | Whether the desktop is composed at all. On by default. |
| `UseDPIScaling` | dwm.exe | Whether window frames follow the system's DPI setting. On by default. |
| `AnimationsShiftKey` | dwm.exe, uDWM | When on, holding Shift plays animations 20 times slower. Off by default. |
| `DisableDynamicShutdownUI` | dwm.exe | When on, Windows 7 no longer offers to change the color scheme when composition is slow. No effect on Windows 10, where that offer is never made. |
| `DisableLockingMemory` | dwm.exe | When on, the window bitmaps in system memory are not locked there, so Windows may page them out. Off by default. |
| `SuppressDisableCompositionUI` | dwm.exe | When on, hides the notice that composition was turned off, by a program for example. Its "don't show again" box sets it. |
| `LastDisqualifiedCompositionSignature` | dwm.exe | The total number of screen pixels when the user was last told that this PC cannot compose the desktop. The notice returns only when that number changes. |
| `LastDisqualifiedTransparencySignature` | dwm.exe | The same for the notice that this PC is too slow for transparent glass. |
| `EnableAeroPeek` | uDWM | Whether Aero Peek is available. On by default. |
| `ColorizationMaxPowerOpaqueBlend` | uDWM | Whether glass is opaque on battery with the "Power saver" plan. On by default. |
| `AlwaysHibernateThumbnails` | dwmredir | Windows 7 only: whether the DWM keeps composing when the PC hibernates, `1` always, `2` never. With `0` or no value, it does so only while it uses at most 100 MB of memory. |
| `CompositionPolicy` | dwmapi | Whether the PC's performance rating decides if the desktop is composed: `0` it does (the default), `1` never compose, `2` always compose. On Windows 10 our DWM always acts as if it were `2`. |

**The glass color:** the same key, in `HKCU` only. uDWM draws with these values; dwm.exe and dwmapi read them too.

| Value | Meaning |
|---|---|
| `ColorizationColor` | The glass color, as `0xAARRGGBB`. |
| `ColorizationColorBalance` | How strongly `ColorizationColor` tints the glass, in percent. |
| `ColorizationAfterglow` | A second color, which makes bright areas behind the glass glow, as `0xAARRGGBB`. |
| `ColorizationAfterglowBalance` | How strong that glow is, in percent. |
| `ColorizationBlurBalance` | How much of the blurred background shows through the glass, in percent. |
| `ColorizationGlassReflectionIntensity` | How strong the reflection streaks on the glass are. `50` is the normal strength, `0` removes them. |
| `ColorizationOpaqueBlend` | When on, glass is a solid color without transparency. |

**Policies:** `Software\Policies\Microsoft\Windows\DWM`, in `HKLM`, then in `HKCU`. All are off by default. dwm.exe and
uDWM read them.

| Value | Meaning |
|---|---|
| `DisallowComposition` | Turns composition off, whatever the user's `Composition` says. |
| `DisallowAnimations` | Turns window animations and Aero Peek off. |
| `DisallowFlip3D` | Turns Flip3D off. |
| `DisallowColorizationColorChanges` | Ignores the user's glass color and refuses changes to it. |
| `DefaultColorizationColorState` | Uses the policy's own glass color (the next row) when there is no user color to use. |
| `DefaultColorizationColorAlpha`, `...Red`, `...Green`, `...Blue` | That color, each part from 0 to 255. Alpha sets how strongly it tints the glass. |

**Frame rate:** `HKLM\Software\Microsoft\Windows\DWM\Schedule`, read by dwmcore. Its subkeys `MoveSize` and `Video`, where
they exist, are used instead while a window is moved, resized or animated, and while video plays.

| Value | Meaning |
|---|---|
| `FrameRateMin` | The lowest frame rate that composition may drop to when it cannot keep up, up to 200. The default is 24 (`MoveSize` 30, `Video` 60), and `0` means the screen's refresh rate. |

dwmcore has names for more values here (`SampleCount`, `BudgetPercent`, `FrameRateMax` and others) but, like the
original, never reads them.

**Graphics and debugging:** `Software\Microsoft\Avalon.Graphics`, in the hive given.

| Value | Hive | Module | Meaning |
|---|---|---|---|
| `DisableInstrumentationBreaking` | `HKLM` | all except rdsdwmdr | Breaks into the debugger on an unexpected error, but only if the value exists and is `0`. |
| `BreakOnUnexpectedErrors` | `HKLM` | dwm.exe, dwmcore | When on, breaks into the debugger on errors that the code reports as unexpected. |
| `EnableDebugControl` | `HKLM` | dwmcore | When on, publishes frame rate and other performance counters in shared memory named `DwmCore-<process id>`. |
| `Force10Level9` | `HKCU` | dwmcore | When on, limits Direct3D 10 to feature level 9.3. |
| `Force10OnWDDM1_0` | `HKCU` | dwmcore | When on, allows feature level 10 and up on WDDM 1.0 display drivers, which otherwise get 9.3. |
| `UseD3DDebugLayer` | `HKCU` | dwmcore | Read, but has no effect. |

**Text that dwmcore draws:** a subkey of `Avalon.Graphics` for each display, such as
`Software\Microsoft\Avalon.Graphics\DISPLAY1`.

| Value | Hive | Meaning |
|---|---|---|
| `PixelStructure` | `HKLM` | The order of the screen's subpixels: `0` none (no ClearType), `1` RGB, `2` BGR. The default follows the Windows font smoothing settings. |
| `GammaLevel` | `HKLM` | The gamma for text, times 1000, from 1000 to 2200. The default is 1900. |
| `ClearTypeLevel` | `HKCU` | How strong the ClearType effect is, in percent. The default is 100. |
| `TextContrastLevel` | `HKCU` | How much text strokes are thickened, from 0 to 6. The default is 1. |

**Written by Windows, only read here:** keys under `HKLM\Software\Microsoft\Windows NT\CurrentVersion`.

| Key | Value | Module | Meaning |
|---|---|---|---|
| `WinSAT` | `VideoMemoryBandwidth`, `VideoMemorySize` | dwmcore | The video memory's speed and size as the Windows performance rating measured them. dwm.exe uses them to judge whether the PC can compose, and with transparency. |
| `Windows` | `GDIProcessHandleQuota`, `USERProcessHandleQuota` | all except rdsdwmdr (the `USER` one: dwm.exe and dwmredir) | How many GDI and USER handles a process may have. Used only to recognize that a failure came from running out of them. |

**Remote Desktop:** `HKLM\SYSTEM\CurrentControlSet\Control\Terminal Server\WinStations`, read by rdsdwmdr.

| Value | Meaning |
|---|---|
| `DWMFRAMEINTERVAL` | The time between a remote session's frames, in milliseconds. The default is 31. |
| `DwmDirectRenderingFlags` | Debug flags: `1` outlines each area of the screen as it is updated. |

The binaries write only to `HKCU\Software\Microsoft\Windows\DWM`, as Windows 7's originals do, plus what
Windows 10's `dwmapi.dll` writes there:

- **dwm.exe:** `SuppressDisableCompositionUI` (the "don't show again" box), and `LastDisqualifiedCompositionSignature`
  and `LastDisqualifiedTransparencySignature`, which stop the same "composition was disabled" notice from repeating.
- **uDWM:** `ColorizationMaxPowerOpaqueBlend` and, on Windows 7 only, the seven `Colorization*` values when a
  colorization is applied (on Windows 10 the caller's `dwmapi.dll` saves them).
- **dwmapi:** `CompositionPolicy`. On Windows 10 also the caller's colorization, as Windows 10's own does:
  `DwmpSetColorizationParameters` writes `ColorizationColor`, `ColorizationColorBalance`, `ColorizationAfterglow`,
  `ColorizationAfterglowBalance`, `ColorizationBlurBalance`, `EnableWindowColorization` and
  `ColorizationGlassAttribute`, and `DwmpResetColorizationParameters` deletes the first six.

On Windows 10, `HKCU` in the DWM process is not the signed-in user's. Windows hands our DWM the user's two DWM keys
(`Software\Microsoft\Windows\DWM` and its policy key), and the per-user values are read from those. dwmcore's
`Avalon.Graphics` values are not under them, so the user's own do not reach our DWM.

## Layout of each project

```
<project>/
  CMakeLists.txt, CMakePresets.json   standalone build
  AGENTS.md                           conventions, tooling, and pitfalls of reading the original (imported by CLAUDE.md and GEMINI.md)
  src/                                the re-implementation: one .h/.cpp pair per class; src/import/*.def for import libs
    platform/                         the OS layer: the build, runtime bindings, Windows 10 adaptations; docs/win10-plan.md
  tests/                              host tests, including the differential harness around the original binary
  docs/                               <module>.md (architecture), Globals.md, plan.md, and one file per class
  tools/                              coverage, import, and resource checks; IDA helpers; Windows 7 VM probes
```

`rdsdwmdr/` has no `tools/`.

Addresses in source comments and docs are IDA addresses of the original module, at the image base each project's
README gives.
