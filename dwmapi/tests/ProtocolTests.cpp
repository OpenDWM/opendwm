// PROTOCOL: our client's half of the OpenDWM protocol handshake (docs/protocol.md), on real LPC against the fake DWM:
// the hello it sends, what the kernel brings back, and which DWMs it keeps a connection with. The original sends no
// hello, so there is nothing to compare: the differential tests see the original's form of the connect (FakeDwm.cpp).

#include <windows.h>
#include <string.h>

#include <stdio.h>

#include "CApiPortClient.h"
#include "Exports.h"
#include "FakeDwm.h"
#include "Fakes.h"
#include "Messages.h"
#include "Test.h"
#include "platform/Platform.h"
#include "protocol/OpenDwmProtocol.h"

namespace
{
    const HRESULT c_hrNoDwm = (HRESULT)0x80263001;     // DWM_E_COMPOSITIONDISABLED

    void ResetPortClient()
    {
        g_PortClient.~CApiPortClient();
        new (&g_PortClient) CApiPortClient(0);
    }

    // One request on g_PortClient, as every port API sends it.
    HRESULT Send()
    {
        BYTE rgb[16] = {};
        *reinterpret_cast<ULONG *>(rgb) = 0x40000100;
        LONG hrReply = 0x1111;
        return g_PortClient.SendRequest(rgb, sizeof(rgb), &hrReply, nullptr, 0);
    }

    // Both servers, a fresh client and hello record, quiet traces; the build is the one the test pretends.
    struct Scope
    {
        FakeDwm::Shims shims;
        bool fOk;

        explicit Scope(DWORD build)
        {
            Platform::SetOsBuildForTests(build);
            fOk = FakeDwm::StartBoth();
            FakeDwm::g_uxsms.m_fLog = FakeDwm::g_session.m_fLog = false;
            FakeDwm::ResetHello();
            ResetPortClient();
        }
        ~Scope()
        {
            ResetPortClient();
            FakeDwm::StopBoth();
            Platform::SetOsBuildForTests(Platform::c_buildWin7Sp1);
        }
    };

    OpenDwmProtocol::HELLO Hello(const BYTE *pb)
    {
        OpenDwmProtocol::HELLO hello;
        memcpy(&hello, pb, sizeof(hello));
        return hello;
    }
}

// Windows 7: the hello goes out after uxsms named the port, and the connection to our DWM stays.
TEST(Protocol_Win7_HelloAfterUxsms)
{
    Scope scope(Platform::c_buildWin7Sp1);
    if (!scope.fOk)
        return;
    CHECK_EQ(Send(), S_OK);
    CHECK_EQ(FakeDwm::g_session.m_cMessages, 1);
    CHECK_EQ(FakeDwm::g_uxsms.m_cConnects, 1);

    const FakeDwm::HelloRecord &record = FakeDwm::g_hello;
    CHECK_EQ(record.cSent, 1);
    CHECK_EQ(record.cbSent, 8u);
    OpenDwmProtocol::HELLO sent = Hello(record.rgbSent);
    CHECK_EQ(sent.dwMagic, OpenDwmProtocol::c_dwClientMagic);
    CHECK_EQ(sent.wMajor, 1);
    CHECK_EQ(sent.wMinor, OpenDwmProtocol::c_wMinor);
    CHECK(wcsstr(record.szPort, L"\\BaseNamedObjects\\DwmApiTest-session-") != nullptr);

    // Connected once: the next request uses the same connection.
    CHECK_EQ(Send(), S_OK);
    CHECK_EQ(record.cSent, 1);
}

// Our DWM answers over the hello, and the kernel brings the answer back to the client.
TEST(Protocol_OurDwmAnswers)
{
    Scope scope(Platform::c_buildWin7Sp1);
    if (!scope.fOk)
        return;
    FakeDwm::g_script.wAnswerMajor = 1;
    FakeDwm::g_script.wAnswerMinor = 0;
    CHECK_EQ(Send(), S_OK);
    CHECK_EQ(FakeDwm::g_session.m_cMessages, 1);
    CHECK_EQ(FakeDwm::g_hello.cbBack, 8u);
    OpenDwmProtocol::HELLO answer = Hello(FakeDwm::g_hello.rgbBack);
    CHECK_EQ(answer.dwMagic, OpenDwmProtocol::c_dwServerMagic);
    CHECK_EQ(answer.wMajor, 1);
    CHECK_EQ(answer.wMinor, 0);
}

