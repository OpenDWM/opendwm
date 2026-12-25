// The window list, window records and the desktop manager's clock and scene update, driven through a
// fake IDwmWindow / IDwmRedirectionManager (dwmredir's side).

#include "platform/Platform.h"
#include "platform/UserKeys.h"
#include "Test.h"
#include "TestEnv.h"
#include "FakeDwmcore.h"
#include "CDesktopManager.h"
#include "CFlip3D.h"
#include "CIconicBitmapRegistry.h"
#include "CLivePreview.h"
#include "CThumbnailData.h"
#include "CTopLevelWindow.h"
#include "CTopLevelWindow3D.h"
#include "CVisual.h"
#include "CWindowData.h"
#include "CWindowList.h"
#include "Globals.h"
#include "FakeWindow.h"


TEST(CWindowData_Title)
{
    CWindowData *pData = HeapNew<CWindowData>();
    CHECK(pData->m_pszTitle == pData->m_szTitleInline);
    CHECK(pData->m_link.Flink == &pData->m_link);
    CHECK_NEAR(pData->m_scaleXAligned, 1.0, 0);
    CHECK_EQ(pData->m_bSourceAlpha, 0xFF);

    CHECK_EQ(pData->SetTitle(L"Short", 5), S_OK);
    CHECK(pData->m_pszTitle == pData->m_szTitleInline);
    CHECK(!wcscmp(pData->m_pszTitle, L"Short"));

    const WCHAR *pszLong = L"A window title longer than twenty-six characters";
    CHECK_EQ(pData->SetTitle(pszLong, (int)wcslen(pszLong)), S_OK);
    CHECK(pData->m_pszTitle != pData->m_szTitleInline);
    CHECK(!wcscmp(pData->m_pszTitle, pszLong));

    // Back to the inline buffer; a source shorter than the count stops at its NUL.
    CHECK_EQ(pData->SetTitle(L"Hi", 10), S_OK);
    CHECK(pData->m_pszTitle == pData->m_szTitleInline);
    CHECK(!wcscmp(pData->m_pszTitle, L"Hi"));

    FreeWindowData(pData);
}

TEST(CWindowData_PixelAlignedScale)
{
    CDesktopManager *pDesk = CDesktopManager::s_pDesktopManagerInstance;
    pDesk->m_dpiScaleX = 1.25;
    pDesk->m_dpiScaleY = 1.25;

    CWindowData *pData = HeapNew<CWindowData>();
    pData->m_rcWindow = { 0, 0, 216, 116 };     // client 200 x 100 after the margins below
    pData->m_margClientRaw = { 8, 8, 8, 8 };
    bool fChanged = false;
    pData->EstablishPixelAlignedScale(&fChanged);
    CHECK(fChanged);
    CHECK_NEAR(pData->m_scaleX, 1.25, 0);
    CHECK_NEAR(pData->m_scaleXAligned, 1.25, 0);    // 250 x 125: already whole pixels

    // 201 x 101 at 1.25 = 251.25 x 126.25: aligned up to 252 x 127 (within 2%).
    pData->m_rcWindow = { 0, 0, 217, 117 };
    pData->EstablishPixelAlignedScale(&fChanged);
    CHECK(fChanged);
    CHECK_NEAR(pData->m_scaleXAligned, 252.0 / 201.0, 1e-6);
    CHECK_NEAR(pData->m_scaleYAligned, 127.0 / 101.0, 1e-6);
    pData->EstablishPixelAlignedScale(&fChanged);
    CHECK(!fChanged);

    // DPI-aware windows are not scaled.
    pData->m_flags0 |= WD0_DPIAWARE;
    pData->EstablishPixelAlignedScale(&fChanged);
    CHECK(fChanged);
    CHECK_NEAR(pData->m_scaleX, 1.0, 0);
    CHECK_NEAR(pData->m_scaleYAligned, 1.0, 0);

    // PORT10: the window's own scale, when win32k says one, is the one that counts (docs/dpi-plan.md).
    pData->m_dpi.scale = 1.5;
    pData->EstablishPixelAlignedScale(&fChanged);
    CHECK(fChanged);
    CHECK_NEAR(pData->m_scaleX, 1.5, 0);
    CHECK_NEAR(pData->m_scaleYAligned, 152.0 / 101.0, 1e-6);

    pDesk->m_dpiScaleX = 1.0;
    pDesk->m_dpiScaleY = 1.0;
    FreeWindowData(pData);
}

