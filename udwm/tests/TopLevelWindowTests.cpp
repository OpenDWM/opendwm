// CTopLevelWindow, the window frame. The frames are filled with synthetic bitmaps (deterministic sizes);
// one test cuts the real theme atlas when the DWMWindow theme class is available.

#include "Test.h"
#include "TestEnv.h"
#include "FakeDwmcore.h"
#include "FakeWindow.h"
#include "FakeUser32.h"
#include "CBitmapSource.h"
#include "CButton.h"
#include "CCanvas.h"
#include "CDesktopManager.h"
#include "CGlassColorizationParameters.h"
#include "CGlassColorizationResources.h"
#include "CGlyphCache.h"
#include "CImage.h"
#include "CMeshImage.h"
#include "CText.h"
#include "CTopLevelMesh2DVisual.h"
#include "CTopLevelWindow.h"
#include "CWindowData.h"
#include "Globals.h"
#include "ResourceHelper.h"

#include "WindowTestHelpers.h"
#include "platform/FrameMetrics.h"
#include "platform/MitHitTest.h"
#include "platform/Platform.h"
#include "platform/ThemeSource.h"

static void CheckInset(const CMeshImage *pPart, int left, int right, int top, int bottom)
{
    CHECK_EQ(pPart->m_insetFromParent.cxLeftWidth, left);
    CHECK_EQ(pPart->m_insetFromParent.cxRightWidth, right);
    CHECK_EQ(pPart->m_insetFromParent.cyTopHeight, top);
    CHECK_EQ(pPart->m_insetFromParent.cyBottomHeight, bottom);
}

static const int U = 0x7FFFFFFF;

TEST(CTopLevelWindow_CurrentStyle)
{
    SyntheticTheme theme;
    CWindowData *pwd = CreateRecord();

    const UINT normal = CTLW_STYLE_NCRENDERING | CTLW_STYLE_CAPTIONTEXT | CTLW_STYLE_FRAME | CTLW_STYLE_ACTIVE |
                        CTLW_STYLE_SYSMENU | CTLW_STYLE_ICON | CTLW_STYLE_CLOSEEXISTS | CTLW_STYLE_CLOSEENABLED |
                        CTLW_STYLE_MINEXISTS | CTLW_STYLE_MINENABLED | CTLW_STYLE_MAXEXISTS | CTLW_STYLE_MAXENABLED;
    CHECK_EQ(CTopLevelWindow::GetCurrentStyle(pwd, false), normal);

    // A tool window: small frame, close button only.
    pwd->m_dwExStyle |= WS_EX_TOOLWINDOW;
    CHECK_EQ(CTopLevelWindow::GetCurrentStyle(pwd, false),
             CTLW_STYLE_NCRENDERING | CTLW_STYLE_CAPTIONTEXT | CTLW_STYLE_TOOLFRAME | CTLW_STYLE_ACTIVE |
                 CTLW_STYLE_CLOSEEXISTS | CTLW_STYLE_CLOSEENABLED);
    pwd->m_dwExStyle &= ~WS_EX_TOOLWINDOW;

    // Context help replaces minimize/maximize; CS_NOCLOSE disables close.
    pwd->m_dwStyle &= ~(WS_MINIMIZEBOX | WS_MAXIMIZEBOX);
    pwd->m_dwExStyle |= WS_EX_CONTEXTHELP;
    pwd->m_dwClsStyle = CS_NOCLOSE;
    UINT style = CTopLevelWindow::GetCurrentStyle(pwd, false);
    CHECK_EQ(style & 0xFF00, CTLW_STYLE_HELPEXISTS | CTLW_STYLE_HELPENABLED | CTLW_STYLE_CLOSEEXISTS);
    pwd->m_dwStyle |= WS_MINIMIZEBOX | WS_MAXIMIZEBOX;
    pwd->m_dwExStyle &= ~WS_EX_CONTEXTHELP;
    pwd->m_dwClsStyle = 0;

    // A caption lower than the caption height has no text, icon or system menu.
    pwd->m_margClientScaled[2] = 20;
    CHECK_EQ(CTopLevelWindow::GetCurrentStyle(pwd, false),
             normal & ~(CTLW_STYLE_CAPTIONTEXT | CTLW_STYLE_ICON | CTLW_STYLE_SYSMENU));
    pwd->m_margClientScaled[2] = 30;

    // RTL layout without RTL reading; maximized, minimized, Flip3D.
    pwd->m_dwExStyle |= WS_EX_LAYOUTRTL | WS_EX_RIGHT;
    pwd->m_dwStyle |= WS_MAXIMIZE | WS_MINIMIZE;
    pwd->m_flags1 |= WD1_IN_FLIP3D;
    CHECK_EQ(CTopLevelWindow::GetCurrentStyle(pwd, false),
             normal | CTLW_STYLE_RTL | CTLW_STYLE_RTLREADING | CTLW_STYLE_RIGHTALIGN | CTLW_STYLE_MAXIMIZED |
                 CTLW_STYLE_MINIMIZED | CTLW_STYLE_FLIP3D);
    pwd->m_dwExStyle &= ~(WS_EX_LAYOUTRTL | WS_EX_RIGHT);
    pwd->m_dwStyle &= ~(WS_MAXIMIZE | WS_MINIMIZE);
    pwd->m_flags1 &= ~WD1_IN_FLIP3D;

    // Without margins the frame bits need fForce; without NC rendering there is nothing.
    memset(pwd->m_margClientScaled, 0, sizeof(pwd->m_margClientScaled));
    CHECK_EQ(CTopLevelWindow::GetCurrentStyle(pwd, false), CTLW_STYLE_NCRENDERING | CTLW_STYLE_ACTIVE);
    CHECK((CTopLevelWindow::GetCurrentStyle(pwd, true) & CTLW_STYLE_FRAME) != 0);
    pwd->m_flags0 &= ~WD0_NCRENDERING;
    CHECK_EQ(CTopLevelWindow::GetCurrentStyle(pwd, true), CTLW_STYLE_NCRENDERING);

    FreeWindowData(pwd);
}

// A normal window: parts, caption layout, buttons, glass, occlusion and hit testing.
TEST(CTopLevelWindow_FrameLayout)
{
    SyntheticTheme theme;
    CWindowData *pwd = CreateRecord();
    CCanvas *pScene = nullptr;     // the scene root (screen coordinates)
    CHECK_EQ(CCanvas::Create(g_pFakeChannel, &pScene), S_OK);
    CTopLevelWindow *pWindow = CreateWindowVisual(pwd, pScene);
    CHECK_EQ(pWindow->GetDirtyFlags(), 0);

    CHECK_EQ(pWindow->m_dwStyle, (UINT)0x177CD);
    MARGINS client = { 8, 8, 30, 8 };
    CHECK(memcmp(&pWindow->m_marClient, &client, sizeof(client)) == 0);
    CHECK(memcmp(&pWindow->m_marGlass, &client, sizeof(client)) == 0);
    MARGINS zero = {};
    CHECK(memcmp(&pWindow->m_marOutside, &zero, sizeof(zero)) == 0);
    CHECK(!(pWindow->m_flags & CTLW_MAXIMIZEDCLIP));

    // Every part, pinned by the margins; the frame-0 (active) bitmaps.
    WindowFrame *pFrame = CTopLevelWindow::s_rgpwfWindowFrames[0];
    for (UINT i = 0; i < CTopLevelWindow::c_cNonClientParts; i++)
    {
        CHECK(pWindow->m_rgpParts[i] != nullptr);
        CHECK(pWindow->m_rgpParts[i]->m_pSource == pFrame->m_parts[i][0]);
    }
    CMeshImage **rgpParts = pWindow->m_rgpParts;
    CheckInset(rgpParts[CTopLevelWindow::PartTopLeft], 0, U, 0, U);
    CHECK_EQ(rgpParts[CTopLevelWindow::PartTopLeft]->m_size.cx, 8);
    CHECK_EQ(rgpParts[CTopLevelWindow::PartTopLeft]->m_size.cy, 30);
    CheckInset(rgpParts[CTopLevelWindow::PartTop], 8, 8, 0, U);
    CHECK_EQ(rgpParts[CTopLevelWindow::PartTop]->m_size.cy, 30);
    CheckInset(rgpParts[CTopLevelWindow::PartBorderRight], U, 0, 30, 8);
    CHECK_EQ(rgpParts[CTopLevelWindow::PartBorderRight]->m_size.cx, 8);
    CheckInset(rgpParts[CTopLevelWindow::PartBottom], 8, 8, U, 0);
    CheckInset(rgpParts[CTopLevelWindow::PartShadowLeft], -10, U, 0, 0);
    CheckInset(rgpParts[CTopLevelWindow::PartShadowTop], -10, -10, -12, U);
    CheckInset(rgpParts[CTopLevelWindow::PartShadowBottom], -10, -10, U, -12);
    CHECK_EQ(pWindow->m_partSizes[0], 10);
    CHECK_EQ(pWindow->m_partSizes[2], 12);
    // The side highlights reach 3/4 down the glass: 8 - trunc(-0.75 * 262) = 204 from the bottom.
    CheckInset(rgpParts[CTopLevelWindow::PartSideHighlightLeft], 1, U, 30, 204);
    CheckInset(rgpParts[CTopLevelWindow::PartSideHighlightRight], U, 1, 30, 204);
    CHECK_EQ(rgpParts[CTopLevelWindow::PartSideHighlightLeft]->m_size.cx, 6);
    CHECK(rgpParts[CTopLevelWindow::PartHighlightRight]->m_fMirror);
    // The environment map: 1/8 of the offset from the screen's centre, (101 + 199 - 960) / 8 - 101.
    CHECK_EQ(rgpParts[CTopLevelWindow::PartEnvironmentMap]->m_viewport.X, -183);
    CHECK_EQ(rgpParts[CTopLevelWindow::PartEnvironmentMap]->m_viewport.Y, -51);
    CHECK_EQ(rgpParts[CTopLevelWindow::PartEnvironmentMap]->m_viewport.Width, 1920);

    // Buttons from the right: close 2.33 x 22, maximize 1.29 x 22, minimize (no help) 1.38 x 22, all 21 high
    // (22 / 1.05), one pixel down.
    CButton *pClose = pWindow->m_rgpButtons[CTopLevelWindow::ButtonClose];
    CButton *pMax = pWindow->m_rgpButtons[CTopLevelWindow::ButtonMaximize];
    CButton *pMin = pWindow->m_rgpButtons[CTopLevelWindow::ButtonMinimize];
    CHECK(pClose && pMax && pMin && !pWindow->m_rgpButtons[CTopLevelWindow::ButtonHelp]);
    CHECK_EQ(pClose->m_size.cx, 51);
    CHECK_EQ(pClose->m_size.cy, 21);
    CHECK_EQ(pClose->m_insetFromParent.cxRightWidth, 6);
    CHECK_EQ(pClose->m_insetFromParent.cyTopHeight, 1);
    CHECK_EQ(pMax->m_size.cx, 28);
    CHECK_EQ(pMax->m_insetFromParent.cxRightWidth, 57);
    CHECK_EQ(pMin->m_size.cx, 30);
    CHECK_EQ(pMin->m_insetFromParent.cxRightWidth, 85);
    CHECK_EQ(pClose->m_hitTestTag, HTCLOSE);
    CHECK_EQ(pMin->m_hitTestTag, HTMINBUTTON);
    // The glyph size: DPI set 1 (6 + 12 fits 21, 6 + 16 does not); close has its own background with minimize
    // and maximize present (strip 2).
    CHECK_EQ(FrameMetrics::GlyphSet(0), 1);
    CHECK(pClose->m_centeredImages[0] == pFrame->m_dpi[1].m_rgGlyph[0][0]);
    CHECK(pClose->m_images[0] == pFrame->m_rgCaptionStrip[2][0]);
    CHECK(pClose->m_pGlow == pFrame->m_pGlowClose);
    CHECK(pMin->m_centeredImages[0] == pFrame->m_dpi[1].m_rgGlyph[3][0]);
    CHECK(pMin->m_images[0] == pFrame->m_rgCaptionStrip[1][0]);

    // Icon (system menu) and title between the icon and the buttons.
    int cxIcon = GetSystemMetrics(SM_CXSMICON);
    int cyIcon = GetSystemMetrics(SM_CYSMICON);
    CImage *pIcon = pWindow->m_pIconImage;
    CHECK(pIcon != nullptr);
    CHECK_EQ(pIcon->m_hitTestTag, HTSYSMENU);
    CHECK_EQ(pIcon->m_size.cx, cxIcon);
    CHECK_EQ(pIcon->m_insetFromParent.cxLeftWidth, 8);
    CHECK_EQ(pIcon->m_insetFromParent.cyTopHeight, (30 - cyIcon) / 2);
    CHECK(pIcon->m_pBitmap != nullptr);
    CText *pTitle = pWindow->m_pTitleText;
    CHECK(pTitle != nullptr);
    CHECK_EQ(pTitle->m_insetFromParent.cxLeftWidth, 8 + cxIcon + 5);
    CHECK_EQ(pTitle->m_insetFromParent.cxRightWidth, 115);
    CHECK_EQ(pTitle->m_size.cy, 30);
    CHECK(pTitle->m_pszText && wcscmp(pTitle->m_pszText, L"Test") == 0);
    CHECK_EQ(pTitle->m_color, RGB(1, 2, 3));

    // The content visual: glass canvas, frame mesh, icon, NC root (no client area: no client node).
    CCanvas *pContent = pWindow->m_pContentVisual;
    CHECK_EQ(pContent->m_children.GetCount(), 4);
    CHECK(pContent->m_children.GetAt(0) == pWindow->m_pBlurCanvas);
    CHECK(pContent->m_children.GetAt(1) == pWindow->m_pRootMesh);
    CHECK(pContent->m_children.GetAt(2) == pIcon);
    CHECK(pContent->m_children.GetAt(3) == pWindow->m_pNCRoot);
    CHECK_EQ(pWindow->m_pBlurCanvas->m_instructions.GetCount(), 1);
    for (UINT i = 0; i < 4; i++)
        CHECK(pWindow->m_rgpGlassGeom[i] != nullptr);
    // The glass blurs (blur balance 1 - 0.8 alpha), so the content does not occlude; with opaque glass it does.
    CHECK_EQ(pContent->m_instructions.GetCount(), 0);
    Desk()->m_colorization.m_opaqueBlend = 1;
    pWindow->OnColorizationUpdated();
    CHECK_EQ(pWindow->RenderRecursive(), S_OK);
    CHECK_EQ(pContent->m_instructions.GetCount(), 1);
    Desk()->m_colorization.m_opaqueBlend = 0;
    CHECK(pWindow->m_pNCRoot->m_hitTestTag == (UINT)-1);
    CHECK_EQ(FakeUser32::s_cSetWindowRgn, 0);
    CHECK_EQ(FakeUser32::s_cUpdateTransform, 0);

    // Hit testing in window coordinates.
    CVisual *pHit = nullptr;
    UINT tag = 0;
    CHECK(pWindow->DoHitTest({ 200, 10 }, &pHit, &tag));
    CHECK_EQ(tag, HTCAPTION);
    CHECK(pWindow->DoHitTest({ 400 - 6 - 20, 10 }, &pHit, &tag));
    CHECK_EQ(tag, HTCLOSE);
    CHECK(pHit == pClose);
    CHECK(pWindow->DoHitTest({ 2, 100 }, &pHit, &tag));
    CHECK_EQ(tag, HITTEST_UNHANDLED);

    // WM_GETTITLEBARINFOEX: the buttons' states and screen rectangles.
    TITLEBARINFOEX info = {};
    info.cbSize = sizeof(info);
    bool fHandled = false;
    pWindow->GetTitleBarInfo(&info, &fHandled);
    CHECK(fHandled);
    CHECK_EQ(info.rgstate[0], STATE_SYSTEM_FOCUSABLE);
    CHECK_EQ(info.rgstate[1], STATE_SYSTEM_INVISIBLE);
    CHECK_EQ(info.rgstate[2], 0);
    CHECK_EQ(info.rgstate[4], STATE_SYSTEM_INVISIBLE);
    CHECK_EQ(info.rgstate[5], 0);
    CHECK_EQ(info.rcTitleBar.left, 100 + 8 + cxIcon);
    CHECK_EQ(info.rcTitleBar.right, 100 + 392);
    CHECK_EQ(info.rcTitleBar.bottom, 50 + 30);
    CHECK_EQ(info.rgrect[5].left, 100 + 400 - 6 - 51);
    CHECK_EQ(info.rgrect[5].top, 50 + 1);
    CHECK_EQ(info.rgrect[5].right, 100 + 400 - 6);
    CHECK_EQ(info.rgrect[5].bottom, 50 + 22);

    // A scaled window tells win32k; back at 1 it sends the identity once. Windows 7 and 10240: user32's call is a
    // binding of those builds (src/platform/Imports.cpp).
    Platform::SetOsBuildForTests(Platform::c_buildWin7Sp1);
    *Platform::SlotForTests("UpdateWindowTransform") = reinterpret_cast<void *>(&FakeUser32::UpdateWindowTransform);
    pwd->m_scaleX = pwd->m_scaleY = 1.25f;
    pWindow->OnWindowScaleUpdated();
    CHECK_EQ(pWindow->RenderRecursive(), S_OK);
    CHECK_EQ(FakeUser32::s_cUpdateTransform, 1);
    CHECK_NEAR(FakeUser32::s_rgTransform[0], 1.25, 1e-6);
    CHECK_NEAR(FakeUser32::s_rgTransform[5], 1.25, 1e-6);
    pwd->m_scaleX = pwd->m_scaleY = 1.0f;
    pWindow->OnWindowScaleUpdated();
    CHECK_EQ(pWindow->RenderRecursive(), S_OK);
    pWindow->OnWindowScaleUpdated();
    CHECK_EQ(pWindow->RenderRecursive(), S_OK);
    CHECK_EQ(FakeUser32::s_cUpdateTransform, 2);
    CHECK_NEAR(FakeUser32::s_rgTransform[0], 1.0, 1e-6);
    // 19041 has no such call (its kernel maps the input of the windows it scales): nothing is sent, and the window
    // keeps no request pending, at a scale and back at 1.
    Platform::SetOsBuildForTests(Platform::c_build19041);
    CHECK(Platform::SlotForTests("UpdateWindowTransform") == nullptr);
    pwd->m_scaleX = pwd->m_scaleY = 1.5f;
    pWindow->OnWindowScaleUpdated();
    CHECK_EQ(pWindow->RenderRecursive(), S_OK);
    pwd->m_scaleX = pwd->m_scaleY = 1.0f;
    pWindow->OnWindowScaleUpdated();
    CHECK_EQ(pWindow->RenderRecursive(), S_OK);
    CHECK_EQ(FakeUser32::s_cUpdateTransform, 2);
    CHECK((pWindow->m_flags & CTLW_INPUTTRANSFORM_IDENTITY) != 0);
    Platform::SetOsBuildForTests(Platform::GetRealOsBuild());

    // A style change that drops the maximize/minimize boxes removes those buttons; close gets strip 3.
    pwd->m_dwStyle &= ~(WS_MINIMIZEBOX | WS_MAXIMIZEBOX);
    pWindow->OnWindowStyleUpdated();
    CHECK_EQ(pWindow->RenderRecursive(), S_OK);
    CHECK(!pWindow->m_rgpButtons[CTopLevelWindow::ButtonMinimize]);
    CHECK(!pWindow->m_rgpButtons[CTopLevelWindow::ButtonMaximize]);
    CHECK(pClose->m_images[0] == pFrame->m_rgCaptionStrip[3][0]);
    CHECK_EQ(pTitle->m_insetFromParent.cxRightWidth, 57);

    pwd->m_pTopLevel = nullptr;
    pScene->RemoveChild(pWindow);
    pScene->Release();
    pWindow->Release();
    CHECK_EQ(FakeDwmcore::CountLiveHandles(), theme.m_cBaseHandles);
    FreeWindowData(pwd);
}

