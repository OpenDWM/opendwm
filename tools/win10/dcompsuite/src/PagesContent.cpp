// Pages 1 and 2: what a visual can show. Surfaces (formats, alpha modes, partial updates, atlases, scrolling, virtual
// surfaces) and the other sources (swap chains, surface handles, surface factories, windows, thumbnails).

#include "Suite.h"

#include <dwmapi.h>

namespace
{
RECT R(LONG l, LONG t, LONG r, LONG b)
{
    return {l, t, r, b};
}

const Test c_surfaces[] = {
    {"surface.card", "Surface: BGRA, premultiplied",
     "The test card: black border; red, green / blue, yellow quadrants.", 0,
     [](Ctx &c, V v) { return c.CardBox(v, 30.f, 30.f, 100); }},
    {"surface.alpha", "Premultiplied alpha 0.5", "Red at half alpha over the checks: pink and rose checks.", 0,
     [](Ctx &c, V v) { return c.Box(v, 30.f, 30.f, 100, 100, {1, 0, 0, 0.5f}); }},
    {"surface.ignorealpha", "Alpha mode IGNORE", "Opaque orange: the surface's alpha of 0 is ignored.", 0,
     [](Ctx &c, V v) {
         IDCompositionSurface *s;
         HR(c.Surface(100, 100, &s, DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_ALPHA_MODE_IGNORE));
         HR(c.Clear(s, R(0, 0, 100, 100), {1, 0.5f, 0, 0}));
         return c.Visual(v, 30.f, 30.f, s);
     }},
    {"surface.rgba", "R8G8B8A8_UNORM surface", "Opaque blue, left; translucent green (0.5) right.", 0,
     [](Ctx &c, V v) {
         IDCompositionSurface *s;
         HR(c.Surface(100, 100, &s, DXGI_FORMAT_R8G8B8A8_UNORM));
         HR(c.Clear(s, R(0, 0, 100, 100), {0, 0, 1, 1}));  // a surface's first update covers all of it
         HR(c.Clear(s, R(50, 0, 100, 100), {0, 0.5f, 0, 0.5f}));
         return c.Visual(v, 30.f, 30.f, s);
     }},
    {"surface.fp16", "R16G16B16A16_FLOAT surface",
     "Left green 1.0; right grey 0.5 (scRGB: sRGB 188 if converted as linear, 128 if not).", 0,
     [](Ctx &c, V v) {
         IDCompositionSurface *s;
         HR(c.Surface(100, 100, &s, DXGI_FORMAT_R16G16B16A16_FLOAT));
         HR(c.Clear(s, R(0, 0, 100, 100), {0, 1, 0, 1}));
         HR(c.Clear(s, R(50, 0, 100, 100), {0.5f, 0.5f, 0.5f, 1}));
         return c.Visual(v, 30.f, 30.f, s);
     }},
    {"surface.partial", "Partial update (BeginDraw rect)",
     "Blue; a yellow 50x50 centre from a second BeginDraw after the first commit.", 0,
     [](Ctx &c, V v) {
         IDCompositionSurface *s;
         HR(c.Solid(100, 100, Colors::Blue, &s));
         HR(c.Visual(v, 30.f, 30.f, s));
         HR(c.desk->Commit());
         return c.Clear(s, R(25, 25, 75, 75), {1, 1, 0, 1});
     }},
    {"surface.partials", "Four partial updates, one commit", "Four 50x50 quadrants: red, green / blue, yellow (after "
     "a first update of the whole surface, transparent).", 0,
     [](Ctx &c, V v) {
         IDCompositionSurface *s;
         HR(c.Surface(100, 100, &s));
         HR(c.Clear(s, R(0, 0, 100, 100), {0, 0, 0, 0}));
         HR(c.Clear(s, R(0, 0, 50, 50), {1, 0, 0, 1}));
         HR(c.Clear(s, R(50, 0, 100, 50), {0, 1, 0, 1}));
         HR(c.Clear(s, R(0, 50, 50, 100), {0, 0, 1, 1}));
         HR(c.Clear(s, R(50, 50, 100, 100), {1, 1, 0, 1}));
         return c.Visual(v, 30.f, 30.f, s);
     }},
    {"surface.redraw", "Redrawn after a commit", "Cyan: drawn red and committed, then redrawn whole in cyan.", 0,
     [](Ctx &c, V v) {
         IDCompositionSurface *s;
         HR(c.Solid(100, 100, Colors::Red, &s));
         HR(c.Visual(v, 30.f, 30.f, s));
         HR(c.desk->Commit());
         return c.Clear(s, R(0, 0, 100, 100), {0, 1, 1, 1});
     }},
    {"surface.atlas", "16 small surfaces (atlas)",
     "4x4 squares of 25, edge to edge, 16 colours: no colour bleeds across their edges.", 0,
     [](Ctx &c, V v) {
         for (int i = 0; i < 16; ++i)
         {
             Col col = {(i & 1) ? 1.f : 0.2f, (i & 2) ? 1.f : 0.2f, (i & 4) ? 1.f : 0.2f, 1};
             if (i & 8)
                 col = {col.r * 0.5f, col.g * 0.5f, col.b, 1};
             HR(c.Box(v, 30.f + 25 * (i % 4), 30.f + 25 * (i / 4), 25, 25, col));
         }
         return S_OK;
     }},
    {"surface.atlasscaled", "Small surfaces scaled 3.5x (linear)",
     "4x4 squares of 28: each solid to its edge, no neighbour's colour sampled (clamped atlas reads).", 0,
     [](Ctx &c, V v) {
         V parent;
         HR(c.Visual(v, 24.f, 24.f, nullptr, &parent));
         IDCompositionScaleTransform *scale;
         HR(c.Make(&IDCompositionDevice2::CreateScaleTransform, &scale));
         scale->SetScaleX(3.5f);
         scale->SetScaleY(3.5f);
         HR(parent->SetTransform(scale));
         HR(parent->SetBitmapInterpolationMode(DCOMPOSITION_BITMAP_INTERPOLATION_MODE_LINEAR));
         for (int i = 0; i < 16; ++i)
         {
             Col col = (i + i / 4) & 1 ? Col{1, 0.2f, 0.2f, 1} : Col{0.2f, 0.2f, 1, 1};
             HR(c.Box(parent, 8.f * (i % 4), 8.f * (i / 4), 8, 8, col));
         }
         return S_OK;
     }},
    {"surface.shared", "One surface, three visuals", "The same 50x50 card three times on a diagonal.", 0,
     [](Ctx &c, V v) {
         IDCompositionSurface *s;
         HR(c.Card(50, &s));
         for (int i = 0; i < 3; ++i)
             HR(c.Visual(v, 15.f + 40 * i, 15.f + 40 * i, s));
         return S_OK;
     }},
    {"surface.d2d", "Direct2D drawing", "White, an antialiased blue circle, black text \"D2D\".", 0,
     [](Ctx &c, V v) {
         IDCompositionSurface *s;
         HR(c.Surface(120, 120, &s));
         HR(c.Paint(s, R(0, 0, 120, 120), PaintText, L"D2D"));
         return c.Visual(v, 20.f, 20.f, s);
     }},
    {"surface.circle", "Antialiased edges in the surface", "A green circle, its edge pixels partly transparent.", 0,
     [](Ctx &c, V v) {
         IDCompositionSurface *s;
         static const Col green = {0, 0.7f, 0, 1};
         HR(c.Surface(120, 120, &s));
         HR(c.Paint(s, R(0, 0, 120, 120), PaintCircle, &green));
         return c.Visual(v, 20.f, 20.f, s);
     }},
    {"surface.scroll", "IDCompositionSurface::Scroll",
     "Stripes moved up by 30; the 30 rows uncovered at the bottom redrawn magenta.", 0,
     [](Ctx &c, V v) {
         IDCompositionSurface *s;
         HR(c.Surface(100, 100, &s));
         HR(c.Paint(s, R(0, 0, 100, 100), PaintStripes));
         HR(c.Visual(v, 30.f, 30.f, s));
         HR(c.desk->Commit());
         RECT scroll = R(0, 0, 100, 100);
         HR(s->Scroll(&scroll, &scroll, 0, -30));
         return c.Clear(s, R(0, 70, 100, 100), {1, 0, 1, 1});
     }},
    {"surface.suspend", "SuspendDraw / ResumeDraw",
     "Green left, red right: a draw suspended while another surface is drawn, then resumed.", 0,
     [](Ctx &c, V v) {
         IDCompositionSurface *a, *b;
         HR(c.Surface(50, 100, &a));
         HR(c.Surface(50, 100, &b));
         POINT offset;
         ComPtr<ID3D11Texture2D> texture;
         RECT rc = R(0, 0, 50, 100);
         HR(a->BeginDraw(&rc, __uuidof(ID3D11Texture2D), (void **)texture.GetAddressOf(), &offset));
         HR(a->SuspendDraw());
         HR(c.Clear(b, rc, {1, 0, 0, 1}));
         HR(a->ResumeDraw());
         ComPtr<ID3D11RenderTargetView> rtv;
         HR(c.d3d->CreateRenderTargetView(texture.Get(), nullptr, &rtv));
         const float green[4] = {0, 1, 0, 1};
         D3D11_RECT r = {offset.x, offset.y, offset.x + 50, offset.y + 100};
         c.d3dContext->ClearView(rtv.Get(), green, &r, 1);
         HR(a->EndDraw());
         HR(c.Visual(v, 30.f, 30.f, a));
         return c.Visual(v, 80.f, 30.f, b);
     }},
    {"surface.large", "A 2000x1500 surface, shown in part",
     "A blue-to-red gradient; the visual shows its middle 160x160 (moved back by 920, 670).", 0,
     [](Ctx &c, V v) {
         IDCompositionSurface *s;
         HR(c.Surface(2000, 1500, &s));
         HR(c.Paint(s, R(0, 0, 2000, 1500), [](Ctx &, ID2D1DeviceContext *dc, float w, float h, const void *) {
             ComPtr<ID2D1GradientStopCollection> stops;
             D2D1_GRADIENT_STOP s[2] = {{0, D2D1::ColorF(0, 0, 1, 1)}, {1, D2D1::ColorF(1, 0, 0, 1)}};
             dc->CreateGradientStopCollection(s, 2, &stops);
             ComPtr<ID2D1LinearGradientBrush> brush;
             dc->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(D2D1::Point2F(920, 0),
                                                                                D2D1::Point2F(1080, 0)),
                                           stops.Get(), &brush);
             dc->FillRectangle(D2D1::RectF(0, 0, w, h), brush.Get());
         }));
         V big;
         HR(c.Visual(v, -920.f, -670.f, s, &big));
         return v->SetClip(D2D1::RectF(0, 0, 160, 160));
     }},
    {"vsurface.basic", "Virtual surface 4096x4096", "The card, drawn into a 100x100 part of it.", 0,
     [](Ctx &c, V v) {
         IDCompositionVirtualSurface *s;
         HR(c.VirtualSurface(4096, 4096, &s));
         HR(c.Paint(s, R(0, 0, 100, 100), PaintCard));
         return c.Visual(v, 30.f, 30.f, s);
     }},
    {"vsurface.far", "Virtual surface, a far part",
     "A cyan square drawn at (12000, 12000) of a 16384x16384 surface, the visual moved back to show it.", 0,
     [](Ctx &c, V v) {
         IDCompositionVirtualSurface *s;
         HR(c.VirtualSurface(16384, 16384, &s));
         HR(c.Clear(s, R(12000, 12000, 12100, 12100), {0, 1, 1, 1}));
         return c.Visual(v, 30.f - 12000, 30.f - 12000, s);
     }},
    {"vsurface.resize", "VirtualSurface::Resize", "Red 60x60: drawn 120x120 (red, a blue frame), then resized to 60.",
     0,
     [](Ctx &c, V v) {
         IDCompositionVirtualSurface *s;
         HR(c.VirtualSurface(120, 120, &s));
         HR(c.Clear(s, R(0, 0, 120, 120), {0, 0, 1, 1}));
         HR(c.Clear(s, R(0, 0, 60, 60), {1, 0, 0, 1}));
         HR(c.Visual(v, 30.f, 30.f, s));
         return s->Resize(60, 60);
     }},
    {"vsurface.trim", "VirtualSurface::Trim",
     "Blue 60x60 top left and 40x40 bottom right; the rest of the 120x120 trimmed away.", 0,
     [](Ctx &c, V v) {
         IDCompositionVirtualSurface *s;
         HR(c.VirtualSurface(120, 120, &s));
         HR(c.Clear(s, R(0, 0, 120, 120), {0, 0, 1, 1}));
         HR(c.Visual(v, 20.f, 20.f, s));
         RECT keep[2] = {R(0, 0, 60, 60), R(80, 80, 120, 120)};
         return s->Trim(keep, 2);
     }},
    {"vsurface.grow", "Virtual surface grown, then drawn",
     "Resized from 50x50 to 120x120 and drawn whole: the card at 120.", 0,
     [](Ctx &c, V v) {
         IDCompositionVirtualSurface *s;
         HR(c.VirtualSurface(50, 50, &s));
         HR(c.Clear(s, R(0, 0, 50, 50), {1, 0, 1, 1}));
         HR(s->Resize(120, 120));
         HR(c.Paint(s, R(0, 0, 120, 120), PaintCard));
         return c.Visual(v, 20.f, 20.f, s);
     }},
    {"vsurface.sparse", "Virtual surface, four tiles drawn",
     "Four 30x30 squares at the corners of a 120x120 surface; between them nothing (never drawn).", 0,
     [](Ctx &c, V v) {
         IDCompositionVirtualSurface *s;
         HR(c.VirtualSurface(120, 120, &s));
         HR(c.Clear(s, R(0, 0, 30, 30), {1, 0, 0, 1}));
         HR(c.Clear(s, R(90, 0, 120, 30), {0, 1, 0, 1}));
         HR(c.Clear(s, R(0, 90, 30, 120), {0, 0, 1, 1}));
         HR(c.Clear(s, R(90, 90, 120, 120), {1, 1, 0, 1}));
         return c.Visual(v, 20.f, 20.f, s);
     }},
    {"surface.nocontent", "SetContent(nullptr)", "Nothing: the card was the content, then removed.", 0,
     [](Ctx &c, V v) {
         V card;
         HR(c.CardBox(v, 30.f, 30.f, 100, &card));
         return card->SetContent(nullptr);
     }},
    {"surface.replace", "Content replaced", "Green: SetContent(red) then SetContent(green) before the commit.", 0,
     [](Ctx &c, V v) {
         IDCompositionSurface *red, *green;
         HR(c.Solid(100, 100, Colors::Red, &red));
         HR(c.Solid(100, 100, Colors::Green, &green));
         V box;
         HR(c.Visual(v, 30.f, 30.f, red, &box));
         return box->SetContent(green);
     }},
};

