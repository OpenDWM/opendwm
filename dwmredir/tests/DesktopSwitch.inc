// Included at the end of WindowTests.cpp: it uses that file's fakes, fixture, events and fake client.
//
// ---- Windows 10 port (../docs/win10-plan.md section 6, "desktops"): OpenDWM's desktop switch ------------------------------------------
//
// Windows 7's dwmredir has no such message (its win32k composes one desktop at a time). Two
// desktop windows, a window with a visible sprite under each. Until a switch, both are visible, as on Windows 7. A switch hides the
// other desktop's window (IsVisible, and a ShowHide for each sprite whose answer changed), from the kernel as a sync request and from
// this process as a datagram; any other process is refused.

namespace
{
    const UINT c_hDesktopOther = c_hwndBase + 10;

    HRESULT SendDesktopSwitch(const Api &api, SHORT type, UINT hDesktop, DWORD dwProcess = c_dwThisProcess)
    {
        static FakeMessage s_message;
        const bool fKernel = type < 0;
        BYTE *pData = s_message.Set(type, c_uOpenDwmDesktopSwitch, fKernel ? 16 : 24);
        s_message.GetPortMessage()->ClientId.UniqueProcess = reinterpret_cast<HANDLE>((ULONG_PTR)dwProcess);
        auto *pCommand = reinterpret_cast<MILCMD_OPENDWM_DESKTOPSWITCH *>(fKernel ? pData : pData + 8);
        pCommand->Type = c_uOpenDwmDesktopSwitch;
        pCommand->hwndDesktop = H(hDesktop);
        Fakes::Reset();
        return api.Dispatch(&s_message, static_cast<const _REMOTE_PORT_VIEW *>(reinterpret_cast<const void *>(8)));
    }

    bool Told(const char *pszNotification, UINT h)
    {
        char sz[64];
        sprintf_s(sz, "client.%s %p ", pszNotification, H(h));
        return strstr(Fakes::Text(), sz) != nullptr;
    }
}

TEST(Port10_DesktopSwitch)
{
    Fixture fixture;
    ResetForTest();

    const SHORT c_typeKernelRequest = -32767;
    const Event c_rg[] = {
        EvCreate(c_hDesktop, 0), EvCreate(c_hDesktopOther, 0), EvCreate(c_hW), EvCreate(c_hW2, c_hDesktopOther),
        Ev(KindChildLink, c_hW, c_hDesktop, 1), Ev(KindChildLink, c_hW2, c_hDesktopOther, 1),
        Ev(KindCreateSprite, c_hS, c_hW, 0, 0, 0, 200, 200, 3),
        Ev(KindCreateSprite, c_hS2, c_hW2, 0, 0, 0, 200, 200, 3),
    };
    Api api = GetApi();
    CompositionInfo info = {nullptr, c_hConnection, nullptr, nullptr};
    IDwmRedirectionManager *pManager = nullptr;
    CHECK(SUCCEEDED(api.Initialize(&info, &s_client, nullptr, &pManager)));
    api.SetClientChannel(c_pClientChannel);
    for (const Event &event : c_rg)
        Send(api, event);
    IDwmWindow *pFirst = pManager->LookupWindow(H(c_hW));
    IDwmWindow *pOther = pManager->LookupWindow(H(c_hW2));
    CHECK(pFirst && pOther);
    if (!pFirst || !pOther)
        return;

    // No switch yet (and never on Windows 7): every desktop's windows are visible.
    CHECK(pFirst->IsVisible() && pOther->IsVisible());

    // The kernel's switch: the other desktop's window goes, the client composes its scene, then the flush.
    CHECK(SUCCEEDED(SendDesktopSwitch(api, c_typeKernelRequest, c_hDesktop)));
    CHECK(pFirst->IsVisible() && !pOther->IsVisible());
    CHECK(Told("ShowHide", c_hW2) && !Told("ShowHide", c_hW));
    CHECK(strstr(Fakes::Text(), "client.UpdateScene") != nullptr);

    // The same desktop again: nothing to tell.
    CHECK(SUCCEEDED(SendDesktopSwitch(api, c_typeKernelRequest, c_hDesktop)));
    CHECK(!Told("ShowHide", c_hW2) && !Told("ShowHide", c_hW));

    // The other desktop (the secure desktop coming up): the two change places.
    CHECK(SUCCEEDED(SendDesktopSwitch(api, c_typeKernelRequest, c_hDesktopOther)));
    CHECK(!pFirst->IsVisible() && pOther->IsVisible());
    CHECK(Told("ShowHide", c_hW2) && Told("ShowHide", c_hW));

    // A sprite shown on a desktop that is not: still not visible; hidden and shown again, it comes back with its desktop.
    Send(api, Ev(KindShowSprite, c_hS, 0, 0, 0));
    Send(api, Ev(KindShowSprite, c_hS, 0, 0, 1));
    CHECK(!pFirst->IsVisible());

    // A wrong size is refused, and changes nothing.
    {
        static FakeMessage s_message;
        s_message.Set(c_typeKernelRequest, c_uOpenDwmDesktopSwitch, 12);
        CHECK_EQ(api.Dispatch(&s_message, static_cast<const _REMOTE_PORT_VIEW *>(reinterpret_cast<const void *>(8))),
                 HRESULT_FROM_WIN32(ERROR_BAD_LENGTH));
        CHECK(!pFirst->IsVisible() && pOther->IsVisible());
    }

    // dwm.exe's own datagram (the desktop shown at start); another process may not.
    CHECK_EQ(SendDesktopSwitch(api, c_typeUserDatagram, c_hDesktop, c_dwThisProcess + 1), E_ACCESSDENIED);
    CHECK(!pFirst->IsVisible() && pOther->IsVisible());
    CHECK(SUCCEEDED(SendDesktopSwitch(api, c_typeUserDatagram, c_hDesktop)));
    CHECK(pFirst->IsVisible() && !pOther->IsVisible());

    // A restart begins with every desktop shown again.
    CHECK(SUCCEEDED(api.Shutdown()));
    CHECK(SUCCEEDED(api.Initialize(&info, &s_client, nullptr, &pManager)));
    api.SetClientChannel(c_pClientChannel);
    for (const Event &event : c_rg)
        Send(api, event);
    pFirst = pManager->LookupWindow(H(c_hW));
    pOther = pManager->LookupWindow(H(c_hW2));
    CHECK(pFirst && pOther && pFirst->IsVisible() && pOther->IsVisible());
    api.Shutdown();
}

