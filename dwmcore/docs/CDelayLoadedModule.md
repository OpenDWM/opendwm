# CDelayLoadedModule<T>

**Base:** none (template) · **Instantiations:** `CDelayLoadedModule<DWMAPI::CDWMAPIModuleInfo>` (1 function here: `Load`) ·
**Source:** `export/classes/CDelayLoadedModule.c` (1 function, 32 lines)

## Purpose
Generic delay-load helper: `Load()` decides once (cached in a static `HRESULT`) whether a module can be used, checks the
OS version through `T::CheckOS`, and loads the DLL with `LoadLibraryW(T::name)`. The result is kept in a static
`HRESULT` (`DWMAPI::m_Module`) so later callers see the first outcome.

## Layout
`{HRESULT m_hrLoad (+0x00), HMODULE m_hModule (+0x08)}`: the static initializer `sub_7FF4E106D34` sets the state to
`0x88982F0C` and the handle to 0, and registers the destructor `sub_7FF4E174C8C` (`FreeLibrary` when loaded) with `atexit`.

## Methods

**0x7FF4E154190 `Load()`** (for `DWMAPI::CDWMAPIModuleInfo`):
1. If the cached state is not the "not loaded yet" sentinel `0x88982F0C`, return it.
2. `CheckOS()` (`MajorVersion >= 6`). If false, state `= 0x88982F0B` (unsupported).
3. Else `LoadLibraryW(L"DWMAPI.dll")`. Failure: `GetLastError` mapped to an HRESULT, traced (`DoStackCapture(hr, 0x57)`).
4. On success store the handle with `InterlockedCompareExchange64(&hModule, h, 0)`; if another thread stored one first, `FreeLibrary(h)`.
5. Store the state (`S_OK` or the error) in `m_Module` and return it.

## Constants
- Sentinels: `0x88982F0C` not loaded, `0x88982F0B` OS not supported.
- Library name: `DWMAPI.dll` (wide string).

## Relationships
Only `DWMAPI` (`DWMAPI.md`) instantiates it. Uses `OSInfo::MajorVersion` (`OSInfo.md`).
