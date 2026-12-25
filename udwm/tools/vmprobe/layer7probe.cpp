// Layer 7 probe for the Windows 7 VM (docs/Plan.md, layer 7 exit criteria): run in the interactive session.
//   layer7probe flip3d   - three windows, Win+Tab, Tab, release Win (C:\udwm_test\flip*.bmp)
//   layer7probe peek     - three windows, Aero Peek at the red one through dwmapi's DwmpActivateLivePreview
//   layer7probe snap     - drags a window to the left screen edge (the glass sheet), then releases (snapped)
//   layer7probe magnify  - a windowed magnifier (Magnification API) at 2x with an inverting colour effect
//   layer7probe zoom     - the full-screen magnifier (Win+Plus / Win+Minus)
//   layer7probe stress n - n rounds of windows, Peek, Flip3D and Basic/Aero switches; logs dwm.exe's handles
// Writes C:\udwm_test\probe.log. Build:
//   cl /O2 /MT /EHsc layer7probe.cpp user32.lib gdi32.lib dwmapi.lib magnification.lib psapi.lib

#include <windows.h>
#include <dwmapi.h>
#include <magnification.h>
#include <psapi.h>
#include <tlhelp32.h>
#include <stdio.h>

static FILE *g_log;

#define LOG(...) do { fprintf(g_log, __VA_ARGS__); fflush(g_log); } while (0)

