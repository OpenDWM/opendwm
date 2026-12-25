// Displays, render targets, presentation. The display set comes from the machine's monitors and the desktop
// target presents to a real test window through a CStandardSwapChain. CDWMSwapChain only runs on the Windows 7 VM.

#include "Test.h"
#include "CBaseRenderTarget.h"
#include "CCaptureBitmap.h"
#include "CD3DDeviceLevel1.h"
#include "CD3DDeviceManager.h"
#include "CDesktopHWNDRenderTarget.h"
#include "CDesktopRenderTarget.h"
#include "CDisplay.h"
#include "CDisplayManager.h"
#include "CDisplayRegKey.h"
#include "CDisplaySet.h"
#include "CHwTextureRenderTarget.h"
#include "CMILFactory.h"
#include "CMetaRenderTarget.h"
#include "CStandardSwapChain.h"
#include "CSystemMemoryBitmap.h"
#include "IMILRenderTarget.h"
#include "CSlaveHWndRenderTarget.h"
#include "DeviceTestCommon.h"
#include "ServerHarness.h"

namespace
{
    const GUID c_guidKey = { 0x1a2b3c4d, 0x0808, 0x4808, { 8, 8, 8, 8, 8, 8, 8, 8 } };

    int CountDesktopMonitors()
    {
        int c = 0;
        DISPLAY_DEVICEW device = {};
        device.cb = sizeof(device);
        for (DWORD i = 0; EnumDisplayDevicesW(nullptr, i, &device, 0); i++)
        {
            if ((device.StateFlags & DISPLAY_DEVICE_ATTACHED_TO_DESKTOP) && !(device.StateFlags & DISPLAY_DEVICE_MIRRORING_DRIVER))
                c++;
        }
        return c;
    }

    struct TestWindow
    {
        HWND hwnd;
        TestWindow(int width, int height)
        {
            WNDCLASSW wc = {};
            wc.lpfnWndProc = DefWindowProcW;
            wc.hInstance = GetModuleHandleW(nullptr);
            wc.lpszClassName = L"dwmcoreDisplayTest";
            RegisterClassW(&wc);
            hwnd = CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, wc.lpszClassName, L"display test", WS_POPUP | WS_VISIBLE,
                                   32, 32, width, height, nullptr, nullptr, wc.hInstance, nullptr);
        }
        ~TestWindow() { DestroyWindow(hwnd); }
    };

    bool GetFactory(CMILFactory **ppFactory)
    {
        HRESULT hr = CMILFactory::Create(ppFactory);
        CHECK_EQ(hr, S_OK);
        return SUCCEEDED(hr);
    }

    // The pixel at (x, y) of a target, through a client bitmap.
    DWORD ReadPixel(IRenderTargetInternal *pTarget, int x, int y)
    {
        DWORD dwPixel = 0xDEADBEEF;
        CClientMemoryBitmap *pBitmap = new (WPF::g_pProcessHeap->Alloc(sizeof(CClientMemoryBitmap))) CClientMemoryBitmap();
        pBitmap->AddRef();
        CHECK_EQ(pBitmap->HrInit(1, 1, DXGI_FORMAT_B8G8R8A8_UNORM, true, ColorSpace_sRGB, 4, &dwPixel, 4), S_OK);
        RECT rc = { x, y, x + 1, y + 1 };
        CHECK_EQ(pTarget->GetBits(&rc, static_cast<IMILBitmap *>(pBitmap), 0, 0), S_OK);
        pBitmap->Release();
        return dwPixel;
    }

    // The original's line numbers of the checks that failed since mark.
    void PrintTraces(LONG mark)
    {
        LONG cTraces = g_nCurrentStackCaptureIndex - mark;
        if (cTraces > 12)
            cTraces = 12;
        printf("    trace:");
        for (LONG i = cTraces - 1; i >= 0; i--)
        {
            const StackCaptureFrame &frame = g_StackCaptureFrames[(g_nCurrentStackCaptureIndex - i) & 0xFF];
            printf(" 0x%08X@%u", static_cast<UINT>(frame.hr), frame.line);
        }
        puts("");
    }

    // The display set of the machine, or a note when this host has no way to make one.
    const CDisplaySet *GetSet()
    {
        CountDesktopMonitors();
        const CDisplaySet *pSet = nullptr;
        LONG mark = g_nCurrentStackCaptureIndex;
        HRESULT hr = g_DisplayManager.GetCurrentDisplaySet(&pSet);
        CHECK_EQ(hr, S_OK);
        if (FAILED(hr))
            PrintTraces(mark);
        return SUCCEEDED(hr) ? pSet : nullptr;
    }
}

