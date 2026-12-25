# CDisplaySet

**Base:** none (COM-like refcount at +0x00, released by `Release`) · **Implements:** none · **Size:** variable: `0x118 + 72 * numPaths + 64 * numModes` bytes (allocated by `CDisplaySet::operator new(280, numPaths, numModes)`; path and mode arrays follow the header)
**Source:** export/classes/CDisplaySet.c (31 functions)

## Purpose
An immutable snapshot of the **display configuration** of the machine at one moment: one `CDisplay` per active output (in DXGI adapter/output order), the display-config path and mode arrays from `QueryDisplayConfig`, the bounds union of all displays, and the per-display **display settings** (font smoothing / ClearType, gamma level) with a cached gamma ramp per gamma level. `CDisplayManager` owns the current snapshot and builds a new one when the configuration changes. Render targets keep pointers to `CDisplay` objects of the snapshot they were created for (`CDesktopRenderTarget::Init`, `CHwDisplayRenderTarget::Create`).

Lifetime: refcounted. The manager holds one reference, `GetCurrentDisplaySet` callers take one more. `IsUpToDate` decides whether a set is still current (see `CDisplayManager`). Built on the composition thread; read-only afterwards except for `UpdateUniqueness` and `CDisplay::SetMonitorInfo`.

## Field layout
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | `DWORD` | m_refCount | 1 at construction. `Release` deletes at 0. |
| +0x04 | `DWORD` | m_displayUniqueness | ctor arg 1; compared with `CD3DModuleLoader::GetDisplayUniqueness()` by `IsUpToDate` |
| +0x08 | `DWORD` | m_displayRequestGen | ctor arg 2; compared with `dword_7FF4E1890A8` (bumped by `ScheduleUpdate`) |
| +0x0C | `DWORD` | m_adapterUniqueness | ctor arg 3; compared with `GetAdaptersUniqueness()` |
| +0x10 | `DWORD` | m_adapterRequestGen | ctor arg 4; compared with `dword_7FF4E1890AC` |
| +0x14 | `BYTE` | m_hasMirrorOrRemoteDisplay | set by `EnumerateDevices` when a device has `DISPLAY_DEVICE` flags `0x4000008` (name `(guess)`) |
| +0x15 | `BYTE` | m_hasNonWddmDisplay | set by `EnumerateDevices` when a device lacks `0x800000` (name `(guess)`); `CDisplay::ReadMode` refuses to read modes when either byte is set |
| +0x18 | `RECT` (L,T,R,B) | m_bounds | union of all display rectangles (`ComputeDisplayBounds`) |
| +0x28 | `DynArrayImpl<0>` (0x20 bytes) | m_displays | `CDisplay *` array. Count at +0x40, capacity at +0x3C, inline storage of 4 pointers at +0x48. |
| +0x68 | `DisplaySettings` (0x30 bytes) | m_defaultSettings | defaults read by `ReadDefaultDisplaySettings`; layout below |
| +0x98 + 8*g | `BYTE[512]` pointer | m_gammaTable[g] | cached 512-byte gamma ramp for gamma index `g` = 0..12; NULL until first use. Process heap block. |
| +0x100 | `UINT32` | m_numPaths | display-config path count (`QueryDisplayConfig` in/out) |
| +0x104 | `UINT32` | m_numModes | display-config mode count |
| +0x108 | `DISPLAYCONFIG_PATH_INFO *` | m_pPaths | = this+0x118; 72 bytes each |
| +0x110 | `DISPLAYCONFIG_MODE_INFO *` | m_pModes | = this+0x118 + 72*numPaths; 64 bytes each |
| +0x118 | (arrays) | | path array then mode array |

### DisplaySettings (`DS`, used for the defaults at +0x68 and for each display at `CDisplay+0x78`)
| Offset | Type | Name | Source / meaning |
|---|---|---|---|
| +0x00 | `DWORD` | PixelStructure | 0 none, 1 RGB, 2 BGR. Defaults from `SPI_GETFONTSMOOTHINGORIENTATION`; per display from registry `PixelStructure` |
| +0x04 | `DWORD` | GammaLevel | default 1900; per display registry `GammaLevel` (1000 when the display is not used for ClearType) |
| +0x08 | `DWORD` | ClearTypeLevel | default 100; per user registry `ClearTypeLevel` (HKCU) |
| +0x0C | `DWORD` | TextContrastLevel | default 1; per user registry `TextContrastLevel`, clamped to 6 |
| +0x10 | `DWORD` | m_cleartypeOn | `CompileSettings`: `PixelStructure != 0` |
| +0x14 | `float` | m_gammaExponent | `ClearTypeLevel * 0.0033333334` (= /300), negated when PixelStructure == 2 |
| +0x18 | `float` | m_gammaFixed | `m_gammaExponent * 65536.0` (16.16 fixed) |
| +0x1C | `DWORD` | m_simpleRamp | 1 when `PixelStructure == 1 && ClearTypeLevel == 100` |
| +0x20 | `DWORD` | m_gammaIndex | `GammaLevel <= 1000 ? 0 : min(12, (GammaLevel - 1000) / 100)` |
| +0x28 | `BYTE *` | m_pGammaTable | pointer to `m_gammaTable[m_gammaIndex]` (cache entry in the set) |