// A window's record, its sprite and its visuals from creation to destruction.
TEST(CWindowList_Lifetime)
{
    WindowListFixture fixture;
    FakeWindow window((HWND)0x100);

    fixture.m_manager.Add(&window);
    CHECK_EQ(fixture.m_pList->CreateWindow(&window), S_OK);
    CWindowData *pData = window.Data();
    CHECK(pData != nullptr);
    CHECK(pData->m_pWindow == &window);
    CHECK(pData->m_hwnd == (HWND)0x100);
    CHECK_EQ(fixture.ListCount(), 0);           // not linked until the sprite exists
    CHECK(!fixture.m_pList->FindWindowDataByHwnd((HWND)0x100));

    CHECK_EQ(fixture.m_pList->CreateSprite(&window), S_OK);
    CHECK_EQ(fixture.ListCount(), 1);
    CHECK(fixture.m_pList->FindWindowDataByHwnd((HWND)0x100) == pData);
    CHECK(pData->IsVisible());
    CHECK(pData->m_pTopLevel != nullptr);
    CHECK(pData->m_p3D != nullptr);
    CHECK(pData->m_p3D->m_pWindowData == pData);
    CHECK_EQ(fixture.SceneCount(), 1);
    CHECK(fixture.SceneChild(0) == pData->m_pTopLevel);
    CHECK_EQ(pData->m_rcVisual.left, 10);
    CHECK_EQ(pData->m_rcVisual.bottom, 220);
    CHECK_EQ(pData->m_margClientScaled[0], 0);  // margins arrive with ClientMarginsChange

    CHECK_EQ(fixture.m_pList->ClientMarginsChange(&window), S_OK);
    CHECK_EQ(pData->m_margClientScaled[2], 30);
    CHECK_EQ(pData->m_nBorderThicknessScaled, 4);

    // Moving offsets the window and visual rectangles; resizing updates the right/bottom.
    window.m_rc = { 50, 60, 250, 260 };
    CHECK_EQ(fixture.m_pList->MoveSize(&window), S_OK);
    CHECK_EQ(pData->m_rcWindow.left, 50);
    CHECK_EQ(pData->m_rcWindow.right, 250);
    CHECK_EQ(pData->m_rcVisual.top, 60);
    CHECK_EQ(pData->m_rcVisual.bottom, 260);

    // Hiding keeps the visuals; the record stays linked.
    window.m_fVisible = false;
    CHECK_EQ(fixture.m_pList->ShowHide(&window), S_OK);
    CHECK(!pData->IsVisible());
    CHECK_EQ(fixture.ListCount(), 1);

    fixture.Destroy(window);
    CHECK(window.m_pClientData == nullptr);
    CHECK_EQ(fixture.ListCount(), 0);
    CHECK_EQ(fixture.SceneCount(), 0);
}

// The list runs bottom to top; each window visual sits right above the visual of the window below it.
TEST(CWindowList_ZOrder)
{
    WindowListFixture fixture;
    FakeWindow a((HWND)0x100), b((HWND)0x200), c((HWND)0x300);
    fixture.Create(a);
    fixture.Create(b);
    fixture.Create(c);
    CHECK_EQ(fixture.ListCount(), 3);
    CHECK_EQ(fixture.SceneCount(), 3);
    CHECK(fixture.SceneChild(0) == a.Data()->m_pTopLevel);
    CHECK(fixture.SceneChild(2) == c.Data()->m_pTopLevel);

    // c to the bottom (no window to go above).
    CHECK_EQ(fixture.m_pList->ZOrder(&c, nullptr), S_OK);
    CHECK(fixture.m_pList->m_listHead.Flink == &c.Data()->m_link);
    CHECK(fixture.SceneChild(0) == c.Data()->m_pTopLevel);
    CHECK(fixture.SceneChild(1) == a.Data()->m_pTopLevel);
    CHECK(fixture.SceneChild(2) == b.Data()->m_pTopLevel);

    // a right above b: the top.
    CHECK_EQ(fixture.m_pList->ZOrder(&a, &b), S_OK);
    CHECK(fixture.m_pList->m_listHead.Blink == &a.Data()->m_link);
    CHECK(fixture.SceneChild(2) == a.Data()->m_pTopLevel);
    CHECK(fixture.SceneChild(1) == b.Data()->m_pTopLevel);

    // Already in place: nothing happens.
    UINT mark = FakeDwmcore::GetCallCount();
    CHECK_EQ(fixture.m_pList->ZOrder(&a, &b), S_OK);
    CHECK_EQ(FakeDwmcore::GetCallCount(), mark);

    fixture.Destroy(a);
    fixture.Destroy(b);
    fixture.Destroy(c);
    CHECK_EQ(fixture.ListCount(), 0);
}

