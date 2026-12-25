// The remote surface, against 10240's rdsdwmdr.dll (Diff_*), and what OpenDWM's does differently on purpose.

#include "Fakes.h"
#include "OrigRdsdwmdr.h"
#include "RemotingIndirect.h"
#include "Test.h"
#include "platform/Platform.h"

#include <string.h>

namespace
{
    const int c_cx = 64;
    const int c_cy = -48;       // top-down, as OpenDWM's dwmcore makes it

    HANDLE NewSection()
    {
        return CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, 4 * c_cx * -c_cy, nullptr);
    }

    DWMIndirectCreateContext Context(HANDLE hSection)
    {
        DWMIndirectCreateContext context = {};
        context.hSection = hSection;
        context.pszDevice = L"\\\\.\\DISPLAY1";
        context.cx = c_cx;
        context.cy = c_cy;
        return context;
    }

    PFN_DwmIndirectCreate OrigCreate()
    {
        return reinterpret_cast<PFN_DwmIndirectCreate>(OrigRdsdwmdr::Export(1));
    }

    PFN_DwmIndirectOutput OrigOutput()
    {
        return reinterpret_cast<PFN_DwmIndirectOutput>(OrigRdsdwmdr::Export(2));
    }

    PFN_DwmIndirectSetDebugFlag OrigSetDebugFlag()
    {
        return reinterpret_cast<PFN_DwmIndirectSetDebugFlag>(OrigRdsdwmdr::Export(3));
    }

    HRGN Region(const RECT *prc, int cRects)
    {
        HRGN hrgn = CreateRectRgnIndirect(&prc[0]);
        for (int i = 1; i < cRects; ++i)
        {
            HRGN hrgnRect = CreateRectRgnIndirect(&prc[i]);
            CombineRgn(hrgn, hrgn, hrgnRect, RGN_OR);
            DeleteObject(hrgnRect);
        }
        return hrgn;
    }

    // A surface's life on one side: create, the script, release. The script's own lines go into the trace too.
    void Run(PFN_DwmIndirectCreate pfnCreate, void (*pfnScript)(IDWMRemotingIndirect *))
    {
        IDWMRemotingIndirect *pIndirect = nullptr;
        HRESULT hr = pfnCreate(Context(NewSection()), &pIndirect);
        Fakes::Add("create: 0x%08lX", hr);
        if (SUCCEEDED(hr))
        {
            if (pfnScript)
                pfnScript(pIndirect);
            Fakes::Add("release: %lu", pIndirect->Release());
        }
    }

    // The same life on both sides.
    void Compare(const char *pszTest, void (*pfnScript)(IDWMRemotingIndirect *))
    {
        Fakes::CompareTraces(pszTest, [&] { Run(OrigCreate(), pfnScript); }, [&] { Run(DwmIndirectCreate, pfnScript); });
    }

    // One dirty rectangle.
    void UpdateOne(IDWMRemotingIndirect *pIndirect)
    {
        RECT rc = {8, 8, 24, 20};
        HRGN hrgn = Region(&rc, 1);
        Fakes::Add("update: 0x%08lX", pIndirect->UpdateSurface(hrgn, nullptr, 0));
        DeleteObject(hrgn);
    }

    // Two dirty rectangles and a move.
    void UpdateWithMove(IDWMRemotingIndirect *pIndirect)
    {
        RECT rgrc[2] = {{0, 0, 32, 4}, {40, 30, 64, 48}};
        HRGN hrgn = Region(rgrc, 2);
        RECT rcClip = {4, 2, 20, 18};
        DWMIndirectMoveMetaData move = {{0, 0, 16, 16}, {4, 2}, CreateRectRgnIndirect(&rcClip)};
        Fakes::Add("update: 0x%08lX", pIndirect->UpdateSurface(hrgn, &move, 1));
        DeleteObject(move.hrgnClip);
        DeleteObject(hrgn);
    }

    void CountAndStatistics(IDWMRemotingIndirect *pIndirect)
    {
        UINT cUpdates = 0;
        HRESULT hr = pIndirect->GetLastUpdateCount(&cUpdates);
        Fakes::Add("count: 0x%08lX %u", hr, cUpdates);
        DWMIndirectUpdateStatistics statistics = {};
        hr = pIndirect->GetUpdateStatistics(&statistics);
        Fakes::Add("statistics: 0x%08lX %u", hr, statistics.PresentCount);
        Fakes::Add("statistics(null): 0x%08lX", pIndirect->GetUpdateStatistics(nullptr));
    }
}

