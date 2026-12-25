// dpiprobe.exe (docs/dpi-plan.md, step 0): where windows of each DPI awareness are drawn, and where their input lands,
// under the session's DWM.
//
//   dpiprobe scale [percent [second]]
//       The primary (or the second) monitor's scale: prints it with the range it allows, or sets it live, as the Settings
//       page does.
//
//   dpiprobe run <outdir> <percent>[,<percent>...] [-noclick] [-hold <seconds>] [-features] [-child]
//       One window per case below, then for each scale in turn: sets it live, checks and captures the windows where the
//       change left them (<percent>-live.bmp), puts them back on their grid, checks and captures again
//       (<percent>-grid.bmp). Restores the first scale. <outdir>\dpiprobe.txt gets one line per window and check.
//       -features adds, at each scale: thumbnails of the windows with their source sizes (<percent>-thumbs.bmp), each
//       window maximized (-max, two captures) and minimized and restored (-restored), the hit codes along its caption
//       buttons, the unaware and the GDI-scaled child window moved, half out of its parent, hidden, shown, half
//       transparent, under and over a sibling, and out of its parent and back (-child, a capture each), and the ghosts of
//       a hung unaware and a hung per-monitor window (<percent>-ghost.bmp). -child alone runs the windows with a child
//       only, and their steps.
//
//   dpiprobe cross <outdir> <first>,<second>[;<first>,<second>...] [-noclick] [-case <prefix>] [-states]
//       Two monitors, the primary and another beside it on either side. For each pair of scales, set live with half the
//       windows on each monitor (<pair>-live.bmp), every window in turn on the first monitor, across the border, on the
//       second, across again and back, checked at each place (<pair>-<case>-across.bmp), then dragged by its caption to
//       the second monitor and back, checked halfway with the button down (<pair>-<case>-half.bmp) and at the end. With
//       -states instead: each window maximized on the second monitor and restored, then its ghost there.
//
//   dpiprobe window <case> <x> <y>
//       One window (what run starts, one process per case: until 1607 the awareness is the process's).
//
// Each client has a coloured square in every corner (red, green, blue, yellow). The probe itself is per-monitor aware,
// so user32 gives it physical rectangles: "drawn" says at how many corners the screen shows that corner's colour where
// win32k says the corner is, "input" at how many a click there reached the window in that corner. VM only: it moves
// and clicks the mouse and changes the display's scale.
//
// Windows 8.1 and later. Build (from the repo root, in a VS x64 prompt):
//   cl /nologo /O2 /MT /W4 tools\win10\dpiprobe\dpiprobe.cpp /Fe:build\dpiprobe\dpiprobe.exe /Fo:build\dpiprobe\
//      user32.lib gdi32.lib dwmapi.lib d3d11.lib dxgi.lib dcomp.lib

#include <windows.h>
#include <dwmapi.h>
#include <d3d11.h>
#include <dcomp.h>
#include <dxgi1_2.h>
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>

typedef HANDLE CONTEXT_DPI;     // DPI_AWARENESS_CONTEXT
static const LONG_PTR c_unaware = -1, c_system = -2, c_perMonitor = -3, c_perMonitorV2 = -4, c_gdiScaled = -5;

struct Case
{
    const wchar_t *pszName;
    LONG_PTR context;       // the process's
    int awareness;          // the same before 1607 (SetProcessDpiAwarenessInternal), -1: no such case there
    bool fNonClient;        // EnableNonClientDpiScaling
    LONG_PTR childContext;  // a child window of this awareness, 0: none
    bool fExtended;         // no caption: the frame extended into the client (DwmDefWindowProc); -features only
    int content;            // the child's: 0 GDI, 1 a flip swap chain, 2 DirectComposition; -child and cross only
};

static const Case c_cases[] =
{
    { L"unaware", c_unaware, 0, false, 0, false },
    { L"system", c_system, 1, false, 0, false },
    { L"permonitor", c_perMonitor, 2, false, 0, false },
    { L"permonitor-nc", c_perMonitor, -1, true, 0, false },
    { L"permonitorv2", c_perMonitorV2, -1, false, 0, false },
    { L"gdiscaled", c_gdiScaled, -1, false, 0, false },
    { L"child", c_perMonitorV2, -1, false, c_unaware, false },
    { L"ext-unaware", c_unaware, 0, false, 0, true },
    { L"ext-permonitor", c_perMonitor, 2, false, 0, true },
    { L"child-gdiscaled", c_perMonitorV2, -1, false, c_gdiScaled, false },
    { L"child-flip", c_perMonitorV2, -1, false, c_unaware, false, 1 },
    { L"child-dcomp", c_perMonitorV2, -1, false, c_unaware, false, 2 },
};

static const int c_cxClient = 260, c_cyClient = 170, c_corner = 40;
static const COLORREF c_colours[4] = { RGB(255, 0, 0), RGB(0, 255, 0), RGB(0, 0, 255), RGB(255, 255, 0) };
static const wchar_t c_szClass[] = L"OpenDwmDpiProbe";
static const wchar_t c_szHit[] = L"OpenDwmDpiProbeHit";     // clicks * 8 + corner + 1 (0: outside the corners)

static const wchar_t c_szNcHit[] = L"OpenDwmDpiProbeNcHit";     // the last WM_NCMOUSEMOVE's hit code + 1
static const UINT c_msgHang = WM_APP + 1;                       // sleep that many milliseconds
static const UINT c_msgClient = WM_APP + 2;                     // its client size in its own coordinates

static const int c_scales[] = { 100, 125, 150, 175, 200, 225, 250, 300, 350, 400, 450, 500 };

template <class T> static T User32(const char *pszName)
{
    return (T)(void *)GetProcAddress(GetModuleHandleW(L"user32.dll"), pszName);
}

static bool SetProcessContext(LONG_PTR context, int awareness)
{
    auto pfnContext = User32<BOOL(WINAPI *)(CONTEXT_DPI)>("SetProcessDpiAwarenessContext");
    if (pfnContext)
        return pfnContext((CONTEXT_DPI)context) != FALSE;
    auto pfnAwareness = User32<BOOL(WINAPI *)(int)>("SetProcessDpiAwarenessInternal");
    return awareness >= 0 && pfnAwareness && pfnAwareness(awareness);
}

// ---- The display's scale ------------------------------------------------------------------------------------

// Not in the SDK: display-config requests -3 and -4, in steps from the recommended scale.
struct SCALE_GET
{
    DISPLAYCONFIG_DEVICE_INFO_HEADER header;
    int minimum, current, maximum;
};

struct SCALE_SET
{
    DISPLAYCONFIG_DEVICE_INFO_HEADER header;
    int current;
};

