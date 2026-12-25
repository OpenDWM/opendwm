# CPortMessage

One received port message and the 512-byte buffer it arrived in. `IPortMessage` is the view dwmredir gets, and that interface is a contract: dwmredir may keep a message, take the reply away from the port thread and answer later from elsewhere (`AsyncFlushQueue`).

**Bases:** `IPortMessage` at `+0x00`, `CMILRefCountBase` at `+0x08`. **Size:** `0x228`, from the process heap.

| Offset | Type | Name | Meaning |
|---|---|---|---|
| `+0x00` | vtable | | `IPortMessage`, `0x100014920` |
| `+0x08` | vtable | | `CMILRefCountBase`, `0x100014A10`: adjustor thunks and the deleting destructor |
| `+0x10` | `LONG` | | The reference count, in `CMILRefCountBase` |
| `+0x18` | `bool` | `m_fReplyAsync` | The reply is no longer the port thread's |
| `+0x20` | `CPortBase *` | `m_pPort` | |
| `+0x28` | `BYTE[512]` | `m_rgbMessage` | `PORT_MESSAGE` and payload |

**`IPortMessage` vtable:**

| Slot | Method | Address |
|---|---|---|
| `+0x00` | `AddRef` | `0x1000069C0` |
| `+0x08` | `Release` | `0x1000069D0` |
| `+0x10` | `GetPortMessage` | `0x100001060` |
| `+0x18` | `ReplyToRequest` | `0x100001694` |
| `+0x20` | `SetMessageReplyAsync` | `0x1000069B0` |

**Other methods:**

| Method | Address | Behaviour | Lines |
|---|---|---|---|
| `Create` | `0x100001F88` | Allocates, constructs | `0x2B` |
| Constructor | `0x100001FE0` | Clears the buffer, one reference | |
| Destructor | `0x100006A50` | | |
| `ReuseMessage` | `0x1000011B0` | If the reply is still the port thread's, clears the buffer and returns true. Otherwise false, and the thread releases this object and creates another | |

**`ReplyToRequest`** calls `CPortBase::ReplyToSyncMsg(buffer, m_fReplyAsync)`. So the async flag doubles as "write the ETW stop event": `CSessionPort::ProcessCommand` skips that event for a deferred message, and the eventual reply writes it.

**Who owns what.** The port thread holds the one reference from `Create`. A handler that keeps a message calls `AddRef` and `SetMessageReplyAsync`. After `RoutePacket` the thread sees the flag, drops its own reference and never touches the object again; the keeper replies and releases, and the last `Release` frees it through the process heap, on whatever thread that is. `Real_DeferredReplyFromAnotherThread` runs this on real LPC.

`IsReplyAsync` exists only in `/src`: the original reads the byte inline in `CSessionPort::ProcessCommand`.

Open questions: none.
