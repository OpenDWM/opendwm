// wucsuite.exe <page> [out.bmp] [frames] [-only <cell>] (docs/dcomp-plan.md §11): the features of 19041's
// Windows.UI.Composition, one cell each, so that two DWMs' pictures of a page can be compared cell by cell.
//
// A topmost window at (40, 40) shows the page's cells, 8 a row, 150x110 each. After a second and a half it is copied from
// the screen into the BMP; with frames, that many copies follow each other every 100 ms, one below the other. Each cell's
// name and error, if any, goes to stdout and to <out.bmp>.txt, and what a cell was told to <out.bmp>.log. Standalone tool (static CRT, C++/WinRT).
//
// Build (from the repo root, in a VS x64 prompt with the 10.0.19041.0 SDK):
//   cl /nologo /O2 /MT /EHsc /std:c++17 tools\win10\wucsuite\wucsuite.cpp /Fe:build\wucsuite\wucsuite.exe
//      /Fo:build\wucsuite\ /link /MANIFEST:EMBED /MANIFESTINPUT:tools\win10\ringprobe\ringprobe.manifest
//      windowsapp.lib user32.lib gdi32.lib d3d11.lib d2d1.lib

#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <d3d11.h>
#include <d2d1_1.h>
#include <d2d1effects_2.h>
#undef GetCurrentTime
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Foundation.Numerics.h>
#include <winrt/Windows.Graphics.h>
#include <winrt/Windows.Graphics.DirectX.h>
#include <winrt/Windows.Graphics.Effects.h>
#include <winrt/Windows.System.h>
#include <winrt/Windows.UI.h>
#include <winrt/Windows.UI.Composition.h>
#include <winrt/Windows.UI.Composition.Desktop.h>
#include <winrt/Windows.UI.Composition.Effects.h>
#include <winrt/Windows.UI.Composition.Interactions.h>
#include <windows.ui.composition.interop.h>
#include <windows.graphics.effects.interop.h>
#include <windows.graphics.interop.h>
#include <DispatcherQueue.h>
#include <functional>
#include <string>
#include <vector>

using namespace winrt;
using namespace winrt::Windows::Foundation;
using namespace winrt::Windows::Foundation::Numerics;
using namespace winrt::Windows::UI;
using namespace winrt::Windows::UI::Composition;
namespace E = winrt::Windows::Graphics::Effects;
namespace WF = winrt::Windows::Foundation;
namespace AE = ABI::Windows::Graphics::Effects;
namespace AF = ABI::Windows::Foundation;

static const int c_cx = 150, c_cy = 110, c_perRow = 8, c_rows = 7;
static const float c_w = 140.0f, c_h = 100.0f;

static Compositor g_c{nullptr};
static CompositionGraphicsDevice g_dev{nullptr};
static com_ptr<ID2D1Factory1> g_d2d;
static ContainerVisual g_root{nullptr};
static std::string g_report;
static std::string g_only;
static int g_i;
static std::vector<WF::IInspectable> g_keep;
static std::string g_log;                               // what the cells were told, to <out.bmp>.log
struct Step { DWORD ms; std::function<void()> f; };     // run at a time after the first frame
static std::vector<Step> g_steps;
static std::vector<std::function<void()>> g_ends;       // before the log is written

static Color C(BYTE r, BYTE g, BYTE b, BYTE a = 255) { return Color{a, r, g, b}; }

// ---------------------------------------------------------------------------------------------------------------------
// A Direct2D effect described for Windows.UI.Composition.

struct Effect : implements<Effect, E::IGraphicsEffect, E::IGraphicsEffectSource, AE::IGraphicsEffectD2D1Interop>
{
    GUID m_id;
    hstring m_name;
    std::vector<WF::IInspectable> m_props;
    std::vector<std::wstring> m_names;
    std::vector<E::IGraphicsEffectSource> m_sources;

    Effect(GUID const &id, std::vector<WF::IInspectable> props, std::vector<E::IGraphicsEffectSource> sources,
           std::vector<std::wstring> names = {}, hstring name = L"")
        : m_id(id), m_name(name), m_props(props), m_names(names), m_sources(sources) {}

