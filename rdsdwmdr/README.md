# rdsdwmdr

The Remote Desktop output of [opendwm](../README.md), one of its six modules. A remote session's desktop is composed off
screen by our dwmcore; this DLL copies each update into the session's display device with GDI, frames it with escapes to
the remote display driver where the build has them, and paces the frames.

It is re-implemented from Windows 10 build 10240's `rdsdwmdr.dll` (10.0.10240.21161, x64). Windows 7 has no such module.
dwmcore loads it from its own folder.

- **Windows 7 and Windows 10 build 10240:** every composed remote session goes through it.
- **Builds 19041-19045:** only under the policy `fEnableWddmDriver` = 0. By default Windows gives the session a WDDM remote
  display, which dwmcore presents to directly (`../docs/rdp-plan.md` §8).
- **Not implemented:** RemoteApp.

```
cmake --preset vs2022-x64          # configures into build/
cmake --build --preset release     # -> build/src/Release/rdsdwmdr.dll, build/tests/Release/rdsdwmdr_tests.exe
ctest --test-dir build -C Release
```

Needs Visual Studio 2022 (x64), Python 3, and `../shared` with the WDK 7.1 `msvcrt.lib` and the original
`dll/win10_10240/rdsdwmdr/rdsdwmdr.dll` (read-only).

The host tests run one script on 10240's DLL, mapped into the test process, and on ours, and compare what reaches the
display device. `RDSDWMDR_TRACE=1` prints the compared traces.

`AGENTS.md` has the project rules, `docs/rdsdwmdr.md` the architecture and the contracts with dwmcore and the OS,
`docs/plan.md` the status, and `../docs/rdp-plan.md` the whole remote path.
