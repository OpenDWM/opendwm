// Included at the end of WindowTests.cpp, after Protocol15.inc: it uses DCompTargets.inc's fakes.
//
// ---- OpenDWM's window DPI (docs/dpi-plan.md) ----------------------------------------------------------------------------------
//
// The kernel's message for a sprite (0x4F000026, dwm.exe's translator's). The client hears a change once and reads the values
// from the window. user32 gives this process pixels: the window's rectangles read from it are in the window's coordinates.

namespace
{
    void SendWindowDpi(const Api &api, HSPRITE hSprite, const WINDOW_DPI &dpi)
    {
        static FakeMessage s_message;
        auto *p = reinterpret_cast<MILCMD_OPENDWM_WINDOWDPI *>(
            s_message.Set(c_typeKernelDatagram, c_uOpenDwmWindowDpi, sizeof(MILCMD_OPENDWM_WINDOWDPI)));
        p->hSprite = hSprite;
        p->dpi = dpi;
        Fakes::Reset();
        CHECK(SUCCEEDED(api.Dispatch(&s_message, static_cast<const _REMOTE_PORT_VIEW *>(reinterpret_cast<const void *>(8)))));
    }

    RECT ToWindow(const RECT &rc, const WINDOW_DPI &dpi)    // exact for the fakes' multiples of 100 at a scale of 2
    {
        return {(rc.left - dpi.ptPhysical.x) / 2 + dpi.ptLogical.x, (rc.top - dpi.ptPhysical.y) / 2 + dpi.ptLogical.y,
                (rc.right - dpi.ptPhysical.x) / 2 + dpi.ptLogical.x, (rc.bottom - dpi.ptPhysical.y) / 2 + dpi.ptLogical.y};
    }
}

TEST(WindowDpi)
{
    Fixture fixture;
    ResetForTest();
    Api api = GetApi();
    IDwmRedirectionManager *pManager = nullptr;
    IDwmWindow *pW = StartWithWindow(api, &pManager);
    if (!pW)
        return;
    CHECK(pW->GetDpi().scale == 0.0);
    const HSPRITE hSprite = pW->GetSpriteHandle();
    CHECK(hSprite != nullptr);

    const WINDOW_DPI dpi = {2.0, 192, {1000, 0}, {2000, 100}, 96, 0};
    SendWindowDpi(api, hSprite, dpi);
    CHECK(SentNotification("DpiChange", c_hW));
    const WINDOW_DPI dpiNow = pW->GetDpi();
    CHECK(!memcmp(&dpiNow, &dpi, sizeof(dpi)));
    SendWindowDpi(api, hSprite, dpi);
    CHECK(!SentNotification("DpiChange", c_hW));

    // A child with a target, linked under it: where user32 says, in the top-level window's coordinates.
    s_windowState = WindowState::Alive;
    Send(api, EvCreate(c_hC, c_hW));
    Send(api, Ev(KindChildLink, c_hC, c_hW, 1));
    CHECK(SUCCEEDED(SendTarget(api, c_uOpenDwmCreateDCompTarget, c_hC, FALSE, nullptr, 24)));
    const HMIL_RESOURCE hC = CMilWindowContextTestAccess::Node(pManager->LookupWindow(H(c_hC)));
    RECT rcLive = {}, rcLiveChild = {};
    ::GetWindowRect(H(c_hW), &rcLive);
    ::GetWindowRect(H(c_hC), &rcLiveChild);
    SendUpdateSprite(api, OpenDwmSpriteFlags::SynchronizedLayout, ToWindow(rcLive, dpi), 0);
    SendUpdateSprite(api, 0x03 | OpenDwmSpriteFlags::SurfaceComplete, ToWindow(rcLive, dpi), 0);
    CHECK(SentBounds(hC, ToWindow(rcLiveChild, dpi)));

    // Where the display scales as a whole, the origins do not count.
    WINDOW_DPI uniform = dpi;
    uniform.flags = WINDOW_DPI::UniformSpace;
    SendWindowDpi(api, hSprite, uniform);
    CHECK(SentNotification("DpiChange", c_hW));
    uniform.ptLogical = uniform.ptPhysical = {};
    SendUpdateSprite(api, OpenDwmSpriteFlags::SynchronizedLayout, ToWindow(rcLive, uniform), 0);
    SendUpdateSprite(api, 0x03 | OpenDwmSpriteFlags::SurfaceComplete, ToWindow(rcLive, uniform), 0);
    CHECK(SentBounds(hC, ToWindow(rcLiveChild, uniform)));
    api.Shutdown();
}

