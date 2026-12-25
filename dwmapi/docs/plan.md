# dwmapi.dll: re-implementation plan

**Status: every layer is done** (2026-11-07). `check_coverage.py` reports 0 missing and there are no stubs of Windows 7's
exports. The later builds' exports that are still stubbed are in `../../docs/dwmapi-stubs-plan.md`; other later work is in
`../../docs/win10-plan.md` and the plans it names. The unabridged log is in
`../../../opendwm-backups/2026-12-23-plans/dwmapi/`.

Open items: `../../docs/open.md`.

## What this binary is

`dwmapi.dll` is the stack's front door. It holds almost no state, and nearly all of its code turns one representation into
another: a caller's arguments into a request, and the answer into the caller's `HRESULT` and out-parameters. A function is
right when what crosses the boundary is right.

| Channel | Mechanism | Who answers |
|---|---|---|
| **Port** | LPC to the session port of `dwm.exe`, found through `\UxSmsApiPort`. Bulk data goes in an extra-data section | `dwm.exe`, udwm, dwmredir |
| **win32k** | Private user32 and gdi32 entry points | The kernel's copy of the DWM's state |
| **Local** | Registry, WinSAT data, arithmetic | The caller's own process |

- **Many small translators on one small engine** (`CApiPortClient`, `CPortClient`).
- **Surviving a restart of `dwm.exe` is the engine's main feature.** A send that fails with `0xD0000037` reconnects and
  retries once. A server that dies *during* a sync request gives `STATUS_LPC_REPLY_LOST`, which is not retried.
- **Callers are not only applications.** The NONAME ordinals are used by `dwm.exe`, explorer, the D3D and DXGI runtimes and
  others, so the ordinal table is a contract (`dwmapi.md` §2).
- **It runs inside every caller.** Nothing may block or load at attach or detach beyond what the original does. A bug here
  shows up in explorer, not in `dwm.exe`.

## Principles

- **`dwmapi.md` and `Globals.md` are the source of truth** for layouts; fix them in the same change as the code.
- **One engine, many rows.** APIs share a shape, so they share test machinery (`tests/ApiDiff`). A new API costs a row
  (arguments, scripted reply, expected result), not a test file.
- **A change to a payload is a protocol change:** both sides change at once, and the OpenDWM protocol version rises
  (`../../docs/protocol.md`).
- **Traceability:** the original address and `// #nnn` above every export, and the original source line in error checks.
- **Known bugs** are listed in `dwmapi.md` §12, with the reason for each that is kept.
- **`/OPT:NOICF`:** folding would give exports with the same code one address, an alias the original does not have.

## Testing

| Level | What it is |
|---|---|
| Static | `static_assert`s; the CTests check the exports (`tools/gen_portable_exports.py --dll`), the resources and the imports |
| Host tests | `dwmapi_tests.exe`, the DLL's objects over fakes that record every call into one ordered trace (`tests/Fakes`, `tests/WindowFakes`). Any call can be made to fail |
| Fake DWM (layer 3) | `tests/FakeDwm.cpp`: real LPC servers in the test process, which answer from a script, refuse, die and come back |
| Differential | `tests/OrigDwmapi` maps the original at its preferred base and resolves its imports to the same fakes |
| Windows 7 VM, app-local | Our DLL beside `tools/vmprobe/dwmapiprobe.cpp`, which calls every export. Start it with `vmrun -interactive`, or it is not on the composed desktop |
| Windows 7 VM, system-wide | `tools/vmprobe/dwmapiswap.cmd`, on our stack |

**Since 2026-12-09** only layer 4's differential tests are left: the exports that answer from win32k or from this process
alone, as applications see them. Those of layers 2, 3, 5, 6 and 7 compared internals and the messages to our own dwm.exe.
They found nothing during the Windows 10 port, and needed an exception whenever our protocol changed.

## Layers

Each layer calls only into those below it.

### Layer 0: the map

| Step | What |
|---|---|
| 1-3 | `tools/`, the export table and the importers of every private ordinal, `dwmapi.md` |
| 4 | The message table, both families (`0x4000xxxx`, `0x8000xxxx`), traced from both ends (`tools/msgids.py`). Every `0x8000xxxx` id goes to dwmredir |
| 5 | The oracle: `dwmapiprobe` and its ETW sequence, identical in three runs on the genuine stack apart from window handles (`dwmapietwdiff.py`) |

### Layers 1 to 8

| Layer | What | Outcome |
|---|---|---|
| 1 | Build skeleton, the export table, retired ordinals | done; `dwmapiload.cpp` proves on the VM that every import resolves |
| 2 | Runtime: heap, instrumentation, ETW, handles, registry | done |
| 3 | The connection | done, on real LPC |
| 4 | What answers from win32k or this process: attributes, assessment, colorization, iconic size | done, compared exhaustively |
| 5 | Requests and replies: thumbnails, composition, timing | done; the probe matches the genuine DLL's on the VM |
| 6 | Per-window state and bulk data: frame, blur, caption buttons, iconic bitmaps | done |
| 7 | DX redirection | done; D3D9, D3D10.1 and D3D9Ex clients present through it |
| 8 | System-wide, completion | done. The VM boots, composes and survives a killed `dwm.exe` with clients running; 30 minutes without a handle or memory trend |

## Findings worth keeping

- `g_fEnableRedirectionCurrent` starts at 1 in the original, so a process's first #130 does nothing and its first #129
  turns composition off.
- The ETW Stop events of #100, #101 and #133 dereference out-pointers, so a null one crashes the caller only while the
  provider is traced (`dwmapi.md` §12.1).
- `Dwm{Get,Set}WindowAttribute` return `S_OK` when win32k fails without a last error (`dwmapi.md` §7.5).
- A module that a process still holds must be renamed before a new one is copied over it.

## Open decisions

None is open. Decided:

- **The `\UxSmsApiPort` name in tests** (layer 3): it stays a literal. The tests shim `NtConnectPort` on both sides and
  redirect that one name to the fake uxsms, so `/src` has no seam and ctest needs no elevation.
- **The 32-bit DLL is out of scope.** Windows' own x86 `dwmapi.dll` is a client of our `dwm.exe` like any other.
