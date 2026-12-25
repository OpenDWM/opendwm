# dwmcore.dll decompilation (Windows 7)

A re-implementation of `dwmcore.dll` from Windows 7 SP1 (6.1.7601.18917, `win7sp1_gdr.150709-0600`,
x64), the composition engine of the Desktop Window Manager. It is the DWM's fork of WPF's `milcore`: it receives
MIL command batches over channels from `uDWM.dll` (and `dwmredir.dll` / `dwm.exe`), keeps the server-side
("slave"/"Duce") resource graph and visual tree, and renders it to the desktop with Direct3D 10.1 / DXGI, including
redirected window surfaces (`CWindowNode`), partitions and vblank scheduling, and flip chains.

The goal is readable source with documented structures, built from the original's internals, that runs as OpenDWM's
`dwmcore.dll` with OpenDWM's other modules (never Windows' own) and keeps Windows 7's look: what dwmcore renders is what
users see. Where faithfulness and clean code conflict, clean code wins (see `../AGENTS.md`).

The sister project `../udwm` re-implements `uDWM.dll`, dwmcore's main client, with the
same conventions and tooling. Use it as a reference: its `docs/udwm.md` §5 (MIL opcodes and resource types, seen from
the sender) and `src/milcore.h` describe dwmcore's command protocol from the client side, and its `docs/Plan.md` is the
model for `docs/Plan.md` here.

## Layout

```
/                 CMakeLists.txt, CMakePresets.json, other build files and README.md (project root)
/docs/            reverse-engineering documentation
  <ClassName>.md    one file per class (e.g. CWindowNode.md, CComposition.md)
  Globals.md        free functions and global variables (everything in export/classes/_global.c)
  dwmcore.md        overall architecture: anything spanning more than one class
  Plan.md           re-implementation plan: layers, order, exit criteria, status
/src/             re-implementation source code
/tests/           host tests (dwmcore_tests.exe), once there is code to test
/tools/           helper scripts (ida_export.py, fn.py, peek.py, pe.py, extract_rsrc.py, check_coverage.py)
/build/           CMake build output (generated)
```

Original binaries live **outside** the project, in `../shared` (from the project root), shared with the other
projects. Treat it as **read-only**, except for the generated `export/` folders:
```
../shared/
  msvcrt.lib                        WDK 7.1.0 amd64 CRT lib (see Building)
  dll/<module>/                     one folder per binary: the binary, its IDA .i64 (public PDB symbols applied),
                                    and export/ (generated, see "Analysis tooling")
    dwmcore/   dwmcore.dll   6.1.7601.18917 (win7sp1_gdr)    image base 0x7FF4E0B0000   <- this project
    udwm/      uDWM.dll      6.1.7600.16385 (win7_rtm)       image base 0x7FF72FA0000
    dwm/       dwm.exe       6.1.7600.16385 (win7_rtm)       image base 0x100000000
    dwmredir/  dwmredir.dll  6.1.7601.17514 (win7sp1_rtm)    image base 0x7FF71980000
```
The original DLL and its IDA database are `../shared/dll/dwmcore/dwmcore.dll` and `dwmcore.dll.i64`.

**Version mismatch:** this dwmcore is an SP1 GDR build, while the udwm and dwm.exe binaries are RTM. The client-side
facts in `../udwm/docs` are mostly version-independent, but check version-sensitive details (opcode numbers, struct
sizes, `MilVersionCheck`) against this binary before relying on them.

### Documentation rules
- One file per class, named exactly after the class (`docs/CWindowNode.md`). Nested classes
  (`CScanner::CChain`, `CWindowNode::PendingDxUpdate`) are a section in the outer class's file. Template families
  (`TMilSlaveValue<T>`, `DynArrayImpl<...>`, `CMrowReader<T>`) get one file under the unqualified name. Namespaces
  holding several classes (`RobustIntersections::*`) get one file named after the namespace.
- Free functions and globals go in `docs/Globals.md`, in numbered sections by topic.
- Cross-class topics (the command protocol and batch processing, the resource/handle-table model, the render pass
  and its walkers, partitions/threads and scheduling, device management and lost-device handling, startup/shutdown,
  what each client module calls) go in `docs/dwmcore.md`.
