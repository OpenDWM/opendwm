// dxprobe.exe [flipex|d3d9] [seconds] (docs/win10-plan.md §4, "Windowed DX content on 10240"): does a windowed D3D9
// window show its frames under the session's DWM?
//
// A window with a 320x240 client area at (100, 100) presents continuously for the given seconds (default 10). Each
// second's frames are cleared to one colour, in turn red, green, blue and yellow, so a screenshot tells which second's
// frames reached the screen; two screenshots a second or more apart must differ. flipex (the default): a D3D9Ex device
// with D3DSWAPEFFECT_FLIPEX, whose buffers are a composition surface from Windows 8 on (item A); d3d9: a plain D3D9
// device (Direct3DCreate9, D3DSWAPEFFECT_DISCARD). One line a second: its colour, the presents and the failed ones.
// Exit 0 when every present succeeded. Standalone tool (static CRT).
//
// Build (from the repo root, in a VS x64 prompt):
//   cl /nologo /O2 /MT /EHsc tools\win10\dxprobe\dxprobe.cpp /Fe:build\dxprobe\dxprobe.exe /Fo:build\dxprobe\
//      d3d9.lib user32.lib

#include <windows.h>
#include <d3d9.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const D3DCOLOR c_rgColors[4] = {D3DCOLOR_XRGB(255, 0, 0), D3DCOLOR_XRGB(0, 255, 0), D3DCOLOR_XRGB(0, 0, 255),
                                       D3DCOLOR_XRGB(255, 255, 0)};
static const char *const c_rgNames[4] = {"red", "green", "blue", "yellow"};

int main(int argc, char **argv)
{
    bool fFlipEx = true;
    int seconds = 10;
    for (int i = 1; i < argc; ++i)
    {
        if (strcmp(argv[i], "d3d9") == 0)
            fFlipEx = false;
        else if (strcmp(argv[i], "flipex") == 0)
            fFlipEx = true;
        else
            seconds = atoi(argv[i]);
    }

    WNDCLASSW wc = {};
    wc.lpfnWndProc = DefWindowProcW;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.lpszClassName = L"dxprobe";
    RegisterClassW(&wc);
    RECT rc = {0, 0, 320, 240};
    AdjustWindowRect(&rc, WS_OVERLAPPEDWINDOW, FALSE);
    HWND hwnd = CreateWindowW(L"dxprobe", fFlipEx ? L"dxprobe flipex" : L"dxprobe d3d9", WS_OVERLAPPEDWINDOW | WS_VISIBLE,
                              100, 100, rc.right - rc.left, rc.bottom - rc.top, nullptr, nullptr, wc.hInstance, nullptr);
    if (!hwnd)
    {
        printf("CreateWindow: %lu\n", GetLastError());
        return 1;
    }

    D3DPRESENT_PARAMETERS pp = {};
    pp.Windowed = TRUE;
    pp.BackBufferWidth = 320;
    pp.BackBufferHeight = 240;
    pp.BackBufferFormat = D3DFMT_X8R8G8B8;
    pp.hDeviceWindow = hwnd;
    pp.PresentationInterval = D3DPRESENT_INTERVAL_ONE;
    IDirect3DDevice9 *pDevice = nullptr;
    IDirect3DDevice9Ex *pDeviceEx = nullptr;
    HRESULT hr;
    if (fFlipEx)
    {
        IDirect3D9Ex *pD3D = nullptr;
        hr = Direct3DCreate9Ex(D3D_SDK_VERSION, &pD3D);
        if (FAILED(hr))
        {
            printf("Direct3DCreate9Ex: 0x%08lX\n", (unsigned long)hr);
            return 1;
        }
        pp.SwapEffect = D3DSWAPEFFECT_FLIPEX;
        pp.BackBufferCount = 2;
        hr = pD3D->CreateDeviceEx(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, hwnd, D3DCREATE_SOFTWARE_VERTEXPROCESSING, &pp,
                                  nullptr, &pDeviceEx);
        pDevice = pDeviceEx;
    }
    else
    {
        IDirect3D9 *pD3D = Direct3DCreate9(D3D_SDK_VERSION);
        if (!pD3D)
        {
            printf("Direct3DCreate9 failed\n");
            return 1;
        }
        pp.SwapEffect = D3DSWAPEFFECT_DISCARD;
        pp.BackBufferCount = 1;
        hr = pD3D->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, hwnd, D3DCREATE_SOFTWARE_VERTEXPROCESSING, &pp,
                                &pDevice);
    }
    if (FAILED(hr))
    {
        printf("CreateDevice%s: 0x%08lX\n", fFlipEx ? "Ex" : "", (unsigned long)hr);
        return 1;
    }
    printf("%s device, presenting for %d s\n", fFlipEx ? "D3D9Ex FlipEx" : "D3D9 discard", seconds);
    fflush(stdout);

    const DWORD start = GetTickCount();
    UINT cPresents = 0, cFailed = 0, cAllFailed = 0;
    HRESULT hrLast = S_OK;
    int lastSecond = 0;
    for (;;)
    {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
        {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        const DWORD ms = GetTickCount() - start;
        const int second = static_cast<int>(ms / 1000);
        if (second != lastSecond || second >= seconds)
        {
            printf("second %d: %s, %u presents, %u failed (last 0x%08lX)\n", lastSecond, c_rgNames[lastSecond % 4],
                   cPresents, cFailed, (unsigned long)hrLast);
            fflush(stdout);
            lastSecond = second;
            cPresents = cFailed = 0;
        }
        if (second >= seconds)
            break;
        pDevice->Clear(0, nullptr, D3DCLEAR_TARGET, c_rgColors[second % 4], 1.0f, 0);
        hr = fFlipEx ? pDeviceEx->PresentEx(nullptr, nullptr, nullptr, nullptr, 0)
                     : pDevice->Present(nullptr, nullptr, nullptr, nullptr);
        ++cPresents;
        if (FAILED(hr))
        {
            ++cFailed;
            ++cAllFailed;
            hrLast = hr;
        }
        Sleep(10);
    }
    pDevice->Release();
    DestroyWindow(hwnd);
    return cAllFailed ? 1 : 0;
}