TEST(Display_SetFromRealMonitors)
{
    int cExpected = CountDesktopMonitors();
    const CDisplaySet *pSet = GetSet();
    if (!pSet)
        return;
    printf("    %u displays (%d attached)\n", pSet->GetDisplayCount(), cExpected);
    CHECK_EQ(static_cast<int>(pSet->GetDisplayCount()), cExpected);
    for (UINT i = 0; i < pSet->GetDisplayCount(); i++)
    {
        const CDisplay *pDisplay = pSet->Display(i);
        const CMILSurfaceRect &rc = pDisplay->GetDisplayRect();
        printf("    %u: %ls (%d,%d)-(%d,%d) %ux%u @ %u/%u rotation %u\n", i, pDisplay->GetDeviceName(), rc.left, rc.top,
               rc.right, rc.bottom, pDisplay->GetMode().Width, pDisplay->GetMode().Height,
               pDisplay->GetMode().RefreshRate.Numerator, pDisplay->GetMode().RefreshRate.Denominator,
               pDisplay->GetRotation());
        CHECK(pDisplay->GetMonitor() != nullptr);
        CHECK(rc.right > rc.left && rc.bottom > rc.top);
        CHECK_EQ(pDisplay->GetIndex(), i);
        CHECK(pDisplay->GetDisplaySet() == pSet);
    }
    pSet->Release();
}

// A simulated mode change: ScheduleUpdate makes the current set stale, and the next update builds a new one with the
// same displays.
TEST(Display_ScheduleUpdateRebuildsDisplaySet)
{
    const CDisplaySet *pBefore = GetSet();
    if (!pBefore)
        return;

    CHECK(pBefore->IsUpToDate());
    g_DisplayManager.ScheduleUpdate();
    CHECK(!pBefore->IsUpToDate());

    bool fTierChanged = false;
    DisplayStateComparison::Enum comparison = DisplayStateComparison::Same;
    CHECK_EQ(g_DisplayManager.UpdateDisplayState(false, &fTierChanged, &comparison), S_OK);

    // Nothing really changed, so the new set was equivalent and the current one was brought up to date.
    const CDisplaySet *pAfter = GetSet();
    if (pAfter)
    {
        CHECK(pAfter->IsUpToDate());
        CHECK_EQ(pAfter->GetDisplayCount(), pBefore->GetDisplayCount());
        pAfter->Release();
    }
    pBefore->Release();
}

// A display change drops a window target's desktop target; the next frame's Ensure makes a new one.
TEST(Display_ChangeRebuildsWindowTarget)
{
    if (!LoadTestShaders())
        return;
    TestServer::Server server;
    if (!server.fReady)
        return;
    TestWindow window(160, 120);

    void *pv = WPF::g_pProcessHeap->AllocClear(sizeof(CSlaveHWndRenderTarget));
    CSlaveHWndRenderTarget *pTarget = new (pv) CSlaveHWndRenderTarget(server.pComposition);
    pTarget->AddRef();

    MILCMD_HWNDTARGET_CREATE cmd = {};
    cmd.hwnd = reinterpret_cast<UINT64>(window.hwnd);
    cmd.flags = 0x08;
    cmd.clearColor.a = 1.0f;
    pTarget->ProcessCreate(nullptr, &cmd);

    DXGI_FORMAT format = DXGI_FORMAT_UNKNOWN;
    CHECK_EQ(pTarget->GetPixelFormat(&format), S_OK);
    CHECK(format != DXGI_FORMAT_UNKNOWN);
    CHECK(pTarget->m_pDesktopRT != nullptr);
    IMILRenderTargetHWND *pFirst = pTarget->m_pDesktopRT;

    CHECK_EQ(pTarget->NotifyInvalidDisplaySet(), S_OK);
    CHECK(pTarget->m_pDesktopRT == nullptr);
    CHECK(pTarget->m_pRenderInterface == nullptr);

    CHECK_EQ(pTarget->GetPixelFormat(&format), S_OK);
    CHECK(pTarget->m_pDesktopRT != nullptr);
    UNREFERENCED_PARAMETER(pFirst);

    IRenderTargetInternal *pInternal = nullptr;
    CHECK_EQ(pTarget->GetRenderInterface(false, &pInternal), S_OK);
    if (pInternal)
        pInternal->Release();
    pTarget->Release();
}

