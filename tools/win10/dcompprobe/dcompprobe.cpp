// dcompprobe.exe (docs/dcomp-plan.md, D0 item 3, D1's exit, §5.7): a Win32 DirectComposition client with known content.
//
// A 640x480 client area, WS_EX_NOREDIRECTIONBITMAP (no GDI content), topmost at a fixed place (nothing covers it in a
// screenshot), with one DComp visual tree on its hwnd target (IDCompositionDevice, the Windows 8 API every later build
// has). Solid colours only, so a screenshot compares with a tolerance and no anti-aliasing questions. Client
// coordinates:
//   white   640x480 surface at (0, 0): the background, under everything
//   red     200x150 surface at (20, 20)
//   green   200x150 surface at (240, 20), clipped to its left half (rectangle clip 0,0,100,150)
//   blue    200x150 surface at (20, 190), opacity 0.5 through an effect group: (127, 127, 255) over the white
//   yellow  200x150 swap chain for composition (flip sequential) at (240, 190)
//   magenta 200x150 surface at (460, 20), scale transform 0.5: 100x75
//   gray    200x150 surface at (460, 190), effect group 3D rotation of 60 degrees about the y axis through its centre:
//           without perspective, 100x150 centred (510..610)
//   cyan    100x100 surface at y 360, its x animated from 20 to 520 over 1 s (cubic segment, linear), then held: at
//           rest after a second
// Prints the client rectangle in screen coordinates (to crop screenshots) and, per second, DComp's frame statistics.
//
// With --transforms (D7a), another scene instead, of 2D transforms (IDCompositionRotateTransform, SkewTransform):
//   white   640x480 surface at (0, 0)
//   red     100x100 surface at (40, 40), rotated 45 degrees about its centre: a diamond centred at (90, 90)
//   green   100x100 surface at (240, 40), skewed 45 degrees along x: row y covers x 240+y-40..340+y-40
//   blue    150x50 surface at (420, 60), its rotation about its centre animated from 0 to 90 degrees over 1 s, then
//           held: at rest 50x150, x 470..520, y 10..160
//
// With --diagnostics (D7b), IDCompositionVisualDebug's heat maps and redraw regions, on a desktop device (10240's dcomp
// answers IDCompositionVisualDebug only for its visuals):
//   white   640x480 surface at (0, 0)
//   red     100x100 surface at (40, 40), heat map of opaque green: green
//   red     100x100 surfaces at (240, 40) and (290, 90), each a heat map of blue at alpha 0.5: (127, 127, 255) over the
//           white, (63, 63, 255) where they overlap
//   red     100x100 surface at (40, 200) under a visual of no content at (0, 0) with a heat map of opaque green: green
//   red     100x100 surface at (440, 40), redraw regions: red under one of the four colours at alpha 0.4 that take turns
//           frame by frame (blue, yellow, green, purple)
//
// With --effects (D7d), IDCompositionDevice3's filter effects (on a desktop device), each the effect of a visual whose
// content is a 100x100 red surface, on the white background:
//   (40, 40)    brightness, black point (0, 0.5): (255, 128, 128)
//   (180, 40)   linear transfer, red to 0.5, the other channels disabled: (128, 0, 0)
//   (320, 40)   table transfer, green to {1, 1}, the other channels disabled: (255, 255, 0)
//   (460, 40)   colour matrix, red into green: green
//   (40, 190)   shadow, deviation 3, black: black, nothing 15 pixels out
//   (180, 190)  affine transform, scale 0.5: red over 50x50, white beyond
//   (320, 190)  composite xor of the surface and itself moved 50 right (an affine transform): red over x 320..370,
//               white over 370..420 (both), red over 420..470
//   (480, 190)  Gaussian blur, deviation 5: red in the middle, white 20 pixels out
//   (40, 340)   turbulence, 100x100, base frequency 0.05, two octaves: varied colours, white beyond
//   (180, 340)  Gaussian blur, deviation 5, hard border: red to its edge, white past it
//   (320, 340)  saturation 0: grey (54, 54, 54); (460, 340) hue rotation 180: (0, 109, 109)
//
//   dcompprobe [--seconds N] [--commits N] [--thumbnail class] [--transforms] [--diagnostics] [--effects] [--log file]
//     --seconds N   keep the window N seconds (default 10), then close it
//     --commits N   after the scene, N commits that each move the red visual by one pixel and back; prints how long
//                   they took, the slowest commit, and the frame statistics before and after (D1's exit: 10,000
//                   commits without blocking, statistics advancing)
//     --thumbnail class   (D5a) instead of the scene: the white background and, at (20, 20), 400x300, a thumbnail of the
//                   first visible top-level window of that class, through dwmapi's DwmpCreateSharedThumbnailVisual (#147,
//                   10240's: a visual on this device that the DWM draws the window into), on a desktop device
//                   (DCompositionCreateDevice2). Logs dwmapi's device steps one by one first, then #147's result and
//                   DwmQueryThumbnailSourceSize's (the DWM knows the thumbnail), and unregisters it at the end
// Standalone tool (static CRT), not a module. Build (from the repo root, in a VS x64 prompt):
//   cl /nologo /O2 /MT /EHsc tools\win10\dcompprobe\dcompprobe.cpp /Fe:build\dcompprobe\dcompprobe.exe
//      /Fo:build\dcompprobe\ user32.lib d3d11.lib dxgi.lib dcomp.lib dwmapi.lib