// A maximized window hanging 8 px off its monitor's work area clips that part.
TEST(CTopLevelWindow_Maximized)
{
    SyntheticTheme theme;
    CWindowData *pwd = CreateRecord();
    RECT rcWork;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &rcWork, 0);
    RECT rc = { rcWork.left - 8, rcWork.top - 8, rcWork.right + 8, rcWork.bottom + 8 };
    pwd->m_rcVisual = pwd->m_rcWindow = rc;
    pwd->m_dwStyle |= WS_MAXIMIZE;
    CTopLevelWindow *pWindow = CreateWindowVisual(pwd);

    CHECK((pWindow->m_dwStyle & CTLW_STYLE_MAXIMIZED) != 0);
    CHECK((pWindow->m_flags & CTLW_MAXIMIZEDCLIP) != 0);
    MARGINS clip = { 8, 8, 8, 8 };
    CHECK(memcmp(&pWindow->m_marClip, &clip, sizeof(clip)) == 0);
    CHECK(pWindow->m_pRootMesh->m_pClipMargins != nullptr);
    CHECK(pWindow->m_rgpParts[0]->m_pSource == CTopLevelWindow::s_rgpwfWindowFrames[2]->m_parts[0][0]);

    RECT rcVisible = pWindow->GetActualWindowRect(false, true);
    CHECK(EqualRect(&rcVisible, &rcWork));
    RECT rcPreview = pWindow->GetLivePreviewWindowRect(true);
    CHECK(EqualRect(&rcPreview, &rcWork));

    // The buttons sit one pixel above the clip edge, and their hit area reaches the screen's top and right edges.
    CButton *pClose = pWindow->m_rgpButtons[CTopLevelWindow::ButtonClose];
    CHECK_EQ(pClose->m_insetFromParent.cyTopHeight, 7);
    CHECK_EQ(pClose->m_insetFromParent.cxRightWidth, 10);
    int cx = rc.right - rc.left;
    CVisual *pHit = nullptr;
    UINT tag = 0;
    CHECK(pWindow->DoHitTest({ cx - 9, 8 }, &pHit, &tag));
    CHECK_EQ(tag, HTCLOSE);

    DestroyWindowVisual(pWindow, pwd, theme.m_cBaseHandles);
}

// Firefox/Chrome: WM_NCCALCSIZE removes the caption and the glass is extended over it instead. The buttons take
// their height from the glass margin, not the (zero) client margin.
TEST(CTopLevelWindow_CaptionInGlass)
{
    SyntheticTheme theme;
    CWindowData *pwd = CreateRecord();
    pwd->m_margClientScaled[2] = 0;
    pwd->m_margGlassScaled[2] = 30;
    CTopLevelWindow *pWindow = CreateWindowVisual(pwd);
    CHECK_EQ(pWindow->m_marClient.cyTopHeight, 0);
    CHECK_EQ(pWindow->m_marGlass.cyTopHeight, 30);

    CButton *pClose = pWindow->m_rgpButtons[CTopLevelWindow::ButtonClose];
    CButton *pMax = pWindow->m_rgpButtons[CTopLevelWindow::ButtonMaximize];
    CButton *pMin = pWindow->m_rgpButtons[CTopLevelWindow::ButtonMinimize];
    CHECK(pClose && pMax && pMin);
    CHECK_EQ(pClose->m_size.cx, 51);
    CHECK_EQ(pClose->m_size.cy, 21);
    CHECK_EQ(pMax->m_size.cy, 21);
    CHECK_EQ(pMin->m_size.cy, 21);
    CHECK_EQ(pClose->m_insetFromParent.cyTopHeight, 1);

    DestroyWindowVisual(pWindow, pwd, theme.m_cBaseHandles);
}

// With a padded border the frame is wider than the window's non-client area: negative outside margins, and a
// window region grown to match.
TEST(CTopLevelWindow_OutsideMargins)
{
    if (GetSystemMetrics(SM_CXPADDEDBORDER) <= 0)
    {
        printf("  no padded border, skipped\n");
        return;
    }
    SyntheticTheme theme;
    CWindowData *pwd = CreateRecord();
    pwd->m_dwExStyle = 0;
    pwd->m_margClientScaled[0] = pwd->m_margClientScaled[1] = pwd->m_margClientScaled[3] = 2;

    RECT rcFrame = {};
    AdjustWindowRectEx(&rcFrame, pwd->m_dwStyle | WS_THICKFRAME, FALSE, 0);
    MARGINS outside;
    CTopLevelWindow::CalculateOutsideMargins(pwd, CTLW_STYLE_FRAME, &outside);
    CHECK_EQ(outside.cxLeftWidth, 2 - (-rcFrame.left > 2 ? -rcFrame.left : 2));
    CHECK_EQ(outside.cxRightWidth, 2 - (rcFrame.right > 2 ? rcFrame.right : 2));
    CHECK_EQ(outside.cyTopHeight, 30 - (-rcFrame.top > 30 ? -rcFrame.top : 30));
    CHECK(outside.cxLeftWidth < 0);

    // Windows 7 through 15062: SetWindowRgnEx sets and clears the inflated region.
    Platform::SetOsBuildForTests(Platform::c_buildWin7Sp1);
    *Platform::SlotForTests("SetWindowRgnEx") = reinterpret_cast<void *>(&FakeUser32::SetWindowRgnEx);

    CTopLevelWindow *pWindow = CreateWindowVisual(pwd);
    CHECK(memcmp(&pWindow->m_marOutside, &outside, sizeof(outside)) == 0);
    RECT rcActual = pWindow->GetActualWindowRect(false, false);
    CHECK_EQ(rcActual.left, 100 + outside.cxLeftWidth);
    CHECK_EQ(rcActual.right, 500 - outside.cxRightWidth);
    RECT rcInflated = {};
    CHECK(pWindow->ComputeInflatedWindowRect(false, &rcInflated));
    CHECK_EQ(rcInflated.left, 100 + outside.cxLeftWidth);
    CHECK_EQ(rcInflated.right, 500 - outside.cxRightWidth);
    CHECK_EQ(rcInflated.bottom, 350 - outside.cyBottomHeight);
    CHECK_EQ(FakeUser32::s_cSetWindowRgn, 1);
    CHECK(FakeUser32::s_hwndRegion == pwd->m_hwnd);
    CHECK(!FakeUser32::s_fRegionNull);
    CHECK_EQ(FakeUser32::s_rcRegion.left, 100 + outside.cxLeftWidth);
    CHECK_EQ(FakeUser32::s_rcRegion.right, 500 - outside.cxRightWidth);
    CHECK_EQ(FakeUser32::s_rcRegion.bottom, 350 - outside.cyBottomHeight);
    CHECK(!(pWindow->m_flags & CTLW_REGION_NONE));

    // Destroying the visual clears the region.
    pwd->m_pTopLevel = nullptr;
    pWindow->Release();
    CHECK_EQ(FakeUser32::s_cSetWindowRgn, 2);
    CHECK(FakeUser32::s_fRegionNull);

    // Build 15063+ (including 19041): SetWindowRgnEx is not bound or called; the inflated frame geometry stays
    // identical (Windows 7 look), and MitHitTest handles outer-ring hit-testing instead.
    Platform::SetOsBuildForTests(Platform::c_build15063);
    CHECK(Platform::SlotForTests("SetWindowRgnEx") == nullptr);
    pWindow = CreateWindowVisual(pwd);
    CHECK(memcmp(&pWindow->m_marOutside, &outside, sizeof(outside)) == 0);
    RECT rcInflated10 = {};
    CHECK(pWindow->ComputeInflatedWindowRect(true, &rcInflated10));
    CHECK(EqualRect(&rcInflated10, &rcInflated));
    CHECK_EQ(FakeUser32::s_cSetWindowRgn, 2);
    CHECK((pWindow->m_flags & CTLW_REGION_NONE) != 0);
    pwd->m_pTopLevel = nullptr;
    pWindow->Release();
    CHECK_EQ(FakeUser32::s_cSetWindowRgn, 2);
    Platform::SetOsBuildForTests(Platform::GetRealOsBuild());

    CHECK_EQ(FakeDwmcore::CountLiveHandles(), theme.m_cBaseHandles);
    FreeWindowData(pwd);
}

// DwmEnableBlurBehindWindow: a client glass canvas above the frame glass, with the environment map image.
TEST(CTopLevelWindow_ClientBlur)
{
    SyntheticTheme theme;
    CWindowData *pwd = CreateRecord();
    FakeWindow window((HWND)0x1234);
    window.m_hrgnBlur = CreateRectRgn(0, 0, 50, 50);
    pwd->m_pWindow = &window;
    pwd->m_flags1 |= WD1_BLURBEHIND;
    CTopLevelWindow *pWindow = CreateWindowVisual(pwd);

    CHECK(pWindow->m_pClientBlurCanvas != nullptr);
    CHECK(pWindow->m_pEnvMapImage != nullptr);
    CHECK(pWindow->m_pClientBlurGeom != nullptr);
    CHECK_EQ(pWindow->m_pClientBlurCanvas->m_instructions.GetCount(), 1);
    CHECK(pWindow->m_pContentVisual->m_children.GetAt(1) == pWindow->m_pClientBlurCanvas);
    CHECK(pWindow->m_pEnvMapImage->m_pGeometry != nullptr);

    // A blur-behind change rebuilds the instruction; turning it off clears it and hides the image.
    pWindow->OnBlurBehindUpdated();
    CHECK_EQ(pWindow->m_pClientBlurCanvas->m_instructions.GetCount(), 0);
    CHECK_EQ(pWindow->RenderRecursive(), S_OK);
    CHECK_EQ(pWindow->m_pClientBlurCanvas->m_instructions.GetCount(), 1);
    pwd->m_flags1 &= ~WD1_BLURBEHIND;
    pWindow->OnBlurBehindUpdated();
    CHECK_EQ(pWindow->RenderRecursive(), S_OK);
    CHECK_EQ(pWindow->m_pClientBlurCanvas->m_instructions.GetCount(), 0);

    DestroyWindowVisual(pWindow, pwd, theme.m_cBaseHandles);
    DeleteObject(window.m_hrgnBlur);
}

// PORT10: the last command sent to a resource, or NULL.
template <typename T>
static const T *LastCommandTo(const CResource *pResource)
{
    const T *pFound = nullptr;
    for (UINT i = 0; i < FakeDwmcore::GetCallCount(); i++)
    {
        const FakeCall &call = FakeDwmcore::GetCall(i);
        if (call.kind == FakeCommand && ((const UINT *)call.data)[1] == pResource->GetHandle())
            pFound = (const T *)call.data;
    }
    return pFound;
}

// PORT10: the first record of this type in a visual's last render data, as UINTs (size, type, then the record's
// handles), or NULL.
static const UINT *FindRecord(const CVisual *pVisual, UINT type)
{
    if (!pVisual->m_pRenderDataRes)
        return nullptr;
    const BYTE *pData = (const BYTE *)LastCommandTo<UINT>(pVisual->m_pRenderDataRes);
    if (!pData || ((const UINT *)pData)[0] != MilCmdRenderData)
        return nullptr;
    const BYTE *p = pData + 12;
    const BYTE *pEnd = p + ((const UINT *)pData)[2];
    while (p + 8 <= pEnd)
    {
        const UINT *pRecord = (const UINT *)p;
        if (pRecord[1] == type)
            return pRecord;
        if (!pRecord[0])
            break;
        p += pRecord[0];
    }
    return nullptr;
}

// PORT10: the brush colour an accent fill should have, from sRGB (0..1, straight alpha).
static void CheckFillColor(const CTopLevelWindow *pWindow, const float rgba[4])
{
    const MILCMD_SOLIDCOLORBRUSH *pBrush = LastCommandTo<MILCMD_SOLIDCOLORBRUSH>(pWindow->m_pAccentBrush);
    CHECK(pBrush != nullptr);
    if (!pBrush)
        return;
    float expected[4];
    sRGBColorToscRGBColor(rgba, expected);
    CHECK_EQ(pBrush->Type, (UINT)MilCmdSolidColorBrush);
    CHECK(pBrush->Opacity == 1.0);
    CHECK(pBrush->Color.r == expected[0] && pBrush->Color.g == expected[1] && pBrush->Color.b == expected[2]);
    CHECK(pBrush->Color.a == expected[3]);
}

