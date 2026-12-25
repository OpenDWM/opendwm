// A windowed DX client for the shared surface ring (docs/plan.md, layer 7), for the Windows 7 VM. Each frame draws its number as a
// barcode in the top left of the client area, so that a screenshot shows which frame the DWM composed, and whether it is torn or stale:
//
//   row 0: 16 cells, bit i of the frame number, white for 1        each cell 8 x 8 pixels, from (8, 8) of the client area
//   row 1: 16 cells, the complement                                a torn frame breaks the complement
//
// The background colour moves with the frame too. tools/vmprobe/dxshots.py decodes screenshots.
//
//   dwmdx <api> <scenario> [count] [ms]
//     api       9 (D3D9, windowed, discard), 10 (D3D10.1, feature level 9), 11 (D3D11, feature level 9),
//               90 (D3D9Ex, flip ex, two buffers), 91 (D3D9Ex, discard)
//     scenario  plain    a top-level window, presenting for ms
//               resize   count resizes, one per frame, between four sizes, presenting throughout
//               move     count moves between four positions, presenting throughout
//               child    the DX window is a child of a GDI frame
//               clip     as child, with a GDI sibling over part of it
//               glass    a top-level window with glass over the whole client area (DwmExtendFrameIntoClientArea -1)
//               full     windowed for ms/3, full screen for ms/3, windowed again
//   Layer 8 (docs/plan.md):
//               present  queued present parameters (DwmSetPresentParameters), the window's timing every frame, frame durations set and
//                        modified, a source rate for the second third, parameters not queued for the last
//               timing   the window's and the global timing every frame, no present parameters
//               gdi      DXGI only: a GDI compatible swap chain, drawn into through IDXGISurface1::GetDC each frame
//               flush    DwmFlush count times, then the mean interval, presenting between
//               magnify  a magnifier window (Magnification API, 2x) over the DX window, its source set each frame; count 1: in a layered,
//                        topmost host, as layer7probe of ../udwm has it, else a plain popup host
// Writes C:\dwm_test\dwmdx.txt (appended): the client area's screen origin and size when they settle, presents, and failures.
// Static CRT. Built by build_dwmdx.cmd.

#include <windows.h>
#include <dwmapi.h>
#include <d3d9.h>
#include <d3d10_1.h>
#include <d3d11.h>
#include <stdio.h>
#include <magnification.h>

#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "d3d9.lib")
#pragma comment(lib, "d3d10_1.lib")
#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")

namespace
{
    const int c_cCell = 8, c_xCells = 8, c_yCells = 8;
    FILE *g_log;
    int g_api;
    HWND g_hwndTop, g_hwndDx, g_hwndSibling;
    unsigned g_frame;
    unsigned g_cPresents, g_cFailures;
    HRESULT g_hrLast;

    // ---- D3D9 ----
    IDirect3D9 *g_d3d9;
    IDirect3DDevice9 *g_dev9;
    IDirect3D9Ex *g_d3d9ex;
    IDirect3DDevice9Ex *g_dev9ex;
    D3DPRESENT_PARAMETERS g_pp9;
    bool g_fGdiCompatible;

    // ---- DXGI ----
    IDXGISwapChain *g_swap;
    ID3D10Device1 *g_dev10;
    ID3D11Device *g_dev11;
    ID3D11DeviceContext *g_ctx11;
    ID3D10RenderTargetView *g_rtv10;
    ID3D11RenderTargetView *g_rtv11;
    DWORD g_rgWhite[c_cCell * c_cCell];

    void Log(const char *pszFormat, ...)
    {
        va_list args;
        va_start(args, pszFormat);
        vfprintf(g_log, pszFormat, args);
        va_end(args);
        fflush(g_log);
    }

    void Fail(const char *psz, HRESULT hr)
    {
        ++g_cFailures;
        if (hr != g_hrLast)
            Log("  %s: 0x%08X at frame %u\n", psz, (unsigned)hr, g_frame);
        g_hrLast = hr;
    }

