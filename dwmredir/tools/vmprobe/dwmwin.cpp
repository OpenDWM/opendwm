// dwmwin: the window driver of layer 6's Windows 7 session (docs/plan.md, layer 6). Runs in the guest's session.
//   dwmwin <stage> <hold ms>
// Each stage builds a fixed scene of windows, does what its name says to them, then holds still for <hold ms> so that the host can
// take a screenshot, and closes everything. Every step goes to C:\dwm_test\dwmwin.txt. The scenes are the same on every run: same
// places, sizes, colours and text, so screenshots of the genuine dwmredir and ours can be compared pixel for pixel.
//   basic     three overlapping windows: moved, sized, maximized and restored, minimized and restored
//   layered   per-pixel alpha (UpdateLayeredWindow), constant alpha, a colour key, a window region, a region on a layered window
//   tree      child controls, a child window with a region of its own, an owned window, a tooltip, a menu
//   churn     n windows created, sized, regioned and destroyed, for handle counts: dwmwin churn <hold ms> <n>
// Built by build_dwmwin.cmd, with the static CRT, for Windows 7.

#include <windows.h>
#include <commctrl.h>
#include <stdio.h>
#include <stdlib.h>

namespace
{
    FILE *s_pf;
    HINSTANCE s_hInstance;

    void Log(const char *pszFormat, ...)
    {
        va_list args;
        va_start(args, pszFormat);
        vfprintf(s_pf, pszFormat, args);
        va_end(args);
        fputc('\n', s_pf);
        fflush(s_pf);
    }

