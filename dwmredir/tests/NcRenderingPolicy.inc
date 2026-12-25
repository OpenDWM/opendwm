// Included at the end of WindowTests.cpp: it uses that file's fixture, events and fakes.
//
// ---- dwmredir.md section 11, item 16: a policy that overtakes the window's creation ------------------------------------------
//
// uxtheme asks win32k while the window is created whether the DWM draws its frame, and asks again only on
// WM_DWMNCRENDERINGCHANGED. A program that disables its glass frame right away changes win32k's answer before the DWM handles
// ChildCreate or ChildLink, so the DWM's own state never changes. The window must hear of it all the same, once.

namespace
{
    DWORD s_ncPolicy;       // win32k's policy for every window; its answer to IsNCRenderingEnabled follows it

    BOOL WINAPI FakeGetWindowCompositionInfoWithNcPolicy(HWND, void *pv)
    {
        WINDOW_COMPOSITION_INFO *pInfo = static_cast<WINDOW_COMPOSITION_INFO *>(pv);
        memset(pInfo, 0, sizeof(*pInfo));
        pInfo->ncRenderingPolicy = s_ncPolicy;
        return TRUE;
    }

    BOOL WINAPI FakeGetWindowCompositionAttributeWithNcPolicy(HWND, void *pv)
    {
        struct Data
        {
            DWORD dwAttribute;
            DWORD *pdwValue;
            DWORD cb;
        } *pData = static_cast<Data *>(pv);
        *pData->pdwValue = s_ncPolicy != DWMNCRP_DISABLED;
        return TRUE;
    }

    void SendNcPolicy(const Api &api, UINT h, UINT policy)
    {
        static FakeMessage s_message;
        BYTE *pData = s_message.Set(c_typeKernelDatagram, 0x40000029, 28);
        *reinterpret_cast<HWND *>(pData + 8) = H(h);
        reinterpret_cast<UINT *>(pData)[4] = 2;
        reinterpret_cast<UINT *>(pData)[5] = 4;
        reinterpret_cast<UINT *>(pData)[6] = policy;
        CHECK(SUCCEEDED(api.Dispatch(&s_message, static_cast<const _REMOTE_PORT_VIEW *>(reinterpret_cast<const void *>(8)))));
    }

    // How often the window was told this state since the fakes' last reset.
    UINT TimesTold(UINT h, UINT fEnabled)
    {
        char sz[64];
        sprintf_s(sz, "PostMessage %p 0x31F %u 0", H(h), fEnabled);
        UINT c = 0;
        for (const char *psz = Fakes::Text(); (psz = strstr(psz, sz)) != nullptr; psz++)
            c++;
        return c;
    }
}

TEST(Item16_NcPolicyOvertakesTheCreation)
{
    Fixture fixture;
    Fakes::Scoped info("USER32.dll", "GetWindowCompositionInfo", (void *)FakeGetWindowCompositionInfoWithNcPolicy);
    Fakes::Scoped attribute("USER32.dll", "GetWindowCompositionAttribute", (void *)FakeGetWindowCompositionAttributeWithNcPolicy);
    ResetForTest();
    s_ncPolicy = DWMNCRP_USEWINDOWSTYLE;

    Api api = GetApi();
    CompositionInfo compositionInfo = {nullptr, c_hConnection, nullptr, nullptr};
    IDwmRedirectionManager *pManager = nullptr;
    CHECK(SUCCEEDED(api.Initialize(&compositionInfo, &s_client, nullptr, &pManager)));
    api.SetClientChannel(c_pClientChannel);
    Send(api, EvCreate(c_hDesktop, 0));

    // In order: on at the link, off with the policy.
    Fakes::Reset();
    Send(api, EvCreate(c_hW));
    Send(api, Ev(KindChildLink, c_hW, c_hDesktop, 1));
    CHECK_EQ(TimesTold(c_hW, 1), 1u);
    s_ncPolicy = DWMNCRP_DISABLED;
    SendNcPolicy(api, c_hW, DWMNCRP_DISABLED);
    CHECK_EQ(TimesTold(c_hW, 0), 1u);

    // Before the link: the link finds the frame off already.
    s_ncPolicy = DWMNCRP_USEWINDOWSTYLE;
    Fakes::Reset();
    Send(api, EvCreate(c_hW2));
    s_ncPolicy = DWMNCRP_DISABLED;
    Send(api, Ev(KindChildLink, c_hW2, c_hDesktop, 1));
    SendNcPolicy(api, c_hW2, DWMNCRP_DISABLED);
    CHECK_EQ(TimesTold(c_hW2, 0), 1u);
    CHECK_EQ(TimesTold(c_hW2, 1), 0u);

    // Before the creation: the policy is stored already. A program that sets it again on each message is not answered again.
    Fakes::Reset();
    Send(api, EvCreate(c_hC));
    Send(api, Ev(KindChildLink, c_hC, c_hDesktop, 1));
    SendNcPolicy(api, c_hC, DWMNCRP_DISABLED);
    CHECK_EQ(TimesTold(c_hC, 0), 1u);
    SendNcPolicy(api, c_hC, DWMNCRP_DISABLED);
    CHECK_EQ(TimesTold(c_hC, 0), 1u);

    // Back to the default: the frame is the DWM's again.
    s_ncPolicy = DWMNCRP_USEWINDOWSTYLE;
    SendNcPolicy(api, c_hC, DWMNCRP_USEWINDOWSTYLE);
    CHECK_EQ(TimesTold(c_hC, 1), 1u);

    // A window without a frame has none to paint: nothing to tell.
    s_ncPolicy = DWMNCRP_DISABLED;
    Fakes::Reset();
    Send(api, Ev(KindChildCreate, c_hG, c_hDesktop, 0, WS_POPUP, 0, 0, 0, 200, 200));
    Send(api, Ev(KindChildLink, c_hG, c_hDesktop, 1));
    SendNcPolicy(api, c_hG, DWMNCRP_DISABLED);
    CHECK_EQ(TimesTold(c_hG, 0) + TimesTold(c_hG, 1), 0u);

    api.Shutdown();
}