    hstring Name() { return m_name; }
    void Name(hstring const &n) { m_name = n; }
    IFACEMETHODIMP GetEffectId(GUID *p) override { *p = m_id; return S_OK; }
    IFACEMETHODIMP GetNamedPropertyMapping(LPCWSTR name, UINT *pIndex,
                                           AE::GRAPHICS_EFFECT_PROPERTY_MAPPING *pMapping) override
    {
        for (UINT i = 0; i < m_names.size(); ++i)
            if (m_names[i] == name)
            {
                *pIndex = i;
                *pMapping = AE::GRAPHICS_EFFECT_PROPERTY_MAPPING_DIRECT;
                return S_OK;
            }
        return E_INVALIDARG;
    }
    IFACEMETHODIMP GetPropertyCount(UINT *p) override { *p = (UINT)m_props.size(); return S_OK; }
    IFACEMETHODIMP GetProperty(UINT i, AF::IPropertyValue **pp) override
    {
        if (i >= m_props.size())
            return E_BOUNDS;
        return m_props[i].as<::IUnknown>()->QueryInterface(__uuidof(AF::IPropertyValue), (void **)pp);
    }
    IFACEMETHODIMP GetSource(UINT i, AE::IGraphicsEffectSource **pp) override
    {
        if (i >= m_sources.size())
            return E_BOUNDS;
        return m_sources[i].as<::IUnknown>()->QueryInterface(__uuidof(AE::IGraphicsEffectSource), (void **)pp);
    }
    IFACEMETHODIMP GetSourceCount(UINT *p) override { *p = (UINT)m_sources.size(); return S_OK; }
};

static WF::IInspectable F(float f) { return PropertyValue::CreateSingle(f); }
static WF::IInspectable U(UINT u) { return PropertyValue::CreateUInt32(u); }
static WF::IInspectable B(bool b) { return PropertyValue::CreateBoolean(b); }
static WF::IInspectable A(std::vector<float> v) { return PropertyValue::CreateSingleArray(v); }
static E::IGraphicsEffectSource Src(PCWSTR n) { return CompositionEffectSourceParameter(n); }

// ---------------------------------------------------------------------------------------------------------------------
// A Direct2D geometry described for Windows.UI.Composition.

struct Geometry : implements<Geometry, winrt::Windows::Graphics::IGeometrySource2D, ABI::Windows::Graphics::IGeometrySource2DInterop>
{
    com_ptr<ID2D1Geometry> m_p;
    Geometry(com_ptr<ID2D1Geometry> p) : m_p(p) {}
    IFACEMETHODIMP GetGeometry(ID2D1Geometry **pp) override { m_p.copy_to(pp); return S_OK; }
    IFACEMETHODIMP TryGetGeometryUsingFactory(ID2D1Factory *, ID2D1Geometry **pp) override
    {
        *pp = nullptr;
        return E_NOTIMPL;
    }
};

static CompositionPath Path(std::function<void(ID2D1GeometrySink *)> f, D2D1_FILL_MODE mode = D2D1_FILL_MODE_ALTERNATE)
{
    com_ptr<ID2D1PathGeometry> p;
    check_hresult(g_d2d->CreatePathGeometry(p.put()));
    com_ptr<ID2D1GeometrySink> s;
    check_hresult(p->Open(s.put()));
    s->SetFillMode(mode);
    f(s.get());
    check_hresult(s->Close());
    return CompositionPath(make<Geometry>(p.as<ID2D1Geometry>()));
}

static CompositionPath Star(float r)
{
    return Path([r](ID2D1GeometrySink *s) {
        for (int i = 0; i < 5; ++i)
        {
            float a = -1.5708f + i * 2.51327f;
            D2D1_POINT_2F pt = {r + r * cosf(a), r + r * sinf(a)};
            i ? s->AddLine(pt) : s->BeginFigure(pt, D2D1_FIGURE_BEGIN_FILLED);
        }
        s->EndFigure(D2D1_FIGURE_END_CLOSED);
    });
}

