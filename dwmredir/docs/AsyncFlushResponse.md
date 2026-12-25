# AsyncFlushResponse

One held flush: a 48-byte heap object that owns a reference on the `IPortMessage` from construction to destruction. `src/AsyncFlushQueue.h`.

| Offset | Type | Name | Meaning |
|---|---|---|---|
| `+0x00` | `LIST_ENTRY` | `m_link` | In `AsyncFlushQueue::m_list` |
| `+0x10` | `DWORD` | `m_dwDeadline` | Tick count |
| `+0x18` | `IPortMessage *` | `m_pMessage` | A reference |
| `+0x20` | `CMilWindowManager *` | `m_pManager` | Always `&g_windowManager`: the constructor ignores its argument |
| `+0x28` | `AsyncFlushTableElement *` | `m_pElement` | Its table element |

| Address | Function | Answer | `RedirAsyncFlush` state |
|---|---|---|---|
| `0x7FF7198BFD0` | Constructor | | 0 started. The event comes before the `AddRef` |
| `0x7FF7198BC88` | Destructor | Releases the message | |
| `0x7FF7198BE4C` | `ReceivedResponse` | `S_OK`. The compositor's own result in the reply data is not used | 2 |
| `0x7FF7199561C` | `Timeout` | `0x800705B4`, `ERROR_TIMEOUT` | 1 |
| `0x7FF719956A8` | `Flush` | `0x88980414` | 3 |

The event's first field is the sender's pid, from the message.

The answers go through `CMilWindowManager::CompleteAsyncFlush`. The list links and table element are written by `AsyncFlushQueue`.
