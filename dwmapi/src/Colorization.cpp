// docs/Globals.md section 8: the colorization parameters, from the DWM (port) or from the registry, and their blend
// into one ARGB color (layers 4 and 5).
//
// The seven parameters (docs/dwmapi.md section 10), in the order of the array:
//   [0] ColorizationColor  [1] ColorizationAfterglow  [2] ColorizationColorBalance  [3] ColorizationAfterglowBalance
//   [4] ColorizationBlurBalance  [5] ColorizationGlassReflectionIntensity  [6] ColorizationOpaqueBlend

#include "Exports.h"

#include <math.h>

#include "ApiCommon.h"
#include "CApiPortClient.h"
#include "Colorization.h"
#include "Messages.h"
#include "Registry.h"
#include "platform/Colorization10240.h"
#include "platform/Platform.h"

namespace
{
    // 0x7FF70F6C150: the registry reader's list (flags 1). A missing value is expected.
    const LONG c_rgColorizationRegistryList[1] = {(LONG)0x80070002};

    void CheckRegistryHR(HRESULT hr, UINT line)
    {
        MilInstrumentationCheckHR(1, c_rgColorizationRegistryList, ARRAYSIZE(c_rgColorizationRegistryList), hr, line);
    }
}

// 0x7FF70F698B0 DwmpLoadColorizationParameter
// One value as a dword, whatever its type (line 0xB7).
HRESULT DwmpLoadColorizationParameter(HKEY hKey, const WCHAR *pszValue, DWORD *pdwValue)
{
    DWORD dwValue = 0;
    DWORD cb = sizeof(dwValue);
    HRESULT hr = HResultFromWin32(RegQueryValueExW(hKey, pszValue, nullptr, nullptr, (BYTE *)&dwValue, &cb));
    if (SUCCEEDED(hr))
        *pdwValue = dwValue;
    else
        CheckRegistryHR(hr, 0xB7);
    return hr;
}

// 0x7FF70F69934 DwmpReadColorizationParameters
// HKCU\Software\Microsoft\Windows\DWM (KEY_QUERY_VALUE), seven values; the first failure ends the read with the earlier
// ones stored. Lines 0xD8 (null), 0xE0 (the key), 0xEB to 0xF1 (each value, in the order read).
HRESULT DwmpReadColorizationParameters(DWORD *pParams)
{
    struct Value
    {
        const WCHAR *pszName;
        UINT iParam;
    };
    static const Value c_rgValues[] = {
        {L"ColorizationColor", 0},
        {L"ColorizationColorBalance", 2},
        {L"ColorizationAfterglow", 1},
        {L"ColorizationAfterglowBalance", 3},
        {L"ColorizationBlurBalance", 4},
        {L"ColorizationGlassReflectionIntensity", 5},
        {L"ColorizationOpaqueBlend", 6},
    };

    HKEY hKey = nullptr;
    HRESULT hr;
    if (!pParams)
    {
        hr = E_INVALIDARG;
        CheckRegistryHR(hr, 0xD8);
    }
    else if (FAILED(hr = HResultFromWin32(RegOpenKeyExW(HKEY_CURRENT_USER, c_szDwmRegistryKey, 0, KEY_QUERY_VALUE,
                                                        &hKey))))
    {
        CheckRegistryHR(hr, 0xE0);
    }
    else
    {
        for (UINT i = 0; i < ARRAYSIZE(c_rgValues); ++i)
        {
            DWORD dwValue = 0;
            hr = DwmpLoadColorizationParameter(hKey, c_rgValues[i].pszName, &dwValue);
            if (FAILED(hr))
            {
                CheckRegistryHR(hr, 0xEB + i);
                break;
            }
            pParams[c_rgValues[i].iParam] = dwValue;
        }
    }

    if (hKey)
        RegCloseKey(hKey);
    return hr;
}

// PORT10: 19041's 0x180017580 DwmpResetColorizationParameters (#168). Six of the user's values are deleted, so that the
// theme being loaded chooses them; the glass attribute stays (and so do Windows 7's ColorizationOpaqueBlend, the user's
// transparency choice, and ColorizationGlassReflectionIntensity, which 19041 does not have). Always S_OK.
HRESULT WINAPI DwmpResetColorizationParameters()
{
    static const WCHAR *const c_rgpszValues[] = {
        L"ColorizationColor",       L"ColorizationColorBalance", L"ColorizationAfterglow", L"ColorizationAfterglowBalance",
        L"ColorizationBlurBalance", L"EnableWindowColorization",
    };
    HKEY hKey;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, c_szDwmRegistryKey, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &hKey, nullptr) ==
        ERROR_SUCCESS)
    {
        for (const WCHAR *pszValue : c_rgpszValues)
            RegDeleteValueW(hKey, pszValue);
        RegCloseKey(hKey);
    }
    return S_OK;
}

