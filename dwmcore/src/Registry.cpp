// Globals.md section 6.6: registry helpers.

#include "Registry.h"
#include <stdlib.h>

// 0x7FF4E1542BC RegReadDWORD
bool RegReadDWORD(HKEY hKey, const WCHAR *pszValue, DWORD *pData)
{
    DWORD type = 0, data = 0, cb = sizeof(data);
    if (RegQueryValueExW(hKey, pszValue, nullptr, &type, (BYTE *)&data, &cb) != ERROR_SUCCESS || type != REG_DWORD)
        return false;

    *pData = data;
    return true;
}

// 0x7FF4E0FD6F4 RegGetDword
// Stores the data whatever its type; returns whether it is a REG_DWORD.
bool RegGetDword(HKEY const hKey, const WCHAR *const pszValue, DWORD *pData)
{
    DWORD type, data, cb = sizeof(data);
    if (!hKey || RegQueryValueExW(hKey, pszValue, nullptr, &type, (BYTE *)&data, &cb) != ERROR_SUCCESS)
        return false;

    *pData = data;
    return type == REG_DWORD;
}

// 0x7FF4E0FD67C RegGetHKLMDword
bool RegGetHKLMDword(const WCHAR *const pszSubKey, const WCHAR *const pszValue, DWORD *pData)
{
    bool fResult = false;
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, pszSubKey, 0, KEY_READ, &hKey) == ERROR_SUCCESS)
    {
        fResult = RegGetDword(hKey, pszValue, pData);
        RegCloseKey(hKey);
    }
    return fResult;
}

// 0x7FF4E1553C0 RegGetString
// The binary always reads 128 bytes (its only caller's buffer is 128 WCHARs).
bool RegGetString(HKEY const hKey, const WCHAR *const pszValue, WCHAR *pszBuffer, DWORD cchBuffer)
{
    DWORD type, cb = cchBuffer;
    if (!hKey || RegQueryValueExW(hKey, pszValue, nullptr, &type, (BYTE *)pszBuffer, &cb) != ERROR_SUCCESS)
        return false;
    return type == REG_SZ;
}

// 0x7FF4E0E4380 ReadAndClampRegFloat
// *pValue = the REG_SZ value parsed as a number when fRead and it is within [min, max], else the default.
void ReadAndClampRegFloat(HKEY const hKey, const WCHAR *pszValue, float min, float max, float defaultValue, float *pValue,
                          bool fRead)
{
    WCHAR szValue[128];

    *pValue = defaultValue;
    if (fRead && RegGetString(hKey, pszValue, szValue, ARRAYSIZE(szValue)))
    {
        double value = _wtof(szValue);
        if (value >= min && max >= value)
            *pValue = (float)value;
    }
}

// 0x7FF4E0E43FC ReadAndClampRegUINT
void ReadAndClampRegUINT(HKEY const hKey, const WCHAR *pszValue, UINT min, UINT max, UINT defaultValue, UINT *pValue,
                         bool fRead)
{
    DWORD value;

    *pValue = defaultValue;
    if (fRead && RegGetDword(hKey, pszValue, &value) && value >= min && value <= max)
        *pValue = value;
}

// 0x7FF4E0FA5E4 GetAvalonRegistrySettingsKey
// Opens Software\Microsoft\Avalon.Graphics under HKCU (fCurrentUser) or HKLM for reading; E_FAIL when it is missing.
HRESULT GetAvalonRegistrySettingsKey(HKEY *phKey, int fCurrentUser)
{
    if (RegOpenKeyExW(fCurrentUser ? HKEY_CURRENT_USER : HKEY_LOCAL_MACHINE, L"Software\\Microsoft\\Avalon.Graphics", 0,
                      KEY_QUERY_VALUE, phKey) != ERROR_SUCCESS)
        return E_FAIL;
    return S_OK;
}
