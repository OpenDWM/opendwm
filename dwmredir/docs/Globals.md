# Free functions and globals

Everything in `export/classes/_global.c` (133 functions) and the globals. Baseline from `tools/check_coverage.py`: 54 of the free functions are real code; the rest are import thunks, CRT and compiler code. Addresses are dwmredir's. Where a body is the same as a sister project's, this file says which, and the copy must still be checked against this binary.

## 1. Entry and heap

| Address | Function | Notes |
|---|---|---|
| `0x7FF71987254` | `_DllMainStartup` | The entry point. Attach: `avalonutil_proc_attached` + 1, process heap, `_DllMainCRTStartup`. Detach with a non-null `lpReserved` and `g_fAlwaysDetach` clear (process end): nothing, `TRUE`. Other detach: `FALSE` if not attached, otherwise the CRT, then the heap. Thread reasons: the CRT. Reasons above 3: `TRUE` |
| `0x7FF719873D4` | `DllMain` | Attach: `g_hInstance`, `DisableThreadLibraryCalls`, `McGenEventRegister`. Detach: `McGenEventUnregister`. Always `TRUE` |
| `0x7FF71987108` | `AvCreateProcessHeap` | `g_hProcessHeap`, and an 8-byte `WPF::ProcessHeapImpl` at `WPF::g_pProcessHeap` |
| `0x7FF71995D68` | `AvDestroyProcessHeap` | |
| `0x7FF71987468` | `_dynamic_initializer_for__g_windowManager__` | Constructor, then `atexit` |
| `0x7FF71981D80` | `FreeHeap(void *)` | Through `WPF::g_pProcessHeap` |

CRT and compiler, provided by `msvcrt.lib`: `_DllMainCRTStartup`, `__DllMainCRTStartup`, `_CRT_INIT`, `pre_c_init`, `__security_*`, `__report_gsfailure`, `__GSHandlerCheck*`, `atexit`, `_onexit_0`, `__dllonexit_0`, `_initterm_0`, `_lock_0`, `_unlock_0`, `_amsg_exit_0`, `_purecall_0`, `_ValidateImageBase`, `_FindPESection`, `_IsNonwritableInCurrentImage`, `__C_specific_handler_0`, `_XcptFilter_0`, `memcpy_0`, `memset_0`, `memmove_0`.

Delay load: `__delayLoadHelper2` (`0x7FF7198C5A4`), `__tailMerge_AVRT_dll`, `__imp_load_Av*`, and the thunks `AvRevertMmThreadCharacteristics_0`, `AvSetMmThreadCharacteristicsW_0`, `AvSetMmThreadPriority_0`. The failure hook is `KERNEL32!DelayLoadFailureHook`. `src/DelayLoad.cpp` is `../dwm`'s helper: the logic of this binary's is the same, and `__pfnDliNotifyHook2` is never set here either.

The trace of a whole attach and detach, the same on the original and a build (`DiffEntry_AttachThreadsDetach`): `GetProcessHeap`, `HeapAlloc` of 8, the five `/GS` cookie sources, the window and sprite tables, `InitializeCriticalSection`, the flush table, `DisableThreadLibraryCalls`, `EtwEventRegister`; then `EtwEventUnregister`, the flush table's enumeration, `DeleteCriticalSection`, the sprite and window tables' enumeration, `HeapFree`. So DllMain's detach runs **before** the manager's destructor, and ETW is gone by then.

## 2. Exports

| Ord | Address | Function |
|---|---|---|
| 1 | `0x7FF71986B0C` | `DwmInitializeTransport(const StartupInfo *, CompositionInfo *)` |
| 2 | `0x7FF719811A0` | `DwmRedirectionManagerDispatchMessage(IPortMessage *, const _REMOTE_PORT_VIEW *)` |
| 3 | `0x7FF71988F30` | `DwmRedirectionManagerEnableMMCSS(bool)` |
| 4 | `0x7FF7198C430` | `DwmRedirectionManagerFailMessage(IPortMessage *, long)` |
| 5 | `0x7FF71986D60` | `DwmRedirectionManagerInitialize(CompositionInfo *, IDwmRedirectionClient *, long (*)(const MIL_MESSAGE *), IDwmRedirectionManager **)` |
| 6 | `0x7FF71986FC0` | `DwmRedirectionManagerLockMemoryAllocations(bool)` |
| 7 | `0x7FF71988FB4` | `DwmRedirectionManagerPlayingVideo(bool)` |
| 8 | `0x7FF71986F10` | `DwmRedirectionManagerSetClientChannel(MIL_CHANNEL *)` |
| 9 | `0x7FF719869F8` | `DwmRedirectionManagerSetClientRenderTarget(MIL_CHANNEL *, UINT)` |
| 10 | `0x7FF71992970` | `DwmRedirectionManagerShouldRemainOnHibernate(bool *)` |
| 11 | `0x7FF7198C0F0` | `DwmRedirectionManagerShutdown()` |
| 12 | `0x7FF71981180` | `DwmRedirectionManagerWaitForMultipleObjects(DWORD, const HANDLE *, DWORD *)` |
| 13 | `0x7FF7198C4A0` | `DwmShutdownTransport(CompositionInfo *)` |
| 14 | `0x7FF71986C90` | `DwmVersionCheck(UINT)` |