TEST(Diff_CreateAndRelease)
{
    Compare("create and release", nullptr);
}

TEST(Diff_Update)
{
    Compare("updates", [](IDWMRemotingIndirect *pIndirect) {
        UpdateOne(pIndirect);
        UpdateWithMove(pIndirect);
        Fakes::Add("update(null): 0x%08lX", pIndirect->UpdateSurface(nullptr, nullptr, 0));
        CountAndStatistics(pIndirect);
    });
}

// The driver refuses the first start of frame: the session was reconnected. The start goes again, acknowledging it,
// and the whole surface follows.
TEST(Diff_Reconnect)
{
    Fakes::Script &script = Fakes::GetScript();
    script.rgiEscapeResults[0] = 0;
    script.cScriptedEscapes = 1;
    Compare("reconnect", [](IDWMRemotingIndirect *pIndirect) {
        UpdateOne(pIndirect);
        UpdateOne(pIndirect);
    });
}

// Neither start is taken: no frame is open, so no end goes out.
TEST(Diff_ReconnectRefused)
{
    Fakes::Script &script = Fakes::GetScript();
    script.rgiEscapeResults[0] = -1;
    script.rgiEscapeResults[1] = 0;
    script.cScriptedEscapes = 2;
    Compare("reconnect refused", [](IDWMRemotingIndirect *pIndirect) {
        UpdateOne(pIndirect);
        UpdateOne(pIndirect);
    });
}

// The end of frame fails: the frame stays open, the next update sends no start and ends it.
TEST(Diff_EndOfFrameFails)
{
    Fakes::Script &script = Fakes::GetScript();
    script.rgiEscapeResults[0] = 1;
    script.rgiEscapeResults[1] = -1;
    script.cScriptedEscapes = 2;
    Compare("end of frame fails", [](IDWMRemotingIndirect *pIndirect) {
        UpdateOne(pIndirect);
        UpdateOne(pIndirect);
    });
}

// No remote display device: no update processor, so no escapes; the surface still works.
TEST(Diff_NoRemoteDevice)
{
    Fakes::GetScript().pszDeviceString = L"Some other driver";
    Compare("no remote device", [](IDWMRemotingIndirect *pIndirect) { UpdateOne(pIndirect); });
}

TEST(Diff_DisplayDcFails)
{
    Fakes::GetScript().fFailDisplayDC = true;
    Compare("display DC fails", nullptr);
}

// The registry's debug flag: every copied rectangle and move outlined, pens in turn, hatching alternating.
TEST(Diff_DebugRectangles)
{
    Fakes::Script &script = Fakes::GetScript();
    script.fRenderingFlags = true;
    script.dwRenderingFlags = 1;
    script.fFrameInterval = true;
    script.dwFrameInterval = 5;
    Compare("debug rectangles", [](IDWMRemotingIndirect *pIndirect) {
        UpdateWithMove(pIndirect);
        UpdateWithMove(pIndirect);
    });
    // The flag stays: a later surface with no registry value draws them too, until a value of 0 is read.
    Fakes::GetScript().fRenderingFlags = false;
    Compare("debug rectangles stay", [](IDWMRemotingIndirect *pIndirect) { UpdateOne(pIndirect); });
    Fakes::GetScript().fRenderingFlags = true;
    Fakes::GetScript().dwRenderingFlags = 0;
    Compare("debug rectangles off", [](IDWMRemotingIndirect *pIndirect) { UpdateOne(pIndirect); });
}