static bool GetSource(bool fSecond, DISPLAYCONFIG_DEVICE_INFO_HEADER *pHeader)
{
    static DISPLAYCONFIG_PATH_INFO paths[32];
    static DISPLAYCONFIG_MODE_INFO modes[64];
    UINT cPaths = ARRAYSIZE(paths), cModes = ARRAYSIZE(modes);
    if (QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &cPaths, paths, &cModes, modes, nullptr) != ERROR_SUCCESS)
        return false;
    for (UINT i = 0; i < cModes; i++)
    {
        if (modes[i].infoType == DISPLAYCONFIG_MODE_INFO_TYPE_SOURCE &&
            (modes[i].sourceMode.position.x || modes[i].sourceMode.position.y) == fSecond)
        {
            pHeader->adapterId = modes[i].adapterId;
            pHeader->id = modes[i].id;
            return true;
        }
    }
    return false;
}

static bool GetScale(int *pPercent, int *pMaximum, bool fSecond = false)
{
    SCALE_GET get = {};
    get.header.type = (DISPLAYCONFIG_DEVICE_INFO_TYPE)-3;
    get.header.size = sizeof(get);
    if (!GetSource(fSecond, &get.header) || DisplayConfigGetDeviceInfo(&get.header) != ERROR_SUCCESS)
        return false;
    int index = get.current - get.minimum, maximum = get.maximum - get.minimum;
    if (index < 0 || index >= ARRAYSIZE(c_scales) || maximum < 0 || maximum >= ARRAYSIZE(c_scales))
        return false;
    *pPercent = c_scales[index];
    *pMaximum = c_scales[maximum];
    return true;
}

static bool SetScale(int percent, bool fSecond = false)
{
    SCALE_GET get = {};
    get.header.type = (DISPLAYCONFIG_DEVICE_INFO_TYPE)-3;
    get.header.size = sizeof(get);
    if (!GetSource(fSecond, &get.header) || DisplayConfigGetDeviceInfo(&get.header) != ERROR_SUCCESS)
        return false;
    for (int i = 0; i <= get.maximum - get.minimum && i < ARRAYSIZE(c_scales); i++)
    {
        if (c_scales[i] != percent)
            continue;
        SCALE_SET set = {};
        set.header.type = (DISPLAYCONFIG_DEVICE_INFO_TYPE)-4;
        set.header.size = sizeof(set);
        set.header.adapterId = get.header.adapterId;
        set.header.id = get.header.id;
        set.current = i + get.minimum;
        return DisplayConfigSetDeviceInfo(&set.header) == ERROR_SUCCESS;
    }
    return false;
}

// ---- A window -----------------------------------------------------------------------------------------------

static const Case *g_pCase;

static void CornerRect(HWND hwnd, int corner, RECT *prc)
{
    RECT rc;
    GetClientRect(hwnd, &rc);
    prc->left = (corner & 1) ? rc.right - c_corner : 0;
    prc->top = (corner & 2) ? rc.bottom - c_corner : 0;
    prc->right = prc->left + c_corner;
    prc->bottom = prc->top + c_corner;
}

static void Paint(HWND hwnd)
{
    PAINTSTRUCT ps;
    HDC hdc = BeginPaint(hwnd, &ps);
    RECT rc;
    GetClientRect(hwnd, &rc);
    FillRect(hdc, &rc, (HBRUSH)GetStockObject(GetParent(hwnd) ? LTGRAY_BRUSH : WHITE_BRUSH));
    if (GetParent(hwnd) && g_pCase->content)
    {
        EndPaint(hwnd, &ps);    // gray only: the corners are in the DirectX content
        return;
    }
    for (int i = 0; i < 4; i++)
    {
        RECT corner;
        CornerRect(hwnd, i, &corner);
        HBRUSH hbr = CreateSolidBrush(c_colours[i]);
        FillRect(hdc, &corner, hbr);
        DeleteObject(hbr);
    }
    // One-pixel lines: stretched, they blur.
    for (int x = c_corner + 10; x < rc.right - c_corner - 10; x += 2)
        PatBlt(hdc, x, 5, 1, 30, BLACKNESS);
    auto pfnDpi = User32<UINT(WINAPI *)(HWND)>("GetDpiForWindow");
    RECT rcWindow;
    GetWindowRect(hwnd, &rcWindow);
    wchar_t sz[160];
    swprintf_s(sz, L"dpi %u\n%d,%d %dx%d", pfnDpi ? pfnDpi(hwnd) : 0, rcWindow.left, rcWindow.top,
               rcWindow.right - rcWindow.left, rcWindow.bottom - rcWindow.top);
    SelectObject(hdc, GetStockObject(DEFAULT_GUI_FONT));
    SetBkMode(hdc, TRANSPARENT);
    RECT rcText = { c_corner + 5, c_corner, rc.right, rc.bottom };
    DrawTextW(hdc, sz, -1, &rcText, DT_LEFT | DT_TOP);
    EndPaint(hwnd, &ps);
}

// The child's four corners as DirectX pixels: a flip swap chain on the window, or one on a DirectComposition visual.
static bool PresentCorners(HWND hwnd, bool fComposition)
{
    RECT rc;
    GetClientRect(hwnd, &rc);
    static DWORD bits[512 * 512];
    if (rc.right > 512 || rc.bottom > 512)
        return false;
    for (int y = 0; y < rc.bottom; y++)
        for (int x = 0; x < rc.right; x++)
            bits[y * rc.right + x] = 0xFF00FFFF;     // cyan between the corners: neither GDI's gray nor a corner
    for (int i = 0; i < 4; i++)
    {
        RECT corner;
        CornerRect(hwnd, i, &corner);
        for (int y = corner.top; y < corner.bottom; y++)
            for (int x = corner.left; x < corner.right; x++)
                bits[y * rc.right + x] = 0xFF000000 | GetRValue(c_colours[i]) << 16 | GetGValue(c_colours[i]) << 8 |
                                         GetBValue(c_colours[i]);
    }
    ID3D11Device *pDevice;
    ID3D11DeviceContext *pContext;
    IDXGIDevice *pDxgi;
    IDXGIAdapter *pAdapter;
    IDXGIFactory2 *pFactory;
    IDXGISwapChain1 *pChain;
    ID3D11Texture2D *pBuffer;
    if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0,
                                 D3D11_SDK_VERSION, &pDevice, nullptr, &pContext)) ||
        FAILED(pDevice->QueryInterface(&pDxgi)) || FAILED(pDxgi->GetAdapter(&pAdapter)) ||
        FAILED(pAdapter->GetParent(IID_PPV_ARGS(&pFactory))))
    {
        return false;
    }
    DXGI_SWAP_CHAIN_DESC1 desc = {};
    desc.Width = rc.right;
    desc.Height = rc.bottom;
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.BufferCount = 2;
    desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
    HRESULT hr = fComposition ? pFactory->CreateSwapChainForComposition(pDevice, &desc, nullptr, &pChain)
                              : pFactory->CreateSwapChainForHwnd(pDevice, hwnd, &desc, nullptr, nullptr, &pChain);
    if (FAILED(hr))
        return false;
    for (int i = 0; i < 2; i++)
    {
        if (FAILED(pChain->GetBuffer(0, IID_PPV_ARGS(&pBuffer))))
            return false;
        pContext->UpdateSubresource(pBuffer, 0, nullptr, bits, rc.right * 4, 0);
        pBuffer->Release();
        pChain->Present(1, 0);
    }
    if (!fComposition)
        return true;
    IDCompositionDevice *pComposition;
    IDCompositionTarget *pTarget;
    IDCompositionVisual *pVisual;
    return SUCCEEDED(DCompositionCreateDevice(pDxgi, IID_PPV_ARGS(&pComposition))) &&
           SUCCEEDED(pComposition->CreateTargetForHwnd(hwnd, TRUE, &pTarget)) &&
           SUCCEEDED(pComposition->CreateVisual(&pVisual)) && SUCCEEDED(pVisual->SetContent(pChain)) &&
           SUCCEEDED(pTarget->SetRoot(pVisual)) && SUCCEEDED(pComposition->Commit());    // kept until the process ends
}

