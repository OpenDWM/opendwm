# CProcessHandle

A process. Base: `CSynchronizableHandle`. Size 8.

| Method | Address | Behaviour | Line |
|---|---|---|---|
| `CProcessHandle(h)` | `0x1000106A0` | The original passes null whatever it is given, which is what callers pass | |
| `Open(pid, access)` | `0x1000106C0` | `OpenProcess(access, FALSE, pid)`. The original has `PROCESS_QUERY_LIMITED_INFORMATION` (`0x1000`) built in. `E_ACCESSDENIED` and `E_INVALIDARG` are expected failures, in the check's list: the process may have gone | `0x12C` |

Used by `CDwmAppHost` for the `DwmEnableComposition` caller's name in the event log.

Open questions: none.
