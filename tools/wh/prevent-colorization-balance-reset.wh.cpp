// ==WindhawkMod==
// @id              prevent-colorization-balance-reset
// @name            Prevent ColorizationColorBalance Reset
// @description     Stops uxtheme!SetDwmColorizationColor from resetting DWM colorization balances (ColorizationColorBalance=89, AfterglowBalance=10, BlurBalance=1, GlassAttribute=1) across all processes
// @version         1.1
// @author          dulappy
// @include         *
// @exclude         dwm.exe
// @compilerOptions -ladvapi32
// ==/WindhawkMod==
// ==WindhawkModReadme==
/*
On later versions of Windows 10, `uxtheme!SetDwmColorizationColor` calls
`dwmapi!DwmpSetColorizationParameters` (ordinal 131) with hardcoded parameters:
- `ColorizationColor` alpha = `0xC4`
- `ColorizationAfterglow` = `ColorizationColor`
- `ColorizationColorBalance` = `89` (`0x59`)
- `ColorizationAfterglowBalance` = `10` (`0x0A`)
- `ColorizationBlurBalance` = `1`
- `ColorizationGlassAttribute` = `1`
- `bUnknown` = `0` (persist to `HKCU\Software\Microsoft\Windows\DWM`)
This happens both from getters (`GetImmersiveUserColorSetPreference` /
`GetUserColorPreference` in any XAML/UWP process reacting to
`WM_SETTINGCHANGE("ImmersiveColorSet")`) and from setters
(`SetUserColorPreference`, `SetImmersiveColorPreferenceInSharedMemory`, etc.).
### How this mod works
- Uses `@include *` with lazy hooking (`ntdll!LdrLoadDll`) so non-GUI processes
  never have `uxtheme.dll` or `dwmapi.dll` force-loaded.
- Always blocks `DwmpSetColorizationParameters` when called from inside
  `uxtheme!GetImmersiveUserColorSetPreference` or `GetUserColorPreference`.
- For any other call matching `uxtheme!SetDwmColorizationColor`'s exact
  hardcoded signature above:
  - **Preserve custom balances** (default): drops the call if the RGB color did
    not change; if the RGB *did* change (e.g. picking a new accent color in
    Settings), keeps your existing `ColorizationColorBalance`,
    `ColorizationAfterglowBalance`, `ColorizationBlurBalance`,
    `ColorizationGlassAttribute`, and alpha from
    `HKCU\Software\Microsoft\Windows\DWM` while applying the new RGB.
  - **Block completely**: drops every matching call unconditionally.
*/
// ==/WindhawkModReadme==
// ==WindhawkModSettings==
/*
- mode: preserveBalances
  $name: Behavior on uxtheme reset
  $description: >-
    How to handle DwmpSetColorizationParameters calls matching
    uxtheme!SetDwmColorizationColor's hardcoded parameters
    (alpha 0xC4, ColorBalance=89, AfterglowBalance=10, BlurBalance=1,
    GlassAttribute=1).
  $options:
  - preserveBalances: Preserve custom balances (allow RGB color changes)
  - block: Block completely
*/
// ==/WindhawkModSettings==
#include <windows.h>
#include <winternl.h>
#include <atomic>
#include <mutex>
namespace {
// Layout of DWM_COLORIZATION_PARAMS on Windows 10 (19041+, 32 bytes).
struct DWM_COLORIZATION_PARAMS {
    DWORD clrColor;                  // [0] ColorizationColor
    DWORD clrAfterGlow;              // [1] ColorizationAfterglow
    DWORD nIntensity;                // [2] ColorizationColorBalance
    DWORD clrAfterGlowBalance;       // [3] ColorizationAfterglowBalance
    DWORD clrBlurBalance;            // [4] ColorizationBlurBalance
    DWORD fEnableWindowColorization; // [5] EnableWindowColorization
    DWORD dwGlassAttribute;          // [6] ColorizationGlassAttribute
    DWORD dwSystemUsesLightTheme;    // [7] SystemUsesLightTheme
};
constexpr wchar_t kDwmRegKey[] = L"Software\\Microsoft\\Windows\\DWM";
std::atomic<bool> g_blockCompletely{false};
std::atomic<bool> g_hookedUxTheme{false};
std::atomic<bool> g_hookedDwmApi{false};
std::mutex g_hookMutex;
HMODULE g_hOwnedDwmApi = nullptr;
thread_local int g_inGetColorPreference = 0;
thread_local bool g_inHookInstall = false;
struct ScopedCounter {
    int& counter;
    explicit ScopedCounter(int& c) : counter(c) { ++counter; }
    ~ScopedCounter() { --counter; }
};
bool QueryRegDword(HKEY hKey, const wchar_t* valueName, DWORD* outValue) {
    DWORD type = 0;
    DWORD data = 0;
    DWORD cb = sizeof(data);
    if (RegQueryValueExW(hKey, valueName, nullptr, &type,
                         reinterpret_cast<BYTE*>(&data), &cb) == ERROR_SUCCESS &&
        type == REG_DWORD && cb == sizeof(data)) {
        *outValue = data;
        return true;
    }
    return false;
}
bool IsUxthemeHardcodedReset(const DWM_COLORIZATION_PARAMS* p, BOOL bUnknown) {
    if (!p || bUnknown != 0) {
        return false;
    }
    return (p->clrColor >> 24) == 0xC4 &&
           p->clrAfterGlow == p->clrColor &&
           p->nIntensity == 89 &&
           p->clrAfterGlowBalance == 10 &&
           p->clrBlurBalance == 1 &&
           p->dwGlassAttribute == 1;
}
using GetImmersiveUserColorSetPreference_t =
    DWORD(WINAPI*)(BOOL bForceCheckRegistry, BOOL bSkipCheckOnFail);
GetImmersiveUserColorSetPreference_t GetImmersiveUserColorSetPreference_Original;
DWORD WINAPI GetImmersiveUserColorSetPreference_Hook(
    BOOL bForceCheckRegistry,
    BOOL bSkipCheckOnFail) {
    ScopedCounter guard(g_inGetColorPreference);
    return GetImmersiveUserColorSetPreference_Original(
        bForceCheckRegistry, bSkipCheckOnFail);
}
using GetUserColorPreference_t =
    HRESULT(WINAPI*)(void* pcpPreference, BOOL fForceReload);
GetUserColorPreference_t GetUserColorPreference_Original;
HRESULT WINAPI GetUserColorPreference_Hook(void* pcpPreference,
                                           BOOL fForceReload) {
    ScopedCounter guard(g_inGetColorPreference);
    return GetUserColorPreference_Original(pcpPreference, fForceReload);
}
using DwmpSetColorizationParameters_t =
    HRESULT(WINAPI*)(const DWM_COLORIZATION_PARAMS* pParams, BOOL bUnknown);
DwmpSetColorizationParameters_t DwmpSetColorizationParameters_Original;
HRESULT WINAPI DwmpSetColorizationParameters_Hook(
    const DWM_COLORIZATION_PARAMS* pParams,
    BOOL bUnknown) {
    if (g_inGetColorPreference > 0) {
        Wh_Log(L"Blocked DwmpSetColorizationParameters from uxtheme getter");
        return S_OK;
    }
    if (IsUxthemeHardcodedReset(pParams, bUnknown)) {
        if (g_blockCompletely.load(std::memory_order_relaxed)) {
            Wh_Log(L"Blocked hardcoded uxtheme reset (color=0x%08lX)",
                   pParams->clrColor);
            return S_OK;
        }
        HKEY hKey = nullptr;
        if (RegOpenKeyExW(HKEY_CURRENT_USER, kDwmRegKey, 0, KEY_QUERY_VALUE,
                          &hKey) == ERROR_SUCCESS) {
            DWORD curColor = 0;
            DWORD curColorBalance = 0;
            bool hasColor = QueryRegDword(hKey, L"ColorizationColor", &curColor);
            bool hasBalance =
                QueryRegDword(hKey, L"ColorizationColorBalance", &curColorBalance);
            if (hasColor && hasBalance) {
                if ((curColor & 0x00FFFFFF) == (pParams->clrColor & 0x00FFFFFF)) {
                    RegCloseKey(hKey);
                    Wh_Log(L"Blocked redundant uxtheme reset (RGB unchanged 0x%06lX)",
                           curColor & 0x00FFFFFF);
                    return S_OK;
                }
                DWM_COLORIZATION_PARAMS patched = *pParams;
                DWORD curAfterglow = curColor;
                QueryRegDword(hKey, L"ColorizationAfterglow", &curAfterglow);
                patched.clrColor =
                    (curColor & 0xFF000000) | (pParams->clrColor & 0x00FFFFFF);
                patched.clrAfterGlow =
                    (curAfterglow & 0xFF000000) | (pParams->clrAfterGlow & 0x00FFFFFF);
                patched.nIntensity = curColorBalance;
                QueryRegDword(hKey, L"ColorizationAfterglowBalance",
                              &patched.clrAfterGlowBalance);
                QueryRegDword(hKey, L"ColorizationBlurBalance",
                              &patched.clrBlurBalance);
                QueryRegDword(hKey, L"ColorizationGlassAttribute",
                              &patched.dwGlassAttribute);
                RegCloseKey(hKey);
                Wh_Log(L"Preserved balances on RGB change: 0x%06lX -> 0x%06lX "
                       L"(balance=%lu, afterglow=%lu, blur=%lu, glass=%lu)",
                       curColor & 0x00FFFFFF,
                       pParams->clrColor & 0x00FFFFFF,
                       patched.nIntensity,
                       patched.clrAfterGlowBalance,
                       patched.clrBlurBalance,
                       patched.dwGlassAttribute);
                return DwmpSetColorizationParameters_Original(&patched, bUnknown);
            }
            RegCloseKey(hKey);
        }
    }
    return DwmpSetColorizationParameters_Original(pParams, bUnknown);
}
bool TryHookUxTheme(HMODULE hUxTheme) {
    if (!hUxTheme || g_hookedUxTheme.load(std::memory_order_acquire)) {
        return false;
    }
    bool anyHooked = false;
    if (auto pfn = GetProcAddress(hUxTheme, "GetImmersiveUserColorSetPreference")) {
        if (Wh_SetFunctionHook(
                reinterpret_cast<void*>(pfn),
                reinterpret_cast<void*>(GetImmersiveUserColorSetPreference_Hook),
                reinterpret_cast<void**>(&GetImmersiveUserColorSetPreference_Original))) {
            anyHooked = true;
        }
    }
    if (auto pfn = GetProcAddress(hUxTheme, "GetUserColorPreference")) {
        if (Wh_SetFunctionHook(
                reinterpret_cast<void*>(pfn),
                reinterpret_cast<void*>(GetUserColorPreference_Hook),
                reinterpret_cast<void**>(&GetUserColorPreference_Original))) {
            anyHooked = true;
        }
    }
    g_hookedUxTheme.store(true, std::memory_order_release);
    return anyHooked;
}
bool TryHookDwmApi(HMODULE hDwmApi) {
    if (!hDwmApi || g_hookedDwmApi.load(std::memory_order_acquire)) {
        return false;
    }
    bool hooked = false;
    if (auto pfn = GetProcAddress(hDwmApi, MAKEINTRESOURCEA(131))) {
        if (Wh_SetFunctionHook(
                reinterpret_cast<void*>(pfn),
                reinterpret_cast<void*>(DwmpSetColorizationParameters_Hook),
                reinterpret_cast<void**>(&DwmpSetColorizationParameters_Original))) {
            hooked = true;
        }
    }
    g_hookedDwmApi.store(true, std::memory_order_release);
    return hooked;
}
using LdrLoadDll_t = NTSTATUS(NTAPI*)(PCWSTR DllPath,
                                      PULONG DllCharacteristics,
                                      PUNICODE_STRING DllName,
                                      PVOID* DllHandle);
LdrLoadDll_t LdrLoadDll_Original;
NTSTATUS NTAPI LdrLoadDll_Hook(PCWSTR DllPath,
                               PULONG DllCharacteristics,
                               PUNICODE_STRING DllName,
                               PVOID* DllHandle) {
    NTSTATUS status =
        LdrLoadDll_Original(DllPath, DllCharacteristics, DllName, DllHandle);
    if (NT_SUCCESS(status) && !g_inHookInstall &&
        (!g_hookedUxTheme.load(std::memory_order_relaxed) ||
         !g_hookedDwmApi.load(std::memory_order_relaxed))) {
        g_inHookInstall = true;
        bool needApply = false;
        {
            std::lock_guard<std::mutex> lock(g_hookMutex);
            if (!g_hookedUxTheme.load(std::memory_order_relaxed)) {
                if (HMODULE h = GetModuleHandleW(L"uxtheme.dll")) {
                    needApply |= TryHookUxTheme(h);
                }
            }
            if (!g_hookedDwmApi.load(std::memory_order_relaxed)) {
                if (HMODULE h = GetModuleHandleW(L"dwmapi.dll")) {
                    needApply |= TryHookDwmApi(h);
                }
            }
        }
        if (needApply) {
            Wh_ApplyHookOperations();
        }
        g_inHookInstall = false;
    }
    return status;
}
void LoadSettings() {
    PCWSTR mode = Wh_GetStringSetting(L"mode");
    g_blockCompletely.store(wcscmp(mode, L"block") == 0,
                            std::memory_order_relaxed);
    Wh_FreeStringSetting(mode);
}
}  // namespace
BOOL Wh_ModInit() {
    LoadSettings();
    HMODULE hUxTheme = GetModuleHandleW(L"uxtheme.dll");
    HMODULE hDwmApi = GetModuleHandleW(L"dwmapi.dll");
    if (hUxTheme) {
        TryHookUxTheme(hUxTheme);
        // uxtheme delay-loads dwmapi.dll; ensure dwmapi is already mapped in
        // GUI processes so ordinal 131 is hooked before the first call.
        if (!hDwmApi) {
            g_hOwnedDwmApi = LoadLibraryExW(L"dwmapi.dll", nullptr,
                                            LOAD_LIBRARY_SEARCH_SYSTEM32);
            hDwmApi = g_hOwnedDwmApi;
        }
    }
    if (hDwmApi) {
        TryHookDwmApi(hDwmApi);
    }
    // Hook LdrLoadDll only if uxtheme or dwmapi isn't loaded yet, so processes
    // that load them later (including via delay-load) are still caught.
    if (!g_hookedUxTheme.load(std::memory_order_relaxed) ||
        !g_hookedDwmApi.load(std::memory_order_relaxed)) {
        if (HMODULE hNtdll = GetModuleHandleW(L"ntdll.dll")) {
            if (auto pfnLdrLoadDll = GetProcAddress(hNtdll, "LdrLoadDll")) {
                Wh_SetFunctionHook(
                    reinterpret_cast<void*>(pfnLdrLoadDll),
                    reinterpret_cast<void*>(LdrLoadDll_Hook),
                    reinterpret_cast<void**>(&LdrLoadDll_Original));
            }
        }
    }
    return TRUE;
}
void Wh_ModSettingsChanged() {
    LoadSettings();
}
void Wh_ModUninit() {
    if (g_hOwnedDwmApi) {
        FreeLibrary(g_hOwnedDwmApi);
        g_hOwnedDwmApi = nullptr;
    }
}