`DwmRedirectionManagerFailMessage`: for a user sync message, an 8-byte reply with the HRESULT at `+0x2C`. For a kernel sync message only `0x80000006` gets an answer (20 bytes), the others nothing. Async messages are ignored. Line `0x42B`.

## 3. Message routers

| Address | Function |
|---|---|
| `0x7FF71981310` | `DwmProcessKernelOnlyAsyncMessage(_PORT_MESSAGE *)` |
| `0x7FF71983204` | `DwmProcessKernelOnlySyncRequest(IPortMessage *)` |
| `0x7FF7198482C` | `DwmProcessAsyncMessage(_PORT_MESSAGE *)` |
| `0x7FF71983114` | `DwmProcessSyncRequest(IPortMessage *, const _REMOTE_PORT_VIEW *)` |

`dwmredir.md` §4, `src/Exports.cpp`. Each starts with a once-initialised list of expected codes, read by `MilInstrumentationCheckHR`: `0x7FF7199C870`, `0x7FF7199C878` and `0x7FF7199C880` hold `E_NOTIMPL`, `0x80070018`; `0x7FF7199C890` adds `0x80070005`; `DispatchMessage`'s `0x7FF7199C888` holds `0x80070018`, `0x80070005`. The first entry of the routers' lists is in `.data`, the rest in code.

The two flush cases' checks, at 681 and 788, are unreachable, as `AsyncFlush` always returns `S_OK`. They stay, as lines of the original.

## 4. Instrumentation

`src/Instrumentation.cpp`, from `../dwm` less `MilUnexpectedError` and `BreakOnUnexpectedErrors`, which this binary does not have. The `MILERR_*` constants are by value in `src/Instrumentation.h`: `0x88980003` Win32 failure with no code, `0x88980097` MROW read lock. `MilInstrumentationCheckHR` `0x7FF71987CB0`, `IsOOM` `0x7FF71987C68`, `IsHRInList` `0x7FF71987D3C`, `MilInstrumentationHandleFailure` `0x7FF71995928`, `DoStackCapture` `0x7FF71995850` and `0x7FF71995914`, `EnsureStackCaptureRegisteredWithWER` `0x7FF719957DC`, `BreakForInstrumentation` `0x7FF71995DB4`, `MilInstrumentationBreak` `0x7FF71995E00`, `AssertW` `0x7FF71995B3C`, `CheckGUIHandleQuota` `0x7FF71995990`, `IsKernelDebuggerEnabled` `0x7FF71995A7C`, `IsKernelDebuggerPresent` `0x7FF71995ACC`.

`CheckGUIHandleQuota` has `uiFlags` 0 and both results built in, as every caller passes `(0, E_OUTOFMEMORY, 0x88980003)`: only the GDI entry of `g_GUIHandleQuota` is used, read from `GDIProcessHandleQuota` under `HKLM\Software\Microsoft\Windows NT\CurrentVersion\Windows`, default 10000, less an eighth. Hex-Rays prints the capture's fill as `memset(p, 224, 18)`: the asm writes 24 bytes of `0xE0`. A debugger's `IsDebuggerPresent` and `AssertW` paths are the same as `../dwm`'s, including the `int 3` when no kernel debugger answers.

Globals: `g_StackCaptureFrames` `0x7FF7199CC00`, `g_nCurrentStackCaptureIndex` `0x7FF7199CB90`, `g_GUIHandleQuota` `0x7FF7199CB98`, `g_fDisableInstrumentationBreaks` `0x7FF7199CBC0` (`HKLM\Software\Microsoft\Avalon.Graphics\DisableInstrumentationBreaking`), `g_fAlwaysDetach` `0x7FF7199F400`, `HotPatchBuffer` `0x7FF7199CA10`.

## 5. ETW

`McGenEventRegister` `0x7FF71987428`, `McGenEventUnregister` `0x7FF71992988`, `McGenControlCallbackV2` `0x7FF719929B8`. Writers: `Template_pt` `0x7FF719939C0`, `Template_pqqpqqp` `0x7FF71993A24`, `Template_xxx` `0x7FF71993ADC`, `Template_qqqqq` `0x7FF71993F08`, `Template_xn` `0x7FF71993F98`, `Template_qqqqqp` `0x7FF71993FF8`, `Template_pqq` `0x7FF7199452C`, `Template_qq` `0x7FF7199577C`. `src/Etw.cpp`. Each writer but `Template_qqqqqp` has its handle and descriptor built in; ours take both, as each call site passes them. `Template_xn` ignores its size argument and always sends 316 bytes. Provider and events: `dwmredir.md` §10. Globals: `Microsoft_Windows_Dwm_Redir_Provider` `0x7FF71997B80`, `Microsoft_Windows_Dwm_Redir_Provider_Context` `0x7FF7199C9B0`, `Microsoft_Windows_Dwm_RedirHandle` `0x7FF7199C9F0`, the nine descriptors from `0x7FF71997C90`, 16 bytes apart.

