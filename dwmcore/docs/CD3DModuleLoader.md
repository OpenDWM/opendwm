# CD3DModuleLoader

**Base:** none (static facade) · **Implements:** none · **Size:** none (all state is in the singleton `stru_7FF4E189240`, see `CD3DModuleLoaderInternal.md`)
**Source:** `export/classes/CD3DModuleLoader.c` (5 functions, 26 lines)

## Purpose
`CD3DModuleLoader` is the public entry point, used by the rest of dwmcore, for starting and stopping the Direct3D 10.1 layer and for creating the DXGI enumeration. The real work is done by the singleton `CD3DModuleLoaderInternal` (the `stru_7FF4E189240` object). The facade maps the internal HRESULTs through `TranslateDXGIorD3DErrorInContext`, so callers see the same error codes as the device layer.

Also exposes two **uniqueness** queries used to decide whether the adapter population or the display configuration has changed: they call win32k entry points that return a counter which changes when adapters or displays are added or removed.

## Methods

### GetAdaptersUniqueness() `0x7FF4E0B1084`
Thunk to `DrvQueryAdapterPopulationUniqueness` (win32k, imported). Returns the population counter.

### GetDisplayUniqueness() `0x7FF4E0B1094`
Thunk to `GdiEntry13_0` (win32k GDI entry, returns the display uniqueness counter).

### CreateD3DObjects(CDXGIEnumeration **out) `0x7FF4E0FF930`
`hr = CD3DModuleLoaderInternal::CreateD3DObjects(singleton, out)`; then `TranslateDXGIorD3DErrorInContext(hr, 5, &hr)` (context 5); returns `hr`.

### Startup() `0x7FF4E1072B0`
Returns `CD3DModuleLoaderInternal::Init(singleton)`, which initialises the critical section.

### Shutdown() `0x7FF4E15496C`
Calls `CD3DModuleLoaderInternal::CleanupD3DReferences(singleton)`, which unloads `d3d10_1.dll` and resets the load status.

## Constants
- Singleton: `stru_7FF4E189240` (the critical section and loader state).
- Translation context 5 (for `TranslateDXGIorD3DErrorInContext`).

## Relationships
- `CD3DModuleLoaderInternal` (the singleton, `CD3DModuleLoaderInternal.md`).
- `CDXGIEnumeration` (created here, `CDXGIEnumeration.md`), `TranslateDXGIorD3DErrorInContext` (group 5/7 helper).
- Called from the DLL startup/shutdown path (group 8, `_DllMainStartup`).

## Open questions
1. Who calls `GetAdaptersUniqueness` and `GetDisplayUniqueness` (the device manager's change detection, `CD3DDeviceManager::NotifyDXGIEnumerationChange`, is the likely consumer; verify).

## Re-implementation (layer 7a)
`src/CD3DModuleLoader.h/.cpp` · tests: Device_HardwareManager.

The field comments and `static_assert`s in `src/CD3DModuleLoader.h` are verified against the binary (the differential tests run the original's functions on our objects); where the sections above disagree with them, the code is right.

- `GetAdaptersUniqueness` / `GetDisplayUniqueness` (through `DrvQueryAdapterPopulationUniqueness` / `GdiEntry13`, `src/PrivateImports.h`; faked in the host tests) are private, with `CD3DDeviceManager`, `CDisplayManager` and `CDisplaySet` as friends.