// A hidden window whose sprite was made anew (a menu that loses WS_EX_LAYERED while hidden) keeps its visual, which is out
// of the scene until the window is shown. A window that goes right above it goes above the next visual in the scene.
TEST(CWindowList_ZOrderAboveHiddenNewSprite)
{
    WindowListFixture fixture;
    FakeWindow a((HWND)0x100), b((HWND)0x200), menu((HWND)0x300);
    fixture.Create(a);
    fixture.Create(b);
    fixture.Create(menu);
    CHECK_EQ(fixture.m_pList->DestroySprite(&menu), S_OK);
    menu.m_fVisible = false;
    CHECK_EQ(fixture.m_pList->CreateSprite(&menu), S_OK);
    CHECK(menu.Data()->m_pTopLevel && !menu.Data()->m_pTopLevel->GetParent());
    CHECK_EQ(fixture.SceneCount(), 2);

    CHECK_EQ(fixture.m_pList->ZOrder(&a, &menu), S_OK);
    CHECK(fixture.m_pList->m_listHead.Blink == &a.Data()->m_link);
    CHECK_EQ(fixture.SceneCount(), 2);
    CHECK(fixture.SceneChild(0) == b.Data()->m_pTopLevel);
    CHECK(fixture.SceneChild(1) == a.Data()->m_pTopLevel);

    fixture.Destroy(a);
    fixture.Destroy(b);
    fixture.Destroy(menu);
}

// Owned windows: the owner's array follows the z-order; destroying the owner detaches them.
TEST(CWindowList_Owners)
{
    WindowListFixture fixture;
    FakeWindow owner((HWND)0x100), first((HWND)0x200), second((HWND)0x300);
    fixture.Create(owner);
    fixture.Create(first);
    fixture.Create(second);

    CHECK_EQ(fixture.m_pList->OwnerChange(&first, &owner), S_OK);
    CHECK_EQ(fixture.m_pList->OwnerChange(&second, &owner), S_OK);
    CWindowData *pOwner = owner.Data();
    CHECK(first.Data()->m_pOwner == pOwner);
    CHECK_EQ(pOwner->m_ownedWindows.GetCount(), 2);

    // first goes to the top: it moves after second in the owner's array.
    CHECK_EQ(fixture.m_pList->ZOrder(&first, &second), S_OK);
    CHECK(pOwner->m_ownedWindows[0] == second.Data());
    CHECK(pOwner->m_ownedWindows[1] == first.Data());
    // second back to the top: no sibling above it, so it goes last again.
    CHECK_EQ(fixture.m_pList->ZOrder(&second, &first), S_OK);
    CHECK(pOwner->m_ownedWindows[0] == first.Data());
    CHECK(pOwner->m_ownedWindows[1] == second.Data());

    CHECK_EQ(fixture.m_pList->OwnerChange(&second, nullptr), S_OK);
    CHECK(!second.Data()->m_pOwner);
    CHECK_EQ(pOwner->m_ownedWindows.GetCount(), 1);

    fixture.Destroy(owner);
    CHECK(!first.Data()->m_pOwner);
    fixture.Destroy(first);
    fixture.Destroy(second);
}