static LRESULT HandleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    LRESULT lResult;
    if (g_pCase->fExtended && !GetParent(hwnd) && DwmDefWindowProc(hwnd, msg, wParam, lParam, &lResult))
        return lResult;
    switch (msg)
    {
    case c_msgHang:
        Sleep((DWORD)wParam);
        return 0;
    case c_msgClient:
    {
        RECT rc;
        GetClientRect(hwnd, &rc);
        return MAKELONG(rc.right, rc.bottom);
    }
    case WM_NCCALCSIZE:
        if (g_pCase->fExtended && wParam && !GetParent(hwnd))
        {
            RECT *prc = &((NCCALCSIZE_PARAMS *)lParam)->rgrc[0];
            LONG top = prc->top;
            DefWindowProcW(hwnd, msg, wParam, lParam);
            prc->top = top;
            return 0;
        }
        break;
    case WM_NCCREATE:
        if (g_pCase->fNonClient)
            User32<BOOL(WINAPI *)(HWND)>("EnableNonClientDpiScaling")(hwnd);
        break;
    case WM_PAINT:
        Paint(hwnd);
        return 0;
    case WM_MOVE:
    case WM_SIZE:
        InvalidateRect(hwnd, nullptr, FALSE);
        break;
    case 0x02E0:    // WM_DPICHANGED: the rectangle win32k suggests
    {
        const RECT *prc = (const RECT *)lParam;
        SetWindowPos(hwnd, nullptr, prc->left, prc->top, prc->right - prc->left, prc->bottom - prc->top,
                     SWP_NOZORDER | SWP_NOACTIVATE);
        return 0;
    }
    case WM_LBUTTONDOWN:
    {
        POINT pt = { (short)LOWORD(lParam), (short)HIWORD(lParam) };
        INT_PTR hit = 0;
        for (int i = 0; i < 4; i++)
        {
            RECT corner;
            CornerRect(hwnd, i, &corner);
            if (PtInRect(&corner, pt))
                hit = i + 1;
        }
        SetPropW(hwnd, c_szHit, (HANDLE)(((INT_PTR)GetPropW(hwnd, c_szHit) / 8 + 1) * 8 + hit));
        return 0;
    }
    case WM_DESTROY:
        RemovePropW(hwnd, c_szHit);
        if (!GetParent(hwnd))
            PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    LRESULT lResult = HandleMessage(hwnd, msg, wParam, lParam);
    // From 15063 on the DWM hit-tests most captions itself: the answer is only in the mouse message.
    if (msg == WM_NCMOUSEMOVE && !GetParent(hwnd))
        SetPropW(hwnd, c_szNcHit, (HANDLE)(wParam + 1));
    return lResult;
}

static int RunWindow(const Case *pCase, int x, int y)
{
    g_pCase = pCase;
    if (!SetProcessContext(pCase->context, pCase->awareness))
        return 2;
    if (pCase->fNonClient && !User32<void *>("EnableNonClientDpiScaling"))
        return 2;
    WNDCLASSW wc = {};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
    wc.hIcon = LoadIconW(nullptr, MAKEINTRESOURCEW(32512));
    wc.lpszClassName = c_szClass;
    RegisterClassW(&wc);
    RECT rc = { 0, 0, c_cxClient, c_cyClient };
    AdjustWindowRectEx(&rc, WS_OVERLAPPEDWINDOW, FALSE, 0);
    auto pfnHosting = User32<int(WINAPI *)(int)>("SetThreadDpiHostingBehavior");
    if (pCase->childContext)
    {
        if (!pfnHosting)
            return 2;
        pfnHosting(1);      // DPI_HOSTING_BEHAVIOR_MIXED
    }
    HWND hwnd = CreateWindowExW(0, c_szClass, pCase->pszName, WS_OVERLAPPEDWINDOW, x, y, rc.right - rc.left,
                                rc.bottom - rc.top, nullptr, nullptr, wc.hInstance, nullptr);
    if (!hwnd)
        return 3;
    if (pCase->fExtended)
    {
        const MARGINS margins = { 0, 0, 40, 0 };
        DwmExtendFrameIntoClientArea(hwnd, &margins);
        SetWindowPos(hwnd, nullptr, 0, 0, 0, 0, SWP_NOSIZE | SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
    }
    if (pCase->childContext)
    {
        auto pfnThread = User32<CONTEXT_DPI(WINAPI *)(CONTEXT_DPI)>("SetThreadDpiAwarenessContext");
        CONTEXT_DPI previous = pfnThread((CONTEXT_DPI)pCase->childContext);
        HWND hwndChild = CreateWindowExW(0, c_szClass, L"child-window", WS_CHILD | WS_VISIBLE, 55, 45, 150, 100, hwnd,
                                         nullptr, wc.hInstance, nullptr);
        if (pCase->content && !PresentCorners(hwndChild, pCase->content == 2))
            return 4;
        pfnThread(previous);
    }
    ShowWindow(hwnd, SW_SHOWNOACTIVATE);
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0)
        DispatchMessageW(&msg);
    return 0;
}

// ---- The run ------------------------------------------------------------------------------------------------

static FILE *g_pOut;

static void Pump(DWORD ms)
{
    DWORD start = GetTickCount();
    do
    {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
            DispatchMessageW(&msg);
        Sleep(20);
    } while (GetTickCount() - start < ms);
}