static CompositionPath Curve(bool fClosed)
{
    return Path([fClosed](ID2D1GeometrySink *s) {
        s->BeginFigure({0, 60}, fClosed ? D2D1_FIGURE_BEGIN_FILLED : D2D1_FIGURE_BEGIN_HOLLOW);
        s->AddBezier({{20, -20}, {60, 100}, {80, 20}});
        s->AddArc({{100, 60}, {25, 25}, 0, D2D1_SWEEP_DIRECTION_CLOCKWISE, D2D1_ARC_SIZE_SMALL});
        s->EndFigure(fClosed ? D2D1_FIGURE_END_CLOSED : D2D1_FIGURE_END_OPEN);
    });
}

// ---------------------------------------------------------------------------------------------------------------------
// Surfaces: a picture (four quadrants, a disc, a frame) and a mask (a soft disc's alpha).

static ICompositionSurface Surface(int cx, int cy, std::function<void(ID2D1DeviceContext *)> draw)
{
    auto surface = g_dev.CreateDrawingSurface({(float)cx, (float)cy},
                                              winrt::Windows::Graphics::DirectX::DirectXPixelFormat::B8G8R8A8UIntNormalized,
                                              winrt::Windows::Graphics::DirectX::DirectXAlphaMode::Premultiplied);
    auto interop = surface.as<ABI::Windows::UI::Composition::ICompositionDrawingSurfaceInterop>();
    com_ptr<ID2D1DeviceContext> dc;
    POINT off;
    check_hresult(interop->BeginDraw(nullptr, __uuidof(ID2D1DeviceContext), dc.put_void(), &off));
    dc->SetDpi(96, 96);
    dc->SetTransform(D2D1::Matrix3x2F::Translation((float)off.x, (float)off.y));
    dc->Clear(D2D1::ColorF(0, 0, 0, 0));
    draw(dc.get());
    check_hresult(interop->EndDraw());
    return surface;
}

static ICompositionSurface Picture()
{
    static ICompositionSurface s = Surface(80, 60, [](ID2D1DeviceContext *dc) {
        com_ptr<ID2D1SolidColorBrush> b;
        dc->CreateSolidColorBrush(D2D1::ColorF(0xE04030), b.put());
        dc->FillRectangle({0, 0, 40, 30}, b.get());
        b->SetColor(D2D1::ColorF(0x30B050));
        dc->FillRectangle({40, 0, 80, 30}, b.get());
        b->SetColor(D2D1::ColorF(0x3060D0));
        dc->FillRectangle({0, 30, 40, 60}, b.get());
        b->SetColor(D2D1::ColorF(0xE0C020));
        dc->FillRectangle({40, 30, 80, 60}, b.get());
        b->SetColor(D2D1::ColorF(0xFFFFFF));
        dc->FillEllipse({{40, 30}, 14, 14}, b.get());
        b->SetColor(D2D1::ColorF(0x000000));
        dc->DrawRectangle({1, 1, 79, 59}, b.get(), 2);
    });
    return s;
}

static ICompositionSurface Disc()
{
    static ICompositionSurface s = Surface(60, 60, [](ID2D1DeviceContext *dc) {
        com_ptr<ID2D1SolidColorBrush> b;
        dc->CreateSolidColorBrush(D2D1::ColorF(0xFFFFFF), b.put());
        dc->FillEllipse({{30, 30}, 28, 28}, b.get());
        b->SetColor(D2D1::ColorF(0, 0, 0, 0));
    });
    return s;
}

// ---------------------------------------------------------------------------------------------------------------------
// Helpers for the cells.

static SpriteVisual Sprite(CompositionBrush const &b, float x = 10, float y = 10, float w = 120, float h = 80)
{
    auto v = g_c.CreateSpriteVisual();
    v.Offset({x, y, 0});
    v.Size({w, h});
    v.Brush(b);
    return v;
}
static CompositionBrush Pic() { return g_c.CreateSurfaceBrush(Picture()); }
static CompositionBrush Solid(Color c) { return g_c.CreateColorBrush(c); }

static ShapeVisual Shape(std::function<void(CompositionSpriteShape const &)> f, CompositionGeometry const &g)
{
    auto v = g_c.CreateShapeVisual();
    v.Offset({10, 10, 0});
    v.Size({120, 80});
    auto s = g_c.CreateSpriteShape(g);
    f(s);
    v.Shapes().Append(s);
    return v;
}

