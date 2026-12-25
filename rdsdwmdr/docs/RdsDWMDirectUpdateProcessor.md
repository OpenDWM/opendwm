# RdsDWMDirectUpdateProcessor

The frame protocol of the process's remote surfaces (`docs/rdsdwmdr.md` §3): one per process, `g_Processor`
(`0x18000E030`, a static object), shared by every `DWMIndirect`, used only where the build has frame escapes.
`src/RdsDWMDirectUpdateProcessor.h/.cpp`.

The original also implements RemoteApp's surface updates (`ProcessSurfaceUpdates` `0x180007FD0`, `ProcessWindowGeometry`,
`ProcessScrBlt`, `ProcessWindowDestroy`, `ProcessWindowDirtyRegion`, `GetWindowContext`, the window context array at
+0x08) and keeps two connection properties (`RefreshWTSConnectionProperties` `0x18000927C`: a GUID property
`{9a363f8e-1902-40da-a2cc-564f0940ade3}` into +0x4C, used as its traces' activity id; and
`PROPERTY_TYPE_GET_REMOTEAPP_HD_SUPPORT_LEVEL` into +0x64), refreshed at the first `Initialize` and after every
reconnect (`ResetStateOnSessionReconnect` `0x180007AE8`, flag +0x60, initially 1). Only RemoteApp and the traces read
them: not here (`../../docs/rdp-plan.md` D2).

## Fields

| Original | Type | Ours | Meaning |
|---|---|---|---|
| +0x00 | vtable | - | `IRdsDWMDirectUpdateProcessor` |
| +0x28 | `IRdsDWMDirectDriverIO *` | `m_pDriverIO` | the escapes (`docs/RdsDWMDirectDriverIO.md`) |
| +0x30 | `HDC` | `m_hdcMem` | the surface's memory DC, during an update |
| +0x38 | `HDC` | `m_hdcDisplay` | the surface's display DC, during an update; sent in the end of frame |
| +0x40 | `UINT` | `m_iFrame` | the last frame number |
| +0x44 | `LONG` | `m_cRef` | surfaces holding it |
| +0x48 | `BOOL` | `m_fInFrame` | a start went out, its end not yet |
| +0x68 | `BOOL` | - | the frame has HiDef RemoteApp updates |

## Methods

| Address | Method | Behaviour |
|---|---|---|
| `0x1800079C8` | `Initialize` (with `DWMIndirect::Init`'s `AddRef`: our `Acquire`) | Creates the driver IO if there is none (`RdsDwmDirectDriverIO_CreateInstance` `0x180004FB8`, then its `Initialize`: the device lookup); on failure nothing is kept and the surface has no processor. On success one more reference. |
| `0x180007930`, `0x180007950` | `AddRef`, `Release` | The last `Release` terminates. |
| `0x180007C5C` | `Terminate` | Releases the driver IO (a later surface creates a new one, looking the device up again). The frame number and the in-frame flag stay. |
| `0x180007FC0` | `SetUpdateContext(hdcMem, hdcDisplay)` | |
| `0x180009260`, `0x180008E34` | `SendMonitorStartOfFrame` (`ProcessStartOfFrame`) | In a frame: nothing (`S_OK`). Else: start of frame number `++m_iFrame`, "check reconnect". If it fails: reconnect reported, the same frame's start again with "acknowledge reconnect" (the original also marks the properties stale and refreshes them first). In a frame after a start that succeeded. The original also takes a timestamp (100 ns units of the surface's last tick), which the driver IO keeps and does not send. |
| `0x180009270`, `0x180009074` | `SendMonitorEndOfFrame` (`ProcessEndOfFrame`) | In a frame: end of frame (display DC, frame number, 1); out of the frame when it succeeded (the original also clears the HiDef flag). |
| `0x180007980` | `CurrentFrameHasHiDefUpdates` | RemoteApp's; not here. |
