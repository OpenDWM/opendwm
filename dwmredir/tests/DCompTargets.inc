// Included at the end of WindowTests.cpp: it uses that file's fakes, fixture, events and fake client.
//
// ---- Windows 10 port (../../docs/dcomp-plan.md D2f, D2h): DirectComposition hwnd targets ------------------------------------------------------
//
// Windows 7's dwmredir has no such window or message. A window without a redirection bitmap
// (WS_EX_NOREDIRECTIONBITMAP) that win32k gives a surface handle of 0x0 keeps its window's size. OpenDWM's 0x4F000011 puts the
// target on the window's node (WINDOWNODE_ATTACHDCOMPTARGET, with the handle, which dwmcore closes, then the targets' clip from the
// window's region, WINDOWNODE_SETDCOMPTARGETCLIP), and 0x4F000012 takes it off; a
// target for a window dwmredir does not know has its handle closed here.

namespace
{
    HRESULT SendTarget(const Api &api, UINT id, UINT hwnd, BOOL fTopmost, HANDLE hTarget, USHORT cb)
    {
        static FakeMessage s_message;
        BYTE *pData = s_message.Set(c_typeKernelDatagram, id, cb);
        auto *pCommand = reinterpret_cast<MILCMD_OPENDWM_CREATEDCOMPTARGET *>(pData);
        pCommand->Type = id;
        pCommand->hwnd = H(hwnd);
        pCommand->fTopmost = fTopmost;
        if (cb >= sizeof(MILCMD_OPENDWM_CREATEDCOMPTARGET))
            pCommand->hTarget = reinterpret_cast<UINT64>(hTarget);
        Fakes::Reset();
        return api.Dispatch(&s_message, static_cast<const _REMOTE_PORT_VIEW *>(reinterpret_cast<const void *>(8)));
    }

    bool IsOpen(HANDLE h)
    {
        DWORD dwFlags;
        return GetHandleInformation(h, &dwFlags) != FALSE;
    }

    // Whether the fake trace has a GetWindowRgnEx call with these flags (the bits of uMask compared). A call that fails is
    // followed by the visible region's (1), so the last call need not be the one asked for.
    bool AskedWindowRgnEx(UINT uFlags, UINT uMask = ~0u)
    {
        for (const char *p = strstr(Fakes::Text(), "GetWindowRgnEx "); p; p = strstr(p + 1, "GetWindowRgnEx "))
        {
            void *pvWindow = nullptr, *pvRegion = nullptr;
            UINT u = 0;
            if (sscanf_s(p, "GetWindowRgnEx %p %p %u", &pvWindow, &pvRegion, &u) == 3 && (u & uMask) == uFlags)
                return true;
        }
        return false;
    }

    // Ours on the fake client, with the desktop and a top-level window W that has a sprite (c_hS, 200x200): W's record, or
    // nullptr.
    IDwmWindow *StartWithWindow(const Api &api, IDwmRedirectionManager **ppManager = nullptr)
    {
        const Event c_rg[] = {
            EvCreate(c_hDesktop, 0), EvCreate(c_hW), Ev(KindChildLink, c_hW, c_hDesktop, 1),
            Ev(KindCreateSprite, c_hS, c_hW, 0, 0, 0, 200, 200, 3),
        };
        CompositionInfo info = {nullptr, c_hConnection, nullptr, nullptr};
        IDwmRedirectionManager *pManager = nullptr;
        CHECK(SUCCEEDED(api.Initialize(&info, &s_client, nullptr, &pManager)));
        api.SetClientChannel(c_pClientChannel);
        for (const Event &event : c_rg)
            Send(api, event);
        IDwmWindow *pWindow = pManager ? pManager->LookupWindow(H(c_hW)) : nullptr;
        CHECK(pWindow != nullptr);
        if (ppManager)
            *ppManager = pManager;
        return pWindow;
    }
}

TEST(Port10_DCompTargets)
{
    Fixture fixture;
    ResetForTest();
    Api api = GetApi();
    IDwmWindow *pWindow = StartWithWindow(api);
    if (!pWindow)
        return;
    s_windowState = WindowState::Alive;

    // win32k's form of a window without a redirection bitmap (docs/dcomp-plan.md Qd3): a new surface handle, style 0, 0x0.
    auto updateSprite = [&](DWORD dwStyle) {
        static FakeMessage s_message;
        auto *p = reinterpret_cast<MILCMD_DWM_REDIRECTION_UPDATESPRITE *>(
            s_message.Set(c_typeKernelDatagram, 0x40000006, sizeof(MILCMD_DWM_REDIRECTION_UPDATESPRITE)));
        p->hSprite = S(c_hS);
        p->flags = 0x10;
        p->fHasWindowInfo = 1;
        p->rcWindow = {10, 20, 310, 220};
        p->rcClient = {10, 40, 310, 220};
        p->dwStyle = dwStyle;
        p->dwExStyle = 0x00200000;          // WS_EX_NOREDIRECTIONBITMAP
        p->hLogicalSurface = 0x1234;
        Fakes::Reset();
        CHECK(SUCCEEDED(api.Dispatch(&s_message, static_cast<const _REMOTE_PORT_VIEW *>(reinterpret_cast<const void *>(8)))));
    };
    updateSprite(WS_POPUP | WS_VISIBLE);
    RECT rc = {};
    pWindow->GetRect(&rc);
    CHECK(rc.left == 10 && rc.top == 20 && rc.right == 310 && rc.bottom == 220);

    // A topmost target: the node's command, with the handle, which stays open for dwmcore.
    HANDLE hTarget = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    CHECK(SUCCEEDED(SendTarget(api, c_uOpenDwmCreateDCompTarget, c_hW, TRUE, hTarget, 24)));
    CHECK(strstr(Fakes::Text(), "0F4F0000") != nullptr);      // MilCmdWindowNodeAttachDCompTarget
    CHECK(strstr(Fakes::Text(), "114F0000") != nullptr);      // MilCmdWindowNodeSetDCompTargetClip (D2g): the client
    CHECK(AskedWindowRgnEx(0x13));                          // area's visible region, as 10240 asks win32k for it, at the
    if (const char *pOffset = strstr(Fakes::Text(), "OffsetRgn"))   // client area's origin (from window coordinates or,
        CHECK(strstr(pOffset, " 0 -20") != nullptr || strstr(pOffset, " -10 -40") != nullptr);   // without, from screen)
    CHECK(strstr(Fakes::Text(), "Commit") != nullptr);
    CHECK(IsOpen(hTarget));
    CloseHandle(hTarget);

    // Its destruction: the detach.
    CHECK(SUCCEEDED(SendTarget(api, c_uOpenDwmDestroyDCompTarget, c_hW, TRUE, nullptr, 16)));
    CHECK(strstr(Fakes::Text(), "104F0000") != nullptr);      // MilCmdWindowNodeDetachDCompTarget

    // A bottom target of a WS_CLIPCHILDREN | WS_CLIPSIBLINGS window: its clip leaves out the child windows and the
    // siblings (10240's CreateHwndTargetClip: 0x13 | 4 | 8).
    updateSprite(WS_POPUP | WS_VISIBLE | WS_CLIPCHILDREN | WS_CLIPSIBLINGS);
    HANDLE hBottom = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    CHECK(SUCCEEDED(SendTarget(api, c_uOpenDwmCreateDCompTarget, c_hW, FALSE, hBottom, 24)));
    CHECK(strstr(Fakes::Text(), "114F0000") != nullptr);
    CHECK(AskedWindowRgnEx(0x1F));
    CloseHandle(hBottom);
    CHECK(SUCCEEDED(SendTarget(api, c_uOpenDwmDestroyDCompTarget, c_hW, FALSE, nullptr, 16)));

    // A window dwmredir does not know: the handle is closed here.
    HANDLE hStray = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    CHECK(SUCCEEDED(SendTarget(api, c_uOpenDwmCreateDCompTarget, c_hW2, FALSE, hStray, 24)));     // win32k hears nothing
    CHECK(!IsOpen(hStray));

    // A wrong size is refused.
    CHECK_EQ(SendTarget(api, c_uOpenDwmCreateDCompTarget, c_hW, FALSE, nullptr, 20), HRESULT_FROM_WIN32(ERROR_BAD_LENGTH));

    // The window's hide asks for the target's clip again, from its visible region (10240's NotifyShowSprite); not while the
    // window is being destroyed, as 10240's RefreshHwndTargetClip: that hide would empty the clip, and udwm's close animation
    // draws what the target shows. (Last here: the fakes' regions follow a count of their calls.)
    HANDLE hShown = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    CHECK(SUCCEEDED(SendTarget(api, c_uOpenDwmCreateDCompTarget, c_hW, TRUE, hShown, 24)));
    CloseHandle(hShown);
    Fakes::Reset();
    Send(api, Ev(KindShowSprite, c_hS, 0, 0, 0));
    CHECK(AskedWindowRgnEx(0x13, 0x13));
    Send(api, Ev(KindShowSprite, c_hS, 0, 0, 1));
    s_windowState = WindowState::Destroying;
    Fakes::Reset();
    Send(api, Ev(KindShowSprite, c_hS, 0, 0, 0));
    CHECK(strstr(Fakes::Text(), "IsWindowInDestroy ") != nullptr);
    CHECK(!AskedWindowRgnEx(0x13, 0x13));
    CHECK(strstr(Fakes::Text(), "114F0000") == nullptr);
    s_windowState = WindowState::Alive;

    api.Shutdown();
}

