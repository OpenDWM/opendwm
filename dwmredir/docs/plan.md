# dwmredir.dll: re-implementation plan

**Status: every layer is done** (2026-11-06): every function of the original is in `/src`, with no stub and all 138
imports. Later work is in the root plans (`../../docs/win10-plan.md` and the plans it names). The unabridged log is in
`../../../opendwm-backups/2026-12-23-plans/dwmredir/`.

Open items: `../../docs/open.md`.

## What this binary is

dwmcore answers *how do we draw*, udwm *what should the scene look like*, and `dwm.exe` *when should any of this run*.
dwmredir answers the question they assume is settled: **what is true of the windows right now, in terms the compositor can
use?** It is a translator with memory, between win32k's stream of facts and MIL's handles and batches:

```
f(shadow, event) -> shadow', effects
```

It computes almost nothing. The hard part is **state over time**: a tree of windows that only a history can reach.

The binary has six concerns. They cut across the classes, `CMilWindowContext` above all, so the layers follow the concerns
and not the class list:

| Concern | Question it answers | Where |
|---|---|---|
| **Gateway** | Who may say what? | `DwmRedirectionManagerDispatchMessage`, the four `DwmProcess*`, `CWin32Redirection` |
| **Shadow** | What does the window system look like? | The tables and tree in `CMilWindowManager`, the attributes in `CMilWindowContext` |
| **Projection** | What must the compositor hold to show that? | `Refresh*`, `Ensure*`, `SetGDISpriteImage`, `DuceHelper` |
| **Content** | Where do the pixels come from? | `CreateSurface`, `CDxSharedHandleManager`, `DxBindSwapChain`, the `SFM*` calls |
| **Cadence** | When has something taken effect? | `AsyncFlushQueue`, `WaitForMultipleObjects`, the write-to-screen queue, MROW rows, MMCSS |
| **Publication** | What is udwm told? | `IDwmRedirectionClient`, `IDwmWindow` |

What follows from the code:

- **A message is a transaction.** After any handled message the dispatcher calls the client's `UpdateScene`.
- **Failures are silent, and nothing resynchronises.** The `CWin32Redirection` handlers return `void`, because win32k is
  not waiting for an answer to them. The next message about that window arrives anyway, so how far a handler gets before
  it stops matters.
- **Identity:** a context is reached through two tables, HWND and HSPRITE, and can be in either or both. On Windows 7 a
  sprite dies before its window, and most sprites are never destroyed by message.
- **Notifications carry no data.** udwm calls getters *inside* the callback, so the order of a field write and its
  notification matters.
- **Commits are part of the protocol.** dwmredir's channel is a sibling of udwm's, and the two channels' batches reach the
  compositor separately.
- **There are three clocks:**
  - *message order*, serial on `dwm.exe`'s port thread;
  - *batch order*, when the compositor's partition thread takes a commit;
  - *present order*, the frames of DX clients.

  The Cadence code exists because these drift. Bugs there depend on timing.
- **GDI updates do not pass through dwmredir on the console.** win32k puts dirt on a kernel queue that dwmcore reads.
  `0x40000004` comes only for remote sessions and write-to-screen sprites.

The message table is in `dwmredir.md` §4, and the order in which messages can come in §5.

## Principles

- **The class doc is the source of truth** for a layout; fix it in the same change as the code.
- **Partial effects are behaviour:** keep the point where a handler stops on failure, unless it is listed as a bug.
- **A sync message always gets a reply,** or its sender blocks: win32k, for a kernel message.
- **Traceability:** the original address above every function, and the original source line in error checks.
- **Known bugs** are in `dwmredir.md` §11, fixed with `// BUG FIX (dwmredir.md §11.m)` or kept with the reason.

## Testing

| Level | What it is |
|---|---|
| Static | `static_assert`s; the CTests compare the resources and check every import on each build |
| Host tests | `dwmredir_tests.exe`. `tests/WindowTests.cpp` runs the manager and the gateway with fake imports and a fake client, with expectations of its own |
| Session tapes | `tools/vmprobe/dwmtape.cpp`, a recording proxy, writes what a real Windows 7 session sends and answers. The format is `tests/TapeSpec.h`; read one with `tools/tapedump.py`. Tapes are in `tests/tapes/`, not committed |
| Windows 7 VM | The whole stack (`../../tools/win10/win7stack.cmd`) under the drivers of `tools/vmprobe/` |