// ---- Cloaked windows (RedirectionCommands.h, c_uOpenDwmAttributeCloaked): ours only ---------------------------------------------------
//
// Later builds keep shown windows that are cloaked. As on 10240, cloaking leaves IsVisible alone: the client hears CloakChange (OpenDWM's
// slot after Windows 7's) and reads IsCloaked.
TEST(Port10_Cloaked)
{
    Fixture fixture;
    ResetForTest();

    const Event c_rg[] = {
        EvCreate(c_hDesktop, 0), EvCreate(c_hW), EvCreate(c_hW2),
        Ev(KindChildLink, c_hW, c_hDesktop, 1), Ev(KindChildLink, c_hW2, c_hDesktop, 1),
        Ev(KindCreateSprite, c_hS, c_hW, 0, 0, 0, 200, 200, 3),
    };
    Api api = GetApi();
    CompositionInfo info = {nullptr, c_hConnection, nullptr, nullptr};
    IDwmRedirectionManager *pManager = nullptr;
    CHECK(SUCCEEDED(api.Initialize(&info, &s_client, nullptr, &pManager)));
    api.SetClientChannel(c_pClientChannel);
    for (const Event &event : c_rg)
        Send(api, event);
    IDwmWindow *pWindow = pManager->LookupWindow(H(c_hW));
    CHECK(pWindow != nullptr);
    if (!pWindow)
        return;
    auto setCloaked = [&](UINT h, UINT uValue, UINT cbValue) {
        static FakeMessage s_message;
        BYTE *pData = s_message.Set(c_typeKernelDatagram, 0x40000029, 24 + cbValue);
        *reinterpret_cast<HWND *>(pData + 8) = H(h);
        reinterpret_cast<UINT *>(pData)[4] = c_uOpenDwmAttributeCloaked;
        reinterpret_cast<UINT *>(pData)[5] = cbValue;
        reinterpret_cast<UINT *>(pData)[6] = uValue;
        Fakes::Reset();
        return api.Dispatch(&s_message, static_cast<const _REMOTE_PORT_VIEW *>(reinterpret_cast<const void *>(8)));
    };

    CHECK(pWindow->IsVisible() && !pWindow->IsCloaked());
    CHECK(SUCCEEDED(setCloaked(c_hW, 1, 4)));
    CHECK(pWindow->IsVisible() && pWindow->IsCloaked());
    CHECK(Told("CloakChange", c_hW) && !Told("ShowHide", c_hW));
    CHECK(SUCCEEDED(setCloaked(c_hW, 1, 4)));       // again: nothing to tell
    CHECK(!Told("CloakChange", c_hW));

    // Hidden and shown while cloaked: visibility is its own (ShowHide), the state stays. Uncloaked: told again.
    Send(api, Ev(KindShowSprite, c_hS, 0, 0, 0));
    CHECK(!pWindow->IsVisible() && pWindow->IsCloaked());
    Send(api, Ev(KindShowSprite, c_hS, 0, 0, 1));
    CHECK(pWindow->IsVisible() && pWindow->IsCloaked());
    CHECK(SUCCEEDED(setCloaked(c_hW, 0, 4)));
    CHECK(pWindow->IsVisible() && !pWindow->IsCloaked());
    CHECK(Told("CloakChange", c_hW));

    // A window without a sprite keeps the state and is told as well, as on 10240 (its client may know the window).
    CHECK(SUCCEEDED(setCloaked(c_hW2, 1, 4)));
    CHECK(Told("CloakChange", c_hW2));
    CHECK(pManager->LookupWindow(H(c_hW2))->IsCloaked());

    // A value that is not 4 bytes changes nothing, as for every attribute.
    setCloaked(c_hW, 1, 8);
    CHECK(!pWindow->IsCloaked());
    CHECK(!Told("CloakChange", c_hW));
    api.Shutdown();
}

