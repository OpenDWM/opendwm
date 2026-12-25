#include "CSystrayNotification.h"

#include <shellapi.h>
#include <string.h>

HINSTANCE CSystrayNotification::s_hInstance;
HWND CSystrayNotification::s_hwndParent;

// 0x1000078AC CSystrayNotification::ShowNotification
void CSystrayNotification::ShowNotification(UINT uId, const WCHAR *pszIcon, DWORD dwTip, DWORD dwInfoTitle, DWORD dwInfo)
{
    NOTIFYICONDATAW data;
    memset(&data, 0, sizeof(data));
    data.cbSize = sizeof(data);
    data.hWnd = s_hwndParent;
    data.uID = uId;
    data.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP | NIF_INFO;
    data.uCallbackMessage = WM_USER;
    data.hIcon = LoadIconW(nullptr, pszIcon);
    data.uTimeout = 60000;
    data.dwInfoFlags = (pszIcon == IDI_WARNING ? NIIF_WARNING : NIIF_INFO) | NIIF_LARGE_ICON;
    if (LoadStringW(s_hInstance, dwTip, data.szTip, ARRAYSIZE(data.szTip)) &&
        LoadStringW(s_hInstance, dwInfoTitle, data.szInfoTitle, ARRAYSIZE(data.szInfoTitle)) &&
        LoadStringW(s_hInstance, dwInfo, data.szInfo, ARRAYSIZE(data.szInfo)))
    {
        Shell_NotifyIconW(NIM_ADD, &data);
    }
}

// 0x10000F224 CSystrayNotification::RemoveNotification
void CSystrayNotification::RemoveNotification(UINT uId)
{
    NOTIFYICONDATAW data;
    memset(&data, 0, sizeof(data));
    data.hWnd = s_hwndParent;
    data.cbSize = sizeof(data);
    data.uID = uId;
    Shell_NotifyIconW(NIM_DELETE, &data);
}

// 0x10000F29C CSystrayNotification::Clicked
bool CSystrayNotification::Clicked(UINT uMessage)
{
    return uMessage == WM_LBUTTONDOWN || uMessage == WM_LBUTTONDBLCLK || uMessage == NIN_SELECT || uMessage == NIN_KEYSELECT ||
           uMessage == NIN_BALLOONUSERCLICK;
}

// 0x10000F2D0 CSystrayNotification::TimedOut
bool CSystrayNotification::TimedOut(UINT uMessage)
{
    return uMessage == NIN_BALLOONTIMEOUT;
}