## Vtable
None.

## Methods

### 0x7FF4E0F7E60 `CDisplaySet(ulong, ulong, ulong, ulong, ulong, ulong)`
Sets refcount 1, the four generation/uniqueness values (+0x04..+0x10), clears the two bytes at +0x14/+0x15, initialises the `DynArrayImpl<0>` (inline capacity 4), `m_numPaths` = arg 5 (+0x100), `m_numModes` = arg 6 (+0x104), zeroes +0x18..+0x27 and the `DS` plus gamma cache (+0x68..+0xFF; 0x68 bytes), and points +0x108 and +0x110 into the trailing arrays.

### 0x7FF4E0F7950 `Init(CDXGIEnumeration const *dxgi)`
Order matters (each step's failure is stack-captured with the line in parentheses):
1. If `numPaths != 0`: `QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS (2), &numPaths, paths, &numModes, modes, NULL)` (line 1113).
2. `EnumerateDevices()` (1117): `EnumDisplayDevicesW` loop, see below.
3. `EnumerateMonitors()` (1119): `EnumDisplayMonitors` with `MonitorEnumProc`.
4. `ArrangeDXAdapters(dxgi)` (1121): order and bind displays to DXGI outputs.
   OpenDWM: in `EnumerateDevices` the session's remote display (the build's remote display driver,
   `platform/RemoteDisplay.cpp`) sets neither flag at +0x14/+0x15, opens no D3DKMT adapter and is marked
   `CDisplay::m_fRemoteOutput`; here it takes its output's adapter LUID instead of failing the LUID check (line 1831).
   `docs/CDWMOffScreenSwapChain.md`.
   PORT10: so does an indirect display (`CDisplay::m_fIndirect`: the adapter its GDI name opens is an IddCx driver's,
   `platform/Adapters.h`), whose output belongs to the adapter that renders it; it also takes that adapter's driver
   version (`CDXGIAdapterLimited::GetDriverVersion`) and logs `displays: <name> is indirect`
   (`../../docs/rdp-plan.md` §8.4).
5. `ReadDisplayModes(dxgi)` (1123): `CDisplay::ReadMode` for every display.
6. `ComputeDisplayBounds()` (no error path).
7. `ReadDefaultDisplaySettings()` (1127).
8. `ReadIndividualDisplaySettings()` (1129).
9. `ReadGraphicsAccelerationCaps(dxgi)` (1131).

### 0x7FF4E0F7F10 `EnumerateDevices(void)`
Loop over `EnumDisplayDevicesW(NULL, i, &dd, 2)` (flag 2 is undocumented; `EDD_GET_DEVICE_INTERFACE_NAME` is 1; `sizeof(DISPLAY_DEVICEW) = 840`):
- Skip devices without `DISPLAY_DEVICE_ATTACHED_TO_DESKTOP` (flag 1).
- Set `m_hasNonWddmDisplay` when `StateFlags & 0x800000` is clear; set `m_hasMirrorOrRemoteDisplay` when `StateFlags & 0x4000008` is set and skip the device when `StateFlags & 8` (primary) is also set.
- `ValidateDeviceName` on `DeviceName` (line 1393).
- For a device with `DISPLAY_DEVICE` bit 23 (`0x800000`) set: `D3DKMTOpenAdapterFromGdiDisplayName(DeviceName)` (line 1399), then `D3DKMTQueryAdapterInfo` with type 13 (`KMTQAITYPE_DRIVERVERSION`, `_QAI_DRIVERVERSION`, 4 bytes, line 1406) and type 1 (`KMTQAITYPE_UMDRIVERVERSION`-like, 524 bytes, `_KMTUMDVERSION`, status `0xC000...` ignored). The adapter LUID is taken from the opened adapter (`v26`: LUID at +4 of the 16-byte blob).
- `CDisplay *d = (CDisplay*)Heap->Alloc(800)` and `CDisplay::CDisplay(d, this, index, &dd, LUID, ...)` (line 1445 on failure).
- Append to m_displays (`DynArrayImpl<0>::AddMultipleAndSet`, line 0xBB = 187) or store in place when capacity allows.

