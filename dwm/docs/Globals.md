# Free functions and globals of dwm.exe

Everything in `export/classes/_global.c`: 196 functions, of which about 50 are real code. The rest are CRT, import and delay-load thunks that the compiler and `msvcrt.lib`
provide. Addresses use the image base `0x100000000`. Behaviour read from the code is unmarked; `(guess)` marks inference.

## 1. Entry and process heap

| Address | Function | Behaviour |
|---|---|---|
| `0x1000049D4` | `_WinMainStartup` | The real entry point. `AvCreateProcessHeap`, then `WinMainCRTStartup`, then `AvDestroyProcessHeap`. If the heap fails it returns 0 without running the CRT. |
| `0x100004E80` | `WinMain` | `SetErrorMode(0x8001)`, registers the Dwm-Dwm ETW provider, `CDwmAppHost::Initialize`, PORT10: after a successful `Initialize`, `Platform::StartDisplayBroker` (`dwm.md` §2), `CGhostMgr::Initialize` (result ignored, see `dwm.md` §10.1), `CDwmAppHost::Run`, `CGhostMgr::SetInShutdown`, `CDwmAppHost::Cleanup`, `CGhostMgr::Cleanup`, `CDwmAppHost::Exit`. Exit code: `0xD00002FE` if `s_fDeliberateTermination`, else the first failure. Line `0x452`. Does not return. |
| `0x10000435C` | `AvCreateProcessHeap` | `g_hProcessHeap = GetProcessHeap()`, then builds `WPF::g_pProcessHeap` in an 8-byte block holding only the `WPF::ProcessHeapImpl` vtable. |
| `0x10000FF2C` | `AvDestroyProcessHeap` | Frees that block. |
| `0x100003710` | `DwmGetThreadPriority` | Returns 15 (`THREAD_PRIORITY_TIME_CRITICAL`). Used for the port thread and the scheduler. |

## 2. Instrumentation

Same family as `../udwm/docs/Globals.md` §4. Compare each function with this binary's before copying.

| Address | Function |
|---|---|
| `0x100001200` | `IsOOM(long)` |
| `0x100001E9C` | `MilInstrumentationCheckHR(flags, list, count, hr, line)` |
| `0x100001F30` | `IsHRInList` |
| `0x10000FC60` | `EnsureStackCaptureRegisteredWithWER` (`WerRegisterMemoryBlock`, resolved at run time from `kernel32.dll`) |
| `0x10000FCC8`, `0x10000FD8C` | `DoStackCapture` |
| `0x10000FDA0` | `MilInstrumentationHandleFailure` |
| `0x10000FE04` | `CheckGUIHandleQuota` (the USER entry of `g_GUIHandleQuota` at `0x10001B638`, which has `GDIProcessHandleQuota` and `USERProcessHandleQuota`; the value, default 10000, minus 1/8) |
| `0x10000FFD4` | `BreakOnUnexpectedErrors` (registry) |
| `0x100010014` | `BreakForInstrumentation` |
| `0x100010060` | `MilUnexpectedError` |
| `0x1000100FC` | `MilInstrumentationBreak` |
| `0x100010160`, `0x1000101B0` | `IsKernelDebuggerEnabled`, `IsKernelDebuggerPresent` |
| `0x100010220` | `AssertW` |

`src/Instrumentation.h`. The stack capture ring `g_StackCaptureFrames` (`0x10001B6C0`, 256 records of 40 bytes) and its index `g_nCurrentStackCaptureIndex` (`0x10001B630`) are registered with WER, so they land in crash dumps. Flags of `MilInstrumentationCheckHR`: 1 break, 2 the list holds the failures (otherwise the codes to ignore), 4 stack capture, 8 break only with a kernel debugger, 0x10 exit on out of memory. Nearly every check passes 5.

The out-of-memory list has nine entries, built on first use in two copies (`0x10001B2B8`, `0x10001B2E0`): `0x8007000E` twice, `0x80070008`, `0x800705AA`, `0x800705AF`, `0xD000009A`, `0xD000012D`, `0xD0000017`, `0xD0000044`.

## 3. ETW

| Address | Function |
|---|---|
| `0x10000587C` | `McGenEventRegister` |
| `0x1000058A4` | `McGenControlCallbackV2` |
| `0x10000EF80` | `McGenEventUnregister` |
| `0x100008800` | `TemplateEventDescriptor` |
| `0x10000F140`, `0x10000E200`, `0x10000EF10`, `0x10000E258` | `Template_q`, `_qq`, `_qqq`, `_qqqqq` |