// ---- The user's settings keys (src/platform/UserKeys.h): ours only -------------------------------------------------------------------
//
// dwmredir keeps the two keys winlogon hands the DWM. A reader gets a duplicate; a new pair, or none, closes the old one, and a
// duplicate taken before that still reads. With a key, DwmRegGetPreferenceDword reads it in HKEY_CURRENT_USER's place.
TEST(Port10_UserKeys)
{
    const WCHAR c_szKey[] = L"Software\\OpenDWM-test-redir";
    HKEY hkeyUser = nullptr, hKey = nullptr;
    CHECK(!DwmRedirectionManagerOpenUserKey(FALSE, &hKey) && !hKey);
    CHECK(!DwmRedirectionManagerOpenUserKey(TRUE, &hKey) && !hKey);

    CHECK_EQ(RegCreateKeyExW(HKEY_CURRENT_USER, c_szKey, 0, nullptr, 0, KEY_ALL_ACCESS, nullptr, &hkeyUser, nullptr), 0);
    DWORD dw = 0x5151, dwRead = 0, cb = sizeof(dwRead);
    RegSetValueExW(hkeyUser, L"OpenDwmTestValue", 0, REG_DWORD, reinterpret_cast<const BYTE *>(&dw), sizeof(dw));

    DwmRedirectionManagerSetUserKeys(hkeyUser, nullptr);   // dwmredir's from here on
    CHECK(DwmRedirectionManagerOpenUserKey(FALSE, &hKey) && hKey && hKey != hkeyUser);
    HKEY hkeyNone = nullptr;
    CHECK(!DwmRedirectionManagerOpenUserKey(TRUE, &hkeyNone) && !hkeyNone);
    CHECK_EQ(DwmRegGetPreferenceDword(L"OpenDwmTestValue", &dwRead), 0);
    CHECK_EQ(dwRead, 0x5151u);

    // Sign-out: the key is closed, and the duplicate a reader holds is still good.
    DwmRedirectionManagerSetUserKeys(nullptr, nullptr);
    CHECK(!DwmRedirectionManagerOpenUserKey(FALSE, &hkeyNone) && !hkeyNone);
    CHECK(RegQueryValueExW(hkeyUser, L"OpenDwmTestValue", nullptr, nullptr, nullptr, nullptr) != 0);    // closed
    dwRead = 0;
    CHECK_EQ(RegQueryValueExW(hKey, L"OpenDwmTestValue", nullptr, nullptr, reinterpret_cast<BYTE *>(&dwRead), &cb), 0);
    CHECK_EQ(dwRead, 0x5151u);
    RegCloseKey(hKey);
    CHECK(DwmRegGetPreferenceDword(L"OpenDwmTestValue", &dwRead) != 0);     // HKEY_CURRENT_USER's DWM key has none
    RegDeleteKeyW(HKEY_CURRENT_USER, c_szKey);
}