OpenDWM's differences: a mirror device sets `m_hasMirrorOrRemoteDisplay` and is skipped before the name check; the
session's remote display (`platform/RemoteDisplay.cpp`) opens no adapter. PORT10: after the GDI-name open, a display
whose adapter is an indirect display adapter (`Platform::IsIndirectDisplayAdapter`; never on Windows 7) skips the
driver and UMD queries (its render adapter's version comes in `ArrangeDXAdapters`; the UMD version is DX9's) and,
though `DISPLAY_DEVICE_REMOTE` is set on RdpIdd's, sets no `m_hasMirrorOrRemoteDisplay`: it composes as a monitor
does.

### 0x7FF4E0F8324 `MonitorEnumProc(HMONITOR, HDC, RECT *, LPARAM)`
`GetMonitorDescription(hmon, &info)` (`GetMonitorInfoW`, line 1546), then `FindDisplayByName(info.szDevice)` and `CDisplay::SetMonitorInfo(display, hmon, rect)` (line 1552). Returns FALSE on error.

### 0x7FF4E0F8094 `ArrangeDXAdapters(CDXGIEnumeration const *dxgi)`
1. Sum the output counts of all DXGI adapters (`adapter+400` = output count). If the sum differs from `m_count`: error `0x8898009D`-family (`DoStackCapture(-2003304291, 1786)`).
2. For each adapter `A` with outputs: for each output `o` (record at `A+376`, stride 96), `HMONITOR` at `o+88`: find the display with `FindDisplayByHMonitor` (returns the index), move it to the adapter's slot in m_displays, and check `display+700 (LUID) == A+328 (adapter LUID)` (error line 1831). Set `display+24 = IDXGIOutput` (AddRef).
3. Failure to find a display by HMONITOR: line 1846.

### 0x7FF4E0F8224 `ReadDisplayModes(CDXGIEnumeration const *dxgi)`
Calls `CDisplay::ReadMode(display, dxgi)` for every display (error line 0x75A = 1882).

### 0x7FF4E0F842C `ComputeDisplayBounds(void)`
`m_bounds = Union(m_bounds, display->rect)` for all displays (`TMilRect<int>::Union`).

### 0x7FF4E0F8600 `ReadDefaultDisplaySettings(void)`
`SystemParametersInfoW` calls:
- `SPI_GETFONTSMOOTHING` (0x004A) into `smoothing`;
- `SPI_GETFONTSMOOTHINGTYPE` (0x200A) into `type` (`FE_FONTSMOOTHINGCLEARTYPE` = 2);
- `SPI_GETFONTSMOOTHINGORIENTATION` (0x2012) into `orientation` (1 = RGB, 0 = BGR).

Then: `DS.PixelStructure = (smoothing && type == 2) ? (orientation == 1 ? 1 : (orientation == 0 ? 2 : 0)) : 0`; `DS.GammaLevel = 1900`; `DS.ClearTypeLevel = 100`; `DS.TextContrastLevel = 1`; `CompileSettings(&DS)` (line 0x7A4 = 1956 on failure). Note the expression in the binary: `v5 = orientation == 0 ? 2 : 0; if (orientation == 1) v5 = 1;` (so orientation 1 gives 1, 0 gives 2, else 0), applied only when smoothing && type == 2.

### 0x7FF4E0F8488 `ReadIndividualDisplaySettings(void)`
For each display `d` (settings at `d+0x78`, which is `DS` for the display):
1. Copy the defaults into `d+0x78..+0x84` (`PixelStructure`, `GammaLevel`, `ClearTypeLevel`, `TextContrastLevel`).
2. If `d+0x70 (StateFlags) & 8` (primary display `(guess)`): `PixelStructure = 0` only.
3. Else:
   - if `d+796 (bpp) < 16`: `PixelStructure = 0`, `GammaLevel = 1000`;
   - else read `HKLM\Software\Microsoft\Avalon.Graphics\<last component of d.DeviceKey path>` values `PixelStructure` and `GammaLevel` (`CDisplayRegKey` ctor, `ReadDWORD`, line 0x823 = 2083 on failure);
   - read `HKCU\Software\Microsoft\Avalon.Graphics\<same key>` values `ClearTypeLevel` and `TextContrastLevel`; clamp contrast to 6.