    // Lets the DWM catch up: messages pumped for ms.
    void Pump(DWORD ms)
    {
        const DWORD dwEnd = GetTickCount() + ms;
        for (;;)
        {
            MSG msg;
            while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
            {
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
            const DWORD dwNow = GetTickCount();
            if ((int)(dwEnd - dwNow) <= 0)
                break;
            MsgWaitForMultipleObjects(0, nullptr, FALSE, dwEnd - dwNow, QS_ALLINPUT);
        }
    }

    LRESULT CALLBACK WndProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
    {
        if (message == WM_PAINT)
        {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            RECT rc;
            GetClientRect(hwnd, &rc);
            HBRUSH hbr = CreateSolidBrush((COLORREF)GetWindowLongPtrW(hwnd, GWLP_USERDATA));
            FillRect(hdc, &rc, hbr);
            DeleteObject(hbr);
            WCHAR sz[64];
            GetWindowTextW(hwnd, sz, 64);
            SetBkMode(hdc, TRANSPARENT);
            DrawTextW(hdc, sz, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            EndPaint(hwnd, &ps);
            return 0;
        }
        return DefWindowProcW(hwnd, message, wParam, lParam);
    }

    HWND Make(const WCHAR *pszTitle, DWORD dwStyle, DWORD dwExStyle, int x, int y, int cx, int cy, COLORREF color, HWND hwndParent = nullptr)
    {
        HWND hwnd = CreateWindowExW(dwExStyle, L"dwmwin", pszTitle, dwStyle, x, y, cx, cy, hwndParent, nullptr, s_hInstance, nullptr);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, color);
        Log("create %ls %p", pszTitle, hwnd);
        return hwnd;
    }

    void Show(HWND hwnd)
    {
        ShowWindow(hwnd, SW_SHOWNOACTIVATE);
        UpdateWindow(hwnd);
    }

    const DWORD c_dwFrame = WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN;

    void Basic(DWORD dwHold)
    {
        HWND a = Make(L"dwmwin A", c_dwFrame, 0, 60, 60, 420, 300, RGB(200, 60, 60));
        HWND b = Make(L"dwmwin B", c_dwFrame, 0, 260, 160, 420, 300, RGB(60, 160, 60));
        HWND c = Make(L"dwmwin C", c_dwFrame, 0, 460, 260, 420, 300, RGB(60, 60, 200));
        Show(a);
        Show(b);
        Show(c);
        Pump(800);
        Log("move A");
        for (int i = 0; i <= 10; ++i)
        {
            SetWindowPos(a, nullptr, 60 + i * 10, 60 + i * 4, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
            Pump(30);
        }
        Log("size B");
        for (int i = 0; i <= 10; ++i)
        {
            SetWindowPos(b, nullptr, 0, 0, 420 - i * 12, 300 + i * 8, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
            Pump(30);
        }
        Log("maximize C");
        ShowWindow(c, SW_MAXIMIZE);
        Pump(800);
        ShowWindow(c, SW_RESTORE);
        Pump(800);
        Log("minimize A");
        ShowWindow(a, SW_MINIMIZE);
        Pump(800);
        ShowWindow(a, SW_RESTORE);
        Pump(800);
        Log("z-order");
        SetWindowPos(a, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        Pump(300);
        Log("hold");
        Pump(dwHold);
        DestroyWindow(c);
        DestroyWindow(b);
        DestroyWindow(a);
        Pump(300);
    }

    // A 32-bit premultiplied gradient: opaque on the left, clear on the right.
    void UpdateLayered(HWND hwnd, int cx, int cy)
    {
        BITMAPINFO bmi = {};
        bmi.bmiHeader.biSize = sizeof(bmi.bmiHeader);
        bmi.bmiHeader.biWidth = cx;
        bmi.bmiHeader.biHeight = -cy;
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 32;
        void *pvBits = nullptr;
        HDC hdcScreen = GetDC(nullptr);
        HDC hdc = CreateCompatibleDC(hdcScreen);
        HBITMAP hbm = CreateDIBSection(hdc, &bmi, DIB_RGB_COLORS, &pvBits, nullptr, 0);
        HGDIOBJ hOld = SelectObject(hdc, hbm);
        DWORD *pdw = static_cast<DWORD *>(pvBits);
        for (int y = 0; y < cy; ++y)
        {
            for (int x = 0; x < cx; ++x)
            {
                const DWORD a = 255 - x * 255 / cx;
                const DWORD r = 200 * a / 255, g = 120 * a / 255, b = (y * 255 / cy) * a / 255;
                pdw[y * cx + x] = (a << 24) | (r << 16) | (g << 8) | b;
            }
        }
        POINT ptSrc = {0, 0};
        SIZE size = {cx, cy};
        BLENDFUNCTION blend = {AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
        BOOL f = UpdateLayeredWindow(hwnd, hdcScreen, nullptr, &size, hdc, &ptSrc, 0, &blend, ULW_ALPHA);
        Log("UpdateLayeredWindow %d", f);
        SelectObject(hdc, hOld);
        DeleteObject(hbm);
        DeleteDC(hdc);
        ReleaseDC(nullptr, hdcScreen);
    }

    void Layered(DWORD dwHold)
    {
        HWND back = Make(L"dwmwin back", c_dwFrame, 0, 40, 40, 900, 600, RGB(230, 230, 120));
        Show(back);
        HWND pixel = Make(L"dwmwin pixel", WS_POPUP, WS_EX_LAYERED, 80, 120, 300, 200, 0);
        SetWindowPos(pixel, HWND_TOP, 80, 120, 300, 200, SWP_NOACTIVATE);
        UpdateLayered(pixel, 300, 200);
        ShowWindow(pixel, SW_SHOWNOACTIVATE);
        HWND alpha = Make(L"dwmwin alpha", c_dwFrame, WS_EX_LAYERED, 420, 100, 300, 220, RGB(40, 40, 220));
        Log("SetLayeredWindowAttributes alpha %d", SetLayeredWindowAttributes(alpha, 0, 128, LWA_ALPHA));
        Show(alpha);
        HWND key = Make(L"dwmwin key", WS_POPUP | WS_BORDER, WS_EX_LAYERED, 120, 360, 300, 200, RGB(255, 0, 255));
        Log("SetLayeredWindowAttributes key %d", SetLayeredWindowAttributes(key, RGB(255, 0, 255), 0, LWA_COLORKEY));
        Show(key);
        HWND ellipse = Make(L"dwmwin ellipse", c_dwFrame, 0, 480, 340, 320, 240, RGB(30, 160, 160));
        Log("SetWindowRgn %d", SetWindowRgn(ellipse, CreateEllipticRgn(0, 0, 320, 240), TRUE));
        Show(ellipse);
        Pump(1000);
        Log("move the layered windows");
        for (int i = 0; i <= 8; ++i)
        {
            SetWindowPos(pixel, nullptr, 80 + i * 8, 120, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
            SetWindowPos(alpha, nullptr, 0, 0, 300 + i * 6, 220, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
            Pump(40);
        }
        Log("region on the alpha window, then the region changes");
        SetWindowRgn(alpha, CreateRoundRectRgn(0, 0, 348, 220, 60, 60), TRUE);
        Pump(400);
        SetWindowRgn(ellipse, CreateEllipticRgn(20, 0, 300, 240), TRUE);
        Pump(400);
        Log("alpha changes");
        SetLayeredWindowAttributes(alpha, 0, 200, LWA_ALPHA);
        Pump(400);
        Log("hold");
        Pump(dwHold);
        DestroyWindow(ellipse);
        DestroyWindow(key);
        DestroyWindow(alpha);
        DestroyWindow(pixel);
        DestroyWindow(back);
        Pump(300);
    }

    void Tree(DWORD dwHold)
    {
        HWND parent = Make(L"dwmwin parent", c_dwFrame, 0, 60, 60, 640, 460, RGB(220, 220, 220));
        CreateWindowExW(0, L"BUTTON", L"Button", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 20, 20, 120, 32, parent, (HMENU)1, s_hInstance, nullptr);
        CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"Edit text", WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, 160, 20, 200, 28, parent, (HMENU)2, s_hInstance, nullptr);
        HWND child = Make(L"child", WS_CHILD | WS_VISIBLE | WS_BORDER, 0, 20, 80, 300, 240, RGB(240, 140, 40), parent);
        Show(parent);
        Pump(600);
        Log("a region on the child");
        SetWindowRgn(child, CreateEllipticRgn(0, 0, 300, 240), TRUE);
        Pump(400);
        Log("the child moves");
        for (int i = 0; i <= 8; ++i)
        {
            SetWindowPos(child, nullptr, 20 + i * 20, 80 + i * 6, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
            Pump(40);
        }
        HWND owned = Make(L"dwmwin owned", WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU, WS_EX_TOOLWINDOW, 500, 300, 320, 200, RGB(150, 90, 200), parent);
        Show(owned);
        Pump(400);

        INITCOMMONCONTROLSEX icc = {sizeof(icc), ICC_WIN95_CLASSES};
        InitCommonControlsEx(&icc);
        HWND tip = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr, WS_POPUP | TTS_NOPREFIX | TTS_ALWAYSTIP, 0, 0, 0, 0, parent, nullptr, s_hInstance, nullptr);
        TOOLINFOW ti = {};
        ti.cbSize = TTTOOLINFOW_V1_SIZE;
        ti.uFlags = TTF_TRACK | TTF_ABSOLUTE;
        ti.hwnd = parent;
        ti.lpszText = const_cast<LPWSTR>(L"dwmwin tooltip");
        SendMessageW(tip, TTM_ADDTOOLW, 0, (LPARAM)&ti);
        SendMessageW(tip, TTM_TRACKPOSITION, 0, MAKELPARAM(120, 520));
        SendMessageW(tip, TTM_TRACKACTIVATE, TRUE, (LPARAM)&ti);
        Log("tooltip %p", tip);
        Pump(600);

        // The menu runs its own loop: a timer cancels it after the hold.
        HMENU hMenu = CreatePopupMenu();
        AppendMenuW(hMenu, MF_STRING, 10, L"First item");
        AppendMenuW(hMenu, MF_STRING, 11, L"Second item");
        AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(hMenu, MF_STRING, 12, L"Third item");
        SetForegroundWindow(parent);
        SetTimer(nullptr, 0, dwHold, [](HWND, UINT, UINT_PTR id, DWORD) { KillTimer(nullptr, id); EndMenu(); });
        Log("hold, with a menu");
        TrackPopupMenu(hMenu, TPM_LEFTALIGN | TPM_TOPALIGN, 700, 120, 0, parent, nullptr);
        Log("menu closed");
        DestroyMenu(hMenu);
        Pump(300);
        DestroyWindow(tip);
        DestroyWindow(owned);
        DestroyWindow(parent);
        Pump(300);
    }

    void Churn(DWORD dwHold, int c)
    {
        for (int i = 0; i < c; ++i)
        {
            HWND hwnd = Make(L"dwmwin churn", c_dwFrame, i % 3 == 0 ? WS_EX_LAYERED : 0, 100 + i % 7 * 30, 100 + i % 5 * 30, 300, 200,
                             RGB(i * 37 % 256, i * 91 % 256, i * 53 % 256));
            if (i % 3 == 0)
                SetLayeredWindowAttributes(hwnd, 0, 180, LWA_ALPHA);
            Show(hwnd);
            Pump(30);
            SetWindowPos(hwnd, nullptr, 0, 0, 340, 240, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
            if (i % 2)
                SetWindowRgn(hwnd, CreateEllipticRgn(0, 0, 340, 240), TRUE);
            Pump(30);
            DestroyWindow(hwnd);
        }
        Log("churned %d", c);
        Pump(dwHold);
    }
}

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, LPWSTR, int)
{
    s_hInstance = hInstance;
    if (fopen_s(&s_pf, "C:\\dwm_test\\dwmwin.txt", "a") != 0)
        return 1;
    if (__argc < 3)
    {
        Log("usage: dwmwin <basic|layered|tree|churn> <hold ms> [n]");
        return 2;
    }
    WNDCLASSW wc = {};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = L"dwmwin";
    RegisterClassW(&wc);

    const DWORD dwHold = static_cast<DWORD>(_wtoi(__wargv[2]));
    Log("-- %ls %u", __wargv[1], dwHold);
    if (wcscmp(__wargv[1], L"basic") == 0)
        Basic(dwHold);
    else if (wcscmp(__wargv[1], L"layered") == 0)
        Layered(dwHold);
    else if (wcscmp(__wargv[1], L"tree") == 0)
        Tree(dwHold);
    else if (wcscmp(__wargv[1], L"churn") == 0)
        Churn(dwHold, __argc > 3 ? _wtoi(__wargv[3]) : 100);
    else
        Log("unknown stage");
    Log("-- done");
    fclose(s_pf);
    return 0;
}