// PORT10: docs/accent-plan.md decision 1. A window with an accent has a canvas at the bottom of its content visual,
// under the frame glass, over the window rectangle. State 1 is an opaque fill of the colour, and nothing behind the
// window is drawn; state 2 a fill at the colour's alpha, Windows 7's effective glass colour without flag 2; state 3
// Windows 7 glass in the window's colorization, with the environment map. State 0 takes the canvas away, and every
// handle it took.
TEST(CTopLevelWindow_Accent)
{
    SyntheticTheme theme;
    CWindowData *pwd = CreateRecord();
    CTopLevelWindow *pWindow = CreateWindowVisual(pwd);
    CCanvas *pContent = pWindow->m_pContentVisual;
    CHECK(pWindow->m_pAccentCanvas == nullptr);
    CHECK(pWindow->m_pBlurCanvas != nullptr);
    const UINT cChildren = pContent->m_children.GetCount();
    const UINT cHandles = FakeDwmcore::CountLiveHandles();
    const bool fHadRenderData = pContent->m_pRenderDataRes != nullptr;

    // State 1, red at half alpha (0xAABBGGRR): opaque red, which occludes.
    ACCENT_POLICY opaque = { ACCENT_STATE_OPAQUE, 0, 0x802020C0, 0 };
    pwd->m_accent = opaque;
    pWindow->OnAccentPolicyUpdated();
    CHECK_EQ(pWindow->RenderRecursive(), S_OK);
    CCanvas *pAccent = pWindow->m_pAccentCanvas;
    CHECK(pAccent != nullptr);
    if (!pAccent)
        return;
    CHECK_EQ(pContent->m_children.GetCount(), cChildren + 1);
    CHECK(pContent->m_children.GetAt(0) == pAccent);
    CHECK(pContent->m_children.GetAt(1) == pWindow->m_pBlurCanvas);
    CHECK_EQ(pAccent->m_instructions.GetCount(), 1);
    CHECK_EQ(pAccent->m_children.GetCount(), 0);
    CHECK(pWindow->m_pAccentEnvMapImage == nullptr && pWindow->m_pAccentColorRes == nullptr);
    const UINT *pFill = FindRecord(pAccent, MilDrawGeometry);
    CHECK(pFill != nullptr && pFill[2] == pWindow->m_pAccentBrush->GetHandle());
    const float red[4] = { 0xC0 / 255.0f, 0x20 / 255.0f, 0x20 / 255.0f, 1.0f };
    CheckFillColor(pWindow, red);
    CHECK_EQ(pContent->m_instructions.GetCount(), 1);
    CHECK(FindRecord(pContent, MilDrawOcclusionRectangle) != nullptr);

    // State 2 with flag 2: the application's colour at its alpha, in the same canvas; nothing is occluded.
    ACCENT_POLICY translucent = { ACCENT_STATE_TRANSLUCENT, ACCENT_FLAG_COLOR, 0x802020C0, 0 };
    pwd->m_accent = translucent;
    pWindow->OnAccentPolicyUpdated();
    CHECK_EQ(pWindow->RenderRecursive(), S_OK);
    CHECK(pWindow->m_pAccentCanvas == pAccent);
    CHECK_EQ(pAccent->m_instructions.GetCount(), 1);
    const float halfRed[4] = { 0xC0 / 255.0f, 0x20 / 255.0f, 0x20 / 255.0f, 0x80 / 255.0f };
    CheckFillColor(pWindow, halfRed);
    CHECK_EQ(pContent->m_instructions.GetCount(), 0);

    // Without flag 2: Windows 7's effective glass colour at its alpha, whatever the application's colour; opaque with
    // transparency off. It follows colorization changes.
    pwd->m_accent.dwFlags = 0;
    pWindow->OnAccentPolicyUpdated();
    CHECK_EQ(pWindow->RenderRecursive(), S_OK);
    CGlassColorizationParameters parameters;
    Desk()->GetEffectiveGlassColorizationParameters(false, false, false,
                                                    CTopLevelWindow::s_rgpwfWindowFrames[0]->m_colorizationAlpha,
                                                    &parameters);
    float glass[4];
    NormalizesRGBColor((const BYTE *)&parameters.m_color, glass);
    CheckFillColor(pWindow, glass);
    Desk()->m_colorization.m_opaqueBlend = 1;
    pWindow->OnColorizationUpdated();
    CHECK_EQ(pWindow->RenderRecursive(), S_OK);
    Desk()->GetEffectiveGlassColorizationParameters(false, false, false,
                                                    CTopLevelWindow::s_rgpwfWindowFrames[0]->m_colorizationAlpha,
                                                    &parameters);
    Desk()->m_colorization.m_opaqueBlend = 0;
    NormalizesRGBColor((const BYTE *)&parameters.m_color, glass);
    glass[3] = 1.0f;
    CheckFillColor(pWindow, glass);

    // State 3: Windows 7 glass in the window's colorization over the window rectangle, with the environment map; the
    // fill's brush goes.
    ACCENT_POLICY blur = { ACCENT_STATE_GLASS, 0, 0, 0 };
    pwd->m_accent = blur;
    pWindow->OnAccentPolicyUpdated();
    CHECK_EQ(pWindow->RenderRecursive(), S_OK);
    CHECK(pWindow->m_pAccentCanvas == pAccent);
    CHECK(pWindow->m_pAccentBrush == nullptr && pWindow->m_pAccentColorRes == nullptr);
    CHECK(pWindow->m_pAccentEnvMapImage != nullptr);
    CHECK_EQ(pAccent->m_children.GetCount(), 1);
    CHECK_EQ(pAccent->m_instructions.GetCount(), 1);
    const UINT *pGlass = FindRecord(pAccent, MilDrawGlass);
    CHECK(pGlass != nullptr);
    if (pGlass)
    {
        CHECK(pGlass[6] == pWindow->m_pGlassColorRes->m_pColor->GetHandle());
        CHECK(pGlass[3] == 0 && pGlass[4] == 0 && pGlass[5] == 0);
        CHECK(pWindow->m_pAccentEnvMapImage->m_pGeometry != nullptr &&
              pGlass[2] == pWindow->m_pAccentEnvMapImage->m_pGeometry->GetHandle());
        const MILCMD_RECTANGLEGEOMETRY *pRect = LastCommandTo<MILCMD_RECTANGLEGEOMETRY>(
            pWindow->m_pAccentEnvMapImage->m_pGeometry);
        CHECK(pRect != nullptr && pRect->Rect.X == 0.0 && pRect->Rect.Y == 0.0 && pRect->Rect.Width == 400.0 &&
              pRect->Rect.Height == 300.0);
    }

    // State 0: the canvas leaves the tree.
    ACCENT_POLICY none = {};
    pwd->m_accent = none;
    pWindow->OnAccentPolicyUpdated();
    CHECK_EQ(pWindow->RenderRecursive(), S_OK);
    CHECK(pWindow->m_pAccentCanvas == nullptr && pWindow->m_pAccentEnvMapImage == nullptr);
    CHECK_EQ(pContent->m_children.GetCount(), cChildren);
    CHECK(pContent->m_children.GetAt(0) == pWindow->m_pBlurCanvas);
    CHECK_EQ(FakeDwmcore::CountLiveHandles(), cHandles + ((!fHadRenderData && pContent->m_pRenderDataRes) ? 1u : 0u));

    DestroyWindowVisual(pWindow, pwd, theme.m_cBaseHandles);
}

// PORT10: docs/accent-plan.md decision 1. A tint is the glass colour of the accent's own colorization: red at 60 % over
// a blue user colorization draws red glass (colour balance 60 %, blur 40 %, no afterglow), and the frame glass stays
// blue. With transparency off the tint is opaque. Flag 0x10 clips the accent to the window region. Snapshots and Aero
// Peek's clones find the frame glass and the caption above the accent canvas.
TEST(CTopLevelWindow_AccentTint)
{
    SyntheticTheme theme;
    const CGlassColorizationParameters saved = Desk()->m_colorization;
    const int savedThemeColor = Desk()->m_themeColorB;
    Desk()->m_colorization.m_color = 0xFF0000FF;        // blue (ARGB)
    Desk()->m_colorization.m_colorBalance = 50;
    Desk()->m_themeColorB = 0;                          // the theme's base colour, which the user's blends with
    CWindowData *pwd = CreateRecord();
    CTopLevelWindow *pWindow = CreateWindowVisual(pwd);

    ACCENT_POLICY tint = { ACCENT_STATE_GLASS, ACCENT_FLAG_COLOR, 0x990000FF, 0 };     // red (0xAABBGGRR), alpha 60 %
    pwd->m_accent = tint;
    pWindow->OnAccentPolicyUpdated();
    CHECK_EQ(pWindow->RenderRecursive(), S_OK);
    CGlassColorizationResources *pTint = pWindow->m_pAccentColorRes;
    CHECK(pTint != nullptr && pTint != pWindow->m_pGlassColorRes && pWindow->m_pAccentCanvas != nullptr);
    if (!pTint || !pWindow->m_pAccentCanvas)
        return;
    const UINT *pGlass = FindRecord(pWindow->m_pAccentCanvas, MilDrawGlass);
    CHECK(pGlass != nullptr && pGlass[6] == pTint->m_pColor->GetHandle() &&
          pGlass[10] == pTint->m_pBlurBalance->GetHandle());

    const MILCMD_COLORRESOURCE *pColor = LastCommandTo<MILCMD_COLORRESOURCE>(pTint->m_pColor);
    CHECK(pColor != nullptr && pColor->Value.r == GammaLUT_sRGB_to_scRGB[0xFF] / 255.0f && pColor->Value.g == 0.0f &&
          pColor->Value.b == 0.0f && pColor->Value.a == 0x99 / 255.0f);
    CHECK(LastCommandTo<MILCMD_DOUBLERESOURCE>(pTint->m_pColorBalance)->Value == (double)(60.0f / 100.0f));
    CHECK(LastCommandTo<MILCMD_DOUBLERESOURCE>(pTint->m_pBlurBalance)->Value == (double)(40.0f / 100.0f));
    CHECK(LastCommandTo<MILCMD_DOUBLERESOURCE>(pTint->m_pAfterglowBalance)->Value == 0.0);
    const MILCMD_COLORRESOURCE *pFrame = LastCommandTo<MILCMD_COLORRESOURCE>(pWindow->m_pGlassColorRes->m_pColor);
    CHECK(pFrame != nullptr && pFrame->Value.b == GammaLUT_sRGB_to_scRGB[0xFF] / 255.0f && pFrame->Value.r == 0.0f);

    // Transparency off: the tint is opaque.
    Desk()->m_colorization.m_opaqueBlend = 1;
    pWindow->OnColorizationUpdated();
    CHECK_EQ(pWindow->RenderRecursive(), S_OK);
    Desk()->m_colorization.m_opaqueBlend = 0;
    CHECK(pWindow->m_pAccentColorRes == pTint);
    CHECK(LastCommandTo<MILCMD_COLORRESOURCE>(pTint->m_pColor)->Value.a == 1.0f);
    CHECK(LastCommandTo<MILCMD_DOUBLERESOURCE>(pTint->m_pColorBalance)->Value == 1.0);
    CHECK(LastCommandTo<MILCMD_DOUBLERESOURCE>(pTint->m_pBlurBalance)->Value == 0.0);

    // Flag 0x10: the glass and its environment map take the window region, and follow it.
    CResource *pClip = nullptr;
    CHECK_EQ(ResourceHelper::CreateRectangleGeometry(10, 10, 50, 50, &pClip), S_OK);
    pwd->m_pClipResource = pClip;
    pwd->m_accent.dwFlags |= ACCENT_FLAG_CLIP;
    pWindow->OnAccentPolicyUpdated();
    CHECK_EQ(pWindow->RenderRecursive(), S_OK);
    pGlass = FindRecord(pWindow->m_pAccentCanvas, MilDrawGlass);
    CHECK(pGlass != nullptr && pGlass[2] == pClip->GetHandle());
    CHECK(pWindow->m_pAccentEnvMapImage->m_pGeometry == pClip);
    pwd->m_pClipResource = nullptr;
    pWindow->OnClipUpdated();
    CHECK_EQ(pWindow->RenderRecursive(), S_OK);
    CHECK(pWindow->m_pAccentEnvMapImage->m_pGeometry != pClip);
    pClip->Release();

    // A snapshot finds its caption above the accent; the window lets the clone keep the tint and rebuilds its own.
    CVisual *pClone = nullptr;
    CHECK_EQ(pWindow->CloneVisualTree(&pClone), S_OK);
    CTopLevelWindow *pCopy = static_cast<CTopLevelWindow *>(pClone);
    CHECK(pCopy->m_pTitleText != nullptr &&
          pCopy->m_pTitleText->GetParent() == pCopy->m_pContentVisual->m_children.GetAt(2));
    CHECK(pWindow->m_pAccentColorRes == nullptr);
    CHECK((pWindow->GetDirtyFlags() & CTLW_DIRTY_ACCENT) != 0);
    CHECK_EQ(pWindow->RenderRecursive(), S_OK);
    CHECK(pWindow->m_pAccentColorRes != nullptr && pWindow->m_pAccentColorRes != pTint);
    CHECK_EQ(pWindow->m_pAccentCanvas->m_instructions.GetCount(), 1);

    // Aero Peek: the frame-only clone has the mesh alone; the full clone has its frame glass above the accent.
    CTopLevelWindow *pPeek = nullptr;
    CHECK_EQ(pWindow->CloneVisualTreeForLivePreview(true, false, &pPeek), S_OK);
    CHECK_EQ(pPeek->m_pContentVisual->m_children.GetCount(), 1);
    CHECK(!(pWindow->m_pAccentCanvas->m_stateFlags & VISUAL_STATE_NOCLONE));
    CTopLevelWindow *pFull = nullptr;
    CHECK_EQ(pWindow->CloneVisualTreeForLivePreview(false, true, &pFull), S_OK);
    CCanvas *pFullContent = pFull->m_pContentVisual;
    CHECK_EQ(pFullContent->m_children.GetCount(), pWindow->m_pContentVisual->m_children.GetCount());
    CHECK(pFullContent->m_children.GetAt(0)->m_instructions[0] == pWindow->m_pAccentCanvas->m_instructions[0]);
    CHECK(pFullContent->m_children.GetAt(1)->m_instructions[0] != pWindow->m_pBlurCanvas->m_instructions[0]);

    pFull->Release();
    pPeek->Release();
    pCopy->Release();
    DestroyWindowVisual(pWindow, pwd, theme.m_cBaseHandles);
    Desk()->m_colorization = saved;
    Desk()->m_themeColorB = savedThemeColor;
}

// PORT10: the records of this type in a visual's last render data (as FindRecord), up to cMax; returns their count.
static UINT FindRecords(const CVisual *pVisual, UINT type, const UINT **rgpRecords, UINT cMax)
{
    UINT count = 0;
    if (!pVisual->m_pRenderDataRes)
        return 0;
    const BYTE *pData = (const BYTE *)LastCommandTo<UINT>(pVisual->m_pRenderDataRes);
    if (!pData || ((const UINT *)pData)[0] != MilCmdRenderData)
        return 0;
    const BYTE *p = pData + 12;
    const BYTE *pEnd = p + ((const UINT *)pData)[2];
    while (p + 8 <= pEnd)
    {
        const UINT *pRecord = (const UINT *)p;
        if (pRecord[1] == type && count < cMax)
            rgpRecords[count++] = pRecord;
        if (!pRecord[0])
            break;
        p += pRecord[0];
    }
    return count;
}

// PORT10: the last rectangle sent to the geometry with this handle, or NULL.
static const MILCMD_RECTANGLEGEOMETRY *LastRectangleOf(UINT hGeometry)
{
    const MILCMD_RECTANGLEGEOMETRY *pFound = nullptr;
    for (UINT i = 0; i < FakeDwmcore::GetCallCount(); i++)
    {
        const FakeCall &call = FakeDwmcore::GetCall(i);
        const MILCMD_RECTANGLEGEOMETRY *pCmd = (const MILCMD_RECTANGLEGEOMETRY *)call.data;
        if (call.kind == FakeCommand && pCmd->Type == MilCmdRectangleGeometry && pCmd->Handle == hGeometry)
            pFound = pCmd;
    }
    return pFound;
}

static void CheckImage(const CMeshImage *pImage, const CBitmapSource *pBitmap, int x, int y, int cx, int cy)
{
    CHECK(pImage != nullptr);
    if (!pImage)
        return;
    CHECK(pImage->GetBitmapSource() == pBitmap);
    CHECK_EQ(pImage->m_offset.x, x);
    CHECK_EQ(pImage->m_offset.y, y);
    CHECK_EQ(pImage->m_size.cx, cx);
    CHECK_EQ(pImage->m_size.cy, cy);
}

