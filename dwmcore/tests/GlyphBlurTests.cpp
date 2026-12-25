// Glyph runs and the Gaussian blur drawn on WARP devices. Each draw is
// also made by the original's code (CD3DGlyphRunPainter::Paint, CHwBlurShader) on a second device with the same
// inputs, and the read-back pixels are compared bit for bit. OpenDWM's window backdrop blur (docs/accent-plan.md §10)
// has its own expectations.

#include "Diff.h"
#include "DeviceTestCommon.h"
#include "ServerHarness.h"
#include "CBlurEffect.h"
#include "CBrushRealizer.h"
#include "CCapturedGlassColorizationParameters.h"
#include "CD3DGlyphBank.h"
#include "CD3DGlyphRunPainter.h"
#include "CD3DSurface.h"
#include "CFillTessellator.h"
#include "CGlyphRunRealization.h"
#include "CGlyphRunResource.h"
#include "CHwBlurShader.h"
#include "CHwDestinationTexture.h"
#include "CHwDestinationTexturePool.h"
#include "CHwSurfaceRenderTarget.h"
#include "CMILBrushSolid.h"
#include "CContextState.h"
#include "CRectangle.h"
#include "CD3DVidMemOnlyTexture.h"
#include "DisplaySettings.h"
#include "MilMath.h"
#include "PathGeometryData.h"
#include "PixelConvert.h"
#include <math.h>

using namespace TestServer;

namespace
{
    const UINT c_size = 64;

