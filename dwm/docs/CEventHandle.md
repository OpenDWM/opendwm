# CEventHandle

An event. Base: `CSynchronizableHandle`. Size 8. See that file for the shared behaviour.

| Method | Address | Behaviour | Line |
|---|---|---|---|
| `Create(fManual, fInitial, name)` | `0x1000043C0` | `SetLastError(0)`, `CreateEventW`. The original has `FALSE, FALSE, NULL` built in, which is what all callers pass | `0x72` |
| `Open(name, access)` | `0x100005D80` | `OpenEventW`. The original has `L"DwmStartupEvent"` and `EVENT_MODIFY_STATE` built in. `ERROR_FILE_NOT_FOUND` is an expected failure: it is in the check's list, so it does not count as an instrumentation failure | `0x88` |
| `Set` | `0x100010630` | `SetEvent` | `0x99` |

Used by `CDwmAppHost` (the wait handles) and `CSessionPort::InitializeSessionPort` (the startup event).

Open questions: none.
