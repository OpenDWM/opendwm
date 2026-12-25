# CD3DDeviceManager

**Base:** none (process singleton `g_D3DDeviceManager` at `0x7FF4E189400`) · **Implements:** `IMILPoolManager` callbacks `UnusedNotification` / `UnusableNotification` (vptr at +0x00) · **Size:** not stated (fields listed below, up to +0x68)
**Source:** `export/classes/CD3DDeviceManager.c` (19 functions, 578 lines)

## Purpose
`CD3DDeviceManager` is the **process-wide owner of the Direct3D devices**. Clients ask it for a device for a window (`GetD3DDeviceCreationParams`). It finds an existing `CD3DDeviceLevel1` that matches the creation parameters (window/flags and adapter LUID) or creates a new one through `CD3DDeviceTable` (`CreateNewDevice`), and keeps the list of devices it has handed out (a `DynArray<0>` of 40-byte records). It also:
- enumerates adapters through a `CDXGIEnumeration`, which it re-initialises on demand (`InitializeD3DReferences`), and refreshes when the adapter population changes (`HandleDXGIEnumerationChange`);
- receives the pool notifications for devices that are unused or unusable (`UnusedNotification`, `UnusableNotification`);
- counts its callers (`IncCallers`/`DecCallers`, through `Get`/`Release`) so it can drop the enumeration and the registry data when nobody uses it.

Lifetime: the singleton is created by `Create`/`Init` at module start and destroyed at shutdown (`Delete`, destructor). Threading: a process-wide critical section (`CriticalSection` global, at object +0x08) protects everything; `GetD3DDeviceCreationParams` holds it for its whole call.

## Field layout
The object is the global `g_D3DDeviceManager` at `0x7FF4E189400`. Offsets from the object base (add 0x7FF4E189400 for the global address; the code names the globals by these addresses):

| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | vptr | | `CD3DDeviceManager::vftable` (set by the constructor) |
| +0x08 | `CRITICAL_SECTION` (40 bytes) | m_cs | global `CriticalSection`; initialised by `Init` (`CCriticalSection::Init`), deleted by the destructor |
| +0x30 | `BYTE` | m_csInitialised | `byte_7FF4E189430` |
| +0x38 | `DWORD` | m_callers | `dword_7FF4E189438`: number of outstanding `Get` calls (`IncCallers` / `DecCallers`) |
| +0x3C | `BYTE` | m_enumInitialised | `byte_7FF4E18943C`: set when `InitializeD3DReferences` succeeds |
| +0x40 | `CDXGIEnumeration*` | m_pEnumeration | `qword_7FF4E189440`; AddRef'd by `InitializeD3DReferences` |
| +0x48 | `DynArray<0>` (40-byte records) | m_devices | data pointer at +0x48, capacity at +0x5C, total count at +0x60 (`this[24]`), see record layout |
| +0x68 | `DWORD` | m_activeCount | `dword_7FF4E189468` (`this[26]` in the code): number of entries whose devices may be asked to become unusable on an enumeration change |

**Device record** (40 bytes, `DynArray<0>` element):

| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | `CD3DDeviceLevel1*` | device | AddRef'd by the manager |
| +0x08 | `DWORD` | flags | creation parameters (`D3DDeviceCreationParameters.flags`) |
| +0x0C | `DWORD` | hwnd-class | creation parameter 1 (compared in `FindDeviceMatch`) |
| +0x10 | `DWORD` | adapter-class | creation parameter 2 (compared in `FindDeviceMatch`) |
| +0x14 | `_GUID` / `LUID` (16 bytes) | key | the 16-byte key compared against the request GUID in `FindDeviceMatch` |

**Creation parameters** (`D3DDeviceCreationParameters`, 16 bytes built by `ComposeCreateParameters`): `flags` (DWORD, the `TMILFlagsEnum<MilRTInitialization>` value; bit 0x10 = "no window"), then the 8-byte adapter LUID. (The record stores the parameters at +0x08..+0x18.)

## Methods

### Get() `0x7FF4E0FB6D8`
`IncCallers()`; returns the singleton.

