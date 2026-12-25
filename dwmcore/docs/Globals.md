# Globals: free functions and global variables

**Source:** export/classes/_global.c (863 functions, 19,014 lines). Addresses are dwmcore IDA addresses (image base
0x7FF4E0B0000). Written by documentation group 1. Sections 1-8 cover topics; section 9 lists functions that are
really class members (to be moved later); section 10 lists the thunks and destructors by owner.

## 0. Inventory of _global.c

| Category | Count | Notes |
|---|---:|---|
| Free functions (real code) | 344 | sections 1-6 |
| Deleting destructors (not thunked) | 187 | section 10.2 |
| Adjustor thunks, including thunks that wrap a deleting destructor | 185 | `this -= N` then tail-jump to `X::M`; section 10.1 |
| Unnamed `sub_*` | 52 | section 7 |
| Class members in the free-function list (`A::B`) | 58 | section 9 |
| ETW event templates (`Template_*`, `TemplateEventDescriptor`) | 37 | section 3 |

Conventions used below: `DoStackCapture(hr, N)` is the error-path helper (section 3); `N` is the line number in the
original MIL source file. Keep it: it identifies the check, and `/src` should pass the same number. HRESULTs:
`E_INVALIDARG` = `0x80070057` (pseudocode shows -2147024809), `E_OUTOFMEMORY` = `0x8007000E`, `E_NOTIMPL` = `0x80004001`,
`E_ACCESSDENIED` = `0x80070005`, `HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW)` = `0x80070216` (pseudocode -2147024362).

---

## 1. DLL entry, startup, shutdown, process heap

### 1.1 Entry and CRT glue

| Address | Function | Behavior |
|---|---|---|
| 0x7FF4E10700C | `_DllMainStartup(HINSTANCE, DWORD fdwReason, LPVOID)` | PE entry point (`/ENTRY`). Reason 1 (PROCESS_ATTACH): `++avalonutil_proc_attached`, then `AvCreateProcessHeap()`; on failure returns FALSE. Then `DllMainCRTStartup(h, 1)`. Reasons 2 and 3: `DllMainCRTStartup(h, reason)`. Reason 0 (PROCESS_DETACH): if `!g_fAlwaysDetach && lpReserved` returns TRUE without doing anything (process is terminating). Otherwise, if `avalonutil_proc_attached > 0`: decrement, `DllMainCRTStartup(h, 0)`, then `AvDestroyProcessHeap()`. Reasons above 3 return TRUE. |
| 0x7FF4E107080 | `_DllMainCRTStartup(h, reason)` | If reason == 1, `_security_init_cookie()`. Then `sub_7FF4E1070C0(h, reason)`. |
| 0x7FF4E1070C0 | `sub_7FF4E1070C0(h, reason)` | Standard MSVC CRT `__DllMainCRTStartup` shape. Sets `_native_dllmain_reason`. The guard is `__PAIR64__(dword_7FF4E1890B8, reason) != 0` (either word nonzero). Reasons 1 and 2 go on: if `pRawDllMain` is set, `dword_7FF4E195300 = 1` and `pRawDllMain(h, reason, 0)`; on attach, `CRT_INIT(h, reason, 0)`. Then `DllMain(h, reason, 0)` for all reasons that reach it. On attach failure: `DllMain(h, 0, 0)`, `CRT_INIT(h, 0, 0)`, `pRawDllMain(h, 0, 0)`. For reasons 0 and 3: `CRT_INIT(h, reason, 0)`, then `pRawDllMain(h, reason, 0)` if `dword_7FF4E195300` is set. Resets `_native_dllmain_reason = -1`. |
| 0x7FF4E107184 | `DllMain` (thunk) | Forwards to `DwmCoreDllMain(hinst, reason)`. |
| 0x7FF4E107190 | `DwmCoreDllMain(HINSTANCE, DWORD)` | See 1.2. |
| 0x7FF4E10B070 | `_CRT_INIT` | MSVC per-module CRT init (`__native_startup_lock`, `_initterm` over the `.CRT$XI`/`.CRT$XC` tables). Not re-implemented beyond what the CRT provides. |
| 0x7FF4E106BEC | `__security_init_cookie` | Standard `/GS` cookie init: sets `__security_cookie` (0x7FF4E189108) and `__security_cookie_complement` (0x7FF4E189110). |
| 0x7FF4E0B4480 | `__security_check_cookie` | Standard `/GS` check; `__report_gsfailure` on mismatch. |
| 0x7FF4E174594..0x7FF4E174D04 | `_purecall`, `__report_gsfailure`, `__C_specific_handler`, `_XcptFilter`, `_ValidateImageBase`, `_FindPESection`, `_IsNonwritableInCurrentImage`, `_amsg_exit`, `__GSHandlerCheck*`, `RtlVirtualUnwind` / `RtlLookupFunctionEntry` wrappers, `DelayLoadFailureHook`, `sinf` / `cosf` wrappers | MSVC CRT and runtime support. Not re-implemented. |
| 0x7FF4E106B9C, 0x7FF4E106BA8, 0x7FF4E1073C0, 0x7FF4E105E94..0x7FF4E105F20, 0x7FF4E106068 | `_dllonexit`, `_lock`, `_unlock`, delay-load helpers, `LoadLibraryExA` | CRT and delay-load thunks to msvcrt / kernel32. |
| 0x7FF4E107314 | `atexit(f)` | `return (onexit_0(f) != 0) - 1`. |
| 0x7FF4E107334 | `_onexit_0(f)` | If `_onexitbegin == -1`: `_onexit(f)`. Else `lock_0()`, save `_onexitbegin/_onexitend`, `_dllonexit_0()`, restore, `unlock_0(8)`. Standard CRT. |
| 0x7FF4E1072E0 | `sub_7FF4E1072E0` | Module-init step (CRT init table): `DynArrayImpl<0>::DynArrayImpl(&g_hwndMap, 0, 0)` then `atexit(sub_7FF4E174BCC)` (the destructor of `g_hwndMap`). |
| 0x7FF4E1073CC | `sub_7FF4E1073CC` | Static init: constructs `CPerformanceCounter` at `g_addedRectStatistics` (0x7FF4E1891D0) with arg 0x3E8 (1000). |
| 0x7FF4E10741C | `sub_7FF4E10741C` | Static init: constructs `CGammaHandler` at `g_GammaHandler` (0x7FF4E189900). |

Other `sub_*` CRT init entries (0x7FF4E106CA0..0x7FF4E106FEC, 0x7FF4E10B17C..0x7FF4E10B544, and others): section 7.

### 1.2 DwmCoreDllMain (0x7FF4E107190)

```
DwmCoreDllMain(hinst, reason):
  if reason == DLL_PROCESS_ATTACH (1):
      g_DllInstance = hinst                                   // 0x7FF4E189128
      DisableThreadLibraryCalls(hinst)
      hr = CCriticalSection::Init(&g_csCompositionEngine)     // 0x7FF4E18CEC0
      if hr < 0: line = 96, goto fail
      hr = Startup()                                          // 1.3
      if hr < 0: line = 98, goto fail
      hr = HwStartup()                                        // 1.4
      if hr < 0: line = 99, goto fail
      McGenEventRegister(&Microsoft_Windows_Dwm_Core_Provider, McGenControlCallbackV2,
                         &Microsoft_Windows_Dwm_Core_Provider_Context, &Microsoft_Windows_Dwm_CoreHandle)
      McGenEventRegister(&Microsoft_Windows_DesktopWindowManager_Diag_Tracing_Provider, McGenControlCallbackV2,
                         &..._Diag_Tracing_Provider_Context, &Microsoft_Windows_DesktopWindowManager_DiagHandle)
      return TRUE
  fail:
      DoStackCapture(hr, line); return FALSE
  if reason == DLL_PROCESS_DETACH (0):
      McGenEventUnregister(&Microsoft_Windows_DesktopWindowManager_DiagHandle)
      McGenEventUnregister(&Microsoft_Windows_Dwm_CoreHandle)
      HwShutdown()                                            // 1.4
      Shutdown()                                              // 1.4
      if byte_7FF4E18CEE8: DeleteCriticalSection(&g_csCompositionEngine); byte_7FF4E18CEE8 = 0
  return TRUE
```

Reasons 2 and 3 return TRUE (the DLL calls `DisableThreadLibraryCalls`, so they do not arrive).

ETW plumbing: `McGenEventRegister(guid, cb, ctx, &handle)` returns 0 without registering when `*handle != 0`, else
calls `EventRegister`. `McGenControlCallbackV2` writes the enable state into the provider context block: `ctx[40]` = level
(byte), `ctx+0x10` = MatchAnyKeyword (qword), `ctx+0x18` = MatchAllKeyword (qword), `ctx+0x24` = IsEnabled (dword, 1 or 0).
`McGenEventUnregister(&handle)` (0x7FF4E153F80) is the matching `EventUnregister`.

### 1.3 Startup (0x7FF4E1074F4) and Shutdown

```
Startup():
  hKey = 0
  OSInfo::Initialize()
  if CCommonRegistryData::InitializeFromRegistry() >= 0 and GetAvalonRegistrySettingsKey(&hKey, 0) >= 0 and hKey: RegCloseKey(hKey)
  hr = CD3DModuleLoader::Startup();   if hr < 0: DoStackCapture(hr, 164), return hr
  hr = CDisplayManager::Init(&g_DisplayManager); if hr < 0: DoStackCapture(hr, 165), return hr
  hdc = CreateICW(L"DISPLAY", 0, 0, 0)
  if hdc: g_DesktopDpiX = GetDeviceCaps(hdc, 88 /*LOGPIXELSX*/); g_DesktopDpiY = GetDeviceCaps(hdc, 90 /*LOGPIXELSY*/); DeleteDC(hdc)
  if g_DesktopDpiX <= 0 or g_DesktopDpiY <= 0: g_DesktopDpiX = g_DesktopDpiY = FLOAT_96_0 (96.0f)
  Load_g_rgVertexShaders(); Load_g_rgPixelShaders()        // 1.5
  return hr
```

`Shutdown()` (0x7FF4E15431C) is a thunk to `CD3DModuleLoader::Shutdown()`. `g_DesktopDpiX/Y` are floats at 0x7FF4E1890D8 / 0x7FF4E1890DC.

### 1.4 HwStartup / HwShutdown

- `HwStartup()` (0x7FF4E107460): `hr = CD3DDeviceManager::Create()`; on failure `DoStackCapture(hr, 0x26)` (line 38). Returns hr.
- `HwShutdown()` (0x7FF4E1564C0): thunk to `CD3DDeviceManager::Delete()`.

### 1.5 Shader resource loaders

Both run from `Startup()`. Each does `FindResourceW(g_DllInstance, id, RT_RCDATA)` (type 0xA), `LoadResource`, and
`LockResource`, and stores the returned pointer into a global slot. The resources are compiled HLSL shader bytecode.

| Loader | Resource IDs | Count | Slots |
|---|---|---:|---|
| `Load_g_rgVertexShaders` (0x7FF4E106168) | 0x3E8..0x415 (1000..1045) | 46 | `g_rgVertexShaders + 0x10*k + 8`, k = 0..45 |
| `Load_g_rgPixelShaders` (0x7FF4E1075E8) | 0x7D0..0x8E9 (2000..2281) | 282 | `g_rgPixelShaders + 0x10*k + 8`, k = 0..281 |

`g_rgVertexShaders` = 0x7FF4E18A160 and `g_rgPixelShaders` = 0x7FF4E18A440 (globals.txt: `struct ShaderEntry near *`).
Verified: the 282 pixel-shader slot stores step by exactly 0x10 from 0x7FF4E18A448 to 0x7FF4E18B5D8, so the
pixel table spans 0x7FF4E18A440..0x7FF4E18B5E0 (282 x 0x10). The vertex table spans 0x7FF4E18A160..0x7FF4E18A440.
So ShaderEntry is 16 bytes: `+0x00` WORD `cDwords` (the bytecode size in DWORDs: static data, equal to the resource size / 4
for all 328), `+0x08` the pointer to the locked RCDATA blob. `tools/gen_shader_table.py` reads the 328 sizes from the
original into `src/ShaderEntryTable.inc` (committed; numbers only).

Re-implementation: embed the same blobs in the new `.rc` with the same IDs, or read them from the original resource
section. The IDs are the contract with the shader source.

### 1.6 Process heap wrappers (WPF::ProcessHeapImpl)

`WPF::g_pProcessHeap` (0x7FF4E189120) points to a `WPF::ProcessHeapImpl` (8-byte object, vtable
`WPF::ProcessHeapImpl::\`vftable'` at 0x7FF4E175FA8). `g_hProcessHeap` (0x7FF4E189138) is the Win32 process heap.

| Slot | Method | Address |
|---|---|---|
| +0x00 | `WPF::HeapBase::\`scalar deleting destructor'(flags)` | 0x7FF4E154E90 |
| +0x08 | `ProcessHeapImpl::Alloc(size)` | 0x7FF4E0B1910 |
| +0x10 | `ProcessHeapImpl::AllocClear(size)` | 0x7FF4E0D9C1C |
| +0x18 | `ProcessHeapImpl::Realloc(void **, size)` | 0x7FF4E0DB50C |
| +0x20 | `ProcessHeapImpl::Free(p)` | 0x7FF4E0B10B0 |

| Function | Address | Behavior |
|---|---|---|
| `AvCreateProcessHeap()` | 0x7FF4E106120 | `g_hProcessHeap = GetProcessHeap()`; `g_pProcessHeap = HeapAlloc(g_hProcessHeap, 0, 8)`; on NULL returns `0x8007000E`; else stores the vptr at +0 and returns 0. |
| `AvDestroyProcessHeap()` | 0x7FF4E154EC8 | If `g_pProcessHeap`: `vtbl[0](obj, 0)`, `HeapFree(g_hProcessHeap, 0, obj)`, zero both globals. Returns 0. |
| `AllocHeap(size)` | 0x7FF4E0DA5E0 | `g_pProcessHeap->vtbl[+0x08](size)` (Alloc). |
| `WPF::HrMalloc(unused, cbElement, cElements, &p)` | 0x7FF4E0DAEFC | `E_INVALIDARG` unless `p`, `cElements`, `cbElement` are non-zero and `cbElement < SIZE_MAX / cElements`; then Alloc. |
| `WPF::HrMallocClear(unused, cbElement, cElements, &p)` | 0x7FF4E154F14 | The same with AllocClear; specialized for its only caller's 88-byte elements. |
| `GpMalloc(...)` | 0x7FF4E0E3314 | `vtbl[+0x08]` (Alloc); the decompiler shows no argument, it forwards the caller's size register. |
| `GpFree(p)` | 0x7FF4E0D7200 | `vtbl[+0x20](p)` (Free). |
| `ReallocHeap(p, size)` | 0x7FF4E0FA738 | `v = p; vtbl[+0x18](&v, size)`; returns `v` on success, else NULL. |
| `FreeBatch(batch)` | 0x7FF4E0DA9B0 | If non-null: `batch->~CMilCommandBatch()`, then `vtbl[+0x20](batch)`. |
| `EnsureBufferSize(cb, need, &cur, &buf)` | 0x7FF4E0F2320 | If `need > *cur`: `WPF::HrAlloc(0, need, &newbuf, buf)`; on failure `DoStackCapture(hr, 205)` (0xCD). On success free the old buffer (`vtbl[+0x20]`), set `*cur = need`, `*buf = newbuf`. Always frees the temp (`v4`) through the heap. Returns hr. |

Rule (brief): allocate through the `ProcessHeapImpl` vtable, never `new` / `malloc` on the composition path.

### 1.7 Private imports