static CompositionEffectBrush Eff(E::IGraphicsEffect const &e, CompositionBrush const &a, CompositionBrush const &b = nullptr,
                                  std::vector<hstring> anim = {})
{
    auto f = anim.empty() ? g_c.CreateEffectFactory(e) : g_c.CreateEffectFactory(e, anim);
    auto br = f.CreateBrush();
    if (a)
        br.SetSourceParameter(L"a", a);
    if (b)
        br.SetSourceParameter(L"b", b);
    return br;
}

template <class T> static T Stops(T const &b, std::vector<std::pair<float, Color>> s)
{
    for (auto &x : s)
        b.ColorStops().Append(g_c.CreateColorGradientStop(x.first, x.second));
    return b;
}

static void Cell(const char *name, std::function<void(ContainerVisual const &)> f)
{
    int i = g_i++;
    if (!g_only.empty() && g_only != name)
        return;
    auto v = g_c.CreateContainerVisual();
    v.Offset({(float)(i % c_perRow * c_cx + 5), (float)(i / c_perRow * c_cy + 5), 0});
    v.Size({c_w, c_h});
    v.Clip(g_c.CreateInsetClip());
    auto back = g_c.CreateSpriteVisual();
    back.Size({c_w, c_h});
    back.Brush(Solid(C(70, 80, 100)));
    v.Children().InsertAtBottom(back);
    auto stripe = g_c.CreateSpriteVisual();
    stripe.Offset({0, 40, 0});
    stripe.Size({c_w, 20});
    stripe.Brush(Solid(C(200, 200, 210)));
    v.Children().InsertAtTop(stripe);
    char sz[256];
    try
    {
        f(v);
        sprintf_s(sz, "%02d %s\n", i, name);
    }
    catch (hresult_error const &e)
    {
        sprintf_s(sz, "%02d %s FAILED %08X %ls\n", i, name, (unsigned)e.code(), e.message().c_str());
    }
    g_report += sz;
    g_root.Children().InsertAtTop(v);
}

#include "pages.h"

// ---------------------------------------------------------------------------------------------------------------------

static bool SaveBmp(const char *pszFile, HDC hdc, HBITMAP hbm, int cx, int cy)
{
    BITMAPINFOHEADER bi = {sizeof(bi), cx, cy, 1, 24, BI_RGB};
    int cb = ((cx * 3 + 3) & ~3) * cy;
    std::vector<BYTE> bits(cb);
    if (!GetDIBits(hdc, hbm, 0, cy, bits.data(), (BITMAPINFO *)&bi, DIB_RGB_COLORS))
        return false;
    BITMAPFILEHEADER bf = {0x4D42, (DWORD)(sizeof(bf) + sizeof(bi) + cb), 0, 0, sizeof(bf) + sizeof(bi)};
    FILE *f;
    if (fopen_s(&f, pszFile, "wb"))
        return false;
    fwrite(&bf, sizeof(bf), 1, f);
    fwrite(&bi, sizeof(bi), 1, f);
    fwrite(bits.data(), cb, 1, f);
    fclose(f);
    return true;
}

