# udwm.dll decompilation (Windows 7)

A re-implementation of `uDWM.dll` from Windows 7 (build 7600, x64, dated 2009-07-14),
the user-mode half of the Desktop Window Manager. `dwm.exe` loads it; it builds and maintains the
composition visual tree (window frames, glass, thumbnails, Flip3D, Aero Peek/live preview,
magnifier) on top of `dwmcore.dll` (the MIL composition engine) and talks to `dwmredir.dll`
(redirection surfaces) and win32k via `IDwmWindow` notifications.

The goal is readable source with documented structures, built from the original's internals, that
runs as OpenDWM's `uDWM.dll` with OpenDWM's other modules (never Windows' own) and keeps Windows 7's
look and user-facing behaviour: the frames, glass, thumbnails, Flip3D, Peek and animations are what
users see of the DWM. Where faithfulness and clean code conflict, clean code wins (see `../AGENTS.md`).

## Layout

```
/                 CMakeLists.txt, other build files and README.md live here (project root)
/docs/            reverse-engineering documentation
  <ClassName>.md    one file per class (e.g. CVisual.md, CBaseObject.md)
  Globals.md        free functions and global variables
  udwm.md           overall architecture: anything spanning more than one class
  Plan.md           re-implementation plan: layers, order, exit criteria, status
/src/             re-implementation source code
  import/           .def files for import libraries of DLLs without SDK libs (dwmcore, dwmredir)
/tests/           host tests (udwm_tests.exe): the src objects + a recording fake dwmcore
/tools/           helper scripts (e.g. ida_export.py)
/build/           CMake build output (generated)
```

Original binaries live **outside** the project, in `../shared` (from the project root), shared with
other projects. Treat it as **read-only**, except for the generated `export/`
folders:
```
../shared/
  msvcrt.lib                        WDK 7.1.0 amd64 CRT lib (see Building)
  dll/<module>/                     one folder per binary: the binary, its IDA .i64 (public PDB
                                    symbols applied), and export/ (generated, see "Analysis tooling")
    udwm/      uDWM.dll      6.1.7600.16385 (win7_rtm)       image base 0x7FF72FA0000
    dwm/       dwm.exe       6.1.7600.16385 (win7_rtm)       image base 0x100000000
    dwmredir/  dwmredir.dll  6.1.7601.17514 (win7sp1_rtm)    image base 0x7FF71980000
    dwmcore/   dwmcore.dll   6.1.7601.18917 (win7sp1_gdr)    image base 0x7FF4E0B0000
```
**Version mismatch:** `dwmredir.dll` and `dwmcore.dll` are SP1 builds, while `uDWM.dll` and `dwm.exe`
are RTM. Use them to answer interface questions (method names, payload meanings), but check
version-sensitive details (opcode numbers, struct sizes, `DwmVersionCheck`) before applying an SP1
fact to the RTM re-implementation. `docs/udwm.md` §17 records what was checked.

### Documentation rules
- One file per class, named exactly after the class (`docs/CTopLevelWindow.md`). Nested classes
  (`CTopLevelWindow::WindowFrame`) are a section in the outer class's file. Template families
  (`CTimeline<T>`, `DynArrayImpl<...>`) get one file under the unqualified name.
- Cross-class topics (object lifetime, the resource/instruction model, the window-notification flow,
  animation timing, threading, startup/shutdown, how udwm uses dwmcore/dwmredir) go in `docs/udwm.md`.
- Every class doc should contain: purpose, base classes / interfaces, object size and field layout
  (offset, type, name, meaning), vtable layout, every method with its original address and behavior,
  constants/flags/registry values/strings it uses, its relationships to other classes, and open
  questions. Mark guesses explicitly (`(guess)`) and keep facts read from code unmarked.
- Update the docs when re-implementation reveals something new; the docs are the source of truth for
  layouts that `/src` must reproduce.

## Analysis tooling
- IDA Pro 9.0 is installed at `C:\Program Files\IDA Professional 9.0` (with Hex-Rays; `idat64.exe`
  for headless runs). IDA Freeware 8.1 is also present but cannot open this .i64.
- **Never run IDA against a `.i64` in `../shared/dll/` directly**: copy it to a scratch directory
  first, since opening it rewrites the database.
- `tools/ida_export.py` regenerates `../shared/dll/<module>/export/` (module derived from the
  database's input file name; all four modules are exported):
  ```
  idat64.exe -A -S"tools\ida_export.py" -L"<scratch>\ida.log" "<scratch>\uDWM.dll.i64"
  ```
  (set `UDWM_EXPORT` to override the output dir). It produces:
  - `disasm/<Class>.asm` — disassembly of the same functions
  - `classes/<Class>.c` — Hex-Rays pseudocode of every function, grouped by owning class
    (`_global.c` = free functions; `A__B.c` = `A::B`), each headed by address, demangled and mangled name
  - `classes.json` (per-class function/line counts), `functions.json` (every function: ea, names, size)
  - `vtables.txt` (each `vftable` with slot offsets and targets), `imports.txt`, `exports.txt`,
    `strings.txt`, `globals.txt`
- `tools/peek.py` reads constants straight from a module binary (read-only); the pseudocode only
  shows names like `qword_7FF72FEA1F8` / `stru_...`, never their values:
  `python -I tools/peek.py [-m module] <ea> [count] [f|d|i|u|q|s|w|x]` (`q` resolves pointers to
  symbols, `s`/`w` read ASCII/UTF-16 strings). It flags zero-initialized addresses, whose values only
  exist at runtime.
- `tools/fn.py` prints one function's disassembly and/or pseudocode by address or name substring:
  `python -I tools/fn.py [-m module] <ea|name> [asm|c|both]`.
- `tools/check_coverage.py` lists the original functions that no `/src` address comment names (CRT, compiler and
  import thunks are skipped); it should report 0 missing.
- `module` is `udwm` (default), `dwm`, `dwmcore` or `dwmredir`; `UDWM_SHARED_DLL` overrides the
  `../shared/dll` location.
- Addresses in docs use each module's IDA image base (table above; udwm addresses look like
  `0x7FF72FA2C50`). Keep that convention so they can be pasted into IDA, and name the module when
  citing an address outside udwm (e.g. `dwmredir 0x7FF71981010`).

### Pitfalls in the pseudocode
- Structures are mostly untyped: fields appear as `*((_DWORD *)this + 2)` — that is offset
  `2 * 4 = 0x8`, not 2. Always convert to byte offsets in docs.
- The linker folded identical functions and vtables (COMDAT folding), so a symbol name can be
  misleading — e.g. `CBaseObject::CBaseObject` stores `CTimeline<unsigned int>::vftable`. Treat the
  address as authoritative, not the name.
- Object sizes come from the `operator new` / allocation call in the factory (`Create`) function.
- Hex-Rays sometimes misreads x64 float/SSE code and COM calls through vtables. Check
  `../shared/dll/<module>/export/disasm/<Class>.asm` (full disassembly of every function, same grouping as `classes/`)
  when something doesn't make sense, and for the few functions Hex-Rays produced nothing for.
- The binary was built with whole-program optimization (LTCG), so internal calls don't always follow the
  Win64 ABI. Values can survive calls in registers the ABI treats as clobbered, e.g. `xmm4` across
  `Premultiply` in `CGlassColorizationParameters::AdjustWindowColorization`. Hex-Rays then shows an
  unassigned variable (`v11; // xmm4_4`). An "uninitialized" variable usually means: read the asm.
- LTCG also **specializes functions for their callers**. A parameter can be ignored because every
  caller passes the same constant, which is then baked in: `CRectangleInstruction::SetSolidFill`
  ignores its colour, `CBitmapSource::Create(IWICBitmap*, MARGINS*, …)` its margins, and
  `D3DXVec3TransformCoordArray` its counts (always 4). Document the parameter as "ignored in the
  binary" and still honor it in `/src`, since the behavior is identical for the existing callers.
- Hex-Rays splits stack structs into unrelated scalars (`v111`, `v112`, …) and then loses writes made
  through a pointer into them. When values seem to come from nowhere, recover the struct from the
  `[rsp+XXh]` offsets in the variable declarations.
- `CLivePreview::ms_opacityGlassSheet` (`0x7FF72FE2888`) is the shared pooled `1.0f` literal; read it
  as `1.0f` wherever it appears in unrelated code.

## Binary facts
- x64 PE DLL, 328,704 bytes. Entry point `_DllMainStartup`; exports by ordinal only:
  101 `HRESULT DwmClientStartup(const StartupInfo*, CompositionInfo*)` (creates `g_pdmInstance` via
  `CDesktopManager::Create`), 102 `HRESULT DwmClientNotifyRedirectionShutdown()`,
  103 `HRESULT DwmClientShutdown()` (releases `g_pdmInstance`). All three hold
  `CDesktopManager::s_csDwmInstance`. `StartupInfo`/`CompositionInfo` layouts come from dwm.exe.
- Imports: dwmcore (MIL composition API), dwmredir, USER32, GDI32, KERNEL32, ntdll, msvcrt (the
  system CRT, not a static CRT), UxTheme (theme parts for frames/buttons), WindowsCodecs (WIC),
  OLEACC/OLEAUT32/ole32 (Flip3D accessibility), COMCTL32, slc (licensing/SKU checks), registry API set.
- Big subsystems by code size: CTopLevelWindow (frame/NC rendering), CWindowList (window tracking &
  IDwmWindow notification sink), CDesktopManager (global state/startup), CFlip3D, CLivePreview,
  CSecondaryWindowRepresentation, CVisual and the C*Instruction render-instruction classes.

## Building
```
cmake --preset vs2022-x64          # configures into build/
cmake --build --preset release     # -> build/src/Release/uDWM.dll
build\tests\Release\udwm_tests.exe # host tests (also: ctest --test-dir build -C Release)
```
- `src/CMakeLists.txt` builds the classes into an object library, `udwm_core`, linked into both `uDWM.dll` and
  `udwm_tests.exe`. `tests/FakeDwmcore.cpp` implements the `Mil*` imports and records every command, so tests check
  command bytes against the documented layouts (a test that overflows its recorder fails); `tests/FakeDwmredir.cpp`
  fakes the dwmredir exports, `tests/FakeUser32.cpp` the private user32 ones (recording the window-region and
  input-transform calls), and `tests/FakeWindow.h` dwmredir's `IDwmWindow`. Add tests for each new class to the test file of its subject. `UDWM_TEST_STARTUP=1` also runs the
  full desktop-manager startup/shutdown test (opt-in: it registers the Win+Tab hotkeys).
- `uDWM.dll` only loads on Windows 7: the newer dwmredir.dll lacks some of its imports. Use the host tests (and the
  Windows 7 VM) rather than `LoadLibrary` on this machine.
- Exports are defined in `src/udwm.def` (ordinal-only, decorated C++ names) — the original's
  `DwmClientStartup` (@101), `DwmClientNotifyRedirectionShutdown` (@102), `DwmClientShutdown` (@103).
  Check with `dumpbin /exports`.
- `dwmcore.lib`/`dwmredir.lib` are generated at build time from `src/import/*.def`
  (`udwm_import_lib` in the root `CMakeLists.txt`). Add a function there when udwm starts importing it.
  `src/import/user32private.def` does the same for private USER32 exports the SDK lib lacks (`PaintMonitor`,
  `SetWindowRgnEx`, ...). `UpdateWindowTransform`, which 19041 lacks, is a runtime binding instead
  (`src/platform/Bindings.inl`, `Imports.cpp`).
- Like the original, the DLL delay-loads ole32, oleaut32, oleacc and comctl32 (`/DELAYLOAD`, `delayimp.lib`);
  `src/guard_dispatch.asm` provides the `__guard_dispatch_icall_fptr` delayimp needs without vcruntime.
- **Release builds are linked with link-time code generation** (`CMAKE_INTERPROCEDURAL_OPTIMIZATION_RELEASE`), as the
  original was. The optimizer then calls helpers that vcruntime would supply; `src/guard_dispatch.asm` defines them
  (`__report_rangecheckfailure`, `_load_config_used`). Imports stay the same.
- New source files must be added to `src/CMakeLists.txt` explicitly (to `udwm_core`, unless DLL-only).
- **CRT: the system `msvcrt.dll`, like the original.** The build links `msvcrt.lib` from WDK 7.1.0
  (amd64), found in `UDWM_WDK_LIB_DIR` (default `../shared`). It also has
  the `/GS` and `__chkstk` helpers. The setup:
  - `/NODEFAULTLIB` (no vcruntime/UCRT), `/MD` in every configuration, `/RTC` and `/EHsc` stripped.
  - `/ENTRY:_DllMainStartup` (the original's entry: process heap first, then the CRT's `_DllMainCRTStartup`).
  - `/Zc:threadSafeInit-` and `/Zc:sizedDealloc-` (no `_Init_thread_*` or sized `operator delete`).
  - `_NO_CRT_STDIO_INLINE` (keeps printf-family calls as plain imports).

  Consequences for `/src`: no C++ standard library (there is no `msvcprt`, so no `std::`, not even
  `std::nothrow`), no C++ exceptions (the original only uses SEH `__try`), and only CRT functions that
  Windows 7's `msvcrt.dll` exports. After adding code, check `dumpbin /imports build\src\Release\uDWM.dll`:
  it must list only `msvcrt.dll` plus the system DLLs, and never `vcruntime*`, `api-ms-win-crt-*` or `ucrtbase`.
  Copy any other WDK files into the shared folder too.

## Re-implementation conventions
- C++ built with MSVC through CMake, targeting x64, linking the same system DLLs as the original (see
  Building for the CRT rules). Allocate through `WPF::g_pProcessHeap` like the original; plain
  `new`/`delete` would resolve to `msvcrt.dll`'s and use a different heap.
- Start from the original's class names, method names, virtual-method order and field offsets; the
  docs record them. What another of our modules shares (dwm.exe's `StartupInfo`, dwmredir's
  `IDwmWindow` and `IDwmRedirectionClient`, dwmcore's commands and exports) is a contract between our
  modules: change it in all of them at once, with the docs (`../AGENTS.md`, "Our modules, our
  contracts"). Add `static_assert(offsetof(...))`/`sizeof` checks for documented layouts.
- One header/source pair per class in `/src`, mirroring `/docs`.
- Put the original address in a comment above each re-implemented function
  (`// 0x7FF72FA2C50 CBaseObject::Release`) to keep it traceable to the docs and IDA.
- dwmcore/dwmredir have no public headers: declare the needed imports ourselves in a dedicated header,
  with signatures recovered from the call sites, and document them in `docs/udwm.md`.
