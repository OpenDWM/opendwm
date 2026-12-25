#pragma once

// PORT10: the user's DWM settings keys (docs/win10-plan.md section 6, "the user's settings"). Not in the original.
//
// On Windows 7 the DWM runs as the user and reads its settings from HKEY_CURRENT_USER. From Windows 10 on it runs as
// DWM-n, whose HKEY_CURRENT_USER is HKU\.DEFAULT, and winlogon (dwminit) hands it the signed-in user's
// Software\Microsoft\Windows\DWM key and Software\Policies\Microsoft\Windows\DWM key as open handles, at sign-in and
// whenever the DWM starts in a signed-in session; they are to be closed at sign-out. 10240's dwm.exe keeps them in its
// CSettingsManager (0x1400067F0), which its udwm reads through.
//
// Here dwmredir keeps them, because dwm.exe and udwm both have it loaded: dwm.exe sets them, and each module asks for
// a key when it reads a setting. Two exports the original does not have (dwmredir.def, ordinals 15 and 16), plain C
// names. Nobody sets a key on Windows 7, so every read there stays the original's read of HKEY_CURRENT_USER.

#include <windows.h>

extern "C" {
// The keys become dwmredir's: it closes the ones it had, and these at the next call. Null: none (no user signed in).
void DwmRedirectionManagerSetUserKeys(HKEY hkeyPreferences, HKEY hkeyPolicies);

// A duplicate of the preferences key (or the policy key), which the caller closes with RegCloseKey. FALSE when there is
// none. A duplicate, so that a reader on another thread never holds a key that sign-out closes under it.
BOOL DwmRedirectionManagerOpenUserKey(BOOL fPolicy, HKEY *phKey);
}
