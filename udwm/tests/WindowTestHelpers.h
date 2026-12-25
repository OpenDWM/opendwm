#pragma once

// Helpers shared by the window tests: synthetic window frames and a window record with its visual.

#include "Test.h"
#include "TestEnv.h"
#include "FakeDwmcore.h"
#include "CBitmapSource.h"
#include "CCanvas.h"
#include "CDesktopManager.h"
#include "CGlyphCache.h"
#include "CTopLevelWindow.h"
#include "CWindowData.h"

typedef CTopLevelWindow::WindowFrame WindowFrame;

inline void MakeBitmap(int cx, int cy, CBitmapSource **ppBitmap)
{
    RECT rc = { 0, 0, cx, cy };
    CHECK_EQ(CBitmapSource::Create(CTopLevelWindow::s_pbsNonClientAtlas, rc, nullptr, ppBitmap), S_OK);
}

inline void MakeStrip(int cx, int cy, CBitmapSourceArray &images)
{
    for (UINT i = 0; i < 4; i++)
    {
        CBitmapSource *pBitmap = nullptr;
        MakeBitmap(cx, cy, &pBitmap);
        CHECK_EQ(images.Add(pBitmap), S_OK);
    }
}

// Frames with known sizes: parts 8x8, left/right shadows 10 wide, top/bottom shadows 12 high, button backgrounds
// with 3+3 vertical content margins, glyphs (8 + 4d) high in DPI set d. The desktop has a 22 px caption (17
// small), drop shadows and a 1920x1080 virtual screen; a glyph cache renders the caption text.
class SyntheticTheme
{
public:
    SyntheticTheme()
    {
        CDesktopManager *pDesk = Desk();
        pDesk->m_nonClientMetrics.cbSize = sizeof(pDesk->m_nonClientMetrics);
        SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(pDesk->m_nonClientMetrics), &pDesk->m_nonClientMetrics,
                              0);
        pDesk->m_nonClientMetrics.iCaptionHeight = 22;
        pDesk->m_nonClientMetrics.iSmCaptionHeight = 17;
        pDesk->m_fDropShadow = true;
        pDesk->m_vsLeft = 0;
        pDesk->m_vsTop = 0;
        pDesk->m_vsWidth = 1920;
        pDesk->m_vsHeight = 1080;
        m_pCache = HeapNew<CGlyphCache>(g_pFakeChannel);
        CHECK_EQ(m_pCache->Init(), S_OK);
        pDesk->m_pGlyphCache = m_pCache;

        CHECK_EQ(CTopLevelWindow::ReadSystemMetrics(), S_OK);
        CHECK_EQ(CTopLevelWindow::s_rgpwfWindowFrames.GetCount(), CTopLevelWindow::c_cWindowFrames);
        static BYTE s_pixels[16 * 16 * 4];
        CHECK_EQ(CBitmapSource::Create(16, 16, 16, 16, s_pixels, g_pFakeChannel, &CTopLevelWindow::s_pbsNonClientAtlas),
                 S_OK);

        for (UINT f = 0; f < CTopLevelWindow::c_cWindowFrames; f++)
        {
            WindowFrame *pFrame = CTopLevelWindow::s_rgpwfWindowFrames[f];
            for (UINT part = 0; part < CTopLevelWindow::c_cNonClientParts; part++)
            {
                int cx = 8, cy = 8;
                if (part == CTopLevelWindow::PartShadowLeft || part == CTopLevelWindow::PartShadowRight)
                    cx = 10;
                if (part == CTopLevelWindow::PartShadowTop || part == CTopLevelWindow::PartShadowBottom)
                    cy = 12;
                MakeBitmap(cx, cy, &pFrame->m_parts[part][0]);
            }
            for (UINT i = 0; i < 4; i++)
            {
                MakeStrip(20, 18, pFrame->m_rgCaptionStrip[i]);
                for (UINT j = 0; j < 4; j++)
                {
                    MARGINS content = { 2, 2, 3, 3 };
                    pFrame->m_rgCaptionStrip[i][j]->m_contentMargins = content;
                }
            }
            for (UINT d = 0; d < 4; d++)
            {
                for (UINT g = 0; g < 5; g++)
                    MakeStrip(10 + 2 * (int)d, 8 + 4 * (int)d, pFrame->m_dpi[d].m_rgGlyph[g]);
            }
            MakeBitmap(30, 30, &pFrame->m_pGlow);
            MakeBitmap(30, 30, &pFrame->m_pGlowClose);
            MakeBitmap(10, 10, &pFrame->m_pCaptionGlow);
            pFrame->m_crCaptionText = RGB(1, 2, 3);
            pFrame->m_captionGlowOpacity = 0.5f;
            pFrame->m_envMapOpacity = 0.6f;
            pFrame->m_highlightOpacity = 0.7f;
            pFrame->m_highlightOpacityRight = 0.7f;
            pFrame->m_sideHighlightOpacity = 0.4f;
            pFrame->m_colorizationAlpha = 0.8f;
            pFrame->m_cornerHalf = (f == 4 || f == 5) ? 0 : 6;
        }
        m_cBaseHandles = FakeDwmcore::CountLiveHandles();
    }

    ~SyntheticTheme()
    {
        CTopLevelWindow::CleanupThemeStatics();
        Desk()->m_pGlyphCache = nullptr;
        m_pCache->~CGlyphCache();
        WPF::g_pProcessHeap->Free(m_pCache);
        Desk()->m_fDropShadow = false;
    }

    CGlyphCache *m_pCache;
    UINT m_cBaseHandles;
};

