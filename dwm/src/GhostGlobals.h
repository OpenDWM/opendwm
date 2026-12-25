#pragma once

// docs/Globals.md sections 5 and 6: the free functions of the ghost classes and the WER exchange.

#include "LpcTypes.h"

struct GHOSTMSG;

DWORD WINAPI SuperclassGhostsThreadProc(void *pvWndProc);
DWORD SuperclassGhosts(void *pvWndProc);
HRESULT ProcessNameFromPid(DWORD dwProcessId, WCHAR *pszName);
BOOL GetDesktopName(HANDLE hDesktop, void **ppvName);
HBITMAP CreateAlphaBitmap(LONG cx, LONG cy);
BOOL GetExtendedClientRect(HWND hWnd, DWORD dwStyle, DWORD dwExStyle, RECT *prc);
BOOL Cached_WinSqmIsOptedIn();
BOOL IsStartButtonWindow(HWND hWnd);
BOOL IsTrayWindow(HWND hWnd);
DWORD WINAPI GhostLPCThreadProc(void *pvParameter);
BOOL ReplyToSyncGhostMsg(GHOSTMSG *pMsg);
BOOL IsWindowRectGreaterOrEqualToWorkArea(HWND hWnd);
HRESULT ReportHangInternal(HWND hWnd, DWORD dwFlags, const WCHAR *pszReserved);
NTSTATUS CancelHangReporting(DWORD dwProcessId);

extern int g_nSqmOptedIn;       // 0x10001A154 -1: not asked yet
