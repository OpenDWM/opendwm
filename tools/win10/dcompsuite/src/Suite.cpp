// The suite's framework: the device, the page's object store, surfaces, visuals, animations (Suite.h).

#include "Suite.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

HRESULT Ctx::Init(HWND hwndMain, bool fStill)
{
    hwnd = hwndMain;
    still = fStill;
    ComPtr<ID3D11DeviceContext> context;
    D3D_FEATURE_LEVEL level;
    HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
                                   nullptr, 0, D3D11_SDK_VERSION, &d3d, &level, &context);
    if (FAILED(hr))
    {
        warp = true;
        hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0,
                               D3D11_SDK_VERSION, &d3d, &level, &context);
    }
    if (FAILED(hr))
        return hr;
    if (FAILED(hr = context.As(&d3dContext)) || FAILED(hr = d3d.As(&dxgi)))
        return hr;

    D2D1_FACTORY_OPTIONS options = {};
    if (FAILED(hr = D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory1), &options,
                                      (void **)d2dFactory.GetAddressOf())) ||
        FAILED(hr = d2dFactory->CreateDevice(dxgi.Get(), &d2dDevice)) ||
        FAILED(hr = d2dDevice->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &d2d)) ||
        FAILED(hr = DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                        (IUnknown **)dwrite.GetAddressOf())))
        return hr;
    dwrite->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STYLE_NORMAL,
                             DWRITE_FONT_STRETCH_NORMAL, 12.0f, L"en-us", &fmtTitle);
    dwrite->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
                             DWRITE_FONT_STRETCH_NORMAL, 10.5f, L"en-us", &fmtSmall);
    dwrite->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
                             DWRITE_FONT_STRETCH_NORMAL, 13.0f, L"en-us", &fmtHeader);
    dwrite->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_BOLD, DWRITE_FONT_STYLE_NORMAL,
                             DWRITE_FONT_STRETCH_NORMAL, 30.0f, L"en-us", &fmtBig);
    fmtTitle->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    fmtBig->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
    fmtBig->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);

    // The device: Windows 10's (DCompositionCreateDevice3: the filter effects), else Windows 8.1's.
    hr = DCompositionCreateDevice3(dxgi.Get(), __uuidof(IDCompositionDesktopDevice), (void **)desk.GetAddressOf());
    deviceKind = "DCompositionCreateDevice3";
    if (FAILED(hr))
    {
        hr = DCompositionCreateDevice2(dxgi.Get(), __uuidof(IDCompositionDesktopDevice), (void **)desk.GetAddressOf());
        deviceKind = "DCompositionCreateDevice2";
    }
    if (FAILED(hr))
        return hr;
    desk.As(&dev3);
    desk.As(&dev8);
    return desk->CreateTargetForHwnd(hwnd, TRUE, &target);
}

void Ctx::BeginPage()
{
    EndPage();
    desk->CreateVisual(&root);
    target->SetRoot(root.Get());
}

void Ctx::EndPage()
{
    if (root)
    {
        root->RemoveAllVisuals();
        target->SetRoot(nullptr);
        desk->Commit();
    }
    for (int i = cEnds - 1; i >= 0; --i)
        ends[i].fn(*this, ends[i].state, 0);
    cEnds = 0;
    if (root)
        desk->Commit();
    root.Reset();
    for (int i = cKeep - 1; i >= 0; --i)
        keep[i]->Release();
    cKeep = 0;
    cTicks = 0;
}

void Ctx::KeepUnknown(IUnknown *p)
{
    if (cKeep == cKeepMax)
    {
        int cNew = cKeepMax ? cKeepMax * 2 : 256;
        IUnknown **pNew = (IUnknown **)realloc(keep, cNew * sizeof(IUnknown *));
        if (!pNew)
            return;  // leaks p: out of memory
        keep = pNew;
        cKeepMax = cNew;
    }
    keep[cKeep++] = p;
}

void Ctx::OnTick(TickFn fn, void *state)
{
    if (cTicks < (int)(sizeof(ticks) / sizeof(ticks[0])))
        ticks[cTicks++] = {fn, state};
}

