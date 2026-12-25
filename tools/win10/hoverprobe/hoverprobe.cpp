// hoverprobe.exe [log] (docs/dcomp-plan.md §11.4): where XAML's pointer position (ElementCompositionPreview.
// GetPointerPositionPropertySet, a hover pointer source of the DWM's) is under the session's DWM. 18362 and later.
//
// A topmost window at (100, 100), 400x300, holds a XAML island: a black page, and on it a grey element (50, 50)-(350, 250)
// with a red one (200, 50)-(300, 150) over it, its sibling. A white 10x10 visual over them is centred, by an expression,
// on the pointer's position in the grey element. The probe moves the pointer (VM only: it injects the mouse) and logs
// where the white square is on the page each time. Standalone tool (static CRT, C++/WinRT).
//
// Build (from the repo root, in a VS x64 prompt with the 10.0.19041.0 SDK):
//   cl /nologo /O2 /MT /EHsc /std:c++17 tools\win10\hoverprobe\hoverprobe.cpp /Fe:build\hoverprobe\hoverprobe.exe
//      /Fo:build\hoverprobe\ /link /MANIFEST:EMBED /MANIFESTINPUT:tools\win10\ringprobe\ringprobe.manifest
//      windowsapp.lib user32.lib gdi32.lib

#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#undef GetCurrentTime
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Foundation.Numerics.h>
#include <winrt/Windows.UI.h>
#include <winrt/Windows.UI.Composition.h>
#include <winrt/Windows.UI.Xaml.Controls.h>
#include <winrt/Windows.UI.Xaml.Hosting.h>
#include <winrt/Windows.UI.Xaml.Media.h>
#include <windows.ui.xaml.hosting.desktopwindowxamlsource.h>

namespace X = winrt::Windows::UI::Xaml;
using winrt::Windows::UI::Colors;

static const int c_x = 100, c_y = 100, c_cx = 400, c_cy = 300;