// A DWM of ours that answers with a major we do not speak: the client closes the connection and sends nothing.
TEST(Protocol_OtherMajorIsNoDwm)
{
    Scope scope(Platform::c_buildWin7Sp1);
    if (!scope.fOk)
        return;
    FakeDwm::g_script.wAnswerMajor = 2;
    CHECK_EQ(Send(), c_hrNoDwm);
    CHECK_EQ(FakeDwm::g_session.m_cMessages, 0);
    CHECK(FakeDwm::g_session.WaitForDisconnects(1));
}

// Our DWM refuses a protocol it does not speak: no DWM for the client.
TEST(Protocol_RefusedConnection)
{
    Scope scope(Platform::c_buildWin7Sp1);
    if (!scope.fOk)
        return;
    FakeDwm::g_session.m_fRefuse = true;
    CHECK_EQ(Send(), c_hrNoDwm);
    CHECK_EQ(FakeDwm::g_session.m_cMessages, 0);
    FakeDwm::g_session.m_fRefuse = false;
}

// After Windows 7: no uxsms; the fixed name in this session's directory; our DWM keeps the connection.
TEST(Protocol_10240_FixedNameAndOurDwm)
{
    Scope scope(Platform::c_build10240);
    if (!scope.fOk)
        return;
    FakeDwm::g_script.wAnswerMajor = 1;
    CHECK_EQ(Send(), S_OK);
    CHECK_EQ(FakeDwm::g_session.m_cMessages, 1);
    CHECK_EQ(FakeDwm::g_uxsms.m_cConnects, 0);

    DWORD dwSession = 0;
    ProcessIdToSessionId(GetCurrentProcessId(), &dwSession);
    WCHAR szExpected[64];
    if (dwSession)
        swprintf_s(szExpected, L"\\Sessions\\%lu\\Windows\\DwmApiPort", dwSession);
    else
        wcscpy_s(szExpected, L"\\Windows\\DwmApiPort");
    CHECK(wcscmp(FakeDwm::g_hello.szPort, szExpected) == 0);
}

// A DWM that does not answer the hello is Windows' own, which our dwmapi never runs with: on every build, no connection
// and no request.
TEST(Protocol_NoAnswerIsNoDwm)
{
    static const DWORD c_rgBuilds[] = {Platform::c_buildWin7Sp1, Platform::c_build10240};
    for (DWORD build : c_rgBuilds)
    {
        Scope scope(build);
        if (!scope.fOk)
            return;
        FakeDwm::g_script.fAnswerHello = false;
        CHECK_EQ(Send(), c_hrNoDwm);
        CHECK_EQ(FakeDwm::g_session.m_cMessages, 0);
        CHECK_EQ(FakeDwm::g_hello.cSent, 1);
        CHECK(FakeDwm::g_session.WaitForDisconnects(1));
    }
}

// PROTOCOL 1.1 (docs/dcomp-plan.md D5a): 10240's DwmpQueryWindowThumbnailSourceSize goes out as OpenDWM's 0x4F000014 in
// 10240's layout (the window, the client-area flag, room for the size), on a connection of 1.1, and the reply's size
// comes back. A DWM of 1.0 is sent nothing, and the caller gets E_NOTIMPL, the size untouched.
TEST(Protocol_11_QueryWindowThumbnailSourceSize)
{
    Scope scope(Platform::c_build10240);
    if (!scope.fOk)
        return;
    FakeDwm::g_script.wAnswerMinor = 1;
    FakeDwm::g_session.m_fLog = true;
    Fakes::Reset();
    HWND hwnd = (HWND)(ULONG_PTR)0x12345678ABull;
    SIZE size = {7, 7};
    CHECK_EQ(DwmpQueryWindowThumbnailSourceSize(hwnd, TRUE, nullptr), E_INVALIDARG);
    CHECK_EQ(FakeDwm::g_session.m_cMessages, 0);
    CHECK_EQ(DwmpQueryWindowThumbnailSourceSize(hwnd, TRUE, &size), S_OK);
    CHECK_EQ(FakeDwm::g_session.m_cMessages, 1);
    CHECK(strstr(Fakes::Text(), "data=32 total=72 1400004F000000001400004FAB78563412000000010000000000000000000000") !=
          nullptr);
    CHECK_EQ(size.cx, -1);     // the fake's reply: the request's zero size, xored with 0xFF
    CHECK_EQ(size.cy, -1);

    ResetPortClient();
    FakeDwm::g_script.wAnswerMinor = 0;
    size = {7, 7};
    CHECK_EQ(DwmpQueryWindowThumbnailSourceSize(hwnd, FALSE, &size), E_NOTIMPL);
    CHECK_EQ(FakeDwm::g_session.m_cMessages, 1);
    CHECK_EQ(size.cx, 7);
}

