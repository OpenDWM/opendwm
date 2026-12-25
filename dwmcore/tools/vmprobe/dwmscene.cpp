// A fixed desktop for the real DWM on the Windows 7 VM: every kind of window content in deterministic positions. dwmcompare.sh
// (host) runs it under the original dwmcore.dll and under ours and compares screenshots.
//
//   dwmscene [seconds]
//
// Windows, left to right, top to bottom, 240 x 180 each, on a black full-screen backdrop:
//   gdi, gdi updated after 1 s, layered with constant alpha, per-pixel alpha, colour key, region, glass client,
//   blur behind, D3D9, D3D9Ex FlipEx, DXGI (D3D11 on any feature level), thumbnail of the first, magnifier,
//   protected content, a window redrawn each 100 ms.

#include <windows.h>
#include <dwmapi.h>
#include <d3d9.h>
#include <d3d11.h>
#include <magnification.h>
#include <stdio.h>

#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "d3d9.lib")
#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")

static const int c_cx = 240;
static const int c_cy = 180;
static const int c_cColumns = 6;

static HINSTANCE g_hInstance;
static HWND g_rgWindows[16];
static int g_cWindows;
static int g_tick;
static FILE *g_log;

static void Log(const char *psz, HRESULT hr)
{
    fprintf(g_log, "%s: 0x%08X\n", psz, (unsigned)hr);
    fflush(g_log);
}

static int g_xOffset; // The second number on the command line: moves the windows, across two displays.

static void Slot(int i, int *px, int *py)
{
    *px = g_xOffset + 10 + (i % c_cColumns) * (c_cx + 30);
    *py = 10 + (i / c_cColumns) * (c_cy + 40);
}

