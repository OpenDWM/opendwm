#define _CRT_SECURE_NO_WARNINGS     // _vsnwprintf is the import the original uses

#include "Globals.h"

#include <objbase.h>
#include <oleauto.h>
#include <stdarg.h>
#include <stdio.h>

#include "DwmImports.h"
#include "Instrumentation.h"
#include "platform/UserKeys.h"

const WCHAR c_szDwmRegistryKey[] = L"Software\\Microsoft\\Windows\\DWM";

namespace
{
    const SIZE_T c_cchStrsafeMax = 0x7FFFFFFF;      // STRSAFE_MAX_CCH
    const HRESULT STRSAFE_E_INSUFFICIENT_BUFFER = HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER);
    const LONG c_rgFileNotFound[] = {HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND)};

    void CheckColorization(HRESULT hr, UINT line)
    {
        MilInstrumentationCheckHR(1, c_rgFileNotFound, ARRAYSIZE(c_rgFileNotFound), hr, line);
    }
}

// 0x10000236C DwmRegGetDword
// The original has pszSubKey built in, which is what every caller passes.
LSTATUS DwmRegGetDword(HKEY hKey, const WCHAR *pszSubKey, const WCHAR *pszValue, DWORD *pdwData)
{
    DWORD cbData = sizeof(*pdwData);
    return RegGetValueW(hKey, pszSubKey, pszValue, RRF_RT_REG_DWORD | RRF_ZEROONFAILURE, nullptr, pdwData, &cbData);
}

// 0x100002314 DwmRegGetPreferenceDword
// The user's value, then the machine's.
LSTATUS DwmRegGetPreferenceDword(const WCHAR *pszValue, DWORD *pdwData)
{
    // PORT10: the user's key (platform/UserKeys.h); on Windows 7, DwmRegGetDword(HKEY_CURRENT_USER, ...) as it was.
    LSTATUS status = UserKeys::GetDword(false, c_szDwmRegistryKey, pszValue, RRF_RT_REG_DWORD | RRF_ZEROONFAILURE, pdwData);
    if (status != ERROR_SUCCESS)
        status = DwmRegGetDword(HKEY_LOCAL_MACHINE, c_szDwmRegistryKey, pszValue, pdwData);
    return status;
}

// 0x1000079E4 DwmRegSetDword
// The original has hKey and pszSubKey built in, which is what every caller passes.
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

// 0x100010414 RegGetDword
// Stores the value whatever its type, as long as it fits; the result says whether it was a DWORD.
bool RegGetDword(HKEY hKey, const WCHAR *const pszValue, DWORD *pdwData)
{
    DWORD type, data, cb = sizeof(data);
    if (!hKey || RegQueryValueExW(hKey, pszValue, nullptr, &type, (BYTE *)&data, &cb) != ERROR_SUCCESS)
        return false;

    *pdwData = data;
    return type == REG_DWORD;
}

// 0x100010474 RegGetHKLMDword
// The original has pszSubKey built in, which is what both callers pass.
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

// 0x100010A80 DwmpLoadColorizationParameter
HRESULT DwmpLoadColorizationParameter(HKEY hKey, const WCHAR *pszValue, DWORD *pdwData)
{
    DWORD data = 0, cb = sizeof(data);
    HRESULT hr = HRESULT_FROM_WIN32(RegQueryValueExW(hKey, pszValue, nullptr, nullptr, (BYTE *)&data, &cb));
    if (SUCCEEDED(hr))
        *pdwData = data;
    else
        CheckColorization(hr, 0xB7);
    return hr;
}

// 0x100010B04 DwmpReadColorizationParameters
// Stops at the first value that cannot be read, with the earlier ones already stored.
HRESULT DwmpReadColorizationParameters(DWM_COLORIZATION_PARAMS *pParams)
{
    struct Value
    {
        const WCHAR *pszName;
        SIZE_T offset;
        UINT line;
    };
    static const Value s_rgValues[] =
    {
        {L"ColorizationColor", FIELD_OFFSET(DWM_COLORIZATION_PARAMS, clrColor), 235},
        {L"ColorizationColorBalance", FIELD_OFFSET(DWM_COLORIZATION_PARAMS, nIntensity), 236},
        {L"ColorizationAfterglow", FIELD_OFFSET(DWM_COLORIZATION_PARAMS, clrAfterGlow), 237},
        {L"ColorizationAfterglowBalance", FIELD_OFFSET(DWM_COLORIZATION_PARAMS, clrAfterGlowBalance), 238},
        {L"ColorizationBlurBalance", FIELD_OFFSET(DWM_COLORIZATION_PARAMS, clrBlurBalance), 239},
        {L"ColorizationGlassReflectionIntensity", FIELD_OFFSET(DWM_COLORIZATION_PARAMS, clrGlassReflectionIntensity), 240},
        {L"ColorizationOpaqueBlend", FIELD_OFFSET(DWM_COLORIZATION_PARAMS, fOpaque), 241},
    };

    HKEY hKey = nullptr;
    HRESULT hr;
    if (!pParams)
    {
        hr = E_INVALIDARG;
        CheckColorization(hr, 216);
    }
    else
    {
        // PORT10: the user's key (platform/UserKeys.h).
        hr = HRESULT_FROM_WIN32(UserKeys::Open(false, c_szDwmRegistryKey, KEY_QUERY_VALUE, &hKey));
        if (FAILED(hr))
        {
            CheckColorization(hr, 224);
        }
        else
        {
            for (const Value &value : s_rgValues)
            {
                DWORD data = 0;
                hr = DwmpLoadColorizationParameter(hKey, value.pszName, &data);
                if (FAILED(hr))
                {
                    CheckColorization(hr, value.line);
                    break;
                }
                *(DWORD *)((BYTE *)pParams + value.offset) = data;
            }
        }
    }

    if (hKey)
        RegCloseKey(hKey);
    return hr;
}