- Every class doc should contain: purpose, base classes / interfaces, object size and field layout (offset, type,
  name, meaning), vtable layout, every method with its original address and behavior, constants/flags/registry
  values/strings it uses, its relationships to other classes, and open questions. Mark guesses explicitly
  (`(guess)`) and keep facts read from code unmarked.
- Update the docs when re-implementation reveals something new; the docs are the source of truth for layouts that
  `/src` must reproduce.

## Analysis tooling
- IDA Pro 9.0 is installed at `C:\Program Files\IDA Professional 9.0` (with Hex-Rays; `idat64.exe` for headless
  runs). IDA Freeware 8.1 is also present but cannot open the .i64.
- **Never run IDA against a `.i64` in `../shared/dll/` directly**: copy it to a scratch directory first, since
  opening it rewrites the database. Never run two IDA instances on the same copy.
- The export already exists in `../shared/dll/dwmcore/export/` (4,320 functions, ~159k pseudocode lines, 370
  classes). `tools/ida_export.py` regenerates it:
  ```
  idat64.exe -A -S"tools\ida_export.py" -L"<scratch>\ida.log" "<scratch>\dwmcore.dll.i64"
  ```
  (module derived from the database's input file name; `UDWM_EXPORT` overrides the output dir). It produces:
  - `classes/<Class>.c` — Hex-Rays pseudocode of every function, grouped by owning class (`_global.c` = free
    functions; `A__B.c` = `A::B`), each headed by `// ==== <ea>  <demangled name>` and the mangled name
  - `disasm/<Class>.asm` — disassembly of the same functions
  - `classes.json` (per-class function/line counts), `functions.json` (every function: ea, names, size)
  - `vtables.txt` (each `vftable` with slot offsets and targets), `imports.txt`, `exports.txt`, `strings.txt`,
    `globals.txt`
- `tools/peek.py` reads constants straight from a module binary (read-only); the pseudocode only shows names like
  `qword_7FF4E1A0000` / `stru_...`, never their values:
  `python -I tools/peek.py [-m module] <ea> [count] [f|d|i|u|q|s|w|x]` (`q` resolves pointers to symbols, `s`/`w`
  read ASCII/UTF-16 strings). It flags zero-initialized addresses, whose values only exist at runtime.
- `tools/fn.py` prints one function's disassembly and/or pseudocode by address or name substring:
  `python -I tools/fn.py [-m module] <ea|name> [asm|c|both]`.
- `tools/check_coverage.py` lists the original functions that no `/src` address comment names (CRT, compiler and
  import thunks are skipped; a comment line that says `STUB (` does not count); at the end it should report 0 missing.
- `tools/pe.py [-m module | <path>] [imports|exports|resources]` reads a PE file's tables (imports with ordinals and
  delay-loads); `tools/extract_rsrc.py` copies the original's resources into `src/res/` (generated) and
  `extract_rsrc.py check <dll>` compares a build's resources with the original's. The version block is OpenDWM's
  (`src/dwmcore.rc`, `../tools/version.py`), neither copied nor compared.
- `module` is `dwmcore` (default), `udwm`, `dwm` or `dwmredir`; `UDWM_SHARED_DLL` overrides the `../shared/dll`
  location.
- Addresses in docs use each module's IDA image base (table above; dwmcore addresses look like `0x7FF4E0DBEFC`).
  Keep that convention so they can be pasted into IDA, and name the module when citing an address outside dwmcore
  (e.g. `udwm 0x7FF72FA2C50`).
- dwmcore descends from WPF's milcore. The open-source WPF native graphics code (`github.com/dotnet/wpf`,
  `src/Microsoft.DotNet.Wpf/src/WpfGfx`) shares many classes (`CHwTVertexBuffer`, `CScanner`, `CHwShaderPipeline`,
  the `*Duce` resources, ...) and is useful for names and intent. The binary is authoritative: mark anything taken
  from WPF as `(WPF)` and verify layouts against the pseudocode, since dwmcore diverged (D3D10, partitions,
  `CWindowNode`, flip model).

### Pitfalls in the pseudocode
- Structures are mostly untyped: fields appear as `*((_DWORD *)this + 2)` — that is offset `2 * 4 = 0x8`, not 2.
  Always convert to byte offsets in docs.