    void ClientSize(int *pcx, int *pcy)
    {
        RECT rc;
        GetClientRect(g_hwndDx, &rc);
        *pcx = rc.right > 1 ? rc.right : 1;
        *pcy = rc.bottom > 1 ? rc.bottom : 1;
    }

    void LogPlace(const char *pszWhy)
    {
        POINT pt = {0, 0};
        ClientToScreen(g_hwndDx, &pt);
        int cx, cy;
        ClientSize(&cx, &cy);
        Log("  place %s: origin %d %d size %d %d frame %u presents %u\n", pszWhy, pt.x, pt.y, cx, cy, g_frame, g_cPresents);
    }

    // The cells that are white this frame, as rectangles of the client area.
    int Cells(RECT *rg)
    {
        int c = 0;
        const unsigned rgRows[2] = {g_frame & 0xFFFF, ~g_frame & 0xFFFF};
        for (int row = 0; row < 2; ++row)
        {
            for (int i = 0; i < 16; ++i)
            {
                if (rgRows[row] & (1u << i))
                {
                    RECT &rc = rg[c++];
                    rc.left = c_xCells + i * c_cCell;
                    rc.top = c_yCells + row * c_cCell;
                    rc.right = rc.left + c_cCell;
                    rc.bottom = rc.top + c_cCell;
                }
            }
        }
        return c;
    }

    DWORD Background()
    {
        const unsigned u = g_frame * 7;
        return 0xFF000000 | ((40 + u % 120) << 16) | ((60 + (u / 3) % 100) << 8) | (90 + (u / 5) % 80);
    }

    // ---- D3D9 ----

    bool Is9() { return g_api == 9 || g_api == 90 || g_api == 91; }

