# dwmredir

A re-implementation of `dwmredir.dll` from Windows 7 SP1 (6.1.7601.17514, x64), the redirection layer of the Desktop Window Manager. The goal is source with readable names and documented structures, built from the original's internals, that runs with opendwm's other modules (not Windows' own) and keeps Windows 7's look and user-facing behaviour. It is one of the six modules of [opendwm](../README.md): where faithfulness and clean code conflict, clean code wins.

`dwmredir.dll` sits between two worlds. win32k describes windows as a stream of port messages about HWNDs, sprites and surfaces; dwmcore only knows MIL resources on a channel. dwmredir keeps a shadow of the window system, turns it into window nodes, sprite bitmaps, clip geometry and the shared surface rings of DX clients, and tells `uDWM.dll` what changed through `IDwmRedirectionClient` and `IDwmWindow`. It also owns the transport and the composition engine's lifetime, paces DX clients, and answers Alt+PrintScreen.

All 425 functions of the original outside the CRT, compiler helpers and import thunks are re-implemented (`tools/check_coverage.py`), with the original's resources (all but the version block, which is OpenDWM's).

One binary runs on Windows 7 and Windows 10 builds 10240 and 19041-19045. On Windows 10, `dwm.exe` translates the kernel's messages to Windows 7's before they get here. What Windows 7 has no message for arrives in OpenDWM's own: the desktop switch, cloaked windows, accent policies and DirectComposition targets. The rest of what later builds need is in `src/platform/`.

## Building

Needs Visual Studio 2022, CMake, Python 3, and the WDK 7.1.0 `msvcrt.lib` in `../shared` (or `DWMREDIR_WDK_LIB_DIR`). The resource check and the import audit also need the original `dwmredir.dll` in `../shared/dll/dwmredir/`.

```
cmake --preset vs2022-x64
cmake --build --preset release     # build/src/Release/dwmredir.dll, build/tests/Release/dwmredir_tests.exe
ctest --test-dir build -C Release
```

The DLL links the system `msvcrt.dll`, like the original, so `/src` uses no C++ standard library and no C++ exceptions.

## Running

`dwmredir.dll` only runs inside our `dwm.exe`, with our other modules: it needs dwmcore's private exports and win32k's messages. Install the whole stack, in a VM: `../README.md`, "Running on Windows 7" and "Running on Windows 10". Outside a VM the host tests are the test.

On Windows 7, if the DWM fails to start, Windows falls back to Basic: `net start uxsms` after restoring the files recovers it. `tools/vmprobe/dwmredirswap.cmd` installs the tape recorder in front of the genuine DLL, on the genuine stack.

## Testing

| Level | What it is |
|---|---|
| Static | `static_assert`s on layouts; `tools/extract_rsrc.py check` compares the resources with the original's; `../tools/win10/audit_imports.py` (`dwmredir_audit`) checks every import on each build it is for; `tools/check_coverage.py` lists any original function no `/src` comment names |
| Host | `tests/WindowTests.cpp` runs our manager over fake imports and a fake client: OpenDWM's own messages and attributes (desktop switch, cloaked, DComp targets, shared thumbnails, the Flip3D policy, accent policies) and the fixes (item 15: blur behind reaches the client), each test with its own expectations. `MrowTests` covers the rows shared between threads |
| Session tapes | Real sessions recorded on the Windows 7 VM by a proxy DLL in front of the genuine one (`tools/vmprobe/dwmtape.cpp`, format `tests/TapeSpec.h`), read by `tools/tapedump.py`. They document what win32k sends; no test replays them. Tapes are generated, not committed |
| Windows 7 VM | Scripted sessions on both DLLs: GDI windows, DX clients (D3D9, D3D9Ex flip ex, D3D10.1, D3D11) with frame numbers decoded from screenshots, Alt+PrintScreen compared pixel by pixel, a soak with GDI and DX together, and a long session across lock, theme changes, ghosts, hibernate, logoff and reboot (`tools/vmprobe/`) |

## Differences from the original

The intended differences are four fixes, items 2, 13, 14 and 15 of `docs/dwmredir.md` §11, each marked `// BUG FIX` in `/src`: a timing query that reads 64 GB past an array, a freed ring kept after a failed destroy, a null ring read by a blt update, and blur behind that never reached udwm's copy of the surface (item 15, `Item15_BlurBehindReachesTheClient`). The original's other oddities are kept; §11 says for each why. `// PORT10:` marks what Windows 10 needs.

## Documentation

- `docs/plan.md`: the layers, what each one proved, and what it did not.
- `docs/dwmredir.md`: the place of dwmredir in the stack, startup and shutdown, threads and locks, the message table, the shadow's lifecycle and the event grammar, resource ownership, the content paths, pacing, the contracts, ETW, the known bugs, what the VM cannot show, and the session tapes.
- `docs/<Class>.md`: one file per class, with layouts and every method's address. `docs/Globals.md` has the free functions and globals.
- `AGENTS.md`: conventions and tooling (imported by `CLAUDE.md` and `GEMINI.md`).

Addresses in `/src` comments and in the docs are IDA addresses of the original, at image base `0x7FF71980000`.