// PROTOCOL 1.1 (docs/dcomp-plan.md D5b): 10240's DwmpUpdateSharedVirtualDesktopVisual goes out as OpenDWM's 0x4F000016
// in 10240's layout, from a client made for the call whose section holds the included windows, then the excluded ones.
// A DWM of 1.0 is sent nothing: E_NOTIMPL.
TEST(Protocol_11_UpdateSharedVirtualDesktopVisual)
{
    Scope scope(Platform::c_build10240);
    if (!scope.fOk)
        return;
    FakeDwm::g_script.wAnswerMinor = 1;
    FakeDwm::g_script.fRecordView = true;
    FakeDwm::g_session.m_fLog = true;
    Fakes::Reset();
    const HWND rgIncluded[1] = {(HWND)(ULONG_PTR)0x11223344};
    const HWND rgExcluded[1] = {(HWND)(ULONG_PTR)0x55667788};
    const RECT rcSource = {0, 0, 1718, 889};
    const SIZE size = {406, 210};
    CHECK_EQ(DwmpUpdateSharedVirtualDesktopVisual((HTHUMBNAIL)5, rgIncluded, 1, rgExcluded, 1, nullptr, &size),
             E_INVALIDARG);
    CHECK_EQ(DwmpUpdateSharedVirtualDesktopVisual((HTHUMBNAIL)5, nullptr, 1, rgExcluded, 1, &rcSource, &size),
             E_INVALIDARG);
    CHECK_EQ(DwmpUpdateSharedVirtualDesktopVisual((HTHUMBNAIL)5, rgIncluded, 1, rgExcluded, 1, &rcSource, &size), S_OK);
    CHECK_EQ(FakeDwm::g_session.m_cMessages, 1);
    const char *pszTrace = Fakes::Text();
    CHECK(strstr(pszTrace, " 44332211000000008877665500000000") != nullptr);
    // id 5 of this process, one window of each, the source rectangle, then 406.0 and 210.0 as doubles.
    char szExpected[160];
    DWORD dwPid = GetCurrentProcessId();
    sprintf_s(szExpected, "data=60 total=100 1600004F000000001600004F05000000%02X%02X%02X%02X0100000001000000"
              "0000000000000000B606000079030000", dwPid & 0xFF, (dwPid >> 8) & 0xFF, (dwPid >> 16) & 0xFF, dwPid >> 24);
    CHECK(strstr(pszTrace, szExpected) != nullptr);
    CHECK(strstr(pszTrace, "0000000000607940000000000040"   "6A40") != nullptr);

    FakeDwm::g_script.wAnswerMinor = 0;
    CHECK_EQ(DwmpUpdateSharedVirtualDesktopVisual((HTHUMBNAIL)5, rgIncluded, 1, rgExcluded, 1, &rcSource, &size),
             E_NOTIMPL);
    CHECK_EQ(FakeDwm::g_session.m_cMessages, 1);
}