4. `CompileSettings(d+0x78)`.

### 0x7FF4E0F86CC `CompileSettings(DisplaySettings &ds)`
Computes `ds+0x10..+0x20` as in the table above, then gets the gamma table for index `g = ds+0x20` from the set cache at `+0x98 + 8*g`; if NULL allocates 512 bytes (`ProcessHeap->Alloc(512)`, error line 0x7D9 = 2009, `E_OUTOFMEMORY`) and fills it with `CGammaHandler::CalculateGammaTable(table, g)`. `ds+0x28 = table`.

### 0x7FF4E0F7ACC / 0x7FF4E0F7C1C `ReadGraphicsAccelerationCaps` and `GetGraphicsAccelerationCaps(bool, ulong *, MilGraphicsAccelerationCaps *)`
For each display, `CDisplay::ReadGraphicsAccelerationCaps(dxgi)` (see CDisplay). `GetGraphicsAccelerationCaps` copies the caps of the display (or the default `sc_NoAccelerationCaps` when none) for the caller (the 113-line body was not analysed in this pass).

### 0x7FF4E0F7CD0 `IsEquivalentTo(CDisplaySet const *)`
Same count and every display `IsEquivalentTo` (see CDisplay). Used by `CDisplayManager::DeriveCurrentDisplaySet`.

### 0x7FF4E0C0F1C `GetDisplaySettings(UINT)`, 0x7FF4E0DB2E8 `Display(UINT)`, 0x7FF4E0FD2E0 `GetDisplay(UINT, CDisplay const **)`
Index accessors: `Display(i)` returns m_displays[i] (no bounds check); `GetDisplay` returns it through an out parameter; `GetDisplaySettings` returns the DS of display `i`.

### 0x7FF4E10F710 `GetDisplayIndexFromAdapterLUID(LUID, UINT *)`, 0x7FF4E111FD0 `GetDisplayIndexFromMonitor(HMONITOR, UINT *)`, 0x7FF4E0E9DF0 `GetDisplayIndexFromDisplayId(DisplayId, UINT *)`, 0x7FF4E0F9310 `FindDisplayByHMonitor(HMONITOR, UINT *)`, 0x7FF4E0F83D0 `FindDisplayByName(MONITORINFOEXW const *)`
Linear searches over m_displays: by LUID (`display+700`), by HMONITOR (the monitor handle stored by `SetMonitorInfo`, offset not verified), by `DisplayId`, by device name. Return the index (and the display pointer for the `FindDisplayBy*` forms) or 0 when not found.

### 0x7FF4E0F93A0 `FindDispConfigMode(LUID, UINT id, DISPLAYCONFIG_SOURCE_MODE **)`, 0x7FF4E0F9540 `FindDispConfigPathTarget(LUID, UINT id, DISPLAYCONFIG_PATH_TARGET_INFO **)`
Search the path/mode arrays for the entry with the given adapter LUID and source/target id.

### 0x7FF4E0F8040 `GetMonitorDescription(HMONITOR, MONITORINFOEXW *)`, 0x7FF4E0F8E7C `ValidateDeviceName(WCHAR const *, size_t)`, 0x7FF4E153FF0 `InspectLastError(void)`
Helpers: `GetMonitorInfoW` with error inspection (`GetLastError` + `SetLastError`), name validation (bounded `wcsnlen`-style), and the last-error diagnostic.

### 0x7FF4E0F969C `UpdateUniqueness(CDisplaySet const *newer)`
Copies the generation values of a newer equivalent set into this one (used when the configuration is equal but the counters moved).

### 0x7FF4E0B1C0C `Release(void)` and 0x7FF4E0F8800 `~CDisplaySet(void)`
Release decrements `m_refCount`; at 0 it calls the destructor, which frees the 13 gamma tables (`ProcessHeap->Free`, vtable slot +0x20), runs `~CDisplay` and frees each display (`ProcessHeap->Free`), then destroys the DynArray.

