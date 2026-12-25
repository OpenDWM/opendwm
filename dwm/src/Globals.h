#pragma once

// docs/Globals.md section 4: registry readers and writers, the strsafe functions the original has as local copies,
// colorization parameters. The other free functions are in Instrumentation.h, Etw.h and WPF.h.

#include <windows.h>

// DWM_COLORIZATION_PARAMS: the seven values under Software\Microsoft\Windows\DWM, in their order in the structure.
struct DWM_COLORIZATION_PARAMS
{
    DWORD clrColor;                     // ColorizationColor
    DWORD clrAfterGlow;                 // ColorizationAfterglow
    DWORD nIntensity;                   // ColorizationColorBalance
    DWORD clrAfterGlowBalance;          // ColorizationAfterglowBalance
    DWORD clrBlurBalance;               // ColorizationBlurBalance
    DWORD clrGlassReflectionIntensity;  // ColorizationGlassReflectionIntensity
    DWORD fOpaque;                      // ColorizationOpaqueBlend
};
static_assert(sizeof(DWM_COLORIZATION_PARAMS) == 0x1C, "DWM_COLORIZATION_PARAMS layout");

extern const WCHAR c_szDwmRegistryKey[];    // Software\Microsoft\Windows\DWM

LSTATUS DwmRegGetDword(HKEY hKey, const WCHAR *pszSubKey, const WCHAR *pszValue, DWORD *pdwData);
LSTATUS DwmRegGetPreferenceDword(const WCHAR *pszValue, DWORD *pdwData);
LSTATUS DwmRegSetDword(HKEY hKey, const WCHAR *pszSubKey, const WCHAR *pszValue, DWORD dwData);
bool RegGetDword(HKEY hKey, const WCHAR *const pszValue, DWORD *pdwData);
bool RegGetHKLMDword(const WCHAR *const pszSubKey, const WCHAR *const pszValue, DWORD *pdwData);
HRESULT DwmpLoadColorizationParameter(HKEY hKey, const WCHAR *pszValue, DWORD *pdwData);
HRESULT DwmpReadColorizationParameters(DWM_COLORIZATION_PARAMS *pParams);

HRESULT StringCchCatW(WCHAR *pszDest, SIZE_T cchDest, const WCHAR *pszSrc);
HRESULT StringCchCopyW(WCHAR *pszDest, SIZE_T cchDest, const WCHAR *pszSrc);
HRESULT StringCchPrintfW(WCHAR *pszDest, SIZE_T cchDest, const WCHAR *pszFormat, ...);

// OpenDWM: pszName in dwm.exe's folder, or an error when the path does not fit (pszPath is then empty).
HRESULT BesideExe(const WCHAR *pszName, WCHAR *pszPath, DWORD cchPath);

DWORD DwmGetThreadPriority();
bool WinSqmIsOptedIn_CachedInDwm();
extern bool g_fSqmOptInCached;      // 0x10001A151
extern bool g_fSqmOptedIn;          // 0x10001A150

void HandleGhostMsg(struct PORT_MESSAGE *pMsg, BOOL fSync);

// The two help topics of the UI: the link and the SQM topic that goes with it.
extern const WCHAR c_szWhySomeVisualLink[];
extern const WCHAR c_szWhySomeVisualTopic[];
extern const WCHAR c_szHowToDecideLink[];
extern const WCHAR c_szHowToDecideTopic[];

void InvokeHelpTopic(const WCHAR *pszLink, const WCHAR *pszTopic);