// Maximized, visible, redirected windows set the desktop's "any maximized" flag.
TEST(CWindowList_Maximized)
{
    WindowListFixture fixture;
    FakeWindow window((HWND)0x100);
    fixture.Create(window);
    CHECK(!fixture.m_pDesk->m_fAnyWindowMaximized);

    window.m_style |= WS_MAXIMIZE;
    CHECK_EQ(fixture.m_pList->StyleChange(&window), S_OK);
    CHECK(fixture.m_pDesk->m_fAnyWindowMaximized);
    CHECK(window.Data()->m_flags1 & WD1_MAXIMIZED);

    window.m_style &= ~WS_MAXIMIZE;
    CHECK_EQ(fixture.m_pList->StyleChange(&window), S_OK);
    CHECK(!fixture.m_pDesk->m_fAnyWindowMaximized);

    // Destroying a maximized window's sprite also clears it.
    window.m_style |= WS_MAXIMIZE;
    CHECK_EQ(fixture.m_pList->StyleChange(&window), S_OK);
    CHECK(fixture.m_pDesk->m_fAnyWindowMaximized);
    fixture.Destroy(window);
    CHECK(!fixture.m_pDesk->m_fAnyWindowMaximized);
}

// Iconic bitmap windows are tracked for FindTabWindowData.
TEST(CWindowList_IconicBitmapWindows)
{
    WindowListFixture fixture;
    FakeWindow window((HWND)0x100);
    window.m_fIconicBitmap = true;
    fixture.Create(window);
    CHECK(fixture.m_pList->FindTabWindowData((HWND)0x100) == window.Data());

    window.m_fIconicBitmap = false;
    CHECK_EQ(fixture.m_pList->HasIconicBitmapChange(&window), S_OK);
    CHECK(!fixture.m_pList->FindTabWindowData((HWND)0x100));
    fixture.Destroy(window);
}

// Thumbnails: the destination belongs to the caller; a thumbnail may not show its own destination.
TEST(CWindowList_Thumbnails)
{
    WindowListFixture fixture;
    FakeWindow source((HWND)0x100), destination((HWND)0x200);
    // A real window of this process, so GetWindowThreadProcessId names us.
    HWND hwndReal = CreateWindowExW(0, L"STATIC", L"", 0, 0, 0, 10, 10, nullptr, nullptr, nullptr, nullptr);
    CHECK(hwndReal != nullptr);
    destination.m_hwnd = hwndReal;
    destination.m_fVisible = false;     // no visual, so no thumbnail visual (CThumbnailData is a stub)
    fixture.Create(source);
    fixture.Create(destination);

    DWORD pid = GetCurrentProcessId();
    MILCMD_DWM_REDIRECTION_REGISTERTHUMBNAIL reg = {};
    reg.Type = DWMCMD_REGISTERTHUMBNAIL;
    reg.id.HighPart = (LONG)pid;
    reg.id.LowPart = 1;
    reg.hwndDestination = hwndReal;
    reg.hwndSource = (HWND)0x100;
    CHECK_EQ(fixture.m_pList->RegisterThumbnail(pid, &reg), S_OK);
    CHECK_EQ(destination.Data()->m_thumbsOut.GetCount(), 1);
    CHECK_EQ(source.Data()->m_thumbsIn.GetCount(), 1);
    CThumbnailData *pThumbnail = source.Data()->m_thumbsIn[0];
    CHECK(pThumbnail->m_pDestWindow == destination.Data());
    CHECK_EQ(pThumbnail->m_id.QuadPart, reg.id.QuadPart);

    // A repeated id (udwm.md §16.8), another process, or a cycle (the destination shown in its own source), is
    // rejected.
    CHECK_EQ(fixture.m_pList->RegisterThumbnail(pid, &reg), E_INVALIDARG);
    CHECK_EQ(destination.Data()->m_thumbsOut.GetCount(), 1);
    CHECK_EQ(fixture.m_pList->RegisterThumbnail(pid + 1, &reg), E_INVALIDARG);
    MILCMD_DWM_REDIRECTION_REGISTERTHUMBNAIL cycle = reg;
    cycle.id.LowPart = 2;
    cycle.hwndDestination = hwndReal;
    cycle.hwndSource = hwndReal;
    CHECK_EQ(fixture.m_pList->RegisterThumbnail(pid, &cycle), E_INVALIDARG);

    MILCMD_DWM_REDIRECTION_UNREGISTERTHUMBNAIL unreg = { DWMCMD_UNREGISTERTHUMBNAIL, reg.id };
    CHECK_EQ(fixture.m_pList->UnregisterThumbnail(pid + 1, &unreg), E_INVALIDARG);
    CHECK_EQ(fixture.m_pList->UnregisterThumbnail(pid, &unreg), S_OK);
    CHECK_EQ(source.Data()->m_thumbsIn.GetCount(), 0);
    CHECK_EQ(fixture.m_pList->UnregisterThumbnail(pid, &unreg), E_INVALIDARG);

    // Destroying a window unregisters its thumbnails.
    CHECK_EQ(fixture.m_pList->RegisterThumbnail(pid, &reg), S_OK);
    fixture.Destroy(source);
    CHECK_EQ(destination.Data()->m_thumbsOut.GetCount(), 0);
    fixture.Destroy(destination);
    DestroyWindow(hwndReal);
}

