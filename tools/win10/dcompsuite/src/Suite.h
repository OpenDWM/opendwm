#pragma once

// dcompsuite: every feature of Windows 10 10240's DirectComposition API for Win32 clients, one cell each, page by page
// (README.md). A test is a table row: an id, a title, what a correct compositor shows, and a function that builds its
// visuals under the cell's canvas (a 160x160 visual over a checkerboard). Everything a test makes lives until the page
// changes (Ctx::Keep).

#include <windows.h>
#include <d3d11_1.h>
#include <dxgi1_3.h>
#include <d2d1_1.h>
#include <d2d1_1helper.h>
#include <d2d1effects.h>
#include <dwrite.h>
#include <dcomp.h>
#include <wrl/client.h>

using Microsoft::WRL::ComPtr;

// A colour, straight (not premultiplied) unless a helper says otherwise.
struct Col
{
    float r, g, b, a;
};

namespace Colors
{
const Col Red = {1, 0, 0, 1}, Green = {0, 1, 0, 1}, Blue = {0, 0, 1, 1}, Yellow = {1, 1, 0, 1}, Cyan = {0, 1, 1, 1},
          Magenta = {1, 0, 1, 1}, White = {1, 1, 1, 1}, Black = {0, 0, 0, 1}, Orange = {1, 0.5f, 0, 1},
          Purple = {0.5f, 0, 1, 1}, Teal = {0, 0.5f, 0.5f, 1}, Azure = {0, 0.5f, 1, 1}, Gray = {0.5f, 0.5f, 0.5f, 1};
}

enum : unsigned
{
    T_DYNAMIC = 1,       // changes frame by frame in every mode: not compared
    T_DYNAMIC_LIVE = 2,  // changes in the live mode only (--still makes it settle)
    T_DEVICE3 = 4,       // needs IDCompositionDevice3 (the filter effects)
};

struct Ctx;
typedef IDCompositionVisual2 *V;
typedef HRESULT (*BuildFn)(Ctx &c, V canvas);
typedef void (*PaintFn)(Ctx &c, ID2D1DeviceContext *dc, float w, float h, const void *arg);
typedef void (*TickFn)(Ctx &c, void *state, unsigned tick);

struct Test
{
    const char *id, *title, *expect;
    unsigned flags;
    BuildFn build;
};

struct Page
{
    const char *name, *about;
    const Test *tests;
    int count;
    int cols;
};

// What a test left for its label.
struct CellState
{
    HRESULT hr;
    char error[200];
    char note[240];
};

const int c_canvas = 160;

