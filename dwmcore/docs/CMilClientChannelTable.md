# CMilClientChannelTable

**Base:** `HANDLE_TABLE` (40-byte entries) · **Embedded in:** `CMilConnection` at `+0x20` · **Size:** 0x58 bytes · **Vtable:**
0x7FF4E17FB40 (deleting destructor) · **Source:** `export/classes/CMilClientChannelTable.c` (6 functions, 144 lines) ·
**Re-implemented:** `src/CMilClientChannelTable.h/.cpp` (layer 4)

## Purpose
The client connection's channels by channel id. The ids are allocated here and are the server's channel ids as well.

## Field layout

| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | HANDLE_TABLE | | capacity at `+0x0C` (`CMilConnection +0x2C`, the bound of its channel scans) |
| +0x20 | UINT | `m_cChannels` | |
| +0x28 | CCriticalSection | `m_lock` | initialized flag at `+0x50` |

Entry (`CLIENT_CHANNEL_HANDLE_ENTRY`, 40 bytes): `+0x00` type (1), `+0x08` `CMilChannel *` (a reference), `+0x10` and `+0x18` zeroed,
never used, `+0x20` the sync-flush event (auto-reset).

## Methods

| Address | Method | Behaviour |
|---|---|---|
| 0x7FF4E100BEC | `CMilClientChannelTable()` | `HANDLE_TABLE(40)`, count 0, lock flag 0 |
| 0x7FF4E11A728 | `~CMilClientChannelTable()` | deletes the lock when initialized |
| 0x7FF4E0FFFA0 | `Initialize()` | `CCriticalSection::Init` (30) |
| 0x7FF4E0E0270 | `GetMasterTableEntry(id, &entry)` | `E_HANDLE` (46) unless `ValidEntry` |
| 0x7FF4E0FE94C | `GetNewChannelEntry(&id, &entry)` | under the lock: `GetNewEntry(1)` (86), clears the entry, creates the sync event (93), count++ |
| 0x7FF4E118A80 | `DestroyHandle(id)` | under the lock: closes the event, frees the entry, count-- (a missing entry is traced, 136) |
