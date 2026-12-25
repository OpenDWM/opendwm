# CMilCrossThreadTransport

**Implements:** `IMilCommandTransport` (vtable 0x7FF4E17E640) · **Size:** 0x28 bytes (40; AllocClear in `CreatePacketTransport`) ·
**Source:** `export/classes/CMilCrossThreadTransport.c` (10 functions, 151 lines) · **Re-implemented:**
`src/CMilCrossThreadTransport.h/.cpp` (layer 4)

## Purpose
The same-process transport (`MIL_TRANSPORT_PARAMETERS.type == 1`, or `MilCrossThreadPacketTransport_Create`). `Open` creates the
server end of the connection (`CConnectionContext`); every packet goes to it synchronously on the caller's thread.

## Field layout

| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | vptr | | |
| +0x08 | CConnectionContext * | `m_pConnection` | a reference, from `Open` |
| +0x10 | CMilServerConnectionManager * | `m_pManager` | a reference (its count at +0x38) |
| +0x18 | MilMarshalType | `m_marshalType` | 0 gives CrossThread (2); other values are clamped to 1..4 |
| +0x1C | bool | `m_fConnected` | set by `Open` |
| +0x20 | LONG | `m_cRef` | 1 after the constructor |

(The first-pass doc put the refcount at +0x08: `Release` decrements `this + 8` as a DWORD index, i.e. +0x20.)

## Methods

| Address | Method | Behaviour |
|---|---|---|
| 0x7FF4E10088C | `CMilCrossThreadTransport(mgr, marshal)` | see the fields |
| 0x7FF4E10081C | `CreatePacketTransport(mgr, marshal, &t)` | AllocClear 40 (97) |
| 0x7FF4E100A74 | `Open(sink)` | `mgr->OpenConnection(marshal, sink, &m_pConnection)` (173), connected |
| 0x7FF4E0D9DB0 | `PostPacket(packet)` | ignored before `Open`; smaller than 16 bytes: `UCEERR_MALFORMEDPACKET` (132); `SendPacketToConnection(packet, size == 16 ? NULL : packet + 16, size - 16)` (145) |
| 0x7FF4E11A5D4 | `Close()` | `m_pConnection->Close()` |
| 0x7FF4E10C020 | `IsTransportConnected()` | |
| 0x7FF4E0D723C | `GetMarshalType()` | |
| 0x7FF4E0FFE78 / 0x7FF4E0FFE48 | `AddRef` / `Release` | interlocked; the last release deletes |
| 0x7FF4E11A858 | `~CMilCrossThreadTransport()` | `m_pConnection->ShutDownAllChannels()` (waits for each channel's resources to go), releases the connection, then the manager |
