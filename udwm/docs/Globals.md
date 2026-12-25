# Globals (free functions and global variables)

**Source:** `../shared/dll/udwm/export/classes/_global.c` (225 functions; 4957 lines), plus the `_dynamic_initializer_for__*` / `_dynamic_atexit_destructor_for__*` files and `globals.txt`.
**Addresses:** IDA image base convention (`0x7FF72F…`). Signatures are best recovered from the pseudocode and mangled names; `(guess)` marks inference.

Most of `_global.c` is CRT and import glue. The udwm-specific parts are: the three exports (dwm.exe entry points), the DLL entry and process heap, the MIL/dwmredir import thunks, the instrumentation layer (`MilInstrumentationCheckHR` family), the colour and region helpers, a D3DX-style math library, registry and settings readers, and the telemetry/window helpers.

---

## 1. Exports (ordinals 101, 102, 103) and DLL entry

`exports.txt` lists the three exports by ordinal only (no names). Names below come from the PDB symbols applied in IDA; addresses match exactly.

| Ord | Address | Signature (recovered) | Behaviour |
|-----|---------|-----------------------|-----------|
| 101 | `0x7FF72FB8DE0` | `HRESULT DwmClientStartup(const StartupInfo *startup, CompositionInfo *composition)` | Process-wide start of the desktop manager. Steps: (1) one-time init of the static error lists at `0x7FF72FEA110`: `dword_EA110 = 0x80070032 (ERROR_NOT_SUPPORTED)`, `dword_EA114 = 0x88980701`, flag bit 0 of `dword_7FF72FE90B0`. (2) `EnterCriticalSection(&CDesktopManager::s_csDwmInstance)`. (3) If `CDesktopManager::IsFeatureEnabled(3)` is true: `DwmVersionCheck(0x1EB79ED4)` (fail → instrumentation line 0x4C = 76, return error); else `CDesktopManager::Create(startup, composition, &g_pdmInstance)` (fail → line 0x4F = 79). (4) `LeaveCriticalSection`. Return value starts as `0x80070032`, so if the feature is **not** enabled the export returns `ERROR_NOT_SUPPORTED`; on success it returns `S_OK`. Instrumentation uses flags 5 with the list at `0x7FF72FEA110` (2 entries). `/src` returns `ERROR_ALREADY_INITIALIZED` when an instance already exists (`udwm.md` §16.10). |
| 102 | `0x7FF72FBFD10` | `HRESULT DwmClientNotifyRedirectionShutdown(void)` | `EnterCriticalSection`; `return CDesktopManager::NotifyRedirectionShutdown(g_pdmInstance)`; `LeaveCriticalSection`. No NULL check on `g_pdmInstance` (`/src` returns S_OK without an instance, `udwm.md` §16.10). |
| 103 | `0x7FF72FC002C` | `HRESULT DwmClientShutdown(void)` | `EnterCriticalSection`; if `g_pdmInstance`: `CBaseObject::Release(g_pdmInstance)` and set it to NULL; `LeaveCriticalSection`; return `S_OK` (always 0). |
| entry | `0x7FF72FBA444` | `BOOL _DllMainStartup(HINSTANCE, DWORD reason, LPVOID reserved)` | The real PE entry point (named `_DllMainStartup` in `exports.txt`). See section 2. |

Lifetime: `DwmClientStartup` creates the singleton `g_pdmInstance` with refcount 1 (owned by the module); `DwmClientShutdown` releases it. Both are serialised by `CDesktopManager::s_csDwmInstance`.

## 2. DLL entry, CRT startup and process heap

| Address | Function | Notes |
|---------|----------|-------|
| `0x7FF72FBA444` | `DllMainStartup` | Attach (1): `++avalonutil_proc_attached`; `AvCreateProcessHeap()` (fail → return FALSE); `DllMainCRTStartup(hinst, 1)`. Detach (0): if `!g_fAlwaysDetach && lpReserved` (process termination) return TRUE without work; else if `avalonutil_proc_attached > 0`: decrement, `DllMainCRTStartup(hinst, 0)`, `AvDestroyProcessHeap()`. Reasons 2/3: `DllMainCRTStartup`. Reasons > 3: return TRUE. |
| `0x7FF72FBA4B8` | `DllMainCRTStartup` | On attach calls `_security_init_cookie()`, then `_DllMainCRTStartup`. |
| `0x7FF72FBA500` | `_DllMainCRTStartup` (CRT) | Standard MSVC per-module dllmain: `CRT_INIT` on attach, user `DllMain`, `CRT_INIT` on detach. |
| `0x7FF72FBA5C4` | `DllMain` | Attach: `g_hInstance = hinst`; `DisableThreadLibraryCalls`; `McGenEventRegister(Microsoft_Windows_Dwm_Udwm_Provider, McGenControlCallbackV2, &ctx, &UdwmHandle)`. Detach: `McGenEventUnregister`. Returns TRUE. |
| `0x7FF72FBA618` | `McGenEventRegister` | If `UdwmHandle` already set return 0, else `EtwEventRegister`. |
| `0x7FF72FBA660` | `McGenControlCallbackV2` | Manifest-generated ETW enable callback: on enable copies level/keyword into the provider context (`+16`, `+24`, `+36`, `+40`); on disable clears them. |
| `0x7FF72FD8FC0` | `McGenEventUnregister` | `EtwEventUnregister(UdwmHandle)`; zero the handle. |
| `0x7FF72FBA240` | `AvCreateProcessHeap` | `g_hProcessHeap = GetProcessHeap()`; `WPF::g_pProcessHeap = HeapAlloc(…, 8)` with vptr `WPF::ProcessHeapImpl::vftable`; return E_OUTOFMEMORY (0x8007000E) if the alloc fails. See `WPF.md`. |
| `0x7FF72FDEB70` | `AvDestroyProcessHeap` | Calls the heap's scalar deleting destructor with flags 0, `HeapFree`s the heap object, and clears `g_pProcessHeap` and `g_hProcessHeap`. |
| `0x7FF72FBA2A0` | `pre_c_init` | `malloc(0x100)` for the CRT atexit table (`_onexitbegin = _onexitend = ptr`). |
| `0x7FF72FBA2D8` | `_security_init_cookie` | Standard MSVC `/GS` cookie setup (time, pid, tid, tick, QPC; default cookie `0x2B992DDFA232`). Boilerplate. |
| `0x7FF72FBA77C` | `CRT_INIT` | Standard per-module CRT init/term: `_native_startup_lock` spin, `_xi_a..._xi_z` C initialisers (includes `_dynamic_initializer_for__g_DwmWinSqmInstance__`), `_xc_a.._xc_z` terminators, TLS init callback, and the atexit drain on detach. |
| `0x7FF72FBA6BC` | `atexit` | `onexit_0(f) != 0 ? 0 : -1`. |
| `0x7FF72FBA6DC` | `onexit_0` | `_onexit` if the table is `-1`, otherwise `__dllonexit` under `_lock`/`_unlock`. |
| `0x7FF72FBA87C` | `_initterm_0` | Thunk to `_initterm`. |
| `0x7FF72FDE99C` | `_delayLoadHelper2` | Standard delay-load helper (`LoadLibraryExA`, `GetProcAddress`, `DelayLoadFailureHook`); caches module handles in `__hmod__ole32_dll`, `__hmod__OLEAUT32_dll`, `__hmod__OLEACC_dll`, `__hmod__COMCTL32_dll` (`0x7FF72FE9B78..9B90`). |
| `0x7FF72FA8F40` / `0x7FF72FA8F54` | `GpMalloc(_, cb)` / `GpFree(p)` | `Alloc(cb)` / `Free(p)` on the process heap (vtable +0x08 / +0x20). Used for region buffers. |

