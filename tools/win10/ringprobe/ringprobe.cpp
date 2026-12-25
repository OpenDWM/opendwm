// ringprobe.exe [seconds] [out.bmp] (docs/win10-19041-plan.md §6): does a XAML ProgressRing (the spinning dots of the
// sign-in and shutdown screens) turn as it should under the session's DWM? 18362 and later (XAML islands).
//
// A topmost window at (100, 100) holds a 160x160 ProgressRing in a XAML island. After a second the screen under it is
// copied every 100 ms for the given seconds (default 8, at most 12) into one BMP, ten copies a row, so that two DWMs' sheets can
// be compared. Standalone tool (static CRT, C++/WinRT).
//
// Build (from the repo root, in a VS x64 prompt with the 10.0.19041.0 SDK):
//   cl /nologo /O2 /MT /EHsc /std:c++17 tools\win10\ringprobe\ringprobe.cpp /Fe:build\ringprobe\ringprobe.exe
//      /Fo:build\ringprobe\ /link /MANIFEST:EMBED /MANIFESTINPUT:tools\win10\ringprobe\ringprobe.manifest
//      windowsapp.lib user32.lib gdi32.lib

#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#undef GetCurrentTime
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.UI.h>
#include <winrt/Windows.UI.Xaml.Controls.h>
#include <winrt/Windows.UI.Xaml.Hosting.h>
#include <winrt/Windows.UI.Xaml.Media.h>
#include <windows.ui.xaml.hosting.desktopwindowxamlsource.h>

namespace X = winrt::Windows::UI::Xaml;

static const int c_size = 160;
static const int c_perRow = 10;

static bool SaveBmp(const char *pszFile, HDC hdc, HBITMAP hbm, int cx, int cy)
{
    BITMAPINFO bmi = {{sizeof(BITMAPINFOHEADER), cx, -cy, 1, 32, BI_RGB}};
    DWORD cb = cx * cy * 4;
    void *pv = malloc(cb);
    FILE *f = pv ? fopen(pszFile, "wb") : nullptr;
    if (!f)
        return false;
    GetDIBits(hdc, hbm, 0, cy, pv, &bmi, DIB_RGB_COLORS);
    BITMAPFILEHEADER bfh = {0x4D42, (DWORD)(sizeof(bfh) + sizeof(bmi.bmiHeader) + cb), 0, 0,
                            sizeof(bfh) + sizeof(bmi.bmiHeader)};
    fwrite(&bfh, sizeof(bfh), 1, f);
    fwrite(&bmi.bmiHeader, sizeof(bmi.bmiHeader), 1, f);
    fwrite(pv, cb, 1, f);
    fclose(f);
    free(pv);
    return true;
}

int main(int argc, char **argv)
{
    int seconds = argc > 1 ? atoi(argv[1]) : 8;
    const char *pszOut = argc > 2 ? argv[2] : "ringprobe.bmp";
    if (seconds < 1 || seconds > 12)
        seconds = 8;
    winrt::init_apartment(winrt::apartment_type::single_threaded);
    WNDCLASSW wc = {};
    wc.lpfnWndProc = DefWindowProcW;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"OpenDWM ringprobe";
    RegisterClassW(&wc);
    HWND hwnd = CreateWindowExW(WS_EX_TOPMOST, wc.lpszClassName, wc.lpszClassName, WS_POPUP | WS_VISIBLE, 100, 100, c_size,
                                c_size, nullptr, nullptr, wc.hInstance, nullptr);
    auto manager = X::Hosting::WindowsXamlManager::InitializeForCurrentThread();
    X::Hosting::DesktopWindowXamlSource source;
    auto native = source.as<IDesktopWindowXamlSourceNative>();
    winrt::check_hresult(native->AttachToWindow(hwnd));
    HWND hwndIsland = nullptr;
    winrt::check_hresult(native->get_WindowHandle(&hwndIsland));
    SetWindowPos(hwndIsland, nullptr, 0, 0, c_size, c_size, SWP_SHOWWINDOW);
    X::Controls::Grid grid;
    grid.Background(X::Media::SolidColorBrush(winrt::Windows::UI::Colors::Black()));
    X::Controls::ProgressRing ring;
    ring.Width(120);
    ring.Height(120);
    ring.Foreground(X::Media::SolidColorBrush(winrt::Windows::UI::Colors::White()));
    ring.IsActive(true);
    grid.Children().Append(ring);
    source.Content(grid);

    int cShots = seconds * 10;
    int cRows = (cShots + c_perRow - 1) / c_perRow;
    HDC hdcScreen = GetDC(nullptr);
    HDC hdc = CreateCompatibleDC(hdcScreen);
    HBITMAP hbm = CreateCompatibleBitmap(hdcScreen, c_perRow * c_size, cRows * c_size);
    HGDIOBJ hbmOld = SelectObject(hdc, hbm);
    ULONGLONG t0 = GetTickCount64() + 1000;
    for (int i = 0; i < cShots;)
    {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
        {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (GetTickCount64() >= t0 + i * 100)
        {
            BitBlt(hdc, (i % c_perRow) * c_size, (i / c_perRow) * c_size, c_size, c_size, hdcScreen, 100, 100, SRCCOPY);
            ++i;
        }
        MsgWaitForMultipleObjects(0, nullptr, FALSE, 5, QS_ALLINPUT);
    }
    SelectObject(hdc, hbmOld);
    bool fSaved = SaveBmp(pszOut, hdc, hbm, c_perRow * c_size, cRows * c_size);
    printf("%d copies, saved %d\n", cShots, fSaved);
    fflush(stdout);
    TerminateProcess(GetCurrentProcess(), fSaved ? 0 : 1);     // no XAML teardown to wait for
}