extern "C" long (__stdcall *__imp_BroadcastSystemMessageW)(DWORD, DWORD *, UINT, WPARAM, LPARAM);
namespace
{
int s_cColorBroadcasts;
long __stdcall FakeBroadcast(DWORD, DWORD *, UINT, WPARAM, LPARAM)
{
    ++s_cColorBroadcasts;
    return 1;
}

HKEY s_hkeyColorUser;
BOOL OpenColorUserKey(BOOL fPolicy, HKEY *phKey)
{
    *phKey = nullptr;
    return !fPolicy && DuplicateHandle(GetCurrentProcess(), s_hkeyColorUser, GetCurrentProcess(), (HANDLE *)phKey, 0,
                                       FALSE, DUPLICATE_SAME_ACCESS);
}
}

// PORT10: Windows 10's callers send EnableWindowColorization and ColorizationGlassAttribute (1) in the last two
// parameters: the user's reflections and transparency stay. The colours are the signed-in user's saved ones, whoever
// sends (LogonUI's are SYSTEM's), or the message's when they were not saved. Applications hear of both.
TEST(CWindowList_SetColorizationWindows10)
{
    WindowListFixture fixture;
    CGlassColorizationParameters &colorization = fixture.m_pDesk->m_colorization;
    const CGlassColorizationParameters saved = colorization;
    colorization.m_glassReflectionIntensity = 30;
    colorization.m_opaqueBlend = 0;
    DWORD dwProtect = 0;
    CHECK(VirtualProtect(&__imp_BroadcastSystemMessageW, sizeof(void *), PAGE_READWRITE, &dwProtect));
    auto pfnReal = __imp_BroadcastSystemMessageW;
    __imp_BroadcastSystemMessageW = FakeBroadcast;  // not to this machine's applications
    s_cColorBroadcasts = 0;
    Platform::SetOsBuildForTests(Platform::c_build19041);
    const WCHAR c_szKey[] = L"Software\\OpenDWM-test\\color";
    CHECK_EQ(RegCreateKeyExW(HKEY_CURRENT_USER, c_szKey, 0, nullptr, 0, KEY_ALL_ACCESS, nullptr, &s_hkeyColorUser,
                             nullptr), 0);
    const struct { const WCHAR *pszName; DWORD dw; } c_rgSaved[] = {
        { L"ColorizationColor", 0xC4112233 }, { L"ColorizationColorBalance", 40 }, { L"ColorizationAfterglow", 0xC4112233 },
        { L"ColorizationAfterglowBalance", 10 }, { L"ColorizationBlurBalance", 50 },
    };
    for (const auto &saved : c_rgSaved)
        RegSetValueExW(s_hkeyColorUser, saved.pszName, 0, REG_DWORD, (const BYTE *)&saved.dw, sizeof(DWORD));
    UserKeys::SetSourceForTests(OpenColorUserKey);

    MILCMD_DWM_REDIRECTION_SETCOLORIZATIONPARAMETERS set = { DWMCMD_SETCOLORIZATIONPARAMETERS, 0xC44E0091, 0xC44E0091,
                                                             89, 10, 1, 1, 1, 0 };
    LONG result = 1;
    UINT cbReply = 0;
    CHECK_EQ(fixture.m_pList->ProcessSyncDwmMessage(DWMCMD_SETCOLORIZATIONPARAMETERS, &set, sizeof(set), true, 0,
                                                    nullptr, &result, &cbReply), S_OK);
    CHECK_EQ(result, S_OK);
    CHECK_EQ(colorization.m_color, 0xC4112233);
    CHECK_EQ(colorization.m_colorBalance, 40);
    CHECK_EQ(colorization.m_blurBalance, 50);
    CHECK_EQ(colorization.m_glassReflectionIntensity, 30);
    CHECK_EQ(colorization.m_opaqueBlend, 0);
    CHECK_EQ(s_cColorBroadcasts, 1);

    set.fPersist = 1;       // the caller asked not to save them
    CHECK_EQ(fixture.m_pList->ProcessSyncDwmMessage(DWMCMD_SETCOLORIZATIONPARAMETERS, &set, sizeof(set), true, 0,
                                                    nullptr, &result, &cbReply), S_OK);
    CHECK_EQ(colorization.m_color, 0xC44E0091);
    CHECK_EQ(colorization.m_colorBalance, 89);
    CHECK_EQ(colorization.m_blurBalance, 1);
    CHECK_EQ(colorization.m_glassReflectionIntensity, 30);
    CHECK_EQ(colorization.m_opaqueBlend, 0);
    CHECK_EQ(s_cColorBroadcasts, 2);

    colorization = saved;
    UserKeys::SetSourceForTests(nullptr);
    RegCloseKey(s_hkeyColorUser);
    RegDeleteKeyW(HKEY_CURRENT_USER, c_szKey);
    Platform::SetOsBuildForTests(Platform::GetRealOsBuild());
    __imp_BroadcastSystemMessageW = pfnReal;
    VirtualProtect(&__imp_BroadcastSystemMessageW, sizeof(void *), dwProtect, &dwProtect);
}

