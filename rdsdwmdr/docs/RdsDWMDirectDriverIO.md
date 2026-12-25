# RdsDWMDirectDriverIO

The escapes to 10240's remote display driver (`docs/rdsdwmdr.md` §3). One per process, owned by the update processor.
`src/RdsDWMDirectDriverIO.h/.cpp`.

The original is a `CTSUnknown` COM object, 0xB8 bytes (`RdsDwmDirectDriverIO_CreateInstance` `0x180004FB8`), interface
`IRdsDWMDirectDriverIO` at +0x28, the device name (`WCHAR[64]`) at +0x30, and at +0xB0 the timestamp of the last start
of frame (written, never read). Ours is a plain class with the device name.

## Methods

| Address | Method | Behaviour |
|---|---|---|
| `0x180004EB0` | `Initialize` | `GetRDPMirrorDeviceName` (`docs/Globals.md` §4) into the device name. |
| `0x180004230` | `SendGfxStartOfFrame(frame, probe mode)` | The start-of-frame message (`docs/rdsdwmdr.md` §3) through `SendToDisplayDriverEx`. A probe mode other than 1 and 2 is sent as 0. The original's HDC and timestamp arguments are not sent (the timestamp is stored). |
| `0x180004440` | `SendGfxEndOfFrame(hdc, frame, value)` | The end-of-frame message: the frame number, the value (+0x18), the HDC's handle (+0x1C). |
| `0x1800045C0` .. `0x180004CB0` | `SendWndSurfaceCreated`, `SendWndSurfaceDestroyed`, `SendMapSurfaceToWindow`, `SendWndSurfaceUpdated`, `SendWndInSurfaceMove` | RemoteApp's version 2 messages: not here (`../../docs/rdp-plan.md` D2). |