// 0x100003B2C StringCchCatW
HRESULT StringCchCatW(WCHAR *pszDest, SIZE_T cchDest, const WCHAR *pszSrc)
{
    if (!cchDest || cchDest > c_cchStrsafeMax)
        return E_INVALIDARG;

    SIZE_T cchLength = 0;
    while (cchLength < cchDest && pszDest[cchLength])
        ++cchLength;
    if (cchLength == cchDest)
        return E_INVALIDARG;

    WCHAR *pch = pszDest + cchLength;
    SIZE_T cchRemaining = cchDest - cchLength;
    SIZE_T cchMax = c_cchStrsafeMax;
    while (cchRemaining && cchMax && *pszSrc)
    {
        *pch++ = *pszSrc++;
        --cchRemaining;
        --cchMax;
    }
    if (!cchRemaining)
    {
        pch[-1] = 0;
        return STRSAFE_E_INSUFFICIENT_BUFFER;
    }
    *pch = 0;
    return S_OK;
}

// 0x100003E38 StringCchCopyW
HRESULT StringCchCopyW(WCHAR *pszDest, SIZE_T cchDest, const WCHAR *pszSrc)
{
    if (!cchDest || cchDest > c_cchStrsafeMax)
        return E_INVALIDARG;

    SIZE_T cchRemaining = cchDest;
    SIZE_T cchMax = c_cchStrsafeMax - 1;
    while (cchRemaining && cchMax && *pszSrc)
    {
        *pszDest++ = *pszSrc++;
        --cchRemaining;
        --cchMax;
    }
    if (!cchRemaining)
    {
        pszDest[-1] = 0;
        return STRSAFE_E_INSUFFICIENT_BUFFER;
    }
    *pszDest = 0;
    return S_OK;
}

HRESULT BesideExe(const WCHAR *pszName, WCHAR *pszPath, DWORD cchPath)
{
    const DWORD cch = GetModuleFileNameW(nullptr, pszPath, cchPath);
    const bool fFits = cch && cch < cchPath;
    DWORD cchFolder = fFits ? cch : 0;
    while (cchFolder && pszPath[cchFolder - 1] != L'\\')
        --cchFolder;
    pszPath[cchFolder] = 0;
    return fFits ? StringCchCatW(pszPath, cchPath, pszName) : HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER);
}

// 0x100005454 StringCchPrintfW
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

// 0x100003710 DwmGetThreadPriority
DWORD DwmGetThreadPriority()
{
    return THREAD_PRIORITY_TIME_CRITICAL;
}

const WCHAR c_szWhySomeVisualLink[] = L"mshelp://windows/?id=50688f80-1a02-42b4-8096-e154e42a017c";
const WCHAR c_szWhySomeVisualTopic[] = L"DESKTOP_WINDOW_MGR_WHY_SOME_VISUAL";
const WCHAR c_szHowToDecideLink[] = L"mshelp://windows/?id=cba73645-d45a-4d23-8ba2-0a67be0310c0";
const WCHAR c_szHowToDecideTopic[] = L"DESKTOP_WINDOW_MGR_HOW_TO_DECIDE";

namespace
{
    // The help pane of Windows Help (guess: names). The one method called is the first after IUnknown.
    struct IHxHelpPane : IUnknown
    {
        virtual HRESULT STDMETHODCALLTYPE DisplayTask(BSTR bstrUrl) = 0;
    };

    const GUID c_clsidHxHelpPane = {0x8CEC58E7, 0x07A1, 0x11D9, {0xB1, 0x5E, 0x00, 0x0D, 0x56, 0xBF, 0xE6, 0xEE}};
    const GUID c_iidHxHelpPane = {0x8CEC5884, 0x07A1, 0x11D9, {0xB1, 0x5E, 0x00, 0x0D, 0x56, 0xBF, 0xE6, 0xEE}};
}

// 0x10000F484 InvokeHelpTopic
void InvokeHelpTopic(const WCHAR *pszLink, const WCHAR *pszTopic)
{
    HRESULT hr = CoInitialize(nullptr);
    if (FAILED(hr))
    {
        MilInstrumentationCheckHR(5, nullptr, 0, hr, 0x17);
    }
    else
    {
        IHxHelpPane *pPane;
        hr = CoCreateInstance(c_clsidHxHelpPane, nullptr, CLSCTX_INPROC_SERVER, c_iidHxHelpPane, reinterpret_cast<void **>(&pPane));
        if (FAILED(hr))
        {
            MilInstrumentationCheckHR(5, nullptr, 0, hr, 0x22);
        }
        else
        {
            BSTR bstrLink = SysAllocString(pszLink);
            if (bstrLink)
            {
                hr = pPane->DisplayTask(bstrLink);
                if (FAILED(hr))
                    MilInstrumentationCheckHR(5, nullptr, 0, hr, 0x29);
                SysFreeString(bstrLink);
            }
            if (pPane)
                pPane->Release();
        }
        CoUninitialize();
    }

    SQM_STREAM_ENTRY entry = {2, pszTopic && *pszTopic ? pszTopic : L"(null)"};
    WinSqmAddToStream(nullptr, 0x38F, 1, &entry);
}
