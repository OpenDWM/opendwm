# CMilServerChannelTable

**Base:** `HANDLE_TABLE` (24-byte entries; vtable 0x7FF4E17FB48) · **Embedded in:** `CConnectionContext` at `+0x30` · **Size:** 0x20
bytes · **Source:** `export/classes/CMilServerChannelTable.c` (7 functions, 125 lines) · **Re-implemented:**
`src/CMilServerChannelTable.h/.cpp` (layer 4)

## Purpose
A connection's server channels by the client's channel id, with the composition each one submits to.

## Entry (`SERVER_CHANNEL_HANDLE_ENTRY`, 24 bytes)
`+0x00` type (1), `+0x04` the parent channel id from the create packet (0: the channel got its own composition), `+0x08`
`CMilServerChannel *` (a reference, released through its `IMilBatchDevice` view), `+0x10` `CComposition *` (a reference).

## Methods

| Address | Method | Behaviour |
|---|---|---|
| 0x7FF4E100DC8 | `CMilServerChannelTable(uint)` | `HANDLE_TABLE(24)` (the argument is ignored in the binary) |
| 0x7FF4E1199A0 | `~CMilServerChannelTable()` | the base's |
| 0x7FF4E0FF390 | `AssignChannelEntry(id)` | `AssignEntry(id, 1)` (30) |
| 0x7FF4E0DA8FC | `GetSlaveTableEntry(id, &entry)` (private) | `E_HANDLE` (101) unless valid |
| 0x7FF4E0FE424 | `GetServerChannelTableEntry(id, &entry)` | the same, line 45 |
| 0x7FF4E0DA8A8 | `GetServerChannel(id, &ch)` | the entry (79) with a channel (`E_HANDLE`, 83); no reference |
| 0x7FF4E118E30 | `DestroyHandle(id)` | releases the channel and frees the entry (a missing one is traced, 61); the composition is the caller's |
