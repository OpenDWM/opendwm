# AsyncFlushQueue

The flushes waiting for the compositor. A member of `CMilWindowManager` at `+0x1A0`. `src/AsyncFlushQueue.h`. The protocol is in `dwmredir.md` §8.

**Size:** `0x60`.

| Offset | Type | Name | Meaning |
|---|---|---|---|
| `+0x00` | `CGenericTableMap<uint, AsyncFlushTableElement>` | `m_table` | Outstanding flushes by id: `{id, response}`, 16 bytes each |
| `+0x48` | `LIST_ENTRY` | `m_list` | The same, in order of arrival, so of deadline, as each is 20 seconds from its start |
| `+0x58` | `UINT` | `m_nextId` | The id counter. **Shared with the write-to-screen queue,** which increments the same field, so that an id says which of the two a reply is for |

| Address | Function | Behaviour |
|---|---|---|
| `0x7FF7198763C` | Constructor | The table, the counter 0, the list head pointing at itself |
| `0x7FF71995740` | Destructor | The table's destructor, nothing else: held flushes are not answered here, `Flush` is what does that |
| `0x7FF7198BED0` | `AddElement(message, manager, &response, &id)` | Allocates and builds the response with a deadline of now + 20,000 ms. `++id`, table insert, then the tail of the list. A failed allocation fails at `0x13D`, a failed insert at `0x144`, having destroyed the response and used up an id. The `manager` argument is ignored |
| `0x7FF7198BE00` | `RemoveElement(response)` | Null is fine. Table, list, destructor, free |
| `0x7FF7198C0D0` | `RemoveEntry(element)` | Null is fine |
| `0x7FF7198C04C` | `AsyncFlushReceived(data)` | An id not held is success: it timed out already |
| `0x7FF7198C280` | `Flush` | Answers all with `0x88980414`. Returns the **last** response's result |
| `0x7FF719810F0` | `Tick(now)` | Answers what is overdue with `ERROR_TIMEOUT`. Returns the next deadline, or `now + 0x7FFFFFFF` with none. Overdue means `(int)(deadline - now) <= 0`, so it works across the tick counter wrapping, and a flush older than 24.8 days would look like the future |

`Tick` unlinks the head by hand before `Timeout`, and `RemoveElement` unlinks it again: harmless, as the element still points at its neighbours and they are consistent.

**Each held message gets one reply:** `Diff4_FlushProtocol` runs every sequence of up to six steps over flushes, replies in either order, unknown ids, time, and write-to-screen, with four tick origins, and checks replies, references and the async mark on each message as well as comparing the trace.

Used by `CMilWindowManager` only. `AsyncFlushResponse.md` has the element.