// ---- D2h: targets on child windows ------------------------------------------------------------------------------------------------
//
// A child window's node, which holds its targets, hangs under its visual ancestor's node (the nearest window above it that is top-level
// or has a node), after the connected windows below it (10240's ConnectChild); it moves under a nearer ancestor that gets a node, lets
// go when its window leaves the tree, and goes with its last target. Its ancestor's content is more than its GDI bitmap (HasDXContent,
// which udwm hears of), and a clone of the ancestor's node carries the connected windows' clones. The fake windows have no rectangles
// (GetWindowRect fails): the offsets are 0.

struct CMilWindowContextTestAccess
{
    static HMIL_RESOURCE Node(IDwmWindow *pWindow) { return pWindow ? static_cast<CMilWindowContext *>(pWindow)->m_hNode : 0; }
    static HRESULT UpdateSurfaceOffsets(IDwmWindow *pWindow) { return static_cast<CMilWindowContext *>(pWindow)->UpdateSurfaceOffsets(); }
};

namespace
{
    // Whether a command went out whose bytes start with these DWORDs (the opcode first), as the fake records them.
    bool SentCommand(std::initializer_list<UINT> rgu)
    {
        char sz[80] = "";
        size_t cch = 0;
        for (UINT u : rgu)
        {
            sprintf_s(sz + cch, sizeof(sz) - cch, "%02X%02X%02X%02X", u & 0xFF, (u >> 8) & 0xFF, (u >> 16) & 0xFF, u >> 24);
            cch += 8;
        }
        for (const char *p = strstr(Fakes::Text(), "SendCommand "); p; p = strstr(p + 1, "SendCommand "))
        {
            const char *pBytes = strchr(strchr(p, ' ') + 1, ' ');
            if (pBytes && strncmp(pBytes + 1, sz, cch) == 0)
                return true;
        }
        return false;
    }

    // The handle of the first command that went out with this opcode and this third DWORD (0: none).
    UINT SentHandle(UINT opcode, UINT uThird)
    {
        for (const char *p = strstr(Fakes::Text(), "SendCommand "); p; p = strstr(p + 1, "SendCommand "))
        {
            const char *pBytes = strchr(strchr(p, ' ') + 1, ' ');
            UINT rgu[3] = {};
            bool fRead = pBytes != nullptr;
            for (UINT i = 0; i < 12 && fRead; ++i)
            {
                unsigned int b = 0;
                fRead = sscanf_s(pBytes + 1 + 2 * i, "%2x", &b) == 1;
                rgu[i / 4] |= b << (8 * (i % 4));
            }
            if (fRead && rgu[0] == opcode && rgu[2] == uThird)
                return rgu[1];
        }
        return 0;
    }

    // Whether the fake client heard of this window by this slot.
    bool SentNotification(const char *pszName, UINT hwnd)
    {
        char sz[80];
        sprintf_s(sz, "client.%s %p ", pszName, H(hwnd));
        return strstr(Fakes::Text(), sz) != nullptr;
    }
}

