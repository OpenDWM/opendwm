// inputprobe.exe <out.log> [case prefix]...: which window hears the mouse, the wheel, touch and a pen, where windows of
// every kind lie over each other. For comparing two DWMs: run it under each and compare the logs. From build 15063
// win32k asks the DWM for each hit test (docs/win10-19041-plan.md §6, 2026-12-24).
//
// It injects the input itself (SendInput, InjectTouchInput, InjectSyntheticPointerInput), so it needs a desktop nobody
// uses: a virtual machine. "back" is a plain window at (200, 200), 600x400; each case puts a window "front" over a part of
// it, at (300, 280), 300x200, and sends every input at some points. A line has the case, the input, the point, and what
// the windows heard, with client coordinates. No window is activated or moved by the input.
//
// "dialog" and "dialog.modal" test the part of a Windows 7 frame outside the window, which only the windows of a program
// marked for a Windows before 6.0 have: run them in a copy with "editbin /subsystem:console,5.02".
//
// Build (from the repo root, in a VS x64 prompt with the 10.0.19041.0 SDK):
//   cl /nologo /O2 /MT /W3 /std:c++17 tools\win10\inputprobe\inputprobe.cpp /Fe:build\inputprobe\inputprobe.exe
//      /Fo:build\inputprobe\ /link user32.lib gdi32.lib dwmapi.lib dcomp.lib d3d11.lib

#define _WIN32_WINNT 0x0A00
#include <windows.h>
#include <windowsx.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <d3d11.h>
#include <dcomp.h>
#include <dwmapi.h>

static const int c_x = 200, c_y = 200, c_cx = 600, c_cy = 400;     // back
static const int c_fx = 300, c_fy = 280, c_fcx = 300, c_fcy = 200;  // front
static FILE *g_f;
static std::string g_heard;
static const char *g_case;
static int g_argc;
static char **g_argv;

struct Window
{
    HWND hwnd;
    const char *name;
    bool fLegacy;           // DefWindowProc gets the pointer messages: a tap is a click
    bool fTransparent;      // answers HTTRANSPARENT
    bool fDialog;           // takes the mouse from a press on a caption button to the release
};
static Window g_rg[16];
static int g_c;

static Window *Find(HWND hwnd)
{
    for (int i = 0; i < g_c; ++i)
    {
        if (g_rg[i].hwnd == hwnd)
            return &g_rg[i];
    }
    return nullptr;
}