// Step 5: a layered child window (win32k makes one of a child whose DPI awareness is not its parent's) has a sprite, and is
// drawn as a part of its parent: its node under the parent's, with its GDI bitmap, opacity and scale. udwm gets no node.
TEST(Port10_LayeredChild)
{
    Fixture fixture;
    ResetForTest();
    Platform::SetOsBuildForTests(19044);
    Api api = GetApi();
    IDwmRedirectionManager *pManager = nullptr;
    IDwmWindow *pW = StartWithWindow(api, &pManager);
    if (!pW)
        return;
    using Access = CMilWindowContextTestAccess;
    const UINT c_hSC = c_hspriteBase + 4;
    s_windowState = WindowState::Alive;
    Send(api, EvCreate(c_hC, c_hW));
    Send(api, Ev(KindChildLink, c_hC, c_hW, 1));
    Fakes::Reset();
    Send(api, Ev(KindCreateSprite, c_hSC, c_hC, 0, 0, 0, 100, 100, 3, WS_CHILD | WS_VISIBLE, WS_EX_LAYERED));
    IDwmWindow *pC = pManager->LookupWindow(H(c_hC));
    const HMIL_RESOURCE hW = Access::Node(pW), hC = Access::Node(pC);
    CHECK(hW && hC);
    CHECK(SentCommand({MilCmdVisualInsertChildAt, hW, hC, 0}));
    CHECK(SentNotification("ForceDisconnectClientNode", c_hC));
    CHECK(AskedWindowRgnEx(0x23));      // cut to its parent
    CHECK(pW->HasDXContent());
    UINT hNode = 1;
    CHECK(SUCCEEDED(pC->GetClientNode(c_pClientChannel, &hNode)));
    CHECK_EQ(hNode, 0u);

    // Its bitmap goes to its node, and its constant alpha (a fifth).
    static FakeMessage s_message;
    auto *p = reinterpret_cast<MILCMD_DWM_REDIRECTION_UPDATESPRITE *>(
        s_message.Set(c_typeKernelDatagram, 0x40000006, sizeof(MILCMD_DWM_REDIRECTION_UPDATESPRITE)));
    p->hSprite = S(c_hSC);
    p->flags = 0x13;
    p->fHasWindowInfo = 1;
    p->rcWindow = p->rcClient = {0, 0, 100, 100};
    p->dwStyle = WS_CHILD | WS_VISIBLE;
    p->dwExStyle = WS_EX_LAYERED;
    p->hLogicalSurface = 0x1234;
    p->cxSurface = p->cySurface = 100;
    p->cachedAttributes[0] = 2;
    p->cachedAttributes[6] = 51;
    Fakes::Reset();
    CHECK(SUCCEEDED(api.Dispatch(&s_message, static_cast<const _REMOTE_PORT_VIEW *>(reinterpret_cast<const void *>(8)))));
    CHECK(SentCommand({MilCmdWindowNodeSetSpriteImage, hC}));
    CHECK(!SentNotification("GDISurfaceChange", c_hC));
    const double alpha = 51 / 255.0;
    const UINT *puAlpha = reinterpret_cast<const UINT *>(&alpha);
    CHECK(SentCommand({MilCmdVisualSetAlpha, hC, puAlpha[0], puAlpha[1]}));

    // An unaware child of a window in pixels: one of its units is one and a half.
    const WINDOW_DPI dpi = {1.5, 144, {}, {}, 96, 4};
    SendWindowDpi(api, S(c_hSC), dpi);
    const double scale = 1.5;
    const UINT *puScale = reinterpret_cast<const UINT *>(&scale);
    const UINT hScale = SentHandle(MilCmdMatrixTransform, puScale[0]);
    CHECK(hScale != 0);
    CHECK(SentCommand({MilCmdMatrixTransform, hScale, puScale[0], puScale[1], 0, 0, 0, 0, puScale[0]}));
    CHECK(SentCommand({MilCmdVisualSetTransform, hC, hScale}));

    // The parent becomes unaware too: the child has no scale of its own.
    SendWindowDpi(api, pW->GetSpriteHandle(), dpi);
    CHECK(SentCommand({MilCmdVisualSetTransform, hC, 0}));

    // It leaves its parent for the desktop: a top-level window, and udwm hears that its node is there to ask for.
    Fakes::Reset();
    Send(api, Ev(KindChildUnlink, c_hC, c_hW));
    CHECK(SentCommand({MilCmdVisualRemoveChild, hW, hC}));
    Send(api, Ev(KindChildLink, c_hC, c_hDesktop, 1));
    CHECK(SentNotification("DXContentChange", c_hC));
    CHECK(SentNotification("GDISurfaceChange", c_hC));
    CHECK(AskedWindowRgnEx(0x21) && !AskedWindowRgnEx(0x23));       // its own region only
    hNode = 0;
    CHECK(SUCCEEDED(pC->GetClientNode(c_pClientChannel, &hNode)));
    CHECK(hNode != 0);
    api.Shutdown();
    Platform::SetOsBuildForTests(Platform::c_buildWin7Sp1);
}