void Ctx::AtEnd(TickFn fn, void *state)
{
    if (cEnds < (int)(sizeof(ends) / sizeof(ends[0])))
        ends[cEnds++] = {fn, state};
}

void Ctx::Tick(unsigned tick)
{
    for (int i = 0; i < cTicks; ++i)
        ticks[i].fn(*this, ticks[i].state, tick);
}

void Ctx::Fail(HRESULT hr, const char *expr)
{
    if (!cell)
        return;
    cell->hr = hr;
    _snprintf_s(cell->error, _TRUNCATE, "%s in %s", HrName(hr), expr);
}

void Ctx::Note(const char *fmt, ...)
{
    if (!cell)
        return;
    char text[240];
    va_list a;
    va_start(a, fmt);
    _vsnprintf_s(text, _TRUNCATE, fmt, a);
    va_end(a);
    if (cell->note[0])
        strncat_s(cell->note, "; ", _TRUNCATE);
    strncat_s(cell->note, text, _TRUNCATE);
}

HRESULT Ctx::Surface(UINT w, UINT h, IDCompositionSurface **pp, DXGI_FORMAT format, DXGI_ALPHA_MODE alpha)
{
    HRESULT hr = desk->CreateSurface(w, h, format, alpha, pp);
    if (SUCCEEDED(hr))
        Keep(*pp);
    return hr;
}

HRESULT Ctx::Clear(IDCompositionSurface *s, RECT rc, Col raw)
{
    POINT offset;
    ComPtr<ID3D11Texture2D> texture;
    HRESULT hr = s->BeginDraw(&rc, __uuidof(ID3D11Texture2D), (void **)texture.GetAddressOf(), &offset);
    if (FAILED(hr))
        return hr;
    ComPtr<ID3D11RenderTargetView> rtv;
    hr = d3d->CreateRenderTargetView(texture.Get(), nullptr, &rtv);
    if (SUCCEEDED(hr))
    {
        D3D11_RECT r = {offset.x, offset.y, offset.x + (rc.right - rc.left), offset.y + (rc.bottom - rc.top)};
        d3dContext->ClearView(rtv.Get(), &raw.r, &r, 1);
    }
    HRESULT hrEnd = s->EndDraw();
    return FAILED(hr) ? hr : hrEnd;
}

HRESULT Ctx::Paint(IDCompositionSurface *s, RECT rc, PaintFn fn, const void *arg, D2D1_ALPHA_MODE alpha)
{
    POINT offset;
    ComPtr<IDXGISurface> surface;
    HRESULT hr = s->BeginDraw(&rc, __uuidof(IDXGISurface), (void **)surface.GetAddressOf(), &offset);
    if (FAILED(hr))
        return hr;
    D2D1_BITMAP_PROPERTIES1 props = D2D1::BitmapProperties1(
        D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, alpha));
    ComPtr<ID2D1Bitmap1> bitmap;
    hr = d2d->CreateBitmapFromDxgiSurface(surface.Get(), &props, &bitmap);
    if (SUCCEEDED(hr))
    {
        d2d->SetTarget(bitmap.Get());
        d2d->BeginDraw();
        // The surface's coordinates: rc's corner at the update's offset in the texture, which other surfaces may share.
        d2d->SetTransform(D2D1::Matrix3x2F::Translation((float)(offset.x - rc.left), (float)(offset.y - rc.top)));
        d2d->PushAxisAlignedClip(D2D1::RectF((float)rc.left, (float)rc.top, (float)rc.right, (float)rc.bottom),
                                 D2D1_ANTIALIAS_MODE_ALIASED);
        d2d->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
        fn(*this, d2d.Get(), (float)rc.right, (float)rc.bottom, arg);
        d2d->PopAxisAlignedClip();
        hr = d2d->EndDraw();
        d2d->SetTarget(nullptr);
    }
    HRESULT hrEnd = s->EndDraw();
    return FAILED(hr) ? hr : hrEnd;
}

