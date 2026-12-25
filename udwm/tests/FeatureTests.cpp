// The features. Magnifier (full-screen and windowed), telemetry, Aero Snap, Aero Peek and Flip3D.

#include "Test.h"
#include "TestEnv.h"
#include "FakeDwmcore.h"
#include "FakeWindow.h"
#include "WindowTestHelpers.h"
#include "CAnimatedGlassSheet.h"
#include "CDwmWinSqm.h"
#include "CFlip3D.h"
#include "CFlip3DAccessible.h"
#include "Flip3DWindow.h"
#include "CImage.h"
#include "CLivePreview.h"
#include "CLivePreviewTimeline.h"
#include "CRippleEffect.h"
#include "CWindowArrangementTransition.h"
#include "CFullScreenMagnifier.h"
#include "CMagnifier.h"
#include "CMagnifierControl.h"
#include "CTopLevelWindow.h"
#include "CTopLevelWindow3D.h"
#include "Globals.h"
#include "platform/FrameMetrics.h"
#include "platform/Platform.h"

// The last command with this opcode (and target handle, unless 0) recorded at or after `first`, or NULL.
static const FakeCall *LastCommand(UINT opcode, UINT handle = 0, UINT first = 0)
{
    const FakeCall *pFound = nullptr;
    for (UINT i = first; i < FakeDwmcore::GetCallCount(); i++)
    {
        const FakeCall &call = FakeDwmcore::GetCall(i);
        const UINT *pData = (const UINT *)call.data;
        if (call.kind == FakeCommand && pData[0] == opcode && (!handle || pData[1] == handle))
            pFound = &call;
    }
    return pFound;
}

static UINT CountCommands(UINT opcode, UINT first = 0)
{
    UINT c = 0;
    for (UINT i = first; i < FakeDwmcore::GetCallCount(); i++)
    {
        const FakeCall &call = FakeDwmcore::GetCall(i);
        if (call.kind == FakeCommand && *(const UINT *)call.data == opcode)
            c++;
    }
    return c;
}

static UINT CountCommits(UINT first = 0)
{
    UINT c = 0;
    for (UINT i = first; i < FakeDwmcore::GetCallCount(); i++)
    {
        if (FakeDwmcore::GetCall(i).kind == FakeCommit)
            c++;
    }
    return c;
}

// ---- Magnifier -------------------------------------------------------------------------------------------

#pragma pack(push, 4)
struct TestMagnifierCreate { UINT Type; HWND hwnd; int flags; };
struct TestMagnifierHwnd { UINT Type; HWND hwnd; };
struct TestMagnifierColor { UINT Type; ULONGLONG hwnd; MilColorTransform transform; };
struct TestMagnifierFilter { UINT Type; UINT reserved; ULONGLONG hwnd; MAGN_FILTERLIST list; };
struct TestMagnifierTextures { UINT Type; UINT reserved; ULONGLONG hwnd; MAGN_ADAPTERTEXTURES textures; };
struct TestMagnifierCapture { UINT Type; DWORD dwFlags; MAGN_UPDATE_TEXTURES_PARAM param; ULONGLONG hwnd; ULONGLONG q; };
struct TestDesktopFactor { UINT Type; double factor; int dx; int dy; };
struct TestDesktopColor { UINT Type; MilColorTransform transform; };
struct TestSlicer { UINT Type; ULONGLONG hwnd; MAGN_SLICER_PARAM param; };
struct TestCaptureOpenDwm { TestMagnifierCapture capture; BOOL fSlicer; };
#pragma pack(pop)

// The desktop's render target, colour root and scene root, plus the redirection manager the magnifier looks
// windows up in.
struct MagnifierFixture
{
    MagnifierFixture()
    {
        CResource::Create(TYPE_DESKTOPRENDERTARGET, g_pFakeChannel, &pRenderTarget);
        CVisual::Create(g_pFakeChannel, &pColorRoot);
        CVisual::Create(g_pFakeChannel, &pSceneRoot);
        pDesk = CDesktopManager::s_pDesktopManagerInstance;
        pDesk->m_pRedirectionManager = &manager;
        hwnd = CreateWindowExW(0, L"STATIC", L"magnifier host", WS_POPUP, 0, 0, 10, 10, nullptr, nullptr, nullptr,
                               nullptr);
        hwndOther = CreateWindowExW(0, L"STATIC", L"other", WS_POPUP, 0, 0, 10, 10, nullptr, nullptr, nullptr,
                                    nullptr);
        pWindowData = HeapNew<CWindowData>();
        pWindow = new FakeWindow(hwnd);
        pWindow->m_pClientData = pWindowData;
        manager.Add(pWindow);
    }

    ~MagnifierFixture()
    {
        ReleaseInterface(pControl);
        ReleaseInterface(pSceneRoot);
        ReleaseInterface(pColorRoot);
        ReleaseInterface(pRenderTarget);
        FreeWindowData(pWindowData);
        delete pWindow;
        DestroyWindow(hwnd);
        DestroyWindow(hwndOther);
        pDesk->m_pRedirectionManager = nullptr;
    }

    HRESULT Api(const void *pv, UINT cb) { return pControl->OnMagnifierApiMessage(*(const DWMCMD *)pv, pv, cb, true); }

    CDesktopManager *pDesk;
    CResource *pRenderTarget = nullptr;
    CVisual *pColorRoot = nullptr;
    CVisual *pSceneRoot = nullptr;
    CMagnifierControl *pControl = nullptr;
    FakeManager manager;
    FakeWindow *pWindow;
    CWindowData *pWindowData;
    HWND hwnd;
    HWND hwndOther;
};

TEST(CMagnifierControl_FullScreen)
{
    MagnifierFixture f;
    CHECK_EQ(CMagnifierControl::Create(g_pFakeChannel, f.pRenderTarget, f.pColorRoot, f.pSceneRoot, &f.pControl), S_OK);
    // The magnifier root holds the scene root.
    CHECK_EQ(f.pControl->GetMagRootVisual()->m_children.GetCount(), 1);
    CHECK(f.pControl->GetMagRootVisual()->m_children.GetAt(0) == f.pSceneRoot);

    // Magnify 2x around (-10, -20): clear colour opaque black on the render target, then scale, offset, commit.
    UINT first = FakeDwmcore::GetCallCount();
    TestDesktopFactor factor = { 0x4000004F, 2.0, -10, -20 };
    CHECK_EQ(f.Api(&factor, sizeof(factor)), S_OK);
    const FakeCall *pClear = LastCommand(MilCmdTargetSetClearColor, f.pRenderTarget->GetHandle(), first);
    CHECK(pClear != nullptr);
    if (pClear)
    {
        CHECK_EQ(pClear->cb, 24);
        const float *pColor = (const float *)(pClear->data + 8);
        CHECK(pColor[0] == 0.0f && pColor[1] == 0.0f && pColor[2] == 0.0f && pColor[3] == 1.0f);
    }
    CHECK_EQ(f.pColorRoot->m_scaleX, 2.0);
    CHECK_EQ(f.pColorRoot->m_offset.x, -10);
    CHECK_EQ(f.pColorRoot->m_offset.y, -20);
    CHECK_EQ(CountCommits(first), 1);

    // The same factor elsewhere: no new clear colour.
    first = FakeDwmcore::GetCallCount();
    TestDesktopFactor pan = { 0x4000004F, 2.0, -30, -40 };
    CHECK_EQ(f.Api(&pan, sizeof(pan)), S_OK);
    CHECK_EQ(CountCommands(MilCmdTargetSetClearColor, first), 0);
    CHECK_EQ(f.pColorRoot->m_offset.x, -30);

    // 1.01 counts as off.
    TestDesktopFactor off = { 0x4000004F, 1.01, 5, 5 };
    CHECK_EQ(f.Api(&off, sizeof(off)), S_OK);
    CHECK_EQ(f.pColorRoot->m_scaleX, 1.0);
    CHECK_EQ(f.pColorRoot->m_offset.x, 0);

    // A wrong size is rejected; an unknown command is ignored.
    CHECK_EQ(f.Api(&off, sizeof(off) - 1), (HRESULT)0x88980403);
    TestMagnifierHwnd unknown = { 0x4000004D, nullptr };
    CHECK_EQ(f.Api(&unknown, sizeof(unknown)), S_OK);

    // Desktop colour effect (inversion) on the colour root.
    first = FakeDwmcore::GetCallCount();
    TestDesktopColor color = { 0x4000004E, gMilColorTransfIdentity };
    color.transform.m[0] = -1.0f;
    CHECK_EQ(f.Api(&color, sizeof(color)), S_OK);
    CHECK_EQ(CountCommands(24, first), 1);
    CHECK_EQ(CountCommits(first), 1);
}

// PORT10: the colour filter (docs/magnifier-plan.md §9) is applied before the magnifier's own effect, and holds when the
// effect goes. From the kernel only.
TEST(CMagnifierControl_ColorFilter)
{
    MagnifierFixture f;
    CHECK_EQ(CMagnifierControl::Create(g_pFakeChannel, f.pRenderTarget, f.pColorRoot, f.pSceneRoot, &f.pControl), S_OK);
    const UINT c_cmdColorTransform = 24;
    auto Applied = [&](UINT first) -> const float *
    {
        const FakeCall *pCall = LastCommand(c_cmdColorTransform, 0, first);
        return pCall ? (const float *)(pCall->data + 8) : nullptr;
    };

    // The filter: red becomes green (row 0, column 1).
    UINT first = FakeDwmcore::GetCallCount();
    TestDesktopColor filter = { 0x4F000025, gMilColorTransfIdentity };
    filter.transform.m[0] = 0.0f;
    filter.transform.m[1] = 1.0f;
    CHECK_EQ(f.Api(&filter, sizeof(filter)), S_OK);
    const float *pApplied = Applied(first);
    CHECK(pApplied && memcmp(pApplied, &filter.transform, sizeof(filter.transform)) == 0);
    CHECK_EQ(CountCommits(first), 1);

    // The effect: green is halved, a quarter of red added to blue. Red goes through the filter first: it is halved green.
    first = FakeDwmcore::GetCallCount();
    TestDesktopColor effect = { 0x4000004E, gMilColorTransfIdentity };
    effect.transform.m[2] = 0.25f;
    effect.transform.m[6] = 0.5f;
    CHECK_EQ(f.Api(&effect, sizeof(effect)), S_OK);
    pApplied = Applied(first);
    CHECK(pApplied && pApplied[0] == 0.0f && pApplied[1] == 0.5f && pApplied[2] == 0.0f && pApplied[6] == 0.5f);

    // The effect goes: the filter alone. The filter goes too: no transform (the visual's is 0).
    first = FakeDwmcore::GetCallCount();
    TestDesktopColor none = { 0x4000004E, gMilColorTransfIdentity };
    CHECK_EQ(f.Api(&none, sizeof(none)), S_OK);
    pApplied = Applied(first);
    CHECK(pApplied && memcmp(pApplied, &filter.transform, sizeof(filter.transform)) == 0);
    first = FakeDwmcore::GetCallCount();
    none.Type = 0x4F000025;
    CHECK_EQ(f.Api(&none, sizeof(none)), S_OK);
    CHECK(!Applied(first));
    CHECK_EQ(CountCommits(first), 1);

    first = FakeDwmcore::GetCallCount();
    CHECK_EQ(f.pControl->OnMagnifierApiMessage((DWMCMD)0x4F000025, &filter, sizeof(filter), false), E_ACCESSDENIED);
    CHECK_EQ(f.Api(&filter, sizeof(filter) - 4), (HRESULT)0x88980403);
    CHECK_EQ(CountCommits(first), 0);
}

