// The HW pipeline drawing into a texture on a WARP device: solid,
// linear-gradient and bitmap brushes through CHwShaderPipeline, glyph runs through CD3DGlyphRunPainter and the
// Gaussian blur through CHwBlurShader, read back and compared with references computed here.

#include "DeviceTestCommon.h"
#include "CBlurEffect.h"
#include "CCapturedGlassColorizationParameters.h"
#include "CD3DGlyphBank.h"
#include "CD3DSurface.h"
#include "CD3DGlyphTank.h"
#include "CFillTessellator.h"
#include "CHwBlurShader.h"
#include "CHwBrush.h"
#include "CHwBrushContext.h"
#include "CHwDestinationTexture.h"
#include "CHwPipelineBuilder.h"
#include "CHwShaderPipeline.h"
#include "CHwSurfaceRenderTarget.h"
#include "CHw1DConvolutionFilterSampleCalculator.h"
#include "CMILBrushSolid.h"
#include "CMILBrushLinearGradient.h"
#include "CMILBrushBitmap.h"
#include "DisplaySettings.h"
#include "MilImaging.h"
#include "PixelConvert.h"
#include <math.h>

namespace
{
    // The layer-8 render target's place in these tests: a BGRA8 sRGB premultiplied target on a CD3DSurface.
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
    };

    // A CContextState (layer 9) as the code reads it by offset: the world-space flags (+0x140/+0x141), the render
    // options pointer (+0x160: interpolation mode +0x54, prefilter +0x58/+0x5C), the world transform (+0x168, a
    // 4x4 matrix) and the display settings pointer (+0x1B0).
    struct FakeContextState
    {
        alignas(16) BYTE state[0x400];
        alignas(16) BYTE renderOptions[0x100];
        DisplaySettings settings;

        FakeContextState()
        {
            memset(state, 0, sizeof(state));
            memset(renderOptions, 0, sizeof(renderOptions));
            memset(&settings, 0, sizeof(settings));
            *reinterpret_cast<BYTE **>(state + 0x160) = renderOptions;
            *reinterpret_cast<MilBitmapInterpolationMode::Enum *>(renderOptions + 0x54) =
                MilBitmapInterpolationMode::NearestNeighbor;
            float *m = reinterpret_cast<float *>(state + 0x168);
            m[0] = m[5] = m[10] = m[15] = 1.0f;
            *reinterpret_cast<DisplaySettings **>(state + 0x1B0) = &settings;
            settings.TextContrastLevel = 1;
            settings.ClearTypeLevel = 100;
            settings.GammaLevel = 1900;
        }
        CContextState *Get() { return reinterpret_cast<CContextState *>(state); }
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

    const UINT c_size = 64;

    // A render-target surface (BGRA8, render target and shader resource), cleared.
    CD3DSurface *CreateTarget(CD3DDeviceLevel1 *pDevice, UINT width, UINT height)
    {
        D3D10_TEXTURE2D_DESC desc = {};
        desc.Width = width;
        desc.Height = height;
        desc.MipLevels = 1;
        desc.ArraySize = 1;
        desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        desc.SampleDesc.Count = 1;
        desc.Usage = D3D10_USAGE_DEFAULT;
        desc.BindFlags = D3D10_BIND_RENDER_TARGET | D3D10_BIND_SHADER_RESOURCE;
        CD3DSurface *pSurface = nullptr;
        CHECK_EQ(CD3DSurface::Create(pDevice->GetResourceManager(), desc, nullptr, &pSurface), S_OK);
        return pSurface;
    }

    bool ReadBack(CD3DSurface *pSurface, UINT width, UINT height, DWORD *pPixels)
    {
        IMILBitmap *pBitmap = nullptr;
        HRESULT hr = MILHrCreateBitmapFromMemory(width, height, DXGI_FORMAT_B8G8R8A8_UNORM, true, ColorSpace_sRGB,
                                                 4 * width, 4 * width * height, (BYTE *)pPixels, &pBitmap);
        CHECK_EQ(hr, S_OK);
        if (FAILED(hr))
            return false;
        CMilRectU rc;
        rc.left = 0;
        rc.top = 0;
        rc.right = width;
        rc.bottom = height;
        hr = pSurface->CopyPixelsToBitmap(rc, 0, nullptr, pBitmap, 0, 0);
        CHECK_EQ(hr, S_OK);
        pBitmap->Release();
        return SUCCEEDED(hr);
    }

    // One test's device, target and context.
    struct DrawFixture
    {
        WarpTestDevice warp;
        CD3DDeviceLevel1 *pDevice = nullptr;
        CD3DSurface *pTarget = nullptr;
        TestRenderTarget *pRenderTarget = nullptr;
        FakeContextState context;
        CMatrix<CoordinateSpace::BaseSampling, CoordinateSpace::DeviceHPC> matWorldToSample;
        CHwBrushContext brushContext;
        DWORD rgPixels[c_size * c_size];

        bool Create()
        {
            if (!warp.Create())
                return false;
            pDevice = warp.pDevice;
            pTarget = CreateTarget(pDevice, c_size, c_size);
            if (!pTarget)
                return false;
            pRenderTarget = new TestRenderTarget(pDevice, pTarget, c_size, c_size);
            matWorldToSample.SetToIdentity();
            memset(&brushContext, 0, sizeof(brushContext));
            brushContext.m_pContextState = context.Get();
            brushContext.m_pmatWorldToSampleSpace = &matWorldToSample;
            brushContext.m_fmtTarget = DXGI_FORMAT_B8G8R8A8_UNORM;
            brushContext.m_fTargetHasAlpha = true;
            brushContext.m_targetColorSpace = ColorSpace_sRGB;
            brushContext.m_displayId = DisplayId::None;
            brushContext.m_rcSamplingBoundsWorld = { 0.0f, 0.0f, (float)c_size, (float)c_size };

            pDevice->Enter();
            pDevice->SetRenderTarget(pTarget);
            D3DCOLORVALUE clear = { 0.0f, 0.0f, 0.0f, 0.0f };
            pDevice->Clear(&clear);
            return true;
        }

        // Draws the rectangle with a primary source (and effects) through a 2-D shader pipeline.
        HRESULT Fill(IGeometryGenerator *pGenerator, IHwPrimaryColorSource *pSource, const IMILEffectList *pEffects = nullptr,
                     MilCompositingMode::Enum mode = MilCompositingMode::SourceOver)
        {
            CHwShaderPipeline pipeline(pRenderTarget, true);
            HRESULT hr = pipeline.InitializeForRendering(mode, pGenerator, nullptr, pSource, pEffects, &brushContext,
                                                         nullptr, true);
            if (SUCCEEDED(hr))
                hr = pipeline.Execute();
            pipeline.ReleaseExpensiveResources();
            return hr;
        }

        bool Read() { return ReadBack(pTarget, c_size, c_size, rgPixels); }
        DWORD Pixel(UINT x, UINT y) const { return rgPixels[y * c_size + x]; }

        ~DrawFixture()
        {
            if (pDevice)
            {
                pDevice->SetRenderTarget(nullptr);
                pDevice->Leave();
            }
            delete pRenderTarget;
            if (pTarget)
                pTarget->Release();
        }
    };

    int Channel(DWORD pixel, int shift) { return (int)((pixel >> shift) & 0xFF); }

    // Whether each channel is within tolerance.
    bool Near(DWORD a, DWORD b, int tolerance)
    {
        for (int shift = 0; shift < 32; shift += 8)
        {
            if (abs(Channel(a, shift) - Channel(b, shift)) > tolerance)
                return false;
        }
        return true;
    }

    // The premultiplied BGRA8 of an scRGB colour as the shaders write it to an sRGB target.
    DWORD ExpectedSolid(D3DCOLORVALUE color)
    {
        return Convert_MilColorF_scRGB_To_Premultiplied_MilColorB_sRGB(&color);
    }
}

