#pragma once

// PORT10: where the DWMWindow theme comes from (docs/win10-plan.md, Phase 1; udwm docs/udwm.md section 18).
//
// Two backends, chosen each time the theme is opened with none open:
//   System  the original path: OpenThemeData(nullptr, class) on the session's theme and GetCurrentThemeName.
//           Always used on Windows 7, whose uxtheme exports no file loader (its ordinal 92 is
//           GetBufferedPaintTargetDC).
//   File    a .msstyles loaded through uxtheme's private loader (ordinals 7 GetThemeDefaults, 92 LoaderLoadTheme,
//           16 OpenThemeDataFromFile), bound with GetProcAddress and only on builds whose uxtheme was audited.
//           Windows 10's loader requires an AMAP resource that Windows 7 themes lack, so the file must be ported
//           with tools/win10/port_msstyles.py (the superbuild stages a ported copy). uxtheme itself is never patched.
//
// Settings (Software\Microsoft\Windows\DWM: the user's, UserKeys.h, then HKLM's). When another user's settings come
// into force, dwm.exe checks its theme again (Imports.cpp SetUserKeys) and udwm reloads if it changed:
//   ThemeBackend  REG_DWORD  0 or absent = by OS build, 1 = System, 2 = File (ignored where File is unsupported)
//   ThemeFile     REG_SZ     the .msstyles; default <directory of the process image>\theme\aero.msstyles

#include <windows.h>
#include <uxtheme.h>

namespace ThemeSource
{
enum Backend
{
    BackendAuto = 0,     // only as an argument of SetBackend: no override
    BackendSystem = 1,
    BackendFile = 2,
};

// The backend the settings choose now (SetBackend's, else the registry's, else the OS build's). An open theme keeps the
// one it was opened with.
Backend GetBackend();

// True when the running uxtheme's ordinals 7/16/92 were audited (docs/win10-plan.md section 6).
bool IsFileBackendSupported();

// Opens a theme class. System: OpenThemeData(nullptr, pszClassList). File: loads the theme file on the first open
// and calls OpenThemeDataFromFile(file, nullptr, pszClassList, TRUE). On failure returns nullptr with the last error
// set.
HTHEME OpenTheme(LPCWSTR pszClassList);

// Closes a theme from OpenTheme. File: frees the loaded file after the last theme opened from it is closed.
HRESULT CloseTheme(HTHEME hTheme);

// The .msstyles behind the open theme. System: GetCurrentThemeName(psz, cch, nullptr, 0, nullptr, 0). File: the
// path the file was loaded from.
HRESULT GetThemeFileName(LPWSTR psz, int cch);

// Tests and tools, in place of the settings: SetBackend(BackendAuto) and SetFilePath(nullptr) restore them.
// Call them only while no theme is open.
void SetBackend(Backend backend);
void SetFilePath(LPCWSTR pszPath);
}