TEST(Diff_SetDebugFlag)
{
    Fakes::CompareTraces(
        "set debug flag",
        [] {
            OrigSetDebugFlag()(0);
            Run(OrigCreate(), UpdateOne);
            OrigSetDebugFlag()(1);
            Run(OrigCreate(), UpdateOne);
        },
        [] {
            DwmIndirectSetDebugFlag(0);
            Run(DwmIndirectCreate, UpdateOne);
            DwmIndirectSetDebugFlag(1);
            Run(DwmIndirectCreate, UpdateOne);
        });
    // Off again for the tests after this one.
    Fakes::GetScript().fRenderingFlags = true;
    Compare("debug flag off", nullptr);
}

// WaitForUpdateSync returns after the sync thread's next tick.
TEST(Diff_WaitForUpdateSync)
{
    Fakes::GetScript().fFrameInterval = true;
    Fakes::GetScript().dwFrameInterval = 2;
    Compare("wait for update sync", [](IDWMRemotingIndirect *pIndirect) {
        UpdateOne(pIndirect);
        HRESULT hr = pIndirect->WaitForUpdateSync();
        DWMIndirectUpdateStatistics statistics = {};
        pIndirect->GetUpdateStatistics(&statistics);
        Fakes::Add("wait: 0x%08lX, ticked %d, presents %u", hr, statistics.SyncRefreshCount > 0, statistics.PresentCount);
    });
}

TEST(Diff_QueryInterface)
{
    Compare("query interface", [](IDWMRemotingIndirect *pIndirect) {
        void *pv = nullptr;
        HRESULT hr = pIndirect->QueryInterface(__uuidof(IDWMRemotingIndirect), &pv);
        Fakes::Add("IDWMRemotingIndirect: 0x%08lX, same %d", hr, pv == pIndirect);
        if (pv)
            static_cast<IUnknown *>(pv)->Release();
        pv = nullptr;
        hr = pIndirect->QueryInterface(IID_IUnknown, &pv);
        Fakes::Add("IUnknown: 0x%08lX", hr);
        if (pv)
            static_cast<IUnknown *>(pv)->Release();
        static const GUID c_iidOther = {0x12345678, 0x1234, 0x1234, {1, 2, 3, 4, 5, 6, 7, 8}};
        pv = reinterpret_cast<void *>(1);
        hr = pIndirect->QueryInterface(c_iidOther, &pv);
        Fakes::Add("other: 0x%08lX", hr);
    });
}

// The mode of this machine's first output, and of a name no output has.
TEST(Diff_DwmIndirectOutput)
{
    IDXGIFactory1 *pFactory = nullptr;
    if (FAILED(CreateDXGIFactory1(__uuidof(IDXGIFactory1), reinterpret_cast<void **>(&pFactory))))
    {
        printf("  no DXGI factory: skipped\n");
        return;
    }
    WCHAR szDevice[32] = {};
    IDXGIAdapter1 *pAdapter = nullptr;
    for (UINT i = 0; !szDevice[0] && pFactory->EnumAdapters1(i, &pAdapter) == S_OK; ++i)
    {
        IDXGIOutput *pOutput = nullptr;
        if (pAdapter->EnumOutputs(0, &pOutput) == S_OK)
        {
            DXGI_OUTPUT_DESC desc;
            pOutput->GetDesc(&desc);
            wcscpy_s(szDevice, desc.DeviceName);
            pOutput->Release();
        }
        pAdapter->Release();
    }
    pFactory->Release();
    if (!szDevice[0])
    {
        printf("  no DXGI output: skipped\n");
        return;
    }

    DXGI_MODE_DESC modeOrig, modeOurs;
    memset(&modeOrig, 0xCD, sizeof(modeOrig));
    memset(&modeOurs, 0xCD, sizeof(modeOurs));
    CHECK_EQ(OrigOutput()(szDevice, &modeOrig), S_OK);
    CHECK_EQ(DwmIndirectOutput(szDevice, &modeOurs), S_OK);
    CHECK(memcmp(&modeOrig, &modeOurs, sizeof(modeOrig)) == 0);
    CHECK_EQ(modeOurs.RefreshRate.Numerator, 60000);
    CHECK_EQ(modeOurs.Format, DXGI_FORMAT_B8G8R8A8_UNORM);

    // BUG FIX (Exports.cpp): the original says S_OK for an output nobody has.
    CHECK_EQ(OrigOutput()(L"\\\\.\\NOSUCHDISPLAY", &modeOrig), S_OK);
    CHECK_EQ(DwmIndirectOutput(L"\\\\.\\NOSUCHDISPLAY", &modeOurs), DXGI_ERROR_NOT_FOUND);
}