// The sync dispatcher: size checks, results through pResult, E_NOTIMPL for unknown messages.
TEST(CWindowList_SyncDispatch)
{
    WindowListFixture fixture;
    CDesktopManager *pDesk = fixture.m_pDesk;
    pDesk->m_colorization.m_color = 0x80112233;
    pDesk->m_colorization.m_blurBalance = 42;

    MILCMD_DWM_REDIRECTION_GETCOLORIZATIONPARAMETERS get = { DWMCMD_GETCOLORIZATIONPARAMETERS };
    LONG result = 1;
    UINT cbReply = 0;
    CHECK_EQ(fixture.m_pList->ProcessSyncDwmMessage(DWMCMD_GETCOLORIZATIONPARAMETERS, &get, sizeof(get), true, 0,
                                                    nullptr, &result, &cbReply), S_OK);
    CHECK_EQ(result, S_OK);
    CHECK_EQ(cbReply, sizeof(get));
    CHECK_EQ(get.parameters[0], 0x80112233);
    CHECK_EQ(get.parameters[4], 42);

    // A wrong size is reported through the result.
    CHECK_EQ(fixture.m_pList->ProcessSyncDwmMessage(DWMCMD_GETCOLORIZATIONPARAMETERS, &get, sizeof(get) - 4, true, 0,
                                                    nullptr, &result, &cbReply), S_OK);
    CHECK_EQ(result, HRESULT_FROM_WIN32(ERROR_BAD_LENGTH));
    CHECK_EQ(cbReply, 0);

    MILCMD_DWM_REDIRECTION_GETGLOBALSTATE state = { DWMCMD_GETGLOBALSTATE, 20, 4 };
    pDesk->m_compositionAssessmentResult = 7;
    CHECK_EQ(fixture.m_pList->ProcessSyncDwmMessage(DWMCMD_GETGLOBALSTATE, &state, sizeof(state), false, 0, nullptr,
                                                    &result, &cbReply), S_OK);
    CHECK_EQ(result, S_OK);
    CHECK_EQ(state.compositionAssessment, 7);

    // Unknown: E_NOTIMPL, and the result is left alone.
    result = 1;
    CHECK_EQ(fixture.m_pList->ProcessSyncDwmMessage((DWMCMD)0x40000099, &state, sizeof(state), true, 0, nullptr,
                                                    &result, &cbReply), E_NOTIMPL);
    CHECK_EQ(result, 1);

    // Async: unprivileged callers only get dwm.exe's own notifications.
    MILCMD_DWM_REDIRECTION_NOTIFYANIMATIONCHANGE animation = { DWMCMD_NOTIFYANIMATIONCHANGE, nullptr, 1 };
    pDesk->m_bMinAnimateEnabled = 0;
    CHECK_EQ(fixture.m_pList->ProcessAsyncDwmMessage(DWMCMD_NOTIFYANIMATIONCHANGE, &animation, sizeof(animation),
                                                     false), E_NOTIMPL);
    CHECK(!pDesk->m_bMinAnimateEnabled);
    CHECK_EQ(fixture.m_pList->ProcessAsyncDwmMessage(DWMCMD_NOTIFYANIMATIONCHANGE, &animation, sizeof(animation),
                                                     true), S_OK);
    CHECK(pDesk->m_bMinAnimateEnabled);
    CHECK_EQ(fixture.m_pList->ProcessAsyncDwmMessage(DWMCMD_STARTUPBEGIN, nullptr, 0, false), S_OK);
    CHECK(pDesk->m_startupFlags0 & DWM_PREF_STARTUP_IN_PROGRESS);
    pDesk->m_startupFlags0 = 0;
    pDesk->m_bMinAnimateEnabled = 0;
}

