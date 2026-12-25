# CDisplay

**Base:** none · **Implements:** none · **Size:** 0x320 (800) bytes in the original, OpenDWM's 0x328 (`m_luidSource`, below) (allocated from the process heap in `CDisplaySet::EnumerateDevices`)
**Source:** export/classes/CDisplay.c (8 functions)

## Purpose
One physical (or mirrored) output as seen by dwmcore: the GDI display device (`DISPLAY_DEVICEW`), its monitor rectangle, its current mode, the adapter LUID it belongs to, the driver version, the video memory size and the per-display settings (`DisplaySettings`, see `CDisplaySet`). A `CDisplay` belongs to exactly one `CDisplaySet` snapshot and is destroyed with it. Render targets read it when they are created:
- `CDesktopRenderTarget::Init` takes the display rectangle (+0x20) and creates one `CHwDisplayRenderTarget` per display;
- `CHwDisplayRenderTarget::Create` calls `CalcSwapChainParameters` (mode, format, buffer count, swap effect) and asks the D3D device manager for the device with the display's adapter LUID (+0x2BC).

## Field layout
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | `CDisplaySet *` | m_pSet | owner snapshot (not referenced) |
| +0x08 | `DWORD` | m_index | index in the set; ArrangeDXAdapters rewrites it |
| +0x10 | `QWORD` | (reserved) | 0 at construction |
| +0x18 | `IDXGIOutput *` | m_pOutput | set by `CDisplaySet::ArrangeDXAdapters` (AddRef'd) |
| +0x20 | `RECT` (L,T,R,B) | m_rect | display rectangle in desktop coordinates; set by `SetMonitorInfo` (monitor rect) |
| +0x30 | `WCHAR[32]` | m_deviceName | `DISPLAY_DEVICE.DeviceName` (e.g. `\\.\DISPLAY1`), 64 bytes copied from `dd+4` |
| +0x70 | `DWORD` | m_stateFlags | `DISPLAY_DEVICE.StateFlags` (`dd+324`) |
| +0x78 | `DisplaySettings` (0x30 bytes) | m_settings | per-display `DS` (`PixelStructure`, `GammaLevel`, `ClearTypeLevel`, `TextContrastLevel`, computed fields, gamma table pointer at +0xA0); see CDisplaySet |
| +0xA8 | `DWORD` | m_videoMemoryKB? | registry `HardwareInformation.MemorySize` (bytes or KB, `(guess)` unit), read in the ctor; 0 when missing |
| +0xAC | `BYTE` | m_fRemoteOutput | OpenDWM (padding in the original): the session's remote display (`CDisplaySet::EnumerateDevices`, `CDWMOffScreenSwapChain.md`) |
| +0xAD | `BYTE` | m_fIndirect | OpenDWM, PORT10 (padding in the original): an indirect display, whose kernel adapter is an IddCx driver's (`platform/Adapters.h`, `../../docs/rdp-plan.md` §8.4); never on Windows 7 |
| +0xAE | `WCHAR[260]` | m_installedDisplayDrivers | registry `InstalledDisplayDrivers`, 520 bytes (0x208); cleared when the read fails |
| +0x2B8 | `DWORD` | m_driverFlags | 0 at construction (`(guess)`: feature-level or WDDM driver class; compared with 0xA000 in `CalcSwapChainParameters` for `BufferUsage`) |
| +0x2BC | `LUID` (8 bytes) | m_adapterLuid | adapter LUID from the D3DKMT adapter; the render target create path uses it to find the device. OpenDWM: for the remote output and an indirect display, `CDisplaySet::ArrangeDXAdapters` replaces it with the adapter whose DXGI output shows the display (the render adapter) |
| +0x2C4 | `DWORD` | m_qaiA | `CDisplay` ctor arg 6 (low DWORD of the adapter query blob) `(guess)` |
| +0x2C8 | `DWORD` | m_qaiB | ctor arg 7 (high DWORD of the blob) `(guess)` |
| +0x2CC | `DWORD` | m_driverVersion | ctor arg 8: `_QAI_DRIVERVERSION` (KMT query type 13) |
| +0x2D0 | `DWORD` | m_umdVersion | ctor arg 9: `_KMTUMDVERSION` (KMT query type 1) |
| +0x2DC | `DWORD` | m_width | current mode width (after rotation swap); from `ReadMode` |
| +0x2E0 | `DWORD` | m_height | current mode height |
| +0x2E4 | `DWORD` | m_refreshNum | refresh rate numerator (`DISPLAYCONFIG_RATIONAL`) |
| +0x2E8 | `DWORD` | m_refreshDen | refresh rate denominator (ctor sets 1) |
| +0x2EC | `DWORD` | m_dxgiFormat | desktop format: `87` (`DXGI_FORMAT_B8G8R8A8_UNORM`) when bpp >= 32, else 0 |
| +0x2F0 | `QWORD` | m_scanlineOrdering | `DISPLAYCONFIG_VIDEO_SIGNAL_INFO.scanLineOrdering` |
| +0x2F4 | `DWORD` | m_scaling | `DXGI_MODE_SCALING` value (0 = unspecified) `(guess)` |
| +0x2F8 | `DWORD` | m_rotation | `DISPLAYCONFIG_ROTATION` |
| +0x2FC | `MilGraphicsAccelerationCaps` (0x24 bytes at +0x2FC..+0x31F) | m_caps | copied from `CDisplaySet::sc_NoAccelerationCaps` in the ctor, filled by `ReadGraphicsAccelerationCaps` |
| +0x31C | `DWORD` | m_bpp | bits per pixel (8/16/24/32), from `ReadMode`. **Inside the caps copy**: see open question 1. |
| +0x320 | `LUID` | m_luidSource | OpenDWM: the adapter of the display's source, the one its GDI name opens (the ctor's LUID). `ReadMode` looks the display-config mode and target up by it: an indirect display's path is on the indirect adapter, not on the render adapter `m_adapterLuid` becomes |