// PORT10: docs/accent-plan.md decision 6. Flags 0x20 (left), 0x40 (top), 0x80 (right) and 0x100 (bottom) draw Windows
// 7's frame shadow parts of the inactive normal frame outside those edges of the 400x300 window, in a mesh visual at the
// bottom of the accent canvas: the side shadows (10 wide) along the window, the top and bottom ones (12 high) across it
// and both side shadows. 0x100 alone, drop shadows off, or a region clipping the accent draw none. State 0 takes them
// away with the canvas, and every handle they took.
TEST(CTopLevelWindow_AccentShadows)
{
    SyntheticTheme theme;
    CWindowData *pwd = CreateRecord();
    CTopLevelWindow *pWindow = CreateWindowVisual(pwd);
    const UINT cHandles = FakeDwmcore::CountLiveHandles();
    const bool fHadRenderData = pWindow->m_pContentVisual->m_pRenderDataRes != nullptr;
    WindowFrame *pInactive = CTopLevelWindow::s_rgpwfWindowFrames[1];
    CBitmapSource *pLeft = pInactive->m_parts[CTopLevelWindow::PartShadowLeft][0];
    CBitmapSource *pTop = pInactive->m_parts[CTopLevelWindow::PartShadowTop][0];
    CBitmapSource *pRight = pInactive->m_parts[CTopLevelWindow::PartShadowRight][0];
    CBitmapSource *pBottom = pInactive->m_parts[CTopLevelWindow::PartShadowBottom][0];

    // All four edges (10240's demo cell 11), on an opaque accent.
    ACCENT_POLICY all = { ACCENT_STATE_OPAQUE, 0x1E0, 0xFF2020C0, 0 };
    pwd->m_accent = all;
    pWindow->OnAccentPolicyUpdated();
    CHECK_EQ(pWindow->RenderRecursive(), S_OK);
    CCanvas *pAccent = pWindow->m_pAccentCanvas;
    CMesh2DVisual *pMesh = pWindow->m_pAccentShadowMesh;
    CHECK(pAccent != nullptr && pMesh != nullptr);
    if (!pAccent || !pMesh)
        return;
    CHECK_EQ(pAccent->m_children.GetCount(), 1);
    CHECK(pAccent->m_children.GetAt(0) == pMesh);
    CHECK_EQ(pMesh->GetMeshImageCount(), 4);
    CheckImage(pWindow->m_rgpAccentShadows[0], pLeft, -10, 0, 10, 300);
    CheckImage(pWindow->m_rgpAccentShadows[1], pTop, -10, -12, 420, 12);
    CheckImage(pWindow->m_rgpAccentShadows[2], pRight, 400, 0, 10, 300);
    CheckImage(pWindow->m_rgpAccentShadows[3], pBottom, -10, 300, 420, 12);
    CHECK(FindRecord(pMesh, MilDrawMesh2D) != nullptr);
    CHECK(FindRecord(pAccent, MilDrawGeometry) != nullptr);     // the fill is unchanged

    // Start's edges (top and right): two images; the top still spans both side shadows' widths.
    pwd->m_accent.dwFlags = 0xC0;
    pWindow->OnAccentPolicyUpdated();
    CHECK_EQ(pWindow->RenderRecursive(), S_OK);
    CHECK(pWindow->m_pAccentShadowMesh == pMesh);
    CHECK_EQ(pMesh->GetMeshImageCount(), 2);
    CHECK(pWindow->m_rgpAccentShadows[0] == nullptr && pWindow->m_rgpAccentShadows[3] == nullptr);
    CheckImage(pWindow->m_rgpAccentShadows[1], pTop, -10, -12, 420, 12);
    CheckImage(pWindow->m_rgpAccentShadows[2], pRight, 400, 0, 10, 300);

    // The window grows: the shadows follow.
    pwd->m_rcWindow.right = 600;
    pwd->m_rcVisual.right = 600;
    CHECK_EQ(pWindow->OnWindowSizeUpdated(), S_OK);
    CHECK_EQ(pWindow->RenderRecursive(), S_OK);
    CheckImage(pWindow->m_rgpAccentShadows[1], pTop, -10, -12, 520, 12);
    CheckImage(pWindow->m_rgpAccentShadows[2], pRight, 500, 0, 10, 300);

    // 0x100 alone: none, as on 10240.
    pwd->m_accent.dwFlags = 0x100;
    pWindow->OnAccentPolicyUpdated();
    CHECK_EQ(pWindow->RenderRecursive(), S_OK);
    CHECK(pWindow->m_pAccentShadowMesh == nullptr);
    CHECK_EQ(pAccent->m_children.GetCount(), 0);

    // "Show shadows under windows" off: none; on again: back.
    pwd->m_accent.dwFlags = 0x1E0;
    Desk()->m_fDropShadow = false;
    pWindow->OnAccentPolicyUpdated();
    CHECK_EQ(pWindow->RenderRecursive(), S_OK);
    CHECK(pWindow->m_pAccentShadowMesh == nullptr);
    Desk()->m_fDropShadow = true;
    pWindow->OnSettingsUpdated(0x100);
    CHECK_EQ(pWindow->RenderRecursive(), S_OK);
    CHECK(pWindow->m_pAccentShadowMesh != nullptr);
    if (pWindow->m_pAccentShadowMesh)
        CHECK_EQ(pWindow->m_pAccentShadowMesh->GetMeshImageCount(), 4);

    // A snapshot carries the shadows; the window keeps drawing its own.
    CVisual *pClone = nullptr;
    CHECK_EQ(pWindow->CloneVisualTree(&pClone), S_OK);
    CTopLevelWindow *pCopy = static_cast<CTopLevelWindow *>(pClone);
    CHECK_EQ(pCopy->m_pContentVisual->m_children.GetAt(0)->m_children.GetCount(), 1);
    CHECK_EQ(pWindow->RenderRecursive(), S_OK);
    CHECK(pWindow->m_pAccentShadowMesh && FindRecord(pWindow->m_pAccentShadowMesh, MilDrawMesh2D) != nullptr);
    pCopy->Release();

    // A region clipping the accent: none (10240 clips them away with the rest of the accent).
    CResource *pClip = nullptr;
    CHECK_EQ(ResourceHelper::CreateRectangleGeometry(10, 10, 50, 50, &pClip), S_OK);
    pwd->m_pClipResource = pClip;
    pwd->m_accent.dwFlags = 0x1E0 | ACCENT_FLAG_CLIP;
    pWindow->OnAccentPolicyUpdated();
    CHECK_EQ(pWindow->RenderRecursive(), S_OK);
    CHECK(pWindow->m_pAccentShadowMesh == nullptr);
    pwd->m_pClipResource = nullptr;
    pClip->Release();

    // State 0: everything goes.
    pwd->m_accent.dwFlags = 0x1E0;
    pWindow->OnAccentPolicyUpdated();
    CHECK_EQ(pWindow->RenderRecursive(), S_OK);
    CHECK(pWindow->m_pAccentShadowMesh != nullptr);
    ACCENT_POLICY none = {};
    pwd->m_accent = none;
    pWindow->OnAccentPolicyUpdated();
    CHECK_EQ(pWindow->RenderRecursive(), S_OK);
    CHECK(pWindow->m_pAccentCanvas == nullptr && pWindow->m_pAccentShadowMesh == nullptr);
    for (UINT i = 0; i < 4; i++)
        CHECK(pWindow->m_rgpAccentShadows[i] == nullptr);
    CHECK_EQ(FakeDwmcore::CountLiveHandles(),
             cHandles + ((!fHadRenderData && pWindow->m_pContentVisual->m_pRenderDataRes) ? 1u : 0u));

    DestroyWindowVisual(pWindow, pwd, theme.m_cBaseHandles);
}

// PORT10: docs/accent-plan.md section 3, flag 0x200. The rectangle of DwmpUpdateAccentBlurRect (CWindowData's
// m_rcAccentBlur, window pixels) limits the accent of the 400x300 window, as the taskbar thumbnails' glass covers only
// the thumbnails of a window as wide as the screen: the glass and its environment map take the rectangle, cut to the
// window. A clipped accent draws no occlusion and no shadows. Flag 0x10 with a region takes the region instead; an
// empty rectangle, the window again.
TEST(CTopLevelWindow_AccentBlurRect)
{
    SyntheticTheme theme;
    CWindowData *pwd = CreateRecord();
    CTopLevelWindow *pWindow = CreateWindowVisual(pwd);

    // The thumbnails' accent: state 3, flag 0x200, then the rectangle.
    ACCENT_POLICY thumbnails = { ACCENT_STATE_GLASS, 0x200, 0, 0 };
    pwd->m_accent = thumbnails;
    const RECT rcThumbnail = { 50, 20, 150, 120 };
    pwd->m_rcAccentBlur = rcThumbnail;
    pWindow->OnAccentPolicyUpdated();
    CHECK_EQ(pWindow->RenderRecursive(), S_OK);
    CHECK(pWindow->m_pAccentCanvas != nullptr && pWindow->m_pAccentEnvMapImage != nullptr);
    if (!pWindow->m_pAccentCanvas || !pWindow->m_pAccentEnvMapImage)
        return;
    const UINT *pGlass = FindRecord(pWindow->m_pAccentCanvas, MilDrawGlass);
    CResource *pGeometry = pWindow->m_pAccentEnvMapImage->m_pGeometry;
    CHECK(pGlass != nullptr && pGeometry != nullptr && pGlass[2] == pGeometry->GetHandle());
    const MILCMD_RECTANGLEGEOMETRY *pRect = LastCommandTo<MILCMD_RECTANGLEGEOMETRY>(pGeometry);
    CHECK(pRect != nullptr && pRect->Rect.X == 50.0 && pRect->Rect.Y == 20.0 && pRect->Rect.Width == 100.0 &&
          pRect->Rect.Height == 100.0);

    // Beyond the window: cut to it.
    const RECT rcBeyond = { 350, 250, 500, 400 };
    pwd->m_rcAccentBlur = rcBeyond;
    pWindow->OnAccentPolicyUpdated();
    CHECK_EQ(pWindow->RenderRecursive(), S_OK);
    pRect = LastCommandTo<MILCMD_RECTANGLEGEOMETRY>(pWindow->m_pAccentEnvMapImage->m_pGeometry);
    CHECK(pRect != nullptr && pRect->Rect.X == 350.0 && pRect->Rect.Y == 250.0 && pRect->Rect.Width == 50.0 &&
          pRect->Rect.Height == 50.0);

    // State 1 with shadow flags: the fill takes the rectangle, nothing is occluded, no shadows.
    ACCENT_POLICY opaque = { ACCENT_STATE_OPAQUE, 0x1E0, 0xFF2020C0, 0 };
    pwd->m_accent = opaque;
    pwd->m_rcAccentBlur = rcThumbnail;
    pWindow->OnAccentPolicyUpdated();
    CHECK_EQ(pWindow->RenderRecursive(), S_OK);
    const UINT *pFill = FindRecord(pWindow->m_pAccentCanvas, MilDrawGeometry);
    CHECK(pFill != nullptr);
    if (pFill)
    {
        pRect = LastRectangleOf(pFill[3]);
        CHECK(pRect != nullptr && pRect->Rect.X == 50.0 && pRect->Rect.Width == 100.0);
    }
    CHECK(FindRecord(pWindow->m_pContentVisual, MilDrawOcclusionRectangle) == nullptr);
    CHECK(pWindow->m_pAccentShadowMesh == nullptr);

    // Flag 0x10 with a region: the region, not the rectangle.
    CResource *pClip = nullptr;
    CHECK_EQ(ResourceHelper::CreateRectangleGeometry(10, 10, 50, 50, &pClip), S_OK);
    pwd->m_pClipResource = pClip;
    pwd->m_accent = thumbnails;
    pwd->m_accent.dwFlags |= ACCENT_FLAG_CLIP;
    pWindow->OnAccentPolicyUpdated();
    CHECK_EQ(pWindow->RenderRecursive(), S_OK);
    CHECK(pWindow->m_pAccentEnvMapImage->m_pGeometry == pClip);
    pwd->m_pClipResource = nullptr;
    pClip->Release();

    // An empty rectangle: the whole window, and state 1 occludes again.
    pwd->m_accent = opaque;
    SetRectEmpty(&pwd->m_rcAccentBlur);
    pWindow->OnAccentPolicyUpdated();
    CHECK_EQ(pWindow->RenderRecursive(), S_OK);
    pFill = FindRecord(pWindow->m_pAccentCanvas, MilDrawGeometry);
    CHECK(pFill != nullptr);
    if (pFill)
    {
        pRect = LastRectangleOf(pFill[3]);
        CHECK(pRect != nullptr && pRect->Rect.X == 0.0 && pRect->Rect.Width == 400.0 && pRect->Rect.Height == 300.0);
    }
    CHECK(FindRecord(pWindow->m_pContentVisual, MilDrawOcclusionRectangle) != nullptr);
    CHECK(pWindow->m_pAccentShadowMesh != nullptr);

    ACCENT_POLICY none = {};
    pwd->m_accent = none;
    pWindow->OnAccentPolicyUpdated();
    CHECK_EQ(pWindow->RenderRecursive(), S_OK);
    DestroyWindowVisual(pWindow, pwd, theme.m_cBaseHandles);
}

struct MonitorList
{
    RECT rc[16];
    UINT count;
};

static BOOL CALLBACK CollectMonitor(HMONITOR, HDC, RECT *prcMonitor, LPARAM lParam)
{
    MonitorList *pList = (MonitorList *)lParam;
    if (pList->count < ARRAYSIZE(pList->rc))
        pList->rc[pList->count++] = *prcMonitor;
    return TRUE;
}

// PORT10: docs/accent-plan.md decision 7. Flag 4: the fill of states 1 and 2 covers each of this machine's monitors (in
// window pixels: the window is at (100, 50)); with 8, all but the one at the origin, and nothing is occluded. With a
// region clipping the accent the region is filled, as before. 0x800: no fill and no occlusion; in state 3 the tint
// gives way to the blur alone.
TEST(CTopLevelWindow_AccentMonitors)
{
    SyntheticTheme theme;
    MonitorList monitors = {};
    EnumDisplayMonitors(nullptr, nullptr, CollectMonitor, (LPARAM)&monitors);
    CHECK(monitors.count > 0);
    CWindowData *pwd = CreateRecord();
    CTopLevelWindow *pWindow = CreateWindowVisual(pwd);
    CCanvas *pContent = pWindow->m_pContentVisual;

    ACCENT_POLICY monitorFill = { ACCENT_STATE_OPAQUE, ACCENT_FLAG_ALL_MONITORS, 0xFF2020C0, 0 };
    pwd->m_accent = monitorFill;
    pWindow->OnAccentPolicyUpdated();
    CHECK_EQ(pWindow->RenderRecursive(), S_OK);
    CCanvas *pAccent = pWindow->m_pAccentCanvas;
    CHECK(pAccent != nullptr);
    if (!pAccent)
        return;
    const UINT *rgpFills[16];
    UINT cFills = FindRecords(pAccent, MilDrawGeometry, rgpFills, ARRAYSIZE(rgpFills));
    CHECK_EQ(cFills, monitors.count);
    for (UINT i = 0; i < cFills && i < monitors.count; i++)
    {
        CHECK(rgpFills[i][2] == pWindow->m_pAccentBrush->GetHandle());
        const MILCMD_RECTANGLEGEOMETRY *pRect = LastRectangleOf(rgpFills[i][3]);
        const RECT &rc = monitors.rc[i];
        CHECK(pRect != nullptr && pRect->Rect.X == rc.left - 100 && pRect->Rect.Y == rc.top - 50 &&
              pRect->Rect.Width == rc.right - rc.left && pRect->Rect.Height == rc.bottom - rc.top);
    }
    CHECK(FindRecord(pContent, MilDrawOcclusionRectangle) != nullptr);

    // Flag 8: not the monitor at the origin, and no occlusion.
    UINT cOrigin = 0;
    for (UINT i = 0; i < monitors.count; i++)
        cOrigin += (monitors.rc[i].left == 0 && monitors.rc[i].top == 0) ? 1 : 0;
    pwd->m_accent.dwFlags = ACCENT_FLAG_ALL_MONITORS | ACCENT_FLAG_SKIP_ORIGIN;
    pWindow->OnAccentPolicyUpdated();
    CHECK_EQ(pWindow->RenderRecursive(), S_OK);
    CHECK_EQ(pAccent->m_instructions.GetCount(), monitors.count - cOrigin);
    CHECK_EQ(pContent->m_instructions.GetCount(), 0);

    // State 2 fills the monitors too.
    pwd->m_accent.dwState = ACCENT_STATE_TRANSLUCENT;
    pwd->m_accent.dwFlags = ACCENT_FLAG_ALL_MONITORS | ACCENT_FLAG_COLOR;
    pWindow->OnAccentPolicyUpdated();
    CHECK_EQ(pWindow->RenderRecursive(), S_OK);
    CHECK_EQ(pAccent->m_instructions.GetCount(), monitors.count);

    // A region clipping the accent: the region's fill.
    CResource *pClip = nullptr;
    CHECK_EQ(ResourceHelper::CreateRectangleGeometry(10, 10, 50, 50, &pClip), S_OK);
    pwd->m_pClipResource = pClip;
    pwd->m_accent.dwFlags = ACCENT_FLAG_ALL_MONITORS | ACCENT_FLAG_CLIP;
    pWindow->OnAccentPolicyUpdated();
    CHECK_EQ(pWindow->RenderRecursive(), S_OK);
    CHECK_EQ(pAccent->m_instructions.GetCount(), 1);
    const UINT *pFill = FindRecord(pAccent, MilDrawGeometry);
    CHECK(pFill != nullptr && pFill[3] == pClip->GetHandle());
    pwd->m_pClipResource = nullptr;
    pClip->Release();

    // 0x800 on state 1: nothing drawn, nothing occluded.
    pwd->m_accent.dwState = ACCENT_STATE_OPAQUE;
    pwd->m_accent.dwFlags = ACCENT_FLAG_NO_FILL;
    pWindow->OnAccentPolicyUpdated();
    CHECK_EQ(pWindow->RenderRecursive(), S_OK);
    CHECK(pWindow->m_pAccentCanvas == pAccent);
    CHECK_EQ(pAccent->m_instructions.GetCount(), 0);
    CHECK(pWindow->m_pAccentBrush == nullptr);
    CHECK_EQ(pContent->m_instructions.GetCount(), 0);

    // 0x800 on a tinted state 3: glass of the blur alone (colour balance 0, blur balance 1).
    ACCENT_POLICY tint = { ACCENT_STATE_GLASS, ACCENT_FLAG_COLOR | ACCENT_FLAG_NO_FILL, 0x990000FF, 0 };
    pwd->m_accent = tint;
    pWindow->OnAccentPolicyUpdated();
    CHECK_EQ(pWindow->RenderRecursive(), S_OK);
    CGlassColorizationResources *pTint = pWindow->m_pAccentColorRes;
    CHECK(pTint != nullptr);
    if (pTint)
    {
        CHECK(LastCommandTo<MILCMD_DOUBLERESOURCE>(pTint->m_pColorBalance)->Value == 0.0);
        CHECK(LastCommandTo<MILCMD_DOUBLERESOURCE>(pTint->m_pBlurBalance)->Value == 1.0);
    }

    DestroyWindowVisual(pWindow, pwd, theme.m_cBaseHandles);
}