static void SaveScreen(const wchar_t *pszPath, const RECT *prc = nullptr)
{
    int x = prc ? prc->left : 0, y = prc ? prc->top : 0;
    int cx = prc ? prc->right - x : GetSystemMetrics(SM_CXSCREEN), cy = prc ? prc->bottom - y : GetSystemMetrics(SM_CYSCREEN);
    HDC hdcScreen = GetDC(nullptr);
    HDC hdc = CreateCompatibleDC(hdcScreen);
    BITMAPINFOHEADER bih = { sizeof(bih), cx, cy, 1, 24, BI_RGB };
    void *pBits = nullptr;
    HBITMAP hbm = CreateDIBSection(hdc, (BITMAPINFO *)&bih, DIB_RGB_COLORS, &pBits, nullptr, 0);
    HGDIOBJ hbmOld = SelectObject(hdc, hbm);
    BitBlt(hdc, 0, 0, cx, cy, hdcScreen, x, y, SRCCOPY);
    GdiFlush();
    DWORD cb = ((cx * 3 + 3) & ~3) * cy;
    BITMAPFILEHEADER bfh = { 0x4D42, (DWORD)(sizeof(bfh) + sizeof(bih)) + cb, 0, 0, sizeof(bfh) + sizeof(bih) };
    FILE *pFile;
    if (!_wfopen_s(&pFile, pszPath, L"wb"))
    {
        fwrite(&bfh, sizeof(bfh), 1, pFile);
        fwrite(&bih, sizeof(bih), 1, pFile);
        fwrite(pBits, cb, 1, pFile);
        fclose(pFile);
    }
    SelectObject(hdc, hbmOld);
    DeleteObject(hbm);
    DeleteDC(hdc);
    ReleaseDC(nullptr, hdcScreen);
}

// Clicks at pt and waits until hwnd has counted it (or half a second); returns the corner it counted, 0 for none.
static int Click(HWND hwnd, POINT pt)
{
    INT_PTR before = (INT_PTR)GetPropW(hwnd, c_szHit), after = before;
    SetCursorPos(pt.x, pt.y);
    Pump(30);
    INPUT inputs[2] = {};
    inputs[0].type = inputs[1].type = INPUT_MOUSE;
    inputs[0].mi.dwFlags = MOUSEEVENTF_LEFTDOWN;
    inputs[1].mi.dwFlags = MOUSEEVENTF_LEFTUP;
    SendInput(2, inputs, sizeof(INPUT));
    for (int i = 0; i < 25 && after == before; i++)
    {
        Pump(1);
        after = (INT_PTR)GetPropW(hwnd, c_szHit);
    }
    return after / 8 == before / 8 + 1 ? (int)(after % 8) : 0;
}

// The middle of a corner square, in physical pixels. The square's size is the window's own, so its share of the client
// is taken from the size its process sees (cxOwn, cyOwn).
static POINT CornerPoint(const RECT &client, int corner, int cxOwn, int cyOwn)
{
    int dx = MulDiv(client.right - client.left, c_corner / 2, cxOwn);
    int dy = MulDiv(client.bottom - client.top, c_corner / 2, cyOwn);
    POINT pt = { (corner & 1) ? client.right - dx : client.left + dx, (corner & 2) ? client.bottom - dy : client.top + dy };
    return pt;
}

static void CheckWindow(const wchar_t *pszStep, const wchar_t *pszName, HWND hwnd, bool fClick)
{
    RECT rcWindow, client;
    GetWindowRect(hwnd, &rcWindow);
    GetClientRect(hwnd, &client);
    MapWindowPoints(hwnd, nullptr, (POINT *)&client, 2);
    // The client as the window's own process sees it: user32 answers in the caller's coordinates, so take on its context.
    RECT own = {};
    auto pfnThread = User32<CONTEXT_DPI(WINAPI *)(CONTEXT_DPI)>("SetThreadDpiAwarenessContext");
    auto pfnWindow = User32<CONTEXT_DPI(WINAPI *)(HWND)>("GetWindowDpiAwarenessContext");
    if (pfnThread && pfnWindow)
    {
        CONTEXT_DPI previous = pfnThread(pfnWindow(hwnd));
        GetClientRect(hwnd, &own);
        pfnThread(previous);
    }
    if (own.right <= 0 || own.bottom <= 0)
    {
        DWORD_PTR size = 0;     // 10240 has no thread contexts: ask the window
        SendMessageTimeoutW(hwnd, c_msgClient, 0, 0, SMTO_ABORTIFHUNG, 1000, &size);
        own.right = LOWORD(size);
        own.bottom = HIWORD(size);
    }
    int cDrawn = 0, cInput = 0;
    wchar_t szMiss[200] = L"";
    HDC hdc = GetDC(nullptr);
    for (int i = 0; i < 4; i++)
    {
        POINT pt = CornerPoint(client, i, own.right, own.bottom);
        COLORREF colour = GetPixel(hdc, pt.x, pt.y);
        if (colour == c_colours[i])
            cDrawn++;
        else
            swprintf_s(szMiss + wcslen(szMiss), ARRAYSIZE(szMiss) - wcslen(szMiss), L" %d@%d,%d=%06X", i, pt.x, pt.y,
                       colour == CLR_INVALID ? 0xFFFFFF : colour);
        if (fClick && Click(hwnd, pt) == i + 1)
            cInput++;
    }
    ReleaseDC(nullptr, hdc);
    RECT frame = {};
    DwmGetWindowAttribute(hwnd, DWMWA_EXTENDED_FRAME_BOUNDS, &frame, sizeof(frame));
    RECT buttons = {};
    DwmGetWindowAttribute(hwnd, DWMWA_CAPTION_BUTTON_BOUNDS, &buttons, sizeof(buttons));
    fwprintf(g_pOut, L"%-10s %-14s window %d,%d %dx%d client %d,%d %dx%d own %dx%d frame %d,%d %dx%d "
             L"buttons %d,%d %dx%d drawn %d/4 input ", pszStep, pszName, rcWindow.left, rcWindow.top,
             rcWindow.right - rcWindow.left, rcWindow.bottom - rcWindow.top, client.left, client.top,
             client.right - client.left, client.bottom - client.top, own.right, own.bottom, frame.left, frame.top,
             frame.right - frame.left, frame.bottom - frame.top, buttons.left, buttons.top,
             buttons.right - buttons.left, buttons.bottom - buttons.top, cDrawn);
    if (fClick)
        fwprintf(g_pOut, L"%d/4", cInput);
    else
        fwprintf(g_pOut, L"-");
    fwprintf(g_pOut, L"%s%s\n", szMiss[0] ? L" miss" : L"", szMiss);
    fflush(g_pOut);
}

struct Started
{
    const Case *pCase;
    PROCESS_INFORMATION process;
    HWND hwnd;
};

static BOOL CALLBACK FindWindowOf(HWND hwnd, LPARAM lParam)
{
    Started *p = (Started *)lParam;
    DWORD pid;
    wchar_t sz[64];
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid == p->process.dwProcessId && GetClassNameW(hwnd, sz, ARRAYSIZE(sz)) && !wcscmp(sz, c_szClass))
        p->hwnd = hwnd;
    return !p->hwnd;
}