#include <windows.h>
#include <d3d11_1.h>
#include <dxgi1_2.h>
#include <d2d1_1helper.h>
#include <d2d1effects.h>
#include <dcomp.h>
#include <dwmapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <share.h>

namespace
{
FILE *g_log = stdout;

void Log(const char *fmt, ...)
{
    SYSTEMTIME st;
    GetLocalTime(&st);
    fprintf(g_log, "%02u:%02u:%02u.%03u ", st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);
    va_list a;
    va_start(a, fmt);
    vfprintf(g_log, fmt, a);
    va_end(a);
    fputc('\n', g_log);
    fflush(g_log);
}

#define CHECK(x)                                                                                                       \
    do                                                                                                                 \
    {                                                                                                                  \
        HRESULT hr_ = (x);                                                                                             \
        if (FAILED(hr_))                                                                                               \
        {                                                                                                              \
            Log("FAILED 0x%08lX: %s", (unsigned long)hr_, #x);                                                         \
            return hr_;                                                                                                \
        }                                                                                                              \
    } while (0)

template <typename T>
struct Ptr
{
    T *p = nullptr;
    ~Ptr()
    {
        if (p)
            p->Release();
    }
    T **operator&() { return &p; }
    T *operator->() const { return p; }
    operator T *() const { return p; }
};

const int c_cx = 640, c_cy = 480;

struct Probe
{
    Ptr<ID3D11Device> device;
    Ptr<ID3D11DeviceContext> context;
    Ptr<IDCompositionDevice> dcomp;
    Ptr<IDCompositionTarget> target;
    Ptr<IDCompositionVisual> root;
    IDCompositionVisual *red = nullptr;   // owned by keep[] (Visual keeps every visual it makes)
    Ptr<IDXGISwapChain1> swapChain;
    // Every object the tree references is kept until the end.
    IUnknown *keep[64] = {};
    int cKeep = 0;

    ~Probe()
    {
        for (int i = 0; i < cKeep; ++i)
            keep[i]->Release();
    }
    template <typename T>
    T *Keep(T *p)
    {
        keep[cKeep++] = p;
        return p;
    }

    // A surface of one colour (premultiplied BGRA).
    HRESULT Surface(UINT cx, UINT cy, const float rgba[4], IDCompositionSurface **ppSurface)
    {
        CHECK(dcomp->CreateSurface(cx, cy, DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_ALPHA_MODE_PREMULTIPLIED, ppSurface));
        POINT offset;
        Ptr<ID3D11Texture2D> texture;
        CHECK((*ppSurface)->BeginDraw(nullptr, __uuidof(ID3D11Texture2D), (void **)&texture, &offset));
        Ptr<ID3D11RenderTargetView> rtv;
        CHECK(device->CreateRenderTargetView(texture, nullptr, &rtv));
        Ptr<ID3D11DeviceContext1> context1;
        CHECK(context->QueryInterface(__uuidof(ID3D11DeviceContext1), (void **)&context1));
        D3D11_RECT rc = {offset.x, offset.y, offset.x + (LONG)cx, offset.y + (LONG)cy};
        context1->ClearView(rtv, rgba, &rc, 1);
        CHECK((*ppSurface)->EndDraw());
        return S_OK;
    }

    // A visual with a surface of one colour, at (x, y), added on top of the children of the root (or of pParent).
    HRESULT Visual(float x, float y, UINT cx, UINT cy, const float rgba[4], IDCompositionVisual **ppVisual,
                   IDCompositionVisual *pParent = nullptr)
    {
        IDCompositionSurface *pSurface = nullptr;
        CHECK(Surface(cx, cy, rgba, &pSurface));
        Keep(pSurface);
        CHECK(dcomp->CreateVisual(ppVisual));
        Keep(*ppVisual);
        CHECK((*ppVisual)->SetContent(pSurface));
        CHECK((*ppVisual)->SetOffsetX(x));
        CHECK((*ppVisual)->SetOffsetY(y));
        CHECK((pParent ? pParent : root.p)->AddVisual(*ppVisual, FALSE, nullptr));  // FALSE: in front of its siblings
        return S_OK;
    }

    // The device, the window's target and its root visual. A desktop device (DCompositionCreateDevice2, Windows 8.1's) for
    // shared visuals: dcomp gives an IDCompositionVisual2 only to such a device's visuals (10240 dcomp
    // CVisualProxy::QueryInterface, IsVersionSupported); the scene keeps the Windows 8 device of its golden image. A
    // desktop device of DCompositionCreateDevice3 (Windows 10's) for the filter effects: only such a device answers
    // IDCompositionDevice3 (device3).
    Ptr<IDCompositionDevice3> device3;
    HRESULT CreateDevice(HWND hwnd, bool fDesktopDevice, bool fDevice3 = false)
    {
        D3D_FEATURE_LEVEL level;
        HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
                                       nullptr, 0, D3D11_SDK_VERSION, &device, &level, &context);
        if (FAILED(hr))
            CHECK(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0,
                                    D3D11_SDK_VERSION, &device, &level, &context));
        Log("D3D11 device: %s, feature level 0x%X", SUCCEEDED(hr) ? "hardware" : "WARP", (unsigned)level);
        Ptr<IDXGIDevice> dxgi;
        CHECK(device->QueryInterface(__uuidof(IDXGIDevice), (void **)&dxgi));
        if (fDesktopDevice)
        {
            Ptr<IDCompositionDesktopDevice> desktop;
            if (fDevice3)
            {
                CHECK(DCompositionCreateDevice3(dxgi, __uuidof(IDCompositionDesktopDevice), (void **)&desktop));
                CHECK(desktop->QueryInterface(__uuidof(IDCompositionDevice3), (void **)&device3));
            }
            else
                CHECK(DCompositionCreateDevice2(dxgi, __uuidof(IDCompositionDesktopDevice), (void **)&desktop));
            CHECK(desktop->QueryInterface(__uuidof(IDCompositionDevice), (void **)&dcomp));
        }
        else
            CHECK(DCompositionCreateDevice(dxgi, __uuidof(IDCompositionDevice), (void **)&dcomp));
        CHECK(dcomp->CreateTargetForHwnd(hwnd, TRUE, &target));
        CHECK(dcomp->CreateVisual(&root));
        CHECK(target->SetRoot(root));
        return S_OK;
    }

