# dwmapi

A re-implementation of `dwmapi.dll` from Windows 7 SP1 (6.1.7601.18917, x64), the client library of the Desktop Window
Manager: the public `Dwm*` API, the private ordinals the system uses (`DwmpDx*`, assessment, colorization, Flip3D, live
preview), and the connection to the DWM's session port. It is one of the six modules of
[opendwm](../README.md). See `AGENTS.md` for the project rules, `docs/dwmapi.md` for the architecture and the contracts with the peers, `docs/Globals.md` for every function, and `docs/plan.md` for the layers and
their status.

```
cmake --preset vs2022-x64          # configures into build/
cmake --build --preset release     # -> build/src/Release/dwmapi.dll, build/tests/Release/dwmapi_tests.exe
ctest --test-dir build -C Release
python -I tools/gen_portable_exports.py --dll build/src/Release/dwmapi.dll   # the export table, against Windows 7's, 10240's and 19041's
python -I tools/check_coverage.py                                  # functions of the original not yet named in src/
```

Needs Visual Studio 2022 (x64), Python 3, and `../shared` with the WDK 7.1 `msvcrt.lib` and the original
`dll/dwmapi/dwmapi.dll` (read-only).

- **The DLL** links the system `msvcrt.dll` like the original. One binary loads on Windows 7 and Windows 10 builds 10240 and 19041-19045:
  the private user32 and gdi32 entry points that only some builds have are bound at runtime (`src/platform/`).
- **It talks to our `dwm.exe` only** (`../docs/protocol.md`). Under Windows' own DWM it answers as if there were none.
- **Its export table** has Windows 7's exports, and 10240's and 19041's. Those not implemented yet are stubs that fail at
  once and never block (`../docs/dwmapi-stubs-plan.md`). `tools/gen_portable_exports.py` generates the table.
- **32-bit applications** keep Windows' own `dwmapi.dll`, which our DWM answers too. A 32-bit build is assessed in
  `docs/x86.md` and deferred.
- **The host tests** (`dwmapi_tests.exe`, any x64 Windows) run the DLL's objects over fakes, with a fake DWM behind real LPC
  ports. The exports that answer from win32k or from the process alone are also compared with the original DLL, mapped
  into the test process. `dwmapi_tests <filter>` runs the tests whose name contains the filter; `DWMAPI_TRACE=1` prints
  the traces.
- **On the Windows 7 VM**: `tools/vmprobe` has the oracle (`dwmapiprobe.cpp`, every export with its results), the loader
  check, the ETW scripts, and layer 8's: `dwmapiswap.cmd` replaces `System32\dwmapi.dll` (the genuine file stays as
  `dwmapi_orig.dll`; snapshot first; ours runs on our stack only), `dwmapil8.sh` runs one comparable session on whatever DLL is installed, `dwmapimatrix.sh` runs the sister projects' scripts with Windows' own DLL and with ours on our stack
  (`dwmapimatrixdiff.py` compares them), `dwmapirestart.sh`
  kills `dwm.exe` under live callers, `dwmapicolor.ps1` changes the window colour as the control panel does, and `dwmapisoak.sh`
  is the soak. Before running the genuine stack, put the genuine DLL back (`dwmapiswap.cmd orig`).