    struct TestRenderTarget : CHwSurfaceRenderTarget
    {
        TestRenderTarget(CD3DDeviceLevel1 *pDevice, CD3DSurface *pSurface, UINT width, UINT height)
            : CHwSurfaceRenderTarget(pDevice, DXGI_FORMAT_B8G8R8A8_UNORM, DisplayId::None)
        {
            pSurface->AddRef();
            m_pD3DTargetSurface = pSurface;
            m_uWidth = width;
            m_uHeight = height;
        }
        HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void **ppv) override
        {
            *ppv = nullptr;
            return E_NOINTERFACE;
        }
        ULONG STDMETHODCALLTYPE AddRef() override { return 1; }
        ULONG STDMETHODCALLTYPE Release() override { return 1; }
        HRESULT GetPixelFormat(DXGI_FORMAT *pFormat) override
        {
            *pFormat = DXGI_FORMAT_B8G8R8A8_UNORM;
            return S_OK;
        }
        BOOL HasPremultipliedAlpha() override { return TRUE; }
        ColorSpace GetColorSpace() override { return ColorSpace_sRGB; }
        void GetBounds(MilRectF *prc) override { *prc = { 0.0f, 0.0f, (float)m_uWidth, (float)m_uHeight }; }
        HRESULT ReadTexture() override { return S_OK; }
        bool IsValid() const override { return true; }
        using CHwSurfaceRenderTarget::GetBlurPieces;
        using CHwSurfaceRenderTarget::GetHwDestinationTexture;
        using CHwSurfaceRenderTarget::HwShaderFillPath;
        using CHwSurfaceRenderTarget::Init;
    };

    // The CContextState fields the glyph painter reads (by offset): the world transform at +0x168 and the display
    // settings at +0x1B0.
    struct FakeContextState
    {
        alignas(16) BYTE state[0x400];
        alignas(16) BYTE renderOptions[0x100];
        DisplaySettings settings;

        FakeContextState(float dx, float dy)
        {
            memset(state, 0, sizeof(state));
            memset(renderOptions, 0, sizeof(renderOptions));
            memset(&settings, 0, sizeof(settings));
            *reinterpret_cast<BYTE **>(state + 0x160) = renderOptions;
            float *m = reinterpret_cast<float *>(state + 0x168);
            m[0] = m[5] = m[10] = m[15] = 1.0f;
            m[12] = dx;
            m[13] = dy;
            *reinterpret_cast<DisplaySettings **>(state + 0x1B0) = &settings;
            settings.PixelStructure = 1;
            settings.GammaLevel = 1900;
            settings.ClearTypeLevel = 100;
            settings.TextContrastLevel = 1;
            settings.fClearTypeOn = TRUE;
            settings.gammaExponent = 100.0f / 300.0f;
        }
        CContextState *Get() { return reinterpret_cast<CContextState *>(state); }
    };

    // A realizer that hands out one solid brush.
    struct SolidRealizer : CBrushRealizer
    {
        CMILBrush *pBrush = nullptr;
        HRESULT EnsureRealization(UINT, DisplayId, BrushContext *, const CContextState *, DXGI_FORMAT, bool, ColorSpace,
                                  IRenderTargetCreator *) override
        {
            return S_OK;
        }
        void RestoreMetaIntermediates() override {}
        void FreeRealizationResources() override {}
        CMILBrush *GetRealizedBrushNoRef(bool) override { return pBrush; }
        CMILBrush *GetRealizedBrushNoRef() override { return pBrush; }
        HRESULT GetRealizedEffectsNoRef(IMILEffectList **ppEffects) override
        {
            *ppEffects = nullptr;
            return S_OK;
        }
    };

    // A rectangle as one parallelogram.
    struct RectGenerator : IGeometryGenerator
    {
        MilPoint2F rgPoints[4];
        RectGenerator(float left, float top, float right, float bottom)
        {
            rgPoints[0] = { left, top };
            rgPoints[1] = { right, top };
            rgPoints[2] = { right, bottom };
            rgPoints[3] = { left, bottom };
        }
        void GetPerVertexDataType(ULONG &vertexType) const override { vertexType = MILVFAttrXY; }
        HRESULT SendGeometry(IGeometrySink *pSink) override { return pSink->AddParallelogram(rgPoints); }
        HRESULT SendGeometryModifiers(CHwPipelineBuilder *) override { return S_OK; }
    };

    // A WARP device with a cleared c_size x c_size BGRA8 target set.
    template <UINT c_size>
    struct TargetOf
    {
        WarpTestDevice warp;
        CD3DDeviceLevel1 *pDevice = nullptr;
        CD3DSurface *pSurface = nullptr;
        TestRenderTarget *pRenderTarget = nullptr;
        DWORD rgPixels[c_size * c_size];

        bool Create()
        {
            if (!warp.Create())
                return false;
            pDevice = warp.pDevice;
            D3D10_TEXTURE2D_DESC desc = {};
            desc.Width = c_size;
            desc.Height = c_size;
            desc.MipLevels = 1;
            desc.ArraySize = 1;
            desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
            desc.SampleDesc.Count = 1;
            desc.Usage = D3D10_USAGE_DEFAULT;
            desc.BindFlags = D3D10_BIND_RENDER_TARGET | D3D10_BIND_SHADER_RESOURCE;
            CHECK_EQ(CD3DSurface::Create(pDevice->GetResourceManager(), desc, nullptr, &pSurface), S_OK);
            if (!pSurface)
                return false;
            pRenderTarget = new TestRenderTarget(pDevice, pSurface, c_size, c_size);
            // As every product target: the constructor leaves m_rOpacityCutoff unset, and BeginLayer drops the layer when
            // what it holds is above the layer's opacity.
            CHECK_EQ(pRenderTarget->Init(), S_OK);
            pDevice->Enter();
            Reset();
            return true;
        }

        void Reset()
        {
            pDevice->SetRenderTarget(pSurface);
            CMILSurfaceRect rcClip(0, 0, c_size, c_size);
            pDevice->SetClipRect(&rcClip);
        }

        void Clear(float r, float g, float b, float a)
        {
            D3DCOLORVALUE color = { r, g, b, a };
            pDevice->Clear(&color);
        }

        bool Read()
        {
            IMILBitmap *pBitmap = nullptr;
            HRESULT hr = MILHrCreateBitmapFromMemory(c_size, c_size, DXGI_FORMAT_B8G8R8A8_UNORM, true,
                                                     ColorSpace_sRGB, 4 * c_size, sizeof(rgPixels), (BYTE *)rgPixels,
                                                     &pBitmap);
            CHECK_EQ(hr, S_OK);
            if (FAILED(hr))
                return false;
            CMilRectU rc;
            rc.left = 0;
            rc.top = 0;
            rc.right = c_size;
            rc.bottom = c_size;
            hr = pSurface->CopyPixelsToBitmap(rc, 0, nullptr, pBitmap, 0, 0);
            CHECK_EQ(hr, S_OK);
            pBitmap->Release();
            return SUCCEEDED(hr);
        }

        DWORD Pixel(UINT x, UINT y) const { return rgPixels[y * c_size + x]; }

        ~TargetOf()
        {
            if (pDevice)
            {
                pDevice->SetRenderTarget(nullptr);
                pDevice->Leave();
            }
            delete pRenderTarget;
            if (pSurface)
                pSurface->Release();
        }
    };

    typedef TargetOf<c_size> Target;

    int Channel(DWORD pixel, int shift) { return (int)((pixel >> shift) & 0xFF); }

    UINT CountDifferences(const Target &a, const Target &b)
    {
        UINT c = 0;
        for (UINT i = 0; i < c_size * c_size; i++)
            if (a.rgPixels[i] != b.rgPixels[i])
                c++;
        return c;
    }

    // A glyph cache (handle 1) with face 0's glyph 7, a box of width x height pixels standing on the baseline, and a
    // run (handle 2) of that glyph with one realization (scale 1).
    HRESULT MakeGlyphRun(Server &server, UINT widthPixels, UINT height)
    {
        Batch batch;
        batch.Create(1, TYPE_GLYPHCACHE);
        MILCMD_GLYPHCACHE_BITMAPS add = { MilCmdGlyphCacheAddBitmaps, 1, 0, 1 };
        UINT width = 6 * widthPixels;
        UINT stride = ((width + 31) / 32) * 4;
        static BYTE record[0x28 + 64 * 64 + 4];
        memset(record, 0, sizeof(record));
        UINT originY = height;
        memcpy(record + 0x0C, &originY, 4);
        memcpy(record + 0x1C, &width, 4);
        memcpy(record + 0x20, &height, 4);
        memcpy(record + 0x24, &stride, 4);
        for (UINT y = 0; y < height; y++)
            for (UINT x = 0; x < width; x++)
                record[0x28 + y * stride + x / 8] |= (BYTE)(1 << (x % 8));
        UINT cbRecord = 0x28 + stride * height;
        WORD index[2] = { 7, 0 };
        memcpy(record + cbRecord, index, sizeof(index));
        batch.AddWithData(&add, sizeof(add), record, cbRecord + sizeof(index));

        MILCMD_GLYPHRUN_CREATE create = { MilCmdGlyphRunCreate, 2, 1, 1, 0 };
        WORD glyphData[2] = { 7, 0 };
        batch.AddWithData(&create, sizeof(create), glyphData, sizeof(glyphData));
        MILCMD_GLYPHRUN_ADDREALIZATION addRealization = { MilCmdGlyphRunAddRealization, 2, 0, 0 };
        batch.Add(&addRealization, sizeof(addRealization));
        return batch.Submit(server);
    }

    typedef void (*PFN_PAINTERCTOR)(void *);
    typedef HRESULT (*PFN_PAINT)(void *, DrawGlyphsParameters &, bool, CD3DDeviceLevel1 *, DXGI_FORMAT, bool,
                                 ColorSpace, int);
}

