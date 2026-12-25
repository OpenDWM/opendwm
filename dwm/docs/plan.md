# dwm.exe: re-implementation plan

**Status: every layer is done** (2026-11-01). `check_coverage.py` reports 0 missing, there are no stubs, and all 304
imports match. Later work is in the root plans (`../../docs/win10-plan.md` and the plans it names). The unabridged log is
in `../../../opendwm-backups/2026-12-23-plans/dwm/`.

Open items: `../../docs/open.md`.

## What this binary is

`dwm.exe` computes almost nothing. It decides **when** something happens, **in what order**, and **who is told**. It has
five concerns:

| Concern | Question it answers | Classes |
|---|---|---|
| Port | How does anyone reach this process? | `CPortBase`, `CPortClient`, `CPortMessage`, `CSessionPort` |
| Lifecycle | What is running, and how do we get to what should be? | `CRedirectionState`, `CRedirectionInfo` |
| Eligibility | Should the desktop be composed at all? | `CDwmAppHost` (`ProcessModeChange`, `Verify*`) |
| Explanation | What does the user see when the answer is no? | `CTaskDialog` and `CSystrayNotification` families |
| Ghosts | What stands in for a hung application? | `CGhostMgr`, `CGhostThread`, `CGhostProcess`, `CGhostWindow`, frost windows |

- **The port is the process's work queue.** The main thread posts state changes to the process's own port, so they run
  serially on the port thread. Ordering between threads is a property of LPC, so the tests use real LPC.
- **`dwm.exe` is its own client.** Ghost windows register thumbnails through dwmapi, which comes back through the same
  port into udwm. Ghosts therefore depend on the whole stack.

The states, the bring-up order and the message table are in `dwm.md` §4 and §5.

## Principles

- **The class doc is the source of truth** for a layout; fix it in the same change as the code.
- **Behaviour over structure:** a wrong offset fails a `static_assert`, but a wrong call order fails on a user's machine
  after a display mode change.
- **A sync port message always gets a reply,** or its sender blocks.
- **Traceability:** the original address above every function, and the original source line in error checks.
- **Known bugs** are listed in `dwm.md` §10 and fixed with `// BUG FIX (dwm.md §10.m)`.

## Testing

| Level | What it is |
|---|---|
| Static | `static_assert`s; `tools/pe.py` and the CTests compare the PE header, imports and resources with the original's |
| Host tests | `dwm_tests.exe`, the EXE's objects over fakes (`tests/Fakes`, `tests/FakeDwm.cpp`) that record every call into one ordered trace. Any call can be made to fail |
| Real LPC | The port classes run on real ports, on Windows 10 too |
| Differential | `tests/OrigDwm` maps the original `dwm.exe` at its preferred base and resolves its imports to the same fakes. Its statics are reached by address |
| ETW on the VM | `tools/vmprobe/dwmsession.sh`: a scripted session on the original and on ours, compared by event sequence |
| Windows 7 VM | The whole stack, installed with `../../tools/win10/win7stack.cmd` |

**Since 2026-12-09** the differential tests compare only what users and the OS see: the composition policy (eligibility,
registry settings, display modes, graphics assessment and capabilities, remoting, memory thresholds) and the content of
the dialogs and balloons. The comparisons of internals (runtime, port classes, lifecycle, ghosts, SQM) were removed: they
failed on every fix and never caught a regression.

**Seams:**

- Fake entry points are linked into the test executable. Classes above the layer under test are replaced by detours
  (`FakeDwm::Install*Detours`, removed by `FakeDwm::Real*`).
- `dwm_tests` links with `/OPT:NOICF`, or a detour of one function would hit another with the same code.
- `dwm.exe` does not load on a Windows 10 host: its user32 lacks `CheckDesktopByThreadId`.

## Layers

Each layer calls only into those below it.

### Layer 0: the map

What had to be known before the first line of source. It is now in `dwm.md`.

| Step | What |
|---|---|
| 1-3 | The binaries of the VM, their databases and exports, and `tools/` |
| 4 | `dwm.md` |
| 5 | The message table, traced from both ends (`tools/msgids.py`). `0x40000046` is routed but has no sender in these builds |
| 6 | The layouts that cross a module boundary |
| 7 | The resources. Nothing translatable is embedded: the EXE keeps the original's `RT_MUI`, so it uses the system's `dwm.exe.mui` in any language (`tools/vmprobe/muiprobe`) |
| 8 | The oracle: `dwmsession.sh` on the genuine stack, compared by `dwmsessiondiff.py`. Its noise is described in `dwm.md` §11 |

### Layers 1 to 8

| Layer | What | Outcome |
|---|---|---|
| 1 | Build skeleton | done. `src/DelayLoad.cpp` is the original's helper, which never raises an exception, so there is no `delayimp.lib` |
| 2 | Runtime: heap, instrumentation, ETW, handles, containers | done; bug §10.2 |
| 3 | The port | done, on real LPC; bug §10.3 |
| 4 | The lifecycle | done, with a failure injected at every position; bug §10.4 |
| 5 | The host, and the first Windows 7 run | done. The ETW sessions match the genuine stack's; 30 minutes without handle growth |
| 6 | Dialogs and balloons | done. The same windows and text on the VM; bugs §10.5, §10.6 |
| 7 | Ghosts | done. The same windows and look on the VM; no handle growth over 100 hangs. Terminating from the dialog and shutdown with ghosts alive are host-tested only |
| 8 | SQM, completion | done. Reboot, logoff and hibernate work on the VM |

## Findings worth keeping

- **Recovery:** uxsms stops restarting a `dwm.exe` that dies within 60 seconds, so a bad build leaves Basic, not a loop.
  Restore the file, then `net start uxsms`.
- The window style `0xA0000000` is `WS_POPUP | WS_MINIMIZE`, not `WS_DISABLED`.
- Ghost request 2 reads its message on both sides, so an async one crashes the original too. win32k only sends it sync.
- The compiler turns `operator new[]` and `delete[]` into the scalar forms even in an explicit call; `CWmiInstance.cpp`
  reaches them through `/alternatename`.
- An EXE loaded with `LoadLibrary` has no imports resolved.

## Remote sessions

Windows 7's own remoting, with composition on the client, was replaced: OpenDWM composes remote sessions on the server
(`../../docs/rdp-plan.md`, D7 and D8). `StartTransport` always starts the local transport, and `IsRemotingEnabled` no
longer requires the WPF channel.
