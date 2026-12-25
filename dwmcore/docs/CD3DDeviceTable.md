# CD3DDeviceTable

**Base:** `CMILRefCountBase` (refcounted process singleton) · **Implements:** none · **Size:** not stated (static object `g_deviceTable`; the code uses offsets up to +0x68 of its own fields)
**Vtable:** `CD3DDeviceTable::vftable` (destructor `0x7FF4E154084`)
**Source:** `export/classes/CD3DDeviceTable.c` (12 functions, 610 lines)

## Purpose
`CD3DDeviceTable` is the process-wide cache that maps each **DXGI adapter** (by LUID) to the `ID3D10Device1` created for it, together with the adapter's `DXGI_ADAPTER_DESC` and its `IDXGIAdapter`. Creating a Direct3D device is expensive, and the composition engine can ask for the same adapter's caps or device many times, so the table keeps one device per adapter and hands it out (`GetD3DDeviceForAdapter`). It also decides the **feature level** of each device (it tries 10.1 down to 9.1, see `CreateD3DDevice`) and rejects drivers known to be bad (`CheckForBadDx10Drivers`).

The singleton is `g_deviceTable` (returned by `GetD3DDeviceTable`). `CD3DDeviceManager` calls it on DXGI enumeration changes (`SynchronizeValidAdapters`) and when a device is lost (`RemoveDeviceFromTable`, from `CD3DDeviceLevel1::MarkUnusable`). Threading: callers hold the device manager's lock.

