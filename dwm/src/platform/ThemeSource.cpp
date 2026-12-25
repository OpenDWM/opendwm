// PORT10: the theme source (ThemeSource.h). Not part of the original dwm.exe: no address comments. udwm's
// src/platform/ThemeSource.cpp opens the same file the same way: a change to how goes into both.
//
// The File backend follows the explorer7 project's explorerwrapper/ThemeManager.cpp. Signatures and the UXTHEMEFILE
// layout are checked against 10240's uxtheme (docs/win10-plan.md section 6, Q6).

#include "platform/ThemeSource.h"

#include "platform/Platform.h"
#include "platform/UserKeys.h"

#include <stddef.h>
#include <wchar.h>

namespace
{
// uxtheme's CUxThemeFile: what OpenThemeDataFromFile reads. "thmfile", the two mapped sections, "end".
struct UXTHEMEFILE
{
    char szHead[7];
    void *pvSharableSection;
    HANDLE hSharableSection;
    void *pvNonSharableSection;
    HANDLE hNonSharableSection;
    char szTail[3];
};
static_assert(offsetof(UXTHEMEFILE, pvSharableSection) == 0x08, "UXTHEMEFILE layout");
static_assert(offsetof(UXTHEMEFILE, hNonSharableSection) == 0x20, "UXTHEMEFILE layout");
static_assert(offsetof(UXTHEMEFILE, szTail) == 0x28, "UXTHEMEFILE layout");

// uxtheme ordinal 7.
typedef HRESULT(WINAPI *PFN_GetThemeDefaults)(LPCWSTR pszThemeFileName, LPWSTR pszColorName, DWORD cchColorName,
                                               LPWSTR pszSizeName, DWORD cchSizeName);
// uxtheme ordinal 92, the 16-parameter form of builds below 20000.
typedef HRESULT(WINAPI *PFN_LoaderLoadTheme)(HANDLE hThemeFile, HINSTANCE hThemeLibrary, LPCWSTR pszThemeFileName,
                                              LPCWSTR pszColorParam, LPCWSTR pszSizeParam, HANDLE *phSharableSection,
                                              LPWSTR pszSharableSectionName, int cchSharableSectionName,
                                              HANDLE *phNonSharableSection, LPWSTR pszNonSharableSectionName,
                                              int cchNonSharableSectionName, void *pfnCustomLoadHandler,
                                              HANDLE *phReuseSection, int iCurrentScreenPpi, WORD wCurrentLangID,
                                              BOOL fGlobalTheme);
// uxtheme ordinal 16. The last parameter is fClient: OpenThemeData opens client themes, so pass TRUE.
typedef HTHEME(WINAPI *PFN_OpenThemeDataFromFile)(UXTHEMEFILE *pThemeFile, HWND hwnd, LPCWSTR pszClassList,
                                                   BOOL fClient);

const WCHAR c_szSettingsKey[] = L"Software\\Microsoft\\Windows\\DWM";
const WCHAR c_szDefaultFile[] = L"\\theme\\aero.msstyles";

// What identifies a theme file version: its path, size and last write time.
struct FileStamp
{
    WCHAR szPath[MAX_PATH];
    DWORD nFileSizeLow;
    DWORD nFileSizeHigh;
    FILETIME ftLastWriteTime;
};

ThemeSource::Backend s_backendOverride = ThemeSource::BackendAuto;     // SetBackend's (Auto: none)
ThemeSource::Backend s_backend = ThemeSource::BackendAuto;     // of the last open (Auto: none yet)
bool s_fPathOverride;
WCHAR s_szPathOverride[MAX_PATH];

bool s_fBound;
PFN_GetThemeDefaults s_pfnGetThemeDefaults;
PFN_LoaderLoadTheme s_pfnLoaderLoadTheme;
PFN_OpenThemeDataFromFile s_pfnOpenThemeDataFromFile;

UXTHEMEFILE s_file;
UINT s_cOpen;                   // themes open, all from s_backend
WCHAR s_szFile[MAX_PATH];       // the path s_file was loaded from
FileStamp s_stampLoaded;        // the file of the last successful load (szPath empty: none yet)

// Builds whose uxtheme ordinals 7/16/92 are GetThemeDefaults, OpenThemeDataFromFile and LoaderLoadTheme (16
// parameters), checked against the PDB: 10240 (10.0.10240.16384) and the 19041 family (10.0.19041.4529).
bool IsAuditedBuild(DWORD build)
{
    return build == 10240 || (build >= 19041 && build <= 19045);
}

bool CopyString(LPWSTR pszDst, size_t cchDst, LPCWSTR pszSrc)
{
    for (size_t i = 0; i < cchDst; i++)
    {
        pszDst[i] = pszSrc[i];
        if (!pszSrc[i])
            return true;
    }
    if (cchDst)
        pszDst[0] = L'\0';
    return false;
}

bool BindFileBackend()
{
    if (s_fBound)
        return s_pfnGetThemeDefaults && s_pfnLoaderLoadTheme && s_pfnOpenThemeDataFromFile;
    s_fBound = true;
    HMODULE hUxTheme = GetModuleHandleW(L"uxtheme.dll");
    if (!hUxTheme)
        return false;
    s_pfnGetThemeDefaults = (PFN_GetThemeDefaults)GetProcAddress(hUxTheme, MAKEINTRESOURCEA(7));
    s_pfnLoaderLoadTheme = (PFN_LoaderLoadTheme)GetProcAddress(hUxTheme, MAKEINTRESOURCEA(92));
    s_pfnOpenThemeDataFromFile = (PFN_OpenThemeDataFromFile)GetProcAddress(hUxTheme, MAKEINTRESOURCEA(16));
    return BindFileBackend();
}

// A setting: the user's value, else the machine's, as the DWM's other preferences (DwmRegGetPreferenceDword).
bool ReadSetting(LPCWSTR pszValue, DWORD dwFlags, void *pvData, DWORD cbData)
{
    DWORD cb = cbData;
    HKEY hKey = nullptr;
    if (UserKeys::Open(false, c_szSettingsKey, KEY_QUERY_VALUE, &hKey) == ERROR_SUCCESS)
    {
        LSTATUS status = RegGetValueW(hKey, nullptr, pszValue, dwFlags, nullptr, pvData, &cb);
        RegCloseKey(hKey);
        if (status == ERROR_SUCCESS)
            return true;
        cb = cbData;
    }
    return RegGetValueW(HKEY_LOCAL_MACHINE, c_szSettingsKey, pszValue, dwFlags, nullptr, pvData, &cb) == ERROR_SUCCESS;
}

// The configured theme file: the override, else the ThemeFile setting, else <image directory>\theme\aero.msstyles.
bool ResolvePath(LPWSTR psz, DWORD cch)
{
    if (s_fPathOverride)
        return CopyString(psz, cch, s_szPathOverride);

    if (ReadSetting(L"ThemeFile", RRF_RT_REG_SZ, psz, cch * sizeof(WCHAR)) && psz[0])
        return true;

    DWORD cchImage = cch;
    if (!QueryFullProcessImageNameW(GetCurrentProcess(), 0, psz, &cchImage))
        return false;
    WCHAR *pszSlash = wcsrchr(psz, L'\\');
    if (!pszSlash)
        return false;
    return CopyString(pszSlash, cch - (pszSlash - psz), c_szDefaultFile);
}

// The stamp of the configured file now. A missing file has an empty-size stamp with its path.
void GetStamp(FileStamp *pStamp)
{
    ZeroMemory(pStamp, sizeof(*pStamp));
    if (!BindFileBackend() || !ResolvePath(pStamp->szPath, MAX_PATH))
        return;
    WIN32_FILE_ATTRIBUTE_DATA data;
    if (GetFileAttributesExW(pStamp->szPath, GetFileExInfoStandard, &data))
    {
        pStamp->nFileSizeLow = data.nFileSizeLow;
        pStamp->nFileSizeHigh = data.nFileSizeHigh;
        pStamp->ftLastWriteTime = data.ftLastWriteTime;
    }
}

void FreeFile()
{
    if (s_file.pvSharableSection)
        UnmapViewOfFile(s_file.pvSharableSection);
    if (s_file.pvNonSharableSection)
        UnmapViewOfFile(s_file.pvNonSharableSection);
    if (s_file.hSharableSection)
        CloseHandle(s_file.hSharableSection);
    if (s_file.hNonSharableSection)
        CloseHandle(s_file.hNonSharableSection);
    s_file = UXTHEMEFILE();
    s_szFile[0] = L'\0';
}

HRESULT LoadFile()
{
    if (!BindFileBackend())
        return HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND);
    FileStamp stamp;
    GetStamp(&stamp);
    if (!stamp.szPath[0] || !CopyString(s_szFile, MAX_PATH, stamp.szPath))
        return HRESULT_FROM_WIN32(ERROR_PATH_NOT_FOUND);