## 6. Regions and geometry

| Address | Function | Notes |
|---|---|---|
| `0x7FF71987DF0` | `HrgnToRgnData(HRGN, RGNDATA **)` | `GetRegionData` twice, into the process heap, with `SetLastError(0)` before each. `DoStackCapture` at 43, 51, 54. A failure with no last error is `0x88980003`. On failure `*ppData` is not touched |
| `0x7FF71985DCC` | `UpdateGeometryFromRegionData(MIL_CHANNEL *, const RGNDATA *, UINT)` | `src/DuceHelper.cpp`, with its layout in `DuceHelper.md`, as `CreateOrUpdateGeometryFromRegionData` is its only caller |
| `0x7FF71982228` | `IsNCRenderingEnabled(HWND)` | `GetWindowCompositionAttribute`, data behind a pointer |
| `0x7FF7198B080` | `HasAlphaChannel(DXGI_FORMAT)` | True for formats 2, 10, 11, 24, 28, 87 |
| `0x7FF71982118` | `DynArray<CMilWindowContext *,0>::InsertAt` | |

## 7. Registry

`RegGetDword` `0x7FF71995E64`, `RegGetHKLMDword` `0x7FF71995ED0`, `DwmRegGetDword` `0x7FF71995F78`, `DwmRegGetPreferenceDword` `0x7FF71995FC0` (hardcoded to `AlwaysHibernateThumbnails`, `HKCU` then `HKLM`, `Software\Microsoft\Windows\DWM`).

`src/Globals.cpp`. The names are built in throughout, so ours take them as parameters and the callers pass those values. `RegGetDword` stores the data whatever its type, and returns whether it is a `REG_DWORD`; `RegGetHKLMDword` opens with `KEY_READ`. `DwmRegGetDword` is `RegGetValueW` with `RRF_RT_REG_DWORD | RRF_ZEROONFAILURE`, so a failed read leaves 0, and it returns a Win32 error, not an HRESULT, in spite of its signature. `RegGetValueW` is imported from KERNEL32, the other three from the API set.

## 8. Import thunks

The private user32 and gdi32 entry points are declared in `src/Globals.h`: `GetWindowCompositionInfo`, `GetWindowCompositionAttribute`, `GetWindowRgnEx`, `IsWindowInDestroy`, `GhostWindowFromHungWindow`, and by ordinal `USER32!#1553` `DwmGetDxRgn(hwnd, flags, &hrgn)` (`DxCreateClip`, with a logical surface), `GDI32!#1007` `DwmHLSurfGetDirtyRgn` and `GDI32!#1001` `DwmHLsurfSetPresentFlags(hlsurf, flags)` (`ForceVistaBlt`, layer 8; win32k's `GreHLsurfSetPresentFlags`, two arguments from user mode).

Each `Mil*` wrapper in `_global.c` is the linker's jump through the import table, which ours gets the same way from `src/milcore.h`'s `extern "C"` declarations. So do `GetProcAddress_0`, `LoadLibraryExA_0`, `FreeLibrary_0`, `GetLastError_0`, `DelayLoadFailureHook_0`, `RtlVirtualUnwind_0` and `RtlLookupFunctionEntry_0`. Their names carry the prototype in the mangled form, which is the source for `src/milcore.h` where it differs from dwmcore's.

## 9. Globals of the manager

`g_windowManager` `0x7FF7199C0D0` is one object: `CMilWindowManager.md`. `g_dummyRedirectionClient` `0x7FF7199C9E0`, `g_desktopControlRedirectionClient` `0x7FF7199C9E8`, `g_hInstance` `0x7FF7199C0A8`, `g_hProcessHeap` `0x7FF7199C0B0`, `WPF::g_pProcessHeap` `0x7FF7199C0A0`, `__onexitbegin` `0x7FF7199C0C0`, `__onexitend` `0x7FF7199C0B8`.

Once-only expected-code lists: `dword_7FF7199C8xx`, guarded by bits in `dword_7FF7199C06C`..`088`. They are function statics.

## `IsNCRenderingEnabled`

`0x7FF71982228`. Attribute 1 of `GetWindowCompositionAttribute`, whose data is behind a pointer. A failure reads as false, as the value starts at 0. Called only by `CMilWindowContext::UpdateNcRenderingState`.
