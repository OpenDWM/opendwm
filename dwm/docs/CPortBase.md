# CPortBase

A serial LPC server on one thread. It receives, routes by LPC type, keeps the list of accepted connections and counts them per process. What a message means is `CSessionPort`'s business. The only instance is the base of `CDwmAppHost::s_SessionPort`.

**Derived:** `CSessionPort`. **Size:** `0x88`.

| Offset | Type | Name | Meaning |
|---|---|---|---|
| `+0x00` | vtable | | `0x100015080` |
| `+0x08` | `int` | `m_fThreadRunning` | Also gates `ReplyToSyncMsg` |
| `+0x10` | `HANDLE` | `m_hPort` | The connection port |
| `+0x18` | `HANDLE` | `m_hThread` | |
| `+0x20` | `DynArrayUntracked<PORT_CONTEXT *>` | `m_rgClients` | Accepted connections, in order |
| `+0x40` | `RTL_GENERIC_TABLE` | `m_clientMap` | `{pid, connections}`, 8 bytes each |

Vtable: deleting destructor, `ProcessConnect`, `ProcessCommand`, `ProcessDisconnect`, `ReplyToSyncMsg`, `WaitForMultipleObjects`. The first four after the destructor are pure here.

**`PORT_CONTEXT`** (`0x30`, from the process heap, one per connection, and the kernel's port context for it): `+0x00` communication port, `+0x08` `REMOTE_PORT_VIEW` (`Length` set to `0x18`, the rest filled by the kernel; dwmredir gets a pointer to it), `+0x20` the pid `ProcessConnect` passed, `+0x28` `ClientId.UniqueProcess`, the key of `m_clientMap`. `+0x2C` is padding in the original. Ours keeps the connection's OpenDWM protocol version there, two `USHORT`s that `PortCompleteConnect` takes from `ProcessConnect` (`../../docs/protocol.md`). PORT10: on every build after Windows 7 a message can bring a view of its own, an ALPC view attribute (a serviced 19041 dwmapi connects without a view and sends its extra data so); the receive shim asks for it, and `CRedirectionState` hands that view to dwmredir in place of the connection's (`src/platform/MessageView.h`, `../../docs/win10-19041-plan.md` §6, 2026-12-19).

| Method | Address | Behaviour | Lines |
|---|---|---|---|
| Constructor | `0x100005EC0` | | |
| Destructor | `0x100010870` | Closes the port and the thread handle, empties the table | |
| `StartPortThread(hPort, unused)` | `0x100005E30` | Stores the port, creates the thread at `DwmGetThreadPriority()` (15), sets `m_fThreadRunning` | `0x6A` |
| `StopPortThread(unused)` | `0x1000108F4` | A stack `CPortClient` on `m_hPort` sends `0xFFFFFFFF`, then waits for the thread. The flag clears only on success | `0x90`, `0x91`, `0x96` |
| `ClosePort` | (ours, PORT10) | Clears `m_hPort`, then closes the handle. The port thread, woken by the close, finds no port and ends (`CSessionPort::StepAside`) | |
| `WaitOnPortThread` | `0x1000109A4` | Infinite wait. A failed wait with no last error stays `S_OK`, unlike the usual helper | `0xB7` |
| `PortThread` | `0x100005EA0` | Entry. A Win32 HRESULT becomes its error code as the exit code | |
| `PortThreadInternal` | `0x10000106C` | The loop, below | `0x263`, `0x270`, assert `0x276` |
| `RoutePacket` | `0x100001120` | By `Type & 0x7FFF`: 1 `ProcessCommand`, 3 `InternalProcessCommand`, 5 `InternalProcessDisconnect`, 10 `InternalProcessConnect`, others ignored | `0x232`, `0x239` |
| `InternalProcessCommand` | `0x1000014E0` | `0xFFFFFFFF` from this pid: disconnect every client, end the loop, do not pass on. Anything else, including that id from another pid: `ProcessCommand` | `0x18C` |
| `InternalProcessConnect` | `0x10000176C` | `ProcessConnect`, then counts the pid. On failure: disconnects if it had connected, otherwise answers with a refusing `NtAcceptConnectPort` | `0xE9`, `0x106` |
| `InternalProcessDisconnect` | `0x100006368` | Decrements the pid's count, and calls `ProcessDisconnect` with "last of process" when it reaches 0 or the pid is not in the table | |
| `PortCompleteConnect` | `0x1000018AC` | Allocates the context, appends it, `NtAcceptConnectPort(accept)`, `NtCompleteConnectPort`. On failure removes and frees it | `0x1BE`, `0x1C5`, `0x1CD` (and `0xB0`, `0xBB` in `DynArrayUntracked::Add`) |
| `PortCompleteDisconnect` | `0x1000062E0` | Removes the context, keeping order, closes its port, frees it | |
| `WaitForMultipleObjects` | `0x100010A08` | Returns index 0: `NtReplyWaitReceivePort` is the only wait. `CSessionPort` overrides it | |

**The loop.** Create a message if there is none; wait; if the index is 0, receive; on a successful receive route it, then `ReuseMessage`, releasing the object if its reply was taken. Only the shutdown message, a failed `CPortMessage::Create` or `ClosePort` (ours) ends the loop. A failed wait asserts and carries on, and a failed receive tries again at once, with no delay. The return value is the last wait's result. The original reads the index from uninitialized stack after a failed wait; `/src` starts it at 0.

**Lifetime of a port thread:** the original has `this` built in as `s_SessionPort` in `StartPortThread` and `StopPortThread`. `/src` uses `this`, so a test can have its own port.

**Lists.** `MILINSTRUMENTATIONHRESULTLIST` (`0x10001B670`): `0xD0000034`, `0xD0000037`, `0xD0000253`, `0xD000021F`, `E_OUTOFMEMORY`, `0x800705AA`, `0xD000009A`, `0x80070018`. `InternalProcessConnect` passes `{E_ACCESSDENIED}` (`0x100015140`). Ours adds `ERROR_REVISION_MISMATCH` (`0x80070519`), the OpenDWM protocol refusal of `CSessionPort::ProcessConnect`. `PortCompleteConnect` has a local list of ten, built on first use: `E_OUTOFMEMORY` twice, `0x80070008`, `0x800705AA`, `0x800705AF`, `0xD000009A`, `0xD000012D`, `0xD0000017`, `0xD0000044`, `0xD000000B`.

**Relationships.** The table's callbacks carry the name `CGenericTableMap<ulong,CRedirectionInfo::PROCESSMAPELEMENT>`: the same folded code. It is `{pid, count}` in both places.

Open questions: none.