// The exit criterion: a CDesktopHWNDRenderTarget on a test window presents frames through a CStandardSwapChain.
TEST(Display_DesktopHWNDTargetPresents)
{
    const int c_width = 256, c_height = 128;
    if (!LoadTestShaders())
        return;

    CMILFactory *pFactory = nullptr;
    if (!GetFactory(&pFactory))
        return;
    TestWindow window(c_width, c_height);

    IMILRenderTargetHWND *pTarget = nullptr;
    HRESULT hr = pFactory->CreateDesktopRenderTarget(c_guidKey, window.hwnd, MilWindowLayerType::NotLayered, 0x08, &pTarget);
    CHECK_EQ(hr, S_OK);
    if (SUCCEEDED(hr))
    {
        MilRectF rc = { 32.0f, 32.0f, 32.0f + c_width, 32.0f + c_height };
        CHECK_EQ(pTarget->SetPosition(&rc), S_OK);
        D3DCOLORVALUE colorKey = {};
        CHECK_EQ(pTarget->UpdatePresentProperties(0, 1.0f, colorKey), S_OK);

        MilRectF rcBounds;
        pTarget->GetBounds(&rcBounds);
        CHECK_EQ(rcBounds.right - rcBounds.left, static_cast<float>(c_width));

        IRenderTargetInternal *pInternal = nullptr;
        CHECK_EQ(pTarget->QueryInterface(IID_IRenderTargetInternal, reinterpret_cast<void **>(&pInternal)), S_OK);

        // Colour bars over a few frames: each is cleared, read back from the back buffer and presented.
        static const D3DCOLORVALUE s_rgColors[] = {
            { 1.0f, 0.0f, 0.0f, 1.0f }, { 0.0f, 1.0f, 0.0f, 1.0f }, { 0.0f, 0.0f, 1.0f, 1.0f },
        };
        static const DWORD s_rgExpected[] = { 0xFFFF0000, 0xFF00FF00, 0xFF0000FF };
        for (int frame = 0; frame < 6 && pInternal; frame++)
        {
            CHECK_EQ(pTarget->Clear(&s_rgColors[frame % 3], nullptr), S_OK);
            CHECK_EQ(ReadPixel(pInternal, 8, 8), s_rgExpected[frame % 3]);
            CHECK_EQ(pTarget->Invalidate(nullptr), S_OK);
            hr = pTarget->Present(nullptr);
            CHECK(SUCCEEDED(hr));
        }

        UINT cDisplays = 0;
        CHECK_EQ(pTarget->GetNumberOfDisplays(&cDisplays), S_OK);
        CHECK_EQ(cDisplays, 1u);
        if (pInternal)
            pInternal->Release();
        pTarget->Release();
    }
    pFactory->Release();
}

TEST(Display_MoveAcrossResizeRebuildsSwapChain)
{
    if (!LoadTestShaders())
        return;
    CMILFactory *pFactory = nullptr;
    if (!GetFactory(&pFactory))
        return;
    TestWindow window(200, 100);
    IMILRenderTargetHWND *pTarget = nullptr;
    HRESULT hr = pFactory->CreateDesktopRenderTarget(c_guidKey, window.hwnd, MilWindowLayerType::NotLayered, 0x08, &pTarget);
    CHECK_EQ(hr, S_OK);
    if (SUCCEEDED(hr))
    {
        MilRectF rc = { 32.0f, 32.0f, 232.0f, 132.0f };
        CHECK_EQ(pTarget->SetPosition(&rc), S_OK);
        D3DCOLORVALUE red = { 1.0f, 0.0f, 0.0f, 1.0f };
        CHECK_EQ(pTarget->Clear(&red, nullptr), S_OK);
        CHECK(SUCCEEDED(pTarget->Present(nullptr)));

        SetWindowPos(window.hwnd, nullptr, 32, 32, 320, 160, SWP_NOZORDER | SWP_NOACTIVATE);
        rc.right = 352.0f;
        rc.bottom = 192.0f;
        CHECK_EQ(pTarget->SetPosition(&rc), S_OK);
        MilRectF rcBounds;
        pTarget->GetBounds(&rcBounds);
        CHECK_EQ(rcBounds.right - rcBounds.left, 320.0f);
        CHECK_EQ(pTarget->Clear(&red, nullptr), S_OK);
        CHECK(SUCCEEDED(pTarget->Present(nullptr)));
        pTarget->Release();
    }
    pFactory->Release();
}