## Vtable
None.

## Methods

### 0x7FF4E0F8F58 `CDisplay(CDisplaySet const *set, UINT index, DISPLAY_DEVICEW const *dd, LUID luid, UINT qa0, UINT qa1, _QAI_DRIVERVERSION drv, _KMTUMDVERSION umd)`
1. `set`, `index`, `luid` (+0x2BC), the two `qa` values (+0x2C4, +0x2C8), `drv` (+0x2CC), `umd` (+0x2D0) stored.
2. `m_stateFlags = dd->StateFlags`, `m_deviceName` copied from `dd->DeviceName`.
3. Zeroes +0x10, +0x18, `m_bpp`-area fields, +0x2B8 = 0, +0x2D4..+0x2F8 (mode fields), `m_refreshDen` = 1.
4. Copies the default caps (`sc_NoAccelerationCaps`, 0x24 bytes) to +0x2FC.
5. If the device key (`dd->DeviceKey`, from character 18 on, i.e. after `\Registry\Machine\`) is a valid path longer than 18 characters: opens `HKLM\...` (`CDisplayRegKey(path)`) and reads `HardwareInformation.MemorySize` (DWORD, +0xA8) and `InstalledDisplayDrivers` (string, +0xAE, 0x208 bytes; zero on failure).
   A `DeviceKey` that is not terminated within 128 WCHARs yields `E_INVALIDARG` (0x80070057) in the ctor's local status, and the registry reads are skipped (the constructor still succeeds).

### 0x7FF4E0F8888 `~CDisplay(void)`
Closes the D3DKMT adapter handle (`D3DKMTCloseAdapter`).

### 0x7FF4E0F9408 `ReadMode(CDXGIEnumeration const *)`
OpenDWM: a remote output (`m_fRemoteOutput`, +0x0AC, padding in the original; set by `CDisplaySet::EnumerateDevices`) reads
its mode in `ReadRemoteMode` instead: rdsdwmdr's `DwmIndirectOutput`, GDI's size and depth, no rotation
(`docs/CDWMOffScreenSwapChain.md`). PORT10: the lookups below use `m_luidSource` (an indirect display's path is on its
own adapter).

Looks up the display's `DISPLAYCONFIG_SOURCE_MODE` (`FindDispConfigMode(set, luid, id)`, line 2623) and `DISPLAYCONFIG_PATH_TARGET_INFO` (`FindDispConfigPathTarget`, line 2632). If the target rotation is 90 or 270 the width and height are swapped. Then:
- `m_width`, `m_height` (+0x2DC, +0x2E0), `m_refreshNum/Den` (+0x2E4, +0x2E8) from the target's refresh rate;
- `m_bpp` (+0x31C) from `pixelFormat`: `1 -> 8`, `2 -> 16`, `3 -> 24`, `4 -> 32`, `5 -> 0` (unknown, the value 0 is set for other formats). (The pseudocode `v10 - 1` ladder: 1 = 8, 2 = 16, 3 = 24, 4 = 32.)
- if `m_bpp >= 32`: `m_dxgiFormat = 87`, `m_rotation`, `m_scanlineOrdering` set; otherwise `m_dxgiFormat = 0` and the function returns `-2003304442` (`0x88980006`, line 2694) so the display is not used.
- Skipped entirely when `m_pSet->m_hasNonWddmDisplay` or `m_hasMirrorOrRemoteDisplay` is set (returns S_OK).

### 0x7FF4E0F934C `SetMonitorInfo(HMONITOR, RECT *)`
Stores the monitor rectangle into `m_rect` (+0x20) and the monitor handle (`(guess)` at +0x58).

### 0x7FF4E0F89F4 `ReadGraphicsAccelerationCaps(CDXGIEnumeration const *)`
Looks up the adapter (`CDXGIEnumeration::GetAdapterNoRefFromLuid(luid)`), the device caps for the adapter (`CD3DDeviceTable::GetDeviceCapsForAdapter`, creating a `CDirect3DCaps`) and computes the **graphics acceleration tier** (`GraphicsAccelerationTier::GetTier`) into `m_caps` (+0x2FC). If no adapter/caps are found the caps stay at `sc_NoAccelerationCaps`.

### 0x7FF4E0F9638 `MatchPnPId(CDXGIEnumeration const *)`
Finds the DXGI adapter for `m_adapterLuid` and compares its PnP ID with the display's device ID (returns the match result, used to bind an output to an adapter).

### 0x7FF4E0F96B0 `IsEquivalentTo(CDisplay const *)`
Compares the identity fields (device name, LUID, index, bounds, mode, refresh, format, rotation, settings) to decide whether two snapshots describe the same display. Returns 0 or 1.

### 0x7FF4E0FC4B8 `CalcSwapChainParameters(TMILFlags<MilRTInitialization> flags, HWND hwnd, DXGI_SWAP_CHAIN_DESC *desc, UINT *outVsync)`
Fills a 72-byte `DXGI_SWAP_CHAIN_DESC` from the display (called by `CHwDisplayRenderTarget::Create` with the `flags` of the render target):
| Desc field (offset) | Value |
|---|---|
| BufferDesc.Width (+0), Height (+4) | full screen: display width/height (swapped when flag `0x10000000` is set, the rotated case); windowed: `1`, `1` (resized later) |
| BufferDesc.RefreshRate (+8, +12) | full screen: display refresh (+0x2E4, +0x2E8); windowed: `0 / 1` |
| BufferDesc.Format (+16) | full screen: `m_dxgiFormat` (87); windowed: `CalcRenderTargetFormat(m_dxgiFormat, flags)` |
| BufferDesc.ScanlineOrdering (+20) | `m_scanlineOrdering` (+0x2F0) |
| BufferDesc.Scaling (+24) | `m_scaling` (+0x2F4) |
| SampleDesc.Count (+28) / Quality (+32) | `1` / `0` |
| BufferUsage (+36) | `0x20` (`DXGI_USAGE_RENDER_TARGET_OUTPUT`), or `0x70` when `m_driverFlags >= 0xA000` (`(guess)`: shader-input usage added) |
| OutputWindow (+48) | `hwnd` |
| Windowed (+56) | `1` for windowed, `0` for full screen (flag `0x10`) |
| BufferCount (+40) | `2` when flag `0x400` (double buffer), else `1` |
| SwapEffect (+60) | `1` (`DXGI_SWAP_EFFECT_SEQUENTIAL`) when flag `0x400` or `0x8`, else `0` (`DISCARD`) |
| Flags (+64) | `1` (`DXGI_SWAP_CHAIN_FLAG_NONPREROTATED`) when flag `0x800`, else 0 |
`*outVsync = (~flags & 4) >> 2` (1 when flag `0x4` is clear).

## Constants
| Value | Meaning |
|---|---|
| 0x320 (800) | CDisplay size in the original (OpenDWM's 0x328) |
| 87 | `DXGI_FORMAT_B8G8R8A8_UNORM` (desktop format for >= 32 bpp) |
| 0x20 / 0x70 | `DXGI_USAGE_RENDER_TARGET_OUTPUT` / with extra usage bits `(guess)` |
| 0x10 | `MilRTInitialization` flag: full screen |
| 0x10000000 | flag: display rotated 90/270, width and height swapped |
| 0x400 | flag: double buffered (2 back buffers, SEQUENTIAL) |
| 0x8 | flag: SEQUENTIAL swap |
| 0x800 | flag: NONPREROTATED / use current orientation in `CDesktopRenderTarget::Init` |
| 0x4 | flag: no vsync when set (outVsync = 0) |
| 0x1000 | flag used by `CDesktopRenderTarget::Init` (clip to display rect unless single display) |
| 0xA000 (40960) | driver-flag threshold for BufferUsage `(guess)` |
| 1 / 2 / 3 / 4 | `pixelFormat` values of `DISPLAYCONFIG_SOURCE_MODE` -> 8 / 16 / 24 / 32 bpp |
| 90 / 270 | `DISPLAYCONFIG_ROTATION_ROTATE90 / 270` |
| 0x88980006 | "mode not usable" (`ReadMode`, bpp < 32) |
| 2623, 2632, 2694 | `ReadMode` stack-capture lines |
| 354 .. 428 | `CalcSwapChainParameters` lines (not stack-captured) |

## Registry values read (per display)
`HKLM\...\<DeviceKey tail>`: `HardwareInformation.MemorySize` (DWORD), `InstalledDisplayDrivers` (SZ/EXPAND_SZ, 260 WCHARs). The settings registry reads (`PixelStructure`, `GammaLevel`, `ClearTypeLevel`, `TextContrastLevel`) are performed by `CDisplaySet::ReadIndividualDisplaySettings`.

## Relationships
- Owner: `CDisplaySet`. Uses: `CDisplayRegKey`, `CDXGIEnumeration`, `CDirect3DCaps`, `CD3DDeviceTable`, `GraphicsAccelerationTier`, D3DKMT, `QueryDisplayConfig`.
- Used by: `CDesktopRenderTarget` (rectangle, count), `CHwDisplayRenderTarget::Create` (`CalcSwapChainParameters`, LUID), `CDesktopHWNDRenderTarget` / `CDesktopFullScreenRenderTarget` (`EditMetaData`, `SetPosition`, `GetIntersectionWithDisplay`), `CSlaveHWndRenderTarget`, `CPartitionVerticalBlankScheduler`.

## Open questions
1. **+0x31C (bpp) vs the caps copy.** The constructor copies 0x24 bytes of caps to +0x2FC (ends at +0x31F), and `ReadMode` writes bpp at +0x31C. If the caps struct is 0x24 bytes, bpp is overwritten by the caps copy when `ReadGraphicsAccelerationCaps` runs after `ReadMode` (it does, in `CDisplaySet::Init`). Check `MilGraphicsAccelerationCaps` size and the offsets in `ReadGraphicsAccelerationCaps` (0x7FF4E0F89F4) and `ReadIndividualDisplaySettings` (reads bpp at `+796`).
2. Several ctor arguments (+0x2C4..+0x2D0) are typed `_QAI_DRIVERVERSION` / `_KMTUMDVERSION` only in the signature; field names are `(guess)` until `EnumerateDevices` lines 1412-1425 are checked in asm.
3. `CalcSwapChainParameters` threshold 40960 and the BufferUsage bits: `(guess)`; confirm by listing `CDisplay::CalcSwapChainParameters` in asm (0x7FF4E0FC4B8).
4. `m_videoMemoryKB` unit (bytes vs KB) is not known: read the `HardwareInformation.MemorySize` consumers (`CD3DDeviceLevel1` / `CMILFactory`).
5. The per-display monitor handle offset used by `FindDisplayByHMonitor` is not confirmed (guessed at +0x58).