    HRESULT Build(HWND hwnd)
    {
        CHECK(CreateDevice(hwnd, false));
        Ptr<IDXGIDevice> dxgi;
        CHECK(device->QueryInterface(__uuidof(IDXGIDevice), (void **)&dxgi));

        const float white[4] = {1, 1, 1, 1}, red_[4] = {1, 0, 0, 1}, green[4] = {0, 1, 0, 1}, blue[4] = {0, 0, 1, 1},
                    magenta[4] = {1, 0, 1, 1}, gray[4] = {0.5f, 0.5f, 0.5f, 1}, cyan[4] = {0, 1, 1, 1};
        IDCompositionVisual *v;
        CHECK(Visual(0, 0, c_cx, c_cy, white, &v));
        CHECK(Visual(20, 20, 200, 150, red_, &red));

        CHECK(Visual(240, 20, 200, 150, green, &v));
        IDCompositionRectangleClip *pClip;
        CHECK(dcomp->CreateRectangleClip(&pClip));
        Keep(pClip);
        CHECK(pClip->SetLeft(0.f));
        CHECK(pClip->SetTop(0.f));
        CHECK(pClip->SetRight(100.f));
        CHECK(pClip->SetBottom(150.f));
        CHECK(v->SetClip(pClip));

        CHECK(Visual(20, 190, 200, 150, blue, &v));
        IDCompositionEffectGroup *pOpacity;
        CHECK(dcomp->CreateEffectGroup(&pOpacity));
        Keep(pOpacity);
        CHECK(pOpacity->SetOpacity(0.5f));
        CHECK(v->SetEffect(pOpacity));

        // The swap chain: cleared yellow and presented once.
        Ptr<IDXGIAdapter> adapter;
        Ptr<IDXGIFactory2> factory;
        CHECK(dxgi->GetAdapter(&adapter));
        CHECK(adapter->GetParent(__uuidof(IDXGIFactory2), (void **)&factory));
        DXGI_SWAP_CHAIN_DESC1 d = {};
        d.Width = 200, d.Height = 150, d.Format = DXGI_FORMAT_B8G8R8A8_UNORM, d.SampleDesc.Count = 1;
        d.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT, d.BufferCount = 2;
        d.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL, d.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED;
        CHECK(factory->CreateSwapChainForComposition(device, &d, nullptr, &swapChain));
        {
            Ptr<ID3D11Texture2D> buffer;
            Ptr<ID3D11RenderTargetView> rtv;
            CHECK(swapChain->GetBuffer(0, __uuidof(ID3D11Texture2D), (void **)&buffer));
            CHECK(device->CreateRenderTargetView(buffer, nullptr, &rtv));
            const float yellow[4] = {1, 1, 0, 1};
            context->ClearRenderTargetView(rtv, yellow);
            CHECK(swapChain->Present(1, 0));
        }
        CHECK(dcomp->CreateVisual(&v));
        Keep(v);
        CHECK(v->SetContent(swapChain));
        CHECK(v->SetOffsetX(240.f));
        CHECK(v->SetOffsetY(190.f));
        CHECK(root->AddVisual(v, FALSE, nullptr));

        CHECK(Visual(460, 20, 200, 150, magenta, &v));
        IDCompositionScaleTransform *pScale;
        CHECK(dcomp->CreateScaleTransform(&pScale));
        Keep(pScale);
        CHECK(pScale->SetScaleX(0.5f));
        CHECK(pScale->SetScaleY(0.5f));
        CHECK(v->SetTransform(pScale));

        CHECK(Visual(460, 190, 200, 150, gray, &v));
        IDCompositionRotateTransform3D *pRotate;
        CHECK(dcomp->CreateRotateTransform3D(&pRotate));
        Keep(pRotate);
        CHECK(pRotate->SetAngle(60.f));
        CHECK(pRotate->SetAxisX(0.f));
        CHECK(pRotate->SetAxisY(1.f));
        CHECK(pRotate->SetAxisZ(0.f));
        CHECK(pRotate->SetCenterX(100.f));
        CHECK(pRotate->SetCenterY(75.f));
        IDCompositionEffectGroup *p3D;
        CHECK(dcomp->CreateEffectGroup(&p3D));
        Keep(p3D);
        CHECK(p3D->SetTransform3D(pRotate));
        CHECK(v->SetEffect(p3D));

        CHECK(Visual(20, 360, 100, 100, cyan, &v));
        IDCompositionAnimation *pAnimation;
        CHECK(dcomp->CreateAnimation(&pAnimation));
        Keep(pAnimation);
        CHECK(pAnimation->AddCubic(0.0, 20.f, 500.f, 0.f, 0.f));
        CHECK(pAnimation->End(1.0, 520.f));
        CHECK(v->SetOffsetX(pAnimation));

        CHECK(dcomp->Commit());
        Log("scene committed");
        return S_OK;
    }

