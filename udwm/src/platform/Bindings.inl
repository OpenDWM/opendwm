// PORT10: uDWM.dll's runtime bindings (Platform.h). An X-macro list, read by Platform.h/.cpp and by
// tools/win10/audit_imports.py, which resolves each line on every build it names that has binaries in shared/dll
// (Windows 7) or shared/dll/win10_<build>. No include guard: it is included once per expansion.
//
//   PLATFORM_BIND_NAME(id, minBuild, maxBuild, dll, "export")
//   PLATFORM_BIND_ORDINAL(id, minBuild, maxBuild, dll, ordinal, "meaning")    meaning = the PDB name the audit requires
//   PLATFORM_BIND_NAME_ALSO / PLATFORM_BIND_ORDINAL_ALSO (same arguments): the binding above it on other builds
//   Builds: 7600-7601 is Windows 7, 19041-19045 one code base; PLATFORM_LATEST has no upper bound (names only).
//
// udwm's static imports resolve with the same meaning on Windows 7, 10240 and 19041 (docs/imports.md lists them); these
// are what only some builds have.

// user32: the input transform of a window the DWM scales (CTopLevelWindow::UpdateInputTransform). Gone on 19041, whose
// kernel needs none (Imports.cpp).
PLATFORM_BIND_NAME(UpdateWindowTransform, 7600, 10240, L"user32.dll", "UpdateWindowTransform")

// user32: sets a window's extended frame hit-test region (tagWND::hrgnNewFrame, CTopLevelWindow::UpdateWindowRegion).
// From build 15063 on we use win32kbase's native MIT hit-test callback instead (platform/MitHitTest.cpp); 19041
// removed hrgnNewFrame so calling SetWindowRgnEx(..., TRUE) there corrupts hrgnClip.
PLATFORM_BIND_NAME(SetWindowRgnEx, 7600, 15062, L"user32.dll", "SetWindowRgnEx")

// win32u (build 15063 and later): implicit composition input sinks for extended Aero frame hit-testing without
// SetWindowRgnEx (platform/MitHitTest.cpp). The Master Input Thread that asks for the hit tests is dwmcore's
// (dwmcore's platform/MitInput.h).
PLATFORM_BIND_NAME(NtCreateImplicitCompositionInputSink, 15063, PLATFORM_LATEST, L"win32u.dll", "NtCreateImplicitCompositionInputSink")
// win32u: a full-screen magnifier's input transform, by which win32k magnifies the points of those hit tests. The
// documented MagGetInputTransform is a wrapper that keeps state for one thread.
PLATFORM_BIND_NAME(NtUserMagControl, 15063, PLATFORM_LATEST, L"win32u.dll", "NtUserMagControl")
PLATFORM_BIND_NAME(NtUserMagGetContextInformation, 15063, PLATFORM_LATEST, L"win32u.dll", "NtUserMagGetContextInformation")

// uxtheme (Windows 8 and later): the theme's transition animations, which 10240's transitions play
// (platform/TransitionTheme.h, docs/CTransitionScheduler.md). Windows 7's themes have none.
PLATFORM_BIND_NAME(GetThemeAnimationProperty, 10240, PLATFORM_LATEST, L"uxtheme.dll", "GetThemeAnimationProperty")
PLATFORM_BIND_NAME(GetThemeAnimationTransform, 10240, PLATFORM_LATEST, L"uxtheme.dll", "GetThemeAnimationTransform")
PLATFORM_BIND_NAME(GetThemeTimingFunction, 10240, PLATFORM_LATEST, L"uxtheme.dll", "GetThemeTimingFunction")

// user32 (1607 and later): metrics for a DPI other than the session's (platform/FrameMetrics.h). 10240 has none exported:
// the session's are scaled there.
PLATFORM_BIND_NAME(GetSystemMetricsForDpi, 14393, PLATFORM_LATEST, L"user32.dll", "GetSystemMetricsForDpi")
PLATFORM_BIND_NAME(SystemParametersInfoForDpi, 14393, PLATFORM_LATEST, L"user32.dll", "SystemParametersInfoForDpi")
PLATFORM_BIND_NAME(AdjustWindowRectExForDpi, 14393, PLATFORM_LATEST, L"user32.dll", "AdjustWindowRectExForDpi")
// user32 (8.1 and later): the DPI of a monitor. 10240's and 19041's udwm import it too; its public form is shcore's
// GetDpiForMonitor.
PLATFORM_BIND_NAME(GetDpiForMonitorInternal, 10240, PLATFORM_LATEST, L"user32.dll", "GetDpiForMonitorInternal")