## 3. MIL (dwmcore) and dwmredir import thunks

These are one-line thunks to `__imp_` imports. Recovered signatures (from their use in `CResource`, `ResourceHelper`, `CMagnifier`, `CDesktopManager`, etc.):

| Address | Import | Recovered signature |
|---------|--------|---------------------|
| `0x7FF72FA11CC` | `MilChannel_CommitChannel` | `HRESULT (MIL_CHANNEL *ch)` |
| `0x7FF72FA2BC4` | `MilResource_SendCommand` | `HRESULT (void *cmd, UINT cbCmd, MIL_CHANNEL *ch)` |
| `0x7FF72FA2C74` | `MilResource_ReleaseOnChannel` | `HRESULT (MIL_CHANNEL *ch, UINT handle, INT *pOut)` (third arg is always NULL) |
| `0x7FF72FA2C80` | `MilChannel_BeginCommand` | `HRESULT (MIL_CHANNEL *ch, void *cmdHeader, UINT cbHeader, UINT cbPayload)` |
| `0x7FF72FA2C8C` | `MilChannel_AppendCommandData` | `HRESULT (MIL_CHANNEL *ch, void *data, UINT cb)` |
| `0x7FF72FA2C98` | `MilChannel_EndCommand` | `HRESULT (MIL_CHANNEL *ch)` |
| `0x7FF72FA2CC0` | `MilResource_CreateOrAddRefOnChannel` | `HRESULT (MIL_CHANNEL *ch, MIL_RESOURCE_TYPE type, UINT *pHandle)` (type 0 = add ref to existing handle, guess) |
| `0x7FF72FB2744` | `MilResource_SendCommandBitmapSource` | `HRESULT (UINT handle, IMILBitmapSource *src, INT w, INT h, MIL_CHANNEL *ch)` (called with `1, 1` in `CBitmapSource`) |
| `0x7FF72FB6CE0` | `MilConnection_CreateChannel` | `HRESULT (HMIL_CONNECTION *conn, MIL_CHANNEL *parent, MIL_CHANNEL **out)` |
| `0x7FF72FB6CEC` | `MilChannel_GetMarshalType` | `HRESULT (MIL_CHANNEL *ch, MilMarshalType::Enum *out)` |
| `0x7FF72FC02A4` | `MilConnection_DestroyChannel` | `HRESULT (MIL_CHANNEL *ch)` |
| `0x7FF72FE0D38` | `MilChannel_SendSyncCommand` | `HRESULT (const void *cmd, UINT cb, MIL_CHANNEL *ch, MIL_MESSAGE *reply, UINT timeout)` (called with timeout 0x3C, `CMagnifier.c:690`) |
| `0x7FF72FE0D44` | `MilChannel_FreeSyncCommandReplay` | `HRESULT (MIL_CHANNEL *ch, MIL_MESSAGE *msg, UINT)` |
| `0x7FF72FB5D7C` | `DwmRedirectionManagerSetClientRenderTarget` | `HRESULT (MIL_CHANNEL *ch, UINT target)` |
| `0x7FF72FB6CF8` | `DwmRedirectionManagerInitialize` | `HRESULT (CompositionInfo*, IDwmRedirectionClient*, int (*)(const MIL_MESSAGE*), IDwmRedirectionManager **out)` |
| `0x7FF72FB6D04` | `DwmRedirectionManagerSetClientChannel` | `void (MIL_CHANNEL *ch)` |
| `0x7FF72FB6D10` | `DwmVersionCheck` | `HRESULT (UINT version)` (called with `0x1EB79ED4`) |
| `0x7FF72FE0D50` | `DwmRedirectionManagerShutdown` | `HRESULT (void)` |
| `0x7FF72FB6D1C` | `WICCreateImagingFactory_Proxy` | thunk (`WICCreateImagingFactory_Proxy(566, …)` in `CDesktopManager`) |

Full command layouts and resource-type IDs: see `udwm.md` §5 and `ResourceHelper.md`.

Other imports used directly (one line each in the file): `WinSqmAddToStream_0` (`0x7FF72FA28EC`, 6-arg thunk), `WinSqmIncrementDWORD_0` (`0x7FF72FE0A90`), `WinSqmIsOptedIn_0` (`0x7FF72FBAAAC`), `SLGetWindowsInformationDWORD_0` (`0x7FF72FBAA84`), `RegGetValueW`/`RegOpenKeyExW`/`RegQueryValueExW`/`RegCreateKeyExW`/`RegSetValueExW` (direct imports), `GetPropW` (window properties), `EtwEventWrite`/`EtwEventRegister`/`EtwEventUnregister`, `LoadLibraryExA_0` / `GetProcAddress_0` / `FreeLibrary_0`, `GetLastError_0`, `SysAllocString_0`, `VariantInit_0`, `LresultFromObject_0`, `AccessibleObjectFromWindow_0`, `LoadIconWithScaleDown` (delay-loaded).

## 4. Instrumentation (MilInstrumentation*, stack capture, OOM classification, asserts)

This is the error-reporting layer used by every `if (hr < 0) MilInstrumentationCheckHR(5, 0, 0, hr, <line>)` in the project. The second-to-last argument is the **original source line** of the failing statement, which is useful as a stable error ID.

**`void MilInstrumentationCheckHR(ULONG flags, const LONG *list, UINT count, LONG hr, UINT line)`** — `0x7FF72FDEDF0`
- Callers check `hr < 0` first. Almost every call uses `flags = 5` (1 = debugger break, 4 = stack capture), `list = NULL`, `count = 0`, i.e. the default list.
- Default list `unk_7FF72FEA498` (9 DWORDs): `0x8007000E` (static, read with `peek.py`), then, written lazily by the first call (guard `dword_7FF72FECD5C` bit 0), `0x8007000E`, `0x80070008`, `0x800705AA`, `0x800705AF`, `0xD000009A`, `0xD000012D`, `0xD0000017`, `0xD0000044`. This is the same set as `IsOOM`'s list (`E_OUTOFMEMORY` and `HRESULT_FROM_WIN32(ERROR_OUTOFMEMORY)` are both `0x8007000E`). So by default only out-of-memory codes are ignored (and get a stack capture when `flags & 4`); every other failure goes to `MilInstrumentationHandleFailure`.
- Logic: if `flags & 0x10` and the code is OOM (`IsOOM`), go to failure. If `!(flags & 2)`: a code in the list is **ignored** (optional stack capture if `flags & 4`), any other code is a failure. If `flags & 2` (inverted): a code in the list is a failure, others ignored.
- Failure → `MilInstrumentationHandleFailure(1, hr, flags, line)`.
- Caller variations: `flags = 1` with a one-element list `&dword_7FF72FE4EB0` (benign code `0x80070002`, `ERROR_FILE_NOT_FOUND`, read with `peek.py`) in the colorization registry readers; `flags = 5` with list `&dword_7FF72FEA110` (2 entries: `0x80070032`, `0x88980701`) in `DwmClientStartup`.

