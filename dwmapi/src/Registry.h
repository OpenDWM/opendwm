#pragma once

// docs/Globals.md section 4: the registry readers and writers, the strsafe function the original has as a local copy,
// and OpenComposedEvent. Copied from ../dwm/src/Globals.cpp and checked against this binary, where LTCG built the
// value names into most of them.

#include <windows.h>

extern const WCHAR c_szDwmRegistryKey[];            // Software\Microsoft\Windows\DWM
extern const WCHAR c_szCompositionPolicy[];         // CompositionPolicy

LSTATUS DwmRegGetDword(HKEY hKey, const WCHAR *pszSubKey, const WCHAR *pszValue, DWORD *pdwData);
LSTATUS DwmRegGetPreferenceDword(const WCHAR *pszValue, DWORD *pdwData);
LSTATUS DwmRegSetDword(HKEY hKey, const WCHAR *pszSubKey, const WCHAR *pszValue, DWORD dwData);
bool RegGetDword(HKEY hKey, const WCHAR *const pszValue, DWORD *pdwData);
bool RegGetHKLMDword(const WCHAR *const pszSubKey, const WCHAR *const pszValue, DWORD *pdwData);

HRESULT StringCchPrintfW(WCHAR *pszDest, SIZE_T cchDest, const WCHAR *pszFormat, ...);

// Opens the DWM's composed event of a composition (DwmComposedEvent_<id in hex>) for SYNCHRONIZE.
HRESULT OpenComposedEvent(UINT uCompositionId, DWORD dwDesiredAccess, HANDLE *phEvent);
