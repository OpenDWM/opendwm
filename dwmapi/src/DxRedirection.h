#pragma once

// docs/Globals.md sections 5 and 9: the DX redirection helpers other files and the tests reach.

#include <windows.h>

extern int g_fEnableRedirectionCurrent;     // 0x7FF70F71080: #130 turned composition on, #129 has not undone it (starts 1)

HRESULT CreateDxBltEvent(HWND const hwnd, HANDLE *phEvent, ULONGLONG *pullId);
HRESULT UpdateDxBltEvent(HWND hwnd, ULONGLONG ullUpdateId, HANDLE *phEvent, ULONGLONG *pullId);
