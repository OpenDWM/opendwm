// PORT10: dumps every DWMWindow theme value udwm and dwm.exe read, through either theme backend
// (src/platform/ThemeSource), so that the File backend on Windows 10 can be diffed against the System backend on
// Windows 7 (docs/win10-plan.md, Phase 1 exit (a) and (b)).
//
// usage: udwm_themeprobe [-o <out.txt>] system            the session's theme (Windows 7: aero)
//        udwm_themeprobe [-o <out.txt>] file [<path>]     a ported .msstyles (default: the ThemeSource lookup)
//
// -o writes the dump to a file instead of stdout: on the VM, run the EXE itself with vmrun's -activeWindow
// -interactive, because Windows 7's OpenThemeData fails with ERROR_NOT_FOUND in a process that is not themed
// (CAppInfo::AppIsThemed), which is what a cmd.exe started by vmrun gives.
//
// Lines starting with '#' describe the run (OS build, backend, file) and differ between machines; every other line
// is a value, so  diff <(grep -v '^#' a.txt) <(grep -v '^#' b.txt)  must be empty. Built with the static CRT so it
// runs on the Windows 7 VM as is.

#include <windows.h>
#include <uxtheme.h>
#include <vssym32.h>
#include <stdio.h>
#include <string.h>

#include "platform/ThemeSource.h"
#include "platform/UserKeys.h"

// For ThemeSource: the probe runs as the user, and has no dwmredir to ask for keys.
LSTATUS UserKeys::Open(bool, const WCHAR *pszSubKey, REGSAM sam, HKEY *phKey)
{
    return RegOpenKeyExW(HKEY_CURRENT_USER, pszSubKey, 0, sam, phKey);
}

namespace
{
// Every part/state is swept, so the dump covers what CTopLevelWindow, CWindowIconic, CRippleEffect and
// CDesktopManager::LoadTheme read without listing them: the DWMWindow parts stop below 100, states below 20.
const int c_cParts = 100;
const int c_cStates = 20;

// DWMWindow integer properties (CTopLevelWindow.cpp, CDesktopManager::LoadTheme).
const int TMT_DWM_OPACITY = 2430;
const int TMT_DWM_2431 = 2431;
const int TMT_DWM_COLORIZATIONALPHA = 2432;

// The stream CBitmapSource::CreateCompressedBitmap reads.
const int c_iStream = 213;

unsigned long long Fnv1a(const BYTE *pb, DWORD cb)
{
    unsigned long long h = 0xCBF29CE484222325ull;
    for (DWORD i = 0; i < cb; i++)
    {
        h ^= pb[i];
        h *= 0x100000001B3ull;
    }
    return h;
}

DWORD GetOsBuild()
{
    typedef LONG(WINAPI * PFN)(RTL_OSVERSIONINFOW *);
    PFN pfn = (PFN)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion");
    RTL_OSVERSIONINFOW vi = {};
    vi.dwOSVersionInfoSize = sizeof(vi);
    return pfn && pfn(&vi) >= 0 ? vi.dwBuildNumber : 0;
}

void Dump(HTHEME hTheme, HMODULE hModule)
{
    for (int part = 0; part < c_cParts; part++)
    for (int state = 0; state < c_cStates; state++)
    {
        static const int rgInts[] = {TMT_DWM_OPACITY, TMT_DWM_2431, TMT_DWM_COLORIZATIONALPHA};
        for (int prop : rgInts)
        {
            int value;
            if (SUCCEEDED(GetThemeInt(hTheme, part, state, prop, &value)))
                printf("int     %3d %2d %4d = %d\n", part, state, prop, value);
        }
        RECT rc;
        if (SUCCEEDED(GetThemeRect(hTheme, part, state, TMT_ATLASRECT, &rc)))
            printf("rect    %3d %2d %4d = %ld %ld %ld %ld\n", part, state, TMT_ATLASRECT, rc.left, rc.top, rc.right,
                   rc.bottom);
        static const int rgMargins[] = {TMT_SIZINGMARGINS, TMT_CONTENTMARGINS};
        for (int prop : rgMargins)
        {
            MARGINS m;
            if (SUCCEEDED(GetThemeMargins(hTheme, nullptr, part, state, prop, nullptr, &m)))
                printf("margins %3d %2d %4d = %d %d %d %d\n", part, state, prop, m.cxLeftWidth, m.cxRightWidth,
                       m.cyTopHeight, m.cyBottomHeight);
        }
        COLORREF cr;
        if (SUCCEEDED(GetThemeColor(hTheme, part, state, TMT_TEXTCOLOR, &cr)))
            printf("color   %3d %2d %4d = 0x%06lX\n", part, state, TMT_TEXTCOLOR, cr);
    }

    void *pv = nullptr;
    DWORD cb = 0;
    HRESULT hr = GetThemeStream(hTheme, 0, 0, c_iStream, &pv, &cb, hModule);
    if (SUCCEEDED(hr))
        printf("stream    0  0  %3d = %lu bytes, fnv1a %016llX\n", c_iStream, cb, Fnv1a((const BYTE *)pv, cb));
    else
        printf("stream    0  0  %3d = failed 0x%08lX\n", c_iStream, hr);
}
}

