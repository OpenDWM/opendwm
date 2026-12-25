// rdsdwmdr.dll's runtime bindings (Platform.h). An X-macro list, read by Platform.h/.cpp and by
// tools/win10/audit_imports.py, which resolves each line on every build it names that has binaries in shared/dll
// (Windows 7) or shared/dll/win10_<build>. No include guard: it is included once per expansion.
//
//   PLATFORM_BIND_NAME(id, minBuild, maxBuild, dll, "export")
//   PLATFORM_BIND_ORDINAL(id, minBuild, maxBuild, dll, ordinal, "meaning")    meaning = the PDB name the audit requires
//   PLATFORM_BIND_NAME_ALSO / PLATFORM_BIND_ORDINAL_ALSO (same arguments): the binding above it on other builds
//   Builds: 7600-7601 is Windows 7, 19041-19045 one code base; PLATFORM_LATEST has no upper bound (names only).
//
// 10240's rdsdwmdr imports both by ordinal; neither has a name on 10240, and Windows 7's gdi32 has other functions at
// these ordinals (#1014 is AddFontMemResourceEx). 19041's gdi32 exports both by name (at the same ordinals). Remote.cpp
// calls them only on the builds it has the escapes for (HasFrameEscapes: 10240 and 19041-19045, docs/rdp-plan.md
// step 7). docs/imports.md lists them.

// gdi32: a DC of the remote display device for the DWM (flag 1 reaches win32k's NtGdiOpenDCW; docs/rdsdwmdr.md §3).
PLATFORM_BIND_ORDINAL(CreateDCExW, 10240, 10240, L"gdi32.dll", 2000, "CreateDCExW")
PLATFORM_BIND_NAME_ALSO(CreateDCExW, 19041, 19045, L"gdi32.dll", "CreateDCExW")
// gdi32: tells win32k, and through it dxgkrnl, that the DWM's remote output exists (docs/rdsdwmdr.md §3).
PLATFORM_BIND_ORDINAL(DwmCreatedBitmapRemotingOutput, 10240, 10240, L"gdi32.dll", 1014, "DwmCreatedBitmapRemotingOutput")
PLATFORM_BIND_NAME_ALSO(DwmCreatedBitmapRemotingOutput, 19041, 19045, L"gdi32.dll", "DwmCreatedBitmapRemotingOutput")