TEST(Glyph_Run)
{
    auto pfnCtor = Orig<PFN_PAINTERCTOR>(0x7FF4E0D5340);
    auto pfnPaint = Orig<PFN_PAINT>(0x7FF4E0D5A70);

    Server server;
    if (!server.fReady)
        return;
    CHECK_EQ(MakeGlyphRun(server, 10, 12), S_OK);
    CGlyphRunResource *pRun = static_cast<CGlyphRunResource *>(server.Table()->GetResource(2, TYPE_GLYPHRUN));
    CHECK(pRun != nullptr);
    if (!pRun)
        return;

    // The realization's bounds: the 10 x 12 box above the baseline, widened by the coverage filter.
    CGlyphRunRealization *pRealization = pRun->m_realizations[0];
    const MilRectF &rcBounds = pRealization->m_rcBounds;
    // (the alpha box of 6x-subsampled coverage: one subpixel more on the left, four on the right)
    CHECK(fabsf(rcBounds.left + 1.0f / 3.0f) < 1e-5f);
    CHECK(fabsf(rcBounds.right - 34.0f / 3.0f) < 1e-5f);
    CHECK_EQ(rcBounds.top, -12.0f);
    CHECK_EQ(rcBounds.bottom, 0.0f);
    typedef void (*PFN_REALIZATIONCTOR)(void *, float, float, UINT);
    typedef HRESULT (*PFN_BOUNDS)(void *, CGlyphRunResource *);
    typedef void (*PFN_REALIZATIONDTOR)(void *);
    auto pfnRealizationCtor = Orig<PFN_REALIZATIONCTOR>(0x7FF4E0F3594);
    auto pfnBounds = Orig<PFN_BOUNDS>(0x7FF4E0F3D50);
    auto pfnRealizationDtor = Orig<PFN_REALIZATIONDTOR>(0x7FF4E0F1BCC);
    if (pfnRealizationCtor)
    {
        alignas(16) BYTE origRealization[sizeof(CGlyphRunRealization)];
        pfnRealizationCtor(origRealization, 1.0f, 1.0f, 0);
        CHECK_EQ(pfnBounds(origRealization, pRun), S_OK);
        CHECK_SAME(reinterpret_cast<CGlyphRunRealization *>(origRealization)->m_rcBounds, rcBounds);
        pfnRealizationDtor(origRealization);
    }

    CMILBrushSolid brush(nullptr);
    D3DCOLORVALUE color = { 1.0f, 0.0f, 0.0f, 1.0f };
    static_cast<IMILBrushSolid &>(brush).SetColor(&color);
    SolidRealizer realizer;
    realizer.pBrush = &brush;

    for (int iClearType = 0; iClearType < 2; iClearType++)
    {
        bool fClearType = iClearType != 0;
        FakeContextState context(8.0f, 30.0f);
        DrawGlyphsParameters parameters = {};
        parameters.pContextState = context.Get();
        parameters.pGlyphRun = pRun;
        parameters.pBrushRealizer = &realizer;
        parameters.rcBounds = { rcBounds.left + 8.0f, rcBounds.top + 30.0f, rcBounds.right + 8.0f,
                                rcBounds.bottom + 30.0f };

        Target ours;
        if (!ours.Create())
            return;
        ours.Clear(0.0f, 0.0f, 0.0f, 0.0f);
        // Twice: the second paint finds the device's glyph run (persistent, kept in the tanks).
        for (int iPass = 0; iPass < 2; iPass++)
        {
            CD3DGlyphRunPainter painter;
            CHECK_EQ(painter.Paint(parameters, fClearType, ours.pDevice, DXGI_FORMAT_B8G8R8A8_UNORM, true,
                                   ColorSpace_sRGB, DisplayId::None),
                     S_OK);
            ours.Reset();
        }
        CHECK(ours.Read());

        // Opaque red inside the box (left 8..18, rows 18..30), nothing well outside it.
        DWORD dwRed = Convert_MilColorF_scRGB_To_Premultiplied_MilColorB_sRGB(&color);
        UINT cInside = 0, cOutside = 0;
        for (UINT y = 0; y < c_size; y++)
        {
            for (UINT x = 0; x < c_size; x++)
            {
                DWORD p = ours.Pixel(x, y);
                bool fInside = x >= 9 && x < 17 && y >= 19 && y < 29;
                bool fOutside = x < 6 || x >= 21 || y < 16 || y >= 32;
                if (fInside && p == dwRed)
                    cInside++;
                if (fOutside && p == 0)
                    cOutside++;
            }
        }
        CHECK_EQ(cInside, 8u * 10u);
        CHECK_EQ(cOutside, c_size * c_size - 15u * 16u);

        if (pfnCtor)
        {
            Target orig;
            if (!orig.Create())
                return;
            orig.Clear(0.0f, 0.0f, 0.0f, 0.0f);
            for (int iPass = 0; iPass < 2; iPass++)
            {
                alignas(16) BYTE painter[sizeof(CD3DGlyphRunPainter)];
                pfnCtor(painter);
                CHECK_EQ(pfnPaint(painter, parameters, fClearType, orig.pDevice, DXGI_FORMAT_B8G8R8A8_UNORM, true,
                                  ColorSpace_sRGB, -1),
                         S_OK);
                orig.Reset();
            }
            CHECK(orig.Read());
            CHECK_EQ(CountDifferences(ours, orig), 0u);
        }
    }
}

