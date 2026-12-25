# CConnectionHelpers

**Base:** none (static methods) · **Source:** `export/classes/CConnectionHelpers.c` (4 functions, 197 lines) · **Re-implemented:**
`src/CConnectionHelpers.h/.cpp` (layer 4)

## Purpose
Builds transports from `MIL_TRANSPORT_PARAMETERS` and wraps them in client connections (`MilTransport_Create`,
`MilTransport_CreateFromPacketTransport`, `MilTransport_CreateTransportParameters`).

## MIL_TRANSPORT_PARAMETERS (32 bytes; `src/milcore.h`)

| Offset | Name | Meaning |
|---|---|---|
| +0x00 | `type` | 1 cross-thread (`CMilCrossThreadTransport`); 0 is made 1 by `GetDefaultTransportTypes`. Windows 7's 2, TS (`CMilTsTransport`), is gone in OpenDWM (`../../docs/rdp-plan.md` D8) |
| +0x04 | `fGroup` | wrap the transport in a `CMILTransportGroup` |
| +0x08 | `marshalType` | for type 1 (0 = CrossThread) |
| +0x0C | `generation` | the session generation, sent in the hello packet (`DwmGetTransportAttributes`) |
| +0x10 | `fConnected` | `DwmGetTransportAttributes`' fIsConnected; 1 when the query is unavailable |
| +0x14 | `fIsDwm` | hello flag 1: the DWM's own connection (dwmredir sets it; `CMilServerConnectionManager::FindDwmConnection`) |
| +0x18 | `fIsHost` | hello flag 2: the host connection (`SetHostConnection`) |
| +0x1C | | not used |

dwmredir builds its own block (`DwmInitializeTransport`, dwmredir 0x7FF71986B0C): type 2 for a remote session, generation from
its argument, `fIsDwm = 1`, and passes `sizeof = 32` as `MilTransport_Create`'s third argument.

## Methods

| Address | Method | Behaviour |
|---|---|---|
| 0x7FF4E100534 | `CreateConnectionFromTransport(transport, params, &conn)` | AllocClear 192 (126), AddRef, `InitializeClientTransport(params)` (130; released on failure) |
| 0x7FF4E100790 | `CreatePacketTransport(mgr, params, &transport)` | type 1: `CMilCrossThreadTransport::CreatePacketTransport(mgr->server manager, marshalType)` (175); type 2: `CMilTsTransport::CreatePacketTransport` (185) in Windows 7, `E_UNEXPECTED` in OpenDWM (D8); other types `E_UNEXPECTED` (193). `fGroup`: `InitializeTransportGroup` (209), the group replaces the transport. On failure the transport is closed and released |
| 0x7FF4E1417B8 | `InitializeTransportGroup(transport, params, &group)` | `CMILTransportGroup::Create` (261); `params` ignored |
| 0x7FF4E14169C | `CreateTransportParameters(fLocal, &params, &cb)` | `GetTransportParameters`; `E_INVALIDARG` or `DWM_E_COMPOSITIONDISABLED` (0x80263001) mean "connected"; `HrAlloc(32)` (71), zeroed; `fConnected`, `generation`; type 2 when remoting and not `fLocal` in Windows 7 (OpenDWM: never, D8; `fLocal` is not read); `cb = 32`. The query's other failures are ignored. (A `DynArrayImpl` is constructed and destroyed unused.) |