TEST(CMagnifierControl_Windowed)
{
    MagnifierFixture f;
    CHECK_EQ(CMagnifierControl::Create(g_pFakeChannel, f.pRenderTarget, f.pColorRoot, f.pSceneRoot, &f.pControl), S_OK);
    UINT cHandles = FakeDwmcore::CountLiveHandles();

    // Create: an off-screen target over the scene root with an identity source transform. The host window has no
    // frame yet, so its contextualized opacity is left for later.
    UINT first = FakeDwmcore::GetCallCount();
    TestMagnifierCreate create = { 0x40000047, f.hwnd, 1 };
    CHECK_EQ(f.Api(&create, sizeof(create)), S_OK);
    CHECK((f.pWindowData->m_flags3 & WD3_INIT_CONTEXTUAL_OPACITY) != 0);
    const FakeCall *pRoot = LastCommand(MilCmdTargetSetRoot, 0, first);
    CHECK(pRoot != nullptr);
    if (pRoot)
        CHECK_EQ(((const UINT *)pRoot->data)[2], f.pSceneRoot->m_pVisualRes->GetHandle());
    const FakeCall *pMatrix = LastCommand(MilCmdMatrixTransformUpdate2D, 0, first);
    CHECK(pMatrix != nullptr);
    if (pMatrix)
    {
        CHECK_EQ(pMatrix->cb, 60);
        const double *m = (const double *)(pMatrix->data + 8);
        CHECK(m[0] == 1.0 && m[1] == 0.0 && m[2] == 0.0 && m[3] == 1.0 && m[4] == 0.0 && m[5] == 0.0);
    }
    const FakeCall *pTransform = LastCommand(MilCmdOffscreenTargetSetTransform, 0, first);
    CHECK(pTransform && ((const UINT *)pTransform->data)[2] == ((const UINT *)pMatrix->data)[1]);
    UINT hTarget = pRoot ? ((const UINT *)pRoot->data)[1] : 0;

    // A second create for the same window is rejected.
    CHECK_EQ(f.Api(&create, sizeof(create)), E_INVALIDARG);
    // A magnifier whose host window is unknown fails quietly.
    TestMagnifierCreate orphan = { 0x40000047, f.hwndOther, 0 };
    CHECK_EQ(f.Api(&orphan, sizeof(orphan)), S_OK);

    // Colour effect: a new transform is sent once and bound; the identity unbinds it.
    first = FakeDwmcore::GetCallCount();
    TestMagnifierColor color = { 0x40000049, (ULONGLONG)f.hwnd, gMilColorTransfIdentity };
    color.transform.m[6] = 0.5f;
    CHECK_EQ(f.Api(&color, sizeof(color)), S_OK);
    CHECK_EQ(f.Api(&color, sizeof(color)), S_OK);
    CHECK_EQ(CountCommands(MilCmdColorTransformUpdate, first), 1);
    const FakeCall *pColor = LastCommand(MilCmdColorTransformUpdate, 0, first);
    if (pColor)
    {
        CHECK_EQ(pColor->cb, 0x6C);
        CHECK(((const float *)(pColor->data + 8))[6] == 0.5f);
    }
    const FakeCall *pBind = LastCommand(MilCmdOffscreenTargetSetColorTransform, hTarget, first);
    CHECK(pBind && ((const UINT *)pBind->data)[2] == ((const UINT *)pColor->data)[1]);
    color.transform = gMilColorTransfIdentity;
    first = FakeDwmcore::GetCallCount();
    CHECK_EQ(f.Api(&color, sizeof(color)), S_OK);
    pBind = LastCommand(MilCmdOffscreenTargetSetColorTransform, hTarget, first);
    CHECK(pBind && ((const UINT *)pBind->data)[2] == 0);

    // Filter list of only the magnifier's own window: cleared.
    first = FakeDwmcore::GetCallCount();
    TestMagnifierFilter filter = { 0x4000004A, 0, (ULONGLONG)f.hwnd, {} };
    filter.list.cTopLevel = 1;
    filter.list.rghwnd[0] = f.hwnd;
    CHECK_EQ(f.Api(&filter, sizeof(filter)), S_OK);
    const FakeCall *pFilter = LastCommand(MilCmdOffscreenTargetSetFilterList, hTarget, first);
    CHECK(pFilter && ((const UINT *)pFilter->data)[2] == 0);
    // A content-visual entry for an unknown window fails the list (quietly).
    first = FakeDwmcore::GetCallCount();
    filter.list.cTopLevel = 0;
    filter.list.cContent = 1;
    filter.list.rghwnd[0] = f.hwndOther;
    CHECK_EQ(f.Api(&filter, sizeof(filter)), S_OK);
    CHECK_EQ(CountCommands(MilCmdVisualGroup, first), 0);

    // Textures: the first set creates the meta-bitmap target, a smaller set updates it, a larger set recreates
    // the target and creates it again with every texture (udwm.md §16.6).
    first = FakeDwmcore::GetCallCount();
    TestMagnifierTextures textures = { 0x4000004B, 0, (ULONGLONG)f.hwnd, {} };
    textures.textures.cTextures = 2;
    textures.textures.format = DXGI_FORMAT_B8G8R8A8_UNORM;
    textures.textures.width = 640;
    textures.textures.height = 480;
    textures.textures.textures[0].data[0] = 0x1111;
    textures.textures.textures[1].data[0] = 0x2222;
    CHECK_EQ(f.Api(&textures, sizeof(textures)), S_OK);
    const FakeCall *pCreate = LastCommand(MilCmdMetaBitmapTargetCreate, hTarget, first);
    CHECK(pCreate != nullptr);
    if (pCreate)
    {
        CHECK_EQ(pCreate->cb, 0xE0);
        CHECK(*(const HWND *)(pCreate->data + 8) == f.hwnd);
        CHECK_EQ(((const UINT *)pCreate->data)[4], 2);
    }
    first = FakeDwmcore::GetCallCount();
    textures.textures.cTextures = 1;
    CHECK_EQ(f.Api(&textures, sizeof(textures)), S_OK);
    CHECK(LastCommand(MilCmdOffscreenTargetUpdate, hTarget, first) != nullptr);
    first = FakeDwmcore::GetCallCount();
    textures.textures.cTextures = 3;
    CHECK_EQ(f.Api(&textures, sizeof(textures)), S_OK);
    pRoot = LastCommand(MilCmdTargetSetRoot, 0, first);
    CHECK(pRoot != nullptr);
    UINT hNewTarget = pRoot ? ((const UINT *)pRoot->data)[1] : 0;
    CHECK(LastCommand(MilCmdMetaBitmapTargetCreate, hNewTarget, first) != nullptr);
    CHECK_EQ(CountCommands(MilCmdOffscreenTargetUpdate, first), 0);

    // Capture: the fake dwmcore has no sync commands, so its failure comes back in the reply.
    TestMagnifierCapture capture = { 0x4000004C, 1, {}, (ULONGLONG)f.hwnd, 0 };
    LONG hrReply = 0;
    UINT cbReply = 0;
    CHECK_EQ(f.pControl->OnMagnifierSyncApiMessage((DWMCMD)0x4000004C, &capture, sizeof(capture), true, 0, nullptr,
                                                   &hrReply, &cbReply), S_OK);
    CHECK_EQ(cbReply, 40);
    CHECK_EQ(hrReply, E_NOTIMPL);
    CHECK_EQ(capture.Type, 0x4000004D);
    // Unknown magnifier: ERROR_NOT_FOUND in the reply.
    TestMagnifierCapture missing = { 0x4000004C, 0, {}, (ULONGLONG)f.hwndOther, 0 };
    CHECK_EQ(f.pControl->OnMagnifierSyncApiMessage((DWMCMD)0x4000004C, &missing, sizeof(missing), true, 0, nullptr,
                                                   &hrReply, &cbReply), S_OK);
    CHECK_EQ(hrReply, HRESULT_FROM_WIN32(ERROR_NOT_FOUND));

    // Destroy releases every resource of the magnifier.
    TestMagnifierHwnd destroy = { 0x40000048, f.hwnd };
    CHECK_EQ(f.Api(&destroy, sizeof(destroy)), S_OK);
    CHECK_EQ(FakeDwmcore::CountLiveHandles(), cHandles);
    CHECK_EQ(f.Api(&destroy, sizeof(destroy)), S_OK);    // gone: not an error
}

// PORT10: OpenDWM's slicer (docs/magnifier-plan.md §8). The parameters go to the magnifier's target as OpenDWM's
// command 0x4F43, from the kernel only. OpenDWM's capture sends the slicer's BOOL as bit 1 of the command's flags and
// answers in 44 bytes, with the slices dwmcore reports; Windows 7's capture is as before.
TEST(CMagnifierControl_Slicer)
{
    MagnifierFixture f;
    CHECK_EQ(CMagnifierControl::Create(g_pFakeChannel, f.pRenderTarget, f.pColorRoot, f.pSceneRoot, &f.pControl), S_OK);
    UINT first = FakeDwmcore::GetCallCount();
    TestMagnifierCreate create = { 0x40000047, f.hwnd, 1 };
    CHECK_EQ(f.Api(&create, sizeof(create)), S_OK);
    const FakeCall *pRoot = LastCommand(MilCmdTargetSetRoot, 0, first);
    CHECK(pRoot != nullptr);
    UINT hTarget = pRoot ? ((const UINT *)pRoot->data)[1] : 0;
    TestMagnifierTextures textures = { 0x4000004B, 0, (ULONGLONG)f.hwnd, {} };
    textures.textures.cTextures = 1;
    textures.textures.format = DXGI_FORMAT_B8G8R8A8_UNORM;
    textures.textures.width = 640;
    textures.textures.height = 480;
    textures.textures.textures[0].data[0] = 0x1111;
    CHECK_EQ(f.Api(&textures, sizeof(textures)), S_OK);

    first = FakeDwmcore::GetCallCount();
    TestSlicer slicer = { 0x4F000017, (ULONGLONG)f.hwnd, { { 100, 200, 164, 232 }, 12, 2 } };
    CHECK_EQ(f.Api(&slicer, sizeof(slicer)), S_OK);
    const FakeCall *pSlicer = LastCommand(MilCmdMetaBitmapTargetSetSlicer, hTarget, first);
    CHECK(pSlicer != nullptr);
    if (pSlicer)
    {
        CHECK_EQ(pSlicer->cb, 0x20);
        CHECK(memcmp(pSlicer->data + 8, &slicer.param, sizeof(slicer.param)) == 0);
    }
    // From anyone but the kernel: refused, nothing sent. Another size is a bad message; an unknown window is no error.
    first = FakeDwmcore::GetCallCount();
    CHECK_EQ(f.pControl->OnMagnifierApiMessage((DWMCMD)0x4F000017, &slicer, sizeof(slicer), false), E_ACCESSDENIED);
    CHECK_EQ(f.Api(&slicer, sizeof(slicer) - 4), (HRESULT)0x88980403);
    TestSlicer orphan = slicer;
    orphan.hwnd = (ULONGLONG)f.hwndOther;
    CHECK_EQ(f.Api(&orphan, sizeof(orphan)), S_OK);
    CHECK_EQ(CountCommands(MilCmdMetaBitmapTargetSetSlicer, first), 0);

    // OpenDWM's capture with the slicer's BOOL.
    BYTE milReply[60] = {};
    *(UINT *)milReply = 17;                     // MilMessageCaptureBitsReply, S_OK
    *(UINT *)(milReply + 0x18) = 7;             // the slices taken
    FakeDwmcore::SetSyncReply(milReply, sizeof(milReply));
    TestCaptureOpenDwm capture = { { 0x4F000018, 1, {}, (ULONGLONG)f.hwnd, 0 }, TRUE };
    LONG hrReply = E_FAIL;
    UINT cbReply = 0;
    CHECK_EQ(f.pControl->OnMagnifierSyncApiMessage((DWMCMD)0x4F000018, &capture, sizeof(capture), true, 0, nullptr,
                                                   &hrReply, &cbReply), S_OK);
    CHECK_EQ(cbReply, 44);
    CHECK_EQ(hrReply, S_OK);
    const MILCMD_OPENDWM_MAGNIFIER_CAPTURERTBITSREPLY *pReply = (const MILCMD_OPENDWM_MAGNIFIER_CAPTURERTBITSREPLY *)&capture;
    CHECK_EQ(pReply->reply.Type, 0x4000004D);
    CHECK_EQ(pReply->reply.cTextures, 1);
    CHECK_EQ(pReply->reply.width, 640);
    CHECK_EQ(pReply->cSlices, 7);
    UINT cbSync = 0;
    const BYTE *pSync = FakeDwmcore::LastSyncCommand(&cbSync);
    CHECK_EQ(cbSync, 0x48);
    CHECK_EQ(*(const UINT *)(pSync + 4), hTarget);
    CHECK_EQ(*(const UINT *)(pSync + 0x18), 3);     // the client's bit 0 and the slicer's bit 1

    // Without the BOOL: a capture (bit 1 clear), still answered in 44 bytes.
    *(UINT *)(milReply + 0x18) = 0;
    FakeDwmcore::SetSyncReply(milReply, sizeof(milReply));
    TestCaptureOpenDwm plain = { { 0x4F000018, 0, {}, (ULONGLONG)f.hwnd, 0 }, FALSE };
    CHECK_EQ(f.pControl->OnMagnifierSyncApiMessage((DWMCMD)0x4F000018, &plain, sizeof(plain), true, 0, nullptr,
                                                   &hrReply, &cbReply), S_OK);
    CHECK_EQ(cbReply, 44);
    CHECK_EQ(((const MILCMD_OPENDWM_MAGNIFIER_CAPTURERTBITSREPLY *)&plain)->cSlices, 0);
    pSync = FakeDwmcore::LastSyncCommand(&cbSync);
    CHECK_EQ(*(const UINT *)(pSync + 0x18), 0);
    // Windows 7's capture: 40 bytes, as before. The wrong size for its id is a bad message; a user sender is ignored.
    TestMagnifierCapture win7 = { 0x4000004C, 1, {}, (ULONGLONG)f.hwnd, 0 };
    CHECK_EQ(f.pControl->OnMagnifierSyncApiMessage((DWMCMD)0x4000004C, &win7, sizeof(win7), true, 0, nullptr, &hrReply,
                                                   &cbReply), S_OK);
    CHECK_EQ(cbReply, 40);
    CHECK_EQ(*(const UINT *)(FakeDwmcore::LastSyncCommand(&cbSync) + 0x18), 1);
    CHECK_EQ(f.pControl->OnMagnifierSyncApiMessage((DWMCMD)0x4F000018, &win7, sizeof(win7), true, 0, nullptr, &hrReply,
                                                   &cbReply), (HRESULT)0x88980403);
    cbReply = 0;
    CHECK_EQ(f.pControl->OnMagnifierSyncApiMessage((DWMCMD)0x4F000018, &capture, sizeof(capture), false, 0, nullptr,
                                                   &hrReply, &cbReply), S_OK);
    CHECK_EQ(cbReply, 0);
    FakeDwmcore::SetSyncReply(nullptr, 0);
}

