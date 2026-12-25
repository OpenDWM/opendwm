# CD3DRegistryDatabase

**Base:** none (static class) · **Implements:** none · **Size:** not applicable (static state; the adapter table is a `DynArray<AdapterErrorCount, 0>`)
**Source:** `export/classes/CD3DRegistryDatabase.c` (8 functions, 170 lines)

## Purpose
`CD3DRegistryDatabase` is the **per-adapter error registry** of the Direct3D layer. For each adapter (identified by its LUID) it keeps an error counter. The device layer raises the counter on every unexpected adapter error (`HandleAdapterUnexpectedError`); when the counter reaches 5 the adapter is disabled (`DisableAdapter` sets it to 5, and `IsAdapterEnabled` reports `count < 5`). `CD3DDeviceTable` and `CD3DDeviceManager` consult it before choosing an adapter. The class also carries two switches read from the common registry data: `m_fSkipDriverCheck` (skips the bad-driver blacklist) and `m_fInitialized`.

The registry itself is read elsewhere: `CCommonRegistryData::InitializeFromRegistry` (group 8 / common) sets `m_fSkipDriverCheck`. The functions here do not call the registry API; despite the name, `InitializeFromRegistry` only builds the adapter table from the enumeration.

## Global state
| Address | Type | Name | Notes |
|---|---|---|---|
| `0x7FF4E189208` | `DynArray<AdapterErrorCount,0>` | m_rgAdapterErrorCounts | element `AdapterErrorCount` = 12 bytes: `{ LUID luid (8 bytes); DWORD errorCount }` |
| `0x7FF4E18921C` | `DWORD` | (array capacity) | `dword_7FF4E18921C` |
| `0x7FF4E189220` | `DWORD` | m_adapterCount | number of entries in use |
| `0x7FF4E1890B0` | `bool` | m_fInitialized | set by `InitializeFromRegistry` (`hr >= 0`) |
| `0x7FF4E18F9B0` | `bool` | m_fSkipDriverCheck | set elsewhere (common registry data); read by `ShouldSkipDriverCheck` |

## Methods

### InitializeFromRegistry(CDXGIEnumeration const *e) `0x7FF4E102840`
`hr = InitializeDriversFromRegistry(e)`; on failure `DoStackCapture(hr, 210)`. `m_fInitialized = (hr >= 0)`. Returns `hr`.

### InitializeDriversFromRegistry(CDXGIEnumeration const *e) `0x7FF4E10286C`
For each adapter `a` of the enumeration (the code reads the count as `DWORD[14]` (`e+0x38`) and the adapter array as `QWORD[4]` (`e+0x20`); each adapter's LUID is at `adapter+0x148` (328)): append `{LUID, 0}` to the table (`m_adapterCount` is advanced; grows through `DynArrayImpl<0>::AddMultipleAndSet` with element size 12 when the capacity is exceeded). Errors: `0x80070...` overflow (`-2147024362`, line 176) and append failure (line 187). Returns the first failure.

### ShouldSkipDriverCheck() `0x7FF4E104270`
Returns `m_fSkipDriverCheck`.

### Cleanup() `0x7FF4E11930C`
`m_adapterCount = 0`, `m_fInitialized = 0`. The entries are kept (the array is not freed here).

### IsAdapterEnabled(LUID luid, bool *enabled) `0x7FF4E156850`
`*enabled = 0`. `FindAdapter(luid, &index)`: on success `*enabled = (errorCount[index] < 5)`; on failure returns `E_INVALIDARG` (`0x80070057`, line 69).

### DisableAdapter(LUID luid) `0x7FF4E1568AC`
`FindAdapter`: on success `errorCount[index] = 5`; on failure `E_INVALIDARG` (line 106).

### HandleAdapterUnexpectedError(LUID luid) `0x7FF4E156900`
`FindAdapter`: on success `if (errorCount[index] < 5) errorCount[index]++`; on failure `E_INVALIDARG` (line 152).

### FindAdapter(LUID luid, uint *index) `0x7FF4E156958`
If `m_adapterCount == 0`: returns false. Else scans the table for an entry whose LUID equals `luid` (8-byte compare); on a match stores its index and returns true; otherwise false.

## Constants
- `5`: the error count at which an adapter is disabled.
- `0x80070057` (E_INVALIDARG) for a LUID that is not in the table.
- `0x80070... -2147024362` (`0x80070016`, ERROR_BAD_COMMAND-style overflow guard, name unverified) when the table index would overflow.
- DoStackCapture lines 69, 106, 152, 176, 187, 210, 242 (242 = failure inside the adapter loop of `InitializeDriversFromRegistry`).

## Relationships
- Used by `CD3DDeviceLevel1` (`HandleAdapterUnexpectedError`, `DisableAdapter` from `TestLevel1Device`), `CD3DDeviceTable` (`FindAdapter`, `IsAdapterEnabled`), `CD3DDeviceManager` (`InitializeFromRegistry`, `Cleanup`).
- Reads `CDXGIEnumeration` (the adapter list and its LUIDs, `CDXGIEnumeration.md`).
- The skip flag comes from the common registry data (`CCommonRegistryData.md`).

## Open questions
1. The enumeration field offsets (`+0x38` count and array at `+0x20`) and the adapter LUID offset `+328` are read from `CDXGIEnumeration` / `CDXGIAdapterLimited`; check those docs once written.
2. Who writes `m_fSkipDriverCheck` (`0x7FF4E18F9B0`): check `CCommonRegistryData.c` and `CTuningParameters.c`, which both use registry queries.
3. The threshold 5 is a constant; no registry override was found in this class.

## Re-implementation (layer 7a)
`src/CD3DRegistryDatabase.h/.cpp` · tests: Device_RegistryDatabase.

The field comments and `static_assert`s in `src/CD3DRegistryDatabase.h` are verified against the binary (the differential tests run the original's functions on our objects); where the sections above disagree with them, the code is right.

- Nothing reads the registry. `AdapterErrorCount` is 12 bytes (LUID, count); the fifth `HandleAdapterUnexpectedError` disables the adapter; unknown LUIDs give `E_INVALIDARG`.
