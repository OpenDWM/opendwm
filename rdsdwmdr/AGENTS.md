# rdsdwmdr.dll (Windows 10 10240)

OpenDWM's `rdsdwmdr.dll`: dwmcore's Remote Desktop output. A remote session's desktop is composed off screen by our
dwmcore into a section; this DLL copies each update into the session's display device with GDI, frames it with escapes
to the remote display driver where the build has them, and paces the off-screen swap chain with a sync thread of its
own. Plan and decisions: `../docs/rdp-plan.md` (D1 a sixth module, D2 the desktop path first, D3 10240's interface,
D4 Windows 7 too).

It is re-implemented class by class from **10240's** `rdsdwmdr.dll` (10.0.10240.21161, the 10240 VM's), the only
module whose reference is not Windows 7's: Windows 7 has no rdsdwmdr. What it serves is the same on every build; what
differs per build (the escapes, gdi32's private ordinals) is in `src/platform/`. Where faithfulness and clean code
conflict, clean code wins (`../AGENTS.md`).

## Layout

```
/                 CMakeLists.txt, CMakePresets.json
/docs/            rdsdwmdr.md (architecture, the contract with dwmcore, the OS contract byte by byte), one file per
                  class (DWMIndirect.md, RdsDWMDirectUpdateProcessor.md, RdsDWMDirectDriverIO.md), Globals.md, plan.md
/src/             the re-implementation; RemotingIndirect.h is the contract with dwmcore (dwmcore keeps a copy)
  platform/       Platform.h/.cpp (identical in all six modules), Bindings.inl (gdi32 #1014, #2000), Remote.h/.cpp
/tests/           rdsdwmdr_tests.exe: OrigRdsdwmdr (10240's DLL mapped by hand), Fakes (the remote display device,
                  traced), RemoteTests.cpp
```

The original binary, its `.i64` (public PDB applied) and `export/` are in
`../shared/dll/win10_10240/rdsdwmdr/` (image base `0x180000000`; addresses in docs and `// 0x...` comments are in
it). Never open that `.i64` in place: copy it to a scratch folder first. `export/` has the usual files
(`classes/*.c`, `disasm/*.asm`, `functions.json`, `vtables.txt`, `imports.txt`, `exports.txt`, `strings.txt`,
`globals.txt`). The original is full of inlined WPP tracing (`WPP_GLOBAL_Control`, `EventActivityIdControl`
around every log): skip it when reading; OpenDWM's rdsdwmdr has no traces.

## Building

```
cmake --preset vs2022-x64
cmake --build --preset release      # build/src/Release/rdsdwmdr.dll, build/tests/Release/rdsdwmdr_tests.exe
ctest --test-dir build -C Release   # the tests and the import audit (rdsdwmdr_audit)
```

The root superbuild builds it with the other modules and stages it in `build/bin/<Config>/`.

- **CRT:** the system `msvcrt.dll` through WDK 7.1's `msvcrt.lib`; entry point `_DllMainCRTStartup` (the CRT's, as in
  the original). No C++ standard library, no exceptions; `operator new`/`delete` are the original's (`malloc`/`free`).
- **Imports:** only what Windows 7 and 10240 both export with the same meaning (`docs/imports.md`); gdi32's ordinals
  #2000 `CreateDCExW` and #1014 `DwmCreatedBitmapRemotingOutput` are runtime bindings for 10240 (by ordinal) and
  19041-19045 (by name; the escapes are there too, `../docs/rdp-plan.md` step 7) only (Windows 7's #1014 is `AddFontMemResourceEx`). After changing an import or a binding, regenerate `../docs/imports.md`.
- New source files go in `src/CMakeLists.txt`.

## Tests

`Diff_*` tests run one script on 10240's DLL (mapped by `OrigRdsdwmdr`, entry point and all) and on ours, with the
same fakes on both sides, and compare the traces: the display DCs, every blit and clip, the escapes byte by byte,
the registry reads, `DwmCreatedBitmapRemotingOutput`. `RDSDWMDR_TRACE=1` prints the compared traces. `Ours_*` tests pin
what OpenDWM does differently on purpose (the section's ownership, no RemoteApp yet, Windows 7's path). An import of
the original that no fake or real function covers ends the run with `UNMAPPED_IMPORT` (exit 3): give it a fake, or add
it to `OrigRdsdwmdr.cpp`'s real list when it has no effect outside the process.

## Conventions

- One header/source pair per class, mirroring `docs/`; free functions in `Globals.cpp` and `Exports.cpp`.
- The original's address in a comment above each re-implemented function (`// 0x1800024B0 DWMIndirect::Init`). What
  the original does that ours does not (traces, RemoteApp, its COM base) is said in that comment.
- `RemotingIndirect.h` and the exports are a contract between our modules (`../AGENTS.md`, "Our modules, our
  contracts"): a change lands here and in dwmcore's copy at once. What faces the OS (the escapes, the display device,
  gdi32's ordinals, the registry values) is kept.