// ---- OpenDWM's own --------------------------------------------------------------------------------------------

// The section is rdsdwmdr's from the call on: closed even when the call fails at once.
TEST(Ours_CreateOwnsTheSection)
{
    HANDLE hSection = NewSection();
    CHECK_EQ(DwmIndirectCreate(Context(hSection), nullptr), E_INVALIDARG);
    DWORD dwFlags;
    CHECK(!GetHandleInformation(hSection, &dwFlags));

    Fakes::GetScript().fFailDisplayDC = true;
    hSection = NewSection();
    IDWMRemotingIndirect *pIndirect = reinterpret_cast<IDWMRemotingIndirect *>(1);
    CHECK_EQ(DwmIndirectCreate(Context(hSection), &pIndirect), E_FAIL);
    CHECK(pIndirect == nullptr);
    CHECK(!GetHandleInformation(hSection, &dwFlags));
}

// RemoteApp's interface and its update are not there yet (../docs/rdp-plan.md D2); the original has them.
TEST(Ours_NoRemoteAppYet)
{
    IDWMRemotingIndirect *pIndirect = nullptr;
    CHECK_EQ(DwmIndirectCreate(Context(NewSection()), &pIndirect), S_OK);
    if (!pIndirect)
        return;
    // rdsdwmdr 0x18000B510 IID_IDWMRemotingIndirectEx (10240's dwmcore has the same)
    static const GUID c_iidEx = {0xde78dc76, 0xffe1, 0x49c7, {0x54, 0x29, 0x12, 0x3f, 0x83, 0x11, 0x00, 0x00}};
    void *pv = reinterpret_cast<void *>(1);
    CHECK_EQ(pIndirect->QueryInterface(c_iidEx, &pv), E_NOINTERFACE);
    CHECK(pv == nullptr);
    CHECK_EQ(pIndirect->UpdateSurfaceEx(nullptr, 0), E_NOTIMPL);
    CHECK_EQ(pIndirect->Release(), 0);
}

// Windows 7 (../docs/rdp-plan.md §4.1, step 6): the session's display DC is an information context of the device (a
// direct DC on the device there), and there are no escapes and no DwmCreatedBitmapRemotingOutput.
TEST(Ours_Win7_NoEscapes)
{
    Platform::SetOsBuildForTests(Platform::c_buildWin7Sp1);
    Fakes::Install();
    Fakes::Reset();
    Run(DwmIndirectCreate, [](IDWMRemotingIndirect *pIndirect) {
        UpdateOne(pIndirect);
        UpdateWithMove(pIndirect);
    });
    const char *psz = Fakes::Text();
    CHECK(strstr(psz, "CreateICW(\\\\.\\DISPLAY1, \\\\.\\DISPLAY1)\n") != nullptr);
    CHECK(strstr(psz, "CreateDCW(\\\\.\\DISPLAY1") == nullptr);
    CHECK(strstr(psz, "BitBlt(device, 8, 8, 17, 13, mem, 8, 8, 0xCC0020)\n") != nullptr);
    CHECK(strstr(psz, "ExtEscape") == nullptr);
    CHECK(strstr(psz, "CreateDCExW") == nullptr);
    CHECK(strstr(psz, "DwmCreatedBitmapRemotingOutput") == nullptr);
    CHECK(strstr(psz, "release: 0\n") != nullptr);

    Platform::SetOsBuildForTests(Platform::c_build10240);
    Fakes::Install();
}

