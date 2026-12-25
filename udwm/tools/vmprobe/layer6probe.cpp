// Layer 6 probe for the Windows 7 VM (docs/Plan.md, layer 6 exit criteria): run in the interactive session.
//   layer6probe thumb   - a red source window and a host window showing its DWM thumbnail (and its iconic twin)
//   layer6probe anim    - minimizes and restores a window, capturing the screen every 20 ms to C:\udwm_test\anim*.bmp
// Writes C:\udwm_test\probe.log. Build: cl /O2 /MT /EHsc layer6probe.cpp user32.lib gdi32.lib dwmapi.lib

#include <windows.h>
#include <dwmapi.h>
#include <stdio.h>

static FILE *g_log;

#define LOG(...) do { fprintf(g_log, __VA_ARGS__); fflush(g_log); } while (0)

static LRESULT CALLBACK SourceProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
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
        DrawTextW(hdc, L"Layer 6 source", -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        EndPaint(hwnd, &ps);
        return 0;
    }
    if (msg == WM_DWMSENDICONICTHUMBNAIL)
    {
        int cx = HIWORD(lParam), cy = LOWORD(lParam);
        LOG("WM_DWMSENDICONICTHUMBNAIL %d x %d\n", cx, cy);
        BITMAPINFO bmi = {};
        bmi.bmiHeader.biSize = sizeof(bmi.bmiHeader);
        bmi.bmiHeader.biWidth = cx;
        bmi.bmiHeader.biHeight = -cy;
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 32;
        void *pv = nullptr;
        HBITMAP hbmp = CreateDIBSection(nullptr, &bmi, DIB_RGB_COLORS, &pv, nullptr, 0);
        DWORD *p = (DWORD *)pv;
        for (int y = 0; y < cy; y++)
            for (int x = 0; x < cx; x++)
                p[y * cx + x] = ((x / 16 + y / 16) & 1) ? 0xFF00C000 : 0xFF0000C0;   // green / blue checkers
        HRESULT hr = DwmSetIconicThumbnail(hwnd, hbmp, DWM_SIT_DISPLAYFRAME);
        LOG("DwmSetIconicThumbnail 0x%08X\n", hr);
        DeleteObject(hbmp);
        return 0;
    }
    if (msg == WM_DWMSENDICONICLIVEPREVIEWBITMAP)
    {
        LOG("WM_DWMSENDICONICLIVEPREVIEWBITMAP\n");
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

static HWND CreateTestWindow(const wchar_t *title, int x, int y, int cx, int cy, COLORREF color)
{
    HWND hwnd = CreateWindowExW(0, L"Layer6Probe", title, WS_OVERLAPPEDWINDOW, x, y, cx, cy, nullptr, nullptr,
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

static HTHUMBNAIL ShowThumbnail(HWND hwndDest, HWND hwndSource, RECT rc)
{
    HTHUMBNAIL hThumb = nullptr;
    HRESULT hr = DwmRegisterThumbnail(hwndDest, hwndSource, &hThumb);
    LOG("DwmRegisterThumbnail 0x%08X\n", hr);
    DWM_THUMBNAIL_PROPERTIES props = {};
    props.dwFlags = DWM_TNP_RECTDESTINATION | DWM_TNP_VISIBLE | DWM_TNP_OPACITY;
    props.rcDestination = rc;
    props.fVisible = TRUE;
    props.opacity = 255;
    hr = DwmUpdateThumbnailProperties(hThumb, &props);
    LOG("DwmUpdateThumbnailProperties 0x%08X\n", hr);
    SIZE size = {};
    hr = DwmQueryThumbnailSourceSize(hThumb, &size);
    LOG("DwmQueryThumbnailSourceSize 0x%08X %d x %d\n", hr, size.cx, size.cy);
    return hThumb;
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
}

int wmain(int argc, wchar_t **argv)
{
    g_log = fopen("C:\\udwm_test\\probe.log", "w");
    WNDCLASSW wc = {};
    wc.lpfnWndProc = SourceProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.lpszClassName = L"Layer6Probe";
    RegisterClassW(&wc);
    BOOL fComposition = FALSE;
    DwmIsCompositionEnabled(&fComposition);
    LOG("composition %d\n", fComposition);

    const wchar_t *mode = argc > 1 ? argv[1] : L"thumb";
    if (!wcscmp(mode, L"thumb"))
    {
        HWND hwndSource = CreateTestWindow(L"Source (live)", 40, 40, 400, 300, RGB(220, 40, 40));
        HWND hwndIconic = CreateTestWindow(L"Source (iconic)", 40, 380, 400, 300, RGB(240, 200, 0));
        BOOL fTrue = TRUE;
        HRESULT hr = DwmSetWindowAttribute(hwndIconic, DWMWA_FORCE_ICONIC_REPRESENTATION, &fTrue, sizeof(fTrue));
        LOG("FORCE_ICONIC 0x%08X\n", hr);
        hr = DwmSetWindowAttribute(hwndIconic, DWMWA_HAS_ICONIC_BITMAP, &fTrue, sizeof(fTrue));
        LOG("HAS_ICONIC_BITMAP 0x%08X\n", hr);
        HWND hwndHost = CreateTestWindow(L"Thumbnail host", 480, 40, 700, 640, RGB(255, 255, 255));
        Pump(500);
        RECT rcLive = { 20, 20, 320, 245 };
        HTHUMBNAIL hLive = ShowThumbnail(hwndHost, hwndSource, rcLive);
        RECT rcIconic = { 20, 270, 320, 495 };
        HTHUMBNAIL hIconic = ShowThumbnail(hwndHost, hwndIconic, rcIconic);
        Pump(3000);
        SaveScreen("C:\\udwm_test\\thumb.bmp");
        LOG("saved\n");
        Pump(15000);
        DwmUnregisterThumbnail(hLive);
        DwmUnregisterThumbnail(hIconic);
        DestroyWindow(hwndHost);
        DestroyWindow(hwndIconic);
        DestroyWindow(hwndSource);
    }
    else if (!wcscmp(mode, L"anim"))
    {
        HWND hwnd = CreateTestWindow(L"Animated", 300, 200, 500, 350, RGB(40, 120, 220));
        Pump(1500);
        char path[64];
        ShowWindow(hwnd, SW_MINIMIZE);
        for (int i = 0; i < 12; i++)
        {
            sprintf_s(path, "C:\\udwm_test\\anim_min%02d.bmp", i);
            SaveScreen(path);
            Pump(20);
        }
        Pump(1000);
        ShowWindow(hwnd, SW_RESTORE);
        for (int i = 0; i < 12; i++)
        {
            sprintf_s(path, "C:\\udwm_test\\anim_res%02d.bmp", i);
            SaveScreen(path);
            Pump(20);
        }
        Pump(1000);
        SaveScreen("C:\\udwm_test\\anim_end.bmp");
        DestroyWindow(hwnd);
        for (int i = 0; i < 8; i++)
        {
            sprintf_s(path, "C:\\udwm_test\\anim_close%02d.bmp", i);
            SaveScreen(path);
            Pump(20);
        }
        LOG("anim done\n");
    }
    fclose(g_log);
    return 0;
}
