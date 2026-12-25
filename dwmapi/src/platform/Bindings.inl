// PORT10: dwmapi.dll's runtime bindings (Platform.h). An X-macro list, read by Platform.h/.cpp and by
// tools/win10/audit_imports.py, which resolves each line on every build it names that has binaries in shared/dll
// (Windows 7) or shared/dll/win10_<build>. No include guard: it is included once per expansion.
//
//   PLATFORM_BIND_NAME(id, minBuild, maxBuild, dll, "export")
//   PLATFORM_BIND_ORDINAL(id, minBuild, maxBuild, dll, ordinal, "meaning")    meaning = the PDB name the audit requires
//   PLATFORM_BIND_NAME_ALSO / PLATFORM_BIND_ORDINAL_ALSO (same arguments): the binding above it on other builds
//   Builds: 7600-7601 is Windows 7, 19041-19045 one code base; PLATFORM_LATEST has no upper bound (names only).
//
// The Windows 7 lines are imports of the original that a later build lacks (docs/win10-plan.md §3). Imports.cpp
// defines the original's symbol: on the builds of the line it calls the line; elsewhere DX redirection of swap chains
// is off. docs/imports.md lists them all.

// user32: the DX redirection (flip-model swap chains) of Windows 7. Gone on 10240.
PLATFORM_BIND_NAME(SfmDxBindSwapChain, 7600, 7601, L"user32.dll", "SfmDxBindSwapChain")
PLATFORM_BIND_NAME(SfmDxReleaseSwapChain, 7600, 7601, L"user32.dll", "SfmDxReleaseSwapChain")
// user32 #1554: the DX redirection's dirty-rectangle hint (DxRedirection.cpp). 19041's #1554 is dummyImmUnlockIMC, and
// 19041 has no such hint at all (docs/win10-19041-plan.md §7 Q7): no hint there (Imports.cpp).
PLATFORM_BIND_ORDINAL(DwmHintDxUpdate, 7600, 10240, L"user32.dll", 1554, "DwmHintDxUpdate")

// dcomp: DirectComposition's registration of a shared thumbnail visual (DwmpCreateSharedThumbnailVisual, D5a). 10240's
// dwmapi imports it by ordinal through ext-ms-onecore-dcomp-l1-1-0, which 10240's API set schema maps to dcomp.dll; the
// export has no name. Windows 7 has no DirectComposition.
PLATFORM_BIND_ORDINAL(DCompositionRegisterThumbnailVisual, 10240, 10240, L"dcomp.dll", 1018, "DCompositionRegisterThumbnailVisual")
PLATFORM_BIND_NAME_ALSO(DCompositionRegisterThumbnailVisual, 19041, 19045, L"win32u.dll", "NtDCompositionRegisterThumbnailVisual")
// dcomp: the same for a virtual desktop's shared visual (DwmpCreateSharedVirtualDesktopVisual, D5b), by ordinal too.
PLATFORM_BIND_ORDINAL(DCompositionRegisterVirtualDesktopVisual, 10240, 10240, L"dcomp.dll", 1027, "DCompositionRegisterVirtualDesktopVisual")
PLATFORM_BIND_NAME_ALSO(DCompositionRegisterVirtualDesktopVisual, 19041, 19045, L"win32u.dll", "NtDCompositionRegisterVirtualDesktopVisual")

// user32: win32k's window transition target (DwmpTransitionWindowWithRects, #141) and desktop thumbnail
// (DwmpUpdateDesktopThumbnail, #142), system call stubs that 10240's dwmapi imports by name. Windows 7 has neither. On
// the builds whose arguments were audited (docs/dwmapi-stubs-plan.md): 10240, and 19041, where win32k takes the same
// seven and five (docs/win10-19041-plan.md §7 Q7).
PLATFORM_BIND_NAME(SetWindowCompositionTransition, 10240, 10240, L"user32.dll", "SetWindowCompositionTransition")
PLATFORM_BIND_NAME_ALSO(SetWindowCompositionTransition, 19041, 19045, L"user32.dll", "SetWindowCompositionTransition")
PLATFORM_BIND_NAME(UpdateDefaultDesktopThumbnail, 10240, 10240, L"user32.dll", "UpdateDefaultDesktopThumbnail")
PLATFORM_BIND_NAME_ALSO(UpdateDefaultDesktopThumbnail, 19041, 19045, L"user32.dll", "UpdateDefaultDesktopThumbnail")

// user32 (8.1 and later): a point of a window in the caller's coordinates -> pixels, whatever the DPI awareness of either.
// LogicalToPhysicalPoint no longer transforms anything there (DwmDefWindowProc).
PLATFORM_BIND_NAME(LogicalToPhysicalPointForPerMonitorDPI, 9600, PLATFORM_LATEST, L"user32.dll", "LogicalToPhysicalPointForPerMonitorDPI")