// Windows, visuals and the list together release every dwmcore handle they took.
TEST(CWindowList_NoLeaks)
{
    {
        WindowListFixture fixture;
        FakeWindow a((HWND)0x100), b((HWND)0x200);
        fixture.Create(a);
        fixture.Create(b);
        CHECK_EQ(fixture.m_pList->OwnerChange(&b, &a), S_OK);
        CHECK_EQ(fixture.m_pList->ZOrder(&a, &b), S_OK);
        CHECK_EQ(fixture.m_pList->ClientMarginsChange(&a), S_OK);
        fixture.Destroy(a);
        fixture.Destroy(b);
    }
    CHECK_EQ(FakeDwmcore::CountLiveHandles(), 0);
}

// A visual that counts its clock ticks.
class TickVisual : public CVisual
{
public:
    HRESULT OnGlobalTimeUpdated() override
    {
        m_cTicks++;
        return S_OK;
    }
    using CVisual::Initialize;
    DWORD RefCount() const { return m_cRef; }

    UINT m_cTicks = 0;
};

// The clock: registered visuals tick; the scene commits, with a round trip while animations are idle.
TEST(CDesktopManager_ClockAndScene)
{
    WindowListFixture fixture;
    CDesktopManager *pDesk = fixture.m_pDesk;
    TickVisual *pVisual = HeapNew<TickVisual>();
    CHECK_EQ(pVisual->Initialize(g_pFakeChannel), S_OK);

    CHECK_EQ(CDesktopManager::RegisterForGlobalTimeChangeNotification(pVisual), S_OK);
    CHECK_EQ(pVisual->RefCount(), 2);
    pDesk->m_bAnimationsActive = 1;

    // A scene update while animating just renders and commits.
    UINT mark = FakeDwmcore::GetCallCount();
    CHECK_EQ(pDesk->UpdateSceneImpl(), S_OK);
    CHECK_EQ(FakeDwmcore::GetCall(FakeDwmcore::GetCallCount() - 1).kind, FakeCommit);
    CHECK(!pDesk->m_bRoundTripPending);

    // Idle with visuals registered: a round trip goes first (opcode 3 with the counter), then the commit.
    pDesk->m_bAnimationsActive = 0;
    mark = FakeDwmcore::GetCallCount();
    CHECK_EQ(pDesk->UpdateSceneImpl(), S_OK);
    CHECK(pDesk->m_bRoundTripPending);
    UINT cCalls = FakeDwmcore::GetCallCount() - mark;
    CHECK(cCalls >= 2);
    const UINT *pRoundTrip = (const UINT *)FakeDwmcore::GetCall(FakeDwmcore::GetCallCount() - 2).data;
    CHECK_EQ(pRoundTrip[0], 3);
    CHECK_EQ(pRoundTrip[1], 0);
    CHECK_EQ(pDesk->m_roundTripCounter, 1);

    // A tick advances the clock and ticks the visual.
    pDesk->m_bRoundTripPending = 0;
    bool fDirty = false;
    double before = pDesk->m_globalTime;
    CHECK_EQ(CDesktopManagerTestAccess::UpdateGlobalTime(0.25, &fDirty), S_OK);
    CHECK(fDirty);
    CHECK_EQ(pVisual->m_cTicks, 1);
    CHECK_NEAR(pDesk->m_globalTime, before + 0.25, 1e-12);
    CHECK(CDesktopManagerTestAccess::CheckForActiveAnimations());

    CHECK_EQ(CDesktopManager::RegisterForGlobalTimeChangeNotification(pVisual), S_OK);
    CHECK_EQ(pVisual->RefCount(), 3);
    CHECK(CDesktopManager::UnregisterForGlobalTimeChangeNotification(pVisual));
    CHECK_EQ(pVisual->RefCount(), 2);
    CHECK(CDesktopManager::UnregisterForGlobalTimeChangeNotification(pVisual));
    CHECK(!CDesktopManager::UnregisterForGlobalTimeChangeNotification(pVisual));
    CHECK_EQ(pVisual->RefCount(), 1);
    CHECK(!CDesktopManagerTestAccess::CheckForActiveAnimations());

    pDesk->m_roundTripCounter = 0;
    pDesk->m_bRoundTripPending = 0;
    pVisual->Release();
}