TEST(Port10_DCompChildTargets)
{
    Fixture fixture;
    ResetForTest();

    // W, a top-level window with a sprite; C its child, G C's child; X and Y two more children of W, X above Y (Windows 7's
    // order: each link at the end goes below the ones before).
    const UINT c_hX = c_hwndBase + 10, c_hY = c_hwndBase + 12;
    const Event c_rg[] = {
        EvCreate(c_hDesktop, 0), EvCreate(c_hW), Ev(KindChildLink, c_hW, c_hDesktop, 1),
        Ev(KindCreateSprite, c_hS, c_hW, 0, 0, 0, 200, 200, 3),
        EvCreate(c_hC, c_hW), Ev(KindChildLink, c_hC, c_hW, 1), EvCreate(c_hG, c_hC), Ev(KindChildLink, c_hG, c_hC, 1),
        EvCreate(c_hX, c_hW), Ev(KindChildLink, c_hX, c_hW, 1), EvCreate(c_hY, c_hW), Ev(KindChildLink, c_hY, c_hW, 1),
    };
    Api api = GetApi();
    CompositionInfo info = {nullptr, c_hConnection, nullptr, nullptr};
    IDwmRedirectionManager *pManager = nullptr;
    CHECK(SUCCEEDED(api.Initialize(&info, &s_client, nullptr, &pManager)));
    api.SetClientChannel(c_pClientChannel);
    for (const Event &event : c_rg)
        Send(api, event);
    IDwmWindow *pW = pManager->LookupWindow(H(c_hW));
    IDwmWindow *pC = pManager->LookupWindow(H(c_hC));
    IDwmWindow *pG = pManager->LookupWindow(H(c_hG));
    IDwmWindow *pX = pManager->LookupWindow(H(c_hX));
    IDwmWindow *pY = pManager->LookupWindow(H(c_hY));
    CHECK(pW && pC && pG && pX && pY);
    if (!pW || !pC || !pG || !pX || !pY)
        return;
    using Access = CMilWindowContextTestAccess;

    // A target on G: G's node under W's (C has none), at index 0, offset, sized. W's content is more than its GDI bitmap
    // now, and udwm hears of it.
    CHECK(!pW->HasDXContent());
    CHECK(SUCCEEDED(SendTarget(api, c_uOpenDwmCreateDCompTarget, c_hG, FALSE, nullptr, 24)));
    const HMIL_RESOURCE hW = Access::Node(pW), hG = Access::Node(pG);
    CHECK(hW && hG);
    CHECK(SentCommand({MilCmdVisualInsertChildAt, hW, hG, 0}));
    CHECK(SentCommand({MilCmdVisualSetOffset, hG}));
    CHECK(SentCommand({MilCmdWindowNodeSetBounds, hG}));
    CHECK(pW->HasDXContent());
    CHECK(SentNotification("DXContentChange", c_hW));

    // A target on C: C's node under W's, and G's moves under C's.
    CHECK(SUCCEEDED(SendTarget(api, c_uOpenDwmCreateDCompTarget, c_hC, TRUE, nullptr, 24)));
    const HMIL_RESOURCE hC = Access::Node(pC);
    CHECK(hC != 0);
    CHECK(SentCommand({MilCmdVisualInsertChildAt, hW, hC, 0}));
    CHECK(SentCommand({MilCmdVisualRemoveChild, hW, hG}));
    CHECK(SentCommand({MilCmdVisualInsertChildAt, hC, hG, 0}));

    // Y, then X, under W: Y at the bottom (C is above it), X above Y.
    CHECK(SUCCEEDED(SendTarget(api, c_uOpenDwmCreateDCompTarget, c_hY, FALSE, nullptr, 24)));
    CHECK(SentCommand({MilCmdVisualInsertChildAt, hW, Access::Node(pY), 0}));
    CHECK(SUCCEEDED(SendTarget(api, c_uOpenDwmCreateDCompTarget, c_hX, FALSE, nullptr, 24)));
    CHECK(SentCommand({MilCmdVisualInsertChildAt, hW, Access::Node(pX), 1}));

    // W's clone (peek; 10240's GetClientNodeClone): the clones of the windows connected under W's node, bottom to top (Y, X,
    // C), G's under C's, each connected one at its offset. Each clone gets its source's compositor-owned resources, which
    // bring the targets (dwmcore's).
    Fakes::Reset();
    HMIL_RESOURCE hClone = 0;
    CHECK(SUCCEEDED(pW->GetClientNodeClone(c_pClientChannel, &hClone)));
    const HMIL_RESOURCE hCloneW = SentHandle(MilCmdWindowNodeCopyCompositorOwnedResources, hW);
    const HMIL_RESOURCE hCloneC = SentHandle(MilCmdWindowNodeCopyCompositorOwnedResources, hC);
    const HMIL_RESOURCE hCloneG = SentHandle(MilCmdWindowNodeCopyCompositorOwnedResources, hG);
    const HMIL_RESOURCE hCloneX = SentHandle(MilCmdWindowNodeCopyCompositorOwnedResources, Access::Node(pX));
    const HMIL_RESOURCE hCloneY = SentHandle(MilCmdWindowNodeCopyCompositorOwnedResources, Access::Node(pY));
    CHECK(hCloneW && hCloneC && hCloneG && hCloneX && hCloneY);
    CHECK(SentCommand({MilCmdVisualInsertChildAt, hCloneW, hCloneY, 0}));
    CHECK(SentCommand({MilCmdVisualInsertChildAt, hCloneW, hCloneX, 1}));
    CHECK(SentCommand({MilCmdVisualInsertChildAt, hCloneW, hCloneC, 2}));
    CHECK(SentCommand({MilCmdVisualInsertChildAt, hCloneC, hCloneG, 0}));
    CHECK(SentCommand({MilCmdVisualSetOffset, hCloneC}));
    CHECK(SentCommand({MilCmdVisualSetOffset, hCloneG}));
    CHECK(!SentCommand({MilCmdVisualSetOffset, hCloneW}));

    // G leaves the tree: its node lets go of C's.
    Fakes::Reset();
    Send(api, Ev(KindChildUnlink, c_hG, c_hC));
    CHECK(SentCommand({MilCmdVisualRemoveChild, hC, hG}));

    // X's last target: its node lets go of W's, and goes; udwm hears that W's content changed.
    const HMIL_RESOURCE hX = Access::Node(pX);
    CHECK(SUCCEEDED(SendTarget(api, c_uOpenDwmDestroyDCompTarget, c_hX, FALSE, nullptr, 16)));
    CHECK(SentCommand({MilCmdVisualRemoveChild, hW, hX}));
    CHECK(SentCommand({MilCmdWindowNodeDetach, hX}));
    CHECK_EQ(Access::Node(pX), 0u);
    CHECK(SentNotification("DXContentChange", c_hW));

    // C still holds its target: its node stays.
    CHECK(Access::Node(pC) == hC);

    api.Shutdown();
}

// D5a: OpenDWM's 0x4F000013 (10240's RegisterSharedThumbnailVisual) goes to the client with its fields and its handle, which the
// client takes; one of another size is refused, and nothing reaches the client.
TEST(Port10_SharedThumbnails)
{
    Fixture fixture;
    ResetForTest();
    Api api = GetApi();
    CompositionInfo info = {nullptr, c_hConnection, nullptr, nullptr};
    IDwmRedirectionManager *pManager = nullptr;
    CHECK(SUCCEEDED(api.Initialize(&info, &s_client, nullptr, &pManager)));
    api.SetClientChannel(c_pClientChannel);

    HANDLE hVisual = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    static FakeMessage s_message;
    auto send = [&](USHORT cb) {
        auto *p = reinterpret_cast<MILCMD_OPENDWM_REGISTERSHAREDTHUMBNAIL *>(
            s_message.Set(c_typeKernelDatagram, c_uOpenDwmRegisterSharedThumbnail, cb));
        p->Type = c_uOpenDwmRegisterSharedThumbnail;
        p->hwndDestination = H(0x20204);
        p->hwndSource = H(0x10220);
        p->fDesktop = FALSE;
        p->fNotify = TRUE;
        p->properties.dwFlags = DWM_TNP_RECTDESTINATION | DWM_TNP_VISIBLE;
        p->properties.rcDestination = {0, 0, 482, 192};
        p->properties.fVisible = TRUE;
        p->id.QuadPart = 0xB4C00000002;
        if (cb == sizeof(MILCMD_OPENDWM_REGISTERSHAREDTHUMBNAIL))
            p->hVisual = reinterpret_cast<UINT64>(hVisual);
        Fakes::Reset();
        return api.Dispatch(&s_message, static_cast<const _REMOTE_PORT_VIEW *>(reinterpret_cast<const void *>(8)));
    };
    CHECK(SUCCEEDED(send(sizeof(MILCMD_OPENDWM_REGISTERSHAREDTHUMBNAIL))));
    char szExpected[160];
    sprintf_s(szExpected, "client.RegisterSharedThumbnailVisual %p %p 0 1 0x9 482x192 0xB4C00000002", H(0x20204), H(0x10220));
    CHECK(strstr(Fakes::Text(), szExpected) != nullptr);
    CHECK(!IsOpen(hVisual));

    CHECK_EQ(send(81), HRESULT_FROM_WIN32(ERROR_BAD_LENGTH));
    CHECK(strstr(Fakes::Text(), "RegisterSharedThumbnailVisual") == nullptr);

    api.Shutdown();
}

