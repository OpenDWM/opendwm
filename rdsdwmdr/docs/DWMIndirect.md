# DWMIndirect

One remote surface: the composed desktop in a section, copied into the remote display device's DC on every update
(`docs/rdsdwmdr.md` §1). Implements `IDWMRemotingIndirect` (`docs/rdsdwmdr.md` §2). `src/DWMIndirect.h/.cpp`.

The original derives from `CTSUnknown` (an aggregatable COM base: `INonDelegatingUnknown` at +0x00, `CTSObject` at +0x08
with signature `0xDBCAABCD` at +0x10, the outer unknown at +0x18, the count at +0x20; an object registry
`TSRegisteredObject<DWMIndirect,32>` slot at +0x30) and puts the interface at +0x28. 0x178 bytes, `operator new`.
Ours is a plain reference-counted class; the fields keep their meaning:

| Original | Type | Ours | Meaning |
|---|---|---|---|
| +0x38 | `HANDLE` | `m_hSection` | the surface's section, owned |
| +0x40 | `HDC` | `m_hdcDisplay` | the remote display device's DC (`Platform::CreateRemoteDisplayDC`) |
| +0x48 | `HDC` | `m_hdcMem` | a memory DC holding the DIB section |
| +0x50 | `HBITMAP` | `m_hbmSurface` | 32 bpp DIB section on the section, offset 0 |
| +0x58 | `void *` | `m_pvBits` | its bits |
| +0x60, +0x64 | `int` | `m_cx`, `m_cy` | the context's size (`cy` < 0: top-down) |
| +0x68 | `HANDLE` | `m_hSyncThread` | `SyncThread` |
| +0x70 | `HANDLE` | `m_hSyncEvent` | auto-reset, set on every tick |
| +0x78 | `LONG` | `m_fStopSync` | ends the thread |
| +0x80 | `CRITICAL_SECTION` | `m_csSync` | guards the tick fields |
| +0xA8, +0xAC | `UINT` | `m_cPresents` | updates (the original keeps a copy at +0xAC for the statistics) |
| +0xB0 | `UINT` | `m_cSyncs` | ticks |
| +0xB8 | `LARGE_INTEGER` | `m_qpcLastSync` | QPC of the last tick (set by the constructor too) |
| +0xC0 | `UINT` | `m_cSyncsAtLastPresent` | ticks at the last update |
| +0xC8 | `LARGE_INTEGER` | - | QPC at the last update, only traced |
| +0xD0 | `LARGE_INTEGER` | - | QPC frequency, for a timestamp only the start of frame takes (and does not send) |
| +0xD8 | `UINT` | `m_iDebugPen` | the last debug pen |
| +0xDC | `BYTE` | `m_bDebugHatch` | the next debug hatching (0, 1) |
| +0xE0 | `HPEN[3]` | `m_rghpenDebug` | solid, width 2: red, green, blue |
| +0x120 | `HRGN` | `m_hrgnFull` | (0, 0, cx, \|cy\|) |
| +0x128 | `UINT` | `m_msFrameInterval` | the tick period, 31 by default |
| +0x12C | `WCHAR[32]` | `m_szDevice` | the context's device |
| +0x170 | `RdsDWMDirectUpdateProcessor *` | `m_pProcessor` | null without escapes |
| - | `CRITICAL_SECTION` | `m_csOutput` | OpenDWM's: guards the display DC and `m_fWholeSurface` (the sync thread draws too) |
| - | `bool` | `m_fWholeSurface` | OpenDWM's: the display showed another desktop, the next copy is the whole surface |

## Methods