// 0x7FF70F69B50 DwmpCalculateColorizationColor
// The blend in floats, in the original's order of operations: the color scaled by the color balance, plus the
// afterglow scaled by the color's luminance (Rec. 709) and both balances; alpha is what the afterglow and blur balances
// leave, at least 0. Each channel is rounded with floorf(x * 255 + 0.5) and truncated to a byte. Always S_OK.
HRESULT DwmpCalculateColorizationColor(const DWORD *pParams, DWORD *pdwArgb)
{
    const BYTE *pbColor = reinterpret_cast<const BYTE *>(&pParams[0]);
    const BYTE *pbAfterglow = reinterpret_cast<const BYTE *>(&pParams[1]);

    float flAfterglowBalance = (float)(ULONGLONG)pParams[3] / 100.0f;
    float flColorBalance = (float)(ULONGLONG)pParams[2] / 100.0f;
    float flRed = (float)pbColor[2] / 255.0f;
    float flGreen = (float)pbColor[1] / 255.0f;
    float flBlue = (float)pbColor[0] / 255.0f;
    float flAfterglowRed = (float)pbAfterglow[2] / 255.0f;
    float flAfterglowGreen = (float)pbAfterglow[1] / 255.0f;
    float flAfterglowBlue = (float)pbAfterglow[0] / 255.0f;

    float flLuminance = flGreen * 0.7152f + flRed * 0.2126f;
    flLuminance = flLuminance + flBlue * 0.0722f;
    float flAlpha = 1.0f - flAfterglowBalance;
    flAlpha = flAlpha - (float)(ULONGLONG)pParams[4] / 100.0f;

    flRed = flRed * flColorBalance;
    float flWeight = flLuminance * flAfterglowBalance;
    flGreen = flGreen * flColorBalance;
    flBlue = flBlue * flColorBalance;
    flWeight = flWeight * flColorBalance;

    float flOutRed = flAfterglowRed * flWeight + flRed;
    float flOutGreen = flAfterglowGreen * flWeight + flGreen;
    float flOutBlue = flAfterglowBlue * flWeight + flBlue;
    if (!(flAlpha > 0.0f))
        flAlpha = 0.0f;

    DWORD dwArgb = (BYTE)(LONGLONG)floorf(flAlpha * 255.0f + 0.5f);
    dwArgb = (dwArgb << 8) | (BYTE)(LONGLONG)floorf(flOutRed * 255.0f + 0.5f);
    dwArgb = (dwArgb << 8) | (BYTE)(LONGLONG)floorf(flOutGreen * 255.0f + 0.5f);
    dwArgb = (dwArgb << 8) | (BYTE)(LONGLONG)floorf(flOutBlue * 255.0f + 0.5f);
    *pdwArgb = dwArgb;
    return S_OK;
}

// 0x7FF70F62D14 DwmpGetColorizationParameters
// #127 (explorer, the theme control panel): asks the DWM (0x40000028), and on any failure reads the registry. Lines
// 0xAE (null), 0xB3 (send), 0xB5 (reply), 0xCA (registry). Writes ApiGetColorizationColor's events.
// PORT10: fCallerForm: Windows 10's callers get their own form of the parameters, from their registry.
static HRESULT GetColorizationParameters(DWORD *pParams, bool fCallerForm)
{
    DWM_GET_COLORIZATION_PARAMETERS message = {};
    message.uCommand = DWMCMD_GET_COLORIZATION_PARAMETERS;
    ApiEventStart(ApiGetColorizationColor_Start);

    HRESULT hr;
    if (!pParams)
    {
        hr = E_INVALIDARG;
        CheckApiHR(c_rgApiListAccess, hr, 0xAE);
    }
    else if (fCallerForm)
    {
        hr = Platform::ReadCallerColorization(pParams);
        if (FAILED(hr))
            CheckApiHR(c_rgApiListAccess, hr, 0xCA);
    }
    else
    {
        LONG hrReply;
        hr = g_PortClient.SendRequest(&message, sizeof(message), &hrReply, &message, sizeof(message));
        if (FAILED(hr))
        {
            CheckApiHR(c_rgApiListAccess, hr, 0xB3);
        }
        else if (FAILED(hr = hrReply))
        {
            CheckApiHR(c_rgApiListAccess, hr, 0xB5);
        }
        else
        {
            for (int i = 0; i < 7; ++i)
                pParams[i] = message.rgdwParams[i];
        }

        if (FAILED(hr))
        {
            hr = DwmpReadColorizationParameters(pParams);
            if (FAILED(hr))
                CheckApiHR(c_rgApiListAccess, hr, 0xCA);
        }
    }

    ApiEventStop(ApiGetColorizationColor_Stop, hr);
    return hr;
}

