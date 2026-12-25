// Whether windows that present by a blt reach the screen (dwmapi #100, DwmpDxGetWindowSharedSurface, for d3d9, dxgi, ddraw):
// each case presents red, green and blue in its own window and reads the composed screen at the window's centre.
// The runtimes load System32's dwmapi through an API set, so compare dwmapis by installing them (dwmapiswap.cmd).
//
//   dxblt <output file>        about 15 s, on the user's desktop; the windows are topmost at (100, 100)
//
// Build (x64, VS developer prompt): cl /O2 /MT /W4 dxblt.cpp user32.lib gdi32.lib d3d9.lib d3d11.lib dxgi.lib opengl32.lib ddraw.lib dxguid.lib
#define DIRECTDRAW_VERSION 0x0700
#include <windows.h>
#include <cstdio>
#include <d3d9.h>
#include <d3d11.h>
#include <ddraw.h>
#include <GL/gl.h>

static FILE *s_pf;
static const COLORREF c_rg[3] = {RGB(255, 0, 0), RGB(0, 255, 0), RGB(0, 0, 255)};

static HWND Window(const char *psz)
{
    HWND h = CreateWindowExA(WS_EX_TOPMOST, "OpenDwmDxBlt", psz, WS_OVERLAPPEDWINDOW | WS_VISIBLE, 100, 100, 400, 300, nullptr, nullptr, nullptr, nullptr);
    SetForegroundWindow(h);
    return h;
}

static void Pump(DWORD ms)
{
    for (DWORD t = GetTickCount(); GetTickCount() - t < ms; Sleep(1))
        for (MSG m; PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE);) DispatchMessageW(&m);
}

// Presents each colour for 400 ms and reads the screen after it.
template <typename P> static void Run(const char *psz, HWND h, P present)
{
    fprintf(s_pf, "%-22s", psz);
    for (COLORREF c : c_rg)
    {
        HRESULT hr = S_OK;
        int cFrames = 0;
        for (DWORD t = GetTickCount(); GetTickCount() - t < 400; ++cFrames) { hr = present(c); Pump(15); }
        RECT rc; GetClientRect(h, &rc);
        POINT p = {rc.right / 2, rc.bottom / 2};
        ClientToScreen(h, &p);
        Sleep(60);
        HDC hdc = GetDC(nullptr);
        COLORREF cr = GetPixel(hdc, p.x, p.y);
        ReleaseDC(nullptr, hdc);
        fprintf(s_pf, " %08lX %s", hr, cr == c ? "ok" : "WRONG");
        if (cr != c) fprintf(s_pf, "(%06lX)", cr);
    }
    fputc('\n', s_pf); fflush(s_pf);
    DestroyWindow(h);
    Pump(100);
}

static void D3D9()
{
    HWND h = Window("d3d9");
    IDirect3D9 *p = Direct3DCreate9(D3D_SDK_VERSION);
    D3DPRESENT_PARAMETERS pp = {};
    pp.Windowed = TRUE; pp.SwapEffect = D3DSWAPEFFECT_DISCARD; pp.hDeviceWindow = h; pp.BackBufferFormat = D3DFMT_X8R8G8B8;
    IDirect3DDevice9 *d = nullptr;
    HRESULT hr = p ? p->CreateDevice(0, D3DDEVTYPE_HAL, h, D3DCREATE_SOFTWARE_VERTEXPROCESSING, &pp, &d) : E_FAIL;
    if (!d) { fprintf(s_pf, "d3d9 no device %08lX\n", hr); DestroyWindow(h); return; }
    Run("d3d9", h, [&](COLORREF c) { d->Clear(0, nullptr, D3DCLEAR_TARGET, D3DCOLOR_XRGB(GetRValue(c), GetGValue(c), GetBValue(c)), 1, 0); return d->Present(nullptr, nullptr, nullptr, nullptr); });
    d->Release(); p->Release();
}

static void Dxgi(const char *psz, D3D_DRIVER_TYPE type, DXGI_FORMAT format, DXGI_SWAP_EFFECT effect)
{
    HWND h = Window(psz);
    DXGI_SWAP_CHAIN_DESC sd = {};
    sd.BufferDesc.Format = format; sd.SampleDesc.Count = 1; sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; sd.BufferCount = 1;
    sd.OutputWindow = h; sd.Windowed = TRUE; sd.SwapEffect = effect;
    IDXGISwapChain *s = nullptr; ID3D11Device *d = nullptr; ID3D11DeviceContext *x = nullptr;
    HRESULT hr = D3D11CreateDeviceAndSwapChain(nullptr, type, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &sd, &s, &d, nullptr, &x);
    if (FAILED(hr)) { fprintf(s_pf, "%s no device %08lX\n", psz, hr); DestroyWindow(h); return; }
    ID3D11Texture2D *t = nullptr; ID3D11RenderTargetView *v = nullptr;
    s->GetBuffer(0, __uuidof(ID3D11Texture2D), (void **)&t);
    d->CreateRenderTargetView(t, nullptr, &v);
    Run(psz, h, [&](COLORREF c) { float rg[4] = {GetRValue(c) / 255.f, GetGValue(c) / 255.f, GetBValue(c) / 255.f, 1}; x->ClearRenderTargetView(v, rg); return s->Present(0, 0); });
    v->Release(); t->Release(); s->Release(); x->Release(); d->Release();
}