// ---- Telemetry -------------------------------------------------------------------------------------------

TEST(CDwmWinSqm_Counters)
{
    CDwmWinSqm *pSqm = &g_DwmWinSqmInstance;
    DWORD cMinimized = pSqm->m_cMinimized;
    pSqm->WindowMinimized();
    CHECK_EQ(pSqm->m_cMinimized, cMinimized + 1);
    pSqm->MinimizedWindowRestored();
    CHECK_EQ(pSqm->m_cMinimized, cMinimized);
    CHECK(pSqm->m_dwLastRecordTick != 0);

    CWindowData *pWindowData = HeapNew<CWindowData>();
    CHECK(!pSqm->IsTopLevelAppWindow(pWindowData));     // no window
    FreeWindowData(pWindowData);
}

// ---- Aero Snap -------------------------------------------------------------------------------------------

// The ripple with synthetic frames (this machine's theme has no Windows 7 part 69).
class TestRipple : public CRippleEffect
{
public:
    HRESULT InitForTest()
    {
        HRESULT hr = CVisual::Initialize(g_pFakeChannel);
        for (UINT i = 0; i < 12; i++)
            MakeBitmap(20, 10, &m_rgpFrames[i]);
        m_sizeFrame = { 20, 10 };
        CHECK_EQ(CImage::Create(g_pFakeChannel, &m_pImage), S_OK);
        CHECK_EQ(AddChild(m_pImage, true), S_OK);
        m_pImage->SetSize(&m_sizeFrame);
        return hr;
    }
};

TEST(CWindowArrangementTransition_Snap)
{
    SyntheticTheme theme;
    {
        WindowListFixture fixture;
        CDesktopManager *pDesk = fixture.m_pDesk;
        pDesk->m_bMinAnimateEnabled = 1;
        FakeWindow window((HWND)0x100, { 300, 200, 700, 500 });
        window.m_style = WS_VISIBLE | WS_OVERLAPPEDWINDOW;
        fixture.Create(window);
        CHECK_EQ(pDesk->m_pSceneRootVisual->RenderRecursive(), S_OK);
        CTopLevelWindow *pWindow = window.Data()->m_pTopLevel;

        // The transition with a test ripple; EnsureAnimationObjects creates the sheet.
        void *pv = WPF::g_pProcessHeap->Alloc(sizeof(CWindowArrangementTransition));
        CWindowArrangementTransition *pTransition = new (pv) CWindowArrangementTransition();
        fixture.m_pList->m_pArrangement = pTransition;
        TestRipple *pRipple = HeapNew<TestRipple>();
        CHECK_EQ(pRipple->InitForTest(), S_OK);
        pTransition->m_pRipple = pRipple;

        // Start: the sheet goes under the window, the ripple over it, centred on the grab point.
        MILCMD_DWM_WINDOWARRANGEMENTNOTIFICATION message = {};
        message.Type = DWMCMD_WINDOWARRANGEMENT;
        message.hwnd = (HWND)0x100;
        message.rcTarget = { 0, 0, 960, 1040 };
        message.ptGrab = { 400, 3 };
        CHECK_EQ(fixture.m_pList->ProcessAsyncDwmMessage(DWMCMD_WINDOWARRANGEMENT, &message, sizeof(message) - 1, true),
                 E_NOTIMPL);
        CHECK(!pTransition->m_fActive);
        CHECK_EQ(fixture.m_pList->OnWindowArrangementStart(&message), S_OK);
        CAnimatedGlassSheet *pSheet = pTransition->m_pSheet;
        CHECK(pSheet != nullptr);
        CHECK(pTransition->m_fActive);
        CHECK(pTransition->m_hwnd == (HWND)0x100);
        CHECK_EQ(fixture.SceneCount(), 3);
        CHECK(fixture.SceneChild(0) == pSheet);
        CHECK(fixture.SceneChild(1) == pWindow);
        CHECK(fixture.SceneChild(2) == pRipple);
        CHECK_EQ(pSheet->GetMeshImageCount(), 13);
        CHECK_EQ(pRipple->m_pImage->m_insetFromParent.cxLeftWidth, 400 - 10);
        CHECK_EQ(pRipple->m_pImage->m_insetFromParent.cyTopHeight, 3 - 5);
        // The adjusted target: the frame's thickness (8 px synthetic parts) inside the requested rectangle.
        const RECT rcAdjusted = pSheet->m_rcAdjusted;
        CHECK(rcAdjusted.right <= 960 - 8 && rcAdjusted.bottom <= 1040 - 8);

        // Half way: the sheet is between the grab point and the target and fully faded in (0.1 s); the ripple
        // shows frame 6 of 12.
        bool fDirty = false;
        CHECK_EQ(CDesktopManagerTestAccess::UpdateGlobalTime(0.1, &fDirty), S_OK);
        CHECK(fDirty);
        CHECK_EQ(pDesk->m_pSceneRootVisual->RenderRecursive(), S_OK);
        CHECK_NEAR(pSheet->m_opacity, 1.0, 1e-6);
        CHECK(pSheet->m_offset.x < 400 && pSheet->m_offset.x > rcAdjusted.left);
        CHECK(pSheet->m_size.cx > 0 && pSheet->m_size.cx < rcAdjusted.right - rcAdjusted.left);
        CHECK(pRipple->m_pImage->m_pBitmap == pRipple->m_rgpFrames[6]);

        // A new target while dragging restarts from where the sheet is.
        POINT ptMid = pSheet->m_offset;
        message.rcTarget = { 960, 0, 1920, 1040 };
        CHECK_EQ(fixture.m_pList->OnWindowArrangementContinue(&message), S_OK);
        CHECK_EQ(pSheet->m_rcFrom.left, ptMid.x);
        CHECK_EQ(pSheet->m_rcFrom.top, ptMid.y);

        // Done: the sheet lands on the adjusted target; the ripple is over and hidden.
        CHECK_EQ(CDesktopManagerTestAccess::UpdateGlobalTime(0.3, &fDirty), S_OK);
        CHECK_EQ(pDesk->m_pSceneRootVisual->RenderRecursive(), S_OK);
        CHECK_EQ(pSheet->m_offset.x, pSheet->m_rcAdjusted.left);
        CHECK_EQ(pSheet->m_offset.y, pSheet->m_rcAdjusted.top);
        CHECK_EQ(pSheet->m_size.cx, pSheet->m_rcAdjusted.right - pSheet->m_rcAdjusted.left);
        CHECK(pSheet->m_pRectTimeline == nullptr);
        CHECK(pRipple->m_pTimeline == nullptr);
        CHECK_EQ(pRipple->m_opacity, 0.0);
        CHECK(pRipple->m_pImage->m_pBitmap == pRipple->m_rgpFrames[11]);

        // End: the sheet fades out and stops ticking. A fade that finishes on a tick releases its timeline before
        // StopAnimation, so the sheet keeps its size at opacity 0 (Hide only runs for a fade cut short).
        CHECK_EQ(fixture.m_pList->OnWindowArrangementEnd(&message), S_OK);
        CHECK(!pTransition->m_fActive);
        CHECK(pTransition->m_hwnd == nullptr);
        CHECK_EQ(CDesktopManagerTestAccess::UpdateGlobalTime(0.1, &fDirty), S_OK);
        CHECK_EQ(pDesk->m_pSceneRootVisual->RenderRecursive(), S_OK);
        CHECK(pSheet->m_opacity > 0.0 && pSheet->m_opacity < 1.0);
        CHECK_EQ(CDesktopManagerTestAccess::UpdateGlobalTime(0.2, &fDirty), S_OK);
        CHECK_EQ(pDesk->m_pSceneRootVisual->RenderRecursive(), S_OK);
        CHECK_EQ(pSheet->m_opacity, 0.0);
        CHECK(pSheet->m_size.cx > 0);
        CHECK(!pSheet->m_fTimerRegistered);
        CHECK_EQ(pDesk->m_globalTimeVisuals.GetCount(), 0);

        // Continue and end without a start do nothing.
        CHECK_EQ(fixture.m_pList->OnWindowArrangementContinue(&message), S_OK);
        CHECK_EQ(fixture.m_pList->OnWindowArrangementEnd(&message), S_OK);

        // A window that is not shown gets no transition.
        message.hwnd = (HWND)0x999;
        CHECK_EQ(fixture.m_pList->OnWindowArrangementStart(&message), S_OK);
        CHECK(!pTransition->m_fActive);

        pDesk->m_pSceneRootVisual->RemoveChild(pSheet);
        pDesk->m_pSceneRootVisual->RemoveChild(pRipple);
        fixture.Destroy(window);
        pDesk->m_bMinAnimateEnabled = 0;
    }
    CHECK_EQ(FakeDwmcore::CountLiveHandles(), theme.m_cBaseHandles);
}

// ---- Aero Peek -------------------------------------------------------------------------------------------

// The peek steps Activate runs, without the input-hook windows (they create real windows and take the hotkeys).
class TestLivePreview : public CLivePreview
{
public:
    using CLivePreview::Initialize;
    using CLivePreview::_CollectWindows;
    using CLivePreview::_FadeOutToGlass;
    using CLivePreview::_FadeInToNormal;
    using CLivePreview::_AnimateOpaqueVisuals;
    using CLivePreview::_ClearAnimationOpaqueVisuals;
    using CLivePreview::_ClearAnimatedVisuals;
    using CLivePreview::_IsEligibleForLivePreview;
};

static UINT LastDoubleCommand(CResource *pResource, double *pValue)
{
    const FakeCall *pCall = LastCommand(MilCmdDoubleResource, pResource->GetHandle());
    if (!pCall)
        return 0;
    *pValue = ((const MILCMD_DOUBLERESOURCE *)pCall->data)->Value;
    return 1;
}

