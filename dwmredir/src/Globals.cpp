#include "Globals.h"

#include "Instrumentation.h"
#include "platform/UserKeys.h"
#include "WPF.h"

HINSTANCE g_hInstance;

namespace
{
    const WCHAR c_szDwmKey[] = L"Software\\Microsoft\\Windows\\DWM";
}

// 0x7FF71995E64 RegGetDword
// Stores the data whatever its type; returns whether it is a REG_DWORD. The original has the value's name built in.
bool RegGetDword(HKEY const hKey, const WCHAR *const pszValue, DWORD *pData)
{
    DWORD type, data, cb = sizeof(data);
    if (!hKey || RegQueryValueExW(hKey, pszValue, nullptr, &type, (BYTE *)&data, &cb) != ERROR_SUCCESS)
        return false;

    *pData = data;
    return type == REG_DWORD;
}

// 0x7FF71995ED0 RegGetHKLMDword
// The original has both names built in: BreakForInstrumentation is the only caller.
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

// 0x7FF71995F78 DwmRegGetDword
// Returns a Win32 error, not an HRESULT, in spite of the type. The original has both names built in.
LONG DwmRegGetDword(HKEY hKey, const WCHAR *pszSubKey, const WCHAR *pszValue, DWORD *pData)
{
    DWORD cb = sizeof(*pData);
    return RegGetValueW(hKey, pszSubKey, pszValue, RRF_RT_REG_DWORD | RRF_ZEROONFAILURE, nullptr, pData, &cb);
}

// 0x7FF71995FC0 DwmRegGetPreferenceDword
// The user's value, or the machine's when the user has none. The original has the name built in as
// AlwaysHibernateThumbnails, what ShouldHibernateDwm, the only caller, passes.
LONG DwmRegGetPreferenceDword(const WCHAR *pszValue, DWORD *pData)
{
    // PORT10: the user's key is HKEY_CURRENT_USER's on Windows 7, and the one winlogon handed over after it
    // (platform/UserKeys.h).
    LONG result;
    HKEY hkeyUser = nullptr;
    if (DwmRedirectionManagerOpenUserKey(FALSE, &hkeyUser))
    {
        result = DwmRegGetDword(hkeyUser, nullptr, pszValue, pData);
        RegCloseKey(hkeyUser);
    }
    else
    {
        result = DwmRegGetDword(HKEY_CURRENT_USER, c_szDwmKey, pszValue, pData);
    }
    if (result != ERROR_SUCCESS)
        result = DwmRegGetDword(HKEY_LOCAL_MACHINE, c_szDwmKey, pszValue, pData);
    return result;
}

// 0x7FF71987DF0 HrgnToRgnData
// A process heap block the caller owns. On failure *ppData is not touched.
HRESULT HrgnToRgnData(HRGN hrgn, RGNDATA **ppData)
{
    SetLastError(0);
    DWORD cb = GetRegionData(hrgn, 0, nullptr);
    if (!cb)
    {
        HRESULT hr = HrFromLastError();
        DoStackCapture(hr, 43);
        return hr;
    }

    RGNDATA *pData = static_cast<RGNDATA *>(WPF::g_pProcessHeap->Alloc(cb));
    if (!pData)
    {
        DoStackCapture(E_OUTOFMEMORY, 51);
        return E_OUTOFMEMORY;
    }

    SetLastError(0);
    if (!GetRegionData(hrgn, cb, pData))
    {
        HRESULT hr = HrFromLastError();
        DoStackCapture(hr, 54);
        WPF::g_pProcessHeap->Free(pData);
        return hr;
    }

    *ppData = pData;
    return S_OK;
}

// 0x7FF7198B080 HasAlphaChannel
BOOL HasAlphaChannel(DXGI_FORMAT format)
{
    switch (format)
    {
    case DXGI_FORMAT_R32G32B32A32_FLOAT:
    case DXGI_FORMAT_R16G16B16A16_FLOAT:
    case DXGI_FORMAT_R16G16B16A16_UNORM:
    case DXGI_FORMAT_R10G10B10A2_UNORM:
    case DXGI_FORMAT_R8G8B8A8_UNORM:
    case DXGI_FORMAT_B8G8R8A8_UNORM:
        return TRUE;
    default:
        return FALSE;
    }
}

// 0x7FF71982228 IsNCRenderingEnabled
// Attribute 1 of GetWindowCompositionAttribute. A failure reads as false.
bool IsNCRenderingEnabled(HWND const hwnd)
{
    struct
    {
        DWORD dwAttribute;
        void *pvData;
        DWORD cbData;
    } data;
    DWORD dwValue = 0;
    data.dwAttribute = 1;
    data.pvData = &dwValue;
    data.cbData = sizeof(dwValue);
    GetWindowCompositionAttribute(hwnd, &data);
    return dwValue != 0;
}
