# CMilConnectionManager

**Base:** none (vtable 0x7FF4E17FAE0: the deleting destructor) · **Size:** 0x30 bytes (48; AllocClear in `CreateConnectionManager`) ·
**Source:** `export/classes/CMilConnectionManager.c` (5 functions, 141 lines) · **Re-implemented:**
`src/CMilConnectionManager.h/.cpp` (layer 4)

## Purpose
`HMIL_CONNECTIONMANAGER__` in the exports (`MilTransport_InitializeConnectionManager`, dwmredir's `DwmInitializeTransport`). Holds the
surface manager and the server connection manager, which every transport and connection made through it uses.

## Field layout

| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | vptr | | |
| +0x08 | IUnknown * | | never set; the destructor releases it through slot 1 (an `AddRef` slot for an IUnknown: dead code) |
| +0x10 | IUnknown * | | the same |
| +0x18 | IMilRedirectedGDISurfaceManager * | `m_pSurfaceManager` | a reference |
| +0x20 | CMilServerConnectionManager * | `m_pServerManager` | a reference (its count at +0x38) |
| +0x28 | LONG | `m_cRef` | 1; `MilTransport_ShutDownConnectionManager` drops it (`InterlockedExchangeAdd(-1) == 1` deletes) |

## Methods

| Address | Method | Behaviour |
|---|---|---|
| 0x7FF4E0FFDAC | `CMilConnectionManager(surfaceManager)` | AddRefs it, refcount 1 |
| 0x7FF4E100304 | `CreateConnectionManager(surfaceManager, &mgr)` | AllocClear 48 (42), `InitializeTransportManager` (44; deleted on failure) |
| 0x7FF4E100388 | `InitializeTransportManager()` | AllocClear 64 `CMilServerConnectionManager` (105), `InitializeConnectionManager(surfaceManager)` (106) |
| 0x7FF4E11A7AC | `~CMilConnectionManager()` | see the fields |
| 0x7FF4E14141C | `NotifyHostedDwmOfHostEvent(packet)` | the server manager's (121) |