TEST(CLivePreview_Peek)
{
    SyntheticTheme theme;
    CHECK(CTopLevelWindow::s_pbsEnvironmentMap == nullptr);
    MakeBitmap(16, 16, &CTopLevelWindow::s_pbsEnvironmentMap);
    {
        WindowListFixture fixture;
        CDesktopManager *pDesk = fixture.m_pDesk;
        pDesk->m_bMinAnimateEnabled = 1;
        CLivePreview *pFixturePreview = pDesk->m_pLivePreview;
        TestLivePreview *pPeek = HeapNew<TestLivePreview>();
        CHECK_EQ(pPeek->Initialize(g_pFakeChannel), S_OK);
        pDesk->m_pLivePreview = pPeek;

        // Three windows, bottom to top; the middle one is peeked.
        FakeWindow bottom((HWND)0x100, { 10, 10, 310, 210 });
        FakeWindow middle((HWND)0x200, { 50, 50, 350, 250 });
        FakeWindow top((HWND)0x300, { 90, 90, 390, 290 });
        FakeWindow *rgpWindows[3] = { &bottom, &middle, &top };
        for (FakeWindow *pWindow : rgpWindows)
        {
            pWindow->m_style = WS_VISIBLE | WS_OVERLAPPEDWINDOW;
            fixture.Create(*pWindow);
        }
        CHECK_EQ(pDesk->m_pSceneRootVisual->RenderRecursive(), S_OK);
        CHECK_EQ(fixture.SceneCount(), 3);

        // Collected top to bottom, all with both clones.
        CHECK_EQ(pPeek->_CollectWindows(), S_OK);
        CHECK_EQ(pPeek->m_windows.GetCount(), 3);
        CHECK(pPeek->m_windows[0].pWindowData == top.Data());
        CHECK(pPeek->m_windows[2].pWindowData == bottom.Data());
        CHECK_EQ(pPeek->m_cWindows, 3);
        CHECK_EQ(pPeek->m_cClones, 3);
        CHECK(pPeek->_IsInLivePreview(middle.Data()));

        // Fade to glass: the peek visual goes into the scene (no target: on top); the peeked window gets no
        // fading clone; the windows themselves hide.
        pPeek->m_fActive = 1;
        CHECK_EQ(pPeek->_FadeOutToGlass(middle.Data()), S_OK);
        CHECK_EQ(fixture.SceneCount(), 4);
        CHECK(fixture.SceneChild(3) == pPeek);
        CHECK_EQ(pPeek->m_pCloneContainerA->m_children.GetCount(), 2);
        CHECK_EQ(pPeek->m_pCloneContainerB->m_children.GetCount(), 3);
        CHECK(pPeek->m_windows[1].pCloneA == nullptr);
        CHECK(pPeek->m_windows[0].pCloneA != nullptr && pPeek->m_windows[2].pCloneA != nullptr);
        CHECK(pPeek->m_monitors.GetCount() >= 1);
        CHECK(pPeek->m_monitors[0].fHasA || pPeek->m_monitors.GetCount() > 1);
        CHECK_EQ(pPeek->m_state, LivePreviewAnimation::NormalToGlass);
        CHECK_EQ(middle.Data()->m_pTopLevel->m_livePreviewAnimation, LivePreviewAnimation::FlippedHide);
        CHECK(pPeek->m_instructions.GetCount() >= 2);

        // The peeked window's visual goes into the scene; the first one appears at once.
        CHECK_EQ(pPeek->_AnimateOpaqueVisuals(true, middle.Data()), S_OK);
        CHECK_EQ(pPeek->m_opaqueWindows.GetCount(), 1);
        CHECK(pPeek->m_opaqueWindows[0].hwnd == (HWND)0x200);
        CHECK_EQ(pPeek->m_opaqueWindows[0].state, LivePreviewWindowState::Normal);
        CHECK_EQ(fixture.SceneCount(), 5);

        // Half way through the fade: the fading clones are at 1 - glass, the glass clones at glass.
        bool fDirty = false;
        CHECK_EQ(CDesktopManagerTestAccess::UpdateGlobalTime(0.1, &fDirty), S_OK);
        CHECK_EQ(pDesk->m_pSceneRootVisual->RenderRecursive(), S_OK);
        double opacityA = -1.0, opacityB = -1.0;
        CHECK(LastDoubleCommand(pPeek->m_pOpacityA, &opacityA));
        CHECK(LastDoubleCommand(pPeek->m_pOpacityB, &opacityB));
        CHECK_NEAR(opacityA, 0.5, 0.01);
        CHECK_NEAR(opacityA + opacityB, 1.0, 1e-9);
        CHECK_EQ(pPeek->m_cFrames, 1);

        // Switching to the top window: it fades in, the middle one fades to glass.
        CHECK_EQ(pPeek->_AnimateOpaqueVisuals(true, top.Data()), S_OK);
        CHECK_EQ(pPeek->m_opaqueWindows.GetCount(), 2);
        CHECK_EQ(pPeek->m_opaqueWindows[0].state, LivePreviewWindowState::Glass);
        CHECK_EQ(pPeek->m_opaqueWindows[1].state, LivePreviewWindowState::Normal);

        // A window shown during the peek gets clones in front; hiding it takes them away.
        FakeWindow late((HWND)0x400, { 120, 120, 320, 220 });
        late.m_style = WS_VISIBLE | WS_OVERLAPPEDWINDOW;
        fixture.Create(late);
        CHECK(pPeek->_IsInLivePreview(late.Data()));
        CHECK(pPeek->m_windows[0].pWindowData == late.Data());
        CHECK_EQ(pPeek->m_pCloneContainerA->m_children.GetCount(), 3);
        bool fInPreview = true;
        CHECK_EQ(pPeek->OnWindowShowHide(late.Data(), &fInPreview, true), S_OK);
        CHECK(!fInPreview);
        CHECK(!pPeek->_IsInLivePreview(late.Data()));
        CHECK_EQ(pPeek->m_pCloneContainerA->m_children.GetCount(), 2);

        // The window's alpha applies to its visual and its fading clone.
        pPeek->OnAlphaChange(top.Data(), 128);
        CHECK_NEAR(pPeek->m_opaqueWindows[1].pVisual->m_opacity, 128.0 / 255.0, 1e-9);
        CHECK_NEAR(pPeek->m_windows[0].pCloneA->m_opacity, 128.0 / 255.0, 1e-9);

        // Fade back: once it has finished everything is torn down.
        CHECK_EQ(CDesktopManagerTestAccess::UpdateGlobalTime(0.2, &fDirty), S_OK);
        CHECK_EQ(pDesk->m_pSceneRootVisual->RenderRecursive(), S_OK);
        CHECK_EQ(pPeek->_FadeInToNormal(), S_OK);
        pPeek->m_fActive = 0;
        CHECK_EQ(pPeek->m_state, LivePreviewAnimation::GlassToNormal);
        CHECK_EQ(CDesktopManagerTestAccess::UpdateGlobalTime(0.3, &fDirty), S_OK);
        CHECK_EQ(pDesk->m_pSceneRootVisual->RenderRecursive(), S_OK);
        CHECK_EQ(pPeek->m_windows.GetCount(), 0);
        CHECK_EQ(pPeek->m_opaqueWindows.GetCount(), 0);
        CHECK_EQ(pPeek->m_monitors.GetCount(), 0);
        CHECK_EQ(pPeek->m_pCloneContainerA->m_children.GetCount(), 0);
        CHECK_EQ(pPeek->m_pCloneContainerB->m_children.GetCount(), 0);
        CHECK_EQ(pPeek->m_instructions.GetCount(), 0);
        CHECK(LastDoubleCommand(pPeek->m_pOpacityA, &opacityA));
        CHECK_NEAR(opacityA, 1.0, 1e-9);
        CHECK_EQ(pDesk->m_globalTimeVisuals.GetCount(), 0);

        pDesk->m_pSceneRootVisual->RemoveChild(pPeek);
        FakeWindow *rgpDestroy[4] = { &late, &top, &middle, &bottom };
        for (FakeWindow *pWindow : rgpDestroy)
            fixture.Destroy(*pWindow);
        pDesk->m_pLivePreview = pFixturePreview;
        pPeek->Release();
        pDesk->m_bMinAnimateEnabled = 0;
    }
    ReleaseInterface(CTopLevelWindow::s_pbsEnvironmentMap);
    CHECK_EQ(FakeDwmcore::CountLiveHandles(), theme.m_cBaseHandles);
}

// A window behind another one keeps its fading clone unless what covers it is opaque (BUG FIX: the original compared the
// window rectangles, so a window seen through glass vanished at once).
TEST(CLivePreview_SeenThroughGlass)
{
    SyntheticTheme theme;
    MakeBitmap(16, 16, &CTopLevelWindow::s_pbsEnvironmentMap);
    {
        WindowListFixture fixture;
        CDesktopManager *pDesk = fixture.m_pDesk;
        CLivePreview *pFixturePreview = pDesk->m_pLivePreview;
        TestLivePreview *pPeek = HeapNew<TestLivePreview>();
        CHECK_EQ(pPeek->Initialize(g_pFakeChannel), S_OK);
        pDesk->m_pLivePreview = pPeek;

        // Both are inside the front window's rectangle: one behind its client area (from 108, 130), one partly behind
        // its caption.
        FakeWindow client((HWND)0x100, { 150, 150, 350, 300 });
        FakeWindow caption((HWND)0x200, { 120, 110, 320, 260 });
        FakeWindow front((HWND)0x300, { 100, 100, 500, 400 });
        FakeWindow *rgpWindows[3] = { &client, &caption, &front };
        for (FakeWindow *pWindow : rgpWindows)
        {
            pWindow->m_style = WS_VISIBLE | WS_OVERLAPPEDWINDOW;
            fixture.Create(*pWindow);
            CHECK_EQ(fixture.m_pList->ClientMarginsChange(pWindow), S_OK);     // the frame
        }
        CHECK_EQ(pDesk->m_pSceneRootVisual->RenderRecursive(), S_OK);

        auto checkFades = [&](bool fClient, bool fCaption)
        {
            pPeek->_ClearAnimatedVisuals();
            CHECK_EQ(pPeek->_CollectWindows(), S_OK);
            CHECK_EQ(pPeek->m_windows.GetCount(), 3);
            CHECK(!(front.Data()->m_flags3 & WD3_PEEK_NO_CLONE_A));
            CHECK_EQ(!(client.Data()->m_flags3 & WD3_PEEK_NO_CLONE_A), fClient);
            CHECK_EQ(!(caption.Data()->m_flags3 & WD3_PEEK_NO_CLONE_A), fCaption);
            CHECK_EQ(pPeek->m_cClones, 1 + fClient + fCaption);
        };
        checkFades(false, true);

        // Blur behind, a layered window, a region: the client area lets it through too.
        front.Data()->m_flags1 |= WD1_BLURBEHIND;
        checkFades(true, true);
        front.Data()->m_flags1 &= ~WD1_BLURBEHIND;
        front.m_fGdiOpaque = false;
        checkFades(true, true);
        front.m_fGdiOpaque = true;

        // Glass extended into the client area, down to y = 180.
        front.Data()->m_pTopLevel->m_marGlass.cyTopHeight = 80;
        checkFades(true, true);
        front.Data()->m_pTopLevel->m_marGlass.cyTopHeight = 30;

        // Transparency off: the frame is opaque.
        pDesk->m_colorization.m_opaqueBlend = 1;
        checkFades(false, false);
        pDesk->m_colorization.m_opaqueBlend = 0;
        checkFades(false, true);

        pPeek->_ClearAnimatedVisuals();
        FakeWindow *rgpDestroy[3] = { &front, &caption, &client };
        for (FakeWindow *pWindow : rgpDestroy)
            fixture.Destroy(*pWindow);
        pDesk->m_pLivePreview = pFixturePreview;
        pPeek->Release();
    }
    ReleaseInterface(CTopLevelWindow::s_pbsEnvironmentMap);
    CHECK_EQ(FakeDwmcore::CountLiveHandles(), theme.m_cBaseHandles);
}