    bool Create9(bool fFull)
    {
        if (g_api != 9)
        {
            if (!g_d3d9ex)
            {
                HRESULT hr = Direct3DCreate9Ex(D3D_SDK_VERSION, &g_d3d9ex);
                if (FAILED(hr))
                {
                    Fail("Direct3DCreate9Ex", hr);
                    return false;
                }
                g_d3d9 = g_d3d9ex;
            }
        }
        if (!g_d3d9)
            g_d3d9 = Direct3DCreate9(D3D_SDK_VERSION);
        if (!g_d3d9)
            return false;
        ZeroMemory(&g_pp9, sizeof(g_pp9));
        g_pp9.Windowed = !fFull;
        g_pp9.SwapEffect = g_api == 90 ? D3DSWAPEFFECT_FLIPEX : D3DSWAPEFFECT_DISCARD;
        g_pp9.BackBufferCount = g_api == 90 ? 2 : 0;
        g_pp9.hDeviceWindow = g_hwndDx;
        g_pp9.PresentationInterval = D3DPRESENT_INTERVAL_ONE;
        g_pp9.BackBufferFormat = fFull ? D3DFMT_X8R8G8B8 : D3DFMT_UNKNOWN;
        if (fFull)
        {
            g_pp9.BackBufferWidth = GetSystemMetrics(SM_CXSCREEN);
            g_pp9.BackBufferHeight = GetSystemMetrics(SM_CYSCREEN);
        }
        HRESULT hr;
        if (g_d3d9ex)
        {
            D3DDISPLAYMODEEX mode = {sizeof(mode), g_pp9.BackBufferWidth, g_pp9.BackBufferHeight, 60, D3DFMT_X8R8G8B8, D3DSCANLINEORDERING_PROGRESSIVE};
            hr = g_d3d9ex->CreateDeviceEx(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, g_hwndTop, D3DCREATE_SOFTWARE_VERTEXPROCESSING, &g_pp9, fFull ? &mode : nullptr,
                                          &g_dev9ex);
            g_dev9 = g_dev9ex;
        }
        else
        {
            hr = g_d3d9->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, g_hwndTop, D3DCREATE_SOFTWARE_VERTEXPROCESSING, &g_pp9, &g_dev9);
        }
        if (FAILED(hr))
            Fail("CreateDevice", hr);
        return SUCCEEDED(hr);
    }

    void Reset9(bool fFull)
    {
        if (!g_dev9)
            return;
        g_pp9.Windowed = !fFull;
        g_pp9.BackBufferFormat = fFull ? D3DFMT_X8R8G8B8 : D3DFMT_UNKNOWN;
        g_pp9.BackBufferWidth = fFull ? GetSystemMetrics(SM_CXSCREEN) : 0;
        g_pp9.BackBufferHeight = fFull ? GetSystemMetrics(SM_CYSCREEN) : 0;
        HRESULT hr = g_dev9->Reset(&g_pp9);
        if (FAILED(hr))
            Fail("Reset", hr);
    }

    void Frame9()
    {
        if (!g_dev9)
            return;
        HRESULT hr = g_dev9ex ? g_dev9ex->CheckDeviceState(g_hwndDx) : g_dev9->TestCooperativeLevel();
        if (g_dev9ex && hr != D3DERR_DEVICELOST && hr != D3DERR_DEVICEHUNG && hr != D3DERR_DEVICEREMOVED)
            hr = S_OK;
        if (hr == D3DERR_DEVICELOST)
        {
            Sleep(10);
            return;
        }
        if (hr == D3DERR_DEVICENOTRESET)
            Reset9(!g_pp9.Windowed);
        else if (FAILED(hr))
        {
            // Hung or removed by an adapter restart: a new device.
            Fail("TestCooperativeLevel", hr);
            g_dev9->Release();
            g_dev9 = nullptr;
            g_dev9ex = nullptr;
            Sleep(200);
            Create9(!g_pp9.Windowed);
            return;
        }
        RECT rg[32];
        const int c = Cells(rg);
        D3DRECT rgd[32];
        for (int i = 0; i < c; ++i)
            rgd[i] = {rg[i].left, rg[i].top, rg[i].right, rg[i].bottom};
        g_dev9->Clear(0, nullptr, D3DCLEAR_TARGET, Background(), 1.0f, 0);
        if (c)
            g_dev9->Clear(c, rgd, D3DCLEAR_TARGET, 0xFFFFFFFF, 1.0f, 0);
        hr = g_dev9ex ? g_dev9ex->PresentEx(nullptr, nullptr, nullptr, nullptr, 0) : g_dev9->Present(nullptr, nullptr, nullptr, nullptr);
        if (FAILED(hr))
            Fail("Present", hr);
        else
            ++g_cPresents;
    }

    // ---- DXGI ----

    bool CreateDxgi()
    {
        int cx, cy;
        ClientSize(&cx, &cy);
        DXGI_SWAP_CHAIN_DESC scd = {};
        scd.BufferDesc.Width = cx;
        scd.BufferDesc.Height = cy;
        scd.BufferDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        scd.SampleDesc.Count = 1;
        scd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        scd.BufferCount = 1;
        scd.OutputWindow = g_hwndDx;
        scd.Windowed = TRUE;
        scd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
        scd.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH | (g_fGdiCompatible ? DXGI_SWAP_CHAIN_FLAG_GDI_COMPATIBLE : 0);
        HRESULT hr;
        if (g_api == 11)
        {
            const D3D_FEATURE_LEVEL rgLevels[] = {D3D_FEATURE_LEVEL_10_0, D3D_FEATURE_LEVEL_9_3, D3D_FEATURE_LEVEL_9_2, D3D_FEATURE_LEVEL_9_1};
            D3D_FEATURE_LEVEL level;
            hr = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, rgLevels, ARRAYSIZE(rgLevels),
                                               D3D11_SDK_VERSION, &scd, &g_swap, &g_dev11, &level, &g_ctx11);
            if (SUCCEEDED(hr))
                Log("  D3D11 feature level 0x%X\n", level);
        }
        else
        {
            const D3D10_FEATURE_LEVEL1 rgLevels[] = {D3D10_FEATURE_LEVEL_10_0, D3D10_FEATURE_LEVEL_9_3, D3D10_FEATURE_LEVEL_9_2, D3D10_FEATURE_LEVEL_9_1};
            hr = E_FAIL;
            for (D3D10_FEATURE_LEVEL1 level : rgLevels)
            {
                hr = D3D10CreateDeviceAndSwapChain1(nullptr, D3D10_DRIVER_TYPE_HARDWARE, nullptr, D3D10_CREATE_DEVICE_BGRA_SUPPORT, level,
                                                    D3D10_1_SDK_VERSION, &scd, &g_swap, &g_dev10);
                if (SUCCEEDED(hr))
                {
                    Log("  D3D10.1 feature level 0x%X\n", level);
                    break;
                }
            }
        }
        if (FAILED(hr))
            Fail("create device and swap chain", hr);
        return SUCCEEDED(hr);
    }

    void ReleaseTargets()
    {
        if (g_rtv10)
            g_rtv10->Release();
        if (g_rtv11)
            g_rtv11->Release();
        g_rtv10 = nullptr;
        g_rtv11 = nullptr;
    }

    void ReleaseDxgi()
    {
        ReleaseTargets();
        if (g_swap)
        {
            g_swap->SetFullscreenState(FALSE, nullptr);
            g_swap->Release();
        }
        if (g_ctx11)
            g_ctx11->Release();
        if (g_dev11)
            g_dev11->Release();
        if (g_dev10)
            g_dev10->Release();
        g_swap = nullptr;
        g_ctx11 = nullptr;
        g_dev11 = nullptr;
        g_dev10 = nullptr;
    }

    void ResizeDxgi()
    {
        if (!g_swap)
            return;
        ReleaseTargets();
        if (g_ctx11)
            g_ctx11->ClearState();
        HRESULT hr = g_swap->ResizeBuffers(0, 0, 0, DXGI_FORMAT_UNKNOWN,
                                           DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH | (g_fGdiCompatible ? DXGI_SWAP_CHAIN_FLAG_GDI_COMPATIBLE : 0));
        if (FAILED(hr))
            Fail("ResizeBuffers", hr);
    }

    void FrameDxgi()
    {
        if (!g_swap)
            return;
        const DWORD bg = Background();
        const float rgf[4] = {((bg >> 16) & 0xFF) / 255.0f, ((bg >> 8) & 0xFF) / 255.0f, (bg & 0xFF) / 255.0f, 1.0f};
        RECT rg[32];
        const int c = Cells(rg);
        if (g_dev11)
        {
            ID3D11Texture2D *pBuffer = nullptr;
            if (FAILED(g_swap->GetBuffer(0, __uuidof(ID3D11Texture2D), (void **)&pBuffer)))
                return;
            if (!g_rtv11)
                g_dev11->CreateRenderTargetView(pBuffer, nullptr, &g_rtv11);
            if (g_rtv11)
                g_ctx11->ClearRenderTargetView(g_rtv11, rgf);
            for (int i = 0; i < c; ++i)
            {
                D3D11_BOX box = {(UINT)rg[i].left, (UINT)rg[i].top, 0, (UINT)rg[i].right, (UINT)rg[i].bottom, 1};
                g_ctx11->UpdateSubresource(pBuffer, 0, &box, g_rgWhite, c_cCell * 4, 0);
            }
            pBuffer->Release();
        }
        else
        {
            ID3D10Texture2D *pBuffer = nullptr;
            if (FAILED(g_swap->GetBuffer(0, __uuidof(ID3D10Texture2D), (void **)&pBuffer)))
                return;
            if (!g_rtv10)
                g_dev10->CreateRenderTargetView(pBuffer, nullptr, &g_rtv10);
            if (g_rtv10)
                g_dev10->ClearRenderTargetView(g_rtv10, rgf);
            for (int i = 0; i < c; ++i)
            {
                D3D10_BOX box = {(UINT)rg[i].left, (UINT)rg[i].top, 0, (UINT)rg[i].right, (UINT)rg[i].bottom, 1};
                g_dev10->UpdateSubresource(pBuffer, 0, &box, g_rgWhite, c_cCell * 4, 0);
            }
            pBuffer->Release();
        }
        if (g_fGdiCompatible)
        {
            // GDI draws a frame over the top of the barcode rows, through the surface's DC. Needs no bound render target.
            IDXGISurface1 *pSurface = nullptr;
            if (g_dev11)
                g_ctx11->OMSetRenderTargets(0, nullptr, nullptr);
            else
                g_dev10->OMSetRenderTargets(0, nullptr, nullptr);
            if (SUCCEEDED(g_swap->GetBuffer(0, __uuidof(IDXGISurface1), (void **)&pSurface)))
            {
                HDC hdc = nullptr;
                HRESULT hrDc = pSurface->GetDC(FALSE, &hdc);
                if (SUCCEEDED(hrDc))
                {
                    RECT rc = {4, 4, c_xCells + 16 * c_cCell + 4, 6};
                    FillRect(hdc, &rc, (HBRUSH)GetStockObject(BLACK_BRUSH));
                    pSurface->ReleaseDC(nullptr);
                }
                else
                {
                    Fail("GetDC", hrDc);
                }
                pSurface->Release();
            }
        }
        HRESULT hr = g_swap->Present(1, 0);
        if (hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET)
        {
            // An adapter restart: start again with a new device.
            Fail("Present, device removed", hr);
            ReleaseDxgi();
            Sleep(200);
            CreateDxgi();
        }
        else if (FAILED(hr))
            Fail("Present", hr);
        else if (hr == DXGI_STATUS_OCCLUDED)
            Sleep(10);
        else
            ++g_cPresents;
    }

    void Frame()
    {
        ++g_frame;
        if (Is9())
            Frame9();
        else
            FrameDxgi();
    }

    // ---- Layer 8: present parameters, timing, frame durations, DwmFlush ----

    // The magnifier (Magnification.dll, loaded at run time as ../dwmcore's dwmscene does).
    typedef BOOL(WINAPI *PFNMAGSOURCE)(HWND, RECT);
    HWND g_hwndMag;
    PFNMAGSOURCE g_pfnMagSource;

    DWM_PRESENT_PARAMETERS g_dpp;
    bool g_fTiming, g_fTimingGlobal;
    int g_iDuration;    // nonzero: every 10th frame sets the duration, every 7th modifies the previous one
    unsigned g_cTimingFailures;
    HRESULT g_hrTimingLast = 1;

    void SetPresentParameters(BOOL fQueue, BOOL fUseSourceRate, UINT cBuffer)
    {
        DWM_TIMING_INFO ti = {sizeof(ti)};
        HRESULT hrTiming = DwmGetCompositionTimingInfo(nullptr, &ti);
        ZeroMemory(&g_dpp, sizeof(g_dpp));
        g_dpp.cbSize = sizeof(g_dpp);
        g_dpp.fQueue = fQueue;
        g_dpp.cRefreshStart = SUCCEEDED(hrTiming) ? ti.cRefresh + 1 : 0;
        g_dpp.cBuffer = cBuffer;
        g_dpp.fUseSourceRate = fUseSourceRate;
        g_dpp.rateSource.uiNumerator = fUseSourceRate ? 30 : 0;
        g_dpp.rateSource.uiDenominator = fUseSourceRate ? 1 : 0;
        g_dpp.cRefreshesPerFrame = 1;
        g_dpp.eSampling = DWM_SOURCE_FRAME_SAMPLING_POINT;
        HRESULT hr = DwmSetPresentParameters(g_hwndDx, &g_dpp);
        Log("  DwmSetPresentParameters queue %d source rate %d buffers %u: 0x%08X at frame %u\n", fQueue, fUseSourceRate, cBuffer, (unsigned)hr, g_frame);
    }

    void LogTiming(const char *pszWhy, HWND hwnd)
    {
        DWM_TIMING_INFO ti = {sizeof(ti)};
        HRESULT hr = DwmGetCompositionTimingInfo(hwnd, &ti);
        Log("  timing %s %s: 0x%08X refresh %u/%u frames outstanding %u next presented %I64u buffers empty %I64u frames late %I64u\n", pszWhy,
            hwnd ? "window" : "global", (unsigned)hr, ti.rateRefresh.uiNumerator, ti.rateRefresh.uiDenominator, ti.cFramesOutstanding,
            ti.cRefreshNextPresented, ti.cBuffersEmpty, ti.cFramesLate);
    }

    void AfterFrame()
    {
        if (g_hwndMag && g_pfnMagSource)
        {
            POINT pt = {0, 0};
            ClientToScreen(g_hwndDx, &pt);
            RECT rcSource = {pt.x, pt.y, pt.x + 170, pt.y + 130};
            g_pfnMagSource(g_hwndMag, rcSource);
        }
        if (g_fTiming)
        {
            DWM_TIMING_INFO ti = {sizeof(ti)};
            HRESULT hr = DwmGetCompositionTimingInfo(g_hwndDx, &ti);
            if (FAILED(hr))
            {
                ++g_cTimingFailures;
                if (hr != g_hrTimingLast)
                    Log("  window timing: 0x%08X at frame %u\n", (unsigned)hr, g_frame);
            }
            g_hrTimingLast = hr;
        }
        if (g_fTimingGlobal)
        {
            DWM_TIMING_INFO ti = {sizeof(ti)};
            DwmGetCompositionTimingInfo(nullptr, &ti);
        }
        if (g_iDuration)
        {
            if (g_frame % 10 == 0)
                DwmSetDxFrameDuration(g_hwndDx, 1 + (g_frame / 10) % 3);
            if (g_frame % 7 == 0)
                DwmModifyPreviousDxFrameDuration(g_hwndDx, (g_frame / 7) % 2 ? 1 : 2, (g_frame / 7) % 2);
        }
    }

    void Resized()
    {
        if (Is9())
            Reset9(g_dev9 && !g_pp9.Windowed);
        else
            ResizeDxgi();
    }

    void SetFull(bool fFull)
    {
        if (Is9())
            Reset9(fFull);
        else if (g_swap)
        {
            HRESULT hr = g_swap->SetFullscreenState(fFull, nullptr);
            if (FAILED(hr))
                Fail("SetFullscreenState", hr);
            ResizeDxgi();
        }
        Log("  full screen %d at frame %u\n", fFull, g_frame);
    }

    LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
    {
        switch (msg)
        {
        case WM_SIZE:
            if (hwnd == g_hwndDx)
                Resized();
            return 0;
        case WM_PAINT:
        {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            if (hwnd != g_hwndDx)
                FillRect(hdc, &ps.rcPaint, (HBRUSH)GetStockObject(hwnd == g_hwndSibling ? GRAY_BRUSH : WHITE_BRUSH));
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_ERASEBKGND:
            return 1;
        case WM_CLOSE:
            PostQuitMessage(0);
            return 0;
        }
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }

    bool Pump()
    {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
        {
            if (msg.message == WM_QUIT)
                return false;
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        return true;
    }

    // Presents until the time is up.
    void Run(DWORD ms)
    {
        const DWORD dwEnd = GetTickCount() + ms;
        while ((int)(dwEnd - GetTickCount()) > 0 && Pump())
        {
            Frame();
            AfterFrame();
        }
    }
}

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR, int)
{
    int argc = 0;
    PWSTR *argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    g_api = argc > 1 ? _wtoi(argv[1]) : 9;
    const wchar_t *pszScenario = argc > 2 ? argv[2] : L"plain";
    const int count = argc > 3 ? _wtoi(argv[3]) : 100;
    const DWORD ms = argc > 4 ? (DWORD)_wtoi(argv[4]) : 6000;
    g_log = _wfopen(L"C:\\dwm_test\\dwmdx.txt", L"a");
    if (!g_log)
        return 1;
    for (DWORD &dw : g_rgWhite)
        dw = 0xFFFFFFFF;
    Log("dwmdx %d %ls %d %lu\n", g_api, pszScenario, count, ms);

    SetProcessDPIAware();
    WNDCLASSW wc = {};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = L"dwmdx";
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    RegisterClassW(&wc);

    const bool fChild = !lstrcmpW(pszScenario, L"child") || !lstrcmpW(pszScenario, L"clip");
    const DWORD c_style = WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN;
    g_hwndTop = CreateWindowExW(0, L"dwmdx", L"dwmdx", c_style, 100, 100, fChild ? 520 : 360, fChild ? 420 : 300, nullptr, nullptr, hInstance, nullptr);
    g_hwndDx = g_hwndTop;
    if (fChild)
    {
        g_hwndDx = CreateWindowExW(0, L"dwmdx", L"dx", WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS, 20, 20, 320, 240, g_hwndTop, nullptr, hInstance, nullptr);
        if (!lstrcmpW(pszScenario, L"clip"))
        {
            g_hwndSibling = CreateWindowExW(0, L"dwmdx", L"sibling", WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS, 220, 160, 200, 160, g_hwndTop, nullptr, hInstance, nullptr);
            SetWindowPos(g_hwndSibling, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
        }
    }
    ShowWindow(g_hwndTop, SW_SHOW);
    UpdateWindow(g_hwndTop);
    if (!lstrcmpW(pszScenario, L"glass"))
    {
        MARGINS margins = {-1, -1, -1, -1};
        Log("  DwmExtendFrameIntoClientArea 0x%08X\n", (unsigned)DwmExtendFrameIntoClientArea(g_hwndTop, &margins));
    }

    g_fGdiCompatible = !lstrcmpW(pszScenario, L"gdi");
    const bool fCreated = Is9() ? Create9(false) : CreateDxgi();
    if (fCreated)
    {
        Run(500);
        LogPlace("start");
        if (!lstrcmpW(pszScenario, L"resize"))
        {
            static const SIZE c_rgSizes[] = {{360, 300}, {500, 380}, {260, 220}, {640, 480}};
            for (int i = 0; i < count && Pump(); ++i)
            {
                const SIZE &size = c_rgSizes[i % 4];
                SetWindowPos(g_hwndTop, nullptr, 0, 0, size.cx, size.cy, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
                Frame();
                Frame();
            }
            SetWindowPos(g_hwndTop, nullptr, 0, 0, 360, 300, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
            Run(500);
            LogPlace("resized");
        }
        else if (!lstrcmpW(pszScenario, L"move"))
        {
            static const POINT c_rgPlaces[] = {{100, 100}, {400, 120}, {150, 350}, {600, 300}};
            for (int i = 0; i < count && Pump(); ++i)
            {
                const POINT &pt = c_rgPlaces[i % 4];
                SetWindowPos(g_hwndTop, nullptr, pt.x, pt.y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
                Frame();
                Frame();
            }
            SetWindowPos(g_hwndTop, nullptr, 100, 100, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
            Run(500);
            LogPlace("moved");
        }
        else if (!lstrcmpW(pszScenario, L"present"))
        {
            LogTiming("before", g_hwndDx);
            SetPresentParameters(TRUE, FALSE, 2);
            g_fTiming = true;
            g_iDuration = 1;
            Run(ms / 3);
            LogTiming("queued", g_hwndDx);
            SetPresentParameters(TRUE, TRUE, 3);
            Run(ms / 3);
            LogTiming("source rate", g_hwndDx);
            SetPresentParameters(FALSE, FALSE, 2);
            g_iDuration = 0;
            Run(500);
            LogTiming("not queued", g_hwndDx);
            LogPlace("present");
        }
        else if (!lstrcmpW(pszScenario, L"magnify"))
        {
            HMODULE hMag = LoadLibraryW(L"Magnification.dll");
            typedef BOOL(WINAPI * PFNMAGINIT)();
            typedef BOOL(WINAPI * PFNMAGTRANSFORM)(HWND, PMAGTRANSFORM);
            PFNMAGINIT pfnInit = hMag ? (PFNMAGINIT)GetProcAddress(hMag, "MagInitialize") : nullptr;
            if (pfnInit && pfnInit())
            {
                const bool fLayered = count == 1;
                HWND hwndHost = CreateWindowExW(fLayered ? WS_EX_TOPMOST | WS_EX_LAYERED : 0, L"dwmdx", L"magnifier host", WS_POPUP | WS_BORDER, 500, 100, 360, 280,
                                                nullptr, nullptr, hInstance, nullptr);
                if (fLayered)
                    SetLayeredWindowAttributes(hwndHost, 0, 255, LWA_ALPHA);
                g_hwndMag = CreateWindowExW(0, WC_MAGNIFIERW, L"MagnifierWindow", WS_CHILD | MS_SHOWMAGNIFIEDCURSOR | WS_VISIBLE, 0, 0, 340, 260, hwndHost, nullptr,
                                            hInstance, nullptr);
                MAGTRANSFORM transform = {};
                transform.v[0][0] = 2.0f;
                transform.v[1][1] = 2.0f;
                transform.v[2][2] = 1.0f;
                ((PFNMAGTRANSFORM)GetProcAddress(hMag, "MagSetWindowTransform"))(g_hwndMag, &transform);
                g_pfnMagSource = (PFNMAGSOURCE)GetProcAddress(hMag, "MagSetWindowSource");
                ShowWindow(hwndHost, SW_SHOWNOACTIVATE);
                Log("  magnifier %p in %s host %p\n", g_hwndMag, fLayered ? "a layered" : "a plain", hwndHost);
                LogTiming("magnified", g_hwndDx);
                Run(ms);
                g_hwndMag = nullptr;
                DestroyWindow(hwndHost);
                ((PFNMAGINIT)GetProcAddress(hMag, "MagUninitialize"))();
            }
            else
            {
                Log("  MagInitialize failed\n");
            }
        }
        else if (!lstrcmpW(pszScenario, L"timing"))
        {
            g_fTiming = true;
            g_fTimingGlobal = true;
            Run(ms / 2);
            LogTiming("half", g_hwndDx);
            LogTiming("half", nullptr);
        }
        else if (!lstrcmpW(pszScenario, L"flush"))
        {
            LARGE_INTEGER f, t0, t1;
            QueryPerformanceFrequency(&f);
            QueryPerformanceCounter(&t0);
            int cFlushed = 0;
            for (int i = 0; i < count && Pump(); ++i)
            {
                if (SUCCEEDED(DwmFlush()))
                    ++cFlushed;
                if (i % 2)
                    Frame();
            }
            QueryPerformanceCounter(&t1);
            const double msTotal = (t1.QuadPart - t0.QuadPart) * 1000.0 / f.QuadPart;
            Log("  DwmFlush %d of %d, mean %.2f ms\n", cFlushed, count, cFlushed ? msTotal / cFlushed : 0.0);
        }
        else if (!lstrcmpW(pszScenario, L"full"))
        {
            Run(ms / 3);
            SetFull(true);
            Run(ms / 3);
            SetFull(false);
            Run(500);
            LogPlace("windowed again");
        }
        Run(ms);
        LogPlace("end");
    }
    Log("  presents %u, failures %u, last 0x%08X, window timing failures %u\n", g_cPresents, g_cFailures, (unsigned)g_hrLast, g_cTimingFailures);

    ReleaseTargets();
    if (g_swap)
    {
        g_swap->SetFullscreenState(FALSE, nullptr);
        g_swap->Release();
    }
    if (g_ctx11)
        g_ctx11->Release();
    if (g_dev11)
        g_dev11->Release();
    if (g_dev10)
        g_dev10->Release();
    if (g_dev9)
        g_dev9->Release();
    if (g_d3d9)
        g_d3d9->Release();
    (void)g_d3d9ex;
    DestroyWindow(g_hwndTop);
    fclose(g_log);
    return 0;
}
