# CSynchronizableHandle

A kernel handle that can be waited on, closed by the destructor. Base of `CEventHandle`. No vtable. The same class as
`../dwm/docs/CSynchronizableHandle.md`, compiled separately; this binary has no `SignalAndWait`. `src/CSynchronizableHandle.cpp` (layer 2).

**Size:** 8 bytes. `+0x00 HANDLE m_h`.

| Method | Address | Behaviour |
|---|---|---|
| `CSynchronizableHandle(h)` | `0x7FF70F62F60` | Stores NULL whatever `h` (LTCG: every caller passes NULL). Ours stores `h`, which the tests use |
| `~CSynchronizableHandle` | `0x7FF70F630C0` | `Close` |
| `Close` | `0x7FF70F630C8` | `CloseHandle` when set, then null |
| `Wait(ms)` | `0x7FF70F630F0` | `ProcessWaitResult(WaitForSingleObject(m_h, ms))`. The timeout is real here (`DwmpStartupViaUserInit` passes its argument) |
| `ProcessWaitResult(result)` | `0x7FF70F63114` | See below |

| Result | HRESULT | Check |
|---|---|---|
| `WAIT_ABANDONED` | `0x10000080`, a success code | |
| `WAIT_TIMEOUT` | `0x80070102` | flags 5, line `0x38` |
| `WAIT_FAILED` | the last error: `0x8007xxxx` for a positive code, the value itself otherwise; checked only if it failed, so no last error gives `S_OK` | flags 5, line `0x34` |
| Anything else | `S_OK` | |

The only user is `DwmpStartupViaUserInit` (#115), through `CEventHandle`. `Diff_SynchronizableHandleWait` compares every result row,
the capture records and the `CloseHandle` calls with the original.

Open questions: none.