static Col Premultiply(Col c)
{
    return {c.r * c.a, c.g * c.a, c.b * c.a, c.a};
}

HRESULT Ctx::Solid(UINT w, UINT h, Col straight, IDCompositionSurface **pp)
{
    HRESULT hr = Surface(w, h, pp);
    if (SUCCEEDED(hr))
        hr = Clear(*pp, {0, 0, (LONG)w, (LONG)h}, Premultiply(straight));
    return hr;
}

HRESULT Ctx::Card(UINT size, IDCompositionSurface **pp)
{
    HRESULT hr = Surface(size, size, pp);
    if (SUCCEEDED(hr))
        hr = Paint(*pp, {0, 0, (LONG)size, (LONG)size}, PaintCard);
    return hr;
}

HRESULT Ctx::VirtualSurface(UINT w, UINT h, IDCompositionVirtualSurface **pp)
{
    HRESULT hr = desk->CreateVirtualSurface(w, h, DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_ALPHA_MODE_PREMULTIPLIED, pp);
    if (SUCCEEDED(hr))
        Keep(*pp);
    return hr;
}

HRESULT Ctx::Visual(IDCompositionVisual *parent, float x, float y, IUnknown *content, V *pp)
{
    V v;
    HRESULT hr = Make(&IDCompositionDevice2::CreateVisual, &v);
    if (FAILED(hr))
        return hr;
    if (content && FAILED(hr = v->SetContent(content)))
        return hr;
    v->SetOffsetX(x);
    v->SetOffsetY(y);
    if (parent && FAILED(hr = parent->AddVisual(v, FALSE, nullptr)))
        return hr;
    if (pp)
        *pp = v;
    return S_OK;
}

HRESULT Ctx::Box(IDCompositionVisual *parent, float x, float y, UINT w, UINT h, Col straight, V *pp)
{
    IDCompositionSurface *s;
    HRESULT hr = Solid(w, h, straight, &s);
    return FAILED(hr) ? hr : Visual(parent, x, y, s, pp);
}

HRESULT Ctx::CardBox(IDCompositionVisual *parent, float x, float y, UINT size, V *pp)
{
    IDCompositionSurface *s;
    HRESULT hr = Card(size, &s);
    return FAILED(hr) ? hr : Visual(parent, x, y, s, pp);
}

HRESULT Ctx::Anim(float from, float to, double seconds, IDCompositionAnimation **pp)
{
    HRESULT hr = Make(&IDCompositionDevice2::CreateAnimation, pp);
    if (FAILED(hr))
        return hr;
    float slope = (float)((to - from) / seconds);
    (*pp)->AddCubic(0.0, from, slope, 0.0f, 0.0f);
    if (still)
        return (*pp)->End(seconds, to);
    (*pp)->AddCubic(seconds, to, -slope, 0.0f, 0.0f);
    return (*pp)->AddRepeat(2 * seconds, 2 * seconds);
}

HRESULT Ctx::Finish(IDCompositionAnimation *a, double seconds, float endValue)
{
    return still ? a->End(seconds, endValue) : a->AddRepeat(seconds, seconds);
}

HRESULT Ctx::Opacity(float opacity, IDCompositionEffectGroup **pp)
{
    HRESULT hr = Make(&IDCompositionDevice2::CreateEffectGroup, pp);
    return FAILED(hr) ? hr : (*pp)->SetOpacity(opacity);
}

HRESULT Ctx::RotateAbout(float degrees, float cx, float cy, IDCompositionRotateTransform **pp)
{
    HRESULT hr = Make(&IDCompositionDevice2::CreateRotateTransform, pp);
    if (FAILED(hr))
        return hr;
    (*pp)->SetAngle(degrees);
    (*pp)->SetCenterX(cx);
    return (*pp)->SetCenterY(cy);
}

HRESULT Ctx::Effect3D(V v, IDCompositionTransform3D *t, float opacity)
{
    IDCompositionEffectGroup *e;
    HRESULT hr = Opacity(opacity, &e);
    if (SUCCEEDED(hr))
        hr = e->SetTransform3D(t);
    return FAILED(hr) ? hr : v->SetEffect(e);
}