static void OpenGL()
{
    HWND h = Window("opengl");
    HDC hdc = GetDC(h);
    PIXELFORMATDESCRIPTOR pfd = {sizeof(pfd), 1, PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER, PFD_TYPE_RGBA, 32};
    SetPixelFormat(hdc, ChoosePixelFormat(hdc, &pfd), &pfd);
    HGLRC gl = wglCreateContext(hdc);
    if (!gl || !wglMakeCurrent(hdc, gl)) { fprintf(s_pf, "opengl no context %lu\n", GetLastError()); DestroyWindow(h); return; }
    fprintf(s_pf, "opengl renderer: %s\n", (const char *)glGetString(GL_RENDERER));
    Run("opengl", h, [&](COLORREF c) { glClearColor(GetRValue(c) / 255.f, GetGValue(c) / 255.f, GetBValue(c) / 255.f, 1); glClear(GL_COLOR_BUFFER_BIT); return SwapBuffers(hdc) ? S_OK : E_FAIL; });
    wglMakeCurrent(nullptr, nullptr); wglDeleteContext(gl);
}

static void DDraw()
{
    HWND h = Window("ddraw");
    IDirectDraw7 *p = nullptr; IDirectDrawSurface7 *s = nullptr; IDirectDrawClipper *k = nullptr;
    HRESULT hr = DirectDrawCreateEx(nullptr, (void **)&p, IID_IDirectDraw7, nullptr);
    DDSURFACEDESC2 sd = {sizeof(sd)};
    sd.dwFlags = DDSD_CAPS; sd.ddsCaps.dwCaps = DDSCAPS_PRIMARYSURFACE;
    if (SUCCEEDED(hr)) hr = p->SetCooperativeLevel(h, DDSCL_NORMAL);
    if (SUCCEEDED(hr)) hr = p->CreateSurface(&sd, &s, nullptr);
    if (SUCCEEDED(hr)) hr = p->CreateClipper(0, &k, nullptr);
    if (FAILED(hr)) { fprintf(s_pf, "ddraw no surface %08lX\n", hr); DestroyWindow(h); return; }
    k->SetHWnd(0, h); s->SetClipper(k);
    Run("ddraw", h, [&](COLORREF c) {
        RECT rc; GetClientRect(h, &rc); MapWindowPoints(h, nullptr, (POINT *)&rc, 2);
        DDBLTFX fx = {sizeof(fx)}; fx.dwFillColor = GetRValue(c) << 16 | GetGValue(c) << 8 | GetBValue(c);
        return s->Blt(&rc, nullptr, nullptr, DDBLT_COLORFILL | DDBLT_WAIT, &fx); });
    s->Release(); k->Release(); p->Release();
}

int main(int argc, char **argv)
{
    if (argc != 2 || fopen_s(&s_pf, argv[1], "w") || !s_pf) return 2;
    SetProcessDPIAware();
    WNDCLASSA wc = {}; wc.lpfnWndProc = DefWindowProcA; wc.lpszClassName = "OpenDwmDxBlt"; wc.style = CS_OWNDC;
    RegisterClassA(&wc);
    D3D9();
    Dxgi("dxgi hw bgra", D3D_DRIVER_TYPE_HARDWARE, DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_SWAP_EFFECT_DISCARD);
    Dxgi("dxgi hw sequential", D3D_DRIVER_TYPE_HARDWARE, DXGI_FORMAT_R8G8B8A8_UNORM, DXGI_SWAP_EFFECT_SEQUENTIAL);
    Dxgi("dxgi hw 10-bit", D3D_DRIVER_TYPE_HARDWARE, DXGI_FORMAT_R10G10B10A2_UNORM, DXGI_SWAP_EFFECT_DISCARD);
    Dxgi("dxgi hw fp16", D3D_DRIVER_TYPE_HARDWARE, DXGI_FORMAT_R16G16B16A16_FLOAT, DXGI_SWAP_EFFECT_DISCARD);
    Dxgi("dxgi warp bgra", D3D_DRIVER_TYPE_WARP, DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_SWAP_EFFECT_DISCARD);
    Dxgi("dxgi warp 10-bit", D3D_DRIVER_TYPE_WARP, DXGI_FORMAT_R10G10B10A2_UNORM, DXGI_SWAP_EFFECT_DISCARD);
    OpenGL();
    DDraw();
    HMODULE m = GetModuleHandleA("dwmapi.dll"); char sz[MAX_PATH] = "(none)";
    if (m) GetModuleFileNameA(m, sz, MAX_PATH);
    fprintf(s_pf, "dwmapi %s\nDONE\n", sz);
    fclose(s_pf);
    return 0;
}
