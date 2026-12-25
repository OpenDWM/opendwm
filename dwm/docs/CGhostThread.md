# CGhostThread

The thread that owns the ghost windows of one desktop. A worker starts with the first ghost and ends 60 seconds after its last. The object stays, and starts another worker when needed. Base: `CCountedObject`.

**Size:** `0x90`. Vtable `0x1000151E8`.

| Offset | Type | Name | Meaning |
|---|---|---|---|
| `+0x10` | `CLock` | `m_lock` | |
| `+0x38` | `tagGHOSTTHREADSTATE` | `m_state` | 0 none, 1 idle, 2 running, 3 stopping, 4 dead (guess: names) |
| `+0x40` | `HANDLE` | `m_hWorkEvent` | Auto-reset |
| `+0x48` | `WCHAR *` | `m_pszDesktop` | `g_hProcessHeap` |
| `+0x50` | `HDESK` | `m_hDesktop` | Access 3 |
| `+0x58` | `HANDLE` | `m_hReadyEvent` | Only during `CreateWorkerThread` |
| `+0x60` | `HANDLE` | `m_hThread` | |
| `+0x68` | `DWORD` | `m_dwThreadId` | |
| `+0x70` | `CDynamicCountedObjectArray` | `m_rgGhosts` | At most 50 |

| Method | Address | Behaviour |
|---|---|---|
| `DoGhostThreadStuff` | `0x10000817C` | Under the lock, collects ghosts in state 0, destroys those in 3, removes those in 4. Then creates the collected ones outside the lock, and sets the event for each failure |
| `Initialize` | `0x100008C1C` | Event, a copy of the name, `OpenDesktopW`. State 1, or 4 |
| `IsValid` | `0x100008D80` | State 1 or 2 |
| `GetThreadDesktopName` | `0x10000989C` | |
| `AssignGhostToThread` | `0x1000098B0` | Adds, sets the event, and starts the worker from state 1. From the worker itself, which `FrostSiblings` can be on, it creates the ghost at once |
| `CreateWorkerThread` | `0x100009990` | A reference for the thread, suspended, state 2, resume, waits for ready or the thread's end. Exit code 5 (`SetThreadDesktop` denied) makes the object dead |
| `PumpGhostWindowMsgs` | `0x10000A2F0` | `MsgWaitForMultipleObjectsEx` on the event, 60 seconds with no ghosts. A null message on no window, which `CleanupGhost` posts, or the event, runs `DoGhostThreadStuff`. `IsDialogMessageW` only for windows that are not ghosts: the terminate dialog |
| `GetState`, `SetState` | `0x10000A414`, `0x10000A570` | Under the lock |
| `s_ThreadProc` | `0x10000A494` | Drops the thread's reference |
| `WorkerThreadProc` | `0x10000A4C4` | `SetThreadDesktop`, ready, pump. Then idle if it was running, dead otherwise |
| `CleanupAllGhosts` | `0x10000A6CC` | |
| `ShutdownGhostThread` | `0x100011DC4` | From idle to dead; from running to stopping, with the event. True if it was dead |
| Destructor | `0x100011D44` | |

Open questions: none.
