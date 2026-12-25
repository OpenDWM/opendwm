#pragma once

// docs/Globals.md section 8: the colorization helpers.

#include <windows.h>

HRESULT DwmpLoadColorizationParameter(HKEY hKey, const WCHAR *pszValue, DWORD *pdwValue);
HRESULT DwmpReadColorizationParameters(DWORD *pParams);
HRESULT DwmpCalculateColorizationColor(const DWORD *pParams, DWORD *pdwArgb);
