// Math, colour, timelines, colorization parameters.

#include "Test.h"
#include "TestEnv.h"
#include "CLivePreviewTimeline.h"
#include "CGlassColorizationParameters.h"
#include "D2DMath.h"
#include "Globals.h"

TEST(Math_MatrixMultiplyAndTransform)
{
    D2DMatrix t, s, m;
    D2DMatrixTranslation(&t, 10.0f, 20.0f, 30.0f);
    D2DMatrixScaling(&s, 2.0f, 3.0f, 4.0f);
    D2DMatrixMultiply(&m, &s, &t);      // scale, then translate (row vectors)

    D2DVector3 v(1.0f, 1.0f, 1.0f), r;
    D3DXVec3TransformCoord(&r, &v, &m);
    CHECK_NEAR(r.x, 12.0, 0);
    CHECK_NEAR(r.y, 23.0, 0);
    CHECK_NEAR(r.z, 34.0, 0);

    D2DMatrixMultiply(&m, &m, &t);      // aliased output
    D3DXVec3TransformCoord(&r, &v, &m);
    CHECK_NEAR(r.x, 22.0, 0);

    D2DVector2 v2 = { 1.0f, 2.0f }, r2;
    D3DXVec2TransformCoord(&r2, &v2, &s);
    CHECK_NEAR(r2.x, 2.0, 0);
    CHECK_NEAR(r2.y, 6.0, 0);
}

TEST(Math_Rotation)
{
    const float pi = 3.14159265f;
    D2DMatrix m;
    D2DMatrixRotationZ(&m, pi / 2);
    D2DVector3 x(1.0f, 0.0f, 0.0f), r;
    D3DXVec3TransformCoord(&r, &x, &m);
    CHECK_NEAR(r.x, 0.0, 1e-6);
    CHECK_NEAR(r.y, 1.0, 1e-6);

    // Yaw rotates about y: +x goes to -z (D3DX convention).
    D2DMatrixRotationYawPitchRoll(&m, pi / 2, 0.0f, 0.0f);
    D3DXVec3TransformCoord(&r, &x, &m);
    CHECK_NEAR(r.x, 0.0, 1e-6);
    CHECK_NEAR(r.z, -1.0, 1e-6);
}

TEST(Math_LookAtAndNormalize)
{
    D2DVector3 v(3.0f, 0.0f, 4.0f), n;
    D3DXVec3Normalize(&n, &v);
    CHECK_NEAR(n.x, 0.6, 1e-6);
    CHECK_NEAR(n.z, 0.8, 1e-6);

    D2DVector3 zero(0.0f, 0.0f, 0.0f);
    D3DXVec3Normalize(&n, &zero);
    CHECK_EQ(n.x, 0);

    // A camera at (0,0,5) looking at the origin maps the origin to z = -5 in view space.
    D2DVector3 eye(0.0f, 0.0f, 5.0f), at(0.0f, 0.0f, 0.0f), up(0.0f, 1.0f, 0.0f), r;
    D2DMatrix m;
    D2DMatrixLookAtRH(&m, &eye, &at, &up);
    D3DXVec3TransformCoord(&r, &at, &m);
    CHECK_NEAR(r.z, -5.0, 1e-6);
    CHECK_NEAR(r.x, 0.0, 1e-6);
}

TEST(Color_PackAndNormalize)
{
    DWORD argb = 0x80FF4020;
    float rgba[4];
    NormalizesRGBColor((const BYTE *)&argb, rgba);
    CHECK_NEAR(rgba[0], 1.0, 0);
    CHECK_NEAR(rgba[3], 128.0 / 255.0, 1e-7);

    DWORD packed = 0;
    PacksRGBColor(rgba, (BYTE *)&packed);
    CHECK_EQ(packed, argb);

    float over[4] = { 2.0f, 0.0f, 0.0f, 1.0f };
    PacksRGBColor(over, (BYTE *)&packed);
    CHECK_EQ(packed, 0xFFFF0000);       // clamped at 255

    float scrgb[4];
    sRGBColorToscRGBColor(rgba, scrgb);
    CHECK_NEAR(scrgb[0], 1.0, 0);       // LUT[255] / 255
    CHECK_NEAR(scrgb[3], rgba[3], 0);
    CHECK(scrgb[2] < rgba[2]);          // gamma decoding darkens mid tones
}

TEST(Color_CalculateColorizationColor)
{
    // Defaults: 0xFF409EFE, no afterglow, colour balance 27, blur balance 73.
    CGlassColorizationParameters params;
    DWORD color = 0;
    DwmpCalculateColorizationColor(params.AsArray(), &color);
    // alpha = 1 - 0 - 0.73, rgb = colour * 0.27, each rounded to a byte.
    CHECK_EQ(color, 0x45112B45);
}

