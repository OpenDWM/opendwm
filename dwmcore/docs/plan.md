# dwmcore.dll: re-implementation plan

**Status: every layer is done** (2026-10-31). `check_coverage.py` reports 0 missing. Later work is in the root plans
(`../../docs/win10-plan.md` and the plans it names). The unabridged log is in
`../../../opendwm-backups/2026-12-23-plans/dwmcore/`.

Open items: `../../docs/open.md`.

## Principles

- **The class doc is the source of truth** for a layout; fix it in the same change as the code.
- **The MIL protocol is a contract between our modules** (`dwmcore.md` §4, §5, §9): opcodes, command sizes, resource types,
  packets, `MIL_MESSAGE`, `_DWM_TIMING_INFO_EX`. It started as the original's and is OpenDWM's since 2026-11-14.
- **Numeric behaviour stays:** float or double, rounding, NaN, and the order of floating-point expressions.
- **Traceability:** the original address above every function, and the original source line in error checks.
- **Known bugs** are listed in `dwmcore.md` §16 and fixed with `// BUG FIX (dwmcore.md §16.n)`.
- **Shader blobs and data tables are generated** from the original (`tools/extract_rsrc.py`, `tools/gen_*.py`), never
  retyped. `src/res/` is not committed.

## Testing

| Level | What it is |
|---|---|
| Static | `static_assert`s; exports, imports and resources checked by the CTests |
| Host tests | `dwmcore_tests.exe`: the DLL's objects, with D3D10.1 on WARP. `tests/ServerHarness.h` replays MIL batches into a composition |
| Differential | `tests/OrigDwmcore` maps the original DLL by hand. Its functions are called by address with the same inputs and the results compared bit for bit |
| Windows 7 VM | `tools/vmprobe/`: `scenebench` plays 16 scripted scenes through a DLL's exports and `scenecompare.py` compares two runs; `dwmscene` and `dwmdrive` show and drive a fixed desktop; `heapwatch` traces allocations |

**Since 2026-12-09** the differential tests compare only what is drawn: matrices, geometry, tessellation, shapes, pixel
formats and conversions, bitmaps, brushes, gradients, palettes, glyphs, the vertex builders, the pipeline and the blur
samples, and the extended `VISUAL_SETOFFSET` against Windows 7's form. The comparisons of internals (scheduler state,
containers, ETW writers, error mapping, the MIL protocol) were removed.

`cmake -DDWMCORE_TRACE=ON` logs every failed check to `C:\dwmcore_test\trace.txt` on the VM.

## Layers

Each layer calls only into those below it. Bug numbers are `dwmcore.md`'s.

| Layer | What | Outcome |
|---|---|---|
| 0 | Build skeleton, resources, the differential loader | done |
| 1 | Runtime: heap, instrumentation, containers, math, pixel formats | done; §16.2 |
| 2 | Geometry: scanner, tessellator, boolean operations, dirty regions, coverage | done, bit-exact |
| 3 | CPU imaging: bitmaps, conversion, palettes, gradients, glyph coverage | done, bit-exact; §16.4 |
| 4 | Channels, transports, handle tables, the client exports | done; §16.11-§16.15 |
| 5 | The resource graph and the command dispatcher | done; §16.1, §16.18-§16.20 |
| 6 | Partitions, scheduling, timing | done; §16.24 |
| 7a | The D3D device layer | done |
| 7b | Pipeline, shaders, colour sources, glyphs, blur | done; pixels identical to the original's on WARP |
| 8 | Render targets, displays, swap chains | done; §16.5 is not a bug |
| 9 | The render pass | done; 38 of 38 scene images identical to the original's on the VM |
| 10 | Redirected windows, the first Windows 7 run | done; the scene differs from the original's by 2 pixels |
| 11 | ETW, SQM, completion | done |

## Findings worth keeping

- `EnumDisplayDevicesW` takes the undocumented flag 2, which gives `StateFlags & 0x800000` (`CDisplaySet.md`).
- A burst of 101 `PROCESSDEFERREDTOKENS` events is a race that the original has too: a DX present can arrive before the
  batch with its `NotifyDxUpdate`, and its token is retried until 100 attempts run out.
- A server in a test must end with `CComposition::CleanupOnShutdown`, or the 32 resource cache indices run out.
- `sinf`, `cosf` and `logf` come from msvcrt in the DLL and from the UCRT in the tests, so a comparison can differ in the
  last bit.
- On the Windows 7 VM check which `uDWM.dll` is installed before calling a run "original": an earlier series of runs used
  ours by mistake.