Providers and events: `dwm.md` §9, `src/Etw.h`. `Template_qq`, `Template_qqq` and `Template_qqqqq` have their handles built in, and the last two their descriptors too, by LTCG. `src/` keeps the arguments. Sites guard the write with the context's `IsEnabled`, level and keywords (`EtwEnabled`); `UdwmProcessModeChange_Info` uses `EtwEventEnabled` instead.

## 4. Registry, strings, colorization

| Address | Function | Behaviour |
|---|---|---|
| `0x100002314` | `DwmRegGetPreferenceDword(name, out)` | Reads `Software\Microsoft\Windows\DWM`. |
| `0x10000236C` | `DwmRegGetDword(root, key, name, out)` | `RegGetValueW` with `RRF_RT_REG_DWORD`, `RRF_ZEROONFAILURE`. `key` is ignored: the DWM key is built in. |
| `0x1000079E4` | `DwmRegSetDword(root, key, name, value)` | `root` and `key` are ignored: always `HKCU\Software\Microsoft\Windows\DWM`. |
| `0x100010414` | `RegGetDword` | Stores the value even if it is not a `REG_DWORD`, and then returns false. |
| `0x100010474` | `RegGetHKLMDword` | The key argument is ignored: `Software\Microsoft\Avalon.Graphics` is built in. |
| `0x100010A80` | `DwmpLoadColorizationParameter` | |
| `0x100010B04` | `DwmpReadColorizationParameters` | Reads the seven `Colorization*` values from HKCU into `DWM_COLORIZATION_PARAMS`, stopping at the first failure with the earlier ones stored. A missing value is expected (`ERROR_FILE_NOT_FOUND` in the check's list). |
| `0x100003B2C`, `0x100003E38`, `0x100005454` | `StringCchCatW`, `StringCchCopyW`, `StringCchPrintfW` | Strsafe, inlined into the module. |
| `0x100005230` | `DynArrayUntracked<void *>::Add` | The wait-handle list. `DynArrayImpl.md`. |

## 5. Ghost support

Called by the ghost classes (`CGhostMgr.md`). In `src/GhostGlobals.cpp`.

| Address | Function | Behaviour |
|---|---|---|
| `0x100004C68`, `0x100004C60` | `SuperclassGhosts`, `SuperclassGhostsThreadProc` | Creates a throwaway `Ghost` class window on its own thread, and replaces the class's `GCLP_WNDPROC` (-24) with `CGhostWindow::s_GhostWndProc`. |
| `0x100009C50` | `HandleGhostMsg(msg, fSync)` | Copies the 0x50-byte message with the manager, `fSync` and an "on heap" flag into a 0x60-byte block, and queues `GhostLPCThreadProc`. If allocation or queueing fails, it runs inline on the port thread with a stack copy. With no manager the original returns without replying; `/src` replies to a sync request (`dwm.md` §10.1). |
| `0x100009CF8` | `GhostLPCThreadProc` | Runs `CGhostMgr::HandleRequest`, which replies, releases the manager, frees the block. The original clears `fSync` and then tests it for a reply, which is dead code. |
| `0x10000E2E8` | `ReplyToSyncGhostMsg` | `CDwmAppHost::ReplyToSessionPortMsg`. |
| `0x100008814` | `ProcessNameFromPid` | The file name of the image, at most 64 characters. |
| `0x1000088D8` | `GetDesktopName` | `UOI_NAME` in a block of `g_hProcessHeap`. |
| `0x100008988` | `CreateAlphaBitmap` | A DIB section in the screen's format, or 24 bits if that fails. |
| `0x100009640` | `GetExtendedClientRect` | The window without its frame from `AdjustWindowRectEx`, with the scroll bars. |
| `0x100009AB0`, `0x100009B10` | `IsStartButtonWindow`, `IsTrayWindow` | Window property `StartButtonTag` with the tray as owner; class `Shell_TrayWnd`. |
| `0x100010F70` | `IsWindowRectGreaterOrEqualToWorkArea` | Against the monitor's work area. |

## 6. Windows Error Reporting

| Address | Function | Behaviour |
|---|---|---|
| `0x100012C4C` | `WersvcSendMessage` | Fires the WER service trigger through `EtwEventWriteNoRegistration` (provider `e46eead8-0c54-4489-9898-8fa79d059e0e`), waits up to 15 s for `\KernelObjects\SystemErrorPortReady`, connects to `\WindowsErrorReportingServicePort` with `NtAlpcConnectPort` (10 s) and exchanges one 0x458-byte message. PORT10: 0x578 bytes on 10240 and later, converted by `src/platform/WerHang.cpp`. |
| `0x1000131B4` | `ReportHangInternal(hwnd, ...)` | Request type `0x10000000`. Reply `0x10000005` gives a dialog to `RegisterErrorReportingDialog`. SQM: `0x6F9`, `0x18D4` no service, `0x18D5` an answer, and stream `0x7CA` with a hash of the image name. The hash has no effect here, and is kept. |
| `0x1000134B4` | `CancelHangReporting(pid)` | Request type `0x10000006`. SQM `0x6FA`, stream `0x7C9`. |
| `0x100013008` | `GetApplicationName` | Falls back to the literal `L"Unknown"`. |

## 7. Telemetry and help

| Address | Function |
|---|---|
| `0x10000328C` | `WinSqmIsOptedIn_CachedInDwm` |
| `0x100009A80` | `Cached_WinSqmIsOptedIn` |
| `0x10000F484` | `InvokeHelpTopic(link, topic)` (`CoCreateInstance`) |

## 8. Compiler, CRT and thunks

Provided by the toolchain; `tools/check_coverage.py` skips them: `WinMainCRTStartup`, `__mainCRTStartup`, `pre_c_init`, `pre_cpp_init`, `_get_image_app_type`, `RtlpImageNtHeader`, `__security_*`, `__GSHandlerCheck*`,
`__report_gsfailure`, `_matherr` (empty, and folded into frost window vtables), `atexit`, `_onexit`, `__CxxSetUnhandledExceptionFilter`, `__CxxUnhandledExceptionFilter`, `_ValidateImageBase`, `_FindPESection`,
`_IsNonwritableInCurrentImage`, every `__imp_load_*` and `__tailMerge_*`, `operator new[]`, `operator delete[]`, every `*_0` import stub, the thin dwmredir and dwmcore import thunks, and the
`_dynamic_initializer_for_*` and `_dynamic_atexit_destructor_for_*` groups, which are the static constructors of `CDwmAppHost`'s members.

`__delayLoadHelper2` (`0x100003C0C`) is the exception: it is written in `src/DelayLoad.cpp`, because the current `delayimp.lib` raises an exception where the original calls `DelayLoadFailureHook`. A DLL that is not found (`ERROR_MOD_NOT_FOUND`, `ERROR_BAD_EXE_FORMAT`) leaves -1 in the module slot, so it is never retried. A missing export (`ERROR_PROC_NOT_FOUND`, `ERROR_INVALID_ORDINAL`) leaves the hook's result in the IAT. For any other error the IAT is left alone, and the next call retries.

## 9. Globals

The statics of `CDwmAppHost` and `CGhostMgr` are listed in `globals.txt`. Those that matter across classes:

| Address | Name | Meaning |
|---|---|---|
| `0x10001A300` | `CDwmAppHost::s_SessionPort` | `CSessionPort`, `0x270` bytes. `CRedirectionState` at `+0xB0`, so `dword_`/`qword_` names up to `0x10001A570` are its fields. |
| `0x10001B3A0` | `CDwmAppHost::s_csRun` | `CDwmCS`, the main lock. |
| `0x10001A238` | `CDwmAppHost::s_hMutexWait` | Guards the wait-handle list. |
| `0x10001A164` | `CDwmAppHost::s_protocolType` | Session protocol, initially 0 (console). `0xFFFF` while hibernating. |
| `0x10001B3FC`, `0x10001B3F8` | `s_dwPreferences`, `s_dwPolicies` | Tables at `0x100014A40` and `0x100014B60` (`../udwm/docs/CDesktopManager.md`). |
| `0x10001B498` | `CDwmAppHost::s_SessionInit` | `dwm.md` §7. |
| `0x10001B4B0` | `CDwmAppHost::s_ServicePort` | `CPortClient` on `\UxSmsApiPort`. |
| `0x10001A230` | `CGhostMgr::s_pgm` | The ghost manager. |

## Open questions

None open.
