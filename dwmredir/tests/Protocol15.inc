// Included at the end of WindowTests.cpp, after BlurBehind.inc: it uses DesktopSwitch.inc's fixture and fakes.
//
// ---- PROTOCOL 1.5 (docs/dwmapi-stubs-plan.md sections 3.1, 3.4) ---------------------------------------------------------------
//
// OpenDWM's ChildCreate (0x4F000023, from 10240's through dwm.exe's translator) brings the window's ExStyle2, which udwm reads
// for the immersive bit; Windows 7's brings none. Our dwmapi's #143 (0x4F00001F) puts PARTITION_FORCERENDER on the manager's
// channel and commits it; the reply's HRESULT is the result.

namespace
{
    const SHORT c_cbEnableDDASupport = static_cast<SHORT>(8 + sizeof(MILCMD_OPENDWM_ENABLEDDASUPPORT));     // user header first

    HRESULT SendEnableDDASupport(const Api &api, FakeMessage *pMessage, SHORT cb = c_cbEnableDDASupport)
    {
        BYTE *pData = pMessage->Set(c_typeUserRequest, c_uOpenDwmEnableDDASupport, cb);
        reinterpret_cast<MILCMD_OPENDWM_ENABLEDDASUPPORT *>(pData + 8)->Type = c_uOpenDwmEnableDDASupport;
        Fakes::Reset();
        return api.Dispatch(pMessage, static_cast<const _REMOTE_PORT_VIEW *>(reinterpret_cast<const void *>(8)));
    }

    void SendChildCreateEx(const Api &api, UINT h, UINT hParent, DWORD dwExStyle2)
    {
        static FakeMessage s_message;
        auto *p = reinterpret_cast<MILCMD_OPENDWM_NOTIFYCHILDCREATE *>(
            s_message.Set(c_typeKernelDatagram, c_uOpenDwmChildCreate, sizeof(MILCMD_OPENDWM_NOTIFYCHILDCREATE)));
        p->create.hwnd = H(h);
        p->create.hwndParent = H(hParent);
        p->create.dwStyle = WS_CAPTION;
        p->create.rc = {0, 0, 200, 200};
        p->dwExStyle2 = dwExStyle2;
        CHECK(SUCCEEDED(api.Dispatch(&s_message, static_cast<const _REMOTE_PORT_VIEW *>(reinterpret_cast<const void *>(8)))));
    }
}

TEST(Protocol_15_ChildCreateExStyle2AndForceRender)
{
    Fixture fixture;
    ResetForTest();

    Api api = GetApi();
    CompositionInfo info = {nullptr, c_hConnection, nullptr, nullptr};
    IDwmRedirectionManager *pManager = nullptr;
    CHECK(SUCCEEDED(api.Initialize(&info, &s_client, nullptr, &pManager)));
    api.SetClientChannel(c_pClientChannel);
    Send(api, EvCreate(c_hDesktop, 0));
    Send(api, EvCreate(c_hW));
    SendChildCreateEx(api, c_hW2, c_hDesktop, 0x08600018);

    IDwmWindow *pWindow = pManager->LookupWindow(H(c_hW));
    IDwmWindow *pWindow2 = pManager->LookupWindow(H(c_hW2));
    CHECK(pWindow && pWindow2);
    if (pWindow && pWindow2)
    {
        CHECK_EQ(pWindow->GetExStyle2(), 0u);
        CHECK_EQ(pWindow2->GetExStyle2(), 0x08600018u);
    }

    // The force render: the command on the manager's channel, committed, and S_OK in a reply of 8 bytes.
    static FakeMessage s_message;
    CHECK_EQ(SendEnableDDASupport(api, &s_message), S_OK);
    char szExpected[64];
    sprintf_s(szExpected, "SendCommand %p 504F0000", static_cast<void *>(c_pOwnChannel));
    CHECK(strstr(Fakes::Text(), szExpected) != nullptr);
    sprintf_s(szExpected, "Commit %p", static_cast<void *>(c_pOwnChannel));
    CHECK(strstr(Fakes::Text(), szExpected) != nullptr);
    CHECK(strstr(Fakes::Text(), "SendCommand " "0000000011110000") == nullptr);
    PORT_MESSAGE *pMsg = s_message.GetPortMessage();
    CHECK_EQ(pMsg->DataLength, 8);
    CHECK_EQ(CommandOf(pMsg)->hr, S_OK);

    // A wrong size is refused, and nothing is sent.
    CHECK_EQ(SendEnableDDASupport(api, &s_message, c_cbEnableDDASupport + 4), HRESULT_FROM_WIN32(ERROR_BAD_LENGTH));
    CHECK(strstr(Fakes::Text(), "504F0000") == nullptr);

    api.Shutdown();
}
