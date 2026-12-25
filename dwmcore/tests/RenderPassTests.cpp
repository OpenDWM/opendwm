// The render pass. tools/vmprobe/SceneScript.h has the scenes; here they are drawn through a same-thread composition
// into a window target, which checks that the whole pass runs, and a few pixels. The comparison with the original's pixels is
// tools/vmprobe/scenebench.cpp, on the Windows 7 VM.

#include "CMilFilterEffectDuce.h"
#include "ProjectedShadow.h"
#include "CMilNode.h"
#include "Test.h"
#include "CBaseRenderTarget.h"
#include "CSystemMemoryBitmap.h"
#include "CD3DDeviceManager.h"
#include "CDrawingContext.h"
#include "CMilVisual.h"
#include "COcclusionContext.h"
#include "CPreComputeContext.h"
#include "CRenderTargetManager.h"
#include "CSlaveHWndRenderTarget.h"
#include "IMILRenderTarget.h"
#include "Instrumentation.h"
#include "DeviceTestCommon.h"
#include "ServerHarness.h"
#include "../tools/vmprobe/SceneScript.h"
#include "PrimitiveBufferBuilder.h"
#include "CMilHoverPointerSourceDuce.h"
#include "EffectGraph.h"
#include "CMilPrimitiveDuce.h"
#include "CMilCompositionSurfaceBitmapDuce.h"
#include "CWindowManager.h"
#include "CWindowNode.h"
#include "CD3DDeviceLevel1.h"
#include "CD3DDeviceManager.h"
#include "CDXGIAdapterLimited.h"
#include "CDisplay.h"
#include "CDisplayManager.h"
#include "CDisplaySet.h"
#include "FakeWin7Imports.h"
#include "platform/DCompStream.h"
#include "platform/DCompSurfaces.h"
#include "platform/DragRegions.h"
#include "platform/MitInput.h"
#include "platform/Platform.h"
#include "Matrix3D.h"
#include <d3d11_1.h>

namespace
{
    void PrintTraces(LONG mark)
    {
        LONG cTraces = g_nCurrentStackCaptureIndex - mark;
        if (cTraces > 14)
            cTraces = 14;
        printf("    trace:");
        for (LONG i = cTraces - 1; i >= 0; i--)
        {
            const StackCaptureFrame &frame = g_StackCaptureFrames[(g_nCurrentStackCaptureIndex - i) & 0xFF];
            printf(" 0x%08X@%u", static_cast<UINT>(frame.hr), frame.line);
        }
        puts("");
    }

    class HostSink : public Scene::ISink
    {
    public:
        explicit HostSink(TestServer::Server *pServer) : m_pServer(pServer), m_hNext(1), m_pBatch(nullptr) { Begin(); }
        ~HostSink() { delete m_pBatch; }

        HMIL_RESOURCE Create(MIL_RESOURCE_TYPE type) override
        {
            HMIL_RESOURCE h = m_hNext++;
            m_pBatch->Create(h, type);
            return h;
        }
        void Send(const void *pvCommand, UINT cbCommand, const void *pvData, UINT cbData) override
        {
            m_pBatch->AddWithData(pvCommand, cbCommand, pvData, cbData);
        }
        void Commit()
        {
            LONG mark = g_nCurrentStackCaptureIndex;
            CHECK_EQ(m_pBatch->Submit(*m_pServer), S_OK);
            if (g_nCurrentStackCaptureIndex != mark)
                PrintTraces(mark);
            delete m_pBatch;
            Begin();
        }

    private:
        void Begin() { m_pBatch = new TestServer::Batch(); }

        TestServer::Server *m_pServer;
        HMIL_RESOURCE m_hNext;
        TestServer::Batch *m_pBatch;
    };

    struct SceneWindow
    {
        HWND hwnd;
        SceneWindow()
        {
            WNDCLASSW wc = {};
            wc.lpfnWndProc = DefWindowProcW;
            wc.hInstance = GetModuleHandleW(nullptr);
            wc.lpszClassName = L"dwmcoreRenderPassTest";
            RegisterClassW(&wc);
            hwnd = CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, wc.lpszClassName, L"render pass test", WS_POPUP | WS_VISIBLE, 32, 32,
                                   Scene::c_width, Scene::c_height, nullptr, nullptr, wc.hInstance, nullptr);
        }
        ~SceneWindow() { DestroyWindow(hwnd); }
    };

    DWORD ReadPixel(CSlaveHWndRenderTarget *pTarget, int x, int y)
    {
        DWORD dwPixel = 0xDEADBEEF;
        IRenderTargetInternal *pInternal = nullptr;
        CHECK_EQ(pTarget->GetRenderInterface(false, &pInternal), S_OK);
        if (!pInternal)
            return dwPixel;
        CClientMemoryBitmap *pBitmap = new (WPF::g_pProcessHeap->Alloc(sizeof(CClientMemoryBitmap))) CClientMemoryBitmap();
        pBitmap->AddRef();
        CHECK_EQ(pBitmap->HrInit(1, 1, DXGI_FORMAT_B8G8R8A8_UNORM, true, ColorSpace_sRGB, 4, &dwPixel, 4), S_OK);
        RECT rc = {x, y, x + 1, y + 1};
        CHECK_EQ(pInternal->GetBits(&rc, static_cast<IMILBitmap *>(pBitmap), 0, 0), S_OK);
        pBitmap->Release();
        pInternal->Release();
        return dwPixel;
    }

    struct Played
    {
        TestServer::Server *pServer = nullptr;
        HostSink *pSink = nullptr;
        SceneWindow *pWindow = nullptr;
        CSlaveHWndRenderTarget *pTarget = nullptr;
        HRESULT hrRender = E_FAIL;
    };

    // One frame of the composition's render targets.
    HRESULT RenderFrame(Played &played)
    {
        bool fPresent = false;
        LONG mark = g_nCurrentStackCaptureIndex;
        HRESULT hr = played.pTarget->Render(&fPresent);
        if (SUCCEEDED(hr))
            hr = played.pTarget->Present();
        if (FAILED(hr))
            PrintTraces(mark);
        return hr;
    }

    bool Play(const Scene::Script &script, UINT flags, Played &played)
    {
        if (!LoadTestShaders())
            return false;
        played.pServer = new TestServer::Server();
        played.pSink = new HostSink(played.pServer);
        played.pWindow = new SceneWindow();
        Scene::Builder builder(played.pSink);
        HMIL_RESOURCE hRoot = builder.Visual(0);
        HMIL_RESOURCE hTarget = Scene::MakeTarget(played.pSink, played.pWindow->hwnd, script.clearColor, flags, hRoot);
        script.pfnBuild(builder, hRoot);
        played.pSink->Commit();
        played.pTarget = static_cast<CSlaveHWndRenderTarget *>(played.pServer->Table()->GetResource(hTarget, TYPE_DESKTOPRENDERTARGET));
        CHECK(played.pTarget != nullptr);
        if (!played.pTarget)
            return false;
        played.hrRender = RenderFrame(played);
        CHECK_EQ(played.hrRender, S_OK);
        if (FAILED(played.hrRender))
            printf("    scene %s\n", script.pszName);
        return SUCCEEDED(played.hrRender);
    }

    void Finish(Played &played)
    {
        delete played.pSink;
        delete played.pServer;
        delete played.pWindow;
    }

    void ExpectPixel(CSlaveHWndRenderTarget *pTarget, int x, int y, DWORD dwExpected, int tolerance = 2, int cBits = 32)
    {
        DWORD dwPixel = ReadPixel(pTarget, x, y);
        bool fClose = true;
        for (int shift = 0; shift < cBits; shift += 8)
        {
            int delta = static_cast<int>((dwPixel >> shift) & 0xFF) - static_cast<int>((dwExpected >> shift) & 0xFF);
            if (delta > tolerance || delta < -tolerance)
                fClose = false;
        }
        if (!fClose)
            printf("    pixel (%d, %d): 0x%08X, expected 0x%08X\n", x, y, dwPixel, dwExpected);
        CHECK(fClose);
    }

    const UINT c_flagsNoOcclusion = 0x08;
    const UINT c_flagsOcclusion = 0x08 | 0x10000;
}

TEST(Render_EveryScriptRenders)
{
    const UINT rgFlags[] = {c_flagsNoOcclusion, c_flagsOcclusion};
    for (UINT flags : rgFlags)
    {
        for (const Scene::Script &script : Scene::c_rgScripts)
        {
            Played played;
            printf("    %s\n", script.pszName);
            if (Play(script, flags, played) && script.pfnUpdate)
            {
                Scene::Builder builder(played.pSink);
                script.pfnUpdate(builder);
                played.pSink->Commit();
                CHECK_EQ(RenderFrame(played), S_OK);
            }
            Finish(played);
        }
    }
}

TEST(Render_RectanglesAndOffsets)
{
    Played played;
    if (Play(Scene::c_rgScripts[0], c_flagsNoOcclusion, played))
    {
        ExpectPixel(played.pTarget, 20, 20, 0xFFFF0000);        // the red rectangle
        ExpectPixel(played.pTarget, 300, 20, 0xFFFFFFFF);       // the clear colour
        ExpectPixel(played.pTarget, 160, 110, 0xFF0000FF);      // the child, at its offset
    }
    Finish(played);
}

TEST(Render_OpacityLayerAndClip)
{
    Played played;
    if (Play(Scene::c_rgScripts[1], c_flagsNoOcclusion, played))
    {
        // The original's colours on the VM (effects_8_0.bmp). A BitBlt of the screen has no alpha, so that only the
        // colour channels are compared: the opacity layers leave the target's alpha below 0xFF.
        ExpectPixel(played.pTarget, 30, 30, 0xFFBD667A, 2, 24);         // the visual at 0.5 over the band
        ExpectPixel(played.pTarget, 200, 60, 0xFFFFBC00, 2, 24);        // the clip keeps the orange inside it only
        ExpectPixel(played.pTarget, 300, 100, 0xFF7CCBF3, 2, 24);
    }
    Finish(played);
}

TEST(Render_DirtyRegionFollowsChanges)
{
    Played played;
    if (Play(Scene::c_rgScripts[8], c_flagsNoOcclusion, played))
    {
        ExpectPixel(played.pTarget, 50, 50, 0xFFFF0000);
        CDrawingContext *pContext = nullptr;
        pContext = played.pTarget->m_pDrawingContext;

        Scene::Builder builder(played.pSink);
        Scene::UpdateDirty(builder);
        played.pSink->Commit();
        CHECK_EQ(RenderFrame(played), S_OK);

        // Both the rectangle's old place and the new one, as one or two dirty rectangles short of the target.
        if (pContext)
        {
            CHECK(pContext->GetDirtyRectCount() >= 1);
            float rArea = 0.0f;
            for (UINT i = 0; i < pContext->GetDirtyRectCount(); i++)
            {
                const MilRectF &rc = pContext->GetDirtyRects()[i];
                rArea += (rc.right - rc.left) * (rc.bottom - rc.top);
            }
            printf("    %u dirty rects, area %f\n", pContext->GetDirtyRectCount(), rArea);
            CHECK(rArea < Scene::c_width * Scene::c_height);
        }
        ExpectPixel(played.pTarget, 50, 50, 0xFFBCBCBC, 3);
        ExpectPixel(played.pTarget, 130, 70, 0xFF00FF00);
    }
    Finish(played);
}

TEST(Render_OcclusionKeepsThePicture)
{
    Played withOcclusion, without;
    if (Play(Scene::c_rgScripts[9], c_flagsOcclusion, withOcclusion) && Play(Scene::c_rgScripts[9], c_flagsNoOcclusion, without))
    {
        for (int y = 5; y < Scene::c_height; y += 17)
        {
            for (int x = 5; x < Scene::c_width; x += 19)
                CHECK_EQ(ReadPixel(withOcclusion.pTarget, x, y), ReadPixel(without.pTarget, x, y));
        }
    }
    Finish(without);
    Finish(withOcclusion);
}

// PORT10: OpenDWM's primitive group as a visual's content (docs/dcomp-plan.md D2d), drawn by the Windows 7 pipeline:
// layer colours (sRGB) and the white of a primitive without a layer, each primitive under its matrix, a clip state
// that clips the states after it, and a state with a surface, which draws nothing until D2e. A clip state turned by its
// matrix clips exactly (D4): a square turned 45 degrees about (270, 60) leaves the corners of its bounds out.
namespace
{
    HANDLE s_hPrimitiveSection;
    UINT s_cbPrimitives;

    // A soft border mode on the scene's root, as XAML's roots set it (the d1-d3 tapes): primitives antialias their edges
    // as their edge flags say. Without one, borders are hard, as 10240's frames start (CMilVisual::UpdateEffectiveModes).
    void SoftBorders(Scene::ISink *pSink, HMIL_RESOURCE hVisual)
    {
        MILCMD_VISUAL_SETMODES modes = {MilCmdVisualSetModes, hVisual, MilVisualModeFlags::Border};
        modes.borderMode = MilVisualBorderMode::Soft;
        pSink->Send(&modes, sizeof(modes));
    }

    void BuildPrimitiveGroup(Scene::Builder &b, HMIL_RESOURCE hRoot)
    {
        Scene::ISink *pSink = b.Sink();
        SoftBorders(pSink, hRoot);
        HMIL_RESOURCE hSection = pSink->Create(TYPE_SHAREDSECTION);
        HMIL_RESOURCE hGroup = pSink->Create(TYPE_PRIMITIVEGROUP);
        MILCMD_SHAREDSECTION section = {MilCmdSharedSection, hSection, reinterpret_cast<UINT64>(s_hPrimitiveSection),
                                        8192};
        pSink->Send(&section, sizeof(section));
        MILCMD_PRIMITIVEGROUP_ADDPRIMITIVES add = {MilCmdPrimitiveGroupAddPrimitives, hGroup, hSection, s_cbPrimitives,
                                                   64};
        pSink->Send(&add, sizeof(add));
        MILCMD_PRIMITIVEGROUP_SETBOUNDSRECT bounds = {MilCmdPrimitiveGroupSetBoundsRect, hGroup, 0.0f, 0.0f,
                                                      static_cast<float>(Scene::c_width),
                                                      static_cast<float>(Scene::c_height)};
        pSink->Send(&bounds, sizeof(bounds));
        HMIL_RESOURCE hVisual = b.Visual(hRoot);
        MILCMD_VISUAL_HANDLE setContent = {MilCmdVisualSetContent, hVisual, hGroup};
        pSink->Send(&setContent, sizeof(setContent));
    }
}

TEST(Render_PrimitiveGroup)
{
    PrimitiveBufferBuilder buffer;
    const float red[4] = {1.0f, 0.0f, 0.0f, 1.0f};
    const float blue[4] = {0.2f, 0.4f, 0.6f, 1.0f};
    const float scaled[6] = {2.0f, 0.0f, 0.0f, 2.0f, 150.0f, 20.0f};
    const float clipAt[6] = {1.0f, 0.0f, 0.0f, 1.0f, 20.0f, 120.0f};
    buffer.State(1);
    buffer.Primitive(10.0f, 10.0f, 110.0f, 60.0f, PrimitiveBufferBuilder::c_identity, red);
    buffer.Primitive(0.0f, 0.0f, 50.0f, 40.0f, scaled, blue);           // (150, 20)-(250, 100)
    buffer.State(0, PrimitiveBuffer::c_stateClip);
    buffer.Primitive(0.0f, 0.0f, 60.0f, 60.0f, clipAt);                 // (20, 120)-(80, 180)
    buffer.State(0);
    buffer.Primitive(0.0f, 110.0f, 200.0f, 200.0f, PrimitiveBufferBuilder::c_identity);
    PrimitiveBuffer::DrawingState &surface = buffer.State(1);
    surface.iSurface = 0;
    buffer.header.cSurfaces = 1;
    buffer.Primitive(250.0f, 150.0f, 300.0f, 200.0f, PrimitiveBufferBuilder::c_identity, red);
    const float c_rHalfSqrt2 = 0.70710678f;
    const float turned[6] = {c_rHalfSqrt2, c_rHalfSqrt2, -c_rHalfSqrt2, c_rHalfSqrt2, 270.0f, 60.0f};
    buffer.State(0, PrimitiveBuffer::c_stateClip);
    buffer.Primitive(-20.0f, -20.0f, 20.0f, 20.0f, turned);             // a diamond, 28 from (270, 60) to its points
    buffer.State(0);
    buffer.Primitive(230.0f, 20.0f, 310.0f, 100.0f, PrimitiveBufferBuilder::c_identity);
    s_hPrimitiveSection = buffer.WriteSection(8192, 64, &s_cbPrimitives);
    CHECK(s_hPrimitiveSection != nullptr);

    const Scene::Script script = {"primitive group", Scene::Color(0, 0, 1), BuildPrimitiveGroup, nullptr};
    Played played;
    if (Play(script, c_flagsNoOcclusion, played))
    {
        ExpectPixel(played.pTarget, 60, 35, 0xFFFF0000);
        ExpectPixel(played.pTarget, 200, 60, 0xFF336699);
        ExpectPixel(played.pTarget, 50, 150, 0xFFFFFFFF);       // the white primitive inside the clip
        ExpectPixel(played.pTarget, 100, 150, 0xFF0000FF);      // and outside it
        ExpectPixel(played.pTarget, 275, 175, 0xFF0000FF);      // the surface's state (D2e)
        ExpectPixel(played.pTarget, 5, 5, 0xFF0000FF);
        ExpectPixel(played.pTarget, 270, 60, 0xFFFFFFFF);       // inside the diamond
        ExpectPixel(played.pTarget, 270, 36, 0xFFFFFFFF);
        ExpectPixel(played.pTarget, 292, 38, 0xFF0000FF);       // corners of its bounds
        ExpectPixel(played.pTarget, 292, 82, 0xFF0000FF);
    }
    Finish(played);
    CloseHandle(s_hPrimitiveSection);
}

// PORT10: a primitive group as a surface brush's surface, as 19041's CSurfaceBrush::GetBrushParameters (0x1800565B0)
// draws it (a virtual surface's tiles: EdgeHTML's pages, Search's results). The brush's source rectangle (100, 50)-(200,
// 100) of the group is the surface: stretched Uniform onto a 200 x 200 sprite at (20, 20), it is scaled by 2 and centred,
// at (20, 70)-(220, 170). What the group draws outside the rectangle is cut away, though it lies on the sprite.
namespace
{
    void BuildGroupSurfaceBrush(Scene::Builder &b, HMIL_RESOURCE hRoot)
    {
        Scene::ISink *pSink = b.Sink();
        HMIL_RESOURCE hSection = pSink->Create(TYPE_SHAREDSECTION);
        HMIL_RESOURCE hGroup = pSink->Create(TYPE_PRIMITIVEGROUP);
        MILCMD_SHAREDSECTION section = {MilCmdSharedSection, hSection, reinterpret_cast<UINT64>(s_hPrimitiveSection),
                                        8192};
        pSink->Send(&section, sizeof(section));
        MILCMD_PRIMITIVEGROUP_ADDPRIMITIVES add = {MilCmdPrimitiveGroupAddPrimitives, hGroup, hSection, s_cbPrimitives,
                                                   64};
        pSink->Send(&add, sizeof(add));
        MILCMD_PRIMITIVEGROUP_SETBOUNDSRECT bounds = {MilCmdPrimitiveGroupSetBoundsRect, hGroup, 0.0f, 0.0f, 300.0f,
                                                      200.0f};
        pSink->Send(&bounds, sizeof(bounds));
        HMIL_RESOURCE hBrush = pSink->Create(TYPE_SURFACEBRUSH);
        MILCMD_SURFACEBRUSH_SETSURFACE surface = {MilCmdSurfaceBrushSetSurface, hBrush, hGroup, {100, 50, 200, 100}};
        pSink->Send(&surface, sizeof(surface));
        MILCMD_SURFACEBRUSH_SETSTRETCH stretch = {MilCmdSurfaceBrushSetStretch, hBrush, MilCompositionStretch::Uniform};
        pSink->Send(&stretch, sizeof(stretch));
        HMIL_RESOURCE hVisual = b.Visual(hRoot, 20.0, 20.0);
        MILCMD_VISUAL_SETSIZE size = {MilCmdVisualSetSize, hVisual, 200.0, 200.0};
        pSink->Send(&size, sizeof(size));
        MILCMD_VISUAL_HANDLE content = {MilCmdVisualSetContent, hVisual, hBrush};
        pSink->Send(&content, sizeof(content));
    }
}

TEST(Render_PrimitiveGroupSurfaceBrush)
{
    PrimitiveBufferBuilder buffer;
    const float red[4] = {1.0f, 0.0f, 0.0f, 1.0f};
    buffer.State(1);
    buffer.Primitive(100.0f, 50.0f, 140.0f, 80.0f, PrimitiveBufferBuilder::c_identity, red);    // (20, 70)-(100, 130)
    buffer.State(0);
    buffer.Primitive(150.0f, 60.0f, 200.0f, 100.0f, PrimitiveBufferBuilder::c_identity);        // (120, 90)-(220, 170)
    buffer.Primitive(100.0f, 0.0f, 200.0f, 50.0f, PrimitiveBufferBuilder::c_identity);          // above the rectangle
    s_hPrimitiveSection = buffer.WriteSection(8192, 64, &s_cbPrimitives);
    CHECK(s_hPrimitiveSection != nullptr);

    const Scene::Script script = {"primitive group surface brush", Scene::Color(0, 0, 1), BuildGroupSurfaceBrush,
                                  nullptr};
    Played played;
    if (Play(script, c_flagsNoOcclusion, played))
    {
        ExpectPixel(played.pTarget, 60, 100, 0xFFFF0000);       // the red rectangle, scaled and moved
        ExpectPixel(played.pTarget, 110, 100, 0xFF0000FF);      // beside it
        ExpectPixel(played.pTarget, 170, 130, 0xFFFFFFFF);      // the white one
        ExpectPixel(played.pTarget, 60, 50, 0xFF0000FF);        // above the rectangle, on the sprite: cut away
        ExpectPixel(played.pTarget, 60, 190, 0xFF0000FF);       // below it
    }
    Finish(played);
    CloseHandle(s_hPrimitiveSection);
}

// PORT10: a composition surface (docs/dcomp-plan.md D2e) through the 10240 path, with dcomp's surface calls faked: a
// swap chain of one buffer, a texture of the desktop's device shared by NT handle, shown by one surface update. The
// surface is a visual's content, and the surface of a primitive group's state (stretched by the layer's surface matrix,
// at the layer's alpha). Before the update nothing is drawn; the update's dirty region is deleted.
namespace
{
    const UINT c_surfaceWidth = 40;
    const UINT c_surfaceHeight = 30;
    const DWORD c_surfaceColor = 0xFF20C040;
    HANDLE s_hSurfaceBuffer;            // the texture's NT handle
    HANDLE s_hSurfaceHandle;            // what the stream names the surface by (any handle of this process)
    HANDLE s_hSurfaceSection;
    UINT s_cbSurfacePrimitives;

    const DCompStream::SurfaceFormat &SurfaceFormat10240()
    {
        return DCompStream::ForBuild(10240)->surfaces;
    }

    HRESULT WINAPI FakeValidateSurface(HANDLE, LUID *pLuid)
    {
        pLuid->LowPart = 0x5EED;
        pLuid->HighPart = 0;
        return S_OK;
    }

    UINT64 s_surfaceAdapter;            // the LUID of s_hSurfaceBuffer's adapter, as the binding and updates name it

    HRESULT WINAPI FakeQueryBinding(HANDLE, UINT64 binding, void *pInfo)
    {
        const DCompStream::SurfaceFormat &f = SurfaceFormat10240();
        BYTE *pb = static_cast<BYTE *>(pInfo);
        memset(pb, 0, f.cbBinding);
        UINT type = f.bindingSwapChain, cBuffers = 1;
        memcpy(pb + f.ibBindingType, &type, sizeof(type));
        memcpy(pb + f.ibBuffers + f.ibSwapChainCount, &cBuffers, sizeof(cBuffers));
        memcpy(pb + f.ibBuffers + f.ibSwapChainBuffers + f.ibSwapChainBufferAdapter, &s_surfaceAdapter,
               sizeof(s_surfaceAdapter));
        return binding == 1 ? S_OK : E_INVALIDARG;
    }

    // dcomp #515: the fences released, {frame, LUID, binding, value} each.
    UINT64 s_rgReleasedFences[4][4];
    UINT s_cReleasedFences;

    HRESULT WINAPI FakeSignalGpuFenceInFrame(UINT64 frameId, LUID luid, UINT64 binding, UINT64 fence)
    {
        if (s_cReleasedFences < 4)
        {
            UINT64 *p = s_rgReleasedFences[s_cReleasedFences];
            p[0] = frameId;
            p[1] = luid.LowPart;
            p[2] = binding;
            p[3] = fence;
        }
        ++s_cReleasedFences;
        return S_OK;
    }

    HRESULT WINAPI FakeOpenSwapChainHandles(HANDLE, UINT64, void *pInfo)
    {
        const DCompStream::SurfaceFormat &f = SurfaceFormat10240();
        BYTE *pb = static_cast<BYTE *>(pInfo);
        memset(pb, 0, f.cbSwapChainHandles);
        HANDLE h = nullptr;
        if (!DuplicateHandle(GetCurrentProcess(), s_hSurfaceBuffer, GetCurrentProcess(), &h, 0, FALSE,
                             DUPLICATE_SAME_ACCESS))
            return E_FAIL;
        UINT cHandles = 1;
        memcpy(pb + f.ibSwapChainHandleCount, &cHandles, sizeof(cHandles));
        memcpy(pb + f.ibSwapChainHandles, &h, sizeof(h));
        return S_OK;
    }

    // A texture on the device DCompSurfaces opens buffers on (the composition's key, display 0), shared by NT handle as
    // a DirectComposition client shares its buffers: of one colour, or of c_surfaceWidth x c_surfaceHeight pixels.
    // s_surfaceAdapter names its adapter. pPixels are of `format`, cbPixel bytes each.
    HANDLE MakeSharedTexture(CComposition *pComposition, const void *pPixels = nullptr,
                             DXGI_FORMAT format = DXGI_FORMAT_B8G8R8A8_UNORM, UINT cbPixel = 4)
    {
        GUID key = {};
        memcpy(&key, &pComposition, sizeof(pComposition));
        const CDisplaySet *pSet = nullptr;
        const CDisplay *pDisplay = nullptr;
        CD3DDeviceLevel1 *pDevice = nullptr;
        ID3D11Device *pDevice11 = nullptr;
        ID3D11Texture2D *pTexture = nullptr;
        IDXGIResource1 *pResource = nullptr;
        HANDLE hShared = nullptr;
        CHECK_EQ(g_DisplayManager.GetCurrentDisplaySet(&pSet), S_OK);
        if (pSet && SUCCEEDED(pSet->GetDisplay(0, &pDisplay)))
        {
            LUID luid = pDisplay->GetLuid();
            memcpy(&s_surfaceAdapter, &luid, sizeof(luid));
            CD3DDeviceManager *pManager = CD3DDeviceManager::Get();
            CHECK_EQ(pManager->GetD3DDeviceCreationParams(key, nullptr, 0x10, luid, &pDevice), S_OK);
            CD3DDeviceManager::Release();
            pSet->Release();
        }
        if (pDevice)
        {
            pDevice->Enter();
            static DWORD s_rgPixels[c_surfaceWidth * c_surfaceHeight];
            for (DWORD &pixel : s_rgPixels)
                pixel = c_surfaceColor;
            D3D11_TEXTURE2D_DESC desc = {c_surfaceWidth, c_surfaceHeight, 1, 1, format, {1, 0},
                                         D3D11_USAGE_DEFAULT, D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET, 0,
                                         D3D11_RESOURCE_MISC_SHARED_NTHANDLE | D3D11_RESOURCE_MISC_SHARED};
            D3D11_SUBRESOURCE_DATA data = {pPixels ? pPixels : s_rgPixels, c_surfaceWidth * cbPixel, 0};
            CHECK_EQ(pDevice->GetD3DDeviceNoRef()->QueryInterface(__uuidof(ID3D11Device), (void **)&pDevice11), S_OK);
            if (pDevice11)
                CHECK_EQ(pDevice11->CreateTexture2D(&desc, &data, &pTexture), S_OK);
            if (pTexture)
                CHECK_EQ(pTexture->QueryInterface(__uuidof(IDXGIResource1), (void **)&pResource), S_OK);
            if (pResource)
                CHECK_EQ(pResource->CreateSharedHandle(nullptr, DXGI_SHARED_RESOURCE_READ | DXGI_SHARED_RESOURCE_WRITE,
                                                       nullptr, &hShared),
                         S_OK);
            pDevice->Leave();
        }
        if (pResource)
            pResource->Release();
        if (pTexture)
            pTexture->Release();
        if (pDevice11)
            pDevice11->Release();
        if (pDevice)
            pDevice->Release();
        if (pSet)
            pSet->Release();
        return hShared;
    }

    // The first display's adapter LUID, as a realization names an adapter.
    UINT64 DisplayAdapter()
    {
        UINT64 adapter = 0;
        const CDisplaySet *pSet = nullptr;
        const CDisplay *pDisplay = nullptr;
        if (SUCCEEDED(g_DisplayManager.GetCurrentDisplaySet(&pSet)) && SUCCEEDED(pSet->GetDisplay(0, &pDisplay)))
        {
            LUID luid = pDisplay->GetLuid();
            memcpy(&adapter, &luid, sizeof(adapter));
            pSet->Release();    // GetDisplay references the set
        }
        if (pSet)
            pSet->Release();
        return adapter;
    }

    HMIL_RESOURCE s_hSurfaceVisual;     // the visual whose content the surface is

    void BuildCompositionSurface(Scene::Builder &b, HMIL_RESOURCE hRoot)
    {
        Scene::ISink *pSink = b.Sink();
        HMIL_RESOURCE hBitmap = pSink->Create(TYPE_COMPOSITIONSURFACEBITMAP);
        MILCMD_COMPOSITIONSURFACEBITMAP bitmap = {MilCmdCompositionSurfaceBitmap, hBitmap,
                                                  reinterpret_cast<UINT64>(s_hSurfaceHandle), 0};
        pSink->Send(&bitmap, sizeof(bitmap));
        HMIL_RESOURCE hContent = b.Visual(hRoot, 20, 20);
        s_hSurfaceVisual = hContent;
        MILCMD_VISUAL_HANDLE setContent = {MilCmdVisualSetContent, hContent, hBitmap};
        pSink->Send(&setContent, sizeof(setContent));

        HMIL_RESOURCE hSection = pSink->Create(TYPE_SHAREDSECTION);
        HMIL_RESOURCE hGroup = pSink->Create(TYPE_PRIMITIVEGROUP);
        MILCMD_SHAREDSECTION section = {MilCmdSharedSection, hSection, reinterpret_cast<UINT64>(s_hSurfaceSection), 8192};
        pSink->Send(&section, sizeof(section));
        MILCMD_PRIMITIVEGROUP_ADDPRIMITIVES add = {MilCmdPrimitiveGroupAddPrimitives, hGroup, hSection,
                                                   s_cbSurfacePrimitives, 0};
        pSink->Send(&add, sizeof(add));
        MILCMD_PRIMITIVEGROUP_ADDSURFACERESOURCES surfaces = {MilCmdPrimitiveGroupAddSurfaceResources, hGroup, 1};
        UINT hSurface = hBitmap;
        pSink->Send(&surfaces, sizeof(surfaces), &hSurface, sizeof(hSurface));
        MILCMD_PRIMITIVEGROUP_SETBOUNDSRECT bounds = {MilCmdPrimitiveGroupSetBoundsRect, hGroup, 0.0f, 0.0f,
                                                      static_cast<float>(Scene::c_width),
                                                      static_cast<float>(Scene::c_height)};
        pSink->Send(&bounds, sizeof(bounds));
        HMIL_RESOURCE hVisual = b.Visual(hRoot);
        MILCMD_VISUAL_HANDLE setGroup = {MilCmdVisualSetContent, hVisual, hGroup};
        pSink->Send(&setGroup, sizeof(setGroup));
    }
}

TEST(Render_CompositionSurface)
{
    Platform::SetOsBuildForTests(Platform::c_build10240);
    void **ppValidate = Platform::SlotForTests("ValidateCompositionSurfaceHandle");
    void **ppQuery = Platform::SlotForTests("QueryCompositionSurfaceBinding");
    void **ppOpen = Platform::SlotForTests("OpenCompositionSurfaceSwapChainHandleInfo");
    CHECK(ppValidate && ppQuery && ppOpen);
    if (!ppValidate || !ppQuery || !ppOpen)
    {
        BindPlatformFakes();
        return;
    }
    *ppValidate = (void *)&FakeValidateSurface;
    *ppQuery = (void *)&FakeQueryBinding;
    *ppOpen = (void *)&FakeOpenSwapChainHandles;
    DCompSurfaces::Reset();

    // A surface state of two primitives: (0, 0)-(100, 50) at (150, 100), the surface stretched over it; and the same at
    // (150, 170) at alpha 0.5 over the blue clear colour.
    PrimitiveBufferBuilder buffer;
    buffer.header.cSurfaces = 1;
    PrimitiveBuffer::DrawingState &state = buffer.State(1);
    state.iSurface = 0;
    const float at[6] = {1.0f, 0.0f, 0.0f, 1.0f, 150.0f, 100.0f};
    const float below[6] = {1.0f, 0.0f, 0.0f, 1.0f, 150.0f, 170.0f};
    const float opaque[4] = {1.0f, 1.0f, 1.0f, 1.0f};
    const float half[4] = {1.0f, 1.0f, 1.0f, 0.5f};
    buffer.Primitive(0.0f, 0.0f, 100.0f, 50.0f, at, opaque);
    buffer.Primitive(0.0f, 0.0f, 100.0f, 50.0f, below, half);
    for (UINT i = 0; i < 2; ++i)
    {
        PrimitiveBuffer::Layer layer;
        BYTE *pbLayer = buffer.rgbPrimitives + i * 148 + sizeof(PrimitiveBuffer::Primitive);
        memcpy(&layer, pbLayer, sizeof(layer));
        layer.surface[0] = 1.0f / 100.0f;           // the primitive's space to 0..1
        layer.surface[3] = 1.0f / 50.0f;
        memcpy(pbLayer, &layer, sizeof(layer));
    }
    s_hSurfaceSection = buffer.WriteSection(8192, 0, &s_cbSurfacePrimitives);
    s_hSurfaceHandle = CreateEventW(nullptr, FALSE, FALSE, nullptr);

    const Scene::Script script = {"composition surface", Scene::Color(0, 0, 1), BuildCompositionSurface, nullptr};
    Played played;
    if (Play(script, c_flagsNoOcclusion, played))
    {
        ExpectPixel(played.pTarget, 30, 30, 0xFF0000FF);        // no buffer shown yet
        ExpectPixel(played.pTarget, 200, 125, 0xFF0000FF);

        s_hSurfaceBuffer = MakeSharedTexture(played.pServer->pComposition);
        CHECK(s_hSurfaceBuffer != nullptr);
        const DCompStream::SurfaceFormat &f = SurfaceFormat10240();
        BYTE record[264] = {};
        UINT luid = 0x5EED, alphaPremultiplied = 1, dxHandle = f.typeDxHandle;
        UINT64 binding = 1;
        memcpy(record + f.ibLuid, &luid, sizeof(luid));
        memcpy(record + f.ibBinding, &binding, sizeof(binding));
        memcpy(record + f.ibAttributes, &alphaPremultiplied, sizeof(alphaPremultiplied));
        memcpy(record + f.ibRealization, &dxHandle, sizeof(dxHandle));
        memcpy(record + f.ibRealization + f.ibRealizationAdapter, &s_surfaceAdapter, sizeof(s_surfaceAdapter));
        // Two updates, each with a dirty region: the second (the buffer already open) leaves no GDI object behind.
        for (UINT iUpdate = 0; iUpdate < 2; ++iUpdate)
        {
            DWORD cGdiObjects = GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS);
            HRGN hrgn = CreateRectRgn(0, 0, c_surfaceWidth, c_surfaceHeight);
            memcpy(record + f.ibDirtyRegion, &hrgn, sizeof(hrgn));
            DCompSurfaces::ProcessUpdates(played.pServer->pComposition, f, record, 1, 1);
            if (iUpdate)
                CHECK_EQ(GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS), cGdiObjects);
        }
        const DCompSurfaces::Counts &counts = DCompSurfaces::GetCounts();
        CHECK_EQ(counts.bindings, 1ull);
        CHECK_EQ(counts.buffersOpened, 1ull);
        CHECK_EQ(counts.failed, 0ull);

        CHECK_EQ(RenderFrame(played), S_OK);
        ExpectPixel(played.pTarget, 30, 30, c_surfaceColor);   // the content, at the visual's offset
        ExpectPixel(played.pTarget, 58, 48, c_surfaceColor);
        ExpectPixel(played.pTarget, 65, 55, 0xFF0000FF);        // past the buffer's size
        ExpectPixel(played.pTarget, 200, 125, c_surfaceColor);  // the group's stretched surface
        ExpectPixel(played.pTarget, 245, 145, c_surfaceColor);
        ExpectPixel(played.pTarget, 255, 125, 0xFF0000FF);
        ExpectPixel(played.pTarget, 200, 195, 0xFF10609F, 3);   // at alpha 0.5 over blue
    }
    Finish(played);
    DCompSurfaces::Reset();
    if (s_hSurfaceBuffer)
        CloseHandle(s_hSurfaceBuffer);
    CloseHandle(s_hSurfaceHandle);
    CloseHandle(s_hSurfaceSection);
    s_hSurfaceBuffer = nullptr;
    BindPlatformFakes();
}

// PORT10: 19041's composition surfaces (DComp19041.inl, docs/win10-19041-plan.md P3): win32u system calls taking the
// binding by address, 200-byte updates naming their buffer by index alone with no fence, 1040-byte bindings with a swap
// chain's realization type (an unsupported binding is not bound again on the next update), attributes active on a swap
// chain of more than one buffer, and EnsureShown deleting the dirty region the kernel's query opened.
namespace
{
    HANDLE s_hSurfaceBuffer2;
    const DWORD c_surfaceColor2 = 0xFFC08010;
    UINT s_cQuery19041;

    const DCompStream::SurfaceFormat &SurfaceFormat19041()
    {
        return *DCompStream::SurfacesForBuild(Platform::c_build19041);
    }

    HRESULT WINAPI FakeQueryBinding19041(HANDLE, const UINT64 *pBinding, void *pInfo)
    {
        ++s_cQuery19041;
        const DCompStream::SurfaceFormat &f = SurfaceFormat19041();
        BYTE *pb = static_cast<BYTE *>(pInfo);
        memset(pb, 0, f.cbBinding);
        if (!pBinding || (*pBinding != 1 && *pBinding != 2))
            return E_INVALIDARG;
        UINT type = f.bindingSwapChain, cBuffers = 2;
        UINT realType = *pBinding == 1 ? f.typeDxHandle : 4u;       // 4: unsupported (e.g. YUV)
        memcpy(pb + f.ibBindingType, &type, sizeof(type));
        memcpy(pb + f.ibBuffers + f.ibSwapChainType, &realType, sizeof(realType));
        memcpy(pb + f.ibBuffers + f.ibSwapChainCount, &cBuffers, sizeof(cBuffers));
        for (UINT i = 0; i < cBuffers; ++i)
            memcpy(pb + f.ibBuffers + f.ibSwapChainBuffers + f.cbSwapChainBuffer * i + f.ibSwapChainBufferAdapter,
                   &s_surfaceAdapter, sizeof(s_surfaceAdapter));
        return S_OK;
    }

    HRESULT WINAPI FakeOpenSwapChainHandles19041(HANDLE, const UINT64 *pBinding, void *pInfo)
    {
        if (!pBinding || *pBinding != 1)
            return E_INVALIDARG;
        const DCompStream::SurfaceFormat &f = SurfaceFormat19041();
        BYTE *pb = static_cast<BYTE *>(pInfo);
        memset(pb, 0, f.cbSwapChainHandles);
        HANDLE rgh[2] = {};
        if (!DuplicateHandle(GetCurrentProcess(), s_hSurfaceBuffer, GetCurrentProcess(), &rgh[0], 0, FALSE,
                             DUPLICATE_SAME_ACCESS) ||
            !DuplicateHandle(GetCurrentProcess(), s_hSurfaceBuffer2, GetCurrentProcess(), &rgh[1], 0, FALSE,
                             DUPLICATE_SAME_ACCESS))
        {
            if (rgh[0])
                CloseHandle(rgh[0]);
            return E_FAIL;
        }
        UINT cHandles = 2;
        memcpy(pb + f.ibSwapChainHandleCount, &cHandles, sizeof(cHandles));
        memcpy(pb + f.ibSwapChainHandles, rgh, sizeof(rgh));
        return S_OK;
    }

    HRESULT WINAPI FakeQueryRenderingRealization19041(HANDLE, void *pUpdate)
    {
        const DCompStream::SurfaceFormat &f = SurfaceFormat19041();
        BYTE *pb = static_cast<BYTE *>(pUpdate);
        memset(pb, 0, f.cbUpdate);
        UINT luid = 0x5EED, index = 1, alphaPremultiplied = 1;
        UINT64 binding = s_hSurfaceBuffer ? 1ull : 0ull;
        HRGN hrgn = CreateRectRgn(0, 0, c_surfaceWidth, c_surfaceHeight);
        memcpy(pb + f.ibLuid, &luid, sizeof(luid));
        memcpy(pb + f.ibBinding, &binding, sizeof(binding));
        memcpy(pb + f.ibUpdateIndex, &index, sizeof(index));
        memcpy(pb + f.ibDirtyRegion, &hrgn, sizeof(hrgn));
        memcpy(pb + f.ibAttributes, &alphaPremultiplied, sizeof(alphaPremultiplied));
        return S_OK;
    }
}

TEST(Render_CompositionSurface19041)
{
    Platform::SetOsBuildForTests(Platform::c_build19041);
    void **ppValidate = Platform::SlotForTests("NtValidateCompositionSurfaceHandle");
    void **ppQuery = Platform::SlotForTests("NtQueryCompositionSurfaceBinding");
    void **ppOpen = Platform::SlotForTests("NtOpenCompositionSurfaceSwapChainHandleInfo");
    void **ppRealization = Platform::SlotForTests("NtQueryCompositionSurfaceRenderingRealization");
    CHECK(ppValidate && ppQuery && ppOpen && ppRealization);
    if (!ppValidate || !ppQuery || !ppOpen || !ppRealization)
    {
        BindPlatformFakes();
        return;
    }
    *ppValidate = (void *)&FakeValidateSurface;
    *ppQuery = (void *)&FakeQueryBinding19041;
    *ppOpen = (void *)&FakeOpenSwapChainHandles19041;
    *ppRealization = (void *)&FakeQueryRenderingRealization19041;
    DCompSurfaces::Reset();
    s_cQuery19041 = 0;

    PrimitiveBufferBuilder buffer;
    s_hSurfaceSection = buffer.WriteSection(8192, 0, &s_cbSurfacePrimitives);
    s_hSurfaceHandle = CreateEventW(nullptr, FALSE, FALSE, nullptr);

    const Scene::Script script = {"composition surface 19041", Scene::Color(0, 0, 1), BuildCompositionSurface, nullptr};
    Played played;
    if (Play(script, c_flagsNoOcclusion, played))
    {
        static DWORD s_rgPixels2[c_surfaceWidth * c_surfaceHeight];
        for (DWORD &pixel : s_rgPixels2)
            pixel = c_surfaceColor2;
        s_hSurfaceBuffer = MakeSharedTexture(played.pServer->pComposition);
        s_hSurfaceBuffer2 = MakeSharedTexture(played.pServer->pComposition, s_rgPixels2);
        CHECK(s_hSurfaceBuffer && s_hSurfaceBuffer2);

        const DCompStream::SurfaceFormat &f = SurfaceFormat19041();
        CHECK_EQ(f.cbUpdate, 200u);
        BYTE record[200] = {};
        auto update = [&](UINT64 binding, UINT index, const int *pSourceRect, UINT rotation) {
            memset(record, 0, sizeof(record));
            UINT luid = 0x5EED, alphaPremultiplied = 1;
            HRGN hrgn = CreateRectRgn(0, 0, c_surfaceWidth, c_surfaceHeight);
            memcpy(record + f.ibLuid, &luid, sizeof(luid));
            memcpy(record + f.ibBinding, &binding, sizeof(binding));
            memcpy(record + f.ibUpdateIndex, &index, sizeof(index));
            memcpy(record + f.ibDirtyRegion, &hrgn, sizeof(hrgn));
            memcpy(record + f.ibAttributes, &alphaPremultiplied, sizeof(alphaPremultiplied));
            if (pSourceRect)
                memcpy(record + f.ibAttributes + f.ibSourceRect, pSourceRect, 16);
            if (rotation)
                memcpy(record + f.ibAttributes + f.ibRotation, &rotation, sizeof(rotation));
            DCompSurfaces::ProcessUpdates(played.pServer->pComposition, f, record, 1, 1);
        };

        // Binding 1, index 0 -> buffer 0 (green), then index 1 -> buffer 1 (orange), with no second bind and no leaked HRGN.
        update(1, 0, nullptr, 0);
        const DCompSurfaces::Counts &counts = DCompSurfaces::GetCounts();
        CHECK_EQ(counts.bindings, 1ull);
        CHECK_EQ(counts.buffersOpened, 2ull);
        CHECK_EQ(counts.failed, 0ull);
        CHECK_EQ(RenderFrame(played), S_OK);
        ExpectPixel(played.pTarget, 30, 30, c_surfaceColor);

        DWORD cGdi = GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS);
        const int rgSource[4] = {0, 0, 20, 15};
        update(1, 1, rgSource, 0);
        CHECK_EQ(GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS), cGdi);
        CHECK_EQ(counts.bindings, 1ull);
        CHECK_EQ(RenderFrame(played), S_OK);
        ExpectPixel(played.pTarget, 30, 28, c_surfaceColor2);   // inside cropped 20x15 at (20, 20)
        ExpectPixel(played.pTarget, 45, 28, 0xFF0000FF);        // outside cropped source rectangle

        // Unsupported swap chain (binding 2, non-DX realization type): bound once, not again on the next update.
        update(2, 0, nullptr, 0);
        CHECK_EQ(counts.bindings, 2ull);
        CHECK_EQ(counts.unsupported, 1ull);
        UINT cQueriesAfterFirst = s_cQuery19041;
        update(2, 1, nullptr, 0);
        CHECK_EQ(s_cQuery19041, cQueriesAfterFirst);
        CHECK_EQ(counts.bindings, 2ull);
        CHECK_EQ(RenderFrame(played), S_OK);
        ExpectPixel(played.pTarget, 30, 28, 0xFF0000FF);

        // EnsureShown: binding != 0 shows buffer 1 and deletes the dirty region the query opened.
        DCompSurfaces::Surface *pSurface = DCompSurfaces::Resolve(s_hSurfaceHandle);
        CHECK(pSurface != nullptr);
        if (pSurface)
        {
            update(0, 0, nullptr, 0);       // unbind so EnsureShown queries
            cGdi = GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS);
            DCompSurfaces::EnsureShown(pSurface, played.pServer->pComposition);
            CHECK_EQ(GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS), cGdi);
            CHECK(DCompSurfaces::GetBitmapNoRef(pSurface) != nullptr);
            CHECK_EQ(RenderFrame(played), S_OK);
            ExpectPixel(played.pTarget, 30, 30, c_surfaceColor2);
            DCompSurfaces::Release(pSurface);
        }
    }
    Finish(played);
    DCompSurfaces::Reset();
    if (s_hSurfaceBuffer2)
        CloseHandle(s_hSurfaceBuffer2);
    if (s_hSurfaceBuffer)
        CloseHandle(s_hSurfaceBuffer);
    CloseHandle(s_hSurfaceHandle);
    CloseHandle(s_hSurfaceSection);
    s_hSurfaceBuffer = nullptr;
    s_hSurfaceBuffer2 = nullptr;
    BindPlatformFakes();
}

namespace
{
    HMIL_RESOURCE s_hFlipExNode;
    HANDLE s_hFlipExCommandHandle;      // the command's handle to the surface, which dwmcore closes

    // A window node at the origin: the window (0, 0)-(120, 90), its client area (10, 20)-(110, 80), 100 x 60 over the
    // 40 x 30 buffer; the DX clip, which dwmredir keeps for a FlipEx window, all of the client area but its right 20
    // pixels. Then dwmredir's WINDOWNODE_SETCOMPOSITIONSURFACE.
    void BuildFlipExWindow(Scene::Builder &b, HMIL_RESOURCE hRoot)
    {
        Scene::ISink *pSink = b.Sink();
        HMIL_RESOURCE hNode = pSink->Create(TYPE_WINDOWNODE);
        s_hFlipExNode = hNode;
        MILCMD_WINDOWNODE_SETBOUNDS bounds = {MilCmdWindowNodeSetBounds, hNode, {0, 0, 120, 90}, {10, 20, 110, 80},
                                              {0, 0, 120, 90}};
        pSink->Send(&bounds, sizeof(bounds));
        HMIL_RESOURCE hClip = pSink->Create(TYPE_RECTANGLEGEOMETRY);
        MILCMD_RECTANGLEGEOMETRY rect = {MilCmdRectangleGeometry, hClip, {10.0, 20.0, 80.0, 60.0}, 0};
        pSink->Send(&rect, sizeof(rect));
        MILCMD_WINDOWNODE_SETDXCLIP clip = {MilCmdWindowNodeSetDxClip, hNode, hClip};
        pSink->Send(&clip, sizeof(clip));
        MILCMD_VISUAL_INSERTCHILDAT insert = {MilCmdVisualInsertChildAt, hRoot, hNode, 0};
        pSink->Send(&insert, sizeof(insert));
        MILCMD_WINDOWNODE_SETCOMPOSITIONSURFACE surface = {MilCmdWindowNodeSetCompositionSurface, hNode,
                                                           reinterpret_cast<UINT64>(s_hFlipExCommandHandle)};
        pSink->Send(&surface, sizeof(surface));
    }

    // The command's handle is the only inheritable one: another object may get its value once it is closed.
    bool IsCommandHandleOpen(HANDLE h)
    {
        DWORD flags = 0;
        return GetHandleInformation(h, &flags) && (flags & HANDLE_FLAG_INHERIT);
    }
}

// PORT10: OpenDWM's FlipEx content (docs/win10-plan.md §4, "Windowed DX content on 10240"): the window node shows the
// composition surface dwmredir names (WINDOWNODE_SETCOMPOSITIONSURFACE, the handle closed at once) once the surface shows
// a buffer, stretched over the client area, within the DX clip; a surface update redraws it; a clone shows it too; a
// handle of 0 unbinds it.
TEST(Render_WindowNodeFlipEx)
{
    Platform::SetOsBuildForTests(Platform::c_build10240);
    void **ppValidate = Platform::SlotForTests("ValidateCompositionSurfaceHandle");
    void **ppQuery = Platform::SlotForTests("QueryCompositionSurfaceBinding");
    void **ppOpen = Platform::SlotForTests("OpenCompositionSurfaceSwapChainHandleInfo");
    CHECK(ppValidate && ppQuery && ppOpen);
    if (!ppValidate || !ppQuery || !ppOpen)
    {
        BindPlatformFakes();
        return;
    }
    *ppValidate = (void *)&FakeValidateSurface;
    *ppQuery = (void *)&FakeQueryBinding;
    *ppOpen = (void *)&FakeOpenSwapChainHandles;
    DCompSurfaces::Reset();
    s_hSurfaceHandle = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    s_hFlipExCommandHandle = nullptr;
    DuplicateHandle(GetCurrentProcess(), s_hSurfaceHandle, GetCurrentProcess(), &s_hFlipExCommandHandle, 0, TRUE,
                    DUPLICATE_SAME_ACCESS);
    CHECK(IsCommandHandleOpen(s_hFlipExCommandHandle));

    const Scene::Script script = {"window node FlipEx", Scene::Color(0, 0, 1), BuildFlipExWindow, nullptr};
    Played played;
    if (Play(script, c_flagsNoOcclusion, played))
    {
        CHECK(!IsCommandHandleOpen(s_hFlipExCommandHandle));
        CWindowNode *pNode = static_cast<CWindowNode *>(played.pServer->Table()->GetResource(s_hFlipExNode,
                                                                                               TYPE_WINDOWNODE));
        CHECK(pNode && pNode->m_pPendingFlipExSurface && !pNode->m_pFlipExSurface);     // no buffer yet
        ExpectPixel(played.pTarget, 30, 40, 0xFF0000FF);

        s_hSurfaceBuffer = MakeSharedTexture(played.pServer->pComposition);
        CHECK(s_hSurfaceBuffer != nullptr);
        const DCompStream::SurfaceFormat &f = SurfaceFormat10240();
        BYTE record[264] = {};
        UINT luid = 0x5EED, dxHandle = f.typeDxHandle;
        UINT64 binding = 1;
        memcpy(record + f.ibLuid, &luid, sizeof(luid));
        memcpy(record + f.ibBinding, &binding, sizeof(binding));
        memcpy(record + f.ibRealization, &dxHandle, sizeof(dxHandle));
        memcpy(record + f.ibRealization + f.ibRealizationAdapter, &s_surfaceAdapter, sizeof(s_surfaceAdapter));
        DCompSurfaces::ProcessUpdates(played.pServer->pComposition, f, record, 1, 1);
        CHECK_EQ(DCompSurfaces::GetCounts().buffersOpened, 1ull);

        CHECK_EQ(RenderFrame(played), S_OK);
        CHECK(pNode && pNode->m_pFlipExSurface && !pNode->m_pPendingFlipExSurface);
        ExpectPixel(played.pTarget, 11, 21, c_surfaceColor);     // the client area's corners within the clip
        ExpectPixel(played.pTarget, 88, 78, c_surfaceColor);
        ExpectPixel(played.pTarget, 100, 50, 0xFF0000FF);        // the client area outside the clip
        ExpectPixel(played.pTarget, 5, 10, 0xFF0000FF);          // the window outside the client area
        ExpectPixel(played.pTarget, 130, 50, 0xFF0000FF);        // outside the window

        // At its node's opacity (a layered child window's), over the blue below.
        MILCMD_VISUAL_SETALPHA alpha = {MilCmdVisualSetAlpha, s_hFlipExNode, 0.0};
        played.pSink->Send(&alpha, sizeof(alpha), nullptr, 0);
        played.pSink->Commit();
        CHECK_EQ(RenderFrame(played), S_OK);
        ExpectPixel(played.pTarget, 30, 40, 0xFF0000FF);
        alpha.alpha = 0.5;
        played.pSink->Send(&alpha, sizeof(alpha), nullptr, 0);
        played.pSink->Commit();
        CHECK_EQ(RenderFrame(played), S_OK);
        for (int shift = 0; shift < 24; shift += 8)
        {
            const int blended = (((c_surfaceColor >> shift) & 0xFF) + ((0xFF0000FF >> shift) & 0xFF)) / 2;
            CHECK(abs(static_cast<int>((ReadPixel(played.pTarget, 30, 40) >> shift) & 0xFF) - blended) <= 2);
        }
        alpha.alpha = 1.0;
        played.pSink->Send(&alpha, sizeof(alpha), nullptr, 0);
        played.pSink->Commit();

        // A clone (for an animation) shows the same surface.
        if (pNode)
        {
            TestServer::Batch cloned;
            cloned.Create(100, TYPE_WINDOWNODE);
            MILCMD_WINDOWNODE_COPYCOMPOSITOROWNEDRESOURCES copy = {MilCmdWindowNodeCopyCompositorOwnedResources, 100,
                                                                   s_hFlipExNode};
            cloned.Add(&copy, sizeof(copy));
            CHECK_EQ(cloned.Submit(*played.pServer), S_OK);
            CWindowNode *pClone = static_cast<CWindowNode *>(played.pServer->Table()->GetResource(100, TYPE_WINDOWNODE));
            CHECK(pClone && pClone->m_pFlipExSurface == pNode->m_pFlipExSurface);
        }

        // The same surface bound again under another handle (Media Player's renderer binds each of its swap chains in
        // turn): the node's kept bitmap, shown on, its buffer still open.
        HANDLE hAgain = nullptr;
        DuplicateHandle(GetCurrentProcess(), s_hSurfaceHandle, GetCurrentProcess(), &hAgain, 0, TRUE,
                        DUPLICATE_SAME_ACCESS);
        CMilCompositionSurfaceBitmapDuce *pShown = pNode ? pNode->m_pFlipExSurface : nullptr;
        MILCMD_WINDOWNODE_SETCOMPOSITIONSURFACE again = {MilCmdWindowNodeSetCompositionSurface, s_hFlipExNode,
                                                         reinterpret_cast<UINT64>(hAgain)};
        played.pSink->Send(&again, sizeof(again), nullptr, 0);
        played.pSink->Commit();
        CHECK(!IsCommandHandleOpen(hAgain));
        CHECK(pNode && pNode->m_pFlipExSurface == pShown && !pNode->m_pPendingFlipExSurface);
        CHECK_EQ(DCompSurfaces::GetCounts().buffersOpened, 1ull);

        // 0 unbinds: the client area shows what is below again.
        MILCMD_WINDOWNODE_SETCOMPOSITIONSURFACE unbind = {MilCmdWindowNodeSetCompositionSurface, s_hFlipExNode, 0};
        played.pSink->Send(&unbind, sizeof(unbind), nullptr, 0);
        played.pSink->Commit();
        CHECK(pNode && !pNode->m_pFlipExSurface && !pNode->m_pPendingFlipExSurface);
        CHECK_EQ(RenderFrame(played), S_OK);
        ExpectPixel(played.pTarget, 30, 40, 0xFF0000FF);
    }
    Finish(played);
    DCompSurfaces::Reset();
    if (s_hSurfaceBuffer)
        CloseHandle(s_hSurfaceBuffer);
    CloseHandle(s_hSurfaceHandle);
    s_hSurfaceBuffer = nullptr;
    BindPlatformFakes();
}

namespace
{
    HMIL_RESOURCE s_hDragRoot;
    HMIL_RESOURCE s_hDragNode;
    HMIL_RESOURCE s_hDragTop;
    HMIL_RESOURCE s_hDragTitle;
    HMIL_RESOURCE s_hDragInteraction;
    HANDLE s_hDragSink;
    HWND s_hwndDragSink;
    HANDLE s_hDragSection;
    UINT s_cbDragPrimitives;

    void SetInteraction(Scene::ISink *pSink, HMIL_RESOURCE hVisual, HMIL_RESOURCE hInteraction)
    {
        MILCMD_VISUAL_SETINTERACTION cmd = {MilCmdVisualSetInteraction, hVisual, hInteraction};
        pSink->Send(&cmd, sizeof(cmd));
    }

    // ApplicationFrameHost's window (0, 0)-(200, 150) over its application's: the frame's window node, a child window's
    // node with its content all over it, and over them, clipped at 120, the title, a drag region to s_hwndDragSink: a
    // transparent bar (0, 0)-(150, 30) and content (0, 0)-(50, 15) scaled by 2 at (0, 100); a caption button
    // (160, 0)-(200, 30) over the title; over all of them a primitive group (0, 0)-(200, 30) from s_hDragSection, and an
    // opaque bar (0, 0)-(200, 30) in a visual at opacity 0, as ApplicationFrameHost draws its title bar.
    void BuildDragWindow(Scene::Builder &b, HMIL_RESOURCE hRoot)
    {
        Scene::ISink *pSink = b.Sink();
        s_hDragRoot = hRoot;
        s_hDragNode = pSink->Create(TYPE_WINDOWNODE);
        MILCMD_WINDOWNODE_SETBOUNDS bounds = {MilCmdWindowNodeSetBounds, s_hDragNode, {0, 0, 200, 150},
                                              {0, 0, 200, 150}, {0, 0, 200, 150}};
        pSink->Send(&bounds, sizeof(bounds));
        b.Insert(hRoot, s_hDragNode);

        HMIL_RESOURCE hChild = pSink->Create(TYPE_WINDOWNODE);
        MILCMD_WINDOWNODE_SETBOUNDS childBounds = {MilCmdWindowNodeSetBounds, hChild, {0, 0, 200, 150},
                                                   {0, 0, 200, 150}, {0, 0, 200, 150}};
        pSink->Send(&childBounds, sizeof(childBounds));
        b.Insert(s_hDragNode, hChild);
        HMIL_RESOURCE hContent = b.Visual(hChild);
        Scene::RenderData content;
        content.DrawRectangle(Scene::Rect(0, 0, 200, 150), b.Solid(Scene::Color(1, 1, 1)));
        b.Content(hContent, content);

        s_hDragTop = b.Visual(s_hDragNode);
        b.Clip(s_hDragTop, b.RectGeometry(Scene::Rect(0, 0, 200, 120)));
        s_hDragTitle = b.Visual(s_hDragTop);
        HMIL_RESOURCE hBar = b.Visual(s_hDragTitle);
        Scene::RenderData bar;
        bar.DrawRectangle(Scene::Rect(0, 0, 150, 30), b.Solid(Scene::Color(0, 1, 0, 0)));
        b.Content(hBar, bar);
        HMIL_RESOURCE hText = b.Visual(s_hDragTitle, 0, 100);
        b.Transform(hText, b.Matrix(2, 0, 0, 2, 0, 0));
        Scene::RenderData text;
        text.DrawRectangle(Scene::Rect(0, 0, 50, 15), b.Solid(Scene::Color(0, 0, 1)));
        b.Content(hText, text);

        HMIL_RESOURCE hButton = b.Visual(s_hDragTop, 160, 0);
        Scene::RenderData button;
        button.DrawRectangle(Scene::Rect(0, 0, 40, 30), b.Solid(Scene::Color(1, 0, 0)));
        b.Content(hButton, button);

        HMIL_RESOURCE hSection = pSink->Create(TYPE_SHAREDSECTION);
        HMIL_RESOURCE hGroup = pSink->Create(TYPE_PRIMITIVEGROUP);
        MILCMD_SHAREDSECTION section = {MilCmdSharedSection, hSection, reinterpret_cast<UINT64>(s_hDragSection), 4096};
        pSink->Send(&section, sizeof(section));
        MILCMD_PRIMITIVEGROUP_ADDPRIMITIVES add = {MilCmdPrimitiveGroupAddPrimitives, hGroup, hSection,
                                                   s_cbDragPrimitives, 0};
        pSink->Send(&add, sizeof(add));
        MILCMD_PRIMITIVEGROUP_SETBOUNDSRECT groupBounds = {MilCmdPrimitiveGroupSetBoundsRect, hGroup, 0.0f, 0.0f, 200.0f,
                                                           30.0f};
        pSink->Send(&groupBounds, sizeof(groupBounds));
        HMIL_RESOURCE hOverlay = b.Visual(s_hDragTop);
        MILCMD_VISUAL_HANDLE setContent = {MilCmdVisualSetContent, hOverlay, hGroup};
        pSink->Send(&setContent, sizeof(setContent));
        HMIL_RESOURCE hFaded = b.Visual(s_hDragTop);
        b.Alpha(hFaded, 0.0);
        HMIL_RESOURCE hFadedBar = b.Visual(hFaded);
        Scene::RenderData fadedBar;
        fadedBar.DrawRectangle(Scene::Rect(0, 0, 200, 30), b.Solid(Scene::Color(1, 1, 0)));
        b.Content(hFadedBar, fadedBar);

        s_hDragInteraction = pSink->Create(TYPE_INTERACTION);
        MILCMD_INTERACTION_SETINPUTSINK sink = {MilCmdInteractionSetInputSink, s_hDragInteraction,
                                                reinterpret_cast<UINT64>(s_hDragSink),
                                                reinterpret_cast<UINT64>(s_hwndDragSink)};
        pSink->Send(&sink, sizeof(sink));
        MILCMD_INTERACTION_SETMOUSECONFIGURATION config = {MilCmdInteractionSetMouseConfiguration, s_hDragInteraction,
                                                           MilInteractionMouse::ButtonDown};
        pSink->Send(&config, sizeof(config));
        SetInteraction(pSink, s_hDragTitle, s_hDragInteraction);
    }

    // The tracker listens to the interaction, which takes touch along both axes and the wheel along y.
    void SendInteractionSource(Scene::ISink *pSink, HMIL_RESOURCE hTracker, HMIL_RESOURCE hInteraction)
    {
        const UINT rgInputs[][2] = {
            {MilInteractionInput::Touch, MilInteractionInput::PositionX | MilInteractionInput::PositionY},
            {MilInteractionInput::MouseWheel, MilInteractionInput::PositionY}};
        for (const UINT (&input)[2] : rgInputs)
        {
            MILCMD_INTERACTION_SETPOINTERCONFIGURATION set = {MilCmdInteractionSetPointerConfiguration, hInteraction,
                                                              input[0], 0, input[1]};
            pSink->Send(&set, sizeof(set), nullptr, 0);
        }
        MILCMD_INTERACTIONTRACKER_SETSOURCES sources = {MilCmdInteractionTrackerSetSources, hTracker, 1};
        MilInteractionTrackerSource source = {pSink->Create(TYPE_INTERACTIONSOURCE), hInteraction};
        pSink->Send(&sources, sizeof(sources), &source, sizeof(source));
    }

    // win32k's NtUpdateInputSinkTransforms: each entry is the sink, a parent sink and the 4x4 transform (80 bytes).
    UINT s_cSinkUpdates;
    float s_rgSinkTransform[16];
    LONG WINAPI FakeUpdateInputSinkTransforms(const BYTE *pTransforms, UINT cTransforms)
    {
        CHECK_EQ(cTransforms, 1u);
        HANDLE hSink;
        memcpy(&hSink, pTransforms, sizeof(hSink));
        CHECK(hSink != nullptr && hSink != s_hDragSink);        // the interaction's own duplicate
        memcpy(s_rgSinkTransform, pTransforms + 16, sizeof(s_rgSinkTransform));
        ++s_cSinkUpdates;
        return 0;
    }

    // hwndTop, when a button going down at (x, y) over it goes to a region, or with fButtonDown false the rest of the mouse;
    // nullptr: win32k's own hit test. The region's sink comes as a duplicate. *px, *py: (x, y) in its visual's space.
    HWND DragHit(HWND hwndTop, LONG x, LONG y, BOOL fButtonDown = TRUE, float *px = nullptr, float *py = nullptr)
    {
        POINT pt = {x, y};
        MilInputTarget target;
        BOOL fHit = MilInput_HitTestMouse(hwndTop, pt, fButtonDown, &target);
        CHECK(target.hwnd == (fHit ? hwndTop : nullptr));
        CHECK(fHit == (target.hSink != nullptr));
        if (px)
        {
            // No transform of the scene turns or shears.
            const float *m = target.rgTransform;
            *px = fHit ? (x - m[12]) / m[0] : -1.0f;
            *py = fHit ? (y - m[13]) / m[5] : -1.0f;
        }
        if (target.hSink)
        {
            CHECK(target.hSink != s_hDragSink);
            CloseHandle(target.hSink);
        }
        return target.hwnd;
    }
}

// PORT10: DirectComposition's drag regions (platform/DragRegions.h): a button going down on a visual under a drag
// interaction, transparent content too, goes to its sink, over the window's child windows, through visuals at
// opacity 0 and through a primitive group where it has no hit-test shapes, unless other content is in front there;
// elsewhere, or over another top-level window, win32k hit-tests as before. The snapshot follows the tree after a
// presented frame or a change of an interaction, and goes with the interaction's sink.
TEST(Render_DragRegions)
{
    DragRegions::Reset();
    SceneWindow frameWindow;
    HWND hwndSinkWindow = CreateWindowExW(0, L"STATIC", L"", WS_CHILD, 0, 0, 10, 10, frameWindow.hwnd, nullptr,
                                          GetModuleHandleW(nullptr), nullptr);
    CHECK(hwndSinkWindow != nullptr);
    s_hwndDragSink = hwndSinkWindow;
    s_hDragSink = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    const HWND hwndFrame = frameWindow.hwnd;

    // The primitive group over the title: hit by its hit-test records and the primitives of the states that count.
    PrimitiveBufferBuilder buffer;
    const float c_translate120[6] = {1.0f, 0.0f, 0.0f, 1.0f, 120.0f, 0.0f};
    const float c_translate140[6] = {1.0f, 0.0f, 0.0f, 1.0f, 140.0f, 0.0f};
    const float c_translate60[6] = {1.0f, 0.0f, 0.0f, 1.0f, 60.0f, 20.0f};
    buffer.State(0, 0x02);                                                      // not hit
    buffer.Primitive(0.0f, 0.0f, 200.0f, 30.0f, PrimitiveBufferBuilder::c_identity);
    buffer.State(0);
    buffer.Primitive(0.0f, 0.0f, 10.0f, 10.0f, c_translate120);                 // (120, 0)-(130, 10)
    buffer.State(0, 0x20);                                                      // hit, and the next state not
    buffer.Primitive(0.0f, 0.0f, 5.0f, 5.0f, c_translate140);                   // (140, 0)-(145, 5)
    buffer.State(0);
    buffer.Primitive(0.0f, 0.0f, 200.0f, 30.0f, PrimitiveBufferBuilder::c_identity);
    buffer.HitTestRecord(90.0f, 0.0f, 100.0f, 30.0f);
    buffer.HitTestRecord(0.0f, 0.0f, 10.0f, 10.0f, c_translate60);              // (60, 20)-(70, 30)
    s_hDragSection = buffer.WriteSection(4096, 0, &s_cbDragPrimitives);
    CHECK(s_hDragSection != nullptr);
    const HWND hwndOther = reinterpret_cast<HWND>(static_cast<ULONG_PTR>(0x4003));

    Platform::SetOsBuildForTests(Platform::c_build19041);
    void **ppUpdate = Platform::SlotForTests("NtUpdateInputSinkTransforms");
    CHECK(ppUpdate != nullptr);
    if (ppUpdate)
        *ppUpdate = reinterpret_cast<void *>(&FakeUpdateInputSinkTransforms);
    s_cSinkUpdates = 0;

    const Scene::Script script = {"drag regions", Scene::Color(0, 0, 0), BuildDragWindow, nullptr};
    Played played;
    if (Play(script, c_flagsNoOcclusion, played))
    {
        CComposition *pComposition = played.pServer->pComposition;
        DragRegions::Update(pComposition, true);
        CHECK_EQ(DragRegions::GetGroupCountForTests(), 1u);
        CHECK_EQ(s_cSinkUpdates, 1u);                           // win32k hears where the sink is, once
        CHECK_EQ(s_rgSinkTransform[0], 1.0f);
        CHECK_EQ(s_rgSinkTransform[13], 0.0f);
        DragRegions::Update(pComposition, true);
        CHECK_EQ(s_cSinkUpdates, 1u);

        CHECK(DragHit(hwndFrame, 50, 10) == hwndFrame);    // the transparent bar, under the group and opacity 0
        CHECK(!DragHit(hwndFrame, 95, 10));                     // the group's hit-test records
        CHECK(!DragHit(hwndFrame, 65, 25));
        CHECK(DragHit(hwndFrame, 75, 25) == hwndFrame);
        CHECK(!DragHit(hwndFrame, 125, 5));                     // its primitives that count
        CHECK(DragHit(hwndFrame, 125, 15) == hwndFrame);
        CHECK(!DragHit(hwndFrame, 142, 2));
        CHECK(DragHit(hwndFrame, 142, 12) == hwndFrame);
        CHECK(!DragHit(hwndFrame, 180, 10));                    // the caption button, over the title
        CHECK(!DragHit(hwndFrame, 155, 10));                    // the child window's content
        CHECK(DragHit(hwndFrame, 50, 110) == hwndFrame);   // the scaled content
        CHECK(DragHit(hwndFrame, 99, 101) == hwndFrame);
        CHECK(!DragHit(hwndFrame, 101, 110));
        CHECK(!DragHit(hwndFrame, 50, 125));                    // clipped
        CHECK(!DragHit(hwndFrame, 50, 60));
        CHECK(!DragHit(hwndFrame, 250, 10));                    // outside the window
        CHECK(!DragHit(hwndOther, 50, 10));                     // another top-level window
        CHECK(!DragHit(hwndSinkWindow, 50, 10));                // not a top-level window
        CHECK(!DragHit(nullptr, 50, 10));

        // Moved down 40: the snapshot follows the next presented frame, not before.
        Scene::Builder b(played.pSink);
        b.Offset(s_hDragTop, 0, 40);
        played.pSink->Commit();
        CHECK_EQ(RenderFrame(played), S_OK);
        DragRegions::Update(pComposition, false);
        CHECK(DragHit(hwndFrame, 50, 10) == hwndFrame);
        DragRegions::Update(pComposition, true);
        CHECK(!DragHit(hwndFrame, 50, 10));
        float x, y;
        CHECK(DragHit(hwndFrame, 50, 50, TRUE, &x, &y) == hwndFrame);
        CHECK_EQ(x, 50.0f);
        CHECK_EQ(y, 10.0f);

        CHECK_EQ(s_cSinkUpdates, 2u);
        CHECK_EQ(s_rgSinkTransform[12], 0.0f);
        CHECK_EQ(s_rgSinkTransform[13], 40.0f);

        // A drag region takes no moves; an interaction with the whole mouse does, in its visual's space. The window moved:
        // that space follows, without a walk of its tree.
        CHECK(!DragHit(hwndFrame, 50, 50, FALSE));
        MILCMD_INTERACTION_SETMOUSECONFIGURATION config = {MilCmdInteractionSetMouseConfiguration, s_hDragInteraction,
                                                           0xCFFFFFFF};
        played.pSink->Send(&config, sizeof(config), nullptr, 0);
        played.pSink->Commit();
        DragRegions::Update(pComposition, false);
        CHECK(DragHit(hwndFrame, 50, 50, FALSE, &x, &y) == hwndFrame);
        CHECK_EQ(x, 50.0f);
        CHECK_EQ(y, 10.0f);
        CHECK(!DragHit(hwndFrame, 180, 50, FALSE));             // the caption button in front
        b.Offset(s_hDragRoot, 30, 5);
        played.pSink->Commit();
        CHECK_EQ(RenderFrame(played), S_OK);
        DragRegions::Update(pComposition, true);
        CHECK(DragHit(hwndFrame, 50, 50, FALSE, &x, &y) == hwndFrame);
        CHECK_EQ(x, 20.0f);
        CHECK_EQ(y, 5.0f);
        CHECK_EQ(s_cSinkUpdates, 3u);
        CHECK_EQ(s_rgSinkTransform[12], 30.0f);
        CHECK_EQ(s_rgSinkTransform[13], 45.0f);
        b.Offset(s_hDragRoot, 0, 0);
        played.pSink->Commit();
        CHECK_EQ(RenderFrame(played), S_OK);
        DragRegions::Update(pComposition, true);

        // A hover pointer source on the title: it hears the pointer where the title, or a gap in it, is in front, in the
        // title's space, and keeps the last point elsewhere.
        HMIL_RESOURCE hHover = played.pSink->Create(TYPE_HOVERPOINTERSOURCE);
        MILCMD_INTERACTION_SETHOVERSOURCE setHover = {MilCmdInteractionSetHoverSource, s_hDragInteraction, hHover};
        played.pSink->Send(&setHover, sizeof(setHover), nullptr, 0);
        played.pSink->Commit();
        DragRegions::Update(pComposition, false);
        const CMilHoverPointerSourceDuce *pHover = static_cast<CMilHoverPointerSourceDuce *>(
            played.pServer->Table()->GetResource(hHover, TYPE_HOVERPOINTERSOURCE));
        const struct
        {
            HWND hwnd;
            POINT pt;
            float x, y;
        } rgHovers[] = {
            {hwndFrame, {50, 50}, 50.0f, 10.0f},        // the transparent bar
            {hwndFrame, {95, 50}, 50.0f, 10.0f},        // the primitive group in front of it
            {hwndFrame, {180, 52}, 50.0f, 10.0f},       // the caption button
            {hwndFrame, {75, 100}, 75.0f, 60.0f},       // between the bar and the text
            {hwndFrame, {20, 145}, 20.0f, 105.0f},      // the scaled text
            {hwndFrame, {10, 20}, 20.0f, 105.0f},       // outside the title
            {hwndOther, {60, 50}, 20.0f, 105.0f},       // another window in front
            {nullptr, {60, 50}, 20.0f, 105.0f},
        };
        CHECK(pHover != nullptr);
        for (UINT i = 0; pHover && i < ARRAYSIZE(rgHovers); ++i)
        {
            DragRegions::HitTestHover(rgHovers[i].hwnd, rgHovers[i].pt);
            float rgPoint[2];
            pHover->GetPoint()->Get(rgPoint);
            CHECK_EQ(rgPoint[0], rgHovers[i].x);
            CHECK_EQ(rgPoint[1], rgHovers[i].y);
        }

        // A tracker that listens to it, moved by touch along both axes and by the wheel up and down: the interaction
        // takes these where the title is in front. Its mouse flags give the wheel's other directions to the sink's window,
        // unnamed, if they have 0x8000; else the rest is the window's.
        HMIL_RESOURCE hTracker = played.pSink->Create(TYPE_INTERACTIONTRACKER);
        SendInteractionSource(played.pSink, hTracker, s_hDragInteraction);
        played.pSink->Commit();
        DragRegions::Update(pComposition, false);
        const struct
        {
            POINT pt;
            DWORD pointerType, attributes;      // of win32k's request (udwm's platform/MitHitTest.h)
            bool fTaken, fSink;
        } rgInputs[] = {
            {{50, 50}, 2, 0, true},             // touch, on the transparent bar
            {{180, 52}, 2, 0, false},           // the caption button in front
            {{250, 50}, 2, 0, false},           // outside
            {{50, 50}, 4, 0, false},            // the mouse
            {{50, 50}, 3, 0, false},            // a pen: no interaction asks for it
            {{50, 50}, 4, 0x1, true},           // the wheel, down
            {{50, 50}, 4, 0x3, true},           // up
            {{50, 50}, 4, 0x5, false, true},    // sideways
            {{50, 50}, 4, 0x101, false, true},  // with Ctrl: a scale
            {{180, 52}, 4, 0x5, false},         // sideways, the caption button in front
        };
        const UINT rgMouseFlags[] = {0xCFFFFFFF, 0xCFFF7FFF};
        for (const UINT mouseFlags : rgMouseFlags)
        {
            config.flags = mouseFlags;
            played.pSink->Send(&config, sizeof(config), nullptr, 0);
            played.pSink->Commit();
            DragRegions::Update(pComposition, false);
            for (const auto &input : rgInputs)
            {
                MilInputTarget target;
                const bool fHit = DragRegions::HitTestInteraction(hwndFrame, input.pt, input.pointerType,
                                                                  input.attributes, &target);
                const bool fExpected = input.fTaken || (input.fSink && mouseFlags == 0xCFFFFFFF);
                CHECK_EQ(fHit, fExpected);
                CHECK_EQ(target.hwnd == hwndFrame, fExpected);
                CHECK_EQ(target.id != 0, input.fTaken);
                CHECK_EQ(target.hSink != nullptr, fExpected);
                CHECK_EQ(target.rgTransform[13], fExpected ? 40.0f : 0.0f);
                if (target.hSink)
                    CloseHandle(target.hSink);
            }
        }
        MILCMD_INTERACTIONTRACKER_SETSOURCES none = {MilCmdInteractionTrackerSetSources, hTracker, 0};
        played.pSink->Send(&none, sizeof(none), nullptr, 0);

        // Without a tracker a contact goes to the sink's window, unnamed, as Search's page needs it: when the sink has a
        // queue for it (a drag region's has not) and the interaction is configured for it, which it is for touch only.
        for (UINT queues = 0; queues < 4; ++queues)
        {
            const bool fTouch = (queues & 1) != 0;
            MILCMD_INTERACTION_SETINPUTSINK sink = {MilCmdInteractionSetInputSink, s_hDragInteraction,
                                                    reinterpret_cast<UINT64>(s_hDragSink),
                                                    reinterpret_cast<UINT64>(s_hwndDragSink)};
            sink.pointerQueues = (fTouch ? 1 << MilInteractionInput::Touch : 0) |
                                 (queues & 2 ? 1 << MilInteractionInput::Pen : 0);
            played.pSink->Send(&sink, sizeof(sink), nullptr, 0);
            played.pSink->Commit();
            DragRegions::Update(pComposition, false);
            const struct
            {
                POINT pt;
                DWORD pointerType;
                bool fExpected;
            } rgContacts[] = {
                {{50, 50}, 2, fTouch},
                {{180, 52}, 2, false},          // the caption button in front
                {{250, 50}, 2, false},          // outside
                {{50, 50}, 3, false},
            };
            for (const auto &contact : rgContacts)
            {
                MilInputTarget target;
                CHECK_EQ(DragRegions::HitTestInteraction(hwndFrame, contact.pt, contact.pointerType, 0, &target),
                         contact.fExpected);
                CHECK_EQ(target.hwnd == hwndFrame, contact.fExpected);
                CHECK_EQ(target.id, 0u);
                CHECK_EQ(target.hSink != nullptr, contact.fExpected);
                CHECK_EQ(target.rgTransform[13], contact.fExpected ? 40.0f : 0.0f);
                if (target.hSink)
                    CloseHandle(target.hSink);
            }
        }

        // As many interactions as there are count: the title's last, after 100 more without a visual, then with one each.
        HMIL_RESOURCE hLast = 0;
        HMIL_RESOURCE rgOthers[100];
        for (UINT i = 0; i <= ARRAYSIZE(rgOthers); ++i)
        {
            hLast = played.pSink->Create(TYPE_INTERACTION);
            if (i < ARRAYSIZE(rgOthers))
                rgOthers[i] = hLast;
            MILCMD_INTERACTION_SETINPUTSINK sink = {MilCmdInteractionSetInputSink, hLast,
                                                    reinterpret_cast<UINT64>(s_hDragSink),
                                                    reinterpret_cast<UINT64>(s_hwndDragSink)};
            played.pSink->Send(&sink, sizeof(sink), nullptr, 0);
            config.handle = hLast;
            config.flags = 0xCFFFFFFF;
            played.pSink->Send(&config, sizeof(config), nullptr, 0);
        }
        SetInteraction(played.pSink, s_hDragTitle, hLast);
        played.pSink->Commit();
        DragRegions::Update(pComposition, false);
        CHECK(DragHit(hwndFrame, 50, 50, FALSE) == hwndFrame);
        for (HMIL_RESOURCE hOther : rgOthers)
            SetInteraction(played.pSink, played.pSink->Create(TYPE_VISUAL), hOther);
        played.pSink->Commit();
        DragRegions::Update(pComposition, false);
        CHECK(DragHit(hwndFrame, 50, 50, FALSE) == hwndFrame);

        // The interaction detached: no drag region, without a frame.
        SetInteraction(played.pSink, s_hDragTitle, 0);
        played.pSink->Commit();
        DragRegions::Update(pComposition, false);
        CHECK_EQ(DragRegions::GetGroupCountForTests(), 0u);
        CHECK(!DragHit(hwndFrame, 50, 50));

        // A hover pointer source of an interaction without a sink, as Start's: the window is its window node's, if that has
        // one. The mouse still goes to no sink.
        HMIL_RESOURCE hBare = played.pSink->Create(TYPE_INTERACTION);
        setHover.handle = hBare;
        played.pSink->Send(&setHover, sizeof(setHover), nullptr, 0);
        SetInteraction(played.pSink, s_hDragTitle, hBare);
        played.pSink->Commit();
        DragRegions::Update(pComposition, false);
        CHECK_EQ(DragRegions::GetGroupCountForTests(), 0u);
        CWindowNode *pNode = static_cast<CWindowNode *>(played.pServer->Table()->GetResource(s_hDragNode, TYPE_WINDOWNODE));
        CHECK(pNode != nullptr);
        if (pNode && pHover)
        {
            pNode->m_hostKey = reinterpret_cast<UINT64>(hwndFrame);
            DragRegions::Update(pComposition, true);
            DragRegions::NoteVisualChanged(pNode);
            DragRegions::Update(pComposition, true);
            CHECK_EQ(DragRegions::GetGroupCountForTests(), 1u);
            DragRegions::HitTestHover(hwndOther, {40, 45});
            float rgPoint[2];
            pHover->GetPoint()->Get(rgPoint);
            CHECK_EQ(rgPoint[0], 20.0f);
            DragRegions::HitTestHover(hwndFrame, {40, 45});
            pHover->GetPoint()->Get(rgPoint);
            CHECK_EQ(rgPoint[0], 40.0f);
            CHECK_EQ(rgPoint[1], 5.0f);
            CHECK(!DragHit(hwndFrame, 50, 50));

            // Where the window shows something; one the window manager does not know does everywhere.
            CHECK(DragRegions::IsShownAt(hwndFrame, {250, 10}));
            CWindowManager *pWindowManager = pComposition->m_pWindowManager;
            CHECK_EQ(pWindowManager->AddWindowNode(pNode), S_OK);
            DragRegions::NoteVisualChanged(pNode);
            DragRegions::Update(pComposition, true);
            CHECK(DragRegions::IsShownAt(hwndFrame, {40, 45}));
            CHECK(!DragRegions::IsShownAt(hwndFrame, {250, 10}));
            CHECK(DragRegions::IsShownAt(hwndOther, {250, 10}));
            // Moved, without a change of its tree.
            b.Offset(s_hDragRoot, 100, 0);
            played.pSink->Commit();
            CHECK_EQ(RenderFrame(played), S_OK);
            DragRegions::Update(pComposition, true);
            CHECK(DragRegions::IsShownAt(hwndFrame, {250, 10}));
            CHECK(!DragRegions::IsShownAt(hwndFrame, {40, 45}));
            b.Offset(s_hDragRoot, 0, 0);
            played.pSink->Commit();
            CHECK_EQ(RenderFrame(played), S_OK);
            DragRegions::Update(pComposition, true);
            CHECK_EQ(pWindowManager->RemoveWindowNode(pNode), S_OK);
            pNode->m_hostKey = 0;
        }
        SetInteraction(played.pSink, s_hDragTitle, 0);
        played.pSink->Commit();
        DragRegions::Update(pComposition, false);

        // Attached again, then deleted: its sink goes with the snapshot, at once.
        SetInteraction(played.pSink, s_hDragTitle, s_hDragInteraction);
        played.pSink->Commit();
        DragRegions::Update(pComposition, false);
        CHECK(DragHit(hwndFrame, 50, 50) == hwndFrame);
        MILCMD_CHANNEL_DELETERESOURCE del = {MilCmdChannelDeleteResource, s_hDragInteraction, TYPE_INTERACTION};
        played.pSink->Send(&del, sizeof(del), nullptr, 0);
        played.pSink->Commit();
        CHECK(!DragHit(hwndFrame, 50, 50));
        DragRegions::Update(pComposition, true);
        CHECK_EQ(DragRegions::GetGroupCountForTests(), 0u);
    }
    Finish(played);
    DragRegions::Reset();
    BindPlatformFakes();
    CloseHandle(s_hDragSink);
    if (s_hDragSection)
        CloseHandle(s_hDragSection);
    if (hwndSinkWindow)
        DestroyWindow(hwndSinkWindow);
}

// OpenDWM (docs/accent-plan.md §10): 19041's host backdrop brush (CMilWindowBackdropBrushDuce) shows what lies behind
// its window, though the window drew its own opaque background first, as Settings does; a backdrop brush (19041's 8)
// shows what is drawn so far. Behind the window: red over the scene. The window node (0, 0)-(120, 90): black, then a
// window backdrop (10, 10)-(50, 80) through an effect brush, as XAML's acrylic takes it, and a backdrop (60, 10)-(100, 80).
namespace
{
    HMIL_RESOURCE Sprite(Scene::Builder &b, HMIL_RESOURCE hParent, HMIL_RESOURCE hBrush, double x, double y, double width,
                         double height)
    {
        HMIL_RESOURCE hVisual = b.Visual(hParent, x, y);
        MILCMD_VISUAL_SETSIZE size = {MilCmdVisualSetSize, hVisual, width, height};
        b.Sink()->Send(&size, sizeof(size));
        MILCMD_VISUAL_HANDLE content = {MilCmdVisualSetContent, hVisual, hBrush};
        b.Sink()->Send(&content, sizeof(content));
        return hVisual;
    }

    HMIL_RESOURCE ColorBrush(Scene::ISink *pSink, float r, float g, float bl)
    {
        HMIL_RESOURCE hBrush = pSink->Create(TYPE_COLORBRUSH);
        MILCMD_COLORBRUSH_SETCOLOR color = {MilCmdColorBrushSetColor, hBrush, {r, g, bl, 1.0f}};
        pSink->Send(&color, sizeof(color));
        return hBrush;
    }

    void BuildWindowBackdrop(Scene::Builder &b, HMIL_RESOURCE hRoot)
    {
        Scene::ISink *pSink = b.Sink();
        Sprite(b, hRoot, ColorBrush(pSink, 1.0f, 0.0f, 0.0f), 0.0, 0.0, Scene::c_width, Scene::c_height);
        HMIL_RESOURCE hNode = pSink->Create(TYPE_WINDOWNODE);
        MILCMD_WINDOWNODE_SETBOUNDS bounds = {MilCmdWindowNodeSetBounds, hNode, {0, 0, 120, 90}, {0, 0, 120, 90},
                                              {0, 0, 120, 90}};
        pSink->Send(&bounds, sizeof(bounds));
        b.Insert(hRoot, hNode);
        Sprite(b, hNode, ColorBrush(pSink, 0.0f, 0.0f, 0.0f), 0.0, 0.0, 120.0, 90.0);
        HMIL_RESOURCE hEffect = pSink->Create(TYPE_EFFECTBRUSH);
        MILCMD_EFFECTBRUSH_SETINPUT input = {MilCmdEffectBrushSetInput, hEffect, 0,
                                             pSink->Create(TYPE_WINDOWBACKDROPBRUSH)};
        pSink->Send(&input, sizeof(input));
        Sprite(b, hNode, hEffect, 10.0, 10.0, 40.0, 70.0);
        Sprite(b, hNode, pSink->Create(TYPE_BACKDROPBRUSH), 60.0, 10.0, 40.0, 70.0);
    }
}

TEST(Render_WindowBackdrop)
{
    const Scene::Script script = {"window backdrop", Scene::Color(0, 0, 1), BuildWindowBackdrop, nullptr};
    const UINT rgFlags[] = {c_flagsNoOcclusion, c_flagsOcclusion};
    for (UINT flags : rgFlags)
    {
        Played played;
        if (Play(script, flags, played))
        {
            // The glass with no colorization from udwm: three quarters blur, a quarter of dark grey.
            DWORD window = ReadPixel(played.pTarget, 30, 45);
            DWORD backdrop = ReadPixel(played.pTarget, 80, 45);
            printf("    window backdrop 0x%08X, backdrop 0x%08X\n", window, backdrop);
            CHECK(((window >> 16) & 0xFF) > 150);
            CHECK(((window >> 8) & 0xFF) < 60);
            CHECK(((backdrop >> 16) & 0xFF) < 60);
            ExpectPixel(played.pTarget, 115, 85, 0xFF000000);     // the window's background
            ExpectPixel(played.pTarget, 150, 45, 0xFFFF0000);     // beside the window

            // Drawn again in a frame with nothing changed: the same.
            CHECK_EQ(RenderFrame(played), S_OK);
            CHECK_EQ(ReadPixel(played.pTarget, 30, 45), window);
        }
        Finish(played);
    }
}

namespace
{
    HMIL_RESOURCE s_hTreatedPopup = 0;

    void BuildWindowBackgroundTreatment(Scene::Builder &b, HMIL_RESOURCE hRoot)
    {
        Scene::ISink *pSink = b.Sink();
        // Red desktop behind the window node.
        Sprite(b, hRoot, ColorBrush(pSink, 1.0f, 0.0f, 0.0f), 0.0, 0.0, Scene::c_width, Scene::c_height);
        HMIL_RESOURCE hNode = pSink->Create(TYPE_WINDOWNODE);
        MILCMD_WINDOWNODE_SETBOUNDS bounds = {MilCmdWindowNodeSetBounds, hNode, {0, 0, 140, 100}, {0, 0, 140, 100},
                                              {0, 0, 140, 100}};
        pSink->Send(&bounds, sizeof(bounds));
        b.Insert(hRoot, hNode);
        // Opaque green page content inside the window node.
        Sprite(b, hNode, ColorBrush(pSink, 0.0f, 1.0f, 0.0f), 0.0, 0.0, 140.0, 100.0);

        auto makeWindowBackdropEffect = [&]() {
            HMIL_RESOURCE hEffect = pSink->Create(TYPE_EFFECTBRUSH);
            MILCMD_EFFECTBRUSH_SETINPUT input = {MilCmdEffectBrushSetInput, hEffect, 0,
                                                 pSink->Create(TYPE_WINDOWBACKDROPBRUSH)};
            pSink->Send(&input, sizeof(input));
            return hEffect;
        };

        // Untreated sidebar sprite: must sample red from behind the window node.
        Sprite(b, hNode, makeWindowBackdropEffect(), 10.0, 10.0, 30.0, 70.0);

        // Popup subtree with a backdrop-blur treatment (as XAML's CPopup::ApplyHostBackdropTreatment sets via 0x1B3):
        // its window-backdrop sprite must sample green (the window's own page content drawn before it).
        s_hTreatedPopup = b.Visual(hNode);
        HMIL_RESOURCE hTreatment = pSink->Create(TYPE_EFFECTBRUSH);
        MILCMD_EFFECTBRUSH_SETINPUT treatInput = {MilCmdEffectBrushSetInput, hTreatment, 0,
                                                  pSink->Create(TYPE_BACKDROPBRUSH)};
        pSink->Send(&treatInput, sizeof(treatInput));
        MILCMD_VISUAL_SETWINDOWBACKGROUNDTREATMENT setTreat = {MilCmdVisualSetWindowBackgroundTreatment,
                                                               s_hTreatedPopup, hTreatment};
        pSink->Send(&setTreat, sizeof(setTreat));
        Sprite(b, s_hTreatedPopup, makeWindowBackdropEffect(), 55.0, 10.0, 30.0, 70.0);

        // Subtree with a solid blue ColorBrush treatment: must sample blue without leaking red or green.
        HMIL_RESOURCE hSolidSubtree = b.Visual(hNode);
        MILCMD_VISUAL_SETWINDOWBACKGROUNDTREATMENT setSolid = {MilCmdVisualSetWindowBackgroundTreatment, hSolidSubtree,
                                                               ColorBrush(pSink, 0.0f, 0.0f, 1.0f)};
        pSink->Send(&setSolid, sizeof(setSolid));
        Sprite(b, hSolidSubtree, makeWindowBackdropEffect(), 100.0, 10.0, 30.0, 70.0);
    }
}

// PORT10: 19041's VISUAL_SETWINDOWBACKGROUNDTREATMENT (0x1B3, docs/accent-plan.md §10): a treated popup subtree inside
// a top-level window node captures what was drawn before it (the window's own green content) instead of sampling the
// outer window node's behind-window capture (red), while an untreated sibling (sidebar) still samples red and a solid
// ColorBrush treatment samples its colour. Clearing the treatment reverts the popup to the outer window's backdrop.
TEST(Render_WindowBackgroundTreatment)
{
    const Scene::Script script = {"window background treatment", Scene::Color(0, 0, 1), BuildWindowBackgroundTreatment,
                                  nullptr};
    const UINT rgFlags[] = {c_flagsNoOcclusion, c_flagsOcclusion};
    for (UINT flags : rgFlags)
    {
        Played played;
        if (Play(script, flags, played))
        {
            DWORD sidebar = ReadPixel(played.pTarget, 25, 45);
            DWORD popup = ReadPixel(played.pTarget, 70, 45);
            DWORD solid = ReadPixel(played.pTarget, 115, 45);
            printf("    sidebar 0x%08X, popup 0x%08X, solid 0x%08X\n", sidebar, popup, solid);
            // Sidebar blurs red desktop behind the window.
            CHECK(((sidebar >> 16) & 0xFF) > 150);
            CHECK(((sidebar >> 8) & 0xFF) < 60);
            // Popup blurs green page content inside the window (not red behind it).
            CHECK(((popup >> 8) & 0xFF) > 150);
            CHECK(((popup >> 16) & 0xFF) < 60);
            // Solid blue treatment blends over blue (not red or green).
            CHECK((solid & 0xFF) > 150);
            CHECK(((solid >> 16) & 0xFF) < 60);
            CHECK(((solid >> 8) & 0xFF) < 60);

            // Clearing the popup's treatment reverts it to the outer window's behind-window backdrop (red).
            MILCMD_VISUAL_SETWINDOWBACKGROUNDTREATMENT clearTreat = {MilCmdVisualSetWindowBackgroundTreatment,
                                                                     s_hTreatedPopup, 0};
            played.pSink->Send(&clearTreat, sizeof(clearTreat), nullptr, 0);
            played.pSink->Commit();
            CHECK_EQ(RenderFrame(played), S_OK);
            DWORD cleared = ReadPixel(played.pTarget, 70, 45);
            CHECK(((cleared >> 16) & 0xFF) > 150);
            CHECK(((cleared >> 8) & 0xFF) < 60);
        }
        Finish(played);
    }
}

// PORT10: a small thing that moves over an acrylic or backdrop brush, as the pointer does when Magnifier draws it through
// the DWM, redraws a small rectangle only. The blur in it needs its surroundings drawn too (the occlusion pass has to
// count these brushes as glass, also where it collects nothing: under a translucent visual), or its edges blur in last
// frame's picture. Every frame must be what drawing all of it gives.
namespace
{
    HMIL_RESOURCE s_hPointer = 0;
    double s_rPointerX = 0.0, s_rPointerY = 0.0, s_rWindowOpacity = 1.0;

    void BuildPointerOverAcrylic(Scene::Builder &b, HMIL_RESOURCE hRoot)
    {
        Scene::ISink *pSink = b.Sink();
        for (int i = 0; i < 20; i++)
            Sprite(b, hRoot, i % 2 ? ColorBrush(pSink, 1.0f, 1.0f, 1.0f) : ColorBrush(pSink, 1.0f, 0.0f, 0.0f), i * 16.0, 0.0,
                   16.0, Scene::c_height);
        HMIL_RESOURCE hNode = pSink->Create(TYPE_WINDOWNODE);
        MILCMD_WINDOWNODE_SETBOUNDS bounds = {MilCmdWindowNodeSetBounds, hNode, {0, 0, 300, 220}, {0, 0, 300, 220},
                                              {0, 0, 300, 220}};
        pSink->Send(&bounds, sizeof(bounds));
        b.Insert(hRoot, hNode);
        HMIL_RESOURCE hContent = b.Visual(hNode);
        MILCMD_VISUAL_SETALPHA alpha = {MilCmdVisualSetAlpha, hContent, s_rWindowOpacity};
        pSink->Send(&alpha, sizeof(alpha));
        Sprite(b, hContent, ColorBrush(pSink, 0.0f, 0.0f, 0.0f), 0.0, 0.0, 300.0, 220.0);
        HMIL_RESOURCE hEffect = pSink->Create(TYPE_EFFECTBRUSH);
        MILCMD_EFFECTBRUSH_SETINPUT input = {MilCmdEffectBrushSetInput, hEffect, 0,
                                             pSink->Create(TYPE_WINDOWBACKDROPBRUSH)};
        pSink->Send(&input, sizeof(input));
        Sprite(b, hContent, hEffect, 0.0, 0.0, 150.0, 220.0);
        Sprite(b, hContent, pSink->Create(TYPE_BACKDROPBRUSH), 160.0, 0.0, 130.0, 220.0);
        s_hPointer = Sprite(b, hRoot, ColorBrush(pSink, 0.0f, 1.0f, 0.0f), s_rPointerX, s_rPointerY, 10.0, 10.0);
    }

    void ReadPixels(CSlaveHWndRenderTarget *pTarget, DWORD *prgPixels)
    {
        IRenderTargetInternal *pInternal = nullptr;
        CHECK_EQ(pTarget->GetRenderInterface(false, &pInternal), S_OK);
        if (!pInternal)
            return;
        const UINT cb = Scene::c_width * Scene::c_height * 4;
        CClientMemoryBitmap *pBitmap = new (WPF::g_pProcessHeap->Alloc(sizeof(CClientMemoryBitmap))) CClientMemoryBitmap();
        pBitmap->AddRef();
        CHECK_EQ(pBitmap->HrInit(Scene::c_width, Scene::c_height, DXGI_FORMAT_B8G8R8A8_UNORM, true, ColorSpace_sRGB, cb,
                                 prgPixels, Scene::c_width * 4), S_OK);
        RECT rc = {0, 0, Scene::c_width, Scene::c_height};
        CHECK_EQ(pInternal->GetBits(&rc, static_cast<IMILBitmap *>(pBitmap), 0, 0), S_OK);
        pBitmap->Release();
        pInternal->Release();
    }
}

TEST(Render_PointerOverAcrylic)
{
    const Scene::Script script = {"pointer over acrylic", Scene::Color(0, 0, 1), BuildPointerOverAcrylic, nullptr};
    const double rgPlaces[][2] = {{40.0, 60.0}, {47.0, 66.0}, {70.0, 90.0}, {200.0, 90.0}, {206.0, 96.0}, {230.0, 150.0}};
    static DWORD s_rgMoved[ARRAYSIZE(rgPlaces)][Scene::c_width * Scene::c_height];
    static DWORD s_rgWhole[Scene::c_width * Scene::c_height];
    const UINT rgFlags[] = {c_flagsNoOcclusion, c_flagsOcclusion};
    const double rgOpacities[] = {1.0, 0.8};
    for (UINT flags : rgFlags)
    {
        for (double rOpacity : rgOpacities)
        {
            s_rWindowOpacity = rOpacity;
            s_rPointerX = 20.0;
            s_rPointerY = 40.0;
            memset(s_rgMoved, 0, sizeof(s_rgMoved));
            Played moved;
            if (Play(script, flags, moved))
            {
                for (UINT i = 0; i < ARRAYSIZE(rgPlaces); i++)
                {
                    Scene::Builder(moved.pSink).Offset(s_hPointer, rgPlaces[i][0], rgPlaces[i][1]);
                    moved.pSink->Commit();
                    CHECK_EQ(RenderFrame(moved), S_OK);
                    ReadPixels(moved.pTarget, s_rgMoved[i]);
                }
            }
            Finish(moved);

            for (UINT i = 0; i < ARRAYSIZE(rgPlaces); i++)
            {
                s_rPointerX = rgPlaces[i][0];
                s_rPointerY = rgPlaces[i][1];
                memset(s_rgWhole, 0xCC, sizeof(s_rgWhole));
                Played whole;
                if (Play(script, flags, whole))
                    ReadPixels(whole.pTarget, s_rgWhole);
                Finish(whole);

                UINT cDifferent = 0;
                int worst = 0;
                for (UINT j = 0; j < ARRAYSIZE(s_rgWhole); j++)
                {
                    int most = 0;
                    for (int shift = 0; shift < 24; shift += 8)
                    {
                        const int delta =
                            abs((int)((s_rgMoved[i][j] >> shift) & 0xFF) - (int)((s_rgWhole[j] >> shift) & 0xFF));
                        most = delta > most ? delta : most;
                    }
                    cDifferent += most > 1;
                    worst = most > worst ? most : worst;
                }
                if (cDifferent)
                    printf("    flags 0x%X, opacity %.1f, pointer (%.0f, %.0f): %u pixels differ, by up to %d\n", flags,
                           rOpacity, rgPlaces[i][0], rgPlaces[i][1], cDifferent, worst);
                CHECK_EQ(cDifferent, 0u);
            }
        }
    }
    s_rWindowOpacity = 1.0;
}

// PORT10: a composition surface's updates as 10240's CCompositionSurfaceInfo::ProcessSurfaceUpdate (0x180070748) takes
// them (docs/dcomp-plan.md, "D1 and D2 against 10240"): the swap chain's buffer is the realization of its index and
// adapter; an update whose realization no buffer has binds again and shows the buffer the binding then gives; an update
// of binding 0 shows nothing; each update's GPU fence goes back through the kernel (SignalGpuFenceInFrame), that of a
// surface nobody named too.
TEST(Render_CompositionSurfaceUpdates)
{
    Platform::SetOsBuildForTests(Platform::c_build10240);
    void **ppValidate = Platform::SlotForTests("ValidateCompositionSurfaceHandle");
    void **ppQuery = Platform::SlotForTests("QueryCompositionSurfaceBinding");
    void **ppOpen = Platform::SlotForTests("OpenCompositionSurfaceSwapChainHandleInfo");
    void **ppSignal = Platform::SlotForTests("SignalGpuFenceInFrame");
    CHECK(ppValidate && ppQuery && ppOpen && ppSignal);
    if (!ppValidate || !ppQuery || !ppOpen || !ppSignal)
    {
        BindPlatformFakes();
        return;
    }
    *ppValidate = (void *)&FakeValidateSurface;
    *ppQuery = (void *)&FakeQueryBinding;
    *ppOpen = (void *)&FakeOpenSwapChainHandles;
    *ppSignal = (void *)&FakeSignalGpuFenceInFrame;
    DCompSurfaces::Reset();
    s_cReleasedFences = 0;

    PrimitiveBufferBuilder buffer;          // the group of BuildCompositionSurface, empty here
    s_hSurfaceSection = buffer.WriteSection(8192, 0, &s_cbSurfacePrimitives);
    s_hSurfaceHandle = CreateEventW(nullptr, FALSE, FALSE, nullptr);

    const Scene::Script script = {"composition surface updates", Scene::Color(0, 0, 1), BuildCompositionSurface, nullptr};
    Played played;
    if (Play(script, c_flagsNoOcclusion, played))
    {
        s_hSurfaceBuffer = MakeSharedTexture(played.pServer->pComposition);
        CHECK(s_hSurfaceBuffer != nullptr);
        const DCompStream::SurfaceFormat &f = SurfaceFormat10240();
        auto update = [&](UINT64 frameId, UINT luid, UINT64 binding, UINT64 adapter, UINT64 fence) {
            BYTE record[264] = {};
            UINT alphaPremultiplied = 1, dxHandle = f.typeDxHandle;
            memcpy(record + f.ibLuid, &luid, sizeof(luid));
            memcpy(record + f.ibBinding, &binding, sizeof(binding));
            memcpy(record + f.ibAttributes, &alphaPremultiplied, sizeof(alphaPremultiplied));
            memcpy(record + f.ibRealization, &dxHandle, sizeof(dxHandle));
            memcpy(record + f.ibRealization + f.ibRealizationAdapter, &adapter, sizeof(adapter));
            memcpy(record + f.ibFence, &fence, sizeof(fence));
            DCompSurfaces::ProcessUpdates(played.pServer->pComposition, f, record, 1, frameId);
        };
        const DCompSurfaces::Counts &counts = DCompSurfaces::GetCounts();
        const UINT64 display = DisplayAdapter();
        CHECK(display != 0);

        update(1, 0x5EED, 1, display, 0);
        CHECK_EQ(counts.bindings, 1ull);
        CHECK_EQ(RenderFrame(played), S_OK);
        ExpectPixel(played.pTarget, 30, 30, c_surfaceColor);

        // A realization no buffer has (an adapter that is not the binding's): it binds again and nothing is shown; the
        // binding's buffer then is, without another binding.
        update(2, 0x5EED, 1, display + 1, 0);
        CHECK_EQ(counts.bindings, 2ull);
        CHECK_EQ(RenderFrame(played), S_OK);
        ExpectPixel(played.pTarget, 30, 30, 0xFF0000FF);
        update(3, 0x5EED, 1, display, 0);
        CHECK_EQ(counts.bindings, 2ull);
        CHECK_EQ(RenderFrame(played), S_OK);
        ExpectPixel(played.pTarget, 30, 30, c_surfaceColor);
        update(4, 0x5EED, 1, display, 0);           // the same buffer again: no binding
        CHECK_EQ(counts.bindings, 2ull);

        // Binding 0: nothing.
        update(5, 0x5EED, 0, 0, 0);
        CHECK_EQ(RenderFrame(played), S_OK);
        ExpectPixel(played.pTarget, 30, 30, 0xFF0000FF);

        // Fences: a taken update's, and an unknown surface's, each released in its frame.
        update(6, 0x5EED, 1, display, 5);
        update(6, 0xBAD, 3, 0, 9);
        CHECK_EQ(s_cReleasedFences, 2u);
        CHECK_EQ(counts.fences, 2ull);
        CHECK_EQ(counts.fencesReleased, 2ull);
        CHECK(s_rgReleasedFences[0][0] == 6 && s_rgReleasedFences[0][1] == 0x5EED && s_rgReleasedFences[0][2] == 1 &&
              s_rgReleasedFences[0][3] == 5);
        CHECK(s_rgReleasedFences[1][0] == 6 && s_rgReleasedFences[1][1] == 0xBAD && s_rgReleasedFences[1][2] == 3 &&
              s_rgReleasedFences[1][3] == 9);
        CHECK_EQ(RenderFrame(played), S_OK);
        ExpectPixel(played.pTarget, 30, 30, c_surfaceColor);
        CHECK_EQ(counts.failed, 0ull);
    }
    Finish(played);
    DCompSurfaces::Reset();
    if (s_hSurfaceBuffer)
        CloseHandle(s_hSurfaceBuffer);
    CloseHandle(s_hSurfaceHandle);
    CloseHandle(s_hSurfaceSection);
    s_hSurfaceBuffer = nullptr;
    BindPlatformFakes();
}

// PORT10: a WARP client's buffer, as explorer's DirectUI dialogs (Critical Error) have them: its realization names the
// Basic Render Driver's adapter, and only a device of that adapter opens it (the display's refuses it, E_INVALIDARG; the
// dialogs showed white). It is opened on that adapter's device and drawn by the display's through system memory; an
// update's new content is read again. The buffer's device ends a frame with each AdvanceBufferDevices, so the buffers
// a binding drops go: its video memory comes back to where it was after many bindings.
TEST(Render_CompositionSurfaceOtherAdapter)
{
    Platform::SetOsBuildForTests(Platform::c_build10240);
    void **ppValidate = Platform::SlotForTests("ValidateCompositionSurfaceHandle");
    void **ppQuery = Platform::SlotForTests("QueryCompositionSurfaceBinding");
    void **ppOpen = Platform::SlotForTests("OpenCompositionSurfaceSwapChainHandleInfo");
    CHECK(ppValidate && ppQuery && ppOpen);
    if (!ppValidate || !ppQuery || !ppOpen)
    {
        BindPlatformFakes();
        return;
    }
    *ppValidate = (void *)&FakeValidateSurface;
    *ppQuery = (void *)&FakeQueryBinding;
    *ppOpen = (void *)&FakeOpenSwapChainHandles;
    DCompSurfaces::Reset();

    // The client: a WARP device, its texture of c_surfaceColor shared by NT handle, its adapter's LUID.
    ID3D10Device1 *pClient = nullptr;
    ID3D11Device *pClient11 = nullptr;
    IDXGIDevice *pDxgiDevice = nullptr;
    IDXGIAdapter *pAdapter = nullptr;
    ID3D11Texture2D *pTexture11 = nullptr;
    ID3D10Texture2D *pTexture = nullptr;
    IDXGIResource1 *pResource = nullptr;
    DXGI_ADAPTER_DESC desc = {};
    HRESULT hr = D3D10CreateDevice1(nullptr, D3D10_DRIVER_TYPE_WARP, nullptr, D3D10_CREATE_DEVICE_BGRA_SUPPORT,
                                    D3D10_FEATURE_LEVEL_10_1, D3D10_1_SDK_VERSION, &pClient);
    CHECK_EQ(hr, S_OK);
    // The client's work done (as a client's present waits for its rendering before the DWM reads the buffer).
    auto finish = [&]() {
        D3D10_QUERY_DESC query = {D3D10_QUERY_EVENT, 0};
        ID3D10Query *pQuery = nullptr;
        CHECK_EQ(pClient->CreateQuery(&query, &pQuery), S_OK);
        if (!pQuery)
            return;
        pQuery->End();
        BOOL fDone = FALSE;
        while (pQuery->GetData(&fDone, sizeof(fDone), 0) == S_FALSE)
            SwitchToThread();
        pQuery->Release();
    };
    if (pClient)
    {
        CHECK_EQ(pClient->QueryInterface(__uuidof(IDXGIDevice), (void **)&pDxgiDevice), S_OK);
        CHECK_EQ(pClient->QueryInterface(__uuidof(ID3D11Device), (void **)&pClient11), S_OK);
    }
    if (pDxgiDevice && SUCCEEDED(pDxgiDevice->GetAdapter(&pAdapter)))
        CHECK_EQ(pAdapter->GetDesc(&desc), S_OK);
    if (pClient11)
    {
        static DWORD s_rgPixels[c_surfaceWidth * c_surfaceHeight];
        for (DWORD &pixel : s_rgPixels)
            pixel = c_surfaceColor;
        D3D11_TEXTURE2D_DESC texture = {c_surfaceWidth, c_surfaceHeight, 1, 1, DXGI_FORMAT_B8G8R8A8_UNORM, {1, 0},
                                        D3D11_USAGE_DEFAULT, D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET, 0,
                                        D3D11_RESOURCE_MISC_SHARED_NTHANDLE | D3D11_RESOURCE_MISC_SHARED};
        D3D11_SUBRESOURCE_DATA data = {s_rgPixels, c_surfaceWidth * 4, 0};
        CHECK_EQ(pClient11->CreateTexture2D(&texture, &data, &pTexture11), S_OK);
    }
    if (pTexture11)
    {
        CHECK_EQ(pTexture11->QueryInterface(__uuidof(ID3D10Texture2D), (void **)&pTexture), S_OK);
        CHECK_EQ(pTexture11->QueryInterface(__uuidof(IDXGIResource1), (void **)&pResource), S_OK);
    }
    if (pResource)
        CHECK_EQ(pResource->CreateSharedHandle(nullptr, DXGI_SHARED_RESOURCE_READ | DXGI_SHARED_RESOURCE_WRITE, nullptr,
                                               &s_hSurfaceBuffer),
                 S_OK);
    if (pClient)
        finish();
    UINT64 adapter = 0;
    memcpy(&adapter, &desc.AdapterLuid, sizeof(adapter));
    s_surfaceAdapter = adapter;

    PrimitiveBufferBuilder buffer;          // the group of BuildCompositionSurface, empty here
    s_hSurfaceSection = buffer.WriteSection(8192, 0, &s_cbSurfacePrimitives);
    s_hSurfaceHandle = CreateEventW(nullptr, FALSE, FALSE, nullptr);

    const Scene::Script script = {"composition surface of another adapter", Scene::Color(0, 0, 1),
                                  BuildCompositionSurface, nullptr};
    Played played;
    const bool fPlayed = s_hSurfaceBuffer && Play(script, c_flagsNoOcclusion, played);
    if (fPlayed && adapter == DisplayAdapter())
        printf("  (the display is on the WARP client's adapter here: nothing crosses adapters, skipped)\n");
    else if (fPlayed)
    {
        const DCompStream::SurfaceFormat &f = SurfaceFormat10240();
        auto update = [&](UINT alphaMode) {
            BYTE record[264] = {};
            UINT luid = 0x5EED, dxHandle = f.typeDxHandle;
            UINT64 binding = 1;
            HRGN hrgn = CreateRectRgn(0, 0, c_surfaceWidth, c_surfaceHeight);
            memcpy(record + f.ibLuid, &luid, sizeof(luid));
            memcpy(record + f.ibBinding, &binding, sizeof(binding));
            memcpy(record + f.ibAttributes, &alphaMode, sizeof(alphaMode));
            memcpy(record + f.ibRealization, &dxHandle, sizeof(dxHandle));
            memcpy(record + f.ibRealization + f.ibRealizationAdapter, &adapter, sizeof(adapter));
            memcpy(record + f.ibDirtyRegion, &hrgn, sizeof(hrgn));
            DCompSurfaces::ProcessUpdates(played.pServer->pComposition, f, record, 1, 1);
        };
        const UINT c_premultiplied = 1, c_ignore = 3;       // DXGI_ALPHA_MODE
        const DCompSurfaces::Counts &counts = DCompSurfaces::GetCounts();

        update(c_premultiplied);
        CHECK_EQ(counts.bindings, 1ull);
        CHECK_EQ(counts.buffersOpened, 1ull);
        CHECK_EQ(counts.failed, 0ull);
        CHECK_EQ(RenderFrame(played), S_OK);
        DCompSurfaces::AdvanceBufferDevices();
        ExpectPixel(played.pTarget, 30, 30, c_surfaceColor);
        ExpectPixel(played.pTarget, 58, 48, c_surfaceColor);
        ExpectPixel(played.pTarget, 65, 55, 0xFF0000FF);

        // New content in each update, read back in each frame.
        const DWORD rgColors[2] = {0xFFC04020, c_surfaceColor};
        const float rgfColors[2][4] = {{0xC0 / 255.0f, 0x40 / 255.0f, 0x20 / 255.0f, 1.0f},
                                       {0x20 / 255.0f, 0xC0 / 255.0f, 0x40 / 255.0f, 1.0f}};
        ID3D10RenderTargetView *pView = nullptr;
        if (pTexture)
            CHECK_EQ(pClient->CreateRenderTargetView(pTexture, nullptr, &pView), S_OK);
        for (UINT i = 0; pView && i < 4; ++i)
        {
            pClient->ClearRenderTargetView(pView, rgfColors[i % 2]);
            finish();
            update(c_premultiplied);
            CHECK_EQ(RenderFrame(played), S_OK);
            DCompSurfaces::AdvanceBufferDevices();
            ExpectPixel(played.pTarget, 30, 30, rgColors[i % 2], 1);
        }
        CHECK_EQ(counts.bindings, 1ull);

        // The buffer's device (the composition's key on the client's adapter), held here as another surface on it would:
        // each update in another alpha mode binds again, as a client's new buffers do, and the texture of the buffer it
        // drops is destroyed in the device's next frame. Without those frames its video memory would grow by a buffer an
        // update, and the client's buffers would stay open.
        CComposition *pComposition = played.pServer->pComposition;
        GUID key = {};
        memcpy(&key, &pComposition, sizeof(pComposition));
        CD3DDeviceLevel1 *pBufferDevice = nullptr;
        CD3DDeviceManager *pManager = CD3DDeviceManager::Get();
        CHECK_EQ(pManager->GetD3DDeviceCreationParams(key, nullptr, 0x10, desc.AdapterLuid, &pBufferDevice), S_OK);
        CD3DDeviceManager::Release();
        const UINT cbBefore = pBufferDevice ? pBufferDevice->GetResourceManager()->GetVideoMemoryUsage() : 0;
        UINT cbMost = cbBefore;
        for (UINT i = 0; pBufferDevice && i < 16; ++i)
        {
            update(i % 2 ? c_premultiplied : c_ignore);
            CHECK_EQ(RenderFrame(played), S_OK);
            const UINT cb = pBufferDevice->GetResourceManager()->GetVideoMemoryUsage();
            cbMost = cb > cbMost ? cb : cbMost;
            DCompSurfaces::AdvanceBufferDevices();
            ExpectPixel(played.pTarget, 30, 30, rgColors[1], 1);
        }
        // The display's cache lets a dropped buffer go in its next frame, the device's frame after that: two at most.
        const UINT cbBuffer = c_surfaceWidth * c_surfaceHeight * 4;
        CHECK(cbMost > cbBefore);
        CHECK(cbMost <= cbBefore + 2 * cbBuffer);
        CHECK_EQ(RenderFrame(played), S_OK);
        DCompSurfaces::AdvanceBufferDevices();
        DCompSurfaces::AdvanceBufferDevices();
        if (pBufferDevice)
        {
            CHECK_EQ(counts.bindings, 17ull);
            CHECK_EQ(pBufferDevice->GetAdapterNoRef()->GetOutputCount(), 0u);
            CHECK_EQ(pBufferDevice->GetResourceManager()->GetVideoMemoryUsage(), cbBefore);
            pBufferDevice->Release();
        }
        CHECK_EQ(counts.failed, 0ull);
        if (pView)
            pView->Release();
    }
    Finish(played);
    DCompSurfaces::Reset();
    if (s_hSurfaceBuffer)
        CloseHandle(s_hSurfaceBuffer);
    CloseHandle(s_hSurfaceHandle);
    CloseHandle(s_hSurfaceSection);
    s_hSurfaceBuffer = nullptr;
    if (pResource)
        pResource->Release();
    if (pTexture)
        pTexture->Release();
    if (pTexture11)
        pTexture11->Release();
    if (pAdapter)
        pAdapter->Release();
    if (pDxgiDevice)
        pDxgiDevice->Release();
    if (pClient11)
        pClient11->Release();
    if (pClient)
        pClient->Release();
    BindPlatformFakes();
}

// PORT10: a primitive group's masks (docs/dcomp-plan.md D2g: XAML draws its text as a colour through a glyph mask). One
// buffer, opaque green in its left half and transparent in its right, is both the group's surface and its mask
// (ADDSURFACERESOURCES names it twice; the header's counts make the first a surface, the second a mask). A colour
// state through the mask: red where the mask is opaque. The same at half alpha through the mask turned a quarter. A
// colour through a constant mask (its matrix 0: the texel at (0, 0), opaque). A state with both a surface and a mask
// whose matrices both vary (XAML's image in an ellipse: Start's account picture) draws the surface times the layer's
// colour where the mask is opaque, through an intermediate (CDrawingContext::FillMeshWithBitmapThroughMask); with both
// matrices 0 (Start's background and tiles, D2g), the surface's texel at (0, 0) times the layer's colour. A Windows 7
// rectangle drawn after the group, in this frame and the next, is drawn as alone: the intermediate leaves the context's
// target, compositing mode, transform and clip as it found them.
namespace
{
    void BuildMaskedGroup(Scene::Builder &b, HMIL_RESOURCE hRoot)
    {
        Scene::ISink *pSink = b.Sink();
        HMIL_RESOURCE hBitmap = pSink->Create(TYPE_COMPOSITIONSURFACEBITMAP);
        MILCMD_COMPOSITIONSURFACEBITMAP bitmap = {MilCmdCompositionSurfaceBitmap, hBitmap,
                                                  reinterpret_cast<UINT64>(s_hSurfaceHandle), 0};
        pSink->Send(&bitmap, sizeof(bitmap));
        HMIL_RESOURCE hSection = pSink->Create(TYPE_SHAREDSECTION);
        HMIL_RESOURCE hGroup = pSink->Create(TYPE_PRIMITIVEGROUP);
        MILCMD_SHAREDSECTION section = {MilCmdSharedSection, hSection, reinterpret_cast<UINT64>(s_hSurfaceSection), 8192};
        pSink->Send(&section, sizeof(section));
        MILCMD_PRIMITIVEGROUP_ADDPRIMITIVES add = {MilCmdPrimitiveGroupAddPrimitives, hGroup, hSection,
                                                   s_cbSurfacePrimitives, 0};
        pSink->Send(&add, sizeof(add));
        MILCMD_PRIMITIVEGROUP_ADDSURFACERESOURCES surfaces = {MilCmdPrimitiveGroupAddSurfaceResources, hGroup, 2};
        UINT rghSurfaces[2] = {hBitmap, hBitmap};
        pSink->Send(&surfaces, sizeof(surfaces), rghSurfaces, sizeof(rghSurfaces));
        MILCMD_PRIMITIVEGROUP_SETBOUNDSRECT bounds = {MilCmdPrimitiveGroupSetBoundsRect, hGroup, 0.0f, 0.0f,
                                                      static_cast<float>(Scene::c_width),
                                                      static_cast<float>(Scene::c_height)};
        pSink->Send(&bounds, sizeof(bounds));
        HMIL_RESOURCE hVisual = b.Visual(hRoot);
        MILCMD_VISUAL_HANDLE setGroup = {MilCmdVisualSetContent, hVisual, hGroup};
        pSink->Send(&setGroup, sizeof(setGroup));
        HMIL_RESOURCE hAfter = b.Visual(hRoot, 270.0, 20.0);
        Scene::RenderData data;
        data.DrawRectangle({0.0, 0.0, 40.0, 40.0}, b.Solid(Scene::Color(1, 0, 0)));
        b.Content(hAfter, data);
    }

    // The layer of primitive i (of a state with one layer), changed by f.
    template <typename F>
    void EditLayer(PrimitiveBufferBuilder &buffer, UINT i, F f)
    {
        PrimitiveBuffer::Layer layer;
        BYTE *pbLayer = buffer.rgbPrimitives + i * 148 + sizeof(PrimitiveBuffer::Primitive);
        memcpy(&layer, pbLayer, sizeof(layer));
        f(layer);
        memcpy(pbLayer, &layer, sizeof(layer));
    }
}

TEST(Render_PrimitiveGroupMask)
{
    Platform::SetOsBuildForTests(Platform::c_build10240);
    void **ppValidate = Platform::SlotForTests("ValidateCompositionSurfaceHandle");
    void **ppQuery = Platform::SlotForTests("QueryCompositionSurfaceBinding");
    void **ppOpen = Platform::SlotForTests("OpenCompositionSurfaceSwapChainHandleInfo");
    CHECK(ppValidate && ppQuery && ppOpen);
    if (!ppValidate || !ppQuery || !ppOpen)
    {
        BindPlatformFakes();
        return;
    }
    *ppValidate = (void *)&FakeValidateSurface;
    *ppQuery = (void *)&FakeQueryBinding;
    *ppOpen = (void *)&FakeOpenSwapChainHandles;
    DCompSurfaces::Reset();

    PrimitiveBufferBuilder buffer;
    buffer.header.cSurfaces = 1;
    buffer.header.cMaskSurfaces = 1;
    const float red[4] = {1.0f, 0.0f, 0.0f, 1.0f};
    const float halfRed[4] = {1.0f, 0.0f, 0.0f, 0.5f};
    const float white[4] = {1.0f, 1.0f, 1.0f, 1.0f};
    const float accent[4] = {0.0f, 0.47f, 0.84f, 1.0f};
    const float orange[4] = {1.0f, 0.5f, 0.0f, 1.0f};
    const float at[6] = {1.0f, 0.0f, 0.0f, 1.0f, 150.0f, 100.0f};
    const float corner[6] = {1.0f, 0.0f, 0.0f, 1.0f, 20.0f, 20.0f};
    const float below[6] = {1.0f, 0.0f, 0.0f, 1.0f, 150.0f, 170.0f};
    const float left[6] = {1.0f, 0.0f, 0.0f, 1.0f, 20.0f, 100.0f};
    const float leftBelow[6] = {1.0f, 0.0f, 0.0f, 1.0f, 20.0f, 170.0f};
    // (0, 0)-(100, 50) at (150, 100): red through the mask (no surface), the mask stretched over it.
    buffer.State(1).iMask = 0;
    buffer.Primitive(0.0f, 0.0f, 100.0f, 50.0f, at, red);
    EditLayer(buffer, 0, [](PrimitiveBuffer::Layer &layer) {
        layer.mask[0] = 1.0f / 100.0f;
        layer.mask[3] = 1.0f / 50.0f;
    });
    // At (20, 20): red at alpha 0.5 through the mask turned: its u follows y, its v x.
    buffer.State(1).iMask = 0;
    buffer.Primitive(0.0f, 0.0f, 100.0f, 50.0f, corner, halfRed);
    EditLayer(buffer, 1, [](PrimitiveBuffer::Layer &layer) {
        layer.mask[1] = 1.0f / 100.0f;
        layer.mask[2] = 1.0f / 50.0f;
    });
    // At (150, 170): the surface stretched over it (green where x < 50) under an orange layer, through the mask turned as
    // the second state's (opaque where y < 25).
    PrimitiveBuffer::DrawingState &both = buffer.State(1);
    both.iSurface = 0;
    both.iMask = 0;
    buffer.Primitive(0.0f, 0.0f, 100.0f, 50.0f, below, orange);
    EditLayer(buffer, 2, [](PrimitiveBuffer::Layer &layer) {
        layer.surface[0] = 1.0f / 100.0f;
        layer.surface[3] = 1.0f / 50.0f;
        layer.mask[1] = 1.0f / 100.0f;
        layer.mask[2] = 1.0f / 50.0f;
    });
    // At (20, 100): the accent colour through the constant mask.
    buffer.State(1).iMask = 0;
    buffer.Primitive(0.0f, 0.0f, 100.0f, 50.0f, left, accent);
    // At (20, 170): a surface and a mask, both matrices 0, under an orange layer.
    PrimitiveBuffer::DrawingState &constant = buffer.State(1);
    constant.iSurface = 0;
    constant.iMask = 0;
    buffer.Primitive(0.0f, 0.0f, 100.0f, 50.0f, leftBelow, orange);
    s_hSurfaceSection = buffer.WriteSection(8192, 0, &s_cbSurfacePrimitives);
    s_hSurfaceHandle = CreateEventW(nullptr, FALSE, FALSE, nullptr);

    const Scene::Script script = {"primitive group mask", Scene::Color(0, 0, 1), BuildMaskedGroup, nullptr};
    Played played;
    if (Play(script, c_flagsNoOcclusion, played))
    {
        ExpectPixel(played.pTarget, 175, 125, 0xFF0000FF);       // no buffer yet: nothing drawn

        static DWORD s_rgPixels[c_surfaceWidth * c_surfaceHeight];
        for (UINT i = 0; i < c_surfaceWidth * c_surfaceHeight; ++i)
            s_rgPixels[i] = i % c_surfaceWidth < c_surfaceWidth / 2 ? c_surfaceColor : 0;
        s_hSurfaceBuffer = MakeSharedTexture(played.pServer->pComposition, s_rgPixels);
        CHECK(s_hSurfaceBuffer != nullptr);
        const DCompStream::SurfaceFormat &f = SurfaceFormat10240();
        BYTE record[264] = {};
        UINT luid = 0x5EED, alphaPremultiplied = 1, dxHandle = f.typeDxHandle;
        UINT64 binding = 1;
        HRGN hrgn = CreateRectRgn(0, 0, c_surfaceWidth, c_surfaceHeight);
        memcpy(record + f.ibLuid, &luid, sizeof(luid));
        memcpy(record + f.ibBinding, &binding, sizeof(binding));
        memcpy(record + f.ibAttributes, &alphaPremultiplied, sizeof(alphaPremultiplied));
        memcpy(record + f.ibRealization, &dxHandle, sizeof(dxHandle));
        memcpy(record + f.ibRealization + f.ibRealizationAdapter, &s_surfaceAdapter, sizeof(s_surfaceAdapter));
        memcpy(record + f.ibDirtyRegion, &hrgn, sizeof(hrgn));
        DCompSurfaces::ProcessUpdates(played.pServer->pComposition, f, record, 1, 1);
        CHECK_EQ(DCompSurfaces::GetCounts().failed, 0ull);

        CHECK_EQ(RenderFrame(played), S_OK);
        ExpectPixel(played.pTarget, 175, 125, 0xFFFF0000);       // the colour where the mask is opaque
        ExpectPixel(played.pTarget, 225, 125, 0xFF0000FF);       // and nothing where it is transparent
        ExpectPixel(played.pTarget, 45, 30, 0xFF80007F, 3);      // half red over blue where the turned mask is opaque
        ExpectPixel(played.pTarget, 45, 60, 0xFF0000FF);         // and nothing where it is transparent
        // A surface and a mask, both varying: the green surface times orange where both are opaque, and nothing where
        // either is transparent.
        ExpectPixel(played.pTarget, 175, 180, 0xFF206000, 2);
        ExpectPixel(played.pTarget, 175, 210, 0xFF0000FF);       // the mask transparent, the surface opaque
        ExpectPixel(played.pTarget, 225, 180, 0xFF0000FF);       // the surface transparent, the mask opaque
        ExpectPixel(played.pTarget, 70, 125, 0xFF0078D6, 2);     // the accent colour through the constant mask
        ExpectPixel(played.pTarget, 70, 195, 0xFF206000, 2);     // the green texel times orange
        ExpectPixel(played.pTarget, 290, 40, 0xFFFF0000);        // the Windows 7 rectangle after the group
        ExpectPixel(played.pTarget, 265, 40, 0xFF0000FF);

        CHECK_EQ(RenderFrame(played), S_OK);                     // the next frame, with the same drawing context
        ExpectPixel(played.pTarget, 175, 180, 0xFF206000, 2);
        ExpectPixel(played.pTarget, 175, 210, 0xFF0000FF);
        ExpectPixel(played.pTarget, 290, 40, 0xFFFF0000);
        ExpectPixel(played.pTarget, 175, 125, 0xFFFF0000);
    }
    Finish(played);
    DCompSurfaces::Reset();
    if (s_hSurfaceBuffer)
        CloseHandle(s_hSurfaceBuffer);
    CloseHandle(s_hSurfaceHandle);
    CloseHandle(s_hSurfaceSection);
    s_hSurfaceBuffer = nullptr;
    BindPlatformFakes();
}

// PORT10: a mask of one byte a pixel (DXGI_FORMAT_A8_UNORM), as XAML's glyph masks were on an NVIDIA adapter (VMware's
// has BGRA masks). dwmcore knew no such format and opened no buffer of it, so XAML's text, icons and rounded shapes were
// missing (Magnifier's toolbar was white). The mask is on the display's adapter, then on WARP, from where it reaches the
// display's device through system memory.
TEST(Render_PrimitiveGroupAlphaOnlyMask)
{
    PrimitiveBufferBuilder buffer;
    buffer.header.cSurfaces = 1;
    buffer.header.cMaskSurfaces = 1;
    const float red[4] = {1.0f, 0.0f, 0.0f, 1.0f};
    const float at[6] = {1.0f, 0.0f, 0.0f, 1.0f, 150.0f, 100.0f};
    // (0, 0)-(100, 50) at (150, 100): red through the mask, stretched over it.
    buffer.State(1).iMask = 0;
    buffer.Primitive(0.0f, 0.0f, 100.0f, 50.0f, at, red);
    EditLayer(buffer, 0, [](PrimitiveBuffer::Layer &layer) {
        layer.mask[0] = 1.0f / 100.0f;
        layer.mask[3] = 1.0f / 50.0f;
    });
    // Opaque in the left half, half covered in the right, transparent in the last ten rows.
    static BYTE s_rgCoverage[c_surfaceWidth * c_surfaceHeight];
    for (UINT i = 0; i < c_surfaceWidth * c_surfaceHeight; ++i)
        s_rgCoverage[i] = i % c_surfaceWidth < c_surfaceWidth / 2 ? 0xFF : 0x80;
    memset(s_rgCoverage + c_surfaceWidth * (c_surfaceHeight - 10), 0, c_surfaceWidth * 10);

    for (UINT iAdapter = 0; iAdapter < 2; ++iAdapter)
    {
        Platform::SetOsBuildForTests(Platform::c_build10240);
        void **ppValidate = Platform::SlotForTests("ValidateCompositionSurfaceHandle");
        void **ppQuery = Platform::SlotForTests("QueryCompositionSurfaceBinding");
        void **ppOpen = Platform::SlotForTests("OpenCompositionSurfaceSwapChainHandleInfo");
        CHECK(ppValidate && ppQuery && ppOpen);
        if (!ppValidate || !ppQuery || !ppOpen)
            break;
        *ppValidate = (void *)&FakeValidateSurface;
        *ppQuery = (void *)&FakeQueryBinding;
        *ppOpen = (void *)&FakeOpenSwapChainHandles;
        DCompSurfaces::Reset();

        s_hSurfaceSection = buffer.WriteSection(8192, 0, &s_cbSurfacePrimitives);
        s_hSurfaceHandle = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        ID3D10Device1 *pWarp = nullptr;
        ID3D11Device *pWarp11 = nullptr;
        IDXGIDevice *pDxgiDevice = nullptr;
        IDXGIAdapter *pAdapter = nullptr;
        ID3D11Texture2D *pTexture = nullptr;
        IDXGIResource1 *pResource = nullptr;
        const Scene::Script script = {"alpha-only mask", Scene::Color(0, 0, 1), BuildMaskedGroup, nullptr};
        Played played;
        if (Play(script, c_flagsNoOcclusion, played))
        {
            if (!iAdapter)
            {
                s_hSurfaceBuffer =
                    MakeSharedTexture(played.pServer->pComposition, s_rgCoverage, DXGI_FORMAT_A8_UNORM, 1);
            }
            else
            {
                CHECK_EQ(D3D10CreateDevice1(nullptr, D3D10_DRIVER_TYPE_WARP, nullptr, D3D10_CREATE_DEVICE_BGRA_SUPPORT,
                                            D3D10_FEATURE_LEVEL_10_1, D3D10_1_SDK_VERSION, &pWarp),
                         S_OK);
                if (pWarp)
                {
                    CHECK_EQ(pWarp->QueryInterface(__uuidof(ID3D11Device), (void **)&pWarp11), S_OK);
                    CHECK_EQ(pWarp->QueryInterface(__uuidof(IDXGIDevice), (void **)&pDxgiDevice), S_OK);
                }
                DXGI_ADAPTER_DESC desc = {};
                if (pDxgiDevice && SUCCEEDED(pDxgiDevice->GetAdapter(&pAdapter)))
                    CHECK_EQ(pAdapter->GetDesc(&desc), S_OK);
                memcpy(&s_surfaceAdapter, &desc.AdapterLuid, sizeof(s_surfaceAdapter));
                D3D11_TEXTURE2D_DESC texture = {c_surfaceWidth, c_surfaceHeight, 1, 1, DXGI_FORMAT_A8_UNORM, {1, 0},
                                                D3D11_USAGE_DEFAULT,
                                                D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET, 0,
                                                D3D11_RESOURCE_MISC_SHARED_NTHANDLE | D3D11_RESOURCE_MISC_SHARED};
                D3D11_SUBRESOURCE_DATA data = {s_rgCoverage, c_surfaceWidth, 0};
                if (pWarp11)
                    CHECK_EQ(pWarp11->CreateTexture2D(&texture, &data, &pTexture), S_OK);
                if (pTexture)
                    CHECK_EQ(pTexture->QueryInterface(__uuidof(IDXGIResource1), (void **)&pResource), S_OK);
                if (pResource)
                    CHECK_EQ(pResource->CreateSharedHandle(nullptr,
                                                           DXGI_SHARED_RESOURCE_READ | DXGI_SHARED_RESOURCE_WRITE,
                                                           nullptr, &s_hSurfaceBuffer),
                             S_OK);
                // The client's work done, as a client's present waits for its rendering.
                D3D10_QUERY_DESC query = {D3D10_QUERY_EVENT, 0};
                ID3D10Query *pQuery = nullptr;
                if (pWarp && SUCCEEDED(pWarp->CreateQuery(&query, &pQuery)))
                {
                    BOOL fDone = FALSE;
                    pQuery->End();
                    while (pQuery->GetData(&fDone, sizeof(fDone), 0) == S_FALSE)
                        SwitchToThread();
                    pQuery->Release();
                }
            }
            CHECK(s_hSurfaceBuffer != nullptr);

            const DCompStream::SurfaceFormat &f = SurfaceFormat10240();
            BYTE record[264] = {};
            UINT luid = 0x5EED, alphaPremultiplied = 1, dxHandle = f.typeDxHandle;
            UINT64 binding = 1;
            HRGN hrgn = CreateRectRgn(0, 0, c_surfaceWidth, c_surfaceHeight);
            memcpy(record + f.ibLuid, &luid, sizeof(luid));
            memcpy(record + f.ibBinding, &binding, sizeof(binding));
            memcpy(record + f.ibAttributes, &alphaPremultiplied, sizeof(alphaPremultiplied));
            memcpy(record + f.ibRealization, &dxHandle, sizeof(dxHandle));
            memcpy(record + f.ibRealization + f.ibRealizationAdapter, &s_surfaceAdapter, sizeof(s_surfaceAdapter));
            memcpy(record + f.ibDirtyRegion, &hrgn, sizeof(hrgn));
            DCompSurfaces::ProcessUpdates(played.pServer->pComposition, f, record, 1, 1);
            CHECK_EQ(DCompSurfaces::GetCounts().failed, 0ull);
            CHECK_EQ(DCompSurfaces::GetCounts().buffersOpened, 1ull);

            CHECK_EQ(RenderFrame(played), S_OK);
            ExpectPixel(played.pTarget, 175, 110, 0xFFFF0000);       // opaque
            ExpectPixel(played.pTarget, 225, 110, 0xFF80007F, 2);    // half covered
            ExpectPixel(played.pTarget, 175, 145, 0xFF0000FF);       // transparent
        }
        Finish(played);
        DCompSurfaces::Reset();
        if (s_hSurfaceBuffer)
            CloseHandle(s_hSurfaceBuffer);
        CloseHandle(s_hSurfaceHandle);
        CloseHandle(s_hSurfaceSection);
        s_hSurfaceBuffer = nullptr;
        if (pResource)
            pResource->Release();
        if (pTexture)
            pTexture->Release();
        if (pAdapter)
            pAdapter->Release();
        if (pDxgiDevice)
            pDxgiDevice->Release();
        if (pWarp11)
            pWarp11->Release();
        if (pWarp)
            pWarp->Release();
    }
    BindPlatformFakes();
}

// PORT10: a surface whose buffer was presented when no update could reach this DWM (presented before it started, or
// before its surface was resolved again; docs/dcomp-plan.md D2g, Start's atlases after a restart). A bitmap that names it
// asks the kernel for the buffer it shows (10240's QueryRenderingRealization, DCompSurfaces::EnsureShown) and shows it,
// with no frame update at all.
namespace
{
    bool s_fPresented;
    HMIL_RESOURCE s_hQueriedBitmap;

    HRESULT WINAPI FakeQueryRenderingRealization(HANDLE, void *pUpdate)
    {
        const DCompStream::SurfaceFormat &f = SurfaceFormat10240();
        BYTE *pb = static_cast<BYTE *>(pUpdate);
        memset(pb, 0, f.cbUpdate);
        if (!s_fPresented)
            return S_OK;                    // no rendering buffer: realization type 0
        UINT luid = 0x5EED, alphaPremultiplied = 1, dxHandle = f.typeDxHandle;
        UINT64 binding = 1;
        memcpy(pb + f.ibLuid, &luid, sizeof(luid));
        memcpy(pb + f.ibBinding, &binding, sizeof(binding));
        memcpy(pb + f.ibAttributes, &alphaPremultiplied, sizeof(alphaPremultiplied));
        memcpy(pb + f.ibRealization, &dxHandle, sizeof(dxHandle));
        memcpy(pb + f.ibRealization + f.ibRealizationAdapter, &s_surfaceAdapter, sizeof(s_surfaceAdapter));
        return S_OK;
    }

    void BuildQueriedSurface(Scene::Builder &b, HMIL_RESOURCE hRoot)
    {
        Scene::ISink *pSink = b.Sink();
        s_hQueriedBitmap = pSink->Create(TYPE_COMPOSITIONSURFACEBITMAP);
        MILCMD_COMPOSITIONSURFACEBITMAP bitmap = {MilCmdCompositionSurfaceBitmap, s_hQueriedBitmap,
                                                  reinterpret_cast<UINT64>(s_hSurfaceHandle), 0};
        pSink->Send(&bitmap, sizeof(bitmap));
        HMIL_RESOURCE hContent = b.Visual(hRoot, 20, 20);
        MILCMD_VISUAL_HANDLE setContent = {MilCmdVisualSetContent, hContent, s_hQueriedBitmap};
        pSink->Send(&setContent, sizeof(setContent));
    }
}

TEST(Render_CompositionSurfaceQueried)
{
    Platform::SetOsBuildForTests(Platform::c_build10240);
    void **ppValidate = Platform::SlotForTests("ValidateCompositionSurfaceHandle");
    void **ppQuery = Platform::SlotForTests("QueryCompositionSurfaceBinding");
    void **ppOpen = Platform::SlotForTests("OpenCompositionSurfaceSwapChainHandleInfo");
    void **ppRendering = Platform::SlotForTests("QueryCompositionSurfaceRenderingRealization");
    CHECK(ppValidate && ppQuery && ppOpen && ppRendering);
    if (!ppValidate || !ppQuery || !ppOpen || !ppRendering)
    {
        BindPlatformFakes();
        return;
    }
    *ppValidate = (void *)&FakeValidateSurface;
    *ppQuery = (void *)&FakeQueryBinding;
    *ppOpen = (void *)&FakeOpenSwapChainHandles;
    *ppRendering = (void *)&FakeQueryRenderingRealization;
    DCompSurfaces::Reset();
    s_fPresented = false;
    s_hSurfaceHandle = CreateEventW(nullptr, FALSE, FALSE, nullptr);

    const Scene::Script script = {"queried composition surface", Scene::Color(0, 0, 1), BuildQueriedSurface, nullptr};
    Played played;
    if (Play(script, c_flagsNoOcclusion, played))
    {
        ExpectPixel(played.pTarget, 30, 30, 0xFF0000FF);        // nothing presented: nothing shown
        CHECK_EQ(DCompSurfaces::GetCounts().queried, 1ull);

        // Presented, with no update: the bitmap named again asks the kernel, and the buffer shows.
        s_hSurfaceBuffer = MakeSharedTexture(played.pServer->pComposition);
        CHECK(s_hSurfaceBuffer != nullptr);
        s_fPresented = true;
        MILCMD_COMPOSITIONSURFACEBITMAP again = {MilCmdCompositionSurfaceBitmap, s_hQueriedBitmap,
                                                 reinterpret_cast<UINT64>(s_hSurfaceHandle), 0};
        played.pSink->Send(&again, sizeof(again), nullptr, 0);
        played.pSink->Commit();
        const DCompSurfaces::Counts &counts = DCompSurfaces::GetCounts();
        CHECK_EQ(counts.queried, 2ull);
        CHECK_EQ(counts.updates, 0ull);
        CHECK_EQ(counts.buffersOpened, 1ull);
        CHECK_EQ(RenderFrame(played), S_OK);
        ExpectPixel(played.pTarget, 30, 30, c_surfaceColor);
    }
    Finish(played);
    DCompSurfaces::Reset();
    if (s_hSurfaceBuffer)
        CloseHandle(s_hSurfaceBuffer);
    CloseHandle(s_hSurfaceHandle);
    s_hSurfaceBuffer = nullptr;
    BindPlatformFakes();
}

namespace
{
    void BuildNothing(Scene::Builder &, HMIL_RESOURCE)
    {
    }
}

// PORT10: a surface bound before the target has made its device (docs/dcomp-plan.md §10, "Settings after a restart of our
// DWM"): after a restart, the kernel replays every surface in the first frame, and DCompSurfaces makes the composition's
// device to open the buffers. The surface keeps that device: when it let it go, the device's last reference went with
// it, taking the buffers' textures, and the target made a new device that drew nothing for the surface.
TEST(Render_CompositionSurfaceBeforeTarget)
{
    Platform::SetOsBuildForTests(Platform::c_build10240);
    void **ppValidate = Platform::SlotForTests("ValidateCompositionSurfaceHandle");
    void **ppQuery = Platform::SlotForTests("QueryCompositionSurfaceBinding");
    void **ppOpen = Platform::SlotForTests("OpenCompositionSurfaceSwapChainHandleInfo");
    void **ppRendering = Platform::SlotForTests("QueryCompositionSurfaceRenderingRealization");
    CHECK(ppValidate && ppQuery && ppOpen && ppRendering);
    if (!ppValidate || !ppQuery || !ppOpen || !ppRendering)
    {
        BindPlatformFakes();
        return;
    }
    *ppValidate = (void *)&FakeValidateSurface;
    *ppQuery = (void *)&FakeQueryBinding;
    *ppOpen = (void *)&FakeOpenSwapChainHandles;
    *ppRendering = (void *)&FakeQueryRenderingRealization;
    DCompSurfaces::Reset();
    s_hSurfaceHandle = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    // The client's buffer, made on a device of its own (the key only picks a device; that device goes, the shared
    // texture stays with its handle), already presented when the bitmap is first named. A first scene sets up the
    // device manager, which a test run alone has not yet.
    {
        const Scene::Script warmUp = {"warm-up", Scene::Color(0, 0, 1), BuildNothing, nullptr};
        Played first;
        if (Play(warmUp, c_flagsNoOcclusion, first))
        {
            int clientKey = 0;
            s_hSurfaceBuffer = MakeSharedTexture(reinterpret_cast<CComposition *>(&clientKey));
        }
        Finish(first);
    }
    CHECK(s_hSurfaceBuffer != nullptr);
    s_fPresented = true;

    // The bitmap's surface binds when the scene's batch is processed, before the target's first frame makes its device.
    const Scene::Script script = {"composition surface before the target", Scene::Color(0, 0, 1), BuildQueriedSurface,
                                  nullptr};
    Played played;
    if (Play(script, c_flagsNoOcclusion, played))
    {
        const DCompSurfaces::Counts &counts = DCompSurfaces::GetCounts();
        CHECK_EQ(counts.buffersOpened, 1ull);
        ExpectPixel(played.pTarget, 30, 30, c_surfaceColor);
        ExpectPixel(played.pTarget, 100, 100, 0xFF0000FF);
    }
    Finish(played);
    DCompSurfaces::Reset();
    if (s_hSurfaceBuffer)
        CloseHandle(s_hSurfaceBuffer);
    CloseHandle(s_hSurfaceHandle);
    s_hSurfaceBuffer = nullptr;
    BindPlatformFakes();
}

// PORT10: a composition surface whose buffers' device becomes unusable (CD3DDeviceLevel1::MarkUnusable: a display change
// or a lost device, which destroys every resource of the device). The target renders with a new device; the surface,
// which gets no update, opens its buffer again on it from the kernel's record (DCompSurfaces::RecoverLostBuffers, each
// kernel frame, as 10240's CCompositionSurfaceInfo::NotifyInvalidResource and EnsureBitmapRealization) and shows it again.
TEST(Render_CompositionSurfaceDeviceLost)
{
    Platform::SetOsBuildForTests(Platform::c_build10240);
    void **ppValidate = Platform::SlotForTests("ValidateCompositionSurfaceHandle");
    void **ppQuery = Platform::SlotForTests("QueryCompositionSurfaceBinding");
    void **ppOpen = Platform::SlotForTests("OpenCompositionSurfaceSwapChainHandleInfo");
    void **ppRendering = Platform::SlotForTests("QueryCompositionSurfaceRenderingRealization");
    CHECK(ppValidate && ppQuery && ppOpen && ppRendering);
    if (!ppValidate || !ppQuery || !ppOpen || !ppRendering)
    {
        BindPlatformFakes();
        return;
    }
    *ppValidate = (void *)&FakeValidateSurface;
    *ppQuery = (void *)&FakeQueryBinding;
    *ppOpen = (void *)&FakeOpenSwapChainHandles;
    *ppRendering = (void *)&FakeQueryRenderingRealization;
    DCompSurfaces::Reset();
    s_fPresented = false;
    s_hSurfaceHandle = CreateEventW(nullptr, FALSE, FALSE, nullptr);

    const Scene::Script script = {"composition surface, device lost", Scene::Color(0, 0, 1), BuildQueriedSurface, nullptr};
    Played played;
    if (Play(script, c_flagsNoOcclusion, played))
    {
        CComposition *pComposition = played.pServer->pComposition;
        s_hSurfaceBuffer = MakeSharedTexture(pComposition);
        CHECK(s_hSurfaceBuffer != nullptr);
        s_fPresented = true;
        MILCMD_COMPOSITIONSURFACEBITMAP again = {MilCmdCompositionSurfaceBitmap, s_hQueriedBitmap,
                                                 reinterpret_cast<UINT64>(s_hSurfaceHandle), 0};
        played.pSink->Send(&again, sizeof(again), nullptr, 0);
        played.pSink->Commit();
        CHECK_EQ(RenderFrame(played), S_OK);
        ExpectPixel(played.pTarget, 30, 30, c_surfaceColor);

        // The device the buffer is open on (the composition's, as DCompSurfaces takes it) becomes unusable.
        GUID key = {};
        memcpy(&key, &pComposition, sizeof(pComposition));
        const CDisplaySet *pSet = nullptr;
        const CDisplay *pDisplay = nullptr;
        CD3DDeviceLevel1 *pDevice = nullptr;
        CHECK_EQ(g_DisplayManager.GetCurrentDisplaySet(&pSet), S_OK);
        if (pSet && SUCCEEDED(pSet->GetDisplay(0, &pDisplay)))
        {
            CD3DDeviceManager *pManager = CD3DDeviceManager::Get();
            CHECK_EQ(pManager->GetD3DDeviceCreationParams(key, nullptr, 0x10, pDisplay->GetLuid(), &pDevice), S_OK);
            CD3DDeviceManager::Release();
            pSet->Release();
        }
        if (pSet)
            pSet->Release();
        CHECK(pDevice != nullptr);
        if (pDevice)
        {
            pDevice->MarkUnusable(false);
            pDevice->Release();
        }

        // The target's frame fails and it stops drawing until its window is invalidated (udwm's answer to the
        // WM_PAINT the target asks for); then it renders with a new device, and the surface opens its buffer again on
        // that device and is drawn.
        LONG mark = g_nCurrentStackCaptureIndex;
        bool fPresent = false;
        HRESULT hr = played.pTarget->Render(&fPresent);
        if (SUCCEEDED(hr))
            hr = played.pTarget->Present();
        CHECK_EQ(hr, MILERR_NO_HARDWARE_DEVICE);
        if (hr != MILERR_NO_HARDWARE_DEVICE)
            PrintTraces(mark);
        MILCMD_TARGET_INVALIDATE invalidate = {MilCmdTargetInvalidate, 0, {0, 0, Scene::c_width, Scene::c_height}};
        CHECK_EQ(played.pTarget->ProcessInvalidate(nullptr, &invalidate, nullptr, 0), S_OK);
        DCompSurfaces::RecoverLostBuffers(pComposition);
        const DCompSurfaces::Counts &counts = DCompSurfaces::GetCounts();
        CHECK_EQ(counts.recovered, 1ull);
        CHECK_EQ(counts.buffersOpened, 2ull);
        CHECK_EQ(RenderFrame(played), S_OK);
        ExpectPixel(played.pTarget, 100, 100, 0xFF0000FF);
        ExpectPixel(played.pTarget, 30, 30, c_surfaceColor);
        DCompSurfaces::RecoverLostBuffers(pComposition);    // nothing lost any more
        CHECK_EQ(DCompSurfaces::GetCounts().recovered, 1ull);
    }
    Finish(played);
    DCompSurfaces::Reset();
    if (s_hSurfaceBuffer)
        CloseHandle(s_hSurfaceBuffer);
    CloseHandle(s_hSurfaceHandle);
    s_hSurfaceBuffer = nullptr;
    BindPlatformFakes();
}

// PORT10: a plane seen in perspective (docs/dcomp-plan.md D4). A visual at (100, 60) with a red primitive group of
// 120 x 120 has, as its effect, a rotation by 60 degrees about the vertical line through its middle under a perspective
// of depth 200: its content goes through an intermediate and Windows 7's 3D mesh path. Inside the projected
// quadrilateral (Matrix3D's corners, inset) it is red; outside, the blue clear colour; the near edge stands taller than
// the far one.
namespace
{
    HANDLE s_hPerspectiveSection;
    UINT s_cbPerspectivePrimitives;

    float s_rTurnDegrees = 60.0f;

    // Translate(-60, 0, 0) · RotationY(s_rTurnDegrees) · Perspective(200) · Translate(60, 0, 0), row vectors.
    void SetToTurnedInPerspective(CBaseMatrix *pMatrix)
    {
        const float rAngle = s_rTurnDegrees * 3.14159265f / 180.0f;
        CBaseMatrix toCenter, rotation, perspective, back;
        Matrix3D::SetToTranslation(&toCenter, -60.0f, 0.0f, 0.0f);
        rotation.SetToIdentity();
        rotation.m[0] = cosf(rAngle);
        rotation.m[2] = -sinf(rAngle);
        rotation.m[8] = sinf(rAngle);
        rotation.m[10] = cosf(rAngle);
        perspective.SetToIdentity();
        perspective.m[11] = -1.0f / 200.0f;
        Matrix3D::SetToTranslation(&back, 60.0f, 0.0f, 0.0f);
        pMatrix->SetToMultiplyResult(toCenter, rotation);
        pMatrix->Multiply(perspective);
        pMatrix->Multiply(back);
    }

    void BuildPerspective(Scene::Builder &b, HMIL_RESOURCE hRoot)
    {
        Scene::ISink *pSink = b.Sink();
        HMIL_RESOURCE hSection = pSink->Create(TYPE_SHAREDSECTION);
        HMIL_RESOURCE hGroup = pSink->Create(TYPE_PRIMITIVEGROUP);
        MILCMD_SHAREDSECTION section = {MilCmdSharedSection, hSection,
                                        reinterpret_cast<UINT64>(s_hPerspectiveSection), 8192};
        pSink->Send(&section, sizeof(section));
        MILCMD_PRIMITIVEGROUP_ADDPRIMITIVES add = {MilCmdPrimitiveGroupAddPrimitives, hGroup, hSection,
                                                   s_cbPerspectivePrimitives, 0};
        pSink->Send(&add, sizeof(add));
        MILCMD_PRIMITIVEGROUP_SETBOUNDSRECT bounds = {MilCmdPrimitiveGroupSetBoundsRect, hGroup, 0.0f, 0.0f, 120.0f, 120.0f};
        pSink->Send(&bounds, sizeof(bounds));

        HMIL_RESOURCE hTurn = pSink->Create(TYPE_MATRIXTRANSFORM3D);
        CBaseMatrix turn;
        SetToTurnedInPerspective(&turn);
        MILCMD_MATRIXTRANSFORM3D matrix = {MilCmdMatrixTransform3D, hTurn, {}};
        memcpy(&matrix.matrix, turn.m, sizeof(turn.m));
        pSink->Send(&matrix, sizeof(matrix));

        HMIL_RESOURCE hVisual = b.Visual(hRoot, 100.0, 60.0);
        MILCMD_VISUAL_HANDLE setContent = {MilCmdVisualSetContent, hVisual, hGroup};
        pSink->Send(&setContent, sizeof(setContent));
        MILCMD_VISUAL_SETEFFECT setEffect = {MilCmdVisualSetEffect, hVisual, hTurn};
        pSink->Send(&setEffect, sizeof(setEffect));
    }
}

TEST(Render_Perspective)
{
    PrimitiveBufferBuilder buffer;
    const float red[4] = {1.0f, 0.0f, 0.0f, 1.0f};
    buffer.State(1);
    buffer.Primitive(0.0f, 0.0f, 120.0f, 120.0f, PrimitiveBufferBuilder::c_identity, red);
    s_hPerspectiveSection = buffer.WriteSection(8192, 0, &s_cbPerspectivePrimitives);
    CHECK(s_hPerspectiveSection != nullptr);

    // Where the walkers put the content: the effect, then the visual's offset.
    CBaseMatrix world, offset;
    SetToTurnedInPerspective(&world);
    Matrix3D::SetToTranslation(&offset, 100.0f, 60.0f, 0.0f);
    world.Multiply(offset);
    CHECK(Matrix3D::IsProjective(world));
    auto at = [&](float x, float y) {
        MilPoint2F point = {};
        CHECK(Matrix3D::TransformPoint(world, x, y, &point));
        return point;
    };

    const Scene::Script script = {"perspective", Scene::Color(0, 0, 1), BuildPerspective, nullptr};
    Played played;
    if (Play(script, c_flagsNoOcclusion, played))
    {
        const float rgInset[3] = {10.0f, 60.0f, 110.0f};
        for (float x : rgInset)
        {
            for (float y : rgInset)
            {
                MilPoint2F inside = at(x, y);
                ExpectPixel(played.pTarget, static_cast<int>(inside.X), static_cast<int>(inside.Y), 0xFFFF0000);
            }
        }
        // Past the plane's projected left and right edges, and above and below its nearer and farther edges.
        MilPoint2F left = at(0.0f, 60.0f), right = at(120.0f, 60.0f);
        ExpectPixel(played.pTarget, static_cast<int>(left.X) - 4, static_cast<int>(left.Y), 0xFF0000FF);
        ExpectPixel(played.pTarget, static_cast<int>(right.X) + 4, static_cast<int>(right.Y), 0xFF0000FF);
        MilPoint2F leftTop = at(0.0f, 0.0f), rightTop = at(120.0f, 0.0f);
        float rLeftHeight = 2.0f * (left.Y - leftTop.Y), rRightHeight = 2.0f * (right.Y - rightTop.Y);
        CHECK(rLeftHeight > 125.0f && rRightHeight < 115.0f);   // one edge nearer the eye than the other
        ExpectPixel(played.pTarget, static_cast<int>(right.X) - 3, static_cast<int>(rightTop.Y) - 4, 0xFF0000FF);
        ExpectPixel(played.pTarget, static_cast<int>(left.X) + 3, static_cast<int>(leftTop.Y) + 4, 0xFFFF0000);
        ExpectPixel(played.pTarget, 5, 5, 0xFF0000FF);
    }
    Finish(played);
    CloseHandle(s_hPerspectiveSection);
}

// The same plane turned 135 degrees: its back, mirrored, where the matrix puts it (a back face shows by default).
TEST(Render_PerspectiveBackFace)
{
    PrimitiveBufferBuilder buffer;
    const float red[4] = {1.0f, 0.0f, 0.0f, 1.0f};
    buffer.State(1);
    buffer.Primitive(0.0f, 0.0f, 120.0f, 120.0f, PrimitiveBufferBuilder::c_identity, red);
    s_hPerspectiveSection = buffer.WriteSection(8192, 0, &s_cbPerspectivePrimitives);
    CHECK(s_hPerspectiveSection != nullptr);
    s_rTurnDegrees = 135.0f;

    CBaseMatrix world, offset;
    SetToTurnedInPerspective(&world);
    Matrix3D::SetToTranslation(&offset, 100.0f, 60.0f, 0.0f);
    world.Multiply(offset);
    const Scene::Script script = {"perspective, back face", Scene::Color(0, 0, 1), BuildPerspective, nullptr};
    Played played;
    if (Play(script, c_flagsNoOcclusion, played))
    {
        const float rgInset[3] = {20.0f, 60.0f, 100.0f};
        for (float x : rgInset)
        {
            MilPoint2F inside = {};
            CHECK(Matrix3D::TransformPoint(world, x, 60.0f, &inside));
            ExpectPixel(played.pTarget, static_cast<int>(inside.X), static_cast<int>(inside.Y), 0xFFFF0000);
        }
    }
    Finish(played);
    CloseHandle(s_hPerspectiveSection);
    s_rTurnDegrees = 60.0f;
}

// PORT10: a visual's clip is not turned with its effect's 3D transform (CMilVisual.h), as Windows' DWM draws it: a red
// 40 x 40 square at (20, 20) scaled by 2 by its effect group, under a clip of (0, 0, 30, 30): red to (50, 50) only.
namespace
{
    void BuildClipAndEffectTransform(Scene::Builder &b, HMIL_RESOURCE hRoot)
    {
        Scene::ISink *pSink = b.Sink();
        HMIL_RESOURCE hVisual = b.Visual(hRoot, 20.0, 20.0);
        Scene::RenderData data;
        data.DrawRectangle({0.0, 0.0, 40.0, 40.0}, b.Solid(Scene::Color(1, 0, 0)));
        b.Content(hVisual, data);
        b.Clip(hVisual, b.RectGeometry({0.0, 0.0, 30.0, 30.0}));
        HMIL_RESOURCE hScale = pSink->Create(TYPE_SCALETRANSFORM);
        MILCMD_SCALETRANSFORM scale = {MilCmdScaleTransform, hScale, 2.0, 2.0};
        pSink->Send(&scale, sizeof(scale));
        HMIL_RESOURCE hEffect = pSink->Create(TYPE_EFFECTGROUP);
        MILCMD_EFFECTGROUP effect = {MilCmdEffectGroup, hEffect, 1.0, 0, hScale};
        pSink->Send(&effect, sizeof(effect));
        MILCMD_VISUAL_SETEFFECT setEffect = {MilCmdVisualSetEffect, hVisual, hEffect};
        pSink->Send(&setEffect, sizeof(setEffect));
    }
}

TEST(Render_ClipAndEffectTransform)
{
    const Scene::Script script = {"clip and effect transform", Scene::Color(0, 0, 1), BuildClipAndEffectTransform, nullptr};
    Played played;
    if (Play(script, c_flagsNoOcclusion, played))
    {
        ExpectPixel(played.pTarget, 45, 45, 0xFFFF0000);
        ExpectPixel(played.pTarget, 55, 45, 0xFF0000FF);    // past the clip, which the scale does not move
        ExpectPixel(played.pTarget, 45, 55, 0xFF0000FF);
    }
    Finish(played);
}

// PORT10: overlapping siblings, each at half opacity through its effect group, over white: red, blue, and blue over red
// where they overlap.
namespace
{
    HMIL_RESOURCE HalfOpaqueSquare(Scene::Builder &b, HMIL_RESOURCE hRoot, double x, double y, const D3DCOLORVALUE &color)
    {
        Scene::ISink *pSink = b.Sink();
        HMIL_RESOURCE hVisual = b.Visual(hRoot, x, y);
        Scene::RenderData data;
        data.DrawRectangle({0.0, 0.0, 80.0, 80.0}, b.Solid(color));
        b.Content(hVisual, data);
        HMIL_RESOURCE hEffect = pSink->Create(TYPE_EFFECTGROUP);
        MILCMD_EFFECTGROUP effect = {MilCmdEffectGroup, hEffect, 0.5, 0, 0};
        pSink->Send(&effect, sizeof(effect));
        MILCMD_VISUAL_SETEFFECT setEffect = {MilCmdVisualSetEffect, hVisual, hEffect};
        pSink->Send(&setEffect, sizeof(setEffect));
        return hVisual;
    }

    void BuildOverlappingOpacity(Scene::Builder &b, HMIL_RESOURCE hRoot)
    {
        HalfOpaqueSquare(b, hRoot, 20.0, 20.0, Scene::Color(1, 0, 0));
        HalfOpaqueSquare(b, hRoot, 60.0, 60.0, Scene::Color(0, 0, 1));
    }
}

TEST(Render_OverlappingOpacity)
{
    const Scene::Script script = {"overlapping opacity", Scene::Color(1, 1, 1), BuildOverlappingOpacity, nullptr};
    Played played;
    if (Play(script, c_flagsNoOcclusion, played))
    {
        ExpectPixel(played.pTarget, 40, 40, 0xFFFF8080, 2);     // red
        ExpectPixel(played.pTarget, 120, 120, 0xFF8080FF, 2);   // blue
        ExpectPixel(played.pTarget, 80, 80, 0xFF8040BF, 2);     // blue over red
    }
    Finish(played);
}

// PORT10: a 2D transform where a 3D one goes, as 10240's CTransform is a CTransform3D: a red 40 x 40 square at (20, 20)
// whose effect group's 3D transform is a 3D group of a 2D scale by 2 in x, (20, 20)-(100, 60) on blue.
namespace
{
    void BuildTransform2DIn3D(Scene::Builder &b, HMIL_RESOURCE hRoot)
    {
        Scene::ISink *pSink = b.Sink();
        HMIL_RESOURCE hVisual = b.Visual(hRoot, 20.0, 20.0);
        Scene::RenderData data;
        data.DrawRectangle({0.0, 0.0, 40.0, 40.0}, b.Solid(Scene::Color(1, 0, 0)));
        b.Content(hVisual, data);
        HMIL_RESOURCE hScale = pSink->Create(TYPE_SCALETRANSFORM);
        MILCMD_SCALETRANSFORM scale = {MilCmdScaleTransform, hScale, 2.0, 1.0};
        pSink->Send(&scale, sizeof(scale));
        HMIL_RESOURCE hGroup = pSink->Create(TYPE_TRANSFORM3DGROUP);
        MILCMD_TRANSFORM3DGROUP group = {MilCmdTransform3DGroup, hGroup, sizeof(UINT)};
        pSink->Send(&group, sizeof(group), &hScale, sizeof(hScale));
        HMIL_RESOURCE hEffect = pSink->Create(TYPE_EFFECTGROUP);
        MILCMD_EFFECTGROUP effect = {MilCmdEffectGroup, hEffect, 1.0, 0, hGroup};
        pSink->Send(&effect, sizeof(effect));
        MILCMD_VISUAL_SETEFFECT setEffect = {MilCmdVisualSetEffect, hVisual, hEffect};
        pSink->Send(&setEffect, sizeof(setEffect));
    }
}

TEST(Render_Transform2DIn3D)
{
    const Scene::Script script = {"2D transform in 3D", Scene::Color(0, 0, 1), BuildTransform2DIn3D, nullptr};
    Played played;
    if (Play(script, c_flagsNoOcclusion, played))
    {
        ExpectPixel(played.pTarget, 30, 40, 0xFFFF0000);
        ExpectPixel(played.pTarget, 90, 40, 0xFFFF0000);
        ExpectPixel(played.pTarget, 110, 40, 0xFF0000FF);
    }
    Finish(played);
}

// PORT10: OpenDWM's opacity and backface modes drawn (docs/dcomp-plan.md D4). Two visuals at half opacity, each with
// two overlapping red primitive groups as children: in layer mode the overlap is as red as the rest (the group is made
// transparent as a whole); in multiply mode each child is drawn at half opacity, so the overlap is redder. A third
// visual turned half way round by its effect, with its back face hidden, shows nothing.
namespace
{
    HANDLE s_hModesSection;
    UINT s_cbModesPrimitives;

    HMIL_RESOURCE RedSquare(Scene::Builder &b, HMIL_RESOURCE hParent, double x, double y)
    {
        Scene::ISink *pSink = b.Sink();
        HMIL_RESOURCE hSection = pSink->Create(TYPE_SHAREDSECTION);
        HMIL_RESOURCE hGroup = pSink->Create(TYPE_PRIMITIVEGROUP);
        MILCMD_SHAREDSECTION section = {MilCmdSharedSection, hSection, reinterpret_cast<UINT64>(s_hModesSection), 8192};
        pSink->Send(&section, sizeof(section));
        MILCMD_PRIMITIVEGROUP_ADDPRIMITIVES add = {MilCmdPrimitiveGroupAddPrimitives, hGroup, hSection,
                                                   s_cbModesPrimitives, 0};
        pSink->Send(&add, sizeof(add));
        MILCMD_PRIMITIVEGROUP_SETBOUNDSRECT bounds = {MilCmdPrimitiveGroupSetBoundsRect, hGroup, 0.0f, 0.0f, 40.0f, 40.0f};
        pSink->Send(&bounds, sizeof(bounds));
        HMIL_RESOURCE hVisual = b.Visual(hParent, x, y);
        MILCMD_VISUAL_HANDLE setContent = {MilCmdVisualSetContent, hVisual, hGroup};
        pSink->Send(&setContent, sizeof(setContent));
        return hVisual;
    }

    void SetModes(Scene::ISink *pSink, HMIL_RESOURCE hVisual, UINT flags, UINT opacityMode, UINT backfaceVisibility)
    {
        MILCMD_VISUAL_SETMODES modes = {MilCmdVisualSetModes, hVisual, flags, 0, 0, opacityMode, backfaceVisibility, 0};
        pSink->Send(&modes, sizeof(modes));
    }

    void BuildModes(Scene::Builder &b, HMIL_RESOURCE hRoot)
    {
        Scene::ISink *pSink = b.Sink();
        for (UINT i = 0; i < 2; ++i)
        {
            HMIL_RESOURCE hGroup = b.Visual(hRoot, 20.0 + 120.0 * i, 20.0);
            MILCMD_VISUAL_SETALPHA alpha = {MilCmdVisualSetAlpha, hGroup, 0.5};
            pSink->Send(&alpha, sizeof(alpha));
            SetModes(pSink, hGroup, MilVisualModeFlags::Opacity, i ? MilVisualOpacityMode::Multiply : MilVisualOpacityMode::Layer, 0);
            RedSquare(b, hGroup, 0.0, 0.0);
            RedSquare(b, hGroup, 20.0, 0.0);
        }

        HMIL_RESOURCE hTurned = RedSquare(b, hRoot, 20.0, 120.0);
        HMIL_RESOURCE hTurn = pSink->Create(TYPE_ROTATETRANSFORM3D);
        MILCMD_ROTATETRANSFORM3D turn = {};
        turn.type = MilCmdRotateTransform3D;
        turn.handle = hTurn;
        turn.angle = 180.0f;
        turn.axisY = 1.0f;
        turn.centerX = 20.0f;
        pSink->Send(&turn, sizeof(turn));
        MILCMD_VISUAL_SETEFFECT setEffect = {MilCmdVisualSetEffect, hTurned, hTurn};
        pSink->Send(&setEffect, sizeof(setEffect));
        SetModes(pSink, hTurned, MilVisualModeFlags::Backface, 0, MilVisualBackfaceVisibility::Hidden);
        // The same turned square, its back face visible: it shows.
        HMIL_RESOURCE hShown = RedSquare(b, hRoot, 140.0, 120.0);
        MILCMD_VISUAL_SETEFFECT setShownEffect = {MilCmdVisualSetEffect, hShown, hTurn};
        pSink->Send(&setShownEffect, sizeof(setShownEffect));
    }
}

TEST(Render_VisualModes)
{
    PrimitiveBufferBuilder buffer;
    const float red[4] = {1.0f, 0.0f, 0.0f, 1.0f};
    buffer.State(1);
    buffer.Primitive(0.0f, 0.0f, 40.0f, 40.0f, PrimitiveBufferBuilder::c_identity, red);
    s_hModesSection = buffer.WriteSection(8192, 0, &s_cbModesPrimitives);
    CHECK(s_hModesSection != nullptr);

    const Scene::Script script = {"visual modes", Scene::Color(0, 0, 1), BuildModes, nullptr};
    Played played;
    if (Play(script, c_flagsNoOcclusion, played))
    {
        auto redAt = [&](int x, int y) { return static_cast<int>((ReadPixel(played.pTarget, x, y) >> 16) & 0xFF); };
        // Layer: the overlap (x 40-60) as red as a child alone.
        CHECK(abs(redAt(50, 40) - redAt(30, 40)) <= 2);
        CHECK(redAt(30, 40) > 100 && redAt(30, 40) < 220);
        // Multiply: the overlap redder.
        CHECK(redAt(170, 40) > redAt(150, 40) + 30);
        CHECK(abs(redAt(150, 40) - redAt(30, 40)) <= 2);
        // The hidden back face, and the shown one.
        ExpectPixel(played.pTarget, 40, 140, 0xFF0000FF);
        ExpectPixel(played.pTarget, 160, 140, 0xFFFF0000);
    }
    Finish(played);
    CloseHandle(s_hModesSection);
}

// PORT10: DirectComposition's composite modes (OpenDWM's VISUAL_SETMODES; 10240's blend states), over a red rectangle at
// x 0-100 and the blue clear colour: a white square inverting what is below (DESTINATION_INVERT: cyan over red, yellow
// over blue), and one of (0.5, 0.5, 1) keeping the minimum (MIN_BLEND: dark red over red, blue over blue).
namespace
{
    void CompositeSquare(Scene::Builder &b, HMIL_RESOURCE hRoot, double y, const D3DCOLORVALUE &color, UINT mode)
    {
        HMIL_RESOURCE hVisual = b.Visual(hRoot, 80.0, y);
        Scene::RenderData data;
        data.DrawRectangle({0.0, 0.0, 40.0, 40.0}, b.Solid(color));
        b.Content(hVisual, data);
        MILCMD_VISUAL_SETMODES modes = {MilCmdVisualSetModes, hVisual, MilVisualModeFlags::Composite, 0, mode};
        b.Sink()->Send(&modes, sizeof(modes));
    }

    void BuildCompositeModes(Scene::Builder &b, HMIL_RESOURCE hRoot)
    {
        HMIL_RESOURCE hBack = b.Visual(hRoot);
        Scene::RenderData data;
        data.DrawRectangle({0.0, 0.0, 100.0, 200.0}, b.Solid(Scene::Color(1, 0, 0)));
        b.Content(hBack, data);
        CompositeSquare(b, hRoot, 20.0, Scene::Color(1, 1, 1), MilVisualCompositeMode::DestinationInvert);
        CompositeSquare(b, hRoot, 120.0, Scene::Color(0.5f, 0.5f, 1), MilVisualCompositeMode::MinBlend);
    }
}

TEST(Render_CompositeModes)
{
    const Scene::Script script = {"composite modes", Scene::Color(0, 0, 1), BuildCompositeModes, nullptr};
    Played played;
    if (Play(script, c_flagsNoOcclusion, played))
    {
        ExpectPixel(played.pTarget, 90, 40, 0xFF00FFFF);
        ExpectPixel(played.pTarget, 110, 40, 0xFFFFFF00);
        ExpectPixel(played.pTarget, 90, 140, 0xFFBC0000);     // the brush's 0.5 is linear: 188 in sRGB
        ExpectPixel(played.pTarget, 110, 140, 0xFF0000FF);
    }
    Finish(played);
}

// PORT10: a rectangle clip with rounded corners of their own radii (MILCMD_RECTANGLEGEOMETRY_SETRADII; docs/dcomp-plan.md
// D4): a red square at (20, 20), 100 x 100, clipped by its own rectangle with a top left corner of 40 x 40 and a bottom
// right one of 20 x 40; the other two corners square.
namespace
{
    HMIL_RESOURCE s_hRoundedVisual;

    void BuildRoundedClip(Scene::Builder &b, HMIL_RESOURCE hRoot)
    {
        HMIL_RESOURCE hVisual = s_hRoundedVisual = b.Visual(hRoot, 20.0, 20.0);
        Scene::RenderData data;
        data.DrawRectangle({0.0, 0.0, 100.0, 100.0}, b.Solid(Scene::Color(1, 0, 0)));
        b.Content(hVisual, data);
        HMIL_RESOURCE hClip = b.RectGeometry({0.0, 0.0, 100.0, 100.0});
        MILCMD_RECTANGLEGEOMETRY_SETRADII radii = {MilCmdRectangleGeometrySetRadii, hClip,
                                                   {40.0f, 40.0f, 0.0f, 0.0f, 0.0f, 0.0f, 20.0f, 40.0f}};
        b.Sink()->Send(&radii, sizeof(radii));
        b.Clip(hVisual, hClip);
    }
}

TEST(Render_RoundedClip)
{
    const Scene::Script script = {"rounded clip", Scene::Color(0, 0, 1), BuildRoundedClip, nullptr};
    Played played;
    if (Play(script, c_flagsNoOcclusion, played))
    {
        const DWORD c_red = 0xFFFF0000, c_blue = 0xFF0000FF;
        ExpectPixel(played.pTarget, 23, 23, c_blue);        // outside the top left quarter ellipse
        ExpectPixel(played.pTarget, 40, 40, c_red);         // inside it
        ExpectPixel(played.pTarget, 80, 21, c_red);         // the top side past the corner
        ExpectPixel(played.pTarget, 118, 21, c_red);        // the square top right corner
        ExpectPixel(played.pTarget, 21, 118, c_red);        // the square bottom left corner
        ExpectPixel(played.pTarget, 118, 118, c_blue);      // outside the bottom right quarter ellipse
        ExpectPixel(played.pTarget, 105, 115, c_red);       // inside it
        ExpectPixel(played.pTarget, 118, 70, c_red);        // the right side above it
    }
    Finish(played);
}

// PORT10: the same clip under soft borders is antialiased (10240's CDrawingContext::UseAntialiasingForCpuClipping): the
// pixels the top left corner's quarter ellipse, x^2 + y^2 = 40^2 about (60, 60), cuts mix the square with what is under
// it, to the 1/32 of a pixel the corner's lines are within. At half opacity the square's half is cut the same way.
namespace
{
    double s_softClipOpacity;

    void BuildSoftClip(Scene::Builder &b, HMIL_RESOURCE hRoot)
    {
        Scene::ISink *pSink = b.Sink();
        HMIL_RESOURCE hBorders = b.Visual(hRoot);
        MILCMD_VISUAL_SETMODES modes = {MilCmdVisualSetModes, hBorders, MilVisualModeFlags::Border};
        modes.borderMode = MilVisualBorderMode::Soft;
        pSink->Send(&modes, sizeof(modes));
        BuildRoundedClip(b, hBorders);
        HMIL_RESOURCE hEffect = pSink->Create(TYPE_EFFECTGROUP);
        MILCMD_EFFECTGROUP effect = {MilCmdEffectGroup, hEffect, s_softClipOpacity, 0, 0};
        pSink->Send(&effect, sizeof(effect));
        MILCMD_VISUAL_SETEFFECT setEffect = {MilCmdVisualSetEffect, s_hRoundedVisual, hEffect};
        pSink->Send(&setEffect, sizeof(setEffect));
    }

    // How much of the pixel the quarter ellipse covers, by 16 x 16 samples.
    float CornerCoverage(int x, int y)
    {
        UINT cInside = 0;
        for (UINT i = 0; i < 256; ++i)
        {
            const float dx = 60.0f - (x + (i % 16 + 0.5f) / 16.0f), dy = 60.0f - (y + (i / 16 + 0.5f) / 16.0f);
            cInside += dx * dx + dy * dy <= 1600.0f;
        }
        return cInside / 256.0f;
    }
}

TEST(Render_SoftClip)
{
    const double rgOpacities[] = {1.0, 0.5};
    for (double rOpacity : rgOpacities)
    {
        s_softClipOpacity = rOpacity;
        const Scene::Script script = {"soft clip", Scene::Color(0, 0, 1), BuildSoftClip, nullptr};
        Played played;
        if (Play(script, c_flagsNoOcclusion, played))
        {
            UINT cPartial = 0;
            for (int y = 20; y < 60; ++y)
            {
                for (int x = 20; x < 60; ++x)
                {
                    const float r = CornerCoverage(x, y);
                    if (r > 0.0f && r < 1.0f)
                        ++cPartial;
                    const DWORD red = static_cast<DWORD>(r * rOpacity * 255.0 + 0.5);
                    ExpectPixel(played.pTarget, x, y, 0xFF000000 | red << 16 | (255 - red), 12);
                }
            }
            CHECK(cPartial > 40);
            ExpectPixel(played.pTarget, 80, 20, rOpacity == 1.0 ? 0xFFFF0000 : 0xFF80007F, 1);     // the top side
            ExpectPixel(played.pTarget, 80, 19, 0xFF0000FF);
        }
        Finish(played);
    }
}

// PORT10: a clip group with its own transform (OpenDWM's GEOMETRYGROUP and GEOMETRY_SETTRANSFORM, 10240's 0xF5 and 0x5B;
// docs/dcomp-plan.md D7a): a red square (0, 0)-(200, 200) clipped by the intersection of (0, 0)-(100, 100) and
// (50, 50)-(150, 150), moved by (20, 10): red in (70, 60)-(120, 110) only.
namespace
{
    void BuildClipGroup(Scene::Builder &b, HMIL_RESOURCE hRoot)
    {
        HMIL_RESOURCE hVisual = b.Visual(hRoot);
        Scene::RenderData data;
        data.DrawRectangle({0.0, 0.0, 200.0, 200.0}, b.Solid(Scene::Color(1, 0, 0)));
        b.Content(hVisual, data);
        HMIL_RESOURCE hFirst = b.RectGeometry({0.0, 0.0, 100.0, 100.0});
        HMIL_RESOURCE hSecond = b.RectGeometry({50.0, 50.0, 100.0, 100.0});
        HMIL_RESOURCE hGroup = b.Sink()->Create(TYPE_GEOMETRYGROUP);
        MILCMD_GEOMETRYGROUP group = {MilCmdGeometryGroup, hGroup, 8, 0};
        UINT rghClips[2] = {hFirst, hSecond};
        b.Sink()->Send(&group, sizeof(group), rghClips, sizeof(rghClips));
        MILCMD_GEOMETRY_SETTRANSFORM moved = {MilCmdGeometrySetTransform, hGroup, 1.0, 0.0, 0.0, 1.0, 20.0, 10.0};
        b.Sink()->Send(&moved, sizeof(moved));
        b.Clip(hVisual, hGroup);
    }
}

TEST(Render_ClipGroup)
{
    const Scene::Script script = {"clip group", Scene::Color(0, 0, 1), BuildClipGroup, nullptr};
    Played played;
    if (Play(script, c_flagsNoOcclusion, played))
    {
        const DWORD c_red = 0xFFFF0000, c_blue = 0xFF0000FF;
        ExpectPixel(played.pTarget, 95, 85, c_red);         // inside the intersection, moved
        ExpectPixel(played.pTarget, 72, 62, c_red);
        ExpectPixel(played.pTarget, 118, 108, c_red);
        ExpectPixel(played.pTarget, 60, 85, c_blue);        // in the first clip only
        ExpectPixel(played.pTarget, 140, 130, c_blue);      // in the second clip only
        ExpectPixel(played.pTarget, 55, 55, c_blue);        // the unmoved intersection's corner
        ExpectPixel(played.pTarget, 190, 190, c_blue);
    }
    Finish(played);
}

// PORT10: a proxy geometry as a clip (OpenDWM's, 19041's CProxyGeometry): the red square clipped by a proxy of
// (20, 20)-(80, 60), moved by (20, 10); then the proxy without its geometry, which clips nothing.
namespace
{
    HMIL_RESOURCE s_hProxyClip;

    void BuildProxyClip(Scene::Builder &b, HMIL_RESOURCE hRoot)
    {
        HMIL_RESOURCE hVisual = b.Visual(hRoot);
        Scene::RenderData data;
        data.DrawRectangle({0.0, 0.0, 200.0, 200.0}, b.Solid(Scene::Color(1, 0, 0)));
        b.Content(hVisual, data);
        UINT hRect = b.RectGeometry({20.0, 20.0, 60.0, 40.0});
        s_hProxyClip = b.Sink()->Create(TYPE_PROXYGEOMETRY);
        MILCMD_GEOMETRYGROUP proxy = {MilCmdGeometryGroup, s_hProxyClip, sizeof(hRect), 0};
        b.Sink()->Send(&proxy, sizeof(proxy), &hRect, sizeof(hRect));
        MILCMD_GEOMETRY_SETTRANSFORM moved = {MilCmdGeometrySetTransform, s_hProxyClip, 1.0, 0.0, 0.0, 1.0, 20.0, 10.0};
        b.Sink()->Send(&moved, sizeof(moved));
        b.Clip(hVisual, s_hProxyClip);
    }
}

TEST(Render_ProxyClip)
{
    const Scene::Script script = {"proxy clip", Scene::Color(0, 0, 1), BuildProxyClip, nullptr};
    Played played;
    if (Play(script, c_flagsNoOcclusion, played))
    {
        const DWORD c_red = 0xFFFF0000, c_blue = 0xFF0000FF;
        ExpectPixel(played.pTarget, 41, 31, c_red);         // the moved clip's corners
        ExpectPixel(played.pTarget, 98, 68, c_red);
        ExpectPixel(played.pTarget, 38, 50, c_blue);
        ExpectPixel(played.pTarget, 102, 50, c_blue);
        ExpectPixel(played.pTarget, 60, 72, c_blue);

        MILCMD_GEOMETRYGROUP none = {MilCmdGeometryGroup, s_hProxyClip, 0, 0};
        played.pSink->Send(&none, sizeof(none), nullptr, 0);
        played.pSink->Commit();
        CHECK_EQ(RenderFrame(played), S_OK);
        ExpectPixel(played.pTarget, 5, 5, c_red);
        ExpectPixel(played.pTarget, 60, 50, c_red);
        ExpectPixel(played.pTarget, 190, 190, c_red);
    }
    Finish(played);
}

// PORT10: a transform parent (OpenDWM's VISUAL_SETTRANSFORMPARENT, 10240's 0x2C; docs/dcomp-plan.md §10, "D5c, the All
// apps letters"), as XAML's sticky list headers use it. P at (20, 20); under it X, moved down by a translation and clipped
// to (0, 0)-(200, 100) of its space; under X, V, whose transform parent is P, with a red rectangle (0, 0)-(100, 30). V is
// placed in P's space: X's translation does not move it, X's clip still clips it. Then X moves further down, as the list
// scrolls: V stays where it is, the clip follows X.
namespace
{
    HMIL_RESOURCE s_hMovedTranslation;

    void SetTranslation(Scene::Builder &b, HMIL_RESOURCE hMatrix, double dy)
    {
        MILCMD_MATRIXTRANSFORM cmd = {};
        cmd.type = MilCmdMatrixTransform;
        cmd.handle = hMatrix;
        cmd.matrix.S_11 = 1.0;
        cmd.matrix.S_22 = 1.0;
        cmd.matrix.DY = dy;
        b.Sink()->Send(&cmd, sizeof(cmd));
    }

    void BuildTransformParent(Scene::Builder &b, HMIL_RESOURCE hRoot)
    {
        HMIL_RESOURCE hParent = b.Visual(hRoot, 20.0, 20.0);
        HMIL_RESOURCE hMoved = b.Visual(hParent);
        s_hMovedTranslation = b.Matrix(1.0, 0.0, 0.0, 1.0, 0.0, 10.0);
        b.Transform(hMoved, s_hMovedTranslation);
        b.Clip(hMoved, b.RectGeometry({0.0, 0.0, 200.0, 100.0}));
        HMIL_RESOURCE hVisual = b.Visual(hMoved);
        Scene::RenderData data;
        data.DrawRectangle({0.0, 0.0, 100.0, 30.0}, b.Solid(Scene::Color(1, 0, 0)));
        b.Content(hVisual, data);
        MILCMD_VISUAL_SETTRANSFORMPARENT parent = {MilCmdVisualSetTransformParent, hVisual, hParent, 0};
        b.Sink()->Send(&parent, sizeof(parent));
    }
}

TEST(Render_TransformParent)
{
    const Scene::Script script = {"transform parent", Scene::Color(0, 0, 1), BuildTransformParent, nullptr};
    Played played;
    if (Play(script, c_flagsNoOcclusion, played))
    {
        const DWORD c_red = 0xFFFF0000, c_blue = 0xFF0000FF;
        // X's clip covers y 30-130 of the target; V's rectangle, in P's space, y 20-50.
        ExpectPixel(played.pTarget, 60, 25, c_blue);        // above the clip
        ExpectPixel(played.pTarget, 60, 45, c_red);
        ExpectPixel(played.pTarget, 60, 55, c_blue);        // X's translation would have put red here
        // X 10 further down: its clip covers y 40-140, V stays at y 20-50.
        Scene::Builder builder(played.pSink);
        SetTranslation(builder, s_hMovedTranslation, 20.0);
        played.pSink->Commit();
        CHECK_EQ(RenderFrame(played), S_OK);
        ExpectPixel(played.pTarget, 60, 35, c_blue);
        ExpectPixel(played.pTarget, 60, 45, c_red);
        ExpectPixel(played.pTarget, 60, 55, c_blue);
    }
    Finish(played);
}

// PORT10: 19041 non-ancestor transform parent via CVisualReferenceController (Settings dropdown popup tracking a
// sibling scroll container), including 0x1B1 arriving before 0x200 populates the controller's visual, moving the
// sibling transform parent (PreCompute dirty propagation), and falling back when fAllowNonAncestor == 0.
namespace
{
    HMIL_RESOURCE s_hSiblingMove;
    HMIL_RESOURCE s_hSiblingPopup;
    HMIL_RESOURCE s_hSiblingRef;

    void BuildTransformParentNonAncestor(Scene::Builder &b, HMIL_RESOURCE hRoot)
    {
        Scene::ISink *pSink = b.Sink();
        // Branch A: pane at (100, 0) -> anchor at (20, 40) with a movable matrix transform.
        HMIL_RESOURCE hPane = b.Visual(hRoot, 100.0, 0.0);
        HMIL_RESOURCE hAnchor = b.Visual(hPane, 20.0, 40.0);
        s_hSiblingMove = b.Matrix(1.0, 0.0, 0.0, 1.0, 0.0, 0.0);
        b.Transform(hAnchor, s_hSiblingMove);

        // Branch B: popup visual (sibling of hPane, not a descendant of hAnchor).
        s_hSiblingPopup = b.Visual(hRoot, 0.0, 0.0);
        Scene::RenderData data;
        data.DrawRectangle({5.0, 5.0, 35.0, 35.0}, b.Solid(Scene::Color(1, 0, 0)));
        b.Content(s_hSiblingPopup, data);

        // 19041 order: VISUAL_SETTRANSFORMPARENT (pointing to empty CVisualReferenceController, fAllowNonAncestor = 1)
        // arrives BEFORE VISUALREFERENCECONTROLLER sets the controller's visual.
        s_hSiblingRef = pSink->Create(TYPE_VISUALREFERENCECONTROLLER);
        MILCMD_VISUAL_SETTRANSFORMPARENT setTp = {MilCmdVisualSetTransformParent, s_hSiblingPopup, s_hSiblingRef, 1};
        pSink->Send(&setTp, sizeof(setTp));
        MILCMD_VISUALREFERENCECONTROLLER setRef = {MilCmdVisualReferenceController, s_hSiblingRef, hAnchor};
        pSink->Send(&setRef, sizeof(setRef));
    }
}

TEST(Render_TransformParentNonAncestor)
{
    const Scene::Script script = {"transform parent non-ancestor", Scene::Color(0, 0, 1),
                                  BuildTransformParentNonAncestor, nullptr};
    Played played;
    if (Play(script, c_flagsNoOcclusion, played))
    {
        const DWORD c_red = 0xFFFF0000, c_blue = 0xFF0000FF;
        // Anchor is at (120, 40), popup rect is (5..35, 5..35) -> lands at (125..155, 45..75), not (5..35, 5..35).
        ExpectPixel(played.pTarget, 20, 20, c_blue);
        ExpectPixel(played.pTarget, 140, 60, c_red);

        // Move the sibling anchor (+30, +20) without touching Branch B: PreCompute must dirty and move the popup.
        Scene::Builder builder(played.pSink);
        MILCMD_MATRIXTRANSFORM move = {};
        move.type = MilCmdMatrixTransform;
        move.handle = s_hSiblingMove;
        move.matrix.S_11 = 1.0;
        move.matrix.S_22 = 1.0;
        move.matrix.DX = 30.0;
        move.matrix.DY = 20.0;
        builder.Sink()->Send(&move, sizeof(move));
        played.pSink->Commit();
        CHECK_EQ(RenderFrame(played), S_OK);
        ExpectPixel(played.pTarget, 140, 60, c_blue);
        ExpectPixel(played.pTarget, 170, 80, c_red);

        // Disallow non-ancestor (fAllowNonAncestor = 0): popup falls back to its tree parent (hRoot -> (5..35, 5..35)).
        MILCMD_VISUAL_SETTRANSFORMPARENT ancestorOnly = {MilCmdVisualSetTransformParent, s_hSiblingPopup, s_hSiblingRef,
                                                        0};
        builder.Sink()->Send(&ancestorOnly, sizeof(ancestorOnly));
        played.pSink->Commit();
        CHECK_EQ(RenderFrame(played), S_OK);
        ExpectPixel(played.pTarget, 170, 80, c_blue);
        ExpectPixel(played.pTarget, 20, 20, c_red);
    }
    Finish(played);
}

// PORT10: a composition surface's attributes (docs/dcomp-plan.md D4; 10240's CDxHandleBitmapRealization::GetTransform,
// CCompositionSurfaceBitmap::IsOpaque and NotifyUpdate). The buffer, red in its left half and green in its right, all at
// alpha 0, with alpha mode ignore: drawn opaque. Its source rectangle (10, 0)-(40, 30), turned by ROTATE90 and scaled by
// 2, shows (0, 0)-(60, 60) from the visual at (20, 20): green above y 40, red below. An update of the same buffer with a
// dirty region redraws its part of the visual (an additional dirty rectangle); one with other attributes, the visual.
TEST(Render_CompositionSurfaceAttributes)
{
    Platform::SetOsBuildForTests(Platform::c_build10240);
    void **ppValidate = Platform::SlotForTests("ValidateCompositionSurfaceHandle");
    void **ppQuery = Platform::SlotForTests("QueryCompositionSurfaceBinding");
    void **ppOpen = Platform::SlotForTests("OpenCompositionSurfaceSwapChainHandleInfo");
    CHECK(ppValidate && ppQuery && ppOpen);
    if (!ppValidate || !ppQuery || !ppOpen)
    {
        BindPlatformFakes();
        return;
    }
    *ppValidate = (void *)&FakeValidateSurface;
    *ppQuery = (void *)&FakeQueryBinding;
    *ppOpen = (void *)&FakeOpenSwapChainHandles;
    DCompSurfaces::Reset();

    PrimitiveBufferBuilder buffer;          // the group of BuildCompositionSurface, empty here
    s_hSurfaceSection = buffer.WriteSection(8192, 0, &s_cbSurfacePrimitives);
    s_hSurfaceHandle = CreateEventW(nullptr, FALSE, FALSE, nullptr);

    const Scene::Script script = {"composition surface attributes", Scene::Color(0, 0, 1), BuildCompositionSurface,
                                  nullptr};
    Played played;
    if (Play(script, c_flagsNoOcclusion, played))
    {
        static DWORD s_rgPixels[c_surfaceWidth * c_surfaceHeight];
        for (UINT y = 0; y < c_surfaceHeight; ++y)
        {
            for (UINT x = 0; x < c_surfaceWidth; ++x)
                s_rgPixels[y * c_surfaceWidth + x] = x < c_surfaceWidth / 2 ? 0x00FF0000 : 0x0000FF00;
        }
        s_hSurfaceBuffer = MakeSharedTexture(played.pServer->pComposition, s_rgPixels);
        CHECK(s_hSurfaceBuffer != nullptr);
        const DCompStream::SurfaceFormat &f = SurfaceFormat10240();
        BYTE record[264] = {};
        UINT luid = 0x5EED, dxHandle = f.typeDxHandle;
        UINT64 binding = 1;
        const UINT alphaIgnore = 3, rotate90 = DXGI_MODE_ROTATION_ROTATE90;
        const int rgSource[4] = {10, 0, 40, 30};
        const float rgMatrix[6] = {2.0f, 0.0f, 0.0f, 2.0f, 0.0f, 0.0f};
        memcpy(record + f.ibLuid, &luid, sizeof(luid));
        memcpy(record + f.ibBinding, &binding, sizeof(binding));
        memcpy(record + f.ibRealization, &dxHandle, sizeof(dxHandle));
        memcpy(record + f.ibRealization + f.ibRealizationAdapter, &s_surfaceAdapter, sizeof(s_surfaceAdapter));
        memcpy(record + f.ibAttributes, &alphaIgnore, sizeof(alphaIgnore));
        memcpy(record + f.ibAttributes + f.ibRotation, &rotate90, sizeof(rotate90));
        memcpy(record + f.ibAttributes + f.ibSourceRect, rgSource, sizeof(rgSource));
        memcpy(record + f.ibAttributes + f.ibMatrix, rgMatrix, sizeof(rgMatrix));
        DCompSurfaces::ProcessUpdates(played.pServer->pComposition, f, record, 1, 1);
        CHECK_EQ(DCompSurfaces::GetCounts().failed, 0ull);

        CHECK_EQ(RenderFrame(played), S_OK);
        ExpectPixel(played.pTarget, 50, 40, 0xFF00FF00);        // green, opaque though its alpha is 0
        ExpectPixel(played.pTarget, 22, 22, 0xFF00FF00);
        ExpectPixel(played.pTarget, 50, 70, 0xFFFF0000);        // red
        ExpectPixel(played.pTarget, 78, 78, 0xFFFF0000);
        ExpectPixel(played.pTarget, 85, 50, 0xFF0000FF);        // past the shown part
        ExpectPixel(played.pTarget, 50, 85, 0xFF0000FF);

        // The same buffer again, its region (10, 0)-(15, 5): (0, 50)-(10, 60) of the visual.
        CMilVisual *pVisual =
            static_cast<CMilVisual *>(played.pServer->Table()->GetResource(s_hSurfaceVisual, TYPE_VISUAL));
        CHECK(pVisual != nullptr);
        HRGN hrgn = CreateRectRgn(10, 0, 15, 5);
        memcpy(record + f.ibDirtyRegion, &hrgn, sizeof(hrgn));
        DCompSurfaces::ProcessUpdates(played.pServer->pComposition, f, record, 2, 1);
        if (pVisual)
        {
            CHECK(!(pVisual->m_dirtyFlags & MilVisualDirtyFlags::Changed));
            CHECK(pVisual->m_pAdditionalDirtyRects && pVisual->m_pAdditionalDirtyRects->GetCount() == 1);
            if (pVisual->m_pAdditionalDirtyRects && pVisual->m_pAdditionalDirtyRects->GetCount() == 1)
            {
                const MilRectF &rc = (*pVisual->m_pAdditionalDirtyRects)[0];
                CHECK(rc.left == 0.0f && rc.top == 50.0f && rc.right == 10.0f && rc.bottom == 60.0f);
            }
        }
        CHECK_EQ(RenderFrame(played), S_OK);

        // Another rotation: the visual redraws.
        const UINT identity = DXGI_MODE_ROTATION_IDENTITY;
        memcpy(record + f.ibAttributes + f.ibRotation, &identity, sizeof(identity));
        hrgn = CreateRectRgn(10, 0, 15, 5);
        memcpy(record + f.ibDirtyRegion, &hrgn, sizeof(hrgn));
        DCompSurfaces::ProcessUpdates(played.pServer->pComposition, f, record, 3, 1);
        if (pVisual)
            CHECK(pVisual->m_dirtyFlags & MilVisualDirtyFlags::Changed);
        CHECK_EQ(DCompSurfaces::GetCounts().bindings, 1ull);
        CHECK_EQ(RenderFrame(played), S_OK);
        ExpectPixel(played.pTarget, 30, 30, 0xFFFF0000);        // unturned: red on the left, 2x
        ExpectPixel(played.pTarget, 50, 30, 0xFF00FF00);
    }
    Finish(played);
    DCompSurfaces::Reset();
    if (s_hSurfaceBuffer)
        CloseHandle(s_hSurfaceBuffer);
    CloseHandle(s_hSurfaceHandle);
    CloseHandle(s_hSurfaceSection);
    s_hSurfaceBuffer = nullptr;
    BindPlatformFakes();
}

// PORT10: OpenDWM's filter effects drawn (docs/dcomp-plan.md D4): red squares of 40 x 40 over the blue clear colour.
// Saturation 0: grey, 0.213 of red (SVG's luminance weights). Hue rotation 180: (0, 0.426, 0.426). A blur of deviation 4:
// half red on the square's edge, a little six pixels out, the middle red. A blur of deviation 20 (drawn on a copy scaled
// down): the middle 0.68^2 of red (erf(1/sqrt 2) a side), and some red 30 pixels out.
namespace
{
    HMIL_RESOURCE RedSquareVisual(Scene::Builder &b, HMIL_RESOURCE hRoot, double x, double y)
    {
        HMIL_RESOURCE hVisual = b.Visual(hRoot, x, y);
        Scene::RenderData data;
        data.DrawRectangle({0.0, 0.0, 40.0, 40.0}, b.Solid(Scene::Color(1, 0, 0)));
        b.Content(hVisual, data);
        return hVisual;
    }

    void SetEffect(Scene::ISink *pSink, HMIL_RESOURCE hVisual, HMIL_RESOURCE hEffect)
    {
        MILCMD_VISUAL_SETEFFECT setEffect = {MilCmdVisualSetEffect, hVisual, hEffect};
        pSink->Send(&setEffect, sizeof(setEffect));
    }

    HMIL_RESOURCE Blur(Scene::ISink *pSink, float rDeviation)
    {
        HMIL_RESOURCE hBlur = pSink->Create(TYPE_GAUSSIANBLUREFFECT);
        MILCMD_GAUSSIANBLUREFFECT blur = {MilCmdGaussianBlurEffect, hBlur, rDeviation};
        pSink->Send(&blur, sizeof(blur));
        return hBlur;
    }

    void BuildFilterEffects(Scene::Builder &b, HMIL_RESOURCE hRoot)
    {
        Scene::ISink *pSink = b.Sink();
        HMIL_RESOURCE hGrey = pSink->Create(TYPE_SATURATIONEFFECT);
        MILCMD_SATURATIONEFFECT grey = {MilCmdSaturationEffect, hGrey, 0.0f};
        pSink->Send(&grey, sizeof(grey));
        SetEffect(pSink, RedSquareVisual(b, hRoot, 20.0, 20.0), hGrey);

        HMIL_RESOURCE hHue = pSink->Create(TYPE_HUEROTATIONEFFECT);
        MILCMD_HUEROTATIONEFFECT hue = {MilCmdHueRotationEffect, hHue, 180.0f};
        pSink->Send(&hue, sizeof(hue));
        SetEffect(pSink, RedSquareVisual(b, hRoot, 100.0, 20.0), hHue);

        SetEffect(pSink, RedSquareVisual(b, hRoot, 40.0, 140.0), Blur(pSink, 4.0f));
        SetEffect(pSink, RedSquareVisual(b, hRoot, 220.0, 100.0), Blur(pSink, 20.0f));
    }
}

TEST(Render_FilterEffects)
{
    const Scene::Script script = {"filter effects", Scene::Color(0, 0, 1), BuildFilterEffects, nullptr};
    Played played;
    if (Play(script, c_flagsNoOcclusion, played))
    {
        auto redAt = [&](int x, int y) { return static_cast<int>((ReadPixel(played.pTarget, x, y) >> 16) & 0xFF); };
        ExpectPixel(played.pTarget, 40, 40, 0xFF363636, 3);     // grey
        ExpectPixel(played.pTarget, 120, 40, 0xFF006D6D, 3);    // hue turned
        ExpectPixel(played.pTarget, 60, 160, 0xFFFF0000, 3);    // blurred: the middle
        CHECK(redAt(40, 160) > 100 && redAt(40, 160) < 160);   // the edge
        CHECK(redAt(34, 160) > 4 && redAt(34, 160) < 40);      // six pixels out
        ExpectPixel(played.pTarget, 20, 160, 0xFF0000FF, 2);    // twenty out
        CHECK(redAt(240, 120) > 95 && redAt(240, 120) < 145);  // the wide blur's middle
        CHECK(redAt(190, 120) > 2);                             // thirty pixels out
    }
    Finish(played);
}

// PORT10: the rest of OpenDWM's filter effects drawn (docs/FilterEffects.md, D7d), each on a red square of 40 x 40 over
// the blue clear colour: a brightness lifting the black point to 0.5 (red stays, green and blue go to half); a linear
// transfer of red to 0.5, the other channels disabled; a table transfer of green to {1, 1}; a colour matrix of red into
// green; an arithmetic composite of half its input 0 (the square) over the blue; a shadow, black where the square is and
// nothing ten pixels out; a hard-bordered blur, red to its edge and nothing past it; an affine transform scaling by 2
// about the square's corner; a composite of a green flood in the square (source in); a multiply blend of a grey flood
// over the square, clipped to 60 x 60 (the flood is everywhere); a turbulence over its 40 x 40; an affine transform
// turning the square 45 degrees about its centre with a hard border, a diamond with nothing in its bounds' corners; then a
// Windows 7 rectangle, drawn as before after them.
namespace
{
    template <typename T>
    HMIL_RESOURCE NewEffect(Scene::ISink *pSink, MIL_RESOURCE_TYPE type, T cmd)
    {
        HMIL_RESOURCE hEffect = pSink->Create(type);
        cmd.handle = hEffect;
        pSink->Send(&cmd, sizeof(cmd));
        return hEffect;
    }

    void SetEffectInput(Scene::ISink *pSink, HMIL_RESOURCE hEffect, UINT index, HMIL_RESOURCE hInput)
    {
        MILCMD_FILTEREFFECT_SETINPUTS inputs = {MilCmdFilterEffectSetInputs, hEffect, 0, 1};
        MilFilterEffectInput input = {index, hInput, {}, 0};
        pSink->Send(&inputs, sizeof(inputs), &input, sizeof(input));
    }

    HMIL_RESOURCE Flood(Scene::ISink *pSink, float r, float g, float b)
    {
        return NewEffect(pSink, TYPE_FLOODEFFECT, MILCMD_FLOODEFFECT{MilCmdFloodEffect, 0, {r, g, b, 1.0f}});
    }

    void BuildFilterEffectGraphs(Scene::Builder &b, HMIL_RESOURCE hRoot)
    {
        Scene::ISink *pSink = b.Sink();
        SetEffect(pSink, RedSquareVisual(b, hRoot, 20.0, 20.0),
                  NewEffect(pSink, TYPE_BRIGHTNESSEFFECT,
                            MILCMD_BRIGHTNESSEFFECT{MilCmdBrightnessEffect, 0, {1.0f, 1.0f}, {0.0f, 0.5f}}));
        SetEffect(pSink, RedSquareVisual(b, hRoot, 80.0, 20.0),
                  NewEffect(pSink, TYPE_LINEARTRANSFEREFFECT,
                            MILCMD_LINEARTRANSFEREFFECT{MilCmdLinearTransferEffect, 0,
                                                        {{0.5f, 0.0f, FALSE}, {0.0f, 1.0f, TRUE}, {0.0f, 1.0f, TRUE},
                                                         {0.0f, 1.0f, TRUE}}}));
        HMIL_RESOURCE hTable = NewEffect(pSink, TYPE_TABLETRANSFEREFFECT,
                                         MILCMD_TABLETRANSFEREFFECT{MilCmdTableTransferEffect, 0, {TRUE, FALSE, TRUE, TRUE}});
        MILCMD_TABLETRANSFEREFFECT_UPDATETABLE table = {MilCmdTableTransferEffectUpdateTable, hTable, FALSE, 1};
        const float rgOnes[2] = {1.0f, 1.0f};
        pSink->Send(&table, sizeof(table), rgOnes, sizeof(rgOnes));
        SetEffect(pSink, RedSquareVisual(b, hRoot, 140.0, 20.0), hTable);
        MILCMD_COLORMATRIXEFFECT matrix = {MilCmdColorMatrixEffect};
        matrix.matrix[0][1] = 1.0f;
        matrix.matrix[3][3] = 1.0f;
        matrix.alphaMode = 1;
        SetEffect(pSink, RedSquareVisual(b, hRoot, 200.0, 20.0), NewEffect(pSink, TYPE_COLORMATRIXEFFECT, matrix));
        HMIL_RESOURCE hHalf = NewEffect(pSink, TYPE_ARITHMETICCOMPOSITEEFFECT,
                                        MILCMD_ARITHMETICCOMPOSITEEFFECT{MilCmdArithmeticCompositeEffect, 0,
                                                                         {0.0f, 0.5f, 0.0f, 0.0f}});
        SetEffectInput(pSink, hHalf, 0, 0);
        SetEffect(pSink, RedSquareVisual(b, hRoot, 260.0, 20.0), hHalf);

        SetEffect(pSink, RedSquareVisual(b, hRoot, 20.0, 90.0),
                  NewEffect(pSink, TYPE_SHADOWEFFECT,
                            MILCMD_SHADOWEFFECT{MilCmdShadowEffect, 0, {0.0f, 0.0f, 0.0f, 1.0f}, 2.0f}));
        SetEffect(pSink, RedSquareVisual(b, hRoot, 100.0, 90.0),
                  NewEffect(pSink, TYPE_GAUSSIANBLUREFFECT,
                            MILCMD_GAUSSIANBLUREFFECT{MilCmdGaussianBlurEffect, 0, 4.0f, 0, 1}));
        SetEffect(pSink, RedSquareVisual(b, hRoot, 160.0, 90.0),
                  NewEffect(pSink, TYPE_AFFINETRANSFORM2DEFFECT,
                            MILCMD_AFFINETRANSFORM2DEFFECT{MilCmdAffineTransform2DEffect, 0,
                                                           {2.0f, 0.0f, 0.0f, 2.0f, 0.0f, 0.0f}, 0, 0, 1.0f}));
        HMIL_RESOURCE hSourceIn =
            NewEffect(pSink, TYPE_COMPOSITEEFFECT, MILCMD_COMPOSITEEFFECT{MilCmdCompositeEffect, 0, 2});
        SetEffectInput(pSink, hSourceIn, 0, 0);
        SetEffectInput(pSink, hSourceIn, 1, Flood(pSink, 0.0f, 1.0f, 0.0f));
        SetEffect(pSink, RedSquareVisual(b, hRoot, 250.0, 90.0), hSourceIn);

        HMIL_RESOURCE hMultiply = NewEffect(pSink, TYPE_BLENDEFFECT, MILCMD_BLENDEFFECT{MilCmdBlendEffect, 0, 0});
        SetEffectInput(pSink, hMultiply, 0, 0);
        SetEffectInput(pSink, hMultiply, 1, Flood(pSink, 0.5f, 0.5f, 0.5f));
        HMIL_RESOURCE hBlended = RedSquareVisual(b, hRoot, 20.0, 170.0);
        b.Clip(hBlended, b.RectGeometry({0.0, 0.0, 60.0, 60.0}));
        SetEffect(pSink, hBlended, hMultiply);
        SetEffect(pSink, RedSquareVisual(b, hRoot, 100.0, 170.0),
                  NewEffect(pSink, TYPE_TURBULENCEEFFECT,
                            MILCMD_TURBULENCEEFFECT{MilCmdTurbulenceEffect, 0, {0.0f, 0.0f}, {0.05f, 0.05f},
                                                    {40.0f, 40.0f}, 2, 1}));
        const float c = 0.70710678f;
        SetEffect(pSink, RedSquareVisual(b, hRoot, 180.0, 180.0),
                  NewEffect(pSink, TYPE_AFFINETRANSFORM2DEFFECT,
                            MILCMD_AFFINETRANSFORM2DEFFECT{MilCmdAffineTransform2DEffect, 0,
                                                           {c, c, -c, c, 20.0f, 20.0f - 40.0f * c}, 1, 1, 1.0f}));

        HMIL_RESOURCE hAfter = b.Visual(hRoot, 280.0, 180.0);
        Scene::RenderData data;
        data.DrawRectangle({0.0, 0.0, 30.0, 30.0}, b.Solid(Scene::Color(1, 0, 0)));
        b.Content(hAfter, data);
    }
}

TEST(Render_FilterEffectGraphs)
{
    const Scene::Script script = {"filter effect graphs", Scene::Color(0, 0, 1), BuildFilterEffectGraphs, nullptr};
    const UINT64 cUndrawable = CMilFilterEffectDuce::GetUndrawableCount();
    Played played;
    if (Play(script, c_flagsNoOcclusion, played))
    {
        ExpectPixel(played.pTarget, 40, 40, 0xFFFF8080, 2);     // brightness
        ExpectPixel(played.pTarget, 100, 40, 0xFF800000, 2);    // linear transfer
        ExpectPixel(played.pTarget, 160, 40, 0xFFFFFF00, 2);    // table transfer
        ExpectPixel(played.pTarget, 220, 40, 0xFF00FF00, 2);    // colour matrix
        ExpectPixel(played.pTarget, 280, 40, 0xFF800080, 2);    // arithmetic composite: half red over blue
        ExpectPixel(played.pTarget, 40, 110, 0xFF000000, 2);    // shadow
        ExpectPixel(played.pTarget, 70, 110, 0xFF0000FF, 2);    // ten pixels out
        ExpectPixel(played.pTarget, 101, 110, 0xFFFF0000, 2);   // hard blur: red to its edge
        ExpectPixel(played.pTarget, 98, 110, 0xFF0000FF, 2);    // and nothing past it
        ExpectPixel(played.pTarget, 230, 160, 0xFFFF0000, 2);   // affine transform: scaled by 2
        ExpectPixel(played.pTarget, 244, 110, 0xFF0000FF, 2);
        ExpectPixel(played.pTarget, 270, 110, 0xFF00FF00, 2);   // composite: green in the square
        ExpectPixel(played.pTarget, 295, 110, 0xFF0000FF, 2);   // nothing outside it
        ExpectPixel(played.pTarget, 40, 190, 0xFF800000, 2);    // multiply: grey times red
        ExpectPixel(played.pTarget, 70, 220, 0xFF808080, 2);    // the grey flood beside the square, in the clip
        ExpectPixel(played.pTarget, 90, 220, 0xFF0000FF, 2);    // outside the clip
        DWORD dwNoise0 = ReadPixel(played.pTarget, 105, 175), dwNoise1 = ReadPixel(played.pTarget, 135, 205);
        CHECK(dwNoise0 != dwNoise1);                            // turbulence varies
        ExpectPixel(played.pTarget, 145, 190, 0xFF0000FF, 2);   // within its rectangle only
        ExpectPixel(played.pTarget, 200, 200, 0xFFFF0000, 2);   // hard-bordered affine transform: the diamond
        ExpectPixel(played.pTarget, 176, 176, 0xFF0000FF, 2);   // and nothing in its bounds' corner
        ExpectPixel(played.pTarget, 295, 195, 0xFFFF0000, 2);   // the Windows 7 rectangle after them
        CHECK_EQ(CMilFilterEffectDuce::GetUndrawableCount(), cUndrawable);
    }
    Finish(played);
}

// PORT10: composites that lose their destination, as Windows' DWM draws them (CFilterEffectRenderer): a red square under
// source in with the square scaled 0.5 about its centre as the source (the source's bounds do not contain the
// destination: nothing), the same with the square scaled 1.5 (they do: the square), and source out with the half-size
// source (the source alone).
namespace
{
    void CompositeOfScaled(Scene::Builder &b, HMIL_RESOURCE hRoot, double x, UINT mode, float rScale)
    {
        Scene::ISink *pSink = b.Sink();
        const float rShift = 20.0f * (1.0f - rScale);
        HMIL_RESOURCE hScaled = NewEffect(pSink, TYPE_AFFINETRANSFORM2DEFFECT,
                                          MILCMD_AFFINETRANSFORM2DEFFECT{MilCmdAffineTransform2DEffect, 0,
                                                                         {rScale, 0.0f, 0.0f, rScale, rShift, rShift},
                                                                         0, 0, 1.0f});
        HMIL_RESOURCE hComposite = NewEffect(pSink, TYPE_COMPOSITEEFFECT, MILCMD_COMPOSITEEFFECT{MilCmdCompositeEffect, 0, mode});
        SetEffectInput(pSink, hComposite, 0, 0);
        SetEffectInput(pSink, hComposite, 1, hScaled);
        SetEffect(pSink, RedSquareVisual(b, hRoot, x, 20.0), hComposite);
    }

    void BuildCompositesWithoutDestination(Scene::Builder &b, HMIL_RESOURCE hRoot)
    {
        const UINT c_sourceIn = 2, c_sourceOut = 4;
        CompositeOfScaled(b, hRoot, 20.0, c_sourceIn, 0.5f);
        CompositeOfScaled(b, hRoot, 100.0, c_sourceIn, 1.5f);
        CompositeOfScaled(b, hRoot, 180.0, c_sourceOut, 0.5f);
    }
}

TEST(Render_CompositeWithoutDestination)
{
    const Scene::Script script = {"composites without their destination", Scene::Color(0, 0, 1),
                                  BuildCompositesWithoutDestination, nullptr};
    Played played;
    if (Play(script, c_flagsNoOcclusion, played))
    {
        ExpectPixel(played.pTarget, 40, 40, 0xFF0000FF, 2);     // source in, a smaller source: nothing
        ExpectPixel(played.pTarget, 120, 40, 0xFFFF0000, 2);    // a larger source: the square
        ExpectPixel(played.pTarget, 103, 23, 0xFFFF0000, 2);
        ExpectPixel(played.pTarget, 200, 40, 0xFFFF0000, 2);    // source out, a smaller source: the source alone
        ExpectPixel(played.pTarget, 183, 23, 0xFF0000FF, 2);
    }
    Finish(played);
}

// PORT10: a plane drawn in perspective leaves Windows 7's 3D state as it found it (docs/dcomp-plan.md D4). Windows 7's
// scene walk starts from the context's 3D world matrix (CModelWalker), which Flip3D and the window animations rely on
// being the identity. A scene of Scene::Build3D drawn after Render_Perspective's plane (an earlier sibling) is the same
// scene drawn alone.
namespace
{
    void BuildPlaneThenScene(Scene::Builder &b, HMIL_RESOURCE hRoot)
    {
        BuildPerspective(b, hRoot);
        Scene::Build3D(b, b.Visual(hRoot));
    }

    void BuildSceneAlone(Scene::Builder &b, HMIL_RESOURCE hRoot)
    {
        Scene::Build3D(b, b.Visual(hRoot));
    }
}

TEST(Render_PerspectiveLeaves3DState)
{
    PrimitiveBufferBuilder buffer;
    const float red[4] = {1.0f, 0.0f, 0.0f, 1.0f};
    buffer.State(1);
    buffer.Primitive(0.0f, 0.0f, 120.0f, 120.0f, PrimitiveBufferBuilder::c_identity, red);
    s_hPerspectiveSection = buffer.WriteSection(8192, 0, &s_cbPerspectivePrimitives);
    CHECK(s_hPerspectiveSection != nullptr);

    const int c_step = 16;
    static DWORD s_rgReference[(Scene::c_width / c_step) * (Scene::c_height / c_step)];
    const Scene::Script alone = {"3D scene", Scene::Color(0, 0, 1), BuildSceneAlone, nullptr};
    Played reference;
    bool fReference = Play(alone, c_flagsNoOcclusion, reference);
    if (fReference)
    {
        UINT i = 0;
        for (int y = c_step / 2; y < Scene::c_height; y += c_step)
        {
            for (int x = c_step / 2; x < Scene::c_width; x += c_step)
                s_rgReference[i++] = ReadPixel(reference.pTarget, x, y);
        }
    }
    Finish(reference);

    const Scene::Script after = {"3D scene after a plane in perspective", Scene::Color(0, 0, 1), BuildPlaneThenScene,
                                 nullptr};
    Played played;
    if (fReference && Play(after, c_flagsNoOcclusion, played))
    {
        UINT i = 0;
        for (int y = c_step / 2; y < Scene::c_height; y += c_step)
        {
            for (int x = c_step / 2; x < Scene::c_width; x += c_step)
                ExpectPixel(played.pTarget, x, y, s_rgReference[i++], 2);
        }
        // And in the next frame, which draws the scene again with the same drawing context.
        CHECK_EQ(RenderFrame(played), S_OK);
        i = 0;
        for (int y = c_step / 2; y < Scene::c_height; y += c_step)
        {
            for (int x = c_step / 2; x < Scene::c_width; x += c_step)
                ExpectPixel(played.pTarget, x, y, s_rgReference[i++], 2);
        }
    }
    Finish(played);
    CloseHandle(s_hPerspectiveSection);
}

// PORT10: 10240's visual commands of D7b (docs/dcomp-plan.md): VISUAL_SETOPACITY, VISUAL_SETOPTIONS' pixel snapping, and
// IDCompositionVisualDebug's heat map and redraw regions. Each visual holds a primitive group of two states: a red
// square (0, 0)-(40, 40), and below it (0, 50)-(40, 90) a state of a surface the group has none for, which draws
// nothing; its bounds are (0, 0)-(40, 90).
namespace
{
    HANDLE s_hDiagnosticsSection;
    UINT s_cbDiagnosticsPrimitives;

    HMIL_RESOURCE DiagnosticsSquare(Scene::Builder &b, HMIL_RESOURCE hParent, double x, double y)
    {
        Scene::ISink *pSink = b.Sink();
        HMIL_RESOURCE hSection = pSink->Create(TYPE_SHAREDSECTION);
        HMIL_RESOURCE hGroup = pSink->Create(TYPE_PRIMITIVEGROUP);
        MILCMD_SHAREDSECTION section = {MilCmdSharedSection, hSection, reinterpret_cast<UINT64>(s_hDiagnosticsSection),
                                        8192};
        pSink->Send(&section, sizeof(section));
        MILCMD_PRIMITIVEGROUP_ADDPRIMITIVES add = {MilCmdPrimitiveGroupAddPrimitives, hGroup, hSection,
                                                   s_cbDiagnosticsPrimitives, 0};
        pSink->Send(&add, sizeof(add));
        MILCMD_PRIMITIVEGROUP_SETBOUNDSRECT bounds = {MilCmdPrimitiveGroupSetBoundsRect, hGroup, 0.0f, 0.0f, 40.0f, 90.0f};
        pSink->Send(&bounds, sizeof(bounds));
        HMIL_RESOURCE hVisual = b.Visual(hParent, x, y);
        MILCMD_VISUAL_HANDLE setContent = {MilCmdVisualSetContent, hVisual, hGroup};
        pSink->Send(&setContent, sizeof(setContent));
        return hVisual;
    }

    bool WriteDiagnosticsSection()
    {
        PrimitiveBufferBuilder buffer;
        const float red[4] = {1.0f, 0.0f, 0.0f, 1.0f};
        buffer.State(1);
        buffer.Primitive(0.0f, 0.0f, 40.0f, 40.0f, PrimitiveBufferBuilder::c_identity, red);
        buffer.State(1).iSurface = 0;
        buffer.header.cSurfaces = 1;
        buffer.Primitive(0.0f, 50.0f, 40.0f, 90.0f, PrimitiveBufferBuilder::c_identity, red);
        s_hDiagnosticsSection = buffer.WriteSection(8192, 0, &s_cbDiagnosticsPrimitives);
        return s_hDiagnosticsSection != nullptr;
    }

    void SetHeatMap(Scene::ISink *pSink, HMIL_RESOURCE hVisual, D3DCOLORVALUE color, BOOL fEnable)
    {
        MILCMD_VISUAL_SETHEATMAPMODE cmd = {MilCmdVisualSetHeatMapMode, hVisual, color, fEnable};
        pSink->Send(&cmd, sizeof(cmd));
    }

    void SetRedrawRegions(Scene::ISink *pSink, HMIL_RESOURCE hVisual, BOOL fEnable)
    {
        MILCMD_VISUAL_SETREDRAWREGIONMODE cmd = {MilCmdVisualSetRedrawRegionMode, hVisual, fEnable};
        pSink->Send(&cmd, sizeof(cmd));
    }

    // Opacity: VISUAL_SETOPACITY is the visual's alpha. Pixel snapping: these fills' edges are antialiased (edge flags 3,
    // D7c-edges), so an offset of x.5 tells: without snapping, a square at 20.5 covers pixels 21..59 and half of 20 and
    // 60; with it, one at 220.5 moves to 221 (halves round up) and covers 221..260 whole.
    void BuildOpacityAndSnapping(Scene::Builder &b, HMIL_RESOURCE hRoot)
    {
        Scene::ISink *pSink = b.Sink();
        SoftBorders(pSink, hRoot);
        HMIL_RESOURCE hOpacity = DiagnosticsSquare(b, hRoot, 20.0, 20.0);
        MILCMD_VISUAL_SETOPACITY opacity = {MilCmdVisualSetOpacity, hOpacity, 0.5f};
        pSink->Send(&opacity, sizeof(opacity));
        HMIL_RESOURCE hAlpha = DiagnosticsSquare(b, hRoot, 120.0, 20.0);
        MILCMD_VISUAL_SETALPHA alpha = {MilCmdVisualSetAlpha, hAlpha, 0.5};
        pSink->Send(&alpha, sizeof(alpha));

        DiagnosticsSquare(b, hRoot, 20.5, 120.0);
        HMIL_RESOURCE hSnapped = DiagnosticsSquare(b, hRoot, 220.5, 120.0);
        MILCMD_VISUAL_SETOPTIONS options = {MilCmdVisualSetOptions, hSnapped, FALSE, TRUE};
        pSink->Send(&options, sizeof(options));
    }

    HMIL_RESOURCE s_hHeatMapped;

    // A heat map of green over a red square and over its surface's state; inside it, a visual of its own heat map in
    // yellow; beside it, a square without one.
    void BuildHeatMap(Scene::Builder &b, HMIL_RESOURCE hRoot)
    {
        Scene::ISink *pSink = b.Sink();
        s_hHeatMapped = DiagnosticsSquare(b, hRoot, 20.0, 20.0);
        SetHeatMap(pSink, s_hHeatMapped, Scene::Color(0, 1, 0), TRUE);
        HMIL_RESOURCE hInner = DiagnosticsSquare(b, s_hHeatMapped, 60.0, 0.0);
        SetHeatMap(pSink, hInner, Scene::Color(1, 1, 0), TRUE);
        DiagnosticsSquare(b, hRoot, 180.0, 20.0);
    }

    HMIL_RESOURCE s_hRedrawMoved;

    // Redraw regions over two squares, and a third without them.
    void BuildRedrawRegions(Scene::Builder &b, HMIL_RESOURCE hRoot)
    {
        Scene::ISink *pSink = b.Sink();
        SetRedrawRegions(pSink, DiagnosticsSquare(b, hRoot, 20.0, 20.0), TRUE);
        s_hRedrawMoved = DiagnosticsSquare(b, hRoot, 140.0, 20.0);
        SetRedrawRegions(pSink, s_hRedrawMoved, TRUE);
        DiagnosticsSquare(b, hRoot, 260.0, 20.0);
    }

    const DWORD c_black = 0xFF000000, c_red = 0xFFFF0000;
}

TEST(Render_VisualOpacityAndSnapping)
{
    CHECK(WriteDiagnosticsSection());
    const Scene::Script script = {"opacity and snapping", Scene::Color(0, 0, 0), BuildOpacityAndSnapping, nullptr};
    Played played;
    if (Play(script, c_flagsNoOcclusion, played))
    {
        const DWORD dwOpacity = ReadPixel(played.pTarget, 40, 40);
        const int red = static_cast<int>((dwOpacity >> 16) & 0xFF);
        CHECK(red > 100 && red < 220);
        ExpectPixel(played.pTarget, 140, 40, dwOpacity);

        const DWORD c_halfRed = 0xFF800000;
        ExpectPixel(played.pTarget, 19, 140, c_black);
        ExpectPixel(played.pTarget, 20, 140, c_halfRed, 3);
        ExpectPixel(played.pTarget, 21, 140, c_red);
        ExpectPixel(played.pTarget, 59, 140, c_red);
        ExpectPixel(played.pTarget, 60, 140, c_halfRed, 3);
        ExpectPixel(played.pTarget, 61, 140, c_black);
        ExpectPixel(played.pTarget, 220, 140, c_black);
        ExpectPixel(played.pTarget, 221, 140, c_red);
        ExpectPixel(played.pTarget, 260, 140, c_red);
        ExpectPixel(played.pTarget, 261, 140, c_black);
    }
    Finish(played);
    CloseHandle(s_hDiagnosticsSection);
}

TEST(Render_HeatMap)
{
    CHECK(WriteDiagnosticsSection());
    const Scene::Script script = {"heat map", Scene::Color(0, 0, 0), BuildHeatMap, nullptr};
    Played played;
    if (Play(script, c_flagsNoOcclusion, played))
    {
        const DWORD c_green = 0xFF00FF00, c_yellow = 0xFFFFFF00;
        ExpectPixel(played.pTarget, 40, 40, c_green);       // the square, and its surface's state, in the heat map
        ExpectPixel(played.pTarget, 40, 90, c_green);
        ExpectPixel(played.pTarget, 100, 40, c_yellow);     // the inner visual's own
        ExpectPixel(played.pTarget, 100, 90, c_yellow);
        ExpectPixel(played.pTarget, 200, 40, c_red);        // without a heat map
        ExpectPixel(played.pTarget, 200, 90, c_black);

        // Off: the visual draws again as it is; the inner one keeps its own.
        SetHeatMap(played.pSink, s_hHeatMapped, Scene::Color(0, 1, 0), FALSE);
        played.pSink->Commit();
        CHECK_EQ(RenderFrame(played), S_OK);
        ExpectPixel(played.pTarget, 40, 40, c_red);
        ExpectPixel(played.pTarget, 40, 90, c_black);
        ExpectPixel(played.pTarget, 100, 40, c_yellow);
    }
    Finish(played);
    CloseHandle(s_hDiagnosticsSection);
}

TEST(Render_RedrawRegions)
{
    CHECK(WriteDiagnosticsSection());
    const Scene::Script script = {"redraw regions", Scene::Color(0, 0, 0), BuildRedrawRegions, nullptr};
    Played played;
    if (Play(script, c_flagsNoOcclusion, played))
    {
        // The first frame's colour: D2D's blue at 0.4 alpha, over the squares' bounds, square or not.
        const DWORD c_blueOverRed = 0xFF990066, c_blueOverBlack = 0xFF000066;
        ExpectPixel(played.pTarget, 40, 40, c_blueOverRed);
        ExpectPixel(played.pTarget, 40, 90, c_blueOverBlack);
        ExpectPixel(played.pTarget, 160, 40, c_blueOverRed);
        ExpectPixel(played.pTarget, 280, 40, c_red);        // without redraw regions
        ExpectPixel(played.pTarget, 280, 90, c_black);
        ExpectPixel(played.pTarget, 100, 40, c_black);

        // A new frame takes the next colour, yellow, only where it redraws: the moved square's old and new places.
        CComposition *pComposition = played.pServer->pComposition;
        pComposition->SetFrameTime(pComposition->GetFrameTime() + 1);
        Scene::Builder builder(played.pSink);
        builder.Offset(s_hRedrawMoved, 140.0, 120.0);
        played.pSink->Commit();
        CHECK_EQ(RenderFrame(played), S_OK);
        ExpectPixel(played.pTarget, 40, 40, c_blueOverRed);
        ExpectPixel(played.pTarget, 160, 40, c_black);
        ExpectPixel(played.pTarget, 160, 140, 0xFFFF6600);  // yellow over red
        ExpectPixel(played.pTarget, 160, 190, 0xFF666600);  // yellow over black
    }
    Finish(played);
    CloseHandle(s_hDiagnosticsSection);
}

// PORT10: a primitive group's colour resources (10240's PRIMITIVEGROUP_ADDCOLORRESOURCES and PrimitiveColor;
// docs/dcomp-plan.md D7c). The group has two: A (0.5, 1, 1, 1) and B (1, 1, 1, 0.5). Red squares over blue: a state
// whose colours start at the group's first, two of them, multiplies a layer of colour index 0 by A, of index 1 by B,
// and leaves index 9 (7, past the state's two) as it is; a state whose one colour starts at the second takes B for
// index 0. A changes to (0, 1, 1, 1): its square draws again, black. Without colour resources all are red again.
namespace
{
    HANDLE s_hColorSection;
    UINT s_cbColorPrimitives;
    HMIL_RESOURCE s_hColorGroup, s_hColorA;

    HMIL_RESOURCE PrimitiveColor(Scene::ISink *pSink, D3DCOLORVALUE color)
    {
        HMIL_RESOURCE h = pSink->Create(TYPE_PRIMITIVECOLOR);
        MILCMD_PRIMITIVECOLOR_SETVALUE cmd = {MilCmdPrimitiveColorSetValue, h, color};
        pSink->Send(&cmd, sizeof(cmd));
        return h;
    }

    void BuildColorResources(Scene::Builder &b, HMIL_RESOURCE hRoot)
    {
        Scene::ISink *pSink = b.Sink();
        HMIL_RESOURCE hSection = pSink->Create(TYPE_SHAREDSECTION);
        s_hColorGroup = pSink->Create(TYPE_PRIMITIVEGROUP);
        MILCMD_SHAREDSECTION section = {MilCmdSharedSection, hSection, reinterpret_cast<UINT64>(s_hColorSection), 8192};
        pSink->Send(&section, sizeof(section));
        MILCMD_PRIMITIVEGROUP_ADDPRIMITIVES add = {MilCmdPrimitiveGroupAddPrimitives, s_hColorGroup, hSection,
                                                   s_cbColorPrimitives, 0};
        pSink->Send(&add, sizeof(add));
        MILCMD_PRIMITIVEGROUP_SETBOUNDSRECT bounds = {MilCmdPrimitiveGroupSetBoundsRect, s_hColorGroup, 0.0f, 0.0f,
                                                      300.0f, 100.0f};
        pSink->Send(&bounds, sizeof(bounds));
        s_hColorA = PrimitiveColor(pSink, Scene::Color(0.5f, 1, 1, 1));
        const UINT rghColors[2] = {s_hColorA, PrimitiveColor(pSink, Scene::Color(1, 1, 1, 0.5f))};
        MILCMD_PRIMITIVEGROUP_ADDCOLORRESOURCES colors = {MilCmdPrimitiveGroupAddColorResources, s_hColorGroup, 2};
        pSink->Send(&colors, sizeof(colors), rghColors, sizeof(rghColors));
        HMIL_RESOURCE hVisual = b.Visual(hRoot);
        MILCMD_VISUAL_HANDLE setContent = {MilCmdVisualSetContent, hVisual, s_hColorGroup};
        pSink->Send(&setContent, sizeof(setContent));
    }
}

TEST(Render_PrimitiveColorResources)
{
    PrimitiveBufferBuilder buffer;
    const float red[4] = {1.0f, 0.0f, 0.0f, 1.0f};
    PrimitiveBuffer::DrawingState &first = buffer.State(1);
    first.iFirstColor = 0;
    first.cColors = 2;
    buffer.Primitive(20.0f, 20.0f, 60.0f, 60.0f, PrimitiveBufferBuilder::c_identity, red, 0);
    buffer.Primitive(80.0f, 20.0f, 120.0f, 60.0f, PrimitiveBufferBuilder::c_identity, red, 1);
    buffer.Primitive(140.0f, 20.0f, 180.0f, 60.0f, PrimitiveBufferBuilder::c_identity, red, 9);
    PrimitiveBuffer::DrawingState &second = buffer.State(1);
    second.iFirstColor = 1;
    second.cColors = 1;
    buffer.Primitive(200.0f, 20.0f, 240.0f, 60.0f, PrimitiveBufferBuilder::c_identity, red, 0);
    s_hColorSection = buffer.WriteSection(8192, 0, &s_cbColorPrimitives);
    CHECK(s_hColorSection != nullptr);

    const Scene::Script script = {"colour resources", Scene::Color(0, 0, 1), BuildColorResources, nullptr};
    Played played;
    if (Play(script, c_flagsNoOcclusion, played))
    {
        const DWORD c_red = 0xFFFF0000, c_halfRed = 0xFF800000, c_redOverBlue = 0xFF800080;
        ExpectPixel(played.pTarget, 40, 40, c_halfRed);         // times A
        ExpectPixel(played.pTarget, 100, 40, c_redOverBlue);    // times B: alpha 0.5
        ExpectPixel(played.pTarget, 160, 40, c_red);            // index 7, past the state's colours
        ExpectPixel(played.pTarget, 220, 40, c_redOverBlue);    // the second state's first colour is B

        MILCMD_PRIMITIVECOLOR_SETVALUE black = {MilCmdPrimitiveColorSetValue, s_hColorA, Scene::Color(0, 1, 1, 1)};
        Scene::ISink *pSink = played.pSink;
        pSink->Send(&black, sizeof(black));
        played.pSink->Commit();
        CHECK_EQ(RenderFrame(played), S_OK);
        ExpectPixel(played.pTarget, 40, 40, 0xFF000000);
        ExpectPixel(played.pTarget, 100, 40, c_redOverBlue);

        MILCMD_PRIMITIVEGROUP_CLEARCOLORRESOURCES clear = {MilCmdPrimitiveGroupClearColorResources, s_hColorGroup};
        pSink->Send(&clear, sizeof(clear));
        played.pSink->Commit();
        CHECK_EQ(RenderFrame(played), S_OK);
        ExpectPixel(played.pTarget, 40, 40, c_red);
        ExpectPixel(played.pTarget, 100, 40, c_red);
        ExpectPixel(played.pTarget, 220, 40, c_red);
    }
    Finish(played);
    CloseHandle(s_hColorSection);
}

// PORT10: Windows.UI.Composition's primitive (10240's CPrimitive, type 100; docs/dcomp-plan.md D7c) as a visual's
// content, sized by the visual.
namespace
{
    // A visual at (x, y) of a size, with a new primitive as its content; the primitive.
    HMIL_RESOURCE PrimitiveVisual(Scene::Builder &b, HMIL_RESOURCE hRoot, double x, double y, double width,
                                  double height, HMIL_RESOURCE *phVisual = nullptr)
    {
        Scene::ISink *pSink = b.Sink();
        HMIL_RESOURCE hPrimitive = pSink->Create(TYPE_PRIMITIVE);
        HMIL_RESOURCE hVisual = b.Visual(hRoot, x, y);
        MILCMD_VISUAL_SETSIZE size = {MilCmdVisualSetSize, hVisual, width, height};
        pSink->Send(&size, sizeof(size));
        MILCMD_VISUAL_HANDLE setContent = {MilCmdVisualSetContent, hVisual, hPrimitive};
        pSink->Send(&setContent, sizeof(setContent));
        if (phVisual)
            *phVisual = hVisual;
        return hPrimitive;
    }

    void PrimitiveColorState(Scene::ISink *pSink, HMIL_RESOURCE hPrimitive, D3DCOLORVALUE color)
    {
        MILCMD_PRIMITIVE_COLORSTATEUPDATE cmd = {MilCmdPrimitiveColorStateUpdate, hPrimitive, color};
        pSink->Send(&cmd, sizeof(cmd));
    }

    // A surface state: the stretch and ratios, and the source rectangle with its matrix to the surface's 0..1.
    void PrimitiveSurfaceState(Scene::ISink *pSink, HMIL_RESOURCE hPrimitive, HMIL_RESOURCE hSurface, UINT stretch,
                               float horizontalRatio, float verticalRatio, const float (&rcSource)[4],
                               const double (&matrix)[6])
    {
        MILCMD_PRIMITIVE_SURFACESTATEUPDATE cmd = {};
        cmd.type = MilCmdPrimitiveSurfaceStateUpdate;
        cmd.handle = hPrimitive;
        cmd.horizontalRatio = horizontalRatio;
        cmd.verticalRatio = verticalRatio;
        cmd.stretch = stretch;
        cmd.hSurface = hSurface;
        memcpy(cmd.rcSource, rcSource, sizeof(rcSource));
        memcpy(cmd.matrix, matrix, sizeof(matrix));
        pSink->Send(&cmd, sizeof(cmd));
    }

    HMIL_RESOURCE s_hColorPrimitive, s_hColorPrimitiveVisual;

    // Green over (20, 20) 100 x 50; one of alpha 0 below it; one of no width beside it.
    void BuildPrimitiveColor(Scene::Builder &b, HMIL_RESOURCE hRoot)
    {
        s_hColorPrimitive = PrimitiveVisual(b, hRoot, 20, 20, 100, 50, &s_hColorPrimitiveVisual);
        PrimitiveColorState(b.Sink(), s_hColorPrimitive, Scene::Color(0, 1, 0));
        PrimitiveColorState(b.Sink(), PrimitiveVisual(b, hRoot, 20, 100, 100, 50), Scene::Color(0, 1, 0, 0));
        PrimitiveColorState(b.Sink(), PrimitiveVisual(b, hRoot, 200, 20, 0, 50), Scene::Color(0, 1, 0));
    }

    // The surface's buffer: its left half red, its right half green.
    const DWORD c_halvesLeft = 0xFFFF0000, c_halvesRight = 0xFF00FF00;
    DWORD s_rgHalves[c_surfaceWidth * c_surfaceHeight];
    HMIL_RESOURCE s_hPrimitiveSurface;

    HMIL_RESOURCE SurfaceBitmap(Scene::ISink *pSink)
    {
        HMIL_RESOURCE hBitmap = pSink->Create(TYPE_COMPOSITIONSURFACEBITMAP);
        MILCMD_COMPOSITIONSURFACEBITMAP bitmap = {MilCmdCompositionSurfaceBitmap, hBitmap,
                                                  reinterpret_cast<UINT64>(s_hSurfaceHandle), 0};
        pSink->Send(&bitmap, sizeof(bitmap));
        return hBitmap;
    }

    // The whole 40 x 30 surface in each stretch: filled into 80 x 30 at (20, 20); its size centred in 80 x 60 at
    // (120, 20); uniform, centred, in 80 x 80 at (220, 20); uniform to fill in 40 x 60 at (20, 120) and (80, 120), the
    // first showing its left part, the second its right part.
    void BuildPrimitiveStretch(Scene::Builder &b, HMIL_RESOURCE hRoot)
    {
        Scene::ISink *pSink = b.Sink();
        s_hPrimitiveSurface = SurfaceBitmap(pSink);
        const float rcWhole[4] = {0, 0, c_surfaceWidth, c_surfaceHeight};
        const double toUnit[6] = {1.0 / c_surfaceWidth, 0, 0, 1.0 / c_surfaceHeight, 0, 0};
        PrimitiveSurfaceState(pSink, PrimitiveVisual(b, hRoot, 20, 20, 80, 30), s_hPrimitiveSurface,
                              MilCompositionStretch::Fill, 0.5f, 0.5f, rcWhole, toUnit);
        PrimitiveSurfaceState(pSink, PrimitiveVisual(b, hRoot, 120, 20, 80, 60), s_hPrimitiveSurface,
                              MilCompositionStretch::None, 0.5f, 0.5f, rcWhole, toUnit);
        PrimitiveSurfaceState(pSink, PrimitiveVisual(b, hRoot, 220, 20, 80, 80), s_hPrimitiveSurface,
                              MilCompositionStretch::Uniform, 0.5f, 0.5f, rcWhole, toUnit);
        PrimitiveSurfaceState(pSink, PrimitiveVisual(b, hRoot, 20, 120, 40, 60), s_hPrimitiveSurface,
                              MilCompositionStretch::UniformToFill, 0.0f, 0.5f, rcWhole, toUnit);
        PrimitiveSurfaceState(pSink, PrimitiveVisual(b, hRoot, 80, 120, 40, 60), s_hPrimitiveSurface,
                              MilCompositionStretch::UniformToFill, 1.0f, 0.5f, rcWhole, toUnit);
    }

    // A surface of one buffer (not a swap chain): its source rectangle and matrix choose a part of it, as an atlas's
    // entry. The right half filled into 40 x 60 at (20, 20); the left half at (80, 20).
    void BuildPrimitiveSource(Scene::Builder &b, HMIL_RESOURCE hRoot)
    {
        Scene::ISink *pSink = b.Sink();
        s_hPrimitiveSurface = SurfaceBitmap(pSink);
        const float rcRight[4] = {c_surfaceWidth / 2, 0, c_surfaceWidth, c_surfaceHeight};
        const double rightToUnit[6] = {1.0 / c_surfaceWidth, 0, 0, 1.0 / c_surfaceHeight, 0.5, 0};
        const float rcLeft[4] = {0, 0, c_surfaceWidth / 2, c_surfaceHeight};
        const double leftToUnit[6] = {1.0 / c_surfaceWidth, 0, 0, 1.0 / c_surfaceHeight, 0, 0};
        PrimitiveSurfaceState(pSink, PrimitiveVisual(b, hRoot, 20, 20, 40, 60), s_hPrimitiveSurface,
                              MilCompositionStretch::Fill, 0.5f, 0.5f, rcRight, rightToUnit);
        PrimitiveSurfaceState(pSink, PrimitiveVisual(b, hRoot, 80, 20, 40, 60), s_hPrimitiveSurface,
                              MilCompositionStretch::Fill, 0.5f, 0.5f, rcLeft, leftToUnit);
    }

    // dcomp's surface calls for one buffer, not a swap chain: its realization in the binding.
    HRESULT WINAPI FakeQueryBindingSingle(HANDLE, UINT64 binding, void *pInfo)
    {
        const DCompStream::SurfaceFormat &f = SurfaceFormat10240();
        BYTE *pb = static_cast<BYTE *>(pInfo);
        memset(pb, 0, f.cbBinding);
        HANDLE h = nullptr;
        if (!DuplicateHandle(GetCurrentProcess(), s_hSurfaceBuffer, GetCurrentProcess(), &h, 0, FALSE,
                             DUPLICATE_SAME_ACCESS))
            return E_FAIL;
        UINT type = f.bindingSingle, dxHandle = f.typeDxHandle;
        UINT64 handle = reinterpret_cast<UINT64>(h);
        memcpy(pb + f.ibBindingType, &type, sizeof(type));
        memcpy(pb + f.ibBuffers, &dxHandle, sizeof(dxHandle));
        memcpy(pb + f.ibBuffers + f.ibRealizationHandle, &handle, sizeof(handle));
        memcpy(pb + f.ibBuffers + f.ibRealizationAdapter, &s_surfaceAdapter, sizeof(s_surfaceAdapter));
        return binding == 1 ? S_OK : E_INVALIDARG;
    }

    // Plays a scene of primitives showing the half-and-half surface, bound as a swap chain or as one buffer; then
    // shows the buffer (one update) and draws.
    bool PlaySurfacePrimitives(const Scene::Script &script, bool fSwapChain, Played &played)
    {
        Platform::SetOsBuildForTests(Platform::c_build10240);
        void **ppValidate = Platform::SlotForTests("ValidateCompositionSurfaceHandle");
        void **ppQuery = Platform::SlotForTests("QueryCompositionSurfaceBinding");
        void **ppOpen = Platform::SlotForTests("OpenCompositionSurfaceSwapChainHandleInfo");
        CHECK(ppValidate && ppQuery && ppOpen);
        if (!ppValidate || !ppQuery || !ppOpen)
            return false;
        *ppValidate = (void *)&FakeValidateSurface;
        *ppQuery = fSwapChain ? (void *)&FakeQueryBinding : (void *)&FakeQueryBindingSingle;
        *ppOpen = (void *)&FakeOpenSwapChainHandles;
        DCompSurfaces::Reset();
        s_hSurfaceHandle = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        for (UINT y = 0; y < c_surfaceHeight; ++y)
        {
            for (UINT x = 0; x < c_surfaceWidth; ++x)
                s_rgHalves[y * c_surfaceWidth + x] = x < c_surfaceWidth / 2 ? c_halvesLeft : c_halvesRight;
        }
        if (!Play(script, c_flagsNoOcclusion, played))
            return false;
        s_hSurfaceBuffer = MakeSharedTexture(played.pServer->pComposition, s_rgHalves);
        CHECK(s_hSurfaceBuffer != nullptr);
        const DCompStream::SurfaceFormat &f = SurfaceFormat10240();
        BYTE record[264] = {};
        UINT luid = 0x5EED, alphaPremultiplied = 1, dxHandle = f.typeDxHandle;
        UINT64 binding = 1;
        memcpy(record + f.ibLuid, &luid, sizeof(luid));
        memcpy(record + f.ibBinding, &binding, sizeof(binding));
        memcpy(record + f.ibAttributes, &alphaPremultiplied, sizeof(alphaPremultiplied));
        memcpy(record + f.ibRealization, &dxHandle, sizeof(dxHandle));
        memcpy(record + f.ibRealization + f.ibRealizationAdapter, &s_surfaceAdapter, sizeof(s_surfaceAdapter));
        DCompSurfaces::ProcessUpdates(played.pServer->pComposition, f, record, 1, 1);
        CHECK_EQ(DCompSurfaces::GetCounts().buffersOpened, 1ull);
        CMilCompositionSurfaceBitmapDuce *pBitmap = static_cast<CMilCompositionSurfaceBitmapDuce *>(
            played.pServer->Table()->GetResource(s_hPrimitiveSurface, TYPE_COMPOSITIONSURFACEBITMAP));
        CHECK(pBitmap && pBitmap->IsSwapChain() == fSwapChain);
        return RenderFrame(played) == S_OK;
    }

    void FinishSurfacePrimitives(Played &played)
    {
        Finish(played);
        DCompSurfaces::Reset();
        if (s_hSurfaceBuffer)
            CloseHandle(s_hSurfaceBuffer);
        CloseHandle(s_hSurfaceHandle);
        s_hSurfaceBuffer = nullptr;
        BindPlatformFakes();
    }
}

TEST(Render_PrimitiveColor)
{
    const Scene::Script script = {"primitive colour", Scene::Color(0, 0, 1), BuildPrimitiveColor, nullptr};
    Played played;
    if (Play(script, c_flagsNoOcclusion, played))
    {
        const DWORD c_green = 0xFF00FF00, c_blue = 0xFF0000FF;
        ExpectPixel(played.pTarget, 70, 45, c_green);       // within the visual's size
        ExpectPixel(played.pTarget, 119, 69, c_green);
        ExpectPixel(played.pTarget, 130, 45, c_blue);       // past its width
        ExpectPixel(played.pTarget, 70, 75, c_blue);        // past its height
        ExpectPixel(played.pTarget, 70, 125, c_blue);       // alpha 0
        ExpectPixel(played.pTarget, 205, 45, c_blue);       // no width

        // The visual grows: so does the primitive. Then half-transparent red.
        Scene::ISink *pSink = played.pSink;
        MILCMD_VISUAL_SETSIZE size = {MilCmdVisualSetSize, s_hColorPrimitiveVisual, 150.0, 50.0};
        pSink->Send(&size, sizeof(size));
        played.pSink->Commit();
        CHECK_EQ(RenderFrame(played), S_OK);
        ExpectPixel(played.pTarget, 130, 45, c_green);
        ExpectPixel(played.pTarget, 175, 45, c_blue);
        PrimitiveColorState(pSink, s_hColorPrimitive, Scene::Color(1, 0, 0, 0.5f));
        played.pSink->Commit();
        CHECK_EQ(RenderFrame(played), S_OK);
        ExpectPixel(played.pTarget, 70, 45, 0xFF800080);
    }
    Finish(played);
}

TEST(Render_PrimitiveStretch)
{
    const Scene::Script script = {"primitive stretch", Scene::Color(0, 0, 1), BuildPrimitiveStretch, nullptr};
    Played played;
    if (PlaySurfacePrimitives(script, true, played))
    {
        const DWORD c_blue = 0xFF0000FF;
        ExpectPixel(played.pTarget, 30, 35, c_halvesLeft);      // fill: 2x across
        ExpectPixel(played.pTarget, 90, 35, c_halvesRight);
        ExpectPixel(played.pTarget, 110, 35, c_blue);
        ExpectPixel(played.pTarget, 145, 50, c_halvesLeft);     // none: (140, 35)-(180, 65)
        ExpectPixel(played.pTarget, 175, 50, c_halvesRight);
        ExpectPixel(played.pTarget, 130, 50, c_blue);
        ExpectPixel(played.pTarget, 160, 30, c_blue);
        ExpectPixel(played.pTarget, 230, 60, c_halvesLeft);     // uniform: (220, 30)-(300, 90)
        ExpectPixel(played.pTarget, 290, 60, c_halvesRight);
        ExpectPixel(played.pTarget, 230, 25, c_blue);
        ExpectPixel(played.pTarget, 260, 95, c_blue);
        ExpectPixel(played.pTarget, 25, 150, c_halvesLeft);     // uniform to fill: the left part
        ExpectPixel(played.pTarget, 55, 150, c_halvesLeft);
        ExpectPixel(played.pTarget, 85, 150, c_halvesRight);    // the right part
        ExpectPixel(played.pTarget, 115, 150, c_halvesRight);
        ExpectPixel(played.pTarget, 70, 150, c_blue);           // between them
    }
    FinishSurfacePrimitives(played);
}

TEST(Render_PrimitiveSource)
{
    const Scene::Script script = {"primitive source", Scene::Color(0, 0, 1), BuildPrimitiveSource, nullptr};
    Played played;
    if (PlaySurfacePrimitives(script, false, played))
    {
        ExpectPixel(played.pTarget, 25, 25, c_halvesRight);
        ExpectPixel(played.pTarget, 50, 70, c_halvesRight);
        ExpectPixel(played.pTarget, 85, 25, c_halvesLeft);
        ExpectPixel(played.pTarget, 110, 70, c_halvesLeft);
        ExpectPixel(played.pTarget, 130, 50, 0xFF0000FF);
    }
    FinishSurfacePrimitives(played);
}

// PORT10: a primitive group state's sampler (10240's GetSamplerModeType: D2D's interpolation, then its extend modes
// along x and y; docs/dcomp-plan.md D7c) over the half-red, half-green surface. Each primitive is 80 x 30 with the
// surface's 0..1 over 40 x 30 of it, so it reaches u = 2: wrapped, the surface twice; mirrored, the second time
// reversed; clamped, its right column stretched on. Then 80 x 30 over u 0..1 (twice the texels' size), nearest and
// linear, where the halves meet; and the linear state under a visual of nearest-neighbour render options.
namespace
{
    HANDLE s_hSamplerSection;
    UINT s_cbSamplerPrimitives;

    void BuildSamplers(Scene::Builder &b, HMIL_RESOURCE hRoot)
    {
        Scene::ISink *pSink = b.Sink();
        SoftBorders(pSink, hRoot);
        s_hPrimitiveSurface = SurfaceBitmap(pSink);
        HMIL_RESOURCE hSection = pSink->Create(TYPE_SHAREDSECTION);
        MILCMD_SHAREDSECTION section = {MilCmdSharedSection, hSection, reinterpret_cast<UINT64>(s_hSamplerSection), 8192};
        pSink->Send(&section, sizeof(section));
        for (UINT i = 0; i < 2; ++i)
        {
            HMIL_RESOURCE hGroup = pSink->Create(TYPE_PRIMITIVEGROUP);
            MILCMD_PRIMITIVEGROUP_ADDPRIMITIVES add = {MilCmdPrimitiveGroupAddPrimitives, hGroup, hSection,
                                                       s_cbSamplerPrimitives, 0};
            pSink->Send(&add, sizeof(add));
            MILCMD_PRIMITIVEGROUP_ADDSURFACERESOURCES surfaces = {MilCmdPrimitiveGroupAddSurfaceResources, hGroup, 1};
            UINT hSurface = s_hPrimitiveSurface;
            pSink->Send(&surfaces, sizeof(surfaces), &hSurface, sizeof(hSurface));
            MILCMD_PRIMITIVEGROUP_SETBOUNDSRECT bounds = {MilCmdPrimitiveGroupSetBoundsRect, hGroup, 0.0f, 0.0f,
                                                          static_cast<float>(Scene::c_width),
                                                          static_cast<float>(Scene::c_height)};
            pSink->Send(&bounds, sizeof(bounds));
            // The second group, the same, under a visual of nearest-neighbour render options, 120 lower.
            HMIL_RESOURCE hVisual = b.Visual(hRoot, 0.0, i ? 120.0 : 0.0);
            if (i)
            {
                MILCMD_VISUAL_SETRENDEROPTIONS options = {MilCmdVisualSetRenderOptions, hVisual, 0x10,
                                                          MilBitmapInterpolationMode::NearestNeighbor, 0, 0, 0};
                pSink->Send(&options, sizeof(options));
            }
            MILCMD_VISUAL_HANDLE setContent = {MilCmdVisualSetContent, hVisual, hGroup};
            pSink->Send(&setContent, sizeof(setContent));
        }
    }

    // A state of the surface with a sampler {interpolation, extend x, extend y}, and its primitive (left, top) 80 x 30
    // with the surface's 0..1 over uWidth pixels across.
    void SamplerState(PrimitiveBufferBuilder &buffer, UINT interpolation, UINT extendX, UINT extendY, float left,
                      float top, float uWidth)
    {
        PrimitiveBuffer::DrawingState &state = buffer.State(1);
        state.iSurface = 0;
        state.surfaceSampler[0] = interpolation;
        state.surfaceSampler[1] = extendX;
        state.surfaceSampler[2] = extendY;
        const float at[6] = {1.0f, 0.0f, 0.0f, 1.0f, left, top};
        const BYTE *pbLayer = buffer.rgbPrimitives + buffer.header.cbPrimitives + sizeof(PrimitiveBuffer::Primitive);
        buffer.Primitive(0.0f, 0.0f, 80.0f, 30.0f, at, PrimitiveBufferBuilder::c_white);
        PrimitiveBuffer::Layer layer;
        memcpy(&layer, pbLayer, sizeof(layer));
        layer.surface[0] = 1.0f / uWidth;
        layer.surface[3] = 1.0f / c_surfaceHeight;
        memcpy(const_cast<BYTE *>(pbLayer), &layer, sizeof(layer));
    }
}

TEST(Render_PrimitiveSamplers)
{
    const UINT c_nearest = 0, c_linear = 1, c_clamp = 0, c_wrap = 1, c_mirror = 2;
    PrimitiveBufferBuilder buffer;
    buffer.header.cSurfaces = 1;
    SamplerState(buffer, c_nearest, c_wrap, c_clamp, 20.0f, 20.0f, c_surfaceWidth);
    SamplerState(buffer, c_nearest, c_mirror, c_clamp, 120.0f, 20.0f, c_surfaceWidth);
    SamplerState(buffer, c_nearest, c_clamp, c_clamp, 220.0f, 20.0f, c_surfaceWidth);
    SamplerState(buffer, c_nearest, c_clamp, c_clamp, 20.0f, 70.0f, 80.0f);
    SamplerState(buffer, c_linear, c_clamp, c_clamp, 120.0f, 70.0f, 80.0f);
    s_hSamplerSection = buffer.WriteSection(8192, 0, &s_cbSamplerPrimitives);
    CHECK(s_hSamplerSection != nullptr);

    const Scene::Script script = {"primitive samplers", Scene::Color(0, 0, 1), BuildSamplers, nullptr};
    Played played;
    if (PlaySurfacePrimitives(script, true, played))
    {
        ExpectPixel(played.pTarget, 25, 35, c_halvesLeft);      // wrapped: red, green, red, green
        ExpectPixel(played.pTarget, 45, 35, c_halvesRight);
        ExpectPixel(played.pTarget, 65, 35, c_halvesLeft);
        ExpectPixel(played.pTarget, 85, 35, c_halvesRight);
        ExpectPixel(played.pTarget, 125, 35, c_halvesLeft);     // mirrored: red, green, green, red
        ExpectPixel(played.pTarget, 145, 35, c_halvesRight);
        ExpectPixel(played.pTarget, 165, 35, c_halvesRight);
        ExpectPixel(played.pTarget, 185, 35, c_halvesLeft);
        ExpectPixel(played.pTarget, 225, 35, c_halvesLeft);     // clamped: red, then green on
        ExpectPixel(played.pTarget, 265, 35, c_halvesRight);
        ExpectPixel(played.pTarget, 285, 35, c_halvesRight);
        // Where the halves meet (texel 20 at x 40): the pixel before it nearest is red, linear a blend of both.
        ExpectPixel(played.pTarget, 59, 85, c_halvesLeft);
        const DWORD dwLinear = ReadPixel(played.pTarget, 159, 85);
        const int red = static_cast<int>((dwLinear >> 16) & 0xFF), green = static_cast<int>((dwLinear >> 8) & 0xFF);
        CHECK(red > 100 && red < 250 && green > 5 && green < 150);
        printf("    linear where the halves meet: 0x%08X\n", dwLinear);
        // The same linear state under a visual of nearest-neighbour render options: nearest.
        ExpectPixel(played.pTarget, 159, 205, c_halvesLeft);
    }
    FinishSurfacePrimitives(played);
    CloseHandle(s_hSamplerSection);
}

// PORT10: a primitive's edge flags (docs/dcomp-plan.md D7c-edges, docs/PrimitiveMesh.md): white primitives on blue. An
// antialiased edge (3) at a half pixel covers that pixel by half and leaves its neighbours whole and clear (the ramp is
// one device pixel wide, also under a scale); an aliased edge (0) at a quarter pixel covers its pixel whole or not at
// all; the inner half alone (1) moves an edge in by half a pixel, the outer half alone (2) out, both aliased. One edge
// at a time shows the bytes' order (top, right, bottom, left). Two primitives that meet at x 230.25 with aliased edges
// there leave no seam. A square turned 45 degrees has partly covered pixels along its edges; aliased, none.
namespace
{
    const DWORD c_edgeWhite = 0xFFFFFFFF, c_edgeBlue = 0xFF0000FF, c_edgeHalf = 0xFF8080FF;

    // Pixels of row y from x0 to x1 that are neither white nor blue.
    UINT CountPartial(CSlaveHWndRenderTarget *pTarget, int x0, int x1, int y)
    {
        UINT c = 0;
        for (int x = x0; x <= x1; ++x)
        {
            const int red = static_cast<int>((ReadPixel(pTarget, x, y) >> 16) & 0xFF);
            if (red > 0x20 && red < 0xDF)
                ++c;
        }
        return c;
    }
}

TEST(Render_PrimitiveEdges)
{
    const float (&at)[6] = PrimitiveBufferBuilder::c_identity;
    PrimitiveBufferBuilder buffer;
    buffer.State(0);
    buffer.edgeFlags = 0x03030303;
    buffer.Primitive(10.5f, 10.5f, 50.5f, 30.5f, at);
    buffer.edgeFlags = 0;
    buffer.Primitive(60.25f, 10.25f, 100.75f, 30.75f, at);
    buffer.edgeFlags = 0x01010101;
    buffer.Primitive(110.5f, 10.5f, 150.5f, 30.5f, at);
    buffer.edgeFlags = 0x02020202;
    buffer.Primitive(160.5f, 10.5f, 200.5f, 30.5f, at);
    buffer.edgeFlags = 0x03030003;      // all but the right edge, which meets the next primitive's left
    buffer.Primitive(210.5f, 10.5f, 230.25f, 30.5f, at);
    buffer.edgeFlags = 0x00030303;      // all but the left edge
    buffer.Primitive(230.25f, 10.5f, 250.5f, 30.5f, at);
    buffer.edgeFlags = 0x00000003;      // top
    buffer.Primitive(10.25f, 40.5f, 50.75f, 60.25f, at);
    buffer.edgeFlags = 0x00000300;      // right
    buffer.Primitive(60.25f, 40.25f, 100.5f, 60.75f, at);
    buffer.edgeFlags = 0x00030000;      // bottom
    buffer.Primitive(110.25f, 40.25f, 150.75f, 60.5f, at);
    buffer.edgeFlags = 0x03000000;      // left
    buffer.Primitive(160.5f, 40.25f, 200.75f, 60.75f, at);
    buffer.edgeFlags = 0x03030303;
    const float scaled[6] = {2.0f, 0.0f, 0.0f, 2.0f, 10.5f, 70.5f};
    buffer.Primitive(0.0f, 0.0f, 20.0f, 10.0f, scaled);                 // (10.5, 70.5)-(50.5, 90.5)
    const float c_rHalfSqrt2 = 0.70710678f;
    const float turned[6] = {c_rHalfSqrt2, c_rHalfSqrt2, -c_rHalfSqrt2, c_rHalfSqrt2, 100.0f, 80.0f};
    buffer.Primitive(-15.0f, -15.0f, 15.0f, 15.0f, turned);             // a diamond, 21.2 from (100, 80) to its points
    buffer.edgeFlags = 0;
    const float turnedAliased[6] = {c_rHalfSqrt2, c_rHalfSqrt2, -c_rHalfSqrt2, c_rHalfSqrt2, 160.0f, 80.0f};
    buffer.Primitive(-15.0f, -15.0f, 15.0f, 15.0f, turnedAliased);
    s_hPrimitiveSection = buffer.WriteSection(8192, 64, &s_cbPrimitives);
    CHECK(s_hPrimitiveSection != nullptr);

    const Scene::Script script = {"primitive edges", Scene::Color(0, 0, 1), BuildPrimitiveGroup, nullptr};
    Played played;
    if (Play(script, c_flagsNoOcclusion, played))
    {
        CSlaveHWndRenderTarget *pTarget = played.pTarget;
        const int t = 3;
        // Antialiased, at half pixels.
        ExpectPixel(pTarget, 9, 20, c_edgeBlue, t);
        ExpectPixel(pTarget, 10, 20, c_edgeHalf, t);
        ExpectPixel(pTarget, 11, 20, c_edgeWhite, t);
        ExpectPixel(pTarget, 49, 20, c_edgeWhite, t);
        ExpectPixel(pTarget, 50, 20, c_edgeHalf, t);
        ExpectPixel(pTarget, 51, 20, c_edgeBlue, t);
        ExpectPixel(pTarget, 30, 9, c_edgeBlue, t);
        ExpectPixel(pTarget, 30, 10, c_edgeHalf, t);
        ExpectPixel(pTarget, 30, 11, c_edgeWhite, t);
        ExpectPixel(pTarget, 30, 30, c_edgeHalf, t);
        ExpectPixel(pTarget, 30, 31, c_edgeBlue, t);
        // Aliased, at quarter pixels.
        ExpectPixel(pTarget, 59, 20, c_edgeBlue, t);
        ExpectPixel(pTarget, 60, 20, c_edgeWhite, t);
        ExpectPixel(pTarget, 100, 20, c_edgeWhite, t);
        ExpectPixel(pTarget, 101, 20, c_edgeBlue, t);
        ExpectPixel(pTarget, 80, 10, c_edgeWhite, t);
        ExpectPixel(pTarget, 80, 30, c_edgeWhite, t);
        ExpectPixel(pTarget, 80, 31, c_edgeBlue, t);
        // The inner half alone: in by half a pixel, to (111, 11)-(150, 30).
        ExpectPixel(pTarget, 110, 20, c_edgeBlue, t);
        ExpectPixel(pTarget, 111, 20, c_edgeWhite, t);
        ExpectPixel(pTarget, 149, 20, c_edgeWhite, t);
        ExpectPixel(pTarget, 150, 20, c_edgeBlue, t);
        ExpectPixel(pTarget, 130, 10, c_edgeBlue, t);
        ExpectPixel(pTarget, 130, 11, c_edgeWhite, t);
        // The outer half alone: out by half a pixel, to (160, 10)-(201, 31).
        ExpectPixel(pTarget, 159, 20, c_edgeBlue, t);
        ExpectPixel(pTarget, 160, 20, c_edgeWhite, t);
        ExpectPixel(pTarget, 200, 20, c_edgeWhite, t);
        ExpectPixel(pTarget, 201, 20, c_edgeBlue, t);
        ExpectPixel(pTarget, 180, 9, c_edgeBlue, t);
        ExpectPixel(pTarget, 180, 10, c_edgeWhite, t);
        // No seam where two primitives meet with aliased edges.
        ExpectPixel(pTarget, 229, 20, c_edgeWhite, t);
        ExpectPixel(pTarget, 230, 20, c_edgeWhite, t);
        ExpectPixel(pTarget, 231, 20, c_edgeWhite, t);
        ExpectPixel(pTarget, 210, 20, c_edgeHalf, t);
        ExpectPixel(pTarget, 250, 20, c_edgeHalf, t);
        // One edge at a time: top, right, bottom, left.
        ExpectPixel(pTarget, 30, 40, c_edgeHalf, t);
        ExpectPixel(pTarget, 30, 41, c_edgeWhite, t);
        ExpectPixel(pTarget, 10, 50, c_edgeWhite, t);
        ExpectPixel(pTarget, 50, 50, c_edgeWhite, t);
        ExpectPixel(pTarget, 30, 60, c_edgeBlue, t);
        ExpectPixel(pTarget, 100, 50, c_edgeHalf, t);
        ExpectPixel(pTarget, 99, 50, c_edgeWhite, t);
        ExpectPixel(pTarget, 60, 50, c_edgeWhite, t);
        ExpectPixel(pTarget, 80, 40, c_edgeWhite, t);
        ExpectPixel(pTarget, 80, 60, c_edgeWhite, t);
        ExpectPixel(pTarget, 130, 60, c_edgeHalf, t);
        ExpectPixel(pTarget, 130, 59, c_edgeWhite, t);
        ExpectPixel(pTarget, 130, 40, c_edgeWhite, t);
        ExpectPixel(pTarget, 110, 50, c_edgeWhite, t);
        ExpectPixel(pTarget, 150, 50, c_edgeWhite, t);
        ExpectPixel(pTarget, 160, 50, c_edgeHalf, t);
        ExpectPixel(pTarget, 161, 50, c_edgeWhite, t);
        ExpectPixel(pTarget, 200, 50, c_edgeWhite, t);
        ExpectPixel(pTarget, 180, 40, c_edgeWhite, t);
        ExpectPixel(pTarget, 180, 60, c_edgeWhite, t);
        // Scaled by 2: the ramp is still one pixel.
        ExpectPixel(pTarget, 9, 80, c_edgeBlue, t);
        ExpectPixel(pTarget, 10, 80, c_edgeHalf, t);
        ExpectPixel(pTarget, 11, 80, c_edgeWhite, t);
        ExpectPixel(pTarget, 30, 69, c_edgeBlue, t);
        ExpectPixel(pTarget, 30, 70, c_edgeHalf, t);
        ExpectPixel(pTarget, 30, 71, c_edgeWhite, t);
        // Turned: partly covered pixels along the edges where antialiased, none where aliased.
        ExpectPixel(pTarget, 100, 80, c_edgeWhite, t);
        ExpectPixel(pTarget, 160, 80, c_edgeWhite, t);
        const UINT cAntialiased = CountPartial(pTarget, 104, 118, 70);
        const UINT cAliased = CountPartial(pTarget, 164, 178, 70);
        printf("    turned: %u partly covered pixels antialiased, %u aliased\n", cAntialiased, cAliased);
        CHECK(cAntialiased >= 1);
        CHECK_EQ(cAliased, 0u);
    }
    Finish(played);
    CloseHandle(s_hPrimitiveSection);
}

// PORT10: a visual's border mode (docs/dcomp-plan.md D7c-edges; 10240's antialias mode for AppendRect): one white
// primitive, antialiased on every edge, from x 10.25 to 50.75, shown by four visuals 40 apart: one of no mode (hard,
// as 10240 starts every frame: aliased, pixel 10 whole), one of hard borders, a child of it set soft (antialiased: pixel
// 10 covered by three quarters), and one given the defaults (VISUAL_SETMODESTODEFAULT: hard).
namespace
{
    void BuildBorderModes(Scene::Builder &b, HMIL_RESOURCE hRoot)
    {
        Scene::ISink *pSink = b.Sink();
        HMIL_RESOURCE hSection = pSink->Create(TYPE_SHAREDSECTION);
        HMIL_RESOURCE hGroup = pSink->Create(TYPE_PRIMITIVEGROUP);
        MILCMD_SHAREDSECTION section = {MilCmdSharedSection, hSection, reinterpret_cast<UINT64>(s_hPrimitiveSection),
                                        8192};
        pSink->Send(&section, sizeof(section));
        MILCMD_PRIMITIVEGROUP_ADDPRIMITIVES add = {MilCmdPrimitiveGroupAddPrimitives, hGroup, hSection, s_cbPrimitives,
                                                   64};
        pSink->Send(&add, sizeof(add));
        MILCMD_PRIMITIVEGROUP_SETBOUNDSRECT bounds = {MilCmdPrimitiveGroupSetBoundsRect, hGroup, 0.0f, 0.0f, 60.0f,
                                                      40.0f};
        pSink->Send(&bounds, sizeof(bounds));

        auto show = [&](HMIL_RESOURCE hParent, double y) {
            HMIL_RESOURCE hVisual = b.Visual(hParent, 0.0, y);
            MILCMD_VISUAL_HANDLE setContent = {MilCmdVisualSetContent, hVisual, hGroup};
            pSink->Send(&setContent, sizeof(setContent));
            return hVisual;
        };
        auto border = [&](HMIL_RESOURCE hVisual, UINT mode) {
            MILCMD_VISUAL_SETMODES modes = {MilCmdVisualSetModes, hVisual, MilVisualModeFlags::Border};
            modes.borderMode = mode;
            pSink->Send(&modes, sizeof(modes));
        };
        show(hRoot, 0.0);
        HMIL_RESOURCE hHard = show(hRoot, 40.0);
        border(hHard, MilVisualBorderMode::Hard);
        border(show(hHard, 40.0), MilVisualBorderMode::Soft);
        HMIL_RESOURCE hDefaults = show(hRoot, 120.0);
        MILCMD_VISUAL_SETMODESTODEFAULT defaults = {MilCmdVisualSetModesToDefault, hDefaults};
        pSink->Send(&defaults, sizeof(defaults));
    }
}

TEST(Render_PrimitiveBorderModes)
{
    PrimitiveBufferBuilder buffer;
    buffer.State(0);
    buffer.Primitive(10.25f, 10.0f, 50.75f, 30.0f, PrimitiveBufferBuilder::c_identity);
    s_hPrimitiveSection = buffer.WriteSection(8192, 64, &s_cbPrimitives);
    CHECK(s_hPrimitiveSection != nullptr);

    const Scene::Script script = {"primitive border modes", Scene::Color(0, 0, 1), BuildBorderModes, nullptr};
    Played played;
    if (Play(script, c_flagsNoOcclusion, played))
    {
        const DWORD c_threeQuarters = 0xFFBFBFFF;
        ExpectPixel(played.pTarget, 10, 20, c_edgeWhite);               // no mode: hard
        ExpectPixel(played.pTarget, 50, 20, c_edgeWhite);
        ExpectPixel(played.pTarget, 9, 20, c_edgeBlue);
        ExpectPixel(played.pTarget, 10, 60, c_edgeWhite);               // hard
        ExpectPixel(played.pTarget, 50, 60, c_edgeWhite);
        ExpectPixel(played.pTarget, 9, 60, c_edgeBlue);
        ExpectPixel(played.pTarget, 10, 100, c_threeQuarters, 3);      // soft under hard
        ExpectPixel(played.pTarget, 50, 100, c_threeQuarters, 3);
        ExpectPixel(played.pTarget, 10, 140, c_edgeWhite);              // the defaults: hard
    }
    Finish(played);
    CloseHandle(s_hPrimitiveSection);
}

// PORT10: a layer's clamp rectangle (docs/dcomp-plan.md D7c-edges) at an atlas entry's edge: the half-and-half
// surface's red half as the entry, over a 40 x 30 primitive at (20.5, 20.5), sampled linearly, its clamp rectangle half
// a texel inside the entry (u up to 19.5 / 40). The right edge's antialiasing pixel takes red only, at half its
// coverage; without the clamp (0, 0, 1, 1: the same primitive at (20.5, 60.5)) it takes in the green beyond the entry.
namespace
{
    void ClampState(PrimitiveBufferBuilder &buffer, float left, float top, float clampRight)
    {
        PrimitiveBuffer::DrawingState &state = buffer.State(1);
        state.iSurface = 0;
        state.surfaceSampler[0] = 1;    // linear, clamped along x and y
        const float at[6] = {1.0f, 0.0f, 0.0f, 1.0f, left, top};
        const BYTE *pbLayer = buffer.rgbPrimitives + buffer.header.cbPrimitives + sizeof(PrimitiveBuffer::Primitive);
        buffer.Primitive(0.0f, 0.0f, 40.0f, 30.0f, at, PrimitiveBufferBuilder::c_white);
        PrimitiveBuffer::Layer layer;
        memcpy(&layer, pbLayer, sizeof(layer));
        layer.surface[0] = 0.5f / 40.0f;    // the left half across the primitive
        layer.surface[3] = 1.0f / 30.0f;
        layer.surface[8] = clampRight;
        memcpy(const_cast<BYTE *>(pbLayer), &layer, sizeof(layer));
    }
}

TEST(Render_PrimitiveClamp)
{
    PrimitiveBufferBuilder buffer;
    buffer.header.cSurfaces = 1;
    ClampState(buffer, 20.5f, 20.5f, 19.5f / c_surfaceWidth);
    ClampState(buffer, 20.5f, 60.5f, 1.0f);
    s_hSamplerSection = buffer.WriteSection(8192, 0, &s_cbSamplerPrimitives);
    CHECK(s_hSamplerSection != nullptr);

    const Scene::Script script = {"primitive clamp", Scene::Color(0, 0, 1), BuildSamplers, nullptr};
    Played played;
    if (PlaySurfacePrimitives(script, true, played))
    {
        ExpectPixel(played.pTarget, 40, 35, c_halvesLeft);
        ExpectPixel(played.pTarget, 59, 35, c_halvesLeft, 8);
        ExpectPixel(played.pTarget, 60, 35, 0xFF800080, 4);     // red at half its coverage, over blue
        const DWORD dwUnclamped = ReadPixel(played.pTarget, 60, 75);
        printf("    the edge pixel clamped 0x%08X, unclamped 0x%08X\n", ReadPixel(played.pTarget, 60, 35), dwUnclamped);
        CHECK(((dwUnclamped >> 8) & 0xFF) > 0x20);              // green from beyond the entry
    }
    FinishSurfacePrimitives(played);
    CloseHandle(s_hSamplerSection);
}

// PORT10: 19041 CMaskBrush with a hollow CNineGridBrush(CSurfaceBrush) mask over a solid ColorBrush (Windows Backup's
// PC monitor bezel over the desktop wallpaper). The masked border draws black while the hollow center shows the green
// content behind it.
namespace
{
    UINT s_nineGridStretch;     // the mask's surface brush's (MilCompositionStretch)

    void BuildMaskNineGrid(Scene::Builder &b, HMIL_RESOURCE hRoot)
    {
        Scene::ISink *pSink = b.Sink();
        s_hPrimitiveSurface = pSink->Create(TYPE_COMPOSITIONSURFACEBITMAP);
        MILCMD_COMPOSITIONSURFACEBITMAP surf = {MilCmdCompositionSurfaceBitmap, s_hPrimitiveSurface,
                                                reinterpret_cast<UINT64>(s_hSurfaceHandle), 0};
        pSink->Send(&surf, sizeof(surf));

        // Background "wallpaper": opaque green 100x60 at (20, 20).
        HMIL_RESOURCE hBg = b.Visual(hRoot, 20.0, 20.0);
        MILCMD_VISUAL_SETSIZE bgSize = {MilCmdVisualSetSize, hBg, 100.0, 60.0};
        pSink->Send(&bgSize, sizeof(bgSize));
        HMIL_RESOURCE hGreenBrush = pSink->Create(TYPE_COLORBRUSH);
        MILCMD_COLORBRUSH_SETCOLOR greenColor = {MilCmdColorBrushSetColor, hGreenBrush, {0.0f, 1.0f, 0.0f, 1.0f}};
        pSink->Send(&greenColor, sizeof(greenColor));
        MILCMD_SPRITEVISUAL_SETBRUSH setBg = {MilCmdSpriteVisualSetBrush, hBg, hGreenBrush};
        pSink->Send(&setBg, sizeof(setBg));

        // Overlay: 100x60 MaskBrush(ColorBrush(black), NineGridBrush(SurfaceBrush(opaque), insets 10, hollow = 1)).
        HMIL_RESOURCE hBlackBrush = pSink->Create(TYPE_COLORBRUSH);
        MILCMD_COLORBRUSH_SETCOLOR blackColor = {MilCmdColorBrushSetColor, hBlackBrush, {0.0f, 0.0f, 0.0f, 1.0f}};
        pSink->Send(&blackColor, sizeof(blackColor));

        HMIL_RESOURCE hSurfBrush = pSink->Create(TYPE_SURFACEBRUSH);
        MILCMD_SURFACEBRUSH_SETSURFACE setSurf = {MilCmdSurfaceBrushSetSurface, hSurfBrush, s_hPrimitiveSurface,
                                                  {0, 0, 0, 0}};
        pSink->Send(&setSurf, sizeof(setSurf));
        MILCMD_SURFACEBRUSH_SETSTRETCH setStretch = {MilCmdSurfaceBrushSetStretch, hSurfBrush, s_nineGridStretch};
        pSink->Send(&setStretch, sizeof(setStretch));

        HMIL_RESOURCE hNineGrid = pSink->Create(TYPE_NINEGRIDBRUSH);
        MILCMD_NINEGRIDBRUSH_SETSOURCE setNgSrc = {MilCmdNineGridBrushSetSource, hNineGrid, hSurfBrush};
        pSink->Send(&setNgSrc, sizeof(setNgSrc));
        const UINT rgInsetProps[4] = {0, 3, 5, 8}; // bottom, left, right, top
        for (UINT prop : rgInsetProps)
        {
            MILCMD_NINEGRIDBRUSH_SETINSET setInset = {MilCmdNineGridBrushSetInset, hNineGrid, prop, 10.0f};
            pSink->Send(&setInset, sizeof(setInset));
        }
        MILCMD_NINEGRIDBRUSH_SETHOLLOW setHollow = {MilCmdNineGridBrushSetHollow, hNineGrid, 1};
        pSink->Send(&setHollow, sizeof(setHollow));

        HMIL_RESOURCE hMaskBrush = pSink->Create(TYPE_MASKBRUSH);
        MILCMD_MASKBRUSH_SETSOURCE setMaskSrc = {MilCmdMaskBrushSetSource, hMaskBrush, hBlackBrush};
        pSink->Send(&setMaskSrc, sizeof(setMaskSrc));
        MILCMD_MASKBRUSH_SETMASK setMask = {MilCmdMaskBrushSetMask, hMaskBrush, hNineGrid};
        pSink->Send(&setMask, sizeof(setMask));

        HMIL_RESOURCE hBezel = b.Visual(hRoot, 20.0, 20.0);
        MILCMD_VISUAL_SETSIZE bezelSize = {MilCmdVisualSetSize, hBezel, 100.0, 60.0};
        pSink->Send(&bezelSize, sizeof(bezelSize));
        MILCMD_SPRITEVISUAL_SETBRUSH setBezel = {MilCmdSpriteVisualSetBrush, hBezel, hMaskBrush};
        pSink->Send(&setBezel, sizeof(setBezel));
    }
}

TEST(Render_MaskBrushNineGrid)
{
    const Scene::Script script = {"mask brush nine-grid", Scene::Color(0, 0, 1), BuildMaskNineGrid, nullptr};
    Played played;
    s_nineGridStretch = 1;      // Fill
    if (PlaySurfacePrimitives(script, true, played))
    {
        const DWORD c_bezelBlack = 0xFF000000, c_wallpaperGreen = 0xFF00FF00, c_bgBlue = 0xFF0000FF;
        // 10 px black bezel along all four edges; hollow interior (30..110, 30..70) reveals green wallpaper.
        ExpectPixel(played.pTarget, 25, 25, c_bezelBlack);       // top-left corner slice
        ExpectPixel(played.pTarget, 70, 25, c_bezelBlack);       // top edge slice
        ExpectPixel(played.pTarget, 25, 50, c_bezelBlack);       // left edge slice
        ExpectPixel(played.pTarget, 115, 50, c_bezelBlack);      // right edge slice
        ExpectPixel(played.pTarget, 70, 75, c_bezelBlack);       // bottom edge slice
        ExpectPixel(played.pTarget, 70, 50, c_wallpaperGreen);   // hollow center shows wallpaper
        ExpectPixel(played.pTarget, 10, 50, c_bgBlue);           // outside the visual
    }
    FinishSurfacePrimitives(played);
}

// The grid divides the rectangle its source's stretch gives it (tools/win10/wucsuite, nine.surface): a 4:3 surface,
// uniform in the 100x60 visual, is the 80x60 in its middle, (30, 20)..(110, 80).
TEST(Render_NineGridDividesStretchedSource)
{
    const Scene::Script script = {"nine-grid in a uniform stretch", Scene::Color(0, 0, 1), BuildMaskNineGrid, nullptr};
    Played played;
    s_nineGridStretch = 2;      // Uniform
    if (PlaySurfacePrimitives(script, true, played))
    {
        const DWORD c_bezelBlack = 0xFF000000, c_wallpaperGreen = 0xFF00FF00;
        ExpectPixel(played.pTarget, 25, 50, c_wallpaperGreen);
        ExpectPixel(played.pTarget, 35, 50, c_bezelBlack);
        ExpectPixel(played.pTarget, 70, 25, c_bezelBlack);
        ExpectPixel(played.pTarget, 70, 50, c_wallpaperGreen);
        ExpectPixel(played.pTarget, 105, 50, c_bezelBlack);
        ExpectPixel(played.pTarget, 115, 50, c_wallpaperGreen);
    }
    FinishSurfacePrimitives(played);
}

// A min blend whose edges fall between pixels: a pixel it hardly covers keeps what is under it (wucsuite's
// visual.compositemode). The 4:3 surface, uniform in the 90x50 visual at (20, 20), is (31.7, 20)..(98.3, 70).
namespace
{
    void BuildMinBlend(Scene::Builder &b, HMIL_RESOURCE hRoot)
    {
        Scene::ISink *pSink = b.Sink();
        s_hPrimitiveSurface = pSink->Create(TYPE_COMPOSITIONSURFACEBITMAP);
        MILCMD_COMPOSITIONSURFACEBITMAP bitmap = {MilCmdCompositionSurfaceBitmap, s_hPrimitiveSurface,
                                                  reinterpret_cast<UINT64>(s_hSurfaceHandle), 0};
        pSink->Send(&bitmap, sizeof(bitmap));
        HMIL_RESOURCE hBrush = pSink->Create(TYPE_SURFACEBRUSH);
        MILCMD_SURFACEBRUSH_SETSURFACE surface = {MilCmdSurfaceBrushSetSurface, hBrush, s_hPrimitiveSurface, {0, 0, 0, 0}};
        pSink->Send(&surface, sizeof(surface));
        MILCMD_SURFACEBRUSH_SETSTRETCH stretch = {MilCmdSurfaceBrushSetStretch, hBrush, MilCompositionStretch::Uniform};
        pSink->Send(&stretch, sizeof(stretch));
        HMIL_RESOURCE hVisual = Sprite(b, hRoot, hBrush, 20.0, 20.0, 90.0, 50.0);
        MILCMD_VISUAL_SETMODES modes = {MilCmdVisualSetModes, hVisual, MilVisualModeFlags::Composite | MilVisualModeFlags::Border};
        modes.compositeMode = MilVisualCompositeMode::MinBlend;
        modes.borderMode = MilVisualBorderMode::Soft;
        pSink->Send(&modes, sizeof(modes));
    }
}

TEST(Render_MinBlendEdges)
{
    const Scene::Script script = {"min blend", Scene::Color(0, 0, 1), BuildMinBlend, nullptr};
    Played played;
    if (PlaySurfacePrimitives(script, true, played))
    {
        ExpectPixel(played.pTarget, 60, 45, 0xFF000000);        // inside: MIN(c_halvesLeft, blue)
        ExpectPixel(played.pTarget, 31, 45, 0xFF0000FF);        // covered by a third
        ExpectPixel(played.pTarget, 98, 45, 0xFF0000FF);
        ExpectPixel(played.pTarget, 60, 19, 0xFF0000FF);        // beside an edge on a pixel's: not covered
        ExpectPixel(played.pTarget, 60, 70, 0xFF0000FF);
    }
    FinishSurfacePrimitives(played);
}

// PORT10: 19041's effect graphs (docs/EffectGraph.md): the effects of a subgraph are linked, so a value over 1 between
// two of them survives, as in acrylic's saturation under its tint: a flood of (0.8, 0.3, 0.2) saturated by 1.8 is
// (1.121, 0.221, 0.041), and (0.1, 0.1, 0.4) at half opacity over it (0.610, 0.160, 0.220). Cut to 1 in between, the red
// would be 0.55.
namespace
{
    HANDLE s_hGraphSection;
    UINT s_cbGraph;

    // wuceffects' serialized FlattenedEffectGraph (CEffectGraph::Create).
    struct GraphWriter
    {
        BYTE rgb[1024];
        UINT cb;

        GraphWriter() : cb(0) {}
        void Add(const void *pv, UINT cbValue)
        {
            memcpy(rgb + cb, pv, cbValue);
            cb += cbValue;
        }
        void UInt(UINT u) { Add(&u, sizeof(u)); }
        // One property; its sources are nodes.
        void Node(const GUID &id, UINT cSources, const UINT *piSources, const void *pProperty, UINT cbProperty)
        {
            const WORD wFlags = 0;
            Add(&id, sizeof(id));
            UInt(0);
            UInt(cSources);
            for (UINT i = 0; i < cSources; ++i)
            {
                UInt(CEffectGraph::Source::FromNode);
                UInt(piSources[i]);
            }
            Add(&wFlags, sizeof(wFlags));
            Add(pProperty, cbProperty);
        }
    };

    void BuildLinkedEffects(Scene::Builder &b, HMIL_RESOURCE hRoot)
    {
        Scene::ISink *pSink = b.Sink();
        HMIL_RESOURCE hSection = pSink->Create(TYPE_SHAREDSECTION);
        MILCMD_SHAREDSECTION section = {MilCmdSharedSection, hSection, reinterpret_cast<UINT64>(s_hGraphSection), 4096};
        pSink->Send(&section, sizeof(section));
        HMIL_RESOURCE hTemplate = pSink->Create(TYPE_EFFECTTEMPLATE);
        MILCMD_EFFECTTEMPLATE description = {MilCmdEffectTemplate, hTemplate, hSection, 0, s_cbGraph};
        pSink->Send(&description, sizeof(description));
        HMIL_RESOURCE hBrush = pSink->Create(TYPE_EFFECTBRUSH);
        MILCMD_EFFECTBRUSH_SETTEMPLATE set = {MilCmdEffectBrushSetTemplate, hBrush, hTemplate};
        pSink->Send(&set, sizeof(set));
        Sprite(b, hRoot, hBrush, 20.0, 20.0, 100.0, 60.0);
    }
}

TEST(Render_LinkedEffects)
{
    const GUID flood = {0x61c23c20, 0xae69, 0x4d8e, {0x94, 0xcf, 0x50, 0x07, 0x8d, 0xf6, 0x38, 0xf2}};
    const GUID saturation = {0x5cb2d9cf, 0x327d, 0x459f, {0xa0, 0xce, 0x40, 0xc0, 0xb2, 0x08, 0x6b, 0xf7}};
    const GUID composite = {0x48fc9f51, 0xf6ac, 0x48f1, {0x8b, 0x58, 0x3b, 0x28, 0xac, 0x46, 0xf7, 0x6d}};
    const float rgBase[4] = {0.8f, 0.3f, 0.2f, 1.0f}, rgTint[4] = {0.1f, 0.1f, 0.4f, 0.5f}, amount = 1.8f;
    const UINT c_sourceOver = 0, c_base = 0, rgLayers[2] = {1, 2};
    GraphWriter graph;
    graph.UInt(0);              // inputs
    graph.UInt(1);              // subgraphs: its nodes (the last is its output), no inputs, a flag
    graph.UInt(4);
    for (UINT i = 0; i < 4; ++i)
        graph.UInt(i);
    graph.UInt(0);
    const BYTE flag = 0;
    graph.Add(&flag, sizeof(flag));
    graph.UInt(4);
    graph.Node(flood, 0, nullptr, rgBase, sizeof(rgBase));
    graph.Node(saturation, 1, &c_base, &amount, sizeof(amount));
    graph.Node(flood, 0, nullptr, rgTint, sizeof(rgTint));
    graph.Node(composite, 2, rgLayers, &c_sourceOver, sizeof(c_sourceOver));
    graph.UInt(0);              // animatable properties
    s_cbGraph = graph.cb;
    s_hGraphSection = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, 4096, nullptr);
    void *pView = MapViewOfFile(s_hGraphSection, FILE_MAP_WRITE, 0, 0, 0);
    CHECK(pView != nullptr);
    if (!pView)
        return;
    memcpy(pView, graph.rgb, graph.cb);
    UnmapViewOfFile(pView);

    const Scene::Script script = {"linked effects", Scene::Color(0, 0, 1), BuildLinkedEffects, nullptr};
    Played played;
    if (Play(script, c_flagsNoOcclusion, played))
    {
        ExpectPixel(played.pTarget, 60, 50, 0xFF9C2938, 1);
        ExpectPixel(played.pTarget, 10, 50, 0xFF0000FF);
    }
    Finish(played);
    CloseHandle(s_hGraphSection);
}

// A graph that surely draws nothing is known before it is drawn, and one that may draw is never taken for one
// (docs/EffectGraph.md, IsTransparent): the light of XAML's reveal brushes, over which a tile's graph is made.
namespace
{
    struct RangeClient : CEffectGraph::Client
    {
        float light;
        HRESULT DrawInput(UINT, const RECT &, FilterEffectImage *) override { return E_NOTIMPL; }
        bool GetInputTexture(UINT, const CEffectGraph::Space &, FilterEffectInput *) override { return false; }
        bool GetProperty(UINT, CMilExpressionValue *) override { return false; }
        HRESULT DrawLight(const CEffectGraph::Space &, const Lighting::SceneAmounts &, const FilterEffectImage *,
                          const FilterEffectOutput &) override { return E_NOTIMPL; }
        bool GetEvenLight(const Lighting::SceneAmounts &, float (*pColor)[4]) override
        {
            for (float &channel : *pColor)
                channel = light;
            return light >= 0.0f;       // below: a light that is not even
        }
    };

    // The input, or a flood of this alpha, in mode over the scene's light times (0.2, 0.2, 0.2, 0.2).
    bool IsGraphTransparent(float light, float alpha, UINT mode)
    {
        const GUID flood = {0x61c23c20, 0xae69, 0x4d8e, {0x94, 0xcf, 0x50, 0x07, 0x8d, 0xf6, 0x38, 0xf2}};
        const GUID scene = {0x91bb5e52, 0x95d1, 0x4f8b, {0x9a, 0x5a, 0x64, 0x08, 0xb2, 0x4b, 0x8c, 0x6a}};
        const GUID arithmetic = {0xfc151437, 0x049a, 0x4784, {0xa2, 0x4a, 0xf1, 0xc4, 0xda, 0xf2, 0x09, 0x87}};
        const GUID composite = {0x48fc9f51, 0xf6ac, 0x48f1, {0x8b, 0x58, 0x3b, 0x28, 0xac, 0x46, 0xf7, 0x6d}};
        const float rgFlood[4] = {1.0f, 1.0f, 1.0f, alpha}, rgHalf[4] = {1.0f, 1.0f, 1.0f, 0.2f};
        const float rgScene[5] = {0.0f, 1.0f, 0.0f, 0.0f, 0.0f}, rgMultiply[4] = {1.0f, 0.0f, 0.0f, 0.0f};
        const UINT rgProduct[2] = {1, 2}, rgLayers[2] = {0, 3};
        GraphWriter graph;
        graph.UInt(0);
        graph.UInt(1);
        graph.UInt(5);
        for (UINT i = 0; i < 5; ++i)
            graph.UInt(i);
        graph.UInt(0);
        const BYTE flag = 0;
        graph.Add(&flag, sizeof(flag));
        graph.UInt(5);
        graph.Node(flood, 0, nullptr, rgFlood, sizeof(rgFlood));
        const WORD rgFlags[5] = {};     // five properties
        graph.Add(&scene, sizeof(scene));
        graph.UInt(0);
        graph.UInt(0);
        graph.Add(rgFlags, sizeof(rgFlags));
        graph.Add(rgScene, sizeof(rgScene));
        graph.Node(flood, 0, nullptr, rgHalf, sizeof(rgHalf));
        const BYTE rgClamp[4] = {};     // two properties
        graph.Add(&arithmetic, sizeof(arithmetic));
        graph.UInt(0);
        graph.UInt(2);
        for (UINT iNode : rgProduct)
        {
            graph.UInt(CEffectGraph::Source::FromNode);
            graph.UInt(iNode);
        }
        graph.Add(rgFlags, 2 * sizeof(rgFlags[0]));
        graph.Add(rgMultiply, sizeof(rgMultiply));
        graph.Add(rgClamp, sizeof(rgClamp));
        graph.Node(composite, 2, rgLayers, &mode, sizeof(mode));
        graph.UInt(0);

        CEffectGraph *pGraph = nullptr;
        CHECK_EQ(CEffectGraph::Create(graph.rgb, graph.cb, &pGraph), S_OK);
        if (!pGraph)
            return false;
        RangeClient client;
        client.light = light;
        const CEffectGraph::Space space = {1.0f, 1.0f};
        const bool fTransparent = pGraph->IsTransparent(nullptr, &client, space);
        WPF::g_pProcessHeap->Free(pGraph);
        return fTransparent;
    }
}

TEST(Render_TransparentGraphs)
{
    const UINT sourceOver = 0, sourceIn = 2, plus = 9;
    CHECK(IsGraphTransparent(0.0f, 0.0f, sourceOver));          // no light, nothing under it
    CHECK(IsGraphTransparent(0.0f, 0.0f, plus));
    CHECK(!IsGraphTransparent(0.5f, 0.0f, sourceOver));         // light
    CHECK(!IsGraphTransparent(0.05f, 0.0f, plus));              // a little: 2.55 of 255
    CHECK(!IsGraphTransparent(0.0f, 0.5f, sourceOver));         // a tint
    CHECK(!IsGraphTransparent(-1.0f, 0.0f, sourceOver));        // light that differs from pixel to pixel
    CHECK(!IsGraphTransparent(0.0f, 0.0f, sourceIn));           // a mode it does not work out
}

// PORT10: 19041's shadows, layer visuals and redirect visuals (docs/LayerEffects.md), with squares of one colour over
// blue.
namespace
{
    HMIL_RESOURCE Square(Scene::Builder &b, HMIL_RESOURCE hParent, double x, double y, double size,
                         const D3DCOLORVALUE &color)
    {
        Scene::ISink *pSink = b.Sink();
        HMIL_RESOURCE hVisual = b.Visual(hParent, x, y);
        MILCMD_VISUAL_SETSIZE setSize = {MilCmdVisualSetSize, hVisual, size, size};
        pSink->Send(&setSize, sizeof(setSize));
        HMIL_RESOURCE hBrush = pSink->Create(TYPE_COLORBRUSH);
        MILCMD_COLORBRUSH_SETCOLOR setColor = {MilCmdColorBrushSetColor, hBrush, color};
        pSink->Send(&setColor, sizeof(setColor));
        MILCMD_SPRITEVISUAL_SETBRUSH setBrush = {MilCmdSpriteVisualSetBrush, hVisual, hBrush};
        pSink->Send(&setBrush, sizeof(setBrush));
        return hVisual;
    }

    void SetUInt(Scene::ISink *pSink, HMIL_RESOURCE h, UINT slot, UINT value)
    {
        MILCMD_RESOURCE_SETUINT set = {MilCmdResourceSetUInt, h, slot, value};
        pSink->Send(&set, sizeof(set));
    }

    void SetReference(Scene::ISink *pSink, HMIL_RESOURCE h, UINT slot, HMIL_RESOURCE hReference)
    {
        MILCMD_RESOURCE_SETREFERENCE set = {MilCmdResourceSetReference, h, slot, hReference};
        pSink->Send(&set, sizeof(set));
    }

    // Green, unblurred, 10 to the right and below.
    HMIL_RESOURCE Shadow(Scene::ISink *pSink, UINT policy)
    {
        HMIL_RESOURCE hShadow = pSink->Create(TYPE_DROPSHADOW);
        MILCMD_RESOURCE_SETVALUEPROPERTY blur = {MilCmdResourceSetValueProperty, hShadow, 0, MilExpressionType::Scalar, {0}};
        MILCMD_RESOURCE_SETVALUEPROPERTY color = {MilCmdResourceSetValueProperty, hShadow, 1, MilExpressionType::Vector4,
                                                  {0, 1, 0, 1}};
        MILCMD_RESOURCE_SETVALUEPROPERTY offset = {MilCmdResourceSetValueProperty, hShadow, 3, MilExpressionType::Vector3,
                                                   {10, 10, 0}};
        pSink->Send(&blur, sizeof(blur));
        pSink->Send(&color, sizeof(color));
        pSink->Send(&offset, sizeof(offset));
        SetUInt(pSink, hShadow, MilNodeSlots::DropShadow::SourcePolicy, policy);
        return hShadow;
    }

    void BuildLayerEffects(Scene::Builder &b, HMIL_RESOURCE hRoot)
    {
        namespace Slots = MilNodeSlots::Visual;
        Scene::ISink *pSink = b.Sink();
        const D3DCOLORVALUE red = {1.0f, 0.0f, 0.0f, 1.0f};
        // A sprite and its shadow, (20, 20)-(60, 60).
        SetReference(pSink, Square(b, hRoot, 20, 20, 40, red), Slots::Shadow, Shadow(pSink, 0));
        // A layer of 60 x 60 at (100, 20) with a square of 20 at its (10, 10) and one it cuts at (50, 50), their shadow.
        HMIL_RESOURCE hLayer = b.Visual(hRoot, 100, 20);
        MILCMD_VISUAL_SETSIZE setSize = {MilCmdVisualSetSize, hLayer, 60, 60};
        pSink->Send(&setSize, sizeof(setSize));
        SetUInt(pSink, hLayer, Slots::Kind, Slots::KindLayer);
        SetReference(pSink, hLayer, Slots::Shadow, Shadow(pSink, 1));
        Square(b, hLayer, 10, 10, 20, red);
        Square(b, hLayer, 50, 50, 20, red);
        // A square at (20, 100) holding another at its (10, 10); shown again at (100, 100) without its offset.
        HMIL_RESOURCE hSource = Square(b, hRoot, 20, 100, 40, red);
        const D3DCOLORVALUE green = {0.0f, 1.0f, 0.0f, 1.0f};
        Square(b, hSource, 10, 10, 10, green);
        HMIL_RESOURCE hRedirect = b.Visual(hRoot, 100, 100);
        SetUInt(pSink, hRedirect, Slots::Kind, Slots::KindRedirect);
        SetReference(pSink, hRedirect, Slots::Source, hSource);
    }
}

TEST(Render_LayerEffects)
{
    const Scene::Script script = {"layer effects", Scene::Color(0, 0, 1), BuildLayerEffects, nullptr};
    Played played;
    if (Play(script, c_flagsNoOcclusion, played))
    {
        const DWORD c_blue = 0xFF0000FF, c_red = 0xFFFF0000, c_green = 0xFF00FF00;
        ExpectPixel(played.pTarget, 25, 25, c_red);
        ExpectPixel(played.pTarget, 65, 65, c_green);
        ExpectPixel(played.pTarget, 65, 25, c_blue);
        ExpectPixel(played.pTarget, 115, 35, c_red);        // the layer's first square
        ExpectPixel(played.pTarget, 135, 55, c_green);      // its shadow
        ExpectPixel(played.pTarget, 145, 35, c_blue);
        ExpectPixel(played.pTarget, 155, 75, c_red);        // the second, cut at (160, 80)
        ExpectPixel(played.pTarget, 165, 85, c_green);
        ExpectPixel(played.pTarget, 165, 75, c_blue);
        ExpectPixel(played.pTarget, 175, 95, c_blue);
        ExpectPixel(played.pTarget, 25, 105, c_red);        // the redirected visual itself
        ExpectPixel(played.pTarget, 105, 105, c_red);       // and again
        ExpectPixel(played.pTarget, 115, 115, c_green);
        ExpectPixel(played.pTarget, 145, 145, c_blue);
    }
    Finish(played);
}

// PORT10: 19041's composition lights (docs/Lighting.md), on white squares over blue.
namespace
{
    HMIL_RESOURCE s_hLight;

    void SetFloats(Scene::ISink *pSink, HMIL_RESOURCE h, UINT property, UINT type, float x, float y = 0, float z = 0,
                   float w = 0)
    {
        MILCMD_RESOURCE_SETVALUEPROPERTY set = {MilCmdResourceSetValueProperty, h, property, type, {x, y, z, w}};
        pSink->Send(&set, sizeof(set));
    }

    void Append(Scene::ISink *pSink, HMIL_RESOURCE h, UINT slot, HMIL_RESOURCE hItem)
    {
        struct { MILCMD_RESOURCE_SETARRAY cmd; UINT item; } append = {{MilCmdResourceSetArray, h, slot, TRUE, 4}, hItem};
        pSink->Send(&append, sizeof(append));
    }

    void BuildLights(Scene::Builder &b, HMIL_RESOURCE hRoot)
    {
        namespace Slots = MilNodeSlots::Light;
        Scene::ISink *pSink = b.Sink();
        const D3DCOLORVALUE white = {1.0f, 1.0f, 1.0f, 1.0f};
        // An ambient light of half red on a square, on its child, and not on the one it excludes.
        HMIL_RESOURCE hParent = Square(b, hRoot, 20, 20, 60, white);
        Square(b, hParent, 5, 5, 20, white);
        HMIL_RESOURCE hExcluded = Square(b, hParent, 35, 35, 20, white);
        s_hLight = pSink->Create(TYPE_COMPOSITIONAMBIENTLIGHT);
        SetFloats(pSink, s_hLight, 3, MilExpressionType::Vector4, 1, 0, 0, 1);
        SetFloats(pSink, s_hLight, 4, MilExpressionType::Scalar, 0.5f);
        Append(pSink, s_hLight, Slots::Targets, hParent);
        Append(pSink, s_hLight, Slots::Exclusions, hExcluded);
        // A distant light straight down: 0.6 of diffuse and 0.4 of specular light.
        HMIL_RESOURCE hFacing = Square(b, hRoot, 100, 20, 40, white);
        HMIL_RESOURCE hDistant = pSink->Create(TYPE_COMPOSITIONDISTANTLIGHT);
        SetFloats(pSink, hDistant, 3, MilExpressionType::Vector4, 0, 1, 0, 1);
        SetReference(pSink, hDistant, Slots::CoordinateSpace, hFacing);
        Append(pSink, hDistant, Slots::Targets, hFacing);
        // One whose space is another visual's is no light.
        HMIL_RESOURCE hStranger = Square(b, hRoot, 160, 20, 40, white);
        HMIL_RESOURCE hElsewhere = pSink->Create(TYPE_COMPOSITIONDISTANTLIGHT);
        SetReference(pSink, hElsewhere, Slots::CoordinateSpace, hFacing);
        Append(pSink, hElsewhere, Slots::Targets, hStranger);
        // A point light 10 above a corner, fading out from 20 to 40: straight below it, then 30 off.
        HMIL_RESOURCE hPoint = pSink->Create(TYPE_COMPOSITIONPOINTLIGHT);
        HMIL_RESOURCE hBelow = Square(b, hRoot, 20, 100, 80, white);
        SetFloats(pSink, hPoint, 8, MilExpressionType::Vector3, 10.5f, 10.5f, 10);
        SetFloats(pSink, hPoint, 10, MilExpressionType::Scalar, 20);
        SetFloats(pSink, hPoint, 11, MilExpressionType::Scalar, 40);
        SetReference(pSink, hPoint, Slots::CoordinateSpace, hBelow);
        Append(pSink, hPoint, Slots::Targets, hBelow);
    }
}

TEST(Render_Lights)
{
    const Scene::Script script = {"lights", Scene::Color(0, 0, 1), BuildLights, nullptr};
    Played played;
    if (Play(script, c_flagsNoOcclusion, played))
    {
        ExpectPixel(played.pTarget, 60, 30, 0xFF800000, 2);
        ExpectPixel(played.pTarget, 30, 30, 0xFF800000, 2);
        ExpectPixel(played.pTarget, 65, 65, 0xFFFFFFFF);
        ExpectPixel(played.pTarget, 120, 40, 0xFF00FF00, 1);
        ExpectPixel(played.pTarget, 180, 40, 0xFFFFFFFF);
        ExpectPixel(played.pTarget, 30, 110, 0xFFFFFFFF, 1);
        // 31.62 away: 0.419 of the light, at a slope of 0.3162: 0.6 of that, and 0.4 of cos(35.78 deg)^16.
        const float diffuse = 0.6f * 0.31623f, specular = 0.4f * powf(0.81124f, 16.0f);
        const DWORD level = static_cast<DWORD>((diffuse + specular) * 0.41886f * 255.0f + 0.5f);
        ExpectPixel(played.pTarget, 60, 110, 0xFF000000 | level * 0x10101, 2);
        ExpectPixel(played.pTarget, 85, 165, 0xFF000000);       // past 40
    }
    Finish(played);
}

// A spot light straight down, 10 above two squares' parent: it moves with the pointer in XAML's reveal highlight. A frame
// is drawn when its cone reaches or leaves a square, and none while it moves where it reaches neither (docs/Lighting.md).
namespace
{
    HMIL_RESOURCE s_hSpotLight, s_hSpotTransform;

    void SetMatrix(Scene::ISink *pSink, HMIL_RESOURCE h, float x)
    {
        MILCMD_RESOURCE_SETVALUEPROPERTY set = {MilCmdResourceSetValueProperty, h, MilAnimatedProperty::ComponentMatrix,
                                                MilExpressionType::Matrix4x4, {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, x, 0, 0, 1}};
        pSink->Send(&set, sizeof(set));
    }

    void MoveSpotLight(Scene::ISink *pSink, float x, float y)
    {
        SetFloats(pSink, s_hSpotLight, 12, MilExpressionType::Vector3, x, y, 10);
    }

    void BuildSpotLight(Scene::Builder &b, HMIL_RESOURCE hRoot)
    {
        namespace Slots = MilNodeSlots::Light;
        Scene::ISink *pSink = b.Sink();
        const D3DCOLORVALUE white = {1.0f, 1.0f, 1.0f, 1.0f};
        HMIL_RESOURCE hParent = b.Visual(hRoot, 20, 20);
        Square(b, hParent, 0, 0, 40, white);
        Square(b, hParent, 100, 0, 40, white);
        s_hSpotLight = pSink->Create(TYPE_COMPOSITIONSPOTLIGHT);
        SetFloats(pSink, s_hSpotLight, 8, MilExpressionType::Scalar, 0.7f);     // inner and outer angle: 8.4 and 10 away
        SetFloats(pSink, s_hSpotLight, 13, MilExpressionType::Scalar, 0.7853982f);
        MoveSpotLight(pSink, 20.5f, 20.5f);
        SetReference(pSink, s_hSpotLight, Slots::CoordinateSpace, hParent);
        Append(pSink, s_hSpotLight, Slots::Targets, hParent);
        // A square of its own transform, out of the light.
        HMIL_RESOURCE hMoved = Square(b, hRoot, 20, 100, 20, white);
        s_hSpotTransform = pSink->Create(TYPE_COMPONENTTRANSFORM3D);
        SetMatrix(pSink, s_hSpotTransform, 10);
        MILCMD_VISUAL_HANDLE set = {MilCmdVisualSetTransform, hMoved, s_hSpotTransform};
        pSink->Send(&set, sizeof(set));
    }

    bool DrawsFrame(Played &played)
    {
        played.pSink->Commit();
        bool fPresent = false;
        CHECK_EQ(played.pTarget->Render(&fPresent), S_OK);
        if (fPresent)
            CHECK_EQ(played.pTarget->Present(), S_OK);
        return fPresent;
    }
}

TEST(Render_SpotLightRedraws)
{
    const Scene::Script script = {"spot light", Scene::Color(0, 0, 1), BuildSpotLight, nullptr};
    Played played;
    if (Play(script, c_flagsNoOcclusion, played))
    {
        const DWORD c_black = 0xFF000000;
        CHECK((ReadPixel(played.pTarget, 40, 40) & 0xFF) > 0x80);
        ExpectPixel(played.pTarget, 25, 25, c_black);
        ExpectPixel(played.pTarget, 140, 40, c_black);
        CHECK(!DrawsFrame(played));                 // nothing changed

        MoveSpotLight(played.pSink, 120.5f, 20.5f);
        CHECK(DrawsFrame(played));                  // from one square to the other
        ExpectPixel(played.pTarget, 40, 40, c_black);
        CHECK((ReadPixel(played.pTarget, 140, 40) & 0xFF) > 0x80);

        MoveSpotLight(played.pSink, 70.5f, 20.5f);
        CHECK(DrawsFrame(played));                  // off it
        ExpectPixel(played.pTarget, 140, 40, c_black);
        MoveSpotLight(played.pSink, 72.5f, 25.5f);
        CHECK(!DrawsFrame(played));                 // between them

        MoveSpotLight(played.pSink, 20.5f, 20.5f);
        CHECK(DrawsFrame(played));                  // back
        CHECK((ReadPixel(played.pTarget, 40, 40) & 0xFF) > 0x80);
    }
    Finish(played);
}

// The matrix of a component transform set to what it is, as Start's expressions do every frame, draws nothing
// (docs/CMilComponentTransform3DDuce.md).
TEST(Render_SameMatrixDrawsNothing)
{
    const Scene::Script script = {"same matrix", Scene::Color(0, 0, 1), BuildSpotLight, nullptr};
    Played played;
    if (Play(script, c_flagsNoOcclusion, played))
    {
        ExpectPixel(played.pTarget, 45, 110, 0xFFFFFFFF);
        SetMatrix(played.pSink, s_hSpotTransform, 10);
        CHECK(!DrawsFrame(played));
        SetMatrix(played.pSink, s_hSpotTransform, 40);
        CHECK(DrawsFrame(played));
        ExpectPixel(played.pTarget, 45, 110, 0xFF0000FF);
        ExpectPixel(played.pTarget, 75, 110, 0xFFFFFFFF);
    }
    Finish(played);
}

// PORT10: 19041's gradients, shapes and visual surfaces (docs/CMilCompositionGradientDuce.md, ShapeTree.md,
// CMilVisualSurfaceDuce.md), over green.
namespace
{
    HMIL_RESOURCE ShapeVisual(Scene::Builder &b, HMIL_RESOURCE hRoot, double x, double y, double width, double height,
                              HMIL_RESOURCE hGeometry, UINT brushSlot, HMIL_RESOURCE hBrush)
    {
        Scene::ISink *pSink = b.Sink();
        HMIL_RESOURCE hVisual = b.Visual(hRoot, x, y);
        MILCMD_VISUAL_SETSIZE size = {MilCmdVisualSetSize, hVisual, width, height};
        pSink->Send(&size, sizeof(size));
        SetUInt(pSink, hVisual, MilNodeSlots::Visual::Kind, MilNodeSlots::Visual::KindShape);
        HMIL_RESOURCE hShape = pSink->Create(TYPE_SPRITESHAPE);
        SetFloats(pSink, hShape, 12, MilExpressionType::Scalar, 10);        // the stroke's thickness
        SetReference(pSink, hShape, MilNodeSlots::Shape::Geometry, hGeometry);
        SetReference(pSink, hShape, brushSlot, hBrush);
        Append(pSink, hVisual, MilNodeSlots::Visual::Shapes, hShape);
        return hVisual;
    }

    HMIL_RESOURCE Ellipse(Scene::ISink *pSink, float x, float y, float rx, float ry)
    {
        HMIL_RESOURCE hEllipse = pSink->Create(TYPE_ELLIPSEGEOMETRY);
        SetFloats(pSink, hEllipse, 4, MilExpressionType::Vector2, x, y);
        SetFloats(pSink, hEllipse, 5, MilExpressionType::Vector2, rx, ry);
        return hEllipse;
    }

    void BuildVectors(Scene::Builder &b, HMIL_RESOURCE hRoot)
    {
        Scene::ISink *pSink = b.Sink();
        const D3DCOLORVALUE red = {1.0f, 0.0f, 0.0f, 1.0f}, blue = {0.0f, 0.0f, 1.0f, 1.0f};
        // Red to blue, left to right.
        HMIL_RESOURCE hGradient = pSink->Create(TYPE_COMPOSITIONLINEARGRADIENT);
        for (UINT i = 0; i < 2; ++i)
        {
            HMIL_RESOURCE hStop = pSink->Create(TYPE_GRADIENTSTOP);
            SetFloats(pSink, hStop, 0, MilExpressionType::Scalar, static_cast<float>(i));
            SetFloats(pSink, hStop, 1, MilExpressionType::Vector4, i ? 0.0f : 1.0f, 0.0f, i ? 1.0f : 0.0f, 1.0f);
            Append(pSink, hGradient, MilNodeSlots::Gradient::Stops, hStop);
        }
        Sprite(b, hRoot, hGradient, 20, 20, 100, 20);
        // An ellipse over (20, 60)-(80, 100), and the first half of a line along y 70, 10 thick.
        HMIL_RESOURCE hRed = ColorBrush(pSink, 1, 0, 0);
        ShapeVisual(b, hRoot, 20, 60, 60, 40, Ellipse(pSink, 30, 20, 30, 20), MilNodeSlots::Shape::Fill, hRed);
        HMIL_RESOURCE hLine = pSink->Create(TYPE_LINEGEOMETRY);
        SetFloats(pSink, hLine, 4, MilExpressionType::Vector2, 0, 10);
        SetFloats(pSink, hLine, 5, MilExpressionType::Vector2, 100, 10);
        SetFloats(pSink, hLine, 2, MilExpressionType::Scalar, 0.5f);
        ShapeVisual(b, hRoot, 100, 60, 100, 20, hLine, MilNodeSlots::Shape::Stroke, hRed);
        // A circle of 15 in a view box of 30 x 30, shown in 60 x 60: twice as large, (20, 120)-(80, 180).
        HMIL_RESOURCE hBoxed = ShapeVisual(b, hRoot, 20, 120, 60, 60, Ellipse(pSink, 15, 15, 15, 15),
                                           MilNodeSlots::Shape::Fill, hRed);
        HMIL_RESOURCE hViewBox = pSink->Create(TYPE_VIEWBOX);
        SetFloats(pSink, hViewBox, 1, MilExpressionType::Vector2, 30, 30);
        SetReference(pSink, hBoxed, MilNodeSlots::Visual::ViewBox, hViewBox);
        // A square of 20 with a blue one in its corner, and its surface over 40 x 40 at (240, 60).
        HMIL_RESOURCE hSource = Square(b, hRoot, 240, 20, 20, red);
        Square(b, hSource, 10, 10, 10, blue);
        HMIL_RESOURCE hSurface = pSink->Create(TYPE_VISUALSURFACE);
        SetFloats(pSink, hSurface, 2, MilExpressionType::Vector2, 20, 20);
        SetReference(pSink, hSurface, MilNodeSlots::VisualSurface::SourceVisual, hSource);
        HMIL_RESOURCE hBrush = pSink->Create(TYPE_SURFACEBRUSH);
        MILCMD_SURFACEBRUSH_SETSURFACE surface = {MilCmdSurfaceBrushSetSurface, hBrush, hSurface, {0, 0, 0, 0}};
        pSink->Send(&surface, sizeof(surface));
        MILCMD_SURFACEBRUSH_SETSTRETCH stretch = {MilCmdSurfaceBrushSetStretch, hBrush, MilCompositionStretch::Fill};
        pSink->Send(&stretch, sizeof(stretch));
        Sprite(b, hRoot, hBrush, 240, 60, 40, 40);
    }
}

// PORT10: a visual turned about its anchor point (docs/CMilComponentTransform3DDuce.md): the middle of the lower edge of
// 40 x 20, which is at the visual's offset (100, 100). A quarter turn puts it over (100, 80)-(120, 120).
namespace
{
    void BuildAnchorPoint(Scene::Builder &b, HMIL_RESOURCE hRoot)
    {
        Scene::ISink *pSink = b.Sink();
        HMIL_RESOURCE hSprite = Sprite(b, hRoot, ColorBrush(pSink, 1, 0, 0), 100, 100, 40, 20);
        HMIL_RESOURCE hTransform = pSink->Create(TYPE_COMPONENTTRANSFORM3D);
        SetFloats(pSink, hTransform, MilAnimatedProperty::ComponentAnchorPoint, MilExpressionType::Vector2, 0.5f, 1.0f);
        SetFloats(pSink, hTransform, MilAnimatedProperty::ComponentRotationAngle, MilExpressionType::Scalar, 90.0f);
        MILCMD_VISUAL_HANDLE set = {MilCmdVisualSetTransform, hSprite, hTransform};
        pSink->Send(&set, sizeof(set));
    }
}

TEST(Render_AnchorPoint)
{
    const Scene::Script script = {"anchor point", Scene::Color(0, 1, 0), BuildAnchorPoint, nullptr};
    Played played;
    if (Play(script, c_flagsNoOcclusion, played))
    {
        const DWORD c_red = 0xFFFF0000, c_green = 0xFF00FF00;
        ExpectPixel(played.pTarget, 102, 82, c_red);
        ExpectPixel(played.pTarget, 117, 117, c_red);
        ExpectPixel(played.pTarget, 97, 100, c_green);
        ExpectPixel(played.pTarget, 122, 100, c_green);
        ExpectPixel(played.pTarget, 110, 77, c_green);
        ExpectPixel(played.pTarget, 110, 122, c_green);
    }
    Finish(played);
}

TEST(Render_GradientsShapesAndSurfaces)
{
    Platform::SetOsBuildForTests(Platform::c_build19041);
    void **ppCreateFactory = Platform::SlotForTests("D2D1CreateFactory");       // strokes are Direct2D's
    CHECK(ppCreateFactory != nullptr);
    if (ppCreateFactory)
        *ppCreateFactory = GetProcAddress(LoadLibraryW(L"d2d1.dll"), "D2D1CreateFactory");
    const Scene::Script script = {"gradients, shapes, surfaces", Scene::Color(0, 1, 0), BuildVectors, nullptr};
    Played played;
    if (Play(script, c_flagsNoOcclusion, played))
    {
        const DWORD c_red = 0xFFFF0000, c_blue = 0xFF0000FF, c_green = 0xFF00FF00;
        ExpectPixel(played.pTarget, 20, 30, 0xFFFE0001, 2);
        ExpectPixel(played.pTarget, 45, 30, 0xFFBE0041, 2);     // a quarter in, in sRGB
        ExpectPixel(played.pTarget, 70, 30, 0xFF7E0081, 2);
        ExpectPixel(played.pTarget, 119, 30, 0xFF0100FE, 2);
        ExpectPixel(played.pTarget, 50, 80, c_red);             // the ellipse
        ExpectPixel(played.pTarget, 23, 80, c_red);
        ExpectPixel(played.pTarget, 26, 64, c_green);           // outside it
        ExpectPixel(played.pTarget, 120, 66, c_red);            // the line, from y 65 to 75, to x 150
        ExpectPixel(played.pTarget, 148, 73, c_red);
        ExpectPixel(played.pTarget, 120, 63, c_green);
        ExpectPixel(played.pTarget, 153, 70, c_green);
        ExpectPixel(played.pTarget, 50, 123, c_red);            // the circle in the view box
        ExpectPixel(played.pTarget, 77, 150, c_red);
        ExpectPixel(played.pTarget, 26, 126, c_green);
        ExpectPixel(played.pTarget, 250, 70, c_red);            // the surface, twice as large
        ExpectPixel(played.pTarget, 270, 90, c_blue);
        ExpectPixel(played.pTarget, 270, 70, c_red);
    }
    Finish(played);
    BindPlatformFakes();
}

// PORT10: 19041's projected shadows (docs/ProjectedShadow.md): green, without blur, on white receivers over blue.
namespace
{
    HMIL_RESOURCE s_hCaster;

    HMIL_RESOURCE ShadowScene(Scene::ISink *pSink, HMIL_RESOURCE hReceiver, UINT order, HMIL_RESOURCE hCaster,
                              HMIL_RESOURCE hLight)
    {
        HMIL_RESOURCE hScene = pSink->Create(TYPE_SHADOWSCENE);
        HMIL_RESOURCE hFrom = pSink->Create(TYPE_SHADOWCASTER), hTo = pSink->Create(TYPE_SHADOWRECEIVER);
        HMIL_RESOURCE hBrush = pSink->Create(TYPE_COLORBRUSH);
        MILCMD_COLORBRUSH_SETCOLOR color = {MilCmdColorBrushSetColor, hBrush, {0.0f, 1.0f, 0.0f, 1.0f}};
        pSink->Send(&color, sizeof(color));
        SetFloats(pSink, hScene, 0, MilExpressionType::Scalar, 0.0f);
        SetReference(pSink, hFrom, MilNodeSlots::ShadowCaster::Brush, hBrush);
        SetReference(pSink, hFrom, MilNodeSlots::ShadowCaster::Visual, hCaster);
        SetReference(pSink, hTo, MilNodeSlots::ShadowReceiver::Visual, hReceiver);
        SetUInt(pSink, hTo, MilNodeSlots::ShadowReceiver::DrawOrder, order);
        SetReference(pSink, hScene, MilNodeSlots::ShadowScene::Light, hLight);
        Append(pSink, hScene, MilNodeSlots::ShadowScene::Casters, hFrom);
        Append(pSink, hScene, MilNodeSlots::ShadowScene::Receivers, hTo);
        return hScene;
    }

    void Raise(Scene::ISink *pSink, HMIL_RESOURCE h, float x, float y, float z)
    {
        MILCMD_VISUAL_SETOFFSET offset = {MilCmdVisualSetOffset, h, x, y, z};
        pSink->Send(&offset, sizeof(offset));
    }

    void BuildProjectedShadows(Scene::Builder &b, HMIL_RESOURCE hRoot)
    {
        Scene::ISink *pSink = b.Sink();
        const D3DCOLORVALUE white = {1.0f, 1.0f, 1.0f, 1.0f}, red = {1.0f, 0.0f, 0.0f, 1.0f};
        // A distant light from the top left: a square 10 above its receiver throws its shadow 10 to the right and below;
        // the receiver's child is over it. Its opacity falls to a half at that height.
        HMIL_RESOURCE hWall = Square(b, hRoot, 20, 20, 80, white);
        Square(b, hWall, 35, 35, 5, white);
        s_hCaster = Square(b, hRoot, 30, 30, 20, red);
        Raise(pSink, s_hCaster, 30, 30, 10);
        HMIL_RESOURCE hDistant = pSink->Create(TYPE_COMPOSITIONDISTANTLIGHT);
        SetFloats(pSink, hDistant, 5, MilExpressionType::Vector3, 1, 1, -1);
        SetReference(pSink, hDistant, MilNodeSlots::Light::CoordinateSpace, hRoot);
        SetFloats(pSink, ShadowScene(pSink, hWall, 1, s_hCaster, hDistant), 7, MilExpressionType::Scalar, 20.0f);
        // A point light 20 above the corner of its receiver: a square of 10 halfway up is twice as large in the shadow,
        // which the receiver cuts, over its child.
        HMIL_RESOURCE hTable = Square(b, hRoot, 120, 20, 50, white);
        Square(b, hTable, 35, 35, 5, white);
        HMIL_RESOURCE hCube = Square(b, hRoot, 0, 0, 20, red);
        Raise(pSink, hCube, 135, 35, 10);
        HMIL_RESOURCE hPoint = pSink->Create(TYPE_COMPOSITIONPOINTLIGHT);
        SetFloats(pSink, hPoint, 8, MilExpressionType::Vector3, 0, 0, 20);
        SetReference(pSink, hPoint, MilNodeSlots::Light::CoordinateSpace, hTable);
        ShadowScene(pSink, hTable, 0, hCube, hPoint);
        // Above the light: no shadow.
        HMIL_RESOURCE hFloor = Square(b, hRoot, 20, 120, 60, white);
        HMIL_RESOURCE hHigh = Square(b, hRoot, 0, 0, 10, red);
        Raise(pSink, hHigh, 25, 125, 30);
        HMIL_RESOURCE hLow = pSink->Create(TYPE_COMPOSITIONPOINTLIGHT);
        SetFloats(pSink, hLow, 8, MilExpressionType::Vector3, 0, 0, 20);
        SetReference(pSink, hLow, MilNodeSlots::Light::CoordinateSpace, hFloor);
        ShadowScene(pSink, hFloor, 0, hHigh, hLow);
    }

    void MoveCaster(Scene::Builder &b)
    {
        Raise(b.Sink(), s_hCaster, 30, 30, 15);
    }
}

TEST(Render_ProjectedShadows)
{
    const Scene::Script script = {"projected shadows", Scene::Color(0, 0, 1), BuildProjectedShadows, MoveCaster};
    Played played;
    if (Play(script, c_flagsNoOcclusion, played))
    {
        const DWORD c_white = 0xFFFFFFFF, c_red = 0xFFFF0000, c_green = 0xFF00FF00;
        ExpectPixel(played.pTarget, 47, 52, 0xFF80FF80, 2);     // at a half, (40, 40)-(60, 60)
        ExpectPixel(played.pTarget, 57, 57, c_white);           // under the child
        ExpectPixel(played.pTarget, 63, 63, c_white);
        // The caster moves up: 15 to the right and below, at a quarter.
        Scene::Builder builder(played.pSink);
        script.pfnUpdate(builder);
        played.pSink->Commit();
        CMilProjectedShadowSceneDuce::UpdateAll(played.pServer->pComposition);
        CHECK_EQ(RenderFrame(played), S_OK);
        ExpectPixel(played.pTarget, 35, 35, c_red);
        ExpectPixel(played.pTarget, 47, 60, 0xFFBFFFBF, 2);
        ExpectPixel(played.pTarget, 63, 63, 0xFFBFFFBF, 2);
        ExpectPixel(played.pTarget, 57, 57, c_white);           // the child
        ExpectPixel(played.pTarget, 66, 60, c_white);
        ExpectPixel(played.pTarget, 42, 60, c_white);           // no longer in it
        ExpectPixel(played.pTarget, 140, 40, c_red);
        ExpectPixel(played.pTarget, 157, 57, c_green);          // over the child
        ExpectPixel(played.pTarget, 168, 52, c_green);
        ExpectPixel(played.pTarget, 172, 52, 0xFF0000FF);       // past the receiver
        ExpectPixel(played.pTarget, 145, 65, c_white);
        ExpectPixel(played.pTarget, 50, 150, c_white);
    }
    Finish(played);
}
