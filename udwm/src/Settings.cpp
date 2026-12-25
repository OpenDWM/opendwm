// Globals.md sections 9 and 10: registry, licensing and system-settings helpers.

#include "Globals.h"
#include "platform/UserKeys.h"
#include <slpublic.h>

extern "C" BOOLEAN NTAPI WinSqmIsOptedIn();

static const WCHAR c_szDwmKey[] = L"Software\\Microsoft\\Windows\\DWM";
static const WCHAR c_szDwmPolicyKey[] = L"Software\\Policies\\Microsoft\\Windows\\DWM";

// 0x7FF72FB89D0 DwmRegGetDword
// The value is zeroed on failure (RRF_ZEROONFAILURE).
LSTATUS DwmRegGetDword(HKEY hKey, const WCHAR *subKey, const WCHAR *value, DWORD *pData)
{
    DWORD cb = sizeof(DWORD);
    return RegGetValueW(hKey, subKey, value, RRF_RT_REG_DWORD | RRF_ZEROONFAILURE, nullptr, pData, &cb);
}

// 0x7FF72FB897C DwmRegGetPreferenceDword
// HKCU, then HKLM Software\Microsoft\Windows\DWM. The binary ignores the name and always reads
// ColorizationMaxPowerOpaqueBlend (its only caller's value).
LSTATUS DwmRegGetPreferenceDword(const WCHAR *value, DWORD *pData)
{
    // PORT10: the user's key (platform/UserKeys.h); on Windows 7, DwmRegGetDword(HKEY_CURRENT_USER, ...) as it was.
    LSTATUS status = UserKeys::GetDword(false, c_szDwmKey, value, RRF_RT_REG_DWORD | RRF_ZEROONFAILURE, pData);
    if (status != ERROR_SUCCESS)
        status = DwmRegGetDword(HKEY_LOCAL_MACHINE, c_szDwmKey, value, pData);
    return status;
}

// 0x7FF72FE032C DwmRegGetPolicyDword
// HKLM, then HKCU Software\Policies\Microsoft\Windows\DWM.
LSTATUS DwmRegGetPolicyDword(const WCHAR *value, DWORD *pData)
{
    LSTATUS status = DwmRegGetDword(HKEY_LOCAL_MACHINE, c_szDwmPolicyKey, value, pData);
    if (status != ERROR_SUCCESS)
        status = UserKeys::GetDword(true, c_szDwmPolicyKey, value, RRF_RT_REG_DWORD | RRF_ZEROONFAILURE, pData);    // PORT10
    return status;
}

// 0x7FF72FE0290 DwmRegSetDword
// The binary ignores the key, subkey and value name and always writes HKCU\...\DWM
// ColorizationMaxPowerOpaqueBlend (its only caller's arguments).
LSTATUS DwmRegSetDword(HKEY hKey, const WCHAR *subKey, const WCHAR *value, DWORD data)
{
    HKEY hSubKey = nullptr;
    LSTATUS status = RegCreateKeyExW(hKey, subKey, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &hSubKey, nullptr);
    if (status == ERROR_SUCCESS)
        status = RegSetValueExW(hSubKey, value, 0, REG_DWORD, (const BYTE *)&data, sizeof(data));
    if (hSubKey)
        RegCloseKey(hSubKey);
    return status;
}

// 0x7FF72FD1EA8 ConvertHexStringToInt
// Parses leading hex digits; returns whether any were consumed.
bool ConvertHexStringToInt(const WCHAR *psz, int *pValue)
{
    const WCHAR *pszStart = psz;
    int value = 0;
    for (;;)
    {
        WCHAR ch = *psz;
        if (ch >= L'0' && ch <= L'9')
        {
            value = value * 16 + (ch - L'0');
        }
        else
        {
            if (ch >= L'a')
                ch -= 32;
            if ((UINT)ch - L'A' > 5)
                break;
            value = value * 16 + (ch - L'A' + 10);
        }
        psz = CharNextW(psz);
    }
    *pValue = value;
    return psz != pszStart;
}

struct MirrorLangSearch
{
    LANGID langId;
    bool fFound;
};

// 0x7FF72FD1F34 Mirror_EnumUILanguagesProc
static BOOL CALLBACK Mirror_EnumUILanguagesProc(LPWSTR pszLanguage, LONG_PTR lParam)
{
    MirrorLangSearch *pSearch = (MirrorLangSearch *)lParam;
    int value = 0;
    ConvertHexStringToInt(pszLanguage, &value);
    if ((LANGID)value == pSearch->langId)
    {
        pSearch->fFound = true;
        return FALSE;
    }
    return TRUE;
}

