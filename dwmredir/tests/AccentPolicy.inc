// Included at the end of WindowTests.cpp, after DesktopSwitch.inc: it uses that file's fakes, fixture, events, fake
// client and Told.
//
// ---- Windows 10 port (../../docs/accent-plan.md section 6, step 3): OpenDWM's accent policy attribute ---------------------------------
//
// Windows 7's dwmredir knows no such attribute, and its win32k has no accent. A set whose first 12 bytes
// change reaches the client (AccentPolicyChange, OpenDWM's slot) and the alpha rule: a window with an accent state keeps its alpha
// (no IgnoreAlpha), as on 10240. A window learns its policy from 10240's composition info when it gets a context; from Windows 7's,
// none. 19041-19045 as 10240 (their info has its layout).

#include "platform/Platform.h"

namespace
{
    HRESULT SendAccentPolicy(const Api &api, UINT h, const ACCENT_POLICY &policy, UINT cbValue = sizeof(ACCENT_POLICY))
    {
        static FakeMessage s_message;
        BYTE *pData = s_message.Set(c_typeKernelDatagram, 0x40000029, 24 + sizeof(ACCENT_POLICY));
        *reinterpret_cast<HWND *>(pData + 8) = H(h);
        reinterpret_cast<UINT *>(pData)[4] = c_uOpenDwmAttributeAccentPolicy;
        reinterpret_cast<UINT *>(pData)[5] = cbValue;
        memcpy(pData + 24, &policy, sizeof(policy));
        Fakes::Reset();
        return api.Dispatch(&s_message, static_cast<const _REMOTE_PORT_VIEW *>(reinterpret_cast<const void *>(8)));
    }

    bool IgnoresAlpha(IDwmWindow *pWindow)
    {
        MilSourceModification::FlagsEnum flags = MilSourceModification::None;
        DWORD dwColorKey = 0;
        pWindow->GetSourceModifications(&flags, &dwColorKey);
        return flags == MilSourceModification::IgnoreAlpha;
    }

    bool SamePolicy(const ACCENT_POLICY &a, const ACCENT_POLICY &b)
    {
        return memcmp(&a, &b, sizeof(a)) == 0;
    }

    // Every window's composition info with s_accentAtStart at +8. 24 bytes, Windows 7's size: on Windows 7 that is the Flip3D
    // policy and what follows, which our dwmredir reads no accent from; on 10240, the accent policy.
    ACCENT_POLICY s_accentAtStart;

    BOOL WINAPI FakeGetWindowCompositionInfoWithAccent(HWND hwnd, void *pv)
    {
        Fakes::Add("GetWindowCompositionInfo %p", hwnd);
        memset(pv, 0, 8);
        memcpy(static_cast<BYTE *>(pv) + 8, &s_accentAtStart, sizeof(s_accentAtStart));
        return TRUE;
    }
}

