#pragma once

// PORT10: the platform layer's OS build and runtime bindings (docs/win10-plan.md, Phase 2; docs/imports.md).
//
// One binary runs on Windows 7, on Windows 10 build 10240 and on builds 19041-19045. What only some builds export, or
// export with another meaning, is not a static import: it is a binding of Bindings.inl, bound lazily with
// GetProcAddress on first use (so a delay-loaded import of the original still loads its DLL only when called), and
// reached through the module's import shim (Imports.cpp) or platform calls, so that no class changes.
//
// Every per-OS choice is keyed by the build number from RtlGetVersion (GetVersionEx lies without a manifest). Each line
// of a binding names the builds it is bound on, as an inclusive range; so does dwm's message translator (Translate.h).
// Supporting another build is data: a binding line for its range, a translation table. tools/win10/audit_imports.py
// checks every line on every build it has binaries for.
//
// Copy of the same file in all six modules (the projects share no source); keep them identical.

#include <windows.h>

// A binding's maxBuild for "this build and every later one". Names only: an ordinal can mean another function on a
// later build (docs/win10-plan.md §3), so an ordinal's range ends at the last build whose meaning was audited.
#define PLATFORM_LATEST 0xFFFFFFFFu

namespace Platform
{
// The builds the stack was audited on.
const DWORD c_buildWin7Rtm = 7600;
const DWORD c_buildWin7Sp1 = 7601;
// Build 8102 (Windows 8 Developer Preview) introduced DXGI Desktop Duplication.
const DWORD c_build8102 = 8102;
const DWORD c_build10240 = 10240;
// Build 15063 (1703, Creators Update) introduced the win32kbase MIT hit-test callbacks (NtMIT*).
const DWORD c_build15063 = 15063;
// Builds 19041-19045 (2004 to 22H2) share one code base: the later ones are enablement packages of 19041. One range.
const DWORD c_build19041 = 19041;
const DWORD c_build19045 = 19045;

// The binding ids, one per binding of Bindings.inl. A binding's first line names it:
//   PLATFORM_BIND_NAME(id, minBuild, maxBuild, dll, "export")
//   PLATFORM_BIND_ORDINAL(id, minBuild, maxBuild, dll, ordinal, "meaning")    meaning = the PDB name the audit requires
// and each further line binds the same function on other builds, where it has another DLL, export or ordinal (19041's
// win32u exports by name the system calls 10240's dcomp.dll exports by ordinal), so its callers do not change:
//   PLATFORM_BIND_NAME_ALSO(id, minBuild, maxBuild, dll, "export")
//   PLATFORM_BIND_ORDINAL_ALSO(id, minBuild, maxBuild, dll, ordinal, "meaning")
// The ranges of one binding do not overlap (the audit checks).
enum BindingId
{
#define PLATFORM_BIND_NAME(id, minBuild, maxBuild, dll, name) Bind_##id,
#define PLATFORM_BIND_ORDINAL(id, minBuild, maxBuild, dll, ordinal, meaning) Bind_##id,
#define PLATFORM_BIND_NAME_ALSO(id, minBuild, maxBuild, dll, name)
#define PLATFORM_BIND_ORDINAL_ALSO(id, minBuild, maxBuild, dll, ordinal, meaning)
#include "Bindings.inl"
#undef PLATFORM_BIND_NAME
#undef PLATFORM_BIND_ORDINAL
#undef PLATFORM_BIND_NAME_ALSO
#undef PLATFORM_BIND_ORDINAL_ALSO
    Bind_Count
};

// The build the process runs on, read once. A test may pretend to run on another (SetOsBuildForTests); this and
// IsWin7 then answer for that one, which picks the shims' paths and the bindings' ranges.
DWORD GetOsBuild();
inline bool IsWin7()
{
    DWORD build = GetOsBuild();
    return build == c_buildWin7Rtm || build == c_buildWin7Sp1;
}

// The build of this machine, whatever a test pretends: for what is read from this machine's own DLLs by ordinal (the
// bindings' ordinals, the theme loader's).
DWORD GetRealOsBuild();

// The function a binding stands for, from its line for the running build, or nullptr when it has none or the line's DLL
// or export is missing. Resolved once; the result stays.
FARPROC Resolve(BindingId id);

// Whether a binding has a line for the running build, and its name there (for an ordinal, its meaning; else its first
// line's). For reports.
bool IsBindingForBuild(BindingId id);
const char *GetBindingName(BindingId id);

// What a shim does when a binding of the running build did not resolve: the same as the original's failed delay load of
// an import, an ERROR_PROC_NOT_FOUND failure (DelayLoadFailureHook's error).
void SetMissingError();

// Tests. SetOsBuildForTests makes GetOsBuild answer build and forgets every resolved binding. SlotForTests returns the
// slot of the binding whose line for the running build has the name (or, for an ordinal, meaning) pszName, resolving it
// first, so that a test can replace the function, as it patches an import slot; nullptr when there is none.
void SetOsBuildForTests(DWORD build);
void **SlotForTests(const char *pszName);
}

// PORT10: what a shim calls when a binding resolved. pfnType is the function pointer type.
#define PLATFORM_CALL(id, pfnType) reinterpret_cast<pfnType>(::Platform::Resolve(::Platform::Bind_##id))