    // --transforms (D7a): 2D rotation and skew transforms, one of them animated.
    HRESULT BuildTransforms(HWND hwnd)
    {
        CHECK(CreateDevice(hwnd, false));
        const float white[4] = {1, 1, 1, 1}, red_[4] = {1, 0, 0, 1}, green[4] = {0, 1, 0, 1}, blue[4] = {0, 0, 1, 1};
        IDCompositionVisual *v;
        CHECK(Visual(0, 0, c_cx, c_cy, white, &v));

        CHECK(Visual(40, 40, 100, 100, red_, &v));
        IDCompositionRotateTransform *pRotate;
        CHECK(dcomp->CreateRotateTransform(&pRotate));
        Keep(pRotate);
        CHECK(pRotate->SetAngle(45.f));
        CHECK(pRotate->SetCenterX(50.f));
        CHECK(pRotate->SetCenterY(50.f));
        CHECK(v->SetTransform(pRotate));

        CHECK(Visual(240, 40, 100, 100, green, &v));
        IDCompositionSkewTransform *pSkew;
        CHECK(dcomp->CreateSkewTransform(&pSkew));
        Keep(pSkew);
        CHECK(pSkew->SetAngleX(45.f));
        CHECK(v->SetTransform(pSkew));

        CHECK(Visual(420, 60, 150, 50, blue, &v));
        IDCompositionRotateTransform *pTurning;
        CHECK(dcomp->CreateRotateTransform(&pTurning));
        Keep(pTurning);
        IDCompositionAnimation *pAnimation;
        CHECK(dcomp->CreateAnimation(&pAnimation));
        Keep(pAnimation);
        CHECK(pAnimation->AddCubic(0.0, 0.f, 90.f, 0.f, 0.f));
        CHECK(pAnimation->End(1.0, 90.f));
        CHECK(pTurning->SetAngle(pAnimation));
        CHECK(pTurning->SetCenterX(75.f));
        CHECK(pTurning->SetCenterY(25.f));
        CHECK(v->SetTransform(pTurning));

        CHECK(dcomp->Commit());
        Log("transforms committed");
        return S_OK;
    }