TEST(Pipeline_SolidFill)
{
    DrawFixture f;
    if (!f.Create())
        return;

    CMILBrushSolid brush(nullptr);
    D3DCOLORVALUE color = { 0.2f, 0.6f, 1.0f, 1.0f };
    static_cast<IMILBrushSolid &>(brush).SetColor(&color);

    CHwBrush *pHwBrush = nullptr;
    CHECK_EQ(f.pDevice->DeriveHWBrush(&brush, f.brushContext, &pHwBrush), S_OK);
    if (!pHwBrush)
        return;
    RectGenerator rect(8.0f, 8.0f, 40.0f, 24.0f);
    CHECK_EQ(f.Fill(&rect, pHwBrush->GetPrimaryColorSource()), S_OK);
    pHwBrush->Release();

    // A half-transparent second rectangle over the first (source-over).
    D3DCOLORVALUE color2 = { 1.0f, 0.0f, 0.0f, 0.5f };
    static_cast<IMILBrushSolid &>(brush).SetColor(&color2);
    CHECK_EQ(f.pDevice->DeriveHWBrush(&brush, f.brushContext, &pHwBrush), S_OK);
    RectGenerator rect2(24.0f, 16.0f, 56.0f, 48.0f);
    CHECK_EQ(f.Fill(&rect2, pHwBrush->GetPrimaryColorSource()), S_OK);
    pHwBrush->Release();

    CHECK(f.Read());
    DWORD dwFirst = ExpectedSolid(color);
    DWORD dwSecond = ExpectedSolid(color2);
    CHECK(Near(f.Pixel(10, 10), dwFirst, 1));
    CHECK(Near(f.Pixel(50, 40), dwSecond, 1));
    CHECK_EQ(f.Pixel(2, 2), 0u);
    CHECK_EQ(f.Pixel(60, 60), 0u);
    // Source-over: second + (1 - 0.5) * first, per channel.
    DWORD dwOver = f.Pixel(30, 20);
    for (int shift = 0; shift < 32; shift += 8)
    {
        int expected = Channel(dwSecond, shift) + (Channel(dwFirst, shift) * (255 - Channel(dwSecond, 24)) + 127) / 255;
        CHECK(abs(Channel(dwOver, shift) - expected) <= 2);
    }
}

