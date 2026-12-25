# Free functions and globals

The 153 functions of `export/classes/_global.c`, by topic. The cross-cutting contracts (channels, message layouts, error tables, ETW
ids) are in `dwmapi.md`; this file lists each function, its layer in `plan.md`, and what the code shows. **Lines** are the `line`
arguments of `MilInstrumentationCheckHR` / `DoStackCapture`, in hex. **List** is the HRESULT list a check passes (§2.2). Each export's
full entry (payload construction, every branch) is written by the layer that implements it, from the asm; the summaries here are from
the pseudocode.

`tools/check_coverage.py` counts what `/src` still lacks. Baseline at the end of layer 0: **198 functions, 54 skipped (CRT, compiler,
thunks: §1.1, §9), 144 to write.** After layer 3: 81 named in `/src`, 52 skipped, 65 to write. After layer 5: 119 named, 52
skipped, 27 to write (all of layers 6 and 7). After layer 7: **150 named, 48 skipped, 0 to write** (the static initializers and
`atexit` destructors of `CDwmHwndData::s_cs` and `s_dwmHwndDataMap` are named in `/src` now, so they count as written).

## 1. Startup and runtime

### 1.1 CRT and compiler (not written: `/src` gets them from the CRT, the compiler or the linker)

| Address | Function | Note |
|---|---|---|
| `0x7FF70F61A0C` | `_DllMainCRTStartup` | `__security_init_cookie` on attach, then `0x7FF70F61A4C` |
| `0x7FF70F61A4C` | `__DllMainCRTStartup` (`sub_`) | `_CRT_INIT` around `DllMain` |
| `0x7FF70F61B90` | `_CRT_INIT` | `_initterm` of `__xi`/`__xc`, the `atexit` list at detach |
| `0x7FF70F61D48` | `__onexitinit` (`sub_`) | `malloc(0x100)` |
| `0x7FF70F61F18`, `0x7FF70F61F38` | `atexit`, `_onexit` | through msvcrt's `__dllonexit` |
| `0x7FF70F61340`, `0x7FF70F61DA4`, `0x7FF70F6A46C` | `__security_check_cookie`, `__security_init_cookie`, `__report_gsfailure` | `BufferOverflowU.lib` |
| `0x7FF70F6A7D0`, `0x7FF70F6A83C` | `__GSHandlerCheckCommon`, `__GSHandlerCheck` | |
| `0x7FF70F6A5B0`, `0x7FF70F6A5F0`, `0x7FF70F6A63C` | `_ValidateImageBase`, `_FindPESection`, `_IsNonwritableInCurrentImage` | |
| `0x7FF70F62620`, `0x7FF70F69D5C`, `0x7FF70F63FCC` | deleting destructors of `CPortClientRefCounted`, `CPortClient`, `WPF::HeapBase` | free through `WPF::g_pProcessHeap` |
| `0x7FF70F69584` | `__delayLoadHelper2` | the original's own helper, `src/DelayLoad.cpp` (copied from `../dwm`, the same code; the `__pfnDliNotifyHook2` notification after a first load, with its `memset` of a `DelayLoadInfo`, is left out because the hook is never set). Calls `DelayLoadFailureHook` (kernel32) on failure |

