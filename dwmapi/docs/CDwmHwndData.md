# CDwmHwndData

What dwmapi remembers about a window of the calling process between two API calls: the frame margins, whether presents are
queued, and the window's DX blt event. One element per window, in an ntdll generic table keyed by HWND; the table and the WinEvent
hook that empties it are static members. `src/CDwmHwndData.h`, `src/CDwmHwndData.cpp` (layer 6).

## Purpose and users

| Field | Written by | Read by |
|---|---|---|
| `m_margins` | `DwmExtendFrameIntoClientArea` (#135), on the DWM's success | `DwmDefWindowProc` (#116): the top margin bounds the caption-button hit test |
| `m_fQueuedPresent` | `DwmSetPresentParameters` (#151), on success: `fQueue != 0` | `DwmpDxGetWindowSharedSurface` (#100: never local when set), `DwmpDxUpdateWindowSharedSurface` (#101: no `DwmHintDxUpdate` when set) |
| `m_hDxBltEvent`, `m_ullDxBltEventId` | `CreateDxBltEvent`, through `UpdateDxBltEvent` (#100 with flag 1) | #100 (the id is handed out; the event is waited on for 30 ms when already armed for the surface) |
| `m_ullDxUpdateId` | `UpdateDxBltEvent`: the surface the event was last armed for | #100 |

Elements are created by `InsertElement` (#135, #151, `UpdateDxBltEvent`) and removed only by the WinEvent callback when the window is
destroyed. The table is emptied at a FreeLibrary's detach by its `atexit` destructor (the events are not closed then).

## Layout

No base class, no vtable. An element is `0x40` bytes (`0x38` in the original) (`static_assert`s in `src/CDwmHwndData.cpp`):

| Offset | Type | Name | Meaning |
|---|---|---|---|
| `+0x00` | `HWND` | `m_hwnd` | The key (`CGenericTableMap<unsigned __int64, CDwmHwndData>` compares it as an unsigned 64-bit value) |
| `+0x08` | `MARGINS` | `m_margins` | The last margins the DWM accepted, as given (not validated) |
| `+0x18` | `bool` | `m_fQueuedPresent` | |
| `+0x19` | | | 7 bytes of padding: **uninitialized** in the original's insert buffer (copied into the element, never read) |
| `+0x20` | `HANDLE` | `m_hDxBltEvent` | `DwmDxBltEvent_<id>`, auto-reset; closed by the WinEvent callback |
| `+0x28` | `ULONGLONG` | `m_ullDxBltEventId` | `(attempt << 32) | (DWORD)hwnd` |
| `+0x30` | `ULONGLONG` | `m_ullDxUpdateId` | |
| `+0x38` | `Platform::ProxySurface *` | `m_pProxySurface` | PORT10, ours: the window's proxy surface on 19041 and later (`Globals.md` §9.1.1); destroyed by the WinEvent callback |

Statics (`.data`):

| Address | Type | Name | Meaning |
|---|---|---|---|
| `0x7FF70F6E048` | `CDwmCS` (`0x28`: a `CRITICAL_SECTION` built by `0x7FF70F61E60`, deleted by `0x7FF70F64150`) | `s_cs` | Guards the table, the hook handle and `SqmVistaBlt`'s once-flags |
| `0x7FF70F6E070` | `CGenericTableMap<unsigned __int64, CDwmHwndData>` (`0x48`: an `RTL_GENERIC_TABLE`; built by `0x7FF70F61ED8`, emptied by `0x7FF70F64110`) | `s_dwmHwndDataMap` | `docs/CGenericTableMap.md` |
| `0x7FF70F6E190` | `HWINEVENTHOOK` | `s_hCleanupHook` | Non-null while the table is not empty (and the hook could be installed) |

The CRT builds `s_cs`, then `g_PortClientWithData`, then `g_PortClient`, then the table (`Globals.md` §1.1). `/src` defines the four
in that order in `src/CApiPortClient.cpp`.

## Methods

Every method except `WinEventCallback` is called with `s_cs` held.

| Address | Method | Behaviour |
|---|---|---|
| `0x7FF70F632F0` | `static FindElement(HWND)` | `RtlLookupElementGenericTable` with a key buffer (the HWND, the rest zero) |
| `0x7FF70F6354C` | `static InsertElement(HWND, CDwmHwndData **)` | `EnsureWindowCleanupHook()` first, **its result ignored**; then `RtlInsertElementGenericTable` of a zeroed element with the key (an existing element is returned as it is). Null: `E_OUTOFMEMORY`, `DoStackCapture` line `0xCA`. The allocation is `0x60` bytes (`0x38` and the table's `0x28`-byte node header) |
| `0x7FF70F633B8` | `static RemoveElement(HWND)` | `RtlDeleteElementGenericTable`; then, if the table is empty (whether or not anything was deleted), `RemoveWindowCleanupHook()`. Returns the delete's BOOLEAN |
| `0x7FF70F635C4` | `static EnsureWindowCleanupHook()` | If no hook: **leaves `s_cs`**, `SetLastError(0)`, `SetWinEventHook(EVENT_OBJECT_DESTROY, EVENT_OBJECT_DESTROY, g_hDwmApiInstance, WinEventCallback, GetCurrentProcessId(), 0, WINEVENT_INCONTEXT)`. Success: re-enters `s_cs`; if another thread installed a hook meanwhile, leaves, `UnhookWinEvent`s its own, re-enters; else stores it. Failure: the last error as an HRESULT (`0x88980003` when none), `DoStackCapture` line `0x3D`, re-enters `s_cs`. Always returns with `s_cs` held |
| `0x7FF70F6362C` | `static RemoveWindowCleanupHook()` | `UnhookWinEvent` and clear, if set |
| `0x7FF70F63344` | `static WinEventCallback(hook, event, hwnd, idObject, ...)` | `EVENT_OBJECT_DESTROY` of `OBJID_WINDOW` only: enters `s_cs`, closes the element's event if it has one, `RemoveElement`, leaves |

## Behaviour worth knowing

- **The hook is in-context** (`WINEVENT_INCONTEXT`, module `g_hDwmApiInstance`), for this process's windows only, so the callback runs on
  the thread that destroys the window, inside `DestroyWindow`. It is installed by whichever thread inserts first and removed when the last
  element goes; nothing removes it at detach.
- **A failed hook does not stop the insert.** The element is stored without a hook, and the next insert tries again; such elements stay
  until a later hook sees the window die.
- **The race in `EnsureWindowCleanupHook`** is resolved in favour of the first hook stored; the loser unhooks its own.
- Elements of windows destroyed while no hook existed stay until process detach.

## Open questions

- The name `CDwmCS` is the symbol's; its constructor and destructor are the static initializer and the `atexit` function.