// Clones: a frozen copy takes over the glass resources; Aero Peek's clones leave the source's flags clean.
TEST(CTopLevelWindow_Clones)
{
    SyntheticTheme theme;
    CWindowData *pwd = CreateRecord();
    CTopLevelWindow *pWindow = CreateWindowVisual(pwd);

    // The frame-only peek clone: the content has just the mesh, drawn by one instruction.
    CTopLevelWindow *pPeek = nullptr;
    CHECK_EQ(pWindow->CloneVisualTreeForLivePreview(true, false, &pPeek), S_OK);
    CHECK_EQ(pPeek->m_pContentVisual->m_children.GetCount(), 1);
    CHECK_EQ(pPeek->m_pContentVisual->m_children.GetAt(0)->m_instructions.GetCount(), 1);
    CHECK(!(pWindow->m_flags & CTLW_CLONING_LIVEPREVIEW));
    CHECK(!pWindow->m_pRootMesh->m_fCloneAsCanvas);
    CHECK(!(pWindow->m_pNCRoot->m_stateFlags & VISUAL_STATE_NOCLONE));
    CHECK(!(pWindow->m_pTitleText->m_stateFlags & VISUAL_STATE_NOCLONE));
    CHECK(!(pWindow->m_pBlurCanvas->m_stateFlags & VISUAL_STATE_NOCLONE));
    // The full clone keeps the glass (it has an instruction) and the rest of the frame.
    CTopLevelWindow *pFull = nullptr;
    CHECK_EQ(pWindow->CloneVisualTreeForLivePreview(false, true, &pFull), S_OK);
    CHECK_EQ(pFull->m_pContentVisual->m_children.GetCount(), 4);

    // A snapshot clone (after the peek ones: the source's mesh images give their mesh resources to the clone and
    // are only rebuilt when the frame changes, see docs/CTopLevelWindow.md, open questions).
    CVisual *pClone = nullptr;
    CHECK_EQ(pWindow->CloneVisualTree(&pClone), S_OK);
    CTopLevelWindow *pCopy = static_cast<CTopLevelWindow *>(pClone);
    CHECK((pCopy->m_flags & CTLW_CLONE) != 0);
    CHECK(pCopy->m_pContentVisual != nullptr);
    CHECK(pCopy->m_pNCRoot != nullptr && pCopy->m_pNCParent != nullptr);
    CHECK(pCopy->m_pTitleText != nullptr);
    CHECK(memcmp(&pCopy->m_marGlass, &pWindow->m_marGlass, sizeof(MARGINS)) == 0);
    CHECK_EQ(pCopy->m_partSizes[0], 10);
    for (UINT i = 0; i < 4; i++)
        CHECK(pWindow->m_rgpGlassGeom[i] == nullptr);
    CHECK(pWindow->m_pGlassColorRes == nullptr);
    CHECK((pWindow->GetDirtyFlags() & CTLW_DIRTY_CLIENTGLASS) != 0);
    CHECK_EQ(pCopy->RenderRecursive(), S_OK);
    CHECK_EQ(pWindow->RenderRecursive(), S_OK);
    for (UINT i = 0; i < 4; i++)
        CHECK(pWindow->m_rgpGlassGeom[i] != nullptr);

    pFull->Release();
    pPeek->Release();
    pCopy->Release();
    DestroyWindowVisual(pWindow, pwd, theme.m_cBaseHandles);
}

// Through CWindowList, as on Windows 7: a new window's content is shown (CTopLevelWindow3D::ShowWindow connects
// it), and win32k's hit test is answered only for caption elements; elsewhere it gets HTERROR with fHandled
// false, so it hit-tests the resize borders and the client area itself.
TEST(CTopLevelWindow_WindowListShowAndHitTest)
{
    SyntheticTheme theme;
    {
        WindowListFixture fixture;
        FakeWindow window((HWND)0x100, { 10, 20, 210, 220 });
        window.m_style = WS_VISIBLE | WS_OVERLAPPEDWINDOW;
        fixture.Create(window);
        CHECK_EQ(fixture.m_pDesk->m_pSceneRootVisual->RenderRecursive(), S_OK);
        CTopLevelWindow *pWindow = window.Data()->m_pTopLevel;
        CHECK(pWindow != nullptr);
        CHECK((pWindow->m_pContentVisual->m_stateFlags & VISUAL_STATE_CONNECTED) != 0);

        // dwmredir reports the frame (client margins and border) after creating the window.
        CHECK_EQ(fixture.m_pList->ClientMarginsChange(&window), S_OK);
        CHECK_EQ(fixture.m_pDesk->m_pSceneRootVisual->RenderRecursive(), S_OK);
        CHECK_EQ(pWindow->m_marClient.cyTopHeight, 30);
        MILCMD_DWM_REDIRECTION_HITTESTQUERY query = {};
        query.hwnd = (HWND)0x100;
        query.message = WM_NCHITTEST;
        query.pt = { 60, 30 };                  // the caption, between the icon and the buttons
        CHECK_EQ(fixture.m_pList->HitTestQuery(&query), S_OK);
        CHECK_EQ(query.hitTest, HTCAPTION);
        CHECK(query.fHandled);
        query.pt = { 110, 120 };                // the client area
        CHECK_EQ(fixture.m_pList->HitTestQuery(&query), S_OK);
        CHECK_EQ(query.hitTest, HITTEST_UNHANDLED);
        CHECK(!query.fHandled);
        query.hwnd = (HWND)0x999;               // a window DWM does not know
        CHECK_EQ(fixture.m_pList->HitTestQuery(&query), S_OK);
        CHECK_EQ(query.hitTest, HITTEST_UNHANDLED);
        CHECK(!query.fHandled);

        fixture.Destroy(window);
    }
    CHECK_EQ(FakeDwmcore::CountLiveHandles(), theme.m_cBaseHandles);
}

// The live-preview fade sets the visual's alpha (opcode 31) every tick until the timeline ends.
TEST(CTopLevelWindow_LivePreviewFade)
{
    SyntheticTheme theme;
    CWindowData *pwd = CreateRecord();
    CTopLevelWindow *pWindow = CreateWindowVisual(pwd);
    Desk()->m_bMinAnimateEnabled = 1;

    CHECK_EQ(pWindow->StartLivePreviewAnimation(LivePreviewAnimation::NormalToGlass), S_OK);
    CHECK_EQ(pWindow->m_cLivePreviewAnimations, 1);
    CHECK_EQ(pWindow->OnGlobalTimeUpdated(), S_OK);
    UINT mark = FakeDwmcore::GetCallCount();
    CHECK_EQ(pWindow->RenderRecursive(), S_OK);
    bool fAlpha = false;
    for (UINT i = mark; i < FakeDwmcore::GetCallCount(); i++)
    {
        const FakeCall &call = FakeDwmcore::GetCall(i);
        if (call.kind == FakeCommand && *(const UINT *)call.data == 31)
            fAlpha = true;
    }
    CHECK(fAlpha);
    SetGlobalTime(1.0);
    CHECK_EQ(pWindow->OnGlobalTimeUpdated(), S_OK);
    CHECK_EQ(pWindow->RenderRecursive(), S_OK);
    CHECK_EQ(pWindow->m_cLivePreviewAnimations, 0);
    CHECK(pWindow->m_pLivePreviewTimeline == nullptr);

    Desk()->m_bMinAnimateEnabled = 0;
    pwd->m_pTopLevel = nullptr;
    pWindow->Release();
    FreeWindowData(pwd);
}

// Cuts the frames out of a real DWMWindow theme. fRequire: the theme is the Windows 7 one, so every part must exist.
static void CheckThemeImages(HTHEME hTheme, HMODULE hModule, bool fRequire)
{
    CDesktopManager *pDesk = Desk();
    pDesk->m_hThemeDWM = hTheme;
    pDesk->m_hThemeModule = hModule;
    HRESULT hr = CTopLevelWindow::EnsureImages(g_pFakeChannel);
    if (FAILED(hr))
    {
        printf("  EnsureImages: 0x%08lX (theme without the Windows 7 parts)%s\n", hr, fRequire ? "" : ", skipped");
        CHECK(!fRequire);
    }
    else
    {
        CHECK(CTopLevelWindow::s_pbsNonClientAtlas != nullptr);
        CHECK(CTopLevelWindow::s_pbsEnvironmentMap != nullptr);
        for (UINT f = 0; f < CTopLevelWindow::c_cWindowFrames; f++)
        {
            WindowFrame *pFrame = CTopLevelWindow::s_rgpwfWindowFrames[f];
            bool fTool = f == 4 || f == 5;
            CHECK(pFrame->m_parts[CTopLevelWindow::PartEnvironmentMap][0] == CTopLevelWindow::s_pbsEnvironmentMap);
            for (UINT part = 1; part <= CTopLevelWindow::PartBorderBottomRight; part++)
                CHECK(pFrame->m_parts[part][0] != nullptr);
            for (UINT part = CTopLevelWindow::PartTopLeft; part <= CTopLevelWindow::PartTopRight; part++)
                CHECK(pFrame->m_parts[part][1] != nullptr);
            CHECK((pFrame->m_parts[CTopLevelWindow::PartShadowLeft][0] != nullptr) == (f != 2 && f != 3));
            CHECK_EQ(pFrame->m_rgCaptionStrip[0].GetCount(), fTool ? 0u : 4u);
            CHECK_EQ(pFrame->m_rgCaptionStrip[3].GetCount(), 4);
            CHECK_EQ(pFrame->m_dpi[2].m_rgGlyph[0].GetCount(), 4);
            CHECK_EQ(pFrame->m_dpi[2].m_rgGlyph[3].GetCount(), fTool ? 0u : 4u);
            CHECK((pFrame->m_pGlowClose != nullptr) == (f < 6));
            CHECK((pFrame->m_pGlow != nullptr) == (f < 4));
            CHECK(pFrame->m_pCaptionGlow != nullptr);
            CHECK_EQ(pFrame->m_cornerHalf, fTool ? 0 : 6);
            CHECK(pFrame->m_colorizationAlpha > 0.0f);
        }
    }

    CTopLevelWindow::CleanupThemeStatics();
    CHECK_EQ(CTopLevelWindow::s_rgpwfWindowFrames.GetCount(), 0);
    pDesk->m_hThemeDWM = nullptr;
    pDesk->m_hThemeModule = nullptr;
}

// The real theme's atlas, when the system's DWMWindow class exists (Windows 7 or a Windows 7 style theme).
TEST(CTopLevelWindow_ThemeImages)
{
    HTHEME hTheme = OpenThemeData(nullptr, L"DWMWindow");
    WCHAR szThemeFile[MAX_PATH];
    HMODULE hModule = nullptr;
    if (hTheme && SUCCEEDED(GetCurrentThemeName(szThemeFile, MAX_PATH, nullptr, 0, nullptr, 0)))
        hModule = LoadLibraryExW(szThemeFile, nullptr, LOAD_LIBRARY_AS_DATAFILE);
    if (!hModule)
    {
        printf("  no DWMWindow theme, skipped\n");
        if (hTheme)
            CloseThemeData(hTheme);
        return;
    }
    CheckThemeImages(hTheme, hModule, false);
    FreeLibrary(hModule);
    CloseThemeData(hTheme);
    CHECK_EQ(FakeDwmcore::CountLiveHandles(), 0);
}

// PORT10: the File theme backend (platform/ThemeSource) with the repository's Windows 7 aero.msstyles.
// Where the running uxtheme is not audited (Windows 7 itself, other Windows 10 builds) the test is skipped.
struct FileThemeScope
{
    FileThemeScope()
    {
        ThemeSource::SetBackend(ThemeSource::BackendFile);
        ThemeSource::SetFilePath(UDWM_TEST_THEME_FILE);
    }
    ~FileThemeScope()
    {
        ThemeSource::SetFilePath(nullptr);
        ThemeSource::SetBackend(ThemeSource::BackendSystem);
    }
};

TEST(ThemeSource_FileImages)
{
    if (!ThemeSource::IsFileBackendSupported())
    {
        printf("  uxtheme not audited for the file loader, skipped\n");
        return;
    }
    FileThemeScope scope;
    HTHEME hTheme = ThemeSource::OpenTheme(L"DWMWindow");
    CHECK(hTheme != nullptr);
    if (!hTheme)
    {
        printf("  OpenTheme: last error 0x%08lX\n", GetLastError());
        return;
    }
    WCHAR szThemeFile[MAX_PATH];
    CHECK_EQ(ThemeSource::GetThemeFileName(szThemeFile, MAX_PATH), S_OK);
    CHECK(lstrcmpiW(szThemeFile, UDWM_TEST_THEME_FILE) == 0);

    // The values LoadTheme reads, and stream 213 (CBitmapSource::CreateCompressedBitmap) from the datafile module.
    int value = 0;
    CHECK_EQ(GetThemeInt(hTheme, 0, 0, 2431, &value), S_OK);
    CHECK_EQ(GetThemeInt(hTheme, 56, 1, 2431, &value), S_OK);
    CHECK_EQ(GetThemeInt(hTheme, 56, 3, 2431, &value), S_OK);
    HMODULE hModule = LoadLibraryExW(szThemeFile, nullptr, LOAD_LIBRARY_AS_DATAFILE);
    CHECK(hModule != nullptr);
    void *pvStream = nullptr;
    DWORD cbStream = 0;
    CHECK_EQ(GetThemeStream(hTheme, 0, 0, 213, &pvStream, &cbStream, hModule), S_OK);
    CHECK(cbStream > 0);

    // The Windows 7 theme has every part, so the frames must be complete.
    if (hModule)
        CheckThemeImages(hTheme, hModule, true);
    CHECK_EQ(FakeDwmcore::CountLiveHandles(), 0);
    if (hModule)
        FreeLibrary(hModule);
    CHECK_EQ(ThemeSource::CloseTheme(hTheme), S_OK);
    // The file is freed with its last theme.
    CHECK(FAILED(ThemeSource::GetThemeFileName(szThemeFile, MAX_PATH)));
}

