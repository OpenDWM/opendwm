// PORT10: platform/Colorization10240.h.

#include "platform/Colorization10240.h"

#include "ApiCommon.h"
#include "Registry.h"
#include "platform/Platform.h"

namespace
{
const DWORD c_dwRequired = 0xFFFFFFFF;

// In the order both functions use. dwDefault: 19041's, for a missing value and for a balance over 100; c_dwRequired: the
// read fails without the value.
const struct
{
    const WCHAR *pszName;
    UINT iParam;
    DWORD dwDefault;
} c_rgValues[] = {
    {L"ColorizationColor", 0, c_dwRequired},
    {L"ColorizationColorBalance", 2, 27},
    {L"ColorizationAfterglow", 1, c_dwRequired},
    {L"ColorizationAfterglowBalance", 3, 0},
    {L"ColorizationBlurBalance", 4, 73},
    {L"EnableWindowColorization", 5, 1},
    {L"ColorizationGlassAttribute", 6, c_dwRequired},
};
}

// 19041 dwmapi 0x1800042A0 DwmpGetColorizationParameters: the caller's registry alone. 10240 asks its DWM first, which has
// the same values, or its defaults when the user has none, so the call does not fail there.
HRESULT Platform::ReadCallerColorization(DWORD *pParams)
{
    HKEY hKey = nullptr;
    HRESULT hr = HResultFromWin32(RegOpenKeyExW(HKEY_CURRENT_USER, c_szDwmRegistryKey, 0, KEY_QUERY_VALUE, &hKey));
    for (const auto &value : c_rgValues)
    {
        if (FAILED(hr))
            break;
        DWORD dwValue = 0;
        DWORD cb = sizeof(dwValue);
        LSTATUS status = RegQueryValueExW(hKey, value.pszName, nullptr, nullptr, (BYTE *)&dwValue, &cb);
        const bool fBalance = value.iParam >= 2 && value.iParam <= 4;
        if (status != ERROR_SUCCESS && value.dwDefault == c_dwRequired)
        {
            hr = HResultFromWin32(status);
            continue;
        }
        pParams[value.iParam] = status != ERROR_SUCCESS || (fBalance && dwValue > 100) ? value.dwDefault : dwValue;
    }
    if (hKey)
        RegCloseKey(hKey);
    if (FAILED(hr) && Platform::GetOsBuild() < Platform::c_build19041)
    {
        // 10240 udwm 0x18003FCD4 CDesktopManager::SetupColorization
        static const DWORD c_rgdwDefaults[7] = {0xFF409EFE, 0, 27, 0, 73, 1, 0};
        memcpy(pParams, c_rgdwDefaults, sizeof(c_rgdwDefaults));
        hr = S_OK;
    }
    return hr;
}

// 19041 dwmapi 0x1800040DC, 10240 dwmapi 0x1800086DC DwmpPersistColorizationParameters
HRESULT Platform::PersistCallerColorization(const DWORD *pParams)
{
    HKEY hKey;
    HRESULT hr = HResultFromWin32(RegCreateKeyExW(HKEY_CURRENT_USER, c_szDwmRegistryKey, 0, nullptr, 0, KEY_SET_VALUE,
                                                  nullptr, &hKey, nullptr));
    if (FAILED(hr))
        return hr;
    for (const auto &value : c_rgValues)
    {
        hr = HResultFromWin32(RegSetValueExW(hKey, value.pszName, 0, REG_DWORD, (const BYTE *)&pParams[value.iParam],
                                             sizeof(DWORD)));
        if (FAILED(hr))
            break;
    }
    RegCloseKey(hKey);
    return hr;
}