TEST(Blur_Gaussian)
{
    typedef HRESULT (*PFN_CREATE)(CD3DDeviceLevel1 *, void **);
    typedef HRESULT (*PFN_FIRSTSTAGE)(void *, DXGI_FORMAT, ColorSpace, const CMILSurfaceRect *,
                                      const CCapturedGlassColorizationParameters *, const BlurParameters &,
                                      CHwSurfaceRenderTarget *);
    typedef HRESULT (*PFN_DRAW)(void *, CD3DDeviceLevel1 *, CHwSurfaceRenderTarget *, IGeometryGenerator *,
                                CBufferDispenser *, const CMilRectL &, int, bool);
    auto pfnCreate = Orig<PFN_CREATE>(0x7FF4E1056B0);
    auto pfnFirstStage = Orig<PFN_FIRSTSTAGE>(0x7FF4E0CAD00);
    auto pfnDraw = Orig<PFN_DRAW>(0x7FF4E0CB8AC);

    CCapturedGlassColorizationParameters colorization = {};
    for (int i = 0; i < 4; i++)
    {
        colorization.m_glassSRGB[i] = i == 3 ? 1.0f : 0.1f * (i + 1);
        colorization.m_glassScRGB[i] = i == 3 ? 1.0f : 0.05f * (i + 1);
        colorization.m_afterglowSRGB[i] = i == 3 ? 1.0f : 0.2f;
        colorization.m_afterglowScRGB[i] = i == 3 ? 1.0f : 0.1f;
    }
    colorization.m_glassWeight = 1.0f;
    colorization.m_afterglowWeight = 0.5f;
    colorization.m_opacityTerm = 0.4f;

    // Draws a white square on opaque black, then blurs the area (16..48)^2 over it, with our code or the original's.
    auto run = [&](Target &t, bool fOriginal) -> bool {
        if (!t.Create())
            return false;
        t.Clear(0.0f, 0.0f, 0.0f, 1.0f);
        static DWORD rgWhite[16 * 16];
        for (DWORD &dw : rgWhite)
            dw = 0xFFFFFFFF;
        RECT rcSquare = { 24, 24, 40, 40 };
        t.pDevice->UpdateSubresource(t.pSurface->m_pTexture, &rcSquare, rgWhite, 16 * 4, 1);

        CHwDestinationTexture *pTexture = nullptr;
        CMILSurfaceRect rcAll(0, 0, c_size, c_size);
        CHECK_EQ(t.pDevice->GetHwDestinationTexture(t.pRenderTarget, rcAll, nullptr, 0, 1, 1, 0, &pTexture), S_OK);
        if (!pTexture)
            return false;
        CD3DSurface *pSource = nullptr;
        CHECK_EQ(pTexture->GetTextureNoRef()->GetD3DSurfaceLevel(0, &pSource), S_OK);

        BlurParameters parameters = {};
        parameters.pSource = pSource;
        parameters.vecOrigin = pTexture->GetOrigin();
        parameters.vecTexelSize = pTexture->GetTexelSize();
        parameters.matDeviceToBuffer = { parameters.vecTexelSize.x, 0.0f, 0.0f, parameters.vecTexelSize.y,
                                         -parameters.vecOrigin.x * parameters.vecTexelSize.x,
                                         -parameters.vecOrigin.y * parameters.vecTexelSize.y };
        CMILSurfaceRect rgRects[4] = { CMILSurfaceRect(16, 16, 48, 48), CMILSurfaceRect(0, 0, 0, 0),
                                       CMILSurfaceRect(0, 0, 0, 0), CMILSurfaceRect(0, 0, 0, 0) };
        RectGenerator rect(16.0f, 16.0f, 48.0f, 48.0f);
        CMilRectL rcRender(0, 0, c_size, c_size);

        if (!fOriginal)
        {
            CHwBlurShader *pShader = nullptr;
            CHECK_EQ(t.pDevice->GetHwGaussianBlurShader(&pShader), S_OK);
            if (pShader)
            {
                CHECK_EQ(pShader->BlurFirstStageIntoIntermediate(DXGI_FORMAT_B8G8R8A8_UNORM, ColorSpace_sRGB, rgRects,
                                                                 &colorization, parameters, t.pRenderTarget, nullptr,
                                                                 0),
                         S_OK);
                t.Reset();
                CHECK_EQ(static_cast<CHwShader *>(pShader)->DrawHwVertexBuffer(t.pDevice, t.pRenderTarget, &rect,
                                                                               nullptr, rcRender, 0, false),
                         S_OK);
                pShader->Release();
            }
        }
        else
        {
            BYTE *pShader = nullptr;
            CHECK_EQ(pfnCreate(t.pDevice, reinterpret_cast<void **>(&pShader)), S_OK);
            if (pShader)
            {
                CHECK_EQ(pfnFirstStage(pShader, DXGI_FORMAT_B8G8R8A8_UNORM, ColorSpace_sRGB, rgRects, &colorization,
                                       parameters, t.pRenderTarget),
                         S_OK);
                t.Reset();
                CHECK_EQ(pfnDraw(pShader + 0x10, t.pDevice, t.pRenderTarget, &rect, nullptr, rcRender, 0, false),
                         S_OK);
                reinterpret_cast<CMILRefCountBase *>(pShader)->Release();
            }
        }
        t.Reset();
        if (pSource)
            pSource->Release();
        pTexture->Release();
        return t.Read();
    };

    Target ours;
    if (!run(ours, false))
        return;

    // Outside the blurred area the target is untouched; inside, the square's edge is spread over several pixels.
    CHECK_EQ(ours.Pixel(4, 4), 0xFF000000u);
    CHECK_EQ(ours.Pixel(60, 32), 0xFF000000u);
    int center = Channel(ours.Pixel(32, 32), 8);
    int edgeInside = Channel(ours.Pixel(25, 32), 8);
    int edgeOutside = Channel(ours.Pixel(22, 32), 8);
    int corner = Channel(ours.Pixel(17, 17), 8);
    CHECK(center > edgeInside);
    CHECK(edgeInside > edgeOutside);
    CHECK(edgeOutside > corner);
    printf("    blur: center %d, edge inside %d, edge outside %d, corner %d\n", center, edgeInside, edgeOutside, corner);

    if (pfnCreate)
    {
        Target orig;
        if (!run(orig, true))
            return;
        CHECK_EQ(CountDifferences(ours, orig), 0u);
    }
}