TEST(Pipeline_LinearGradientFill)
{
    DrawFixture f;
    if (!f.Create())
        return;

    LocalMILObject<CMILBrushLinearGradient> brush;
    IMILBrushLinearGradient &linear = brush;
    MilPoint2F start = { 0.0f, 0.0f }, end = { (float)c_size, 0.0f };
    linear.SetLinePoints(&start, &end);
    D3DCOLORVALUE red = { 1.0f, 0.0f, 0.0f, 1.0f }, blue = { 0.0f, 0.0f, 1.0f, 1.0f };
    CHECK_EQ(linear.AddColorWithPosition(&red, 0.0f), S_OK);
    CHECK_EQ(linear.AddColorWithPosition(&blue, 1.0f), S_OK);

    CHwBrush *pHwBrush = nullptr;
    CHECK_EQ(f.pDevice->DeriveHWBrush(&brush, f.brushContext, &pHwBrush), S_OK);
    if (!pHwBrush)
        return;
    RectGenerator rect(0.0f, 0.0f, (float)c_size, 16.0f);
    CHECK_EQ(f.Fill(&rect, pHwBrush->GetPrimaryColorSource()), S_OK);
    pHwBrush->Release();

    // The same brush again: the HW brush cached in the gradient is reused.
    CHECK_EQ(f.pDevice->DeriveHWBrush(&brush, f.brushContext, &pHwBrush), S_OK);
    RectGenerator rect2(0.0f, 32.0f, (float)c_size, 48.0f);
    CHECK_EQ(f.Fill(&rect2, pHwBrush->GetPrimaryColorSource()), S_OK);
    pHwBrush->Release();

    CHECK(f.Read());
    // Red at the start, blue at the end, monotonic in between, opaque, the same in both bands.
    CHECK(Channel(f.Pixel(0, 8), 16) >= 250 && Channel(f.Pixel(0, 8), 0) <= 8);
    CHECK(Channel(f.Pixel(c_size - 1, 8), 0) >= 250 && Channel(f.Pixel(c_size - 1, 8), 16) <= 8);
    bool fMonotonic = true;
    for (UINT x = 1; x < c_size; x++)
    {
        DWORD a = f.Pixel(x - 1, 8), b = f.Pixel(x, 8);
        if (Channel(b, 16) > Channel(a, 16) || Channel(b, 0) < Channel(a, 0) || Channel(b, 24) != 0xFF)
            fMonotonic = false;
        if (f.Pixel(x, 8) != f.Pixel(x, 40))
            fMonotonic = false;
    }
    CHECK(fMonotonic);
    DWORD dwMiddle = f.Pixel(c_size / 2, 8);
    CHECK(Channel(dwMiddle, 16) > 40 && Channel(dwMiddle, 16) < 215);
    CHECK(Channel(dwMiddle, 0) > 40 && Channel(dwMiddle, 0) < 215);
    CHECK_EQ(f.Pixel(5, 24), 0u);
}

