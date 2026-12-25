#pragma once

// docs/CDisplayRegKey.md: a registry key read by the display set: a device's key, or a display's key under
// Software\Microsoft\Avalon.Graphics.

#include "dwmcore.h"

class CDisplayRegKey
{
public:
    explicit CDisplayRegKey(const WCHAR *pszPath);
    CDisplayRegKey(HKEY hRoot, const WCHAR *pszDisplayName);
    ~CDisplayRegKey();

    bool ReadDWORD(const WCHAR *pszName, DWORD *pdwValue);
    bool ReadString(const WCHAR *pszName, DWORD cbBuffer, WCHAR *pszValue);

private:
    bool m_fOpen;       // +0x00
    HKEY m_hKey;        // +0x08
};
static_assert(sizeof(CDisplayRegKey) == 0x10, "CDisplayRegKey layout");