// The same for maximized windows, collected and shown during the peek: only the glass sheet is one per monitor.
TEST(CLivePreview_MaximizedSeenThroughGlass)
{
    SyntheticTheme theme;
    MakeBitmap(16, 16, &CTopLevelWindow::s_pbsEnvironmentMap);
    {
        WindowListFixture fixture;
        CDesktopManager *pDesk = fixture.m_pDesk;
        CLivePreview *pFixturePreview = pDesk->m_pLivePreview;
        TestLivePreview *pPeek = HeapNew<TestLivePreview>();
        CHECK_EQ(pPeek->Initialize(g_pFakeChannel), S_OK);
        pDesk->m_pLivePreview = pPeek;

        // _IsTrulyMaximized asks for the window's monitor: real windows (hidden), on the primary one.
        MONITORINFO mi = { sizeof(mi) };
        CHECK(GetMonitorInfoW(MonitorFromPoint(POINT(), MONITOR_DEFAULTTOPRIMARY), &mi));
        HWND rghwnd[3];
        for (HWND &hwnd : rghwnd)
        {
            hwnd = CreateWindowExW(0, L"Static", nullptr, WS_POPUP, mi.rcWork.left, mi.rcWork.top, 100, 100, nullptr,
                                   nullptr, nullptr, nullptr);
            CHECK(hwnd != nullptr);
        }
        FakeWindow back(rghwnd[0], mi.rcWork);
        FakeWindow front(rghwnd[1], mi.rcWork);
        FakeWindow late(rghwnd[2], mi.rcWork);
        FakeWindow *rgpWindows[3] = { &back, &front, &late };
        for (FakeWindow *pWindow : rgpWindows)
            pWindow->m_style = WS_VISIBLE | WS_OVERLAPPEDWINDOW | WS_MAXIMIZE;
        fixture.Create(back);
        fixture.Create(front);
        CHECK_EQ(fixture.m_pList->ClientMarginsChange(&back), S_OK);        // the frames
        CHECK_EQ(fixture.m_pList->ClientMarginsChange(&front), S_OK);
        CHECK_EQ(pDesk->m_pSceneRootVisual->RenderRecursive(), S_OK);

        // With opaque frames the back one is hidden: no clones, as in the original.
        pDesk->m_colorization.m_opaqueBlend = 1;
        CHECK_EQ(pPeek->_CollectWindows(), S_OK);
        CHECK_EQ(pPeek->m_windows.GetCount(), 2);
        CHECK(pPeek->m_windows[0].fTrulyMaximized && pPeek->m_windows[1].fTrulyMaximized);
        CHECK_EQ(back.Data()->m_flags3 & (WD3_PEEK_NO_CLONE_A | WD3_PEEK_NO_CLONE_B),
                 WD3_PEEK_NO_CLONE_A | WD3_PEEK_NO_CLONE_B);
        CHECK_EQ(pPeek->m_cWindows, 1);
        pPeek->_ClearAnimatedVisuals();

        // Its caption shows through the front one's: it fades, without a second glass sheet.
        pDesk->m_colorization.m_opaqueBlend = 0;
        CHECK_EQ(pPeek->_CollectWindows(), S_OK);
        CHECK_EQ(back.Data()->m_flags3 & (WD3_PEEK_NO_CLONE_A | WD3_PEEK_NO_CLONE_B), WD3_PEEK_NO_CLONE_B);
        CHECK_EQ(front.Data()->m_flags3 & (WD3_PEEK_NO_CLONE_A | WD3_PEEK_NO_CLONE_B), 0);
        CHECK_EQ(pPeek->m_cClones, 2);
        pPeek->m_fActive = 1;
        CHECK_EQ(pPeek->_FadeOutToGlass(nullptr), S_OK);
        CHECK(pPeek->m_windows[0].pCloneA != nullptr && pPeek->m_windows[1].pCloneA != nullptr);

        // A third one shown during the peek takes neither clone away.
        late.m_fVisible = false;
        fixture.Create(late);
        CHECK_EQ(fixture.m_pList->ClientMarginsChange(&late), S_OK);
        late.m_fVisible = true;
        CHECK_EQ(fixture.m_pList->ShowHide(&late), S_OK);
        CHECK_EQ(pPeek->m_windows.GetCount(), 3);
        CHECK(pPeek->m_windows[0].pWindowData == late.Data());
        for (UINT i = 0; i < pPeek->m_windows.GetCount(); i++)
            CHECK(pPeek->m_windows[i].pCloneA != nullptr);
        CHECK_EQ(pPeek->m_pCloneContainerA->m_children.GetCount(), 3);

        bool fDirty = false;
        CHECK_EQ(pPeek->_FadeInToNormal(), S_OK);
        pPeek->m_fActive = 0;
        CHECK_EQ(CDesktopManagerTestAccess::UpdateGlobalTime(0.3, &fDirty), S_OK);
        CHECK_EQ(pDesk->m_pSceneRootVisual->RenderRecursive(), S_OK);
        CHECK_EQ(pPeek->m_windows.GetCount(), 0);

        pDesk->m_pSceneRootVisual->RemoveChild(pPeek);
        FakeWindow *rgpDestroy[3] = { &late, &front, &back };
        for (FakeWindow *pWindow : rgpDestroy)
            fixture.Destroy(*pWindow);
        for (HWND hwnd : rghwnd)
            DestroyWindow(hwnd);
        pDesk->m_pLivePreview = pFixturePreview;
        pPeek->Release();
    }
    ReleaseInterface(CTopLevelWindow::s_pbsEnvironmentMap);
    CHECK_EQ(FakeDwmcore::CountLiveHandles(), theme.m_cBaseHandles);
}

// OpenDWM (PORT10): the peek stays under the taskbar. The scene is the 10240 VM's for a thumbnail's peek (explorer
// raised the taskbar first; docs/CLivePreview.md, "the peek's target"): explorer names a cloaked CoreWindow under the
// taskbar, which keeps a hidden visual there, as on 10240 (CWindowList::CloakChange); a hidden topmost tooltip is below
// it, the thumbnail window above the taskbar, and udwm's peek input window (never shown) on top. Activate's original
// code then places the peek, and the taskbar moving between bands leaves it above.
TEST(CLivePreview_PeekStaysUnderTaskbar)
{
    SyntheticTheme theme;
    MakeBitmap(16, 16, &CTopLevelWindow::s_pbsEnvironmentMap);
    {
        WindowListFixture fixture;
        CDesktopManager *pDesk = fixture.m_pDesk;
        CLivePreview *pFixturePreview = pDesk->m_pLivePreview;
        TestLivePreview *pPeek = HeapNew<TestLivePreview>();
        CHECK_EQ(pPeek->Initialize(g_pFakeChannel), S_OK);
        pDesk->m_pLivePreview = pPeek;

        // Bottom to top.
        FakeWindow app((HWND)0x100, { 100, 600, 700, 1000 });     // overlaps the taskbar
        FakeWindow tip((HWND)0x200, { 0, 0, 50, 20 });
        FakeWindow core((HWND)0x300, { 0, 0, 1718, 929 });
        FakeWindow tray((HWND)0x400, { 0, 889, 1718, 929 });
        FakeWindow thumb((HWND)0x500, { 500, 700, 700, 889 });
        FakeWindow hook((HWND)0x600, { 0, 0, 0, 0 });
        app.m_style = WS_VISIBLE | WS_OVERLAPPEDWINDOW;
        FakeWindow *rgpTopmost[5] = { &tip, &core, &tray, &thumb, &hook };
        for (FakeWindow *pWindow : rgpTopmost)
        {
            pWindow->m_exStyle = WS_EX_TOPMOST | WS_EX_TOOLWINDOW;
            pWindow->m_style = WS_VISIBLE | WS_POPUP;
        }
        core.m_fCloaked = true;     // shown, cloaked
        hook.m_fVisible = false;    // never shown
        FakeWindow *rgpWindows[6] = { &app, &tip, &core, &tray, &thumb, &hook };
        for (FakeWindow *pWindow : rgpWindows)
            fixture.Create(*pWindow);
        tip.m_style &= ~WS_VISIBLE;
        tip.m_fVisible = false;
        CHECK_EQ(fixture.m_pList->ShowHide(&tip), S_OK);
        tray.Data()->m_flags2 |= WD2_EXCLUDED_FROM_PEEK;    // as explorer sets it
        thumb.Data()->m_flags2 |= WD2_EXCLUDED_FROM_PEEK;
        CHECK_EQ(fixture.SceneCount(), 5);                  // app, tip (hidden), core (cloaked), tray, thumb
        CHECK(hook.Data()->m_pTopLevel == nullptr);
        CTopLevelWindow *pCore = core.Data()->m_pTopLevel;
        CHECK(pCore && !(pCore->m_pContentVisual->m_stateFlags & VISUAL_STATE_CONNECTED));

        // Activate's steps for the window explorer names: its visual is the target (Activate's original code).
        pPeek->m_pTargetTopLevel = pCore;
        CHECK_EQ(pPeek->_CollectWindows(), S_OK);
        CHECK_EQ(pPeek->m_windows.GetCount(), 1);           // the cloaked window is not peeked
        pPeek->m_fActive = 1;
        CHECK_EQ(pPeek->_FadeOutToGlass(nullptr), S_OK);
        CHECK_EQ(pPeek->_AnimateOpaqueVisuals(true, app.Data()), S_OK);
        CTopLevelWindow *pOpaque = pPeek->m_opaqueWindows[0].pVisual;
        auto checkScene = [&](CVisual *p0, CVisual *p1, CVisual *p2, CVisual *p3, CVisual *p4, CVisual *p5, CVisual *p6)
        {
            CVisual *rgp[7] = { p0, p1, p2, p3, p4, p5, p6 };
            CHECK_EQ(fixture.SceneCount(), 7);
            for (UINT i = 0; i < 7; i++)
                CHECK(fixture.SceneChild(i) == rgp[i]);
        };
        CVisual *pApp = app.Data()->m_pTopLevel;
        CVisual *pTip = tip.Data()->m_pTopLevel;
        CVisual *pTray = tray.Data()->m_pTopLevel;
        CVisual *pThumb = thumb.Data()->m_pTopLevel;
        checkScene(pApp, pTip, pPeek, pOpaque, pCore, pTray, pThumb);

        // The taskbar moves up, over its thumbnail window: the peek stays under both.
        CHECK_EQ(fixture.m_pList->ZOrder(&tray, &thumb), S_OK);
        checkScene(pApp, pTip, pPeek, pOpaque, pCore, pThumb, pTray);

        // It goes back down, right above the CoreWindow: right above its hidden visual, so above the peek.
        CHECK_EQ(fixture.m_pList->ZOrder(&tray, &core), S_OK);
        checkScene(pApp, pTip, pPeek, pOpaque, pCore, pTray, pThumb);

        // Fade back and tear down.
        bool fDirty = false;
        CHECK_EQ(pPeek->_FadeInToNormal(), S_OK);
        pPeek->m_fActive = 0;
        CHECK_EQ(CDesktopManagerTestAccess::UpdateGlobalTime(0.3, &fDirty), S_OK);
        CHECK_EQ(pDesk->m_pSceneRootVisual->RenderRecursive(), S_OK);
        CHECK_EQ(pPeek->m_opaqueWindows.GetCount(), 0);
        CHECK_EQ(fixture.SceneCount(), 6);

        pDesk->m_pSceneRootVisual->RemoveChild(pPeek);
        FakeWindow *rgpDestroy[6] = { &hook, &thumb, &tray, &core, &tip, &app };
        for (FakeWindow *pWindow : rgpDestroy)
            fixture.Destroy(*pWindow);
        pDesk->m_pLivePreview = pFixturePreview;
        pPeek->Release();
    }
    ReleaseInterface(CTopLevelWindow::s_pbsEnvironmentMap);
    CHECK_EQ(FakeDwmcore::CountLiveHandles(), theme.m_cBaseHandles);
}

// ---- Flip3D ----------------------------------------------------------------------------------------------

// The steps of EnterViewEncrypted without the input-hook window (it creates a real window and takes the hotkeys).
class TestFlip3D : public CFlip3D
{
public:
    using CFlip3D::Initialize;
    using CFlip3D::QualifiesForView;
    using CFlip3D::ShouldBeHidden;

    void EnterForTest()
    {
        CDesktopManager *pDesk = Desk();
        m_rcVirtualScreen = { pDesk->m_vsLeft, pDesk->m_vsTop, pDesk->m_vsLeft + pDesk->m_vsWidth,
                              pDesk->m_vsTop + pDesk->m_vsHeight };
        CHECK_EQ(UpdateMonitorRect(), S_OK);
        CHECK_EQ(pDesk->m_pSceneRootVisual->AddChild(this, true), S_OK);
        LIST_ENTRY *pHead = &pDesk->m_pWindowList->m_listHead;
        for (LIST_ENTRY *pLink = pHead->Blink; pLink != pHead; pLink = pLink->Blink)
        {
            if (QualifiesForView((CWindowData *)pLink))
                CHECK_EQ(AddNewWindowToBack((CWindowData *)pLink), S_OK);
        }
        m_pHomeWindow = GetFrontWindow();
        SetDirtyFlags(FLIP3D_DIRTY_STRUCTURE);
        CHECK_EQ(ActivateTimeline(&m_pEnterExitTimeline, 0.25, 0.0f, 1.0f, 0), S_OK);
        SetDirtyFlags(FLIP3D_DIRTY_CAMERA | FLIP3D_DIRTY_MODELS);
        InitializeModelAndCamera();
        CHECK_EQ(CVisual::Create(g_pFakeChannel, &m_pBackgroundVisual), S_OK);
        CHECK_EQ(CVisual::Create(g_pFakeChannel, &m_pSceneVisual), S_OK);
        CHECK_EQ(AddChild(m_pBackgroundVisual, true), S_OK);
        CHECK_EQ(AddChild(m_pSceneVisual, true), S_OK);
        m_state = Flip3DEntering;
    }
};

static void Tick(double dt)
{
    bool fDirty = false;
    CHECK_EQ(CDesktopManagerTestAccess::UpdateGlobalTime(dt, &fDirty), S_OK);
    CHECK_EQ(Desk()->m_pSceneRootVisual->RenderRecursive(), S_OK);
}