static void CheckAll(const wchar_t *pszOutDir, const wchar_t *pszStep, const Started *pStarted, int count, bool fClick,
                     const RECT *prcScreen = nullptr)
{
    for (int i = 0; i < count; i++)
        SetWindowPos(pStarted[i].hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    Pump(700);
    wchar_t sz[MAX_PATH];
    swprintf_s(sz, L"%s\\%s.bmp", pszOutDir, pszStep);
    SaveScreen(sz, prcScreen);
    for (int i = 0; i < count; i++)
    {
        CheckWindow(pszStep, pStarted[i].pCase->pszName, pStarted[i].hwnd, fClick);
        HWND hwndChild = GetWindow(pStarted[i].hwnd, GW_CHILD);
        if (hwndChild)
            CheckWindow(pszStep, L"  its child", hwndChild, fClick);
    }
}

// ---- Features -----------------------------------------------------------------------------------------------

static void Thumbnails(const wchar_t *pszOutDir, int percent, const Started *pStarted, int count)
{
    const int cx = GetSystemMetrics(SM_CXSCREEN), cy = GetSystemMetrics(SM_CYSCREEN);
    HWND hwnd = CreateWindowExW(WS_EX_TOPMOST | WS_EX_NOACTIVATE, L"STATIC", L"dpiprobe thumbnails", WS_POPUP | WS_VISIBLE, 0,
                                cy / 3, cx, cy / 3, nullptr, nullptr, nullptr, nullptr);
    HTHUMBNAIL rgh[ARRAYSIZE(c_cases)] = {};
    for (int i = 0; i < count; i++)
    {
        SIZE size = {};
        if (FAILED(DwmRegisterThumbnail(hwnd, pStarted[i].hwnd, &rgh[i])))
            continue;
        DwmQueryThumbnailSourceSize(rgh[i], &size);
        DWM_THUMBNAIL_PROPERTIES properties = {};
        properties.dwFlags = DWM_TNP_VISIBLE | DWM_TNP_RECTDESTINATION;
        properties.fVisible = TRUE;
        const int cxCell = cx / count;
        properties.rcDestination = { i * cxCell + 4, 4, (i + 1) * cxCell - 4, 4 + MulDiv(cxCell - 8, size.cy, size.cx ? size.cx : 1) };
        DwmUpdateThumbnailProperties(rgh[i], &properties);
        fwprintf(g_pOut, L"%d-thumbs %-14s source %dx%d\n", percent, pStarted[i].pCase->pszName, size.cx, size.cy);
        // Below it, the bottom right quarter of the source, as an application that crops asks for it.
        HTHUMBNAIL hCrop = nullptr;
        if (SUCCEEDED(DwmRegisterThumbnail(hwnd, pStarted[i].hwnd, &hCrop)))
        {
            properties.dwFlags |= DWM_TNP_RECTSOURCE;
            properties.rcSource = { size.cx / 2, size.cy / 2, size.cx, size.cy };
            OffsetRect(&properties.rcDestination, 0, cy / 6);
            DwmUpdateThumbnailProperties(hCrop, &properties);
        }
    }
    Pump(700);
    wchar_t sz[MAX_PATH];
    swprintf_s(sz, L"%s\\%d-thumbs.bmp", pszOutDir, percent);
    SaveScreen(sz);
    DestroyWindow(hwnd);
}

// The hit codes the window answers along the middle of its caption buttons, as code x pixels.
static void Buttons(int percent, const Started &s)
{
    RECT rcWindow, buttons = {};
    GetWindowRect(s.hwnd, &rcWindow);
    DwmGetWindowAttribute(s.hwnd, DWMWA_CAPTION_BUTTON_BOUNDS, &buttons, sizeof(buttons));
    auto pfnDpi = User32<UINT(WINAPI *)(HWND)>("GetDpiForWindow");
    const int y = rcWindow.top + MulDiv(12, percent, 100);
    const int xRight = rcWindow.right, cx = MulDiv(150, percent, 100), step = 6;
    fwprintf(g_pOut, L"%d-buttons %-14s dpi %u from the right edge -%d:", percent, s.pCase->pszName,
             pfnDpi ? pfnDpi(s.hwnd) : 0, cx);
    int last = -1, run = 0;
    for (int x = xRight - cx; x < xRight; x += step)
    {
        RemovePropW(s.hwnd, c_szNcHit);
        SetCursorPos(x, y);
        INT_PTR hit = 0;
        for (int i = 0; i < 6 && !hit; i++)
        {
            Sleep(10);
            hit = (INT_PTR)GetPropW(s.hwnd, c_szNcHit);
        }
        if ((int)hit != last && run)
        {
            fwprintf(g_pOut, L" %dx%d", last - 1, run * step);
            run = 0;
        }
        last = (int)hit;
        run++;
    }
    fwprintf(g_pOut, L" %dx%d\n", last - 1, run * step);
}

static void Child(const wchar_t *pszOutDir, int percent, const Started &s, HWND hwnd)
{
    wchar_t sz[MAX_PATH], szStep[32];
    swprintf_s(szStep, L"%d-%s", percent, s.pCase->pszName);
    auto Step = [&](const wchar_t *pszName) {
        Pump(400);
        swprintf_s(sz, L"%s\\%s-%s.bmp", pszOutDir, szStep, pszName);
        SaveScreen(sz);
        CheckWindow(szStep, pszName, hwnd, false);
    };
    RECT rc;
    GetWindowRect(hwnd, &rc);
    MapWindowPoints(nullptr, s.hwnd, (POINT *)&rc, 2);
    const UINT flags = SWP_NOSIZE | SWP_NOACTIVATE;
    SetWindowPos(hwnd, nullptr, rc.left - 30, rc.top - 30, 0, 0, flags | SWP_NOZORDER);
    Step(L"moved");
    RECT rcParent;
    GetClientRect(s.hwnd, &rcParent);
    SetWindowPos(hwnd, nullptr, rcParent.right - (rc.right - rc.left) / 2, rcParent.bottom - (rc.bottom - rc.top) / 2, 0, 0,
                 flags | SWP_NOZORDER);
    Step(L"cut");
    SetWindowPos(hwnd, nullptr, rc.left, rc.top, 0, 0, flags | SWP_NOZORDER);
    ShowWindow(hwnd, SW_HIDE);
    Step(L"hidden");
    ShowWindow(hwnd, SW_SHOWNOACTIVATE);
    Step(L"shown");
    const LONG_PTR exStyle = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
    fwprintf(g_pOut, L"%s styles %08X %08X\n", szStep, (UINT)GetWindowLongPtrW(hwnd, GWL_STYLE), (UINT)exStyle);
    SetWindowLongPtrW(hwnd, GWL_EXSTYLE, exStyle | WS_EX_LAYERED);
    SetLayeredWindowAttributes(hwnd, 0, 128, LWA_ALPHA);
    Step(L"half");
    SetLayeredWindowAttributes(hwnd, 0, 255, LWA_ALPHA);
    SetWindowPos(hwnd, HWND_BOTTOM, 0, 0, 0, 0, flags | SWP_NOMOVE);
    SetWindowPos(hwnd, HWND_TOP, 0, 0, 0, 0, flags | SWP_NOMOVE);
    Step(L"zorder");
    if (SetParent(hwnd, nullptr))
    {
        SetWindowPos(hwnd, HWND_TOPMOST, 40, GetSystemMetrics(SM_CYSCREEN) - 260, 0, 0, flags);
        Step(L"out");
        SetParent(hwnd, s.hwnd);
        SetWindowPos(hwnd, HWND_TOP, rc.left, rc.top, 0, 0, flags);
        Step(L"back");
    }
}

static void Features(const wchar_t *pszOutDir, int percent, const Started *pStarted, int count)
{
    wchar_t sz[MAX_PATH], szStep[32];
    Thumbnails(pszOutDir, percent, pStarted, count);
    for (int i = 0; i < count; i++)
        Buttons(percent, pStarted[i]);
    for (int i = 0; i < count; i++)
    {
        const Started &s = pStarted[i];
        ShowWindowAsync(s.hwnd, SW_MAXIMIZE);
        Pump(450);
        swprintf_s(szStep, L"%d-max", percent);
        CheckWindow(szStep, s.pCase->pszName, s.hwnd, false);
        if (s.pCase->context == c_unaware || s.pCase->context == c_perMonitorV2)
        {
            swprintf_s(sz, L"%s\\%d-max-%s.bmp", pszOutDir, percent, s.pCase->pszName);
            SaveScreen(sz);
        }
        ShowWindowAsync(s.hwnd, SW_RESTORE);
        Pump(200);
        ShowWindowAsync(s.hwnd, SW_MINIMIZE);
        Pump(300);
        ShowWindowAsync(s.hwnd, SW_SHOWNOACTIVATE);
        Pump(450);
        swprintf_s(szStep, L"%d-restored", percent);
        CheckWindow(szStep, s.pCase->pszName, s.hwnd, false);
    }
    for (int i = 0; i < count; i++)
    {
        HWND hwndChild = GetWindow(pStarted[i].hwnd, GW_CHILD);
        if (hwndChild)
            Child(pszOutDir, percent, pStarted[i], hwndChild);
    }
    // Ghosts: win32k finds a window hung when input waits for five seconds.
    for (int i = 0; i < count; i++)
    {
        if (i != 0 && pStarted[i].pCase->context != c_perMonitorV2)
            continue;
        PostMessageW(pStarted[i].hwnd, c_msgHang, 9000, 0);
        Pump(50);
        RECT rc;
        GetWindowRect(pStarted[i].hwnd, &rc);
        SetCursorPos(rc.left + 60, rc.top + 10);
        INPUT inputs[2] = {};
        inputs[0].type = inputs[1].type = INPUT_MOUSE;
        inputs[0].mi.dwFlags = MOUSEEVENTF_LEFTDOWN;
        inputs[1].mi.dwFlags = MOUSEEVENTF_LEFTUP;
        SendInput(2, inputs, sizeof(INPUT));
    }
    Pump(7500);
    swprintf_s(sz, L"%s\\%d-ghost.bmp", pszOutDir, percent);
    SaveScreen(sz);
    for (HWND hwnd = FindWindowExW(nullptr, nullptr, L"Ghost", nullptr); hwnd;
         hwnd = FindWindowExW(nullptr, hwnd, L"Ghost", nullptr))
    {
        RECT rc;
        GetWindowRect(hwnd, &rc);
        GetWindowTextW(hwnd, sz, ARRAYSIZE(sz));
        if (IsWindowVisible(hwnd))
            fwprintf(g_pOut, L"%d-ghost %d,%d %dx%d %s\n", percent, rc.left, rc.top, rc.right - rc.left, rc.bottom - rc.top, sz);
    }
    Pump(2500);
}

static bool Start(const Case *pCase, const wchar_t *pszSelf, Started *ps)
{
    wchar_t sz[MAX_PATH * 2];
    STARTUPINFOW si = { sizeof(si) };
    *ps = Started();
    ps->pCase = pCase;
    swprintf_s(sz, L"\"%s\" window %s %d %d", pszSelf, pCase->pszName, 10, 10);
    if (!CreateProcessW(nullptr, sz, nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &ps->process))
        return false;
    for (int i = 0; i < 50 && !ps->hwnd; i++)
    {
        if (WaitForSingleObject(ps->process.hProcess, 100) == WAIT_OBJECT_0)
            break;
        EnumWindows(FindWindowOf, (LPARAM)ps);
    }
    if (!ps->hwnd)
        fwprintf(g_pOut, L"%s: not on this build\n", pCase->pszName);
    return ps->hwnd != nullptr;
}

static int Run(const wchar_t *pszOutDir, wchar_t *pszScales, bool fClick, int hold, bool fFeatures, bool fChild)
{
    if (!SetProcessContext(c_perMonitorV2, 2))
        SetProcessContext(c_perMonitor, 2);
    int initial, maximum;
    if (!GetScale(&initial, &maximum))
        return 4;
    CreateDirectoryW(pszOutDir, nullptr);
    wchar_t sz[MAX_PATH * 2];
    swprintf_s(sz, L"%s\\dpiprobe.txt", pszOutDir);
    if (_wfopen_s(&g_pOut, sz, L"w, ccs=UTF-8"))
        return 5;
    int cx = GetSystemMetrics(SM_CXSCREEN), cy = GetSystemMetrics(SM_CYSCREEN);
    fwprintf(g_pOut, L"screen %dx%d scale %d%% (up to %d%%), the session's DWM: ", cx, cy, initial, maximum);
    HMODULE hDwmapi = LoadLibraryW(L"dwmapi.dll");
    GetModuleFileNameW(hDwmapi, sz, ARRAYSIZE(sz));
    fwprintf(g_pOut, L"dwmapi %s\n", sz);

    Started started[ARRAYSIZE(c_cases)] = {};
    int count = 0;
    wchar_t szSelf[MAX_PATH];
    GetModuleFileNameW(nullptr, szSelf, ARRAYSIZE(szSelf));
    const int columns = fFeatures ? 5 : 4, columnWidth = fFeatures ? (cx - 430) / (columns - 1) : cx / columns;
    for (const Case &c : c_cases)
    {
        if ((c.fExtended && !fFeatures) || (fChild && !c.childContext) || (c.content && !fChild))
            continue;
        if (Start(&c, szSelf, &started[count]))
            count++;
    }

    wchar_t *pContext = nullptr;
    bool fMoved = false;
    for (wchar_t *psz = wcstok_s(pszScales, L",", &pContext); psz; psz = wcstok_s(nullptr, L",", &pContext))
    {
        int percent = _wtoi(psz), now = 0;
        if (!fMoved)
        {
            for (int i = 0; i < count; i++)
                SetWindowPos(started[i].hwnd, nullptr, 10 + (i % columns) * columnWidth,
                             10 + (i / columns) * (cy / 2 - 30), 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
            Pump(500);
            fMoved = true;
        }
        if (GetScale(&now, &maximum) && now != percent && !SetScale(percent))
        {
            fwprintf(g_pOut, L"%d%%: refused (up to %d%%)\n", percent, maximum);
            continue;
        }
        Pump(2500);
        swprintf_s(sz, L"%d-live", percent);
        CheckAll(pszOutDir, sz, started, count, fClick);
        for (int i = 0; i < count; i++)
            SetWindowPos(started[i].hwnd, nullptr, 10 + (i % columns) * columnWidth,
                         10 + (i / columns) * (cy / 2 - 30), 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        Pump(500);
        swprintf_s(sz, L"%d-grid", percent);
        CheckAll(pszOutDir, sz, started, count, fClick);
        if (fFeatures)
            Features(pszOutDir, percent, started, count);
        for (int i = 0; fChild && i < count; i++)
            Child(pszOutDir, percent, started[i], GetWindow(started[i].hwnd, GW_CHILD));
        Pump(hold * 1000);
    }
    int now;
    if (GetScale(&now, &maximum) && now != initial)
        SetScale(initial);
    for (int i = 0; i < count; i++)
        PostMessageW(started[i].hwnd, WM_CLOSE, 0, 0);
    fclose(g_pOut);
    return 0;
}

// ---- Two monitors -------------------------------------------------------------------------------------------

static BOOL CALLBACK FindMonitor(HMONITOR hMonitor, HDC, LPRECT, LPARAM lParam)
{
    MONITORINFO mi = { sizeof(mi) };
    if (GetMonitorInfoW(hMonitor, &mi))
        ((RECT *)lParam)[(mi.dwFlags & MONITORINFOF_PRIMARY) ? 0 : 1] = mi.rcMonitor;
    return TRUE;
}

static void MoveTo(HWND hwnd, int x, int y)
{
    SetWindowPos(hwnd, HWND_TOPMOST, x, y, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE);
}

static void CheckAt(const wchar_t *pszPair, const wchar_t *pszPlace, const Started &s, bool fClick, const wchar_t *pszOutDir)
{
    Pump(450);
    wchar_t szStep[64], sz[MAX_PATH];
    swprintf_s(szStep, L"%s-%s", pszPair, pszPlace);
    if (pszOutDir)
    {
        RECT rc;
        GetWindowRect(s.hwnd, &rc);
        InflateRect(&rc, 40, 40);
        swprintf_s(sz, L"%s\\%s-%s-%s.bmp", pszOutDir, pszPair, s.pCase->pszName, pszPlace);
        SaveScreen(sz, &rc);
    }
    CheckWindow(szStep, s.pCase->pszName, s.hwnd, fClick);
    HWND hwndChild = GetWindow(s.hwnd, GW_CHILD);
    if (hwndChild)
        CheckWindow(szStep, L"  its child", hwndChild, fClick);
}

static void MouseButton(DWORD flags)
{
    INPUT input = {};
    input.type = INPUT_MOUSE;
    input.mi.dwFlags = flags;
    SendInput(1, &input, sizeof(input));
}

// Drags the window by its caption so that the cursor ends at xTo, and says how far the window is from the cursor.
static void Drag(const wchar_t *pszPair, const wchar_t *pszPlace, const Started &s, int xTo, int percent, const wchar_t *pszOutDir)
{
    RECT rc;
    GetWindowRect(s.hwnd, &rc);
    POINT from = { rc.left + MulDiv(70, percent, 100), rc.top + MulDiv(12, percent, 100) };
    SetCursorPos(from.x, from.y);
    Pump(60);
    MouseButton(MOUSEEVENTF_LEFTDOWN);
    Pump(60);
    for (int i = 1; i <= 16; i++)
    {
        SetCursorPos(from.x + (xTo - from.x) * i / 16, from.y + 2 * i);
        Pump(25);
        if (i != 8 && i != 16)
            continue;
        Pump(200);
        GetWindowRect(s.hwnd, &rc);
        POINT pt;
        GetCursorPos(&pt);
        fwprintf(g_pOut, L"%s-%s %-14s cursor %d,%d in the window at %d,%d\n", pszPair, i == 8 ? L"half" : pszPlace,
                 s.pCase->pszName, pt.x, pt.y, pt.x - rc.left, pt.y - rc.top);
        if (i == 8)
            CheckAt(pszPair, L"half", s, false, pszOutDir);
    }
    MouseButton(MOUSEEVENTF_LEFTUP);
    CheckAt(pszPair, pszPlace, s, false, nullptr);
}

// On the second monitor: maximized, restored, hung.
static void States(const wchar_t *pszPair, const Started &s, const RECT &rcMonitor, const wchar_t *pszOutDir)
{
    MoveTo(s.hwnd, rcMonitor.left + 600, 300);
    Pump(450);
    ShowWindowAsync(s.hwnd, SW_MAXIMIZE);
    CheckAt(pszPair, L"max", s, true, pszOutDir);
    ShowWindowAsync(s.hwnd, SW_RESTORE);
    CheckAt(pszPair, L"restored", s, true, pszOutDir);
    PostMessageW(s.hwnd, c_msgHang, 9000, 0);
    Pump(5800);
    RECT rc, frame = {};
    GetWindowRect(s.hwnd, &rc);
    SetCursorPos(rc.left + 60, rc.top + 10);
    MouseButton(MOUSEEVENTF_LEFTDOWN);
    MouseButton(MOUSEEVENTF_LEFTUP);
    Pump(1500);
    HWND hwndGhost = FindWindowExW(nullptr, nullptr, L"Ghost", nullptr);
    DwmGetWindowAttribute(hwndGhost, DWMWA_EXTENDED_FRAME_BOUNDS, &frame, sizeof(frame));
    fwprintf(g_pOut, L"%s-ghost %s window %d,%d %dx%d ghost %d,%d %dx%d\n", pszPair, s.pCase->pszName, rc.left, rc.top,
             rc.right - rc.left, rc.bottom - rc.top, frame.left, frame.top, frame.right - frame.left,
             frame.bottom - frame.top);
    InflateRect(&rc, 40, 40);
    wchar_t sz[MAX_PATH];
    swprintf_s(sz, L"%s\\%s-%s-ghost.bmp", pszOutDir, pszPair, s.pCase->pszName);
    SaveScreen(sz, &rc);
    Pump(2500);
}

static int Cross(const wchar_t *pszOutDir, wchar_t *pszPairs, bool fClick, const wchar_t *pszCase, bool fStates)
{
    if (!SetProcessContext(c_perMonitorV2, 2))
        SetProcessContext(c_perMonitor, 2);
    RECT rgrc[2] = {};
    int initial[2], maximum[2];
    EnumDisplayMonitors(nullptr, nullptr, FindMonitor, (LPARAM)rgrc);
    if (IsRectEmpty(&rgrc[1]) || !GetScale(&initial[0], &maximum[0]) || !GetScale(&initial[1], &maximum[1], true))
        return 4;
    CreateDirectoryW(pszOutDir, nullptr);
    wchar_t sz[MAX_PATH * 2], szSelf[MAX_PATH];
    swprintf_s(sz, L"%s\\dpiprobe.txt", pszOutDir);
    if (_wfopen_s(&g_pOut, sz, L"w, ccs=UTF-8"))
        return 5;
    for (int i = 0; i < 2; i++)
        fwprintf(g_pOut, L"monitor %d,%d %dx%d scale %d%% (up to %d%%)\n", rgrc[i].left, rgrc[i].top,
                 rgrc[i].right - rgrc[i].left, rgrc[i].bottom - rgrc[i].top, initial[i], maximum[i]);
    RECT rcAll;
    UnionRect(&rcAll, &rgrc[0], &rgrc[1]);
    const bool fRight = rgrc[1].left >= rgrc[0].right;
    const int border = fRight ? rgrc[0].right : rgrc[0].left;

    Started started[ARRAYSIZE(c_cases)] = {};
    int count = 0;
    GetModuleFileNameW(nullptr, szSelf, ARRAYSIZE(szSelf));
    for (const Case &c : c_cases)
        if (!c.fExtended && !wcsncmp(c.pszName, pszCase, wcslen(pszCase)) && Start(&c, szSelf, &started[count]))
            count++;

    wchar_t *pContext = nullptr;
    for (wchar_t *psz = wcstok_s(pszPairs, L";", &pContext); psz; psz = wcstok_s(nullptr, L";", &pContext))
    {
        int percent[2] = {}, now, most;
        if (swscanf_s(psz, L"%d,%d", &percent[0], &percent[1]) != 2)
            continue;
        wchar_t szPair[32];
        swprintf_s(szPair, L"%d+%d", percent[0], percent[1]);
        for (int i = 0; i < count; i++)
        {
            const RECT &rc = rgrc[i % 2];
            MoveTo(started[i].hwnd, rc.left + 30 + (i / 2 % 3) * (rc.right - rc.left) / 3, rc.top + 40 + (i / 6) * 420);
        }
        Pump(700);
        for (int i = 0; i < 2; i++)
            if (GetScale(&now, &most, i == 1) && now != percent[i] && !SetScale(percent[i], i == 1))
                fwprintf(g_pOut, L"%s: %d%% refused\n", szPair, percent[i]);
        Pump(2500);
        swprintf_s(sz, L"%s-live", szPair);
        CheckAll(pszOutDir, sz, started, count, fClick, &rcAll);
        for (int i = 0; i < count; i++)
            MoveTo(started[i].hwnd, rgrc[0].left + 30, rgrc[0].top + 40);
        for (int i = 0; i < count; i++)
        {
            const Started &s = started[i];
            if (fStates)
            {
                States(szPair, s, rgrc[1], pszOutDir);
                continue;
            }
            RECT rc;
            const int y = 300, xFirst = rgrc[0].left + 600, xSecond = rgrc[1].left + 600;
            auto Across = [&](int share) {   // that share of its width on the first monitor, in percent
                GetWindowRect(s.hwnd, &rc);
                MoveTo(s.hwnd, border - MulDiv(rc.right - rc.left, fRight ? share : 100 - share, 100), y);
            };
            MoveTo(s.hwnd, xFirst, y);
            CheckAt(szPair, L"first", s, fClick, nullptr);
            Across(70);
            CheckAt(szPair, L"across", s, fClick, pszOutDir);
            MoveTo(s.hwnd, xSecond, y);
            CheckAt(szPair, L"second", s, fClick, pszOutDir);
            Across(30);
            CheckAt(szPair, L"across2", s, fClick, nullptr);
            MoveTo(s.hwnd, xFirst, y);
            CheckAt(szPair, L"back", s, fClick, nullptr);
            Drag(szPair, L"dragged", s, xSecond, percent[0], pszOutDir);
            Drag(szPair, L"home", s, xFirst, percent[1], nullptr);
            MoveTo(s.hwnd, rgrc[0].left + 30, rgrc[0].top + 40);
        }
    }
    for (int i = 0; i < 2; i++)
        SetScale(initial[i], i == 1);
    for (int i = 0; i < count; i++)
        PostMessageW(started[i].hwnd, WM_CLOSE, 0, 0);
    fclose(g_pOut);
    return 0;
}

int wmain(int argc, wchar_t **argv)
{
    if (argc >= 2 && !wcscmp(argv[1], L"scale"))
    {
        int current, maximum;
        const bool fSecond = argc >= 4 && !wcscmp(argv[3], L"second");
        if (argc >= 3 && !SetScale(_wtoi(argv[2]), fSecond))
        {
            wprintf(L"refused\n");
            return 1;
        }
        if (!GetScale(&current, &maximum, fSecond))
            return 1;
        wprintf(L"%d%% (up to %d%%)\n", current, maximum);
        return 0;
    }
    if (argc >= 5 && !wcscmp(argv[1], L"window"))
    {
        for (const Case &c : c_cases)
            if (!wcscmp(c.pszName, argv[2]))
                return RunWindow(&c, _wtoi(argv[3]), _wtoi(argv[4]));
        return 1;
    }
    if (argc >= 4 && !wcscmp(argv[1], L"run"))
    {
        bool fClick = true, fFeatures = false, fChild = false;
        int hold = 0;
        for (int i = 4; i < argc; i++)
        {
            if (!wcscmp(argv[i], L"-noclick"))
                fClick = false;
            else if (!wcscmp(argv[i], L"-features"))
                fFeatures = true;
            else if (!wcscmp(argv[i], L"-child"))
                fChild = true;
            else if (!wcscmp(argv[i], L"-hold") && i + 1 < argc)
                hold = _wtoi(argv[++i]);
        }
        return Run(argv[2], argv[3], fClick, hold, fFeatures, fChild && !fFeatures);
    }
    if (argc >= 4 && !wcscmp(argv[1], L"cross"))
    {
        bool fClick = true, fStates = false;
        const wchar_t *pszCase = L"";
        for (int i = 4; i < argc; i++)
        {
            if (!wcscmp(argv[i], L"-noclick"))
                fClick = false;
            else if (!wcscmp(argv[i], L"-case") && i + 1 < argc)
                pszCase = argv[++i];
            else if (!wcscmp(argv[i], L"-states"))
                fStates = true;
        }
        return Cross(argv[2], argv[3], fClick, pszCase, fStates);
    }
    wprintf(L"dpiprobe scale [percent [second]] | run <outdir> <percent>[,...] [-noclick] [-hold <s>] [-features] [-child] | "
            L"cross <outdir> <first>,<second>[;...] [-noclick] [-case <prefix>] [-states] | window <case> <x> <y>\n");
    return 1;
}