// D5b: OpenDWM's 0x4F000015 (10240's RegisterSharedVirtualDesktopVisual) goes to the client with its window, its id and its
// handle, which the client takes; one of another size is refused, and nothing reaches the client.
TEST(Port10_SharedVirtualDesktops)
{
    Fixture fixture;
    ResetForTest();
    Api api = GetApi();
    CompositionInfo info = {nullptr, c_hConnection, nullptr, nullptr};
    IDwmRedirectionManager *pManager = nullptr;
    CHECK(SUCCEEDED(api.Initialize(&info, &s_client, nullptr, &pManager)));
    api.SetClientChannel(c_pClientChannel);

    HANDLE hVisual = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    static FakeMessage s_message;
    auto send = [&](USHORT cb) {
        auto *p = reinterpret_cast<MILCMD_OPENDWM_REGISTERSHAREDVIRTUALDESKTOP *>(
            s_message.Set(c_typeKernelDatagram, c_uOpenDwmRegisterSharedVirtualDesktop, cb));
        p->Type = c_uOpenDwmRegisterSharedVirtualDesktop;
        p->hwndDestination = H(0x30260);
        p->id.QuadPart = 0xB4C00000009;
        if (cb == sizeof(MILCMD_OPENDWM_REGISTERSHAREDVIRTUALDESKTOP))
            p->hVisual = reinterpret_cast<UINT64>(hVisual);
        Fakes::Reset();
        return api.Dispatch(&s_message, static_cast<const _REMOTE_PORT_VIEW *>(reinterpret_cast<const void *>(8)));
    };
    CHECK(SUCCEEDED(send(sizeof(MILCMD_OPENDWM_REGISTERSHAREDVIRTUALDESKTOP))));
    char szExpected[160];
    sprintf_s(szExpected, "client.RegisterSharedVirtualDesktopVisual %p 0xB4C00000009", H(0x30260));
    CHECK(strstr(Fakes::Text(), szExpected) != nullptr);
    CHECK(!IsOpen(hVisual));

    CHECK_EQ(send(20), HRESULT_FROM_WIN32(ERROR_BAD_LENGTH));
    CHECK(strstr(Fakes::Text(), "RegisterSharedVirtualDesktopVisual") == nullptr);

    api.Shutdown();
}

// ---- Windows 10 port (../../docs/win10-plan.md section 4, "Windowed DX content on 10240"): FlipEx swap chains ---------------------
//
// OpenDWM's 0x4F000019 (dwm.exe's translation of 10240's DxBindSwapChain) names a FlipEx swap chain's composition surface. As 10240's
// CWindowContext::DxBindSwapChain: Windows 7's flip-model steps (the window's DX content, which udwm hears of), then the surface on the
// window's node (WINDOWNODE_SETCOMPOSITIONSURFACE, with the handle, which dwmcore closes), committed. 0 unbinds; a window dwmredir does
// not know has its handle closed here.

namespace
{
    HRESULT SendBind(const Api &api, UINT hwnd, HANDLE hSurface, USHORT cb)
    {
        static FakeMessage s_message;
        BYTE *pData = s_message.Set(c_typeKernelDatagram, c_uOpenDwmDxBindCompositionSurface, cb);
        auto *pCommand = reinterpret_cast<MILCMD_OPENDWM_DXBINDCOMPOSITIONSURFACE *>(pData);
        pCommand->Type = c_uOpenDwmDxBindCompositionSurface;
        pCommand->hwnd = H(hwnd);
        if (cb >= sizeof(MILCMD_OPENDWM_DXBINDCOMPOSITIONSURFACE))
            pCommand->hSurface = reinterpret_cast<UINT64>(hSurface);
        Fakes::Reset();
        return api.Dispatch(&s_message, static_cast<const _REMOTE_PORT_VIEW *>(reinterpret_cast<const void *>(8)));
    }
}

TEST(Port10_DxBindCompositionSurface)
{
    Fixture fixture;
    ResetForTest();
    Api api = GetApi();
    IDwmWindow *pWindow = StartWithWindow(api);
    if (!pWindow)
        return;

    // A bind: the window's DX content, then the node's command with the handle, which stays open for dwmcore.
    HANDLE hSurface = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    CHECK(SUCCEEDED(SendBind(api, c_hW, hSurface, 20)));
    HMIL_RESOURCE hNode = CMilWindowContextTestAccess::Node(pWindow);
    CHECK(hNode != 0);
    const UINT64 uSurface = reinterpret_cast<UINT64>(hSurface);
    CHECK(SentCommand({MilCmdWindowNodeSetCompositionSurface, hNode, static_cast<UINT>(uSurface),
                       static_cast<UINT>(uSurface >> 32)}));
    CHECK(SentNotification("DXContentChange", c_hW));
    CHECK(strstr(Fakes::Text(), "Commit") != nullptr);
    CHECK(IsOpen(hSurface));
    CloseHandle(hSurface);

    // An unbind: the command with 0.
    CHECK(SUCCEEDED(SendBind(api, c_hW, nullptr, 20)));
    CHECK(SentCommand({MilCmdWindowNodeSetCompositionSurface, hNode, 0, 0}));

    // A window dwmredir does not know: the handle is closed here.
    HANDLE hStray = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    CHECK(SUCCEEDED(SendBind(api, c_hW2, hStray, 20)));     // win32k hears nothing
    CHECK(!IsOpen(hStray));

    // A wrong size is refused.
    CHECK_EQ(SendBind(api, c_hW, nullptr, 16), HRESULT_FROM_WIN32(ERROR_BAD_LENGTH));

    api.Shutdown();
}

// ---- Resizes on 19041 (docs/win10-19041-plan.md, 2026-12-23) --------------------------------------------------------------------------
//
// win32k holds a resized window's UpdateSprite back until its content is ready, and says so with a flag; for a window laid out
// together with its child (UWP) it says at the start of the step too. The child's messages are not held back.

namespace
{
    void SendUpdateSprite(const Api &api, UINT flags, const RECT &rc, UINT cxSurface)
    {
        static FakeMessage s_message;
        auto *p = reinterpret_cast<MILCMD_DWM_REDIRECTION_UPDATESPRITE *>(
            s_message.Set(c_typeKernelDatagram, 0x40000006, sizeof(MILCMD_DWM_REDIRECTION_UPDATESPRITE)));
        p->hSprite = S(c_hS);
        p->flags = flags;
        if (!(flags & OpenDwmSpriteFlags::SynchronizedLayout))      // that one is empty
        {
            p->fHasWindowInfo = 1;
            p->rcWindow = p->rcClient = rc;
            p->dwStyle = WS_POPUP | WS_VISIBLE;
            p->hLogicalSurface = 0x1234;
            p->cxSurface = cxSurface;
            p->cySurface = cxSurface;
        }
        Fakes::Reset();
        CHECK(SUCCEEDED(api.Dispatch(&s_message, static_cast<const _REMOTE_PORT_VIEW *>(reinterpret_cast<const void *>(8)))));
    }

    void SendChildMoveSize(const Api &api, UINT hwnd, const RECT &rc)
    {
        static FakeMessage s_message;
        auto *p = reinterpret_cast<MILCMD_DWM_REDIRECTION_NOTIFYCHILDMOVESIZE *>(
            s_message.Set(c_typeKernelDatagram, 0x40000014, sizeof(MILCMD_DWM_REDIRECTION_NOTIFYCHILDMOVESIZE)));
        p->hwnd = H(hwnd);
        p->rcWindow = p->rcClient = p->rcContent = rc;
        Fakes::Reset();
        CHECK(SUCCEEDED(api.Dispatch(&s_message, static_cast<const _REMOTE_PORT_VIEW *>(reinterpret_cast<const void *>(8)))));
    }

    bool SentBounds(HMIL_RESOURCE hNode, const RECT &rc)
    {
        return SentCommand({MilCmdWindowNodeSetBounds, hNode, (UINT)rc.left, (UINT)rc.top, (UINT)rc.right, (UINT)rc.bottom});
    }

    bool CreatedRegion(const RECT &rc)
    {
        char sz[80];
        sprintf_s(sz, "CreateRectRgn 0 0 %d %d", (int)(rc.right - rc.left), (int)(rc.bottom - rc.top));
        return strstr(Fakes::Text(), sz) != nullptr;
    }
}

