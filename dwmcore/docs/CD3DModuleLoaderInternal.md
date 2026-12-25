# CD3DModuleLoaderInternal

**Base:** none · **Implements:** none · **Size:** the singleton state lives in globals: critical section at `stru_7FF4E189240` (40 bytes), `hLibModule` (global), `byte_7FF4E189268` (critical section initialised), `dword_7FF4E189270` (load result HRESULT)
**Source:** `export/classes/CD3DModuleLoaderInternal.c` (6 functions, 110 lines)

## Purpose
`CD3DModuleLoaderInternal` owns the **`d3d10_1.dll` module** and the DXGI enumeration factory. It is a process-wide singleton (`stru_7FF4E189240`), used only through `CD3DModuleLoader` (`CD3DModuleLoader.md`). It:
- loads `d3d10_1.dll` on first use (`LoadD3DModule`), records the HRESULT of the load in `dword_7FF4E189270`, and writes a debug warning if the load fails;
- creates the `CDXGIEnumeration` (`CDXGIEnumeration::Create`) under a critical section, loading the module first when needed;
- unloads the module at shutdown.

Lifetime: process lifetime (the object is a static). Threading: the critical section `stru_7FF4E189240` serialises load and create.

## Global state
| Address | Type | Name | Notes |
|---|---|---|---|
| `0x7FF4E189240` | `CRITICAL_SECTION` | the singleton / lock | `CCriticalSection::Init` in `Init`; `EnterCriticalSection`/`LeaveCriticalSection` in `CreateD3DObjects` |
| `0x7FF4E189268` | `BYTE` | m_csInitialised | set by the constructor to 0; cleared when the destructor deletes the critical section |
| `0x7FF4E189270` | `DWORD` (HRESULT) | m_loadResult | constructor sets `0x88982F0C` ("not loaded"); `LoadD3DModule` stores the result (0, or the Win32 error mapped to HRESULT, or `0x80070000 | error` / `0x88980003`) |
| `hLibModule` | `HMODULE` | m_hModule | `LoadLibraryW("d3d10_1.dll")` result; 0 when unloaded |

## Methods

### CD3DModuleLoaderInternal() `0x7FF4E10B38C`
Sets `hLibModule = 0`, `byte 0x7FF4E189268 = 0`, `dword 0x7FF4E189270 = 0x88982F0C`.

### ~CD3DModuleLoaderInternal() `0x7FF4E15497C`
`CleanupD3DReferences`; if the critical section was initialised, `DeleteCriticalSection` and clear the flag.

### Init() `0x7FF4E1072C0`
`CCriticalSection::Init(&stru_7FF4E189240)` (returns its HRESULT).

### LoadD3DModule() `0x7FF4E10608C`
`hLibModule = LoadLibraryW(L"d3d10_1.dll")`. On failure: the HRESULT is `0x80070000 | GetLastError` (or the raw error when that is not positive; `E_FAIL`-like `0x88980003` if the result would be success), `DoStackCapture(hr, 230)`, `OutputDebugStringW(L"WARNING: DWMCore: Direct3D 10.1 is not installed or load failed.")`. Store the HRESULT in `dword_7FF4E189270`; on failure free the module if it was returned.

### CreateD3DObjects(CDXGIEnumeration **out) `0x7FF4E0FF968`
Enter the critical section. If `dword_7FF4E189270 == 0x88982F0C` (not loaded yet), call `LoadD3DModule()` (failure: `DoStackCapture(hr, 307)` and leave). If the stored load result is negative (`dword_7FF4E189270 < 0`): `DoStackCapture(result, 311)`, leave, fail. Otherwise leave the critical section, then `CDXGIEnumeration::Create(&enum)` (failure: `DoStackCapture(hr, 317)`), and return the enumeration in `*out`.

### CleanupD3DReferences() `0x7FF4E1549C0`
If the load result is non-negative: `FreeLibrary(hLibModule)`, `hLibModule = 0`, and the load result is reset to `0x88982F0C`.

## Constants
- `L"d3d10_1.dll"` (the Direct3D 10.1 runtime; the binary links `d3d10_1` and `dxgi`).
- `0x88982F0C` "not loaded" sentinel; `0x88980003` generic failure used when a Win32 error would map to success.
- DoStackCapture lines 230, 307, 311, 317 (the create-path lines are approximate; see the code).

## Relationships
- `CD3DModuleLoader` (facade), `CDXGIEnumeration` (created here), `CCriticalSection` (`CCriticalSection.md`).
- The device layer (`CD3DDeviceLevel1::Create`) depends on the loaded `d3d10_1.dll` (its functions are called through the `ID3D10Device1` interface, not imported directly).

## Open questions
1. The exact line for the create-path errors (`CreateD3DObjects` tail) was not re-verified; check against `CD3DModuleLoaderInternal::CreateD3DObjects` in the export.
2. Whether `d3d10_1.dll` is also reached through `CreateD3D10DeviceN` (no import of it appears in `imports.txt`; the device is created by `CD3DDeviceTable`).

## Re-implementation (layer 7a)
`src/CD3DModuleLoaderInternal.h/.cpp` · tests: Device_HardwareManager.

The field comments and `static_assert`s in `src/CD3DModuleLoaderInternal.h` are verified against the binary (the differential tests run the original's functions on our objects); where the sections above disagree with them, the code is right.

- `g_D3DModuleLoader`: the lock at +0, the load result at +0x30 (`WINCODEC_ERR_NOTINITIALIZED` until loaded).