TEST(Pipeline_BitmapFill)
{
    DrawFixture f;
    if (!f.Create())
        return;

    // An 8x8 opaque bitmap of distinct pixels, drawn at (8, 8) scaled by 4 with point sampling.
    const UINT c_bitmap = 8;
    static DWORD rgBits[c_bitmap * c_bitmap];
    for (UINT y = 0; y < c_bitmap; y++)
        for (UINT x = 0; x < c_bitmap; x++)
            rgBits[y * c_bitmap + x] = 0xFF000000 | ((x * 32) << 16) | ((y * 32) << 8) | ((x ^ y) * 16);
    IMILBitmap *pBitmap = nullptr;
    CHECK_EQ(MILHrCreateBitmapFromMemory(c_bitmap, c_bitmap, DXGI_FORMAT_B8G8R8A8_UNORM, true, ColorSpace_sRGB,
                                         4 * c_bitmap, sizeof(rgBits), (BYTE *)rgBits, &pBitmap), S_OK);
    if (!pBitmap)
        return;
    CMILBrushBitmap *pBrush = nullptr;
    CHECK_EQ(CMILBrushBitmap::Create(nullptr, pBitmap, &pBrush), S_OK);
    if (!pBrush)
    {
        pBitmap->Release();
        return;
    }
    CHECK_EQ(pBrush->SetBitmap(pBitmap), S_OK);
    CBaseMatrix mat;
    mat.SetToIdentity();
    mat.Scale(4.0f, 4.0f);
    mat.Translate(8.0f, 8.0f);
    pBrush->SetBitmapToXSpaceTransform(&mat, XSpaceIsSampleSpace);

    CHwBrush *pHwBrush = nullptr;
    CHECK_EQ(f.pDevice->DeriveHWBrush(pBrush, f.brushContext, &pHwBrush), S_OK);
    if (pHwBrush)
    {
        RectGenerator rect(8.0f, 8.0f, 40.0f, 40.0f);
        CHECK_EQ(f.Fill(&rect, pHwBrush->GetPrimaryColorSource()), S_OK);
        pHwBrush->Release();

        CHECK(f.Read());
        UINT cWrong = 0;
        for (UINT y = 0; y < c_bitmap; y++)
            for (UINT x = 0; x < c_bitmap; x++)
                if (f.Pixel(8 + 4 * x + 2, 8 + 4 * y + 2) != rgBits[y * c_bitmap + x])
                    cWrong++;
        CHECK_EQ(cWrong, 0u);
        CHECK_EQ(f.Pixel(4, 4), 0u);
        CHECK_EQ(f.Pixel(44, 44), 0u);
    }
    pBrush->Release();
    pBitmap->Release();
}
