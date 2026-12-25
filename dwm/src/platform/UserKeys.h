#pragma once

// PORT10: the user's DWM settings keys (docs/win10-plan.md section 6, "the user's settings").
//
// On Windows 7 the DWM runs as the user, and its settings are in HKEY_CURRENT_USER: Software\Microsoft\Windows\DWM
// (preferences) and Software\Policies\Microsoft\Windows\DWM (policies). From Windows 10 on it runs as DWM-n, whose
// HKEY_CURRENT_USER is HKU\.DEFAULT, and winlogon hands it the signed-in user's two keys instead (dwm.exe's receive
// shim; dwmredir keeps them, DwmRedirectionManagerSetUserKeys / DwmRedirectionManagerOpenUserKey).
//
// Each function here is one of the original's registry calls on HKEY_CURRENT_USER. With a handed-over key it is made
// on that key; without one (always on Windows 7) it is the original's call, argument for argument. A handed-over key
// is never reopened by name: DWM-n has no access to the user's hive, only these handles.

#include <windows.h>

namespace UserKeys
{
// The handed-over preferences or policy key, duplicated: the caller's to close with RegCloseKey. False when there is
// none (no user signed in, or Windows 7).
bool Take(bool fPolicy, HKEY *phKey);

// RegOpenKeyExW(HKEY_CURRENT_USER, pszSubKey, 0, sam, phKey).
LSTATUS Open(bool fPolicy, const WCHAR *pszSubKey, REGSAM sam, HKEY *phKey);

// RegCreateKeyExW(HKEY_CURRENT_USER, pszSubKey, 0, nullptr, 0, sam, nullptr, phKey, nullptr), of the preferences key.
LSTATUS Create(const WCHAR *pszSubKey, REGSAM sam, HKEY *phKey);

// RegGetValueW(HKEY_CURRENT_USER, pszSubKey, pszValue, dwFlags, nullptr, pdwData, &cb), of a DWORD.
LSTATUS GetDword(bool fPolicy, const WCHAR *pszSubKey, const WCHAR *pszValue, DWORD dwFlags, DWORD *pdwData);

// DwmRegSetDword(HKEY_CURRENT_USER, pszSubKey, pszValue, dwData), of the preferences key.
LSTATUS SetDword(const WCHAR *pszSubKey, const WCHAR *pszValue, DWORD dwData);

// Tests: what stands in for dwmredir's DwmRedirectionManagerOpenUserKey (nullptr: dwmredir's again).
void SetSourceForTests(BOOL (*pfnOpenUserKey)(BOOL fPolicy, HKEY *phKey));
}