### IncCallers() `0x7FF4E0FB6FC`, Release() `0x7FF4E0FB72C`, DecCallers() `0x7FF4E0FB73C`
`IncCallers`: lock, `++callers`, unlock. `Release` calls `DecCallers`. `DecCallers`: lock, `callers--`; when it reaches 0 and the enumeration is initialised: `CD3DRegistryDatabase::Cleanup()`, release the enumeration (vtbl +0x08), clear it, and clear `m_enumInitialised`. Unlock.

### GetD3DDeviceCreationParams(const GUID &key, HWND hwnd, uint flags, LUID adapter, CD3DDeviceLevel1 **out) `0x7FF4E0FC3B0`
1. `*out = 0`; lock.
2. If the enumeration is not initialised: `InitializeD3DReferences(qword_7FF4E189098)` (the default enumeration global); error 548.
3. Unless `flags & 0x10` (no adapter check): `CD3DRegistryDatabase::IsAdapterEnabled(adapter, &enabled)` (error 571); if the adapter is disabled, `0x8898008D` (line 578).
4. `ComposeCreateParameters(hwnd, flags, adapter) → params` (error 588). If `!(flags & 0x10)` or `hwnd` is set, `IsWindow(hwnd)` must be true (else `0x80070578`, line 0x34D).
5. `GetAvailableDevice(key, params, out)` (`FindDeviceMatch` over all records). If not found: `CreateNewDevice(key, params, out)` (error 604).
6. Unlock.

### ComposeCreateParameters(HWND hwnd, uint flags, LUID adapter, D3DDeviceCreationParameters *p) `0x7FF4E0FD310`
Checks the window handle unless the no-window flag is set (`IsWindow`); stores `flags` and the LUID into `p`.

### GetAvailableDevice(key, params, out) `0x7FF4E0FD398`
`FindDeviceMatch(this, key, params, 0, m_activeCount, out)`.

### FindDeviceMatch(key, params, _, _, count, CD3DDeviceLevel1 **out) `0x7FF4E0FD3BC`
Linear search over the first `count` records: a record matches when its `flags` and both creation-parameter DWORDs equal the request, and its 16-byte key equals `key`. A match returns the device (`*out = record.device`, AddRef'd, and `ComposeCreateParameters`-level bookkeeping through the device's vtbl) and 0. No match: returns 0 with `*out` unset (the caller creates a device). (`E_FAIL`-class default `0x80004005` is the initial value when `count == 0`.)

### InitializeD3DReferences(CDXGIEnumeration *e) `0x7FF4E1027E8`
If `e` is not already the enumeration: `CD3DRegistryDatabase::InitializeFromRegistry(e)` (error 0x140 = 320 on failure); then `m_pEnumeration = e` (AddRef), `m_enumInitialised = 1`.

### CreateNewDevice(key, params, CD3DDeviceLevel1 **out) `0x7FF4E1033C0`
1. `GetAdapterNoRefFromLuid(m_pEnumeration, params.luid, &adapter)` (error 0x383 = 899).
2. `CD3DDeviceTable::GetD3DDeviceForAdapter(table, adapter, &d3dDevice)` (error 0x38B). `DXGI_ERROR_DEVICE_REMOVED` (`0x887A0005`) and `DXGI_ERROR_DEVICE_RESET`-class `0x887A0007`… are mapped to `0x8898008D` (line 0x3A5).
3. `GetAdapterNoRefFromLuid` again (error 0x3B9); `CD3DDeviceLevel1::Create(key, d3dDevice, m_pEnumeration, adapter, this, &dev)` (error 964 on failure).
4. Append a record to `m_devices` (`DynArray<0>::Grow` with element 40, line 971 on failure), set the record's device (AddRef'd), flags and key from `params`, and `m_activeCount++` (the new entry is the last valid record; the grow shifts the spare record).
5. `*out = dev`; release the local references.

### Create() `0x7FF4E107484`, Init() `0x7FF4E1074B0`
`Create` = `Init` and logs an error (`DoStackCapture(hr, 65)`). `Init` checks the two initialised flags (`0x80000...` "already initialised" codes at lines 213 and 218) and initialises the critical section (`CCriticalSection::Init`, line 221).

### CD3DDeviceManager() `0x7FF4E10B3F0`
Sets the vptr (the constructor writes the globals), constructs the `DynArray<0>` at +0x48, zeroes `m_callers`, `m_pEnumeration`, `m_activeCount` and the two flags.