**Static initializers and `atexit` destructors** (compiler-generated from the global definitions; `check_coverage.py` lists them in
`SKIP_EAS`). Their order is the CRT's `__xc` order, so the definition order in `/src` matters: `src/CApiPortClient.cpp` defines all
four, in this order (`CDwmCS` and `CGenericTableMap`'s constructor and destructor are the first and last pair):

| Address | Initializes | Destructor |
|---|---|---|
| `0x7FF70F61E60` | `InitializeCriticalSection(&CDwmHwndData::s_cs)` | `0x7FF70F64150` `DeleteCriticalSection` |
| `0x7FF70F61E88` | `g_PortClientWithData = CApiPortClient(0x13C)` | `0x7FF70F64164` `~CApiPortClient` |
| `0x7FF70F61EB0` | `g_PortClient = CApiPortClient(0)` | `0x7FF70F64178` `~CApiPortClient` |
| `0x7FF70F61ED8` | `RtlInitializeGenericTable(&CDwmHwndData::s_dwmHwndDataMap, Compare, Alloc, Free)` | `0x7FF70F64110`: deletes every element |

### 1.2 Entry point and `DllMain` (layer 1, `src/dllmain.cpp`)

| Address | Function | Behaviour |
|---|---|---|
| `0x7FF70F61130` | `_DllMainStartup` | The entry point (avalonutil). Attach: `++avalonutil_proc_attached`, `AvCreateProcessHeap` (failure: return FALSE), then the CRT. Detach: returns TRUE at once when `lpReserved` is set (process exit) and `g_fAlwaysDetach` (`0x7FF70F6E7B0`, never set) is clear; otherwise the CRT's detach, then `AvDestroyProcessHeap`. Reasons above 3 return TRUE |
| `0x7FF70F61B10` | `DllMain` | Attach: `g_hDwmApiInstance = hinst` (`0x7FF70F6E188`), `MilDisableInstrumentationBreaks()`, `DisableThreadLibraryCalls`, register `Microsoft-Windows-Dwm-Api` and `Microsoft-Windows-Shell-Core`. Detach: unregister both. Returns TRUE |

### 1.3 Heap (layer 2, done: `src/WPF.cpp`, `docs/WPF.md`)

| Address | Function | Behaviour |
|---|---|---|
| `0x7FF70F61CF0` | `AvCreateProcessHeap` | `g_hProcessHeap = GetProcessHeap()` (`0x7FF70F6E1A0`); `WPF::g_pProcessHeap` (`0x7FF70F6E198`) = an 8-byte `ProcessHeapImpl` (vtable only) from `HeapAlloc`. `E_OUTOFMEMORY` as a positive `0x8007000E` return |
| `0x7FF70F63FF8` | `AvDestroyProcessHeap` | Calls slot 0 (the deleting destructor, flag 0), `HeapFree`s the object, clears both globals |

`WPF::ProcessHeapImpl` (`docs/WPF.md` when written): `Alloc` (`0x7FF70F61318`, size 0 becomes 1), `Free` (`0x7FF70F612EC`, null-safe),
`AllocClear` (`0x7FF70F69800`), `Realloc` (`0x7FF70F69854`). Vtable slots `+0x08` Alloc, `+0x20` Free (the call sites).

## 2. Instrumentation (layer 2, done: `src/Instrumentation.cpp`)

### 2.1 Functions

| Address | Function | Behaviour |
|---|---|---|
| `0x7FF70F63164` | `MilInstrumentationCheckHR(flags, list, count, hr, line)` | As dwm's. A null list or count uses the default list (`0x7FF70F6E730`, §2.3). Flag `0x10` with an OOM code, or flag 2 with `hr` in the list, or `hr` outside the list: `MilInstrumentationHandleFailure`. Otherwise, under flag 4, `DoStackCapture(1, hr, line)` when `hr` is an OOM code (the lost value is `IsOOM`'s result, kept in `r9b`: asm `0x7FF70F6664C`). With flag 2 the list is used as given: a null list with a count is read through null (no caller passes flag 2) |
| `0x7FF70F63250` | `MilInstrumentationHandleFailure` | flag 4: `DoStackCapture(2, hr, line)`; flag `0x10` and OOM without a debugger: `ExitProcess(hr)`; flag 1: `MilInstrumentationBreak` |
| `0x7FF70F6329C` | `MilInstrumentationBreak` | `AssertW("Unexpected HRESULT in MilInstrumentation* caller", ..., debugbreak.cpp, 0xDE)` if `0x7FF70F632C0` allows, and (flag 8 clear, or a kernel debugger) |
| `0x7FF70F632C0` | (unnamed) `BreakForInstrumentation` (dwm.exe's name for the same code) | False if `g_fDisableInstrumentationBreaks` (`0x7FF70F6E040`); else true only if `RegGetHKLMDword(Avalon.Graphics, DisableInstrumentationBreaking)` finds a `REG_DWORD` 0 |
| `0x7FF70F61D38` | `MilDisableInstrumentationBreaks` | Sets the flag (from `DllMain`) |
| `0x7FF70F62370`, `0x7FF70F62380` | `DoStackCapture(hr, line)`, `DoStackCapture(skip, hr, line)` | Ring of 256 records in `g_StackCaptureFrames` (`0x7FF70F6E880`, 40 bytes each: hr, thread id, line, 3 frames), index `g_nCurrentStackCaptureIndex` (`0x7FF70F6E140`); frames filled with `0xE0` when the capture fails |
| `0x7FF70F62434` | `EnsureStackCaptureRegisteredWithWER` | Once: `WerRegisterMemoryBlock(frames, 10240)` and `(index, 4)` from kernel32 by `GetProcAddress` |
| `0x7FF70F62E10` | `IsHRInList` | |
| `0x7FF70F62E34` | `IsOOM` | List at `0x7FF70F6E758`, 9 entries, filled once |
| `0x7FF70F69DA0`, `0x7FF70F69DF0` | `IsKernelDebuggerEnabled`, `IsKernelDebuggerPresent` | `NtQuerySystemInformation(SystemKernelDebuggerInformation)`, cached |
| `0x7FF70F69E60` | `AssertW` | `DbgPrintEx(0x65, 0, ...)`, the `bgpt` prompt, `__debugbreak`; `TerminateThread`/`TerminateProcess` with `0xC0000001` |
| `0x7FF70F69714` | `CheckGUIHandleQuota(type, hrQuota, hrOther)` | `GetGuiResources(GR_GDIOBJECTS)` against 7/8 of `GDIProcessHandleQuota` (default 10000, cached in `g_GUIHandleQuota` `0x7FF70F711A0`): `E_OUTOFMEMORY` at the quota, else `hrOther`. All three arguments are built in (`GR_GDIOBJECTS`, `E_OUTOFMEMORY`, `0x88980003`): ours takes them from its caller. `RegOpenKeyExW(KEY_QUERY_VALUE)`; a `REG_DWORD` of 0 keeps the default |

Flags seen in this binary: 1 (the class lists, the colorization reader, and `DwmIsCompositionEnabled` with the default list), 4
(every API's local list), 5 (handles: `CSynchronizableHandle`, `CEventHandle`). Each API site is either `MilInstrumentationCheckHR` or
`DoStackCapture`, never both: the pseudocode's `if (&list)` (always true) picks the former. `/src` writes the former as
`CheckApiHR(list, hr, line)` (`src/ApiCommon.h`) and keeps the latter as it is, so that the capture records match.

### 2.2 HRESULT lists

| Address | Entries | Used by |
|---|---|---|
| `0x7FF70F6BB50` `CApiPortClient::MILINSTRUMENTATIONHRESULTLIST` | `0x80263001` | `CApiPortClient` |
| `0x7FF70F6BB30` `CPortClient::MILINSTRUMENTATIONHRESULTLIST` | `0xD000021F`, `0xD0000041`, `0xD0000022`, `0xD0000037`, `0xD0000034`, `0xD0000253`, `0xD0000225`, `0xD000009A` | `CPortClient` |
| `0x7FF70F6BEE0` | `0x80263001`, `0x8000FFFF` | `DwmGetTransportAttributes` |
| `0x7FF70F6BEE8` | `0x80263001` | `DwmpActivateLivePreview`, `DwmUnregisterThumbnail` |
| `0x7FF70F6BEF0` | `0x80263001`, `0x80070057` | blur behind, frame, thumbnails, iconic bitmaps |
| `0x7FF70F6B8C8` | `0x80263001`, `0x80070005`, `0x80070057` | colorization, global state, thumbnail type |
| `0x7FF70F6C150` | `0x80070002` | the colorization registry reader |
| `0x7FF70F711C0` (`.data`) | `0x80263001`, `0x80070005`, and `0x80070032` stored at the first call | `DwmpStartOrStopFlip3D` |

`src/ApiCommon.h` has the API lists as constant arrays (`c_rgApiListTransport`, `Port`, `Args`, `Access`, `Flip3D`). The Flip3D list's
third entry is constant there: its one user runs after the original's first-call store.

### 2.3 The default lists

`MilInstrumentationCheckHR`'s default list (`0x7FF70F6E730`) and `IsOOM`'s (`0x7FF70F6E758`) are separate 9-dword `.data` arrays with the same
content: entry 0 is static (`0x8007000E`), entries 1 to 8 are written at the first call (guard bits in `0x7FF70F6E16C` and `0x7FF70F6E168`):
`0x8007000E`, `0x80070008`, `0x800705AA`, `0x800705AF`, `0xD000009A`, `0xD000012D`, `0xD0000017`, `0xD0000044`. `E_OUTOFMEMORY` is in both
twice. `/src` can make them constant arrays: nothing else writes them.

## 3. ETW (layer 2, done: `src/Etw.cpp`; every descriptor compared with the binary by `Diff_EventDescriptors`)

| Address | Function | Note |
|---|---|---|
| `0x7FF70F61CC0` | `McGenEventRegister` | Registers once (handle non-zero means done) with `McGenControlCallbackV2` |
| `0x7FF70F641A8` | `McGenEventUnregister` | |
| `0x7FF70F611D8` | `McGenControlCallbackV2` | Writes the context: `+0x24` enabled, `+0x28` level, `+0x10` any-keyword, `+0x18` all-keyword |
| `0x7FF70F66DB8` | `TemplateEventDescriptor` | `EtwEventWrite(Dwm-Api handle, descriptor, 0, NULL)`; the handle is built in |
| `0x7FF70F647B8` | `Template_q` | One 4-byte field; the handle argument is honoured (Shell-Core uses it) |
| `0x7FF70F69540` | `Template_p` | One 8-byte field, Dwm-Api |
| `0x7FF70F694E0` | `Template_qp` | |
| `0x7FF70F67610` | `Template_qq` | Descriptor built in: `ApipEnableComposition_Stop` |
| `0x7FF70F66C40` | `Template_tpq` | `t` is a 4-byte BOOL |
| `0x7FF70F67E80` | `Template_qpq` | Descriptor built in: `ApipDxSetContentHostingInformation_Stop` |
| `0x7FF70F67EF4` | `Template_qpqqqq` | |
| `0x7FF70F67FA0` | `Template_qpxxqqxp` | Descriptor built in: `ApipDxGetWindowSharedSurface_Stop`; `x` fields are 8 bytes |

Providers, contexts and every descriptor: `dwmapi.md` §11. `/src` writes the enabled check once as a helper and keeps every call site.

## 4. Registry and strings (layer 2, done: `src/Registry.cpp`)

| Address | Function | Behaviour |
|---|---|---|
| `0x7FF70F62CCC` | `DwmRegGetDword(hkey, subkey, value, pdw)` | `RegGetValueW(hkey, L"Software\\Microsoft\\Windows\\DWM", L"CompositionPolicy", RRF_RT_REG_DWORD | RRF_ZEROONFAILURE, NULL type, cb 4)`: the name arguments are ignored (built in by LTCG), `hkey` is used |
| `0x7FF70F62C90` | `DwmRegGetPreferenceDword(value, pdw)` | HKCU, then HKLM on any error |
| `0x7FF70F6A130` | `DwmRegSetDword(hkey, subkey, value, dw)` | `RegCreateKeyExW(HKCU, ..., KEY_SET_VALUE)` + `RegSetValueExW(L"CompositionPolicy", REG_DWORD)`: again built in, `hkey` ignored |
| `0x7FF70F6A054` | `RegGetDword(hkey, value, pdw)` | `RegQueryValueExW(L"DisableInstrumentationBreaking")`; true only for `REG_DWORD` |
| `0x7FF70F6A0BC` | `RegGetHKLMDword(subkey, value, pdw)` | `RegOpenKeyExW(HKLM, L"Software\\Microsoft\\Avalon.Graphics", KEY_READ)` |
| `0x7FF70F64D40` | `StringCchPrintfW` | strsafe over msvcrt's `_vsnwprintf`; `STRSAFE_E_INSUFFICIENT_BUFFER` `0x8007007A` |
| `0x7FF70F64CBC` | `OpenComposedEvent(compositionId, access, &h)` | `OpenEventW(SYNCHRONIZE, FALSE, "DwmComposedEvent_%x")`; failure is `0x80263001`, `DoStackCapture` line `0x34`. `access` is built in. A formatting failure would return `S_OK` with `*h` untouched (it cannot happen: 25 characters at most in 26) |

The ADVAPI32 calls are delay-loaded (`__imp_load_*`, `__tailMerge_ADVAPI32_dll`, §9); `RegGetValueW` comes from KERNEL32.

## 5. Handles and per-window state

`CSynchronizableHandle`, `CEventHandle` and `CDwmHwndData` have their own files (written in layers 2 and 6). Free functions:

| Address | Function | Layer | Behaviour |
|---|---|---|---|
| `0x7FF70F633A0`, `0x7FF70F63658`, `0x7FF70F6360C` | `CGenericTableMap<unsigned __int64, CDwmHwndData>::CompareTableData`, `AllocTableData`, `FreeTableData` | 2 | Compare the first qword (the HWND); allocate and free through `WPF::g_pProcessHeap` |
| `0x7FF70F6A348` | `CreateDxBltEvent(hwnd, &h, &id)` | 7, done | For attempt 0, 1, ... below `0x7FFFFFFF`: `id = (attempt << 32) | (DWORD)hwnd`, `StringCchPrintfW(name, 31, L"%s%I64x", L"DwmDxBltEvent_", id)` (failure: line `0x8B`, returned), `CreateEventW(NULL, FALSE, FALSE, name)` (auto-reset, unsignalled; after Windows 7 with a descriptor that lets the DWM's account wait for it and signal it, as 10240's, failure: line `0x49`). `ERROR_ALREADY_EXISTS`: close, next attempt. A failure with `ERROR_INVALID_HANDLE`: next attempt. Any other failure: `hr = error | 0x10000000`; negative (an error code with bit 31 set): line `0xA2`, returned; otherwise **next attempt with that positive code as the result** until the next formatting resets it (`dwmapi.md` §12.9). On a new event: `*h`, `*id` written, the result returned (`S_OK` in practice). Outs are written only on that path (and, unreachably, when the attempts run out) |
| `0x7FF70F67670` | `UpdateDxBltEvent(hwnd, updateId, &h, &id)` | 7, done | Under `s_cs`: `InsertElement` (line `0x37`); the element's event created once (`CreateDxBltEvent` into `+0x20`/`+0x28`, line `0x3D`); then `+0x30 = updateId`, `*h`, `*id` from the element. A failure writes no out-parameter |

`CDwmHwndData` element (`0x38` bytes): `+0x00` HWND (key), `+0x08` `MARGINS` (from `DwmExtendFrameIntoClientArea`, read by `DwmDefWindowProc`),
`+0x18` `bool` fQueuedPresent (from `DwmSetPresentParameters`), `+0x20` the DX blt event, `+0x28` its id, `+0x30` the last update id.
`docs/CDwmHwndData.md` (layer 6, done).

## 6. SQM (`src/Sqm.cpp`: `WinSqmIsOptedIn_CachedInDwm` layer 2, `SQMAppDisablingComposition` layer 5, `SqmVistaBlt` layer 7; done)

| Address | Function | Behaviour |
|---|---|---|
| `0x7FF70F6A310` | `WinSqmIsOptedIn_CachedInDwm` | Cached in `0x7FF70F711E6`/`E7` |
| `0x7FF70F67410` | `SQMAppDisablingComposition(action)` | `GetModuleHandleW(NULL)` and `GetModuleFileNameW(NULL, 260)` (either failing: nothing), the part after the last `\`, copied into 64 characters by an inlined `StringCchCopyW` (a longer name: `DoStackCapture(0x8007007A, 0xE5)`, nothing sent). Then data point 3336 (action 0) or 3337 (action 2), other actions nothing: three `SQM_STREAM_ENTRY` of type 2, the name and two buffers that are always empty, each empty one sent as `"(null)"` |
| `0x7FF70F67740` | `SqmVistaBlt(reason)` | Under `CDwmHwndData::s_cs`, once per reason per process (`0x7FF70F711D8[reason]`, set **whether or not anything was sent**). `GetModuleFileNameW(NULL, 260)`; failing: nothing. The name is the part after the last `\`, or **empty when `GetLastError()` is `ERROR_INSUFFICIENT_BUFFER`** (read even after a success, so a stale 122 empties it too); copied into 64 characters by an inlined `StringCchCopyW`: 64 characters or more are truncated to 63, `DoStackCapture(0x8007007A, 0x7F)`, and **sent anyway** (unlike `SQMAppDisablingComposition`, which gives up). Data point 12878 (`0x324E`): `{2, name or "(null)"}`, `{2, "(null)"}`, `{1, reason}` |

`VistaBltReason` (from `DwmpDxGetWindowSharedSurface`, computed from the state when it asks the DWM): 0 flag 8 without `0x10`; 1 no `0x10`
(and no 8); 2 both; 3 a format the DWM cannot share (2, 10, 11 or 24, signed); 4 `DwmGetDxSharedSurface` failed; 5 the surface is marked
not shareable (its flag 1); 6 a different adapter; 7 none of these, which is the queued-present case (the local path was skipped). Names
in `src/Sqm.h` (guess).

## 7. Composition state, attributes and local exports (layer 4, done: `src/LocalApi.cpp`, `src/Assessor.cpp`)

| # | Address | Function | Lines | Summary |
|---|---|---|---|---|
| 144 | `0x7FF70F61010` | `DwmIsCompositionEnabled` | `0x12` (flags 1) | `IsThreadDesktopComposited()`; null is `E_INVALIDARG` |
| 128 | `0x7FF70F67E3C` | `DwmpDxgiIsThreadDesktopComposited` | `0x361` | Same, other capture form |
| 142 | `0x7FF70F610AC` | `DwmGetWindowAttribute` | none | `DWMWA_To_WCS`, `pv && cb >= 4` (else `E_INVALIDARG`, no capture), then `GetWindowCompositionAttribute(hwnd, {wca, pv, cb})`. A failure is `GetLastError()` as `HRESULT_FROM_WIN32` when positive, **as it is otherwise: `S_OK` when win32k left no error code** (no `0x88980003` here). No ETW |
| 152 | `0x7FF70F61248` | `DwmSetWindowAttribute` | none | Same with `SetWindowCompositionAttribute`. **PROTOCOL 1.2:** `DWMWA_FLIP3D_POLICY` (8) instead goes into a window property and OpenDWM's datagram `0x4F00001A` on every build (`dwmapi.md` §8) |
| | `0x7FF70F61060` | `DWMWA_To_WCS` | | The table in `dwmapi.md` §8 |
| 118 | `0x7FF70F62984` | `DwmpGetAssessment` | (in `Assessor`: `0xE3`, `0xE4`, `0xE8`, `0xED`, `0x115`) | A stack `Assessor` between the `ApipGetAssessment` events: `docs/Assessor.md` |
| 119 | `0x7FF70F62BFC` | `DwmpGetAssessmentUsage(reserved, pdw)` | `0x14F` (null), `0x153` (reserved not 0) | `*pdw = 0`, then the value of `DwmRegGetPreferenceDword(CompositionPolicy)` if that succeeds and it is at most 2 (`dwmapi.md` §10) |
| 120 | `0x7FF70F66CAC` | `DwmpSetAssessmentUsage(reserved, usage)` | `0x17D` (reserved not 0) | Usage above 2: `E_INVALIDARG` without a capture; `DwmRegSetDword` failing: `E_FAIL` |
| | `0x7FF70F6A1CC` | `DwmGetIdealIconicThumbnailSize(SIZE *)` | | 200 × 200; `GetDC(NULL)` (null: FALSE, the size stays 200 × 200); `MulDiv(LOGPIXELSX, cx, 96)` and the same for y; `ReleaseDC`; `SPI_GETWORKAREA` (failing: FALSE with the scaled size). With `w`, `h` the work area's size clamped at 0: if `cx * h >= cy * w` then `cx = MulDiv(w, cy, h)`, else `cy = MulDiv(h, cx, w)`; TRUE. Not exported; `DwmSetIconicThumbnail`'s limit (layer 6) |

## 8. Colorization (layers 4 and 5, done: `src/Colorization.cpp`)

| # | Address | Function | Lines | Summary |
|---|---|---|---|---|
| 127 | `0x7FF70F62D14` | `DwmpGetColorizationParameters(DWORD p[7])` | `0xAE`, `0xB3`, `0xB5`, `0xCA` | Port `0x40000028` (the reply in the request buffer, `+4` the seven dwords); on a send or reply failure, `DwmpReadColorizationParameters`, whose result is returned. ETW `ApiGetColorizationColor`. Every check lists `0x7FF70F6B8C8` |
| 131 | `0x7FF70F66EF0` | `DwmpSetColorizationParameters(const DWORD p[7], DWORD)` | `0x74`, `0x83`, `0x85` | Port `0x40000027`. ETW `ApipSetColorizationColor` |
| 137 | `0x7FF70F66DD4` | `DwmGetColorizationColor` | `0x3E`, `0x3F`, `0x45`, `0x4A` | #127, then `DwmpCalculateColorizationColor`; `*pfOpaqueBlend = p[6]`. No ETW of its own |
| | `0x7FF70F69934` | `DwmpReadColorizationParameters` | `0xD8`, `0xE0`, `0xEB` to `0xF1` (flags 1, list `0x7FF70F6C150`) | `RegOpenKeyExW(HKCU, Software\Microsoft\Windows\DWM, KEY_QUERY_VALUE)`, then in this order `ColorizationColor` → `p[0]`, `ColorizationColorBalance` → `p[2]`, `ColorizationAfterglow` → `p[1]`, `ColorizationAfterglowBalance` → `p[3]`, `ColorizationBlurBalance` → `p[4]`, `ColorizationGlassReflectionIntensity` → `p[5]`, `ColorizationOpaqueBlend` → `p[6]`. The first failure stops (the earlier values stay stored) with line `0xEB` + its position; the key is closed |
| | `0x7FF70F698B0` | `DwmpLoadColorizationParameter` | `0xB7` | `RegQueryValueExW` of one dword (type not checked) |
| | `0x7FF70F69B50` | `DwmpCalculateColorizationColor(const DWORD p[7], DWORD *argb)` | | Floats throughout. `ag = p[3]/100`, `cb = p[2]/100` (unsigned conversions); color channels `c = byte/255` of `p[0]`, afterglow channels `a` of `p[1]`; `L = (0.7152 g + 0.2126 r) + 0.0722 b`; `alpha = (1 - ag) - p[4]/100`, 0 unless positive (NaN too); each channel `a * (L * ag * cb) + c * cb`. Each output byte is `(BYTE)(int64)floorf(x * 255 + 0.5)` (wraps above 255). Always `S_OK`. Compared bit for bit over 1.2 million inputs (`Diff_ColorizationBlend`) |

### 8.1 PORT10: Windows 10's parameters (`src/platform/Colorization10240.{h,cpp}`)

Windows 10's callers of #127 and #131 (uxtheme, themeui, shell32, SettingSync) mean something else by the last two
parameters: `p[5]` is `EnableWindowColorization` and `p[6]` `ColorizationGlassAttribute`, which the theme code always sets
to 1. After Windows 7:

- **#127** reads the calling user's registry, as 19041's `0x1800042A0`: color, afterglow and glass attribute required; the
  others default to 27, 0, 73 and 1, as does a balance over 100. 10240's asks its DWM first, which has defaults
  (`0xFF409EFE`, 0, 27, 0, 73, 1, 0), so before 19041 ours returns those instead of failing.
- **#131** saves the seven values in the calling user's registry unless its second argument is set (19041 `0x1800040DC`,
  10240 `0x1800086DC`), then sends them. LogonUI runs as SYSTEM, so its call does not touch the signed-in user's values.
  udwm then reads the signed-in user's values again, whoever sent them; with the second argument set it takes the
  message's five colour values. It saves nothing (protocol 1.6).
- **#137** still asks our DWM, in Windows 7's form, so an application hears whether the glass is opaque. Windows 10's own
  always answers 1 (opaque).

## 9. Port exports (layers 5 to 7, done: `src/Composition.cpp`, `src/Thumbnails.cpp`, `src/WindowApi.cpp`, `src/DxRedirection.cpp`)

Payloads and receivers: `dwmapi.md` §4.

| # | Address | Function | Layer | Lines | Notes |
|---|---|---|---|---|---|
| 102 | `0x7FF70F670DC` | `DwmEnableComposition` | 5 | `0x45`, `0x4F` (`DoStackCapture`) | Action above 2 is `E_INVALIDARG`. Once the request went through, whatever the reply, `SQMAppDisablingComposition` if opted in. Stop `qq` (hr, action) |
| 103 | `0x7FF70F67210` | `DwmpRestartComposition` | 5 | `0x93` | Async `0x4000002A` from a 4-byte home slot; Hex-Rays fails on it, read the asm |
| 105 | `0x7FF70F68068` | `DwmpStartOrStopFlip3D` | 5 | `0x1D` (list `0x7FF70F711C0`) | Returns the reply's HRESULT. No ETW |
| 106 | `0x7FF70F64ABC` | `DwmpIsCompositionCapable` | 5 | `0x6A`, `0x74` (`DoStackCapture`) | `*pf = 0` first; the reply in the request buffer, `*pf` = its `+8` on success. **The request's `+8` is uninitialized stack** in the original; `/src` sends 0 (the receiver writes it and does not read it) |
| 107 | `0x7FF70F64B6C` | `DwmpGetGlobalState` | 5 | `0xEC`, `0xFD`, `0xFF` | 20 bytes in and out, copied back only on success |
| 113 | `0x7FF70F64630` | `DwmpActivateLivePreview` | 5 | `0x58`, `0x59` (list `0x7FF70F6BEE8`) | Mode (signed) outside 1..6: `E_INVALIDARG` without a capture. With `fActivate` and no `SM_REMOTECONTROL`: `++sequence` (`0x7FF70F6E164`, a plain increment) and, if Shell-Core is enabled, its PerfTrack event (modes 3 to 5 `0x6A52`, the others `0x6A51`) with the sequence, which is then read again; otherwise the sequence goes out unchanged. Start and Stop `tpq` (fActivate, hwndTarget, mode) |
| 114 | `0x7FF70F68980` | `DwmpQueryThumbnailType` | 5 | `0x121`, `0x12A`, `0x12B` (list `0x7FF70F6B8C8`) | `{id, the handle's low dword, pid, 0}`; the type from the reply's `+0xC`. No ETW |
| 116 | `0x7FF70F641E0` | `DwmDefWindowProc` | 6 | none | `WM_NCHITTEST` (without a capture) and `WM_NCLBUTTONDOWN`, with `DwmIsCompositionEnabled` succeeding and on: the window's margins from its `CDwmHwndData` (none: FALSE), `GetWindowInfo` (cbSize 60, the rest zeroed; failing: FALSE), the lParam's point and the client's top-left through `LogicalToPhysicalPoint` unless `IsProcessDPIAware`. Only if `rcWindow.top == rcClient.top` (logical) and (the top margin is negative, or `pt.y <= top margin + client top`, 32-bit): sync `0x40000017` (52 bytes, the reply in the same buffer). Handled only for `WM_NCHITTEST`, a reply that succeeds with `+0x30` non-zero and a code `+0x2C` of 8, 9, 20 or 21 (min, max, close, help; compared as a zero-extended 64-bit value): `TrackMouseEvent({24, TME_LEAVE | TME_NONCLIENT, hwnd, 0})`, `*plResult` = the code, TRUE. `WM_NCLBUTTONDOWN` sends the query and always returns FALSE. `WM_NCMOUSELEAVE`/`WM_MOUSELEAVE` with composition on: async `0x4000001A` (12), FALSE. No checks, captures or ETW |
| 122 | `0x7FF70F624B0` | `DwmEnableBlurBehindWindow` | 6 | `0x63` (args), `0x7B` (client), `0x7E` (section), `0x82` (`GetRegionData`), `0x8B` (send); list `0x7FF70F6BEF0` | Top-level window, `pBlurBehind`, flags non-zero and within 7. The region only under `DWM_BB_BLURREGION`; `fHasRegion` = it is non-null. `GetRegionData(rgn, 0, NULL)` non-zero: a per-call `CApiPortClient(size)` (`0x50` bytes from the heap), `LockExtraDataPointer`, the `RGNDATA` into the section, the request on that client; a null region **or one `GetRegionData` sizes as 0** (an invalid handle) goes on `g_PortClient` with `fHasRegion` as computed. `g_pProcessHeap->Free(NULL)` on every path (`dwmapi.md` §12.7), the lock left, the client destroyed and freed. Events `ApiEnableBlurBehindWindow` |
| 123 | `0x7FF70F6826C` | `DwmEnableMMCSS` | 5 | `0x25` (`DoStackCapture`) | The Stop event carries the reply's code; the MIL table applies after it |
| 124 | `0x7FF70F648A0` | `DwmpRegisterThumbnail` | 5 | `0x62`, `0x72` (list `0x7FF70F6BEF0`) | `IsTopLevelWindow(dst)`, `IsTopLevelWindow(src)`, `dst != src`, `GetWindowThreadProcessId(dst)` non-zero and this pid; then `InterlockedIncrement(0x7FF70F6E144)`. `*ph` (not checked for null) = the counter value, zero-extended, when the reply succeeds. No ETW |
| 132 | `0x7FF70F618A4` | `DwmpGetCompositionTimingInfoEx` | 5 | `0x25`, `0x2C`, `0x35`, `0x3A` (`DoStackCapture`) | `cbSize` 292 or 316 else `0x88980090`; `LockExtraDataPointer(g_PortClientWithData, 0x13C)`, the request, `cbSize` bytes copied from the view on success; then the Stop event (the untranslated code), the unlock, `cbSize` restored on success, the MIL table |
| 138 | `0x7FF70F6186C` | `DwmGetCompositionTimingInfo` | 5 | `0x63`, `0x66`, `0x6A` | `cbSize` must be 292; calls #132 with the same arguments; no ETW of its own |
| 135 | `0x7FF70F63430` | `DwmExtendFrameIntoClientArea` | 6 | `0x23` (not top-level), `0x2E` (send), `0x37` (insert); list `0x7FF70F6BEF0` | `IsTopLevelWindow`; `0x40000019` (28: hwnd, the margins, read without a null check); when the reply succeeds, under `s_cs`, the window's element (inserted, hook included) gets the margins (read again). A failing reply is returned without a capture. Margins are not validated. Events `ApiExtendFrameIntoClientArea` |
| 136 | `0x7FF70F672F8` | `DwmFlush` | 5 | `0xB8`, `0xBA` (`DoStackCapture`) | |
| 141 | `0x7FF70F6811C` | `DwmGetTransportAttributes` | 5 | `0x66`, `0x67`, `0x75`, `0x84` (list `0x7FF70F6BEE0`) | `pfIsConnected` is not checked for null. A failed reply is returned with no capture. `*pfIsRemoting = FALSE` always; generation from `GdiEntry13` |
| 143 | `0x7FF70F644C0` | `DwmInvalidateIconicBitmaps` | 6 | `0x24E`, `0x257` (list `0x7FF70F6BEF0`) | Non-null, `GetWindowThreadProcessId` non-zero and this pid; `0x40000042` (12). Start `p` (hwnd), Stop `qp` (hr, hwnd) |
| 145 | `0x7FF70F686E0` | `DwmModifyPreviousDxFrameDuration(hwnd, cRefreshes, fRelative)` | 7 | `0x109` | Async `0x8000000F` (20: hwnd, fRelative, cRefreshes); no checks, no ETW, no MIL table |
| 146 | `0x7FF70F649E8` | `DwmQueryThumbnailSourceSize` | 5 | `0xF0`, `0xF9` (list `0x7FF70F6BEF0`) | The SIZE from the reply's `+0xC` on success. Events `ApipQueryThumbnailSourceSize` |
| 147 | `0x7FF70F68860` | `DwmRegisterThumbnail` | 5 | `0x43` | `DwmpRegisterThumbnail(dst, src, 0, 0, ph)` between the `ApiRegisterThumbnail` events |
| 148 | `0x7FF70F68684` | `DwmSetDxFrameDuration(hwnd, cRefreshes)` | 7 | `0xEB` | Async `0x80000010` (16); no checks, no ETW, no MIL table |
| 149 | `0x7FF70F690B8` | `DwmSetIconicLivePreviewBitmap` | 6 | `0x1FA` (window, bitmap), `0x203` (bitmap kind), `0x20D` (client), `0x20F` (section), `0x211` (copy), `0x226` (send); list `0x7FF70F6BEF0` | Non-null window of this process and non-null bitmap; `GetObjectW(hbm, 104)` must return 104 (a DIB section), `bmBitsPixel == 32` and `DIBSECTION+0x40` (`dsBmih.biClrUsed`, confirmed) zero; no size limit. Size `|bmWidth|` by `|bmHeight|` (the original's `abs`: `INT_MIN` stays); section size `(int)(32 * cx * cy) / 8` in 32-bit arithmetic (it wraps). Positive: a per-call client and `CopyIconicBitmap` into its section; otherwise the request goes on `g_PortClient`. `0x40000041` (32: hwnd, cx, cy, the point or (0, 0), flags). Start `p`, Stop `qp` |
| 150 | `0x7FF70F68C68` | `DwmSetIconicThumbnail` | 6 | `0x1A0`, `0x1AB` (ideal size), `0x1B4` (bitmap), `0x1BA`, `0x1BC`, `0x1BE`, `0x1CA`; list `0x7FF70F6BEF0` | As #149, but `GetObjectW` and the size come **before** `DwmGetIdealIconicThumbnailSize` (failing: `E_FAIL`), then the checks with `|cx| <= ideal.cx` and `|cy| <= ideal.cy` (signed). `0x4000003E` (24: hwnd, cx, cy, flags). Start `p`, Stop `qp` |
| 151 | `0x7FF70F683DC` | `DwmSetPresentParameters` | 7 | `0x8E`, `0x98`, `0x9F`, `0xA3`, `0xA9`, `0xB1`, `0xBE`, `0xCC` (all `DoStackCapture`) | The 40 bytes are copied into the message first (no null check, before the Start event). `cbSize` 40 else `0x88980090`. With `fQueue`: under `fUseSourceRate` a denominator and a numerator (line `0x98`), otherwise `eSampling < 2` **signed** (`0x9F`) and a non-zero `cRefreshesPerFrame` (`0xA3`); then `cBuffer >= 2` (`0xA9`). `0x8000000D` (52) with an 8-byte reply buffer **pre-set to the tag `0x8000000E`** and 0; a failing reply is returned without a capture; a wrong tag is `E_UNEXPECTED` (`0xBE`). Then `cBuffer` = reply `+4`, and under `s_cs` the window's element gets `fQueue != 0` (`0xCC`). Stop `q` with the untranslated code, then the MIL table |
| 153 | `0x7FF70F647F4` | `DwmUnregisterThumbnail` | 5 | `0xD3` (list `0x7FF70F6BEE8`) | No argument check |
| 154 | `0x7FF70F627F0` | `DwmUpdateThumbnailProperties` | 5 | `0xA5`, `0xB0` (list `0x7FF70F6BEF0`) | Non-zero handle, non-null properties, non-zero flags; each rectangle checked (`right < left` or `bottom < top` is invalid) only when its flag is set; then 45 bytes of the properties (`dwmapi.md` §12.4) |
| 100 | `0x7FF70F63BEC` | `DwmpDxGetWindowSharedSurface` | 7 | `0xBC`, `0xBD` (nulls), `0xFC` (win32k), `0x11F` (blt event), `0x193` (send), `0x1B3` (`DwmEnableComposition`), `0x1C6` (tag); all `DoStackCapture` | §9.1 below |
| 101 | `0x7FF70F63C30` | `DwmpDxUpdateWindowSharedSurface(hwnd, updateId, flags, hMonitor, prc)` | 7 | `0x23E` | The rectangle is the message's (0 without one). Flag 4: `GetMonitorInfoW` (cbSize 40) and `GetWindowRect`; both succeeding, the monitor moved by minus the window's top-left (`OffsetRect`) and intersected into the rectangle; either failing, the rectangle is emptied. `DwmHintDxUpdate(hwnd, &rect)` unless the window's element has a queued present. Async `0x80000003` (40). Stop `qpqqqq` with the **caller's** rectangle (`dwmapi.md` §12.1), the MIL table |
| 133 | `0x7FF70F67928` | `DwmpDxUpdateWindowRedirectionBltSurface(hwnd, 4 qwords, flags, prc)` | 7 | `0x280` | `DwmHintDxUpdate(hwnd, &the message's rectangle)` unless flag `0x40`; async `0x80000004` (64). Stop `qpqqqq` (`dwmapi.md` §12.1), the MIL table |
| 134 | `0x7FF70F67B28` | `DwmpDxSetContentHostingInformation(qword, dword)` | 7 | `0x2A9` | Async `0x80000005` (16). Stop `qpq` (hr, the qword, the dword), the MIL table |
| 125 | `0x7FF70F67CA0` | `DwmpDxBindSwapChain(hwnd, binding, ULONGLONG *)` | 7 | `0x2DC` | The runtime's `0x218`-byte packed binding (`+0x24` count, two arrays of 31 qwords at `+0x28` and `+0x120`) converted to win32k's aligned form (head `0x30` bytes, count at `+0x28`, then `{first, second}` pairs; at most 31) and `SfmDxBindSwapChain(hwnd, &form, out)`; `SetLastError(0)` first. Failure: the last error (`0x88980003` when none), and `0x8007139F` (`ERROR_INVALID_STATE`) becomes `0x80263001`. The original leaves the form's padding and unused pairs uninitialized; win32k reads the head and `count` pairs (`/src` zeroes the form). No ETW |
| 126 | `0x7FF70F67DA0` | `DwmpDxUnbindSwapChain(ULONGLONG)` | 7 | `0x2F6` | `SfmDxReleaseSwapChain(&handle, NULL)`; failure as #125 (no special code). No ETW |
| 129 | `0x7FF70F67E00` | `DwmpDxgiDisableRedirection(BOOL)` | 7 | | If `g_fEnableRedirectionCurrent` (`0x7FF70F71080`, **1 in `.data`**): `DwmEnableComposition(f ? 2 : 0)`, cleared on success. Returns `S_OK` or that result. So a process's first #129 turns composition off even without a #130 |
| 130 | `0x7FF70F645B0` | `DwmpDxgiEnableRedirection` | 7 | | If clear: `DwmEnableComposition(1)`, set on success. A process's first #130 does nothing (the flag starts set) |
| | `0x7FF70F68AA0` | `CopyIconicBitmap(hbm, SIZE *, cb, pv)` | 6 | `0x14A`, `0x14D`, `0x15A` (`DoStackCapture`) | `(int64)(int)(cx * cy) * 4 > cb` (32-bit product, unsigned compare): `E_INVALIDARG`. `SetLastError(0)`, `CreateCompatibleDC(NULL)`: failing, the last error as an HRESULT, and when that is not a failure `CheckGUIHandleQuota(GR_GDIOBJECTS, E_OUTOFMEMORY, 0x88980003)`. A `BITMAPINFO` with **`biSize` 44** (`sizeof(BITMAPINFO)`), width `cx`, height `-cy` (top-down), 1 plane, 32 bpp, `BI_RGB`; `SetLastError(0)`, `GetDIBits(dc, hbm, 0, cy, pv, &bmi, DIB_RGB_COLORS)` (failing: the last error, `0x88980003` when none). Then if no pixel of the `cx * cy` has a non-zero alpha byte, every alpha byte becomes `0xFF`. `DeleteDC` |

### 9.1 `DwmpDxGetWindowSharedSurface` (#100)

`(hwnd, luidAdapter, ullReserved, dwFlags, DWORD *pFormat, ULONGLONG *phSurface, ULONGLONG *pHandle)`, the d3d9, ddraw, dxgi and
Magnification path to the window's redirection surface. Read from the asm (the pseudocode merges registers). In order:

1. Start event; `DwmQueryCompositionId()` (gdi32 #1005) remembered. `pFormat` null: line `0xBC`; `phSurface` null: line `0xBD`; both
   `E_INVALIDARG`, which the end turns into `S_OK`.
2. The request (40 bytes, zeroed): hwnd, luid, `ullReserved`, `*pFormat`, flags. A 28-byte reply buffer zeroed; `*phSurface = 0`. Under
   `s_cs`, the window's element: its queued-present flag, event, event id and armed update id.
3. Loop, each pass sending the attempt number (`+0x24`, from 0):
   - **Local**, when not queued, flag `0x10` without 8, and the format is not 2, 10, 11 or 24: `SetLastError(0)`,
     `DwmGetDxSharedSurface(hwnd, &reply.surface, &luid, &reply.format, &surfaceFlags, &handle)` (failing: the last error, line `0xFC`).
     If that succeeded, the surface's flag 1 is clear and its luid is the caller's: under flag 1, a surface present, the window's event is
     waited on for 30 ms if it is already armed for this surface, else `UpdateDxBltEvent(hwnd, surface)` (failing: line `0x11F`, the end),
     and the handle is the event's id; without flag 1 the handle is win32k's. A surface: the answer is `0x00263005`
     (`DWM_S_GDI_REDIRECTION_SURFACE`) with tag `0x80000002`, as from the DWM. No surface: wait (below).
   - **Otherwise** `SqmVistaBlt(reason)` if opted in (§6), then `0x80000001` on `g_PortClient` (failing: line `0x193`, the end).
     `0x88980095`: wait. `0x8898009A`: `DwmEnableComposition(0)` (failing: line `0x1B3`, the end), then on as a failure.
   - **The answer**: the composed event closed if open. A failing answer is the result; a wrong tag `E_UNEXPECTED` (line `0x1C6`);
     otherwise `*phSurface`, `*pFormat` and the handle from the reply, and its HRESULT.
   - **Wait**: if the composition id changed, the open composed event is closed; without one, `OpenComposedEvent(new id)`; then
     `WaitForSingleObject(event, 100)`, or `Sleep(5)` without an event. Next pass.
4. `*pHandle` (if non-null) = the handle, 0 on every failure. Stop `qpxxqqxp` (hr, hwnd, luid, reserved, flags, passes, handle,
   `*phSurface`: `dwmapi.md` §12.1). The MIL table; then every failure other than `0x80263001` and `0x80263005` becomes `S_OK` with
   `*phSurface = 0` (`dwmapi.md` §7.4).

The paths that end at lines `0x11F`, `0x193` and `0x1B3` do not close an open composed event (`dwmapi.md` §12.8).

#### 9.1.1 PORT10: 19041 and later (`src/platform/DxSurface19041.cpp`)

19041's #100 (0x180005FE0) has no `0x80000001`: the DWM is never asked. With Windows 7's logic there, the kernel's presents to the
DWM's own surface never reached the screen: 10-bit and FP16 swap chains and OpenGL windows stayed white (`tools/vmprobe/dxblt.cpp`,
2026-12-23; on 10240 they work). So on these builds step 3's **Local** and **Otherwise** are:

- **Flag `0x10` without 8:** `DwmGetDxSharedSurface` with the caller's luid and the surface flags (0, or 4 under flag `0x80`) passed in,
  for every format and also when presents are queued. The answer is `0x00263005`, or `0x00263008` ("blt through GDI") when the surface
  is on another adapter and flag `0x80` is clear, or when win32k says `ERROR_INVALID_FUNCTION` (no redirection surface). Flag 1 and
  the wait for a surface are as in Windows 7. Any other win32k failure: `S_OK` without a surface.
- **Otherwise**, `0x80263001` if the thread's desktop is not composed; under flag 1 a wait of up to 30 ms for the next composed frame;
  then:
  - flag 8 (content that may not be shown here): the client area is painted black, `S_OK` without a surface;
  - neither flag (OpenGL drivers that cannot present to win32k's surface): `S_OK` with the window's *proxy surface*, a shared BGRA
    texture of the window's size on the caller's adapter, and the handle `texture | hwnd << 32 | 1 << 63`, by which the kernel copies
    each present into the window. It is kept in `CDwmHwndData`, and made again when the size or adapter changes or the device is lost.

Differences from 19041's: one proxy surface per window instead of one per adapter; no `RemoteFxOpenGL_Window_Present` window property
(RemoteFX vGPU's OpenGL driver, which Windows no longer supports); no blt telemetry.

### PORT10: 10240's `DwmpCreateSharedThumbnailVisual` (#147 of the portable table; `src/Thumbnails.cpp`)

Not in Windows 7's dwmapi: 10240's (`0x180002E00`; `../../docs/dcomp-plan.md` D5a), which explorer's Task View and
Alt+Tab and ApplicationFrameHost call to show a live window in their DirectComposition trees. Until 2026-11-18 a stub
(`E_NOTIMPL`), so Alt+Tab showed icons only.
`(HWND hwndDestination, HWND hwndSource, DWORD dwThumbnailFlags, const DWM_THUMBNAIL_PROPERTIES *, IUnknown *pDCompDevice,
void **ppVisual, PHTHUMBNAIL phThumbnailId)` (names: guess).
1. Without dcomp's #1018 (`DCompositionRegisterThumbnailVisual`, `Bindings.inl`, 10240 only): `E_NOTIMPL`.
2. `E_INVALIDARG` (line `0xBA`, list `c_rgApiListArgs`) unless: an out pointer and a device; the destination a top-level
   window of this process; the source a top-level or `WS_EX_LAYERED` window (any window under flag 1, a desktop), not the
   destination; properties with `DWM_TNP_RECTDESTINATION | DWM_TNP_VISIBLE`, `fVisible`, a valid destination at (0, 0)
   and, with `DWM_TNP_RECTSOURCE`, a valid source rectangle.
3. `*ppVisual = nullptr`; the device's desktop device partner interface (IID `d14b6158-c3fa-4bce-9c1f-b61d8665eab0`,
   `CDevice`'s vtable for `IDCompositionDesktopDevicePartner3`; line
   `0xC3`, `0xC7` when it gives none), its `CreateSharedResource(IID_IDCompositionVisual2)` (vtable `+0xD8`, line `0xCC`)
   and `OpenSharedResourceHandle(visual)` (`+0xE0`, line `0xCF`).
4. A new thumbnail id from `g_cThumbnailIds` (`DwmRegisterThumbnail`'s counter), `{id, process id}`; the kernel's flags
   `(dwThumbnailFlags & ~0xC) | 4`, `| 8` with a client-area-only source; `DCompositionRegisterThumbnailVisual(destination,
   source, flags, properties.dwFlags, &rcDestination, &rcSource, opacity, &id, handle)` (line `0xE7`). The kernel sends the
   DWM `0x40000050`.
5. On success `*ppVisual` (the visual's reference) and `*phThumbnailId` (the id). The handle is closed in every case, and
   the visual released on failure. `DwmUpdateThumbnailProperties` and `DwmUnregisterThumbnail` take the id as any
   thumbnail's.

### PORT10: 10240's `DwmpQueryWindowThumbnailSourceSize` (#162; `src/Thumbnails.cpp`)

10240's `0x180003940` (`../../docs/dcomp-plan.md` D5a): the size a thumbnail of a window shows at scale 1, which Task View
and Alt+Tab ask before each `DwmpCreateSharedThumbnailVisual` (the reply becomes its `rcDestination`).
`(HWND hwnd, BOOL fSourceClientAreaOnly, SIZE *pSize)`. `E_INVALIDARG` without `pSize` (line `0x21D`); then OpenDWM 1.1's
`0x4F000014` (`DWM_QUERY_WINDOW_THUMBNAIL_SOURCE_SIZE`, 24 bytes, the reply in the same buffer; 10240 sends `0x40000023`),
only on a connection of 1.1 or later (`CApiPortClient::SendRequest`'s minimum minor; `E_NOTIMPL` on 1.0; line `0x227`). The
reply's size on success. Any build: the DWM answers it with or without DirectComposition.

### PORT10: 10240's `DwmpCreateSharedVirtualDesktopVisual` (#163; `src/Thumbnails.cpp`)

10240's `0x180009FF0` (D5b): Task View's visual for a virtual desktop's preview. `(HWND hwndDestination, IUnknown
*pDCompDevice, void **ppVisual, PHTHUMBNAIL phThumbnailId)`. Without dcomp's #1027 (`DCompositionRegisterVirtualDesktopVisual`,
`Bindings.inl`, 10240 only): `E_NOTIMPL`. `E_INVALIDARG` (line `0x118`) without an out pointer, a device, or a destination of
this process. Then #147's device steps (lines `0x121`, `0x125`, `0x12A`, `0x12D`), a new id of the thumbnail counter and
`DCompositionRegisterVirtualDesktopVisual(destination, &id, handle)` (line `0x137`; the kernel sends the DWM `0x40000051`),
whose failure comes back with FACILITY_NT's bit set (`| 0x10000000`), as 10240's. The visual and the id are the caller's on
success; the handle is closed in every case.

### PORT10: 10240's `DwmpUpdateSharedVirtualDesktopVisual` (#164; `src/Thumbnails.cpp`)

10240's `0x18000AAF0` (D5b): which windows a virtual desktop's preview shows. `(HTHUMBNAIL hThumbnailId, const HWND
*phwndsIncluded, UINT cIncluded, const HWND *phwndsExcluded, UINT cExcluded, const RECT *prcSource, const SIZE *pSize)`:
the desktop's windows that are not cloaked, less the excluded ones, plus the included ones though cloaked (a desktop not
shown), the screen's part `prcSource` at `pSize`. `E_INVALIDARG` (line `0x15A`) without the rectangle or the size, or a
count without its array (10240 reads them unchecked). A client made for the call, with a section of `8 * (cIncluded +
cExcluded)` bytes (line `0x164`; `0x165` for the section), holds the windows, included first; OpenDWM 1.1's `0x4F000016`
(`DWM_UPDATE_SHARED_VIRTUAL_DESKTOP_VISUAL`, 52 bytes: the id, the counts, `rcSource`, the size as doubles; 10240 sends
`0x40000052`) goes on it, only on a connection of 1.1 (`E_NOTIMPL` on 1.0; line `0x17C`). The reply's HRESULT is the result.

### PORT10: 10240's `DwmpUpdateAccentBlurRect` (#159; `src/WindowApi.cpp`)

10240's `0x180001130` (`../../docs/accent-plan.md` §3, flag `0x200`): the part of a window its accent covers, in window
pixels; an empty rectangle takes the clip away. 10240's explorer sends it for the taskbar thumbnails, whose window spans the
screen's width, after each accent of state 3 (`CTaskListThumbnailWnd::_UpdateDwmBlurRegion`). `(HWND hwnd, const RECT
*prc)`. `E_INVALIDARG` without `prc` (line `0xF6`); then OpenDWM 1.3's `0x4F00001B` (`DWM_UPDATE_ACCENT_BLUR_RECT`, 28
bytes, no reply payload; 10240 sends `0x4000006C`), only on a connection of 1.3 or later (`E_NOTIMPL` before; line
`0xFD`). As 10240's, the result is the send's, not the reply's HRESULT, and the window is not checked. Receiver: udwm
`CWindowList::UpdateAccentBlurRect`.

### PORT10: 10240's transitions: `DwmpTransitionWindowWithRects` (#141), `DwmpTransitionWindow` (#139), `DwmTransitionOwnedWindow` (#180) (`src/WindowApi.cpp`)

10240's `0x180004630`, `0x180004600` and `0x18000AE30`, real since 2026-12-11 (`../../docs/dwmapi-stubs-plan.md`).
- **#141** `(HWND hwnd, DWORD dwTarget, const RECT *prc1, ..., const RECT *prc5)` calls user32's
  `SetWindowCompositionTransition` with the same arguments (`Bindings.inl`, 10240 only).
  - user32's export is a system call. win32k (`NtUserSetWindowCompositionTransition` `0x1C00F1630`) refuses a window
    that is not top-level (`ERROR_INVALID_HANDLE`), and the second rectangle without the first or the fourth without
    the third (`ERROR_INVALID_PARAMETER`).
  - It sends the DWM `0x4000002B` (96 bytes), only for a composed window.
  - Result: `S_OK`, else `HRESULT_FROM_WIN32(GetLastError())`, so a failure without an error is `S_OK`, as 10240's.
  - Without the call (Windows 7): `E_NOTIMPL`, the stub's result.
- **#139** `(HWND, DWORD dwTarget)` is #141 without rectangles.
- **#180** `(HWND, DWMTRANSITION_OWNEDWINDOW_TARGET)`, public from Windows 8 on:
  - `E_INVALIDARG` unless the window belongs to this process, has an owner (`GW_OWNER`), and is its own root
    (`GA_ROOT`).
  - Then #139 with `(target & 0xFFF) | 0x80000000`: `DWMTRANSITION_OWNEDWINDOW_NULL` (-1) becomes `0x80000FFF`.
- **No ETW:** 10240's `ApipTransitionWindow` and `ApiTransitionOwnedWindow` events are not written.
- **Receiver:** our dwm.exe's translator gives udwm `0x4000002B` as OpenDWM's kernel message `0x4F00001E`; the window's
  target waits there for a storyboard (`../../udwm/docs/CTransitionScheduler.md`).

### PORT10: 10240's storyboards: `DwmpBeginTransitionRequestWithGUIDEx` (#148), `DwmpBeginTransitionRequestWithGUID` (#145), `DwmpBeginTransitionRequest` (#138), `DwmpEndTransitionRequest` (#140) (`src/WindowApi.cpp`)

10240's `0x18000AF10`, `0x18000AF00`, `0x18000AEF0` and `0x18000B050`, real since 2026-12-11 (D1 of
`../../docs/dwmapi-stubs-plan.md`: the DWM plays all of 10240's transitions).
- **#148** `(int iStoryboard, const GUID *pGuid, GUID *pGuidClock)`: a storyboard begins. OpenDWM 1.4's request
  `0x4F00001C` (`DWM_BEGIN_TRANSITION`, 48 bytes: the storyboard, the GUID or `GUID_NULL`, the clock's GUID, a
  `QueryPerformanceCounter` time; 10240 sends `0x40000047`), the reply in the same buffer, only on a connection of
  1.4 (`E_NOTIMPL` before, as the stub). A failed send: line `0x35`, as 10240's. The result is the reply's HRESULT:
  `E_INVALIDARG` for a storyboard the DWM does not play, with animations off, or with ten set up. On success
  `pGuidClock` (if given) receives the reply's clock: `GUID_NULL` from OpenDWM, which has no animation clocks.
- **#145** is #148 without a clock, **#138** without a GUID either.
- **#140** `(int iStoryboard)`: the storyboard ends. OpenDWM 1.4's datagram `0x4F00001D` (`DWM_END_TRANSITION`, 8
  bytes; 10240 sends `0x40000048`), only on 1.4 (`E_NOTIMPL` before). The result is the send's (line `0x91`).
- **No ETW:** 10240's `ApipStartTransition` and `ApipEndTransition` events are not written.
- **Receiver:** udwm `CWindowList::BeginTransition` and `EndTransition`, then `CTransitionScheduler`.

### PORT10: 10240's `DwmpEnableDDASupport` (#143; `src/WindowApi.cpp`)

10240's `0x180008C50`, real since 2026-12-12 (`../../docs/dwmapi-stubs-plan.md` §3.1). `()`: Desktop Duplication's
clients get a whole frame, the DWM rendering all of its next one. OpenDWM 1.5's request `0x4F00001F`
(`DWM_ENABLE_DDA_SUPPORT`, 4 bytes; 10240 sends `0x4000004A`), only on a connection of 1.5 (`E_NOTIMPL` before, as the
stub). A failed send: line `0xE2`; then the reply's HRESULT (line `0xE4`), as 10240's. No ETW. Receiver: dwmredir's
`DwmProcessSyncRequest`, `CMilWindowManager::RenderDesktopForDDA`. Nothing on the 10240 VM calls it: dxgi goes through
`DCompositionEnableDDASupport`.

### PORT10: 10240's `DwmpTransitionBitmap` (#144, NONAME `DwmpOrdinal144`; `src/WindowApi.cpp`)

10240's `0x18000B100`, real since 2026-12-12 (§3.2 of the plan). `(HWND hwnd, HBITMAP hbm, DWORD dwTarget, const RECT
*prc1, const RECT *prc2)`: a bitmap the DWM draws in a transition. Target `0x16` is the gutter, one for every window,
drawn beside a playing window tagged `0x10000` (left) or `0x8000` (right); twinui's `_TagDividerBitmap` is the VM's only
caller.
- `E_INVALIDARG` without a bitmap (line `0xAF`), or for one that is not a 32-bpp DIB section with `dsBmih.biClrUsed` 0
  (`0xB9`). The pixel count and the byte count must fit an int (`ERROR_ARITHMETIC_OVERFLOW`, lines `0xC2`, `0xC3`).
  `E_INVALIDARG` without either rectangle (`0xDE`).
- A client made for the call holds the pixels (top-down PBGRA, `CopyIconicBitmap`) in its section (lines `0xC7`, `0xC8`,
  `0xC9`). OpenDWM 1.5's `0x4F000020` (`DWM_TRANSITION_BITMAP`, 64 bytes: the window, the target, the two rectangles, the
  bitmap's size as a rectangle; 10240 sends `0x40000069`), only on 1.5 (`E_NOTIMPL` before).
- As 10240's, the result is the send's (line `0xD9`), not the reply's. No ETW.
- Receiver: udwm `CWindowList::TransitionBitmap`, then `CTransitionScheduler::TransitionBitmap`.

### PORT10: 10240's `DwmpSetImmersiveIconic` (#160) and `DwmpSetImmersiveIconicNotifyWindow` (#161) (`src/WindowApi.cpp`)

10240's `0x18000A3C0` and `0x1800046D0`, real since 2026-12-12 (§3.4 of the plan): the shell's picture of an immersive
window, for its iconic representation. Both only from the shell's process (the process of `GetShellWindow`'s window)
and for a window: else `E_INVALIDARG` (lines `0x322`, `0x2E5`).
- **#161** `(HWND hwnd)`: the shell's window the DWM asks for those pictures. OpenDWM 1.5's datagram `0x4F000022`
  (`DWM_SET_IMMERSIVE_ICONIC_NOTIFY_WINDOW`, 12 bytes; 10240 sends `0x40000054`). The result is the send's (line
  `0x2EC`).
- **The ask:** the DWM posts `WM_DWMSENDICONICTHUMBNAIL` to that window, the immersive window in wParam and the side of the
  square plate it wants in both words of lParam.
- **#160** `(HWND hwnd, HBITMAP hbmLogo, COLORREF crColor, int cxPlate)`, the answer:
  - Without a bitmap, the colour alone: OpenDWM 1.5's request `0x4F000021` (`DWM_SET_IMMERSIVE_ICONIC_COLOR`, 16 bytes:
    the window, the colour; 10240 sends `0x40000055`; line `0x385`).
  - With one (a 32-bpp DIB section with `dsBmih.biClrUsed` 0, line `0x337`): a plate of the colour 2 pixels larger each
    way, or `cxPlate + 2` wide when `cxPlate` is wider than the logo, the logo alpha-blended at its centre (lines
    `0x33D`, `0x34A`, `0x361`), sent as Windows 7's `0x4000003E` SetIconicThumbnail (10240's `0x40000039`; lines `0x36C`,
    `0x36E`, `0x370`, `0x37B`). The DWM takes the plate's first pixel as the window's colour.
  - Either only on a connection of 1.5 (`E_NOTIMPL` before). The result is the DWM's.
  - **BUG FIX:** 10240 sizes a wide plate's height as `MulDiv(cxPlate, cx, cy)`, which turns a logo that is not square;
    ours uses `MulDiv(cxPlate, cy, cx)`. 10240 also selects the plate DC's old bitmap into the logo's DC on the way out.
  - ETW: `ApiSetIconicThumbnail` Start `p` (the window), Stop `qp` (the result, the window), as 10240's.
- Receivers: udwm `CWindowList::SetIconicBitmapBackgroundColor`, `CWindowList::SetIconicThumbnail`, and
  `ProcessAsyncDwmMessage` (`CIconicBitmapRegistry::SetImmersiveNotifyWindow`).

### PORT10: 10240's `DwmpUpdateDesktopThumbnail` (#142; `src/Thumbnails.cpp`)

10240's `0x18000AA50`, real since 2026-12-11. `(HWND hwnd, const RECT *prc1, const RECT *prc2, BOOLEAN fFlag, DWORD
dwValue)` (the meanings are not known) calls user32's `UpdateDefaultDesktopThumbnail` with the same arguments
(`Bindings.inl`, 10240 only).
- user32's export is a system call. win32k (`NtUserUpdateDefaultDesktopThumbnail` `0x1C0224080`) reads both
  rectangles unchecked.
- It refuses a window that is not a composed top-level one (`ERROR_INVALID_HANDLE`), and a caller or window that is
  not on the default input desktop (`ERROR_ACCESS_DENIED`).
- It sends the DWM `0x40000049` (49 bytes).
- Result: as #141's. Without the call (Windows 7): `E_NOTIMPL`. No ETW.
- **Receiver:** our translator drops `0x40000049` (the plan's §3.3).

### PORT10: 10240's `DwmpAllocateSecurityDescriptor` (#136) and `DwmpFreeSecurityDescriptor` (#137) (`src/LocalApi.cpp`)

10240's `0x180003B90` and `0x180003E00`, real since 2026-12-11. Local, any build; nothing in our stack calls them. Named
exports, which 10240's and 19041's d3d9 import by ordinal: until 2026-12-13 the portable table had them at #205 and #206,
and d3d9 got `DwmFlush` and `DwmGetColorizationColor` at #136 and #137 (`../../docs/win10-19041-plan.md` §6).
- **#136** `(PSECURITY_DESCRIPTOR *ppsd, ACCESS_MASK dwAccess)`:
  - The SID of the session's DWM account, `S-1-5-90-0-<session>`, from the PEB's session id.
  - One zeroed block of the process heap, `RtlLengthSid + 60` bytes: an absolute descriptor (40 bytes), then a DACL
    of `RtlLengthSid + 20` bytes with one ACE allowing `dwAccess` to that SID.
  - `*ppsd` is set on success only.
  - Failures: the SID (line `0x30`), the block (`E_OUTOFMEMORY`, `0x3A`), the descriptor (`0x3C`), the ACL (`0x40`),
    the ACE (`0x45`) and the DACL (`0x47`). An NTSTATUS comes back with FACILITY_NT's bit (`| 0x10000000`).
  - ntdll's `Rtl*` functions, as 10240's.
- **#137** `(PSECURITY_DESCRIPTOR)`: `BOOLEAN`, the block freed from the process heap (`TRUE` for null).

### PORT10: 19041's `DwmpResetColorizationParameters` (#168, `src/Colorization.cpp`)

19041's `0x180017580`, real since 2026-12-23. `()`: always `S_OK`. Local, any build. uxtheme and UXInit call it when a
theme is loaded. It deletes six of the user's values in `HKCU\Software\Microsoft\Windows\DWM`: `ColorizationColor`,
`ColorizationColorBalance`, `ColorizationAfterglow`, `ColorizationAfterglowBalance`, `ColorizationBlurBalance` and
`EnableWindowColorization`. The others stay, Windows 7's `ColorizationOpaqueBlend` and
`ColorizationGlassReflectionIntensity` among them.

### PORT10: 19041's `DwmpCreateSessionShutdownEvent` (#170, `src/LocalApi.cpp`)

19041's `0x180007A10`, real since 2026-12-23. `(DWORD dwSessionId, HANDLE *phEvent)`: a manual-reset event,
`\Sessions\<id>\Windows\DwmCatastrophicShutdown`, for SYSTEM alone (`D:(A;;0x00100002;;;SY)`). Local, any build.
- **Caller:** lsm (`CSessionTerminateHandler::StartWait`), a static import, for every session but 0 and -1. It waits for
  the event beside the session's winlogon and csrss. When the call fails it registers none of the three waits, so this
  one must not be a stub.
- Setting the event ends the session. OpenDWM never sets it.
- `*phEvent` is set on success only. An existing event is a failure (`0xD0000035`). Failures: the name (line `0x2A`), the
  descriptor (`0x37`, `0x39`), the event (`0x45`; an NTSTATUS with `| 0x10000000`).

### PORT10: 19041's `DwmGetUnmetTabRequirements` (`src/LocalApi.cpp`)

19041's `0x180011120`, real since 2026-12-25. `(HWND, DWM_TAB_WINDOW_REQUIREMENTS *)`, public: always 1
(`DWMTWR_IMPLEMENTED_BY_SYSTEM`: the system has no tabs) and `S_OK`. The window is not read, the DWM is not asked. Local,
any build. The stub before it answered `E_NOTIMPL` and left the value unset. Not rebuilt: the feature-usage telemetry.
`ExplorerFrame.dll` imports it (19045).

## 10. uxsms exports (layer 3, done: `src/Uxsms.cpp`)

| # | Address | Function | Lines | Summary |
|---|---|---|---|---|
| 115 | `0x7FF70F62FBC` | `DwmpStartupViaUserInit(DWORD ms)` | `0x1C`, `0x1F`, `0x22`, `0x25` | `dwmapi.md` §3.6. Stack `CPortClient(0, NULL)` and `CEventHandle`; `ApipStartupViaUserInit_Start` (no data) before the connect, `_Stop` (`q`: the result) at the end. Each failure is a `DoStackCapture` with its line; results are not translated (uxsms absent: `0xD0000034`) |
| 121 | `0x7FF70F6875C` | `DwmpIsSessionDWM(DWORD pid, BOOL *)` | `0x42`, `0x46`, `0x59`, `0x5B` | `dwmapi.md` §3.6; no ETW. `*pf` cleared after the null check; the reply's HRESULT is returned as it is (not translated), and `*pf` = reply `+4` only when it succeeded |

## 11. Retired exports (layer 1, `src/Retired.cpp`)

The aliasing is the `.def`'s (`DwmAttachMilContent=DwmGetGraphicsStreamClient @111`); the DLL links with `/OPT:NOICF` so that no other
export folds into these bodies, or they into each other (`plan.md` layer 1).

| Ordinals | Address | Returns |
|---|---|---|
| 109, 110, 111, 112, 117, 139, 140 | `0x7FF70F68110` (`DwmGetGraphicsStreamClient`) | `0x80263001` |
| 104, 108 | `0x7FF70F670D0` (`DwmpSetColorizationColor`) | `0x80004001` |

## 12. Import thunks

`memset_0`, `memcpy_0`, `sqrt_0`, `floorf_0`, `GetLastError_0`, `GetProcAddress_0`, `FreeLibrary_0`, `LoadLibraryExA_0`, `DelayLoadFailureHook_0`,
`WinSqmIsOptedIn_0`, `WinSqmAddToStream_0`, `GdiEntry13_0`, `RtlVirtualUnwind_0`, `RtlLookupFunctionEntry_0`, `__C_specific_handler_0`,
`_XcptFilter_0`, `_amsg_exit_0`, `_purecall_0`, `__dllonexit_0`, `_lock_0`, `_unlock_0`, `_initterm_0`: `jmp [__imp_X]` stubs the linker makes.
`__imp_load_Reg{QueryValueEx,OpenKeyEx,CloseKey,CreateKeyEx,SetValueEx}W` and `__tailMerge_ADVAPI32_dll`: the `/DELAYLOAD:ADVAPI32.dll` thunks.

## 13. Globals

| Address | Name | Note |
|---|---|---|
| `0x7FF70F6E040` | `g_fDisableInstrumentationBreaks` | |
| `0x7FF70F6E048` | `CDwmHwndData::s_cs` | |
| `0x7FF70F6E070` | `CDwmHwndData::s_dwmHwndDataMap` | `RTL_GENERIC_TABLE` |
| `0x7FF70F6E0C0` | `g_PortClient` | `CApiPortClient`, its `m_cs` at `0x7FF70F6E0E0`, `m_fDestroyed` at `0x7FF70F6E108` |
| `0x7FF70F6E140` | `g_nCurrentStackCaptureIndex` | |
| `0x7FF70F6E144` | thumbnail id counter | `InterlockedIncrement` |
| `0x7FF70F6E164` | live preview sequence number | |
| `0x7FF70F6E188` | `g_hDwmApiInstance` | |
| `0x7FF70F6E190` | `CDwmHwndData::s_hCleanupHook` | |
| `0x7FF70F6E198`, `0x7FF70F6E1A0` | `WPF::g_pProcessHeap`, `g_hProcessHeap` | |
| `0x7FF70F6E780`, `0x7FF70F6E828` | ETW contexts (Dwm-Api, Shell-Core) | |
| `0x7FF70F6E7B0` | `g_fAlwaysDetach` | never set |
| `0x7FF70F6E7C0` | `g_PortClientWithData` | its `m_cs` is the `CriticalSection` that `DwmpGetCompositionTimingInfoEx` leaves |
| `0x7FF70F6E810`, `0x7FF70F6E818` | ETW handles (Shell-Core, Dwm-Api) | |
| `0x7FF70F6E880` | `g_StackCaptureFrames` | 10,240 bytes |
| `0x7FF70F71080` | `g_fEnableRedirectionCurrent` | **Initialized to 1** (the one `.data` global of this DLL that does not start at 0); #129 and #130 |
| `0x7FF70F711A0` | `g_GUIHandleQuota` | |
| `0x7FF70F711D8` | SQM once-flags, one per `VistaBltReason` | |