TEST(CFlip3D_View)
{
    SyntheticTheme theme;
    {
        WindowListFixture fixture;
        CDesktopManager *pDesk = fixture.m_pDesk;
        pDesk->m_pWindowList->m_hwndShell = (HWND)-1;
        CFlip3D *pFixtureFlip3D = pDesk->m_pFlip3D;
        TestFlip3D *pFlip3D = HeapNew<TestFlip3D>();
        CHECK_EQ(pFlip3D->Initialize(g_pFakeChannel), S_OK);
        pDesk->m_pFlip3D = pFlip3D;

        FakeWindow bottom((HWND)0x100, { 10, 10, 410, 310 });
        FakeWindow middle((HWND)0x200, { 50, 50, 450, 350 });
        FakeWindow top((HWND)0x300, { 90, 90, 490, 390 });
        FakeWindow tool((HWND)0x400, { 0, 0, 100, 100 });
        tool.m_exStyle = WS_EX_TOOLWINDOW;
        FakeWindow *rgpWindows[4] = { &bottom, &middle, &top, &tool };
        for (FakeWindow *pWindow : rgpWindows)
        {
            pWindow->m_style |= WS_OVERLAPPEDWINDOW;
            fixture.Create(*pWindow);
        }
        CHECK_EQ(pDesk->m_pSceneRootVisual->RenderRecursive(), S_OK);

        // Entering: the three framed windows (not the tool window), front = top.
        UINT first = FakeDwmcore::GetCallCount();
        pFlip3D->EnterForTest();
        CHECK_EQ(pFlip3D->m_cWindows, 3);
        CHECK(pFlip3D->GetFrontWindow()->m_pWindowData == top.Data());
        CHECK(pFlip3D->GetBackWindow()->m_pWindowData == bottom.Data());
        CHECK((top.Data()->m_flags1 & WD1_IN_FLIP3D) != 0);
        CHECK((tool.Data()->m_flags1 & WD1_IN_FLIP3D) == 0);
        Tick(0.1);
        CHECK_EQ(pFlip3D->GetFrontWindow()->m_depth, 0);
        CHECK_EQ(pFlip3D->GetBackWindow()->m_depth, -2);
        // The model group: the ambient light and the three windows.
        const FakeCall *pGroup = LastCommand(MilCmdModel3DGroup, pFlip3D->m_pModelGroup->GetHandle(), first);
        CHECK(pGroup != nullptr);
        if (pGroup)
            CHECK_EQ(((const UINT *)pGroup->data)[3], 4 * sizeof(UINT));
        CHECK(LastCommand(MilCmdMatrixCamera, 0, first) != nullptr);
        CHECK(LastCommand(MilCmdScene3D, 0, first) != nullptr);
        CHECK_EQ(pFlip3D->m_state, Flip3DEntering);

        // Entered: interactive.
        Tick(0.2);
        CHECK_EQ(pFlip3D->m_state, Flip3DActive);
        CHECK(pFlip3D->m_pEnterExitTimeline == nullptr);

        // The accessible tree: three items, the front one first, located where the hit test finds it.
        CFlip3DAccessible *pAccessible = nullptr;
        CHECK_EQ(CFlip3DAccessible::Create(&pAccessible), S_OK);
        IAccessible *pIAccessible = pAccessible->GetAccessible();
        long cChildren = 0;
        CHECK_EQ(pIAccessible->get_accChildCount(&cChildren), S_OK);
        CHECK_EQ(cChildren, 3);
        VARIANT child;
        VariantInit(&child);
        child.vt = VT_I4;
        child.lVal = 1;
        long x = 0, y = 0, cx = 0, cy = 0;
        CHECK_EQ(pIAccessible->accLocation(&x, &y, &cx, &cy, child), S_OK);
        CHECK(cx > 0 && cy > 0);
        POINT ptCenter = { x + cx / 2, y + cy / 2 };
        CHECK(pFlip3D->HitTest3DScene(ptCenter) == pFlip3D->GetFrontWindow());
        VARIANT hit;
        CHECK_EQ(pIAccessible->accHitTest(ptCenter.x, ptCenter.y, &hit), S_OK);
        CHECK_EQ(hit.lVal, 1);
        VARIANT next;
        CHECK_EQ(pIAccessible->accNavigate(NAVDIR_NEXT, child, &next), S_OK);
        CHECK_EQ(next.lVal, 2);
        child.lVal = 3;
        CHECK_EQ(pIAccessible->accNavigate(NAVDIR_NEXT, child, &next), S_OK);
        CHECK_EQ(next.lVal, 1);
        VARIANT role;
        CHECK_EQ(pIAccessible->get_accRole(child, &role), S_OK);
        CHECK_EQ(role.lVal, ROLE_SYSTEM_LISTITEM);

        // Tab: one step backwards, the front window goes to the back.
        CHECK_EQ(pFlip3D->ProcessKeyboardInput(true, VK_TAB, false), S_OK);
        CHECK((pFlip3D->m_flags & FLIP3D_ROTATE_BACKWARD) != 0);
        CHECK((pFlip3D->m_flags & FLIP3D_ROTATING) != 0);
        CHECK(pFlip3D->GetFrontWindow()->m_pWindowData == middle.Data());
        CHECK(pFlip3D->m_pFlipIncoming->m_pWindowData == top.Data());
        Tick(0.1);
        CHECK((pFlip3D->m_flags & FLIP3D_ROTATING) == 0);   // past half way
        Tick(0.1);
        CHECK(pFlip3D->m_pRotateTimeline == nullptr);
        CHECK(pFlip3D->GetBackWindow()->m_pWindowData == top.Data());
        CHECK_EQ(pFlip3D->GetBackWindow()->m_depth, -2);

        // Home: back to the first front window (one step forward).
        CHECK_EQ(pFlip3D->ProcessKeyboardInput(true, VK_HOME, false), S_OK);
        CHECK_EQ(pFlip3D->m_state, Flip3DRotatingToWindow);
        CHECK(pFlip3D->GetFrontWindow()->m_pWindowData == top.Data());
        Tick(0.2);
        Tick(0.01);
        CHECK_EQ(pFlip3D->m_state, Flip3DActive);
        CHECK(pFlip3D->m_pRotateTarget == nullptr);

        // A window closing during the view leaves it.
        fixture.Destroy(bottom);
        CHECK_EQ(pFlip3D->m_cWindows, 2);
        cChildren = 0;
        CHECK_EQ(pIAccessible->get_accChildCount(&cChildren), S_OK);
        CHECK_EQ(cChildren, 2);
        pIAccessible->Release();

        // Escape: the view fades out and closes; the windows are back.
        CHECK_EQ(pFlip3D->ProcessKeyboardInput(true, VK_ESCAPE, false), S_OK);
        CHECK_EQ(pFlip3D->m_state, Flip3DExiting);
        Tick(0.3);
        CHECK_EQ(pFlip3D->m_state, Flip3DIdle);
        CHECK_EQ(pFlip3D->m_cWindows, 0);
        CHECK(pFlip3D->GetParent() == nullptr);
        CHECK((top.Data()->m_flags1 & WD1_IN_FLIP3D) == 0);
        CHECK_EQ(pDesk->m_globalTimeVisuals.GetCount(), 0);

        FakeWindow *rgpDestroy[3] = { &tool, &top, &middle };
        for (FakeWindow *pWindow : rgpDestroy)
            fixture.Destroy(*pWindow);
        pDesk->m_pFlip3D = pFixtureFlip3D;
        pFlip3D->Release();
        ReleaseInterface(pDesk->m_pSharedAmbientLight);
    }
    CHECK_EQ(FakeDwmcore::CountLiveHandles(), theme.m_cBaseHandles);
}

TEST(IntersectRayTriangle_Hit)
{
    D2DVector3 triangle[3] = { D2DVector3(0, 0, 0), D2DVector3(1, 0, 0), D2DVector3(0, 1, 0) };
    D2DVector3 origin(0.25f, 0.25f, 1.0f);
    D2DVector3 direction(0.0f, 0.0f, -1.0f);
    double t = 0, u = 0, v = 0;
    CHECK(IntersectRayTriangle(origin, direction, triangle, &t, &u, &v));
    CHECK_NEAR(t, 1.0, 1e-6);
    CHECK_NEAR(u, 0.25, 1e-6);
    CHECK_NEAR(v, 0.25, 1e-6);
    D2DVector3 miss(0.75f, 0.75f, 1.0f);
    CHECK(!IntersectRayTriangle(miss, direction, triangle, &t, &u, &v));
}

// ---- Cloaked windows (OpenDWM, PORT10) -------------------------------------------------------------------

// Whether the window's own visual is on screen (connected).
static bool IsShown(const FakeWindow &window)
{
    const CTopLevelWindow *pTopLevel = window.Data()->m_pTopLevel;
    return pTopLevel && (pTopLevel->m_pContentVisual->m_stateFlags & VISUAL_STATE_CONNECTED);
}

// As 10240's udwm: a shown, cloaked window is visible to udwm and has its visual in the scene, hidden; it gets no show
// transition, and shows again at once when uncloaked; Aero Peek and Flip3D leave it out, and nothing that shows a
// window's visual (RestoreWindow here) shows it. On Windows 7 the state is never read: its dwmredir has no IsCloaked.
TEST(CWindowList_Cloaked)
{
    WindowListFixture fixture;
    SyntheticTheme theme;
    CDesktopManager *pDesk = Desk();
    pDesk->m_bMinAnimateEnabled = 1;    // a new window would get its show transition
    pDesk->m_maxConcurrentTransitions = 10;
    CDesktopManagerTestAccess::SetFeatureEnabled(DwmFeatureAnimatedTransitions, true);
    TestLivePreview *pPeek = HeapNew<TestLivePreview>();
    TestFlip3D *pFlip3D = HeapNew<TestFlip3D>();
    CHECK_EQ(pPeek->Initialize(g_pFakeChannel), S_OK);
    CHECK_EQ(pFlip3D->Initialize(g_pFakeChannel), S_OK);

    FakeWindow window((HWND)0x100, { 100, 50, 500, 350 });
    window.m_style = WS_OVERLAPPEDWINDOW | WS_VISIBLE;
    window.m_fCloaked = true;
    fixture.Create(window);
    CWindowData *pData = window.Data();
    CHECK(pData->IsVisible() && pData->IsCloaked());
    CHECK(pData->m_pTopLevel && pData->m_pTopLevel->GetParent() == pDesk->m_pSceneRootVisual);
    CHECK(!IsShown(window));
    CHECK(pData->m_p3D->m_pTimeline == nullptr);
    CHECK(!pPeek->_IsEligibleForLivePreview(pData));
    CHECK(!pFlip3D->QualifiesForView(pData));

    // Uncloaked: shown at once, without a transition.
    window.m_fCloaked = false;
    CHECK_EQ(fixture.m_pList->CloakChange(&window), S_OK);
    CHECK(!pData->IsCloaked() && IsShown(window));
    CHECK(pData->m_p3D->m_pTimeline == nullptr);
    CHECK(pPeek->_IsEligibleForLivePreview(pData));
    CHECK(pFlip3D->QualifiesForView(pData));

    // Cloaked again: hidden where it is, and it stays hidden when something shows it.
    window.m_fCloaked = true;
    CHECK_EQ(fixture.m_pList->CloakChange(&window), S_OK);
    CHECK(pData->IsCloaked() && !IsShown(window));
    CHECK(pData->m_pTopLevel->GetParent() == pDesk->m_pSceneRootVisual);
    RestoreWindow(pData);
    CHECK(!IsShown(window));

    // Windows 7: the slot is not called, and a new window is a new window (here, with its show transition).
    Platform::SetOsBuildForTests(Platform::c_buildWin7Sp1);
    FakeWindow win7((HWND)0x200, { 120, 70, 520, 370 });
    win7.m_style = WS_OVERLAPPEDWINDOW | WS_VISIBLE;
    win7.m_fCloaked = true;
    fixture.Create(win7);
    Platform::SetOsBuildForTests(Platform::GetRealOsBuild());
    CHECK(!win7.Data()->IsCloaked());
    CHECK_EQ(win7.Data()->m_p3D->m_animation, CTopLevelWindow3D::AnimationShow);
    CHECK_EQ(win7.Data()->m_p3D->ShowWindow(false, false), S_OK);

    pDesk->m_bMinAnimateEnabled = 0;
    fixture.Destroy(win7);
    fixture.Destroy(window);
    pPeek->Release();
    pFlip3D->Release();
    ReleaseInterface(pDesk->m_pSharedAmbientLight);
    CHECK_EQ(pDesk->m_cWindowTransitions, 0);
    CDesktopManagerTestAccess::SetFeatureEnabled(DwmFeatureAnimatedTransitions, false);
}