TEST(ThemeSource_FileMissing)
{
    if (!ThemeSource::IsFileBackendSupported())
    {
        printf("  uxtheme not audited for the file loader, skipped\n");
        return;
    }
    ThemeSource::SetBackend(ThemeSource::BackendFile);
    ThemeSource::SetFilePath(L"C:\\opendwm-no-such-dir\\aero.msstyles");
    SetLastError(0);
    HTHEME hTheme = ThemeSource::OpenTheme(L"DWMWindow");
    CHECK(hTheme == nullptr);
    CHECK(GetLastError() != 0);    // CDesktopManager::LoadTheme turns it into its HRESULT
    ThemeSource::SetFilePath(nullptr);
    ThemeSource::SetBackend(ThemeSource::BackendSystem);
}

#include "platform/Platform.h"
#include "platform/UserKeys.h"
#define USERKEYS_TEST_BUILD(build) Platform::SetOsBuildForTests(build)
#define USERKEYS_TEST_RESTORE() Platform::SetOsBuildForTests(Platform::GetRealOsBuild())

// PORT10: the user's settings keys (src/platform/UserKeys.h). A key winlogon handed over is read and written in
// HKEY_CURRENT_USER's place, through a duplicate, without being opened by name; with none, the original's call on
// HKEY_CURRENT_USER is made (always on Windows 7, where the source is not even asked).
namespace
{
HKEY s_hkeyHandedOver, s_hkeyPolicyHandedOver;
int s_cSourceAsked;

BOOL FakeOpenUserKey(BOOL fPolicy, HKEY *phKey)
{
    ++s_cSourceAsked;
    *phKey = nullptr;
    HKEY hkey = fPolicy ? s_hkeyPolicyHandedOver : s_hkeyHandedOver;
    if (!hkey)
        return FALSE;
    return DuplicateHandle(GetCurrentProcess(), hkey, GetCurrentProcess(), reinterpret_cast<HANDLE *>(phKey), 0, FALSE,
                           DUPLICATE_SAME_ACCESS);
}
}

TEST(UserKeys_HandedOverKeyWins)
{
    const WCHAR c_szUser[] = L"Software\\OpenDWM-test\\user", c_szOwn[] = L"Software\\OpenDWM-test\\own";
    HKEY hkeyUser = nullptr, hkeyOwn = nullptr;
    CHECK_EQ(RegCreateKeyExW(HKEY_CURRENT_USER, c_szUser, 0, nullptr, 0, KEY_ALL_ACCESS, nullptr, &hkeyUser, nullptr), 0);
    CHECK_EQ(RegCreateKeyExW(HKEY_CURRENT_USER, c_szOwn, 0, nullptr, 0, KEY_ALL_ACCESS, nullptr, &hkeyOwn, nullptr), 0);
    DWORD dwUser = 0x1111, dwOwn = 0x2222, dw = 0;
    RegSetValueExW(hkeyUser, L"Value", 0, REG_DWORD, reinterpret_cast<const BYTE *>(&dwUser), sizeof(dwUser));
    RegSetValueExW(hkeyOwn, L"Value", 0, REG_DWORD, reinterpret_cast<const BYTE *>(&dwOwn), sizeof(dwOwn));
    const DWORD c_dwFlags = RRF_RT_REG_DWORD | RRF_ZEROONFAILURE;

    USERKEYS_TEST_BUILD(10240);
    UserKeys::SetSourceForTests(FakeOpenUserKey);

    // Nothing handed over: this process's own key.
    s_hkeyHandedOver = nullptr;
    CHECK_EQ(UserKeys::GetDword(false, c_szOwn, L"Value", c_dwFlags, &dw), 0);
    CHECK_EQ(dw, 0x2222u);

    // Handed over: the user's key, whatever the name says, for every kind of call.
    s_hkeyHandedOver = hkeyUser;
    CHECK_EQ(UserKeys::GetDword(false, c_szOwn, L"Value", c_dwFlags, &dw), 0);
    CHECK_EQ(dw, 0x1111u);
    CHECK_EQ(UserKeys::SetDword(c_szOwn, L"Written", 7), 0);
    HKEY hKey = nullptr;
    CHECK_EQ(UserKeys::Open(false, c_szOwn, KEY_QUERY_VALUE, &hKey), 0);
    CHECK(hKey && hKey != hkeyUser);
    DWORD cb = sizeof(dw);
    CHECK_EQ(RegQueryValueExW(hKey, L"Written", nullptr, nullptr, reinterpret_cast<BYTE *>(&dw), &cb), 0);
    CHECK_EQ(dw, 7u);
    RegCloseKey(hKey);
    CHECK_EQ(UserKeys::Create(c_szOwn, KEY_SET_VALUE, &hKey), 0);
    CHECK_EQ(RegSetValueExW(hKey, L"Created", 0, REG_DWORD, reinterpret_cast<const BYTE *>(&dwOwn), sizeof(dwOwn)), 0);
    RegCloseKey(hKey);
    cb = sizeof(dw);
    CHECK_EQ(RegQueryValueExW(hkeyUser, L"Created", nullptr, nullptr, reinterpret_cast<BYTE *>(&dw), &cb), 0);
    CHECK(RegQueryValueExW(hkeyOwn, L"Written", nullptr, nullptr, nullptr, nullptr) != 0);
    CHECK(RegQueryValueExW(hkeyOwn, L"Created", nullptr, nullptr, nullptr, nullptr) != 0);
    // The policy key was not handed over: HKEY_CURRENT_USER's.
    CHECK_EQ(UserKeys::GetDword(true, c_szOwn, L"Value", c_dwFlags, &dw), 0);
    CHECK_EQ(dw, 0x2222u);

    // Windows 7: the source is not asked.
    USERKEYS_TEST_BUILD(7601);
    s_cSourceAsked = 0;
    CHECK_EQ(UserKeys::GetDword(false, c_szOwn, L"Value", c_dwFlags, &dw), 0);
    CHECK_EQ(dw, 0x2222u);
    CHECK_EQ(s_cSourceAsked, 0);

    USERKEYS_TEST_RESTORE();
    UserKeys::SetSourceForTests(nullptr);
    s_hkeyHandedOver = nullptr;
    RegCloseKey(hkeyUser);
    RegCloseKey(hkeyOwn);
    RegDeleteKeyW(HKEY_CURRENT_USER, c_szUser);
    RegDeleteKeyW(HKEY_CURRENT_USER, c_szOwn);
    RegDeleteKeyW(HKEY_CURRENT_USER, L"Software\\OpenDWM-test");
}

// PORT10: ThemeBackend and ThemeFile are the user's. When the user changes while the theme is open, UnloadTheme still
// closes it as what it was opened as, and LoadTheme then opens the new user's.
TEST(ThemeSource_PerUser)
{
    if (!ThemeSource::IsFileBackendSupported())
    {
        printf("  uxtheme not audited for the file loader, skipped\n");
        return;
    }
    const WCHAR c_szA[] = L"Software\\OpenDWM-test\\userA", c_szB[] = L"Software\\OpenDWM-test\\userB";
    const WCHAR c_szFile[] = UDWM_TEST_THEME_FILE;
    const DWORD dwFile = 2, dwSystem = 1;
    HKEY hkeyA = nullptr, hkeyB = nullptr;
    CHECK_EQ(RegCreateKeyExW(HKEY_CURRENT_USER, c_szA, 0, nullptr, 0, KEY_ALL_ACCESS, nullptr, &hkeyA, nullptr), 0);
    CHECK_EQ(RegCreateKeyExW(HKEY_CURRENT_USER, c_szB, 0, nullptr, 0, KEY_ALL_ACCESS, nullptr, &hkeyB, nullptr), 0);
    RegSetValueExW(hkeyA, L"ThemeBackend", 0, REG_DWORD, reinterpret_cast<const BYTE *>(&dwFile), sizeof(dwFile));
    RegSetValueExW(hkeyA, L"ThemeFile", 0, REG_SZ, reinterpret_cast<const BYTE *>(c_szFile), sizeof(c_szFile));
    RegSetValueExW(hkeyB, L"ThemeBackend", 0, REG_DWORD, reinterpret_cast<const BYTE *>(&dwSystem), sizeof(dwSystem));

    USERKEYS_TEST_BUILD(10240);
    UserKeys::SetSourceForTests(FakeOpenUserKey);
    ThemeSource::SetBackend(ThemeSource::BackendAuto);

    WCHAR szThemeFile[MAX_PATH];
    s_hkeyHandedOver = hkeyA;
    HTHEME hTheme = ThemeSource::OpenTheme(L"DWMWindow");
    CHECK(hTheme != nullptr);
    s_hkeyHandedOver = hkeyB;
    CHECK_EQ(ThemeSource::GetThemeFileName(szThemeFile, MAX_PATH), S_OK);
    CHECK(lstrcmpiW(szThemeFile, c_szFile) == 0);
    if (hTheme)
        CHECK_EQ(ThemeSource::CloseTheme(hTheme), S_OK);
    CHECK(FAILED(ThemeSource::GetThemeFileName(szThemeFile, MAX_PATH)));      // freed

    hTheme = ThemeSource::OpenTheme(L"DWMWindow");
    if (hTheme)     // null when this session has no theme
    {
        CHECK_EQ(ThemeSource::GetThemeFileName(szThemeFile, MAX_PATH), S_OK);
        CHECK(lstrcmpiW(szThemeFile, c_szFile) != 0);
        s_hkeyHandedOver = hkeyA;
        CHECK_EQ(ThemeSource::CloseTheme(hTheme), S_OK);
    }
    s_hkeyHandedOver = hkeyA;
    hTheme = ThemeSource::OpenTheme(L"DWMWindow");
    CHECK(hTheme != nullptr);
    CHECK_EQ(ThemeSource::GetThemeFileName(szThemeFile, MAX_PATH), S_OK);
    CHECK(lstrcmpiW(szThemeFile, c_szFile) == 0);
    if (hTheme)
        CHECK_EQ(ThemeSource::CloseTheme(hTheme), S_OK);

    ThemeSource::SetBackend(ThemeSource::BackendSystem);
    USERKEYS_TEST_RESTORE();
    UserKeys::SetSourceForTests(nullptr);
    s_hkeyHandedOver = nullptr;
    RegCloseKey(hkeyA);
    RegCloseKey(hkeyB);
    RegDeleteKeyW(HKEY_CURRENT_USER, c_szA);
    RegDeleteKeyW(HKEY_CURRENT_USER, c_szB);
    RegDeleteKeyW(HKEY_CURRENT_USER, L"Software\\OpenDWM-test");
}

// PORT10: the user's keys arrive after StartupInfo was filled. From Windows 10 on, each settings change reads
// AnimationsShiftKey and the policies again through the handed-over keys, sets or clears those bits, and redoes the
// minimize animation's DisallowAnimations; Windows 7 keeps StartupInfo's.
TEST(UserKeys_SettingsChangeRereadsUserBits)
{
    const WCHAR c_szUser[] = L"Software\\OpenDWM-test\\user", c_szPolicy[] = L"Software\\OpenDWM-test\\policy";
    HKEY hkeyUser = nullptr, hkeyPolicy = nullptr;
    CHECK_EQ(RegCreateKeyExW(HKEY_CURRENT_USER, c_szUser, 0, nullptr, 0, KEY_ALL_ACCESS, nullptr, &hkeyUser, nullptr), 0);
    CHECK_EQ(RegCreateKeyExW(HKEY_CURRENT_USER, c_szPolicy, 0, nullptr, 0, KEY_ALL_ACCESS, nullptr, &hkeyPolicy, nullptr), 0);
    const WCHAR *const c_rgpszPolicies[] = {L"DisallowAnimations", L"DisallowColorizationColorChanges",
                                            L"DisallowComposition", L"DisallowFlip3D", L"DefaultColorizationColorState"};
    auto SetAll = [&](DWORD dw) {
        RegSetValueExW(hkeyUser, L"AnimationsShiftKey", 0, REG_DWORD, reinterpret_cast<const BYTE *>(&dw), sizeof(dw));
        for (const WCHAR *pszValue : c_rgpszPolicies)
            RegSetValueExW(hkeyPolicy, pszValue, 0, REG_DWORD, reinterpret_cast<const BYTE *>(&dw), sizeof(dw));
    };
    ANIMATIONINFO animation = { sizeof(animation), 0 };
    CHECK(SystemParametersInfoW(SPI_GETANIMATION, sizeof(animation), &animation, 0));
    CDesktopManager *pDesk = Desk();
    const DWORD dwFlags0Before = pDesk->m_startupFlags0, dwFlags1Before = pDesk->m_startupFlags1;
    const BYTE bMinAnimateBefore = pDesk->m_bMinAnimateEnabled;

    USERKEYS_TEST_BUILD(10240);
    UserKeys::SetSourceForTests(FakeOpenUserKey);
    s_hkeyHandedOver = hkeyUser;
    s_hkeyPolicyHandedOver = hkeyPolicy;
    pDesk->m_startupFlags0 = DWM_PREF_USE_DPI_SCALING;
    pDesk->m_startupFlags1 = 0;
    pDesk->m_bMinAnimateEnabled = 1;
    SetAll(1);
    CHECK_EQ(pDesk->UpdateSettings(0), S_OK);
    CHECK_EQ(pDesk->m_startupFlags0, (DWORD)(DWM_PREF_USE_DPI_SCALING | DWM_PREF_ANIMATIONS_SHIFT_KEY));
    CHECK_EQ(pDesk->m_startupFlags1, 0x1Fu);
    CHECK_EQ(pDesk->m_bMinAnimateEnabled, 0);
    SetAll(0);
    CHECK_EQ(pDesk->UpdateSettings(0), S_OK);
    CHECK_EQ(pDesk->m_startupFlags0, (DWORD)DWM_PREF_USE_DPI_SCALING);
    CHECK_EQ(pDesk->m_startupFlags1, 0u);
    CHECK_EQ(pDesk->m_bMinAnimateEnabled, animation.iMinAnimate != 0 ? 1 : 0);

    // Windows 7: StartupInfo's bits stay, whatever the registry says.
    USERKEYS_TEST_BUILD(7601);
    SetAll(1);
    pDesk->m_bMinAnimateEnabled = 1;
    CHECK_EQ(pDesk->UpdateSettings(0), S_OK);
    CHECK_EQ(pDesk->m_startupFlags0, (DWORD)DWM_PREF_USE_DPI_SCALING);
    CHECK_EQ(pDesk->m_startupFlags1, 0u);
    CHECK_EQ(pDesk->m_bMinAnimateEnabled, 1);

    USERKEYS_TEST_RESTORE();
    UserKeys::SetSourceForTests(nullptr);
    s_hkeyHandedOver = nullptr;
    s_hkeyPolicyHandedOver = nullptr;
    pDesk->m_startupFlags0 = dwFlags0Before;
    pDesk->m_startupFlags1 = dwFlags1Before;
    pDesk->m_bMinAnimateEnabled = bMinAnimateBefore;
    RegCloseKey(hkeyUser);
    RegCloseKey(hkeyPolicy);
    RegDeleteKeyW(HKEY_CURRENT_USER, c_szUser);
    RegDeleteKeyW(HKEY_CURRENT_USER, c_szPolicy);
    RegDeleteKeyW(HKEY_CURRENT_USER, L"Software\\OpenDWM-test");
}