The SDK import libraries lack some of the original's imports; `src/import/user32private.def` and `gdi32private.def`
generate them (`tools/pe.py imports` lists the original's import table, with ordinals):
- USER32 by name: `SfmDxOpenSwapChain`, `SfmDxQuerySwapChainBindingStatus`, `SfmDxReleaseSwapChain`,
  `SfmDxReportPendingBindingsToDwm`, `SfmDxSetSwapChainBindingStatus`, `SfmDxSetSwapChainStats`. By ordinal: `#1553`
  `DwmGetDxRgn`.
- GDI32 by name: `GdiEntry13`. By ordinal: `#1000` `DwmHLSurfSetSignalOnDirty`, `#1002` `DwmHLsurfSetUpdatedId`, `#1003`
  `DwmGetSurfaceData`, `#1004` `DrvQueryAdapterPopulationUniqueness`, `#1005` `DwmQueryCompositionId`, `#1006`
  `DwmGetRedirectionStyle`, `#1007` `DwmHLSurfGetDirtyRgn`, `#1009` `DwmHLSurfOpenCompositorRef`, `#1010`
  `DwmHLSurfCloseCompositorRef`, `#1011` `DwmGetNotificationTokens`. The names are the PDB's `__imp_` symbols of the IAT
  slots.
- `D3DKMTGetPresentHistory`, `D3DKMTGetPresentQueueEvent`, `D3DKMTOpenAdapterFromGdiDisplayName` and `QueryDisplayConfig`
  are in the current SDK's `gdi32.lib` / `user32.lib`.
- Delay-loaded: `ole32!CoGetObjectContext` (the only delay import).

---

## 2. Exported API (the external contract)

`export/exports.txt` lists 54 exports (plus `_DllMainStartup`). Three names are wrong: the export RVA points at a
folded COMDAT body that IDA names after another class (see 2.9). Everything else matches its name.

### 2.0 Conventions for every export

- Argument checks: a null pointer or a bad value returns `E_INVALIDARG` and calls
  `DoStackCapture(0x80070057, line)`. The line numbers are the original MIL source lines and are given per function.
- Failures of a forwarded call: `DoStackCapture(hr, line)` and the same `hr` is returned (`hr < 0` only).
- Success returns `S_OK` (0) unless the function says otherwise.
- The "`MIL_CHANNEL__`" argument is a `CMilChannel` (see the CMilChannel class doc). `HMIL_CONNECTION__` is a
  `CMilConnection`, `HMIL_CONNECTIONMANAGER__` a `CMilConnectionManager`, `HMIL_COMMANDTRANSPORT__` a command transport
  (packet transport), `HMIL_PLAYER__` a player.
- A few exports take objects whose vtable is used directly. Slot numbers are `+0x08 * index`. Only the slot offset is
  stated.

### 2.1 Channel commands

| Export | Address | Signature | Checks (line) | Forwards to / behavior |
|---|---|---|---|---|
| `MilChannel_CommitChannel` | 0x7FF4E0D7080 | `HRESULT (MIL_CHANNEL__ *)` | null (804); fail (806) | `CMilChannel::Commit(ch)` |
| `MilChannel_BeginCommand` | 0x7FF4E0DBEFC | `HRESULT (MIL_CHANNEL__ *, void *hdr, UINT cbHdr, UINT cbPayload)` | ch null (1031); hdr null or `cbHdr < 4` (1035); fail (1038) | `CMilChannel::BeginCommand(ch, hdr, cbHdr, cbPayload)` |
| `MilChannel_AppendCommandData` | 0x7FF4E0DBF3C | `HRESULT (MIL_CHANNEL__ *, void *data, UINT cb)` | ch null (1054); data null with `cb != 0` (1058); fail (1061) | `CMilChannel::AppendCommandData` |
| `MilChannel_EndCommand` | 0x7FF4E0DBF80 | `HRESULT (MIL_CHANNEL__ *)` | null (1075); fail (1077) | `CMilChannel::EndCommand` |
| `MilResource_SendCommand` | 0x7FF4E0D9EC4 | `HRESULT (void *cmd, UINT cb, MIL_CHANNEL__ *)` | cmd null with `cb != 0` (1009); channel null (1012); fail (1014) | `CMilChannel::SendCommand(ch, cmd, cb)` |
| `MilChannel_SendSyncCommand` | 0x7FF4E10C584 | `HRESULT (void const *cmd, UINT cb, MIL_CHANNEL__ *, MIL_MESSAGE *reply, UINT flags)` | cmd null (1437); channel null (1438); fail (1445) | `CMilChannel::SendSyncCommand(ch, cmd, cb, reply, flags)`. `reply` is not checked. |
| `MilChannel_FreeSyncCommandReplay` | 0x7FF4E140CC4 | `HRESULT (MIL_CHANNEL__ *, MIL_MESSAGE *, UINT)` | ch null (1474); msg null (1475); fail (1480) | `CMilChannel::FreeSyncCommandReplay(ch, msg, n)` |
| `MilChannel_SetNotificationWindow` | 0x7FF4E140D18 | `HRESULT (MIL_CHANNEL__ *, HWND, UINT)` | ch null (1498); fail (1500) | `CMilChannel::SetNotificationWindow(ch, hwnd, n)` |
| `MilChannel_SetReceiveBroadcastMessages` | 0x7FF4E101678 | `HRESULT (MIL_CHANNEL__ *, bool)` | ch null: `E_INVALIDARG` (970 = 0x3CA), no fail path | Sets channel flag: `ch[+0x114] = (ch[+0x114] & ~4) \| (bool ? 4 : 0)`. Does not call into the class. |
| `MilChannel_GetMarshalType` | 0x7FF4E0D72C0 | `HRESULT (MIL_CHANNEL__ *, MilMarshalType::Enum *)` | ch null (988); out null (989) | Calls `ch->connection(+0x38)->GetMarshalType(&v)` (vtbl +0x20, `CMilConnection`) and stores `v`. Always returns 0 (no check of the call). |
| `MilComposition_SyncFlush` | 0x7FF4E114B90 | `HRESULT (MIL_CHANNEL__ *)` | null (831); fail (835) | `CMilChannel::SyncFlush(ch, 0)` |
| `MilComposition_PeekNextMessage` | 0x7FF4E0E3630 | `HRESULT (MIL_CHANNEL__ *, MIL_MESSAGE *, UINT64 cbMessage, int *out)` | ch null (851); msg null (852); out null (853); fail (855) | `CMilChannel::PeekNextMessage(ch, msg, cbMessage, out)`. The third argument is the size of `*msg`, not a timeout: `PeekNextMessage` copies (or, with no message, zeroes) `min(cbMessage, 60)` bytes. |
| `MilComposition_WaitForNextMessage` | 0x7FF4E0D70AC | `HRESULT (MIL_CHANNEL__ *, UINT count, void *const *handles, int, UINT timeout, UINT *out)` | ch null (873); out null (877); `count != 0 && handles == null` (882); `count > 0x3F` (887, at most 63 handles); fail (896) | `CMilChannel::WaitForNextMessage(ch, count, handles, a4, timeout, out)` |
Constants: E_INVALIDARG for null inputs. `MilResource_SendCommand` and the other command exports treat `cb` as bytes.
The line numbers are per original source file, so the same number can appear in two files (for example 243 is used by
both `MilConnectionManager_NotifyHostEvent` and `GetCompositionEngineComposedEventId`).

### 2.2 Resources on a channel

| Export | Address | Signature | Checks (line) | Forwards to / behavior |
|---|---|---|---|---|
| `MilResource_CreateOrAddRefOnChannel` | 0x7FF4E0DB0C8 | `HRESULT (MIL_CHANNEL__ *, MIL_RESOURCE_TYPE, UINT *handle)` | ch null (912); out null (913); fail (915) | `CMilChannel::CreateOrAddRefOnChannel(ch, type, out)`. Sends opcode 10 (create) or adds a reference, per udwm docs. |
| `MilResource_ReleaseOnChannel` | 0x7FF4E0DAF70 | `HRESULT (MIL_CHANNEL__ *, UINT handle, int *)` | ch null (952); handle 0 (953); fail (955) | `CMilChannel::ReleaseOnChannel(ch, handle, out)` (opcode 11 delete). udwm's `CResource` destructor releases handle 0 unconditionally (udwm docs §5); this export rejects handle 0 with E_INVALIDARG and a stack capture (open question 1-13). |
| `MilResource_DuplicateHandle` | 0x7FF4E0E17A0 | `HRESULT (MIL_CHANNEL__ *src, UINT handle, MIL_CHANNEL__ *dst, UINT *out)` | src null (932); dst null (933); out null (934); fail (936) | `CMilChannel::DuplicateHandle(src, handle, dst, out)` (opcode 12) |
| `MilResource_SendCommandBitmapSource` | 0x7FF4E0F44E0 | `HRESULT (UINT handle, IMILBitmapSource *, int fByReference, int fCached, MIL_CHANNEL__ *)` | source null (1155); channel null (1156); see 2.1a | Uploads a bitmap source to the channel. Three packet shapes, see 2.1a. |

#### 2.1a MilResource_SendCommandBitmapSource (0x7FF4E0F44E0)

The source is an `IMILBitmapSource` (COM-like vtable: +0x08 AddRef, +0x10 Release, +0x18 GetSize, +0x20
GetPixelFormat, +0x28 GetResolution, +0x30 CopyPalette, +0x38 CopyPixels). The steps:

1. `GetPixelFormat(&pf)` (1159). The result is stored in the 5th argument register, then `GetSize(&w, &h)` (1168),
   `GetResolution(&dpiX, &dpiY)` (1171). Stride = `((w * bpp + 7) >> 3 + 3) & ~3` (DWORD-aligned). `bpp =
   GetPixelFormatSize(pf)`. If `bpp == 0` or `w > 0x7FFFFFF8 / bpp` → `E_INVALIDARG`-like overflow `0x80070216` (1175).
   `h >= 0x7FFFFFFF / stride` → overflow (1182). Buffer size `cb = h * stride`.
2. With `fByReference`: the marshal type of the channel's connection (`CMilConnection::GetMarshalType` through `ch +0x38`). If it is
   `<= 2` (same process), path A or B below. Otherwise (or without `fByReference`) path C.
3. **Path A** (`fByReference`, marshal <= 2, `fCached`): command 13 (BITMAP_SOURCE), 0x24 bytes:
   ```
   +0x00 u32 13 (opcode)      +0x04 u32 handle       +0x08 u32 width      +0x0C u32 height
   +0x10 u32 pixelFormat      +0x14 u32 stride       +0x18 u32 0          +0x1C u64 the CBitmap's IMILBitmap (+0x10)
   ```
   `pBitmap` comes from `HrCreateBitmapFromSource(src, 0, &bitmap)` (1215 on failure). The bitmap is an in-process
   object; the render thread uses the pointer. Send failure: line 1223.
4. **Path B** (`fByReference`, marshal <= 2, not `fCached`): command 17 (BITMAP_SECTION), 0x38 bytes:
   ```
   +0x00 u32 17               +0x04 u32 handle      +0x08 u32 width      +0x0C u32 height
   +0x10 u32 pixelFormat      +0x14 u32 stride      +0x18 u32 0          +0x1C u32 cbBuffer (= h*stride)
   +0x20 u64 hSection         +0x28 double dpiX     +0x30 double dpiY
   ```
   The bitmap is put in a shared section: `NtCreateSection(&h, 6 (MAP_READ|MAP_WRITE), 0, &cb, PAGE_READWRITE(4), SEC_COMMIT(0x8000000), 0)`
   (failure: `status | 0x10000000`, line 1255), `NtMapViewOfSection(h, GetCurrentProcess(), &base, ..., ViewShare, PAGE_READWRITE)`
   (1272; the view is `ViewUnmap` (2)). Then `src->CopyPixels({0,0,w,h}, stride, cb, base)` (1276) fills the view. Then the
   command is sent (1285): `CMilChannel::SendHandleRecord` records a duplicate of `h`, and `h` itself is not closed (dwmcore.md
   §16.16). The view is always unmapped; on error `h` is closed.
5. **Path C** (otherwise): command 14, header 0x34 bytes plus streamed pixels (the udwm `MILCMD_BITMAP_SOURCE_PLACEHOLDER`
   layout, which has the same 0x34 size):
   ```
   +0x00 u32 14               +0x04 u32 handle      +0x08 u32 width      +0x0C u32 height
   +0x10 u32 pixelFormat      +0x14 u32 stride      +0x18 u32 0          +0x1C u32 cbPixels (= h*stride)
   +0x20 u32 paletteCount     +0x24 double dpiX     +0x2C double dpiY
   ```
   If the source has a palette (`CopyPalette` into a 1120-byte `CPalette`'s IMILPalette (+0x48), allocated with the process heap;
   failure `E_OUTOFMEMORY` at 1300; `CopyPalette` result `WINCODEC_ERR_PALETTEUNAVAILABLE` (0x88982F45) means "no palette";
   failures at 1324 / 1325), the
   palette count comes from `palette->vtbl[+0x40](&n)` and `4 * n` bytes of colours are appended after the pixels by
   `vtbl[+0x48](n, buf, &count)`. The command is begun with `BeginCommand(ch, hdr, 0x34, cbPixels + 4*n)` (1341).
   Pixels are sent one row at a time: for each row `y`, `src->CopyPixels({0, y, w, 1}, stride, stride, rowbuf)` (1353)
   then `AppendCommandData(ch, rowbuf, stride)` (1355). Then, if a palette exists, the palette bytes (1364 .. 1372).
   Then `EndCommand` (1376 on failure); a failure after `BeginCommand` still ends the command. The row buffer is
   `HrAlloc(stride)` (1339).

Names (guess) of the flags: `fByReference` allows the same-process paths, `fCached` picks the CBitmap reference over the section.
Implemented in layer 4.

### 2.3 Composition engine and partition manager

| Export | Address | Signature | Checks / behavior |
|---|---|---|---|
| `MilCompositionEngine_InitializePartitionManager` | 0x7FF4E100134 | `HRESULT (int, void *, MilScheduleType::Enum)` | Thunk to `EnsurePartitionManager(a1, a2, a3)` (0x7FF4E10013C): lock `g_csCompositionEngine`; if `g_cRefInitialization++ == 0`: `CPartitionManager::Create(a1, a2, a3, &g_pPartitionManager)`; on failure `DoStackCapture(hr, 124)` (0x7C); on success `CDisplayManager::IncrementUseRef(&g_DisplayManager)`. Unlock. Reference-counted. |
| `MilCompositionEngine_DeinitializePartitionManager` | 0x7FF4E119C7C | `HRESULT (void)` | `ReleasePartitionManager()` (0x7FF4E119D58: lock; `--g_cRefInitialization == 0` then `CPartitionManager::Shutdown`, destructor, free, null). Then `CD3DDeviceTable::GetD3DDeviceTable()->DestroyResources()` and `CDisplayManager::DecrementUseRef(&g_DisplayManager)`. Always returns 0. The device-table cleanup runs even when the count did not reach 0. |
| `MilCompositionEngine_UpdateSchedulerSettings` | 0x7FF4E101940 | `HRESULT (int, MilScheduleType::Enum)` | Thunk to `UpdateSchedulerSettings` (0x7FF4E101950): lock; `CPartitionManager::UpdateSchedulerSettings(g_pPartitionManager, a1, a2)` (no null check on `g_pPartitionManager`); failure `DoStackCapture(hr, 203)` (0xCB). |
| `MilCompositionEngine_GetComposedEventId` | 0x7FF4E112AC0 | `HRESULT (UINT *)` | Thunk to `GetCompositionEngineComposedEventId` (0x7FF4E112AC8): lock; `CPartitionManager::GetComposedEventId(g_pPartitionManager, out)` (no null check on the partition manager or `out`); failure line 243 (0xF3). |
| `MilCompositionEngine_GetFeedbackReader` | 0x7FF4E0FB34C | `HRESULT (void **)` | Thunk to `GetCompositionEngineFeedbackReader` (0x7FF4E0FB360): lock; `CPartitionManager::GetFeedbackReader(g_pPartitionManager, out)`; failure line 224 (0xE0). Returns a `CMrowReader<_DWM_TIMING_INFO_EX> *`. |
| `MilConnectionManager_NotifyHostEvent` | 0x7FF4E140940 | `HRESULT (CMilConnectionManager *, MilMessageClass::Enum, long value)` | `cm` null (227). Builds a notification with `CTransportCmdPacker::AllocateNotification(11, class, 0, &packet, &payload, 0)` (failure line 236, 0xEC). If `class == 15`, stores `value` at `payload+8`. Then `CMilConnectionManager::NotifyHostedDwmOfHostEvent(cm, packet)` (failure line 243). Frees the packet with `GpFree`. |
| `SetMilPerfInstrumentationFlags` | 0x7FF4E140E80 | `void (UINT flags)` | `g_uMilPerfInstrumentationFlags = flags` (0x7FF4E18CE84). No checks. |

Re-implemented in layer 6 (`src/CompositionEngine.cpp`, the exports in `src/exports.cpp`). The thunks run under `g_csCompositionEngine`
and do not check `g_pPartitionManager` (a call before `InitializePartitionManager` crashes, as the original). Also there:
**0x7FF4E1170DC `OpenComposedEvent(compositionId, access, &h)`**: opens `DwmComposedEvent_<id in hex>` (the vblank scheduler's composed event,
`CPartitionVerticalBlankScheduler.md`); a missing event is `DWM_E_COMPOSITIONDISABLED` (line 52). The binary's only caller passes
`EVENT_MODIFY_STATE`.

### 2.4 Connections, transports, connection managers

Objects: `HMIL_CONNECTION__` (`CMilConnection`) has its vtable at +0x00; slot +0x10 is Release. Its field at +0x78 is
the transport that `MilTransport_DisconnectTransport` uses. `HMIL_CONNECTIONMANAGER__` (`CMilConnectionManager`)
keeps a refcount at +0x28 and a cross-thread transport pointer at +0x20.

| Export | Address | Signature | Checks (line) | Behavior |
|---|---|---|---|---|
| `MilConnection_CreateChannel` | 0x7FF4E0FEB68 | `HRESULT (HMIL_CONNECTION__ *, MIL_CHANNEL__ *parent, MIL_CHANNEL__ **out)` | `out` null (694); conn null (697); fail (710) | `id = parent ? *(DWORD *)(parent + 0x40) : 0`; `CMilConnection::CreateChannel(conn, id, &tmp)`; `*out = tmp`. |
| `MilConnection_DestroyChannel` | 0x7FF4E118B20 | `HRESULT (MIL_CHANNEL__ *)` | null (789); fail (791) | `CMilChannel::Destroy(ch)` |
| `MilConnection_HandleSfmEventOnPartition` | 0x7FF4E0FFD6C | `HRESULT (HMIL_CONNECTION__ *, MIL_CHANNEL__ *)` | conn null (737); ch null (740); fail (744) | `CMilConnection::HandleSFMEventOnPartition(conn, *(DWORD *)(ch + 0x40), 1)` |
| `MilConnection_ClearSfmEventOnPartition` | 0x7FF4E118F68 | `HRESULT (HMIL_CONNECTION__ *, MIL_CHANNEL__ *)` | conn null (769); ch null (772); fail (776) | Same as above with flag `0` (clear). |
| `MilTransport_Create` | 0x7FF4E100434 | `HRESULT (HMIL_CONNECTIONMANAGER__ *, MIL_TRANSPORT_PARAMETERS *, UINT64 cbParameters, HMIL_CONNECTION__ **out)` | see below | Creates a transport and a connection over it. The third argument is the size of the parameter block (dwmredir passes 32). |
| `MilTransport_CreateFromPacketTransport` | 0x7FF4E140B5C | `HRESULT (HMIL_CONNECTIONMANAGER__ *, HMIL_COMMANDTRANSPORT__ *, HMIL_CONNECTION__ **out)` | cm null (435); transport null (436); out null (442); fail (450) | `CConnectionHelpers::CreateConnectionFromTransport(transport, 0, &conn)`; `*out = conn`. |
| `MilTransport_CreateTransportParameters` | 0x7FF4E140BEC | `HRESULT (bool fLocal, int *pfConnected, UINT *pGeneration, MIL_TRANSPORT_PARAMETERS **, UINT64 *pcb)` | `pfConnected` null (467); `pGeneration` null (468); params out null (469); size out null (470); fail (476) | `CConnectionHelpers::CreateTransportParameters(fLocal, params, pcb)`; then `*pfConnected = params->fConnected (+0x10)`, `*pGeneration = params->generation (+0x0C)`. |
| `MilTransport_CreateSurfaceManager` | 0x7FF4E100050 | `HRESULT (IMilRedirectedGDISurfaceManager **)` | thunk | `CMilSurfaceManager::Create(out)` |
| `MilTransport_InitializeConnectionManager` | 0x7FF4E1002C0 | `HRESULT (IMilRedirectedGDISurfaceManager *, HMIL_CONNECTIONMANAGER__ **out)` | no checks; fail line 171 (0xAB) | `CMilConnectionManager::CreateConnectionManager(surfMgr, &tmp)`; `*out = tmp` on success. |
| `MilTransport_ShutDownConnectionManager` | 0x7FF4E11A558 | `HRESULT (HMIL_CONNECTIONMANAGER__ *)` | null: `E_INVALIDARG` line 196 (0xC4) | `if (InterlockedExchangeAdd(&cm->refcount(+0x28), -1) == 1) cm->vtbl[0](cm, 1)` (deleting destructor). |
| `MilTransport_DisconnectTransport` | 0x7FF4E11A594 | `HRESULT (HMIL_CONNECTION__ *)` | null: `E_INVALIDARG` line 642 (0x282) | `conn->transport(+0x78)->vtbl[+0x10]()`, then `conn->vtbl[+0x10]()` (Release). |
| `MilTransport_Release` | 0x7FF4E119034 | `ULONG (HMIL_CONNECTION__ *)` | none | `conn->vtbl[+0x10](conn)` (Release). |
| `MilCrossThreadPacketTransport_Create` | 0x7FF4E140AE4 | `HRESULT (HMIL_CONNECTIONMANAGER__ *, MilMarshalType::Enum, HMIL_COMMANDTRANSPORT__ **out)` | cm null (355); out null (356); fail (361) | `CMilCrossThreadTransport::CreatePacketTransport(cm->(+0x20), marshal, &tmp)`; `*out = tmp`. |
| `MilTransport_Open` | 0x7FF4E140A04 | `HRESULT (HMIL_COMMANDTRANSPORT__ *, IMilNotificationTransport *)` | transport null (271); notify null (272); fail (274) | `transport->vtbl[+0x08](transport, notify)` (the second argument is passed through `rdx`; Hex-Rays drops it, see the asm at 0x7FF4E140A33). |
| `MilTransport_Close` | 0x7FF4E140A58 | `HRESULT (HMIL_COMMANDTRANSPORT__ *)` | null: `E_INVALIDARG` line 299 (0x12B) | `transport->vtbl[+0x10]()`. Returns 0 (the call result is not checked). |
| `MilTransport_PostPacket` | 0x7FF4E140A90 | `HRESULT (HMIL_COMMANDTRANSPORT__ *, UCE_RDP_HEADER *)` | transport null (327); packet null (328); fail (330) | `transport->vtbl[+0x00](transport, packet)` (again, `rdx` passes through). |
| `MilCommandTransport_AddRef` | 0x7FF4E140CA4 | `ULONG (HMIL_COMMANDTRANSPORT__ *)` | none | `transport->vtbl[+0x28](transport)` |
| `MilCommandTransport_Release` | 0x7FF4E140CB4 | `ULONG (HMIL_COMMANDTRANSPORT__ *)` | none | `transport->vtbl[+0x30](transport)` |

**MilTransport_Create (0x7FF4E100434)**, in order:

1. `cm` null: `E_INVALIDARG`, line 513 (0x201).
2. `out` null: line 523 (0x20B).
3. `(params != 0) != (cb != 0)`: line 532 (0x214). Either both are given or neither.
4. `cb - 1 <= 0x1E` (a block of 1..31 bytes): line 543 (0x21F).
5. If `params == 0`: `CConnectionHelpers::CreateTransportParameters(false, &params, &cbDefault)`; on failure line 557 (0x22D);
   only the low byte of `cb` is replaced by `cbDefault`'s. Local `params` is freed with `GpFree` at the end.
6. `(cb & 0xF) != 0`: line 581 (0x245).
7. `GetDefaultTransportTypes(params)` (failure line 593, 0x251). Then `CreatePacketTransport(cm, params, &transport)`
   (failure line 607, 0x25F). Then `CreateConnectionFromTransport(transport, params, &conn)` (failure line 618, 0x26A).
   `*out = conn` on success. The transport is released with `vtbl[+0x30]` (Release), and the failed connection with
   `vtbl[+0x10]`.

Each `DoStackCapture` site inside `MilTransport_Create` is guarded by a test on the global `dword_7FF4E182150`. The guard
is always true (it is the address of a data object), so the instrumentation path `MilInstrumentationCheckHR(4,
&dword_7FF4E182150, 2, hr, line)` is always taken; `DoStackCapture` is dead code. The list `{UCEERR_UNSUPPORTEDTRANSPORTVERSION,
UCEERR_TRANSPORTUNAVAILABLE}` holds the expected failures, which are not traced. Implemented this way in layer 4 (`src/exports.cpp`).

### 2.5 Player (stubs)

| Export | Address | Behavior |
|---|---|---|
| `MilPlayer_Create(HMIL_PLAYER__ **out)` | 0x7FF4E140D58 | `out == NULL`: `E_INVALIDARG` (line 1512). Otherwise `E_NOTIMPL` (0x80004001) at line 1521, always. **Stub: not implemented.** |
| `MilPlayer_Process(player, p2, p3, p4, cb)` | 0x7FF4E140D90 | `player == NULL`: `E_INVALIDARG` (1538); `p2 == NULL`: `E_INVALIDARG` (1539); otherwise `E_NOTIMPL` (1552). **Stub.** |

### 2.6 Visual targets (HWND registry)

`g_hwndMap` (0x7FF4E18FA58, `DynArray<HWND__ *,0>`) holds the attached HWNDs. Its count is `dword_7FF4E18FA70` and its
capacity is `dword_7FF4E18FA6C`. Both functions take `g_csCompositionEngine`.

| Export | Address | Behavior |
|---|---|---|
| `MilVisualTarget_AttachToHwnd(HWND)` | 0x7FF4E140E90 | Lock. If the HWND is already in the list: `E_ACCESSDENIED` (0x80070005), line 53. If `count + 1` overflows: `0x80070216` (line 176). If `count + 1 <= capacity`: store and `count++`; else `DynArrayImpl<0>::AddMultipleAndSet(&g_hwndMap, 8, 1, &hwnd)` (failure line 187). Errors are reported again at line 44. Unlock. |
| `MilVisualTarget_DetachFromHwnd(HWND)` | 0x7FF4E140F6C | Lock. If not found (or count 0): `E_INVALIDARG` (line 85, 0x55). Otherwise remove and shift the following entries, `count--`. Unlock. |

### 2.7 Factory, version, instrumentation, utility

| Export | Address | Signature | Behavior |
|---|---|---|---|
| `MILCreateFactory` | 0x7FF4E140840 | `HRESULT (CMILFactory **out, int version)` | `out == NULL`: `E_INVALIDARG` (line 44). `version != 0x1042EA27` (272820775): `0x88982F0B` (line 52). Else `CMILFactory::Create(&tmp)`; success stores `*out = tmp` (the reference moves out); failure `DoStackCapture(hr, 55)` and `tmp->vtbl[+0x10]()` (Release). |
| `MilVersionCheck` | 0x7FF4E0FE2C4 | `HRESULT (UINT version)` | `version != 0x1042EA27`: returns `0x88982F0B` and `DoStackCapture(0x88982F0B, 46)`. Otherwise 0. |
| `MilUtility_GetTileBrushMapping` | 0x7FF4E140DDC | `void (D3DMATRIX const *, D3DMATRIX const *, MilStretch, MilHAlign, MilVAlign, MilBrushMappingMode, MilBrushMappingMode, MilPointAndSizeD const *, MilPointAndSizeD const *, MilPointAndSizeD *, MilPointAndSizeD *, D3DMATRIX *, int *)` | Forwards to `CTileBrushUtils::CalculateTileBrushMapping` with the same first nine arguments, then `1.0f` (0x3F800000) twice, then the last two arguments. No checks. |
| `MIL3DCalcBrushToIdealSampleSpace` | 0x7FF4E153EF0 | `HRESULT (CMatrix<Local3D,PageInPixels> const *, CMilPointAndSize3F const *, CRectF<BaseSampling> const *, CMatrix<BaseSampling,IdealSampling> *)` | All four must be non-null, else `E_INVALIDARG` (line 41). Then `Calc2DBoundsAndIdealSamplingEstimates(m, pt, rect, out, NULL, NULL)`. |
| `MIL3DCalcProjected2DBounds` | 0x7FF4E153F40 | `HRESULT (CMatrix<Local3D,PageInPixels> const *, CMilPointAndSize3F const *, CRectF<PageInPixels> *)` | All three non-null, else `E_INVALIDARG` (line 93). Then `CalcProjectedBounds<PageInPixels>(m, pt, rect, NULL)`. |

### 2.8 Other exports and entry points

- `MilCoreClientIsDwm` (export RVA 0x7FF4E0B44CC): the body is a bare `ret` (IDA prints `retn 0`). See 2.9.
- Not in the original: `MilInput_Start` @55, `MilInput_Stop` @56, `MilInput_RequestCursorUpdate` @57 (PORT10,
  `src/platform/MitInput.h`, extern "C"): the Master Input Thread, for udwm's extended frames (`dwmcore.md` §9);
  `MilInput_HitTestMouse` @58 (`src/platform/DragRegions.cpp`): the interaction that takes a mouse move or a button going
  down over a top-level window, as that window, a duplicate of its input sink and its transform to the screen (`dwmcore.md` §9, `CMilInteractionDuce.md`).
- `_DllMainStartup`: section 1.1.
- `MILCreateBitmapFromMemory` (0x7FF4E0E2E20) and `MILHrCreateBitmapFromMemory` (0x7FF4E0DD138) are not exports; they
  are internal helpers used by `MILCreateEffectList`, see section 6.

### 2.9 Export names that do not match their code

| Export name | Export RVA | What the code is | Notes |
|---|---|---|---|
| `MilConnection_RecordUCE` | 0x7FF4E0B44A8 | `xor eax,eax; ret`: returns S_OK, does nothing. IDA name is `CFillTessellator::SendGeometryModifiers` (folded). | A stub. Probably the UCE recorder is compiled out in SP1 (guess). |
| `MilCoreClientIsDwm` | 0x7FF4E0B44CC | bare `ret`. IDA name is `CHwHWNDRenderTarget::UpdatePresentProperties` (folded). | A no-op. dwmredir's PDB declares it `void MilCoreClientIsDwm(void)` (`?MilCoreClientIsDwm@@YAXXZ`), and dwmredir calls it right before `MilCompositionEngine_InitializePartitionManager` without using a result. Implemented as `void`. |
| `MilTransport_AddRef` | 0x7FF4E0DE1A0 | `mov rax,[rcx]; jmp [rax+8]`: calls the second slot of its first argument. IDA name is `CMILCacheableResource::CacheRelease` (folded). | dwmredir's PDB declares it `ULONG MilTransport_AddRef(HMIL_CONNECTION__ *)` (`?MilTransport_AddRef@@YAKPEAUHMIL_CONNECTION__@@@Z`): the AddRef counterpart of `MilTransport_Release` (`vtbl[+0x10]`). |

`MilConnection_RecordUCE` is the only export with no decorated name anywhere (no client imports it); `src/dwmcore.def` exports
it, and `MILCreateFactory` (extern "C" in the original), undecorated. Every other export is a C++ function exported under its
undecorated name; the `.def` maps each name to the PDB's decorated symbol, so the build checks our signatures against the
original's.

Verified by reading the disassembly (`tools/fn.py ... asm`). Re-implementation must reproduce the code, not the name.

---

## 3. Instrumentation, error handling, stack capture, ETW

Source file hints in the strings: the instrumentation code is `d:\w7rtm\windows\dwm\shared\util\utillib\debugbreak.cpp`
(assert and unexpected-error messages carry the line numbers 0xB2 = 178 and 0xDE = 222 in that file).

### 3.1 Error helpers

| Function | Address | Behavior |
|---|---|---|
| `DoStackCapture(int hr, UINT line)` | 0x7FF4E110CA4 | `DoStackCapture(0, hr, line)`. |
| `DoStackCapture(UINT skip, int hr, UINT line)` | 0x7FF4E110CB4 | Calls `EnsureStackCaptureRegisteredWithWER`. Takes the next record of a ring of 256 records in `g_StackCaptureFrames` (0x7FF4E18FAC0, 256 x 40 bytes = 10240 bytes), index `g_nCurrentStackCaptureIndex` (0x7FF4E189040, `(uint8)(idx+1)` with an interlocked compare-exchange). Record: `+0x00` hr (dword), `+0x04` thread id (dword), `+0x08` line (dword), `+0x10` three 8-byte return addresses from `RtlCaptureStackBackTrace(skip + 1, 3, frames, 0)`. If the capture returns 0, the 18 bytes of frames are filled with `0xE0`. |
| `EnsureStackCaptureRegisteredWithWER()` | 0x7FF4E110D68 | Once (`dword_7FF4E18904C` interlocked flag): `GetModuleHandleW("kernel32.dll")`, `GetProcAddress("WerRegisterMemoryBlock")`; if present, registers `g_StackCaptureFrames` (10240 bytes) and `&g_nCurrentStackCaptureIndex` (4 bytes) with WER. |
| `IsOOM(int hr)` | 0x7FF4E0F6E40 | `TRUE` if `hr` is one of the 9 out-of-memory codes in the table at 0x7FF4E18A0D8 (see 3.3). The table is filled at first use (flag `dword_7FF4E1890E8` bit 0). |
| `IsHRInList(int hr, const int *list, UINT count)` | 0x7FF4E0F6F40 | Linear search over `count` dwords. Returns 1 if found; `count == 0` returns 0. |
| `MilInstrumentationCheckHR(UINT flags, const int *list, UINT count, int hr, UINT line)` | 0x7FF4E0F6EA8 | See 3.2. |
| `MilInstrumentationHandleFailure(UINT kind, int hr, UINT flags, UINT line)` | 0x7FF4E154D38 | See 3.2. |
| `MilInstrumentationBreak(UINT flags, bool)` | 0x7FF4E1550A0 | See 3.2. |
| `MilUnexpectedError(int hr, const WCHAR *where)` | 0x7FF4E155004 | Formats `"MIL FAILURE: Unexpected HRESULT 0x%08x in caller: %s"` with `StringCchPrintfW`, `DbgPrintEx(101, 0, "%S\n")`. If `sub_7FF4E154F78()` (registry `HKLM\Software\Microsoft\Avalon.Graphics\BreakOnUnexpectedErrors` != 0), `AssertW("This break is due to an unexpected HRESULT in the caller, not this method...", 0, "MilUnexpectedError", debugbreak.cpp, 178)`. |
| `MilShipAssert(ULONG code, long hr)` | 0x7FF4E16C26C | `LoadLibraryW("ntdll.dll")`, `GetProcAddress("ShipAssert")`; if present calls `ShipAssert(86017, hr)`, then `FreeLibrary`. |
| `AssertW(msg, cond, func, file, line)` | 0x7FF4E1551C4 | Builds the assertion text (`"Function: ..., "`, `"\n***  "` prefix), prints it with `DbgPrintEx`, decides whether to break (checks `IsKernelDebuggerPresent`, `IsDebuggerPresent`), and offers a debug break. Its body is about 130 lines; it is only a debug aid. |
| `IsKernelDebuggerEnabled()` | 0x7FF4E155104 | Cached (`byte_7FF4E195348`) result of `NtQuerySystemInformation(SystemKernelDebuggerInformation-like class)`. |
| `IsKernelDebuggerPresent()` | 0x7FF4E155154 | Cached `NtQuerySystemInformation` pair (`byte_7FF4E195274`, `..275`); returns 1 only when the kernel debugger is present and not disabled. |
| `sub_7FF4E154FB8()` | 0x7FF4E154FB8 | `!g_fDisableInstrumentationBreaks` and registry `HKLM\Software\Microsoft\Avalon.Graphics\DisableInstrumentationBreaking` == 0 (DWORD). Breaks are enabled unless disabled. |
| `sub_7FF4E154F78()` | 0x7FF4E154F78 | Registry `HKLM\Software\Microsoft\Avalon.Graphics\BreakOnUnexpectedErrors` (DWORD, default 0). |
| `CheckGUIHandleQuota(kind, hrAtQuota, hrBelowQuota)` | 0x7FF4E154D9C | Reads `GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS=0)`. Quota `g_GUIHandleQuota` (0x7FF4E195210, a `GUIHandleQuotaInfo *`, used as a DWORD) is set on first use from `HKLM\Software\Microsoft\Windows NT\CurrentVersion\Windows` value `lpValueName` (0x7FF4E195218 -> `L"GDIProcessHandleQuota"` at 0x7FF4E182EC0; default 10000), quota = `v - v/8`. Returns `0x8007000E` when the count is at or above the quota, else `0x88980003` (the third argument is ignored in the binary; both return values are constants). Callers in `CMilGdiSpriteBitmap` pass `(0, E_OUTOFMEMORY, 0x88980003)`. |
| `TranslateDXGIorD3DErrorInContext(int hr, DXGIFunctionContext::Enum ctx, int *out)` | 0x7FF4E0B1864 | Context-dependent translation of DXGI and D3D errors. Returns 1 and writes `*out` when the code applies, else returns 0 and leaves `*out` alone. Sets `*out = E_OUTOFMEMORY` for `DXGI_ERROR_DEVICE_REMOVED`-like codes in some contexts (see 3.4). |

### 3.2 MilInstrumentationCheckHR and its flags (decoded from the asm, 0x7FF4E0F6EA8)

The pseudocode loses the second and third parameters (LTCG keeps them in `r10`/`r11`). The asm shows the logic:

```
MilInstrumentationCheckHR(flags, list, count, hr, line):   // list may be NULL; count 0 means "use the default"
    oom = IsOOM(hr)
    if (flags & 0x10) and oom:                       goto FAIL       // always report OOM
    if (flags & 0x02):                               // "trap list": report hr that IS in the list
        if IsHRInList(hr, list, count):              goto FAIL
    else:                                            // "expected list": report hr that is NOT in the list
        if list == NULL or count == 0: list = OOM9, count = 9        // default = the 9 OOM codes
        if not IsHRInList(hr, list, count):          goto FAIL
    if (flags & 0x04) and oom:  DoStackCapture(1, hr, line)           // capture but don't break
    return
FAIL:
    MilInstrumentationHandleFailure(1, hr, flags, line)
```

Flag names (guess for the names; the effects are read from the code and covered by `Instrumentation_CheckHRFlags`):
`0x01` break (`MilInstrumentationBreak`), `0x02` trap-list mode, `0x04` stack capture (of reported failures, and of OOM codes
even when they are expected), `0x08` break only when a kernel debugger can catch it, `0x10` report every OOM and exit the
process when no user debugger is attached. The breakpoints are gated by `sub_7FF4E154FB8` (the
registry switch). `MilInstrumentationHandleFailure(1, hr, flags, line)`:

```
if (flags & 0x04): DoStackCapture(2, hr, line)
if (flags & 0x10) and IsOOM(hr) and !IsDebuggerPresent(): ExitProcess(hr)    // unrecoverable OOM
if (flags & 0x01): MilInstrumentationBreak(flags, 0)
```

`MilInstrumentationBreak(flags)`: if `sub_7FF4E154FB8()` (breaks enabled) and (`!(flags & 8)` or the kernel debugger is
present or (no user debugger and kernel debugger enabled)): `AssertW("Unexpected HRESULT in MilInstrumentation* caller", 0,
"MilInstrumentationBreak", debugbreak.cpp, 222)`.

The static tables used by `MilInstrumentationCheckHR`:

| Table | Address | Contents (9 dwords each) |
|---|---|---|
| `OOM9` (default list) | 0x7FF4E18A0B0 | 0x8007000E (E_OUTOFMEMORY), 0x8007000E, 0x80070008 (ERROR_NOT_ENOUGH_MEMORY), 0x800705AA (ERROR_NO_SYSTEM_RESOURCES), 0x800705AF (ERROR_COMMITMENT_LIMIT), 0xD000009A, 0xD000012D, 0xD0000017, 0xD0000044 |
| `IsOOM` table | 0x7FF4E18A0D8 | same values as OOM9 |
| flags word of the default table | 0x7FF4E1890F0 (bit 0 = initialised) | |
| flags word of IsOOM table | 0x7FF4E1890E8 (bit 0 = initialised) | |
| "trap list" for MilTransport_Create | 0x7FF4E182150 (.rdata) | `{0x88980415, 0x88980416}` used with count 2 |

The `0xD0000xxx` values are NTSTATUS codes with the customer bit (0x10000000) set: `0xC000009A`
STATUS_INSUFFICIENT_RESOURCES, `0xC000012D` STATUS_COMMITMENT_LIMIT, `0xC0000017` STATUS_NO_MEMORY, `0xC0000044`.
The `0x88980xxx` values are MIL/WGX codes (`MILERR_*`/`WGXERR_*`, names unverified).

Where `MilTransport_Create` calls `MilInstrumentationCheckHR(4, &dword_7FF4E182150, 2, hr, line)`: flags 4, so a
failure is reported unless `hr` is `0x88980415` or `0x88980416`. A plain `E_INVALIDARG` is therefore reported.

### 3.3 Other instrumentation globals

- `g_uMilPerfInstrumentationFlags` (0x7FF4E18CE84): set by `SetMilPerfInstrumentationFlags` (2.7).
- `g_fDisableInstrumentationBreaks` (0x7FF4E195319, bool).
- `g_fOcclusionSupport_DisableOcclusionHint`, `g_fForceOcclusionOptimization` (0x7FF4E195318, 0x7FF4E195314): see section 8.

### 3.4 DXGI/D3D error translation (`TranslateDXGIorD3DErrorInContext`)

Read in full from the pseudocode (the switch is a chain of `ctx - k` tests). Returns TRUE and sets `*out` when the code is one
the context knows, FALSE otherwise (`*out` untouched). "Lost" = `DXGI_ERROR_DEVICE_RESET`, `DXGI_ERROR_DEVICE_REMOVED`,
`DXGI_ERROR_NOT_CURRENTLY_AVAILABLE`, `DXGI_ERROR_DRIVER_INTERNAL_ERROR`; "status" = `0xD000007A`, `0xD000000D`, `0xD0000056`,
`0xD0000001`. `MILERR_NO_HARDWARE_DEVICE` = `0x8898008D`, `MILERR_DISPLAYSTATEINVALID` = `0x88980006`.

| ctx | Codes | `*out` |
|---|---|---|
| 0 | lost | `MILERR_NO_HARDWARE_DEVICE` |
| 1 | lost, `DXGI_ERROR_DEVICE_HUNG`, `0x8876017C` (D3DERR_OUTOFVIDEOMEMORY), `DXGI_STATUS_MODE_CHANGED` | `MILERR_NO_HARDWARE_DEVICE` |
| 2 | `DXGI_ERROR_NOT_FOUND`, `E_INVALIDARG` / lost | `MILERR_DISPLAYSTATEINVALID` / `MILERR_NO_HARDWARE_DEVICE` |
| 3 | `DXGI_ERROR_UNSUPPORTED` / lost, `DXGI_ERROR_NOT_FOUND`, `DXGI_STATUS_MODE_CHANGED`, `DXGI_ERROR_MODE_CHANGE_IN_PROGRESS` | `MILERR_DISPLAYSTATEINVALID` / `MILERR_NO_HARDWARE_DEVICE` |
| 4 | status, `E_INVALIDARG`, `0x8007001F`, `0x80070032`, `E_ACCESSDENIED` / lost | `MILERR_DISPLAYSTATEINVALID` / `MILERR_NO_HARDWARE_DEVICE` |
| 5 | status, `MILERR_WIN32ERROR` | `MILERR_DISPLAYSTATEINVALID` |
| 6 | lost | `MILERR_NO_HARDWARE_DEVICE` |
| 7 | `0x88760873`, `E_INVALIDARG`, `DXGI_ERROR_DEVICE_REMOVED`, `DXGI_ERROR_DEVICE_RESET`, `MILERR_DISPLAYSTATEINVALID`, `MILERR_NO_HARDWARE_DEVICE` | `S_OK` |
| 8 | `0x88760873`, `E_INVALIDARG`, `0x8876017C`, `DXGI_ERROR_NOT_FOUND` / `MILERR_ADAPTER_NOT_FOUND` | `S_OK` / itself |
| 9 | `0x88760873`, `E_INVALIDARG`, `DXGI_ERROR_DEVICE_REMOVED`, `DXGI_ERROR_DEVICE_RESET`, `0x8876017C` | `S_OK` |
| 10 | `WINCODEC_ERR_UNSUPPORTEDOPERATION` | `E_OUTOFMEMORY` |
| 11 | `WINCODEC_ERR_NOTINITIALIZED`, `MILERR_NO_HARDWARE_DEVICE`, `MILERR_DISPLAYSTATEINVALID`, `0x88760873`, `E_INVALIDARG`, `DXGI_ERROR_DEVICE_REMOVED`, `DXGI_ERROR_DEVICE_RESET`, `0x8876017C`, `0xC026200B`, `MILERR_ADAPTER_NOT_FOUND` | `S_OK` |
| 12 | lost, `0x88760873`, `E_INVALIDARG` | `MILERR_DISPLAYSTATEINVALID`, but the function returns **FALSE** |
| 13 | `E_HANDLE`, `E_INVALIDARG`, `0x80070490`, `0xC026200B` | `S_OK` |
| 14 | `0xC026200B` (ERROR_GRAPHICS_PRESENT_REDIRECTION_DISABLED), `0x80070490`, `E_HANDLE` | `S_OK` |
| 15 | as 14, plus `E_INVALIDARG` | `S_OK` |

Other contexts return FALSE. The context names (`DXGIFunctionContext::Enum`) are not in the binary. Checked against the
original for contexts -1..17 and every listed code (`Diff_TranslateDXGIorD3DErrorInContext`).

### 3.5 ETW (Event Tracing for Windows)

- Providers: `Microsoft_Windows_Dwm_Core_Provider` (handle `Microsoft_Windows_Dwm_CoreHandle`, 0x7FF4E18CEA0; context
  0x7FF4E18C5E0) and `Microsoft_Windows_DesktopWindowManager_Diag_Tracing_Provider` (handle at 0x7FF4E18FA18, context
  0x7FF4E18FA20). Both registered in `DwmCoreDllMain` (1.2) and unregistered on detach.
- `McGenEventRegister` (0x7FF4E107250), `McGenControlCallbackV2` (0x7FF4E107278), `McGenEventUnregister` (0x7FF4E153F80):
  the manifest-generated helpers (`mc.exe`). Context layout: section 1.2.
- `TemplateEventDescriptor(ctx, EVENT_DESCRIPTOR *)` (0x7FF4E141180): `EventWrite(Microsoft_Windows_Dwm_CoreHandle, desc, 0, 0)`.
- 36 `Template_<sig>` writers, generated with the 109 `EVTDESC_*` descriptors into `src/EtwEvents.h` by `tools/gen_etw.py`. Each writes one
  `EVENT_DATA_DESCRIPTOR` per field: `x` 8 bytes, `q` and `d` 4, `f` a float, `n` a pointer to a fixed size (16, 40 or, in `nxxqnx`, 8). `NRk`
  ends with an array of `(the q before it) * cbItem` bytes; `N16` with a fixed 2048 bytes. Writers that always write one event ignore their descriptor
  argument and name it themselves. `Diff_EtwWriters` compares each with the original, byte for byte. The event names and field names are in the manifest
  in the `WEVT_TEMPLATE` resource (copied into the DLL with the other resources).
- The guard at each event (`EtwEnabled`, `ETW_EVENT`): provider enabled, `Level` 0 or at least the event's, `MatchAnyKeyword & keyword` non-zero and
  `MatchAllKeyword & keyword == MatchAllKeyword`. Every event of the Core provider has keyword `0x8000000000000001`, level 4 or 5. `CDrawingContext`
  also skips its events while bounding. Four sites use `EventEnabled` instead, because they do work for the event first.
- The Diag provider has two events, `DesktopWindowManager_DiagStats` and `_DWMResponsiveness` (level 4, keyword `0x8000000002000000`).

### 3.6 WinSqm (Windows Customer Experience telemetry)

`docs/CDwmCoreWinSqm.md`.

### 3.7 Constants

- Breakpoint and line sources: debugbreak.cpp lines 178 (MilUnexpectedError) and 222 (MilInstrumentationBreak).
- `ShipAssert` code `86017` (= 0x14FC1) in `MilShipAssert`.
- `DXGI` and D3D error values: 3.4.

---

## 4. Pixel-format conversion (`Convert_*`, `Quantize_*`, `Copy_*`, `GammaConvert_*`, `Alpha*`, `Dither*`, `GetOp_*`)

About 110 scan-line operators, all of one shape. The imaging pipeline (WIC-like `IMILBitmapSource`/`IMILBitmapLock`
readers, `CFormatConverter`, `CBitmap`) picks one operator per format pair with a `GetOp_*` selector (4.3) and calls it
once per scan line (or per row chunk).

### 4.1 Calling convention

```
void Op(const PipelineParams *p, const ScanOpParams *s);
```

PipelineParams (only the fields the operators read):

| Offset | Type | Meaning |
|---|---|---|
| +0x00 | DWORD | x origin of the row (dither matrix phase) |
| +0x04 | DWORD | y origin of the row (dither matrix phase) |
| +0x08 | DWORD | `width` in pixels (the loop count) |
| +0x0C | DWORD | dither enable (nonzero: use the dithered variant, e.g. `Dither_32bppARGB_565`) |

ScanOpParams (only the fields the operators read):

| Offset | Type | Meaning |
|---|---|---|
| +0x00 | BYTE * | destination scan line |
| +0x08 | BYTE * | source scan line |
| +0x18 | void * | operator data: a palette pointer (`*(QWORD*)(p+0x18)` points at a struct whose +8/+12 are the 0/1 colours, Convert_1 family) or a dither state (4.5) |

Constants:

| Name | Address | Value |
|---|---|---|
| `c_rWeightRed` | 0x7FF4E1923D0 | 0.299 (float) |
| `c_rWeightGreen` | 0x7FF4E1923D4 | 0.587 (float) |
| `c_rWeightBlue` | 0x7FF4E1923D8 | 0.114 (float) |
| (unnamed, `a333333333333`) | 0x7FF4E195248 | 0.7 (double) |
| `GammaLUT_sRGB_to_scRGB` | 0x7FF4E17F180 | `float[256]`; entry k = 255 * sRGB_to_linear(k/255). Entry 1 = 0.0773993808 (= 255 x 0.000303527). |
| `GammaLUT_scRGB_to_sRGB` | 0x7FF4E17B540 | `unsigned char[3355]`; index = floor(v * 3354 + 0.5) for linear v in (0, 1). Output = sRGB byte. |
| 4x4 ordered-dither threshold | 0x7FF4E181580 | `dword[16]`: 0,4,1,5,6,2,7,3, ... (Bayer-like order). Used by `Dither_*` and `Ordered16Dither`. |

### 4.1a MilPixelFormat values

`MilPfToWic` maps a value N <= 31 to the WIC GUID `{6FDDC324-4E03-4BFE-B185-3D77768DC9NN}` (`GUID_WICPixelFormatDontCare` with
the last byte replaced), so the values are WIC's own numbering; the names below are the WIC GUIDs' (`src/PixelFormat.h`). The
values above 31 are the ones `MilPfToWic` and `HrWicPfToMil` list explicitly. Bits per pixel from `GetPixelFormatSize` (0 =
not handled there).

| Value | Name (GUID_WICPixelFormat*) | bpp | Value | Name | bpp |
|---|---|---|---|---|---|
| 0 | DontCare | 0 | 22 | 64bppRGBA | 64 |
| 1 | 1bppIndexed | 1 | 23 | 64bppPRGBA | 64 |
| 2 | 2bppIndexed | 2 | 24 | 96bppRGBFixedPoint | 96 |
| 3 | 4bppIndexed | 4 | 25 | 128bppRGBAFloat | 128 |
| 4 | 8bppIndexed | 8 | 26 | 128bppPRGBAFloat | 128 |
| 5 | BlackWhite | 1 | 27 | 128bppRGBFloat | 128 |
| 6 | 2bppGray | 2 | 28 | 32bppCMYK | 32 |
| 7 | 4bppGray | 4 | 29 | 64bppRGBAFixedPoint | 64 |
| 8 | 8bppGray | 8 | 30 | 128bppRGBAFixedPoint | 128 |
| 9 | 16bppBGR555 | 16 | 31 | 64bppCMYK | 64 |
| 10 | 16bppBGR565 | 16 | 44 | 40bppCMYKAlpha | 40 |
| 11 | 16bppGray | 16 | 45 | 80bppCMYKAlpha | 80 |
| 12 | 24bppBGR | 24 | 67 | 8bppAlpha | 0 |
| 13 | 24bppRGB | 24 | 68 | 32bppRGBA | 32 |
| 14 | 32bppBGR | 32 | 69 | 32bppPRGBA | 32 |
| 15 | 32bppBGRA | 32 | 70 | 16bppBGRA5551 | 0 |
| 16 | 32bppPBGRA | 32 | 71 | 48bppBGR | 0 |
| 17 | 32bppGrayFloat | 32 | 72 | 64bppBGRA | 0 |
| 18 | 48bppRGBFixedPoint | 48 | 73 | 64bppPBGRA | 0 |
| 19 | 16bppGrayFixedPoint | 16 | 74 | 48bppBGRFixedPoint | 0 |
| 20 | 32bppBGR101010 | 32 | 75 | 64bppBGRAFixedPoint | 0 |
| 21 | 48bppRGB | 48 | | | |

`HrWicPfToMil` returns `WINCODEC_ERR_UNSUPPORTEDPIXELFORMAT` (with `DontCare`) for an unknown GUID and for
`GUID_WICPixelFormatDontCare` itself (the pseudocode loses that path); `MilPfToWic` returns `E_FAIL` for values it does not
map. The DXGI pairs (`PixelFormatToDXGIFormat` / `DXGIFormatToPixelFormat`, whose bool selects the premultiplied MIL format):
8 <-> R8_UNORM, 14 <-> B8G8R8X8, 15/16 <-> B8G8R8A8, 20 <-> R10G10B10A2, 22/23 <-> R16G16B16A16_UNORM (and _FLOAT to 22/23),
25/26 <-> R32G32B32A32_FLOAT, 68/69 <-> R8G8B8A8. All of section 4.2's format functions are checked against the original
(`Diff_PixelFormatTables`).

### 4.2 Helpers

| Function | Address | Behavior |
|---|---|---|
| `ReadUnalignedScanline(dst, src, cbRow, bpp)` | 0x7FF4E168110 | Copies one scan line of `bpp`-bit samples from a row that is not byte aligned. |
| `WriteUnalignedScanline(dst, src, cbRow, bpp)` | 0x7FF4E1681A8 | Inverse of the above. |
| `Quantize_8_4`, `Quantize_8_2`, `Quantize_8_1` | 0x7FF4E16828C, 0x7FF4E1682E0, 0x7FF4E168330 | Pack 8-bit samples to 4/2/1-bit samples (high nibble first). `Quantize_8_4`: `dst[i] = (16 * src[2i]) \| (src[2i+1] & 0xF)`, and an odd tail sample into the high nibble. |
| `GetPixelFormatSize(fmt)` | 0x7FF4E0F42E8 | Bits per pixel for `MilPixelFormat::Enum` (switch; e.g. 1, 2, 4, 8, 16, 24, 32, 48, 64, 128 bits). |
| `HasAlphaChannel(fmt)` | 0x7FF4E16B858 | `MilPixelFormat` version (DXGI version at 0x7FF4E0B57C0). |
| `HasLowPrecisionAlphaChannel(DXGI)` | 0x7FF4E0D8540 | TRUE for 8-bit-alpha formats. |
| `GetHighPrecisionAlphaFormat(DXGI *)` | 0x7FF4E16B898 | Maps a low-precision alpha format to a high-precision one (in place). |
| `IsPremultipliedFormOf(a, b)` | 0x7FF4E16B8CC | TRUE if `a` is the premultiplied form of `b`. |
| `IsNoAlphaFormOf(a, b)` (two versions) | 0x7FF4E10DA3C (DXGI), 0x7FF4E16B8F4 (MilPixelFormat) | TRUE if `a` is the no-alpha form of `b`. |
| `IsValidDitherType`, `IsValidPaletteType` | 0x7FF4E10D83C, 0x7FF4E10D860 | Range checks on `MilBitmapDitherType` / `MilBitmapPaletteType` enums. |
| `CheckAlphaRatio(double)` | 0x7FF4E10D814 | Validates an alpha ratio argument (not read in detail). |
| `PixelFormatToDXGIFormat(MilPixelFormat)` | 0x7FF4E0E3240 | Switch. Results (DXGI numbers): 8 -> R8_UNORM (61), 14 -> B8G8R8X8_UNORM (88), 16 -> B8G8R8A8_UNORM (87), 20 -> R10G10B10A2_UNORM (24), 23 -> R16G16B16A16_UNORM (11), 26 -> R32G32B32A32_FLOAT (2), 69 -> R8G8B8A8_UNORM (28). Everything else (including 27) returns 0. |
| `DXGIFormatToPixelFormat(DXGI, bool)` | 0x7FF4E0E55A0 | Inverse map (the bool selects the no-alpha form). |
| `MilPfToWic(MilPixelFormat, GUID *)` | 0x7FF4E162F88 | Maps to a WIC `GUID_WICPixelFormat*`. |
| `HrWicPfToMil(GUID const &, MilPixelFormat *)` | 0x7FF4E164FD8 | Inverse; returns an error on unknown GUIDs (exact code not read). |
| `GetNearestInterchangeFormat(DXGI)` / `(MilPixelFormat)` | 0x7FF4E10DFD4 / 0x7FF4E169B4C | Format used as the interchange (32bppARGB or 128bppABGR) for a source format. |
| `GetOp_Copy(DXGI)` / `(MilPixelFormat)` | 0x7FF4E10D9F4 / 0x7FF4E169E7C | Selector, see 4.3. |
| `CloneColorPaletteResize(pal, n, m)` | 0x7FF4E169F30 | Copies a palette into a new palette of size `m`. |
| `PaletteInsertUniqueColors(pal, colors, n, max)` | 0x7FF4E166918 | Adds distinct colours, up to `max`. |
| `ColorReduce_CreateMedianCut(...)` | 0x7FF4E169228 | Median-cut palette builder (for indexed output). |
| `CalcHomogeneousClipTo2D` / ... | section 5 | (not here) |
| `Unpremultiply`, `Premultiply`, `ClampAndPremultiply` | 0x7FF4E16B914, 0x7FF4E16B9A0, 0x7FF4E17378C | Alpha premultiply on the packed ARGB uint32 (`Premultiply(uint)`) and on `_D3DCOLORVALUE` (`Premultiply(_D3DCOLORVALUE *)` at 0x7FF4E0EBE9C). |
| `Convert_sRGB_UINT16_To_scRGB_float(u16)` | 0x7FF4E16BBCC | `v = (65281 * a) >> 8`, `idx = a / 257`; linear interpolate `GammaLUT_sRGB_to_scRGB`; multiply by `1/255`. |
| `Convert_scRGB_float_To_sRGB_UINT16(float)` | 0x7FF4E16BC30 | Clamp, LUT search (`GammaLUT_scRGB_to_sRGB`, 3354-step index) and a binary-style search of the inverse table at `unk_7FF4E17F184`; returns a 16-bit code (0xFFFF above 1.0). |
| `Convert_MilColorB_sRGB_To_MilColorF_scRGB(uint, _D3DCOLORVALUE &)` | 0x7FF4E0E7524 (and 0x7FF4E16BDA0 sRGB variant) | Unpack 0xAARRGGBB to float RGBA (sRGB decode with the LUT). |
| `Convert_MilColorF_scRGB_To_MilColorB_sRGB(_D3DCOLORVALUE const *)` | 0x7FF4E16BA4C | Float scRGB to packed 0xAARRGGBB (encode with the LUT). |
| `Convert_MilColorF_scRGB_To_MilColorF_sRGB` | 0x7FF4E0B9F6C | Float scRGB to float sRGB (LUT encode per channel, alpha unchanged). |
| `Convert_MilColorF_sRGB_To_MilColorF_scRGB(const _D3DCOLORVALUE &)` | OpenDWM | A D2D colour (DirectComposition's layer, heat-map and redraw-region colours: sRGB, not premultiplied) as dwmcore's solid colours are, scRGB: each channel clamped to 0..1 (NaN to 0) and decoded with `Convert_sRGB_UINT16_To_scRGB_float` at 16 bits; alpha clamped to 0..1. |
| `Convert_MilColorF_scRGB_To_Premultiplied_*` | 0x7FF4E0D81B0, 0x7FF4E0EC258 | Encode then premultiply. |
| `GetPixelFormatSize`, `DXGIFormatToPixelFormat` | see above | |
| `CalcRenderTargetFormat(DXGI, flags, DXGI *)` | 0x7FF4E153FAC | Section 6. |

### 4.3 Operator selectors (`GetOp_*`)

Each selector is a switch over the format and returns an operator (or NULL). The tables below were generated from the
pseudocode by a parser that tracks `v = a1 - k` chains; cases marked "(read)" were read by hand.

**GetOp_ConvertFormat_ToInterchange(MilPixelFormat)** (0x7FF4E169D24): source to 32bppARGB / 64bppARGB / 128bppABGR
interchange.

| Format | Operator | Format | Operator |
|---|---|---|---|
| 1 | Convert_1_32bppARGB | 14 | Quantize_32bppARGB_32RGB |
| 2 | Convert_2_32bppARGB | 16 | AlphaDivide_32bppPARGB |
| 3 | Convert_4_32bppARGB | 17 | GammaConvert_32bppGrayFloat_128bppABGR |
| 4 | Convert_8_32bppARGB | 18 | Convert_48_64bppARGB |
| 5 | Convert_1BW_32bppARGB | 19 | Convert_16bppGray_64bppARGB |
| 6 | Convert_2Gray_32bppARGB | 20 | Convert_32bppRGB101010_64bppARGB |
| 7 | Convert_4Gray_32bppARGB | 21 | Convert_48bppRGB_64bppARGB |
| 8 | Convert_8Gray_32bppARGB | 23 | AlphaDivide_64bppPARGB |
| 9 | Convert_555_32bppARGB | 26 | AlphaDivide_128bppPABGR |
| 10 | Convert_565_32bppARGB | 27 | Quantize_128bppABGR_128RGB |
| 11 | GammaConvert_16bppGrayInt_128bppABGR | 28 | Convert_32bppCMYK_64bppARGB |
| 12 | Convert_24_32bppARGB | 13 | Convert_24BGR_32bppARGB |

Other values (0, 15, 22, 24, 25, >28): NULL. (Read: the case 13 and 12 pair is `Convert_24BGR` for 13, `Convert_24` for 12.)

**GetOp_ConvertFormat_ToInterchange(DXGI_FORMAT)** (0x7FF4E169CE4): R16G16B16A16_FLOAT (10) -> `Convert_64bppABGRFloat_128bppABGR`;
R10G10B10A2_UNORM (24) -> `Convert_32bppABGR2101010_64bppABGR`; R8G8B8A8_UNORM (28) -> `Convert_32bppABGR_32bppARGB`;
B8G8R8X8_UNORM (88) -> `Quantize_32bppARGB_32RGB`; else NULL.

**GetOp_ConvertFormat_InterchangeToNonHalftoned(DXGI_FORMAT)** (0x7FF4E169B94): 10 -> `Convert_128bppABGR_64bppABGRFloat`;
24 -> `Convert_64bppABGR_32bppABGR2101010`; 28 -> `Convert_32bppABGR_32bppARGB`; 88 -> `Quantize_32bppARGB_32RGB`; else NULL.
**GetOp_ConvertFormat_InterchangeToNonHalftoned(MilPixelFormat)** (0x7FF4E169BD4): nested if-chain (about 30 formats, read
from 0x7FF4E169BD4..0x7FF4E169CE4). Known entries: 17 -> `GammaConvert_128bppABGR_32bppGrayFloat`, 0 -> `Convert_32bppARGB_8Gray`,
`Quantize_32bppARGB_24`, `Quantize_32bppARGB_24BGR`, `GammaConvert_128bppABGR_16bppGrayInt`, `Quantize_64bppARGB_48`,
`Quantize_64bppARGB_16bppGray`, `Quantize_128bppABGR_32bppRGB101010`, `Convert_64bppARGB_48bppRGB`, `AlphaMultiply_64bppARGB`,
`AlphaMultiply_128bppABGR`, `Quantize_64bppARGB_32bppCMYK` (partial; re-read the pseudocode for the rest).

**GetOp_Copy(MilPixelFormat)** (0x7FF4E169E7C): 1, 5 -> Copy_1; 3 -> Copy_4; 4, 8 -> Copy_8; 9, 10 -> Copy_16;
12, 13 -> Copy_24; 14..17, 20, 28 -> Copy_32; 21 -> Copy_48; 22, 23 -> Copy_64; 25..27 -> Copy_128; else NULL.

**GetOp_Copy(DXGI_FORMAT)** (0x7FF4E10D9F4): 2 -> Copy_128; 10, 11 -> Copy_64; 24, 28, 87..88 -> Copy_32; else NULL.

**GetOp_ConvertFormat_ToInterchange** and the `GetNearestInterchangeFormat` selectors are the only ones that return
converters to a non-32-bit interchange.

### 4.4 Operator families

Naming: `Convert_<src>_<dst>` (format conversion), `Quantize_<src>_<dst>` (lossy bit reduction), `Copy_<bits>` (straight
memcpy of `bits/8` bytes per pixel; `Copy_1` copies `(width+7)>>3` bytes), `GammaConvert_<src>_<dst>` (sRGB/scRGB
linearisation through the LUTs), `AlphaMultiply_<fmt>` / `AlphaDivide_<fmt>` (premultiply or unpremultiply in place of
the packed value), `Dither_<fmt>` (ordered dither, 4.5), `ErrorDiffusion`, `StandardDither`, `StandardDither8x8`,
`Ordered16Dither`, `NearestColor` (palette index selection, 4.5).

Representative formulas (exact):

- `Convert_32bppARGB_Grayscale`: `y = floor(0.5 + wG*G + wB*B + wR*R)` with the float weights above (BGRA memory order,
  byte 0 = B), then `B = G = R = y`, A copied.
- `Convert_1_32bppARGB`: each bit `b` (MSB first) writes palette colour `c1` (if set) or `c0` (if clear) as a 32-bit value; the
  palette comes from `*(ScanOpParams + 0x18)` (4.1).
- `Quantize_32bppARGB_555`: `out = ((p >> 3) & 0x1F) | (((p >> 11) & 0x1F) << 5) | (((p >> 19) & 0x1F) << 10)` (BGR
  565/555 layout from the B, G, R bytes of the packed value).
- `Quantize_128bppABGR_128RGB`: copies four floats, sets `A = 1.0f` (0x3F800000).
- `Dither_32bppARGB_565`: if `PipelineParams+0x0C` is nonzero, ordered dither. Threshold index `t = 4*(y & 3) + ((x + i) & 3)` (the
  `x`/`y` phase at PipelineParams +0/+4). Three 16-entry dword tables give the thresholds: B at 0x7FF4E181580, G at 0x7FF4E181540,
  R at 0x7FF4E1814C0. Each channel is `(channel + threshold[t]) >> 3` for B and R, `>> 2` for G (after masking the byte), then a
  lookup in `word_7FF4E1812F0` (B5 and R5 values) and `word_7FF4E181380` (G6 values). Result `B5 + 32*(G6 + (R5 << 6))`, i.e. `B | G<<5 | R<<11`.
  If dithering is disabled it calls `Quantize_32bppARGB_565`.
- `AlphaMultiply_32bppARGB` / `AlphaDivide_32bppPARGB`: premultiply / unpremultiply each colour byte by alpha (not read in
  detail; the exact rounding is in the pseudocode at lines 20466-20579; treat any formula as (guess) until read).

Operators not read individually (assumed to follow the family pattern in their name): `Convert_2_`, `Convert_4_`,
`Convert_8_`, `Convert_2Gray_`, `Convert_4Gray_`, `Convert_8Gray_`, `Convert_24_`, `Convert_24BGR_`, `Convert_48_`,
`Convert_16bppGray_`, `Convert_48bppRGB_`, `Convert_64bppARGB_48bppRGB`, `Convert_32bppCMYK_64bppARGB` (CMYK to ARGB),
`Convert_32bppABGR2101010_64bppABGR`, `Quantize_*` for other formats, `GammaConvert_*` (LUT-based).

### 4.5 Dithering and palette selection

Dither state (ScanOpParams + 0x18 for `StandardDither`, `ErrorDiffusion`):

| Offset | Type | Meaning |
|---|---|---|
| +24 | BYTE[256] | colour-index map: the operator writes `map[idx]` (the palette index) |
| +280 | BYTE | colour for transparent pixels (used when alpha < threshold) |
| +281 | BYTE | alpha threshold: `alpha >= threshold` means opaque |
| +296 | DWORD | matrix size N (4 or 8) |
| +300 | DWORD | matrix height |
| +312 | BYTE * | table of `768 * N * H` bytes: three 256-entry tables per matrix cell (R, G, B contributions) |

`StandardDither`: for each pixel, `cell = (x mod N, y mod H)`. The index is `map[ T[cell][R] + T[cell][G] + T[cell][B] ]`
(each term clamped to a byte). Transparent pixels get `+280`.

`StandardDither8x8`, `Ordered16Dither`, `NearestColor`, `ErrorDiffusion` (about 220 lines, not read in full; probably error diffusion over the row, guess) and `ColorReduce_CreateMedianCut` (palette builder) are the other palette paths.

### 4.6 Remaining notes

- The 32bppARGB layout (memory order B, G, R, A) is the reference for every converter. `Convert_32bppABGR_32bppARGB`
  swaps R and B.
- `Copy_32` copies `width` DWORDs with no swap.
- `Convert_scRGB_float_To_sRGB_UINT16` uses `GammaLUT_scRGB_to_sRGB` and an inverse table at `unk_7FF4E17F184`.
- Alpha premultiply and gamma converters are used by the bitmap pipeline (`CFormatConverter`, `CBitmapLock`,
  `DXGIFormatFromIBitmapLock`, see the class docs).

### 4.7 Re-implementation (layer 3)
`/src/PixelConvert.{h,cpp}` (operators, selectors, palettes), `/src/ColorConvert.cpp` (scalar conversions). Every
operator, every selector result and the scalar conversions match the original bit for bit in
`tests/PixelConvertTests.cpp` (`Diff_ScanOperators`, `Diff_ScanOperatorSelectors`, `Diff_UnalignedScanlines`,
`Diff_ColorConversions`, `Diff_CloneColorPaletteResize`); the pipelines built from them in `Diff_CScanPipeline`
(1,987 pipelines) and `Diff_CFormatConverter` (448 format pairs).

**Tables.** `tools/gen_imaging_tables.py` writes the committed `src/ImagingTables.inc` from the binary: the gamma LUTs
(`GammaLUT_sRGB_to_scRGB` 256 floats at 0x7FF4E17F180, `GammaLUT_scRGB_to_sRGB` 3355 bytes at 0x7FF4E17B540),
`UnpremultiplyTable` (0x7FF4E180EC0), the 565/555 dither values and thresholds, `PALETTE_ATTRIBUTES` and the VGA
colours (CPalette), the DITHERPATTERNs (CHalftone), `CGammaHandler::sc_gammaRatios`, and the two glyph filter tables
(CGlyphRunMaker).

**Behaviour kept from the original** (each commented in `/src`):
- `Quantize_64bppARGB_32bppCMYK` (0x7FF4E16B1C0) never advances the destination (only the last pixel survives), K is
  0 and cyan is `~v + 4`.
- `Convert_32bppCMYK_64bppARGB` writes alpha 0x2000.
- `CCPUInfo::m_fHasMMX` (0x7FF4E195338) is never set, so the MMX branches (`ScanOpNop` instead of the 555/565 dither)
  are dead; the flag stays false.
- `CloneColorPaletteResize`'s fill argument is ignored (new entries opaque black).
- NaN handling read from the asm: `ClampAndPremultiply` clamps to ≤ 1 only (not ≥ 0) and turns NaN into 1;
  `Convert_MilColorF_scRGB_To_MilColorF_sRGB` gives alpha 0 for NaN; the sRGB encoding (`v > 0`, `1 > v`, index
  `(UINT)(int64)floor(v·3354 + 0.5)`) gives 0 for NaN; `Unpremultiply(D3DCOLORVALUE*)` only divides for `a > 0`.
- The original converts some bytes through `floor(x + 0.5)` and `cvttsd2si` to a 32-bit int and others to 64-bit; each
  `/src` conversion follows its asm.

**Other free functions added in layer 3:** `ArrayInsertionSort<MILGradientStop>` (0x7FF4E173D20, see
CGradientTextureGenerator.md), `MILCreateFactory` (exports, `CMILFactory.md`), `HrCreateBitmapFromSource`,
`MILHrCreateBitmapFromMemory`/`MILCreateBitmapFromMemory`, `DXGIFormatFromIBitmapSource`/`Lock`,
`GetBitmapSourceBounds` (`MilImaging.cpp`). The `x + 6291456.25` rounding the binary inlines is
`CFloatFPU::SmallRound` (CGammaHandler, CGlyphRunMaker).

---

## 5. Math and geometry helpers

### 5.1 Layouts

- **D2DMatrix** (a 4x4 float matrix, row-major, 64 bytes): element `m[r*4 + c]` at byte `4*(r*4+c)`. Translation is in
  `m[12] m[13] m[14]` (row 3) and the homogeneous column is `m[3] m[7] m[11] m[15]`. Row-vector convention: `v' = v * M`.
- **CBaseMatrix / CMILMatrix** (2D affine part of the same 4x4 layout): `m[0]` = m11, `m[1]` = m12, `m[4]` = m21,
  `m[5]` = m22, `m[12]` = dx, `m[13]` = dy. Point transform (row-vector):
  `x' = x*m[0] + y*m[4] + m[12]`, `y' = x*m[1] + y*m[5] + m[13]`. `TransformPoint(CBaseMatrix const &, MilPoint2F &)`
  (0x7FF4E0C7FF0) does it in place as float. `TransformPoint(CMILMatrix const &, MilPoint2F const &, GpPointR &)`
  (0x7FF4E11D93C) writes two doubles (`GpPointR`), the same formula with float-to-double conversion.
- **MilRectF** (float): `{left, top, right, bottom}` (offsets 0, 4, 8, 12).
- **D2DVector4**, **D2DVector3**, **D2DVector2**: plain float arrays.

### 5.2 Matrix routines

| Function | Address | Behavior |
|---|---|---|
| `D2DMatrixIdentity(m)` | 0x7FF4E0B5BDC | Identity. |
| `D2DMatrixScaling(m, sx, sy, sz)` | 0x7FF4E0DE54C | `m = diag(sx, sy, sz, 1)`: `m[0]=sx, m[5]=sy, m[10]=sz, m[15]=1`, others 0. |
| `D2DMatrixTranslation(m, dx, dy, dz)` | 0x7FF4E10FCB8 | Identity with `m[12]=dx, m[13]=dy, m[14]=dz`. |
| `D2DMatrixRotationZ(m, angle)` | 0x7FF4E16C2E4 | `m[0]=cos`, `m[1]=sin`, `m[4]=-sin`, `m[5]=cos`, `m[10]=m[15]=1`, the rest zero. Uses msvcrt's `sinf` and `cosf`. |
| `D2DMatrixRotationAxis(m, x, y, z, angle)` | OpenDWM (10240's 0x18014979C) | D3DX's rotation by `angle` radians about the axis, for row vectors, the axis normalized as 10240's `D3DXVec3Normalize` (0x1801499B8): a squared length within FLT_EPSILON of 1 is kept, one at most FLT_MIN gives 0. For DirectComposition's 3D rotations (`CMilRotateTransform3DDuce`, `CMilComponentTransform3DDuce`). |
| `D2DMatrixRotationQuaternion(m, x, y, z, w)` | OpenDWM (10240's 0x18009B5A0) | D3DX's rotation by a unit quaternion, in 10240's order of operations (`1 - 2y² - 2z²`, `2xy + 2wz`, ...). For `CMilComponentTransform3DDuce`'s orientation. |
| `D2DMatrixMultiply(dst, a, b)` | 0x7FF4E0BA5D0 | `dst = a * b` (row-major, the standard 4x4 product): `dst[i*4+j] = sum_k a[i*4+k] * b[k*4+j]`, computed in float with the operation order of the pseudocode. Aliasing (`dst` = `a` or `b`) goes through a temporary. |
| `D2DMatrixMultiplyTranspose(dst, a, b)` | 0x7FF4E0EB89C | `dst = transpose(a * b)` with the same sums as `D2DMatrixMultiply`. |
| `D2DMatrixTranspose(dst, src)` | 0x7FF4E0CA8A0 | Transpose. |
| `D2DMatrixIsIdentity(m)` | 0x7FF4E0BD87C | Exact float compare of all 16 entries against 1 / 0. |
| `D2DMatrixDeterminant(m)` | 0x7FF4E0E7DF0 | Cofactor expansion along row 0 with 2x2 minors of rows 2 and 3 (float arithmetic, operation order as in the pseudocode). Returns float. |
| `D2DMatrixInverse(dst, float *det, src)` | 0x7FF4E11C6A4 | Read in full: 2x2 minors of rows 0-1 and of rows 2-3, the cofactors, `det` (stored when `det` is non-NULL); NULL when `det == 0` or `1/det` (float) is not finite, else `dst = cofactors * (1/det)`. `dst` may be `src`. Every operation order is in `src/MilMath.cpp`; checked bit for bit (`Diff_D2DMatrix`). |
| `D3DXVec4TransformArray(out, outStride, in, inStride, m, count)` | 0x7FF4E0E7CD0 | `out[i] = in[i] * m` (row-vector, 4-component) for `count` elements with strides. The binary is specialized for its caller: 8 elements, 16-byte strides. |
| `D3DXComputeBoundingBox(pts, count, stride, min*, max*)` | 0x7FF4E0ECC44 | Component-wise min and max over `count` `D2DVector3` points (`E_INVALIDARG` for a NULL pointer; zero vectors for `count == 0`). The binary ignores the stride (12, its callers' value). |
| `MatrixAppendScale2D`, `MatrixAppendTranslate2D`, `MatrixPrependTranslate2D`, `MatrixAppendRotate2D` | 0x7FF4E0DE5A8, 0x7FF4E11028C, 0x7FF4E1544B8, 0x7FF4E1544E8 | `m = m * Scaling(sx, sy, 1)`; `m[12] += dx, m[13] += dy`; `m = Translation(dx, dy, 0) * m`; `m = m * RotationZ(angle)`. Undecorated (C) names. |
| `TransformPoint` (two versions) | 0x7FF4E0C7FF0, 0x7FF4E11D93C | 2.1 above. |
| `D2DVec2Length(v)` | 0x7FF4E16C2C4 | `sqrtf(x*x + y*y)`. |
| `Distance(p, q)` (MilPoint2F by value) | 0x7FF4E1549F8 | `sqrtf(dx*dx + dy*dy)`, float. |
| `AreTransformedRectanglesClose(a, b, m, eps)` | 0x7FF4E1548D0 | TRUE when each corner of `a` is within `eps` of the same corner of `b` (squared distances against `eps * eps`; NaN counts as close). The binary does not use `m`. |

### 5.3 Exact-sign determinant (robust predicates)

`ComputeDeterminantExactSign(a, b, c, d, double *out)` (0x7FF4E16DC30) returns the sign of `a*d - b*c` and stores the
double-precision value in `*out`:

```
p = a*d; q = b*c
*out = p - q                       // plain double result
if (p == q && 2^53 < |p|):         // qword_7FF4E189188 = 2^53, set by a static initializer (0 in the file image)
    return CZ64(a)*CZ64(d) compared with CZ64(b)*CZ64(c)   // exact (CZ192::Compare, RobustIntersections.md)
return !(p <= q) ? +1 : (q <= p ? 0 : -1)                   // NaN gives +1
```

The second overload `ComputeDeterminantExactSign(a, b, c, d)` (0x7FF4E16DD4C) returns only the sign: equal products beyond
2^53 are compared with CZ128 digits, equal smaller ones give 0, else `p <= b*c ? -1 : +1`. Both are re-implemented in
`src/RobustIntersections.cpp` and differentially tested (layer 2).
Use the `RobustIntersections` namespace (a separate class doc) for the CZ64/CZ192 arithmetic.

### 5.4 Points, rectangles and ordering

| Function | Address | Behavior |
|---|---|---|
| `RectArea(r)` | 0x7FF4E0B90C0 | `(right - left) * (bottom - top)`, float. |
| `RectF_RBFromParallelogramPointsF(pts, out)` | 0x7FF4E0B941C | TRUE when the four points (in `Transform2DRectToParallelogram`'s order) are an axis-aligned rectangle (point 0 shares x with point 3 and y with point 1, or the other way round); `*out` (optional) receives it. |
| `InflateRectF_InPlace(r, d)` | 0x7FF4E148D60 | `left -= d, top -= d, right += d, bottom += d`, then left/top `floorf` and right/bottom `ceilf` (truncated through int) for values below 2^23 in magnitude. |
| `InflateRectFToPointAndSizeL(rect, &out)` | 0x7FF4E11D058 | The smallest integer rectangle containing `rect` (`Floor` left/top, `Ceiling` right/bottom); `MILERR_BADNUMBER` (`0x8898000A`, line 246) for an inverted rectangle, NaN, or coordinates beyond +-2^30. |
| `AdjustRelativeRectangle(bounds, rect)` | 0x7FF4E0EFC30 | `rect = {x * bounds.w + bounds.x, y * bounds.h + bounds.y, w * bounds.w, h * bounds.h}` in double; a negative or NaN size or a NaN position (either argument; the NaN tests are missing from the pseudocode) gives `{0, 0, -1, -1}` (`0x7FF4E181A20`). |
| `AdjustRelativePoint(bounds, pt)` | 0x7FF4E152848 | The same for a float point, with the bounds narrowed to float first. |
| `ClampRoundedRectangleRadius(radius, float &r)` | 0x7FF4E16D160 | `limit = radius * g_fTranslucent_Draw_Scale` (0.5, 0x7FF4E18CF58); if `r > limit`, `r = limit`. |
| `ClampToZeroOne(double)` | 0x7FF4E16DE4C | Clamp to [0, 1]; NaN gives 1. |
| `YXComparePoints(x1, y1, x2, y2)` | 0x7FF4E16DE78 | Order by `y` first, then `x`: `y1 > y2 -> 1`, `y2 > y1 -> -1`, `x1 > x2 -> 1`, `x1 == x2 -> 0`, else `-1`. |
| `SortByScore<PointXYA>(a, b, c, sa, sb, sc)` | 0x7FF4E15E378 | Sorts three points by a score (in place, three-element sort, not read in detail). |
| `ArrayInsertionSort<MILGradientStop>(arr, n)` | 0x7FF4E173D20 | Insertion sort of gradient stops by offset (template instance). |
| `ClipLine4D(cPlanes, v0, d0[], code0, v1, d1[], code1)` | 0x7FF4E0E83CC | Read in full. Liang-Barsky in double: false when `code0 & code1`; true unchanged when both are 0; for each plane in either outcode, `t = d0 / (d0 - d1)` raises `t0` (plane in `code0`) or lowers `t1`; false when `t0 > t1`; then the clipped ends `(1 - t) * v0 + v1 * t`, written to the vertices whose outcode is non-zero. Specialized for 2 planes. |
| `ClipToSafeDeviceBounds(shape, matrix, rect, shape_out, bool *)` | 0x7FF4E0BB248 | Clips a shape to the safe device bounds (not read in detail). |
| `AreEqualMmTask(a, b)` | 0x7FF4E110ACC | Compares two `DWM_MMTASK` records (fields). |
| `RoundToPow2(n)` | 0x7FF4E0FD840 | Smallest power of two `>= n` (the bit search starts at 1024 or 2^31; values above 2^31 give 0). |
| `ReverseSList(list)` | 0x7FF4E0B1CC0 | Reverses an `SLIST_ENTRY` chain. |
| `ConvertTime(t, from, to)` | 0x7FF4E0B2924 | `to * (t / from) + to * (t % from) / from`: `t * to / from` without overflowing. |
| `CalcNumPrimitives(topology, n)` | 0x7FF4E0BB208 | Line list `n/2`, triangle list `n/3`, triangle strip `n-2` (0 below 3), 0 for any other topology. `src/D3DHelpers.cpp` (layer 7a, Diff_D3DHelpers). |
| `GetBitmapSourceBounds(src, rect)` | 0x7FF4E110078 | Bounds of an `IMILBitmapSource` as a float rect. |
| `DoesUseMipMapping(mode)` | 0x7FF4E0BB34C | TRUE for mipmapping interpolation modes (not read in detail). |
| `GetSamplerModeType(filter, addrU, addrV)` | 0x7FF4E0BD598 | `MIN_MAG_MIP_LINEAR` adds 4, a `WRAP` U 2, a `WRAP` V 1 (anything else: point / clamp); the index of `g_pSamplerModes` (`SamplerModeType`, `src/D3DHelpers.h`). Layer 7a, bit-exact. OpenDWM (D7c): with a `MIRROR` axis, `OpenDwmFirst` (8) + 9 for linear + 3 x U's + V's `SamplerAddress` (clamp 0, wrap 1, mirror 2), `CD3DDeviceLevel1`'s own samplers; without one, the binary's index (`Diff_D3DHelpers` compares it there). |
| `CalcHomogeneousClipTo2D(...)`, `CombineContextState3DTransforms(...)`, `Calc2DBoundsAndIdealSamplingEstimates(...)`, `ApplyProjectedMeshTo2DState(...)` | 0x7FF4E0E7B1C, 0x7FF4E0E7BB0, 0x7FF4E0EB35C, 0x7FF4E0EB280 | 3D-to-2D bounds and sampling helpers for the 3D brush and mesh paths (not read in detail). |

### 5.5 Projected bounds

- `CalcProjectedBounds<PageInPixels>(...)` (0x7FF4E0E80F4, a thunk) and `CalcProjectedBounds(CBaseMatrix const &, CMilPointAndSize3F const *, TMilRect_<float,...> *, D2DVector2 *)`
  (0x7FF4E0E80FC), read in full from the asm:
  1. `*bounds = sc_rcInfinite`; the box's eight corners (`ToD2DVector4Array`) are transformed (`D3DXVec4TransformArray`).
     A component that is not strictly between -FLT_MAX and FLT_MAX ends the function (bounds stay infinite).
  2. `ddxy` (optional): the lengths of the screen-space edges from corner 0 to corners 1 and 3 (after the w divide),
     inverted by `CalcEstimatedDDXY` (0x7FF4E11BF30: `ddxy = {1/ddx, 1/ddy}`).
  3. Each corner gets two plane distances in double, `w * 0.0001 + z` (near) and `w * 1.0001 - z` (far), and an outcode.
  4. The 12 box edges (table at 0x7FF4E17F0C0: 0-1 1-2 2-3 3-0 1-5 5-6 6-2 6-7 7-4 4-5 7-3 0-4) are clipped with
     `ClipLine4D`; the end points of the visible edges are divided by w and accumulated (`sub_7FF4E0E7FBC`; w == 0 makes the
     bounds +-1.7e38 (`0xFEFFFFFF`/`0x7EFFFFFF`)).
  5. `*bounds = {min.x, min.y, max.x, max.y}`.
- `Calc2DBoundsAndIdealSamplingEstimates(m, box, sampleRect, out, bounds, ddxy)` (0x7FF4E0EB35C), read in full: with
  `w`/`h` the sample rectangle's size and "degenerate" meaning `|size| < 1.1920929e-6`: when anything is needed (a
  non-degenerate size, `bounds` or `ddxy`), `CalcProjectedBounds` runs (into a local when `bounds` is NULL). The diagonal of
  the projected bounds, `Floor`ed, divided by `w` and `h` gives the x and y scales (1 for a degenerate size);
  `*out = Scaling(sx, sy, 1)`. `MIL3DCalcBrushToIdealSampleSpace` calls it with NULL `bounds` and `ddxy`. Both are checked bit
  for bit against the original (`Diff_Vec4TransformAndProjection`, `Diff_MIL3DExports`).
- The exported `MIL3DCalcProjected2DBounds` and `MIL3DCalcBrushToIdealSampleSpace` are section 2.7.

### 5.6 Float constants and intrinsics

- `sqrtf_0`, `floorf_0`, `ceilf_0`, `logf_0`, `sinf_0`, `cosf_0`, `pow_0`, `sqrt_0`, `floor_0`, `memcpy_0`, `memset_0`, `memmove_0`,
  `memcmp_0`: thin imports of the CRT (`msvcrt.dll`). Behaviour is the CRT's.
- Float constants used by this group: `FLOAT_96_0` (96.0f, DPI default), `FLOAT_QNAN` (0x7FF4E195270, a quiet NaN),
  `0.5f` (`g_fTranslucent_Draw_Scale`), `1.0f` = 0x3F800000 (used by `MilUtility_GetTileBrushMapping`).
- `a333333333333` (0x7FF4E195248) = 0.7 (double): a constant of a colour or gradient path (not identified).

---

## 6. Resource, buffer, device and registry helpers

### 6.1 Typed access to slave resources

Slave resources (`CMilSlaveResource`, the server side of the MIL command protocol) carry a type. The templates below
read one.

| Template instance | Address (GetTypeSpecificResource / GetCurrentValue) | Resource type id | Value offset |
|---|---|---:|---|
| `TMilSlaveValue<double, MILCMD_DOUBLERESOURCE, 28>` | 0x7FF4E0B9E90 / 0x7FF4E0B9E30 | 28 | +0x20 (8 bytes) |
| `TMilSlaveValue<_D3DCOLORVALUE, MILCMD_COLORRESOURCE, 29>` | 0x7FF4E0BA14C / 0x7FF4E0BA0F0 | 29 | +0x20 (16 bytes) |
| `TMilSlaveValue<MilPointAndSizeD, MILCMD_RECTRESOURCE, 31>` | 0x7FF4E0D3C58 / 0x7FF4E0D3BF8 | 31 | +0x20 (32 bytes) |
| `TMilSlaveValue<MilSizeD, MILCMD_SIZERESOURCE, 32>` | 0x7FF4E0E99EC / 0x7FF4E0E9990 | 32 | +0x20 |
| `CMilBrushDuce` (`GetTypeSpecificResource<CMilBrushDuce>`) | 0x7FF4E0CBBAC | (brush type) | (object pointer) |
| `CMilGeometryDuce` (`GetGeometryCurrentValue`) | 0x7FF4E0B9B9C | | `CShapeBase *` |
| `CMilTransformDuce` (`GetMatrixCurrentValue`) | 0x7FF4E0EE930 | | `CMILMatrix const *` |
| `CMilImageSource` (`GetBitmapCurrentValue`) | 0x7FF4E0EF3F0 | | `IMILBitmapSource *` |
| `GetRectangleCurrentValue(rect, res, out)` | 0x7FF4E11C0DC | | `MilPointAndSizeF` |

Pattern (all `GetCurrentValue<T,...>` instances):

```
GetCurrentValue(T const *def, CMilSlaveResource *res, MIL_RESOURCE_TYPE type, T *out):
    *out = *def                                  // default first
    hr = GetTypeSpecificResource<TMilSlaveValue<...>>(res, typeId, &v)
    if hr < 0: DoStackCapture(hr, 104); return hr          (line 0x68)
    if v: *out = v->value                        // +0x20
    return hr
```

`GetTypeSpecificResource<X>(res, typeId, X **out)`: `*out = NULL`; if `res` is non-null and `res->vtbl[+0x30](res, typeId)`
(IsOfType check, slot 6) is TRUE, `*out = res`; if `res` is null the call returns `S_OK` with `*out = NULL`; if the type
check fails: `E_INVALIDARG` and `DoStackCapture(hr, 50)` (0x32). Use the same pattern for every instance.

The `CShape` helper `GetGeometryCurrentValue` and the other `*CurrentValue` helpers use the same skeleton.

`GetVertexShaderFunction(a, b)` (0x7FF4E0BBF70) and `GetPixelShaderFunction(a, b)` (0x7FF4E0BBF8C) return
`g_pVertexShaderFunctionTables[a][b]` / `g_pPixelShaderFunctionTables[a][b]` (two-level tables at 0x7FF4E18CF18 and
0x7FF4E18CF38, see section 8). `GetTransparencyEffect(ShaderFunctionDefinition const &)` (0x7FF4E0BBF40) selects a
transparency effect for a shader definition. `CalcShaderDefinitionHash(ShaderPipelineItem const &)` (0x7FF4E0FAD7C)
hashes a pipeline item (used to find `g_oPipelineEntryTable_*` entries): the mixed-radix number of the eight fragment indices,
radices 1, 4, 12, 24, 96, 576, 1728, 5184 (the stages have 4, 3, 2, 4, 6, 3, 3 and 6 fragments). `src/ShaderFunctions.h/.cpp`;
`tools/gen_pipeline_tables.py` generates the tables into `src/PipelineTables.inc`, and Diff_PipelineTables compares the
entry tables with the original's bytes. `GpRealInstrinsics::Pow` (0x7FF4E1052A0) is a thunk to msvcrt's `pow` (`src/MilMath.cpp`).

### 6.2 Unmarshalling resource arrays

`UnmarshalResourceArray(uchar const *&cursor, uint &remaining, uint cb, MIL_RESOURCE_TYPE type, __int64 channel,
uint &outCount, CMilSlaveResource ***outArray, CMilSlaveHandleTable *table, bool allowNull)`

Two instances: `CMilSlaveResource` (0x7FF4E0DF144) and `CMilVisual` (0x7FF4E14DFC0, same body with `CMilVisual *`).

Behaviour (`CMilSlaveResource` instance, the one used for command payloads):
1. `*outCount = 0`, `*outArray = NULL`.
2. If `cb > remaining` or `cb & 3`: `hr = 0x88980403 (-2003303421)` (a MIL error code), `DoStackCapture(hr, 83)`.
3. `count = cb / 4`. Allocate `count` pointers with `WPF::HrMalloc(0, 8, count, ...)` (failure: line 106).
4. For each DWORD handle `h` in the payload (advancing the cursor):
   - `h != 0`: `res = table->GetResource(h, type)`; NULL: `E_HANDLE` (0x80070006), line 130.
   - `h == 0`: if `allowNull` store NULL; otherwise `E_HANDLE`, line 134.
5. Advance the cursor by `cb` and reduce `remaining` by `cb`. If either underflows: `0x80070216` (lines 154, 155).
6. On any error the array is freed (`GpFree`) and `*outCount = 0`.

Constant: `-2003303421` = `0x88980403` (a MIL/WIC-range code; the name is not known, see notes).

### 6.3 Buffer size and stride

These are the pre-checks for every bitmap and surface upload. They compute `bits-per-pixel` from the format, then
check that `stride * height` fits in 32 bits and that the size is not too large.

| Function | Address | Behaviour |
|---|---|---|
| `HrCheckBufferSize(DXGI, w, h, stride, cb)` | 0x7FF4E0B5F04 | Bits per pixel from a DXGI switch (e.g. `2` R32G32B32A32_FLOAT = 128, `10`/`11` = 64, `24`/`28` = 32, `61` R8_UNORM = 8). Then the same checks as the worker. |
| `HrCalcRequiredBufferSizeWorker(bpp, stride, width, height, uint *out)` | 0x7FF4E0B5F8C | 0 for height 0. Else `row = (width * bpp + 7) >> 3` (overflow `0x80070216` at 1440, 1441); `stride < row` gives `E_INVALIDARG` (1446); `size = stride * (height - 1) + row` (overflow 1449, 1450). The `HrCheckBufferSize` variants fail with `WINCODEC_ERR_INSUFFICIENTBUFFER` (`0x88982F8C`) when `size > cb` (DXGI 1486/1490, WICRect 1509/1516/1520; MilPixelFormat 1542/1546, WICRect 1565/1572/1576). The DXGI variants take the bpp from a switch: R32G32B32A32_FLOAT 128, R16G16B16A16_FLOAT/UNORM 64, R10G10B10A2/R8G8B8A8/B8G8R8A8/B8G8R8X8 32, R8_UNORM 8, else 0. |
| `HrCalcDWordAlignedScanlineStride(w, DXGI, uint *stride)` | 0x7FF4E0E49F0 | Same bpp switch; `stride = (((w * bpp + 7) >> 3) + 3) & ~3`. A zero bpp or `w > 0x7FFFFFF8 / bpp` gives stride 0 and `0x80070216` (no trace). |
| `HrCheckBufferSize(MilPixelFormat, w, h, stride, cb)` | 0x7FF4E16BE2C | Same as the DXGI version for `MilPixelFormat` (via `GetPixelFormatSize`). |
| `HrCheckBufferSize(MilPixelFormat, w, WICRect const *, stride)` | 0x7FF4E16BEAC | Checks a rect against the buffer. |
| `HrCheckBufferSize(DXGI, w, WICRect const *, stride)` | 0x7FF4E10DA60 | Same, DXGI version. |
| `HrGetRequiredBufferSize(DXGI, w, h, stride, uint *out)` | 0x7FF4E16BF4C | Required size of the buffer. |
| `PopulateSurfaceDesc(w, h, DXGI, usage, bind, cpu, D3D10_TEXTURE2D_DESC *)` | 0x7FF4E0DE418 | One level, one slice, one sample, the size, format and bind flags. **The binary ignores `usage` and `cpu`** (writes DEFAULT and 0; every caller passes those); `/src` honours them. Layer 7a. |
| `GetMinimalTextureDesc(device, DXGI, caps, desc *, int, ulong)` | 0x7FF4E0EDA2C | Clamps the description's width and height to the caps' maximum texture size; returns TRUE when it clamped. The device, format and last two arguments are not used. Layer 7a. |
| `CalcRenderTargetFormat(DXGI, flags, DXGI *out)` | 0x7FF4E153FAC | `flags & 0x20` -> `R16G16B16A16_FLOAT` (10). Else if `fmt != 24` or `flags & 0x40` or `!(flags & 0x80)` (the asm tests the flags' low byte sign): `R8G8B8A8_UNORM` (28). Otherwise `R10G10B10A2_UNORM` (24). |
| `EnsureBufferSize(cb, need, &cur, &buf)` | 0x7FF4E0F2320 | Section 1.6. |
| `ComputePrefilteredSize(size, factor, scale, uint &out)` | 0x7FF4E0F9990 | 1 when `size * scale <= 1`. Else, when `logf(factor) < 0`, `n = logf(scale) / logf(factor)` is finite and `n < size`: `out = Ceiling(size * factor^Floor(n))` (the power by repeated squaring in float, inverted for a negative exponent); otherwise `Ceiling(size * scale)`. Clamped to `size`. Floor/Ceiling are `cvtss2si` plus a correction. |
| `ScaleIntervalToPrefiltered(uint &a, uint &b, uint size, uint prefiltered)` | 0x7FF4E1572A8 | `a = prefiltered * a / size`, `b = (prefiltered * b + size - 1) / size` (64-bit). |
| `ExtendBaseByAdjacentSectionsOfRect<T>(...)` (two instances: `TMilRect<uint,MilRectU>` at 0x7FF4E157764, `TMilRect_<int,tagRECT>` at 0x7FF4E161814) | | Extends a base rect by the adjacent sections of a second rect (for the dirty-region code). |
| `GetPrimaryVBlankRateAndPeriod(_UNSIGNED_RATIO *rate, uint64 *period)` | 0x7FF4E0E4440 | The primary display's refresh rate from `EnumDisplaySettingsW` (current, else registry settings; 60/1 by default) and its period in 100 ns; a rate outside 20..300 Hz fails with `0x8898009C` (line 172). `CRateInfo.md`. |
| `MapIntegerToRationalRefreshRate(hz, _UNSIGNED_RATIO *)` | 0x7FF4E0E45A8 | `hz/1`, except the NTSC rates 23, 29, 47, 59, 71, 119 Hz, which become `n*1000/1001` (table 0x7FF4E17EDA0). `CRateInfo.md`. |

### 6.4 Bitmap creation helpers

| Function | Address | Behaviour |
|---|---|---|
| `HrCreateBitmapFromSource(src, MilBitmapCreateCacheOption, CBitmap **)` | 0x7FF4E0F4360 | Creates a `CBitmap` for the source with the cache option (about 130 lines; not read in full). |
| `DXGIFormatFromIBitmapSource(src, DXGI *, bool *alpha, ColorSpace *)` | 0x7FF4E0B5CB0 | Asks the source for its `GUID` pixel format (`MilPfToWic` reverse, `HrWicPfToMil`), maps to DXGI, and reports alpha and colour space. |
| `DXGIFormatFromIBitmapLock(lock, ...)` | 0x7FF4E0C6524 | Same for an `IMILBitmapLock`. |
| `MILCreateBitmapFromMemory(w, h, DXGI, bool, ColorSpace, stride, cb, uchar *pixels, IMILBitmap **out)` | 0x7FF4E0E2E20 | Creates a bitmap that wraps a caller buffer (`CClientMemoryBitmap`). |
| `MILHrCreateBitmapFromMemory(...)` (same signature) | 0x7FF4E0DD138 | HRESULT version of the above (not read in detail; likely calls `HrCheckBufferSize` first). |
| `MILCreateEffectList` | 0x7FF4E0EFBA0 | Creates a `CEffectList` (see the effects class doc). |
| `HrValidateInitializeCall(HWND, MilWindowLayerType, flags)` | 0x7FF4E0FBD5C | Argument check for the render-target `Initialize` calls (not read in detail). |
| `CDesktopFullScreenRenderTarget::operator new`, `CDesktopHWNDRenderTarget::operator new`, `CDisplaySet::operator new` | 0x7FF4E0FD350, 0x7FF4E160D0C, 0x7FF4E0F7DF0 | Allocate through the process heap with a size argument (`operator new(size, extra)` form). |

### 6.5 Device, DXGI and D3D10 wrappers

| Function | Address | Behaviour |
|---|---|---|
| `CreateDXGIFactory_0` | 0x7FF4E100044 | Import thunk to `dxgi.dll` `CreateDXGIFactory`. |
| `D3D10CreateDevice1_0` | 0x7FF4E102FA4 | Import thunk to `d3d10_1.dll` `D3D10CreateDevice1`. |
| `D3DKMT*_0` (`D3DKMTCloseAdapter`, `D3DKMTOpenAdapterFromGdiDisplayName`, `D3DKMTQueryAdapterInfo`, `D3DKMTOpenAdapterFromHdc`, `D3DKMTGetPresentQueueEvent`, `D3DKMTGetPresentHistory`) | 0x7FF4E0F7A58, 0x7FF4E0F8EE0, 0x7FF4E0F9304, 0x7FF4E0FD0EC, 0x7FF4E0FD100, 0x7FF4E0B2CEC | Thunks to `gdi32.dll` (kernel-mode thunks). |
| `WICCreateImagingFactory_Proxy_0` | 0x7FF4E0DE910 | Import thunk to WIC `WICCreateImagingFactory_Proxy`. |
| `CheckTier1_0SpecificCaps(caps)`, `CheckTier2_0SpecificCaps(caps)` | 0x7FF4E0F8D80, 0x7FF4E0F8D9C | The tier callbacks of `g_rgTierRequirements` (`GraphicsAccelerationTier.md`). Layer 7a. |
| `TranslateDXGIorD3DErrorInContext` | 0x7FF4E0B1864 | Section 3.4. |
| `GetFirstPciDevice(uint, ushort *)`, `FindAndParseField`, `ParseDeviceInstanceForVenDev`, `GetChipSetInfo` | 0x7FF4E16BFA8, 0x7FF4E16C128, 0x7FF4E16C1B0, 0x7FF4E16C1F0 | Read the PCI vendor and device id (`VEN_xxxx&DEV_xxxx`) from the device instance string; `GetChipSetInfo` returns the chipset info used for driver workarounds (not read in full). |
| `GetAvalonRegistrySettingsKey(HKEY *, int fCurrentUser)` | 0x7FF4E0FA5E4 | `RegOpenKeyExW(fCurrentUser ? HKCU : HKLM, "Software\Microsoft\Avalon.Graphics", KEY_QUERY_VALUE)`; `E_FAIL` when it fails. `CCommonRegistryData` reads HKCU; `Startup` opens HKLM and only closes it. |

### 6.6 Registry helpers

| Function | Address | Behaviour |
|---|---|---|
| `RegReadDWORD(HKEY, name, DWORD *)` | 0x7FF4E1542BC | `RegQueryValueExW`, requires `REG_DWORD`. |
| `RegGetDword(HKEY, name, DWORD *)` | 0x7FF4E0FD6F4 | Read a DWORD value from an open key (guess: `RegQueryValueExW`). |
| `RegGetHKLMDword(subkey, name, DWORD *)` | 0x7FF4E0FD67C | Opens `HKLM\subkey` (guess: then `RegGetDword`). |
| `RegGetString(HKEY, name, WCHAR *buf, cch)` | 0x7FF4E1553C0 | `REG_SZ` read; the binary always passes 128 bytes (its only caller's buffer). |
| `ReadAndClampRegFloat(HKEY, name, min, max, def, float *out, bool fRead)` | 0x7FF4E0E4380 | `*out = def`; when `fRead` and the value is a `REG_SZ` whose `_wtof` is within [min, max], `*out` = that value. |
| `ReadAndClampRegUINT(HKEY, name, min, max, def, UINT *out, bool fRead)` | 0x7FF4E0E43FC | The same for a `REG_DWORD`. |
| `CCommonRegistryData::InitializeFromRegistry` and the `g_fDirtyRegion_*`, `g_LockAndRead*`, `g_fTranslucent_*` globals | section 8 | Tuning values read from `HKLM\Software\Microsoft\Avalon.Graphics` (section 8.3). |

The registry paths used by this group (all under `HKLM\Software\Microsoft\`):
- `Avalon.Graphics`: `BreakOnUnexpectedErrors`, `DisableInstrumentationBreaking`, the tuning values in section 8.3.
- `Windows NT\CurrentVersion\Windows`: `GDIProcessHandleQuota` (lpValueName).

---

## 7. Unnamed `sub_*` functions (52)

Identified by their bodies and callers. "CRT" = MSVC CRT static initialisation or teardown (the `.CRT$XC*`/`.CRT$XT*`
tables and the `atexit` calls they make). Not re-implemented as code; the same effect comes from the C++ static
initialisation in `/src`.

### 7.1 Static initialisers and `atexit` destructors (CRT)

| Address | Body (summary) | Role |
|---|---|---|
| 0x7FF4E106BB4 | `_onexitbegin = _onexitend = malloc(0x100)` | CRT: `onexit` table allocation (`_initterm` of the first table). |
| 0x7FF4E106CA0, 0x7FF4E106CC0, 0x7FF4E106CE0, 0x7FF4E106D14, 0x7FF4E106DFC, 0x7FF4E106E1C, 0x7FF4E106E74, 0x7FF4E106E94, 0x7FF4E106FAC, 0x7FF4E106FCC, 0x7FF4E106FEC | `qword_7FF4E1891xx = qword_7FF4E18F9xx * 1048576.0` (11 functions) | Static init of 11 doubles (0x7FF4E189140..0x7FF4E189190, stride 8) from constants at 0x7FF4E18F9C0..0x7FF4E18FA10 multiplied by 2^20. Every result is 2^53, the largest integer a double holds exactly: the limits of the robust-predicate fast paths (`RobustIntersections`, layer 2). |
| 0x7FF4E106D00 | `atexit(sub_7FF4E174C20)` | Destructor: `DeleteCriticalSection(&g_csCompositionEngine)` (if initialised). |
| 0x7FF4E106D34 | `DWMAPI::m_Module = -2003292404 (0x88982F0C); hModule = 0; atexit(sub_7FF4E174C8C)` | Delay-loaded DWMAPI module state: initial "not loaded" marker. The destructor frees `hModule` (`FreeLibrary_0`). |
| 0x7FF4E106D5C | `CBaseMatrix::SetToIdentity(&IdentityMatrix)` | Static: the global identity matrix `IdentityMatrix` (0x7FF4E18CE20). |
| 0x7FF4E106D70 | `D2DVector3::D2DVector3(...)` on two local vectors, then a call | Static: a constant vector table (not identified). |
| 0x7FF4E106E3C | `DynArrayImpl<0>(&CD3DRegistryDatabase::m_rgAdapterErrorCounts, 0, 0); atexit(sub_7FF4E174CDC)` | Static: the adapter error-count array and its destructor `DynArrayImpl<1>::~DynArrayImpl`. |
| 0x7FF4E106EB4 | `DynArrayImpl<0>(&unk_7FF4E189508, &unk_7FF4E189528, 2); qword_7FF4E189540 = &CFigureData::vftable{IFigureData}; ...` | Static: `CShape::s_emptyShape` (0x7FF4E189500) and the `CFigureData` vtable pointer. |
| 0x7FF4E10B17C | `CSurfaceManager(&g_SfmSurfaceManager); atexit(sub_7FF4E174BE0)` | Static init of `g_SfmSurfaceManager` (0x7FF4E189470). Destructor: 3 `DynArrayImpl<1>` dtors. |
| 0x7FF4E10B244 | `CDisplayManager(&g_DisplayManager); atexit(sub_7FF4E174C4C)` | Static init of `g_DisplayManager` (0x7FF4E189060). Destructor: `DeleteCriticalSection` if flag at 0x7FF4E189088. |
| 0x7FF4E10B2AC | `CD3DDeviceTable(&g_deviceTable); atexit(sub_7FF4E174C78)` | Static init of `g_deviceTable` (0x7FF4E189360). |
| 0x7FF4E10B364 | `CD3DModuleLoaderInternal(&stru_7FF4E189240); atexit(sub_7FF4E174CB4)` | Static init of the D3D module loader (0x7FF4E189240). |
| 0x7FF4E10B3C0 | `CD3DDeviceManager(&g_D3DDeviceManager); atexit(sub_7FF4E174CC8)` | Static init of `g_D3DDeviceManager` (0x7FF4E189400). |
| 0x7FF4E10B460 | `CDummyRenderTarget(&qword_7FF4E1892E0); qword_7FF4E1892E8 = &CDummyRenderTarget::vftable` | Static init of the dummy render target (used when no device exists). |
| 0x7FF4E10B544 | `CMILResourceCacheIndexManager(&g_ResourceCacheIndexManager); atexit(sub_7FF4E174CF0)` | Static init of `g_ResourceCacheIndexManager` (0x7FF4E189280). |
| 0x7FF4E1072E0 | `DynArrayImpl<0>(&g_hwndMap, 0, 0); atexit(sub_7FF4E174BCC)` | Static init of `g_hwndMap`. Destructor `DynArrayImpl<1>::~DynArrayImpl(&g_hwndMap)`. |
| 0x7FF4E1073CC | `CPerformanceCounter(&g_addedRectStatistics, 1000)` | Static init (section 1.1). |
| 0x7FF4E10741C | `CGammaHandler(&g_GammaHandler)` | Static init (section 1.1). |
| 0x7FF4E174BCC, 0x7FF4E174BE0, 0x7FF4E174C20, 0x7FF4E174C4C, 0x7FF4E174C78, 0x7FF4E174C8C, 0x7FF4E174CB4, 0x7FF4E174CC8, 0x7FF4E174CDC, 0x7FF4E174CF0, 0x7FF4E174D04 | destructors (above) | Run by `atexit` at process exit. |
| 0x7FF4E15A5BC | `do --a2; while (a2);` | Spin delay helper (`a2` iterations). No callers in _global. |

### 7.2 Helpers with callers

| Address | Body (summary) | Callers | Role |
|---|---|---|---|
| 0x7FF4E0B113C | Compare-exchange loop on `g_PartitionManagerLogIndex` (0x7FF4E189044), index `(i+1) & 0x3FF`; stores `g_PartitionManagerLog[index] = a1 \| (a2 & 0x0FFFFFFF)` | `CComposition`, `CSameThreadComposition`, `CCrossThreadComposition`, `CPartitionManager`, `Partition` | `PartitionManagerLog(kind, value)` (`Partition.md`): a 1024-entry ring of DWORDs (`g_PartitionManagerLog`, 0x7FF4E18B5E0), the kind in the top 4 bits and the low 28 bits of the value. Kinds: 1 / 2 manager created / destroyed, 3 scheduler type, 4 / 5 partition flags cleared / set, 6 state after `SetPartitionState`, 7 / 8 linked into / unlinked from the active list, 9 batch queued, A same-thread batch done, B / C pending batches taken (none / some), D batch submitted, E `Compose`, F batch processed. |
| 0x7FF4E0E2784 | Creates/maps a shared section (`GetCurrentProcess`, sizes in `SIZE_T`) and closes it | `CMilGdiSpriteBitmap` | Section/view helper for the GDI sprite bitmap (guess; not read in full). |
| 0x7FF4E0E44DC | `EnumDisplaySettingsW(NULL, mode)` into a zeroed `DEVMODEW`; with `DM_DISPLAYFREQUENCY` and at least 10 Hz, `MapIntegerToRationalRefreshRate`, numerator doubled for `DM_INTERLACED` | `GetPrimaryVBlankRateAndPeriod` (0x7FF4E0E4440) | `GetDisplayRefreshRate` in `/src` (guess: name). `CRateInfo.md`. |
| 0x7FF4E0E7FBC | Homogeneous divide: `w = a1[3]`; if `w == 0`: `*a2 = -16777217 (0xFEFFFFFF)`, `*a3 = 2130706431 (0x7EFFFFFF)` (per component); else `D2DVector3(x/w, y/w, z/w)`, optionally stored with `a4` | section 5 callers | Projective divide with saturating infinities (not read in full). |
| 0x7FF4E156670 | `old = XCHG(*a1, v); XADD(*a2, v); if (*a3 > v) v = *a3; XCHG(*a3, v)` | `CD3DDeviceLevel1` | Interlocked statistics update (last value, running total, maximum) (guess). |
| 0x7FF4E15D850 | Float arithmetic on several vectors, returns a pointer to a result | `TriangleWaffler` | Triangle-waffler helper (tessellation; guess). Owned by that class. |
| 0x7FF4E160050 | Swaps the two DWORDs at `a1+8` and `a1+12`, returns the old `a1+12` | `CDesktopRenderTarget` | Ping-pong index swap (guess). |
| 0x7FF4E170BE4 | Multi-precision (CZ) array helper: loops over two word arrays | `RobustIntersections::CZ192` | Belongs to the `RobustIntersections` namespace (not a free function). |
| 0x7FF4E170C9C | Multi-precision multiply helper over word arrays | `RobustIntersections::CZ64`, `CZ128`, `CZ192` | Belongs to `RobustIntersections`. |
| 0x7FF4E154F78 | `RegGetHKLMDword("Software\Microsoft\Avalon.Graphics", "BreakOnUnexpectedErrors")` != 0 | `MilUnexpectedError`, `MilInstrumentationBreak` | Section 3.1. |
| 0x7FF4E154FB8 | `!g_fDisableInstrumentationBreaks` and `DisableInstrumentationBreaking == 0` | `MilInstrumentationBreak` | Section 3.1. |

### 7.3 Import and CRT stubs with `sub_` names

The thunks `sub_7FF4E10...` in 7.1 are the only remaining CRT stubs. `nullsub_1`, `nullsub_2`, `nullsub_3`
(0x7FF4E13B155, 0x7FF4E123CD4, 0x7FF4E13BD1E) are empty functions (`ret`). They are probably placeholders in the shader-function tables (guess: not checked).

---

## 8. Global variables

Addresses are dwmcore IDA addresses. "File" means the value in the binary (peek.py), before any runtime
write. Most tuning flags are zero in the file and are set at runtime from the registry (the readers are in
`CCommonRegistryData::InitializeFromRegistry`, a class doc; the value names are in that doc, not in strings.txt
because they are UTF-16).

### 8.1 Singletons and objects

| Address | Name (type) | File value | Set by / used by | Notes |
|---|---|---|---|---|
| 0x7FF4E189060 | `g_DisplayManager` (`CDisplayManager`) | object | static init `sub_7FF4E10B244`; `Startup` calls `Init` | Use count via `IncrementUseRef` / `DecrementUseRef` (`EnsurePartitionManager`, `MilCompositionEngine_DeinitializePartitionManager`). |
| 0x7FF4E189088 | flag of `g_DisplayManager` CS | 0 | `sub_7FF4E174C4C` | Critical section initialised flag. |
| 0x7FF4E189118 | `g_pMediaControl` (`CMediaControl *`) | 0 | `CMediaControl` (created on demand) | |
| 0x7FF4E189120 | `WPF::g_pProcessHeap` (`ProcessHeapImpl *`) | 0 | `AvCreateProcessHeap` | Section 1.6. |
| 0x7FF4E189128 | `g_DllInstance` (`HINSTANCE`) | 0 | `DwmCoreDllMain` | Used by the resource loaders (section 1.5). |
| 0x7FF4E189130 | `g_pPartitionManager` (`CPartitionManager *`) | 0 | `EnsurePartitionManager` / `ReleasePartitionManager` | Under `g_csCompositionEngine`. |
| 0x7FF4E189138 | `g_hProcessHeap` (`HANDLE`) | 0 | `AvCreateProcessHeap` | |
| 0x7FF4E1890D0 | `g_cRefInitialization` (long) | 0 | `EnsurePartitionManager` (++), `ReleasePartitionManager` (--) | Reference count of the partition manager. |
| 0x7FF4E18CEC0 | `g_csCompositionEngine` (`CCriticalSection`) | (init at runtime) | `DwmCoreDllMain`; all `MilCompositionEngine_*` and `MilVisualTarget_*` exports | Global lock of the composition engine. Initialised flag at 0x7FF4E18CEE8. |
| 0x7FF4E18CE20 | `IdentityMatrix` (`CMILMatrix const`) | identity | static init `sub_7FF4E106D5C` | |
| 0x7FF4E18CE90 | `CCommonRegistryData::m_flBlurSigma` (float) | 3.0 | registry (guess) | Default blur sigma. |
| 0x7FF4E18CF08 | `TMilRect<int,tagRECT,...>::sc_rcInfinite` | constant | | |
| 0x7FF4E18CF5C | `DisplayId::None` | constant | | |
| 0x7FF4E18CE68 | `TMilRect<float,...>::sc_rcEmpty` | constant | | |
| 0x7FF4E18CE10 | `TMilRect<float,...>::sc_rcInfinite` | constant | | |
| 0x7FF4E18CEF0 | `CMilPointAndSizeF::sc_rcEmpty` | constant | | |
| 0x7FF4E1891F0 | `CMilPointAndSize3F::sc_boxEmpty` | constant | | |
| 0x7FF4E189500 | `CShape::s_emptyShape` (`CShape const`) | object | static init `sub_7FF4E106EB4` | |
| 0x7FF4E1891D0 | `g_addedRectStatistics` (`CPerformanceCounter`) | object | static init `sub_7FF4E1073CC` (1000 samples) | |
| 0x7FF4E189900 | `g_GammaHandler` (`CGammaHandler`) | object | static init `sub_7FF4E10741C` | |
| 0x7FF4E189280 | `g_ResourceCacheIndexManager` (`CMILResourceCacheIndexManager`) | object | static init `sub_7FF4E10B544` | |
| 0x7FF4E189360 | `g_deviceTable` (`CD3DDeviceTable`) | object | static init `sub_7FF4E10B2AC` | |
| 0x7FF4E189400 | `g_D3DDeviceManager` (`CD3DDeviceManager`) | object | static init `sub_7FF4E10B3C0`; `HwStartup` | |
| 0x7FF4E189240 | `stru_7FF4E189240` (`CD3DModuleLoaderInternal`) | object | static init `sub_7FF4E10B364` | |
| 0x7FF4E189470 | `g_SfmSurfaceManager` (`CSurfaceManager`) | object | static init `sub_7FF4E10B17C` | |
| 0x7FF4E1892E0 | `CDummyRenderTarget` | object | static init `sub_7FF4E10B460` | Null-object render target. |
| 0x7FF4E18FA58 | `g_hwndMap` (`DynArray<HWND__ *,0>`) | object (count at 0x7FF4E18FA70, capacity at 0x7FF4E18FA6C) | static init `sub_7FF4E1072E0`; `MilVisualTarget_*` | Attached HWNDs. |
| 0x7FF4E18C5E0 | `Microsoft_Windows_Dwm_Core_Provider_Context` | | `McGenEventRegister` | ETW context block. |
| 0x7FF4E18CEA0 | `Microsoft_Windows_Dwm_CoreHandle` | 0 | `McGenEventRegister` | ETW registration handle. |
| 0x7FF4E18FA18 | `Microsoft_Windows_DesktopWindowManager_DiagHandle` | 0 | `McGenEventRegister` | |
| 0x7FF4E18FA20 | `Microsoft_Windows_DesktopWindowManager_Diag_Tracing_Provider_Context` | | | |
| 0x7FF4E189628 | `__hmod__ole32_dll` | 0 | delay-load helper | |
| 0x7FF4E189278 | `hLibModule` | 0 | `FreeLibrary` on exit | |
| 0x7FF4E1891C0 | `DWMAPI::m_Module` (`CDelayLoadedModule<CDWMAPIModuleInfo>`) | 0x88982F0C (in `sub_7FF4E106D34`) | delay-loaded `dwmapi.dll` | Module state. |
| 0x7FF4E195200 | `DWMAPI::m_PFNDwmIsCompositionEnabled` (fn pointer) | 0 | resolved on first use | |
| 0x7FF4E189208 | `CD3DRegistryDatabase::m_rgAdapterErrorCounts` (`DynArray<AdapterErrorCount,0>`) | object | static init `sub_7FF4E106E3C` | |
| 0x7FF4E189B00 | `ContextRecord` | | | Scratch for stack-walk / unwind. |
| 0x7FF4E1922D0 | `HotPatchBuffer` | | | |
| 0x7FF4E18D688 | `g_MILCacheableResourceDummy` (`CMILCacheableResourceDummy`) | object | | Null-object cacheable resource. |

### 8.2 Stack capture, log rings and partition log

| Address | Name | File value | Notes |
|---|---|---|---|
| 0x7FF4E18FAC0 | `g_StackCaptureFrames` (`StackCaptureFrame *`) | 0 at start; 256 x 40-byte records | Section 3.1. Allocated in the BSS-like area; registered with WER. |
| 0x7FF4E189040 | `g_nCurrentStackCaptureIndex` (volatile long) | 0xFFFFFFFF (-1) | Ring index for `DoStackCapture` (the first capture uses index 0 after the increment). |
| 0x7FF4E189044 | `g_PartitionManagerLogIndex` (volatile long) | 0xFFFFFFFF | Index of `g_PartitionManagerLog` (section 7.2). |
| 0x7FF4E18B5E0 | `g_PartitionManagerLog` (`unsigned long *`) | 0 (BSS) | 1024-entry DWORD ring (section 7.2). |
| 0x7FF4E189048 | `g_uiCMILGlyphRunCount` (volatile long) | 0 | Count of glyph runs (`CGlyphRunResource`). |
| 0x7FF4E18CE84 | `g_uMilPerfInstrumentationFlags` (uint) | 0 | Set by `SetMilPerfInstrumentationFlags`. |
| 0x7FF4E195319 | `g_fDisableInstrumentationBreaks` (bool) | 0 | Section 3.1. |
| 0x7FF4E195340 | `g_fAlwaysDetach` (int) | 0 | `_DllMainStartup`: on PROCESS_DETACH with `lpReserved` (process exit) the DLL does nothing unless this is nonzero. |
| 0x7FF4E18904C | `dword_7FF4E18904C` | 0 | Interlocked once-flag for the WER registration. |
| 0x7FF4E1890E8, 0x7FF4E1890F0 | init flags of the OOM tables | 0 | Section 3.2. |
| 0x7FF4E18A0B0, 0x7FF4E18A0D8 | OOM tables (9 dwords each) | see section 3.2 | |
| 0x7FF4E182150 | "trap list" for `MilTransport_Create` (`{0x88980415, 0x88980416}`) | constant (.rdata) | |

### 8.3 Tuning values (registry-driven; file value 0 unless noted)

These are read at startup by `CCommonRegistryData::InitializeFromRegistry` (class doc) with `ReadAndClampRegUINT` /
`ReadAndClampRegFloat` (section 6.6). The file value is what the binary holds before that. Defaults in the
binary's code are the values the registry readers fall back to.

| Address | Name | File value | Meaning (guess from the name unless noted) |
|---|---|---|---|
| 0x7FF4E18CE60 | `g_fDirtyRegion_Enabled` (int) | **1** | Dirty-region tracking on. |
| 0x7FF4E18CE78 | `g_fDirtyRegion_ClearBackBuffer` (int) | 0 | Clear the back buffer before drawing dirty regions (debug). |
| 0x7FF4E18CE88 | `g_fDirtyRegion_ShowDirtyRegions` (int) | 0 | Paint dirty regions in `g_DirtyRegionColor` (debug). |
| 0x7FF4E195230 | `g_DirtyRegionColors` (`_D3DCOLORVALUE *`) | 0 | Colour table for the dirty-region display. |
| 0x7FF4E195310 | `g_DirtyRegionColor` (uint) | 0 | Colour (debug). |
| 0x7FF4E18CE7C | `g_LockAndReadCopyOfTexture` (int) | 0 | Debug: read back a copy of textures. |
| 0x7FF4E18CE80 | `g_LockAndReadTarget` (int) | 0 | Debug: read the render target. |
| 0x7FF4E18CE8C | `g_LockAndReadCopyOfSwapChainBuffers` (int) | 0 | Debug. |
| 0x7FF4E18CE98 | `g_LockAndReadLayer` (int) | 0 | Debug. |
| 0x7FF4E18CF00 | `g_LockAndReadSharedSurfaceTexture` (int) | 0 | Debug. |
| 0x7FF4E18D680 | `g_LockAndReadFillPathSurface` (int) | 0 | Debug. |
| 0x7FF4E18D684 | `g_fUseDebugClearColorIfNoClear` (int) | 0 | Debug clear colour. |
| 0x7FF4E18CE94 | `g_fTranslucent_DrawShape` (int) | 0 | Translucent drawing mode for shapes (guess). |
| 0x7FF4E18D690 | `g_fTranslucent_DrawBitmap` (int) | 0 | Same for bitmaps (guess). |
| 0x7FF4E18CF58 | `g_fTranslucent_Draw_Scale` (float) | **0.5** | Scale for translucent drawing; also the rounded-rect radius clamp (`ClampRoundedRectangleRadius`). |
| 0x7FF4E195314 | `g_fForceOcclusionOptimization` (int) | 0 | Force the occlusion optimisation. |
| 0x7FF4E195318 | `g_fOcclusionSupport_DisableOcclusionHint` (bool) | 0 | Disable the occlusion hint. |
| 0x7FF4E19531C | `CCommonRegistryData::m_fUseD3D10DebugLayer` (int) | 0 | Create the device with the D3D10 debug layer. |
| 0x7FF4E195320 | `CCommonRegistryData::m_fForce10Level9` (int) | 0 | Force feature level 9. |
| 0x7FF4E195324 | `CCommonRegistryData::m_fForce10OnWDDM1_0` (int) | 0 | Force D3D10 on WDDM 1.0 drivers. |
| 0x7FF4E18CE90 | `CCommonRegistryData::m_flBlurSigma` (float) | **3.0** | Default blur sigma. |
| 0x7FF4E195328 | `g_lPixelsFilledPerFrame` (long) | 0 | Statistics counter. |
| 0x7FF4E19532C | `g_dwTextureUpdatesPerFrame` (ulong, volatile) | 0 | Statistics counter. |
| 0x7FF4E195330 | `pfCreateWICFormatConverter` (fn pointer) | 0 | Resolved from WIC on first use. |
| 0x7FF4E195338 | `CCPUInfo::m_fHasMMX` (bool) | 0 | Set by CPU detection (not read here). |
| 0x7FF4E195210 | `g_GUIHandleQuota` (`GUIHandleQuotaInfo *`, used as DWORD) | 0 | Filled on first `CheckGUIHandleQuota` (section 3.1). |
| 0x7FF4E195218 | `lpValueName` (wide string pointer) | 0x7FF4E182EC0 (`GDIProcessHandleQuota`) | Registry value name for the quota. |
| 0x7FF4E195274, 0x7FF4E195275, 0x7FF4E195348, 0x7FF4E19534C | kernel-debugger cache bytes | 0 | Section 3.1. |
| 0x7FF4E1890B8 | `dword_7FF4E1890B8` | 0 | Native startup state (CRT). |

### 8.4 Scale constants and float globals

| Address | Name | File value | Notes |
|---|---|---|---|
| 0x7FF4E1890D8 | `g_DesktopDpiX` (float) | 0.0 (set to GetDeviceCaps(LOGPIXELSX), default 96) | Section 1.3. |
| 0x7FF4E1890DC | `g_DesktopDpiY` (float) | 0.0 (default 96) | Section 1.3. |
| 0x7FF4E1923D0 | `c_rWeightRed` (float) | 0.299 | Section 4.1. |
| 0x7FF4E1923D4 | `c_rWeightGreen` (float) | 0.587 | |
| 0x7FF4E1923D8 | `c_rWeightBlue` (float) | 0.114 | |
| 0x7FF4E195248 | `a333333333333` (double) | 0.7 | Unidentified constant. |
| 0x7FF4E195270 | `FLOAT_QNAN` (float) | NaN | |
| 0x7FF4E189140 .. 0x7FF4E189190 (11 doubles, stride 8) | budget globals | 0.0 at file; 2^53 after `sub_7FF4E106CA0..FEC` | Each is written by one of the 11 static-init functions `sub_7FF4E106CA0..106FEC` as `constant * 2^20`, where the constants at 0x7FF4E18F9C0..0x7FF4E18FA10 are 2^33 (8.589934592e9, as doubles). Result 2^53 (9.007e15) in every slot: `RobustIntersections::CIntegralInterval` compares magnitudes against them to decide whether the double computation is exact or the `CZ64/128/192` path is needed. Constants (no registry override). |
| 0x7FF4E189188 | `qword_7FF4E189188` (double) | 0.0 | Threshold of `ComputeDeterminantExactSign` (section 5.3). |
| 0x7FF4E18F9C0..0x7FF4E18FA10 | (11 doubles, stride 8) | 2^33 | Source constants of the budget globals above. |
| 0x7FF4E18CF58 | see above | 0.5 | |
| 0x7FF4E18CF18 | `g_pVertexShaderFunctionTables` (`VertexShaderFunction const * * near *`) | pointer table | Two-level table indexed by `GetVertexShaderFunction(a, b)`. |
| 0x7FF4E18CF38 | `g_pPixelShaderFunctionTables` | pointer table | Indexed by `GetPixelShaderFunction(a, b)`. |
| 0x7FF4E189FE0..0x7FF4E18A130 | `g_pTransformDataFunctions`, `g_pMapInputDataFunctions`, `g_pTransformColorFunctions`, `g_pTranslateColorSpaceFunctions`, `g_pLightingSetupFunctions`, `g_pExpandDataFunctions`, `g_pCalculateColorFunctions`, `g_pMultiplyResultFunctions` (at 0x7FF4E189FE0, 0x7FF4E18A020, 0x7FF4E18A038, 0x7FF4E18A050, 0x7FF4E18A070, 0x7FF4E18A090, 0x7FF4E18A100, 0x7FF4E18A130) | pointer tables | Per-stage tables of shader-function pointers used by the pipeline builder. Entries that are `nullsub_*` are placeholders (guess). |

### 8.5 Shader and resource tables

| Address | Name | Contents |
|---|---|---|
| 0x7FF4E18A160 | `g_rgVertexShaders` (`ShaderEntry[46]`, 16 bytes each) | Slot `+8` = RCDATA blob ids 0x3E8..0x415 (section 1.5). |
| 0x7FF4E18A440 | `g_rgPixelShaders` (`ShaderEntry[282]`) | Slot `+8` = RCDATA blob ids 0x7D0..0x8E9 (section 1.5). Table ends at 0x7FF4E18B5E0. |
| 0x7FF4E18D6A0 | `g_rgTierRequirements` (`TierRequirements *`) | 40-byte rows: tier, minimum video memory, ignore flag, minimum PS/VS versions, check callback (`GraphicsAccelerationTier.md`). Copied into `src/GraphicsAccelerationTier.cpp`. |
| 0x7FF4E18D800 | `g_oPipelineEntryTable_2_Elements` (`ShaderTableEntry_2_Hashes *`) | Shader pipeline entry table, two-hash entries. |
| 0x7FF4E18DAA0 | `g_oPipelineEntryTable_3_Elements` | Three-hash entries. |
| 0x7FF4E1923E0 | `g_oPipelineEntryTable_4_Elements` | Four-hash entries. |
| 0x7FF4E18F470 | `g_rgVertexTypeInputLayouts` (`D3D10InputLayoutData *`) | D3D10 input layouts per vertex type (4). Generated into `src/StateTables.inc` by `tools/gen_state_tables.py`, like the sampler, blend and rasteriser tables below. |
| 0x7FF4E18F9A0 | `g_rgVertexTypeInputLayoutShaderEntries` (`uint *`) | Shader entry index per input layout: {4, 5, 6, 7}. |
| 0x7FF4E18F4B0 | `g_pSamplerModes` (`D3D10_SAMPLER_DESC *`) | 8 sampler descriptions, index from `GetSamplerModeType`. |
| 0x7FF4E18F650 | `g_pBlendModes` (`D3D10_BLEND_DESC *`) | 10 blend descriptions (`BlendModeType`). |
| 0x7FF4E18F900 | `g_pRasterizerModes` (`D3D10_RASTERIZER_DESC *`) | 4 rasteriser descriptions. |
| 0x7FF4E18FAC0 | `g_StackCaptureFrames` | Section 8.2. |
| 0x7FF4E18CE20 | `IdentityMatrix` | Section 8.1. |
| 0x7FF4E18CEE8 | `byte_7FF4E18CEE8` | Flag: `g_csCompositionEngine` initialised. |
| 0x7FF4E189088 | `byte_7FF4E189088` | Flag: `g_DisplayManager` CS initialised. |

### 8.6 Lookup tables used by the converters (.rdata)

| Address | Name | Contents |
|---|---|---|
| 0x7FF4E17B540 | `GammaLUT_scRGB_to_sRGB` (`unsigned char[3355]`) | Section 4.1. |
| 0x7FF4E17F180 | `GammaLUT_sRGB_to_scRGB` (`float[256]`) | Section 4.1. |
| 0x7FF4E17F184 | `unk_7FF4E17F184` | `GammaLUT_sRGB_to_scRGB[1]` (the same float table, from entry 1), used by the binary search in `Convert_scRGB_float_To_sRGB_UINT16`. |
| 0x7FF4E181580 | 4x4 threshold, B channel (`dword[16]`) | Section 4.4. |
| 0x7FF4E181540 | threshold, G channel (`dword[16]`) | |
| 0x7FF4E1814C0 | threshold, R channel (`dword[16]`) | |
| 0x7FF4E1812F0 | `word_7FF4E1812F0` (`ushort[]`) | 5-bit B and R lookup (`Dither_32bppARGB_565`). |
| 0x7FF4E181380 | `word_7FF4E181380` (`ushort[]`) | 6-bit G lookup. |

### 8.7 Open items

The tuning flags in 8.3 are zero in the file. Their defaults are in `CCommonRegistryData` and in the
`ReadAndClamp*` calls, which belong to the class doc. Any change to the defaults has to be checked there.

---

## 9. Class members in the free-function list (move later)

IDA attributes these functions to a class (`A::B` in the demangled name), but the export placed them in `_global.c`. Their pseudocode belongs in the class's document. Only the role is noted here; the code is not documented in this file.

| Address | Demangled name (as IDA shows it) | Owning class | Where the role is noted |
|---|---|---|---|
| 0x7FF4E0B1864 | `TranslateDXGIorD3DErrorInContext(long,DXGIFunctionContext::Enum,long *)` | `?` | section 1-2 |
| 0x7FF4E0BAAF0 | `IntersectAliasedBoundsRectFWithSurfaceRect(MilRectF const &,TMilRect_<int,tagRECT,MilPointAndSizeL,RectUniqueness::_CMILSurfaceRect_> const &,TMilRect` | `?` | section 5 |
| 0x7FF4E0BB23C | `IntersectBoundsRectFWithSurfaceRect(CRectF<CoordinateSpace::DeviceHPC> const &,TMilRect_<int,tagRECT,MilPointAndSizeL,RectUniqueness::_CMILSurfaceRect` | `?` | section 5 |
| 0x7FF4E0BB248 | `ClipToSafeDeviceBounds(CShapeBase const *,CMatrix<CoordinateSpace::LocalRenderingHPC,CoordinateSpace::DeviceHPC> const *,CRectF<CoordinateSpace::Local` | `?` | section 5 |
| 0x7FF4E0BB34C | `DoesUseMipMapping(MilBitmapInterpolationMode::Enum)` | `?` | section 4 |
| 0x7FF4E0BCA44 | `IntersectCAliasedClipWithSurfaceRect(CAliasedClip const *,TMilRect_<int,tagRECT,MilPointAndSizeL,RectUniqueness::_CMILSurfaceRect_> const &,TMilRect_<` | `?` | section 5 |
| 0x7FF4E0BED34 | `CWatermarkStack<MilVisualRenderParameter *,8,2,4>::Top(MilVisualRenderParameter * *)` | `CWatermarkStack` | section 3 |
| 0x7FF4E0C6CE0 | `CStatistics<unsigned __int64>::RecordSample(unsigned __int64)` | `CStatistics<unsigned __int64>` | section 3 |
| 0x7FF4E0D72C0 | `MilChannel_GetMarshalType(MIL_CHANNEL__ *,MilMarshalType::Enum *)` | `?` | section 6 |
| 0x7FF4E0E3240 | `PixelFormatToDXGIFormat(MilPixelFormat::Enum)` | `?` | section 4 |
| 0x7FF4E0E3D00 | `CStatistics<unsigned __int64>::Initialize(uint)` | `CStatistics<unsigned __int64>` | section 3 |
| 0x7FF4E0E3D78 | `CStatistics<unsigned __int64>::Reset(void)` | `CStatistics<unsigned __int64>` | section 3 |
| 0x7FF4E0E7B1C | `CalcHomogeneousClipTo2D(CRectF<CoordinateSpace::LocalRenderingHPC> const &,CMultiOutSpaceMatrix<CoordinateSpace::LocalRenderingHPC> const &,CMultiOutS` | `?` | section 5 |
| 0x7FF4E0E7BB0 | `CombineContextState3DTransforms(CContextState const *,CMultiOutSpaceMatrix<CoordinateSpace::Local3D> *)` | `?` | section 5 |
| 0x7FF4E0E80F4 | `CalcProjectedBounds<CoordinateSpace::PageInPixels>(CMatrix<CoordinateSpace::Local3D,CoordinateSpace::PageInPixels> const &,CMilPointAndSize3F const *,` | `CalcProjectedBounds` | section 5 |
| 0x7FF4E0E80FC | `CalcProjectedBounds(CBaseMatrix const &,CMilPointAndSize3F const *,TMilRect_<float,MilRectF,MilPointAndSizeF,RectUniqueness::NotNeeded> *,D2DVector2 *` | `?` | section 5 |
| 0x7FF4E0E9E24 | `DisplayId::operator uint(void)` | `DisplayId` | section 1-2 |
| 0x7FF4E0EB280 | `ApplyProjectedMeshTo2DState(CContextState const *,CMILMesh3D *,TMilRect_<int,tagRECT,MilPointAndSizeL,RectUniqueness::_CMILSurfaceRect_> const &,CMatr` | `?` | section 5 |
| 0x7FF4E0EB35C | `Calc2DBoundsAndIdealSamplingEstimates(CMultiOutSpaceMatrix<CoordinateSpace::Local3D> const &,CMilPointAndSize3F const *,CRectF<CoordinateSpace::BaseSa` | `?` | section 5 |
| 0x7FF4E0F42E8 | `GetPixelFormatSize(MilPixelFormat::Enum)` | `?` | section 4 |
| 0x7FF4E0F4360 | `HrCreateBitmapFromSource(IMILBitmapSource *,MilBitmapCreateCacheOption::Enum,CBitmap * *)` | `?` | section 4 |
| 0x7FF4E0F7DF0 | `CDisplaySet::operator new(unsigned __int64,unsigned __int64,unsigned __int64)` | `CDisplaySet` | section 1-2 |
| 0x7FF4E0FBD5C | `HrValidateInitializeCall(HWND__ *,MilWindowLayerType::Enum,TMILFlagsEnum<MilRTInitialization::FlagsEnum>)` | `?` | section 1-2 |
| 0x7FF4E0FD350 | `CDesktopFullScreenRenderTarget::operator new(unsigned __int64,unsigned __int64)` | `CDesktopFullScreenRenderTarget` | section 6 |
| 0x7FF4E100134 | `MilCompositionEngine_InitializePartitionManager(int,void *,MilScheduleType::Enum)` | `?` | section 6 |
| 0x7FF4E10013C | `EnsurePartitionManager(int,void *,MilScheduleType::Enum)` | `?` | section 6 |
| 0x7FF4E101940 | `MilCompositionEngine_UpdateSchedulerSettings(int,MilScheduleType::Enum)` | `?` | section 6 |
| 0x7FF4E101950 | `UpdateSchedulerSettings(int,MilScheduleType::Enum)` | `?` | section 1-2 |
| 0x7FF4E101A40 | `CStatistics<unsigned __int64>::CStatistics<unsigned __int64>(void)` | `CStatistics<unsigned __int64>` | section 3 |
| 0x7FF4E10C140 | `CWatermarkStack<MilVisualRenderParameter *,8,2,4>::Push(MilVisualRenderParameter * const &)` | `CWatermarkStack` | section 3 |
| 0x7FF4E10D83C | `IsValidDitherType(MilBitmapDitherType::Enum)` | `?` | section 4 |
| 0x7FF4E10D860 | `IsValidPaletteType(MilBitmapPaletteType::Enum)` | `?` | section 4 |
| 0x7FF4E110078 | `GetBitmapSourceBounds(IMILBitmapSource *,TMilRect_<float,MilRectF,MilPointAndSizeF,RectUniqueness::NotNeeded> *)` | `?` | section 5 |
| 0x7FF4E11A31C | `CStatistics<unsigned __int64>::~CStatistics<unsigned __int64>(void)` | `CStatistics<unsigned __int64>` | section 3 |
| 0x7FF4E11D058 | `InflateRectFToPointAndSizeL(TMilRect_<float,MilRectF,MilPointAndSizeF,RectUniqueness::NotNeeded> const &,MilPointAndSizeL &)` | `?` | section 5 |
| 0x7FF4E140940 | `MilConnectionManager_NotifyHostEvent(HMIL_CONNECTIONMANAGER__ *,MilMessageClass::Enum,long)` | `?` | section 1-2 |
| 0x7FF4E140AE4 | `MilCrossThreadPacketTransport_Create(HMIL_CONNECTIONMANAGER__ *,MilMarshalType::Enum,HMIL_COMMANDTRANSPORT__ * *)` | `?` | section 6 |
| 0x7FF4E140DDC | `MilUtility_GetTileBrushMapping(_D3DMATRIX const *,_D3DMATRIX const *,MilStretch::Enum,MilHorizontalAlignment::Enum,MilVerticalAlignment::Enum,MilBrush` | `?` | section 6 |
| 0x7FF4E148D60 | `InflateRectF_InPlace(TMilRect_<float,MilRectF,MilPointAndSizeF,RectUniqueness::NotNeeded> *,float)` | `?` | section 5 |
| 0x7FF4E153EF0 | `MIL3DCalcBrushToIdealSampleSpace(CMatrix<CoordinateSpace::Local3D,CoordinateSpace::PageInPixels> const *,CMilPointAndSize3F const *,CRectF<CoordinateS` | `?` | section 5 |
| 0x7FF4E153F40 | `MIL3DCalcProjected2DBounds(CMatrix<CoordinateSpace::Local3D,CoordinateSpace::PageInPixels> const *,CMilPointAndSize3F const *,CRectF<CoordinateSpace::` | `?` | section 5 |
| 0x7FF4E153FAC | `CalcRenderTargetFormat(DXGI_FORMAT,TMILFlagsEnum<MilRTInitialization::FlagsEnum>,DXGI_FORMAT *)` | `?` | section 5 |
| 0x7FF4E1548D0 | `AreTransformedRectanglesClose(TMilRect_<float,MilRectF,MilPointAndSizeF,RectUniqueness::NotNeeded> const *,TMilRect_<float,MilRectF,MilPointAndSizeF,R` | `?` | section 5 |
| 0x7FF4E157764 | `ExtendBaseByAdjacentSectionsOfRect<TMilRect<uint,MilRectU,RectUniqueness::NotNeeded>>(TMilRect<uint,MilRectU,RectUniqueness::NotNeeded> const &,TMilRe` | `ExtendBaseByAdjacentSectionsOfRect` | section 5 |
| 0x7FF4E15C8D8 | `CFloat16::operator float(void)` | `CFloat16` | section 1-2 |
| 0x7FF4E160D0C | `CDesktopHWNDRenderTarget::operator new(unsigned __int64,unsigned __int64)` | `CDesktopHWNDRenderTarget` | section 6 |
| 0x7FF4E161814 | `ExtendBaseByAdjacentSectionsOfRect<TMilRect_<int,tagRECT,MilPointAndSizeL,RectUniqueness::_CMILSurfaceRect_>>(TMilRect_<int,tagRECT,MilPointAndSizeL,R` | `ExtendBaseByAdjacentSectionsOfRect` | section 5 |
| 0x7FF4E162F88 | `MilPfToWic(MilPixelFormat::Enum,_GUID *)` | `?` | section 4 |
| 0x7FF4E164FD8 | `HrWicPfToMil(_GUID const &,MilPixelFormat::Enum *)` | `?` | section 4 |
| 0x7FF4E169B4C | `GetNearestInterchangeFormat(MilPixelFormat::Enum)` | `?` | section 4 |
| 0x7FF4E169BD4 | `GetOp_ConvertFormat_InterchangeToNonHalftoned(MilPixelFormat::Enum)` | `?` | section 4 |
| 0x7FF4E169D24 | `GetOp_ConvertFormat_ToInterchange(MilPixelFormat::Enum)` | `?` | section 4 |
| 0x7FF4E169E7C | `GetOp_Copy(MilPixelFormat::Enum)` | `?` | section 4 |
| 0x7FF4E16B858 | `HasAlphaChannel(MilPixelFormat::Enum)` | `?` | section 4 |
| 0x7FF4E16B8CC | `IsPremultipliedFormOf(MilPixelFormat::Enum,MilPixelFormat::Enum)` | `?` | section 4 |
| 0x7FF4E16B8F4 | `IsNoAlphaFormOf(MilPixelFormat::Enum,MilPixelFormat::Enum)` | `?` | section 4 |
| 0x7FF4E16BE2C | `HrCheckBufferSize(MilPixelFormat::Enum,uint,uint,uint,uint)` | `?` | section 4 |
| 0x7FF4E16BEAC | `HrCheckBufferSize(MilPixelFormat::Enum,uint,WICRect const *,uint)` | `?` | section 5 |

Total: 58.

---

## 10. Thunks and destructors, by owner

Adjustor thunks (`[thunk]:X::M`adjustor{N}'`): `this` is moved by N bytes (the offset of the base sub-object), then the call tail-jumps to `X::M`. Deleting destructors (`X::`scalar deleting destructor'`, `vector deleting destructor'`) are the MSVC pattern: run `~X()`, then `operator delete(this)` when the low bit of the argument is set. Addresses are grouped per owner so the class docs can take them.

### 10.1 Adjustor thunks

| Owner class | Count | Entries (address: method {adjustor}) |
|---|---:|---|
| `CArrayBasedCoverageSet` | 1 | 0x7FF4E10C1E0: `vector deleting destructor' {8} |
| `CAxisAlignedStripClipper` | 1 | 0x7FF4E16CC10: `vector deleting destructor' {8} |
| `CBitmap` | 6 | 0x7FF4E0F9BD8: QueryInterface {40}, 0x7FF4E14B270: CopyPixels {24}, 0x7FF4E14B280: GetResolution {24}, 0x7FF4E14B290: GetSize {24}, 0x7FF4E14B2A0: SetResolution {24}, 0x7FF4E162F08: `vector deleting destructor' {112} |
| `CBitmapLock` | 8 | 0x7FF4E0C5D5C: AddRef {88}, 0x7FF4E0C5D6C: QueryInterface {72}, 0x7FF4E162EF8: GetStride {8}, 0x7FF4E162F18: QueryInterface {88}, 0x7FF4E162F28: GetDataPointer {8}, 0x7FF4E162F58: `vector deleting destructor' {16}, 0x7FF4E162F78: GetSize {8}, 0x7FF4E164524: AddRef {80} |
| `CBitmapLockUnaligned` | 1 | 0x7FF4E162F68: `vector deleting destructor' {16} |
| `CBitmapOfDeviceBitmaps` | 1 | 0x7FF4E1564B0: `vector deleting destructor' {112} |
| `CClientMemoryBitmap` | 1 | 0x7FF4E14B260: `vector deleting destructor' {112} |
| `CComposition` | 1 | 0x7FF4E148020: `vector deleting destructor' {16} |
| `CCompressedSourceBitmap` | 5 | 0x7FF4E0BBCB0: AddRef {24}, 0x7FF4E0F9D2C: Release {40}, 0x7FF4E0F9D3C: AddRef {40}, 0x7FF4E1649C0: `vector deleting destructor' {112}, 0x7FF4E1649E0: CopyPixels {24} |
| `CConnectionContext` | 1 | 0x7FF4E119844: `vector deleting destructor' {8} |
| `CCrossThreadComposition` | 5 | 0x7FF4E0B117C: AddRef {16}, 0x7FF4E0B11A0: Release {16}, 0x7FF4E144EC0: AddRef {48}, 0x7FF4E144F24: Release {48}, 0x7FF4E144F34: `vector deleting destructor' {16} |
| `CD3DSurface` | 2 | 0x7FF4E0BB88C: AddRef {80}, 0x7FF4E0DE1B0: Release {80} |
| `CDemandBitmap` | 1 | 0x7FF4E166908: `vector deleting destructor' {112} |
| `CDesktopFullScreenRenderTarget` | 5 | 0x7FF4E0B58D4: QueryInterface {64}, 0x7FF4E0FCE00: AddRef {128}, 0x7FF4E0FDB2C: Release {128}, 0x7FF4E160BA0: QueryInterface {128}, 0x7FF4E160BB4: `vector deleting destructor' {16} |
| `CDesktopRenderTarget` | 10 | 0x7FF4E0B18F0: Release {16}, 0x7FF4E0B67B0: GetBounds {48}, 0x7FF4E0EC248: Clear {48}, 0x7FF4E0F6360: AddRef {64}, 0x7FF4E0F6370: Release {64}, 0x7FF4E1600A8: GetPixelFormat {48}, 0x7FF4E160804: GetColorSpace {48}, 0x7FF4E160844: GetNumQueuedPresents {48}, 0x7FF4E160854: GetCustomColorSpaceInfo {48}, 0x7FF4E160864: End3D {48} |
| `CDrawingContext` | 1 | 0x7FF4E0E51A8: `vector deleting destructor' {8} |
| `CDummyRenderTarget` | 14 | 0x7FF4E0EC02C: Clear {24}, 0x7FF4E160ADC: GetNumQueuedPresents {24}, 0x7FF4E160AEC: GetCustomColorSpaceInfo {16}, 0x7FF4E160AFC: QueryInterface {16}, 0x7FF4E160B0C: GetBounds {16}, 0x7FF4E160B1C: GetCustomColorSpaceInfo {24}, 0x7FF4E160B2C: QueryInterface {24}, 0x7FF4E160B3C: GetBounds {24}, 0x7FF4E160B4C: QueryInterface {32}, 0x7FF4E160B5C: GetNumQueuedPresents {16}, 0x7FF4E160B6C: SetPosition {8}, 0x7FF4E160B7C: AddRef {16}, 0x7FF4E164554: HasPremultipliedAlpha {16}, 0x7FF4E1645E4: Release {32} |
| `CDxFlipModelSurface` | 1 | 0x7FF4E14B7D8: `vector deleting destructor' {96} |
| `CEffectList` | 1 | 0x7FF4E0E5A24: `vector deleting destructor' {8} |
| `CFlipChain` | 1 | 0x7FF4E15125C: `vector deleting destructor' {96} |
| `CFormatConverter` | 6 | 0x7FF4E0C55A0: Release {72}, 0x7FF4E0C5D4C: Release {88}, 0x7FF4E165B70: GetSize {16}, 0x7FF4E165B80: `vector deleting destructor' {16}, 0x7FF4E165B90: CopyPixels {16}, 0x7FF4E165BA0: GetResolution {16} |
| `CHw3DGeometryRenderer` | 1 | 0x7FF4E157B80: `vector deleting destructor' {8} |
| `CHwBitmapCache` | 1 | 0x7FF4E0C1240: IsValid {80} |
| `CHwCacheablePoolBrush` | 4 | 0x7FF4E15CFE0: Release {8}, 0x7FF4E15D060: `vector deleting destructor' {8}, 0x7FF4E15D06C: AddRef {32}, 0x7FF4E15D08C: Release {32} |
| `CHwDestinationTexture` | 3 | 0x7FF4E0CE830: Release {24}, 0x7FF4E0CE840: AddRef {24}, 0x7FF4E15D1B0: `vector deleting destructor' {24} |
| `CHwDiffuseShader` | 2 | 0x7FF4E15D0B0: AddRef {64}, 0x7FF4E15D0C0: Release {64} |
| `CHwDisplayRenderTarget` | 2 | 0x7FF4E15FDEC: AddRef {1336}, 0x7FF4E1742E0: ReadTexture {1392} |
| `CHwFFShader` | 1 | 0x7FF4E0EAC80: `vector deleting destructor' {64} |
| `CHwFullScreenRenderTarget` | 1 | 0x7FF4E0FDD88: `vector deleting destructor' {1336} |
| `CHwLinearGradientBrush` | 1 | 0x7FF4E15CFC0: `vector deleting destructor' {8} |
| `CHwSolidBrush` | 1 | 0x7FF4E117F60: `vector deleting destructor' {24} |
| `CHwSurfaceRenderTarget` | 1 | 0x7FF4E15F754: `vector deleting destructor' {1336} |
| `CHwTextureRenderTarget` | 16 | 0x7FF4E0E9168: Release {1392}, 0x7FF4E0E918C: `vector deleting destructor' {1336}, 0x7FF4E0ED5D4: QueryInterface {1392}, 0x7FF4E15FCF0: HasPremultipliedAlpha {1392}, 0x7FF4E15FD04: GetBounds {1392}, 0x7FF4E15FD18: Begin3D {1392}, 0x7FF4E15FD30: GetColorSpace {1392}, 0x7FF4E15FD44: QueryInterface {1336}, 0x7FF4E15FD58: Clear {1392}, 0x7FF4E15FD70: GetPixelFormat {1392}, 0x7FF4E15FD84: AddRef {1392}, 0x7FF4E15FD98: IgnoreAlphaChannel {1392}, 0x7FF4E15FDB0: GetNumQueuedPresents {1392}, 0x7FF4E15FDC4: GetCustomColorSpaceInfo {1392}, 0x7FF4E15FDD8: End3D {1392}, 0x7FF4E1742CC: Release {1336} |
| `CMILBitmapSourceFromWic` | 6 | 0x7FF4E162F48: AddRef {72}, 0x7FF4E164544: QueryInterface {80}, 0x7FF4E164F98: GetSize {8}, 0x7FF4E164FA8: CopyPixels {8}, 0x7FF4E164FB8: GetResolution {8}, 0x7FF4E164FC8: `vector deleting destructor' {16} |
| `CMILBrushLinearGradient` | 15 | 0x7FF4E0BAE30: AddRef {32}, 0x7FF4E149B20: QueryInterface {24}, 0x7FF4E14ABD4: QueryInterface {96}, 0x7FF4E14AC00: QueryInterface {208}, 0x7FF4E14AC40: GetClass {112}, 0x7FF4E14AC5C: SetEndPoints {112}, 0x7FF4E14AC68: GetColorInterpolationMode {112}, 0x7FF4E14AC84: SetColorInterpolationMode {112}, 0x7FF4E14ACA0: SetWrapMode {112}, 0x7FF4E14ACC0: SetColors {112}, 0x7FF4E14ACDC: AddColorWithPosition {112}, 0x7FF4E171A54: AddRef {96}, 0x7FF4E171A64: Release {208}, 0x7FF4E171A78: AddRef {208}, 0x7FF4E171A8C: Release {96} |
| `CMILBrushSolid` | 1 | 0x7FF4E0BBF30: Release {24} |
| `CMILFactory` | 1 | 0x7FF4E1196D0: `vector deleting destructor' {8} |
| `CMILGroupNotificationTransport` | 3 | 0x7FF4E140910: AddRef {8}, 0x7FF4E140920: QueryInterface {8}, 0x7FF4E146AEC: `vector deleting destructor' {8} |
| `CMetaBitmapRenderTarget` | 13 | 0x7FF4E0E917C: Release {48}, 0x7FF4E0E9294: `vector deleting destructor' {64}, 0x7FF4E0E97D4: Release {56}, 0x7FF4E0E97F4: AddRef {56}, 0x7FF4E0E9850: GetBounds {48}, 0x7FF4E0E9CF4: QueryInterface {56}, 0x7FF4E0EC238: QueryInterface {48}, 0x7FF4E16008C: HasPremultipliedAlpha {48}, 0x7FF4E160098: Begin3D {48}, 0x7FF4E1607F4: Release {64}, 0x7FF4E160814: AddRef {64}, 0x7FF4E160824: QueryInterface {64}, 0x7FF4E160834: AddRef {48} |
| `CMilCachedVisualImageDuce` | 1 | 0x7FF4E151770: `vector deleting destructor' {40} |
| `CMilConnection` | 6 | 0x7FF4E11A634: `vector deleting destructor' {16}, 0x7FF4E141998: QueryInterface {16}, 0x7FF4E1419A4: Release {8}, 0x7FF4E1419B4: Release {16}, 0x7FF4E1419C4: AddRef {8}, 0x7FF4E1419D4: AddRef {16} |
| `CMilGdiSpriteBitmap` | 1 | 0x7FF4E14C98C: `vector deleting destructor' {96} |
| `CMilImageSource` | 1 | 0x7FF4E0BAE20: Release {32} |
| `CMilRedirectedGDISurface` | 1 | 0x7FF4E0F0894: `vector deleting destructor' {8} |
| `CMilServerChannel` | 3 | 0x7FF4E1188FC: `vector deleting destructor' {16}, 0x7FF4E144CB4: Release {8}, 0x7FF4E15CFD0: AddRef {8} |
| `CMilSurfaceManager` | 2 | 0x7FF4E119784: `vector deleting destructor' {8}, 0x7FF4E141170: Release {8} |
| `CPalette` | 8 | 0x7FF4E162F38: Release {80}, 0x7FF4E164504: HasAlpha {8}, 0x7FF4E164514: GetColors {8}, 0x7FF4E164534: GetColorCount {8}, 0x7FF4E164564: InitializeCustom {8}, 0x7FF4E1645A4: IsGrayscale {8}, 0x7FF4E1645B4: IsBlackWhite {8}, 0x7FF4E1645D4: `vector deleting destructor' {16} |
| `CSameThreadComposition` | 1 | 0x7FF4E144ED0: `vector deleting destructor' {16} |
| `CSourceBitmap` | 8 | 0x7FF4E0B1900: AddRef {16}, 0x7FF4E0BB370: QueryInterface {16}, 0x7FF4E164594: `vector deleting destructor' {112}, 0x7FF4E1645C4: CopyPixels {24}, 0x7FF4E1649D0: AddRef {48}, 0x7FF4E1649F0: QueryInterface {48}, 0x7FF4E164A10: Release {48}, 0x7FF4E164A20: QueryInterface {32} |
| `CSystemMemoryBitmap` | 1 | 0x7FF4E164A00: `vector deleting destructor' {112} |
| `CUnknownNoRefWrapper<CSourceBitmap>` | 2 | 0x7FF4E164574: AddRef {48}, 0x7FF4E164584: Release {40} |
| `LocalMILObject<CMILBrushBitmap>` | 1 | 0x7FF4E148D10: AddRef {32} |
| `LocalMILObject<CMILBrushLinearGradient>` | 2 | 0x7FF4E14ABE4: Release {96}, 0x7FF4E14AC20: AddRef {208} |
| `LocalMILObject<CMILBrushSolid>` | 1 | 0x7FF4E0CBAF8: Release {24} |

Total thunks: 185.

### 10.2 Deleting destructors

| Owner class | Count | Addresses |
|---|---:|---|
| `AsyncFlushResponse` | 1 | 0x7FF4E11C324 |
| `CArrayBasedCoverageSet` | 1 | 0x7FF4E10C1EC |
| `CAxisAlignedStripClipper` | 1 | 0x7FF4E16CBC4 |
| `CBaseClipStack` | 1 | 0x7FF4E14A030 |
| `CBaseRenderTarget` | 1 | 0x7FF4E1741C4 |
| `CBaseSurfaceRenderTarget<CHwRenderTargetLayerData>` | 1 | 0x7FF4E15F768 |
| `CBitmap` | 1 | 0x7FF4E161FA0 |
| `CBitmapColorKey` | 1 | 0x7FF4E15BBE0 |
| `CBitmapLock` | 1 | 0x7FF4E0C5A78 |
| `CBitmapLockUnaligned` | 1 | 0x7FF4E162BD4 |
| `CBitmapOfDeviceBitmaps` | 1 | 0x7FF4E0F53C0 |
| `CBlurEffect` | 1 | 0x7FF4E1186D4 |
| `CBoolean` | 2 | 0x7FF4E16CB1C, 0x7FF4E16CB8C |
| `CBoundsTask` | 1 | 0x7FF4E151854 |
| `CBrushIntermediateCache` | 1 | 0x7FF4E153BFC |
| `CBrushRealizer` | 1 | 0x7FF4E15188C |
| `CBrushResourceRealizer` | 1 | 0x7FF4E0DF578 |
| `CClientMemoryBitmap` | 1 | 0x7FF4E0DCE80 |
| `CColorReduce` | 1 | 0x7FF4E169340 |
| `CColorReduceMC` | 1 | 0x7FF4E1687BC |
| `CComposeTop` | 1 | 0x7FF4E11AF90 |
| `CComposition` | 1 | 0x7FF4E1476F0 |
| `CCompoundShapeNoRef` | 1 | 0x7FF4E149E70 |
| `CCompressedSourceBitmap` | 1 | 0x7FF4E11918C |
| `CConnectionContext` | 1 | 0x7FF4E119850 |
| `CCrossThreadComposition` | 1 | 0x7FF4E1199C0 |
| `CD3DDeviceLevel1` | 1 | 0x7FF4E118044 |
| `CD3DDeviceTable` | 1 | 0x7FF4E154044 |
| `CD3DGlyphTank` | 1 | 0x7FF4E0FA438 |
| `CD3DResource` | 1 | 0x7FF4E157934 |
| `CD3DTexture` | 1 | 0x7FF4E15810C |
| `CD3DTextureSurface` | 1 | 0x7FF4E0DDF0C |
| `CD3DVertexBufferDUV6` | 1 | 0x7FF4E1578F4 |
| `CD3DVidMemOnlyTexture` | 1 | 0x7FF4E0DE090 |
| `CDWMSwapChain` | 1 | 0x7FF4E0FDB40 |
| `CDXGIAdapterLimited` | 1 | 0x7FF4E11A220 |
| `CDXGIEnumeration` | 1 | 0x7FF4E11A148 |
| `CDemandBitmap` | 1 | 0x7FF4E165CB0 |
| `CDesktopFullScreenRenderTarget` | 1 | 0x7FF4E0FDE48 |
| `CDeviceDependentResource` | 1 | 0x7FF4E14B870 |
| `CDrawingContext` | 1 | 0x7FF4E0E51B4 |
| `CDxFlipModelSurface` | 1 | 0x7FF4E1110F0 |
| `CEffectList` | 1 | 0x7FF4E0E5A30 |
| `CFigureBase` | 1 | 0x7FF4E16CFAC |
| `CFigureData` | 1 | 0x7FF4E0D33C8 |
| `CFlipChain` | 1 | 0x7FF4E11479C |
| `CFormatConverter` | 1 | 0x7FF4E10D510 |
| `CGlyphRunResource` | 1 | 0x7FF4E0F1E28 |
| `CHw3DGeometryRenderer` | 1 | 0x7FF4E1579B0 |
| `CHwBitmapBrush` | 1 | 0x7FF4E118684 |
| `CHwBitmapCache` | 1 | 0x7FF4E0DE22C |
| `CHwBitmapColorSource` | 1 | 0x7FF4E0F0B1C |
| `CHwBlurShader` | 1 | 0x7FF4E118560 |
| `CHwCacheablePoolBrush` | 1 | 0x7FF4E15CFF0 |
| `CHwColorComponentSource` | 1 | 0x7FF4E117A10 |
| `CHwColorTransformColorSource` | 1 | 0x7FF4E15D1E4 |
| `CHwConstantAlphaColorSource` | 1 | 0x7FF4E15FB40 |
| `CHwConstantAlphaScalableColorSource` | 1 | 0x7FF4E0D7A90 |
| `CHwConstantColorSource` | 1 | 0x7FF4E15FAD0 |
| `CHwD3DIndexBuffer` | 1 | 0x7FF4E11830C |
| `CHwDestinationTexture` | 1 | 0x7FF4E1185EC |
| `CHwDeviceBitmapColorSource` | 1 | 0x7FF4E0F5320 |
| `CHwDiffuseShader` | 1 | 0x7FF4E0EAC8C |
| `CHwDisplayRenderTarget` | 1 | 0x7FF4E0FDD98 |
| `CHwLinearGradientBrush` | 1 | 0x7FF4E15CD54 |
| `CHwLinearGradientBrushPoolManager` | 1 | 0x7FF4E117E20 |
| `CHwLinearGradientColorSource` | 1 | 0x7FF4E15E914 |
| `CHwPipeline` | 1 | 0x7FF4E15FBD8 |
| `CHwPipelineShader` | 1 | 0x7FF4E1183FC |
| `CHwRenderStateManager` | 1 | 0x7FF4E118380 |
| `CHwShaderCache` | 1 | 0x7FF4E1184A0 |
| `CHwShaderPipeline` | 1 | 0x7FF4E15EE00 |
| `CHwSolidBrush` | 1 | 0x7FF4E117F6C |
| `CHwSolidColorTextureSource` | 1 | 0x7FF4E15E548 |
| `CHwSurfaceRenderTarget` | 1 | 0x7FF4E15EE40 |
| `CHwTextureRenderTarget` | 1 | 0x7FF4E0E919C |
| `CHwTexturedColorSource` | 1 | 0x7FF4E15B850 |
| `CHwTexturedColorSourceBrush` | 1 | 0x7FF4E15FE00 |
| `CHwVertexBuffer` | 1 | 0x7FF4E0C0460 |
| `CLocalMrowWriter<SharedBufferDataFlipChain>` | 1 | 0x7FF4E1145A4 |
| `CLocalMrowWriter<_DWM_TIMING_INFO_EX>` | 1 | 0x7FF4E119264 |
| `CMILBitmapSourceFromWic` | 1 | 0x7FF4E164AB0 |
| `CMILBrushGradient` | 1 | 0x7FF4E1720E0 |
| `CMILBrushSolid` | 1 | 0x7FF4E148CDC |
| `CMILCOMBase` | 1 | 0x7FF4E16B728 |
| `CMILFactory` | 1 | 0x7FF4E1196DC |
| `CMILGroupNotificationTransport` | 1 | 0x7FF4E1467F8 |
| `CMILMesh3D` | 1 | 0x7FF4E0E90A0 |
| `CMILObject` | 1 | 0x7FF4E172510 |
| `CMILPoolResource` | 1 | 0x7FF4E17255C |
| `CMILTransportGroup` | 1 | 0x7FF4E14365C |
| `CMTALock` | 1 | 0x7FF4E16C478 |
| `CMediaControl` | 1 | 0x7FF4E154B00 |
| `CMesh2DGeometryGenerator` | 1 | 0x7FF4E15FC18 |
| `CMetaBitmapRenderTarget` | 1 | 0x7FF4E0E92A0 |
| `CMetaRenderTarget` | 1 | 0x7FF4E1618C0 |
| `CMilAmbientLightDuce` | 1 | 0x7FF4E1194F0 |
| `CMilBrushDuce` | 1 | 0x7FF4E148C44 |
| `CMilCachedVisualImageDuce` | 1 | 0x7FF4E0E65A8 |
| `CMilChannel` | 1 | 0x7FF4E118C9C |
| `CMilClientChannelTable` | 1 | 0x7FF4E143EFC |
| `CMilCombinedGeometryDuce` | 1 | 0x7FF4E115B58 |
| `CMilConnection` | 1 | 0x7FF4E11A640 |
| `CMilConnectionManager` | 1 | 0x7FF4E11A76C |
| `CMilCrossThreadTransport` | 1 | 0x7FF4E11A818 |
| `CMilGdiSpriteBitmap` | 1 | 0x7FF4E0F09A0 |
| `CMilGeometry2DDuce` | 1 | 0x7FF4E14AE64 |
| `CMilGeometry2DGroupDuce` | 1 | 0x7FF4E0DEEF0 |
| `CMilGeometryModel3DDuce` | 1 | 0x7FF4E0E66D4 |
| `CMilImageBrushDuce` | 1 | 0x7FF4E0E5944 |
| `CMilImageSource` | 1 | 0x7FF4E14F8E4 |
| `CMilLinearGradientBrushDuce` | 1 | 0x7FF4E14AA0C |
| `CMilMatrixCameraDuce` | 1 | 0x7FF4E0E680C |
| `CMilMatrixTransform3DDuce` | 1 | 0x7FF4E0E6780 |
| `CMilMatrixTransformDuce` | 1 | 0x7FF4E14AD40 |
| `CMilMeshGeometry2DDuce` | 1 | 0x7FF4E0F0C60 |
| `CMilMeshGeometry3DDuce` | 1 | 0x7FF4E0E6694 |
| `CMilModel3DGroupDuce` | 1 | 0x7FF4E0E67C0 |
| `CMilPathGeometryDuce` | 1 | 0x7FF4E0DCF20 |
| `CMilRectangleGeometryDuce` | 1 | 0x7FF4E105A78 |
| `CMilRedirectedGDISurface` | 1 | 0x7FF4E0F08A0 |
| `CMilScaleTransformDuce` | 1 | 0x7FF4E14AD9C |
| `CMilScene3DDuce` | 1 | 0x7FF4E0E684C |
| `CMilServerChannel` | 1 | 0x7FF4E118910 |
| `CMilServerChannelTable` | 1 | 0x7FF4E144C34 |
| `CMilServerConnectionManager` | 1 | 0x7FF4E119ECC |
| `CMilSlaveBitmap` | 1 | 0x7FF4E0E5E54 |
| `CMilSlaveGlyphCache` | 1 | 0x7FF4E1190D0 |
| `CMilSlaveHandleTable` | 1 | 0x7FF4E1189C0 |
| `CMilSlaveRenderData` | 1 | 0x7FF4E0F0BE0 |
| `CMilSlaveResource` | 1 | 0x7FF4E14ACE8 |
| `CMilSolidColorBrushDuce` | 1 | 0x7FF4E0F1DB4 |
| `CMilSurfaceManager` | 1 | 0x7FF4E119790 |
| `CMilTileBrushDuce` | 1 | 0x7FF4E14A96C |
| `CMilTransformGroupDuce` | 1 | 0x7FF4E14ADF8 |
| `CMilTranslateTransformDuce` | 1 | 0x7FF4E10FBA8 |
| `CMilTsTransport` | 1 | 0x7FF4E1421AC |
| `CMilVisual` | 1 | 0x7FF4E0F0BA0 |
| `CMilVisualGroupDuce` | 1 | 0x7FF4E14E064 |
| `CMrowReader<SharedBufferDataFlipChain>` | 1 | 0x7FF4E114720 |
| `CMrowReader<_DWM_TIMING_INFO_EX>` | 1 | 0x7FF4E1192D0 |
| `COutline` | 1 | 0x7FF4E16CC78 |
| `CPalette` | 1 | 0x7FF4E1630C8 |
| `CPartitionScheduler` | 1 | 0x7FF4E143FF4 |
| `CPartitionThread` | 1 | 0x7FF4E0FF810 |
| `CPartitionVerticalBlankScheduler` | 1 | 0x7FF4E11A454 |
| `CPopulationSinkAdapter` | 1 | 0x7FF4E16CD70 |
| `CRectFillTessellator` | 1 | 0x7FF4E0BBE20 |
| `CRectangle` | 1 | 0x7FF4E1128F0 |
| `CRectangleFigure` | 1 | 0x7FF4E151D40 |
| `CRenderTarget` | 1 | 0x7FF4E148EAC |
| `CRenderTargetManager` | 1 | 0x7FF4E11A084 |
| `CSameThreadComposition` | 1 | 0x7FF4E144D0C |
| `CScanPipeline` | 1 | 0x7FF4E169378 |
| `CScanner` | 3 | 0x7FF4E16CCDC, 0x7FF4E16CD20, 0x7FF4E16D614 |
| `CShape` | 1 | 0x7FF4E0CCFA0 |
| `CShapeBase` | 1 | 0x7FF4E149F14 |
| `CSlaveHWndRenderTarget` | 1 | 0x7FF4E11937C |
| `CSlaveOffScreenRenderTarget` | 1 | 0x7FF4E1450AC |
| `CStandardSwapChain` | 1 | 0x7FF4E157DCC |
| `CSwRenderTargetGetBounds` | 1 | 0x7FF4E0F00FC |
| `CSwapChainBase` | 1 | 0x7FF4E157C70 |
| `CSystemMemoryBitmap` | 1 | 0x7FF4E10BBD0 |
| `CTessellator` | 1 | 0x7FF4E16D2F0 |
| `CUnknownNoRefWrapper<CSourceBitmap>` | 1 | 0x7FF4E0E5F20 |
| `CWindowManager` | 1 | 0x7FF4E119FD4 |
| `CWindowNode` | 1 | 0x7FF4E0F0FE0 |
| `CWindowRenderTarget` | 1 | 0x7FF4E1481A4 |
| `CaptureBitsResponse` | 1 | 0x7FF4E10D440 |
| `CaptureMetaRTBitsResponse` | 1 | 0x7FF4E14A610 |
| `HANDLE_TABLE` | 1 | 0x7FF4E143F3C |
| `LocalMILObject<CImmediateBrushRealizer>` | 1 | 0x7FF4E0E5168 |
| `LocalMILObject<CMILBrushBitmap>` | 1 | 0x7FF4E10BAD0 |
| `LocalMILObject<CMILBrushLinearGradient>` | 1 | 0x7FF4E1718D8 |
| `PathGeometryData` | 1 | 0x7FF4E152050 |
| `ResponseItem` | 1 | 0x7FF4E141DAC |
| `TMilSlaveValue<MilColorTransform,MILCMD_COLORTRANSFORMRESOURCE,34>` | 1 | 0x7FF4E14A7C0 |
| `TMilSlaveValue<MilPoint2D,MILCMD_POINTRESOURCE,30>` | 1 | 0x7FF4E14A914 |
| `TMilSlaveValue<MilPointAndSizeD,MILCMD_RECTRESOURCE,31>` | 1 | 0x7FF4E0E59DC |
| `TMilSlaveValue<MilSizeD,MILCMD_SIZERESOURCE,32>` | 1 | 0x7FF4E0E6554 |
| `TMilSlaveValue<_D3DCOLORVALUE,MILCMD_COLORRESOURCE,29>` | 1 | 0x7FF4E0F1494 |
| `TMilSlaveValue<_MilMatrix3x2D,MILCMD_MATRIXRESOURCE,33>` | 1 | 0x7FF4E14A76C |
| `TMilSlaveValue<double,MILCMD_DOUBLERESOURCE,28>` | 1 | 0x7FF4E0DE1E4 |
| `WPF` | 1 | 0x7FF4E154E90 |

Total deleting destructors: 187.
