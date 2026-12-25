# CDXGIAdapterLimited

**Base:** `CMILRefCountBase` · **Implements:** none · **Size:** at least 0x1A0 bytes (the output-record array at +0x178 is the last member read; the allocation site is `CDXGIAdapterLimited::Create`, size not confirmed)
**Source:** export/classes/CDXGIAdapterLimited.c (4 functions)

## Purpose
A "limited" wrapper around one `IDXGIAdapter`: it keeps the adapter's `DXGI_ADAPTER_DESC`, its LUID, the list of its outputs (`IDXGIOutput`), and for each output the `DXGI_OUTPUT_DESC` record (including the `HMONITOR`). It also asks the D3DKMT layer about the adapter (driver version and user-mode driver version) and whether the adapter's GDI display device is attached. It is the element type of `CDXGIEnumeration`'s adapter list and is read by `CDisplaySet::ArrangeDXAdapters` to bind displays to DXGI outputs.

## Field layout
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | vptr | | `CDXGIAdapterLimited::vftable` (`CMILRefCountBase` slots + scalar deleting destructor) |
| +0x08 | `LONG` | (refcount) | `CMILRefCountBase` |
| +0x10 | `UINT` | m_index | adapter index in the DXGI enumeration (ctor arg; the exact field is `(guess)`) |
| +0x18 | `IDXGIAdapter *` | m_pAdapter | AddRef'd in the ctor; released in the destructor |
| +0x20 | `DXGI_ADAPTER_DESC` (296 bytes) | m_desc | filled by `IDXGIAdapter::GetDesc` (vtable slot 8, +64). Description WCHAR[128] at +0x00, VendorId +0x100, DeviceId +0x104, SubSysId +0x108, Revision +0x10C, DedicatedVideoMemory +0x110 (SIZE_T), DedicatedSystemMemory +0x118, SharedSystemMemory +0x120, **AdapterLuid +0x128** (so the LUID is at this+0x148). |
| +0x150 | `DWORD` | m_attached | 0 when no matching GDI display device is attached to the desktop; set from the D3DKMT query when it is (`(guess)`) |
| +0x158 | `DynArrayImpl<0>` (0x20 bytes) | m_outputs | `IDXGIOutput *` array (data +0x158, inline +0x160, inline cap +0x168, capacity +0x16C, count +0x170) |
| +0x178 | `DynArrayImpl<0>` (0x20 bytes) | m_outputDescs | 96-byte output records (data +0x178, inline +0x180, inline cap +0x188, capacity +0x18C, count +0x190). `count` at +0x190 is the output count that `ArrangeDXAdapters` sums. |

Output record (96 bytes) = `DXGI_OUTPUT_DESC`: `DeviceName[32]` (+0x00), `DesktopCoordinates` RECT (+0x40), `AttachedToDesktop` BOOL (+0x50), `Rotation` (+0x54), `Monitor` HMONITOR (+0x58, read by `CDisplaySet::ArrangeDXAdapters` at `record+88`). The 96th byte is padding.

## Vtable
`CDXGIAdapterLimited::vftable` at the global of that name (0x7FF4E175888; slots: AddRef, Release (CMILRefCountBase), scalar deleting destructor at +0x10).

## Methods

### 0x7FF4E10294C `CDXGIAdapterLimited(UINT index, IDXGIAdapter *adapter)`
`CMILRefCountBase::CMILRefCountBase`; vptr; index into +0x10 `(guess)`; initialises both DynArrays empty (`DynArrayImpl<0>(this+0x158, NULL, 0)`, `DynArrayImpl<0>(this+0x178, NULL, 0)`); `m_attached = 0`; `m_pAdapter = adapter` with `AddRef`.

### 0x7FF4E102A54 `static Create(IDXGIAdapter *adapter, UINT index, CDXGIAdapterLimited **out)`
`new` (size not confirmed), constructor, `Initialize()`; on failure releases the object. Returns the HRESULT.

