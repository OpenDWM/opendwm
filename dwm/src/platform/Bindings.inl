// PORT10: dwm.exe's runtime bindings (Platform.h). An X-macro list, read by Platform.h/.cpp and by
// tools/win10/audit_imports.py, which resolves each line on every build it names that has binaries in shared/dll
// (Windows 7) or shared/dll/win10_<build>. No include guard: it is included once per expansion.
//
//   PLATFORM_BIND_NAME(id, minBuild, maxBuild, dll, "export")
//   PLATFORM_BIND_ORDINAL(id, minBuild, maxBuild, dll, ordinal, "meaning")    meaning = the PDB name the audit requires
//   PLATFORM_BIND_NAME_ALSO / PLATFORM_BIND_ORDINAL_ALSO (same arguments): the binding above it on other builds
//   Builds: 7600-7601 is Windows 7, 19041-19045 one code base; PLATFORM_LATEST has no upper bound (names only).
//
// Each Windows 7 line is an import of the original that 10240 lacks or gives another meaning (docs/win10-plan.md §3);
// Imports.cpp defines the original's symbol and calls the line on Windows 7, and the later builds' lines (or a
// rebuild) elsewhere. docs/imports.md lists them all.

// user32: gone on 10240 (DwmKernelStartup/DwmKernelShutdown take their place, both BOOL(void) with the last error).
PLATFORM_BIND_NAME(DwmStartRedirection, 7600, 7601, L"user32.dll", "DwmStartRedirection")
PLATFORM_BIND_NAME(DwmStopRedirection, 7600, 7601, L"user32.dll", "DwmStopRedirection")
PLATFORM_BIND_NAME(DwmKernelStartup, 10240, PLATFORM_LATEST, L"user32.dll", "DwmKernelStartup")
PLATFORM_BIND_NAME(DwmKernelShutdown, 10240, PLATFORM_LATEST, L"user32.dll", "DwmKernelShutdown")

// user32: one argument on 10240 (the port), two on Windows 7 (the port and an event).
PLATFORM_BIND_NAME(RegisterSessionPort, 7600, 7601, L"user32.dll", "RegisterSessionPort")
PLATFORM_BIND_NAME(RegisterSessionPort10240, 10240, PLATFORM_LATEST, L"user32.dll", "RegisterSessionPort")

// user32: gone on 10240, whose DWM admits a client with CheckProcessSession(pid) instead (Imports.cpp); the pid comes
// from the connection request, else from the thread.
PLATFORM_BIND_NAME(CheckDesktopByThreadId, 7600, 7601, L"user32.dll", "CheckDesktopByThreadId")
PLATFORM_BIND_NAME(CheckProcessSession, 10240, PLATFORM_LATEST, L"user32.dll", "CheckProcessSession")
PLATFORM_BIND_NAME(OpenThread, 10240, PLATFORM_LATEST, L"kernel32.dll", "OpenThread")
PLATFORM_BIND_NAME(GetProcessIdOfThread, 10240, PLATFORM_LATEST, L"kernel32.dll", "GetProcessIdOfThread")

// shlwapi #559 forwards to SHUNIMPL on 10240. Delay-loaded in the original.
PLATFORM_BIND_ORDINAL(SHGetSignatureInfo, 7600, 7601, L"shlwapi.dll", 559, "SHGetSignatureInfo")

// dwmapi #118/#119 are DwmDetachMilContent/DwmEnableBlurBehindWindow on 10240. Delay-loaded in the original.
PLATFORM_BIND_ORDINAL(DwmpGetAssessment, 7600, 7601, L"dwmapi.dll", 118, "DwmpGetAssessment")
PLATFORM_BIND_ORDINAL(DwmpGetAssessmentUsage, 7600, 7601, L"dwmapi.dll", 119, "DwmpGetAssessmentUsage")

// PORT10: Phase 3. The port receive and reply calls, shimmed for the translator and hosted mode (Imports.cpp): the
// shims take the imports' names, so the calls they wrap are bound here.
PLATFORM_BIND_NAME(NtReplyWaitReceivePort, 7600, PLATFORM_LATEST, L"ntdll.dll", "NtReplyWaitReceivePort")
PLATFORM_BIND_NAME(NtReplyPort, 7600, PLATFORM_LATEST, L"ntdll.dll", "NtReplyPort")
// The receive on later builds (Imports.cpp): with the message's ALPC view and port context, as a serviced 19041
// dwmredir receives (platform/MessageView.h).
PLATFORM_BIND_NAME(NtAlpcSendWaitReceivePort, 10240, PLATFORM_LATEST, L"ntdll.dll", "NtAlpcSendWaitReceivePort")

// PORT10: Phase 4, takeover (Takeover.cpp): the session port's security descriptor, from 10240 dwmredir's SDDL string.
PLATFORM_BIND_NAME(ConvertStringSecurityDescriptorToSecurityDescriptorW, 10240, PLATFORM_LATEST, L"advapi32.dll",
                   "ConvertStringSecurityDescriptorToSecurityDescriptorW")

// PORT10: desktops (Imports.cpp, AnnounceShownDesktop). user32 GetDesktopID(kind, &id): the id of the input desktop
// (kind 1), for the DWM only (10240 win32kfull 0x1C00E9F70 NtUserGetDesktopID). Read on the builds whose arguments were
// audited: 10240 and 19041 (the same two arguments, docs/win10-19041-plan.md §7 Q7).
PLATFORM_BIND_NAME(GetDesktopID, 10240, 10240, L"user32.dll", "GetDesktopID")
PLATFORM_BIND_NAME_ALSO(GetDesktopID, 19041, 19045, L"user32.dll", "GetDesktopID")

// PORT10: 19041+ resize synchronization (Imports.cpp): win32kfull GreWindowResizeStarted (0x1C026CB90) creates a DComp
// SynchronizationObject and sends its DWM handle at +188 of UpdateSprite (0x40000006); without committing it,
// win32kbase CBatch::ShouldDefer (0x1C00705F0) defers that channel's batches (DeferReason 6) forever, and
// GreIsWindowResizeInProgress (0x1C026C2BC) stays set until NtUserConfirmResizeCommit clears DWMSPRITE+124.
PLATFORM_BIND_NAME(NtDCompositionCommitSynchronizationObject, 19041, 19045, L"win32u.dll",
                   "NtDCompositionCommitSynchronizationObject")
PLATFORM_BIND_NAME(NtUserConfirmResizeCommit, 19041, 19045, L"win32u.dll", "NtUserConfirmResizeCommit")

// PORT10: 19041+ display broker (DisplayBroker.cpp): the session's DWM hosts DispBrokerDesktop.SessionBrokerInstance,
// a WinRT class 19041's uDWM activates on an MTA thread (docs/rdp-plan.md §8.5 I5). Bound where it is hosted.
PLATFORM_BIND_NAME(CoInitializeEx, 19041, 19045, L"combase.dll", "CoInitializeEx")
PLATFORM_BIND_NAME(CoUninitialize, 19041, 19045, L"combase.dll", "CoUninitialize")
PLATFORM_BIND_NAME(WindowsCreateStringReference, 19041, 19045, L"combase.dll", "WindowsCreateStringReference")
PLATFORM_BIND_NAME(RoActivateInstance, 19041, 19045, L"combase.dll", "RoActivateInstance")
