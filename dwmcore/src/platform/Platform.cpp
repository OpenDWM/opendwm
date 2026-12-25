// PORT10: the platform layer's OS build and runtime bindings (Platform.h, docs/win10-plan.md Phase 2).
//
// Copy of the same file in all six modules (the projects share no source); keep them identical.

#include "platform/Platform.h"

#include <string.h>

// ntdll; the SDK's user-mode headers do not declare it.
extern "C" __declspec(dllimport) LONG NTAPI RtlGetVersion(RTL_OSVERSIONINFOW *pVersionInformation);

namespace
{
struct Entry
{
    Platform::BindingId id;
    DWORD minBuild;
    DWORD maxBuild;
    LPCWSTR pszDll;
    LPCSTR pszName;     // the export, or for an ordinal, its meaning (the name the audit checks)
    WORD wOrdinal;      // 0: by name
};

// One entry per line of Bindings.inl (a binding's first line and its _ALSO lines alike), and an empty one at the end,
// so that a module without bindings has a table too.
const Entry c_rgEntries[] = {
#define PLATFORM_BIND_NAME(id, minBuild, maxBuild, dll, name) {Platform::Bind_##id, minBuild, maxBuild, dll, name, 0},
#define PLATFORM_BIND_ORDINAL(id, minBuild, maxBuild, dll, ordinal, meaning)                                           \
    {Platform::Bind_##id, minBuild, maxBuild, dll, meaning, ordinal},
#define PLATFORM_BIND_NAME_ALSO PLATFORM_BIND_NAME
#define PLATFORM_BIND_ORDINAL_ALSO PLATFORM_BIND_ORDINAL
#include "Bindings.inl"
#undef PLATFORM_BIND_NAME
#undef PLATFORM_BIND_ORDINAL
#undef PLATFORM_BIND_NAME_ALSO
#undef PLATFORM_BIND_ORDINAL_ALSO
    {Platform::Bind_Count},
};
const int c_cEntries = ARRAYSIZE(c_rgEntries) - 1;

void *volatile s_rgSlots[Platform::Bind_Count + 1];
volatile LONG s_rgResolved[Platform::Bind_Count + 1];
volatile LONG s_buildReal;      // 0 until read
DWORD s_buildForTests;          // 0: none

bool InRange(const Entry &entry, DWORD build)
{
    return build >= entry.minBuild && build <= entry.maxBuild;
}

// The line of a binding for the running build, or nullptr.
const Entry *LineForBuild(Platform::BindingId id)
{
    DWORD build = Platform::GetOsBuild();
    for (int i = 0; i < c_cEntries; ++i)
    {
        if (c_rgEntries[i].id == id && InRange(c_rgEntries[i], build))
            return &c_rgEntries[i];
    }
    return nullptr;
}

// An ordinal binds only where its meaning was audited. The real build must be in its line's range too: a test that
// pretends to run on 10240 on a later build must not bind that build's ordinal, which may be another function.
bool IsForRealBuild(const Entry &entry)
{
    return !entry.wOrdinal || InRange(entry, Platform::GetRealOsBuild());
}
}

DWORD Platform::GetRealOsBuild()
{
    LONG build = s_buildReal;
    if (build == 0)
    {
        RTL_OSVERSIONINFOW vi;
        ZeroMemory(&vi, sizeof(vi));
        vi.dwOSVersionInfoSize = sizeof(vi);
        RtlGetVersion(&vi);
        InterlockedCompareExchange(&s_buildReal, (LONG)vi.dwBuildNumber, 0);
        build = s_buildReal;
    }
    return (DWORD)build;
}

DWORD Platform::GetOsBuild()
{
    return s_buildForTests ? s_buildForTests : GetRealOsBuild();
}

FARPROC Platform::Resolve(BindingId id)
{
    if (s_rgResolved[id])
        return reinterpret_cast<FARPROC>(s_rgSlots[id]);

    const Entry *pEntry = LineForBuild(id);
    FARPROC pfn = nullptr;
    if (pEntry && IsForRealBuild(*pEntry))
    {
        DWORD dwError = GetLastError();
        HMODULE hModule = GetModuleHandleW(pEntry->pszDll);
        if (!hModule)
            hModule = LoadLibraryExW(pEntry->pszDll, nullptr, 0);     // stays loaded, like a delay-loaded DLL
        if (hModule)
            pfn = GetProcAddress(hModule, pEntry->wOrdinal ? MAKEINTRESOURCEA(pEntry->wOrdinal) : pEntry->pszName);
        SetLastError(dwError);
    }
    // Two threads may resolve at once; both find the same function.
    InterlockedExchangePointer(const_cast<void **>(&s_rgSlots[id]), reinterpret_cast<void *>(pfn));
    InterlockedExchange(&s_rgResolved[id], 1);
    return pfn;
}

bool Platform::IsBindingForBuild(BindingId id)
{
    return LineForBuild(id) != nullptr;
}

const char *Platform::GetBindingName(BindingId id)
{
    if (const Entry *pEntry = LineForBuild(id))
        return pEntry->pszName;
    for (int i = 0; i < c_cEntries; ++i)
    {
        if (c_rgEntries[i].id == id)
            return c_rgEntries[i].pszName;
    }
    return "";
}

void Platform::SetMissingError()
{
    SetLastError(ERROR_PROC_NOT_FOUND);
}

void Platform::SetOsBuildForTests(DWORD build)
{
    s_buildForTests = build;
    for (int i = 0; i < Bind_Count; ++i)
    {
        s_rgResolved[i] = 0;
        s_rgSlots[i] = nullptr;
    }
}

void **Platform::SlotForTests(const char *pszName)
{
    for (int i = 0; i < c_cEntries; ++i)
    {
        const Entry &entry = c_rgEntries[i];
        if (InRange(entry, GetOsBuild()) && strcmp(entry.pszName, pszName) == 0)
        {
            Resolve(entry.id);
            return const_cast<void **>(&s_rgSlots[entry.id]);
        }
    }
    return nullptr;
}