const char *HrName(HRESULT hr)
{
    static char other[16];
    switch (hr)
    {
    case S_OK: return "S_OK";
    case E_NOTIMPL: return "E_NOTIMPL";
    case E_NOINTERFACE: return "E_NOINTERFACE";
    case E_INVALIDARG: return "E_INVALIDARG";
    case E_FAIL: return "E_FAIL";
    case E_OUTOFMEMORY: return "E_OUTOFMEMORY";
    case E_ACCESSDENIED: return "E_ACCESSDENIED";
    case E_UNEXPECTED: return "E_UNEXPECTED";
    case DCOMPOSITION_ERROR_WINDOW_ALREADY_COMPOSED: return "DCOMPOSITION_ERROR_WINDOW_ALREADY_COMPOSED";
    case DCOMPOSITION_ERROR_SURFACE_BEING_RENDERED: return "DCOMPOSITION_ERROR_SURFACE_BEING_RENDERED";
    case DCOMPOSITION_ERROR_SURFACE_NOT_BEING_RENDERED: return "DCOMPOSITION_ERROR_SURFACE_NOT_BEING_RENDERED";
    case DXGI_ERROR_INVALID_CALL: return "DXGI_ERROR_INVALID_CALL";
    case DXGI_ERROR_UNSUPPORTED: return "DXGI_ERROR_UNSUPPORTED";
    case DXGI_ERROR_DEVICE_REMOVED: return "DXGI_ERROR_DEVICE_REMOVED";
    case HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND): return "ERROR_PROC_NOT_FOUND";
    case HRESULT_FROM_WIN32(ERROR_CALL_NOT_IMPLEMENTED): return "ERROR_CALL_NOT_IMPLEMENTED";
    }
    _snprintf_s(other, _TRUNCATE, "0x%08lX", (unsigned long)hr);
    return other;
}

D2D1_COLOR_F ToD2D(Col c)
{
    return D2D1::ColorF(c.r, c.g, c.b, c.a);
}

D2D1_MATRIX_3X2_F RotationAbout(float degrees, float cx, float cy)
{
    return D2D1::Matrix3x2F::Rotation(degrees, D2D1::Point2F(cx, cy));
}

static void Fill(ID2D1DeviceContext *dc, D2D1_RECT_F rc, Col col)
{
    ComPtr<ID2D1SolidColorBrush> brush;
    dc->CreateSolidColorBrush(ToD2D(col), &brush);
    dc->FillRectangle(rc, brush.Get());
}

// The test card: a black border of 2, then red, green / blue, yellow quadrants.
void PaintCard(Ctx &, ID2D1DeviceContext *dc, float w, float h, const void *)
{
    dc->Clear(D2D1::ColorF(0, 0, 0, 1));
    float t = 2.0f, mx = floorf(w / 2), my = floorf(h / 2);
    Fill(dc, D2D1::RectF(t, t, mx, my), Colors::Red);
    Fill(dc, D2D1::RectF(mx, t, w - t, my), Colors::Green);
    Fill(dc, D2D1::RectF(t, my, mx, h - t), Colors::Blue);
    Fill(dc, D2D1::RectF(mx, my, w - t, h - t), Colors::Yellow);
}

// Horizontal stripes of 10, orange and azure, the stripe index's shade varying.
void PaintStripes(Ctx &, ID2D1DeviceContext *dc, float w, float h, const void *)
{
    for (int i = 0; i * 10 < (int)h; ++i)
    {
        float k = (float)(i % 5) / 5.0f;
        Col col = (i & 1) ? Col{0, 0.5f + k / 2, 1, 1} : Col{1, 0.4f + k / 2, 0, 1};
        Fill(dc, D2D1::RectF(0, i * 10.0f, w, i * 10.0f + 10.0f), col);
    }
}

