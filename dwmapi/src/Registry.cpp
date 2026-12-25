// docs/Globals.md section 4: registry and strings. The ADVAPI32 functions are delay-loaded (/DELAYLOAD:ADVAPI32.dll, as
// in the original); RegGetValueW comes from KERNEL32 (src/import/kernel32private.def).

#define _CRT_SECURE_NO_WARNINGS     // _vsnwprintf is the import the original uses

#include "Registry.h"

#include <stdarg.h>
#include <stdio.h>

#include "Instrumentation.h"

const WCHAR c_szDwmRegistryKey[] = L"Software\\Microsoft\\Windows\\DWM";
const WCHAR c_szCompositionPolicy[] = L"CompositionPolicy";

namespace
{
    const SIZE_T c_cchStrsafeMax = 0x7FFFFFFF;      // STRSAFE_MAX_CCH
    const HRESULT STRSAFE_E_INSUFFICIENT_BUFFER = HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER);
    const HRESULT c_hrNotConnected = (HRESULT)0x80263001;  // DWM_E_COMPOSITIONDISABLED
}

// 0x7FF70F62CCC DwmRegGetDword
// The original has pszSubKey and pszValue built in (the DWM key, CompositionPolicy), which is what every caller passes.
// RRF_ZEROONFAILURE: a missing or mistyped value reads as 0.
LSTATUS DwmRegGetDword(HKEY hKey, const WCHAR *pszSubKey, const WCHAR *pszValue, DWORD *pdwData)
{
    DWORD cbData = sizeof(*pdwData);
    return RegGetValueW(hKey, pszSubKey, pszValue, RRF_RT_REG_DWORD | RRF_ZEROONFAILURE, nullptr, pdwData, &cbData);
}

// 0x7FF70F62C90 DwmRegGetPreferenceDword
// The user's value, then on any error the machine's.
LSTATUS DwmRegGetPreferenceDword(const WCHAR *pszValue, DWORD *pdwData)
{
    LSTATUS status = DwmRegGetDword(HKEY_CURRENT_USER, c_szDwmRegistryKey, pszValue, pdwData);
    if (status != ERROR_SUCCESS)
        status = DwmRegGetDword(HKEY_LOCAL_MACHINE, c_szDwmRegistryKey, pszValue, pdwData);
    return status;
}

// 0x7FF70F6A130 DwmRegSetDword
// The original has hKey (HKCU), pszSubKey and pszValue built in, which is what every caller passes.
LSTATUS DwmRegSetDword(HKEY hKey, const WCHAR *pszSubKey, const WCHAR *pszValue, DWORD dwData)
{
    HKEY hSubKey = nullptr;
    LSTATUS status = RegCreateKeyExW(hKey, pszSubKey, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &hSubKey, nullptr);
    if (status == ERROR_SUCCESS)
        status = RegSetValueExW(hSubKey, pszValue, 0, REG_DWORD, (const BYTE *)&dwData, sizeof(dwData));
    if (hSubKey)
        RegCloseKey(hSubKey);
    return status;
}

// 0x7FF70F6A054 RegGetDword
// Stores the value whatever its type, as long as it fits; the result says whether it was a DWORD. The original has
// pszValue built in (DisableInstrumentationBreaking).
bool RegGetDword(HKEY hKey, const WCHAR *const pszValue, DWORD *pdwData)
{
    DWORD type, data, cb = sizeof(data);
    if (!hKey || RegQueryValueExW(hKey, pszValue, nullptr, &type, (BYTE *)&data, &cb) != ERROR_SUCCESS)
        return false;

    *pdwData = data;
    return type == REG_DWORD;
}

// 0x7FF70F6A0BC RegGetHKLMDword
// The original has pszSubKey (Software\Microsoft\Avalon.Graphics) built in, which is what its caller passes.
bool RegGetHKLMDword(const WCHAR *const pszSubKey, const WCHAR *const pszValue, DWORD *pdwData)
{
    bool fResult = false;
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, pszSubKey, 0, KEY_READ, &hKey) == ERROR_SUCCESS)
    {
        fResult = RegGetDword(hKey, pszValue, pdwData);
        RegCloseKey(hKey);
    }
    return fResult;
}

// 0x7FF70F64D40 StringCchPrintfW
// strsafe.h's, over msvcrt's _vsnwprintf. A truncated result is terminated and STRSAFE_E_INSUFFICIENT_BUFFER.
HRESULT StringCchPrintfW(WCHAR *pszDest, SIZE_T cchDest, const WCHAR *pszFormat, ...)
{
    if (!cchDest || cchDest > c_cchStrsafeMax)
        return E_INVALIDARG;

    va_list args;
    va_start(args, pszFormat);
    SIZE_T cchMax = cchDest - 1;
    int cch = _vsnwprintf(pszDest, cchMax, pszFormat, args);
    va_end(args);

    HRESULT hr = S_OK;
    if (cch < 0 || (SIZE_T)cch > cchMax)
    {
        hr = STRSAFE_E_INSUFFICIENT_BUFFER;
    }
    else if ((SIZE_T)cch != cchMax)
    {
        return hr;
    }
    pszDest[cchMax] = 0;
    return hr;
}

// 0x7FF70F64CBC OpenComposedEvent
// The original has dwDesiredAccess built in (SYNCHRONIZE), which is what every caller passes. A name that does not fit
// would return S_OK and leave *phEvent alone (it cannot happen: the longest name has 25 characters); a missing event
// is DWM_E_COMPOSITIONDISABLED (line 0x34).
HRESULT OpenComposedEvent(UINT uCompositionId, DWORD dwDesiredAccess, HANDLE *phEvent)
{
    WCHAR szName[26];
    HRESULT hr = StringCchPrintfW(szName, ARRAYSIZE(szName), L"%s%x", L"DwmComposedEvent_", uCompositionId);
    if (FAILED(hr))
        return S_OK;

    *phEvent = OpenEventW(dwDesiredAccess, FALSE, szName);
    if (!*phEvent)
    {
        DoStackCapture(c_hrNotConnected, 0x34);
        return c_hrNotConnected;
    }
    return S_OK;
}