// PROTOCOL 1.2: DWMWA_FLIP3D_POLICY, the same on every build. The policy goes to a property of the window
// (Messages.h, c_atomFlip3DPolicy), never to win32k, and OpenDWM's 0x4F00001A tells a DWM of 1.2 to read it again.
// Windows 7's results stay: any value is taken; no window, or one that is not top-level, is ERROR_INVALID_HANDLE; a null
// buffer or fewer than 4 bytes is E_INVALIDARG. A DWM of 1.1, or none, is sent nothing and the call still succeeds:
// the property is the state. Datagrams get no reply, so a request after them shows how many arrived (one port queue).
TEST(Protocol_12_Flip3DPolicy)
{
    static const DWORD c_rgBuilds[] = {Platform::c_buildWin7Sp1, Platform::c_build10240};
    for (DWORD build : c_rgBuilds)
    {
        Scope scope(build);
        if (!scope.fOk)
            return;
        HWND hwnd = CreateWindowExW(0, L"STATIC", nullptr, WS_POPUP, 0, 0, 10, 10, nullptr, nullptr, nullptr, nullptr);
        HWND hwndChild = CreateWindowExW(0, L"STATIC", nullptr, WS_CHILD, 0, 0, 5, 5, hwnd, nullptr, nullptr, nullptr);
        CHECK(hwnd && hwndChild);
        LPCWSTR pszProperty = MAKEINTATOM(c_atomFlip3DPolicy);
        FakeDwm::g_session.m_fLog = true;
        Fakes::Reset();

        DWORD rgdwPolicy[4] = {DWMFLIP3D_EXCLUDEABOVE};
        CHECK_EQ(DwmSetWindowAttribute(hwnd, DWMWA_FLIP3D_POLICY, rgdwPolicy, 4), S_OK);
        CHECK(GetPropW(hwnd, pszProperty) == (HANDLE)DWMFLIP3D_EXCLUDEABOVE);
        CHECK(FakeDwm::g_session.WaitForMessages(1));
        const BYTE *pb = reinterpret_cast<const BYTE *>(&hwnd);
        char szExpected[96];
        sprintf_s(szExpected, "datagram data=20 total=60 1A00004F000000001A00004F%02X%02X%02X%02X%02X%02X%02X%02X", pb[0],
                  pb[1], pb[2], pb[3], pb[4], pb[5], pb[6], pb[7]);
        CHECK(strstr(Fakes::Text(), szExpected) != nullptr);

        // The default removes the property, and the DWM is told again. Any value is taken, from a larger buffer too.
        rgdwPolicy[0] = DWMFLIP3D_DEFAULT;
        CHECK_EQ(DwmSetWindowAttribute(hwnd, DWMWA_FLIP3D_POLICY, rgdwPolicy, 4), S_OK);
        CHECK(GetPropW(hwnd, pszProperty) == nullptr);
        rgdwPolicy[0] = 7;
        CHECK_EQ(DwmSetWindowAttribute(hwnd, DWMWA_FLIP3D_POLICY, rgdwPolicy, sizeof(rgdwPolicy)), S_OK);
        CHECK(GetPropW(hwnd, pszProperty) == (HANDLE)7);

        // Refused before anything is written or sent.
        CHECK_EQ(DwmSetWindowAttribute(hwndChild, DWMWA_FLIP3D_POLICY, rgdwPolicy, 4), HRESULT_FROM_WIN32(ERROR_INVALID_HANDLE));
        CHECK_EQ(DwmSetWindowAttribute(nullptr, DWMWA_FLIP3D_POLICY, rgdwPolicy, 4), HRESULT_FROM_WIN32(ERROR_INVALID_HANDLE));
        CHECK_EQ(DwmSetWindowAttribute(hwnd, DWMWA_FLIP3D_POLICY, nullptr, 4), E_INVALIDARG);
        CHECK_EQ(DwmSetWindowAttribute(hwnd, DWMWA_FLIP3D_POLICY, rgdwPolicy, 3), E_INVALIDARG);
        CHECK(GetPropW(hwndChild, pszProperty) == nullptr);
        CHECK_EQ(Send(), S_OK);
        CHECK_EQ(FakeDwm::g_session.m_cMessages, 4);

        // A DWM of 1.1: the property only.
        ResetPortClient();
        FakeDwm::g_script.wAnswerMinor = 1;
        rgdwPolicy[0] = DWMFLIP3D_EXCLUDEBELOW;
        CHECK_EQ(DwmSetWindowAttribute(hwnd, DWMWA_FLIP3D_POLICY, rgdwPolicy, 4), S_OK);
        CHECK(GetPropW(hwnd, pszProperty) == (HANDLE)DWMFLIP3D_EXCLUDEBELOW);
        CHECK_EQ(Send(), S_OK);
        CHECK_EQ(FakeDwm::g_session.m_cMessages, 5);

        // No DWM: the property only.
        FakeDwm::g_session.Stop();
        ResetPortClient();
        rgdwPolicy[0] = DWMFLIP3D_EXCLUDEABOVE;
        CHECK_EQ(DwmSetWindowAttribute(hwnd, DWMWA_FLIP3D_POLICY, rgdwPolicy, 4), S_OK);
        CHECK(GetPropW(hwnd, pszProperty) == (HANDLE)DWMFLIP3D_EXCLUDEABOVE);

        DestroyWindow(hwnd);
    }
}

