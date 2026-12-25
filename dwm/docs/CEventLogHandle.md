# CEventLogHandle

An event source. No base and no vtable: it is not a `CSynchronizableHandle`, because it cannot be waited on and is released by `DeregisterEventSource`.

**Size:** 8 bytes. `+0x00 HANDLE m_h`.

| Method | Address | Behaviour |
|---|---|---|
| `CEventLogHandle` | `0x100007B00` | |
| `~CEventLogHandle` | `0x100007DB0` | `DeregisterEventSource` when set, then null |
| `RegisterSource(name)` | `0x100007B10` | `RegisterEventSourceW(NULL, name)`. The original has `L"Desktop Window Manager"` built in |
| `Report(type, id, cStrings, rgpsz)` | `0x100007B50` | `ReportEventW(m_h, type, 0, id, NULL, cStrings, 0, rgpsz, NULL)` |

Unlike the other handles, neither calls `SetLastError(0)`, neither instruments a failure, and the HRESULT has no `MILERR_WIN32ERROR` substitution. The event ids are `dwm.md` §6.

Open questions: none.
