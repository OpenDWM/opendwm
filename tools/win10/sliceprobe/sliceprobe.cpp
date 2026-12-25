// sliceprobe.exe [syscall number, hex] [out.bmp] (docs/magnifier-plan.md §8.4 step 5): does 10240's slicer work under
// the session's DWM?
//
// The slicer is reached through NtUserSlicerControl (win32kfull 0x1C0223A60), which no DLL exports, so this calls its
// system call. Its number is a position in win32k.sys's alphabetical table, so servicing moves it: RTM's is 0x144B, the
// VM's 10.0.10240.21161 has one entry more before it, 0x144C (the default). `svctable.py <win32k.sys> <number>` names
// the function a number reaches; read the guest's own win32k.sys (copied to the host) before trusting one. On 19041
// and later win32u.dll exports NtUserSlicerControl's stub, which holds the number: 0x1502 in 19041.4894, 0x1503 in the
// LTSC VM's 19041.7940 (docs/magnifier-plan.md §9; read the guest's own win32u.dll). The report is unbuffered: on the
// LTSC VM under OpenDWM the closing DestroyWindow hangs (docs/win10-19041-plan.md §8.2). The window
// (128x64, topmost, at 300,300) shows a white bar 8 pixels wide that moves 4 pixels a tick over black. Then:
//   op 9  refused (FALSE, last error 87): proof that the number reaches NtUserSlicerControl;
//   op 0  a slicer's lens context for the window;
//   op 2  one shared 640x480 B8G8R8A8 texture for the window's monitor, cleared to magenta;
//   op 3  the window's rectangle, 20 slices, one each presented frame;
//   2 seconds of animation;
//   op 4  the result (HRESULT, slices taken), which also stops the slicer;
//   op 1  the lens context ended.
// The texture is saved as a top-down 32-bit BMP (default sliceprobe.bmp), and each cell (5 across, 7 down) is reported:
// where its bar is, or that it is still magenta. Exit 0 when op 4 reports S_OK and 20 slices. Standalone (static CRT).
//
// Build (from the repo root, in a VS x64 prompt):
//   cl /nologo /O2 /MT /EHsc tools\win10\sliceprobe\sliceprobe.cpp /Fe:build\sliceprobe\sliceprobe.exe
//      /Fo:build\sliceprobe\ d3d11.lib dxgi.lib user32.lib gdi32.lib

#include <windows.h>
#include <d3d11.h>
#include <dxgi.h>
#include <stdio.h>
#include <stdlib.h>