// A new surface whose paint is in is taken whole at once; any other waits for its tokens, as on Windows 7.
TEST(Port19041_CompleteSurface)
{
    Fixture fixture;
    ResetForTest();
    Api api = GetApi();
    if (!StartWithWindow(api))
        return;
    const RECT rc = {10, 20, 310, 320};
    SendUpdateSprite(api, 0x13, rc, 300);
    CHECK(SentHandle(MilCmdGdiSpriteBitmapNotifyDirty, 6) == 0);
    SendUpdateSprite(api, 0x13 | OpenDwmSpriteFlags::SurfaceComplete, rc, 300);
    CHECK(SentHandle(MilCmdGdiSpriteBitmapNotifyDirty, 6) != 0);
    SendUpdateSprite(api, 0x03 | OpenDwmSpriteFlags::SurfaceComplete, rc, 300);     // no new surface
    CHECK(SentHandle(MilCmdGdiSpriteBitmapNotifyDirty, 6) == 0);
    api.Shutdown();
}

// A monochrome cursor's sprite (0x40) inverts what is below it, by the blend its build's win32k draws the image for.
TEST(Port10_InvertingCursor)
{
    Fixture fixture;
    ResetForTest();
    Api api = GetApi();
    IDwmWindow *pWindow = StartWithWindow(api);
    if (!pWindow)
        return;
    const HMIL_RESOURCE hNode = CMilWindowContextTestAccess::Node(pWindow);
    const RECT rc = {10, 20, 42, 52};
    const UINT rgBuilds[] = {Platform::c_buildWin7Sp1, Platform::c_build10240, Platform::c_build19041};
    for (UINT i = 0; i < ARRAYSIZE(rgBuilds); ++i)
    {
        Platform::SetOsBuildForTests(rgBuilds[i]);
        const UINT mode = i == 0 ? MilCompositingMode::DestInvert : MilCompositingMode::DCompDestinationInvert;
        SendUpdateSprite(api, 0x43, rc, 32);
        CHECK(SentCommand({MilCmdVisualSetRenderOptions, hNode, 0x20, 0, mode}));
        SendUpdateSprite(api, 0x03, rc, 32);
        CHECK(SentCommand({MilCmdVisualSetRenderOptions, hNode, 0x20, 0, MilCompositingMode::SourceOver}));
    }
    Platform::SetOsBuildForTests(Platform::c_buildWin7Sp1);
    api.Shutdown();
}

// Between the start of a synchronized resize and its UpdateSprite neither the window nor its child is placed or clipped; the
// UpdateSprite brings both together. The child's rectangle is its message's when the window has moved on since (the fake
// GetWindowRect gives another than the UpdateSprite's), and user32's otherwise.
TEST(Port19041_SynchronizedLayout)
{
    Fixture fixture;
    ResetForTest();
    Api api = GetApi();
    IDwmRedirectionManager *pManager = nullptr;
    IDwmWindow *pW = StartWithWindow(api, &pManager);
    if (!pW)
        return;
    s_windowState = WindowState::Alive;
    Send(api, EvCreate(c_hC, c_hW));
    Send(api, Ev(KindChildLink, c_hC, c_hW, 1));
    CHECK(SUCCEEDED(SendTarget(api, c_uOpenDwmCreateDCompTarget, c_hC, FALSE, nullptr, 24)));
    const HMIL_RESOURCE hC = CMilWindowContextTestAccess::Node(pManager->LookupWindow(H(c_hC)));
    CHECK(hC != 0);
    const RECT rcFirst = {10, 20, 510, 420}, rcFrame = {10, 20, 460, 420}, rcChild = {18, 28, 452, 412};
    SendUpdateSprite(api, 0x03, rcFirst, 0);

    auto isStill = [&] {
        RECT rc = {};
        pW->GetRect(&rc);
        CHECK(EqualRect(&rc, &rcFirst));
        CHECK(strstr(Fakes::Text(), "SendCommand ") == nullptr);
        CHECK(!AskedWindowRgnEx(0x13, 0x13));
        CHECK(!SentNotification("MoveSize", c_hW));
    };
    SendUpdateSprite(api, OpenDwmSpriteFlags::SynchronizedLayout, rcFrame, 0);
    isStill();
    SendChildMoveSize(api, c_hC, rcChild);
    isStill();

    SendUpdateSprite(api, 0x03 | OpenDwmSpriteFlags::SurfaceComplete, rcFrame, 0);
    RECT rc = {};
    pW->GetRect(&rc);
    CHECK(EqualRect(&rc, &rcFrame));
    CHECK(SentNotification("MoveSize", c_hW));
    CHECK(SentBounds(hC, rcChild));
    CHECK(CreatedRegion(rcChild));

    // The window is where its UpdateSprite says: the child is where user32 says.
    RECT rcLive = {}, rcLiveChild = {};
    ::GetWindowRect(H(c_hW), &rcLive);
    ::GetWindowRect(H(c_hC), &rcLiveChild);
    SendUpdateSprite(api, OpenDwmSpriteFlags::SynchronizedLayout, rcLive, 0);
    SendChildMoveSize(api, c_hC, rcFirst);
    CHECK(!SentBounds(hC, rcFirst));
    SendUpdateSprite(api, 0x03 | OpenDwmSpriteFlags::SurfaceComplete, rcLive, 0);
    CHECK(SentBounds(hC, rcLiveChild));

    // win32k never came back to it: after half a second the child follows user32 at its messages again, and any UpdateSprite
    // ends it.
    SendUpdateSprite(api, OpenDwmSpriteFlags::SynchronizedLayout, rcFrame, 0);
    Sleep(550);
    SendChildMoveSize(api, c_hC, rcChild);
    CHECK(SentBounds(hC, rcLiveChild));
    SendUpdateSprite(api, 0x03, rcFrame, 0);
    pW->GetRect(&rc);
    CHECK(EqualRect(&rc, &rcFrame));
    CHECK(SentCommand({MilCmdWindowNodeSetBounds, hC}));
    api.Shutdown();
}

