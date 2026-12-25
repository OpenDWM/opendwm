#pragma once

// Globals.md section 6.6: registry helpers. The settings live in HKLM (or HKCU) \Software\Microsoft\Avalon.Graphics.

#include "dwmcore.h"

bool RegReadDWORD(HKEY hKey, const WCHAR *pszValue, DWORD *pData);
bool RegGetDword(HKEY const hKey, const WCHAR *const pszValue, DWORD *pData);
bool RegGetHKLMDword(const WCHAR *const pszSubKey, const WCHAR *const pszValue, DWORD *pData);
bool RegGetString(HKEY const hKey, const WCHAR *const pszValue, WCHAR *pszBuffer, DWORD cchBuffer);
void ReadAndClampRegFloat(HKEY const hKey, const WCHAR *pszValue, float min, float max, float defaultValue, float *pValue,
                          bool fRead);
void ReadAndClampRegUINT(HKEY const hKey, const WCHAR *pszValue, UINT min, UINT max, UINT defaultValue, UINT *pValue,
                         bool fRead);
HRESULT GetAvalonRegistrySettingsKey(HKEY *phKey, int fCurrentUser);