    // --diagnostics (D7b): heat maps and redraw regions (IDCompositionVisualDebug).
    HRESULT HeatMap(IDCompositionVisual *pVisual, const D2D_COLOR_F &color)
    {
        Ptr<IDCompositionVisualDebug> debug;
        CHECK(pVisual->QueryInterface(__uuidof(IDCompositionVisualDebug), (void **)&debug));
        CHECK(debug->EnableHeatMap(color));
        return S_OK;
    }

    HRESULT BuildDiagnostics(HWND hwnd)
    {
        CHECK(CreateDevice(hwnd, true));
        const float white[4] = {1, 1, 1, 1}, red_[4] = {1, 0, 0, 1};
        const D2D_COLOR_F green = {0, 1, 0, 1}, blue50 = {0, 0, 1, 0.5f};
        IDCompositionVisual *v;
        CHECK(Visual(0, 0, c_cx, c_cy, white, &v));

        CHECK(Visual(40, 40, 100, 100, red_, &v));
        CHECK(HeatMap(v, green));
        CHECK(Visual(240, 40, 100, 100, red_, &v));
        CHECK(HeatMap(v, blue50));
        CHECK(Visual(290, 90, 100, 100, red_, &v));
        CHECK(HeatMap(v, blue50));

        IDCompositionVisual *pParent;
        CHECK(dcomp->CreateVisual(&pParent));
        Keep(pParent);
        CHECK(root->AddVisual(pParent, FALSE, nullptr));
        CHECK(HeatMap(pParent, green));
        CHECK(Visual(40, 200, 100, 100, red_, &v, pParent));

        CHECK(Visual(440, 40, 100, 100, red_, &v));
        Ptr<IDCompositionVisualDebug> debug;
        CHECK(v->QueryInterface(__uuidof(IDCompositionVisualDebug), (void **)&debug));
        CHECK(debug->EnableRedrawRegions());

        CHECK(dcomp->Commit());
        Log("diagnostics committed");
        return S_OK;
    }

    // --effects (D7d): IDCompositionDevice3's filter effects, each on a red surface, through visual->SetEffect.
    HRESULT RedWithEffect(float x, float y, IDCompositionFilterEffect *pEffect)
    {
        const float red_[4] = {1, 0, 0, 1};
        IDCompositionVisual *v;
        CHECK(Visual(x, y, 100, 100, red_, &v));
        CHECK(v->SetEffect(pEffect));
        return S_OK;
    }