// win32k reports the visible region of a target at every change (OpenDWM's 0x4F000027, from 19041's UpdateVisRgn), in window
// coordinates. The clip is made of the last one and win32k is not asked; it is where no region was reported (10240 sends
// none) or one came without its rectangles. A report is the clip's change, committed, also when nothing else is said.
TEST(Port19041_TargetRgnChange)
{
    Fixture fixture;
    ResetForTest();
    Api api = GetApi();
    if (!StartWithWindow(api))
        return;
    s_windowState = WindowState::Alive;
    auto report = [&](UINT hwnd, BOOL fTopmost, UINT cRects, USHORT cb) {
        static FakeMessage s_message;
        auto *p = reinterpret_cast<MILCMD_OPENDWM_TARGETRGNCHANGE *>(
            s_message.Set(c_typeKernelDatagram, c_uOpenDwmTargetRgnChange, cb));
        const RECT c_rg[] = {{8, 31, 192, 100}, {8, 100, 92, 192}};
        p->Type = c_uOpenDwmTargetRgnChange;
        p->hwnd = H(hwnd);
        p->fTopmost = fTopmost;
        p->cRects = cRects;
        if (cb == sizeof(*p) + sizeof(c_rg))
            memcpy(p + 1, c_rg, sizeof(c_rg));
        Fakes::Reset();
        return api.Dispatch(&s_message, static_cast<const _REMOTE_PORT_VIEW *>(reinterpret_cast<const void *>(8)));
    };
    auto asks = [] { return AskedWindowRgnEx(0x13, 0x13); };
    auto offsets = [](const char *psz) { return strstr(Fakes::Text(), psz) != nullptr; };
    auto show = [&] {
        Fakes::Reset();
        Send(api, Ev(KindShowSprite, c_hS, 0, 0, 1));
    };
    const USHORT cbTwo = sizeof(MILCMD_OPENDWM_TARGETRGNCHANGE) + 2 * sizeof(RECT);
    CHECK(SUCCEEDED(report(c_hW, TRUE, 2, cbTwo)));         // no target
    CHECK(!offsets("CreateRectRgn"));
    CHECK(SUCCEEDED(report(c_hW2, TRUE, 2, cbTwo)));        // no window
    CHECK(SUCCEEDED(SendTarget(api, c_uOpenDwmCreateDCompTarget, c_hW, TRUE, nullptr, 24)));
    show();
    CHECK(asks());

    // The region reported, moved to the client area's origin, which the window's move leaves and another frame does not.
    CHECK(SUCCEEDED(report(c_hW, TRUE, 2, cbTwo)));
    CHECK(!asks());
    CHECK(offsets("CreateRectRgnIndirect 8 31 192 100"));
    CHECK(offsets("CreateRectRgnIndirect 8 100 92 192"));
    CHECK(offsets("Commit"));
    auto update = [&](const RECT &rcWindow, const RECT &rcClient) {
        static FakeMessage s_message;
        auto *p = reinterpret_cast<MILCMD_DWM_REDIRECTION_UPDATESPRITE *>(
            s_message.Set(c_typeKernelDatagram, 0x40000006, sizeof(MILCMD_DWM_REDIRECTION_UPDATESPRITE)));
        p->hSprite = S(c_hS);
        p->flags = 0x03;
        p->fHasWindowInfo = 1;
        p->rcWindow = rcWindow;
        p->rcClient = rcClient;
        p->dwStyle = WS_POPUP | WS_VISIBLE;
        p->hLogicalSurface = 0x1234;
        CHECK(SUCCEEDED(api.Dispatch(&s_message, static_cast<const _REMOTE_PORT_VIEW *>(reinterpret_cast<const void *>(8)))));
        show();
        CHECK(!asks());
    };
    update({10, 20, 210, 220}, {18, 51, 202, 212});
    CHECK(offsets(" -8 -31"));
    update({500, 300, 700, 500}, {508, 331, 692, 492});
    CHECK(offsets(" -8 -31"));
    update({500, 300, 700, 500}, {504, 325, 696, 496});
    CHECK(offsets(" -4 -25"));

    // The other target's, which the window has not, changes nothing; a wrong size is refused.
    CHECK(SUCCEEDED(report(c_hW, FALSE, ~0u, 20)));
    show();
    CHECK(!asks());
    CHECK_EQ(report(c_hW, TRUE, 2, 20), HRESULT_FROM_WIN32(ERROR_BAD_LENGTH));
    CHECK_EQ(report(c_hW, TRUE, ~0u, 36), HRESULT_FROM_WIN32(ERROR_BAD_LENGTH));
    CHECK_EQ(report(c_hW, TRUE, 0, 16), HRESULT_FROM_WIN32(ERROR_BAD_LENGTH));

    // Without its rectangles, win32k is asked, until the next with them.
    CHECK(SUCCEEDED(report(c_hW, TRUE, ~0u, 20)));
    CHECK(asks());
    show();
    CHECK(asks());
    CHECK(SUCCEEDED(report(c_hW, TRUE, 0, 20)));            // empty
    CHECK(!asks());

    // A target made anew has none.
    CHECK(SUCCEEDED(SendTarget(api, c_uOpenDwmDestroyDCompTarget, c_hW, TRUE, nullptr, 16)));
    CHECK(SUCCEEDED(SendTarget(api, c_uOpenDwmCreateDCompTarget, c_hW, TRUE, nullptr, 24)));
    CHECK(asks());
    api.Shutdown();
}