// OpenDWM: the textures kept for the next layer and the next blur go when nobody used them for a while, and drawing makes
// new ones (CD3DDeviceLevel1::TrimMemory, AdvanceFrame).
TEST(Blur_UnusedTexturesAreFreed)
{
    Target t;
    if (!t.Create())
        return;
    CD3DResourceManager *pManager = t.pDevice->GetResourceManager();
    const UINT cbBase = pManager->GetVideoMemoryUsage();
    CMILSurfaceRect rcAll(0, 0, c_size, c_size);
    CHwBlurShader *pShader = nullptr;
    CHECK_EQ(t.pDevice->GetHwGaussianBlurShader(&pShader), S_OK);
    if (!pShader)
        return;
    CBlurEffect *pBlur = pShader->GetBlurEffect();
    for (UINT i = 0; i < 2; i++)
    {
        CHwDestinationTexture *pTexture = nullptr;
        CHECK_EQ(t.pDevice->GetHwDestinationTexture(t.pRenderTarget, rcAll, nullptr, 0, 1, 1, 0, &pTexture), S_OK);
        CHECK_EQ(pBlur->SetupBlurBuffer(DXGI_FORMAT_B8G8R8A8_UNORM, ColorSpace_sRGB, c_size, c_size), S_OK);
        CHECK_EQ(pBlur->SetupBlurBuffer(DXGI_FORMAT_B8G8R8A8_UNORM, ColorSpace_sRGB, c_size, c_size / 2), S_OK);
        CHECK(!t.pDevice->m_pDestinationTexturePool->ReleaseUnused(0));     // in use: not the pool's to free
        CHECK(pTexture->GetTextureNoRef()->IsValid());
        pTexture->Release();

        CHECK(t.pDevice->TrimMemory());                                     // used just now
        CHECK(pManager->GetVideoMemoryUsage() > cbBase);
        CHECK(!t.pDevice->m_pDestinationTexturePool->ReleaseUnused(0));
        CHECK(!pBlur->ReleaseUnused(0));
        CHECK(!t.pDevice->TrimMemory());
        CHECK_EQ(pManager->GetVideoMemoryUsage(), cbBase);
    }
    pShader->Release();
}

// OpenDWM (docs/accent-plan.md §10): a window backdrop's blur (19041's host backdrop brush) samples what lay under the
// window's capture layer, not what the window drew since; any other blur samples the target.
TEST(Blur_WindowBackdrop)
{
    Target t;
    if (!t.Create())
        return;
    t.Clear(1.0f, 1.0f, 1.0f, 1.0f);                // what lies behind the window: white

    MilRectF rcWindow = { 8.0f, 8.0f, 56.0f, 56.0f };
    CHECK_EQ(t.pRenderTarget->BeginLayer(rcWindow, nullptr, nullptr, 1.0f, nullptr, c_uWindowBackdropLayer), S_OK);

    static DWORD rgBlack[48 * 48];                  // the window's own opaque background: black
    for (DWORD &dw : rgBlack)
        dw = 0xFF000000;
    RECT rcPage = { 8, 8, 56, 56 };
    t.pDevice->UpdateSubresource(t.pSurface->m_pTexture, &rcPage, rgBlack, 48 * 4, 1);

    CCapturedGlassColorizationParameters colorization = {};
    colorization.m_opacityTerm = 1.0f;              // the blur alone
    CContextState state(0);
    CRectangle pane;
    MilRectF rcPane = { 16.0f, 16.0f, 32.0f, 48.0f };
    CHECK_EQ(pane.m_figure.Set(rcPane, 0.0f), S_OK);
    CRectangle backdrop;
    MilRectF rcBackdrop = { 32.0f, 16.0f, 48.0f, 48.0f };
    CHECK_EQ(backdrop.m_figure.Set(rcBackdrop, 0.0f), S_OK);

    // A layer above the capture (opaque, no clip: a rectangle only) does not hide it.
    CHECK_EQ(t.pRenderTarget->BeginLayer(rcWindow, nullptr, nullptr, 1.0f, nullptr, 0), S_OK);
    state.m_fWindowBackdrop = true;
    CHECK_EQ(t.pRenderTarget->BlurShapes(&state, &pane, nullptr, nullptr, nullptr, &colorization), S_OK);
    state.m_fWindowBackdrop = false;
    CHECK_EQ(t.pRenderTarget->BlurShapes(&state, &backdrop, nullptr, nullptr, nullptr, &colorization), S_OK);
    CHECK_EQ(t.pRenderTarget->EndLayer(), S_OK);
    CHECK_EQ(t.pRenderTarget->EndLayer(), S_OK);   // the capture is not put back: the page stays black
    t.Reset();
    if (!t.Read())
        return;

    int window = Channel(t.Pixel(24, 32), 8);
    int other = Channel(t.Pixel(40, 32), 8);
    int page = Channel(t.Pixel(52, 32), 8);
    printf("    window backdrop %d, backdrop %d, page %d\n", window, other, page);
    CHECK(window > 240);
    CHECK(other < 16);
    CHECK_EQ(t.Pixel(52, 32), 0xFF000000u);
    CHECK_EQ(t.Pixel(4, 4), 0xFFFFFFFFu);

    // With no capture layer a window backdrop's blur samples the target, as any other.
    t.Clear(1.0f, 1.0f, 1.0f, 1.0f);
    t.pDevice->UpdateSubresource(t.pSurface->m_pTexture, &rcPage, rgBlack, 48 * 4, 1);
    state.m_fWindowBackdrop = true;
    CHECK_EQ(t.pRenderTarget->BlurShapes(&state, &pane, nullptr, nullptr, nullptr, &colorization), S_OK);
    t.Reset();
    if (!t.Read())
        return;
    CHECK(Channel(t.Pixel(24, 32), 8) < 16);
}

