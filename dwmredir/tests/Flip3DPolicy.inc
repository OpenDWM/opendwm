// Included at the end of WindowTests.cpp, after DesktopSwitch.inc: it uses that file's fakes, fixture, events, fake
// client and Told.
//
// ---- PROTOCOL 1.2 (docs/flip3d-policy-10240.md §8): the Flip3D policy property ---------------------------------------------------
//
// Windows 7's dwmredir reads no window property. Our dwmapi keeps DWMWA_FLIP3D_POLICY in one, on every build,
// and says when it changed (0x4F00001A). A real window of this process carries the property (user32's), under the fakes for everything
// else. The property comes before win32k's attribute unless it is the default; a context reads it when it is made and when told; on
// 10240, win32k's composition info has no Flip3D policy (its +8 is the accent).

#include "platform/Platform.h"

namespace
{
    const SHORT c_cbFlip3DPolicyChange = static_cast<SHORT>(8 + sizeof(MILCMD_OPENDWM_FLIP3DPOLICYCHANGE));     // user header first

    HRESULT SendFlip3DPolicyChange(const Api &api, HWND hwnd, SHORT cb = c_cbFlip3DPolicyChange)
    {
        static FakeMessage s_message;
        BYTE *pData = s_message.Set(c_typeUserDatagram, c_uOpenDwmFlip3DPolicyChange, cb);
        auto *pCommand = reinterpret_cast<MILCMD_OPENDWM_FLIP3DPOLICYCHANGE *>(pData + 8);
        pCommand->Type = c_uOpenDwmFlip3DPolicyChange;
        pCommand->hwnd = hwnd;
        Fakes::Reset();
        return api.Dispatch(&s_message, static_cast<const _REMOTE_PORT_VIEW *>(reinterpret_cast<const void *>(8)));
    }

    // What our dwmapi writes.
    void SetFlip3DPolicyProperty(HWND hwnd, FLIP3DRENDERPOLICY policy)
    {
        if (policy == FLIP3D_POLICY_DEFAULT)
            RemovePropW(hwnd, MAKEINTATOM(c_atomFlip3DPolicy));
        else
            SetPropW(hwnd, MAKEINTATOM(c_atomFlip3DPolicy), reinterpret_cast<HANDLE>(static_cast<ULONG_PTR>(policy)));
    }

    // win32k's Flip3D policy for the window, as the fake makes it up: Windows 7's form.
    FLIP3DRENDERPOLICY KernelFlip3DPolicy(HWND hwnd)
    {
        WINDOW_COMPOSITION_INFO info;
        FakeGetWindowCompositionInfo(hwnd, &info);
        return info.flip3dPolicy;
    }

    UINT U(HWND hwnd)
    {
        return static_cast<UINT>(reinterpret_cast<UINT_PTR>(hwnd));
    }
}