static void Paint(HDC hdc, int index)
{
    RECT rc = {0, 0, c_cx, c_cy};
    HBRUSH hbr = CreateSolidBrush(RGB(40 * (index % 6), 255 - 30 * (index % 8), 80 + 10 * index));
    FillRect(hdc, &rc, hbr);
    DeleteObject(hbr);
    for (int i = 0; i < 8; i++)
    {
        RECT rcBar = {10 + i * 20, 10, 25 + i * 20, 60 + i * 5};
        HBRUSH hbrBar = CreateSolidBrush(RGB(i * 36, 255 - i * 36, 128));
        FillRect(hdc, &rcBar, hbrBar);
        DeleteObject(hbrBar);
    }
    char sz[32];
    int cch = wsprintfA(sz, "window %d", index);
    SetBkMode(hdc, TRANSPARENT);
    TextOutA(hdc, 10, 100, sz, cch);
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    int index = (int)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    switch (msg)
    {
    case WM_PAINT:
    {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        if (index == 6 || index == 7)
        {
            RECT rc;
            GetClientRect(hwnd, &rc);
            FillRect(hdc, &rc, (HBRUSH)GetStockObject(BLACK_BRUSH));
        }
        else
        {
            Paint(hdc, index + (index == 1 ? g_tick / 10 : 0) + (index == 15 ? g_tick : 0));
        }
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_DESTROY:
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

static HWND MakeWindow(DWORD exStyle, DWORD style, int index)
{
    int x, y;
    Slot(index, &x, &y);
    RECT rc = {0, 0, c_cx, c_cy};
    AdjustWindowRectEx(&rc, style, FALSE, exStyle);
    HWND hwnd = CreateWindowExW(exStyle | WS_EX_TOPMOST, L"dwmscene", L"dwmscene", style, x, y, rc.right - rc.left,
                                rc.bottom - rc.top, nullptr, nullptr, g_hInstance, nullptr);
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, index);
    g_rgWindows[index] = hwnd;
    g_cWindows = index + 1;
    return hwnd;
}

static void Show(HWND hwnd)
{
    ShowWindow(hwnd, SW_SHOWNOACTIVATE);
    UpdateWindow(hwnd);
}

static void SetPerPixelAlpha(HWND hwnd)
{
    BITMAPINFO bmi = {};
    bmi.bmiHeader.biSize = sizeof(bmi.bmiHeader);
    bmi.bmiHeader.biWidth = c_cx;
    bmi.bmiHeader.biHeight = -c_cy;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    void *pv = nullptr;
    HDC hdcScreen = GetDC(nullptr);
    HDC hdc = CreateCompatibleDC(hdcScreen);
    HBITMAP hbm = CreateDIBSection(hdc, &bmi, DIB_RGB_COLORS, &pv, nullptr, 0);
    SelectObject(hdc, hbm);
    DWORD *pdw = static_cast<DWORD *>(pv);
    for (int y = 0; y < c_cy; y++)
    {
        for (int x = 0; x < c_cx; x++)
        {
            DWORD a = x * 255 / c_cx;
            DWORD r = a, g = a * y / c_cy, b = a - a * y / c_cy;
            pdw[y * c_cx + x] = (a << 24) | (r << 16) | (g << 8) | b;
        }
    }
    POINT ptSrc = {0, 0};
    SIZE size = {c_cx, c_cy};
    BLENDFUNCTION bf = {AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    int x, y;
    Slot(3, &x, &y);
    POINT ptDst = {x, y};
    BOOL f = UpdateLayeredWindow(hwnd, hdcScreen, &ptDst, &size, hdc, &ptSrc, 0, &bf, ULW_ALPHA);
    Log("UpdateLayeredWindow", f ? S_OK : HRESULT_FROM_WIN32(GetLastError()));
    DeleteDC(hdc);
    DeleteObject(hbm);
    ReleaseDC(nullptr, hdcScreen);
}

static IDirect3DDevice9 *g_pD3D9Device;
static IDirect3DDevice9Ex *g_pD3D9ExDevice;
static IDXGISwapChain *g_pSwapChain;
static ID3D11DeviceContext *g_pContext;
static ID3D11RenderTargetView *g_pView;

static void InitD3D9(HWND hwnd)
{
    IDirect3D9 *pD3D = Direct3DCreate9(D3D_SDK_VERSION);
    if (!pD3D)
    {
        Log("Direct3DCreate9", E_FAIL);
        return;
    }
    D3DPRESENT_PARAMETERS pp = {};
    pp.Windowed = TRUE;
    pp.SwapEffect = D3DSWAPEFFECT_DISCARD;
    pp.hDeviceWindow = hwnd;
    pp.BackBufferFormat = D3DFMT_X8R8G8B8;
    pp.PresentationInterval = D3DPRESENT_INTERVAL_ONE;
    HRESULT hr = pD3D->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, hwnd, D3DCREATE_SOFTWARE_VERTEXPROCESSING, &pp,
                                    &g_pD3D9Device);
    Log("D3D9 CreateDevice", hr);
}

static void InitD3D9Ex(HWND hwnd)
{
    IDirect3D9Ex *pD3D = nullptr;
    HRESULT hr = Direct3DCreate9Ex(D3D_SDK_VERSION, &pD3D);
    Log("Direct3DCreate9Ex", hr);
    if (FAILED(hr))
        return;
    D3DPRESENT_PARAMETERS pp = {};
    pp.Windowed = TRUE;
    pp.SwapEffect = D3DSWAPEFFECT_FLIPEX;
    pp.BackBufferCount = 2;
    pp.BackBufferWidth = c_cx;
    pp.BackBufferHeight = c_cy;
    pp.hDeviceWindow = hwnd;
    pp.BackBufferFormat = D3DFMT_X8R8G8B8;
    pp.PresentationInterval = D3DPRESENT_INTERVAL_ONE;
    hr = pD3D->CreateDeviceEx(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, hwnd, D3DCREATE_SOFTWARE_VERTEXPROCESSING, &pp, nullptr,
                              &g_pD3D9ExDevice);
    Log("D3D9Ex CreateDeviceEx FlipEx", hr);
}

static void InitDxgi(HWND hwnd)
{
    DXGI_SWAP_CHAIN_DESC desc = {};
    desc.BufferDesc.Width = c_cx;
    desc.BufferDesc.Height = c_cy;
    desc.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.BufferCount = 1;
    desc.OutputWindow = hwnd;
    desc.Windowed = TRUE;
    ID3D11Device *pDevice = nullptr;
    HRESULT hr = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION,
                                               &desc, &g_pSwapChain, &pDevice, nullptr, &g_pContext);
    Log("D3D11CreateDeviceAndSwapChain", hr);
    if (FAILED(hr))
        return;
    ID3D11Texture2D *pBuffer = nullptr;
    g_pSwapChain->GetBuffer(0, IID_PPV_ARGS(&pBuffer));
    pDevice->CreateRenderTargetView(pBuffer, nullptr, &g_pView);
    pBuffer->Release();
}

static void DrawDx()
{
    if (g_pD3D9Device)
    {
        g_pD3D9Device->Clear(0, nullptr, D3DCLEAR_TARGET, D3DCOLOR_XRGB(200, 40, 40), 1.0f, 0);
        D3DRECT rc = {20, 20, 120, 90};
        g_pD3D9Device->Clear(1, &rc, D3DCLEAR_TARGET, D3DCOLOR_XRGB(255, 255, 0), 1.0f, 0);
        g_pD3D9Device->Present(nullptr, nullptr, nullptr, nullptr);
    }
    if (g_pD3D9ExDevice)
    {
        g_pD3D9ExDevice->Clear(0, nullptr, D3DCLEAR_TARGET, D3DCOLOR_XRGB(40, 200, 40), 1.0f, 0);
        D3DRECT rc = {20, 20, 120, 90};
        g_pD3D9ExDevice->Clear(1, &rc, D3DCLEAR_TARGET, D3DCOLOR_XRGB(255, 0, 255), 1.0f, 0);
        HRESULT hr = g_pD3D9ExDevice->PresentEx(nullptr, nullptr, nullptr, nullptr, 0);
        if (FAILED(hr))
            Log("PresentEx", hr);
    }
    if (g_pSwapChain)
    {
        const float rgColor[4] = {0.15f, 0.25f, 0.85f, 1.0f};
        g_pContext->ClearRenderTargetView(g_pView, rgColor);
        g_pSwapChain->Present(1, 0);
    }
}

typedef BOOL(WINAPI *PFNSETAFFINITY)(HWND, DWORD);

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR pszCmd, int)
{
    g_hInstance = hInstance;
    g_log = fopen("C:\\dwmcore_test\\scene.log", "w");
    while (*pszCmd && (*pszCmd < L'0' || *pszCmd > L'9'))
        pszCmd++;
    int seconds = pszCmd[0] ? _wtoi(pszCmd) : 20;
    while (*pszCmd >= L'0' && *pszCmd <= L'9')
        pszCmd++;
    while (*pszCmd && (*pszCmd < L'0' || *pszCmd > L'9'))
        pszCmd++;
    g_xOffset = pszCmd[0] ? _wtoi(pszCmd) : 0;

    SetProcessDPIAware();
    WNDCLASSW wc = {};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = L"dwmscene";
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    RegisterClassW(&wc);

    // The backdrop hides whatever else is on the screen.
    HWND hwndBack = CreateWindowExW(0, L"dwmscene", L"backdrop", WS_POPUP, 0, 0, GetSystemMetrics(SM_CXSCREEN),
                                    GetSystemMetrics(SM_CYSCREEN) - 40, nullptr, nullptr, hInstance, nullptr);
    SetWindowLongPtrW(hwndBack, GWLP_USERDATA, 6);
    ShowWindow(hwndBack, SW_SHOW);
    UpdateWindow(hwndBack);

    const DWORD c_style = WS_OVERLAPPEDWINDOW;
    Show(MakeWindow(0, WS_POPUP, 0));
    Show(MakeWindow(0, c_style, 1));

    HWND hwnd = MakeWindow(WS_EX_LAYERED, WS_POPUP, 2);
    SetLayeredWindowAttributes(hwnd, 0, 128, LWA_ALPHA);
    Show(hwnd);

    hwnd = MakeWindow(WS_EX_LAYERED, WS_POPUP, 3);
    SetPerPixelAlpha(hwnd);
    ShowWindow(hwnd, SW_SHOWNOACTIVATE);

    hwnd = MakeWindow(WS_EX_LAYERED, WS_POPUP, 4);
    SetLayeredWindowAttributes(hwnd, RGB(40 * 4, 255 - 120, 120), 0, LWA_COLORKEY);
    Show(hwnd);

    hwnd = MakeWindow(0, WS_POPUP, 5);
    SetWindowRgn(hwnd, CreateEllipticRgn(0, 0, c_cx, c_cy), TRUE);
    Show(hwnd);

    hwnd = MakeWindow(0, c_style, 6);
    MARGINS margins = {-1, -1, -1, -1};
    Log("DwmExtendFrameIntoClientArea", DwmExtendFrameIntoClientArea(hwnd, &margins));
    Show(hwnd);

    hwnd = MakeWindow(0, c_style, 7);
    DWM_BLURBEHIND bb = {};
    bb.dwFlags = DWM_BB_ENABLE | DWM_BB_BLURREGION;
    bb.fEnable = TRUE;
    bb.hRgnBlur = CreateEllipticRgn(10, 10, 200, 150);
    Log("DwmEnableBlurBehindWindow", DwmEnableBlurBehindWindow(hwnd, &bb));
    Show(hwnd);

    hwnd = MakeWindow(0, WS_POPUP, 8);
    Show(hwnd);
    InitD3D9(hwnd);

    hwnd = MakeWindow(0, WS_POPUP, 9);
    Show(hwnd);
    InitD3D9Ex(hwnd);

    hwnd = MakeWindow(0, WS_POPUP, 10);
    Show(hwnd);
    InitDxgi(hwnd);

    hwnd = MakeWindow(0, WS_POPUP, 11);
    Show(hwnd);
    HTHUMBNAIL hThumbnail = nullptr;
    HRESULT hr = DwmRegisterThumbnail(hwnd, g_rgWindows[0], &hThumbnail);
    Log("DwmRegisterThumbnail", hr);
    if (SUCCEEDED(hr))
    {
        DWM_THUMBNAIL_PROPERTIES props = {};
        props.dwFlags = DWM_TNP_RECTDESTINATION | DWM_TNP_VISIBLE | DWM_TNP_OPACITY;
        RECT rcDest = {10, 10, 130, 100};
        props.rcDestination = rcDest;
        props.opacity = 200;
        props.fVisible = TRUE;
        Log("DwmUpdateThumbnailProperties", DwmUpdateThumbnailProperties(hThumbnail, &props));
    }

    // The magnifier: a host window with a child that shows the first window at 2x.
    HMODULE hMag = LoadLibraryW(L"Magnification.dll");
    typedef BOOL(WINAPI * PFNMAGINIT)();
    typedef BOOL(WINAPI * PFNMAGSOURCE)(HWND, RECT);
    typedef BOOL(WINAPI * PFNMAGTRANSFORM)(HWND, PMAGTRANSFORM);
    PFNMAGINIT pfnInit = hMag ? (PFNMAGINIT)GetProcAddress(hMag, "MagInitialize") : nullptr;
    if (pfnInit && pfnInit())
    {
        hwnd = MakeWindow(0, WS_POPUP, 12);
        HWND hwndMag = CreateWindowExW(0, WC_MAGNIFIERW, L"mag", WS_CHILD | WS_VISIBLE, 0, 0, c_cx, c_cy, hwnd, nullptr,
                                       hInstance, nullptr);
        MAGTRANSFORM transform = {};
        transform.v[0][0] = 2.0f;
        transform.v[1][1] = 2.0f;
        transform.v[2][2] = 1.0f;
        ((PFNMAGTRANSFORM)GetProcAddress(hMag, "MagSetWindowTransform"))(hwndMag, &transform);
        RECT rcSource = {10, 10, 130, 100};
        Log("MagSetWindowSource",
            ((PFNMAGSOURCE)GetProcAddress(hMag, "MagSetWindowSource"))(hwndMag, rcSource) ? S_OK : E_FAIL);
        Show(hwnd);
    }

    hwnd = MakeWindow(0, WS_POPUP, 13);
    PFNSETAFFINITY pfnAffinity =
        (PFNSETAFFINITY)GetProcAddress(GetModuleHandleW(L"user32.dll"), "SetWindowDisplayAffinity");
    if (pfnAffinity)
        Log("SetWindowDisplayAffinity", pfnAffinity(hwnd, 1) ? S_OK : HRESULT_FROM_WIN32(GetLastError()));
    Show(hwnd);

    Show(MakeWindow(WS_EX_TOOLWINDOW, WS_CAPTION | WS_SYSMENU | WS_THICKFRAME, 14));
    Show(MakeWindow(0, WS_POPUP, 15));

    DWORD tEnd = GetTickCount() + seconds * 1000;
    SetTimer(nullptr, 1, 100, nullptr);
    while (GetTickCount() < tEnd)
    {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
        {
            if (msg.message == WM_TIMER && !msg.hwnd)
            {
                g_tick++;
                if (g_tick <= 20)
                    InvalidateRect(g_rgWindows[15], nullptr, FALSE);
                if (g_tick == 10)
                    InvalidateRect(g_rgWindows[1], nullptr, FALSE);
                DrawDx();
            }
            DispatchMessageW(&msg);
        }
        MsgWaitForMultipleObjects(0, nullptr, FALSE, 20, QS_ALLINPUT);
    }
    fprintf(g_log, "done\n");
    fclose(g_log);
    return 0;
}