// OpenDWM (docs/CHwBlurShader.md): a blurred shape of parts far from each other has its first pass drawn around the parts
// only. What is drawn is, to the bit, the blur of the whole of its bounds.
namespace
{
    const UINT c_bigSize = 640;
    typedef TargetOf<c_bigSize> BigTarget;
    const UINT c_rgDivisors[] = {4, 1};     // CBlurEffect::m_uWidthDivisor: Windows 7's look, and full width

    // Noise: no two neighbouring samples are the same, so a missing or misplaced one shows.
    void DrawNoise(BigTarget &t)
    {
        static DWORD rgNoise[c_bigSize * c_bigSize];
        DWORD seed = 12345;
        for (DWORD &dw : rgNoise)
        {
            seed = seed * 1664525 + 1013904223;
            dw = 0xFF000000 | (seed >> 8);
        }
        t.Reset();
        RECT rcAll = {0, 0, c_bigSize, c_bigSize};
        t.pDevice->UpdateSubresource(t.pSurface->m_pTexture, &rcAll, rgNoise, c_bigSize * 4, 1);
    }

    // Leaves garbage in the accumulation texture: the blur of the whole target after an opaque fill.
    void SpoilBuffer(BigTarget &t, CContextState &state, const CCapturedGlassColorizationParameters &colorization)
    {
        t.Clear(1.0f, 0.0f, 1.0f, 1.0f);
        CShape all;
        CHECK_EQ(all.AddRectangle(0, 0, (float)c_bigSize, (float)c_bigSize), S_OK);
        CHECK_EQ(t.pRenderTarget->BlurShapes(&state, &all, nullptr, nullptr, nullptr, &colorization), S_OK);
    }

    // The rectangles as udwm sends a window frame's glass: a path geometry of rectangle figures.
    struct RectanglePath
    {
        struct Figure
        {
            MilPathFigure figure;
            MilSegment segment;
            MilPoint2D rgPoints[3];
        };
        struct
        {
            MilPathGeometry geometry;
            Figure rgFigures[10];
        } data;
        PathGeometryData shape;

        RectanglePath(const MilRectF *prgRects, UINT cRects, const CMilRectF &rcBounds)
        {
            memset(&data, 0, sizeof(data));
            data.geometry.Size = sizeof(MilPathGeometry) + cRects * sizeof(Figure);
            data.geometry.Flags = MilPathGeometryFlags::BoundsValid | MilPathGeometryFlags::IsRegionData;
            data.geometry.Bounds[0] = rcBounds.left;
            data.geometry.Bounds[1] = rcBounds.top;
            data.geometry.Bounds[2] = rcBounds.right;
            data.geometry.Bounds[3] = rcBounds.bottom;
            data.geometry.FigureCount = cRects;
            for (UINT i = 0; i < cRects; i++)
            {
                const MilRectF &rc = prgRects[i];
                Figure &f = data.rgFigures[i];
                f.figure.BackSize = i ? sizeof(Figure) : 0;
                f.figure.Flags = MilPathFigureFlags::IsClosed | MilPathFigureFlags::IsFillable |
                                 MilPathFigureFlags::IsRectangleData;
                f.figure.Count = 1;
                f.figure.Size = sizeof(Figure);
                f.figure.StartPoint = {rc.left, rc.top};
                f.figure.OffsetToLastSegment = sizeof(MilPathFigure);
                f.segment.Type = MilSegmentType::PolyLine;
                f.segment.Count = 3;
                f.rgPoints[0] = {rc.right, rc.top};
                f.rgPoints[1] = {rc.right, rc.bottom};
                f.rgPoints[2] = {rc.left, rc.bottom};
            }
            shape.SetPathData(&data.geometry, data.geometry.Size, MilFillMode::Winding, nullptr, nullptr);
        }
    };

    // BlurShapes of one shape as it is without the pieces: the first pass covers all of rcBounds.
    void BlurWhole(BigTarget &t, const CContextState &state, const CShapeBase &shape, const CMILSurfaceRect &rcBounds,
                   const CMILSurfaceRect &rcClip, const CCapturedGlassColorizationParameters &colorization)
    {
        CMILSurfaceRect rgRects[4] = {rcBounds, {0, 0, 0, 0}, {0, 0, 0, 0}, {0, 0, 0, 0}};
        BlurParameters parameters = {};
        CHwDestinationTexture *pTexture = nullptr;
        CD3DSurface *pSource = nullptr;
        if (state.m_fWindowBackdrop)
        {
            CHECK_EQ(t.pRenderTarget->GetHwDestinationTexture(rcBounds, rgRects, 4, 4, 1, 7, true, &pTexture), S_OK);
            CHECK_EQ(pTexture->GetTextureNoRef()->GetD3DSurfaceLevel(0, &pSource), S_OK);
            parameters.pSource = pSource;
            parameters.vecOrigin = pTexture->GetOrigin();
            parameters.vecTexelSize = pTexture->GetTexelSize();
            parameters.matDeviceToBuffer = pTexture->GetXSpaceToTextureUV();
        }
        else
        {
            parameters.pSource = t.pSurface;
            parameters.vecTexelSize.x = parameters.vecTexelSize.y = 1.0f / (float)c_bigSize;
            parameters.matDeviceToBuffer.m_11 = parameters.matDeviceToBuffer.m_22 = 1.0f / (float)c_bigSize;
        }
        CHwBlurShader *pShader = nullptr;
        CHECK_EQ(t.pDevice->GetHwGaussianBlurShader(&pShader), S_OK);
        CHECK_EQ(pShader->BlurFirstStageIntoIntermediate(DXGI_FORMAT_B8G8R8A8_UNORM, ColorSpace_sRGB, rgRects,
                                                         &colorization, parameters, t.pRenderTarget, nullptr, 0), S_OK);
        t.Reset();
        CHECK_EQ(t.pDevice->SetClipRect(&rcClip), S_OK);
        CMilRectL rcRender(rcBounds.left, rcBounds.top, rcBounds.right, rcBounds.bottom);
        CHECK_EQ(t.pRenderTarget->HwShaderFillPath(&state, pShader, &shape, &state.m_worldToDevice, rcRender), S_OK);
        pShader->Release();
        if (pSource)
            pSource->Release();
        if (pTexture)
            pTexture->Release();
    }
}

