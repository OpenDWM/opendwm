// Included at the end of WindowTests.cpp, after AccentPolicy.inc: it uses that file's IgnoresAlpha and DesktopSwitch.inc's Told.
//
// ---- dwmredir.md section 11, item 15: blur behind turned on after a window is shown ------------------------------------------
//
// udwm reads a window's bitmap and alpha rule only when told GDISurfaceChange; Flip3D's client brush and the window's snapshots
// draw that copy. Blur behind changes the pixel format of a surface without alpha (a new bitmap) or the alpha rule of one with
// alpha, and the client must hear of both, or those views keep the old bitmap, or ignore the alpha and show the window black.

TEST(Item15_BlurBehindReachesTheClient)
{
    Fixture fixture;
    ResetForTest();

    // c_hW: a surface without alpha (cached attributes 3: BGRX), which the format makes opaque. c_hW2: one with alpha (2: BGRA),
    // whose alpha is ignored.
    const Event c_rg[] = {
        EvCreate(c_hDesktop, 0), EvCreate(c_hW), EvCreate(c_hW2),
        Ev(KindChildLink, c_hW, c_hDesktop, 1), Ev(KindChildLink, c_hW2, c_hDesktop, 1),
        Ev(KindCreateSprite, c_hS, c_hW, 0, 0, 0, 200, 200, 3),
        Ev(KindUpdateSprite, c_hS, WS_CAPTION, 0x51, 0x10, 1, 0, 0, 200, 200, 3, 0x00202000 | 0xFF),
        Ev(KindCreateSprite, c_hS2, c_hW2, 0, 0, 0, 200, 200, 3), EvSurface(c_hS2, 0),
    };
    Api api = GetApi();
    CompositionInfo info = {nullptr, c_hConnection, nullptr, nullptr};
    IDwmRedirectionManager *pManager = nullptr;
    CHECK(SUCCEEDED(api.Initialize(&info, &s_client, nullptr, &pManager)));
    api.SetClientChannel(c_pClientChannel);
    for (const Event &event : c_rg)
        Send(api, event);
    IDwmWindow *pWindow = pManager->LookupWindow(H(c_hW));
    IDwmWindow *pWindow2 = pManager->LookupWindow(H(c_hW2));
    CHECK(pWindow && pWindow2);
    if (!pWindow || !pWindow2)
        return;
    CHECK(!IgnoresAlpha(pWindow) && IgnoresAlpha(pWindow2));

    for (UINT fEnable : {TRUE, FALSE})
    {
        // A new pixel format: a new bitmap.
        Fakes::Reset();
        Send(api, Ev(KindBlurBehind, c_hW, 0, 0, DWM_BB_ENABLE, fEnable));
        CHECK(Told("BlurBehindChange", c_hW));
        CHECK(Told("GDISurfaceChange", c_hW));
        CHECK(!IgnoresAlpha(pWindow));

        // The alpha rule alone.
        Fakes::Reset();
        Send(api, Ev(KindBlurBehind, c_hW2, 0, 0, DWM_BB_ENABLE, fEnable));
        CHECK(Told("BlurBehindChange", c_hW2));
        CHECK(Told("GDISurfaceChange", c_hW2));
        CHECK_EQ(IgnoresAlpha(pWindow2), !fEnable);
    }

    // A region alone changes neither: nothing more to tell.
    Fakes::Reset();
    Send(api, Ev(KindBlurBehind, c_hW, 0, 0, DWM_BB_BLURREGION, 0));
    CHECK(Told("BlurBehindChange", c_hW));
    CHECK(!Told("GDISurfaceChange", c_hW));

    api.Shutdown();
}
