# CCrashFrostWindow

The frosted window of a crashed process. Type 2. win32k's request 2 is sync, and this object keeps a copy of the message until the window is registered, so the crashing thread waits for it. Base: `CGhostWindow`. **Size:** `0x140`. Vtable `0x100015108`.

| Offset | Type | Name | Meaning |
|---|---|---|---|
| `+0xE8` | `GHOSTMSG` | `m_msg` | |
| `+0x138` | `BOOL` | `m_fReplied` | |

| Method | Address | Behaviour |
|---|---|---|
| Constructor | `0x100011200` | The window is the message's |
| Destructor | `0x10001129C` | Replies with null if nothing has |
| `RegisterGhost` | `0x1000112E0` | `FrostBitmap`, `RegisterFrostWindow`. Otherwise the window's existing ghost. Posts `0x500` to whichever there is, and replies with it |
| `HandleActivate` | `0x100011384` | Returns 1 |
| `HandleButtonOrKeyDown`, `HandleClose` | `0x100006030` | The folded `return 0` |
| `ReplyToLPCMsg` | `0x100011390` | The reply is the HWND at `+0x48` of the message |

`Host_SyncGhostRequestRepliesOnce` holds every path to one reply.

Open questions: none.
