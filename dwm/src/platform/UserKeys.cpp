// PORT10: the user's DWM settings keys. See UserKeys.h.

#include "platform/UserKeys.h"

#include "DwmImports.h"
#include "Globals.h"
#include "platform/Platform.h"

namespace UserKeys
{
namespace
{
// What stands in for dwmredir's DwmRedirectionManagerOpenUserKey in the tests.
BOOL (*s_pfnForTests)(BOOL fPolicy, HKEY *phKey);
}

void SetSourceForTests(BOOL (*pfnOpenUserKey)(BOOL fPolicy, HKEY *phKey))
{
    s_pfnForTests = pfnOpenUserKey;
}

bool Take(bool fPolicy, HKEY *phKey)
{
    *phKey = nullptr;
    if (Platform::IsWin7())
        return false;   // dwmredir is not asked: nothing is ever handed over on Windows 7
    BOOL fTaken = s_pfnForTests ? s_pfnForTests(fPolicy, phKey) : DwmRedirectionManagerOpenUserKey(fPolicy, phKey);
    return fTaken && *phKey;
}

LSTATUS Open(bool fPolicy, const WCHAR *pszSubKey, REGSAM sam, HKEY *phKey)
{
    if (Take(fPolicy, phKey))
        return ERROR_SUCCESS;
    return RegOpenKeyExW(HKEY_CURRENT_USER, pszSubKey, 0, sam, phKey);
}

LSTATUS Create(const WCHAR *pszSubKey, REGSAM sam, HKEY *phKey)
{
    if (Take(false, phKey))
        return ERROR_SUCCESS;
    return RegCreateKeyExW(HKEY_CURRENT_USER, pszSubKey, 0, nullptr, 0, sam, nullptr, phKey, nullptr);
}

LSTATUS GetDword(bool fPolicy, const WCHAR *pszSubKey, const WCHAR *pszValue, DWORD dwFlags, DWORD *pdwData)
{
    DWORD cb = sizeof(*pdwData);
    HKEY hKey = nullptr;
    if (!Take(fPolicy, &hKey))
        return RegGetValueW(HKEY_CURRENT_USER, pszSubKey, pszValue, dwFlags, nullptr, pdwData, &cb);
    LSTATUS status = RegGetValueW(hKey, nullptr, pszValue, dwFlags, nullptr, pdwData, &cb);
    RegCloseKey(hKey);
    return status;
}

LSTATUS SetDword(const WCHAR *pszSubKey, const WCHAR *pszValue, DWORD dwData)
{
    HKEY hKey = nullptr;
    if (!Take(false, &hKey))
        return DwmRegSetDword(HKEY_CURRENT_USER, pszSubKey, pszValue, dwData);
    LSTATUS status = RegSetValueExW(hKey, pszValue, 0, REG_DWORD, reinterpret_cast<const BYTE *>(&dwData), sizeof(dwData));
    RegCloseKey(hKey);
    return status;
}
}