TEST(Protocol_12_Flip3DPolicy)
{
    Fixture fixture;
    ResetForTest();

    HWND hwnd = CreateWindowExW(0, L"STATIC", nullptr, WS_POPUP, 0, 0, 10, 10, nullptr, nullptr, nullptr, nullptr);
    HWND hwnd10240 = CreateWindowExW(0, L"STATIC", nullptr, WS_POPUP, 0, 0, 10, 10, nullptr, nullptr, nullptr, nullptr);
    CHECK(hwnd && hwnd10240);
    if (!hwnd || !hwnd10240)
        return;

    // win32k's policy for both windows: exclude below, so that each source shows.
    for (s_dwCompositionSeed = 0; KernelFlip3DPolicy(hwnd) != FLIP3D_POLICY_EXCLUDEBELOW ||
                                  KernelFlip3DPolicy(hwnd10240) != FLIP3D_POLICY_EXCLUDEBELOW;
         s_dwCompositionSeed += 1 << 6)
    {
    }

    // The property was written before the DWM learned of the window: the context reads it when it is made.
    SetFlip3DPolicyProperty(hwnd, FLIP3D_POLICY_EXCLUDEABOVE);
    const Event c_rg[] = {
        EvCreate(c_hDesktop, 0), EvCreate(U(hwnd)), Ev(KindChildLink, U(hwnd), c_hDesktop, 1),
        Ev(KindCreateSprite, c_hS, U(hwnd), 0, 0, 0, 200, 200, 3),
    };
    Api api = GetApi();
    CompositionInfo info = {nullptr, c_hConnection, nullptr, nullptr};
    IDwmRedirectionManager *pManager = nullptr;
    CHECK(SUCCEEDED(api.Initialize(&info, &s_client, nullptr, &pManager)));
    api.SetClientChannel(c_pClientChannel);
    for (const Event &event : c_rg)
        Send(api, event);
    IDwmWindow *pWindow = pManager->LookupWindow(hwnd);
    CHECK(pWindow != nullptr);
    if (pWindow)
    {
        CHECK_EQ(pWindow->GetFlip3DWindowPolicy(), FLIP3D_POLICY_EXCLUDEABOVE);

        // Gone: win32k's shows. The client hears of it and composes.
        SetFlip3DPolicyProperty(hwnd, FLIP3D_POLICY_DEFAULT);
        CHECK_EQ(SendFlip3DPolicyChange(api, hwnd), S_OK);
        CHECK_EQ(pWindow->GetFlip3DWindowPolicy(), FLIP3D_POLICY_EXCLUDEBELOW);
        CHECK(Told("Flip3DWindowPolicyChange", U(hwnd)));
        CHECK(strstr(Fakes::Text(), "client.UpdateScene") != nullptr);

        // Told again with nothing changed, or a property that gives the same policy: nothing to tell.
        CHECK_EQ(SendFlip3DPolicyChange(api, hwnd), S_OK);
        CHECK(!Told("Flip3DWindowPolicyChange", U(hwnd)));
        SetFlip3DPolicyProperty(hwnd, FLIP3D_POLICY_EXCLUDEBELOW);
        CHECK_EQ(SendFlip3DPolicyChange(api, hwnd), S_OK);
        CHECK(!Told("Flip3DWindowPolicyChange", U(hwnd)));

        // win32k's attribute (Windows' own dwmapi, Windows 7) changes under a property that is not the default: the property stays
        // ahead. Without the property, win32k's new value shows.
        SetFlip3DPolicyProperty(hwnd, FLIP3D_POLICY_EXCLUDEABOVE);
        CHECK_EQ(SendFlip3DPolicyChange(api, hwnd), S_OK);
        CHECK(Told("Flip3DWindowPolicyChange", U(hwnd)));
        {
            static FakeMessage s_message;
            BYTE *pData = s_message.Set(c_typeKernelDatagram, 0x40000029, 28);
            *reinterpret_cast<HWND *>(pData + 8) = hwnd;
            reinterpret_cast<UINT *>(pData)[4] = 8;
            reinterpret_cast<UINT *>(pData)[5] = 4;
            reinterpret_cast<UINT *>(pData)[6] = FLIP3D_POLICY_DEFAULT;
            CHECK(SUCCEEDED(api.Dispatch(&s_message, static_cast<const _REMOTE_PORT_VIEW *>(reinterpret_cast<const void *>(8)))));
        }
        CHECK_EQ(pWindow->GetFlip3DWindowPolicy(), FLIP3D_POLICY_EXCLUDEABOVE);
        SetFlip3DPolicyProperty(hwnd, FLIP3D_POLICY_DEFAULT);
        CHECK_EQ(SendFlip3DPolicyChange(api, hwnd), S_OK);
        CHECK_EQ(pWindow->GetFlip3DWindowPolicy(), FLIP3D_POLICY_DEFAULT);
        CHECK(Told("Flip3DWindowPolicyChange", U(hwnd)));
    }

    // A window the DWM does not know yet reads the property when it gets a context: nothing to do, nothing told.
    CHECK_EQ(SendFlip3DPolicyChange(api, hwnd10240), S_OK);
    CHECK(strstr(Fakes::Text(), "client.Flip3DWindowPolicyChange") == nullptr);

    // A wrong size is refused.
    CHECK_EQ(SendFlip3DPolicyChange(api, hwnd, c_cbFlip3DPolicyChange - 4), HRESULT_FROM_WIN32(ERROR_BAD_LENGTH));

    // 10240: win32k's +8 is the window's accent state (the fake writes 1 there), not a Flip3D policy. Only the property gives one.
    Platform::SetOsBuildForTests(Platform::c_build10240);
    Send(api, EvCreate(U(hwnd10240)));
    Platform::SetOsBuildForTests(Platform::c_buildWin7Sp1);
    Send(api, Ev(KindChildLink, U(hwnd10240), c_hDesktop, 1));
    IDwmWindow *pWindow10240 = pManager->LookupWindow(hwnd10240);
    CHECK(pWindow10240 != nullptr);
    if (pWindow10240)
    {
        CHECK_EQ(pWindow10240->GetFlip3DWindowPolicy(), FLIP3D_POLICY_DEFAULT);
        SetFlip3DPolicyProperty(hwnd10240, FLIP3D_POLICY_EXCLUDEABOVE);
        CHECK_EQ(SendFlip3DPolicyChange(api, hwnd10240), S_OK);
        CHECK_EQ(pWindow10240->GetFlip3DWindowPolicy(), FLIP3D_POLICY_EXCLUDEABOVE);
        CHECK(Told("Flip3DWindowPolicyChange", U(hwnd10240)));
    }

    api.Shutdown();
    DestroyWindow(hwnd);
    DestroyWindow(hwnd10240);
}