// In a test: on failure, record the call in the cell's label and return its HRESULT.
#define HR(x)                                                                                                          \
    do                                                                                                                 \
    {                                                                                                                  \
        HRESULT hr_ = (x);                                                                                             \
        if (FAILED(hr_))                                                                                               \
        {                                                                                                              \
            c.Fail(hr_, #x);                                                                                           \
            return hr_;                                                                                                \
        }                                                                                                              \
    } while (0)

struct Ctx
{
    // The window, its helper windows, and how animations end (--still: they settle within 2 s).
    HWND hwnd = nullptr;
    HWND hwndSource = nullptr;  // an off-screen GDI window: the thumbnail's and CreateSurfaceFromHwnd's source
    bool still = false;
    POINT screenOrigin = {};    // the client area's origin on the screen

    ComPtr<ID3D11Device> d3d;
    ComPtr<ID3D11DeviceContext1> d3dContext;
    ComPtr<IDXGIDevice> dxgi;
    ComPtr<ID2D1Factory1> d2dFactory;
    ComPtr<ID2D1Device> d2dDevice;
    ComPtr<ID2D1DeviceContext> d2d;
    ComPtr<IDWriteFactory> dwrite;
    ComPtr<IDCompositionDesktopDevice> desk;  // the device (DCompositionCreateDevice3, else 2)
    ComPtr<IDCompositionDevice> dev8;         // its Windows 8 interface (CheckDeviceState)
    ComPtr<IDCompositionDevice3> dev3;        // its filter effects; null when the system has none
    ComPtr<IDCompositionTarget> target;       // the window's topmost target
    const char *deviceKind = "";
    bool warp = false;

    HRESULT Init(HWND hwndMain, bool fStill);

    // The page: its root visual (SetRoot), objects, ticks. EndPage releases them.
    ComPtr<IDCompositionVisual2> root;
    void BeginPage();
    void EndPage();
    template <typename T>
    T *Keep(T *p)
    {
        if (p)
            KeepUnknown(p);
        return p;
    }
    void KeepUnknown(IUnknown *p);
    void OnTick(TickFn fn, void *state);
    void Tick(unsigned tick);
    bool HasTicks() const { return cTicks != 0; }
    // Called when the page ends, before its objects are released (windows, thumbnails, debug counters).
    void AtEnd(TickFn fn, void *state);

    // The cell being built: its label's error and notes, its canvas's place in the client area.
    CellState *cell = nullptr;
    POINT canvas = {};
    void Fail(HRESULT hr, const char *expr);
    void Note(const char *fmt, ...);

    // Surfaces (owned by the page). Clear fills rc with raw values (premultiplied for a premultiplied surface) through
    // D3D; Paint draws with Direct2D in the surface's coordinates, clipped to rc.
    HRESULT Surface(UINT w, UINT h, IDCompositionSurface **pp, DXGI_FORMAT format = DXGI_FORMAT_B8G8R8A8_UNORM,
                    DXGI_ALPHA_MODE alpha = DXGI_ALPHA_MODE_PREMULTIPLIED);
    HRESULT Clear(IDCompositionSurface *s, RECT rc, Col raw);
    HRESULT Paint(IDCompositionSurface *s, RECT rc, PaintFn fn, const void *arg = nullptr,
                  D2D1_ALPHA_MODE alpha = D2D1_ALPHA_MODE_PREMULTIPLIED);
    HRESULT Solid(UINT w, UINT h, Col straight, IDCompositionSurface **pp);
    HRESULT Card(UINT size, IDCompositionSurface **pp);
    HRESULT VirtualSurface(UINT w, UINT h, IDCompositionVirtualSurface **pp);  // BGRA, premultiplied

    // Creates an object with one of the device's methods (IDCompositionDevice2's or IDCompositionDevice3's) and keeps it.
    template <typename Device, typename T>
    HRESULT Make(HRESULT (STDMETHODCALLTYPE Device::*create)(T **), T **pp)
    {
        ComPtr<Device> device;
        HRESULT hr = desk.As(&device);
        if (SUCCEEDED(hr))
            hr = (device.Get()->*create)(pp);
        if (SUCCEEDED(hr))
            Keep(*pp);
        return hr;
    }

    // Visuals, added on top of parent's children (AddVisual(v, FALSE, nullptr)); with no parent, not in the tree.
    HRESULT Visual(IDCompositionVisual *parent, float x, float y, IUnknown *content, V *pp = nullptr);
    HRESULT Box(IDCompositionVisual *parent, float x, float y, UINT w, UINT h, Col straight, V *pp = nullptr);
    HRESULT CardBox(IDCompositionVisual *parent, float x, float y, UINT size, V *pp = nullptr);

    // An animation from 'from' to 'to' over 'seconds': still, it then holds 'to'; live, it goes back and repeats.
    HRESULT Anim(float from, float to, double seconds, IDCompositionAnimation **pp);
    // Ends a hand-made animation: still, at endValue after 'seconds'; live, repeating its first 'seconds'.
    HRESULT Finish(IDCompositionAnimation *a, double seconds, float endValue);

    // Effects and transforms used by many cells.
    HRESULT Opacity(float opacity, IDCompositionEffectGroup **pp);
    HRESULT RotateAbout(float degrees, float cx, float cy, IDCompositionRotateTransform **pp);
    // An effect group with a 3D transform and an opacity, as v's effect.
    HRESULT Effect3D(V v, IDCompositionTransform3D *t, float opacity = 1.0f);

    // Text formats for the page's chrome and for tests that draw text.
    ComPtr<IDWriteTextFormat> fmtTitle, fmtSmall, fmtHeader, fmtBig;

private:
    IUnknown **keep = nullptr;
    int cKeep = 0, cKeepMax = 0;
    struct TickEntry
    {
        TickFn fn;
        void *state;
    } ticks[16] = {}, ends[16] = {};
    int cTicks = 0, cEnds = 0;
};

// Every page, in order (Pages*.cpp).
extern const Page g_pageSurfaces, g_pageSources, g_pageTree, g_pageTransforms, g_pageTransforms3D, g_pageClips,
    g_pageAnimation, g_pageEffects, g_pageBlend, g_pageComposite, g_pageSystem;

// Helpers the pages share (Suite.cpp).
const char *HrName(HRESULT hr);
D2D1_COLOR_F ToD2D(Col c);
D2D1_MATRIX_3X2_F RotationAbout(float degrees, float cx, float cy);
// The tests' painters.
void PaintCard(Ctx &c, ID2D1DeviceContext *dc, float w, float h, const void *);
void PaintStripes(Ctx &c, ID2D1DeviceContext *dc, float w, float h, const void *);
void PaintChecker8(Ctx &c, ID2D1DeviceContext *dc, float w, float h, const void *);
void PaintCircle(Ctx &c, ID2D1DeviceContext *dc, float w, float h, const void *col);
void PaintText(Ctx &c, ID2D1DeviceContext *dc, float w, float h, const void *text);
// A swap chain for composition of w x h, cleared to a straight colour and presented once.
HRESULT SwapChain(Ctx &c, UINT w, UINT h, DXGI_ALPHA_MODE alpha, Col straight, IDXGISwapChain1 **pp);
HRESULT PresentColor(Ctx &c, IDXGISwapChain1 *sc, Col straight, bool premultiply, const RECT *dirty = nullptr);