// 0x7FF72FD1F7C Mirror_IsUILanguageInstalled
static bool Mirror_IsUILanguageInstalled(LANGID langId)
{
    MirrorLangSearch search = { langId, false };
    EnumUILanguagesW(Mirror_EnumUILanguagesProc, 0, (LONG_PTR)&search);
    return search.fFound;
}

// 0x7FF72FD1FBC IsBiDiLocalizedSystemEx
// True when the user's UI language is a right-to-left script and installed. Cached (1 = yes, 2 = no). The
// binary never writes pLangId (every caller passes NULL); it is filled here when given.
bool IsBiDiLocalizedSystemEx(LANGID *pLangId)
{
    static volatile LONG s_lResult;
    static LANGID s_langId;

    if (!s_lResult)
    {
        bool fBiDi = false;
        s_langId = GetUserDefaultUILanguage();
        WCHAR fontSignature[16];
        if (s_langId && GetLocaleInfoW(s_langId, LOCALE_FONTSIGNATURE, fontSignature, ARRAYSIZE(fontSignature))
            && (fontSignature[7] & 0x0800))
            fBiDi = Mirror_IsUILanguageInstalled(s_langId);
        InterlockedExchange(&s_lResult, 2 - fBiDi);
    }

    if (s_lResult == 1 && pLangId)
        *pLangId = s_langId;
    return s_lResult == 1;
}

// 0x7FF72FB6CD4 DwmGetPriorityClass
DWORD DwmGetPriorityClass()
{
    return HIGH_PRIORITY_CLASS;
}

// 0x7FF72FE0390 DwmGetIdealIconicThumbnailSize
// 200x200 at 96 DPI, scaled to the screen DPI, then reshaped to the work area's aspect ratio.
BOOL DwmGetIdealIconicThumbnailSize(SIZE *pSize)
{
    pSize->cx = 200;
    pSize->cy = 200;

    HDC hdc = GetDC(nullptr);
    if (!hdc)
        return FALSE;
    int dpiX = GetDeviceCaps(hdc, LOGPIXELSX);
    int dpiY = GetDeviceCaps(hdc, LOGPIXELSY);
    ReleaseDC(nullptr, hdc);

    pSize->cx = MulDiv(dpiX, pSize->cx, 96);
    pSize->cy = MulDiv(dpiY, pSize->cy, 96);

    RECT rcWork;
    if (!SystemParametersInfoW(SPI_GETWORKAREA, 0, &rcWork, 0))
        return FALSE;

    int cxWork = rcWork.right - rcWork.left;
    int cyWork = rcWork.bottom - rcWork.top;
    if (cxWork < 0)
        cxWork = 0;
    if (cyWork < 0)
        cyWork = 0;

    if (pSize->cx * cyWork >= pSize->cy * cxWork)
        pSize->cx = MulDiv(cxWork, pSize->cy, cyWork);
    else
        pSize->cy = MulDiv(cyWork, pSize->cx, cxWork);
    return TRUE;
}

// 0x7FF72FA3230 WinSqmIsOptedIn_CachedInDwm
bool WinSqmIsOptedIn_CachedInDwm()
{
    static bool s_fValid;
    static bool s_fOptedIn;

    if (!s_fValid)
    {
        BOOLEAN fOptedIn = WinSqmIsOptedIn();
        s_fValid = true;
        s_fOptedIn = fOptedIn != 0;
    }
    return s_fOptedIn;
}

// 0x7FF72FBAA50 SLGetHelper
// True when the licensing policy value exists and is non-zero.
bool SLGetHelper(const WCHAR *name)
{
    DWORD value = 0;
    if (SUCCEEDED(SLGetWindowsInformationDWORD(name, &value)))
        return value != 0;
    return false;
}

// 0x7FF72FA6ADC GetWindowThemeAttributes
DWORD GetWindowThemeAttributes(HWND const hwnd)
{
    return (DWORD)(ULONG_PTR)GetPropW(hwnd, MAKEINTATOM(0xA914));
}

// 0x7FF72FC17EC GetWindowMDIOwner
HWND GetWindowMDIOwner(HWND const hwnd)
{
    return (HWND)GetPropW(hwnd, MAKEINTATOM(0xA91B));
}
