# CGhostMgr

The root of the ghost objects. One instance, `s_pgm`. Takes requests from win32k through the session port (`HandleGhostMsg`, `docs/Globals.md` §5) and from `CGhostProcess` for sibling frost windows. Base: `CCountedObject`.

**Size:** `0x78`. Vtable `0x1000150D8`.

| Offset | Type | Name | Meaning |
|---|---|---|---|
| `+0x10` | `CLock` | `m_lock` | |
| `+0x38` | `CDynamicCountedObjectArray` | `m_rgThreads` | One per desktop |
| `+0x58` | `CDynamicCountedObjectArray` | `m_rgProcesses` | |

| Static | Address | |
|---|---|---|
| `s_uHangRepMsg` | `0x10001A178` | `WerHangRepMessage` |
| `s_bSuperclassed` | `0x10001A17C` | Set when the thread starts, not when it succeeds |
| `s_pgm` | `0x10001A230` | |
| `s_bInShutdown` | `0x10001B518` | |

| Method | Address | Behaviour |
|---|---|---|
| `Initialize` | `0x100004F08` | Starts `SuperclassGhostsThreadProc` with `CGhostWindow::s_GhostWndProc`, priority highest, registers the message, makes the instance. `E_OUTOFMEMORY` if any of that fails. `WinMain` ignores the result |
| `FindGhostProcess` | `0x100008E58` | From the end of the array. Drops a process whose only reference is the array's. Makes one if none matches, with a reference for the caller |
| `FindGhostThread` | `0x1000097CC` | By desktop name, without case. Drops invalid threads. At most 64, counted **before** dropping |
| `HandleRequest` | `0x100009D58` | Below |
| `GetInstance` | `0x10000A078` | A reference, or null in shutdown |
| `CleanupGhostThreads` | `0x100010DA4` | `ShutdownGhostThread` and remove, each. Does not wait: the threads end with the process. The original's 504-byte zeroed local, for handles to wait on, is unused |
| `CleanupGhostProcs` | `0x100010E80` | |
| `Cleanup` | `0x100010EE0` | S_FALSE with no instance |
| `SetInShutdown` | `0x100010F28` | |

**`HandleRequest(info, msg, ppGhost)`:** nothing in shutdown. For request 1, with SQM on, stream `0x8EB` gets the process name. Request 4 is `SetErrorReportingHwnd`. The others find the desktop from `GetThreadDesktop(tid)`, else `OpenThreadDesktop(tid, 0, FALSE, 3)`, then the thread and the process, and make the window: 1 `CGhostWindow` (and the WER `StartTrigger` event), 2 `CCrashFrostWindow`, only if `MarkAsCrashedProcess` agrees, 3 `CSiblingFrostWindow`. A window that cannot be assigned is destroyed. With `ppGhost` the caller gets the reference. A sync request is replied to with 0 at the end, unless a crash frost window has taken over the reply.

Request 2 reads `msg`, so it must be sync. Both sides crash on an async one. win32k only sends it sync.

Lock order: `m_lock`, released before the thread or process is used.

Open questions: none.
