# udwm

A re-implementation of `uDWM.dll` from Windows 7 (build 7600, x64): the user-mode half of the
Desktop Window Manager. `dwm.exe` loads it at startup. It builds and maintains the composition visual tree that
`dwmcore.dll` renders: window frames and glass, thumbnails, Flip3D, Aero Peek, the Aero Snap transition and the
magnifier. It also tracks windows through the `IDwmWindow` notifications from `dwmredir.dll`.

The goal is source with readable names and documented structures, built from the original's internals, that runs
with opendwm's other modules (not Windows' own) and keeps Windows 7's look and user-facing behaviour. It is one of the
six modules of [opendwm](../README.md): where faithfulness and clean code conflict, clean code wins.

## Status

- Every function of the original is re-implemented (1,074 functions; the other 120 are CRT, compiler and import
  boilerplate). `tools/check_coverage.py` checks this.
- One binary runs on Windows 7 and Windows 10 builds 10240 and 19041-19045. What later builds need is in
  `src/platform/` and marked `PORT10:`: the theme from a file, the signed-in user's settings, window DPI, the shell's
  transitions and hit-testing.
- On Windows 7, thumbnails, minimize/restore animations, Flip3D, Aero Peek, Aero Snap and the magnifier were compared
  with the original in a VM, including a stress run.
- The bugs found in the original are fixed, each marked `BUG FIX` in the code. `docs/udwm.md` §16 lists them.
  All other behaviour users see, odd cases included, is kept.
- What is still untested or open is in `../docs/open.md`.

`docs/plan.md` has the layers and what each one covered.

## Layout

```
CMakeLists.txt, CMakePresets.json   build (CMake + MSVC)
src/            the re-implementation: one .h/.cpp pair per class, plus udwm.def (exports)
src/import/     .def files for import libraries of DLLs without SDK libs (dwmcore, dwmredir, private user32)
src/platform/   the OS layer: the build, runtime bindings, Windows 10 adaptations
tests/          host tests (udwm_tests.exe): the src objects with fake dwmcore, dwmredir and user32 exports
docs/           reverse-engineering documentation: one file per class, plus:
                  udwm.md      architecture (object model, MIL commands, threads, startup, bugs in the original)
                  Globals.md   free functions and global variables
                  plan.md      the re-implementation plan and its status
tools/          analysis scripts (IDA export, function and constant lookup, coverage check, VM probes)
```

Every re-implemented function has the original's address in a comment above it
(`// 0x7FF72FA2C50 CBaseObject::Release`), so it can be found in IDA and in the docs. Addresses use IDA's image
base for each module (udwm: `0x7FF72FA0000`).

## Building

### Requirements

- Windows, Visual Studio 2022 with the C++ x64 toolset and a Windows 10/11 SDK
- CMake 3.20 or newer
- `msvcrt.lib` from WDK 7.1.0 (`lib\Crt\amd64\msvcrt.lib`). The DLL links against the system `msvcrt.dll`, like
  the original, rather than the Visual C++ runtime. By default CMake looks for it in `../shared`; set
  `UDWM_WDK_LIB_DIR` to use another directory.

### Build

```
cmake --preset vs2022-x64              # configure into build/
cmake --build --preset release         # build/src/Release/uDWM.dll and build/tests/Release/udwm_tests.exe
```

`cmake --build --preset debug` builds the Debug configuration. Pass `-DUDWM_BUILD_TESTS=OFF` to the configure step
to build only the DLL.

The build generates `dwmcore.lib`, `dwmredir.lib` and `user32private.lib` from `src/import/*.def`. When udwm starts
using another function from those DLLs, add it to the matching `.def` file.

### Rules the build depends on

The DLL uses the system CRT, so the code has to stay within it:

- no C++ standard library (`std::`), no C++ exceptions (SEH `__try` only), no `new`/`delete`: allocate through
  `WPF::g_pProcessHeap`
- only CRT functions that Windows 7's `msvcrt.dll` exports
- every new source file listed in `src/CMakeLists.txt`

After a change, check the imports. The `udwm_audit` test resolves each one on every supported build; by hand:

```
dumpbin /imports build\src\Release\uDWM.dll
```

The list must contain only `msvcrt.dll`, `dwmcore.dll`, `dwmredir.dll` and system DLLs, never `vcruntime*`,
`api-ms-win-crt-*` or `ucrtbase.dll`. `dumpbin /exports` should show three exports by ordinal only, without names (101
`DwmClientStartup`, 102 `DwmClientNotifyRedirectionShutdown`, 103 `DwmClientShutdown`).

## Testing

### Host tests

```
build\tests\Release\udwm_tests.exe
ctest --test-dir build -C Release      # same tests through CTest
```

The tests link the same objects as the DLL (`udwm_core`) with fakes of the dwmcore, dwmredir and private user32
exports. The fake dwmcore records every command, so the tests check the bytes against the layouts in the docs. They
run on any recent Windows and don't need DWM. Tests of the platform layer run it as each supported build.

Set `UDWM_TEST_STARTUP=1` to also run the full desktop-manager startup and shutdown. It is opt-in because it
registers the Win+Tab hotkeys while it runs.

### In a VM

`uDWM.dll` runs with our other modules only, so install the whole stack: `../README.md`, "Running on Windows 7" and
"Running on Windows 10".

Use a VM, not a machine you depend on: a broken stack leaves the desktop without composition. On Windows 7 the probes in
`tools/vmprobe/` drive thumbnails, animations, Flip3D, Peek, Snap and the magnifier for side-by-side comparisons
with the original.

## Analysis tooling

The original binaries are not part of this repository. The tools expect them, with their IDA databases and
exports, in `../shared/dll/<module>/` (`udwm`, `dwm`, `dwmcore`, `dwmredir`):

| Tool | Use |
|---|---|
| `tools/ida_export.py` | IDA script that writes `export/` for a database: pseudocode and disassembly per class, vtables, imports, strings, globals |
| `tools/fn.py` | prints one function's disassembly and/or pseudocode: `python -I tools/fn.py [-m module] <address or name> [asm\|c\|both]` |
| `tools/peek.py` | reads constants from a binary: `python -I tools/peek.py [-m module] <address> [count] [f\|d\|i\|u\|q\|s\|w\|x]` |
| `tools/check_coverage.py` | lists original functions that no `/src` address comment names (should report 0 missing) |

Run IDA against a copy of a `.i64`, never the one in `../shared`: opening a database rewrites it. `AGENTS.md` has
the pitfalls of reading the pseudocode (folded functions, LTCG register use, split stack structs).

## Documentation

`docs/` is the reference for every layout the code reproduces. Each class file covers its purpose, field layout,
vtable, every method with its original address, constants, relationships, re-implementation notes and open
questions. Start with `docs/udwm.md` for the overall architecture.
