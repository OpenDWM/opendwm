# dwmcore

A re-implementation of `dwmcore.dll` from Windows 7 SP1 (6.1.7601.18917, x64), the composition engine of the Desktop
Window Manager, and one of the six modules of [opendwm](../README.md). It runs with opendwm's other modules only.

- **Status:** every function of the original is re-implemented (`tools/check_coverage.py`). One binary runs on
  Windows 7 and Windows 10 builds 10240 and 19041-19045.
- **On Windows 10** it also takes window content through the kernel's composition frames, composes DirectComposition
  content, feeds Desktop Duplication and renders remote sessions. These are in `src/platform/` and in classes the
  original does not have, marked `PORT10:` (`../docs/win10-plan.md`, `../docs/dcomp-plan.md`, `../docs/rdp-plan.md`).
- **Documentation:** `AGENTS.md` has the project rules, `docs/dwmcore.md` the architecture, `docs/plan.md` the layers and
  the tests. What is open is in `../docs/open.md`.

```
cmake --preset vs2022-x64          # configures into build/ (extracts src/res/ from ../shared on first run)
cmake --build --preset release     # -> build/src/Release/dwmcore.dll, build/tests/Release/dwmcore_tests.exe
ctest --test-dir build -C Release
python -I tools/extract_rsrc.py check build/src/Release/dwmcore.dll
```

Needs Visual Studio 2022 (x64), Python 3, and `../shared` with the WDK 7.1 `msvcrt.lib` and the original
`dll/dwmcore/dwmcore.dll` (read-only).

The host tests (`dwmcore_tests.exe [filter]`, any x64 Windows) run the DLL's objects with Direct3D 10.1 on WARP. What is
drawn (geometry, pixel formats, brushes, glyphs and so on) is also compared with the original DLL, mapped into the test
process. `tools/vmprobe/` has the scene player and the desktop drivers for the Windows 7 VM.