| Address | Method | Behaviour |
|---|---|---|
| `0x1800022A4` | constructor | Zeroes the fields, frame interval 31, `QueryPerformanceCounter` into the last tick, critical section. The original also reads the session id and the counter's frequency (traces, the unsent timestamp). |
| `0x180002080` | destructor | Stops and joins the sync thread, deletes the pens, the memory DC, the bitmap, the full region, closes the section, deletes the display DC, the critical section, closes the event, releases the processor. BUG FIX: the original deletes the bitmap while the memory DC holds it (which fails) and the DC after, leaking the DIB section. |
| `0x180001D90` | `Create` (`DwmIndirectCreate`) | `E_INVALIDARG` for a null out pointer, `E_OUTOFMEMORY`; one reference, `Init`, released on failure. The section is closed on every failure (the original: only after `Init` stored it). |
| `0x1800024B0` | `Init` | The processor where the build has escapes (failure is only traced in the original, which always asks); the device name; the display DC (`E_FAIL`); the memory DC (`E_FAIL`); the DIB section (`BITMAPINFOHEADER` 40 bytes, cx × cy, 1 plane, 32 bpp, `BI_RGB`; `E_FAIL`) selected into the memory DC; the three pens; the full region (`E_OUTOFMEMORY`); the registry values (`docs/Globals.md` §3); the event and the thread (`E_FAIL`, the event closed); then `Platform::NotifyRemotingOutputCreated`. |
| `0x180001110` | `QueryInterface` | `docs/rdsdwmdr.md` §2. |
| `0x180003140`, `0x180002B5C` | `UpdateSurface` (`UpdateMonitorSurface`) | Under `m_csOutput` (ours). Processor: update context (memory DC, display DC), start of frame. OpenDWM: while `Platform::ShowsComposedDesktop` is false (Windows 7, another desktop is the input desktop; `docs/rdsdwmdr.md` §3) no move and no region is copied and `m_fWholeSurface` is set; the first update after that copies the whole surface, as after a reconnect. Each move: `CopyInTarget`. After a reconnect the dirty region is the full one. With a region: `CopyRegion`. Processor: end of frame, update context cleared. `UpdatePresentStats`. `S_OK`. The original returns early, with no statistics, for an empty update in a frame that carried HiDef RemoteApp updates. |
| part of `0x180002B5C` | `CopyRegion` | `SelectClipRgn(display, region)`, `GetRgnBox`, `BitBlt(display, box.left, box.top, width + 1, height + 1, mem, box.left, box.top, SRCCOPY)` (the clip cuts the extra row and column), debug outlines, `SelectClipRgn(display, full)`. |
| - | `CheckShownDesktop` | OpenDWM's, every tick before it is signalled: `Platform::ShowsComposedDesktop`; then under `m_csOutput`, false sets `m_fWholeSurface`, and true with it set clears it and copies the whole surface (`CopyRegion(full)`). The section always holds the whole composed desktop, so this needs nothing from dwmcore, which sends no update for a desktop that did not change while another one was shown. Always true after Windows 7: nothing happens. |
| `0x180003524` | `CopyInTarget` | `SelectClipRgn(display, move clip)`, `BitBlt(display, left + dx, top + dy, width, height, display, left, top, SRCCOPY)`, the debug outline of the destination (current pen, hatched both ways), `SelectClipRgn(display, NULL)`. |
| part of `0x180002B5C` | `DrawDebugRegion` | Each rectangle of the region (`GetRegionData`): next pen (`(pen + 1) % 3`), the current hatching, then the hatching toggles. |
| `0x1800039E4` | `UpdatePresentStats` | `++m_cPresents`; under the lock, the tick count at this update. |
| `0x180003700` | `SyncThread` | Until stopped: `Sleep(interval - 1)` (0 for an interval of 0), `CheckShownDesktop` (ours), then under the lock: `++m_cSyncs`, `QueryPerformanceCounter`, `SetEvent`. |
| `0x180003790` | `GetLastUpdateCount` | `m_cPresents`. |
| `0x1800037B0` | `GetUpdateStatistics` | `docs/rdsdwmdr.md` §2. |
| `0x1800038D0` | `WaitForUpdateSync` | `ResetEvent`, `WaitForSingleObject(INFINITE)`. |
| `0x180003250` | `UpdateSurfaceEx` | RemoteApp's; `E_NOTIMPL`. |
| `0x180003900` | - | `IsHiDefRemoteAppEnabled` (the original's: has a processor), for `QueryInterface`'s Ex. Not needed. |

## Open questions

- What the driver does with the DC handle in the end of frame.
- Answered (2026-11-28): the display DC reaches the driver while the session is composed, on Windows 7 with the
  information context (`docs/rdsdwmdr.md` §3); not inside a rectangle the client's multimedia redirection covers
  (`../../docs/rdp-plan.md` step 6), which is the client's.
  (`../../docs/rdp-plan.md` §6).