    WCHAR szColor[MAX_PATH];
    WCHAR szSize[MAX_PATH];
    HRESULT hr = s_pfnGetThemeDefaults(s_szFile, szColor, MAX_PATH, szSize, MAX_PATH);
    if (FAILED(hr))
    {
        FreeFile();
        return hr;
    }

    HANDLE hSharable = nullptr;
    HANDLE hNonSharable = nullptr;
    hr = s_pfnLoaderLoadTheme(nullptr, nullptr, s_szFile, szColor, szSize, &hSharable, nullptr, 0, &hNonSharable,
                              nullptr, 0, nullptr, nullptr, 0, 0, FALSE);
    if (FAILED(hr))
    {
        FreeFile();
        return hr;
    }

    memcpy(s_file.szHead, "thmfile", sizeof(s_file.szHead));
    memcpy(s_file.szTail, "end", sizeof(s_file.szTail));
    s_file.hSharableSection = hSharable;
    s_file.hNonSharableSection = hNonSharable;
    s_file.pvSharableSection = MapViewOfFile(hSharable, FILE_MAP_READ, 0, 0, 0);
    s_file.pvNonSharableSection = MapViewOfFile(hNonSharable, FILE_MAP_READ, 0, 0, 0);
    if (!s_file.pvSharableSection || !s_file.pvNonSharableSection)
    {
        hr = HRESULT_FROM_WIN32(GetLastError());
        FreeFile();
        return FAILED(hr) ? hr : E_FAIL;
    }
    s_stampLoaded = stamp;
    return S_OK;
}
}