static void Pump(int ms)
{
    const ULONGLONG t = GetTickCount64() + ms;
    while (GetTickCount64() < t)
    {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
        {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        MsgWaitForMultipleObjects(0, nullptr, FALSE, 5, QS_ALLINPUT);
    }
}

static void Move(int x, int y)
{
    INPUT input = {INPUT_MOUSE};
    input.mi.dx = MulDiv(c_x + x, 65536, GetSystemMetrics(SM_CXSCREEN)) + 1;
    input.mi.dy = MulDiv(c_y + y, 65536, GetSystemMetrics(SM_CYSCREEN)) + 1;
    input.mi.dwFlags = MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE;
    SendInput(1, &input, sizeof(input));
}

// The bounds of the white pixels on the page.
static bool FindSquare(RECT *prc)
{
    HDC hdcScreen = GetDC(nullptr);
    HDC hdc = CreateCompatibleDC(hdcScreen);
    BITMAPINFO bmi = {{sizeof(BITMAPINFOHEADER), c_cx, -c_cy, 1, 32, BI_RGB}};
    void *pv = nullptr;
    HBITMAP hbm = CreateDIBSection(hdc, &bmi, DIB_RGB_COLORS, &pv, nullptr, 0);
    HGDIOBJ hbmOld = SelectObject(hdc, hbm);
    BitBlt(hdc, 0, 0, c_cx, c_cy, hdcScreen, c_x, c_y, SRCCOPY);
    GdiFlush();
    SetRect(prc, c_cx, c_cy, 0, 0);
    for (int y = 0; y < c_cy; ++y)
    {
        for (int x = 0; x < c_cx; ++x)
        {
            if ((static_cast<DWORD *>(pv)[y * c_cx + x] & 0xFFFFFF) == 0xFFFFFF)
            {
                prc->left = min(prc->left, x);
                prc->top = min(prc->top, y);
                prc->right = max(prc->right, x + 1);
                prc->bottom = max(prc->bottom, y + 1);
            }
        }
    }
    SelectObject(hdc, hbmOld);
    DeleteObject(hbm);
    DeleteDC(hdc);
    ReleaseDC(nullptr, hdcScreen);
    return prc->left < prc->right;
}

static X::Controls::Border Element(X::Controls::Canvas const &page, winrt::Windows::UI::Color color, double x, double y,
                                   double cx, double cy)
{
    X::Controls::Border border;
    border.Background(X::Media::SolidColorBrush(color));
    border.Width(cx);
    border.Height(cy);
    X::Controls::Canvas::SetLeft(border, x);
    X::Controls::Canvas::SetTop(border, y);
    page.Children().Append(border);
    return border;
}

int main(int argc, char **argv)
{
    FILE *f = argc > 1 ? fopen(argv[1], "w") : stdout;
    if (!f)
        return 1;
    winrt::init_apartment(winrt::apartment_type::single_threaded);
    WNDCLASSW wc = {};
    wc.lpfnWndProc = DefWindowProcW;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"OpenDWM hoverprobe";
    RegisterClassW(&wc);
    HWND hwnd = CreateWindowExW(WS_EX_TOPMOST, wc.lpszClassName, wc.lpszClassName, WS_POPUP | WS_VISIBLE, c_x, c_y, c_cx,
                                c_cy, nullptr, nullptr, wc.hInstance, nullptr);
    auto manager = X::Hosting::WindowsXamlManager::InitializeForCurrentThread();
    X::Hosting::DesktopWindowXamlSource source;
    auto native = source.as<IDesktopWindowXamlSourceNative>();
    winrt::check_hresult(native->AttachToWindow(hwnd));
    HWND hwndIsland = nullptr;
    winrt::check_hresult(native->get_WindowHandle(&hwndIsland));
    SetWindowPos(hwndIsland, nullptr, 0, 0, c_cx, c_cy, SWP_SHOWWINDOW);
    X::Controls::Canvas page;
    page.Background(X::Media::SolidColorBrush(Colors::Black()));
    auto grey = Element(page, Colors::Gray(), 50, 50, 300, 200);
    auto red = Element(page, Colors::Red(), 200, 50, 100, 100);
    X::Controls::Canvas top;        // the square's, over both; no background: no content
    page.Children().Append(top);
    source.Content(page);

    auto pointer = X::Hosting::ElementCompositionPreview::GetPointerPositionPropertySet(grey);
    auto compositor = pointer.Compositor();
    auto square = compositor.CreateSpriteVisual();
    square.Size({10, 10});
    square.Brush(compositor.CreateColorBrush(Colors::White()));
    auto expression = compositor.CreateExpressionAnimation(L"pointer.Position + Vector3(45, 45, 0)");
    expression.SetReferenceParameter(L"pointer", pointer);
    square.StartAnimation(L"Offset", expression);
    X::Hosting::ElementCompositionPreview::SetElementChildVisual(top, square);
    Pump(1500);

    static const struct
    {
        const char *psz;
        int x, y;
    } c_moves[] = {
        {"on the page first", 20, 20},      {"on the grey element", 100, 100}, {"on it again", 150, 220},
        {"on the red one over it", 250, 100}, {"below the red one", 250, 200},  {"on the page", 380, 280},
        {"back on the grey one", 60, 60},
    };
    for (const auto &move : c_moves)
    {
        // Two moves: win32k tells the DWM of the pointer 30 times a second at most.
        Move(move.x - 1, move.y);
        Pump(100);
        Move(move.x, move.y);
        Pump(400);
        RECT rc;
        const bool fFound = FindSquare(&rc);
        fprintf(f, "%s (%d, %d): ", move.psz, move.x, move.y);
        if (fFound)
            fprintf(f, "square (%ld, %ld)-(%ld, %ld)\n", rc.left, rc.top, rc.right, rc.bottom);
        else
            fprintf(f, "no square\n");
    }
    fclose(f);
    TerminateProcess(GetCurrentProcess(), 0);       // no XAML teardown to wait for
}
