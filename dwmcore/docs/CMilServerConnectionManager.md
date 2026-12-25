# CMilServerConnectionManager

**Base:** none (vtable 0x7FF4E17FB10: the deleting destructor) · **Size:** 0x40 bytes (64; AllocClear in
`CMilConnectionManager::InitializeTransportManager`) · **Source:** `export/classes/CMilServerConnectionManager.c` (10 functions, 217
lines) · **Re-implemented:** `src/CMilServerConnectionManager.h/.cpp` (layer 4)

## Purpose
The server's connections (`CConnectionContext`), the surface manager they share, the host connection, and the window manager per
session generation.

## Field layout

| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | vptr | | |
| +0x08 | DynArray<CConnectionContext *> | `m_connections` | data +0x08, capacity +0x1C, count +0x20; not references (each connection removes itself in its destructor) |
| +0x28 | IMilRedirectedGDISurfaceManager * | `m_pSurfaceManager` | a reference |
| +0x30 | CConnectionContext * | `m_pHostConnection` | not a reference |
| +0x38 | LONG | `m_cRef` | 1; the transports and connections hold references (inlined `InterlockedExchangeAdd`; the last one deletes) |

## Methods

| Address | Method | Behaviour |
|---|---|---|
| 0x7FF4E0FFF38 | `CMilServerConnectionManager()` | refcount 1 |
| 0x7FF4E119F0C | `~CMilServerConnectionManager()` | releases the surface manager, frees the array |
| 0x7FF4E1003F0 | `InitializeConnectionManager(surfaceManager)` | replaces the surface manager |
| 0x7FF4E100AB8 | `OpenConnection(marshal, transport, &ctx)` | AllocClear 184 (68), `CConnectionContext(marshal, transport, surfaceManager, this)`, `Initialize` (70; deleted on failure). The connection is not in the list until its hello |
| 0x7FF4E0FFF80 | `FindConnectionIndex(generation, &i)` (private) | `E_FAIL` when no connection has the generation |
| 0x7FF4E100E34 | `GetWindowManagerForGeneration(generation, ctx, &wm)` | an existing connection's window manager (AddRef'd), else `CWindowManager::Create(g_pPartitionManager)` (171). Then `ctx` is appended to the list in either case (176 overflow, 187) |
| 0x7FF4E141E48 | `FindDwmConnection(&ctx)` (private) | the first connection with `m_fIsDwm` (hello flag 1); `E_FAIL` when none |
| 0x7FF4E141DF0 | `NotifyHostedDwmOfHostEvent(packet)` | the DWM connection's `PostMessageToClient` (98); nothing without one |
| 0x7FF4E0FE518 | `GetHostConnection()` | AddRef'd |
| 0x7FF4E141EA0 | `SetHostConnection(ctx)` | |
