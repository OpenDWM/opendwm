// docs/CDisplayRegKey.md

#include "CDisplayRegKey.h"

// 0x7FF4E0F8DB8 CDisplayRegKey::CDisplayRegKey
CDisplayRegKey::CDisplayRegKey(const WCHAR *pszPath)
{
    m_fOpen = RegOpenKeyExW(HKEY_LOCAL_MACHINE, pszPath, 0, KEY_QUERY_VALUE, &m_hKey) == ERROR_SUCCESS;
}

// 0x7FF4E0F95D4 CDisplayRegKey::CDisplayRegKey
// The Avalon.Graphics subkey named after the last path component (DISPLAY1 of \\.\DISPLAY1).
CDisplayRegKey::CDisplayRegKey(HKEY hRoot, const WCHAR *pszDisplayName)
{
    m_fOpen = false;
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(hRoot, L"Software\\Microsoft\\Avalon.Graphics", 0, KEY_QUERY_VALUE, &hKey) == ERROR_SUCCESS)
    {
        const WCHAR *pszName = pszDisplayName;
        for (const WCHAR *pch = pszDisplayName; *pch; pch++)
        {
            if (*pch == L'\\')
                pszName = pch + 1;
        }
        LSTATUS status = RegOpenKeyExW(hKey, pszName, 0, KEY_QUERY_VALUE, &m_hKey);
        RegCloseKey(hKey);
        if (status == ERROR_SUCCESS)
            m_fOpen = true;
    }
}

// 0x7FF4E0F911C CDisplayRegKey::~CDisplayRegKey
CDisplayRegKey::~CDisplayRegKey()
{
    if (m_fOpen)
    {
        RegCloseKey(m_hKey);
        m_fOpen = false;
    }
}

// 0x7FF4E0F8F30 CDisplayRegKey::ReadDWORD
bool CDisplayRegKey::ReadDWORD(const WCHAR *pszName, DWORD *pdwValue)
{
    if (!m_fOpen)
        return false;
    DWORD dwValue = 0;
    DWORD cbValue = sizeof(dwValue);
    if (RegQueryValueExW(m_hKey, pszName, nullptr, nullptr, reinterpret_cast<BYTE *>(&dwValue), &cbValue) !=
            ERROR_SUCCESS ||
        cbValue != sizeof(dwValue))
    {
        return false;
    }
    *pdwValue = dwValue;
    return true;
}

// 0x7FF4E0F8DF8 CDisplayRegKey::ReadString
// The binary ignores cbBuffer: every caller passes 0x208, the size it uses.
// BUG FIX: the original writes its terminator over the last character stored, wherever that is: an empty value has none,
// so it writes before the buffer, and a value stored without a terminator loses a character.
bool CDisplayRegKey::ReadString(const WCHAR *pszName, DWORD cbBuffer, WCHAR *pszValue)
{
    if (!m_fOpen)
        return false;
    DWORD type;
    DWORD cbValue = cbBuffer;
    if (RegQueryValueExW(m_hKey, pszName, nullptr, &type, reinterpret_cast<BYTE *>(pszValue), &cbValue) != ERROR_SUCCESS)
        return false;
    if (type != REG_SZ && type != REG_MULTI_SZ)
        return false;
    const DWORD cchBuffer = cbBuffer / sizeof(WCHAR);
    const DWORD cchValue = cbValue / sizeof(WCHAR);
    pszValue[cchValue < cchBuffer ? cchValue : cchBuffer - 1] = 0;
    return true;
}