// PROTOCOL 1.3 (docs/accent-plan.md section 3, flag 0x200): 10240's DwmpUpdateAccentBlurRect goes out as OpenDWM's
// 0x4F00001B in 10240's layout (the window, the rectangle), on a connection of 1.3. As 10240's, the result is the send's.
// A null rectangle is E_INVALIDARG; a DWM of 1.2 is sent nothing, and the caller gets E_NOTIMPL.
TEST(Protocol_13_AccentBlurRect)
{
    Scope scope(Platform::c_build10240);
    if (!scope.fOk)
        return;
    FakeDwm::g_script.wAnswerMinor = 3;
    FakeDwm::g_session.m_fLog = true;
    Fakes::Reset();
    HWND hwnd = (HWND)(ULONG_PTR)0x12345678ABull;
    const RECT rc = {545, 48, 681, 190};
    CHECK_EQ(DwmpUpdateAccentBlurRect(hwnd, nullptr), E_INVALIDARG);
    CHECK_EQ(FakeDwm::g_session.m_cMessages, 0);
    CHECK_EQ(DwmpUpdateAccentBlurRect(hwnd, &rc), S_OK);
    CHECK_EQ(FakeDwm::g_session.m_cMessages, 1);
    CHECK(strstr(Fakes::Text(), "data=36 total=76 1B00004F000000001B00004FAB78563412000000"
                                "21020000" "30000000" "A9020000" "BE000000") != nullptr);

    ResetPortClient();
    FakeDwm::g_script.wAnswerMinor = 2;
    CHECK_EQ(DwmpUpdateAccentBlurRect(hwnd, &rc), E_NOTIMPL);
    CHECK_EQ(FakeDwm::g_session.m_cMessages, 1);
}

// PROTOCOL 1.4 (docs/dwmapi-stubs-plan.md section 3.2): 10240's transition storyboards. #148 goes out as OpenDWM's
// 0x4F00001C in 10240's layout (the storyboard, its GUID, the clock's GUID, the time), a request on a connection of 1.4;
// the result is the DWM's, and the clock comes back from the reply on success. #138 and #145 are #148 without a GUID or
// a clock. #140 goes out as 0x4F00001D (the storyboard), a datagram. A DWM of 1.3 is sent nothing: E_NOTIMPL.
TEST(Protocol_14_Transitions)
{
    Scope scope(Platform::c_build10240);
    if (!scope.fOk)
        return;
    FakeDwm::g_script.wAnswerMinor = 4;
    FakeDwm::g_session.m_fLog = true;
    Fakes::Reset();
    const GUID guid = {0x11223344, 0x5566, 0x7788, {0x99, 0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0xFF, 0x01}};
    GUID guidClock = {};
    CHECK_EQ(DwmpBeginTransitionRequestWithGUIDEx(86, &guid, &guidClock), S_OK);
    CHECK_EQ(FakeDwm::g_session.m_cMessages, 1);
    CHECK(strstr(Fakes::Text(), "request data=56 total=96 1C00004F000000001C00004F56000000"
                                "4433221166558877" "99AABBCCDDEEFF01"
                                "0000000000000000" "0000000000000000") != nullptr);
    const BYTE *pbClock = reinterpret_cast<const BYTE *>(&guidClock);
    for (UINT i = 0; i < sizeof(guidClock); ++i)
        CHECK_EQ(pbClock[i], 0xFF);     // the fake's answer: the request's bytes inverted

    CHECK_EQ(DwmpBeginTransitionRequest(5), S_OK);
    CHECK(strstr(Fakes::Text(), "request data=56 total=96 1C00004F000000001C00004F05000000"
                                "00000000000000000000000000000000") != nullptr);
    CHECK_EQ(DwmpEndTransitionRequest(86), S_OK);
    CHECK(FakeDwm::g_session.WaitForMessages(3));
    CHECK(strstr(Fakes::Text(), "datagram data=16 total=56 1D00004F000000001D00004F56000000") != nullptr);

    ResetPortClient();
    FakeDwm::g_script.wAnswerMinor = 3;
    CHECK_EQ(DwmpBeginTransitionRequestWithGUID(86, &guid), E_NOTIMPL);
    CHECK_EQ(DwmpEndTransitionRequest(86), E_NOTIMPL);
    CHECK_EQ(Send(), S_OK);
    CHECK_EQ(FakeDwm::g_session.m_cMessages, 4);
}

