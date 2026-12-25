# CMILGroupNotificationTransport

**Bases:** `IMilNotificationTransport` (primary, vtable 0x7FF4E176560), `CMILCOMBase` (`+0x08`, 0x7FF4E1826D0) · **Size:** 0x30 bytes
(48; AllocClear in `Create`) · **Source:** `export/classes/CMILGroupNotificationTransport.c` (7 functions, 222 lines) ·
**Re-implemented:** `src/CMILGroupNotificationTransport.h/.cpp` (layer 4)

## Purpose
The sink a `CMILTransportGroup` gives each member transport. The member's first version reply (or a connection-lost notification
before it) goes to the group, never to the client: the group answers the client once all members replied. For the primary's sink
everything else is forwarded to the client.

## Field layout

| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | vptr | IMilNotificationTransport | the IUnknown slots are the shared folded thunks 0x7FF4E140930 / 0x7FF4E0B1274 / 0x7FF4E0B1284 |
| +0x08 | CMILCOMBase | | adjustor thunks 0x7FF4E140920 / 0x7FF4E140910, deleting destructor 0x7FF4E146AEC |
| +0x18 | CMILTransportGroup * | `m_pGroup` | a reference |
| +0x20 | IMilNotificationTransport * | `m_pNotify` | the client's sink (a reference) |
| +0x28 | bool | `m_fForward` | the primary's sink |
| +0x29 | bool | `m_fVersionReplied` | |

## Methods

| Address | Method | Behaviour |
|---|---|---|
| 0x7FF4E14678C | `CMILGroupNotificationTransport(group, sink, fForward)` | AddRefs both |
| 0x7FF4E14689C | `Create(group, sink, fForward, &t)` | AllocClear (79); `*t` gets the first reference |
| 0x7FF4E146838 | `~CMILGroupNotificationTransport()` | releases the group and the sink |
| 0x7FF4E146938 | `HrFindInterface` | `IID_IMilNotificationTransport`: the primary (folded with `CConnectionContext`'s) |
| 0x7FF4E146980 | `PostMessageToClient(packet)` | parse (148). A version reply: a second one is `UCEERR_MALFORMEDPACKET` (166); `CheckVersionReply` (180), `group->SupportedVersionCallback` (182). Otherwise a connection lost (control class 0 or 11) before the reply counts as "not supported" (203); then forwarded when `m_fForward` (214) |
| 0x7FF4E146AB0 | `GetMarshalType(&type)` | 0, or the client sink's when forwarding (233) |
