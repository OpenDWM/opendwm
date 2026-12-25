# dwm

A re-implementation of `dwm.exe` from Windows 7 RTM (6.1.7600.16385, x64), the host process of the Desktop Window Manager. The goal is source with readable names and documented structures, built from the original's internals, that runs with opendwm's other modules (not Windows' own) and keeps Windows 7's look and user-facing behaviour. It is one of the six modules of [opendwm](../README.md): where faithfulness and clean code conflict, clean code wins.

`dwm.exe` is not the renderer. It is a supervisor: it decides whether the desktop should be composed, brings `dwmredir.dll`, `uDWM.dll` and `dwmcore.dll` up and down, runs the per-session LPC port that `dwmapi.dll` and win32k talk to, shows the UI that explains why composition is off, and hosts the ghost windows that stand in for hung applications.

All 403 functions of the original outside the CRT and import thunks are re-implemented (`tools/check_coverage.py`), with the original's resources (all but the version block, which is OpenDWM's).

One binary runs on Windows 7 and Windows 10 builds 10240 and 19041-19045. What later builds need is in `src/platform/`: runtime bindings, the translator that turns the build's kernel and `dwmapi` messages into Windows 7's (`Translate.cpp`, one `Messages<build>.inl` per build), the theme from a file, taking over from Windows' own `dwm.exe`, and the `--probe` and `--hosted` modes (`../README.md`, "Command line").

## Building

Needs Visual Studio 2022, CMake, Python 3, and the WDK 7.1.0 `msvcrt.lib` in `../shared` (or `DWM_WDK_LIB_DIR`). The tests and the resource step also need the original `dwm.exe` in `../shared/dll/dwm/`.

```
cmake --preset vs2022-x64
cmake --build --preset release     # build/src/Release/dwm.exe, build/tests/Release/dwm_tests.exe
ctest --test-dir build -C Release
```

The EXE links the system `msvcrt.dll`, like the original, so `/src` uses no C++ standard library and no C++ exceptions.

## Running

Our `dwm.exe` runs with our other modules only, so install the whole stack, in a VM: `../README.md`, "Running on Windows 7" and "Running on Windows 10". Outside a VM, `dwm_tests` and `dwm.exe --probe` are the tests.

On Windows 7, use `../tools/win10/win7stack.cmd`. Our `dwm.exe` uses the `dwm.exe.mui` already on the system, for any language. If it fails, Windows falls back to Basic: `uxsms` does not restart a `dwm.exe` that dies within 60 seconds, and `net start uxsms` after restoring the files recovers it.

## Testing

| Level | What it is |
|---|---|
| Static | `static_assert`s on layouts; `tools/extract_rsrc.py check` compares the resources with the original's, and `../tools/win10/audit_imports.py` checks every import on each build it is for |
| Host | `dwm_tests`: the classes over fakes of the OS that can make any call fail, with expectations of their own; the platform layer as each supported build |
| Differential | `tests/OrigDwm` maps the original `dwm.exe` into the test process, over the same fakes. Compared is what users and the OS see: the composition policy and the content of dialogs and balloons |
| Session tapes | Port traffic recorded from Windows' own DWM on 10240 and 19041 is translated and its grammar checked (`../tools/win10/tape10/`). Tapes are not committed; without them these tests do not exist |
| Real LPC | The port classes on real ports |
| VMs | Windows 7: scripted sessions with both EXEs, compared by ETW sequence (`tools/vmprobe/`). Windows 10: the takeover runs of `../tools/win10/` |

## Differences from the original

Intended differences are the fixes of `docs/dwm.md` section 10, each marked `// BUG FIX` in `/src` and pinned by a test. Other behaviour that users see is kept, including odd behaviour. `// PORT10:` marks what Windows 10 needs, and `// PROTOCOL:` what our `dwm.exe` and our `dwmapi.dll` say to each other (`../docs/protocol.md`).

## Documentation

- `docs/plan.md`: the layers, what each one proved, and what it did not.
- `docs/dwm.md`: the architecture, the process lifetime, the threads, the port's messages, the state machine, the eligibility rules, the contracts with other modules, and the known bugs.
- `docs/<Class>.md`: one file per class, with layouts and every method's address. `docs/Globals.md` has the free functions.
- `AGENTS.md`: conventions and tooling (imported by `CLAUDE.md` and `GEMINI.md`).

Addresses in `/src` comments and in the docs are IDA addresses of the original, at image base `0x100000000`.
