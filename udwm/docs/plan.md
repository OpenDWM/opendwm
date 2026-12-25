# udwm: re-implementation plan

**Status: every layer is done** (2026-10-16; open questions resolved 2026-10-17). No `// STUB (` is left, and
`tools/check_coverage.py` reports no missing function. Later work is in the root plans (`../../docs/win10-plan.md` and the
plans it names). The unabridged log is in `../../../opendwm-backups/2026-12-23-plans/udwm/`.

Open items: `../../docs/open.md`.

## Principles

- **The class doc is the source of truth** for a layout. When the code shows it is wrong, fix it in the same change.
- **Layout first:** the header with every documented offset, the virtual methods in order and `static_assert`s, then the
  bodies.
- **Traceability:** the original address above every function, and the original source line in error checks
  (`MilInstrumentationCheckHR`'s `line`).
- **Known bugs** are listed in `udwm.md` §16 and fixed with `// BUG FIX (udwm.md §16.n)`. What users see otherwise stays.

## Testing

| Level | What it is |
|---|---|
| Static | The DLL builds, the `static_assert`s hold, `dumpbin /imports` shows `msvcrt.dll` and system DLLs only |
| Host tests | `udwm_tests.exe`: the DLL's objects over a fake dwmcore, dwmredir and user32 that record calls. `UDWM_TEST_STARTUP=1` adds the full startup and shutdown, which registers the Win+Tab hotkeys |
| Windows 7 VM | `tools/vmprobe/`: `layer6probe` (thumbnails, transitions), `layer7probe` (Peek, Flip3D, Snap, magnifier; `stress <n>`) |

## Layers

Each layer calls only into those below it.

| Layer | What | Outcome |
|---|---|---|
| 0 | Build skeleton | done |
| 1 | Runtime: heap, instrumentation, math, colour, timelines | done |
| 2 | MIL resources, render instructions, bitmaps, glyphs | done; bugs §16.4, §16.7 |
| 3 | The visual tree: `CVisual` and the visuals without window state | done; §16.5 turned out not to be a bug |
| 4 | `CDesktopManager`, `CWindowData`, `CWindowList`, the exports | done; §16.1, §16.10-§16.15 |
| 5 | `CTopLevelWindow`: frames, glass, caption | done; §16.3 |
| 6 | Thumbnails, iconic bitmaps, snapshots, window transitions | done; matches the original on the VM; §16.2, §16.8, §16.16, §16.17 |
| 7 | Peek, Flip3D, Snap, magnifier, telemetry | done; matches the original on the VM; §16.6, §16.9, §16.18-§16.21 |
| 8 | Completion: coverage, delay loads, stress | done; under stress, handles and memory match the original's |

## Findings worth keeping

- The window list runs **bottom to top**.
- `CWindowList::HitTestQuery` answers -2 (`HTERROR`) for "not handled", not `HTTRANSPARENT`.
- Style bit 0x2 is the **tool-window** frame and 0x4 the normal frame.
- Thumbnail ids carry the process id in their high DWORD.
- The sync dispatcher checks exact message sizes; `src/DwmMessages.h` asserts them.
- A test fixture must clear `CDesktopManager::m_pWindowList` before it releases `CFlip3D`, whose destructor walks the list.