static void Pump(DWORD ms)
{
    ULONGLONG end = GetTickCount64() + ms;
    for (;;)
    {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
        {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        ULONGLONG now = GetTickCount64();
        if (now >= end)
            return;
        MsgWaitForMultipleObjects(0, nullptr, FALSE, (DWORD)(end - now), QS_ALLINPUT);
    }
}

int main(int argc, char **argv)
{
    std::vector<const char *> args;
    for (int i = 1; i < argc; ++i)
    {
        if (!strcmp(argv[i], "-only") && i + 1 < argc)
            g_only = argv[++i];
        else
            args.push_back(argv[i]);
    }
    int page = args.size() > 0 ? atoi(args[0]) : 1;
    const char *pszOut = args.size() > 1 ? args[1] : "wucsuite.bmp";
    int frames = args.size() > 2 ? atoi(args[2]) : 1;
    if (frames < 1)
        frames = 1;
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    init_apartment(apartment_type::single_threaded);
    winrt::Windows::System::DispatcherQueueController queue{nullptr};
    DispatcherQueueOptions o = {sizeof(o), DQTYPE_THREAD_CURRENT, DQTAT_COM_STA};
    check_hresult(CreateDispatcherQueueController(
        o, reinterpret_cast<ABI::Windows::System::IDispatcherQueueController **>(put_abi(queue))));

    const int cx = c_cx * c_perRow, cy = c_cy * c_rows;
    WNDCLASSW wc = {};
    wc.lpfnWndProc = DefWindowProcW;
    wc.lpszClassName = L"wucsuite";
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    RegisterClassW(&wc);
    HWND hwnd = CreateWindowExW(WS_EX_TOPMOST | WS_EX_NOREDIRECTIONBITMAP | WS_EX_NOACTIVATE, L"wucsuite", L"wucsuite", WS_POPUP,
                                40, 40, cx, cy, nullptr, nullptr, nullptr, nullptr);
    try
    {
        D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory1), nullptr, g_d2d.put_void());
        g_c = Compositor();
        com_ptr<ID3D11Device> d3d;
        check_hresult(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0,
                                        D3D11_SDK_VERSION, d3d.put(), nullptr, nullptr));
        com_ptr<ID2D1Device> d2dDevice;
        check_hresult(g_d2d->CreateDevice(d3d.as<IDXGIDevice>().get(), d2dDevice.put()));
        check_hresult(g_c.as<ABI::Windows::UI::Composition::ICompositorInterop>()->CreateGraphicsDevice(
            d2dDevice.get(), reinterpret_cast<ABI::Windows::UI::Composition::ICompositionGraphicsDevice **>(put_abi(g_dev))));
        Desktop::DesktopWindowTarget target{nullptr};
        check_hresult(g_c.as<ABI::Windows::UI::Composition::Desktop::ICompositorDesktopInterop>()->CreateDesktopWindowTarget(
            hwnd, true, reinterpret_cast<ABI::Windows::UI::Composition::Desktop::IDesktopWindowTarget **>(put_abi(target))));
        g_root = g_c.CreateContainerVisual();
        auto bk = g_c.CreateSpriteVisual();
        bk.Size({(float)cx, (float)cy});
        bk.Brush(Solid(C(0, 0, 0)));
        g_root.Children().InsertAtBottom(bk);
        target.Root(g_root);
        Page(page);
        ShowWindow(hwnd, SW_SHOWNOACTIVATE);
        Pump(1500);

        HDC hdcScreen = GetDC(nullptr);
        HDC hdc = CreateCompatibleDC(hdcScreen);
        HBITMAP hbm = CreateCompatibleBitmap(hdcScreen, cx, cy * frames);
        SelectObject(hdc, hbm);
        ULONGLONG t0 = GetTickCount64();
        for (int i = 0; i < frames; ++i)
        {
            BitBlt(hdc, 0, i * cy, cx, cy, hdcScreen, 40, 40, SRCCOPY);
            for (Step &step : g_steps)
            {
                if (step.f && step.ms < (DWORD)(i + 1) * 100)
                {
                    step.f();
                    step.f = nullptr;
                }
            }
            LONGLONG wait = (LONGLONG)(t0 + (i + 1) * 100 - GetTickCount64());
            if (i + 1 < frames)
                Pump(wait > 0 ? (DWORD)wait : 0);
        }
        SaveBmp(pszOut, hdc, hbm, cx, cy * frames);
        fputs(g_report.c_str(), stdout);
        FILE *f;
        if (!fopen_s(&f, (std::string(pszOut) + ".txt").c_str(), "w"))
        {
            fputs(g_report.c_str(), f);
            fclose(f);
        }
        for (auto &end : g_ends)
            end();
        if (!g_log.empty() && !fopen_s(&f, (std::string(pszOut) + ".log").c_str(), "w"))
        {
            fputs(g_log.c_str(), f);
            fclose(f);
        }
        target.Root(nullptr);
        Pump(100);
    }
    catch (hresult_error const &e)
    {
        printf("failed %08X %ls\n", (unsigned)e.code(), e.message().c_str());
        return 1;
    }
    DestroyWindow(hwnd);
    ExitProcess(0);
}