### UnusedNotification(CMILPoolResource *r) `0x7FF4E1176D8`
If the manager is initialised: lock; find `r` in the record list (`first m_activeCount` records). If `r`'s refcount is 0 (`CMILPoolResource::GetRefCount`): release `r` (vtbl +0x10, the deleting destructor), move the last valid record into the freed slot (`memcpy` 40 bytes), decrement `m_activeCount` and the total, shrink the array to size when it becomes empty (`ShrinkToSize`), `DecCallers()`. Unlock.

### UnusableNotification(CMILPoolResource *r) `0x7FF4E11B208`
Marks `r`'s device unusable in the record list (`MarkUnusable`, see `CD3DDeviceLevel1::MarkUnusable`), under the lock.

### NotifyDXGIEnumerationChange() `0x7FF4E11B8F0`
Thunk: calls `HandleDXGIEnumerationChange`.

### OpenDWM: TrimMemory()
Under the lock, `CD3DDeviceLevel1::TrimMemory` of every usable device; true when one returned true.

### HandleDXGIEnumerationChange() `0x7FF4E11B900`
Lock. While `m_activeCount != 0`: decrement it and `MarkUnusable(record[m_activeCount].device, 1)` (the devices of the enumeration that changed are marked unusable so they are recreated). If the enumeration is initialised and non-null: `CD3DRegistryDatabase::Cleanup()` and release the enumeration (so it is re-read). Unlock.

### Delete() `0x7FF4E155410`
If the enumeration is initialised: release it (vtbl +0x08), clear it, clear the flag.

### ~CD3DDeviceManager() `0x7FF4E15544C`
Sets the vptr; releases the enumeration (if any); deletes the critical section when initialised; destroys the device-record array.

## Constants
- `0x8898008D` device unusable (the mapping for enumeration and create failures).
- `0x887A0005` DXGI_ERROR_DEVICE_REMOVED; `0x887A0007` (DXGI reset class, mapped as above; name not confirmed); `0x80070578` ERROR_INVALID_WINDOW_HANDLE.
- Creation-flag bit `0x10` = "no window" (adapter check skipped when set with no HWND).
- DoStackCapture lines: 65, 213, 218, 221, 320 (0x140), 548, 571, 578, 588, 604, 899 (0x383), 0x38B, 0x3A5, 0x3B9, 964, 971, 0x34D.

## Relationships
- Uses `CDXGIEnumeration` (`GetAdapterNoRefFromLuid`), `CD3DDeviceTable` (`GetD3DDeviceForAdapter`), `CD3DDeviceLevel1` (`Create`, `MarkUnusable`), `CD3DRegistryDatabase` (`InitializeFromRegistry`, `IsAdapterEnabled`, `Cleanup`), `CCriticalSection`, `CMILPoolResource` (`GetRefCount`).
- Called from the composition engine and the render-target code (group 5) to obtain the device for a window (`GetD3DDeviceCreationParams`), and from the DXGI change notification path (`NotifyDXGIEnumerationChange`).

## Open questions
1. The exact layout of the 40-byte device record beyond +0x14 (the 16-byte key and the flags) is inferred from `FindDeviceMatch` and `CreateNewDevice`; confirm the `D3DDeviceCreationParameters` size (16 bytes assumed).
2. `m_activeCount` (+0x68) is the count of valid records, not a "pending" count: `HandleDXGIEnumerationChange` marks the records from the top down; check whether records beyond the count can still hold live devices.
3. The DXGI reset-class status mapping (`0x887A0007`) in `CreateNewDevice` is not named; confirm the constant.

## Re-implementation (layer 7a)
`src/CD3DDeviceManager.h/.cpp` · tests: Device_HardwareManager (one device per (adapter, key), a bad HWND, `NotifyDXGIEnumerationChange`).

The field comments and `static_assert`s in `src/CD3DDeviceManager.h` are verified against the binary (the differential tests run the original's functions on our objects); where the sections above disagree with them, the code is right.

- `g_D3DDeviceManager`; the device records are 40 bytes (layout asserted in `CD3DDeviceManagerLayout`). The host tests' `main` calls `CD3DModuleLoader::Startup` and `CD3DDeviceManager::Create` after the heap, because `CMILFactory`'s constructor uses the manager.