HRESULT WINAPI DwmpGetColorizationParameters(DWORD *pParams)
{
    return GetColorizationParameters(pParams, !Platform::IsWin7());
}

// 0x7FF70F66EF0 DwmpSetColorizationParameters
// #131 (the theme control panel): 0x40000027 with the seven parameters and dwFlags. Lines 0x74 (null), 0x83 (send),
// 0x85 (reply). Writes ApipSetColorizationColor's events.
// PORT10: on Windows 7 the DWM, which runs as the user, saves the parameters (unless dwFlags). On Windows 10 dwmapi saves
// them, for the calling user: LogonUI, as SYSTEM, must not change the signed-in user's. The DWM then reads the user's again.
HRESULT WINAPI DwmpSetColorizationParameters(const DWORD *pParams, DWORD dwFlags)
{
    DWM_SET_COLORIZATION_PARAMETERS message = {};
    message.uCommand = DWMCMD_SET_COLORIZATION_PARAMETERS;
    ApiEventStart(ApipSetColorizationColor_Start);

    HRESULT hr;
    if (!pParams)
    {
        hr = E_INVALIDARG;
        CheckApiHR(c_rgApiListAccess, hr, 0x74);
    }
    else if (!Platform::IsWin7() && !dwFlags && FAILED(hr = Platform::PersistCallerColorization(pParams)))
    {
        CheckApiHR(c_rgApiListAccess, hr, 0x74);
    }
    else
    {
        for (int i = 0; i < 7; ++i)
            message.rgdwParams[i] = pParams[i];
        message.dwFlags = dwFlags;
        LONG hrReply;
        hr = g_PortClient.SendRequest(&message, sizeof(message), &hrReply, nullptr, 0);
        if (FAILED(hr))
            CheckApiHR(c_rgApiListAccess, hr, 0x83);
        else if (FAILED(hr = hrReply))
            CheckApiHR(c_rgApiListAccess, hr, 0x85);
    }

    ApiEventStop(ApipSetColorizationColor_Stop, hr);
    return hr;
}

// 0x7FF70F66DD4 DwmGetColorizationColor
// #137: #127's parameters blended (DwmpCalculateColorizationColor); *pfOpaqueBlend is ColorizationOpaqueBlend. Lines
// 0x3E, 0x3F (null), 0x45 (the parameters), 0x4A (the blend). No ETW of its own.
// PORT10: the DWM's parameters on every build, so that applications hear whether OpenDWM's glass is opaque.
HRESULT WINAPI DwmGetColorizationColor(DWORD *pcrColorization, BOOL *pfOpaqueBlend)
{
    HRESULT hr;
    if (!pcrColorization)
    {
        hr = E_INVALIDARG;
        CheckApiHR(c_rgApiListAccess, hr, 0x3E);
        return hr;
    }
    if (!pfOpaqueBlend)
    {
        hr = E_INVALIDARG;
        CheckApiHR(c_rgApiListAccess, hr, 0x3F);
        return hr;
    }

    DWORD dwArgb = 0;
    DWORD rgdwParams[7];
    hr = GetColorizationParameters(rgdwParams, false);
    if (FAILED(hr))
    {
        CheckApiHR(c_rgApiListAccess, hr, 0x45);
        return hr;
    }
    hr = DwmpCalculateColorizationColor(rgdwParams, &dwArgb);
    if (FAILED(hr))
    {
        CheckApiHR(c_rgApiListAccess, hr, 0x4A);
        return hr;
    }
    *pcrColorization = dwArgb;
    *pfOpaqueBlend = rgdwParams[6];
    return hr;
}