// A record like CWindowList fills in: a 400x300 window at (100, 50) with an 8/30 px frame, no glass, all the
// caption buttons but help, an icon and a title. Exstyle 0x00800000 turns the outside margins off.
inline CWindowData *CreateRecord()
{
    CWindowData *pwd = HeapNew<CWindowData>();
    RECT rc = { 100, 50, 500, 350 };
    pwd->m_hwnd = (HWND)0x1234;
    pwd->m_rcVisual = rc;
    pwd->m_rcWindow = rc;
    pwd->m_rcClient = rc;
    pwd->m_rcContent = rc;
    pwd->m_margClientScaled[0] = 8;
    pwd->m_margClientScaled[1] = 8;
    pwd->m_margClientScaled[2] = 30;
    pwd->m_margClientScaled[3] = 8;
    MARGINS client = { 8, 8, 30, 8 };
    pwd->m_margClientRaw = client;
    pwd->m_nBorderThicknessScaled = 8;
    pwd->m_dwStyle = WS_OVERLAPPEDWINDOW | WS_VISIBLE;
    pwd->m_dwExStyle = 0x00800000;
    pwd->m_flags0 |= WD0_VISIBLE | WD0_FOREGROUND;
    pwd->m_qwIconA = (ULONGLONG)LoadIconW(nullptr, IDI_APPLICATION);
    pwd->SetTitle(L"Test", 4);
    return pwd;
}

// Releases a visual made by CreateWindowVisual and its record; every handle the window took must be gone.
inline void DestroyWindowVisual(CTopLevelWindow *pWindow, CWindowData *pwd, const UINT cBaseHandles)
{
    pwd->m_pTopLevel = nullptr;
    pWindow->Release();
    CHECK_EQ(FakeDwmcore::CountLiveHandles(), cBaseHandles);
    FreeWindowData(pwd);
}

// What CWindowList::ShowHide does for a new window.
inline CTopLevelWindow *CreateWindowVisual(CWindowData *pwd, CVisual *pParent = nullptr)
{
    CTopLevelWindow *pWindow = nullptr;
    CHECK_EQ(CTopLevelWindow::Create(g_pFakeChannel, &pWindow), S_OK);
    if (pParent)
        CHECK_EQ(pParent->AddChild(pWindow, true), S_OK);
    pWindow->SetWindowData(pwd);
    pwd->m_pTopLevel = pWindow;
    CHECK_EQ(pWindow->OnWindowSizeUpdated(), S_OK);
    pWindow->OnOffsetUpdated();
    pWindow->OnClientAreaUpdated();
    pWindow->OnWindowStyleUpdated();
    pWindow->OnTitleUpdated();
    pWindow->OnIconUpdated();
    pWindow->OnSourceConstantAlphaUpdated();
    pWindow->OnWindowScaleUpdated();
    pWindow->OnBlurBehindUpdated();
    pWindow->OnClientGlassUpdated();
    CHECK_EQ(pWindow->ShowWindow(true), S_OK);
    CHECK_EQ((pParent ? pParent : pWindow)->RenderRecursive(), S_OK);
    return pWindow;
}