// The whole startup and shutdown (Initialize, the event thread, theme, render target, NotifyRedirectionShutdown,
// the destructor) against the fakes. Opt-in (UDWM_TEST_STARTUP=1): the event thread registers the Win+Tab
// hotkeys and raises an exception if that fails, which ends the process.
TEST(CDesktopManager_StartupShutdown)
{
    char szValue[8];
    if (!GetEnvironmentVariableA("UDWM_TEST_STARTUP", szValue, ARRAYSIZE(szValue)))
        return;

    CDesktopManager *pTestDesk = CDesktopManager::s_pDesktopManagerInstance;
    StartupInfo startup = {};
    startup.dwPreferences = DWM_PREF_COMPOSITION | DWM_PREF_USE_DPI_SCALING;
    startup.dpiX = 120;
    startup.dpiY = 120;
    CompositionInfo composition = {};
    CDesktopManager *pDesk = nullptr;
    HRESULT hr = CDesktopManager::Create(&startup, &composition, &pDesk);
    printf("  Create: 0x%08lX\n", hr);
    if (SUCCEEDED(hr))
    {
        CHECK(pDesk == CDesktopManager::s_pDesktopManagerInstance);
        CHECK(pDesk->m_hEventThread != nullptr);
        CHECK(pDesk->m_pSceneRootVisual != nullptr);
        CHECK(pDesk->m_pWindowList != nullptr);
        CHECK_NEAR(pDesk->m_dpiScaleX, 1.25, 0);
        CHECK(pDesk->m_bHotkeysRegistered);

        CDesktopManager::s_csDwmInstance.Enter();
        CHECK_EQ(pDesk->m_pWindowList->ProcessAsyncDwmMessage(DWMCMD_STARTUPEND, nullptr, 0, false), S_OK);
        CHECK(pDesk->m_pDesktopRenderTarget != nullptr);
        CHECK_EQ(pDesk->UpdateSceneImpl(), S_OK);
        CHECK_EQ(pDesk->NotifyRedirectionShutdown(), S_OK);
        CHECK(!pDesk->m_hEventThread);
        CHECK(!pDesk->m_pDesktopRenderTarget);
        CDesktopManager::s_csDwmInstance.Leave();
        pDesk->Release();
        CHECK_EQ(FakeDwmcore::CountLiveHandles(), 0);
    }
    CHECK(!CDesktopManager::s_pDesktopManagerInstance);
    CDesktopManager::s_pDesktopManagerInstance = pTestDesk;
}