TEST(Blur_Pieces)
{
    static const struct
    {
        const char *pszName;
        UINT cParts;
        MilRectF rgParts[10];
        UINT cPieces;           // how many draws the first pass takes (0: one of all the bounds)
        bool fClip;             // the clip cuts through the parts
    } c_rgCases[] = {
        {"top and bottom", 2, {{20, 30, 620, 60}, {20, 580, 620, 610}}, 2, false},
        {"at the target's edges", 2, {{0, 0, 640, 20}, {0, 620, 640, 640}}, 2, false},
        {"odd columns", 2, {{13, 21, 47, 601}, {587, 21, 622, 601}}, 2, false},
        {"fractions", 2, {{13.3f, 21.6f, 47.5f, 601.2f}, {587.7f, 21.1f, 621.4f, 601.9f}}, 2, false},
        {"corners", 4, {{5, 7, 35, 38}, {603, 7, 634, 38}, {5, 599, 35, 631}, {603, 599, 634, 631}}, 2, false},
        {"near each other", 3, {{20, 30, 620, 50}, {20, 56, 620, 70}, {20, 580, 620, 610}}, 2, false},
        {"clipped", 2, {{20, 30, 620, 60}, {20, 580, 620, 610}}, 2, true},
        {"close together", 2, {{20, 30, 620, 60}, {20, 80, 620, 110}}, 0, false},
        {"one", 1, {{20, 30, 620, 610}}, 0, false},
    };

    CCapturedGlassColorizationParameters colorization = {};
    colorization.m_opacityTerm = 1.0f;
    struct Targets
    {
        BigTarget parts, whole, untouched;
    };
    struct Holder       // too big for the stack
    {
        Targets *p = new Targets;
        ~Holder() { delete p; }
    } targets;
    BigTarget &parts = targets.p->parts, &whole = targets.p->whole, &untouched = targets.p->untouched;
    if (!parts.Create() || !whole.Create() || !untouched.Create())
        return;
    DrawNoise(untouched);
    if (!untouched.Read())
        return;
    BigTarget *const rgpTargets[] = {&parts, &whole};

    // At a quarter of the width (Windows 7's look), and at full width, which the pieces must not stand in the way of.
    for (UINT uDivisor : c_rgDivisors)
    {
        for (BigTarget *pTarget : rgpTargets)
        {
            CHwBlurShader *pShader = nullptr;
            CHECK_EQ(pTarget->pDevice->GetHwGaussianBlurShader(&pShader), S_OK);
            if (!pShader)
                return;
            pShader->GetBlurEffect()->m_uWidthDivisor = uDivisor;
            pShader->Release();
        }
        for (const auto &c : c_rgCases)
        {
            // The target itself as the source, and a copy of the rectangles; a shape, and a window frame's path geometry.
            for (int iVariant = 0; iVariant < 4; iVariant++)
            {
                const int iCopy = iVariant & 1, iPath = iVariant >> 1;
                CContextState state(0);
                CMILSurfaceRect rcClip(0, 0, c_bigSize, c_bigSize);
                if (c.fClip)
                    rcClip = CMILSurfaceRect(101, 41, 433, 593);
                CShape rectangles;
                CMilRectF rcShape;
                CMILSurfaceRect rcBounds;
                for (UINT i = 0; i < c.cParts; i++)
                {
                    const MilRectF &rc = c.rgParts[i];
                    CHECK_EQ(rectangles.AddRectangle(rc.left, rc.top, rc.right - rc.left, rc.bottom - rc.top), S_OK);
                }
                CHECK_EQ(rectangles.GetTightBounds(rcShape), S_OK);
                RectanglePath path(c.rgParts, c.cParts, rcShape);
                CShapeBase &shape = iPath ? static_cast<CShapeBase &>(path.shape) : rectangles;
                CHECK(IntersectBoundsRectFWithSurfaceRect(
                    *reinterpret_cast<const CRectF<CoordinateSpace::DeviceHPC> *>(&rcShape), rcClip, &rcBounds));

                for (BigTarget *pTarget : rgpTargets)
                {
                    BigTarget &t = *pTarget;
                    state.m_fWindowBackdrop = iCopy != 0;
                    state.m_aliasedClip.m_fUnclipped = TRUE;
                    SpoilBuffer(t, state, colorization);
                    DrawNoise(t);
                    state.m_aliasedClip.m_fUnclipped = FALSE;
                    state.m_aliasedClip.m_rc = {(float)rcClip.left, (float)rcClip.top, (float)rcClip.right,
                                                (float)rcClip.bottom};
                    if (pTarget == &whole)
                    {
                        BlurWhole(t, state, shape, rcBounds, rcClip, colorization);
                    }
                    else
                    {
                        CHECK_EQ(t.pRenderTarget->BlurShapes(&state, &shape, nullptr, nullptr, nullptr, &colorization),
                                 S_OK);
                        CMILSurfaceRect rgRects[4] = {rcBounds, {0, 0, 0, 0}, {0, 0, 0, 0}, {0, 0, 0, 0}};
                        CMILSurfaceRect rgPieces[CHwBlurShader::c_cMaxPieces];
                        CHECK_EQ(t.pRenderTarget->GetBlurPieces(shape, rgRects, state.m_worldToDevice, rgPieces),
                                 c.cPieces);
                    }
                    t.Reset();
                    if (!t.Read())
                        return;
                }

                // Every pixel is the same, in the parts, at their edges and outside.
                UINT cDrawn = 0, cDifferent = 0;
                for (UINT i = 0; i < c_bigSize * c_bigSize; i++)
                {
                    cDrawn += parts.rgPixels[i] != untouched.rgPixels[i];
                    cDifferent += parts.rgPixels[i] != whole.rgPixels[i];
                }
                printf("    1/%u %s%s%s: %u drawn, %u different\n", uDivisor, c.pszName, iPath ? ", path" : "",
                       iCopy ? " (copy)" : "", cDrawn, cDifferent);
                CHECK(cDrawn > 0);
                CHECK_EQ(cDifferent, 0u);
            }
        }
    }
}