static LRESULT CALLBACK ProbeProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    if (msg == WM_PAINT)
    {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc;
        GetClientRect(hwnd, &rc);
        HBRUSH hbr = CreateSolidBrush((COLORREF)GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        FillRect(hdc, &rc, hbr);
        DeleteObject(hbr);
        SetBkMode(hdc, TRANSPARENT);
        WCHAR sz[64];
        GetWindowTextW(hwnd, sz, 64);
        DrawTextW(hdc, sz, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        EndPaint(hwnd, &ps);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

static HWND CreateTestWindow(const wchar_t *title, int x, int y, int cx, int cy, COLORREF color)
{
    HWND hwnd = CreateWindowExW(0, L"Layer7Probe", title, WS_OVERLAPPEDWINDOW, x, y, cx, cy, nullptr, nullptr,
                                GetModuleHandleW(nullptr), nullptr);
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, color);
    ShowWindow(hwnd, SW_SHOWNORMAL);
    UpdateWindow(hwnd);
    return hwnd;
}

static void Pump(DWORD ms)
{
    DWORD end = GetTickCount() + ms;
    while ((int)(end - GetTickCount()) > 0)
    {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
        {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        Sleep(5);
    }
}

static void SaveScreen(const char *path)
{
    int cx = GetSystemMetrics(SM_CXSCREEN), cy = GetSystemMetrics(SM_CYSCREEN);
    HDC hdcScreen = GetDC(nullptr);
    HDC hdc = CreateCompatibleDC(hdcScreen);
    BITMAPINFO bmi = {};
    bmi.bmiHeader.biSize = sizeof(bmi.bmiHeader);
    bmi.bmiHeader.biWidth = cx;
    bmi.bmiHeader.biHeight = cy;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 24;
    void *pv = nullptr;
    HBITMAP hbmp = CreateDIBSection(hdcScreen, &bmi, DIB_RGB_COLORS, &pv, nullptr, 0);
    HGDIOBJ old = SelectObject(hdc, hbmp);
    BitBlt(hdc, 0, 0, cx, cy, hdcScreen, 0, 0, SRCCOPY | CAPTUREBLT);
    GdiFlush();
    DWORD stride = ((cx * 3 + 3) & ~3), cb = stride * cy;
    BITMAPFILEHEADER bfh = { 0x4D42, sizeof(bfh) + sizeof(bmi.bmiHeader) + cb, 0, 0, sizeof(bfh) + sizeof(bmi.bmiHeader) };
    FILE *f = fopen(path, "wb");
    if (f)
    {
        fwrite(&bfh, sizeof(bfh), 1, f);
        fwrite(&bmi.bmiHeader, sizeof(bmi.bmiHeader), 1, f);
        fwrite(pv, cb, 1, f);
        fclose(f);
    }
    SelectObject(hdc, old);
    DeleteObject(hbmp);
    DeleteDC(hdc);
    ReleaseDC(nullptr, hdcScreen);
    LOG("saved %s\n", path);
}

static void Key(WORD vk, bool fUp)
{
    INPUT input = {};
    input.type = INPUT_KEYBOARD;
    input.ki.wVk = vk;
    input.ki.dwFlags = (fUp ? KEYEVENTF_KEYUP : 0) | (vk == VK_LWIN ? KEYEVENTF_EXTENDEDKEY : 0);
    UINT c = SendInput(1, &input, sizeof(input));
    LOG("key %u %s: %u\n", vk, fUp ? "up" : "down", c);
}

static void Mouse(int x, int y, DWORD flags)
{
    INPUT input = {};
    input.type = INPUT_MOUSE;
    input.mi.dx = (x * 65535) / (GetSystemMetrics(SM_CXSCREEN) - 1);
    input.mi.dy = (y * 65535) / (GetSystemMetrics(SM_CYSCREEN) - 1);
    input.mi.dwFlags = MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_MOVE | flags;
    SendInput(1, &input, sizeof(input));
}

static void LogForeground(const char *what)
{
    WCHAR sz[64] = {};
    HWND hwnd = GetForegroundWindow();
    GetWindowTextW(hwnd, sz, 64);
    LOG("%s: foreground %p '%ls'\n", what, hwnd, sz);
}

// dwm.exe's handle count and memory (it runs in the user's session; PROCESS_QUERY_LIMITED_INFORMATION suffices).
static void LogDwm(const char *what)
{
    DWORD pid = 0;
    HANDLE hSnapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    PROCESSENTRY32W pe = {};
    pe.dwSize = sizeof(pe);
    for (BOOL f = Process32FirstW(hSnapshot, &pe); f; f = Process32NextW(hSnapshot, &pe))
    {
        if (!_wcsicmp(pe.szExeFile, L"dwm.exe"))
            pid = pe.th32ProcessID;
    }
    CloseHandle(hSnapshot);
    HANDLE hProcess = pid ? OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid) : nullptr;
    DWORD cHandles = 0;
    PROCESS_MEMORY_COUNTERS_EX pmc = {};
    pmc.cb = sizeof(pmc);
    if (hProcess)
    {
        GetProcessHandleCount(hProcess, &cHandles);
        GetProcessMemoryInfo(hProcess, (PROCESS_MEMORY_COUNTERS *)&pmc, sizeof(pmc));
        CloseHandle(hProcess);
    }
    LOG("%s: dwm pid %u handles %u private %zu KB gdi %u user %u\n", what, pid, cHandles, pmc.PrivateUsage / 1024,
        GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS), GetGuiResources(GetCurrentProcess(), GR_USEROBJECTS));
}

typedef HRESULT(WINAPI *PFN_DWMPACTIVATELIVEPREVIEW)(BOOL fActivate, HWND hwndPeek, HWND hwndTopmost, UINT type);

int wmain(int argc, wchar_t **argv)
{
    g_log = fopen("C:\\udwm_test\\probe.log", "w");
    WNDCLASSW wc = {};
    wc.lpfnWndProc = ProbeProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.lpszClassName = L"Layer7Probe";
    RegisterClassW(&wc);
    BOOL fComposition = FALSE;
    DwmIsCompositionEnabled(&fComposition);
    LOG("composition %d\n", fComposition);

    const wchar_t *mode = argc > 1 ? argv[1] : L"flip3d";
    if (!wcscmp(mode, L"flip3d") || !wcscmp(mode, L"peek"))
    {
        HWND hwndBlue = CreateTestWindow(L"Blue", 80, 80, 500, 360, RGB(40, 90, 220));
        HWND hwndGreen = CreateTestWindow(L"Green", 240, 180, 500, 360, RGB(40, 180, 60));
        HWND hwndRed = CreateTestWindow(L"Red", 400, 280, 500, 360, RGB(220, 40, 40));
        Pump(1500);
        SaveScreen("C:\\udwm_test\\l7_before.bmp");
        if (!wcscmp(mode, L"flip3d"))
        {
            Key(VK_LWIN, false);
            Key(VK_TAB, false);
            Key(VK_TAB, true);
            Pump(800);
            SaveScreen("C:\\udwm_test\\flip1.bmp");
            Key(VK_TAB, false);
            Key(VK_TAB, true);
            Pump(500);
            SaveScreen("C:\\udwm_test\\flip2.bmp");
            Key(VK_LWIN, true);
            Pump(800);
            SaveScreen("C:\\udwm_test\\flip3.bmp");
            LogForeground("after flip3d");
        }
        else
        {
            HMODULE hDwmapi = LoadLibraryW(L"dwmapi.dll");
            PFN_DWMPACTIVATELIVEPREVIEW pfn =
                (PFN_DWMPACTIVATELIVEPREVIEW)GetProcAddress(hDwmapi, MAKEINTRESOURCEA(113));
            LOG("DwmpActivateLivePreview %p\n", pfn);
            if (pfn)
            {
                HRESULT hr = pfn(TRUE, hwndBlue, nullptr, 1);
                LOG("activate 0x%08X\n", hr);
                Pump(700);
                SaveScreen("C:\\udwm_test\\peek1.bmp");
                hr = pfn(TRUE, hwndGreen, nullptr, 1);
                LOG("switch 0x%08X\n", hr);
                Pump(700);
                SaveScreen("C:\\udwm_test\\peek2.bmp");
                hr = pfn(FALSE, nullptr, nullptr, 1);
                LOG("deactivate 0x%08X\n", hr);
                Pump(700);
                SaveScreen("C:\\udwm_test\\peek3.bmp");
            }
        }
        DestroyWindow(hwndRed);
        DestroyWindow(hwndGreen);
        DestroyWindow(hwndBlue);
    }
    else if (!wcscmp(mode, L"snap"))
    {
        HWND hwnd = CreateTestWindow(L"Snap", 300, 200, 500, 350, RGB(40, 120, 220));
        Pump(1500);
        SetForegroundWindow(hwnd);
        RECT rc;
        GetWindowRect(hwnd, &rc);
        // The drag runs on a worker thread: the caption click puts this thread in the window's modal move loop.
        static POINT s_ptGrab;
        s_ptGrab.x = rc.left + 150;
        s_ptGrab.y = rc.top + 12;
        HANDLE hThread = CreateThread(nullptr, 0, [](void *) -> DWORD {
            int x = s_ptGrab.x, y = s_ptGrab.y;
            Mouse(x, y, 0);
            Sleep(200);
            Mouse(x, y, MOUSEEVENTF_LEFTDOWN);
            Sleep(200);
            for (int i = 1; i <= 20; i++)
            {
                Mouse(x - (x * i) / 20, y + 10 * i, 0);
                Sleep(30);
            }
            Mouse(0, y + 200, 0);
            Sleep(150);
            SaveScreen("C:\\udwm_test\\snap1.bmp");
            Sleep(400);
            SaveScreen("C:\\udwm_test\\snap2.bmp");
            Mouse(0, y + 200, MOUSEEVENTF_LEFTUP);
            Sleep(800);
            SaveScreen("C:\\udwm_test\\snap3.bmp");
            return 0;
        }, nullptr, 0, nullptr);
        while (WaitForSingleObject(hThread, 0) == WAIT_TIMEOUT)
            Pump(20);
        CloseHandle(hThread);
        GetWindowRect(hwnd, &rc);
        LOG("window after snap %d,%d %d,%d\n", rc.left, rc.top, rc.right, rc.bottom);
        DestroyWindow(hwnd);
    }
    else if (!wcscmp(mode, L"stress"))
    {
        // Many windows, Peek, Flip3D and Basic <-> Aero switches; dwm.exe's handles and memory before and after.
        HMODULE hDwmapi = LoadLibraryW(L"dwmapi.dll");
        PFN_DWMPACTIVATELIVEPREVIEW pfnPeek =
            (PFN_DWMPACTIVATELIVEPREVIEW)GetProcAddress(hDwmapi, MAKEINTRESOURCEA(113));
        LogDwm("start");
        int cIterations = argc > 2 ? _wtoi(argv[2]) : 40;
        for (int i = 0; i < cIterations; i++)
        {
            HWND rgHwnd[6];
            for (int j = 0; j < 6; j++)
                rgHwnd[j] = CreateTestWindow(L"Stress", 50 + 60 * j, 50 + 40 * j, 300 + 20 * j, 200 + 10 * j,
                                             RGB(40 * j, 200 - 30 * j, 120));
            Pump(150);
            for (int j = 0; j < 6; j++)
                SetWindowPos(rgHwnd[j], nullptr, 100 + 50 * j + i % 7, 80 + 30 * j, 0, 0, SWP_NOSIZE | SWP_NOZORDER);
            ShowWindow(rgHwnd[1], SW_MINIMIZE);
            ShowWindow(rgHwnd[2], SW_MAXIMIZE);
            Pump(400);
            ShowWindow(rgHwnd[1], SW_RESTORE);
            ShowWindow(rgHwnd[2], SW_RESTORE);
            Pump(400);
            if (pfnPeek)
            {
                pfnPeek(TRUE, rgHwnd[i % 6], nullptr, 1);
                Pump(300);
                pfnPeek(TRUE, rgHwnd[(i + 1) % 6], nullptr, 1);
                Pump(300);
                pfnPeek(FALSE, nullptr, nullptr, 1);
                Pump(400);
            }
            if (i % 5 == 0)
            {
                Key(VK_LWIN, false);
                Key(VK_TAB, false);
                Key(VK_TAB, true);
                Pump(600);
                Key(VK_TAB, false);
                Key(VK_TAB, true);
                Pump(300);
                Key(VK_ESCAPE, false);
                Key(VK_ESCAPE, true);
                Key(VK_LWIN, true);
                Pump(600);
            }
            if (i % 10 == 9)
            {
                HRESULT hr = DwmEnableComposition(DWM_EC_DISABLECOMPOSITION);
                Pump(2000);
                LogDwm("basic");
                hr = DwmEnableComposition(DWM_EC_ENABLECOMPOSITION);
                LOG("composition off/on 0x%08X\n", hr);
                Pump(3000);
            }
            for (int j = 0; j < 6; j++)
                DestroyWindow(rgHwnd[j]);
            Pump(300);
            if (i % 10 == 0)
                LogDwm("iteration");
        }
        Pump(3000);
        LogDwm("end");
        SaveScreen("C:\\udwm_test\\stress_end.bmp");
    }
    else if (!wcscmp(mode, L"zoom"))
    {
        // Full-screen magnifier: Win+Plus starts Magnify (if needed) and zooms in, Win+Minus zooms out.
        for (int i = 0; i < 2; i++)
        {
            Key(VK_LWIN, false);
            Key(VK_OEM_PLUS, false);
            Key(VK_OEM_PLUS, true);
            Key(VK_LWIN, true);
            Pump(1500);
        }
        SaveScreen("C:\\udwm_test\\zoom1.bmp");
        for (int i = 0; i < 4; i++)
        {
            Key(VK_LWIN, false);
            Key(VK_OEM_MINUS, false);
            Key(VK_OEM_MINUS, true);
            Key(VK_LWIN, true);
            Pump(800);
        }
        SaveScreen("C:\\udwm_test\\zoom2.bmp");
    }
    else if (!wcscmp(mode, L"magnify"))
    {
        HWND hwndSource = CreateTestWindow(L"Magnified", 60, 60, 400, 300, RGB(220, 40, 40));
        BOOL f = MagInitialize();
        LOG("MagInitialize %d\n", f);
        HWND hwndHost = CreateWindowExW(WS_EX_TOPMOST | WS_EX_LAYERED, L"Layer7Probe", L"Magnifier host",
                                        WS_POPUP | WS_CAPTION | WS_VISIBLE, 520, 60, 420, 340, nullptr, nullptr,
                                        GetModuleHandleW(nullptr), nullptr);
        SetLayeredWindowAttributes(hwndHost, 0, 255, LWA_ALPHA);
        HWND hwndMag = CreateWindowW(WC_MAGNIFIERW, L"MagnifierWindow", WS_CHILD | MS_SHOWMAGNIFIEDCURSOR | WS_VISIBLE,
                                     0, 0, 400, 300, hwndHost, nullptr, GetModuleHandleW(nullptr), nullptr);
        LOG("magnifier window %p (%u)\n", hwndMag, GetLastError());
        MAGTRANSFORM matrix = {};
        matrix.v[0][0] = 2.0f;
        matrix.v[1][1] = 2.0f;
        matrix.v[2][2] = 1.0f;
        f = MagSetWindowTransform(hwndMag, &matrix);
        LOG("MagSetWindowTransform %d\n", f);
        HWND rgFilter[1] = { hwndHost };
        f = MagSetWindowFilterList(hwndMag, MW_FILTERMODE_EXCLUDE, 1, rgFilter);
        LOG("MagSetWindowFilterList %d\n", f);
        RECT rcSource = { 60, 60, 260, 210 };
        f = MagSetWindowSource(hwndMag, rcSource);
        LOG("MagSetWindowSource %d\n", f);
        Pump(1000);
        InvalidateRect(hwndMag, nullptr, TRUE);
        Pump(500);
        SaveScreen("C:\\udwm_test\\mag1.bmp");
        MAGCOLOREFFECT invert = { { { -1, 0, 0, 0, 0 }, { 0, -1, 0, 0, 0 }, { 0, 0, -1, 0, 0 }, { 0, 0, 0, 1, 0 },
                                    { 1, 1, 1, 0, 1 } } };
        f = MagSetColorEffect(hwndMag, &invert);
        LOG("MagSetColorEffect %d\n", f);
        MagSetWindowSource(hwndMag, rcSource);
        Pump(500);
        InvalidateRect(hwndMag, nullptr, TRUE);
        Pump(500);
        SaveScreen("C:\\udwm_test\\mag2.bmp");
        DestroyWindow(hwndHost);
        MagUninitialize();
        DestroyWindow(hwndSource);
    }
    fclose(g_log);
    return 0;
}