### 0x7FF4E102AE8 `Initialize(void)`
1. `adapter->GetDesc(&m_desc)` (vtable slot +64; failure line 119).
2. Enumerate outputs: `adapter->EnumOutputs(i, &output)` (vtable slot +56) for `i = 0, 1, ...`. Each output is appended to m_outputs (line 127 on failure; `DynArrayImpl::AddMultipleAndSet` overflow line 187), and a 96-byte record is appended to m_outputDescs (`AddMultiple(0x60)`, failure line 130). `output->GetDesc(&record)` (vtable +64; failure line 132) fills the record. The loop ends on `DXGI_ERROR_NOT_FOUND` (0x887A0002, mapped to success). Other errors -> line 142.
3. If at least one output was found: copy the first output's `DeviceName` into a local `DISPLAY_DEVICEW` and `EnumDisplayDevicesW(NULL, 0, &dd, 2)` (line 161 path for D3DKMT open failure). If the device is not attached (`StateFlags & 0x800000` clear) `m_attached = 0`. Otherwise `D3DKMTOpenAdapterFromGdiDisplayName(name)` and `D3DKMTQueryAdapterInfo` type 13 (`KMTQAITYPE_DRIVERVERSION`) and type 1 (UMD version), the same queries as `CDisplaySet::EnumerateDevices`; the adapter is then closed.
   PORT10: when the opened adapter is an indirect display adapter (`Platform::IsIndirectDisplayAdapter`, an IddCx
   driver's such as RdpIdd), the output is an indirect display's on the adapter that renders it: the LUID check is
   skipped and the driver version is this adapter's, read by its LUID (`Platform::GetAdapterDriverVersion`). Windows 7
   failed it with `MILERR_DISPLAYSTATEINVALID` (line 161; `../../docs/rdp-plan.md` §8.3). Never on Windows 7.

## Constants
| Value | Meaning |
|---|---|
| 296 (0x128) | `DXGI_ADAPTER_DESC` size |
| 96 (0x60) | output record size (`DXGI_OUTPUT_DESC`, 96 bytes) |
| 0x148 | adapter LUID offset in the object (`this+0x148`, = desc+0x128) |
| 0x190 | output count offset in the object |
| 0x887A0002 | `DXGI_ERROR_NOT_FOUND` |
| 0x800000 | `DISPLAY_DEVICE` state bit tested for attachment |

## Relationships
- Owned by `CDXGIEnumeration` (adapter array). Uses: `IDXGIAdapter`, `IDXGIOutput`, `EnumDisplayDevicesW`, D3DKMT (`D3DKMTOpenAdapterFromGdiDisplayName`, `D3DKMTQueryAdapterInfo`, `D3DKMTCloseAdapter`).
- Read by: `CDisplaySet::ArrangeDXAdapters` (outputs, monitor handles, LUID), `CDXGIEnumeration::GetAdapterNoRefFromLuid`, `CDisplay::ReadGraphicsAccelerationCaps`.

## Open questions
1. The `+0x10` index field and the `+0x150` flag names are `(guess)`; the ctor's register-passed arguments were not decoded fully.
2. In `Initialize`, the attached-device check reads `EnumDisplayDevicesW(NULL, 0, ...)` (first device) rather than the device whose name matches the output; this looks like a Hex-Rays argument loss. Verify the first argument in the asm (0x7FF4E102AE8).
3. Object size and the allocation call in `Create` (0x7FF4E102A54) were not confirmed.

## Re-implementation (layer 7a)
`src/CDXGIAdapterLimited.h/.cpp` · tests: Device_WarpInit (a WARP adapter: no outputs), Device_HardwareManager,
Device_AdapterWithoutOutputs.

The field comments and `static_assert`s in `src/CDXGIAdapterLimited.h` are verified against the binary (the differential tests run the original's functions on our objects); where the sections above disagree with them, the code is right.

- 0x198 bytes: the adapter description +0x20, the WDDM driver version +0x150 (`D3DKMTQueryAdapterInfo(KMTQAITYPE_DRIVERVERSION)`, 1105 = WDDM 1.1), outputs +0x158, output descriptions +0x178. The driver version is only read for an adapter with outputs: `EnumDisplayDevicesW(NULL, 0, &dd, 2)` on the device name of the first output (`dd` is only used as the output buffer; the NULL device argument enumerates adapter 0, kept as in the binary); without the Windows 7 WDDM state flag 0x800000 the version is 0, else `D3DKMTOpenAdapterFromGdiDisplayName` and the query. WARP (no outputs) keeps 0 on Windows 7.
- PORT10: from 10240 on, an adapter without outputs has its version read by its LUID (`platform/Adapters.h`,
  `D3DKMTOpenAdapterFromLuid` and the same query), as 10240 reads every adapter's
  (`CDXGIAdapterLimited::GetKMTDriverVersion` 0x18008E794). With 0, `CD3DDeviceTable::CreateD3DDevice` held its device at
  feature level 9.3, whose textures stop at 4096, and a WARP client's wider buffers on the Basic Render Driver did not
  open (`../../docs/dcomp-plan.md` §10, 2026-12-03).