// OpenDWM (docs/CBlurEffect.md, a blur's source of any width): the blur of an area is the same whatever size its pooled
// source texture has, on a target whose width is no multiple of 4 (1366, 1718).
TEST(Blur_OfAnyTextureWidth)
{
    const int c_target = 630;
    typedef TargetOf<c_target> OddTarget;
    struct Holder       // too big for the stack
    {
        OddTarget *p = new OddTarget;
        DWORD *prgFirst = new DWORD[c_target * c_target];
        ~Holder() { delete p; delete[] prgFirst; }
    } holder;
    OddTarget &t = *holder.p;
    if (!t.Create())
        return;
    CCapturedGlassColorizationParameters colorization = {};
    colorization.m_opacityTerm = 1.0f;
    CContextState state(0);
    state.m_fWindowBackdrop = true;     // from a copy, as every blur below feature level 10

    auto blur = [&](int left, int right)
    {
        static DWORD rgStripes[c_target * c_target];
        for (int i = 0; i < c_target * c_target; i++)
            rgStripes[i] = (i % c_target / 15 + i / c_target / 15) & 1 ? 0xFFFFFFFF : 0xFF000000;
        t.Reset();
        RECT rcAll = {0, 0, c_target, c_target};
        t.pDevice->UpdateSubresource(t.pSurface->m_pTexture, &rcAll, rgStripes, c_target * 4, 1);
        CShape area;
        CHECK_EQ(area.AddRectangle((float)left, 40, (float)(right - left), 60), S_OK);
        CHECK_EQ(t.pRenderTarget->BlurShapes(&state, &area, nullptr, nullptr, nullptr, &colorization), S_OK);
        t.Reset();
        return t.Read();
    };
    static const int c_rgAreas[][2] = {{40, 400}, {41, 423}, {300, c_target}, {0, c_target}};
    for (const auto &area : c_rgAreas)
    {
        t.pDevice->m_pDestinationTexturePool->ReleaseUnused(0);
        if (!blur(area[0], area[1]))
            return;
        memcpy(holder.prgFirst, t.rgPixels, sizeof(t.rgPixels));
        static const int c_rgBefore[][2] = {{0, c_target}, {20, 603}};
        for (const auto &before : c_rgBefore)
        {
            t.pDevice->m_pDestinationTexturePool->ReleaseUnused(0);
            if (!blur(before[0], before[1]) || !blur(area[0], area[1]))
                return;
            int worst = 0;
            for (int i = 0; i < c_target * c_target; i++)
            {
                int diff = abs(Channel(t.rgPixels[i], 8) - Channel(holder.prgFirst[i], 8));
                worst = diff > worst ? diff : worst;
            }
            printf("    %d-%d after %d-%d: worst %d\n", area[0], area[1], before[0], before[1], worst);
            CHECK(worst <= 4);      // the filter's fractions of a texel
        }
    }
}

// At full width the blur of a white square is centred on it, and as fine across as down. (Windows 7's, at a quarter of
// the width, lies half a pixel to one side.)
TEST(Blur_WidthDivisor)
{
    CCapturedGlassColorizationParameters colorization = {};
    colorization.m_opacityTerm = 1.0f;
    for (UINT uDivisor : c_rgDivisors)
    {
        Target t;
        if (!t.Create())
            return;
        CHwBlurShader *pShader = nullptr;
        CHECK_EQ(t.pDevice->GetHwGaussianBlurShader(&pShader), S_OK);
        if (!pShader)
            return;
        CHECK_EQ(pShader->GetBlurEffect()->m_uWidthDivisor, 4u);
        pShader->GetBlurEffect()->m_uWidthDivisor = uDivisor;
        pShader->Release();

        t.Clear(0.0f, 0.0f, 0.0f, 1.0f);
        static DWORD rgWhite[16 * 16];
        for (DWORD &dw : rgWhite)
            dw = 0xFFFFFFFF;
        RECT rcSquare = { 24, 24, 40, 40 };
        t.pDevice->UpdateSubresource(t.pSurface->m_pTexture, &rcSquare, rgWhite, 16 * 4, 1);
        CContextState state(0);
        CShape all;
        CHECK_EQ(all.AddRectangle(0, 0, (float)c_size, (float)c_size), S_OK);
        CHECK_EQ(t.pRenderTarget->BlurShapes(&state, &all, nullptr, nullptr, nullptr, &colorization), S_OK);
        t.Reset();
        if (!t.Read())
            return;

        int worstMirror = 0, worstTranspose = 0;
        for (UINT y = 0; y < c_size; y++)
        {
            for (UINT x = 0; x < c_size; x++)
            {
                int value = Channel(t.Pixel(x, y), 8);
                int mirror = abs(value - Channel(t.Pixel(c_size - 1 - x, y), 8));
                int transpose = abs(value - Channel(t.Pixel(y, x), 8));
                worstMirror = mirror > worstMirror ? mirror : worstMirror;
                worstTranspose = transpose > worstTranspose ? transpose : worstTranspose;
            }
        }
        printf("    1/%u: left against right %d, across against down %d\n", uDivisor, worstMirror, worstTranspose);
        if (uDivisor == 1)
        {
            CHECK(worstMirror <= 1);
            CHECK(worstTranspose <= 1);
        }
    }
}