**`void MilInstrumentationHandleFailure(UINT cat, LONG hr, ULONG flags, UINT line)`** — `0x7FF72FDED68`
- `flags & 4`: `DoStackCapture(2, hr, line)`.
- `flags & 0x10` and `IsOOM(hr)` and no debugger: `ExitProcess(hr)`.
- `flags & 1`: `MilInstrumentationBreak(flags)`.

**`bool IsHRInList(LONG hr, const LONG *list, UINT n)`** — `0x7FF72FDEDCC`: linear search.

**`bool IsOOM(LONG hr)`** — `0x7FF72FDEFFC`: membership in the 9-entry OOM list at `unk_7FF72FEA4C0` (`dword_EA4C0` static, `EA4C4..EA4E0` set on first use, guard `dword_7FF72FECD58` bit 0).

**`void DoStackCapture(UINT skip, LONG hr, UINT line)`** — `0x7FF72FDEC90`; **`DoStackCapture(LONG hr, UINT line)`** — `0x7FF72FDED54` (skip 0)
- Ring buffer `g_StackCaptureFrames` (256 records × 40 bytes = 10240 bytes; `g_nCurrentStackCaptureIndex` is the index, advanced with `InterlockedCompareExchange`, masked to a byte). Record: `DWORD hr`, `DWORD threadId`, `DWORD line`, `DWORD (unused)`, `QWORD frame[3]` from `RtlCaptureStackBackTrace(skip + 1, 3, …)`. If no frames: fill 18 bytes with 0xE0.
- `EnsureStackCaptureRegisteredWithWER` (`0x7FF72FDEC20`, once via `dword_7FF72FECD4C`): `WerRegisterMemoryBlock(g_StackCaptureFrames, 10240)` and `WerRegisterMemoryBlock(&g_nCurrentStackCaptureIndex, 4)`, found via `GetProcAddress(kernel32, "WerRegisterMemoryBlock")`.

**`void MilInstrumentationBreak(char flags)`** — `0x7FF72FDF38C`: if `BreakForInstrumentation()` and (`!(flags & 8)` or kernel debugger present or (no user debugger and kernel debugger enabled)) → `AssertW("Unexpected HRESULT in MilInstrumentation* caller", 0, "MilInstrumentationBreak", "d:\\w7rtm\\windows\\dwm\\shared\\util\\utillib\\debugbreak.cpp", 0xDE)`.

**`bool BreakForInstrumentation(void)`** — `0x7FF72FDF340`: false if `g_fDisableInstrumentationBreaks`; otherwise reads `HKLM\Software\Microsoft\Avalon.Graphics\DisableInstrumentationBreaking` (DWORD via `RegGetHKLMDword`); returns true only when the value exists and equals 0.

**`bool RegGetDword(HKEY, const WCHAR *unused, DWORD *out)`** — `0x7FF72FDF3F0`: `RegQueryValueExW(key, L"DisableInstrumentationBreaking", …)`, returns `type == REG_DWORD`. **`RegGetHKLMDword`** — `0x7FF72FDF458`: opens `HKLM\Software\Microsoft\Avalon.Graphics` (`KEY_READ` = 0x20019) and calls `RegGetDword`.

**`void AssertW(const WCHAR *expr, const WCHAR *a2, const WCHAR *func, const WCHAR *file, ULONG line)`** — `0x7FF72FDF14C`: `DbgPrintEx` banner (`"\n*** Assertion failed: %ls%ls%ls\n***   %s%ls%sSource: \`%ls:%ld\`\n\n"`), kernel debugger check, `DbgPrompt` with the bgpt menu (go, break, terminate process/thread), `__debugbreak` if no kernel debugger. Used by `CMagnifier` and `CWindowList`.

**`bool IsKernelDebuggerEnabled(void)`** — `0x7FF72FDF08C`: `NtQuerySystemInformation(SystemKernelDebuggerInformation = 35, …)`, cached in `byte_ECD50` (valid) / `byte_ECD54` (value). **`bool IsKernelDebuggerPresent(void)`** — `0x7FF72FDF0DC`: same query with cache bytes `byte_EA4E4` (enabled) / `byte_EA4E5` (not present).

**`LONG CheckGUIHandleQuota(DWORD type, LONG hrExceeded, LONG hrOk)`** — `0x7FF72FDEF10` (callers pass `(0, E_OUTOFMEMORY, 0x88980003)`): `GetGuiResources(GetCurrentProcess(), 0)`; `g_GUIHandleQuota` is lazily read from `HKLM\Software\Microsoft\Windows NT\CurrentVersion\Windows` (value name is the wide string in `lpValueName`, not resolved here) with default 10000, and the effective quota is `q - q/8`. Returns `E_OUTOFMEMORY` when the count is at or above the quota, otherwise `0x88980003`. Both returns are hard-coded (asm 0x7FF72FDEF20/0x7FF72FDEFE0): the 2nd and 3rd parameters are **ignored** (every caller passes `E_OUTOFMEMORY` and `0x88980003` anyway; Hex-Rays shows the latter as decimal `-2003304445` in `CTopLevelWindow`). The value name is `L"GDIProcessHandleQuota"` (`lpValueName` @ 0x7FF72FEA3F0 → 0x7FF72FE4A18), REG_DWORD, under `HKLM\Software\Microsoft\Windows NT\CurrentVersion\Windows`. Values of 0 or a non-DWORD type keep the default 10000. Every caller uses it the same way, after a GDI call fails:
```c
DWORD e = GetLastError();
HRESULT hr = HRESULT_FROM_WIN32(e);              // (e & 0xFFFF) | 0x80070000, or e itself if <= 0
if (SUCCEEDED(hr))                               // the call failed but left no error code
    hr = CheckGUIHandleQuota(0, E_OUTOFMEMORY, ...);   // OOM if near the GDI quota, else 0x88980003
```
So both results are failures; `0x88980003` isn't a success sentinel.

Diagnostic line-number table for the instrumentation calls in this file: 41, 42, 57, 69, 95, 103, 107, 115 (`UpdateGeometryFromRegionData`); 76, 79 (`DwmClientStartup`); 183 (`DwmpLoadColorizationParameter`); 216, 224, 235-241 (`DwmpReadColorizationParameters`); 115, 127-135 (`DwmpPersistColorizationParameters`); 88 (`DwmpSaveColorizationParameter`); 283, 287 (`HideWindow`); 405 etc. in `DynArrayImpl`.

## 5. ETW (manifest and template event writers)

| Address | Function | Notes |
|---------|----------|-------|
| `0x7FF72FD0F3C` | `TemplateEventDescriptor(a1, descriptor, …, a5, a6)` | `EtwEventWrite(UdwmHandle, descriptor, 0, 0, a5, a6)`; generic. |
| `0x7FF72FC28BC` | `Template_q(a1, a2, int v)` | `EtwEventWrite(UdwmHandle, &PerfTrack_UdwmLivePreviewAnimation_FirstFrameFinished_Info, 1, …)` with one DWORD. |
| `0x7FF72FD12BC` | `Template_qp(a1, descriptor, int v, …)` | Two-field event (DWORD + pointer). |
| `0x7FF72FD1C5C` | `Template_qqqgg(a1, a2, int a3, int a4, int a5, __int64 a6, __int64 a7)` | `UdwmStartup_Info`, 5 fields. |
| `0x7FF72FDB274` | `Template_p(a1, descriptor, __int64 v)` | One pointer-sized field. |
| `0x7FF72FDDC6C` | `Template_dddd(a1, a2, int a3, int a4, __int64 a5, __int64 a6)` | `UdwmGlassSheetAnimation_End`, 4 fields. |