- The linker folded identical functions and vtables (COMDAT folding), so a symbol name can be misleading (many
  vtables start with `CMILRefCountBase::AddRef`/`Release`, which is fine; but a folded body under another class's
  name is not that class's method). Treat the address as authoritative, not the name.
- Object sizes come from the allocation call in the factory (`Create`) function or the caller of the constructor.
- Hex-Rays sometimes misreads x64 float/SSE code and COM calls through vtables. Check
  `../shared/dll/dwmcore/export/disasm/<Class>.asm` when something doesn't make sense, and for the few functions
  Hex-Rays produced nothing for.
- The binary was built with whole-program optimization (LTCG), so internal calls don't always follow the Win64 ABI.
  Values can survive calls in registers the ABI treats as clobbered; Hex-Rays then shows an unassigned variable. An
  "uninitialized" variable usually means: read the asm.
- LTCG also **specializes functions for their callers**: a parameter can be ignored because every caller passes the
  same constant. Document the parameter as "ignored in the binary" and still honor it in `/src`.
- Hex-Rays splits stack structs into unrelated scalars (`v111`, `v112`, …) and then loses writes made through a
  pointer into them. When values seem to come from nowhere, recover the struct from the `[rsp+XXh]` offsets.
- **Hex-Rays drops NaN tests.** `ucomiss xmm0, xmm0; jp ...` (an `x != x` test) often vanishes from the pseudocode, and a
  `comiss`/`jb` or `jbe` branch is shown as `a < b` / `a <= b`, which differs from the asm for NaN (the branch is taken on
  unordered). In layer 1 this hid real behaviour in `Transform2DBoundsConservative`, `GetScaleDimensions`,
  `AdjustRelativeRectangle` and `TMilRect::Union`. For float code, read the branches in the asm, and write them in `/src`
  so that NaN goes the same way (`!(a >= b)` for a `jb` that leads to the failure path). The differential tests find these.
- **Conversions changed since VS2008.** The original converts `unsigned __int64` to double as a signed conversion plus 2^64
  (two roundings); current MSVC rounds once. Where the result matters, use `UInt64ToDoubleLegacy` (`src/CStatistics.h`).
  CRT math (`sinf`, `cosf`, `logf`) comes from msvcrt.dll in the DLL but from the UCRT in the host tests, so the
  differential tests may see last-bit differences there.
- **MSVC puts overloaded virtual functions in reverse declaration order** in the vtable. To reproduce the original's slots,
  declare overloads in the opposite order (`CShapeBase::GetTightBounds`). Differential tests that call the original's objects
  through our class declarations catch this.
- HRESULT names: the Windows SDK's `shared/winerror.h` (`C:\Program Files (x86)\Windows Kits\10\Include\<ver>\shared`)
  defines the whole MIL facility: `MILERR_*` (`0x889800xx`, e.g. `0x88980003` = `MILERR_WIN32ERROR`), `UCEERR_*`
  (`0x889804xx`, e.g. `0x88980403` = `UCEERR_MALFORMEDPACKET`), `WINCODEC_ERR_*` (`0x88982Fxx`), and DXGI/D3D codes.
  Grep it instead of guessing names.
- Error paths call `MilInstrumentationCheckHR`-style helpers with the original source line number as an argument;
  keep those numbers, they identify the check.

## Binary facts
- x64 PE DLL, 1,632,256 bytes, 6.1.7601.18917. Entry point `_DllMainStartup`. Exports **by name** (54, see
  `export/exports.txt`): the `MilChannel_*`, `MilComposition*_*`, `MilConnection*_*`, `MilResource_*`,
  `MilTransport_*`, `MilPlayer_*`, `MilVisualTarget_*`, `MIL3DCalc*`, `MilUtility_GetTileBrushMapping`,
  `MilVersionCheck`, `MilCoreClientIsDwm`, `SetMilPerfInstrumentationFlags`, `MILCreateFactory` APIs.
- Clients: `uDWM.dll`, `dwmredir.dll` and `dwm.exe` import from it (see their `export/imports.txt`); udwm's
  `src/import/dwmcore.def` lists the subset udwm uses.
- Imports: KERNEL32, ntdll, msvcrt (the system CRT), USER32, GDI32, ADVAPI32, ole32, WindowsCodecs (WIC),
  `d3d10_1` and `dxgi`.
- Big subsystems by code size: free functions (`_global`: pixel-format conversion, instrumentation, exported APIs),
  `CWindowNode`/`CWindowManager` (redirected windows), `CComposition` (batch processing, the frame loop),
  `CDrawingContext` and the walkers (rendering), the HW pipeline (`CHwTVertexBuffer`, `CHw*ColorSource`,
  `CHwShaderPipeline`, `CD3DDeviceLevel1`), render targets/displays/flip chains, and geometry
  (`CScanner`, `RobustIntersections`, `CTessellator`, `CShape`).

## Building
Mirrors `../udwm` (see its `CMakeLists.txt`):
```
cmake --preset vs2022-x64          # configures into build/
cmake --build --preset release     # -> build/src/Release/dwmcore.dll
```
- **CRT: the system `msvcrt.dll`, like the original.** Link `msvcrt.lib` from WDK 7.1.0 (amd64), found in
  `DWMCORE_WDK_LIB_DIR` (default `../shared`). `/NODEFAULTLIB` (no vcruntime/UCRT), `/MD` in every configuration,
  `/RTC` and `/EHsc` stripped, `/ENTRY:_DllMainStartup`, `/Zc:threadSafeInit-`, `/Zc:sizedDealloc-`,
  `_NO_CRT_STDIO_INLINE`.
- Consequences for `/src`: no C++ standard library (no `std::`, not even `std::nothrow`), no C++ exceptions (the
  original only uses SEH `__try`), and only CRT functions that Windows 7's `msvcrt.dll` exports. After adding code,
  check `dumpbin /imports build\src\Release\dwmcore.dll`: only `msvcrt.dll` plus the system DLLs above, never
  `vcruntime*`, `api-ms-win-crt-*` or `ucrtbase`.
- **Release builds are linked with link-time code generation** (`CMAKE_INTERPROCEDURAL_OPTIMIZATION_RELEASE`), as the
  original was. The optimizer then calls helpers that vcruntime would supply; `src/guard_dispatch.asm` defines them
  (`__report_rangecheckfailure`, `_load_config_used`). Imports stay the same.
- D3D10.1/DXGI: the original links `d3d10_1.dll` and `dxgi.dll`; the current SDK's import libs work, but use only
  entry points Windows 7 SP1 has.
- Exports are named; define them in `src/dwmcore.def`. Only our modules import them, so they are a contract between our
  modules (`../AGENTS.md`, "Our modules, our contracts"), not a copy of the original's table.
- New source files must be added to `src/CMakeLists.txt` explicitly. Do not name a header after a CRT header (`Math.h` is
  `<math.h>` on Windows' case-insensitive file system): the math helpers are `MilMath.h`.
- The DLL only runs inside `dwm.exe` on Windows 7; test logic with host tests and the full DLL on the Windows 7 VM.
- Host tests: `build\tests\Release\dwmcore_tests.exe [name filter]` (or `ctest --test-dir build -C Release`). `Diff_*`
  tests call the original's functions through `tests/OrigDwmcore` on the same inputs and compare the bits; `tests/Diff.h`
  has the helpers. Original functions are called by address with the Win64 ABI, so check the asm for LTCG register
  conventions first (e.g. `CFloat16::CFloat16` takes the float's bits in `edx`/`r8d`).

## Re-implementation conventions
- C++ built with MSVC through CMake, targeting x64, linking the same system DLLs as the original. Allocate through
  the same process-heap wrappers as the original (`WPF::ProcessHeapImpl` / `HrAlloc` family, see `WPF.md`), never
  plain `new`/`delete` from `msvcrt.dll`.
- Start from the original's class names, method names, virtual-method order and field offsets; the docs record them. A
  layout our clients (udwm, dwmredir, dwm.exe) share is a contract between our modules: change it in all of them at once,
  with the docs. Add `static_assert(offsetof(...))`/`sizeof` checks for documented layouts.
- One header/source pair per class in `/src`, mirroring `/docs`.
- Put the original address in a comment above each re-implemented function
  (`// 0x7FF4E0DBEFC MilChannel_BeginCommand`) to keep it traceable to the docs and IDA.
- The command protocol (opcodes, packet layouts, resource types) is a contract between our modules: udwm, dwmredir,
  dwm.exe and, on Windows 10, the DirectComposition decoder (`../docs/dcomp-plan.md`). It started as Windows 7's and is
  OpenDWM's now: a change lands in every sender at once and is recorded in `docs/dwmcore.md` §5.