// PORT10: docs/dpi-plan.md. A window is scaled about its monitor's origin and takes its frame's metrics from its own DPI,
// at once when win32k says a new one. The expectations are the genuine 19041 DWM's (shared/dpi19041/windows): an unaware
// 276x208 window with a 260x170 client is 414x312 at 150%, its client 390x255 at (12, 45).
TEST(CWindowList_WindowDpi)
{
    SyntheticTheme theme;
    {
        WindowListFixture fixture;
        CVisual *pScene = fixture.m_pDesk->m_pSceneRootVisual;
        FakeWindow window((HWND)0x100, { 1100, 60, 1376, 268 });
        window.m_style = WS_OVERLAPPEDWINDOW | WS_VISIBLE;
        window.m_fDpiAware = true;
        fixture.Create(window);
        CWindowData *pData = window.Data();
        CHECK_EQ(fixture.m_pList->ClientMarginsChange(&window), S_OK);
        CHECK_EQ(pScene->RenderRecursive(), S_OK);
        const RECT rcPlain = { 1100, 60, 1376, 268 };
        CHECK(EqualRect(&pData->m_rcVisual, &rcPlain));

        // The monitor to the right, 1024 pixels of the window's in and 1920 of the screen's.
        window.m_dpi = { 1.5, 144, { 1024, 0 }, { 1920, 10 }, 96, 0 };
        CHECK_EQ(fixture.m_pList->DpiChange(&window), S_OK);
        CHECK_EQ(pScene->RenderRecursive(), S_OK);
        const RECT rcScaled = { 1920 + 114, 10 + 90, 1920 + 114 + 414, 10 + 90 + 312 };
        CHECK(EqualRect(&pData->m_rcVisual, &rcScaled));
        CHECK_EQ(pData->m_margClientScaled[0], 12);
        CHECK_EQ(pData->m_margClientScaled[2], 45);
        CHECK_EQ(414 - pData->m_margClientScaled[0] - pData->m_margClientScaled[1], 390);
        CHECK_EQ(312 - pData->m_margClientScaled[2] - pData->m_margClientScaled[3], 255);

        // One space for the whole display: the origins do not count.
        window.m_dpi.flags = WINDOW_DPI::UniformSpace;
        CHECK_EQ(fixture.m_pList->DpiChange(&window), S_OK);
        const RECT rcUniform = { 1650, 90, 1650 + 414, 90 + 312 };
        CHECK(EqualRect(&pData->m_rcVisual, &rcUniform));
        fixture.Destroy(window);
    }
    CHECK_EQ(FakeDwmcore::CountLiveHandles(), theme.m_cBaseHandles);
}

namespace
{
int WINAPI FakeGetSystemMetricsForDpi(int index, UINT dpi) { return index * 1000 + dpi; }
BOOL WINAPI FakeGetDpiForMonitor(HMONITOR, int, UINT *pdpiX, UINT *pdpiY)
{
    *pdpiX = *pdpiY = 192;
    return TRUE;
}
BOOL WINAPI FakeSystemParametersInfoForDpi(UINT, UINT, void *pv, UINT, UINT dpi)
{
    ((NONCLIENTMETRICSW *)pv)->iCaptionHeight = dpi;
    return TRUE;
}
}

// PORT10: FrameMetrics. DPI 0 is the session's metrics (Windows 7); another DPI's come from user32 where it has the
// functions, and are the session's scaled where it has not (10240).
TEST(FrameMetrics_PerDpi)
{
    CDesktopManager *pDesk = Desk();
    pDesk->m_nonClientMetrics.iCaptionHeight = 22;
    pDesk->m_nonClientMetrics.iSmCaptionHeight = 18;
    pDesk->m_nonClientMetrics.lfCaptionFont.lfHeight = -12;
    HDC hdc = GetDC(nullptr);
    const UINT dpiSystem = GetDeviceCaps(hdc, LOGPIXELSY);
    ReleaseDC(nullptr, hdc);

    Platform::SetOsBuildForTests(Platform::c_build10240);
    FrameMetrics::Reset();
    CHECK(&FrameMetrics::NonClient(0) == &pDesk->m_nonClientMetrics);
    CHECK_EQ(FrameMetrics::SystemMetric(SM_CYSIZE, 0), GetSystemMetrics(SM_CYSIZE));
    CHECK_EQ(FrameMetrics::NonClient(2 * dpiSystem).iCaptionHeight, 44);
    CHECK_EQ(FrameMetrics::NonClient(2 * dpiSystem).iSmCaptionHeight, 36);
    CHECK_EQ(FrameMetrics::NonClient(2 * dpiSystem).lfCaptionFont.lfHeight, -24);
    CHECK_EQ(FrameMetrics::SystemMetric(SM_CXSMICON, 2 * dpiSystem), 2 * GetSystemMetrics(SM_CXSMICON));
    CHECK_EQ(FrameMetrics::SystemMetric(SM_CYDLGFRAME, 2 * dpiSystem), GetSystemMetrics(SM_CYDLGFRAME));

    // The glyph size of each DPI is its own, and forgotten with the metrics.
    FrameMetrics::GlyphSet(0) = 1;
    FrameMetrics::GlyphSet(144) = 2;
    CHECK_EQ(FrameMetrics::GlyphSet(192), -1);
    CHECK_EQ(FrameMetrics::GlyphSet(144), 2);
    CHECK_EQ(FrameMetrics::GlyphSet(0), 1);
    FrameMetrics::Reset();
    CHECK_EQ(FrameMetrics::GlyphSet(144), -1);
    CHECK_EQ(FrameMetrics::GlyphSet(0), -1);

    Platform::SetOsBuildForTests(Platform::c_build19041);
    *Platform::SlotForTests("GetSystemMetricsForDpi") = reinterpret_cast<void *>(&FakeGetSystemMetricsForDpi);
    *Platform::SlotForTests("SystemParametersInfoForDpi") = reinterpret_cast<void *>(&FakeSystemParametersInfoForDpi);
    FrameMetrics::Reset();
    CHECK_EQ(FrameMetrics::SystemMetric(SM_CYSIZE, 144), SM_CYSIZE * 1000 + 144);
    CHECK_EQ(FrameMetrics::NonClient(120).iCaptionHeight, 120);
    CHECK_EQ(FrameMetrics::NonClient(144).iCaptionHeight, 144);

    // What a monitor's own DPI scales; Windows 7 has the session's only.
    HMONITOR hMonitor = MonitorFromWindow(nullptr, MONITOR_DEFAULTTOPRIMARY);
    *Platform::SlotForTests("GetDpiForMonitorInternal") = reinterpret_cast<void *>(&FakeGetDpiForMonitor);
    CHECK_NEAR(FrameMetrics::MonitorScale(hMonitor), 2.0, 0);
    CHECK_NEAR(FrameMetrics::MonitorScale(nullptr), 1.0, 0);
    Platform::SetOsBuildForTests(Platform::c_buildWin7Sp1);
    CHECK(Platform::SlotForTests("GetDpiForMonitorInternal") == nullptr);
    CHECK_NEAR(FrameMetrics::MonitorScale(hMonitor), 1.0, 0);

    Platform::SetOsBuildForTests(Platform::GetRealOsBuild());
    FrameMetrics::Reset();
}

// PORT10: the Aero Snap sheet's frame and the ripple follow the DPI of the monitor they are on.
TEST(CWindowArrangement_MonitorDpi)
{
    SyntheticTheme theme;
    {
        WindowListFixture fixture;
        fixture.m_pDesk->m_bMinAnimateEnabled = 1;
        FakeWindow window((HWND)0x100, { 300, 200, 700, 500 });
        window.m_style = WS_VISIBLE | WS_OVERLAPPEDWINDOW;
        fixture.Create(window);
        void *pv = WPF::g_pProcessHeap->Alloc(sizeof(CWindowArrangementTransition));
        CWindowArrangementTransition *pTransition = new (pv) CWindowArrangementTransition();
        fixture.m_pList->m_pArrangement = pTransition;
        TestRipple *pRipple = HeapNew<TestRipple>();
        CHECK_EQ(pRipple->InitForTest(), S_OK);
        pTransition->m_pRipple = pRipple;

        Platform::SetOsBuildForTests(Platform::c_build19041);
        *Platform::SlotForTests("GetDpiForMonitorInternal") = reinterpret_cast<void *>(&FakeGetDpiForMonitor);
        MILCMD_DWM_WINDOWARRANGEMENTNOTIFICATION message = {};
        message.Type = DWMCMD_WINDOWARRANGEMENT;
        message.hwnd = (HWND)0x100;
        message.rcTarget = { 0, 0, 960, 1040 };
        message.ptGrab = { 400, 3 };
        CHECK_EQ(fixture.m_pList->OnWindowArrangementStart(&message), S_OK);
        CAnimatedGlassSheet *pSheet = pTransition->m_pSheet;
        CHECK_EQ(pSheet->m_insets.cxLeftWidth, 16);         // 8-pixel synthetic parts
        CHECK_EQ(pSheet->m_insets.cyBottomHeight, 16);
        CHECK_EQ(pRipple->m_pImage->m_insetFromParent.cxLeftWidth, 400 - 20);
        CHECK_EQ(pRipple->m_pImage->m_insetFromParent.cyTopHeight, 3 - 10);
        Platform::SetOsBuildForTests(Platform::GetRealOsBuild());

        CHECK_EQ(fixture.m_pList->OnWindowArrangementEnd(&message), S_OK);
        pSheet->StopAnimation();
        pRipple->Stop();
        fixture.m_pDesk->m_pSceneRootVisual->RemoveChild(pSheet);
        fixture.m_pDesk->m_pSceneRootVisual->RemoveChild(pRipple);
        fixture.Destroy(window);
        fixture.m_pDesk->m_bMinAnimateEnabled = 0;
    }
    CHECK_EQ(FakeDwmcore::CountLiveHandles(), theme.m_cBaseHandles);
}

// PORT10: docs/accent-plan.md. The record keeps the window's accent policy, read when the record is made and at each
// AccentPolicyChange; the window's visual has the accent canvas while the policy draws. On Windows 7 the policy is never
// read: its dwmredir has no GetAccentPolicy.
TEST(CWindowList_AccentPolicy)
{
    SyntheticTheme theme;
    {
        WindowListFixture fixture;
        CVisual *pScene = fixture.m_pDesk->m_pSceneRootVisual;
        const ACCENT_POLICY taskbar = { ACCENT_STATE_TRANSLUCENT, 0x13, 0xD9000000, 0 };     // the census's taskbar
        FakeWindow window((HWND)0x100, { 100, 50, 500, 350 });
        window.m_style = WS_POPUP | WS_VISIBLE;
        window.m_accent = taskbar;
        fixture.Create(window);
        CWindowData *pData = window.Data();
        CHECK(memcmp(&pData->m_accent, &taskbar, sizeof(taskbar)) == 0);
        CHECK_EQ(pScene->RenderRecursive(), S_OK);
        CTopLevelWindow *pWindow = pData->m_pTopLevel;
        CHECK(pWindow != nullptr && pWindow->m_pAccentCanvas != nullptr);
        CHECK(pWindow->m_pContentVisual->m_children.GetAt(0) == pWindow->m_pAccentCanvas);

        // Disabled, as Start sets it when it closes: the canvas goes.
        const ACCENT_POLICY closed = { 0, 0x400, 0, 0 };
        window.m_accent = closed;
        CHECK_EQ(fixture.m_pList->AccentPolicyChange(&window), S_OK);
        CHECK(memcmp(&pData->m_accent, &closed, sizeof(closed)) == 0);
        CHECK_EQ(pScene->RenderRecursive(), S_OK);
        CHECK(pWindow->m_pAccentCanvas == nullptr);

        // And back. A popup has no frame glass; its client blur still goes above the accent.
        window.m_accent = taskbar;
        CHECK_EQ(fixture.m_pList->AccentPolicyChange(&window), S_OK);
        CHECK_EQ(pScene->RenderRecursive(), S_OK);
        CHECK(pWindow->m_pAccentCanvas != nullptr);
        CHECK(pWindow->m_pBlurCanvas == nullptr);
        pData->m_flags1 |= WD1_BLURBEHIND;
        pWindow->OnBlurBehindUpdated();
        CHECK_EQ(pScene->RenderRecursive(), S_OK);
        CHECK(pWindow->m_pClientBlurCanvas != nullptr);
        CHECK(pWindow->m_pContentVisual->m_children.GetAt(0) == pWindow->m_pAccentCanvas);
        CHECK(pWindow->m_pContentVisual->m_children.GetAt(1) == pWindow->m_pClientBlurCanvas);
        pData->m_flags1 &= ~WD1_BLURBEHIND;

        // Windows 7: a new window's record has no accent.
        Platform::SetOsBuildForTests(Platform::c_buildWin7Sp1);
        FakeWindow win7((HWND)0x200, { 120, 70, 520, 370 });
        win7.m_style = WS_POPUP | WS_VISIBLE;
        win7.m_accent = taskbar;
        fixture.Create(win7);
        Platform::SetOsBuildForTests(Platform::GetRealOsBuild());
        CHECK_EQ(win7.Data()->m_accent.dwState, 0u);
        CHECK_EQ(pScene->RenderRecursive(), S_OK);
        CHECK(win7.Data()->m_pTopLevel != nullptr && win7.Data()->m_pTopLevel->m_pAccentCanvas == nullptr);

        fixture.Destroy(win7);
        fixture.Destroy(window);
    }
    CHECK_EQ(FakeDwmcore::CountLiveHandles(), theme.m_cBaseHandles);
}