namespace ThemeSource
{
bool IsFileBackendSupported()
{
    return IsAuditedBuild(Platform::GetRealOsBuild());
}

Backend GetBackend()
{
    if (s_backendOverride != BackendAuto)
        return s_backendOverride;
    if (!IsFileBackendSupported())
        return BackendSystem;
    // Windows 10: the system theme is Windows 10's, so the default is the file.
    DWORD dwBackend = BackendAuto;
    return ReadSetting(L"ThemeBackend", RRF_RT_REG_DWORD, &dwBackend, sizeof(dwBackend)) && dwBackend == BackendSystem
               ? BackendSystem : BackendFile;
}

HTHEME OpenTheme(LPCWSTR pszClassList)
{
    if (s_cOpen == 0)
        s_backend = GetBackend();
    if (s_backend == BackendSystem)
    {
        HTHEME hThemeSystem = OpenThemeData(nullptr, pszClassList);
        if (hThemeSystem)
            ++s_cOpen;
        return hThemeSystem;
    }

    if (s_cOpen == 0)
    {
        HRESULT hr = LoadFile();
        if (FAILED(hr))
        {
            SetLastError((DWORD)hr);
            return nullptr;
        }
    }
    HTHEME hTheme = s_pfnOpenThemeDataFromFile(&s_file, nullptr, pszClassList, TRUE);
    if (hTheme)
    {
        ++s_cOpen;
    }
    else if (s_cOpen == 0)
    {
        DWORD dwError = GetLastError();
        FreeFile();
        SetLastError(dwError ? dwError : ERROR_NOT_FOUND);
    }
    return hTheme;
}

HRESULT CloseTheme(HTHEME hTheme)
{
    HRESULT hr = CloseThemeData(hTheme);
    // The file must outlive every theme opened from it (explorer7's "delay free").
    if (s_cOpen != 0 && --s_cOpen == 0 && s_backend == BackendFile)
        FreeFile();
    return hr;
}

bool IsThemeChangeOurs()
{
    Backend backend = GetBackend();
    if (backend == BackendSystem || backend != s_backend)
        return true;
    FileStamp stamp;
    GetStamp(&stamp);
    return _wcsicmp(stamp.szPath, s_stampLoaded.szPath) != 0 || stamp.nFileSizeLow != s_stampLoaded.nFileSizeLow ||
           stamp.nFileSizeHigh != s_stampLoaded.nFileSizeHigh ||
           CompareFileTime(&stamp.ftLastWriteTime, &s_stampLoaded.ftLastWriteTime) != 0;
}

void SetBackend(Backend backend)
{
    s_backendOverride = backend;
}

void SetFilePath(LPCWSTR pszPath)
{
    s_fPathOverride = pszPath != nullptr && CopyString(s_szPathOverride, MAX_PATH, pszPath);
}
}
