# CPortClient, CPortClientRefCounted

The client end of an LPC port. The same class as `../dwm/docs/CPortClient.md` (which documents the class), compiled separately: dwmapi is an
SP1 build. This file records this binary's version, function by function. `src/CPortClient.cpp` (layer 3).

## CPortClient

**Size:** `0x58` bytes, vtable `CPortClient::`vftable'` (slot 0: the deleting destructor `0x7FF70F69D5C`, which frees through
`WPF::g_pProcessHeap`).

| Offset | Type | Name | Meaning |
|---|---|---|---|
| `+0x00` | vtable | | |
| `+0x08` | member pointer | `m_pfnConnectWithName` | `ConnectWithNameNative` |
| `+0x10` | member pointer | `m_pfnSendSimpleAsyncRequest` | `SendSimpleAsyncRequestWow64` |
| `+0x18` | member pointer | `m_pfnSendComplexAsyncRequest` | `SendComplexAsyncRequestWow64` |
| `+0x20` | member pointer | `m_pfnSendComplexSyncRequest` | `SendComplexSyncRequestNative` |
| `+0x28` | `LONG` | `m_fPortDead` | Set (interlocked) by `CheckStatus` |
| `+0x30` | `HANDLE` | `m_hPort` | |
| `+0x38` | `bool` | `m_fOwnsPort` | Set by a successful connect |
| `+0x3C` | `UINT` | `m_cbClientView` | |
| `+0x40` | `HANDLE` | `m_hSection` | |
| `+0x48` | `PORT_VIEW *` | `m_pClientView` | Allocated at the first connect of a client with a view size |
| `+0x50` | `HANDLE` | `m_hHeap` | `GetProcessHeap()` |

| Method | Address | This build |
|---|---|---|
| `CPortClient(cbView, hSection)` | `0x7FF70F622BC` | Both arguments real (the `CApiPortClient`'s section size and handle; 0 and NULL on the stack clients). `GetProcessHeap`, `IsWow64Process(GetCurrentProcess())`, and the same four functions on both paths |
| `~CPortClient` | `0x7FF70F61FF4` | `Disconnect`, then `HeapFree` of the view |
| `ConnectWithName(port, info)` | `0x7FF70F62354` | Passes NULL as the connection information whatever `info` (every caller passes NULL) |
| `ConnectWithNameNative` | `0x7FF70F62064` | QoS 12 / identification / dynamic / effective only. Information, if any, copied by an inlined `StringCchCopyW` into 94 characters (line `0xF5`). View: `PORT_VIEW{48, hSection, 0, cbView}`, passed only when it has a section (allocation failure: line `0x102`). `NtConnectPort` failure: line `0x113`. Server view, max length out: NULL. Ours splits off the connect, after the copy of the string, as `ConnectWithInfo` |
| `ConnectWithInfo(port, info, &cb)` | (ours) | The OpenDWM protocol hello's connect (`../../docs/protocol.md`): `ConnectWithNameNative`'s connect with binary information, which the server may answer over; on success `cb` bytes of the answer are in `info` |
| `Disconnect` | `0x7FF70F62028` | Closes an owned port; clears `m_fPortDead` and `m_hPort` |
| `IsConnected` | `0x7FF70F616E0` | A dead port is dropped first |
| `CheckStatus(status)` | `0x7FF70F61720` | `0xC0000037` or `0xC0000253` marks the port dead |
| `SendSimpleAsyncRequest(id)` | `0x7FF70F62EC4` | Sends id 3 whatever `id` (LTCG: its only caller is `DwmpStartupViaUserInit`) |
| `SendSimpleAsyncRequestWow64` | `0x7FF70F62EE0` | A zeroed 48-byte message, `DataLength` 8, `TotalLength` 48; line `0x31` |
| `SendComplexAsyncRequest` | `0x7FF70F63900` | Dispatch |
| `SendComplexAsyncRequestWow64` | `0x7FF70F63700` | NULL data: `E_HANDLE` (line `0x5C`). `HeapAlloc(HEAP_ZERO_MEMORY, cb + 48)` (line `0x5F`), the 512-byte assert, `NtRequestPort` (line `0x69`) |
| `SendComplexSyncRequest` | `0x7FF70F615EC` | Dispatch |
| `SendComplexSyncRequestNative` | `0x7FF70F61368` | `dwmapi.md` §3.4. Lines `0xA8`, `0xB2`, `0xBA` |

Every check uses flags 1 and `MILINSTRUMENTATIONHRESULTLIST` (`0x7FF70F6BB30`, 8 statuses as `0xD...` HRESULTs). An NTSTATUS becomes an
HRESULT by `| 0x10000000`.

## CPortClientRefCounted

`CPortClient` and a reference count: `+0x58 LONG m_cRef`, `0x60` bytes, vtable `CPortClientRefCounted::`vftable'` (slot 0: the deleting
destructor `0x7FF70F62620`). Created by `CApiPortClient::EnsureConnected` with one reference. `AddRef` and `Release` are inlined in the
original (`_InterlockedAdd`, `_InterlockedExchangeAdd(-1) == 1` then slot 0 with flag 1).

## Observed on Windows 10's LPC (host tests)

- A message over the port's 512-byte maximum is refused with `0xC000002F` (`0xD000002F`, not translated) after the assert.
- A server that closes its ports while a sync request waits gives the client `STATUS_LPC_REPLY_LOST` (`0xD0000253` after `CheckStatus`):
  `CApiPortClient` does not retry it. A server that died between two calls gives `STATUS_PORT_DISCONNECTED`, which is retried.
- The server sees a `PORT_VIEW` of `0x13C` bytes as a `REMOTE_PORT_VIEW` of `0x1000` (rounded to a page).

Open questions: none.
