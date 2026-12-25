// PORT10: dwmredir.dll's runtime bindings (Platform.h). An X-macro list, read by Platform.h/.cpp and by
// tools/win10/audit_imports.py, which resolves each line on every build it names that has binaries in shared/dll
// (Windows 7) or shared/dll/win10_<build>. No include guard: it is included once per expansion.
//
//   PLATFORM_BIND_NAME(id, minBuild, maxBuild, dll, "export")
//   PLATFORM_BIND_ORDINAL(id, minBuild, maxBuild, dll, ordinal, "meaning")    meaning = the PDB name the audit requires
//   PLATFORM_BIND_NAME_ALSO / PLATFORM_BIND_ORDINAL_ALSO (same arguments): the binding above it on other builds
//   Builds: 7600-7601 is Windows 7, 19041-19045 one code base; PLATFORM_LATEST has no upper bound (names only).
//
// The static imports resolve on Windows 7 and 10240; these lines are the calls whose prototype changed (Os.h).
// docs/imports.md lists them all.

// PORT10: Phase 4. gdi32 #1007 DwmHLSurfGetDirtyRgn takes nine arguments on 10240 and five on Windows 7, where it is
// the original's static import. The nine-argument form is called on the builds whose #1007 was audited only: 10240,
// and 19041-19045, where gdi32 forwards it to gdi32full with the same nine (docs/win10-19041-plan.md §7 Q7).
PLATFORM_BIND_ORDINAL(DwmHLSurfGetDirtyRgnWin10, 10240, 10240, L"gdi32.dll", 1007, "DwmHLSurfGetDirtyRgn")
PLATFORM_BIND_ORDINAL_ALSO(DwmHLSurfGetDirtyRgnWin10, 19041, 19045, L"gdi32.dll", 1007, "DwmHLSurfGetDirtyRgn")

// PORT10: docs/dpi-plan.md §2.4: a window's rectangles in its own DPI (Os.h, ReadOwnRects). 1607 and later.
PLATFORM_BIND_NAME(SetThreadDpiAwarenessContext, 14393, PLATFORM_LATEST, L"user32.dll", "SetThreadDpiAwarenessContext")
PLATFORM_BIND_NAME(GetWindowDpiAwarenessContext, 14393, PLATFORM_LATEST, L"user32.dll", "GetWindowDpiAwarenessContext")
PLATFORM_BIND_NAME(GetDpiForWindow, 14393, PLATFORM_LATEST, L"user32.dll", "GetDpiForWindow")
