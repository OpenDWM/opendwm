#pragma once

// docs/CSystrayNotification.md: a tray icon with a balloon. CDwmAppHost::s_hWndNotify gets WM_USER for each.

#include <windows.h>

class CSystrayNotification
{
public:
    void RemoveNotification(UINT uId);
    bool Clicked(UINT uMessage);
    bool TimedOut(UINT uMessage);

    virtual bool OwnsIconId(UINT uId) = 0;

    static HINSTANCE s_hInstance;   // 0x10001A218
    static HWND s_hwndParent;       // 0x10001A220

protected:
    void ShowNotification(UINT uId, const WCHAR *pszIcon, DWORD dwTip, DWORD dwInfoTitle, DWORD dwInfo);
};
static_assert(sizeof(CSystrayNotification) == 8, "CSystrayNotification layout");