## Constants
| Value | Meaning |
|---|---|
| 0x118 (280) | header size |
| 72 / 64 | `DISPLAYCONFIG_PATH_INFO` / `DISPLAYCONFIG_MODE_INFO` sizes |
| 2 | `QDC_ONLY_ACTIVE_PATHS` |
| 0x4A, 0x200A, 0x2012 | `SPI_GETFONTSMOOTHING`, `SPI_GETFONTSMOOTHINGTYPE`, `SPI_GETFONTSMOOTHINGORIENTATION` |
| 2 | `FE_FONTSMOOTHINGCLEARTYPE` |
| 1900 / 100 / 1 / 6 / 1000 | default GammaLevel / ClearTypeLevel / TextContrastLevel / contrast max / neutral GammaLevel |
| 12 | maximum gamma index |
| 0.0033333334 (1/300) | ClearType to exponent scale |
| 65536.0 | 16.16 fixed-point scale |
| 512 | gamma table size (bytes) |
| 13 | gamma cache entries |
| 0x8898009D (-2003304291) | DXGI/display mismatch in `ArrangeDXAdapters` |
| Registry | see "Registry values" in the Constants section of CDisplay (same keys) |

## Registry values read (for re-implementation)
- `HKEY_LOCAL_MACHINE\Software\Microsoft\Avalon.Graphics\<key>`: `PixelStructure` (DWORD), `GammaLevel` (DWORD). `<key>` is the last `\`-separated component of the display's registry device key (`DISPLAY_DEVICE.DeviceKey` from character 18 on, see CDisplay ctor); read only when the display's bpp >= 16 and it is not flagged.
- `HKEY_CURRENT_USER\Software\Microsoft\Avalon.Graphics\<key>`: `ClearTypeLevel` (DWORD), `TextContrastLevel` (DWORD, clamped to 6).
- The per-display HKLM key path is also read by `CDisplay` for `HardwareInformation.MemorySize` (DWORD) and `InstalledDisplayDrivers` (string), see CDisplay.

## Relationships
- Created by `CDisplayManager::CreateNewDisplaySet`; owned by `CDisplayManager` (`g_pCurrentDisplaySet`).
- Owns: `CDisplay` objects (800 bytes each), gamma tables (via `CGammaHandler`).
- Uses: `CDXGIEnumeration` / `CDXGIAdapterLimited` (adapters and outputs), `CDisplayRegKey` (registry), `CD3DModuleLoader` (uniqueness), `CGammaHandler::CalculateGammaTable`, D3DKMT (`D3DKMTOpenAdapterFromGdiDisplayName`, `D3DKMTQueryAdapterInfo`, `D3DKMTCloseAdapter`), `QueryDisplayConfig`, `EnumDisplayDevicesW`, `EnumDisplayMonitors`, `SystemParametersInfoW`.
- Used by: `CDesktopRenderTarget` (`Init`, `GetBitmapSharedHandle`, `GetNumberOfDisplays`), `CHwDisplayRenderTarget::Create`, `CMetaRenderTarget`/`CMetaIterator` (display rectangles), `CSlaveHWndRenderTarget` (display lookup), `CPartitionVerticalBlankScheduler`.

## Open questions
1. `m_hasMirrorOrRemoteDisplay` / `m_hasNonWddmDisplay` (+0x14, +0x15) names are guesses; the flag meanings are the DISPLAY_DEVICE state bits (`0x4000008`, `0x800000`). Confirm the bit names from the Windows 7 headers (`DISPLAY_DEVICE_*`).
2. `EnumerateDevices`: the exact type-1 `D3DKMTQueryAdapterInfo` value (524-byte buffer) and whether its result is the `_KMTUMDVERSION` the CDisplay ctor receives. Read `EnumerateDevices` 0x7FF4E0F7F10 lines 1412-1425 in asm.
3. `ReadIndividualDisplaySettings` only reads HKLM when bpp >= 16 and the primary flag is clear. The `flags & 8` meaning ("primary"?) is `(guess)`; confirm with the `DISPLAY_DEVICE_PRIMARY_DEVICE` bit (0x4).
4. `CDisplaySet::GetGraphicsAccelerationCaps` (113 lines) was not analysed; it returns the caps used by `CMILFactory` / `CComposition` for tier decisions.
5. The DS gamma-ramp formulas are in `CGammaHandler` (see that doc).

## Re-implementation (layer 8)

Authoritative over the first-pass text above.

The binary opens the adapter only when `StateFlags & 0x800000` (undocumented; "WDDM display" is a guess). The flag comes with `EnumDisplayDevicesW`'s undocumented flag 2: layer 8 passed `EDD_GET_DEVICE_INTERFACE_NAME` (1) by mistake and did not see it, on the host or on Windows 7 (`MILERR_DXGI_ENUMERATION_OUT_OF_SYNC`, line 1831). With 2, real display sets build on both, and the flag-clear path is untested.