    HRESULT BuildEffects(HWND hwnd)
    {
        CHECK(CreateDevice(hwnd, true, true));
        const float white[4] = {1, 1, 1, 1};
        IDCompositionVisual *v;
        CHECK(Visual(0, 0, c_cx, c_cy, white, &v));

        IDCompositionBrightnessEffect *pBrightness;
        CHECK(device3->CreateBrightnessEffect(&pBrightness));
        Keep(pBrightness);
        CHECK(pBrightness->SetBlackPoint(D2D1::Vector2F(0.0f, 0.5f)));
        CHECK(RedWithEffect(40, 40, pBrightness));

        IDCompositionLinearTransferEffect *pLinear;
        CHECK(device3->CreateLinearTransferEffect(&pLinear));
        Keep(pLinear);
        CHECK(pLinear->SetRedSlope(0.0f));
        CHECK(pLinear->SetRedYIntercept(0.5f));
        CHECK(pLinear->SetGreenDisable(TRUE));
        CHECK(pLinear->SetBlueDisable(TRUE));
        CHECK(pLinear->SetAlphaDisable(TRUE));
        CHECK(RedWithEffect(180, 40, pLinear));

        IDCompositionTableTransferEffect *pTable;
        CHECK(device3->CreateTableTransferEffect(&pTable));
        Keep(pTable);
        const float rgOnes[2] = {1.0f, 1.0f};
        CHECK(pTable->SetGreenTable(rgOnes, 2));
        CHECK(pTable->SetRedDisable(TRUE));
        CHECK(pTable->SetBlueDisable(TRUE));
        CHECK(pTable->SetAlphaDisable(TRUE));
        CHECK(RedWithEffect(320, 40, pTable));

        IDCompositionColorMatrixEffect *pMatrix;
        CHECK(device3->CreateColorMatrixEffect(&pMatrix));
        Keep(pMatrix);
        CHECK(pMatrix->SetMatrix(D2D1::Matrix5x4F(0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0)));
        CHECK(RedWithEffect(460, 40, pMatrix));

        IDCompositionShadowEffect *pShadow;
        CHECK(device3->CreateShadowEffect(&pShadow));
        Keep(pShadow);
        CHECK(pShadow->SetStandardDeviation(3.0f));
        CHECK(pShadow->SetColor(D2D1::Vector4F(0.0f, 0.0f, 0.0f, 1.0f)));
        CHECK(RedWithEffect(40, 190, pShadow));

        IDCompositionAffineTransform2DEffect *pHalf;
        CHECK(device3->CreateAffineTransform2DEffect(&pHalf));
        Keep(pHalf);
        CHECK(pHalf->SetTransformMatrix(D2D1::Matrix3x2F::Scale(0.5f, 0.5f)));
        CHECK(RedWithEffect(180, 190, pHalf));

        // The surface xor itself moved 50 to the right: red, white where both are, red.
        IDCompositionAffineTransform2DEffect *pMoved;
        CHECK(device3->CreateAffineTransform2DEffect(&pMoved));
        Keep(pMoved);
        CHECK(pMoved->SetTransformMatrix(D2D1::Matrix3x2F::Translation(50.0f, 0.0f)));
        IDCompositionCompositeEffect *pXor;
        CHECK(device3->CreateCompositeEffect(&pXor));
        Keep(pXor);
        CHECK(pXor->SetMode(D2D1_COMPOSITE_MODE_XOR));
        CHECK(pXor->SetInput(0, nullptr, 0));
        CHECK(pXor->SetInput(1, pMoved, 0));
        CHECK(RedWithEffect(320, 190, pXor));

        IDCompositionGaussianBlurEffect *pBlur;
        CHECK(device3->CreateGaussianBlurEffect(&pBlur));
        Keep(pBlur);
        CHECK(pBlur->SetStandardDeviation(5.0f));
        CHECK(RedWithEffect(480, 190, pBlur));

        IDCompositionTurbulenceEffect *pTurbulence;
        CHECK(device3->CreateTurbulenceEffect(&pTurbulence));
        Keep(pTurbulence);
        CHECK(pTurbulence->SetSize(D2D1::Vector2F(100.0f, 100.0f)));
        CHECK(pTurbulence->SetBaseFrequency(D2D1::Vector2F(0.05f, 0.05f)));
        CHECK(pTurbulence->SetNumOctaves(2));
        CHECK(RedWithEffect(40, 340, pTurbulence));

        IDCompositionGaussianBlurEffect *pHard;
        CHECK(device3->CreateGaussianBlurEffect(&pHard));
        Keep(pHard);
        CHECK(pHard->SetStandardDeviation(5.0f));
        CHECK(pHard->SetBorderMode(D2D1_BORDER_MODE_HARD));
        CHECK(RedWithEffect(180, 340, pHard));

        IDCompositionSaturationEffect *pGrey;
        CHECK(device3->CreateSaturationEffect(&pGrey));
        Keep(pGrey);
        CHECK(pGrey->SetSaturation(0.0f));
        CHECK(RedWithEffect(320, 340, pGrey));

        IDCompositionHueRotationEffect *pHue;
        CHECK(device3->CreateHueRotationEffect(&pHue));
        Keep(pHue);
        CHECK(pHue->SetAngle(180.0f));
        CHECK(RedWithEffect(460, 340, pHue));

        CHECK(dcomp->Commit());
        Log("effects committed");
        return S_OK;
    }

    // --thumbnail: dwmapi's private #147 (10240's DwmpCreateSharedThumbnailVisual), bound by ordinal.
    typedef HRESULT(WINAPI *PFN_CreateSharedThumbnailVisual)(HWND, HWND, DWORD, const DWM_THUMBNAIL_PROPERTIES *,
                                                             IUnknown *, void **, HTHUMBNAIL *);
    HTHUMBNAIL thumbnail = nullptr;

    HRESULT BuildThumbnail(HWND hwnd, const wchar_t *pszClass)
    {
        CHECK(CreateDevice(hwnd, true));
        const float white[4] = {1, 1, 1, 1};
        IDCompositionVisual *v;
        CHECK(Visual(0, 0, c_cx, c_cy, white, &v));
        HWND hwndSource = FindWindowW(pszClass, nullptr);
        Log("source %ls: hwnd %llX", pszClass, (unsigned long long)(UINT_PTR)hwndSource);
        if (!hwndSource)
            return E_INVALIDARG;
        LogSharedVisualSteps();
        HMODULE hDwmapi = LoadLibraryW(L"dwmapi.dll");
        PFN_CreateSharedThumbnailVisual pfn =
            hDwmapi ? (PFN_CreateSharedThumbnailVisual)GetProcAddress(hDwmapi, MAKEINTRESOURCEA(147)) : nullptr;
        if (!pfn)
        {
            Log("dwmapi #147 not found");
            return E_NOTIMPL;
        }
        DWM_THUMBNAIL_PROPERTIES properties = {};
        properties.dwFlags = DWM_TNP_RECTDESTINATION | DWM_TNP_VISIBLE;
        properties.rcDestination = {0, 0, 400, 300};
        properties.fVisible = TRUE;
        IUnknown *pVisual = nullptr;
        HRESULT hr = pfn(hwnd, hwndSource, 2, &properties, dcomp, (void **)&pVisual, &thumbnail);
        Log("DwmpCreateSharedThumbnailVisual: 0x%08lX, id %llX, visual %p", (unsigned long)hr,
            (unsigned long long)(UINT_PTR)thumbnail, pVisual);
        CHECK(hr);
        Ptr<IDCompositionVisual> thumbnailVisual;
        hr = pVisual->QueryInterface(__uuidof(IDCompositionVisual), (void **)&thumbnailVisual);
        pVisual->Release();
        CHECK(hr);
        CHECK(thumbnailVisual->SetOffsetX(20.f));
        CHECK(thumbnailVisual->SetOffsetY(20.f));
        CHECK(root->AddVisual(thumbnailVisual, FALSE, nullptr));
        CHECK(dcomp->Commit());
        Log("thumbnail committed");
        Sleep(500);
        SIZE size = {};
        hr = DwmQueryThumbnailSourceSize(thumbnail, &size);
        Log("DwmQueryThumbnailSourceSize: 0x%08lX, %ldx%ld", (unsigned long)hr, size.cx, size.cy);
        return S_OK;
    }


