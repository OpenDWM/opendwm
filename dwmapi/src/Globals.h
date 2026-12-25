#pragma once

// docs/Globals.md section 13: process-wide globals that more than one topic uses.

#include <windows.h>

extern HINSTANCE g_hDwmApiInstance;     // 0x7FF70F6E188: the module of CDwmHwndData's in-context WinEvent hook
