# DWMAPI

**Base:** none (namespace of static functions) · **Source:** `export/classes/DWMAPI.c` (6 functions, 35 lines) ·
**Module:** `CDelayLoadedModule<DWMAPI::CDWMAPIModuleInfo>` (see `CDelayLoadedModule.md`)

## Purpose
Delay-loads `DWMAPI.dll` (the public DWM API) from inside dwmcore, so that dwmcore can call a few DWM entry points
without a static import. Only `DwmIsCompositionEnabled` has a wrapper with a stub fallback; `GetProcAddress` looks up
`DwmGetTransportAttributes` as the only named entry. The module is loaded by `DWMAPI::Load` through
`CDelayLoadedModule::Load`.

## Static state
- `DWMAPI::m_Module` (`HRESULT`, `0x7FF4E17xxxx`): module state. Initial value `0x88982F0C` ("not loaded yet"), after `Load`
  either `S_OK` (0) or `0x88982F0B` (OS too old, `CheckOS` false).
- `DWMAPI::m_PFNDwmIsCompositionEnabled`: function pointer, initially unset; first call resolves it.
- `hModule` (`0x7FF4E17xxxx`): the `HMODULE` of `DWMAPI.dll` (set with `InterlockedCompareExchange64`).

## Methods

**0x7FF4E1540D0 `Load()`**: `CDelayLoadedModule<DWMAPI::CDWMAPIModuleInfo>::Load(&m_Module)`.

**0x7FF4E1540E4 `GetProcAddress(const char *name)`**: `GetProcAddress(hModule, "DwmGetTransportAttributes")` (the argument is
ignored in the binary: the name is hard-coded).

**0x7FF4E154100 `CheckOS()`**: `OSInfo::MajorVersion >= 6` (Vista and later).

**0x7FF4E154114 `LOAD_DwmIsCompositionEnabled(int *out)`**: `Load()`; if that fails the pointer is the stub, otherwise
`GetProcAddress_0(hModule, "DwmIsCompositionEnabled")`; if NULL the stub is used. Stores the pointer in `m_PFNDwmIsCompositionEnabled`
and calls it. (The pseudocode passes `v3` uninitialised; the call is `pfn(this, out)`.)

**0x7FF4E154174 `DwmIsCompositionEnabled(int *out)`**: calls `m_PFNDwmIsCompositionEnabled`.

**0x7FF4E154184 `STUB_DwmIsCompositionEnabled(int *out)`**: `*out = 0`, returns 0 (`S_OK`): composition reported as disabled when
DWMAPI cannot be loaded.

## Constants
- `0x88982F0C` (not yet loaded), `0x88982F0B` (OS not supported), `0x88982F0C` also the initial value.

## Open questions
None: `LOAD_DwmIsCompositionEnabled(BOOL *out)` passes its own argument through (`rcx`) to the resolved function; the `this`
in the pseudocode is that pointer. `GetProcAddress` is specialized for its only caller's name (`DwmGetTransportAttributes`).
The module state is a `CDelayLoadedModule` object `{HRESULT m_hrLoad (+0), HMODULE (+8)}` at `0x7FF4E1891C0`.