// 19041+ win32k sends UpdateVisRgn type 1 (OpenDWM's 0x4F000027 with fTopmost == FALSE) for DX swap-chain windows as well
// as bottom DComp targets. DxCreateClip uses that reported region without calling GetDC/GetRandomRgn/ReleaseDC, and caches
// the last sent RGNDATA so unchanged clips do not recreate MIL resources or commit.
TEST(Port19041_DxReportedRgnAndClipCache)
{
    Fixture fixture;
    ResetForTest();

    static RECT s_rgnRect = {0, 0, 200, 150};
    auto rgnData = [](HRGN, DWORD cb, RGNDATA *pData) -> DWORD {
        const DWORD cbNeeded = sizeof(RGNDATAHEADER) + sizeof(RECT);
        if (!pData)
            return cbNeeded;
        memset(pData, 0, cb);
        pData->rdh.dwSize = sizeof(RGNDATAHEADER);
        pData->rdh.iType = RDH_RECTANGLES;
        pData->rdh.nCount = 1;
        pData->rdh.nRgnSize = sizeof(RECT);
        pData->rdh.rcBound = s_rgnRect;
        *reinterpret_cast<RECT *>(pData->Buffer) = s_rgnRect;
        return cbNeeded;
    };
    auto rgnBox = [](HRGN, RECT *prc) -> int {
        *prc = s_rgnRect;
        return IsRectEmpty(&s_rgnRect) ? NULLREGION : SIMPLEREGION;
    };
    auto getDcOk = [](HWND hwnd) -> HDC {
        Fakes::Add("GetDC %p", hwnd);
        return reinterpret_cast<HDC>(0xDC00);
    };
    auto getRandOk = [](HDC hdc, HRGN hrgn, INT i) -> int {
        Fakes::Add("GetRandomRgn %p %p %d", hdc, hrgn, i);
        return 1;
    };
    Fakes::Scoped scData("GDI32.dll", "GetRegionData", static_cast<DWORD(WINAPI *)(HRGN, DWORD, RGNDATA *)>(rgnData));
    Fakes::Scoped scBox("GDI32.dll", "GetRgnBox", static_cast<int(WINAPI *)(HRGN, RECT *)>(rgnBox));
    Fakes::Scoped scDc("USER32.dll", "GetDC", static_cast<HDC(WINAPI *)(HWND)>(getDcOk));
    Fakes::Scoped scRand("GDI32.dll", "GetRandomRgn", static_cast<int(WINAPI *)(HDC, HRGN, INT)>(getRandOk));

    Api api = GetApi();
    if (!StartWithWindow(api))
        return;
    s_windowState = WindowState::Alive;
    Send(api, EvCreate(c_hC, c_hW));
    Send(api, Ev(KindChildLink, c_hC, c_hW, 1));

    auto bindSurface = [&](UINT hwnd, HANDLE hSurface) {
        static FakeMessage s_message;
        auto *p = reinterpret_cast<MILCMD_OPENDWM_DXBINDCOMPOSITIONSURFACE *>(
            s_message.Set(c_typeKernelDatagram, c_uOpenDwmDxBindCompositionSurface,
                          sizeof(MILCMD_OPENDWM_DXBINDCOMPOSITIONSURFACE)));
        p->Type = c_uOpenDwmDxBindCompositionSurface;
        p->hwnd = H(hwnd);
        p->hSurface = reinterpret_cast<UINT64>(hSurface);
        Fakes::Reset();
        return api.Dispatch(&s_message, static_cast<const _REMOTE_PORT_VIEW *>(reinterpret_cast<const void *>(8)));
    };
    auto reportRgn = [&](UINT hwnd, BOOL fTopmost, UINT cRects, const RECT *prc) {
        static FakeMessage s_message;
        const USHORT cb = static_cast<USHORT>(sizeof(MILCMD_OPENDWM_TARGETRGNCHANGE) +
                                              (cRects == ~0u ? 0 : cRects * sizeof(RECT)));
        auto *p = reinterpret_cast<MILCMD_OPENDWM_TARGETRGNCHANGE *>(
            s_message.Set(c_typeKernelDatagram, c_uOpenDwmTargetRgnChange, cb));
        p->Type = c_uOpenDwmTargetRgnChange;
        p->hwnd = H(hwnd);
        p->fTopmost = fTopmost;
        p->cRects = cRects;
        if (cRects && cRects != ~0u && prc)
            memcpy(p + 1, prc, cRects * sizeof(RECT));
        Fakes::Reset();
        return api.Dispatch(&s_message, static_cast<const _REMOTE_PORT_VIEW *>(reinterpret_cast<const void *>(8)));
    };

    // Initial bind polls GetDC/GetRandomRgn because no 19041 VisRgn has arrived yet.
    HANDLE hSurf = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    CHECK(SUCCEEDED(bindSurface(c_hC, hSurf)));
    CHECK(strstr(Fakes::Text(), "GetDC ") != nullptr);
    CHECK(strstr(Fakes::Text(), "GetRandomRgn ") != nullptr);
    CloseHandle(hSurf);

    // Topmost (type 0) report on a DX-only child without a topmost DComp target is ignored.
    const RECT rcClip1 = {0, 0, 180, 140};
    s_rgnRect = rcClip1;
    CHECK(SUCCEEDED(reportRgn(c_hC, TRUE, 1, &rcClip1)));
    CHECK(strstr(Fakes::Text(), "SendCommand ") == nullptr);

    // Bottom/DX (type 1) report with a new clip updates m_hDxClip with zero GetDC/GetRandomRgn syscalls.
    CHECK(SUCCEEDED(reportRgn(c_hC, FALSE, 1, &rcClip1)));
    CHECK(strstr(Fakes::Text(), "GetDC ") == nullptr);
    CHECK(strstr(Fakes::Text(), "GetRandomRgn ") == nullptr);
    CHECK(SentCommand({MilCmdWindowNodeSetDxClip}));
    CHECK(strstr(Fakes::Text(), "Commit") != nullptr);

    // Repeating the identical clip hits the DX clip cache: no SetDxClip and no Commit.
    CHECK(SUCCEEDED(reportRgn(c_hC, FALSE, 1, &rcClip1)));
    CHECK(strstr(Fakes::Text(), "GetDC ") == nullptr);
    CHECK(!SentCommand({MilCmdWindowNodeSetDxClip}));
    CHECK(strstr(Fakes::Text(), "Commit") == nullptr);

    // A changed clip (e.g., sibling occlusion) updates m_hDxClip and commits without GetDC/GetRandomRgn.
    const RECT rcClip2 = {0, 0, 90, 140};
    s_rgnRect = rcClip2;
    CHECK(SUCCEEDED(reportRgn(c_hC, FALSE, 1, &rcClip2)));
    CHECK(strstr(Fakes::Text(), "GetDC ") == nullptr);
    CHECK(SentCommand({MilCmdWindowNodeSetDxClip}));
    CHECK(strstr(Fakes::Text(), "Commit") != nullptr);

    // A large region without rectangles (~0u) clears hrgnReported and falls back to GetDC/GetRandomRgn.
    s_rgnRect = {0, 0, 50, 50};
    CHECK(SUCCEEDED(reportRgn(c_hC, FALSE, ~0u, nullptr)));
    CHECK(strstr(Fakes::Text(), "GetDC ") != nullptr);
    CHECK(strstr(Fakes::Text(), "GetRandomRgn ") != nullptr);
    CHECK(SentCommand({MilCmdWindowNodeSetDxClip}));

    // Unbind clears the reported region cleanly.
    CHECK(SUCCEEDED(bindSurface(c_hC, nullptr)));
    api.Shutdown();
}