## Field layout
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | vptr | | `CD3DDeviceTable::vftable` |
| +0x08 | `CMILRefCountBase` | | refcount (AddRef'd by the constructor) |
| +0x10 | `DynArray<0>` (304-byte elements) | m_adapters | data ptr +0x10, capacity +0x24 (DWORD), count +0x28 (DWORD). Element = copy of an adapter's `DXGI_ADAPTER_DESC` (304 bytes); its `AdapterLuid` is at element +0x128 (296) |
| +0x30 | `DynArray<1>` (8-byte elements) | m_adapterInterfaces | data +0x30, capacity +0x44, count +0x48. `IDXGIAdapter*` (AddRef'd) for each entry |
| +0x50 | `DynArray<1>` (8-byte elements) | m_devices | data +0x50, capacity +0x64, count +0x68. `ID3D10Device1*` (AddRef'd) for each entry |

The three arrays are index-parallel: entry `i` of each is the same adapter. The constructor constructs the three arrays at globals `0x7FF4E189370`, `0x7FF4E189390` and `0x7FF4E1893B0` (the code's `unk_` symbols, the array headers of the singleton).

## Vtable
`CD3DDeviceTable::vftable`: `CMILRefCountBase` slots (AddRef, Release, deleting dtor). No further virtuals in this class.

## Methods

### GetD3DDeviceTable() `0x7FF4E0F7B50`
Returns `&g_deviceTable`.

### CD3DDeviceTable() `0x7FF4E10B2D4`
`CMILRefCountBase` constructor; sets the vptr; constructs the three DynArrays; `AddRef` (so the singleton starts with refcount 1).

### ~CD3DDeviceTable() `0x7FF4E154084`
Sets the vptr, `DestroyResources`, destroys the three arrays, `~CMILRefCountBase`.

### FindAdapter(const DXGI_ADAPTER_DESC &desc, uint *index) `0x7FF4E0F8B80`
Linear search of the adapter entries for `entry.AdapterLuid == desc.AdapterLuid` (8-byte compare). On a hit sets `*index` and returns 1; else returns 0.

### GetDeviceCapsForAdapter(CDXGIAdapterLimited *a, CDirect3DCaps *caps) `0x7FF4E0F8AD0`
Copies the adapter's descriptor LUID (`a+0x148`) and calls `FindAdapter`. If not found: `CreateAdapterDevicePair(a, &index)` (error 80). Then `CDirect3DCaps::Initialize(caps, a->LUID (+0x148), m_devices[index])` (error 84).

### CreateAdapterDevicePair(CDXGIAdapterLimited *a, uint *index) `0x7FF4E102DD8`
1. `CreateD3DDevice(this, a, a->IDXGIAdapter (+0x18), &dev)` (error 154 on failure).
2. Append the adapter descriptor (copy 0x130 bytes from `a+0x20`) to `m_adapters` (grow through `DynArrayImpl<0>::AddMultipleAndSet`; errors 156, 187).
3. AddRef the `IDXGIAdapter` and append it to `m_adapterInterfaces` (errors 158, 187).
4. Append the device to `m_devices` (errors 161, 187).
5. `*index = count - 1`. The local reference to the device is released.

### CreateD3DDevice(CDXGIAdapterLimited *a, IDXGIAdapter *adapter, ID3D10Device1 **out) `0x7FF4E102FB0`
1. `CheckForBadDx10Drivers(adapter, &maxLevel)` (error 251 on failure).
2. Feature-level cap: if `maxLevel >= 0xA000` (10.0): if `CCommonRegistryData::m_fForce10Level9` then `maxLevel = 0x9300` (9.3); else if the adapter's driver field `a+0x150` (int index 84 = +0x150) is below 1105 and `!CCommonRegistryData::m_fForce10OnWDDM1_0`, then `maxLevel = 0x9300`.
3. Try the feature levels in this order: `0xA100` (41216, 10.1), `0xA000` (40960, 10.0), `0x9300` (37632), `0x9200` (37376), `0x9100` (37120). Skip levels above `maxLevel`. For each, call `D3D10CreateDevice1(adapter, D3D10_DRIVER_TYPE_HARDWARE, NULL, flags = 0x99, featureLevel, SDKVersion = 0x20 (D3D10_1_SDK_VERSION), &dev)`.
   - On `E_NOINTERFACE` (`0x80004002`) or `DXGI_ERROR_UNSUPPORTED` (`0x887A0004`) try the next level; after the five levels fail: `0x8898008D` (device unusable, line 381).
   - Any other failure: `DoStackCapture(hr, 372)` and stop.
4. `dev->SetExceptionMode(0)` (line 388 on failure). On success `*out = dev` (ownership transferred).

The flags `0x99` are the D3D10 creation flags of the binary (bits `0x80`, `0x10`, `0x08`, `0x01`); the names of the bits other than `0x1` (SINGLETHREADED) and `0x8` (PREVENT_INTERNAL_THREADING_OPTIMIZATIONS) are not verified here (open question 1). The SDK version `0x20` is `D3D10_1_SDK_VERSION`.

### CheckForBadDx10Drivers(IDXGIAdapter *adapter, D3D10_FEATURE_LEVEL1 *level) `0x7FF4E10304C`
1. `adapter->GetDesc(&desc)` (vtbl +0x40; line 426 on failure).
2. `adapter->CheckInterfaceSupport(IID_A, &umdVersion)` for the 10.1 driver interface (IID `9b7e4c8f-342c-4106-a19f-4f2704f689f0`). If it succeeds: `level = 10.1` (0xA100), unless the vendor is NVIDIA (`VendorId == 0x10DE`) and the UMD version is `<= 0x0007000F000B18E1` (see below).
3. Otherwise `CheckInterfaceSupport(IID_B, ...)` for the 10.0 driver interface (IID `9b7e4c0f-342c-4106-a19f-4f2704f689f0`): if it succeeds, `level = 10.0` (0xA000) unless the same NVIDIA rule applies. If it fails with `DXGI_ERROR_UNSUPPORTED` (`0x887A0004`) the adapter has no 10 driver: `level = 9.3` (0x9300).
4. Any other failure: `DoStackCapture(hr, 495)`.

The NVIDIA rule (vendor `0x10DE` = 4318): a UMD version above `0x0007000F000B18E1` is accepted at the probed level; at or below it the level is lowered to 9.3 (the rule that blacklists old NVIDIA drivers). The exact branch structure around these checks is summarised; read `0x7FF4E10304C` when porting (open question 2).

### GetD3DDeviceForAdapter(CDXGIAdapterLimited *a, ID3D10Device1 **out) `0x7FF4E103FC0`
If the adapter is already in the table, use its entry; otherwise `CreateAdapterDevicePair`. `*out = m_devices[index]` (AddRef'd). Failure `DoStackCapture(hr, 117)`.

### DestroyResources() `0x7FF4E11961C`
Releases every device and every adapter interface, then sets the three counts to 0. (The adapter descriptor entries are kept as memory but the count is zeroed.)

### RemoveDeviceFromTable(ID3D10Device *dev) `0x7FF4E11B418`
Finds the entry whose device is `dev`; releases its device and adapter interface; shifts the later entries of all three arrays down by one and decrements the counts. (Error 0x17D = 381 if the index is out of range.)

### SynchronizeValidAdapters(CDXGIEnumeration *e) `0x7FF4E11B9A4`
If `e` is null: `DestroyResources()`. Otherwise, for each entry of the table (in order), compare its adapter LUID with the enumeration's adapters (`e+0x20` array of `CDXGIAdapterLimited*`, count at `e+0x38`, LUID at adapter `+0x148`). An entry with no matching adapter is removed with `RemoveDeviceFromTable`. Entries that match are kept.

## Constants
- Feature levels (D3D10_FEATURE_LEVEL1): `0xA100` 10.1 (41216), `0xA000` 10.0 (40960), `0x9300` 9.3 (37632), `0x9200` 9.2 (37376), `0x9100` 9.1 (37120).
- Creation flags `0x99`; SDK version `0x20`.
- HRESULTs: `0x80004002` E_NOINTERFACE; `0x887A0004` DXGI_ERROR_UNSUPPORTED; `0x8898008D` device unusable; `0x8007000E` E_OUTOFMEMORY (the append growth guard `-2147024362` is `0x80070016`, line 176).
- Vendor `0x10DE` (NVIDIA); threshold UMD version `0x0007000F000B18E1`; driver version field of the adapter `0x150` vs `1105` (WDDM 1.1 boundary).
- `CCommonRegistryData::m_fForce10Level9`, `m_fForce10OnWDDM1_0`: registry overrides read from the common registry data (not in this class).
- DoStackCapture lines: 80, 84, 117, 154, 156, 158, 161, 176, 187, 251, 372, 381, 388, 426, 495, and 0x17D (381 in RemoveDeviceFromTable).

## Relationships
- Created and used by `CD3DDeviceManager` (`GetD3DDeviceForAdapter`, `RemoveDeviceFromTable`, `SynchronizeValidAdapters`) and by `CD3DDeviceLevel1::MarkUnusable` (`RemoveDeviceFromTable`).
- Uses `CDirect3DCaps::Initialize`, `CDXGIAdapterLimited` (LUID at +0x148, `IDXGIAdapter` at +0x18, descriptor at +0x20), `CDXGIEnumeration`, `CCommonRegistryData`, `CD3DRegistryDatabase` (adapter error counts).
- Devices returned here are wrapped by `CD3DDeviceLevel1::Create` (`CD3DDeviceLevel1.md`).

## Open questions
1. The bits of the creation flags `0x99` other than SINGLETHREADED and PREVENT_INTERNAL_THREADING_OPTIMIZATIONS; check the constants in the D3D10 SDK header used by the build (`d3d10_1.h`).
2. The control flow inside `CheckForBadDx10Drivers` (the NVIDIA rule and the 9.3 fallback) was read in outline only; verify the exact conditions on the asm before porting.
3. The offset of the adapter's driver version field used by `CreateD3DDevice` (`a+0x150`, int index 84) is not identified; check `CDXGIAdapterLimited`.

## Re-implementation (layer 7a)
`src/CD3DDeviceTable.h/.cpp` · tests: Device_HardwareManager.

The field comments and `static_assert`s in `src/CD3DDeviceTable.h` are verified against the binary (the differential tests run the original's functions on our objects); where the sections above disagree with them, the code is right.

- `g_deviceTable` (0x70 bytes). `CComposition::CleanupOnShutdown` and `MilCompositionEngine_DeinitializePartitionManager` call `DestroyResources` (the layer-6 stub is gone).
