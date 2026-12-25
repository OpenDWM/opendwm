# HANDLE_TABLE

**Base:** none (vptr `HANDLE_TABLE::vftable` 0x7FF4E17FA28: the scalar deleting destructor only) · **Size:** 0x20 bytes ·
**Embedded in / base of:** `CMilMasterHandleTable` (client, 12-byte entries; `CMilChannel +0x18`), `CMilSlaveHandleTable` (server,
16-byte entries; at its `+0x10`), `CMilClientChannelTable` (40-byte entries), `CMilServerChannelTable` (24-byte entries) ·
**Source:** `export/classes/HANDLE_TABLE.c` (9 functions, 228 lines) · **Re-implemented:** `src/HANDLE_TABLE.h/.cpp` (layer 4)

## Purpose
A growable array of fixed-size entries indexed by handle value. Handle 0 is never used. An entry is free when its first DWORD
(the *object type*) is 0. The users define the entries and keep their own data after the type.

## Field layout

| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | vptr | `HANDLE_TABLE::vftable` | |
| +0x08 | UINT | `m_cbEntry` | entry size |
| +0x0C | UINT | `m_cEntries` | capacity: handles `0 .. m_cEntries - 1` |
| +0x10 | UINT | `m_iNextFree` | where the next search starts; 1 at first |
| +0x18 | BYTE * | `m_pbEntries` | `m_cEntries * m_cbEntry` bytes (`ReallocHeap`) |

## Methods

| Address | Method | Behaviour |
|---|---|---|
| 0x7FF4E0FEEE0 | `HANDLE_TABLE(uint cbEntry)` | capacity 0, base NULL, hint 1 |
| 0x7FF4E118788 | `~HANDLE_TABLE()` | `GpFree(base)` (the owner released what the entries refer to) |
| 0x7FF4E0D9C70 | `ValidEntry(h)` | `h != 0 && h < capacity && type(h) != 0` |
| 0x7FF4E0DAE30 | `GetObjectType(h)` | `h != 0 && h < capacity` ? `type(h)` : 0 |
| 0x7FF4E0DB8B8 | `DestroyHandle(h)` | zeroes the entry; no range check |
| 0x7FF4E0DC1A0 | `GetNewEntry(type, &h)` | below 1024 entries first `Resize(1024)` (line 288). Searches from the hint for a free entry, wrapping from the end to 1; when it comes back to the hint the table is full (`h = 0`). The hint becomes `h + 1` (1 when that is the capacity). Full: `h` = the old capacity and `ResizeToFit(capacity)` (line 342), hint `h + 1`. Writes `type`. |
| 0x7FF4E0DC2B8 | `AssignEntry(h, type)` | the caller's handle (the server side, which uses the client's numbers). `type == 0 || h == 0`: `E_INVALIDARG` (400); `h >= capacity`: `ResizeToFit(h)` (413); a used entry: `E_INVALIDARG` (428) |
| 0x7FF4E0FA638 | `ResizeToFit(n)` | `n >= 0x4000000`: `UCEERR_OUTOFHANDLES` (0x8898040D, line 141); `n + 1024` overflow (157); new capacity `min(n + 1024, 0x4000000)`, applied only when larger (`Resize`, 177) |
| 0x7FF4E0FA694 | `Resize(n)` (private) | refuses to shrink (`E_INVALIDARG`, 221); `cbEntry * capacity` and `cbEntry * n` must fit in 32 bits (`HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW)`, 224, 225); `ReallocHeap` (`E_OUTOFMEMORY`, 229); zeroes the new entries |

A freed handle is not reused at once: the search continues from the hint (the client's `CreateOrAddRefOnChannel` after a release
gets the next handle, `ConnectionTests.cpp`).

## Tests
`HANDLE_TABLE_Basics` (growth, wrap, assign, the limit) and `Diff_HANDLE_TABLE` (60,000 random operations on 12- and 16-byte tables
against the original's methods: results, capacity, hint and entry bytes identical).