    // dwmapi's device steps one by one (10240 dwmapi 0x180002E00): dcomp's desktop device partner interface (IID
    // d14b6158-...), CreateSharedResource(IDCompositionVisual2) at +0xD8 and OpenSharedResourceHandle at +0xE0.
    void LogSharedVisualSteps()
    {
        static const IID iidPartner = {0xd14b6158, 0xc3fa, 0x4bce, {0x9c, 0x1f, 0xb6, 0x1d, 0x86, 0x65, 0xea, 0xb0}};
        static const IID iidVisual2 = {0xe8de1639, 0x4331, 0x4b26, {0xbc, 0x5f, 0x6a, 0x32, 0x1d, 0x34, 0x7a, 0x85}};
        typedef HRESULT(STDMETHODCALLTYPE * PFN_Create)(IUnknown *, REFIID, void **);
        typedef HRESULT(STDMETHODCALLTYPE * PFN_Open)(IUnknown *, IUnknown *, HANDLE *);
        IUnknown *pPartner = nullptr, *pVisual = nullptr;
        HANDLE h = nullptr;
        HRESULT hr = dcomp->QueryInterface(iidPartner, (void **)&pPartner);
        Log("step QueryInterface(partner): 0x%08lX", (unsigned long)hr);
        if (SUCCEEDED(hr))
        {
            void **vtbl = *(void ***)pPartner;
            hr = ((PFN_Create)vtbl[0xD8 / 8])(pPartner, iidVisual2, (void **)&pVisual);
            Log("step CreateSharedResource: 0x%08lX", (unsigned long)hr);
            if (SUCCEEDED(hr))
            {
                hr = ((PFN_Open)vtbl[0xE0 / 8])(pPartner, pVisual, &h);
                Log("step OpenSharedResourceHandle: 0x%08lX, handle %p", (unsigned long)hr, h);
            }
        }
        if (h)
            CloseHandle(h);
        if (pVisual)
            pVisual->Release();
        if (pPartner)
            pPartner->Release();
    }

    void UnregisterThumbnail()
    {
        if (thumbnail)
            Log("DwmUnregisterThumbnail: 0x%08lX", (unsigned long)DwmUnregisterThumbnail(thumbnail));
        thumbnail = nullptr;
    }

    void Statistics(const char *what)
    {
        DCOMPOSITION_FRAME_STATISTICS s = {};
        HRESULT hr = dcomp->GetFrameStatistics(&s);
        Log("statistics (%s): hr 0x%08lX lastFrameTime %lld currentTime %lld rate %u/%u frequency %lld next %lld", what,
            (unsigned long)hr, s.lastFrameTime.QuadPart, s.currentTime.QuadPart, s.currentCompositionRate.Numerator,
            s.currentCompositionRate.Denominator, s.timeFrequency.QuadPart, s.nextEstimatedFrameTime.QuadPart);
    }