TEST(Colorization_AdjustWithZeroFactor)
{
    // With factor 0 the window colour is kept and the colour balance becomes its alpha.
    CGlassColorizationParameters params;
    GpCC color;
    color.argb = 0x80336699;
    params.AdjustWindowColorization(&color, 0.0f, false, false);
    CHECK_EQ(params.m_color, 0x80336699);
    CHECK_EQ(params.m_colorBalance, 50);
    CHECK_EQ(params.m_blurBalance, 100);    // 1 - (1 - blur) * 0
}

TEST(Geometry_Helpers)
{
    MARGINS m = { 1, 2, 3, 4 };
    MARGINS clamp = { 0, 5, 5, 5 };
    CHECK(!SetMargin(&m, 1, 2, 3, 4, nullptr));
    CHECK(SetMargin(&m, 9, 9, 9, 9, &clamp));
    CHECK_EQ(m.cxLeftWidth, 0);
    CHECK_EQ(m.cyBottomHeight, 5);

    MilPointAndSizeL a = { 0, 0, 10, 10 }, b = { 5, 5, 10, 10 }, r;
    CHECK(IntersectRectT(&r, &a, &b));
    CHECK_EQ(r.X, 5);
    CHECK_EQ(r.Width, 5);
    MilPointAndSizeL c = { 20, 0, 5, 5 };
    CHECK(!IntersectRectT(&r, &a, &c));
    CHECK_EQ(r.Width, 0);

    // Clip a 100x100 rect at (0,0) to (50,0)-(100,100); the similar rect (a 0..1 texture space) follows.
    RECT rcClip = { 50, 0, 100, 100 };
    TypedRect_WH<float> rf = { 0.0f, 0.0f, 100.0f, 100.0f };
    TypedRect_WH<double> rs = { 0.0, 0.0, 1.0, 1.0 };
    ClipRectAndSimilarRect(rcClip, rf, rs);
    CHECK_NEAR(rf.X, 50.0, 0);
    CHECK_NEAR(rf.Width, 50.0, 0);
    CHECK_NEAR(rs.X, 0.5, 0);
    CHECK_NEAR(rs.Width, 0.5, 0);

    double whole, factor;
    CHECK_NEAR(PixelAligningFactor(1.5, 3, &whole, &factor), 5.0 / 3.0, 1e-12);   // 4.5 -> 5
    CHECK_NEAR(whole, 5.0, 0);
    CHECK_NEAR(factor, 0.5 / 4.5, 1e-12);

    int value = 0;
    CHECK(ConvertHexStringToInt(L"0409", &value));
    CHECK_EQ(value, 0x409);
    CHECK(!ConvertHexStringToInt(L"xyz", &value));
}

TEST(Timeline_Easing)
{
    SetGlobalTime(10.0);
    CTimeline<float> *pLinear = HeapNew<CTimeline<float>>(2.0, 1.0f, 4.0f, 0);
    CTimeline<double> *pQuad = HeapNew<CTimeline<double>>(2.0, 0.0, 1.0, 2);
    CTimeline<unsigned int> *pInt = HeapNew<CTimeline<unsigned int>>(2.0, 10u, 5u, 1);

    SetGlobalTime(11.0);
    CHECK(!pLinear->IsFinished());
    CHECK_NEAR(pLinear->GetCurrentValue(), 3.0, 0);         // 1 + 4 * 0.5
    CHECK_NEAR(pQuad->GetCurrentValue(), 0.25, 0);
    CHECK_EQ(pInt->GetCurrentValue(), 13);                  // 10 + 5 * sqrt(0.5), truncated

    SetGlobalTime(12.0);
    CHECK(!pLinear->IsFinished());                          // the end point still counts as running
    SetGlobalTime(12.1);
    CHECK(pLinear->IsFinished());
    SetGlobalTime(9.0);
    CHECK(pLinear->IsFinished());                           // before the start, too

    pLinear->Release();
    pQuad->Release();
    pInt->Release();
}

TEST(Timeline_LivePreviewReversal)
{
    SetGlobalTime(0.0);
    CLivePreviewTimeline *p = HeapNew<CLivePreviewTimeline>();
    CHECK_NEAR(p->GetCurrentOpacity(), 1.0, 0);

    // Fade to glass over 1 s, reverse half way: the fade back starts at 0.5 and takes 0.5 s.
    CHECK_EQ(p->RestartTimeline(LivePreviewAnimation::NormalToGlass, 1.0), S_OK);
    SetGlobalTime(0.5);
    CHECK_NEAR(p->GetCurrentOpacity(), 0.5, 1e-12);
    CHECK_EQ(p->RestartTimeline(LivePreviewAnimation::GlassToNormal, 1.0), S_OK);
    CHECK_NEAR(p->m_duration, 0.5, 1e-12);
    CHECK_NEAR(p->GetCurrentOpacity(), 0.5, 1e-12);
    SetGlobalTime(0.75);
    CHECK_NEAR(p->GetCurrentOpacity(), 0.75, 1e-12);
    SetGlobalTime(2.0);
    CHECK_NEAR(p->GetCurrentOpacity(), 1.0, 0);

    CHECK_EQ(p->RestartTimeline((LivePreviewAnimation::Enum)7, 1.0), E_FAIL);
    p->Release();
}