// PORT10: docs/accent-plan.md section 9. 19041's state 4, acrylic, keeps its flags and colour and draws Windows 7 glass
// as state 3 does, without the environment map: the 19041 taskbar's form tinted with its colour (flag 2), without flag 2
// in the window's colorization. A state 3 after it gets the map, a state 4 after that loses it. 10240 has no state 4:
// the record gets none, and nothing is drawn.
TEST(CWindowList_AcrylicAccent)
{
    SyntheticTheme theme;
    {
        WindowListFixture fixture;
        CVisual *pScene = fixture.m_pDesk->m_pSceneRootVisual;
        Platform::SetOsBuildForTests(Platform::c_build19041);
        const ACCENT_POLICY taskbar = { ACCENT_STATE_ACRYLIC, 0x13, 0xC4000000, 0 };     // the 19041 census's taskbar
        FakeWindow window((HWND)0x100, { 100, 50, 500, 350 });
        window.m_style = WS_POPUP | WS_VISIBLE;
        window.m_accent = taskbar;
        fixture.Create(window);
        CWindowData *pData = window.Data();
        CHECK(memcmp(&pData->m_accent, &taskbar, sizeof(taskbar)) == 0);
        CHECK(pData->HasAccent());
        CHECK_EQ(pScene->RenderRecursive(), S_OK);
        CTopLevelWindow *pWindow = pData->m_pTopLevel;
        CHECK(pWindow != nullptr);
        if (pWindow)
        {
            CHECK(pWindow->m_pAccentCanvas != nullptr);
            CHECK(pWindow->m_pAccentColorRes != nullptr);   // the tint
            CHECK(pWindow->m_pAccentBrush == nullptr);
            CHECK(pWindow->m_pAccentEnvMapImage == nullptr);

            // Without flag 2: the window's colorization.
            const ACCENT_POLICY plain = { ACCENT_STATE_ACRYLIC, 0, 0x802020C0, 0 };
            window.m_accent = plain;
            CHECK_EQ(fixture.m_pList->AccentPolicyChange(&window), S_OK);
            CHECK_EQ(pData->m_accent.dwState, (DWORD)ACCENT_STATE_ACRYLIC);
            CHECK_EQ(pScene->RenderRecursive(), S_OK);
            CHECK(pWindow->m_pAccentCanvas != nullptr && pWindow->m_pAccentColorRes == nullptr);
            CHECK(pWindow->m_pAccentEnvMapImage == nullptr);

            // State 3 has the map; state 4 after it takes it away.
            window.m_accent.dwState = ACCENT_STATE_GLASS;
            CHECK_EQ(fixture.m_pList->AccentPolicyChange(&window), S_OK);
            CHECK_EQ(pScene->RenderRecursive(), S_OK);
            CHECK(pWindow->m_pAccentEnvMapImage != nullptr);
            window.m_accent = plain;
            CHECK_EQ(fixture.m_pList->AccentPolicyChange(&window), S_OK);
            CHECK_EQ(pScene->RenderRecursive(), S_OK);
            CHECK(pWindow->m_pAccentCanvas != nullptr && pWindow->m_pAccentEnvMapImage == nullptr);

            // 10240: state 4 is none, and draws nothing.
            Platform::SetOsBuildForTests(Platform::c_build10240);
            CHECK_EQ(fixture.m_pList->AccentPolicyChange(&window), S_OK);
            CHECK_EQ(pData->m_accent.dwState, 0u);
            CHECK(!pData->HasAccent());
            CHECK_EQ(pScene->RenderRecursive(), S_OK);
            CHECK(pWindow->m_pAccentCanvas == nullptr);
        }
        Platform::SetOsBuildForTests(Platform::GetRealOsBuild());
        fixture.Destroy(window);
    }
    CHECK_EQ(FakeDwmcore::CountLiveHandles(), theme.m_cBaseHandles);
}

// PORT10: docs/accent-plan.md section 9. DirectComposition's backdrops get the glass of an active, normal window's frame
// (frame 0): its colours and balances in the user's colorization, as that frame's glass resources carry them, and the
// opaque blend; one composition command.
TEST(CDesktopManager_BackdropGlass)
{
    SyntheticTheme theme;
    CDesktopManager *pDesk = Desk();
    const CGlassColorizationParameters saved = pDesk->m_colorization;
    pDesk->m_colorization.m_color = 0xFF0000FF;     // blue (ARGB)
    pDesk->m_colorization.m_colorBalance = 40;
    pDesk->m_colorization.m_afterglowBalance = 10;
    pDesk->m_colorization.m_blurBalance = 50;
    WindowFrame *pFrame = CTopLevelWindow::s_rgpwfWindowFrames[0];

    for (UINT opaque = 0; opaque < 2; opaque++)
    {
        pDesk->m_colorization.m_opaqueBlend = opaque;
        const UINT cCalls = FakeDwmcore::GetCallCount();
        pDesk->UpdateBackdropGlass();
        CHECK_EQ(FakeDwmcore::GetCallCount(), cCalls + 1);
        const FakeCall &call = FakeDwmcore::GetCall(cCalls);
        const MILCMD_COMPOSITION_SETBACKDROPGLASS *pCmd = (const MILCMD_COMPOSITION_SETBACKDROPGLASS *)call.data;
        CHECK(call.kind == FakeCommand && call.pChannel == g_pFakeChannel);
        CHECK_EQ(call.cbHeader, (UINT)sizeof(MILCMD_COMPOSITION_SETBACKDROPGLASS));
        CHECK_EQ(pCmd->Type, (UINT)MilCmdCompositionSetBackdropGlass);

        CGlassColorizationParameters parameters;
        pDesk->GetEffectiveGlassColorizationParameters(false, false, false, pFrame->m_colorizationAlpha, &parameters);
        CHECK_EQ(parameters.m_opaqueBlend, opaque);
        D3DCOLORVALUE color, afterglow;
        parameters.GetColor_scRGB(&color);
        parameters.GetAfterglow_scRGB(&afterglow);
        CHECK(memcmp(&pCmd->glassColor, &color, sizeof(color)) == 0);
        CHECK(memcmp(&pCmd->afterglowColor, &afterglow, sizeof(afterglow)) == 0);
        CHECK(pCmd->colorBalance == (float)parameters.m_colorBalance / 100.0f);
        CHECK(pCmd->afterglowBalance == (float)parameters.m_afterglowBalance / 100.0f);
        CHECK(pCmd->blurBalance == (float)parameters.m_blurBalance / 100.0f);
        CHECK_EQ(pCmd->fOpaqueBlend, opaque);
    }
    pDesk->m_colorization = saved;
}

// PROTOCOL 1.3 (docs/accent-plan.md section 3, flag 0x200): OpenDWM's 0x4F00001B, through the dispatcher as dwmredir
// hands it over, gives the window's record the rectangle its accent is clipped to, and the accent is drawn again. It
// may come before the kernel's accent message, as the two travel apart (the taskbar thumbnails set state 3, then the
// rectangle): the record keeps it. The accent going away takes it; an empty one clears it. A window udwm does not know is
// no failure; a message of the wrong size is refused.
TEST(CWindowList_AccentBlurRect)
{
    SyntheticTheme theme;
    {
        WindowListFixture fixture;
        CVisual *pScene = fixture.m_pDesk->m_pSceneRootVisual;
        FakeWindow window((HWND)0x100, { 0, 697, 1718, 903 });     // the census's TaskListThumbnailWnd
        window.m_style = WS_POPUP | WS_VISIBLE;
        fixture.Create(window);
        CWindowData *pData = window.Data();
        CTopLevelWindow *pWindow = pData->m_pTopLevel;
        CHECK(pWindow != nullptr);
        CHECK_EQ(pScene->RenderRecursive(), S_OK);

        // The rectangle first, while the window has no accent: kept, nothing to draw.
        MILCMD_DWM_REDIRECTION_ACCENTBLURRECTUPDATE message = {};
        message.Type = DWMCMD_OPENDWM_UPDATEACCENTBLURRECT;
        message.hwnd = (HWND)0x100;
        message.rc = { 545, 48, 681, 190 };
        LONG hrResult = E_FAIL;
        UINT cbReply = 7;
        CHECK_EQ(fixture.m_pList->ProcessSyncDwmMessage(DWMCMD_OPENDWM_UPDATEACCENTBLURRECT, &message, sizeof(message),
                                                        false, GetCurrentProcessId(), nullptr, &hrResult, &cbReply), S_OK);
        CHECK_EQ(hrResult, S_OK);
        CHECK_EQ(cbReply, 0u);
        CHECK(EqualRect(&pData->m_rcAccentBlur, &message.rc));
        CHECK(!pData->HasAccent());
        CHECK((pWindow->GetDirtyFlags() & CTLW_DIRTY_ACCENT) == 0);

        // Then the accent: clipped to it.
        const ACCENT_POLICY shown = { ACCENT_STATE_GLASS, 0x200, 0, 0 };
        window.m_accent = shown;
        CHECK_EQ(fixture.m_pList->AccentPolicyChange(&window), S_OK);
        CHECK(pData->IsAccentClipped());
        CHECK_EQ(pScene->RenderRecursive(), S_OK);
        CHECK(pWindow->m_pAccentCanvas != nullptr);

        // A new rectangle while it shows: the accent is drawn again.
        message.rc = { 409, 48, 817, 190 };
        CHECK_EQ(fixture.m_pList->UpdateAccentBlurRect(&message), S_OK);
        CHECK(EqualRect(&pData->m_rcAccentBlur, &message.rc));
        CHECK((pWindow->GetDirtyFlags() & CTLW_DIRTY_ACCENT) != 0);
        CHECK_EQ(pScene->RenderRecursive(), S_OK);

        // An empty one clears it.
        message.rc = { 10, 10, 10, 20 };
        CHECK_EQ(fixture.m_pList->UpdateAccentBlurRect(&message), S_OK);
        CHECK(IsRectEmpty(&pData->m_rcAccentBlur) && !pData->IsAccentClipped());

        // Hidden (state 0, as _Hide sets it): the rectangle goes with the accent.
        message.rc = { 545, 48, 681, 190 };
        CHECK_EQ(fixture.m_pList->UpdateAccentBlurRect(&message), S_OK);
        const ACCENT_POLICY hidden = { 0, 0x200, 0, 0 };
        window.m_accent = hidden;
        CHECK_EQ(fixture.m_pList->AccentPolicyChange(&window), S_OK);
        CHECK(IsRectEmpty(&pData->m_rcAccentBlur));
        CHECK_EQ(pScene->RenderRecursive(), S_OK);
        CHECK(pWindow->m_pAccentCanvas == nullptr);

        // Refused: the wrong size. A window udwm does not know: nothing happens.
        hrResult = S_OK;
        CHECK_EQ(fixture.m_pList->ProcessSyncDwmMessage(DWMCMD_OPENDWM_UPDATEACCENTBLURRECT, &message, 24, false,
                                                        GetCurrentProcessId(), nullptr, &hrResult, &cbReply), S_OK);
        CHECK_EQ(hrResult, HRESULT_FROM_WIN32(ERROR_BAD_LENGTH));
        CHECK(IsRectEmpty(&pData->m_rcAccentBlur));
        message.hwnd = (HWND)0x300;
        CHECK_EQ(fixture.m_pList->UpdateAccentBlurRect(&message), S_OK);

        fixture.Destroy(window);
    }
    CHECK_EQ(FakeDwmcore::CountLiveHandles(), theme.m_cBaseHandles);
}

// 10240 gives layered child windows sprites (a UWP frame's CoreWindow and input sink), so udwm lists them beside the
// top-level windows. Flip3D leaves them out, their frame keeps its card, and the view hides them with the other
// shown windows.
TEST(CFlip3D_ChildWindowsLeftOut)
{
    WindowListFixture fixture;
    SyntheticTheme theme;
    TestFlip3D *pFlip3D = HeapNew<TestFlip3D>();
    CHECK_EQ(pFlip3D->Initialize(g_pFakeChannel), S_OK);

    FakeWindow frame((HWND)0x100, { 279, 43, 1336, 746 });
    frame.m_style = WS_OVERLAPPEDWINDOW | WS_VISIBLE;
    fixture.Create(frame);
    FakeWindow core((HWND)0x102, { 287, 75, 1328, 738 });
    core.m_style = WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS;
    fixture.Create(core);
    FakeWindow sink((HWND)0x104, { 287, 75, 1328, 738 });
    sink.m_style = WS_CHILD | WS_VISIBLE;
    fixture.Create(sink);

    CHECK(pFlip3D->QualifiesForView(frame.Data()));
    FakeWindow *rgpChildren[2] = { &core, &sink };
    for (FakeWindow *pChild : rgpChildren)
    {
        CHECK(pChild->Data()->IsVisible() && pChild->Data()->m_pTopLevel);
        CHECK(!pFlip3D->QualifiesForView(pChild->Data()));
        CHECK(pFlip3D->ShouldBeHidden(pChild->Data()));
    }

    fixture.Destroy(sink);
    fixture.Destroy(core);
    fixture.Destroy(frame);
    pFlip3D->Release();
    ReleaseInterface(Desk()->m_pSharedAmbientLight);
    CHECK_EQ(FakeDwmcore::CountLiveHandles(), theme.m_cBaseHandles);
}