Descriptors and provider data are in `.rdata` (`Microsoft_Windows_Dwm_Udwm_Provider` at `0x7FF72FE3EB8`, `UdwmStartup_Info` `0x7FF72FE43B8`, `UdwmGlassSheetAnimation_End` `0x7FF72FE44C8`, `PerfTrack_UdwmLivePreviewAnimation_FirstFrameFinished_Info` `0x7FF72FE4358`, and about 25 more `Udwm*_Info`/`_Start`/`_Stop` descriptors at `0x7FF72FE43C8..0x7FF72FE4508`).

## 6. Geometry, region and rectangle helpers

| Address | Function | Behaviour |
|---------|----------|-----------|
| `0x7FF72FA90C0` | `UpdateGeometryFromRegionData(MIL_CHANNEL *ch, const RGNDATA *rgn, UINT handle)` → HRESULT | Sends a complete region as a MIL **path geometry** (WPF's `MilPathGeometry` serialization) with command `0x8A` (138) on `handle` (16-byte command header `{138, handle, 0, payloadSize}`). Payload, `payloadSize = 104*n + 48`: **(1)** `MIL_PATHGEOMETRY` (48 B): `{UINT Size = payloadSize; UINT Flags = 0x12; MilRectD Bounds = rcBound as doubles (L, T, R, B); UINT FigureCount = nCount; UINT pad}`. **(2)** for each RGNDATA rect, one closed figure of 104 B: `MIL_PATHFIGURE` (40 B) `{UINT BackSize = size of the previous figure (0 for the first, then 104); UINT Flags = 0x1C; UINT Count = 1 (segments); UINT Size = 104; MilPoint2D StartPoint = (left, top); UINT OffsetToLastSegment = 40; UINT pad}`, then `MIL_SEGMENT_POLY` (16 B) `{UINT Type = 5 (PolyLine); UINT Flags = 0; UINT BackSize = 0; UINT Count = 3}`, then 3 `MilPoint2D` (48 B): `(right, top), (right, bottom), (left, bottom)`. Each rect is a closed 4-point polygon, start point plus three polyline points (confirmed in the asm, 0x7FF72FA91F3: rect = `[rgn+0x20 + 16*i]`). Flag values match WPF's milcore enums (`MilPathGeometryFlags` 0x12 = BoundsValid\|IsRegionData, `MilPathFigureFlags` 0x1C = IsClosed\|IsFillable\|IsRectangleData); those names come from WPF and are unverified here. Overflow returns `0x80070216`. `EndCommand` is always called once `BeginCommand` succeeded. |
| `0x7FF72FAE190` | `GetNineGridRect<int, MilPointAndSizeL>(const NineGridCell &idx, const int *xs, const int *ys, MilPointAndSizeL *out)` | `idx = {x0, x1, y0, y1}` indices into the boundary arrays; `out = {x0, y0, x1-x0, y1-y0}`; returns `idx[3]`. |
| `0x7FF72FC367C` | `IntersectRectT<MilPointAndSizeL>(out, a, b)` | Intersect two point+size rects; returns 1 if non-empty, else zeroes `out` and returns 0. |
| `0x7FF72FB3058` | `ClipRectAndSimilarRect<float,double>(const RECT &rc, TypedRect_WH<float> &r, TypedRect_WH<double> &s)` | Clips `r` (float x,y,w,h) to `rc` and applies the same fractional clip to `s`. Only when `r.w > 0 && r.h > 0`. |
| `0x7FF72FBE1C0` | `ClipRectAndSimilarRect<double,float>(…)` | Same, with the double rect as the primary. |
| `0x7FF72FC4328` | `ContainsRect(const RECT &a, const RECT &b)` | `a` contains `b` (inclusive). |
| `0x7FF72FDB17C` | `PixelAligningFactor(double scale, int n, double *whole, double *factor)` | `v = n*scale`; `whole = modf(v)`; if the fraction is non-zero, `whole += 1` and `fraction = 1 - frac`; `*factor = fraction / v`; **returns** `whole / n` in xmm0 (the pixel-aligned scale; Hex-Rays shows `void`, asm 0x7FF72FDB20E). Used by `CWindowData::EstablishPixelAlignedScale`. |
| `0x7FF72FD222C` | `GetMonitorToWorldTransform(D2DVector2 *offs, D2DVector2 *scale, const MilPointAndSizeD *m)` | `offs = (-m.x - m.w*0.5, -m.y - m.h*0.5)`; `scale = (1/m.w, -1/m.h)`. |
| `0x7FF72FD22B0` | `IsListEmptyOrSingle(const LIST_ENTRY *l)` | `l->Flink == l || l->Flink == l->Blink`. |
| `0x7FF72FD4A68` | `GetZFromZIndexFor2DView(float z)` | `z / 10000.0f`. |
| `0x7FF72FD2078` | `IntersectRayTriangle(ray origin, dir, const D2DVector3 tri[3], double *t, double *u, double *v)` | Möller-Trumbore ray/triangle test; returns hit flag and barycentric values. Used by `CFlip3D`. |
| `0x7FF72FB2AF0` | `CreateFormatConverterToPBGRA(IWICBitmapSource *src, IWICBitmap **out)` | WIC: `CreateFormatConverter` (factory vtable +0x50), `Initialize(src, GUID_WICPixelFormat32bppPBGRA, 0, 0, 0, 0)` (converter vtable +0x40), `CreateBitmapFromSource(conv, 2 = WICBitmapCacheOnLoad)` (factory vtable +0x90). Factory = `*(CDesktopManager + 0x80)`. Errors at lines 27, 36, 38, 39. |
| `0x7FF72FA61B8` / `0x7FF72FD5D50` / `0x7FF72FC3BC0` | `CGenericTableMap<…>::AllocTableData` / `CompareTableData` (for `CWindowData*`/`Flip3DWindow`, key at +0x18, and `LARGE_INTEGER`/`CThumbnailData`) | RTL generic-table callbacks; `CompareTableData` returns `0` (less), `1` (greater), `2` (equal). `AllocTableData` = `g_pProcessHeap->Alloc(size)`. COMDAT folding shares the bodies: `CWindowList`'s pointer-keyed tables (`+0xC8` pending sprite destroys, `+0x168` maximized windows) use `CGenericTableMap<HWND__*, CMagnifierControl::MagnifierTableElement>::CompareTableData` (0x7FF72FA61E0, unsigned compare of the pointer at element+0) and `FreeTableData` (0x7FF72FBBB00, `Free`), and the thumbnail table (`+0x110`) the `LARGE_INTEGER` compare (signed). `/src`: `src/CGenericTableMap.h`. |
| `0x7FF72FC3BB0`, `0x7FF72FC3C0C` | `operator<` / `operator==` for `LARGE_INTEGER` | 64-bit compares. |

## 7. Colour

| Address | Function | Behaviour |
|---------|----------|-----------|
| `0x7FF72FA3DC0` | `Unpremultiply(_D3DCOLORVALUE *c)` | If `a > 0`: `r/=a, g/=a, b/=a`. |
| `0x7FF72FA3E00` | `Premultiply(_D3DCOLORVALUE *c)` | `r*=a, g*=a, b*=a`. |
| `0x7FF72FA3FCC` | `PacksRGBColor(const float rgba[4], BYTE out[4])` | Output is BGRA bytes: `out[0]=B, out[1]=G, out[2]=R, out[3]=A`; each `floor(x*255+0.5)` clamped at 255 (no lower clamp). |
| `0x7FF72FA4314` | `NormalizesRGBColor(const BYTE in[4], float out[4])` | Inverse of the above: input BGRA, output RGBA floats `/255`. |
| `0x7FF72FA46A0` | `sRGBColorToscRGBColor(const float src[4], float dst[4])` | Per channel: `GammaLUT_sRGB_to_scRGB[round(v*255)] / 255`; alpha copied. |
| `0x7FF72FE06F8` | `DwmpCalculateColorizationColor(const int p[7], DWORD *out)` | Builds the glass colour (AARRGGBB). `p[0]` = ColorizationColor (BGRA), `p[1]` = Afterglow (BGRA), `p[2]` = ColorBalance/100, `p[3]` = AfterglowBalance/100, `p[4]` = BlurBalance/100. Luma = `0.2126 R + 0.7152 G + 0.0722 B` (floats as written in the pseudocode). Alpha = `clamp(1 - p[3]/100 - p[4]/100)`, channels = `Afterglow * luma * p[3]*p[2] + ColorBase * p[2]` per channel. |
| `0x7FF72FB8758` | `DwmpReadColorizationParameters(int p[7])` | Reads HKCU `Software\Microsoft\Windows\DWM` values: `ColorizationColor`→`p[0]`, `ColorizationAfterglow`→`p[1]`, `ColorizationColorBalance`→`p[2]`, `ColorizationAfterglowBalance`→`p[3]`, `ColorizationBlurBalance`→`p[4]`, `ColorizationGlassReflectionIntensity`→`p[5]`, `ColorizationOpaqueBlend`→`p[6]`. Lines 216/224/235-241. |
| `0x7FF72FB8914` | `DwmpLoadColorizationParameter(HKEY, name, DWORD *out)` | `RegQueryValueExW` with a 4-byte buffer; on failure instrumentation with the benign list. |
| `0x7FF72FE04D0` | `DwmpSaveColorizationParameter(HKEY, name, DWORD v)` | `RegSetValueExW(REG_DWORD)`; line 88 on failure. |
| `0x7FF72FE0530` | `DwmpPersistColorizationParameters(const int p[7])` | Opens HKCU DWM key for write (`RegCreateKeyExW`, `KEY_WRITE`), writes the seven values in the same order as the reader; lines 115, 127-135. |

## 8. Math (D2DMatrix / D2DVector / D2DQuaternion / D3DX-style)

Matrices are `D2DMatrix` = 16 floats, row-major with translation in `[12..14]` (D3DX convention). Vectors: `D2DVector2` (8 bytes), `D2DVector3` (12 bytes), `D2DQuaternion` (x, y, z, w floats). Each helper returns its output pointer.

| Address | Function | Behaviour |
|---------|----------|-----------|
| `0x7FF72FBC25C` | `D2DMatrixIdentity(M)` | Identity. |
| `0x7FF72FAD418` | `D2DMatrixTranslation(M, x, y, z)` | Identity with `[12]=x, [13]=y, [14]=z`. |
| `0x7FF72FAC950` | `D2DMatrixScaling(M, sx, sy, sz)` | `[0]=sx, [5]=sy, [10]=sz`, rest identity. |
| `0x7FF72FE0208` | `D2DMatrixRotationZ(M, a)` | `[0]=cos, [1]=sin, [4]=-sin, [5]=cos`. |
| `0x7FF72FAC9C8` | `D2DMatrixRotationQuaternion(M, q)` | Standard quaternion → 3x3 (rest identity). |
| `0x7FF72FAC998` | `D2DMatrixRotationYawPitchRoll(M, yaw, pitch, roll)` | Quaternion from `D3DXQuaternionRotationYawPitchRoll`, then rotation. |
| `0x7FF72FAC28C` | `D3DXQuaternionRotationYawPitchRoll(q, yaw, pitch, roll)` | Standard half-angle formulas (x, y, z, w). |
| `0x7FF72FAD018` | `D2DMatrixMultiply(out, a, b)` | `out = a × b` (row-major; a temporary if `out` aliases an input). |
| `0x7FF72FDFC14` | `D2DMatrixInverse(out, float *det?, M)` | Cofactor inverse; returns NULL if `det == 0` or non-finite (the determinant output is not visible in the pseudocode). |
| `0x7FF72FABE34` | `D2DMatrixPerspectiveRH(M, w, h, zn, zf)` | D3DXMatrixPerspectiveRH: `[0]=2zn/w, [5]=2zn/h, [10]=zf/(zn-zf), [11]=-1, [14]=zn·zf/(zn-zf)`. |
| `0x7FF72FAC120` | `D2DMatrixLookAtRH(M, eye, at, up)` | D3DXMatrixLookAtRH: z = normalise(eye-at), x = normalise(up×z), y = z×x; translation = -(dot(axis, eye)). |
| `0x7FF72FBD5D4` | `D3DXVec2TransformCoord(out, v, M)` | `x' = x·m0 + y·m4 + m12`, `y' = x·m1 + y·m5 + m13`, `w = x·m3 + y·m7 + m15`; divides by `w` if `|w-1| > 1.1920929e-7` (via `D2DVector2::operator/=`). |
| `0x7FF72FABD7C` | `D3DXVec3Cross(out, a, b)` | Cross product. |
| `0x7FF72FABDFC` | `D3DXVec3Subtract(out, a, b)` | `a - b`. |
| `0x7FF72FAC260` | `D3DXVec3Dot(a, b)` | Dot product (float). |
| `0x7FF72FACB30` | `D3DXVec3Normalize(out, v)` | If `\|lenSq-1\| > 1.1920929e-7`: if `lenSq <= 1.1754944e-38` → zero; else `v / sqrt(lenSq)`. |
| `0x7FF72FACB90` | `D3DXVec3LengthSq(v)` | Squared length. |
| `0x7FF72FDF624` | `D3DXVec3BaryCentric(out, a, b, c, f, g)` | `a + f(b-a) + g(c-a)`. |
| `0x7FF72FDF6B8` | `D3DXVec3TransformCoord(out, v, M)` | Homogeneous transform; divides by `w` when `|w-1| > eps`. |
| `0x7FF72FDF7CC` | `D3DXVec3TransformCoordArray(out, cOut, in, cIn, M, …)` | Loop over **4** points (the two count arguments are not used by the pseudocode; see open questions). |
| `0x7FF72FDFA38` | `D3DXVec3ProjectArray(out, n, in, stride, viewport, world, view, proj, flags)` | Builds a viewport matrix (`[0]=W/2, [5]=-H/2, [10]=maxZ-minZ, [12]=X+W/2, [13]=Y+H/2, [14]=minZ, [15]=CLivePreview::ms_opacityGlassSheet` (= 1.0f)), multiplies it with the combined world/view/proj (identity if none), then `TransformCoordArray`. |
| `0x7FF72FD2078` | `IntersectRayTriangle` | See section 6. |

## 9. Registry and system settings

| Address | Function | Behaviour |
|---------|----------|-----------|
| `0x7FF72FB897C` | `DwmRegGetPreferenceDword(const WCHAR *unused, DWORD *out)` | `ColorizationMaxPowerOpaqueBlend` from HKCU `Software\Microsoft\Windows\DWM`, falling back to HKLM. The first argument is unused. |
| `0x7FF72FB89D0` | `DwmRegGetDword(HKEY root, subkey, value, DWORD *out)` | `RegGetValueW(…, RRF_RT_REG_DWORD | RRF_ZEROONFAILURE = 0x20000010, …)`. |
| `0x7FF72FE032C` | `DwmRegGetPolicyDword(const WCHAR *value, DWORD *out)` | HKLM then HKCU `Software\Policies\Microsoft\Windows\DWM`. |
| `0x7FF72FE0290` | `DwmRegSetDword(HKEY, subkey, value, DWORD v)` | `RegCreateKeyExW(HKCU, DWM, KEY_WRITE)` + `RegSetValueExW("ColorizationMaxPowerOpaqueBlend", REG_DWORD)`; first three arguments are unused by the pseudocode. |
| `0x7FF72FD1EA8` | `ConvertHexStringToInt(const WCHAR *s, int *out)` | Parses hex digits, returns whether anything was consumed. |
| `0x7FF72FD1F34` / `0x7FF72FD1F7C` / `0x7FF72FD1FBC` | `Mirror_EnumUILanguagesProc` / `Mirror_IsUILanguageInstalled` / `IsBiDiLocalizedSystemEx` | Checks whether the default UI language is installed and BiDi-localised (`GetLocaleInfoW` flag 0x800 on `LOCALE_FONTSIGNATURE`-like field). Cached in `dword_ECD1C` and `word_ECD20`. |
| `0x7FF72FB6CD4` | `DwmGetPriorityClass(void)` | Returns `0x80` (`HIGH_PRIORITY_CLASS`); passed to `SetPriorityClass` in `CDesktopManager.c:1563-1565`. |
| `0x7FF72FE0390` | `DwmGetIdealIconicThumbnailSize(SIZE *out)` | Default 200×200, scaled by `LOGPIXELSX/Y`/96 via `MulDiv`, then fitted to the work area (`SPI_GETWORKAREA`) aspect ratio. Returns 1 on success. |
| `0x7FF72FA3230` | `WinSqmIsOptedIn_CachedInDwm(void)` | Caches `WinSqmIsOptedIn()` in `byte_9089` (valid flag `byte_908A`). |
| `0x7FF72FBAA50` | `SLGetHelper(const WCHAR *name)` | `SLGetWindowsInformationDWORD` ≥ 0 and value ≠ 0. Used for licensing/SKU checks in `CDesktopManager`. |
| `0x7FF72FDEF10` | `CheckGUIHandleQuota` | See section 4. |

## 10. Window, desktop and miscellaneous helpers

| Address | Function | Behaviour |
|---------|----------|-----------|
| `0x7FF72FA1CD0` | `SetMargin(_MARGINS *dst, int l, int r, int t, int b, const _MARGINS *clamp)` → bool | If `clamp` is set each requested margin is clamped to the matching `clamp` field; assigns each changed field; returns true if any field changed. |
| `0x7FF72FA1F38` | `SetMargin(_MARGINS *dst, const _MARGINS &req, const _MARGINS *clamp)` | Forwards to the above. |
| `0x7FF72FA6ADC` | `GetWindowThemeAttributes(HWND)` | `GetPropW(hwnd, MAKEINTATOM(0xA914))`. |
| `0x7FF72FC17EC` | `GetWindowMDIOwner(HWND)` | `GetPropW(hwnd, MAKEINTATOM(0xA91B))`. |
| `0x7FF72FD22D0` | `HideWindow(CWindowData *w)` → HRESULT | If `w->hwnd` is not the shell window (`*(desktop+0x2A0)->+0x1D8`), `CTopLevelWindow::ShowWindow(w->+0x120, 0)` and `CTopLevelWindow3D::ShowWindow(w->+0x128, 0, 0)`. Lines 283, 287. |
| `0x7FF72FD2364` | `RestoreWindow(CWindowData *w)` | If `w->+0x120`: `CTopLevelWindow::ShowWindow(w->+0x120, w->+0x1D0 & 1)`. |

## 11. Dynamic initialisers and atexit destructors

Static objects are constructed by the CRT (`_xi_` table, run from `CRT_INIT`) and destroyed by `atexit` handlers registered from the initialiser:

| Initialiser | Address | Action | atexit destructor | Address |
|-------------|---------|--------|-------------------|---------|
| `_dynamic_initializer_for__g_DwmWinSqmInstance__` | `0x7FF72FBA3FC` | `memset(g_DwmWinSqmInstance, 0, 0x500)`, `memset(unk_9648, 0, 0x500)`, clear `byte_9640`, `byte_9B48` | none | |
| `_dynamic_initializer_for__CDesktopManager::s_csDwmInstance__` | `0x7FF72FBA698` | `InitializeCriticalSection(&CDesktopManager::s_csDwmInstance)`; `atexit(...)` | `_dynamic_atexit_destructor_for__CDesktopManager::s_csDwmInstance__` `0x7FF72FE123C` → `DeleteCriticalSection` | |
| `_dynamic_initializer_for__CWindowIconic::s_rgpBitmapPendingImages__` | `0x7FF72FBA3C4` | `DynArrayImpl<0>::DynArrayImpl<0>(&s_rgpBitmapPendingImages, 0, 0)`; `atexit(...)` | `_dynamic_atexit_destructor_for__CWindowIconic::s_rgpBitmapPendingImages__` `0x7FF72FE1264` → `DynArrayImpl<0>::~DynArrayImpl<0>` | |
| `_dynamic_initializer_for__CTopLevelWindow::s_rgpwfWindowFrames__` | `0x7FF72FBA38C` | same pattern for `CTopLevelWindow::s_rgpwfWindowFrames` | `_dynamic_atexit_destructor_for__CTopLevelWindow::s_rgpwfWindowFrames__` `0x7FF72FE1250` | |

## 12. Deleting-destructor thunks (one line each)

Every `virtual … scalar/vector deleting destructor(uint flags)` in `_global.c` has the same body: call the class destructor, then if `flags & 1` free the block with `WPF::g_pProcessHeap->Free` (vtable +0x20). Addresses for the classes assigned to other groups: CResource `0x7FF72FA2D3C`; CDrawMesh2DInstruction `0x7FF72FA7750`; CTimeline\<uint\> `0x7FF72FA7B30`; CCachedVisualImageBrushResource `0x7FF72FACBBC`; CDrawScene3DInstruction `0x7FF72FACD70`; CSecondaryWindowRepresentation `0x7FF72FACDEC`; CDrawGeometryInstruction `0x7FF72FB4104`; CDrawImageInstruction `0x7FF72FB9CA0`; CCanvas `0x7FF72FBB060`; CClientArea `0x7FF72FBB0C0`; CGlassColorizationResources `0x7FF72FBB118`; CTopLevelWindow `0x7FF72FBB1C4`; CTopLevelMesh2DVisual `0x7FF72FBB480`; CTopLevelWindow3D `0x7FF72FBB598`; CDrawGlassInstruction `0x7FF72FBB620`; CMeshImage `0x7FF72FBB70C`; CButton `0x7FF72FBB7D4`; CMeshButton `0x7FF72FBB8E8`; CText `0x7FF72FBB988`; CImage `0x7FF72FBBC00`; CBitmapSource `0x7FF72FBBD38`; CDrawNineGridInstruction `0x7FF72FBBDB4`; CWindowSnapshot `0x7FF72FBF4F8`; CLivePreviewTimeline `0x7FF72FBFB40`; CDesktopManager `0x7FF72FC0070`; CFlip3D `0x7FF72FC02B0`; CLivePreview `0x7FF72FC04E4`; CFullScreenMagnifier `0x7FF72FC05F0`; CIconicBitmapRegistry `0x7FF72FC06F0`; CMagnifierControl `0x7FF72FC0770`; CWindowList `0x7FF72FC0860`; CThumbnailVisual `0x7FF72FC206C`; CVisual `0x7FF72FC3FE0`; CDrawVisualTreeInstruction `0x7FF72FC4430`; CDrawOcclusionRectangleInstruction `0x7FF72FD1D18`; CFlip3DAccessible `0x7FF72FD6AC8`; CMagnifier `0x7FF72FD7A28`; CMesh2DVisual `0x7FF72FD8FF0`; CPushTransformInstruction `0x7FF72FD92F8`; CRectangleInstruction `0x7FF72FD94A0`; VisualCollection `0x7FF72FDA200`; CWindowIconic `0x7FF72FDB2F8`; CAnimatedGlassSheet `0x7FF72FDC994`; CRippleEffect `0x7FF72FDDD10`; WPF::HeapBase `0x7FF72FDEB2C`.

## 13. Compiler, CRT and import boilerplate (one line each)

`memset_0`, `memcpy_0`, `memmove_0`, `memcmp_0`, `floor_0`, `floorf_0`, `ceilf_0`, `sqrt_0`, `sqrtf_0`, `sinf_0`, `cosf_0`: thunks to `msvcrt`. `_security_check_cookie`, `_report_gsfailure`, `__GSHandlerCheck*`, `_C_specific_handler_0`, `RtlVirtualUnwind_0`, `RtlLookupFunctionEntry_0`, `_XcptFilter_0`, `_amsg_exit_0`, `_purecall_0` (`0x7FF72FE0944`), `_ValidateImageBase`, `_FindPESection`, `_IsNonwritableInCurrentImage` (CRT dyn-TLS checks), `__imp_load_*` / `__tailMerge_*_dll` (delay-load stubs for ole32, OLEAUT32, OLEACC, COMCTL32), `nullsub_1`. All boilerplate.

## 14. Global variables

Addresses from `globals.txt`. "Writers/readers" list the functions in this file unless otherwise noted.

| Address | Name | Type | Meaning | Writers | Readers |
|---------|------|------|---------|---------|---------|
| `0x7FF72FE90C8` | `WPF::g_pProcessHeap` | `WPF::HeapBase *` | process heap object (8-byte ProcessHeapImpl) | `AvCreateProcessHeap`, `AvDestroyProcessHeap` | every allocation (vtable +0x08..+0x20) |
| `0x7FF72FE90F8` | `g_hProcessHeap` | `HANDLE` | `GetProcessHeap()` | `AvCreateProcessHeap`, `AvDestroyProcessHeap` | `ProcessHeapImpl` methods |
| `0x7FF72FE90D8` | `g_hInstance` | `HINSTANCE` | udwm module handle | `DllMain` (attach) | — |
| `0x7FF72FE90E0` | `g_pdmInstance` | `CDesktopManager *` | owned desktop manager (refcount) | `DwmClientStartup` via `CDesktopManager::Create` (`&g_pdmInstance`); cleared by `DwmClientShutdown` | `DwmClientNotifyRedirectionShutdown`, `DwmClientShutdown` |
| `0x7FF72FE90D0` | `CDesktopManager::s_pDesktopManagerInstance` | `CDesktopManager *` (static) | the desktop manager used by all helpers (channel at `+0x20`, WIC factory at `+0x80`) | `CDesktopManager` ctor (`CDesktopManager.c:1425`), cleared at `CDesktopManager.c:2578` | `ResourceHelper`, `CreateFormatConverterToPBGRA`, `CDwmWinSqm` (`+0x290..+0x324`), `HideWindow`, many classes |
| `0x7FF72FEA190` | `CDesktopManager::s_csDwmInstance` | `CDwmCS` (CRITICAL_SECTION) | serialises the `DwmClient*` exports | `_dynamic_initializer_for__CDesktopManager…` | exports 101-103 |
| `0x7FF72FE9140` | `g_DwmWinSqmInstance` | `CDwmWinSqm` (0xA38 bytes) | telemetry state | `_dynamic_initializer_for__g_DwmWinSqmInstance__`, `CDwmWinSqm` methods | `CDwmWinSqm`, `CWindowList`, `CFlip3D` (passes `&g_DwmWinSqmInstance` as `this`) |
| `0x7FF72FE9B78`..`0x7FF72FE9B90` | `__hmod__ole32_dll`, `__hmod__OLEAUT32_dll`, `__hmod__OLEACC_dll`, `__hmod__COMCTL32_dll` | `HMODULE` | delay-load caches | `_delayLoadHelper2` | `_delayLoadHelper2` |
| `0x7FF72FE9098` | `avalonutil_proc_attached` | `int` | process-attach nesting count | `DllMainStartup` | `DllMainStartup` |
| `0x7FF72FE90B8` / `0x7FF72FE90C0` | `__security_cookie` / `__security_cookie_complement` | `uintptr_t` | `/GS` cookie | `_security_init_cookie` | `_security_check_cookie`, `_report_gsfailure` |
| `0x7FF72FE9100` / `0x7FF72FE9108` | `_onexitend` / `_onexitbegin` | `void **` | CRT atexit table | `pre_c_init`, `onexit_0`, `CRT_INIT` | `CRT_INIT` |
| `0x7FF72FE9080`, `0x7FF72FE908C`, `0x7FF72FE90B4`, `0x7FF72FE9090` | `__native_startup_lock`, `__native_dllmain_reason`, `__native_startup_state`, (CRT counter) | CRT | per-module CRT startup state | `CRT_INIT`, `_DllMainCRTStartup` | same |
| `0x7FF72FEA240` / `0x7FF72FEA248` | `_pRawDllMain` / `__dyn_tls_init_callback` | function pointers | CRT hooks | CRT | `_DllMainCRTStartup`, `CRT_INIT` |
| `0x7FF72FEA1B8` | `Microsoft_Windows_Dwm_Udwm_Provider_Context` | ETW context | enable state | `McGenControlCallbackV2` | `Template_*` |
| `0x7FF72FEA1E8` | `Microsoft_Windows_Dwm_UdwmHandle` | `REGHANDLE` | ETW provider handle | `McGenEventRegister` / `McGenEventUnregister` | `Template_*`, `CFlip3D`, others |
| `0x7FF72FE3EB8` | `Microsoft_Windows_Dwm_Udwm_Provider` | GUID (rdata) | provider GUID | — | `McGenEventRegister` |
| `0x7FF72FEA3E4` | `g_nCurrentStackCaptureIndex` | `volatile LONG` | stack capture ring index | `DoStackCapture` (interlocked) | `DoStackCapture`, WER registration |
| `0x7FF72FEA500` | `g_StackCaptureFrames` | 256 × 40-byte records | stack capture ring | `DoStackCapture` | WER (`WerRegisterMemoryBlock`) |
| `0x7FF72FEA3E8` | `g_GUIHandleQuota` | `DWORD` | GDI/USER quota (0 = unset) | `CheckGUIHandleQuota` (lazily) | `CheckGUIHandleQuota` |
| `0x7FF72FEA3F0` | `lpValueName` | `LPCWSTR` | registry value name for the quota (not resolved here) | — | `CheckGUIHandleQuota` |
| `0x7FF72FEA4F0` | `g_fDisableInstrumentationBreaks` | `bool` | disables breaks | — | `BreakForInstrumentation` |
| `0x7FF72FECD00` | `g_fAlwaysDetach` | `BOOL` | detach even when `lpReserved` is set | — | `DllMainStartup` |
| `0x7FF72FEA110` / `0x7FF72FEA114` | (DwmClientStartup ignore list) | `LONG[2]` | `0x80070032`, `0x88980701` | `DwmClientStartup` (one-time) | `MilInstrumentationCheckHR` |
| `0x7FF72FEA498`..`0x7FF72FEA4B8` | (default ignore list) | `LONG[9]` | benign / OOM HRESULTs | `MilInstrumentationCheckHR` (lazy; guard `dword_ECD5C`) | `MilInstrumentationCheckHR` |
| `0x7FF72FEA4C0`..`0x7FF72FEA4E0` | (OOM list) | `LONG[9]` | OOM classification | `IsOOM` (lazy; guard `dword_ECD58`) | `IsOOM` |
| `0x7FF72FECD50` / `0x7FF72FECD54` | kernel-debugger cache | `BYTE` | cache valid / value | `IsKernelDebuggerEnabled` | same |
| `0x7FF72FEA4E4` / `0x7FF72FEA4E5` | kernel-debugger present cache | `BYTE` | enabled / not present | `IsKernelDebuggerPresent` | same |
| `0x7FF72FECD4C` | WER once-flag | `LONG` | | `EnsureStackCaptureRegisteredWithWER` | same |
| `0x7FF72FECD1C` / `0x7FF72FECD20` | BiDi cache | `LONG` / `WORD` | cached result / UI LANGID | `IsBiDiLocalizedSystemEx` | same |
| `0x7FF72FE9089` / `0x7FF72FE908A` | WinSqm opt-in cache | `BYTE` | value / valid | `WinSqmIsOptedIn_CachedInDwm` | same |
| `0x7FF72FE4EB0` | (colorization benign code) | `DWORD` (rdata) | `0x80070002` (`HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND)`) | — | `DwmpLoadColorizationParameter` |
| `0x7FF72FE33F0` | `GammaLUT_sRGB_to_scRGB` | `float[256]` (rdata) | sRGB→scRGB table, values on the 0..255 scale | — | `sRGBColorToscRGBColor`, `CText` |
| `0x7FF72FE2888` | `CLivePreview::ms_opacityGlassSheet` | `float` (rdata) | value **1.0f** (read from the DLL bytes); most likely a pooled 1.0f literal that the linker named after this symbol, so many unrelated classes read it as a plain 1.0 | — | `D3DXVec3ProjectArray`, many |
| `0x7FF72FE434C` | `CLivePreview::ms_animationDuration_NormalToGlass` | `float` (rdata) | **0.2f** (seconds) | — | `CLivePreview::GetAnimationDuration`, `CWindowArrangementTransition` (ripple) |
| `0x7FF72FE4350` | `CLivePreview::ms_animationDuration_InspectorWindow_NormalToGlass` | `float` (rdata) | **0.15f** (seconds) | — | `CLivePreview::GetAnimationDuration` |
| `0x7FF72FE4368` | (zero block) | 16 bytes (rdata) | all zeros; equals `MARGINS{0,0,0,0}` | — | the all-zero margins of `CSecondaryWindowRepresentation` (see its open questions) |
| `0x7FF72FEA420` | `gMilColorTransfIdentity` | `MilColorTransform` (0x64 bytes) | identity colour transform | — | `CMagnifier`, `CVisual` |
| `0x7FF72FECD60` | `g_bUpdateWindowTransformOnce` | `bool` | CTopLevelWindow one-shot flag | `CTopLevelWindow` | `CTopLevelWindow` |
| `0x7FF72FE2890`… | float/double constants (`__real@…`), sign masks (`__mask@@AbsDouble@`, `__mask@@NegFloat@`, `__mask@@NegDouble@`) | rdata | | — | arithmetic helpers |

Other notable rdata objects: `GUID_WICPixelFormat32bppPBGRA` (`0x7FF72FE3D48`), `IID_IMILBitmap` (`0x7FF72FE3D38`), `IID_IAccessible`, `IID_IUnknown`, `IID_IDispatch` (`0x7FF72FE4388..43A8`), the registry path and value-name strings (wide literals inline in the pseudocode).

## 15. Open questions
None open.

Resolved:
- ~~`DwmClientStartup` re-entrancy~~ confirmed unguarded: `CDesktopManager::Create` (0x7FF72FB8E78) allocates and initializes a new instance unconditionally and overwrites `*ppdm`, so a second call would leak the first instance (and run a second event thread). dwm.exe calls it once; a re-implementation may return an error if `g_pdmInstance != NULL`.
- ~~`DwmClientNotifyRedirectionShutdown` with no instance~~ confirmed: `NotifyRedirectionShutdown` immediately writes `this+0x15 = 1` (0x7FF72FBFD5F), so it would crash without a prior successful startup. dwm.exe only calls it after startup succeeds. Adding a NULL check is harmless.
- ~~Feature 3~~ resolved: the SL policy `Microsoft-Windows-DesktopWindowManager-Core-CompositionAllowed` (see `CDesktopManager.md`). Without it the SKU doesn't allow composition, and startup returns `HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED)`.
- ~~`CheckGUIHandleQuota` return value~~ resolved: it is only called on GDI failure paths, so `0x88980003` is the intended generic failure (see the function description).
- ~~`UpdateGeometryFromRegionData` triangle encoding~~ resolved: it isn't triangles but a MIL path geometry. Each rect is one closed figure whose start point `(L,T)` sits in the figure header, followed by a 3-point polyline. See the function table above.
- ~~`D3DXVec3TransformCoordArray` fixed count~~ confirmed (asm `mov edx, 4` at 0x7FF72FDF7ED): an LTCG specialization for its only use (4 corner points). The strides and counts are ignored; each point is transformed and divided by `w` when `|w - 1| > 2^-23`.
- ~~`ms_opacityGlassSheet` in `D3DXVec3ProjectArray`~~ resolved: it is the pooled 1.0f literal (CLAUDE.md, "Pitfalls"), used as the viewport matrix's `[15]` element, the standard w of 1.0. The name is only the symbol the linker kept; global is most likely a pooled 1.0f literal. Confirm the intent.
- ~~`D2DMatrixInverse` determinant output~~ resolved (asm 0x7FF72FDFC14): it doesn't. `rdx` is spilled to its home slot and that slot is then reused as float scratch (0x7FF72FDFCFF), so the `float*` is never written. Treat the parameter as unused (callers pass NULL).
- ~~Quota registry value name~~ resolved: `GDIProcessHandleQuota`.