namespace
{
    // A cx by cy top-down 32-bpp DIB section, every pixel 0xAARRGGBB.
    HBITMAP MakeDib(LONG cx, LONG cy, DWORD dwPixel)
    {
        BITMAPINFO bmi = {};
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = cx;
        bmi.bmiHeader.biHeight = -cy;
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 32;
        void *pvBits = nullptr;
        HBITMAP hbm = CreateDIBSection(nullptr, &bmi, DIB_RGB_COLORS, &pvBits, nullptr, 0);
        if (hbm)
        {
            for (LONG i = 0; i < cx * cy; ++i)
                static_cast<DWORD *>(pvBits)[i] = dwPixel;
        }
        return hbm;
    }

    // The 8 bytes of a pointer-sized value as the trace prints them.
    void HexOf(ULONG_PTR value, char *psz, size_t cch)
    {
        sprintf_s(psz, cch, "%02X%02X%02X%02X%02X%02X%02X%02X", (UINT)(value & 0xFF), (UINT)((value >> 8) & 0xFF),
                  (UINT)((value >> 16) & 0xFF), (UINT)((value >> 24) & 0xFF), (UINT)((value >> 32) & 0xFF),
                  (UINT)((value >> 40) & 0xFF), (UINT)((value >> 48) & 0xFF), (UINT)(value >> 56));
    }

    HWND s_hwndFakeShell;
    HWND WINAPI FakeGetShellWindow()
    {
        return s_hwndFakeShell;
    }
}

