# CSynchronizableHandle

A kernel handle that can be waited on, closed by the destructor. Base of `CEventHandle`, `CMutexHandle`, `CThreadHandle` and `CProcessHandle`. No vtable.

**Size:** 8 bytes. `+0x00 HANDLE m_h`.

| Method | Address | Behaviour |
|---|---|---|
| `CSynchronizableHandle(h)` | `0x100001C40` | |
| `~CSynchronizableHandle` | `0x100001B00` | `Close` |
| `Close` | `0x100001B10` | `CloseHandle` when set, then null |
| `Wait(ms)` | `0x100001BC4` | The original ignores `ms` and uses `INFINITE`, which is what callers pass. Ours passes it on, which the tests use |
| `SignalAndWait(h, ms)` | `0x1000105D4` | `E_HANDLE` at line `0x50` for a null `h`. Otherwise `SignalObjectAndWait(h, m_h, ms, FALSE)` |
| `ProcessWaitResult(result)` | `0x100001BEC` | See below |

| Result | HRESULT | Line |
|---|---|---|
| `WAIT_ABANDONED` | `0x10000080`, a success code | |
| `WAIT_TIMEOUT` | `0x80070102` | `0x38` |
| `WAIT_FAILED` | `HRESULT_FROM_WIN32(GetLastError())`, checked only if it failed, so no last error gives `S_OK` | `0x34` |
| Anything else | `S_OK` | |

`WAIT_ABANDONED` passing `SUCCEEDED` matters to whoever holds `s_hMutexWait` (layer 6).

The subclasses' failures use `HrFromLastError()` (`src/Instrumentation.h`): the same conversion, with `MILERR_WIN32ERROR` (`0x88980003`) when there is no last error. `ProcessWaitResult` does not do that substitution.

Open questions: none.