// win32k names the sprite below, which can be a layered child of a hidden window (Firefox's compositor window in a popup). It
// sends no z-order for that child when the hidden window moves, so the client is told of the next window with a sprite.
TEST(Port10_ZorderAboveLayeredChild)
{
    Fixture fixture;
    ResetForTest();
    Platform::SetOsBuildForTests(19044);
    Api api = GetApi();
    IDwmRedirectionManager *pManager = nullptr;
    IDwmWindow *pW = StartWithWindow(api, &pManager);
    if (!pW)
        return;
    const UINT c_hRaised = c_hwndBase + 0x40, c_hPopup = c_hwndBase + 0x41, c_hPopupChild = c_hwndBase + 0x42,
        c_hNoSprite = c_hwndBase + 0x43, c_hWChild = c_hwndBase + 0x44;
    const UINT c_hSRaised = c_hspriteBase + 0x40, c_hSPopupChild = c_hspriteBase + 0x41, c_hSWChild = c_hspriteBase + 0x42,
        c_hSPopup = c_hspriteBase + 0x43;
    const auto ZOrderedAfter = [&](UINT hSpriteBelow, UINT hwndBelow)
    {
        char sz[80];
        sprintf_s(sz, "client.ZOrder %p %p", H(c_hRaised), H(hwndBelow));
        Fakes::Reset();
        Send(api, Ev(KindZorderSprite, c_hSRaised, hSpriteBelow));
        return strstr(Fakes::Text(), sz) != nullptr;
    };

    // Top to bottom: the raised window, the popup without a sprite and its child, a window without a sprite, W.
    s_windowState = WindowState::Alive;
    Send(api, EvCreate(c_hNoSprite));
    Send(api, Ev(KindChildLink, c_hNoSprite, c_hDesktop, 0));
    Send(api, EvCreate(c_hPopup));
    Send(api, Ev(KindChildLink, c_hPopup, c_hDesktop, 0));
    Send(api, EvCreate(c_hPopupChild, c_hPopup));
    Send(api, Ev(KindChildLink, c_hPopupChild, c_hPopup, 1));
    Send(api, Ev(KindCreateSprite, c_hSPopupChild, c_hPopupChild, 0, 0, 0, 100, 100, 3, WS_CHILD | WS_VISIBLE, WS_EX_LAYERED));
    Send(api, EvCreate(c_hRaised));
    Send(api, Ev(KindChildLink, c_hRaised, c_hDesktop, 0));
    Send(api, Ev(KindCreateSprite, c_hSRaised, c_hRaised, 0, 0, 0, 200, 200, 3));
    CHECK(ZOrderedAfter(c_hSPopupChild, c_hW));

    // W's own layered child is drawn above W.
    Send(api, EvCreate(c_hWChild, c_hW));
    Send(api, Ev(KindChildLink, c_hWChild, c_hW, 1));
    Send(api, Ev(KindCreateSprite, c_hSWChild, c_hWChild, 0, 0, 0, 100, 100, 3, WS_CHILD | WS_VISIBLE, WS_EX_LAYERED));
    CHECK(ZOrderedAfter(c_hSPopupChild, c_hWChild));
    CHECK(ZOrderedAfter(c_hSWChild, c_hWChild));

    // A shown popup moves with its child: win32k's neighbour stays.
    Send(api, Ev(KindCreateSprite, c_hSPopup, c_hPopup, 0, 0, 0, 100, 100, 3));
    CHECK(ZOrderedAfter(c_hSPopupChild, c_hPopupChild));
    api.Shutdown();
    Platform::SetOsBuildForTests(Platform::c_buildWin7Sp1);
}