// ---- swap chains, handles, factories, windows ------------------------------------------------------------------

const Test c_sources[] = {
    {"swapchain.basic", "Swap chain for composition", "Azure (0, 0.5, 1), flip sequential, presented once.", 0,
     [](Ctx &c, V v) {
         IDXGISwapChain1 *sc;
         HR(SwapChain(c, 100, 100, DXGI_ALPHA_MODE_PREMULTIPLIED, Colors::Azure, &sc));
         return c.Visual(v, 30.f, 30.f, sc);
     }},
    {"swapchain.alpha", "Swap chain, premultiplied alpha", "Blue at half alpha over the checks.", 0,
     [](Ctx &c, V v) {
         IDXGISwapChain1 *sc;
         HR(SwapChain(c, 100, 100, DXGI_ALPHA_MODE_PREMULTIPLIED, {0, 0, 1, 0.5f}, &sc));
         return c.Visual(v, 30.f, 30.f, sc);
     }},
    {"swapchain.ignore", "Swap chain, alpha IGNORE", "Opaque orange: its alpha of 0 is ignored.", 0,
     [](Ctx &c, V v) {
         IDXGISwapChain1 *sc;
         HR(SwapChain(c, 100, 100, DXGI_ALPHA_MODE_IGNORE, {1, 0.5f, 0, 0}, &sc));
         return c.Visual(v, 30.f, 30.f, sc);
     }},
    {"swapchain.presents", "Swap chain, presented three times",
     "Teal: the last of red, green, teal (live: cycles red, green, blue, teal every half second).", T_DYNAMIC_LIVE,
     [](Ctx &c, V v) {
         IDXGISwapChain1 *sc;
         HR(SwapChain(c, 100, 100, DXGI_ALPHA_MODE_PREMULTIPLIED, Colors::Red, &sc));
         HR(PresentColor(c, sc, Colors::Green, true));
         HR(PresentColor(c, sc, Colors::Teal, true));
         if (!c.still)
             c.OnTick(
                 [](Ctx &c, void *state, unsigned tick) {
                     static const Col cols[4] = {Colors::Red, Colors::Green, Colors::Blue, Colors::Teal};
                     if (tick % 2 == 0)
                         PresentColor(c, (IDXGISwapChain1 *)state, cols[(tick / 2) % 4], true);
                 },
                 sc);
         return c.Visual(v, 30.f, 30.f, sc);
     }},
    {"swapchain.dirty", "Present1 with a dirty rectangle",
     "Blue with a yellow 50x50 centre, the second present's dirty rectangle.", 0,
     [](Ctx &c, V v) {
         IDXGISwapChain1 *sc;
         HR(SwapChain(c, 100, 100, DXGI_ALPHA_MODE_PREMULTIPLIED, Colors::Blue, &sc));
         HR(c.Visual(v, 30.f, 30.f, sc));
         HR(c.desk->Commit());
         ComPtr<ID3D11Texture2D> buffer;
         ComPtr<ID3D11RenderTargetView> rtv;
         HR(sc->GetBuffer(0, __uuidof(ID3D11Texture2D), (void **)buffer.GetAddressOf()));
         HR(c.d3d->CreateRenderTargetView(buffer.Get(), nullptr, &rtv));
         const float blue[4] = {0, 0, 1, 1}, yellow[4] = {1, 1, 0, 1};
         c.d3dContext->ClearRenderTargetView(rtv.Get(), blue);
         D3D11_RECT centre = {25, 25, 75, 75};
         c.d3dContext->ClearView(rtv.Get(), yellow, &centre, 1);
         RECT dirty = {25, 25, 75, 75};
         DXGI_PRESENT_PARAMETERS params = {1, &dirty, nullptr, nullptr};
         return sc->Present1(1, 0, &params);
     }},
    {"swapchain.card", "Swap chain 50x50 drawn by Direct2D, scaled 2x",
     "The card at 100x100: its 50x50 buffer stretched (linear).", 0,
     [](Ctx &c, V v) {
         IDXGISwapChain1 *sc;
         HR(SwapChain(c, 50, 50, DXGI_ALPHA_MODE_PREMULTIPLIED, Colors::Black, &sc));
         ComPtr<IDXGISurface> surface;
         HR(sc->GetBuffer(0, __uuidof(IDXGISurface), (void **)surface.GetAddressOf()));
         D2D1_BITMAP_PROPERTIES1 props = D2D1::BitmapProperties1(
             D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
             D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
         ComPtr<ID2D1Bitmap1> bitmap;
         HR(c.d2d->CreateBitmapFromDxgiSurface(surface.Get(), &props, &bitmap));
         c.d2d->SetTarget(bitmap.Get());
         c.d2d->BeginDraw();
         c.d2d->SetTransform(D2D1::Matrix3x2F::Identity());
         PaintCard(c, c.d2d.Get(), 50, 50, nullptr);
         HR(c.d2d->EndDraw());
         c.d2d->SetTarget(nullptr);
         surface.Reset();
         HR(sc->Present(1, 0));
         V box;
         HR(c.Visual(v, 30.f, 30.f, sc, &box));
         return box->SetTransform(D2D1::Matrix3x2F::Scale(2, 2));
     }},
    {"swapchain.handle", "DCompositionCreateSurfaceHandle", "Purple: a swap chain on a composition surface handle "
     "(IDXGIFactoryMedia), shown through CreateSurfaceFromHandle.", 0,
     [](Ctx &c, V v) {
         HANDLE h = nullptr;
         HR(DCompositionCreateSurfaceHandle(COMPOSITIONOBJECT_ALL_ACCESS, nullptr, &h));
         ComPtr<IDXGIAdapter> adapter;
         ComPtr<IDXGIFactoryMedia> media;
         HR(c.dxgi->GetAdapter(&adapter));
         HR(adapter->GetParent(__uuidof(IDXGIFactoryMedia), (void **)media.GetAddressOf()));
         DXGI_SWAP_CHAIN_DESC1 d = {};
         d.Width = 100, d.Height = 100, d.Format = DXGI_FORMAT_B8G8R8A8_UNORM, d.SampleDesc.Count = 1;
         d.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT, d.BufferCount = 2;
         d.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL, d.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED;
         IDXGISwapChain1 *sc;
         HR(media->CreateSwapChainForCompositionSurfaceHandle(c.d3d.Get(), h, &d, nullptr, &sc));
         c.Keep(sc);
         HR(PresentColor(c, sc, Colors::Purple, true));
         IUnknown *surface;
         HR(c.desk->CreateSurfaceFromHandle(h, &surface));
         c.Keep(surface);
         return c.Visual(v, 30.f, 30.f, surface);
     }},
    {"swapchain.transformed", "Swap chain under a rotation", "Azure square turned 30 degrees about its centre.", 0,
     [](Ctx &c, V v) {
         IDXGISwapChain1 *sc;
         HR(SwapChain(c, 100, 100, DXGI_ALPHA_MODE_PREMULTIPLIED, Colors::Azure, &sc));
         V box;
         HR(c.Visual(v, 30.f, 30.f, sc, &box));
         return box->SetTransform(RotationAbout(30, 50, 50));
     }},
    {"factory.warp", "Surface factory on a WARP device",
     "Yellow left, red right: a surface rendered by another (WARP) device.", 0,
     [](Ctx &c, V v) {
         ComPtr<ID3D11Device> warp;
         ComPtr<ID3D11DeviceContext> context;
         HR(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0,
                              D3D11_SDK_VERSION, &warp, nullptr, &context));
         c.Keep(warp.Get())->AddRef();
         ComPtr<ID3D11DeviceContext1> context1;
         HR(context.As(&context1));
         IDCompositionSurfaceFactory *factory;
         HR(c.desk->CreateSurfaceFactory(warp.Get(), &factory));
         c.Keep(factory);
         IDCompositionSurface *s;
         HR(factory->CreateSurface(100, 100, DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_ALPHA_MODE_PREMULTIPLIED, &s));
         c.Keep(s);
         POINT offset;
         ComPtr<ID3D11Texture2D> texture;
         RECT rc = R(0, 0, 100, 100);
         HR(s->BeginDraw(&rc, __uuidof(ID3D11Texture2D), (void **)texture.GetAddressOf(), &offset));
         ComPtr<ID3D11RenderTargetView> rtv;
         HR(warp->CreateRenderTargetView(texture.Get(), nullptr, &rtv));
         const float yellow[4] = {1, 1, 0, 1}, red[4] = {1, 0, 0, 1};
         D3D11_RECT left = {offset.x, offset.y, offset.x + 50, offset.y + 100};
         D3D11_RECT right = {offset.x + 50, offset.y, offset.x + 100, offset.y + 100};
         context1->ClearView(rtv.Get(), yellow, &left, 1);
         context1->ClearView(rtv.Get(), red, &right, 1);
         HR(s->EndDraw());
         return c.Visual(v, 30.f, 30.f, s);
     }},
    {"factory.d2d", "Surface factory on a Direct2D device",
     "White, blue circle, \"F\": BeginDraw hands out an ID2D1DeviceContext.", 0,
     [](Ctx &c, V v) {
         IDCompositionSurfaceFactory *factory;
         HR(c.desk->CreateSurfaceFactory(c.d2dDevice.Get(), &factory));
         c.Keep(factory);
         IDCompositionSurface *s;
         HR(factory->CreateSurface(120, 120, DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_ALPHA_MODE_PREMULTIPLIED, &s));
         c.Keep(s);
         POINT offset;
         ComPtr<ID2D1DeviceContext> dc;
         RECT rc = R(0, 0, 120, 120);
         HR(s->BeginDraw(&rc, __uuidof(ID2D1DeviceContext), (void **)dc.GetAddressOf(), &offset));
         dc->SetTransform(D2D1::Matrix3x2F::Translation((float)offset.x, (float)offset.y));
         dc->PushAxisAlignedClip(D2D1::RectF(0, 0, 120, 120), D2D1_ANTIALIAS_MODE_ALIASED);
         PaintText(c, dc.Get(), 120, 120, L"F");
         dc->PopAxisAlignedClip();
         HR(s->EndDraw());
         return c.Visual(v, 20.f, 20.f, s);
     }},
    {"hwnd.surface", "CreateSurfaceFromHwnd",
     "The GDI window's content: navy bar \"GDI source\" over yellow (Windows 8's API).", 0,
     [](Ctx &c, V v) {
         IUnknown *s;
         HR(c.desk->CreateSurfaceFromHwnd(c.hwndSource, &s));
         c.Keep(s);
         V box;
         HR(c.Visual(v, 0.f, 0.f, s, &box));
         return box->SetTransform(D2D1::Matrix3x2F::Scale(0.8f, 0.8f));
     }},
    {"thumbnail.shared", "Shared thumbnail visual (dwmapi #147)",
     "The GDI window as a thumbnail, 160x120: navy bar over yellow (DwmpCreateSharedThumbnailVisual).", 0,
     [](Ctx &c, V v) {
         typedef HRESULT(WINAPI * PFN)(HWND, HWND, DWORD, const DWM_THUMBNAIL_PROPERTIES *, IUnknown *, void **,
                                       HTHUMBNAIL *);
         DWM_THUMBNAIL_PROPERTIES props = {};
         props.dwFlags = DWM_TNP_RECTDESTINATION | DWM_TNP_VISIBLE;
         props.rcDestination = {0, 0, 160, 120};
         props.fVisible = TRUE;
         HMODULE dwmapi = LoadLibraryW(L"dwmapi.dll");
         PFN pfn = dwmapi ? (PFN)GetProcAddress(dwmapi, MAKEINTRESOURCEA(147)) : nullptr;
         if (!pfn)
         {
             c.Fail(HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND), "GetProcAddress(dwmapi, #147)");
             return HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND);
         }
         IUnknown *visual = nullptr;
         HTHUMBNAIL thumbnail = nullptr;
         HR(pfn(c.hwnd, c.hwndSource, 2, &props, c.dev8.Get(), (void **)&visual, &thumbnail));
         c.Keep(visual);
         ComPtr<IDCompositionVisual> tv;
         HR(visual->QueryInterface(__uuidof(IDCompositionVisual), (void **)tv.GetAddressOf()));
         tv->SetOffsetY(20.f);
         return v->AddVisual(tv.Get(), FALSE, nullptr);
     }},
    {"device.win8", "DCompositionCreateDevice (Windows 8)",
     "A second device of Windows 8's API: its commit's result in the note; draws nothing here.", 0,
     [](Ctx &c, V) {
         ComPtr<IDCompositionDevice> d;
         HR(DCompositionCreateDevice(c.dxgi.Get(), __uuidof(IDCompositionDevice), (void **)d.GetAddressOf()));
         ComPtr<IDCompositionVisual> visual;
         ComPtr<IDCompositionSurface> s;
         HR(d->CreateVisual(&visual));
         HR(d->CreateSurface(10, 10, DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_ALPHA_MODE_PREMULTIPLIED, &s));
         HR(visual->SetContent(s.Get()));
         HR(d->Commit());
         BOOL valid = FALSE;
         HR(d->CheckDeviceState(&valid));
         c.Note("commit S_OK, device valid %d", valid);
         return S_OK;
     }},
    {"device.norender", "Device without a rendering device",
     "DCompositionCreateDevice2(nullptr) and a surface factory: the results in the note; draws nothing.", 0,
     [](Ctx &c, V) {
         ComPtr<IDCompositionDesktopDevice> d;
         HR(DCompositionCreateDevice2(nullptr, __uuidof(IDCompositionDesktopDevice), (void **)d.GetAddressOf()));
         ComPtr<IDCompositionSurfaceFactory> factory;
         HR(d->CreateSurfaceFactory(c.d3d.Get(), &factory));
         ComPtr<IDCompositionSurface> s;
         HR(factory->CreateSurface(10, 10, DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_ALPHA_MODE_PREMULTIPLIED, &s));
         HR(d->Commit());
         c.Note("device, factory, surface and commit S_OK");
         return S_OK;
     }},
    {"device.second", "Two devices, two windows",
     "Not shown: a second device's target on the GDI source window (off-screen); its result in the note.", 0,
     [](Ctx &c, V) {
         ComPtr<IDCompositionDesktopDevice> d;
         HR(DCompositionCreateDevice2(c.dxgi.Get(), __uuidof(IDCompositionDesktopDevice),
                                      (void **)d.GetAddressOf()));
         ComPtr<IDCompositionTarget> t;
         HR(d->CreateTargetForHwnd(c.hwndSource, TRUE, &t));
         ComPtr<IDCompositionVisual2> visual;
         HR(d->CreateVisual(&visual));
         HR(t->SetRoot(visual.Get()));
         HR(d->Commit());
         HR(t->SetRoot(nullptr));
         HR(d->Commit());
         c.Note("target, root and commits S_OK");
         return S_OK;
     }},
};
}  // namespace

extern const Page g_pageSurfaces = {"Surfaces", "formats, alpha, updates, atlases, scrolling, virtual surfaces",
                                    c_surfaces, sizeof(c_surfaces) / sizeof(c_surfaces[0]), 8};
extern const Page g_pageSources = {"Sources", "swap chains, surface handles, factories, windows, thumbnails, devices",
                                   c_sources, sizeof(c_sources) / sizeof(c_sources[0]), 8};
