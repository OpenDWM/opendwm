# CApiPortClient

The lazily connected, thread-safe holder of a connection to the session's DWM port, with an optional extra-data section that is the
connection's port view. No base class, no vtable. `src/CApiPortClient.cpp` (layer 3). The protocol is in `dwmapi.md` §3 and §5; this file
is the class.

**Size:** `0x50` bytes (`static_assert`).

| Offset | Type | Name | Meaning |
|---|---|---|---|
| `+0x00` | `UINT` | `m_cbExtraData` | The section's size; 0 for none |
| `+0x08` | `void *` | `m_pvExtraData` | Its view in this process |
| `+0x10` | `HANDLE` | `m_hSection` | |
| `+0x18` | `CPortClientRefCounted *` | `m_pClient` | The connection; null until the first send |
| `+0x20` | `CRITICAL_SECTION` | `m_cs` | |
| `+0x48` | `bool` | `m_fDestroyed` | Set by the destructor |
| `+0x4A` | `USHORT` | `m_wProtocolMinor` | **PROTOCOL** (padding in the original): the OpenDWM protocol minor of `m_pClient`'s connection, from the DWM's answer to the hello (`EnsureConnected`, when it installs the client). `SendRequest`'s and `SendNotification`'s optional minimum minor sends nothing on a lower one and returns `E_NOTIMPL` (`../../docs/protocol.md`, 1.1 and 1.2) |

**Instances.** `g_PortClientWithData` (`0x7FF70F6E7C0`, `0x13C`) and `g_PortClient` (`0x7FF70F6E0C0`, 0), constructed by the CRT in that
order (`0x7FF70F61E88`, `0x7FF70F61EB0`) and destroyed in reverse by their `atexit` destructors (`0x7FF70F64178`, `0x7FF70F64164`). Per-call
instances on the heap (blur behind, iconic bitmaps: layers 5 and 6).

| Method | Address | Behaviour |
|---|---|---|
| `CApiPortClient(cb)` | `0x7FF70F61210` | Fields cleared, `InitializeCriticalSection` |
| `~CApiPortClient` | `0x7FF70F63DFC` | Under `m_cs`: `Disconnect`, `ReleaseExtraDataSection`, `m_fDestroyed = true`; then `DeleteCriticalSection` |
| `IsConnected` | `0x7FF70F616B0` | `m_pClient && m_pClient->IsConnected()` |
| `Disconnect` | `0x7FF70F61FD0` | Releases `m_pClient` |
| `EnsureConnected` | `0x7FF70F61640` | `dwmapi.md` §3.2. Order of effects: stack `CPortClient(0, NULL)`, `Disconnect`, allocate the new client (line `0xF1`), leave `m_cs`, connect to `\UxSmsApiPort` (`0x120`), request 2 (`0x129`), its HRESULT (`0x12A`), connect to the name (`0x12D`), enter `m_cs`, destroy the stack client, install the new one if the call succeeded and no other thread installed one, else release it. Ours: after Windows 7, the fixed name instead of uxsms; and the connect carries the OpenDWM protocol hello (`dwmapi.md` §3.2) |
| `Translate(hr)` | `0x7FF70F61750` | `0xD0000022`, `0xD0000034`, `0xD0000037`, `0xD0000041`, `0xD000021F`, `0xD0000225`, `0xD0000253` → `0x80263001`; anything else unchanged |
| `SendRequest(payload, cb, &hrReply, reply, cbReply)` | `0x7FF70F614A4` | `dwmapi.md` §3.3. Lines `0xA1`, `0xB1`, `0xBA`. A destroyed client returns `0x80263001` without a check |
| `SendNotification(payload, cb)` | `0x7FF70F637E8` | The same loop, async. Lines `0x6E`, `0x78`, `0x81`. The original uses `g_PortClient` whatever `this` |
| `LockExtraDataPointer(cb, &pv)` | `0x7FF70F617C0` | `dwmapi.md` §5. Lines `0x15E`, `0x161`. On success `m_cs` stays held. A client without a section returns `S_OK` and NULL |
| `EnsureExtraDataSection` | `0x7FF70F61830` | `NtCreateSection(SECTION_MAP_READ \| SECTION_MAP_WRITE, size, PAGE_READWRITE, SEC_COMMIT)` (line `0x1A3`), `NtMapViewOfSection(..., ViewUnmap, 0, PAGE_READWRITE)` (line `0x1B4`); a failure releases both |
| `ReleaseExtraDataSection` | `0x7FF70F63E54` | Under `m_cs`: unmap, close |

Every check uses flags 1 and `MILINSTRUMENTATIONHRESULTLIST` (`0x7FF70F6BB50`: `0x80263001` alone), so a "no DWM" failure is never
reported, and none of them captures a stack (flag 4 is not set).

**The uxsms port name.** `\UxSmsApiPort` is a literal (`c_szUxSmsApiPort`, three sites in the original: `0x7FF70F621C0`, `0x7FF70F63004`,
`0x7FF70F68797`). The host tests cannot create it unelevated in the root directory, so their `NtConnectPort` shim, installed on both sides,
redirects that one name to the fake uxsms (`tests/FakeDwm.h`); `/src` keeps the literal.

**Request 2's buffer.** The original sends its 118-byte buffer uninitialized (stack); uxsms reads only the id. Ours sends zeros. The
differential tests record only the first 8 bytes of that message.

Tests: `ConnectionTests.cpp`
(8 threads sending while the session port restarts five times; per-call clients and their disconnects).

Open questions: none.
