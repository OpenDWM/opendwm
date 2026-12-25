# CEventHandle

An event, as `CSynchronizableHandle` (no fields of its own, 8 bytes). `src/CEventHandle.cpp` (layer 2). This binary has only `Create`.

| Method | Address | Behaviour |
|---|---|---|
| `Create(fManualReset, fInitialState, pszName)` | `0x7FF70F62F70` | `SetLastError(0)`, `CreateEventW(NULL, FALSE, FALSE, L"DwmStartupEvent")`: the three arguments are built in (LTCG), the only caller's (`DwmpStartupViaUserInit`). Ours passes them on. Failure: the last error as an HRESULT, `MILERR_WIN32ERROR` (`0x88980003`) when there is none, checked with flags 5, line `0x72`. An existing event is opened (success) |

`DwmStartupEvent` is auto-reset and created unsignalled; the DWM sets it when it has started (`../dwm/docs/dwm.md`).

Open questions: none.