**Until 2026-12-09** the tests compared this module with the original (`OrigDwmredir`). They found real bugs in code
written from the pseudocode (layers 4 and 5), and nothing during the Windows 10 port; one kept a bug (`dwmredir.md` §11,
item 15). They were removed. What they covered, with no difference left:

| Layer | What was compared |
|---|---|
| 2, 3 | Containers, MROW rows, ETW writers; every `DuceHelper` command with every call failing in turn |
| 4 | The gateway over every id, sender and length; start and stop at every failure position; the flush protocol against a stepped fake compositor |
| 5, 6 | Generated histories of windows, sprites and content, with failures injected and the history going on |
| 7, 8 | The shared surface ring with 1 to 3 buffers against a fake flip chain; every content path and the changes between them; the timing arithmetic |
| 9 | `SnapshotWindow` |
| Tapes | Five real sessions (GDI, hibernate, DX) replayed call for call |

## Layers

### Layer 0: the map

What had to be known before the first line of source. It is now in `dwmredir.md`.

| Step | What |
|---|---|
| 1-4 | `tools/`, `dwmredir.md`, the event grammar (§5), the contract layouts (§9) |
| 5 | The message ids across modules (`tools/msgids.py`), and the content paths (§7). dwmredir's `FlipChain` resource is *not* the D3D9Ex flip model: that is `DxFlipModelSurface` |
| 6, 7 | What the VM cannot show (§12), and the test harness |
| 8 | The tape: `dwmtape.cpp`, recorded with `dwmtapesession.sh` |

### Layers 1 to 9

Each layer calls only into those below it.

| Layer | What | Outcome, and its VM driver |
|---|---|---|
| 1 | Build skeleton; resources generated by `tools/extract_rsrc.py` | done |
| 2 | Runtime: heap, instrumentation, ETW, containers, MROW | done |
| 3 | The vocabulary: `DuceHelper` | done |
| 4 | The empty manager: gateway, lifetime, back channel, flush, scheduling | done; `dwmtapehibernate.sh` |
| 5 | The shadow: tables, tree, attributes, publication | done |
| 6 | GDI content, and the first Windows 7 run | done. Screenshots differ from the original's only in clocks and counters; 30 minutes without a trend. `dwmwin.cpp`, `dwmredirsession.sh` |
| 7 | DX: the shared surface ring | done. D3D9, D3D10.1 and D3D11 windows without a torn or stale frame, also over 1,000 resizes and an adapter restart. `dwmdx.cpp`, `dwmdxsession.sh`, `dwmdxtape.sh` |
| 8 | DX: flip model, blt, timing, present parameters, logical surfaces | done. D3D9Ex FlipEx presents and `DwmFlush` paces, as with the original. `dwmdx.cpp`; item numbers below |
| 9 | `SnapshotWindow` (Alt+PrintScreen), completion, soak | done. The snapshot is pixel-identical; lock, theme changes, four hibernates, logoff and reboot with DX running. `dwmsoak9.sh`, `dwmlong9.sh` |

Bugs fixed here (`dwmredir.md` §11): item 2 (a window's timing sums frames it never recorded and crashes `dwm.exe`), item 13
(a failed ring destruction is freed twice), item 14 (a blt update without a ring).

## Findings worth keeping

- **`pView` is `0x8` for a kernel message:** not null, and not a pointer.
- `InitializePartitionManager`'s second argument is `CompositionInfo+0x18`, the session event. Hex-Rays drops it.
- `CompositionTarget_CaptureBits` can return `S_OK` for a failed capture; its caller must read the capture's own result.
- Heap addresses are reused without a notification, so never identify a window by its context's address.
- Three sync commands write through pointers in the flush that follows them: the ring's init,
  `FlipChain_SetPresentParameters` and `FlipChain_GetCompositionTimingInfo`.
- **On the VM:** run `win7stack.cmd` and `dwmredirswap.cmd` as separate steps; chained with `&`, the swaps did not take
  effect. A resume from hibernate locks the session. Alt alone puts a window in its menu loop.

## Remote sessions

Windows 7's remoting (`IsCrossMachineChannel`, marshal type 3, `DirtySprite` with dirty rectangles) composes on the client.
It is implemented like the rest, but composing that way is not a goal and has never been run. OpenDWM composes remote
sessions on the server instead (`../../docs/rdp-plan.md`).