int wmain(int argc, wchar_t **argv)
{
    if (argc >= 3 && wcscmp(argv[1], L"-o") == 0)
    {
        FILE *pf = nullptr;
        if (_wfreopen_s(&pf, argv[2], L"w", stdout) != 0)
            return 2;
        argc -= 2;
        argv += 2;
    }
    if (argc < 2 || (wcscmp(argv[1], L"system") != 0 && wcscmp(argv[1], L"file") != 0))
    {
        printf("usage: udwm_themeprobe [-o <out.txt>] system | file [<path.msstyles>]\n");
        return 2;
    }
    bool fFile = wcscmp(argv[1], L"file") == 0;
    ThemeSource::SetBackend(fFile ? ThemeSource::BackendFile : ThemeSource::BackendSystem);
    if (fFile && argc > 2)
    {
        WCHAR szFull[MAX_PATH];
        if (!GetFullPathNameW(argv[2], MAX_PATH, szFull, nullptr))
            return 2;
        ThemeSource::SetFilePath(szFull);
    }

    // Windows 7 themes a process only once user32 has initialized uxtheme's UserApiHook (CAppInfo::AppIsThemed:
    // g_eThemeHookState == HS_INITIALIZED), which happens around the first window. Until then IsAppThemed is FALSE
    // and OpenThemeData fails with ERROR_NOT_FOUND. dwm.exe has windows; a console probe makes one.
    HWND hwnd = CreateWindowExW(0, L"STATIC", L"themeprobe", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, nullptr, nullptr);
    MSG msg;
    while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
        DispatchMessageW(&msg);
    printf("# os build %lu, backend %s, file backend supported: %s\n", GetOsBuild(), fFile ? "file" : "system",
           ThemeSource::IsFileBackendSupported() ? "yes" : "no");
    {
        // Why a System open might fail: no theme for this process, or a theme without DWMWindow.
        WCHAR szName[MAX_PATH] = L"";
        HRESULT hrName = GetCurrentThemeName(szName, MAX_PATH, nullptr, 0, nullptr, 0);
        HTHEME hButton = OpenThemeData(nullptr, L"BUTTON");
        DWORD dwButtonError = GetLastError();
        printf("# IsThemeActive %d, IsAppThemed %d, GetThemeAppProperties 0x%lX, current theme 0x%08lX %ls, "
               "OpenThemeData(BUTTON) %s 0x%08lX\n", IsThemeActive(), IsAppThemed(), GetThemeAppProperties(), hrName,
               szName, hButton ? "ok" : "failed", hButton ? 0 : dwButtonError);
        if (hButton)
            CloseThemeData(hButton);
    }
    HTHEME hTheme = ThemeSource::OpenTheme(L"DWMWindow");
    if (!hTheme)
    {
        printf("# OpenTheme(DWMWindow) failed, last error 0x%08lX\n", GetLastError());
        return 1;
    }
    WCHAR szFile[MAX_PATH];
    HRESULT hr = ThemeSource::GetThemeFileName(szFile, MAX_PATH);
    if (FAILED(hr))
    {
        printf("# GetThemeFileName failed 0x%08lX\n", hr);
        ThemeSource::CloseTheme(hTheme);
        return 1;
    }
    printf("# theme file %ls\n", szFile);
    HMODULE hModule = LoadLibraryExW(szFile, nullptr, LOAD_LIBRARY_AS_DATAFILE);
    if (!hModule)
        printf("# LoadLibraryExW failed %lu\n", GetLastError());

    Dump(hTheme, hModule);

    if (hModule)
        FreeLibrary(hModule);
    ThemeSource::CloseTheme(hTheme);
    if (hwnd)
        DestroyWindow(hwnd);
    return 0;
}