// PORT10: MitHitTest outer-ring occlusion, handle duplication, routingMode = 3, top-strip clamping,
// double-click and right-up caption menu forwarding (build 15063+).
TEST(MitHitTest_OuterRingAndClamping)
{
    HANDLE hSinkA = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    HANDLE hSinkB = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    HANDLE hSinkRing = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    CHECK(hSinkA != nullptr && hSinkB != nullptr && hSinkRing != nullptr);
    const HWND hwndRing = reinterpret_cast<HWND>(static_cast<ULONG_PTR>(0x1004));

    const HWND hwndFront = reinterpret_cast<HWND>(static_cast<ULONG_PTR>(0x1001));
    const HWND hwndBack = reinterpret_cast<HWND>(static_cast<ULONG_PTR>(0x1002));
    const HWND hwndNoCaption = reinterpret_cast<HWND>(static_cast<ULONG_PTR>(0x1003));

    MitHitTest::TestWindowEntry entries[3] = {};
    // Front window: normal non-inflated occluder covering the right half of hwndBack's top outer strip.
    entries[0].hwnd = hwndFront;
    entries[0].rcWindow = { 250, 40, 450, 200 };
    entries[0].rcInflated = entries[0].rcWindow;
    entries[0].fHasInflation = false;
    entries[0].fHasCaption = true;

    // Back window: inflated by 5 px on all sides, captioned.
    entries[1].hwnd = hwndBack;
    entries[1].rcWindow = { 100, 50, 300, 250 };
    entries[1].rcInflated = { 95, 45, 305, 255 };
    entries[1].hInputSink = hSinkA;
    entries[1].fHasInflation = true;
    entries[1].fHasCaption = true;

    // Third window: inflated by 5 px, NO caption.
    entries[2].hwnd = hwndNoCaption;
    entries[2].rcWindow = { 500, 50, 600, 150 };
    entries[2].rcInflated = { 495, 45, 605, 155 };
    entries[2].hInputSink = hSinkB;
    entries[2].fHasInflation = true;
    entries[2].fHasCaption = false;

    MitHitTest::ResetForTests();
    MitHitTest::SetEntriesForTests(entries, 3);
    MitHitTest::SetRingTargetForTests(hwndRing, hSinkRing);

    MitHitTest::InputHitTestRequest req = {};
    MitHitTest::InputHitTestResult res = {};
    MitHitTest::TestAction act = {};

    // 1. Touch on a ring goes to the rings' target, with no action of ours; in the window it names the window alone.
    req.pointerType = 2;
    req.pt = { 97, 150 };
    CHECK(MitHitTest::EvaluateHitTestForTests(&req, &res, 1000, &act));
    CHECK(res.hwnd == hwndRing && res.hInputSink != nullptr);
    CHECK(!act.fPosted);
    CloseHandle(res.hInputSink);
    req.pt = { 150, 60 };
    CHECK(MitHitTest::EvaluateHitTestForTests(&req, &res, 1000, &act));
    CHECK(res.hwnd == hwndBack && !res.hInputSink);

    // 2. Point inside hwndBack's real rcWindow -> returns FALSE (native win32k path).
    req.pointerType = 4;
    req.pointerFlags = 0x00010010; // DOWN | FIRSTBUTTON
    req.pt = { 150, 60 };
    CHECK(!MitHitTest::EvaluateHitTestForTests(&req, &res, 1000, &act));

    // 3. Point in hwndBack's top outer strip (270, 47) is occluded by hwndFront's rcWindow -> FALSE.
    req.pt = { 270, 47 };
    CHECK(!MitHitTest::EvaluateHitTestForTests(&req, &res, 1000, &act));

    // 4. Left outer edge button-down (97, 150) -> returns TRUE with the rings' target's sink duplicated, routingMode = 0
    //    and the foreground left alone, activates window without caption message; hover posts nothing.
    req.pt = { 97, 150 };
    req.pointerFlags = 0x00006002; // hover (no DOWN/UP)
    CHECK(MitHitTest::EvaluateHitTestForTests(&req, &res, 1000, &act));
    CHECK(res.hwnd == hwndRing);
    CHECK(res.hInputSink != nullptr && res.hInputSink != hSinkRing);
    CHECK_EQ(res.routingMode, 0u);
    CHECK_EQ(res.hitFlags, 1u);
    CHECK_NEAR(res.transform[0], 1.0, 1e-6);
    CHECK_NEAR(res.transform[5], 1.0, 1e-6);
    CHECK_NEAR(res.transform[10], 1.0, 1e-6);
    CHECK_NEAR(res.transform[15], 1.0, 1e-6);
    CHECK(!act.fPosted);
    CloseHandle(res.hInputSink);

    req.pointerFlags = 0x00010010; // DOWN | FIRSTBUTTON
    CHECK(MitHitTest::EvaluateHitTestForTests(&req, &res, 1000, &act));
    CHECK(res.hwnd == hwndRing);
    CHECK(act.fPosted && act.fActivate && act.msg == 0 && act.hwnd == hwndBack);
    CloseHandle(res.hInputSink);

    // 5. Top outer strip left-down at corner (97, 47) -> the window hears the press itself, and win32k's move loop.
    req.pt = { 97, 47 };
    req.pointerFlags = 0x00010010; // DOWN | FIRSTBUTTON
    CHECK(MitHitTest::EvaluateHitTestForTests(&req, &res, 1000, &act));
    CHECK(res.hwnd == hwndBack);
    CHECK(act.fPosted && act.fActivate);
    CHECK_EQ(act.kind, MitHitTest::TestActionNcMessage);
    CHECK(act.hwnd == hwndBack);
    CHECK_EQ(act.msg, static_cast<UINT>(WM_SYSCOMMAND));
    CHECK_EQ(act.wParam, static_cast<WPARAM>(SC_SIZE | 9));
    CHECK_EQ(static_cast<int>(static_cast<SHORT>(LOWORD(act.lParam))), 97);
    CHECK_EQ(static_cast<int>(static_cast<SHORT>(HIWORD(act.lParam))), 47);
    CHECK_EQ(res.hitFlags, 1u);
    CloseHandle(res.hInputSink);

    // 6. Second left-down within double-click window -> WM_NCLBUTTONDBLCLK.
    CHECK(MitHitTest::EvaluateHitTestForTests(&req, &res, 1050, &act));
    CHECK(res.hwnd == hwndRing);
    CHECK(act.fPosted && act.fActivate);
    CHECK_EQ(act.msg, static_cast<UINT>(WM_NCLBUTTONDBLCLK));
    CloseHandle(res.hInputSink);

    // 7. Third left-down right after -> single-click again (double-click state cleared).
    CHECK(MitHitTest::EvaluateHitTestForTests(&req, &res, 1080, &act));
    CHECK(act.fPosted && act.fActivate);
    CHECK_EQ(act.msg, static_cast<UINT>(WM_SYSCOMMAND));
    CloseHandle(res.hInputSink);

    // 8. Top outer strip right-down then right-up (note POINTER_FLAG_UP carries no button bit) -> WM_NCRBUTTONUP.
    req.pt = { 200, 47 };
    req.pointerFlags = 0x00010020; // DOWN | SECONDBUTTON
    CHECK(MitHitTest::EvaluateHitTestForTests(&req, &res, 2000, &act));
    CHECK(act.fPosted && act.fActivate && act.msg == 0);
    CloseHandle(res.hInputSink);

    req.pointerFlags = 0x00040000; // UP (no button bit, matching win32kbase MouseButtonToPointerFlags)
    CHECK(MitHitTest::EvaluateHitTestForTests(&req, &res, 2050, &act));
    CHECK(act.fPosted && !act.fActivate);
    CHECK(act.hwnd == hwndBack);
    CHECK_EQ(act.msg, static_cast<UINT>(WM_NCRBUTTONUP));
    CHECK_EQ(static_cast<int>(static_cast<SHORT>(LOWORD(act.lParam))), 200);
    CHECK_EQ(static_cast<int>(static_cast<SHORT>(HIWORD(act.lParam))), 50);
    CloseHandle(res.hInputSink);

    // 9. Right-down on top strip followed by UP outside -> clears tracked state, posts nothing.
    req.pt = { 200, 47 };
    req.pointerFlags = 0x00010020;
    CHECK(MitHitTest::EvaluateHitTestForTests(&req, &res, 3000, &act));
    CloseHandle(res.hInputSink);
    req.pt = { 10, 10 };
    req.pointerFlags = 0x00040000;
    CHECK(!MitHitTest::EvaluateHitTestForTests(&req, &res, 3050, &act));
    CHECK(!act.fPosted);

    // 10. Top outer strip of captionless window -> blocks click-through (TRUE), activates without WM_NCLBUTTONDOWN.
    req.pt = { 550, 47 };
    req.pointerFlags = 0x00010010;
    CHECK(MitHitTest::EvaluateHitTestForTests(&req, &res, 4000, &act));
    CHECK(res.hwnd == hwndRing && act.hwnd == hwndNoCaption);
    CHECK(act.fPosted && act.fActivate && act.msg == 0);
    CloseHandle(res.hInputSink);

    MitHitTest::ResetForTests();
    CloseHandle(hSinkA);
    CloseHandle(hSinkB);
    CloseHandle(hSinkRing);
}

// PORT10: a contact in a window's hole (its region, a colour key) names the window behind it, for win32k to look in.
TEST(MitHitTest_Holes)
{
    const HWND hwndBack = CreateWindowExW(0, L"STATIC", L"", WS_POPUP, 100, 100, 200, 100, nullptr, nullptr, nullptr,
                                          nullptr);
    const HWND hwndFront = CreateWindowExW(0, L"STATIC", L"", WS_POPUP, 100, 100, 200, 100, nullptr, nullptr, nullptr,
                                           nullptr);
    CHECK(hwndBack && hwndFront);
    CHECK(SetWindowRgn(hwndFront, CreateRectRgn(100, 0, 200, 100), FALSE));

    MitHitTest::TestWindowEntry entries[2] = {};
    entries[0].hwnd = hwndFront;
    entries[1].hwnd = hwndBack;
    for (auto &entry : entries)
        entry.rcWindow = entry.rcInflated = { 100, 100, 300, 200 };
    MitHitTest::ResetForTests();
    MitHitTest::SetEntriesForTests(entries, 2);

    MitHitTest::InputHitTestRequest req = {};
    MitHitTest::InputHitTestResult res = {};
    MitHitTest::TestAction act = {};
    req.pointerType = 2;
    req.pt = { 250, 150 };
    CHECK(MitHitTest::EvaluateHitTestForTests(&req, &res, 1000, &act));
    CHECK(res.hwnd == hwndFront);
    req.pt = { 150, 150 };
    CHECK(MitHitTest::EvaluateHitTestForTests(&req, &res, 1000, &act));
    CHECK(res.hwnd == hwndBack);

    // Windows the DWM shows at 150 %, elsewhere: the point is taken into the window's own rectangle.
    for (auto &entry : entries)
        entry.rcWindow = entry.rcInflated = { 1000, 1000, 1300, 1150 };
    MitHitTest::SetEntriesForTests(entries, 2);
    req.pt = { 1280, 1140 };
    CHECK(MitHitTest::EvaluateHitTestForTests(&req, &res, 1000, &act));
    CHECK(res.hwnd == hwndFront);
    req.pt = { 1140, 1140 };
    CHECK(MitHitTest::EvaluateHitTestForTests(&req, &res, 1000, &act));
    CHECK(res.hwnd == hwndBack);

    MitHitTest::ResetForTests();
    DestroyWindow(hwndFront);
    DestroyWindow(hwndBack);
}

// PORT10: a button going down on a DirectComposition drag region (the title bar ApplicationFrameHost draws over a UWP
// application's CoreWindow) goes to its input sink, when its top-level window is the front-most there, a child window of it
// (the CoreWindow) included; nothing else of the mouse goes there, unless the region takes moves (Search's page), and
// win32k gets the space the sink's visual is in (build 19041+).
TEST(MitHitTest_DragRegions)
{
    HANDLE hSink = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    CHECK(hSink != nullptr);
    const HWND hwndFront = reinterpret_cast<HWND>(static_cast<ULONG_PTR>(0x3001));
    const HWND hwndCore = reinterpret_cast<HWND>(static_cast<ULONG_PTR>(0x3002));
    const HWND hwndFrame = reinterpret_cast<HWND>(static_cast<ULONG_PTR>(0x3003));

    // No window has an inflated frame: the readers' fast path, which a button going down must still leave. The
    // CoreWindow, a child window of the frame, is in front of it.
    MitHitTest::TestWindowEntry entries[3] = {};
    entries[0].hwnd = hwndFront;
    entries[0].rcWindow = { 400, 30, 700, 200 };
    entries[0].rcInflated = entries[0].rcWindow;
    entries[0].fHasCaption = true;
    entries[1].hwnd = hwndCore;
    entries[1].hwndRoot = hwndFrame;
    entries[1].rcWindow = { 100, 40, 500, 400 };
    entries[1].rcInflated = entries[1].rcWindow;
    entries[1].fHasCaption = false;
    entries[2].hwnd = hwndFrame;
    entries[2].rcWindow = { 90, 30, 510, 410 };
    entries[2].rcInflated = entries[2].rcWindow;
    entries[2].fHasCaption = true;

    MitHitTest::ResetForTests();
    MitHitTest::SetEntriesForTests(entries, 3);
    const RECT rcTitle = { 100, 40, 480, 72 };
    FakeDwmcore::SetDragRegion(hwndFrame, rcTitle, hSink);

    MitHitTest::InputHitTestRequest req = {};
    MitHitTest::InputHitTestResult res = {};
    MitHitTest::TestAction act = {};
    req.pointerType = 4;

    // 1. Left button down on the title bar, over the CoreWindow: the frame is asked, and the input goes to a duplicate of
    //    the region's sink, in its visual's space.
    req.pt = { 200, 50 };
    req.pointerFlags = 0x00010010; // DOWN | FIRSTBUTTON
    req.attributes = 0x08;         // ButtonDown
    CHECK(MitHitTest::EvaluateHitTestForTests(&req, &res, 1000, &act));
    CHECK(FakeDwmcore::LastDragQuery() == hwndFrame);
    CHECK(res.hwnd == hwndFrame);
    CHECK(res.hInputSink != nullptr && res.hInputSink != hSink);
    CHECK_EQ(res.routingMode, 0u);
    CHECK_NEAR(res.transform[0], 1.0, 1e-6);
    CHECK_NEAR(res.transform[5], 1.0, 1e-6);
    CHECK_NEAR(res.transform[10], 1.0, 1e-6);
    CHECK_NEAR(res.transform[12], 100.0, 1e-6);
    CHECK_NEAR(res.transform[13], 40.0, 1e-6);
    CHECK_NEAR(res.transform[15], 1.0, 1e-6);
    CHECK(!act.fPosted);
    CloseHandle(res.hInputSink);

    // 2. Right button down there too (the system menu).
    req.pointerFlags = 0x00010020; // DOWN | SECONDBUTTON
    CHECK(MitHitTest::EvaluateHitTestForTests(&req, &res, 2000, &act));
    CHECK(res.hwnd == hwndFrame);
    CloseHandle(res.hInputSink);

    // 3. Moves, hovers and button ups there stay native.
    req.attributes = 0;
    req.pointerFlags = 0x00000010; // FIRSTBUTTON held (a move)
    CHECK(!MitHitTest::EvaluateHitTestForTests(&req, &res, 3000, &act));
    req.pointerFlags = 0x00040000; // UP
    CHECK(!MitHitTest::EvaluateHitTestForTests(&req, &res, 3050, &act));

    // 4. A button down in the frame but off the region stays native.
    req.attributes = 0x08;
    req.pointerFlags = 0x00010010;
    req.pt = { 200, 100 };
    CHECK(!MitHitTest::EvaluateHitTestForTests(&req, &res, 4000, &act));

    // 5. The title bar under a window in front of the frame: that window is asked, and has none.
    req.pt = { 450, 50 };
    CHECK(!MitHitTest::EvaluateHitTestForTests(&req, &res, 5000, &act));
    CHECK(FakeDwmcore::LastDragQuery() == hwndFront);

    // 6. Over no window: nothing is asked.
    req.pt = { 20, 20 };
    CHECK(!MitHitTest::EvaluateHitTestForTests(&req, &res, 6000, &act));
    CHECK(FakeDwmcore::LastDragQuery() == hwndFront);

    // 7. Touch where an interaction takes it goes to its sink, by way of dwmcore's input thread; elsewhere the
    //    front-most window is named, for win32k to find the target in, and over no window nothing is.
    req.pointerType = 2;
    req.attributes = 0;
    req.pt = { 200, 50 };
    CHECK(MitHitTest::EvaluateHitTestForTests(&req, &res, 7000, &act));
    CHECK(res.hwnd == hwndFrame && res.hInputSink != nullptr);
    CHECK_EQ(res.interactionId, FakeDwmcore::c_interactionId);
    CHECK_EQ(res.routingMode, 3u);
    CloseHandle(res.hInputSink);
    req.pt = { 200, 300 };
    CHECK(MitHitTest::EvaluateHitTestForTests(&req, &res, 7000, &act));
    CHECK(res.hwnd == hwndCore && !res.hInputSink);
    CHECK_EQ(res.interactionId, 0u);
    CHECK_EQ(res.routingMode, 0u);
    req.pt = { 20, 20 };
    CHECK(!MitHitTest::EvaluateHitTestForTests(&req, &res, 7000, &act));

    // 8. The mouse wheel goes to an interaction that takes it, and else its own way.
    req.pointerType = 4;
    req.pointerFlags = 0x00080000;
    req.attributes = 0x01;
    req.pt = { 200, 50 };
    CHECK(MitHitTest::EvaluateHitTestForTests(&req, &res, 8000, &act));
    CHECK_EQ(res.routingMode, 3u);
    CloseHandle(res.hInputSink);
    req.pt = { 200, 300 };
    CHECK(!MitHitTest::EvaluateHitTestForTests(&req, &res, 8000, &act));

    // 9. A region that takes moves (an input window) hears hovers, moves with a button held and button ups; win32k keeps
    //    the rest.
    FakeDwmcore::SetDragRegion(hwndFrame, rcTitle, hSink, true);
    req.attributes = 0;
    const DWORD rgFlags[] = {0, 0x00000010, 0x00040000};
    for (DWORD flags : rgFlags)
    {
        req.pointerFlags = flags;
        req.pt = { 200, 50 };
        CHECK(MitHitTest::EvaluateHitTestForTests(&req, &res, 9000, &act));
        CHECK(res.hwnd == hwndFrame && res.hInputSink != nullptr);
        CHECK_EQ(res.routingMode, 0u);
        CHECK_NEAR(res.transform[12], 100.0, 1e-6);
        CHECK_NEAR(res.transform[13], 40.0, 1e-6);
        CloseHandle(res.hInputSink);
        req.pt = { 200, 300 };
        CHECK(!MitHitTest::EvaluateHitTestForTests(&req, &res, 9000, &act));
    }

    // 10. The wheel over it goes to its window like the moves, not by way of dwmcore's input thread.
    req.pointerFlags = 0x00080000;
    req.attributes = 0x01;
    req.pt = { 200, 50 };
    CHECK(MitHitTest::EvaluateHitTestForTests(&req, &res, 10000, &act));
    CHECK(res.hwnd == hwndFrame && res.hInputSink != nullptr);
    CHECK_EQ(res.interactionId, 0u);
    CHECK_EQ(res.routingMode, 0u);
    CHECK_NEAR(res.transform[13], 40.0, 1e-6);
    CloseHandle(res.hInputSink);

    const RECT rcNone = {};
    FakeDwmcore::SetDragRegion(nullptr, rcNone, nullptr);
    MitHitTest::ResetForTests();
    CloseHandle(hSink);
}