// PROTOCOL 1.5 (docs/dwmapi-stubs-plan.md sections 3.2, 3.4): 10240's #143 and #144 go out as OpenDWM's 0x4F00001F and
// 0x4F000020 in 10240's layouts (#144 with the pixels in a section, its result the send's). #160 and #161 are the
// shell's only: from another process E_INVALIDARG, nothing sent. From the shell, #160 sends the colour alone as
// 0x4F000021, or the logo centred on a plate of the colour as Windows 7's 0x4000003E; #161 the window as the datagram
// 0x4F000022. A DWM of 1.4 is sent nothing: E_NOTIMPL.
TEST(Protocol_15_ShellRequests)
{
    Scope scope(Platform::c_build10240);
    if (!scope.fOk)
        return;
    FakeDwm::g_script.wAnswerMinor = 5;
    FakeDwm::g_script.fRecordView = true;
    FakeDwm::g_session.m_fLog = true;
    Fakes::Reset();

    CHECK_EQ(DwmpEnableDDASupport(), S_OK);
    CHECK(strstr(Fakes::Text(), "request data=12 total=52 1F00004F000000001F00004F") != nullptr);

    HWND hwnd = (HWND)(ULONG_PTR)0x12345678ABull;
    const RECT rc1 = {1, 2, 3, 4};
    const RECT rc2 = {5, 6, 7, 8};
    HBITMAP hbm = MakeDib(2, 2, 0x80112233);
    CHECK(hbm != nullptr);
    CHECK_EQ(DwmpTransitionBitmap(hwnd, nullptr, 0x16, &rc1, &rc2), E_INVALIDARG);
    CHECK_EQ(DwmpTransitionBitmap(hwnd, hbm, 0x16, nullptr, &rc2), E_INVALIDARG);
    CHECK_EQ(FakeDwm::g_session.m_cMessages, 1);
    CHECK_EQ(DwmpTransitionBitmap(hwnd, hbm, 0x16, &rc1, &rc2), S_OK);
    CHECK_EQ(FakeDwm::g_session.m_cMessages, 2);
    CHECK(strstr(Fakes::Text(), "request data=72 total=112 2000004F000000002000004FAB78563412000000" "16000000"
                                "01000000020000000300000004000000" "05000000060000000700000008000000"
                                "00000000000000000200000002000000") != nullptr);
    CHECK(strstr(Fakes::Text(), " 33221180332211803322118033221180") != nullptr);

    // Not the shell's process.
    HWND hwndOwn = CreateWindowExW(0, L"STATIC", L"", 0, 0, 0, 10, 10, nullptr, nullptr, nullptr, nullptr);
    CHECK(hwndOwn != nullptr);
    CHECK_EQ(DwmpSetImmersiveIconic(hwndOwn, nullptr, RGB(0x11, 0x22, 0x33), 0), E_INVALIDARG);
    CHECK_EQ(DwmpSetImmersiveIconicNotifyWindow(hwndOwn), E_INVALIDARG);
    CHECK_EQ(FakeDwm::g_session.m_cMessages, 2);
    {
        s_hwndFakeShell = hwndOwn;
        void *pfnOld = Fakes::SetOwnImport("GetShellWindow", reinterpret_cast<void *>(&FakeGetShellWindow));
        CHECK(pfnOld != nullptr);
        char szHwnd[17];
        HexOf((ULONG_PTR)hwndOwn, szHwnd, sizeof(szHwnd));
        char szExpected[200];

        CHECK_EQ(DwmpSetImmersiveIconic(nullptr, nullptr, RGB(0x11, 0x22, 0x33), 0), E_INVALIDARG);
        CHECK_EQ(DwmpSetImmersiveIconic(hwndOwn, nullptr, RGB(0x11, 0x22, 0x33), 0), S_OK);
        sprintf_s(szExpected, "request data=24 total=64 2100004F000000002100004F%s" "11223300", szHwnd);
        CHECK(strstr(Fakes::Text(), szExpected) != nullptr);

        // The 2 x 2 logo on a 4 x 4 plate: the first row is the colour.
        HBITMAP hbmLogo = MakeDib(2, 2, 0xFF445566);
        CHECK_EQ(DwmpSetImmersiveIconic(hwndOwn, hbmLogo, RGB(0x11, 0x22, 0x33), 0), S_OK);
        sprintf_s(szExpected, "request data=32 total=72 3E000040000000003E000040%s" "04000000" "04000000" "00000000",
                  szHwnd);
        CHECK(strstr(Fakes::Text(), szExpected) != nullptr);
        CHECK(strstr(Fakes::Text(), " 332211FF332211FF332211FF332211FF") != nullptr);
        // A wider plate: 6 + 2 each way.
        CHECK_EQ(DwmpSetImmersiveIconic(hwndOwn, hbmLogo, RGB(0x11, 0x22, 0x33), 6), S_OK);
        sprintf_s(szExpected, "3E000040000000003E000040%s" "08000000" "08000000", szHwnd);
        CHECK(strstr(Fakes::Text(), szExpected) != nullptr);
        DeleteObject(hbmLogo);

        CHECK_EQ(DwmpSetImmersiveIconicNotifyWindow(hwndOwn), S_OK);
        CHECK(FakeDwm::g_session.WaitForMessages(6));
        sprintf_s(szExpected, "datagram data=20 total=60 2200004F000000002200004F%s", szHwnd);
        CHECK(strstr(Fakes::Text(), szExpected) != nullptr);

        ResetPortClient();
        FakeDwm::g_script.wAnswerMinor = 4;
        CHECK_EQ(DwmpEnableDDASupport(), E_NOTIMPL);
        CHECK_EQ(DwmpTransitionBitmap(hwnd, hbm, 0x16, &rc1, &rc2), E_NOTIMPL);
        CHECK_EQ(DwmpSetImmersiveIconic(hwndOwn, nullptr, RGB(0x11, 0x22, 0x33), 0), E_NOTIMPL);
        CHECK_EQ(DwmpSetImmersiveIconicNotifyWindow(hwndOwn), E_NOTIMPL);
        CHECK_EQ(Send(), S_OK);
        CHECK_EQ(FakeDwm::g_session.m_cMessages, 7);

        Fakes::SetOwnImport("GetShellWindow", pfnOld);
    }
    DestroyWindow(hwndOwn);
    DeleteObject(hbm);
}