    HRESULT Commits(int n)
    {
        Statistics("before commits");
        LARGE_INTEGER f, t0, t1, a, b;
        QueryPerformanceFrequency(&f);
        QueryPerformanceCounter(&t0);
        double slowest = 0;
        int iSlowest = 0;
        for (int i = 0; i < n; ++i)
        {
            CHECK(red->SetOffsetX(i & 1 ? 21.f : 20.f));
            QueryPerformanceCounter(&a);
            HRESULT hr = dcomp->Commit();
            QueryPerformanceCounter(&b);
            double ms = (b.QuadPart - a.QuadPart) * 1000.0 / f.QuadPart;
            if (ms > slowest)
                slowest = ms, iSlowest = i;
            if (FAILED(hr))
            {
                Log("commit %d failed 0x%08lX", i, (unsigned long)hr);
                return hr;
            }
            if (ms > 2000)
                Log("commit %d took %.0f ms (blocked?)", i, ms);
            if ((i + 1) % 1000 == 0)
                Log("%d commits", i + 1);
        }
        QueryPerformanceCounter(&t1);
        Log("%d commits in %.0f ms; slowest %.1f ms (commit %d)", n, (t1.QuadPart - t0.QuadPart) * 1000.0 / f.QuadPart,
            slowest, iSlowest);
        CHECK(red->SetOffsetX(20.f));
        CHECK(dcomp->Commit());
        Statistics("after commits");
        return S_OK;
    }
};

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM w, LPARAM l)
{
    if (msg == WM_DESTROY)
    {
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, w, l);
}
}

int wmain(int argc, wchar_t **argv)
{
    int seconds = 10, commits = 0;
    bool fTransforms = false, fDiagnostics = false, fEffects = false;
    const wchar_t *pszThumbnailClass = nullptr;
    for (int i = 1; i < argc; ++i)
    {
        const bool fValue = i + 1 < argc;
        if (!wcscmp(argv[i], L"--transforms"))
            fTransforms = true;
        else if (!wcscmp(argv[i], L"--diagnostics"))
            fDiagnostics = true;
        else if (!wcscmp(argv[i], L"--effects"))
            fEffects = true;
        else if (!wcscmp(argv[i], L"--seconds") && fValue)
            seconds = _wtoi(argv[++i]);
        else if (!wcscmp(argv[i], L"--thumbnail") && fValue)
            pszThumbnailClass = argv[++i];
        else if (!wcscmp(argv[i], L"--commits") && fValue)
            commits = _wtoi(argv[++i]);
        else if (!wcscmp(argv[i], L"--log") && fValue)
        {
            FILE *f = _wfsopen(argv[++i], L"a", _SH_DENYNO);    // others read it while the probe runs
            if (f)
                g_log = f;
        }
    }
    SetProcessDPIAware();
    Log("dcompprobe: build %lu, seconds %d, commits %d", *(volatile ULONG *)0x7FFE0260 & 0xFFFF, seconds, commits);

    WNDCLASSW wc = {};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.lpszClassName = L"dcompprobe";
    RegisterClassW(&wc);
    RECT rc = {0, 0, c_cx, c_cy};
    const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    const DWORD exStyle = WS_EX_NOREDIRECTIONBITMAP | WS_EX_TOPMOST;
    AdjustWindowRectEx(&rc, style, FALSE, exStyle);
    HWND hwnd = CreateWindowExW(exStyle, L"dcompprobe", L"dcompprobe", style, 100, 100,
                                rc.right - rc.left, rc.bottom - rc.top, nullptr, nullptr, wc.hInstance, nullptr);
    if (!hwnd)
    {
        Log("CreateWindowEx failed %lu", GetLastError());
        return 1;
    }
    ShowWindow(hwnd, SW_SHOWNORMAL);
    SetForegroundWindow(hwnd);
    POINT pt = {0, 0};
    ClientToScreen(hwnd, &pt);
    Log("hwnd %llX client at (%ld, %ld) size %dx%d (screen)", (unsigned long long)(UINT_PTR)hwnd, pt.x, pt.y, c_cx, c_cy);

    HRESULT hr;
    {
        Probe probe;
        hr = pszThumbnailClass ? probe.BuildThumbnail(hwnd, pszThumbnailClass)
             : fTransforms     ? probe.BuildTransforms(hwnd)
             : fDiagnostics    ? probe.BuildDiagnostics(hwnd)
             : fEffects        ? probe.BuildEffects(hwnd)
                               : probe.Build(hwnd);
        if (SUCCEEDED(hr) && commits)
            hr = probe.Commits(commits);
        DWORD tEnd = GetTickCount() + seconds * 1000, tNext = GetTickCount() + 1000;
        MSG msg;
        while (SUCCEEDED(hr) && (int)(GetTickCount() - tEnd) < 0)
        {
            MsgWaitForMultipleObjects(0, nullptr, FALSE, 100, QS_ALLINPUT);
            while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
            {
                if (msg.message == WM_QUIT)
                    tEnd = GetTickCount();
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
            if ((int)(GetTickCount() - tNext) >= 0)
            {
                probe.Statistics("tick");
                tNext += 1000;
            }
        }
        probe.UnregisterThumbnail();
    }
    DestroyWindow(hwnd);
    Log("done 0x%08lX", (unsigned long)hr);
    return SUCCEEDED(hr) ? 0 : 1;
}
