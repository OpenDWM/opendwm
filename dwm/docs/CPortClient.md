# CPortClient

The client end of an LPC port. It has two uses: a connection to `\UxSmsApiPort` (`CDwmAppHost::s_ServicePort`), and a borrowed handle to this process's own port, which is how other threads hand work to the port thread (`CRedirectionState`'s member, and the stack objects in `NotifySettingsChange`, `NotifyPolicyChange` and `StopPortThread`).

**Size:** `0x58`. **Vtable** `0x100014970`: the deleting destructor (`0x100010A40`), which frees through the process heap.

| Offset | Type | Name | Meaning |
|---|---|---|---|
| `+0x08` | member pointer | `m_pfnConnectWithName` | |
| `+0x10` | member pointer | `m_pfnSendSimpleAsyncRequest` | |
| `+0x18` | member pointer | `m_pfnSendComplexAsyncRequest` | |
| `+0x20` | member pointer | `m_pfnSendComplexSyncRequest` | |
| `+0x28` | `LONG` | `m_fPortDead` | Set by `CheckStatus` |
| `+0x30` | `HANDLE` | `m_hPort` | |
| `+0x38` | `bool` | `m_fOwnsPort` | True after `ConnectWithName`; `ConnectWithPort` borrows |
| `+0x3C` | `UINT` | `m_cbClientView` | 0 in every use |
| `+0x40` | `HANDLE` | `m_hSection` | Null in every use |
| `+0x48` | `PORT_VIEW *` | `m_pClientView` | Allocated only with a view size |
| `+0x50` | `HANDLE` | `m_hHeap` | `GetProcessHeap()`. This class uses `HeapAlloc` directly, not `WPF::g_pProcessHeap` |

**Native and Wow64.** The constructor calls `IsWow64Process` and stores the same four functions on both paths, because on x64 the two families compile to the same code and the linker kept one name of each. So an x64 process has `ConnectWithNameNative`, `SendSimpleAsyncRequestWow64`, `SendComplexAsyncRequestWow64` and `SendComplexSyncRequestNative`. `/src` keeps the call and the pointers, with one assignment.

| Method | Address | Behaviour | Lines |
|---|---|---|---|
| Constructor | `0x100002180` | Both arguments are 0 at every call, so the original has them built in | |
| Destructor | `0x100002120` | `Disconnect`, frees the view | |
| `ConnectWithName` | `0x1000044A8` | Through the pointer. The original has `s_ServicePort`, `\UxSmsApiPort` and null built in | |
| `ConnectWithPort` | `0x100002064` | Stores the handle | |
| `Disconnect` | `0x100002154` | Closes the port only if owned, clears the handle and the dead flag | |
| `IsConnected` | `0x100005BE4` | Drops a dead port first | |
| `CheckStatus` | `0x100001D2C` | `STATUS_PORT_DISCONNECTED` or `STATUS_LPC_REPLY_LOST` set `m_fPortDead` | |
| `SendSimpleAsyncRequest` | `0x100003A84` | Through the pointer | |
| `SendComplexAsyncRequest` | `0x100002074` | Through the pointer. The original has the size built in as 8 | |
| `SendComplexSyncRequest` | `0x1000044D0` | Through the pointer. The original has its only caller's arguments built in | |
| `SendSimpleAsyncRequestWow64` | `0x10000371C` | 48-byte message with only the id, `NtRequestPort` | `0x31` |
| `SendComplexAsyncRequestWow64` | `0x100002220` | Header, then the payload at `+0x30`. Null data is `E_HANDLE` | `0x5C`, `0x5F`, `0x69` |
| `SendComplexSyncRequestNative` | `0x100004520` | One buffer for request and reply, at least `0x2B0` bytes. `NtRequestWaitReplyPort`. Copies the reply if `hr >= 0`, a buffer was given and `DataLength == cbReply + 8`, otherwise `ERROR_BAD_LENGTH` | `0xA8`, `0xB2`, `0xBA` |
| `ConnectWithNameNative` | `0x10000465C` | QoS identification, dynamic tracking, effective only. Optional connection string of up to 94 characters (a local `StringCchCopyW`), 188 bytes | `0xF5`, `0x102`, `0x113` |

**Message form.** `DataLength` is the payload plus 8 (the id and hr fields), `TotalLength` the payload plus 48. Over 512 bytes `LpcVerifyOutgoingPayloadSize` asserts, and the send goes ahead. The sync form's `*phrReply` is written whenever the call itself got through, including after a length mismatch. NT statuses become HRESULTs by `| 0x10000000`.

**List.** `MILINSTRUMENTATIONHRESULTLIST` (`0x100015370`): `0xD000021F`, `0xD0000041`, `0xD0000022`, `0xD0000037`, `0xD0000034`, `0xD0000253`, `0xD0000225`, `0xD000009A`. Every check here uses flags 1, with no stack capture.

**Sending to the own port.** The handle is the *connection* port, not a communication port, and no connection was ever made. The message arrives with a null port context, which is why handlers read the sender from `ClientId`, not from the context. This works on Windows 10's LPC too.

Open questions: none.