// 19041-19045 (../docs/rdp-plan.md step 7): 10240's path, the display DC from CreateDCExW, the frame escapes and
// DwmCreatedBitmapRemotingOutput. A build with no audit has none of them.
TEST(Ours_19041_Escapes)
{
    const DWORD c_rgBuilds[] = {Platform::c_build19041, Platform::c_build19045};
    for (DWORD build : c_rgBuilds)
    {
        Platform::SetOsBuildForTests(build);
        Fakes::Install();
        Fakes::Reset();
        Run(DwmIndirectCreate, [](IDWMRemotingIndirect *pIndirect) { UpdateOne(pIndirect); });
        const char *psz = Fakes::Text();
        CHECK(strstr(psz, "CreateDCExW(DISPLAY, \\\\.\\DISPLAY1, 1)\n") != nullptr);
        CHECK(strstr(psz, "DwmCreatedBitmapRemotingOutput\n") != nullptr);
        CHECK(strstr(psz, "ExtEscape(") != nullptr);
        CHECK(strstr(psz, "release: 0\n") != nullptr);
    }

    Platform::SetOsBuildForTests(Platform::c_build15063);
    Fakes::Install();
    Fakes::Reset();
    Run(DwmIndirectCreate, [](IDWMRemotingIndirect *pIndirect) { UpdateOne(pIndirect); });
    const char *psz = Fakes::Text();
    CHECK(strstr(psz, "CreateDCExW") == nullptr);
    CHECK(strstr(psz, "DwmCreatedBitmapRemotingOutput") == nullptr);
    CHECK(strstr(psz, "ExtEscape") == nullptr);

    Platform::SetOsBuildForTests(Platform::c_build10240);
    Fakes::Install();
}

// Windows 7 (Platform::ShowsComposedDesktop): while another desktop is the input desktop (here a UAC prompt's
// Winlogon, then one the DWM cannot open) nothing reaches the display, neither the updates nor the sync thread; once
// ours is back, the sync thread copies the whole surface without waiting for an update, and updates go on as before.
TEST(Ours_Win7_OtherDesktop)
{
    Platform::SetOsBuildForTests(Platform::c_buildWin7Sp1);
    Fakes::Install();
    IDWMRemotingIndirect *pIndirect = nullptr;
    CHECK_EQ(DwmIndirectCreate(Context(NewSection()), &pIndirect), S_OK);
    if (pIndirect)
    {
        const char *const c_pszWhole = "BitBlt(device, 0, 0, 65, 49, mem, 0, 0, 0xCC0020)\n";
        const char *const c_pszOne = "BitBlt(device, 8, 8, 17, 13, mem, 8, 8, 0xCC0020)\n";

        Fakes::GetScript().pszInputDesktop = L"Winlogon";
        pIndirect->WaitForUpdateSync();
        pIndirect->WaitForUpdateSync();
        Fakes::Reset();
        UpdateOne(pIndirect);
        Fakes::GetScript().pszInputDesktop = nullptr;
        UpdateOne(pIndirect);
        pIndirect->WaitForUpdateSync();
        pIndirect->WaitForUpdateSync();
        CHECK(strstr(Fakes::Text(), "BitBlt(") == nullptr);

        Fakes::GetScript().pszInputDesktop = L"Default";
        pIndirect->WaitForUpdateSync();
        pIndirect->WaitForUpdateSync();
        const char *psz = Fakes::Text();
        const char *pszWhole = strstr(psz, c_pszWhole);
        CHECK(pszWhole != nullptr);
        CHECK(pszWhole && !strstr(pszWhole + 1, "BitBlt("));
        CHECK(strstr(psz, c_pszOne) == nullptr);

        Fakes::Reset();
        UpdateOne(pIndirect);
        psz = Fakes::Text();
        CHECK(strstr(psz, c_pszOne) != nullptr);
        CHECK(strstr(psz, c_pszWhole) == nullptr);
        CHECK_EQ(pIndirect->Release(), 0);
    }

    Fakes::ResetScript();
    Platform::SetOsBuildForTests(Platform::c_build10240);
    Fakes::Install();
}