// PORT10: a full-screen magnifier. win32k asks about the magnified point when the magnifier set an input transform, and takes
// the magnification out of the transform it gets back (build 15063+).
namespace
{
    bool s_fMagInputTransform;
    int s_cMagContexts;

    BOOL WINAPI FakeMagControl(int control, HWND)
    {
        s_cMagContexts += control == 0 ? 1 : -1;
        return TRUE;
    }

    // The desktop's (1000, 500)-(1400, 800), three times its size, on a screen of 1200 x 900.
    BOOL WINAPI FakeMagGetContextInformation(HWND, int infoClass, void *pInfo, UINT *pcbInfo)
    {
        if (infoClass != 4 || *pcbInfo != 36 || s_cMagContexts != 1 || !s_fMagInputTransform)
            return FALSE;
        const LONG rgTransform[9] = { 1000, 500, 1400, 800, 0, 0, 1200, 900, 0 };
        memcpy(pInfo, rgTransform, sizeof(rgTransform));
        return TRUE;
    }
}

TEST(MitHitTest_Magnified)
{
    Platform::SetOsBuildForTests(Platform::c_build19041);
    *Platform::SlotForTests("NtUserMagControl") = reinterpret_cast<void *>(&FakeMagControl);
    *Platform::SlotForTests("NtUserMagGetContextInformation") = reinterpret_cast<void *>(&FakeMagGetContextInformation);
    HANDLE hSink = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    HANDLE hSinkDrag = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    CHECK(hSink != nullptr && hSinkDrag != nullptr);
    const HWND hwndFrame = reinterpret_cast<HWND>(static_cast<ULONG_PTR>(0x4001));
    const HWND hwndOther = reinterpret_cast<HWND>(static_cast<ULONG_PTR>(0x4002));

    MitHitTest::TestWindowEntry entries[2] = {};
    entries[0].hwnd = hwndFrame;
    entries[0].rcWindow = { 1100, 600, 1300, 700 };
    entries[0].rcInflated = { 1095, 595, 1305, 705 };
    entries[0].hInputSink = hSink;
    entries[0].fHasInflation = true;
    entries[0].fHasCaption = true;
    entries[1].hwnd = hwndOther;        // where the magnified points are, unconverted
    entries[1].rcWindow = { 0, 0, 1000, 500 };
    entries[1].rcInflated = entries[1].rcWindow;
    MitHitTest::ResetForTests();
    MitHitTest::SetEntriesForTests(entries, 2);
    MitHitTest::SetMagnification(3.0, -3000.0, -1500.0);
    s_fMagInputTransform = true;
    s_cMagContexts = 0;

    MitHitTest::InputHitTestRequest req = {};
    MitHitTest::InputHitTestResult res = {};
    MitHitTest::TestAction act = {};
    req.pointerType = 4;

    // 1. A button down on the frame's top strip, (1200, 597) on the desktop: the frame, the message's point the desktop's,
    //    and the transform the magnification, which win32k takes out.
    req.pt = { 600, 291 };
    req.pointerFlags = 0x00010010;
    req.attributes = 0x08;
    CHECK(MitHitTest::EvaluateHitTestForTests(&req, &res, 1000, &act));
    CHECK(res.hwnd == hwndFrame);
    CHECK_EQ(act.msg, static_cast<UINT>(WM_SYSCOMMAND));
    CHECK_EQ(static_cast<int>(static_cast<SHORT>(LOWORD(act.lParam))), 1200);
    CHECK_EQ(static_cast<int>(static_cast<SHORT>(HIWORD(act.lParam))), 597);
    CHECK_NEAR(res.transform[0], 3.0, 1e-6);
    CHECK_NEAR(res.transform[5], 3.0, 1e-6);
    CHECK_NEAR(res.transform[12], -3000.0, 1e-3);
    CHECK_NEAR(res.transform[13], -1500.0, 1e-3);
    CloseHandle(res.hInputSink);

    // 2. In the window: dwmcore is asked about the frame, with win32k's point (its content is magnified too).
    const RECT rcDrag = { 590, 390, 610, 410 };
    FakeDwmcore::SetDragRegion(hwndFrame, rcDrag, hSinkDrag);
    req.pt = { 600, 400 };
    CHECK(MitHitTest::EvaluateHitTestForTests(&req, &res, 2000, &act));
    CHECK(FakeDwmcore::LastDragQuery() == hwndFrame);
    CHECK(res.hwnd == hwndFrame && res.hInputSink != nullptr);
    CloseHandle(res.hInputSink);

    // 3. Touch names the frame.
    req.pointerType = 2;
    req.pt = { 700, 400 };
    CHECK(MitHitTest::EvaluateHitTestForTests(&req, &res, 3000, &act));
    CHECK(res.hwnd == hwndFrame && !res.hInputSink);

    // 4. A magnifier without an input transform: win32k's point is the desktop's.
    s_fMagInputTransform = false;
    req.pt = { 1200, 650 };
    CHECK(MitHitTest::EvaluateHitTestForTests(&req, &res, 4000, &act));
    CHECK(res.hwnd == hwndFrame);
    req.pt = { 600, 400 };
    CHECK(MitHitTest::EvaluateHitTestForTests(&req, &res, 4000, &act));
    CHECK(res.hwnd == hwndOther);
    CHECK_NEAR(res.transform[12], -3000.0, 1e-3);

    // 5. Not magnified: nothing is asked, whatever input transform is left.
    s_fMagInputTransform = true;
    MitHitTest::SetMagnification(1.0, 0.0, 0.0);
    CHECK(MitHitTest::EvaluateHitTestForTests(&req, &res, 5000, &act));
    CHECK(res.hwnd == hwndOther);
    CHECK_NEAR(res.transform[0], 1.0, 1e-6);
    CHECK_NEAR(res.transform[12], 0.0, 1e-6);
    CHECK_EQ(s_cMagContexts, 0);        // every context given back

    const RECT rcNone = {};
    FakeDwmcore::SetDragRegion(nullptr, rcNone, nullptr);
    MitHitTest::ResetForTests();
    CloseHandle(hSink);
    CloseHandle(hSinkDrag);
    Platform::SetOsBuildForTests(Platform::GetRealOsBuild());
}

// PORT10: outer-strip caption button hit-testing, hover glow updates, and fast-tap release handling (build 15063+).
TEST(MitHitTest_CaptionButtonsInOuterStrip)
{
    HANDLE hSink = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    CHECK(hSink != nullptr);

    const HWND hwnd = reinterpret_cast<HWND>(static_cast<ULONG_PTR>(0x2001));
    MitHitTest::TestWindowEntry entry = {};
    entry.hwnd = hwnd;
    entry.rcWindow = { 100, 50, 400, 250 };
    entry.rcInflated = { 95, 45, 405, 255 };
    entry.hInputSink = hSink;
    entry.fHasInflation = true;
    entry.fHasCaption = true;
    // Buttons start at rcInflated.top + 1 (46), extending 4 px above rcWindow.top (50).
    entry.cButtons = 4;
    entry.buttons[0] = { { 280, 46, 305, 65 }, HTMINBUTTON };
    entry.buttons[1] = { { 305, 46, 330, 65 }, HTMAXBUTTON };
    entry.buttons[2] = { { 330, 46, 395, 65 }, HTCLOSE };
    entry.buttons[3] = { { 105, 46, 121, 62 }, HTSYSMENU };

    MitHitTest::ResetForTests();
    MitHitTest::SetEntriesForTests(&entry, 1);

    MitHitTest::InputHitTestRequest req = {};
    MitHitTest::InputHitTestResult res = {};
    MitHitTest::TestAction act = {};
    req.pointerType = 4;

    // 1. Hover into the top 4 px of Close button -> posts HoverUpdate once, not on repeated moves inside Close.
    req.pointerFlags = 0x00006002;
    req.pt = { 360, 47 };
    CHECK(MitHitTest::EvaluateHitTestForTests(&req, &res, 1000, &act));
    CHECK(act.fPosted && act.kind == MitHitTest::TestActionHoverUpdate && act.hwnd == hwnd);
    CHECK_EQ(act.wParam, static_cast<WPARAM>(HTCLOSE));
    CloseHandle(res.hInputSink);

    req.pt = { 365, 48 };
    CHECK(MitHitTest::EvaluateHitTestForTests(&req, &res, 1010, &act));
    CHECK(!act.fPosted); // same button -> no redundant hover update
    CloseHandle(res.hInputSink);

    // 2. Hover moves across into Maximize button -> posts HoverUpdate(HTMAXBUTTON).
    req.pt = { 315, 47 };
    CHECK(MitHitTest::EvaluateHitTestForTests(&req, &res, 1020, &act));
    CHECK(act.fPosted && act.kind == MitHitTest::TestActionHoverUpdate && act.wParam == HTMAXBUTTON);
    CloseHandle(res.hInputSink);

    // 3. Hover moves downward into hwnd's own rcWindow -> returns FALSE without HoverLeave (win32k takes over).
    req.pt = { 315, 52 };
    CHECK(!MitHitTest::EvaluateHitTestForTests(&req, &res, 1030, &act));
    CHECK(!act.fPosted);

    // 4. Hover back into Close outer strip, then move out to desktop -> posts HoverLeave.
    req.pt = { 360, 47 };
    CHECK(MitHitTest::EvaluateHitTestForTests(&req, &res, 1040, &act));
    CHECK(act.fPosted && act.kind == MitHitTest::TestActionHoverUpdate);
    CloseHandle(res.hInputSink);

    req.pt = { 10, 10 };
    CHECK(!MitHitTest::EvaluateHitTestForTests(&req, &res, 1050, &act));
    CHECK(act.fPosted && act.kind == MitHitTest::TestActionHoverLeave && act.hwnd == hwnd);

    // 5. Left-down on Close outer strip -> WM_NCLBUTTONDOWN(HTCLOSE) with exact screen coords (NOT HTCAPTION).
    req.pt = { 360, 47 };
    req.pointerFlags = 0x00010010;
    CHECK(MitHitTest::EvaluateHitTestForTests(&req, &res, 2000, &act));
    CHECK(act.fPosted && act.fActivate && act.kind == MitHitTest::TestActionNcMessage);
    CHECK_EQ(act.msg, static_cast<UINT>(WM_NCLBUTTONDOWN));
    CHECK_EQ(act.wParam, static_cast<WPARAM>(HTCLOSE));
    CHECK_EQ(static_cast<int>(static_cast<SHORT>(LOWORD(act.lParam))), 360);
    CHECK_EQ(static_cast<int>(static_cast<SHORT>(HIWORD(act.lParam))), 47);
    CloseHandle(res.hInputSink);

    // 6. Moving while holding left button down over another button or outside must NOT post hover updates;
    //    subsequent UP clears button tracking without posting a duplicate WM_LBUTTONUP (win32k delivers via capture).
    req.pt = { 315, 47 }; // drag onto Maximize while holding left down
    req.pointerFlags = 0x00020010; // UPDATE | FIRSTBUTTON
    CHECK(MitHitTest::EvaluateHitTestForTests(&req, &res, 2002, &act));
    CHECK(!act.fPosted);
    CloseHandle(res.hInputSink);

    req.pt = { 315, 55 }; // drag into rcWindow while still holding left down
    CHECK(!MitHitTest::EvaluateHitTestForTests(&req, &res, 2004, &act));
    CHECK(!act.fPosted);

    req.pt = { 360, 47 };
    req.pointerFlags = 0x00040000; // UP
    CHECK(MitHitTest::EvaluateHitTestForTests(&req, &res, 2005, &act));
    CHECK(!act.fPosted);
    CloseHandle(res.hInputSink);

    // 7. Second rapid left-down on Minimize button -> WM_NCLBUTTONDOWN(HTMINBUTTON), NOT WM_NCLBUTTONDBLCLK.
    req.pt = { 290, 47 };
    req.pointerFlags = 0x00010010;
    CHECK(MitHitTest::EvaluateHitTestForTests(&req, &res, 2020, &act));
    CHECK(act.fPosted && act.msg == WM_NCLBUTTONDOWN && act.wParam == HTMINBUTTON);
    CloseHandle(res.hInputSink);

    CHECK(MitHitTest::EvaluateHitTestForTests(&req, &res, 2040, &act));
    CHECK(act.fPosted && act.msg == WM_NCLBUTTONDOWN && act.wParam == HTMINBUTTON);
    CloseHandle(res.hInputSink);

    // 8. Left-down on top outer strip to the left of buttons -> still the caption, at the real point.
    req.pt = { 200, 47 };
    req.pointerFlags = 0x00010010;
    CHECK(MitHitTest::EvaluateHitTestForTests(&req, &res, 3000, &act));
    CHECK(act.fPosted && act.msg == WM_SYSCOMMAND && act.wParam == (SC_SIZE | 9));
    CHECK_EQ(static_cast<int>(static_cast<SHORT>(LOWORD(act.lParam))), 200);
    CHECK_EQ(static_cast<int>(static_cast<SHORT>(HIWORD(act.lParam))), 47);
    CloseHandle(res.hInputSink);

    // 9. Left-down on system icon in top outer strip -> HTSYSMENU; double-click -> WM_NCLBUTTONDBLCLK(HTSYSMENU).
    req.pt = { 112, 47 };
    req.pointerFlags = 0x00010010;
    CHECK(MitHitTest::EvaluateHitTestForTests(&req, &res, 4000, &act));
    CHECK(act.fPosted && act.msg == WM_NCLBUTTONDOWN && act.wParam == HTSYSMENU);
    CloseHandle(res.hInputSink);

    CHECK(MitHitTest::EvaluateHitTestForTests(&req, &res, 4050, &act));
    CHECK(act.fPosted && act.msg == WM_NCLBUTTONDBLCLK && act.wParam == HTSYSMENU);
    CloseHandle(res.hInputSink);

    MitHitTest::ResetForTests();
    CloseHandle(hSink);
}