TEST(Port10_AccentPolicy)
{
    Fixture fixture;
    ResetForTest();

    const ACCENT_POLICY c_taskbar = {2, 0x13, 0xD9000000, 0};   // the taskbar's, transparency on (accent-plan section 4)
    const ACCENT_POLICY c_none = {};
    s_accentAtStart = c_taskbar;
    Fakes::Scoped info("USER32.dll", "GetWindowCompositionInfo", (void *)FakeGetWindowCompositionInfoWithAccent);

    const Event c_rg[] = {
        EvCreate(c_hDesktop, 0), EvCreate(c_hW), Ev(KindChildLink, c_hW, c_hDesktop, 1),
        Ev(KindCreateSprite, c_hS, c_hW, 0, 0, 0, 200, 200, 3), EvSurface(c_hS, 0),
    };
    Api api = GetApi();
    CompositionInfo compositionInfo = {nullptr, c_hConnection, nullptr, nullptr};
    IDwmRedirectionManager *pManager = nullptr;
    CHECK(SUCCEEDED(api.Initialize(&compositionInfo, &s_client, nullptr, &pManager)));
    api.SetClientChannel(c_pClientChannel);
    for (const Event &event : c_rg)
        Send(api, event);
    IDwmWindow *pWindow = pManager->LookupWindow(H(c_hW));
    CHECK(pWindow != nullptr);
    if (!pWindow)
        return;

    // Windows 7: the composition info has no accent. The surface's alpha is ignored (no per-pixel alpha, colour key or blur).
    CHECK(SamePolicy(pWindow->GetAccentPolicy(), c_none));
    CHECK(IgnoresAlpha(pWindow));

    // A set reaches the client, and the window's alpha counts. The client reads the new alpha rule (GDISurfaceChange): udwm's copy
    // of the surface, which Flip3D and snapshots draw, would otherwise ignore the alpha (accent-plan step 5).
    CHECK_EQ(SendAccentPolicy(api, c_hW, c_taskbar), S_OK);
    CHECK(Told("AccentPolicyChange", c_hW));
    CHECK(Told("GDISurfaceChange", c_hW));
    CHECK(SamePolicy(pWindow->GetAccentPolicy(), c_taskbar));
    CHECK(!IgnoresAlpha(pWindow));

    // The same first 12 bytes: nothing to tell, and the new animation id is not kept, as on 10240.
    ACCENT_POLICY animated = c_taskbar;
    animated.dwAnimationId = 7;
    CHECK_EQ(SendAccentPolicy(api, c_hW, animated), S_OK);
    CHECK(!Told("AccentPolicyChange", c_hW));
    CHECK(SamePolicy(pWindow->GetAccentPolicy(), c_taskbar));

    // Another colour is a change.
    ACCENT_POLICY red = c_taskbar;
    red.dwColor = 0x800000FF;
    CHECK_EQ(SendAccentPolicy(api, c_hW, red), S_OK);
    CHECK(Told("AccentPolicyChange", c_hW));
    CHECK(!Told("GDISurfaceChange", c_hW));
    CHECK(SamePolicy(pWindow->GetAccentPolicy(), red));
    CHECK(!IgnoresAlpha(pWindow));

    // A value that is not 16 bytes changes nothing, as a wrong size for any attribute.
    SendAccentPolicy(api, c_hW, c_taskbar, 4);
    CHECK(!Told("AccentPolicyChange", c_hW));
    CHECK(SamePolicy(pWindow->GetAccentPolicy(), red));

    // State 0 with flags (the Action Center's 0, 0x400): told and kept as sent; the alpha is ignored again. All zero: told, and
    // the window has no record left.
    const ACCENT_POLICY c_off = {0, 0x400, 0, 0};
    CHECK_EQ(SendAccentPolicy(api, c_hW, c_off), S_OK);
    CHECK(Told("AccentPolicyChange", c_hW));
    CHECK(SamePolicy(pWindow->GetAccentPolicy(), c_off));
    CHECK(IgnoresAlpha(pWindow));
    CHECK(Told("GDISurfaceChange", c_hW));
    CHECK_EQ(SendAccentPolicy(api, c_hW, c_none), S_OK);
    CHECK(Told("AccentPolicyChange", c_hW));
    CHECK(!Told("GDISurfaceChange", c_hW));
    CHECK(SamePolicy(pWindow->GetAccentPolicy(), c_none));
    CHECK(IgnoresAlpha(pWindow));

    // 10240: a window learns its policy when it gets a context (before its first accent message, or after a DWM restart), and its
    // surface keeps its alpha.
    Platform::SetOsBuildForTests(Platform::c_build10240);
    Send(api, EvCreate(c_hW2));
    Platform::SetOsBuildForTests(Platform::c_buildWin7Sp1);
    Send(api, Ev(KindChildLink, c_hW2, c_hDesktop, 1));
    Send(api, Ev(KindCreateSprite, c_hS2, c_hW2, 0, 0, 0, 200, 200, 3));
    Send(api, EvSurface(c_hS2, 0));
    IDwmWindow *pWindow2 = pManager->LookupWindow(H(c_hW2));
    CHECK(pWindow2 != nullptr);
    if (pWindow2)
    {
        CHECK(SamePolicy(pWindow2->GetAccentPolicy(), c_taskbar));
        CHECK(!IgnoresAlpha(pWindow2));
    }

    // 19041-19045 keep 10240's layout (docs/win10-19041-plan.md section 7, Q7); a build platform/Os.cpp lists no layout for
    // gives none.
    const UINT c_hW4 = c_hwndBase + 12, c_hW5 = c_hwndBase + 14;
    Platform::SetOsBuildForTests(19044);
    Send(api, EvCreate(c_hW4));
    Platform::SetOsBuildForTests(22000);
    Send(api, EvCreate(c_hW5));
    Platform::SetOsBuildForTests(Platform::c_buildWin7Sp1);
    Send(api, Ev(KindChildLink, c_hW4, c_hDesktop, 1));
    Send(api, Ev(KindChildLink, c_hW5, c_hDesktop, 1));
    IDwmWindow *pWindow4 = pManager->LookupWindow(H(c_hW4)), *pWindow5 = pManager->LookupWindow(H(c_hW5));
    CHECK(pWindow4 != nullptr && pWindow5 != nullptr);
    if (pWindow4 && pWindow5)
    {
        CHECK(SamePolicy(pWindow4->GetAccentPolicy(), c_taskbar));
        CHECK(SamePolicy(pWindow5->GetAccentPolicy(), c_none));
    }

    // A sprite's surface without alpha (bit 0 of the cached attributes: BGRX): an accent gives it a new pixel format, and the
    // recreated bitmap reaches the client (GDISurfaceChange), which would otherwise keep showing the old one in Flip3D and
    // snapshots (accent-plan step 5). Another colour keeps the format and the alpha rule: nothing to tell.
    const UINT c_hW3 = c_hwndBase + 10, c_hS3 = c_hspriteBase + 4;
    s_accentAtStart = c_none;
    Send(api, EvCreate(c_hW3));
    Send(api, Ev(KindChildLink, c_hW3, c_hDesktop, 1));
    Send(api, Ev(KindCreateSprite, c_hS3, c_hW3, 0, 0, 0, 200, 200, 3));
    Send(api, Ev(KindUpdateSprite, c_hS3, WS_CAPTION, 0x51, 0x10, 1, 0, 0, 200, 200, 3, 0x00202000 | 0xFF));
    CHECK_EQ(SendAccentPolicy(api, c_hW3, c_taskbar), S_OK);
    CHECK(Told("AccentPolicyChange", c_hW3));
    CHECK(Told("GDISurfaceChange", c_hW3));
    CHECK_EQ(SendAccentPolicy(api, c_hW3, red), S_OK);
    CHECK(Told("AccentPolicyChange", c_hW3));
    CHECK(!Told("GDISurfaceChange", c_hW3));

    api.Shutdown();
}