// An intermediate on a device: clear, a layer that keeps what was under it, and the bits back.
TEST(Display_TextureTargetClearAndLayer)
{
    WarpTestDevice warp;
    if (!warp.Create())
        return;
    warp.pDevice->Enter();
    DXGI_FORMAT format = DXGI_FORMAT_B8G8R8A8_UNORM;
    CHwTextureRenderTarget *pTarget = nullptr;
    HRESULT hr = CHwTextureRenderTarget::Create(64, 64, warp.pDevice, DisplayId::None, &format, true, ColorSpace_sRGB,
                                                nullptr, &pTarget);
    CHECK_EQ(hr, S_OK);
    if (SUCCEEDED(hr))
    {
        DXGI_FORMAT formatOut = DXGI_FORMAT_UNKNOWN;
        CHECK_EQ(static_cast<IMILRenderTarget *>(static_cast<CHwSurfaceRenderTarget *>(pTarget))->GetPixelFormat(&formatOut), S_OK);
        CHECK_EQ(formatOut, DXGI_FORMAT_B8G8R8A8_UNORM);
        D3DCOLORVALUE blue = { 0.0f, 0.0f, 1.0f, 1.0f };
        CHwSurfaceRenderTarget *pSurface = pTarget;
        CHECK_EQ(pSurface->Clear(&blue, nullptr), S_OK);
        CHECK_EQ(ReadPixel(pSurface, 4, 4), 0xFF0000FFu);

        MilRectF rc = { 0.0f, 0.0f, 32.0f, 32.0f };
        CHECK_EQ(pSurface->BeginLayer(rc, nullptr, nullptr, 0.5f, nullptr, 0), S_OK);
        D3DCOLORVALUE red = { 1.0f, 0.0f, 0.0f, 1.0f };
        CHECK_EQ(pSurface->Clear(&red, nullptr), S_OK);
        CHECK_EQ(pSurface->EndLayer(), S_OK);
        DWORD dwBlended = ReadPixel(pSurface, 4, 4);
        printf("    after the half-opaque layer: 0x%08X\n", dwBlended);
        // Half red, half blue, and still opaque: the layer's restore keeps the alpha its content left (the original's
        // left 0.5 * 0.5 + 1 * 0.5, CHwSurfaceRenderTarget::EndLayerInternal).
        CHECK_EQ(dwBlended >> 24, 0xFFu);
        CHECK(((dwBlended >> 16) & 0xFF) >= 0x7E && ((dwBlended >> 16) & 0xFF) <= 0x81);
        CHECK(((dwBlended >> 0) & 0xFF) >= 0x7E && ((dwBlended >> 0) & 0xFF) <= 0x81);
        CHECK_EQ(ReadPixel(pSurface, 40, 40), 0xFF0000FFu);
        static_cast<CMILCOMBase *>(pTarget)->InternalRelease();
    }
    warp.pDevice->Leave();
}