// Rigid top-level translation of a multi-child window with a DX child (like OBS):
// - On Win7/10240 (no pushed visrgns), ChildMoveSize for every child matches the top-level window's live rigid shift
//   and skips GetDC/GetRandomRgn; an on-screen move does 0 polls across all children + top-level UpdateSprite + top-level
//   ChildMoveSize, while an off-screen move polls once on top-level ChildMoveSize, and a sibling moving inside a stationary
//   top-level window still validates and polls.
// - On 19041+ (pushed visrgn present), both on-screen and off-screen rigid moves AND non-DX sibling moves do 0 GetDC/GetRandomRgn.
TEST(DxMove_RigidTranslationAndSiblingMove)
{
    Fixture fixture;
    ResetForTest();

    static RECT s_rcTopLive = {100, 100, 600, 500};
    static RECT s_rcChildLive = {150, 160, 450, 360};
    static RECT s_rgnRect = {0, 0, 300, 200};
    static int s_cGetDc = 0;

    auto getWinRect = [](HWND hwnd, RECT *prc) -> BOOL {
        Fakes::Add("GetWindowRect %p", hwnd);
        if (hwnd == H(c_hW))
            *prc = s_rcTopLive;
        else if (hwnd == H(c_hC))
            *prc = s_rcChildLive;
        else
            *prc = {110, 110, 210, 210};
        return TRUE;
    };
    auto getCliRect = [](HWND hwnd, RECT *prc) -> BOOL {
        if (hwnd == H(c_hW))
            *prc = {0, 0, s_rcTopLive.right - s_rcTopLive.left, s_rcTopLive.bottom - s_rcTopLive.top};
        else if (hwnd == H(c_hC))
            *prc = {0, 0, s_rcChildLive.right - s_rcChildLive.left, s_rcChildLive.bottom - s_rcChildLive.top};
        else
            *prc = {0, 0, 100, 100};
        return TRUE;
    };
    auto mapPts = [](HWND hwndFrom, HWND, POINT *ppt, UINT c) -> int {
        const RECT &rc = hwndFrom == H(c_hW) ? s_rcTopLive : s_rcChildLive;
        for (UINT i = 0; i < c; ++i)
        {
            ppt[i].x += rc.left;
            ppt[i].y += rc.top;
        }
        return 1;
    };
    auto getDcCount = [](HWND hwnd) -> HDC {
        ++s_cGetDc;
        Fakes::Add("GetDC %p", hwnd);
        return reinterpret_cast<HDC>(0xDC00);
    };
    auto getRandOk = [](HDC hdc, HRGN hrgn, INT i) -> int {
        Fakes::Add("GetRandomRgn %p %p %d", hdc, hrgn, i);
        return 1;
    };
    auto rgnData = [](HRGN, DWORD cb, RGNDATA *pData) -> DWORD {
        const DWORD cbNeeded = sizeof(RGNDATAHEADER) + sizeof(RECT);
        if (!pData)
            return cbNeeded;
        memset(pData, 0, cb);
        pData->rdh.dwSize = sizeof(RGNDATAHEADER);
        pData->rdh.iType = RDH_RECTANGLES;
        pData->rdh.nCount = 1;
        pData->rdh.nRgnSize = sizeof(RECT);
        pData->rdh.rcBound = s_rgnRect;
        *reinterpret_cast<RECT *>(pData->Buffer) = s_rgnRect;
        return cbNeeded;
    };
    auto rgnBox = [](HRGN, RECT *prc) -> int {
        *prc = s_rgnRect;
        return SIMPLEREGION;
    };
    auto sysMetrics = [](int idx) -> int {
        if (idx == SM_XVIRTUALSCREEN || idx == SM_YVIRTUALSCREEN)
            return 0;
        if (idx == SM_CXVIRTUALSCREEN)
            return 1920;
        if (idx == SM_CYVIRTUALSCREEN)
            return 1080;
        return 0;
    };

    Fakes::Scoped scWr("USER32.dll", "GetWindowRect", static_cast<BOOL(WINAPI *)(HWND, RECT *)>(getWinRect));
    Fakes::Scoped scCr("USER32.dll", "GetClientRect", static_cast<BOOL(WINAPI *)(HWND, RECT *)>(getCliRect));
    Fakes::Scoped scMp("USER32.dll", "MapWindowPoints", static_cast<int(WINAPI *)(HWND, HWND, POINT *, UINT)>(mapPts));
    Fakes::Scoped scDc("USER32.dll", "GetDC", static_cast<HDC(WINAPI *)(HWND)>(getDcCount));
    Fakes::Scoped scRand("GDI32.dll", "GetRandomRgn", static_cast<int(WINAPI *)(HDC, HRGN, INT)>(getRandOk));
    Fakes::Scoped scData("GDI32.dll", "GetRegionData", static_cast<DWORD(WINAPI *)(HRGN, DWORD, RGNDATA *)>(rgnData));
    Fakes::Scoped scBox("GDI32.dll", "GetRgnBox", static_cast<int(WINAPI *)(HRGN, RECT *)>(rgnBox));
    Fakes::Scoped scSm("USER32.dll", "GetSystemMetrics", static_cast<int(WINAPI *)(int)>(sysMetrics));

    Api api = GetApi();
    if (!StartWithWindow(api))
        return;
    s_windowState = WindowState::Alive;

    // Tree: W (top) -> Sib1, Sib2 (non-DX siblings) and G (container) -> C (DX child).
    const UINT c_hSib1 = c_hwndBase + 10, c_hSib2 = c_hwndBase + 12;
    Send(api, EvCreate(c_hSib1, c_hW));
    Send(api, Ev(KindChildLink, c_hSib1, c_hW, 1));
    Send(api, EvCreate(c_hSib2, c_hW));
    Send(api, Ev(KindChildLink, c_hSib2, c_hW, 1));
    Send(api, EvCreate(c_hG, c_hW));
    Send(api, Ev(KindChildLink, c_hG, c_hW, 1));
    Send(api, EvCreate(c_hC, c_hG));
    Send(api, Ev(KindChildLink, c_hC, c_hG, 1));

    // Initial placement for all windows, then bind a DX swap chain to C.
    RECT rcS1 = {110, 380, 250, 480}, rcS2 = {260, 380, 580, 480}, rcG = {140, 150, 460, 370};
    SendUpdateSprite(api, 0x03, s_rcTopLive, 0);
    SendChildMoveSize(api, c_hSib1, rcS1);
    SendChildMoveSize(api, c_hSib2, rcS2);
    SendChildMoveSize(api, c_hG, rcG);
    SendChildMoveSize(api, c_hC, s_rcChildLive);
    SendChildMoveSize(api, c_hW, s_rcTopLive);

    {
        static FakeMessage s_message;
        auto *p = reinterpret_cast<MILCMD_OPENDWM_DXBINDCOMPOSITIONSURFACE *>(
            s_message.Set(c_typeKernelDatagram, c_uOpenDwmDxBindCompositionSurface,
                          sizeof(MILCMD_OPENDWM_DXBINDCOMPOSITIONSURFACE)));
        p->Type = c_uOpenDwmDxBindCompositionSurface;
        p->hwnd = H(c_hC);
        HANDLE hSurf = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        p->hSurface = reinterpret_cast<UINT64>(hSurf);
        CHECK(SUCCEEDED(api.Dispatch(&s_message, static_cast<const _REMOTE_PORT_VIEW *>(reinterpret_cast<const void *>(8)))));
        CloseHandle(hSurf);
    }

    auto rigidMove = [&](int dx, int dy) {
        OffsetRect(&s_rcTopLive, dx, dy);
        OffsetRect(&s_rcChildLive, dx, dy);
        OffsetRect(&rcS1, dx, dy);
        OffsetRect(&rcS2, dx, dy);
        OffsetRect(&rcG, dx, dy);
        s_cGetDc = 0;
        // Real win32k order: every child's ChildMoveSize arrives before top-level UpdateSprite and top-level ChildMoveSize.
        SendChildMoveSize(api, c_hSib1, rcS1);
        SendChildMoveSize(api, c_hSib2, rcS2);
        SendChildMoveSize(api, c_hG, rcG);
        SendChildMoveSize(api, c_hC, s_rcChildLive);
        SendUpdateSprite(api, 0x03, s_rcTopLive, 0);
        SendChildMoveSize(api, c_hW, s_rcTopLive);
    };

    // 1. Win7/10240 path (no pushed visrgn): on-screen rigid move does ZERO GetDC polls.
    rigidMove(25, 15);
    CHECK_EQ(s_cGetDc, 0);
    rigidMove(30, -10);
    CHECK_EQ(s_cGetDc, 0);

    // 2. Win7/10240 path: moving partially off-screen (left < 0) polls GetDC exactly ONCE (at top-level ChildMoveSize),
    // not once per child, so off-screen SYSRGN clipping stays accurate.
    rigidMove(-200, 0);
    CHECK_EQ(s_cGetDc, 1);

    // Moving back strictly on-screen polls GetDC exactly ONCE to restore full unclipped SYSRGN.
    rigidMove(200, 0);
    CHECK_EQ(s_cGetDc, 1);

    // Next on-screen rigid move is back to ZERO polls.
    rigidMove(10, 10);
    CHECK_EQ(s_cGetDc, 0);

    // 3. Win7/10240 path: a sibling moving independently inside a stationary W still validates and polls GetDC.
    OffsetRect(&rcS1, 0, -50);
    s_cGetDc = 0;
    SendChildMoveSize(api, c_hSib1, rcS1);
    CHECK_EQ(s_cGetDc, 1);

    // 4. 19041+ path: once win32k pushes UpdateVisRgn type 1 for C, even off-screen rigid moves AND sibling moves
    // perform ZERO GetDC polls.
    {
        static FakeMessage s_message;
        const USHORT cb = sizeof(MILCMD_OPENDWM_TARGETRGNCHANGE) + sizeof(RECT);
        auto *p = reinterpret_cast<MILCMD_OPENDWM_TARGETRGNCHANGE *>(
            s_message.Set(c_typeKernelDatagram, c_uOpenDwmTargetRgnChange, cb));
        p->Type = c_uOpenDwmTargetRgnChange;
        p->hwnd = H(c_hC);
        p->fTopmost = FALSE;
        p->cRects = 1;
        *reinterpret_cast<RECT *>(p + 1) = s_rgnRect;
        CHECK(SUCCEEDED(api.Dispatch(&s_message, static_cast<const _REMOTE_PORT_VIEW *>(reinterpret_cast<const void *>(8)))));
    }
    rigidMove(-300, 0);
    CHECK_EQ(s_cGetDc, 0);
    rigidMove(300, 0);
    CHECK_EQ(s_cGetDc, 0);
    OffsetRect(&rcS1, 0, 50);
    s_cGetDc = 0;
    SendChildMoveSize(api, c_hSib1, rcS1);
    CHECK_EQ(s_cGetDc, 0);

    api.Shutdown();
}