// One-pixel black and white checks.
void PaintChecker8(Ctx &, ID2D1DeviceContext *dc, float w, float h, const void *)
{
    dc->Clear(D2D1::ColorF(1, 1, 1, 1));
    for (int y = 0; y < (int)h; ++y)
        for (int x = (y & 1); x < (int)w; x += 2)
            Fill(dc, D2D1::RectF((float)x, (float)y, x + 1.0f, y + 1.0f), Colors::Black);
}

// A circle filling the surface (antialiased) in *col, on transparent.
void PaintCircle(Ctx &, ID2D1DeviceContext *dc, float w, float h, const void *col)
{
    dc->Clear(D2D1::ColorF(0, 0, 0, 0));
    ComPtr<ID2D1SolidColorBrush> brush;
    dc->CreateSolidColorBrush(ToD2D(*(const Col *)col), &brush);
    dc->FillEllipse(D2D1::Ellipse(D2D1::Point2F(w / 2, h / 2), w / 2 - 1, h / 2 - 1), brush.Get());
}

// White, a blue circle and black text (the UTF-16 string at text).
void PaintText(Ctx &c, ID2D1DeviceContext *dc, float w, float h, const void *text)
{
    dc->Clear(D2D1::ColorF(1, 1, 1, 1));
    ComPtr<ID2D1SolidColorBrush> blue, black;
    dc->CreateSolidColorBrush(D2D1::ColorF(0.1f, 0.3f, 0.9f, 1), &blue);
    dc->CreateSolidColorBrush(D2D1::ColorF(0, 0, 0, 1), &black);
    dc->FillEllipse(D2D1::Ellipse(D2D1::Point2F(w / 2, h / 2), w / 2 - 6, h / 2 - 6), blue.Get());
    const wchar_t *s = (const wchar_t *)text;
    dc->DrawText(s, (UINT32)wcslen(s), c.fmtBig.Get(), D2D1::RectF(0, 0, w, h), black.Get());
}

HRESULT SwapChain(Ctx &c, UINT w, UINT h, DXGI_ALPHA_MODE alpha, Col straight, IDXGISwapChain1 **pp)
{
    ComPtr<IDXGIAdapter> adapter;
    ComPtr<IDXGIFactory2> factory;
    HRESULT hr = c.dxgi->GetAdapter(&adapter);
    if (SUCCEEDED(hr))
        hr = adapter->GetParent(__uuidof(IDXGIFactory2), (void **)factory.GetAddressOf());
    if (FAILED(hr))
        return hr;
    DXGI_SWAP_CHAIN_DESC1 d = {};
    d.Width = w, d.Height = h, d.Format = DXGI_FORMAT_B8G8R8A8_UNORM, d.SampleDesc.Count = 1;
    d.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT, d.BufferCount = 2;
    d.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL, d.AlphaMode = alpha;
    if (FAILED(hr = factory->CreateSwapChainForComposition(c.d3d.Get(), &d, nullptr, pp)))
        return hr;
    c.Keep(*pp);
    return PresentColor(c, *pp, straight, alpha == DXGI_ALPHA_MODE_PREMULTIPLIED);
}

HRESULT PresentColor(Ctx &c, IDXGISwapChain1 *sc, Col straight, bool premultiply, const RECT *dirty)
{
    ComPtr<ID3D11Texture2D> buffer;
    ComPtr<ID3D11RenderTargetView> rtv;
    HRESULT hr = sc->GetBuffer(0, __uuidof(ID3D11Texture2D), (void **)buffer.GetAddressOf());
    if (SUCCEEDED(hr))
        hr = c.d3d->CreateRenderTargetView(buffer.Get(), nullptr, &rtv);
    if (FAILED(hr))
        return hr;
    Col raw = premultiply ? Premultiply(straight) : straight;
    c.d3dContext->ClearRenderTargetView(rtv.Get(), &raw.r);
    if (!dirty)
        return sc->Present(1, 0);
    DXGI_PRESENT_PARAMETERS params = {};
    params.DirtyRectsCount = 1;
    params.pDirtyRects = const_cast<RECT *>(dirty);
    return sc->Present1(1, 0, &params);
}