// The capture section of an unrotated and a rotated monitor.
TEST(Display_CaptureBitmapRects)
{
    MilPointAndSizeL rect = { 10, 20, 100, 50 };
    MonitorRotationData rotation = { 1, 1000, 800 };
    {
        CCaptureBitmap capture(&rect, DXGI_FORMAT_B8G8R8A8_UNORM, &rotation);
        CHECK_EQ(capture.Init(), S_OK);
        CHECK_EQ(capture.GetSectionSize(), 100u * 4u * 50u);
        CMilRectF rcBounds, rcRender;
        rcBounds.left = 0; rcBounds.top = 0; rcBounds.right = 1000; rcBounds.bottom = 800;
        CHECK_EQ(capture.GetRenderRect(FALSE, &rcBounds, &rcRender), S_OK);
        CHECK_EQ(rcRender.left, 10.0f);
        CHECK_EQ(rcRender.bottom, 70.0f);
        CHECK_EQ(capture.GetRenderRect(TRUE, &rcBounds, &rcRender), S_OK);
        CHECK_EQ(rcRender.left, 0.0f);      // 10 - 14, clipped
        CHECK_EQ(rcRender.top, 6.0f);
        CHECK_EQ(rcRender.right, 124.0f);
    }
    rotation.rotation = 2;
    {
        CCaptureBitmap capture(&rect, DXGI_FORMAT_B8G8R8A8_UNORM, &rotation);
        CHECK_EQ(capture.Init(), S_OK);
        CMilRectF rcBounds, rcRender;
        rcBounds.left = 0; rcBounds.top = 0; rcBounds.right = 1000; rcBounds.bottom = 1000;
        CHECK_EQ(capture.GetRenderRect(FALSE, &rcBounds, &rcRender), S_OK);
        CHECK_EQ(rcRender.left, 20.0f);
        CHECK_EQ(rcRender.top, 890.0f);     // 1000 - 10 - 100
        CHECK_EQ(rcRender.right, 70.0f);
    }
    MilPointAndSizeL rectBad = rect;
    CCaptureBitmap capture(&rectBad, DXGI_FORMAT_R8G8_UNORM, &rotation);
    CHECK_EQ(capture.Init(), WINCODEC_ERR_UNSUPPORTEDPIXELFORMAT);
}

// Strings as the registry may hold them: with their terminator (longer than the buffer), without it, and empty.
TEST(Display_RegKeyStrings)
{
    const WCHAR c_szRoot[] = L"Software\\OpenDwmTests";
    HKEY hRoot = nullptr;
    HKEY hDisplay = nullptr;
    CHECK_EQ(RegCreateKeyExW(HKEY_CURRENT_USER, c_szRoot, 0, nullptr, REG_OPTION_VOLATILE, KEY_ALL_ACCESS, nullptr,
                             &hRoot, nullptr), ERROR_SUCCESS);
    CHECK_EQ(RegCreateKeyExW(hRoot, L"Software\\Microsoft\\Avalon.Graphics\\DISPLAY1", 0, nullptr, REG_OPTION_VOLATILE,
                             KEY_ALL_ACCESS, nullptr, &hDisplay, nullptr), ERROR_SUCCESS);

    const struct
    {
        const WCHAR *pszName;
        DWORD cbStored;         // of "abcdefgh"
        const WCHAR *pszRead;
    } rgCases[] = {
        {L"terminated", 18, L"abcdefgh"},
        {L"unterminated", 6, L"abc"},
        {L"empty", 0, L""},
    };
    {
        CDisplayRegKey key(hRoot, L"\\\\.\\DISPLAY1");
        for (const auto &c : rgCases)
        {
            RegSetValueExW(hDisplay, c.pszName, 0, REG_SZ, reinterpret_cast<const BYTE *>(L"abcdefgh"), c.cbStored);
            struct
            {
                WCHAR before;
                WCHAR sz[8];
                WCHAR after;
            } buffer = {L'<', {}, L'>'};
            const bool fFits = c.cbStored <= sizeof(buffer.sz);
            CHECK_EQ(key.ReadString(c.pszName, sizeof(buffer.sz), buffer.sz), fFits);
            if (fFits)
                CHECK_EQ(wcscmp(buffer.sz, c.pszRead), 0);
            CHECK_EQ(buffer.before, L'<');
            CHECK_EQ(buffer.after, L'>');
        }
        WCHAR sz[16];
        CHECK(key.ReadString(L"terminated", sizeof(sz), sz));
        CHECK_EQ(wcscmp(sz, L"abcdefgh"), 0);
    }
    RegCloseKey(hDisplay);
    RegCloseKey(hRoot);
    CHECK_EQ(RegDeleteTreeW(HKEY_CURRENT_USER, c_szRoot), ERROR_SUCCESS);
}