static void Hear(HWND hwnd, const char *what, LPARAM lParam, bool fScreen)
{
    POINT pt = {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
    if (fScreen)
        ScreenToClient(hwnd, &pt);
    const Window *p = Find(hwnd);
    char sz[128];
    sprintf_s(sz, " %s:%s(%d,%d)", p ? p->name : "?", what, pt.x, pt.y);
    // A move or an update is heard more than once.
    if (g_heard.find(sz) == std::string::npos)
        g_heard += sz;
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    const Window *p = Find(hwnd);
    switch (msg)
    {
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_POINTERACTIVATE: return PA_NOACTIVATE;
    case WM_NCHITTEST:
        if (p && p->fTransparent)
            return HTTRANSPARENT;
        break;
    case WM_MOUSEMOVE: Hear(hwnd, "move", lParam, false); return 0;
    case WM_LBUTTONDOWN: Hear(hwnd, "down", lParam, false); return 0;
    case WM_LBUTTONUP: Hear(hwnd, "up", lParam, false); ReleaseCapture(); return 0;
    case WM_RBUTTONDOWN: Hear(hwnd, "rdown", lParam, false); return 0;
    case WM_SYSCOMMAND:                 // two taps on a caption maximize
        if ((wParam & 0xFFF0) == SC_MOVE || (wParam & 0xFFF0) == SC_SIZE)
        {
            Hear(hwnd, "moveloop", lParam, true);
            SetCapture(hwnd);
        }
        return 0;
    case WM_SETCURSOR:
        if ((short)LOWORD(lParam) == HTERROR && HIWORD(lParam) != WM_MOUSEMOVE)
            Hear(hwnd, "error", 0, false);
        break;
    case WM_NCLBUTTONDBLCLK: msg = WM_NCLBUTTONDOWN; // fall through
    case WM_NCLBUTTONDOWN: case WM_NCLBUTTONUP: case WM_NCMOUSEMOVE:
    {
        char sz[32];
        sprintf_s(sz, "%s-%d", msg == WM_NCLBUTTONDOWN ? "ncdown" : msg == WM_NCLBUTTONUP ? "ncup" : "ncmove", (int)wParam);
        Hear(hwnd, sz, lParam, true);
        // A dialog has the mouse until the release, as in DefWindowProc's loops (which would keep this thread, the one
        // that injects the input).
        if (p && p->fDialog && msg == WM_NCLBUTTONDOWN && wParam >= HTMINBUTTON)
            SetCapture(hwnd);
        return 0;
    }
    case WM_MOUSEWHEEL: Hear(hwnd, "wheel", lParam, true); return 0;
    case WM_MOUSEHWHEEL: Hear(hwnd, "hwheel", lParam, true); return 0;
    case WM_POINTERENTER: Hear(hwnd, "enter", lParam, true); break;
    case WM_POINTERDOWN: Hear(hwnd, "pdown", lParam, true); break;
    case WM_POINTERUP: Hear(hwnd, "pup", lParam, true); break;
    case WM_NCPOINTERDOWN: Hear(hwnd, "ncpdown", lParam, true); break;
    case WM_NCPOINTERUP: Hear(hwnd, "ncpup", lParam, true); break;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT:
    {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc;
        GetClientRect(hwnd, &rc);
        SetDCBrushColor(hdc, (COLORREF)GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        FillRect(hdc, &rc, (HBRUSH)GetStockObject(DC_BRUSH));
        // The colour key's: the left half.
        rc.right = rc.right / 2;
        if (GetWindowLongW(hwnd, GWL_EXSTYLE) & WS_EX_LAYERED)
        {
            SetDCBrushColor(hdc, RGB(255, 0, 255));
            FillRect(hdc, &rc, (HBRUSH)GetStockObject(DC_BRUSH));
        }
        EndPaint(hwnd, &ps);
        return 0;
    }
    }
    if (msg >= WM_NCPOINTERUPDATE && msg <= WM_POINTERHWHEEL && p && !p->fLegacy)
        return 0;
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

static HWND Make(const char *name, DWORD exStyle, DWORD style, int x, int y, int cx, int cy, COLORREF color,
                 HWND hwndParent = nullptr)
{
    HWND hwnd = CreateWindowExW(exStyle | (hwndParent ? 0 : WS_EX_TOPMOST | WS_EX_TOOLWINDOW), L"inputprobe", L"inputprobe",
                                style, x, y, cx, cy, hwndParent, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (!hwnd)
    {
        fprintf(g_f, "%s: no window %s %lu\n", g_case, name, GetLastError());
        return nullptr;
    }
    g_rg[g_c++] = {hwnd, name};
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, color);
    return hwnd;
}

static HWND Front(DWORD exStyle, DWORD style = WS_POPUP)
{
    return Make("front", exStyle, style, c_fx, c_fy, c_fcx, c_fcy, RGB(0, 90, 200));
}

static HWND Dialog()
{
    HWND hwnd = Make("front", WS_EX_DLGMODALFRAME, WS_POPUP | WS_CAPTION | WS_SYSMENU, c_fx, c_fy, c_fcx, c_fcy,
                     RGB(0, 90, 200), g_rg[0].hwnd);
    Find(hwnd)->fLegacy = true;
    Find(hwnd)->fDialog = true;
    return hwnd;
}

static void Pump(DWORD ms)
{
    const ULONGLONG end = GetTickCount64() + ms;
    for (;;)
    {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
        {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        const ULONGLONG now = GetTickCount64();
        if (now >= end)
            return;
        MsgWaitForMultipleObjects(0, nullptr, FALSE, (DWORD)(end - now), QS_ALLINPUT);
    }
}

// Shown, and in a few frames of the DWM's.
static void Show(HWND hwnd)
{
    ShowWindow(hwnd, SW_SHOWNOACTIVATE);
    UpdateWindow(hwnd);
}

// ---- Input ----------------------------------------------------------------------------------------------------------

static void Mouse(int x, int y, DWORD flags, DWORD data = 0)
{
    INPUT in = {INPUT_MOUSE};
    const int cx = GetSystemMetrics(SM_CXSCREEN), cy = GetSystemMetrics(SM_CYSCREEN);
    in.mi.dx = (x * 65536 + 32768) / cx;
    in.mi.dy = (y * 65536 + 32768) / cy;
    in.mi.dwFlags = flags | MOUSEEVENTF_ABSOLUTE;
    in.mi.mouseData = data;
    SendInput(1, &in, sizeof(in));
}

typedef HANDLE(WINAPI *PFN_CreateSyntheticPointerDevice)(POINTER_INPUT_TYPE type, ULONG cMax, int feedback);
struct PointerTypeInfo       // the SDK's POINTER_TYPE_INFO
{
    POINTER_INPUT_TYPE type;
    union
    {
        POINTER_TOUCH_INFO touch;
        POINTER_PEN_INFO pen;
    };
};
typedef BOOL(WINAPI *PFN_InjectSyntheticPointerInput)(HANDLE h, const PointerTypeInfo *prg, UINT32 c);
static HANDLE g_hPen;
static PFN_InjectSyntheticPointerInput g_pfnInject;

static void Touch(int x, int y, UINT flags)
{
    POINTER_TOUCH_INFO t = {};
    t.pointerInfo.pointerType = PT_TOUCH;
    t.pointerInfo.pointerFlags = flags;
    t.pointerInfo.ptPixelLocation = {x, y};
    t.touchMask = TOUCH_MASK_CONTACTAREA;
    t.rcContact = {x - 1, y - 1, x + 1, y + 1};
    if (!InjectTouchInput(1, &t))
        g_heard += " (touch not injected)";
}

static void Pen(int x, int y, UINT flags)
{
    PointerTypeInfo t = {PT_PEN};
    t.pen.pointerInfo.pointerType = PT_PEN;
    t.pen.pointerInfo.pointerFlags = flags;
    t.pen.pointerInfo.ptPixelLocation = {x, y};
    t.pen.penMask = PEN_MASK_PRESSURE;
    t.pen.pressure = flags & POINTER_FLAG_INCONTACT ? 512 : 0;
    if (!g_hPen || !g_pfnInject(g_hPen, &t, 1))
        g_heard += " (pen not injected)";
}

static const UINT c_contact = POINTER_FLAG_INRANGE | POINTER_FLAG_INCONTACT;

static void Line(const char *input, const char *where)
{
    Pump(60);
    fprintf(g_f, "%-14s %-8s %-6s%s\n", g_case, where, input, g_heard.empty() ? " nobody" : g_heard.c_str());
    fflush(g_f);
    g_heard.clear();
}

static void Input(const char *where, int x, int y)
{
    Mouse(20, 600, MOUSEEVENTF_MOVE);           // from elsewhere
    Pump(30);
    g_heard.clear();
    Mouse(x, y, MOUSEEVENTF_MOVE);
    Pump(30);
    Mouse(x, y, MOUSEEVENTF_LEFTDOWN);
    Pump(20);
    Mouse(x, y, MOUSEEVENTF_LEFTUP);
    Line("mouse", where);
    Mouse(x, y, MOUSEEVENTF_WHEEL, (DWORD)-120);
    Pump(20);
    Mouse(x, y, MOUSEEVENTF_HWHEEL, 120);
    Line("wheel", where);
    Mouse(20, 600, MOUSEEVENTF_MOVE);
    Pump(30);
    g_heard.clear();
    Touch(x, y, c_contact | POINTER_FLAG_DOWN);
    Pump(30);
    Touch(x, y, POINTER_FLAG_UP);
    Line("touch", where);
    Pen(x, y, POINTER_FLAG_INRANGE | POINTER_FLAG_UPDATE);
    Pump(20);
    Pen(x, y, c_contact | POINTER_FLAG_DOWN);
    Pump(30);
    Pen(x, y, POINTER_FLAG_INRANGE | POINTER_FLAG_UP);
    Pump(20);
    Pen(x, y, POINTER_FLAG_UPDATE);
    Line("pen", where);
}

// ---- The cases ------------------------------------------------------------------------------------------------------

// "back", the case's windows (fnMake), the inputs (fnInput; default: at the front's left and right halves), and the end.
template <typename M, typename I> static void Run(const char *name, M fnMake, I fnInput)
{
    bool fRun = g_argc <= 2;
    for (int i = 2; i < g_argc; ++i)
        fRun = fRun || !strncmp(name, g_argv[i], strlen(g_argv[i]));
    if (!fRun)
        return;
    g_case = name;
    Show(Make("back", 0, WS_POPUP, c_x, c_y, c_cx, c_cy, RGB(60, 60, 60)));
    fnMake();
    Pump(200);
    fnInput();
    while (g_c)
    {
        --g_c;
        if (IsWindow(g_rg[g_c].hwnd))
            DestroyWindow(g_rg[g_c].hwnd);
    }
    Pump(50);
    g_heard.clear();
}

static void Halves()
{
    Input("left", c_fx + 60, c_fy + 90);
    Input("right", c_fx + 220, c_fy + 90);
}

static void OnePoint()
{
    Input("in", c_fx + 60, c_fy + 90);
}

static void Layer(HWND hwnd)        // UpdateLayeredWindow: the left half's alpha is 0
{
    BITMAPINFO bmi = {{sizeof(BITMAPINFOHEADER), c_fcx, -c_fcy, 1, 32}};
    DWORD *pBits;
    HDC hdc = CreateCompatibleDC(nullptr);
    HBITMAP hbm = CreateDIBSection(hdc, &bmi, DIB_RGB_COLORS, (void **)&pBits, nullptr, 0);
    HGDIOBJ hOld = SelectObject(hdc, hbm);
    for (int i = 0; i < c_fcx * c_fcy; ++i)
        pBits[i] = i % c_fcx < c_fcx / 2 ? 0 : 0xFF0060C0;
    SIZE size = {c_fcx, c_fcy};
    POINT zero = {};
    BLENDFUNCTION blend = {AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    UpdateLayeredWindow(hwnd, nullptr, nullptr, &size, hdc, &zero, 0, &blend, ULW_ALPHA);
    SelectObject(hdc, hOld);
    DeleteObject(hbm);
    DeleteDC(hdc);
}

// Tiles of 20x20 in columns, each a visual of its own with content, the mouse's wheel (or its left button) on it attached
// to hwndTo.
static IDCompositionDevice *g_pDevice;
static IDCompositionTarget *g_pTarget;
static const int c_tiles = 80;

static bool Tiles(HWND hwnd, HWND hwndTo, bool fDrag)
{
    ID3D11Device *pD3D = nullptr;
    IDXGIDevice *pDxgi = nullptr;
    if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0,
                                 D3D11_SDK_VERSION, &pD3D, nullptr, nullptr)) ||
        FAILED(pD3D->QueryInterface(IID_PPV_ARGS(&pDxgi))) ||
        FAILED(DCompositionCreateDevice(pDxgi, IID_PPV_ARGS(&g_pDevice))) ||
        FAILED(g_pDevice->CreateTargetForHwnd(hwnd, TRUE, &g_pTarget)))
        return false;
    IDCompositionSurface *pSurface = nullptr;
    HRESULT hr = g_pDevice->CreateSurface(20, 20, DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_ALPHA_MODE_PREMULTIPLIED, &pSurface);
    ID3D11Texture2D *pTexture = nullptr;
    POINT offset;
    if (SUCCEEDED(hr))
        hr = pSurface->BeginDraw(nullptr, IID_PPV_ARGS(&pTexture), &offset);
    if (SUCCEEDED(hr))
    {
        ID3D11RenderTargetView *pView = nullptr;
        ID3D11DeviceContext *pContext = nullptr;
        pD3D->GetImmediateContext(&pContext);
        if (SUCCEEDED(pD3D->CreateRenderTargetView(pTexture, nullptr, &pView)))
        {
            const float color[] = {0.9f, 0.6f, 0.1f, 1.0f};
            pContext->ClearRenderTargetView(pView, color);
            pView->Release();
        }
        pContext->Release();
        pTexture->Release();
        pSurface->EndDraw();
    }
    IDCompositionVisual *pRoot = nullptr;
    g_pDevice->CreateVisual(&pRoot);
    HRESULT hrAttach = S_OK;
    for (int i = 0; i < c_tiles; ++i)
    {
        IDCompositionVisual *pTile = nullptr;
        g_pDevice->CreateVisual(&pTile);
        pTile->SetContent(pSurface);
        pTile->SetOffsetX((float)(10 + i / 8 * 25));
        pTile->SetOffsetY((float)(i % 8 * 24));
        const HRESULT hrOne = fDrag ? DCompositionAttachMouseDragToHwnd(pTile, hwndTo, TRUE)
                                    : DCompositionAttachMouseWheelToHwnd(pTile, hwndTo, TRUE);
        if (FAILED(hrOne))
            hrAttach = hrOne;
        pRoot->AddVisual(pTile, TRUE, nullptr);
        pTile->Release();
    }
    g_pTarget->SetRoot(pRoot);
    pRoot->Release();
    if (pSurface)
        pSurface->Release();
    hr = g_pDevice->Commit();
    pDxgi->Release();
    pD3D->Release();
    if (FAILED(hrAttach) || FAILED(hr))
        fprintf(g_f, "%s: attach %08lX, commit %08lX\n", g_case, (unsigned long)hrAttach, (unsigned long)hr);
    return SUCCEEDED(hr);
}

static void ReleaseTiles()
{
    if (g_pTarget)
        g_pTarget->Release();
    if (g_pDevice)
        g_pDevice->Release();
    g_pTarget = nullptr;
    g_pDevice = nullptr;
}

static void TileInputs()
{
    Input("tile 0", c_fx + 20, c_fy + 10);
    Input("tile 79", c_fx + 10 + 9 * 25 + 10, c_fy + 7 * 24 + 10);
    Input("between", c_fx + 280, c_fy + 190);
    ReleaseTiles();
}

// "front", with its tiles' wheel attached to "child".
static void TileWindow()
{
    HWND h = Front(0);
    HWND hTo = Make("child", 0, WS_CHILD, 0, 0, 10, 10, RGB(200, 90, 0), h);
    Show(hTo);
    Show(h);
    if (!Tiles(h, hTo, false))
        fprintf(g_f, "%s: no DirectComposition\n", g_case);
}

// Click-through from now on.
static void Restyle(HWND hwnd)
{
    SetWindowLongW(hwnd, GWL_EXSTYLE, GetWindowLongW(hwnd, GWL_EXSTYLE) | WS_EX_LAYERED | WS_EX_TRANSPARENT);
    SetLayeredWindowAttributes(hwnd, 0, 128, LWA_ALPHA);
}

static HWND Unaware(DWORD exStyle)
{
    const DPI_AWARENESS_CONTEXT old = SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_UNAWARE);
    HWND h = Front(exStyle);
    SetThreadDpiAwarenessContext(old);
    SetWindowPos(h, nullptr, c_fx, c_fy, c_fcx, c_fcy, SWP_NOZORDER | SWP_NOACTIVATE);
    return h;
}

int main(int argc, char **argv)
{
    g_argc = argc;
    g_argv = argv;
    if (argc < 2 || fopen_s(&g_f, argv[1], "w"))
        return 1;
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    WNDCLASSW wc = {};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hCursor = LoadCursorW(nullptr, (LPCWSTR)IDC_ARROW);
    wc.lpszClassName = L"inputprobe";
    RegisterClassW(&wc);
    InitializeTouchInjection(1, TOUCH_FEEDBACK_NONE);
    HMODULE hUser = GetModuleHandleW(L"user32.dll");
    auto pfnCreate = (PFN_CreateSyntheticPointerDevice)GetProcAddress(hUser, "CreateSyntheticPointerDevice");
    g_pfnInject = (PFN_InjectSyntheticPointerInput)GetProcAddress(hUser, "InjectSyntheticPointerInput");
    if (pfnCreate && g_pfnInject)
        g_hPen = pfnCreate(PT_PEN, 1, 3 /* no feedback */);

    Run("plain", [] { Show(Front(0)); }, [] {
        OnePoint();
        Input("back", c_x + 40, c_y + 40);
    });
    Run("legacy", [] {
        g_rg[0].fLegacy = true;
        HWND h = Front(0);
        Find(h)->fLegacy = true;
        Show(h);
    }, [] { OnePoint(); });
    Run("region", [] {
        HWND h = Front(0);
        SetWindowRgn(h, CreateRectRgn(c_fcx / 2, 0, c_fcx, c_fcy), TRUE);
        Show(h);
    }, Halves);
    Run("constant", [] {
        HWND h = Front(WS_EX_LAYERED);
        SetLayeredWindowAttributes(h, 0, 128, LWA_ALPHA);
        Show(h);
    }, OnePoint);
    Run("colorkey", [] {
        HWND h = Front(WS_EX_LAYERED);
        SetLayeredWindowAttributes(h, RGB(255, 0, 255), 0, LWA_COLORKEY);
        Show(h);
    }, Halves);
    Run("perpixel", [] {
        HWND h = Front(WS_EX_LAYERED);
        Layer(h);
        Show(h);
    }, Halves);
    Run("transparent", [] { Show(Front(WS_EX_TRANSPARENT)); }, OnePoint);
    Run("clickthrough", [] {
        HWND h = Front(WS_EX_LAYERED | WS_EX_TRANSPARENT);
        SetLayeredWindowAttributes(h, 0, 128, LWA_ALPHA);
        Show(h);
    }, OnePoint);
    Run("httransparent", [] {
        HWND h = Front(0);
        Find(h)->fTransparent = true;
        Show(h);
    }, OnePoint);
    Run("disabled", [] {
        HWND h = Front(0);
        EnableWindow(h, FALSE);
        Show(h);
    }, OnePoint);
    Run("cloaked", [] {
        HWND h = Front(0);
        BOOL f = TRUE;
        DwmSetWindowAttribute(h, 13 /* DWMWA_CLOAK */, &f, sizeof(f));
        Show(h);
    }, OnePoint);
    Run("nobitmap", [] { Show(Front(WS_EX_NOREDIRECTIONBITMAP)); }, OnePoint);
    Run("child", [] {
        HWND h = Front(0, WS_POPUP | WS_CLIPCHILDREN);
        Show(Make("child", 0, WS_CHILD, 20, 20, 120, 160, RGB(200, 90, 0), h));
        Show(h);
    }, Halves);
    Run("child.region", [] {
        HWND h = Front(0, WS_POPUP);
        HWND hChild = Make("child", 0, WS_CHILD, 0, 0, c_fcx, c_fcy, RGB(200, 90, 0), h);
        SetWindowRgn(hChild, CreateRectRgn(c_fcx / 2, 0, c_fcx, c_fcy), TRUE);
        Show(hChild);
        Show(h);
    }, Halves);
    Run("child.layered", [] {
        HWND h = Front(0, WS_POPUP);
        HWND hChild = Make("child", WS_EX_LAYERED, WS_CHILD, 0, 0, c_fcx, c_fcy, RGB(200, 90, 0), h);
        SetLayeredWindowAttributes(hChild, RGB(255, 0, 255), 0, LWA_COLORKEY);
        Show(hChild);
        Show(h);
    }, Halves);
    Run("moved", [] { Show(Front(0)); }, [] {
        // At once after a move: no frame of the DWM's in between is sure.
        SetWindowPos(g_rg[1].hwnd, nullptr, c_fx + 150, c_fy, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        Input("left", c_fx + 60, c_fy + 90);
        Input("right", c_fx + 220, c_fy + 90);
    });
    Run("order", [] { Show(Front(0)); }, [] {
        SetWindowPos(g_rg[0].hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOSIZE | SWP_NOMOVE | SWP_NOACTIVATE);
        OnePoint();
    });
    Run("hidden", [] { Show(Front(0)); }, [] {
        ShowWindow(g_rg[1].hwnd, SW_HIDE);
        OnePoint();
    });
    // Three over each other, the middle one with a hole, the front one's pixels transparent.
    Run("stack", [] {
        HWND h = Make("middle", 0, WS_POPUP, c_fx, c_fy, c_fcx, c_fcy, RGB(0, 160, 60));
        SetWindowRgn(h, CreateRectRgn(0, 0, c_fcx, c_fcy / 2), TRUE);
        Show(h);
        h = Front(WS_EX_LAYERED);
        Layer(h);
        Show(h);
    }, [] {
        Input("top", c_fx + 60, c_fy + 40);
        Input("bottom", c_fx + 60, c_fy + 160);
    });
    auto frame = [] {
        HWND h = Make("front", 0, WS_OVERLAPPEDWINDOW, c_fx, c_fy, c_fcx, c_fcy, RGB(0, 90, 200));
        SetWindowLongW(h, GWL_EXSTYLE, GetWindowLongW(h, GWL_EXSTYLE) & ~WS_EX_TOOLWINDOW);
        SetWindowPos(h, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOSIZE | SWP_NOMOVE | SWP_NOACTIVATE | SWP_FRAMECHANGED);
        Find(h)->fLegacy = true;
        Show(h);
    };
    Run("frame", frame, [] {
        RECT rc;
        GetWindowRect(g_rg[1].hwnd, &rc);
        Input("caption", rc.left + 100, rc.top + 14);
        Input("top", rc.left + 100, rc.top + 2);
        Input("left", rc.left + 2, rc.top + 120);
        Input("corner", rc.right - 3, rc.bottom - 3);
        Input("close", rc.right - 28, rc.top + 10);
        Input("ring.l", rc.left - 3, rc.top + 120);     // outside the window, in Windows 7's frame
        Input("ring.t", rc.left + 100, rc.top - 3);
        Input("ring.x", rc.right - 28, rc.top - 2);
        Input("beyond", rc.left - 12, rc.top + 120);
    });
    // A dialog's frame over its owner, a window of the same thread, which must hear nothing of it. The owner is as it is,
    // and disabled, as by a modal dialog: then win32k's hit test of it gives HTERROR, and DefWindowProc beeps.
    auto ring = [] {
        RECT rc;
        GetWindowRect(g_rg[1].hwnd, &rc);
        Input("ring.l", rc.left - 3, rc.top + 120);
        Input("ring.t", rc.left + 100, rc.top - 3);
        Input("ring.x", rc.right - 28, rc.top - 2);
        Input("ring.b", rc.left + 100, rc.bottom + 2);
        Input("caption", rc.left + 100, rc.top + 14);
        Input("beyond", rc.left - 12, rc.top + 120);
    };
    Run("dialog", [] { Show(Dialog()); }, ring);
    Run("dialog.modal", [] {
        HWND h = Dialog();
        EnableWindow(g_rg[0].hwnd, FALSE);
        Show(h);
    }, ring);
    // A window's frame edge under a window with a hole there, and under one that covers it.
    Run("frame.under", [] {
        HWND h = Make("middle", 0, WS_OVERLAPPEDWINDOW, c_fx, c_fy, c_fcx, c_fcy, RGB(0, 160, 60));
        Show(h);
        h = Make("front", 0, WS_POPUP, c_fx - 60, c_fy + 40, 120, 120, RGB(0, 90, 200));
        SetWindowRgn(h, CreateRectRgn(0, 60, 120, 120), TRUE);
        Show(h);
    }, [] {
        Input("hole", c_fx - 3, c_fy + 60);
        Input("covered", c_fx - 3, c_fy + 130);
    });
    Run("wheel.attached", [] {
        HWND h = Front(0);
        HWND hTo = Make("child", 0, WS_CHILD, 0, 0, 10, 10, RGB(200, 90, 0), h);
        Show(hTo);
        Show(h);
        if (!Tiles(h, hTo, false))
            fprintf(g_f, "%s: no DirectComposition\n", g_case);
    }, TileInputs);
    Run("drag.attached", [] {
        HWND h = Front(0);
        HWND hTo = Make("child", 0, WS_CHILD, 0, 0, 10, 10, RGB(200, 90, 0), h);
        Show(hTo);
        Show(h);
        if (!Tiles(h, hTo, true))
            fprintf(g_f, "%s: no DirectComposition\n", g_case);
    }, TileInputs);
    // Attached tiles seen through the hole of a window in front.
    Run("wheel.hole", [] {
        HWND h = Front(0);
        HWND hTo = Make("child", 0, WS_CHILD, 0, 0, 10, 10, RGB(200, 90, 0), h);
        Show(hTo);
        Show(h);
        if (!Tiles(h, hTo, false))
            fprintf(g_f, "%s: no DirectComposition\n", g_case);
        h = Make("over", 0, WS_POPUP, c_fx - 20, c_fy - 20, c_fcx + 40, c_fcy + 40, RGB(90, 0, 90));
        SetWindowRgn(h, CreateRectRgn(0, 0, 40 + c_fcx, 15), TRUE);
        Show(h);
    }, TileInputs);

    // Attached tiles under a window whose pixels there are transparent, and under one made click-through later.
    Run("wheel.perpixel", [] {
        TileWindow();
        HWND h = Make("over", WS_EX_LAYERED, WS_POPUP, c_fx, c_fy, c_fcx, c_fcy, RGB(90, 0, 90));
        Layer(h);
        Show(h);
    }, TileInputs);
    Run("wheel.restyled", [] {
        TileWindow();
        HWND h = Make("over", 0, WS_POPUP, c_fx, c_fy, c_fcx, c_fcy, RGB(90, 0, 90));
        Show(h);
        Pump(200);
        Restyle(h);
    }, TileInputs);
    Run("restyled", [] {
        HWND h = Front(0);
        Show(h);
        Pump(200);
        Restyle(h);
    }, OnePoint);
    // A window without DPI awareness (at 100 % the same as the others), whole, with a hole, and with a colour key.
    Run("unaware", [] { Show(Unaware(0)); }, Halves);
    Run("unaware.region", [] {
        HWND h = Unaware(0);
        const DPI_AWARENESS_CONTEXT old = SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_UNAWARE);
        RECT rc;
        GetWindowRect(h, &rc);
        SetWindowRgn(h, CreateRectRgn((rc.right - rc.left) / 2, 0, rc.right - rc.left, rc.bottom - rc.top), TRUE);
        SetThreadDpiAwarenessContext(old);
        Show(h);
    }, Halves);
    Run("unaware.key", [] {
        HWND h = Unaware(WS_EX_LAYERED);
        SetLayeredWindowAttributes(h, RGB(255, 0, 255), 0, LWA_COLORKEY);
        Show(h);
    }, Halves);
    // A frame whose left edge the window region cuts off, and the caption's left half.
    Run("frame.region", [] {
        HWND h = Make("front", 0, WS_OVERLAPPEDWINDOW, c_fx, c_fy, c_fcx, c_fcy, RGB(0, 90, 200));
        SetWindowRgn(h, CreateRectRgn(150, 0, c_fcx, c_fcy), TRUE);
        Show(h);
    }, [] {
        Input("cut", c_fx + 60, c_fy + 14);
        Input("caption", c_fx + 200, c_fy + 14);
    });
    // The same without DPI awareness, and right-to-left (its region is mirrored: the right part is cut off).
    Run("unaware.frame", [] {
        const DPI_AWARENESS_CONTEXT old = SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_UNAWARE);
        HWND h = Make("front", 0, WS_OVERLAPPEDWINDOW, c_fx, c_fy, c_fcx, c_fcy, RGB(0, 90, 200));
        SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        SetWindowPos(h, nullptr, c_fx, c_fy, c_fcx, c_fcy, SWP_NOZORDER | SWP_NOACTIVATE);
        SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_UNAWARE);
        RECT rc;
        GetWindowRect(h, &rc);
        SetWindowRgn(h, CreateRectRgn((rc.right - rc.left) / 2, 0, rc.right - rc.left, rc.bottom - rc.top), TRUE);
        SetThreadDpiAwarenessContext(old);
        Show(h);
    }, [] {
        Input("cut", c_fx + 60, c_fy + 14);
        Input("caption", c_fx + 200, c_fy + 14);
    });
    Run("frame.rtl", [] {
        HWND h = Make("front", WS_EX_LAYOUTRTL, WS_OVERLAPPEDWINDOW, c_fx, c_fy, c_fcx, c_fcy, RGB(0, 90, 200));
        SetWindowRgn(h, CreateRectRgn(150, 0, c_fcx, c_fcy), TRUE);
        Show(h);
    }, [] {
        Input("left", c_fx + 60, c_fy + 14);
        Input("right", c_fx + 200, c_fy + 14);
    });
    // Flip3D over attached tiles (OpenDWM only): its input window hears everything; a click, a tap or the pen selects a
    // window or ends it. That window is the DWM's, which only a process as privileged hears: run it as SYSTEM.
    Run("flip3d", [] {
        TileWindow();
        SetWindowPos(g_rg[0].hwnd, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOSIZE | SWP_NOMOVE | SWP_NOACTIVATE);
        SetWindowPos(g_rg[1].hwnd, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOSIZE | SWP_NOMOVE | SWP_NOACTIVATE);
    }, [] {
        const auto pfn = (HRESULT(WINAPI *)())GetProcAddress(GetModuleHandleW(L"dwmapi.dll"), MAKEINTRESOURCEA(105));
        const int x = c_fx + 245, y = c_fy + 178;
        static const char *const c_rgWith[] = {"click", "tap", "pen"};
        for (int i = 0; i < 3 && pfn; ++i)
        {
            const HRESULT hr = pfn();
            Pump(700);
            if (!FindWindowW(L"Flip3D", nullptr))
            {
                fprintf(g_f, "flip3d: %08lX, not open\n", (unsigned long)hr);
                continue;
            }
            g_heard.clear();
            Mouse(x, y, MOUSEEVENTF_MOVE);
            Pump(50);
            if (!i)
            {
                Mouse(x, y, MOUSEEVENTF_WHEEL, (DWORD)-120);
                Line("wheel", "tile 79");
                Pump(300);
                Mouse(x, y, MOUSEEVENTF_LEFTDOWN);
                Pump(50);
                Mouse(x, y, MOUSEEVENTF_LEFTUP);
            }
            else if (i == 1)
            {
                Touch(x, y, c_contact | POINTER_FLAG_DOWN);
                Pump(60);
                Touch(x, y, POINTER_FLAG_UP);
            }
            else
            {
                Pen(x, y, POINTER_FLAG_INRANGE | POINTER_FLAG_UPDATE);
                Pump(30);
                Pen(x, y, c_contact | POINTER_FLAG_DOWN);
                Pump(60);
                Pen(x, y, POINTER_FLAG_INRANGE | POINTER_FLAG_UP);
                Pump(30);
                Pen(x, y, POINTER_FLAG_UPDATE);
            }
            Line(c_rgWith[i], "tile 79");
            Pump(700);
            const bool fOpen = FindWindowW(L"Flip3D", nullptr) != nullptr;
            fprintf(g_f, "flip3d: after the %s %s\n", c_rgWith[i], fOpen ? "open" : "closed");
            if (fOpen)
                pfn();
            Pump(700);
        }
        ReleaseTiles();
    });

    fprintf(g_f, "done\n");
    fclose(g_f);
    return 0;
}