namespace
{
const int c_cxCell = 128, c_cyCell = 64;             // the window, and so each slice
const UINT c_cxTexture = 640, c_cyTexture = 480;     // 5 x 7 cells
const UINT c_cSlices = 20;
const int c_xWindow = 300, c_yWindow = 300;

typedef ULONG_PTR(WINAPI *PFN_SLICERCONTROL)(HWND hwnd, UINT op, void *pv, UINT cb);

// NtUserSlicerControl's data (MagSlicerControl 0x1C0201724).
struct SlicerTexture        // op 2, per texture
{
    LUID luidAdapter;       // +0x00
    HMONITOR hMonitor;      // +0x08
    HANDLE hShared;         // +0x10
    UINT flags;             // +0x18 bit 0: a stereo eye
    UINT reserved;
};
struct SlicerTextures       // op 2
{
    UINT cTextures;
    UINT format;
    UINT width;
    UINT height;
    SlicerTexture rgTextures[1];
};
struct SlicerParams         // op 3
{
    RECT rcSource;
    UINT cSlices;
    UINT cFramesBetween;
};
static_assert(sizeof(SlicerTextures) == 48, "op 2");
static_assert(sizeof(SlicerParams) == 24, "op 3");

UINT g_tick;

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    switch (msg)
    {
    case WM_TIMER:
        g_tick++;
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT:
    {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc = { 0, 0, c_cxCell, c_cyCell };
        FillRect(hdc, &rc, (HBRUSH)GetStockObject(BLACK_BRUSH));
        int x = (int)((g_tick * 4) % c_cxCell);
        RECT bar = { x, 0, x + 8, c_cyCell };
        FillRect(hdc, &bar, (HBRUSH)GetStockObject(WHITE_BRUSH));
        EndPaint(hwnd, &ps);
        return 0;
    }
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

void Pump(DWORD ms)
{
    DWORD start = GetTickCount();
    while (GetTickCount() - start < ms)
    {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
        {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        Sleep(1);
    }
}

// One call, with the last error set to 0xBEEF before it: a value left there was not set by the kernel.
ULONG_PTR Call(PFN_SLICERCONTROL pfn, HWND hwnd, UINT op, void *pv, UINT cb, const char *pszName)
{
    SetLastError(0xBEEF);
    ULONG_PTR result = pfn(hwnd, op, pv, cb);
    DWORD error = GetLastError();
    printf("op %u (%s): returned 0x%llX, last error %lu (0x%lX)\n", op, pszName, (unsigned long long)result, error, error);
    return result;
}

bool Check(const char *step, HRESULT hr)
{
    if (FAILED(hr))
        printf("%s: 0x%08lX\n", step, (unsigned long)hr);
    return SUCCEEDED(hr);
}

// The texture as a BMP, and per cell: the bar's left edge (the first column whose middle pixel is white), "magenta"
// (not written), or "?".
void Report(ID3D11DeviceContext *pContext, ID3D11Texture2D *pStaging, const wchar_t *pszPath)
{
    D3D11_MAPPED_SUBRESOURCE mapped;
    if (!Check("Map", pContext->Map(pStaging, 0, D3D11_MAP_READ, 0, &mapped)))
        return;
    BITMAPFILEHEADER file = {};
    BITMAPINFOHEADER info = {};
    info.biSize = sizeof(info);
    info.biWidth = (LONG)c_cxTexture;
    info.biHeight = -(LONG)c_cyTexture;
    info.biPlanes = 1;
    info.biBitCount = 32;
    file.bfType = 0x4D42;
    file.bfOffBits = sizeof(file) + sizeof(info);
    file.bfSize = file.bfOffBits + 4 * c_cxTexture * c_cyTexture;
    FILE *pFile = nullptr;
    _wfopen_s(&pFile, pszPath, L"wb");
    if (pFile)
    {
        fwrite(&file, sizeof(file), 1, pFile);
        fwrite(&info, sizeof(info), 1, pFile);
        for (UINT y = 0; y < c_cyTexture; y++)
            fwrite(static_cast<const BYTE *>(mapped.pData) + y * mapped.RowPitch, 4, c_cxTexture, pFile);
        fclose(pFile);
        printf("texture saved to %ls\n", pszPath);
    }
    for (UINT i = 0; i < (c_cxTexture / c_cxCell) * (c_cyTexture / c_cyCell); i++)
    {
        UINT x0 = (i % (c_cxTexture / c_cxCell)) * c_cxCell, y = (i / (c_cxTexture / c_cxCell)) * c_cyCell + c_cyCell / 2;
        const BYTE *pRow = static_cast<const BYTE *>(mapped.pData) + y * mapped.RowPitch;
        const BYTE *pFirst = pRow + 4 * x0;
        int bar = -1;
        bool fMagenta = pFirst[0] > 200 && pFirst[1] < 50 && pFirst[2] > 200;
        for (int x = 0; x < c_cxCell && bar < 0; x++)
        {
            const BYTE *p = pRow + 4 * (x0 + x);
            if (p[0] > 200 && p[1] > 200 && p[2] > 200)
                bar = x;
        }
        if (bar >= 0)
            printf("cell %2u: bar at %3d\n", i, bar);
        else
            printf("cell %2u: %s (first pixel %02X%02X%02X)\n", i, fMagenta ? "magenta" : "?", pFirst[2], pFirst[1],
                   pFirst[0]);
    }
    pContext->Unmap(pStaging, 0);
}
}

int wmain(int argc, wchar_t **argv)
{
    UINT number = argc > 1 ? (UINT)wcstoul(argv[1], nullptr, 16) : 0x144C;
    const wchar_t *pszOut = argc > 2 ? argv[2] : L"sliceprobe.bmp";
    SetProcessDPIAware();
    setvbuf(stdout, nullptr, _IONBF, 0);    // a redirected report survives a process that hangs or is killed

    BYTE rgbStub[] = { 0x4C, 0x8B, 0xD1, 0xB8, 0, 0, 0, 0, 0x0F, 0x05, 0xC3 };    // mov r10, rcx; mov eax, n; syscall; ret
    memcpy(rgbStub + 4, &number, 4);
    void *pvStub = VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!pvStub)
        return 2;
    memcpy(pvStub, rgbStub, sizeof(rgbStub));
    PFN_SLICERCONTROL SlicerControl = reinterpret_cast<PFN_SLICERCONTROL>(pvStub);
    printf("NtUserSlicerControl: system call 0x%X\n", number);
    // Before every call the last error is set to 0xBEEF, so a call that leaves it shows that.

    WNDCLASSW wc = {};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"SliceProbe";
    RegisterClassW(&wc);
    HWND hwnd = CreateWindowExW(WS_EX_TOPMOST, L"SliceProbe", L"sliceprobe", WS_POPUP | WS_VISIBLE, c_xWindow, c_yWindow,
                                c_cxCell, c_cyCell, nullptr, nullptr, wc.hInstance, nullptr);
    if (!hwnd)
        return 2;
    SetTimer(hwnd, 1, 10, nullptr);
    Pump(500);

    ID3D11Device *pDevice = nullptr;
    ID3D11DeviceContext *pContext = nullptr;
    IDXGIDevice *pDxgiDevice = nullptr;
    IDXGIAdapter *pAdapter = nullptr;
    ID3D11Texture2D *pTexture = nullptr;
    ID3D11Texture2D *pStaging = nullptr;
    ID3D11RenderTargetView *pView = nullptr;
    IDXGIResource *pResource = nullptr;
    int exitCode = 1;
    if (!Check("D3D11CreateDevice", D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr,
                                                       D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0, D3D11_SDK_VERSION,
                                                       &pDevice, nullptr, &pContext)))
        return 1;
    DXGI_ADAPTER_DESC adapter = {};
    D3D11_TEXTURE2D_DESC desc = {};
    desc.Width = c_cxTexture;
    desc.Height = c_cyTexture;
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    desc.MiscFlags = D3D11_RESOURCE_MISC_SHARED;
    HANDLE hShared = nullptr;
    if (Check("QI IDXGIDevice", pDevice->QueryInterface(__uuidof(IDXGIDevice), (void **)&pDxgiDevice)) &&
        Check("GetAdapter", pDxgiDevice->GetAdapter(&pAdapter)) && Check("GetDesc", pAdapter->GetDesc(&adapter)) &&
        Check("CreateTexture2D", pDevice->CreateTexture2D(&desc, nullptr, &pTexture)) &&
        Check("CreateRenderTargetView", pDevice->CreateRenderTargetView(pTexture, nullptr, &pView)) &&
        Check("QI IDXGIResource", pTexture->QueryInterface(__uuidof(IDXGIResource), (void **)&pResource)) &&
        Check("GetSharedHandle", pResource->GetSharedHandle(&hShared)))
    {
        const float rgMagenta[4] = { 1.0f, 0.0f, 1.0f, 1.0f };
        pContext->ClearRenderTargetView(pView, rgMagenta);
        pContext->Flush();
        printf("adapter %ls, LUID %08lX:%08lX, texture handle %p\n", adapter.Description, adapter.AdapterLuid.HighPart,
               adapter.AdapterLuid.LowPart, hShared);

        // An op the kernel refuses (op 9: STATUS_INVALID_PARAMETER): FALSE and error 87 show that the call arrives.
        ULONG_PTR result = Call(SlicerControl, hwnd, 9, nullptr, 0, "invalid");
        result = Call(SlicerControl, hwnd, 0, nullptr, 0, "lens context");

        SlicerTextures textures = {};
        textures.cTextures = 1;
        textures.format = DXGI_FORMAT_B8G8R8A8_UNORM;
        textures.width = c_cxTexture;
        textures.height = c_cyTexture;
        textures.rgTextures[0].luidAdapter = adapter.AdapterLuid;
        textures.rgTextures[0].hMonitor = MonitorFromWindow(hwnd, MONITOR_DEFAULTTOPRIMARY);
        textures.rgTextures[0].hShared = hShared;
        result = Call(SlicerControl, hwnd, 2, &textures, sizeof(textures), "textures");

        RECT rcWindow;
        GetWindowRect(hwnd, &rcWindow);
        SlicerParams params = { rcWindow, c_cSlices, 0 };
        printf("slicer %ld,%ld-%ld,%ld, %u slices\n", rcWindow.left, rcWindow.top, rcWindow.right, rcWindow.bottom,
               c_cSlices);
        result = Call(SlicerControl, hwnd, 3, &params, sizeof(params), "slicer");
        UINT tickStart = g_tick;
        Pump(2000);
        printf("ticks painted: %u\n", g_tick - tickStart);

        DWORD rgdwStatus[8];
        memset(rgdwStatus, 0xCC, sizeof(rgdwStatus));      // what the kernel does not write stays CCCCCCCC
        result = Call(SlicerControl, hwnd, 4, rgdwStatus, sizeof(rgdwStatus), "status");
        printf("status: %08lX %08lX %08lX %08lX %08lX %08lX %08lX %08lX (+0 HRESULT, +24 slices)\n", rgdwStatus[0],
               rgdwStatus[1], rgdwStatus[2], rgdwStatus[3], rgdwStatus[4], rgdwStatus[5], rgdwStatus[6], rgdwStatus[7]);
        if (result && rgdwStatus[0] == 0 && rgdwStatus[6] == c_cSlices)
            exitCode = 0;

        D3D11_TEXTURE2D_DESC staging = desc;
        staging.Usage = D3D11_USAGE_STAGING;
        staging.BindFlags = 0;
        staging.MiscFlags = 0;
        staging.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        if (Check("CreateTexture2D (staging)", pDevice->CreateTexture2D(&staging, nullptr, &pStaging)))
        {
            pContext->CopyResource(pStaging, pTexture);
            Report(pContext, pStaging, pszOut);
        }

        Call(SlicerControl, hwnd, 1, nullptr, 0, "end");
    }
    if (pStaging)
        pStaging->Release();
    if (pResource)
        pResource->Release();
    if (pView)
        pView->Release();
    if (pTexture)
        pTexture->Release();
    if (pAdapter)
        pAdapter->Release();
    if (pDxgiDevice)
        pDxgiDevice->Release();
    if (pContext)
        pContext->Release();
    if (pDevice)
        pDevice->Release();
    DestroyWindow(hwnd);
    printf("exit %d\n", exitCode);
    return exitCode;
}
