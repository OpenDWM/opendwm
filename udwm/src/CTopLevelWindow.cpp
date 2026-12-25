#include "CTopLevelWindow.h"
#include "CBitmapSource.h"
#include "CButton.h"
#include "CCanvas.h"
#include "CClientArea.h"
#include "CDesktopManager.h"
#include "CDrawGeometryInstruction.h"
#include "CDrawGlassInstruction.h"
#include "CDrawMesh2DInstruction.h"
#include "CDrawOcclusionRectangleInstruction.h"
#include "CGlassColorizationResources.h"
#include "CImage.h"
#include "CLivePreview.h"
#include "CMeshImage.h"
#include "CText.h"
#include "CTimelineBase.h"
#include "CThumbnailVisual.h"
#include "CTopLevelMesh2DVisual.h"
#include "CWindowData.h"
#include "CWindowIconic.h"
#include "CWindowSnapshot.h"
#include "D2DMath.h"
#include "D2DVector2.h"
#include "DwmMessages.h"
#include "Globals.h"
#include "ResourceHelper.h"
#include "platform/FrameMetrics.h"
#include "platform/MitHitTest.h"
#include "platform/Platform.h"
#include <math.h>
#include <vssym32.h>

// user32's private window-region and input-transform calls (through the import shims in src/platform/Imports.cpp;
// UpdateWindowTransform is gone on 19041 and SetWindowRgnEx is replaced by NtMIT* from build 15063 on).
extern "C" BOOL WINAPI SetWindowRgnEx(HWND hwnd, HRGN hrgn, BOOL fRedraw);
extern "C" BOOL WINAPI UpdateWindowTransform(HWND hwnd, const D2DMatrix *pMatrix, BOOL fRoot);

const UINT MilCmdVisualSetAlpha = 31;
const UINT MilCmdWindowNodeSetBounds = 46;
const UINT MilCmdWindowNodeSetSpriteImage = 50;

#pragma pack(push, 4)

// Opcode 31 on the window's visual: the live-preview fade.
struct MILCMD_VISUAL_SETALPHA
{
    UINT Type;
    HMIL_RESOURCE Handle;
    double alpha;
};
static_assert(sizeof(MILCMD_VISUAL_SETALPHA) == 16, "MILCMD_VISUAL_SETALPHA");

// Opcode 46 on the client-area node: the window, client and content rectangles (CWindowData +0x9C..+0xCB).
struct MILCMD_WINDOWNODE_SETBOUNDS
{
    UINT Type;
    HMIL_RESOURCE Handle;
    RECT rcWindow;
    RECT rcClient;
    RECT rcContent;
};
static_assert(sizeof(MILCMD_WINDOWNODE_SETBOUNDS) == 0x38, "MILCMD_WINDOWNODE_SETBOUNDS");

// Opcode 50 on the client-area node: the GDI redirection surface it shows.
struct MILCMD_WINDOWNODE_SETSPRITEIMAGE
{
    UINT Type;
    HMIL_RESOURCE Handle;
    HMIL_RESOURCE hSpriteImage;
};
static_assert(sizeof(MILCMD_WINDOWNODE_SETSPRITEIMAGE) == 12, "MILCMD_WINDOWNODE_SETSPRITEIMAGE");

#pragma pack(pop)

// The GDI failures the region code expects (dword_7FF72FEA118, ..140, ..168, filled once on first use): the
// "no error code" HRESULT and the out-of-memory set.
static const LONG c_rgIgnoreGdi[] =
{
    WGXERR_WIN32ERROR,
    E_OUTOFMEMORY,
    HRESULT_FROM_WIN32(ERROR_OUTOFMEMORY),
    HRESULT_FROM_WIN32(ERROR_NOT_ENOUGH_MEMORY),
    HRESULT_FROM_WIN32(ERROR_NO_SYSTEM_RESOURCES),
    HRESULT_FROM_WIN32(ERROR_COMMITMENT_LIMIT),
    (LONG)0xD000009A,   // STATUS_INSUFFICIENT_RESOURCES as an HRESULT
    (LONG)0xD000012D,   // STATUS_COMMITMENT_LIMIT
    (LONG)0xD0000017,   // STATUS_NO_MEMORY
    (LONG)0xD0000044,   // STATUS_QUOTA_EXCEEDED
};

// UpdateWindowTransform failures that are not errors (dword_7FF72FECD40, filled once on first use).
static const LONG c_rgIgnoreInputTransform[] =
{
    E_ACCESSDENIED,
    HRESULT_FROM_WIN32(ERROR_INVALID_WINDOW_HANDLE),
    E_INVALIDARG,
};

#define TRACE_GDI(hr, line) MilInstrumentationCheckHR(5, c_rgIgnoreGdi, ARRAYSIZE(c_rgIgnoreGdi), (hr), (line))

// The caption height at which the caption buttons will have their default scale.
static const float c_flCaptionHeight = 21.0f;

// The caption height a normal caption button is scaled to (0x7FF72FE3290).
static const float c_flButtonHeightScale = 20.0f / c_flCaptionHeight;

// Button width as a multiple of the caption height, for normal frames (0x7FF72FE32B0..B8).
static const float c_flCloseButtonWidth = 49.0f / c_flCaptionHeight;
static const float c_flEdgeButtonWidth = 29.0f / c_flCaptionHeight;       // the help button, or minimize without help
static const float c_flMiddleButtonWidth = 27.0f / c_flCaptionHeight;

// The style bits of each button (dword_7FF72FE3260): it exists, it is enabled, and its hit-test code.
struct ButtonInfo
{
    UINT styleExists;
    UINT styleEnabled;
    UINT hitTest;
};
static const ButtonInfo c_rgButtonInfo[CTopLevelWindow::ButtonCount] =
{
    { CTLW_STYLE_HELPEXISTS, CTLW_STYLE_HELPENABLED, HTHELP },
    { CTLW_STYLE_MINEXISTS, CTLW_STYLE_MINENABLED, HTMINBUTTON },
    { CTLW_STYLE_MAXEXISTS, CTLW_STYLE_MAXENABLED, HTMAXBUTTON },
    { CTLW_STYLE_CLOSEEXISTS, CTLW_STYLE_CLOSEENABLED, HTCLOSE },
};

// The frame margins of a fully extended client area (DwmExtendFrameIntoClientArea with -1).
static const int c_sheetOfGlass = 0x7FFFFFFF;

// "Leave this side alone" in the part layout table (CVisual's unset inset).
static const int c_unset = 0x7FFFFFFF;

static int ClampRgnCoordinate(int value)
{
    if (value < -0x8000000)
        value = -0x8000000;
    if (value > 0x7FFFFFF)
        value = 0x7FFFFFF;
    return value;
}

// GDI region coordinates are clamped to 28 bits, as the original does at each region call here. The last error is cleared first so a
// failure without an error code can be told apart.
static HRGN CreateRectRgnClamped(int left, int top, int right, int bottom)
{
    SetLastError(0);
    return CreateRectRgn(ClampRgnCoordinate(left), ClampRgnCoordinate(top), ClampRgnCoordinate(right),
                         ClampRgnCoordinate(bottom));
}

static HRGN CreateRoundRectRgnClamped(int left, int top, int right, int bottom, int cxEllipse, int cyEllipse)
{
    SetLastError(0);
    return CreateRoundRectRgn(ClampRgnCoordinate(left), ClampRgnCoordinate(top), ClampRgnCoordinate(right),
                              ClampRgnCoordinate(bottom), cxEllipse, cyEllipse);
}

static int RoundToInt(float value)
{
    return (int)floor(value + 0.5f);
}

// The caption height times factor, rounded as in the original (a float product, rounded in double).
static int ScaleCaptionHeight(float factor, UINT dpi)
{
    return (int)floor((double)((float)FrameMetrics::NonClient(dpi).iCaptionHeight * factor) + 0.5);
}

static bool IsUnitScale(float scale)
{
    return fabsf(scale - 1.0f) < c_flTimelineEpsilon;
}

// 0x7FF72FE90E8 CTopLevelWindow::s_pbsNonClientAtlas
CBitmapSource *CTopLevelWindow::s_pbsNonClientAtlas;
// 0x7FF72FE90F0 CTopLevelWindow::s_pbsEnvironmentMap
CBitmapSource *CTopLevelWindow::s_pbsEnvironmentMap;
// 0x7FF72FE9110 CTopLevelWindow::s_marMinInflationThickness
MARGINS CTopLevelWindow::s_marMinInflationThickness;
// 0x7FF72FE9120 CTopLevelWindow::s_rgpwfWindowFrames
// 0x7FF72FBA38C _dynamic_initializer_for__CTopLevelWindow::s_rgpwfWindowFrames__
// 0x7FF72FE1250 _dynamic_atexit_destructor_for__CTopLevelWindow::s_rgpwfWindowFrames__
DynArray<CTopLevelWindow::WindowFrame *> CTopLevelWindow::s_rgpwfWindowFrames;

// ---- Validation, style and margins ---------------------------------------------------------------------

// 0x7FF72FA15F0 CTopLevelWindow::ValidateVisual
// The update steps run in a fixed order; several of them test the dirty bits as they were on entry. A clone only
// runs the base validation (its children are copies) and the live-preview fade.
HRESULT CTopLevelWindow::ValidateVisual()
{
    DWORD dirty = m_dirtyFlags;
    bool fOffsetDirty = (dirty & VISUAL_DIRTY_OFFSET) != 0;
    bool fLayoutDirty = (dirty & VISUAL_DIRTY_LAYOUT) != 0;
    bool fGlassDirty = (dirty & CTLW_DIRTY_CLIENTGLASS) != 0;
    bool fColorizationDirty = (dirty & CTLW_DIRTY_COLORIZATION) != 0;
    bool fThemeDirty = (dirty & CTLW_DIRTY_THEME) != 0;
    bool fClientBlurDirty = (dirty & CTLW_DIRTY_CLIENTBLUR) != 0;
    bool fShadowDirty = (dirty & CTLW_DIRTY_SHADOW) != 0;
    bool fAccentDirty = (dirty & CTLW_DIRTY_ACCENT) != 0;     // PORT10
    bool fInputTransform = fOffsetDirty;
    bool fMarginsChanged = false;
    bool fStyleChanged = false;
    bool fFrameChanged = false;
    HRESULT hr;

    if (m_flags & CTLW_CLONE)
    {
        hr = CVisual::ValidateVisual();
        if (FAILED(hr))
        {
            MilTrace(hr, 0x1105);
            return hr;
        }
    }
    else
    {
        if (dirty & CTLW_DIRTY_SCALE)
        {
            UpdateWindowScale();
            m_dirtyFlags &= ~CTLW_DIRTY_SCALE;
            fInputTransform = true;
        }

        if ((m_dirtyFlags & CTLW_DIRTY_MARGINSANDSTYLE) || fThemeDirty || fLayoutDirty || fOffsetDirty ||
            fShadowDirty)
        {
            hr = UpdateMarginsAndStyle(fThemeDirty, fShadowDirty, &fMarginsChanged, &fStyleChanged, &fFrameChanged);
            if (FAILED(hr))
            {
                MilTrace(hr, 0x1122);
                return hr;
            }
            m_dirtyFlags &= ~(CTLW_DIRTY_MARGINSANDSTYLE | CTLW_DIRTY_THEME | CTLW_DIRTY_SHADOW);
        }

        if (m_dirtyFlags & CTLW_DIRTY_CONTENTBOUNDS)
        {
            hr = UpdateClientAreaBounds();
            if (FAILED(hr))
            {
                MilTrace(hr, 0x1129);
                return hr;
            }
            m_dirtyFlags &= ~CTLW_DIRTY_CONTENTBOUNDS;
        }

        if (m_dirtyFlags & CTLW_DIRTY_GDISURFACE)
        {
            hr = UpdateGDISurface();
            if (FAILED(hr))
            {
                MilTrace(hr, 0x1130);
                return hr;
            }
            m_dirtyFlags &= ~CTLW_DIRTY_GDISURFACE;
        }

        bool fColorization = fColorizationDirty || fThemeDirty || fFrameChanged;
        bool fResized = fMarginsChanged || fLayoutDirty;

        if (m_dirtyFlags & CTLW_DIRTY_TITLE)
        {
            hr = UpdateTitle();
            if (FAILED(hr))
            {
                MilTrace(hr, 0x113B);
                return hr;
            }
            m_dirtyFlags &= ~CTLW_DIRTY_TITLE;
        }

        if (m_dirtyFlags & CTLW_DIRTY_ICON)
        {
            hr = UpdateIcon();
            if (FAILED(hr))
            {
                MilTrace(hr, 0x1141);
                return hr;
            }
            m_dirtyFlags &= ~CTLW_DIRTY_ICON;
        }

        bool fHighlights = false;
        if ((m_dirtyFlags & CTLW_DIRTY_NCLAYOUT) || fStyleChanged || fMarginsChanged || fShadowDirty)
        {
            hr = UpdateNCAreaPositionsAndSizes();
            if (FAILED(hr))
            {
                MilTrace(hr, 0x1151);
                return hr;
            }
            m_dirtyFlags &= ~CTLW_DIRTY_NCLAYOUT;
            fHighlights = true;
        }

        hr = CVisual::ValidateVisual();
        if (FAILED(hr))
        {
            MilTrace(hr, 0x1157);
            return hr;
        }

        if (fColorization)
        {
            hr = UpdateColorizationColor();
            if (FAILED(hr))
            {
                MilTrace(hr, 0x115B);
                return hr;
            }
            m_dirtyFlags &= ~CTLW_DIRTY_COLORIZATION;
        }

        if (fColorization || fResized || fGlassDirty)
        {
            hr = UpdateBlurBehind();
            if (FAILED(hr))
            {
                MilTrace(hr, 0x1167);
                return hr;
            }
        }

        if ((m_dirtyFlags & CTLW_DIRTY_CLIENTBLUR) || fResized)
        {
            hr = UpdateClientBlur();
            if (FAILED(hr))
            {
                MilTrace(hr, 0x116C);
                return hr;
            }
            m_dirtyFlags &= ~CTLW_DIRTY_CLIENTBLUR;
        }

        // PORT10: the accent (docs/accent-plan.md), when it changes, and with the colorization (the theme and the
        // monitors too), the size or the drop-shadow setting of a window that has one. A window without an accent pays
        // this test only.
        if (fAccentDirty || ((fColorization || fResized || fShadowDirty) && m_pAccentCanvas))
        {
            hr = UpdateAccent();
            if (FAILED(hr))
            {
                MilTrace(hr, 40040);
                return hr;
            }
            m_dirtyFlags &= ~CTLW_DIRTY_ACCENT;
        }

        if (fColorization || fResized || fAccentDirty)     // PORT10: and the accent (state 1 hides what is behind)
        {
            hr = UpdateOcclusionHints();
            if (FAILED(hr))
            {
                MilTrace(hr, 0x1173);
                return hr;
            }
            if (fResized)
                fHighlights = true;
        }

        if (fHighlights)
        {
            hr = UpdateHighlights();
            if (FAILED(hr))
            {
                MilTrace(hr, 0x1178);
                return hr;
            }
            UpdateSideHighlights();
        }

        if (fOffsetDirty || fLayoutDirty || fClientBlurDirty || fStyleChanged || fThemeDirty || fColorizationDirty ||
            fAccentDirty)   // PORT10: the accent's environment map
        {
            hr = UpdateEnvironmentMapViewPort();
            if (FAILED(hr))
            {
                MilTrace(hr, 0x1183);
                return hr;
            }
        }

        if (fInputTransform)
        {
            hr = UpdateInputTransform();
            if (FAILED(hr))
            {
                MilTrace(hr, 0x1188);
                return hr;
            }
        }

        if (fMarginsChanged)
        {
            m_pWindowData->NotifySWROfMarginOrSizeChange((m_flags & CTLW_ICONIC) == 0,
                                                         (m_flags & CTLW_ICONIC) != 0);
        }

        if (!(m_flags & CTLW_ICONIC) && (fMarginsChanged || fOffsetDirty || fLayoutDirty))
            UpdateWindowRegion();
    }

    if (m_dirtyFlags & CTLW_DIRTY_LIVEPREVIEW)
    {
        UpdateLivePreviewAnimation();
        m_dirtyFlags &= ~CTLW_DIRTY_LIVEPREVIEW;
    }
    return hr;
}

// 0x7FF72FA188C CTopLevelWindow::GetCurrentStyle
// The style mask of a window record (see the CTLW_STYLE_* bits). Without any client or glass margin the frame
// bits are only computed when fForce is set; the state bits always are.
UINT CTopLevelWindow::GetCurrentStyle(const CWindowData *pWindowData, bool fForce)
{
    UINT style = CTLW_STYLE_NCRENDERING;
    if (!(pWindowData->m_flags0 & WD0_NCRENDERING))
        return style;

    DWORD dwStyle = pWindowData->m_dwStyle;
    DWORD dwExStyle = pWindowData->m_dwExStyle;
    const int *client = pWindowData->m_margClientScaled;
    const int *glass = pWindowData->m_margGlassScaled;
    if (client[0] || client[2] || client[1] || client[3] || glass[0] || glass[2] || glass[1] || glass[3] || fForce)
    {
        // The window style's 0x80 bit, not WS_EX_TOOLWINDOW, picks the small caption height here.
        const NONCLIENTMETRICSW &ncm = FrameMetrics::NonClient(pWindowData->m_dpi.dpiFrame);
        int cyCaption = (dwStyle & 0x80) ? ncm.iSmCaptionHeight : ncm.iCaptionHeight;
        bool fShortCaption = client[2] < cyCaption;
        bool fToolFrame = false;

        if ((dwStyle & WS_CAPTION) == WS_CAPTION)
        {
            DWORD attributes = pWindowData->m_dwThemeAttributes;
            if (!(attributes & WTNCA_NODRAWCAPTION) && !fShortCaption)
                style = CTLW_STYLE_NCRENDERING | CTLW_STYLE_CAPTIONTEXT;
            if (dwStyle & WS_SYSMENU)
            {
                style |= CTLW_STYLE_CLOSEEXISTS;
                if (!(pWindowData->m_dwClsStyle & CS_NOCLOSE))
                    style |= CTLW_STYLE_CLOSEENABLED;
                if (dwExStyle & WS_EX_TOOLWINDOW)
                {
                    fToolFrame = true;
                }
                else
                {
                    if (!(attributes & WTNCA_NODRAWICON) && !fShortCaption)
                        style |= CTLW_STYLE_ICON;
                    if (!(attributes & WTNCA_NOSYSMENU) && !fShortCaption)
                        style |= CTLW_STYLE_SYSMENU;
                    if (dwStyle & (WS_MINIMIZEBOX | WS_MAXIMIZEBOX))
                    {
                        if (dwStyle & WS_MINIMIZEBOX)
                            style |= CTLW_STYLE_MINEXISTS | CTLW_STYLE_MINENABLED | CTLW_STYLE_MAXEXISTS;
                        if (dwStyle & WS_MAXIMIZEBOX)
                            style |= CTLW_STYLE_MAXEXISTS | CTLW_STYLE_MAXENABLED | CTLW_STYLE_MINEXISTS;
                    }
                    else if (dwExStyle & WS_EX_CONTEXTHELP)
                    {
                        style |= CTLW_STYLE_HELPEXISTS | CTLW_STYLE_HELPENABLED;
                    }
                }
            }
        }
        style |= fToolFrame ? CTLW_STYLE_TOOLFRAME : CTLW_STYLE_FRAME;
    }

    if (dwStyle & WS_MAXIMIZE)
        style |= CTLW_STYLE_MAXIMIZED;
    if (dwStyle & WS_MINIMIZE)
        style |= CTLW_STYLE_MINIMIZED;
    if (pWindowData->m_flags0 & WD0_FOREGROUND)
        style |= CTLW_STYLE_ACTIVE;
    bool fRTL = false;
    if ((dwExStyle & WS_EX_LAYOUTRTL) || (pWindowData->m_flags1 & WD1_RTL_NONCLIENT))
    {
        fRTL = true;
        style |= CTLW_STYLE_RTL;
    }
    if (fRTL != ((dwExStyle & WS_EX_RTLREADING) != 0))
        style |= CTLW_STYLE_RTLREADING;
    if (dwExStyle & WS_EX_RIGHT)
        style |= CTLW_STYLE_RIGHTALIGN;
    if (pWindowData->m_flags1 & WD1_IN_FLIP3D)
        style |= CTLW_STYLE_FLIP3D;
    return style;
}

// 0x7FF72FA1A34 CTopLevelWindow::OnWindowStyleUpdated
void CTopLevelWindow::OnWindowStyleUpdated()
{
    SetDirtyFlags(CTLW_DIRTY_STYLE);
}

// 0x7FF72FA1A44 CTopLevelWindow::UpdateStyle
bool CTopLevelWindow::UpdateStyle()
{
    UINT style = GetCurrentStyle(m_pWindowData, false);
    if (style != m_dwStyle)
    {
        m_dwStyle = style;
        return true;
    }
    return false;
}

// 0x7FF72FA1A80 CTopLevelWindow::IsSheetOfGlass
bool CTopLevelWindow::IsSheetOfGlass()
{
    const int *glass = m_pWindowData->m_margGlassScaled;
    return glass[0] == c_sheetOfGlass && glass[1] == c_sheetOfGlass && glass[2] == c_sheetOfGlass &&
           glass[3] == c_sheetOfGlass;
}

// 0x7FF72FA1AA0 CTopLevelWindow::CalculateOutsideMargins
// With a padded border (SM_CXPADDEDBORDER), the frame is drawn wider than the window's own non-client area: the
// difference is the (non-positive) outside margin on each side.
void CTopLevelWindow::CalculateOutsideMargins(CWindowData *pWindowData, UINT style, MARGINS *pMargins)
{
    memset(pMargins, 0, sizeof(*pMargins));
    const int *client = pWindowData->m_margClientScaled;
    if ((style & CTLW_STYLE_FRAMES) && client[0] >= s_marMinInflationThickness.cxLeftWidth &&
        client[1] >= s_marMinInflationThickness.cxRightWidth && client[2] >= s_marMinInflationThickness.cyTopHeight &&
        client[3] >= s_marMinInflationThickness.cyBottomHeight && !(pWindowData->m_dwExStyle & 0x00800000) &&
        GetSystemMetrics(SM_CXPADDEDBORDER) > 0)
    {
        RECT rc = {};
        FrameMetrics::AdjustWindowRect(&rc, pWindowData->m_dwStyle | WS_THICKFRAME, pWindowData->m_dwExStyle,
                                       pWindowData->m_dpi.dpiFrame);
        int frameLeft = -rc.left;
        int frameTop = -rc.top;
        pMargins->cxLeftWidth = client[0] - (client[0] > frameLeft ? client[0] : frameLeft);
        pMargins->cxRightWidth = client[1] - (client[1] > rc.right ? client[1] : rc.right);
        pMargins->cyTopHeight = client[2] - (client[2] > frameTop ? client[2] : frameTop);
        pMargins->cyBottomHeight = client[3] - (client[3] > rc.bottom ? client[3] : rc.bottom);
    }
}

// 0x7FF72FA1BC0 CTopLevelWindow::UpdateMargins
// m_marClient is the client area's inset; m_marGlass adds the glass the window extends into its client area (a
// sheet of glass covers all of it, split in the middle).
bool CTopLevelWindow::UpdateMargins()
{
    const CWindowData *pwd = m_pWindowData;
    int left = pwd->m_margClientScaled[0];
    int right = pwd->m_margClientScaled[1];
    int top = pwd->m_margClientScaled[2];
    int bottom = pwd->m_margClientScaled[3];
    int cxWindow = pwd->m_rcVisual.right - pwd->m_rcVisual.left;
    int cyWindow = pwd->m_rcVisual.bottom - pwd->m_rcVisual.top;
    int cxClient = (cxWindow < 0 ? 0 : cxWindow) - left - right;
    int cyClient = (cyWindow < 0 ? 0 : cyWindow) - top - bottom;

    bool fChanged = SetMargin(&m_marClient, left, right, top, bottom, nullptr);

    int glassLeft, glassRight, glassTop, glassBottom;
    if (IsSheetOfGlass())
    {
        glassLeft = left + cxClient / 2;
        glassRight = right + (cxClient + 1) / 2;
        glassTop = top + cyClient / 2;
        glassBottom = bottom + (cyClient + 1) / 2;
    }
    else
    {
        const int *glass = pwd->m_margGlassScaled;
        int cx = glass[0] < cxClient ? glass[0] : cxClient;
        int cxRest = cxClient - cx;
        glassLeft = left + cx;
        glassRight = right + (glass[1] < cxRest ? glass[1] : cxRest);
        int cy = glass[2] < cyClient ? glass[2] : cyClient;
        int cyRest = cyClient - cy;
        glassTop = top + cy;
        glassBottom = bottom + (glass[3] < cyRest ? glass[3] : cyRest);
    }
    return SetMargin(&m_marGlass, glassLeft, glassRight, glassTop, glassBottom, nullptr) | fChanged;
}

// 0x7FF72FA1D48 CTopLevelWindow::UpdateMarginsAndStyle
// *pfFrameChanged reports a change of the maximized, active or frame-kind bits (or a theme change): the glass
// colour depends on them. The window visuals are rebuilt when anything changed; their failure is returned but the
// out parameters are still set.
HRESULT CTopLevelWindow::UpdateMarginsAndStyle(bool fThemeChanged, bool fShadowChanged, bool *pfMarginsChanged,
                                               bool *pfStyleChanged, bool *pfFrameChanged)
{
    HRESULT hr = S_OK;
    bool fMarginsChanged = UpdateMargins();
    UINT oldStyle = m_dwStyle;
    bool fStyleChanged = UpdateStyle();
    bool fMaximizedChanged = fStyleChanged && ((oldStyle & CTLW_STYLE_MAXIMIZED) != (m_dwStyle & CTLW_STYLE_MAXIMIZED));
    bool fActiveChanged = fStyleChanged && ((oldStyle & CTLW_STYLE_ACTIVE) != (m_dwStyle & CTLW_STYLE_ACTIVE));
    bool fFrameKindChanged = fStyleChanged &&
                             (((oldStyle & CTLW_STYLE_FRAMES) != 0) != ((m_dwStyle & CTLW_STYLE_FRAMES) != 0));
    bool fFrameChanged = fMaximizedChanged || fActiveChanged || fThemeChanged || fFrameKindChanged;
    bool fNeedClientArea = !m_pClientArea && m_pWindowData->m_hClientNode;

    fMarginsChanged = UpdateMarginsDependentOnStyle() || fMarginsChanged;
    if (fShadowChanged || fMarginsChanged || fStyleChanged || fFrameChanged || fNeedClientArea)
    {
        hr = UpdateWindowVisuals();
        if (FAILED(hr))
            MilTrace(hr, 0x107C);
    }

    *pfMarginsChanged = fMarginsChanged;
    *pfStyleChanged = fStyleChanged;
    *pfFrameChanged = fFrameChanged;
    return hr;
}

// 0x7FF72FA1E74 CTopLevelWindow::UpdateMarginsDependentOnStyle
// The outside margins (never beyond the glass), and for a maximized window the part that hangs off its monitor's
// work area, ignored on a side where it exceeds the border plus the outside margin.
bool CTopLevelWindow::UpdateMarginsDependentOnStyle()
{
    UINT style = m_dwStyle;
    MARGINS clip = {};
    bool fClip = false;

    MARGINS outside;
    CalculateOutsideMargins(m_pWindowData, style, &outside);
    bool fChanged = SetMargin(&m_marOutside, outside, &m_marGlass);

    if (style & CTLW_STYLE_MAXIMIZED)
    {
        const RECT &rcWindow = m_pWindowData->m_rcVisual;
        RECT rcMonitor;
        if (!GetMonitorRect(&rcWindow, &rcMonitor))
            rcMonitor = rcWindow;

        int left = rcMonitor.left - rcWindow.left;
        int right = rcWindow.right - rcMonitor.right;
        int top = rcMonitor.top - rcWindow.top;
        int bottom = rcWindow.bottom - rcMonitor.bottom;
        int border = m_pWindowData->m_nBorderThicknessScaled;
        if (left < 0)
            left = 0;
        if (right < 0)
            right = 0;
        if (top < 0)
            top = 0;
        if (bottom < 0)
            bottom = 0;
        fClip = true;
        clip.cxLeftWidth = left > border - m_marOutside.cxLeftWidth ? 0 : left;
        clip.cxRightWidth = right > border - m_marOutside.cxRightWidth ? 0 : right;
        clip.cyTopHeight = top > border - m_marOutside.cyTopHeight ? 0 : top;
        clip.cyBottomHeight = bottom > border - m_marOutside.cyBottomHeight ? 0 : bottom;
    }

    fChanged = SetMargin(&m_marClip, clip, nullptr) || fChanged;
    if (fClip || (m_flags & CTLW_MAXIMIZEDCLIP))
    {
        m_flags = (m_flags & ~CTLW_MAXIMIZEDCLIP) | (fClip ? CTLW_MAXIMIZEDCLIP : 0);
        m_pRootMesh->SetClipMargins(fClip ? &clip : nullptr);
        UpdateClientAreaMaximizedClip();
    }
    return fChanged;
}

// 0x7FF72FA3100 CTopLevelWindow::OnTitleUpdated
void CTopLevelWindow::OnTitleUpdated()
{
    SetDirtyFlags(CTLW_DIRTY_TITLE);
}

// 0x7FF72FA312C CTopLevelWindow::UpdateTitle
HRESULT CTopLevelWindow::UpdateTitle()
{
    HRESULT hr = S_OK;
    if (m_pTitleText)
    {
        hr = m_pTitleText->SetText(m_pWindowData->m_pszTitle);
        if (FAILED(hr))
            MilTrace(hr, 0x132E);
    }
    return hr;
}

// 0x7FF72FA3188 CTopLevelWindow::OnSourceConstantAlphaUpdated
void CTopLevelWindow::OnSourceConstantAlphaUpdated()
{
    SetOpacity((double)m_pWindowData->m_bSourceAlpha / 255.0);
}

// 0x7FF72FA31B0 CTopLevelWindow::OnColorizationUpdated
void CTopLevelWindow::OnColorizationUpdated()
{
    SetDirtyFlags(CTLW_DIRTY_COLORIZATION);
}

// 0x7FF72FA32C8 CTopLevelWindow::ShowWindow
// PORT10: a cloaked window's visual stays hidden, whoever shows it, as 10240's (0x1800248B4; its exception, a flag only
// its Windows 10 transitions set, has no counterpart here).
HRESULT CTopLevelWindow::ShowWindow(bool fShow)
{
    if (m_pWindowData && m_pWindowData->IsCloaked())
        fShow = false;
    return m_pContentVisual->SetIsVisible(fShow);
}

// ---- Mouse ----------------------------------------------------------------------------------------------

// 0x7FF72FA3914 CTopLevelWindow::ChangeMouseOver
void CTopLevelWindow::ChangeMouseOver(CVisual *pVisual)
{
    CVisual *pOld = m_pMouseOverVisual;
    if (pVisual != pOld)
    {
        m_pMouseOverVisual = pVisual;
        if (pVisual)
            pVisual->AddRef();
        if (pOld)
            pOld->MouseLeave();
        if (m_pMouseOverVisual)
            m_pMouseOverVisual->MouseEnter();
        if (pOld)
            pOld->Release();
    }
}

// 0x7FF72FA3944 CTopLevelWindow::UpdateCapturedButton
// The button whose hit-test code win32k reports as captured (pressed) gets the mouse capture.
void CTopLevelWindow::UpdateCapturedButton(UINT hitTest)
{
    UINT button;
    switch (hitTest)
    {
    case HTMINBUTTON:
        button = ButtonMinimize;
        break;
    case HTMAXBUTTON:
        button = ButtonMaximize;
        break;
    case HTCLOSE:
        button = ButtonClose;
        break;
    case HTHELP:
        button = ButtonHelp;
        break;
    default:
        button = ButtonCount;
        break;
    }

    if (m_pCapturedButton)
    {
        m_pCapturedButton->SetMouseCapture(false);
        ReleaseInterface(m_pCapturedButton);
    }
    if (button != ButtonCount && m_rgpButtons[button])
    {
        m_pCapturedButton = m_rgpButtons[button];
        m_pCapturedButton->AddRef();
        m_pCapturedButton->SetMouseCapture(true);
    }
}

// 0x7FF72FA39A4 CTopLevelWindow::NotifyMouseLeave
void CTopLevelWindow::NotifyMouseLeave()
{
    UpdateCapturedButton(0);
    ChangeMouseOver(nullptr);
}

// ---- Icon, environment map, glass -----------------------------------------------------------------------

// 0x7FF72FA39F4 CTopLevelWindow::OnContentBoundsUpdated
void CTopLevelWindow::OnContentBoundsUpdated()
{
    SetDirtyFlags(CTLW_DIRTY_CONTENTBOUNDS);
}

// 0x7FF72FA3A10 CTopLevelWindow::OnIconUpdated
void CTopLevelWindow::OnIconUpdated()
{
    SetDirtyFlags(CTLW_DIRTY_ICON);
}

// 0x7FF72FA3A3C CTopLevelWindow::UpdateIcon
// The icon image keeps its place even when it has no icon; the caption is laid out again when it gains or loses
// its content.
HRESULT CTopLevelWindow::UpdateIcon()
{
    HRESULT hr = S_OK;
    CBitmapSource *pBitmap = nullptr;
    if (!m_pIconImage)
        return hr;

    bool fWasEmpty = m_pIconImage->m_instructions.GetCount() == 0;
    bool fEmpty;
    HICON hIcon = (HICON)m_pWindowData->m_qwIconA;
    if (!(m_dwStyle & CTLW_STYLE_ICON) || !hIcon)
    {
        fEmpty = true;
    }
    else
    {
        fEmpty = false;
        hr = CBitmapSource::Create(hIcon, GetChannel(), &pBitmap);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x1346);
            goto Cleanup;
        }
    }

    hr = m_pIconImage->SetBitmapSource(pBitmap);
    if (FAILED(hr))
        MilTrace(hr, 0x1348);
    else if (fWasEmpty != fEmpty)
        SetDirtyFlags(CTLW_DIRTY_NCLAYOUT);

Cleanup:
    ReleaseInterface(pBitmap);
    return hr;
}

// 0x7FF72FA3AFC CTopLevelWindow::UpdateEnvironmentMapViewPort
// The environment map spans the virtual screen and moves with the window at 1/8 of its horizontal offset from the
// screen's centre (the vertical factor is 0), mirrored for RTL windows.
HRESULT CTopLevelWindow::UpdateEnvironmentMapViewPort()
{
    CMeshImage *pEnvMesh = m_rgpParts[PartEnvironmentMap];
    if (!pEnvMesh && !m_pEnvMapImage && !m_pAccentEnvMapImage)     // PORT10: and the accent's
        return S_OK;

    WindowFrame *pFrame = (m_dwStyle & CTLW_STYLE_ACTIVE) ? s_rgpwfWindowFrames[0] : s_rgpwfWindowFrames[1];
    float opacity = Desk()->GetAdjustedEnvironmentMapOpacity(pFrame->m_envMapOpacity);

    RECT rc = GetActualWindowRect(false, false);
    InflateRect(&rc, -1, -1);
    int left = rc.left;
    int right = rc.right > rc.left ? rc.right : rc.left;
    int cx = right - rc.left;

    const CDesktopManager *pDesk = Desk();
    if (m_dwStyle & CTLW_STYLE_RTL)
        left = 2 * pDesk->m_vsLeft - cx - rc.left + pDesk->m_vsWidth - 1;

    MilPointAndSizeL viewport;
    viewport.X = (int)((double)(left + cx / 2 - pDesk->m_vsWidth / 2 - pDesk->m_vsLeft) * 0.125) + pDesk->m_vsLeft - left;
    viewport.Y = pDesk->m_vsTop - rc.top;    // the original multiplies the vertical offset by 0.0
    viewport.Width = pDesk->m_vsWidth;
    viewport.Height = pDesk->m_vsHeight;

    if (pEnvMesh)
    {
        pEnvMesh->SetViewPort(&viewport);
        pEnvMesh->SetOpacity(opacity);
    }
    if (m_pEnvMapImage || m_pAccentEnvMapImage)
    {
        // The image lives in the client area's (scaled) coordinates.
        float sx = m_pWindowData->m_scaleX;
        float sy = m_pWindowData->m_scaleY;
        MilPointAndSizeL scaled;
        scaled.X = RoundToInt((float)viewport.X * sx);
        scaled.Y = RoundToInt((float)viewport.Y * sy);
        scaled.Width = RoundToInt((float)viewport.Width * sx);
        scaled.Height = RoundToInt((float)viewport.Height * sy);
        if (m_pEnvMapImage)
        {
            m_pEnvMapImage->SetViewPort(&scaled);
            m_pEnvMapImage->SetOpacity(opacity);
        }
        // PORT10: the accent's glass (docs/accent-plan.md) shows the map as the client blur does.
        if (m_pAccentEnvMapImage)
        {
            m_pAccentEnvMapImage->SetViewPort(&scaled);
            m_pAccentEnvMapImage->SetOpacity(opacity);
        }
    }
    return S_OK;
}

// 0x7FF72FA3D2C CTopLevelWindow::ChooseWindowFrame
// Frames: 0/1 normal active/inactive, 2/3 maximized active/inactive, 4/5 tool window active/inactive, 6/7 in
// Flip3D active/inactive. A forced active appearance counts as active.
CTopLevelWindow::WindowFrame *CTopLevelWindow::ChooseWindowFrame(UINT style, bool fForce) const
{
    if (!(style & CTLW_STYLE_FRAMES) && !fForce)
        return nullptr;

    bool fActive = (m_pWindowData->m_flags3 & WD3_FORCE_ACTIVE_APPEARANCE) || (style & CTLW_STYLE_ACTIVE);
    UINT index;
    if (style & CTLW_STYLE_MAXIMIZED)
    {
        index = fActive ? 2 : 3;
    }
    else
    {
        UINT toolIndex;
        if (fActive)
        {
            toolIndex = 4;
            index = (style & CTLW_STYLE_FLIP3D) ? 6 : 0;
        }
        else
        {
            toolIndex = 5;
            index = (style & CTLW_STYLE_FLIP3D) ? 7 : 1;
        }
        if ((style & CTLW_STYLE_TOOLFRAME) == CTLW_STYLE_TOOLFRAME)
            index = toolIndex;
    }
    return s_rgpwfWindowFrames[index];
}

// Part of UpdateOcclusionHints (inlined in the binary): the frame's glass neither blurs nor glows (transparency is off).
bool CTopLevelWindow::IsFrameGlassOpaque() const
{
    WindowFrame *pFrame = ChooseWindowFrame(m_dwStyle, true);
    CGlassColorizationParameters parameters;
    Desk()->GetEffectiveGlassColorizationParameters((m_pWindowData->m_flags1 & WD1_BLURBEHIND_MAXIMIZED) != 0,
                                                    (m_dwStyle & CTLW_STYLE_MAXIMIZED) != 0, false,
                                                    pFrame->m_colorizationAlpha, &parameters);
    return !parameters.m_afterglowBalance && !parameters.m_blurBalance;
}

// 0x7FF72FA3EA8 CTopLevelWindow::UpdateOcclusionHints
// A window with opaque GDI content and glass that neither blurs nor glows hides what is behind it: the content
// visual gets an occlusion rectangle inside the rounded frame.
HRESULT CTopLevelWindow::UpdateOcclusionHints()
{
    CDrawOcclusionRectangleInstruction *pInstruction = nullptr;
    HRESULT hr = m_pContentVisual->ClearInstructions();
    if (FAILED(hr))
    {
        MilTrace(hr, 0xDE1);
        return hr;
    }

    // PORT10: an opaque accent (state 1) hides what is behind the whole window, as 10240's
    // CAccent::_AddOcclusionInstruction makes it do (docs/accent-plan.md), unless a clip (the window region, or the
    // rectangle of DwmpUpdateAccentBlurRect) limits it. Not with flag 8 (the window's own monitor may be the one its
    // fill leaves out) or 0x800 (no fill), which 10240 tests too.
    const ACCENT_POLICY &accent = m_pWindowData->m_accent;
    if (accent.dwState == ACCENT_STATE_OPAQUE && !(accent.dwFlags & (ACCENT_FLAG_SKIP_ORIGIN | ACCENT_FLAG_NO_FILL)) &&
        !m_pWindowData->IsAccentClipped())
    {
        MARGINS none = {};
        hr = CDrawOcclusionRectangleInstruction::Create(none, &pInstruction);
        if (FAILED(hr))
        {
            MilTrace(hr, 40041);
            return hr;
        }
        hr = m_pContentVisual->AddInstruction(pInstruction);
        if (FAILED(hr))
            MilTrace(hr, 40042);
        ReleaseInterface(pInstruction);
        return hr;
    }

    UINT style = m_dwStyle;
    if (!(style & CTLW_STYLE_FRAMES) ||
        !(m_marGlass.cxLeftWidth || m_marGlass.cyTopHeight || m_marGlass.cxRightWidth || m_marGlass.cyBottomHeight))
        return hr;

    if (!(m_pWindowData->m_flags1 & WD1_GDI_OPAQUE) || !IsFrameGlassOpaque())
        return hr;

    int inset = 2 * ChooseWindowFrame(style, true)->m_cornerHalf / 3;
    MARGINS margins;
    margins.cxLeftWidth = inset + m_marOutside.cxLeftWidth;
    margins.cxRightWidth = inset + m_marOutside.cxRightWidth;
    margins.cyTopHeight = inset + m_marOutside.cyTopHeight;
    margins.cyBottomHeight = inset + m_marOutside.cyBottomHeight;
    if (m_flags & CTLW_MAXIMIZEDCLIP)
    {
        if (margins.cxLeftWidth < m_marClip.cxLeftWidth)
            margins.cxLeftWidth = m_marClip.cxLeftWidth;
        if (margins.cxRightWidth < m_marClip.cxRightWidth)
            margins.cxRightWidth = m_marClip.cxRightWidth;
        if (margins.cyTopHeight < m_marClip.cyTopHeight)
            margins.cyTopHeight = m_marClip.cyTopHeight;
        if (margins.cyBottomHeight < m_marClip.cyBottomHeight)
            margins.cyBottomHeight = m_marClip.cyBottomHeight;
    }

    hr = CDrawOcclusionRectangleInstruction::Create(margins, &pInstruction);
    if (FAILED(hr))
    {
        MilTrace(hr, 0xE0D);
    }
    else
    {
        hr = m_pContentVisual->AddInstruction(pInstruction);
        if (FAILED(hr))
            MilTrace(hr, 0xE0F);
    }
    ReleaseInterface(pInstruction);
    return hr;
}

// 0x7FF72FA3FB0 CTopLevelWindow::UpdateBlurBehind
// The frame glass: a canvas at the bottom of the content visual drawing the four glass bands. The instruction is
// built once and kept while the canvas has it; the band geometries are updated in place.
HRESULT CTopLevelWindow::UpdateBlurBehind()
{
    HRESULT hr = S_OK;
    CDrawGlassInstruction *pInstruction = nullptr;

    if (!(m_pWindowData->m_flags0 & WD0_NCRENDERING) ||
        !(m_marGlass.cxLeftWidth || m_marGlass.cyTopHeight || m_marGlass.cxRightWidth || m_marGlass.cyBottomHeight))
    {
        if (m_pBlurCanvas)
        {
            hr = m_pBlurCanvas->ClearInstructions();
            if (FAILED(hr))
                MilTrace(hr, 0xCF5);
        }
        return hr;
    }

    hr = UpdateNCAreaGeometry();
    if (FAILED(hr))
    {
        MilTrace(hr, 0xCCD);
        return hr;
    }

    if (!m_pBlurCanvas)
    {
        hr = CCanvas::Create(GetChannel(), &m_pBlurCanvas);
        if (FAILED(hr))
        {
            MilTrace(hr, 0xCD1);
            return hr;
        }
        // PORT10: above the accent canvas, when there is one (docs/accent-plan.md); else the bottom, as the original.
        hr = m_pContentVisual->InsertChildAfter(m_pBlurCanvas, m_pAccentCanvas);
        if (FAILED(hr))
        {
            MilTrace(hr, 0xCD6);
            return hr;
        }
        MARGINS fill = {};
        m_pBlurCanvas->SetInsetFromParent(fill);
    }

    if (m_pBlurCanvas->m_instructions.GetCount() == 0)
    {
        hr = UpdateColorizationColor();
        if (FAILED(hr))
        {
            MilTrace(hr, 0xCE1);
            return hr;
        }
        hr = CDrawGlassInstruction::Create(m_rgpGlassGeom[0], m_rgpGlassGeom[1], m_rgpGlassGeom[2], m_rgpGlassGeom[3],
                                           m_pGlassColorRes, &pInstruction);
        if (FAILED(hr))
        {
            MilTrace(hr, 0xCE9);
        }
        else
        {
            hr = m_pBlurCanvas->AddInstruction(pInstruction);
            if (FAILED(hr))
                MilTrace(hr, 0xCEB);
        }
        ReleaseInterface(pInstruction);
    }
    return hr;
}

// 0x7FF72FA4374 CTopLevelWindow::UpdateColorizationColor
HRESULT CTopLevelWindow::UpdateColorizationColor()
{
    WindowFrame *pFrame = ChooseWindowFrame(m_dwStyle, true);
    HRESULT hr;
    if (!m_pGlassColorRes)
    {
        hr = CGlassColorizationResources::Create(GetChannel(), &m_pGlassColorRes);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x6A8);
            return hr;
        }
    }
    hr = Desk()->SetGlassColorizationColorResource(m_pGlassColorRes,
                                                   (m_pWindowData->m_flags1 & WD1_BLURBEHIND_MAXIMIZED) != 0,
                                                   (m_dwStyle & CTLW_STYLE_MAXIMIZED) != 0, false,
                                                   pFrame->m_colorizationAlpha);
    if (FAILED(hr))
        MilTrace(hr, 0x6B2);
    return hr;
}

// 0x7FF72FA47E0 CTopLevelWindow::EnsureClientAreaNode
// The client area goes at the bottom of the NC parent once dwmredir has created the window's client node.
HRESULT CTopLevelWindow::EnsureClientAreaNode()
{
    HRESULT hr = S_OK;
    if (m_pClientArea || !m_pWindowData->m_hClientNode)
        return hr;

    hr = CClientArea::Create(GetChannel(), m_pWindowData, &m_pClientArea);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x6CD);
        return hr;
    }
    hr = m_pNCParent->InsertChildAfter(m_pClientArea, nullptr);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x6D1);
        return hr;
    }
    MARGINS fill = {};
    m_pClientArea->SetInsetFromParent(fill);
    if (m_flags & CTLW_MAXIMIZEDCLIP)
    {
        hr = UpdateClientAreaMaximizedClip();
        if (FAILED(hr))
            MilTrace(hr, 0x6D8);
    }
    return hr;
}

// Part of UpdateHighlights (inlined in the binary): the highlight rectangle into rectPart, and cut to the frame
// ring into part. lineCreate / lineCombine: the original's trace lines.
HRESULT CTopLevelWindow::SetHighlightGeometry(const RECT &rc, const MilPointAndSizeL &viewport, HRGN hrgnRing,
                                              NCAreaPart rectPart, NCAreaPart part, bool fMirror, UINT lineCreate,
                                              UINT lineCombine)
{
    HRESULT hr = S_OK;
    HRGN hrgn = CreateRectRgnClamped(rc.left, rc.top, rc.right, rc.bottom);
    if (!hrgn)
    {
        hr = HrFromLastErrorCheckQuota();
        TRACE_GDI(hr, lineCreate);
        return hr;
    }

    CMeshImage *pRect = m_rgpParts[rectPart];
    pRect->SetGeometry(hrgn);
    pRect->SetViewPort(&viewport);
    if (fMirror)
        pRect->m_fMirror = true;
    SetLastError(0);
    if (!CombineRgn(hrgn, hrgn, hrgnRing, RGN_AND))
    {
        hr = HrFromLastError();
        TRACE_GDI(hr, lineCombine);
    }
    else
    {
        CMeshImage *pPart = m_rgpParts[part];
        pPart->SetGeometry(hrgn);
        pPart->SetViewPort(&viewport);
        if (fMirror)
            pPart->m_fMirror = true;
    }
    DeleteObject(hrgn);
    return hr;
}

// 0x7FF72FA49B4 CTopLevelWindow::UpdateHighlights
// The caption highlights: the left one covers the left half of the frame's top-left corner area, the right one
// (mirrored) the right half. Parts 13/14 get the plain rectangles, parts 1/2 the rectangles clipped to the frame
// ring, and the environment map the whole ring.
HRESULT CTopLevelWindow::UpdateHighlights()
{
    HRESULT hr = S_OK;
    HRGN hrgnRing = nullptr;

    if (!m_rgpParts[PartHighlightLeft] || !m_rgpParts[PartHighlightRight])
        return hr;

    hr = UpdateNCAreaHighlightGeometry(&hrgnRing);
    if (FAILED(hr))
    {
        TRACE_GDI(hr, 0xED7);
    }
    else
    {
        RECT rc = GetActualWindowRect(true, false);
        InflateRect(&rc, -1, -1);
        if (rc.right < rc.left)
            rc.right = rc.left;
        if (rc.bottom < rc.top)
            rc.bottom = rc.top;
        int xMiddle = m_size.cx / 2;

        const CMeshImage *pLeft = m_rgpParts[PartHighlightLeft];
        RECT rcLeft = { rc.left, rc.top, rc.left + pLeft->m_size.cx, rc.top + pLeft->m_size.cy };
        if (rcLeft.right > xMiddle)
            rcLeft.right = xMiddle;
        if (rcLeft.bottom > rc.bottom)
            rcLeft.bottom = rc.bottom;
        MilPointAndSizeL viewport = { rc.left, rc.top, 0, 0 };
        hr = SetHighlightGeometry(rcLeft, viewport, hrgnRing, PartHighlightRectLeft, PartHighlightLeft, false, 0xF01,
                                  0xF04);
        if (SUCCEEDED(hr))
        {
            const CMeshImage *pRight = m_rgpParts[PartHighlightRight];
            RECT rcRight = { rc.right - pRight->m_size.cx, rc.top, rc.right, rc.top + pRight->m_size.cy };
            viewport.X = rcRight.left;
            if (rcRight.left < xMiddle)
                rcRight.left = xMiddle;
            if (rcRight.bottom > rc.bottom)
                rcRight.bottom = rc.bottom;
            hr = SetHighlightGeometry(rcRight, viewport, hrgnRing, PartHighlightRectRight, PartHighlightRight, true,
                                      0xF12, 0xF16);
        }
        if (SUCCEEDED(hr))
            m_rgpParts[PartEnvironmentMap]->SetGeometry(hrgnRing);
    }

    if (hrgnRing)
        DeleteObject(hrgnRing);
    if (hr == WGXERR_WIN32ERROR)
        hr = E_OUTOFMEMORY;
    return hr;
}

// 0x7FF72FA4D70 CTopLevelWindow::UpdateSideHighlights
// The side highlights reach down 3/4 of the glass height from the top.
void CTopLevelWindow::UpdateSideHighlights()
{
    CMeshImage *pLeft = m_rgpParts[PartSideHighlightLeft];
    CMeshImage *pRight = m_rgpParts[PartSideHighlightRight];
    if (!pLeft || !pRight)
        return;

    int cy = m_size.cy - m_marGlass.cyTopHeight - m_marGlass.cyBottomHeight;
    if (cy < 0)
        cy = 0;
    int bottom = m_marGlass.cyBottomHeight - (int)((double)cy * -0.75);

    MARGINS inset = pLeft->m_insetFromParent;
    inset.cyBottomHeight = bottom;
    pLeft->SetInsetFromParent(inset);
    inset = pRight->m_insetFromParent;
    inset.cyBottomHeight = bottom;
    pRight->SetInsetFromParent(inset);
}

// 0x7FF72FA4E24 CTopLevelWindow::UpdatePinnedParts
// Pins each part to the window edges: the glass grids (5..12 and 15..22) between the outside and glass margins,
// the shadows outside the outside margins. m_partSizes keeps the shadow sizes for GetLivePreviewWindowRect.
HRESULT CTopLevelWindow::UpdatePinnedParts()
{
    struct PartLayout
    {
        MARGINS inset;
        int cx;     // c_unset: keep the width
        int cy;     // c_unset: keep the height
    };

    int gL = m_marGlass.cxLeftWidth, gR = m_marGlass.cxRightWidth;
    int gT = m_marGlass.cyTopHeight, gB = m_marGlass.cyBottomHeight;
    int oL = m_marOutside.cxLeftWidth, oR = m_marOutside.cxRightWidth;
    int oT = m_marOutside.cyTopHeight, oB = m_marOutside.cyBottomHeight;
    int cxLeft = gL - oL, cxRight = gR - oR, cyTop = gT - oT, cyBottom = gB - oB;
    int cxSideLeft = cxLeft - 2 < 0 ? 0 : cxLeft - 2;
    int cxSideRight = cxRight - 2 < 0 ? 0 : cxRight - 2;

    int *sizes = m_partSizes;
    memset(m_partSizes, 0, sizeof(m_partSizes));
    if (m_rgpParts[PartShadowLeft])
        sizes[0] = m_rgpParts[PartShadowLeft]->m_size.cx;
    if (m_rgpParts[PartShadowRight])
        sizes[1] = m_rgpParts[PartShadowRight]->m_size.cx;
    if (m_rgpParts[PartShadowTop])
        sizes[2] = m_rgpParts[PartShadowTop]->m_size.cy;
    if (m_rgpParts[PartShadowBottom])
        sizes[3] = m_rgpParts[PartShadowBottom]->m_size.cy;

    const int U = c_unset;
    const PartLayout layout[c_cNonClientParts] =
    {
        { { 0, 0, 0, 0 }, U, U },                                               // environment map
        { { 0, U, 0, U }, U, U },                                               // highlights
        { { 0, U, 0, U }, U, U },
        { { oL + 1, U, gT, U }, cxSideLeft, U },                                // side highlights
        { { U, oR + 1, gT, U }, cxSideRight, U },
        { { oL, U, oT, U }, cxLeft, cyTop },                                    // glass grid
        { { gL, gR, oT, U }, U, cyTop },
        { { U, oR, oT, U }, cxRight, cyTop },
        { { oL, U, gT, gB }, cxLeft, U },
        { { U, oR, gT, gB }, cxRight, U },
        { { oL, U, U, oB }, cxLeft, cyBottom },
        { { gL, gR, U, oB }, U, cyBottom },
        { { U, oR, U, oB }, cxRight, cyBottom },
        { { 0, U, 0, U }, U, U },                                               // highlight rectangles
        { { 0, U, 0, U }, U, U },
        { { oL, U, oT, U }, cxLeft, cyTop },                                    // border grid
        { { gL, gR, oT, U }, U, cyTop },
        { { U, oR, oT, U }, cxRight, cyTop },
        { { oL, U, gT, gB }, cxLeft, U },
        { { U, oR, gT, gB }, cxRight, U },
        { { oL, U, U, oB }, cxLeft, cyBottom },
        { { gL, gR, U, oB }, U, cyBottom },
        { { U, oR, U, oB }, cxRight, cyBottom },
        { { oL - sizes[0], U, oT, oB }, U, U },                                 // shadows
        { { U, oR - sizes[1], oT, oB }, U, U },
        { { oL - sizes[0], oR - sizes[1], oT - sizes[2], U }, U, U },
        { { oL - sizes[0], oR - sizes[1], U, oB - sizes[3] }, U, U },
    };

    for (UINT i = 0; i < c_cNonClientParts; i++)
    {
        CMeshImage *pPart = m_rgpParts[i];
        if (!pPart)
            continue;
        pPart->SetInsetFromParent(layout[i].inset);
        if (layout[i].cx != c_unset)
        {
            SIZE size = { layout[i].cx, pPart->m_size.cy };
            pPart->SetSize(size);
        }
        if (layout[i].cy != c_unset)
        {
            SIZE size = { pPart->m_size.cx, layout[i].cy };
            pPart->SetSize(size);
        }
    }
    return S_OK;
}

// ---- Caption buttons, icon and title --------------------------------------------------------------------

// 0x7FF72FA5550 CTopLevelWindow::UpdateButtonVisuals
// The glyph size is chosen once per metrics change (PORT10: and frame DPI): the largest DPI set whose close glyph, plus
// the button's content margins, still fits the caption height / 1.05.
HRESULT CTopLevelWindow::UpdateButtonVisuals(const WindowFrame *pFrame)
{
    HRESULT hr = EnsureNonClientAreaButton(ButtonMinimize);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x889);
        return hr;
    }
    hr = EnsureNonClientAreaButton(ButtonMaximize);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x88A);
        return hr;
    }
    hr = EnsureNonClientAreaButton(ButtonClose);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x88B);
        return hr;
    }
    hr = EnsureNonClientAreaButton(ButtonHelp);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x88C);
        return hr;
    }

    const UINT dpiFrame = m_pWindowData->m_dpi.dpiFrame;
    int &iGlyphSet = FrameMetrics::GlyphSet(dpiFrame);
    if (iGlyphSet == -1)
    {
        const WindowFrame *pFirst = s_rgpwfWindowFrames[0];
        const CBitmapSource *pStrip = pFirst->m_rgCaptionStrip[2][0];
        int cyMargins = pStrip->m_contentMargins.cyTopHeight + pStrip->m_contentMargins.cyBottomHeight;
        int cyMax = ScaleCaptionHeight(c_flButtonHeightScale, dpiFrame);
        int index = 0;
        do
        {
            if (cyMargins + pFirst->m_dpi[index + 1].m_rgGlyph[0][0]->m_cy > cyMax)
                break;
            index++;
        } while (index < 3);
        iGlyphSet = index;
    }

    if (!pFrame)
        return hr;

    const WindowFrame::DPIImages &glyphs = pFrame->m_dpi[iGlyphSet];
    UINT style = m_dwStyle;
    if (m_rgpButtons[ButtonMinimize])
    {
        // A minimized window's minimize button restores it.
        hr = m_rgpButtons[ButtonMinimize]->SetVisualStates(
            (style & CTLW_STYLE_HELPEXISTS) ? pFrame->m_rgCaptionStrip[0] : pFrame->m_rgCaptionStrip[1],
            (style & CTLW_STYLE_MINIMIZED) ? glyphs.m_rgGlyph[4] : glyphs.m_rgGlyph[3], pFrame->m_pGlow);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x8BB);
            return hr;
        }
    }
    if (m_rgpButtons[ButtonMaximize])
    {
        hr = m_rgpButtons[ButtonMaximize]->SetVisualStates(
            pFrame->m_rgCaptionStrip[0],
            (style & CTLW_STYLE_MAXIMIZED) ? glyphs.m_rgGlyph[4] : glyphs.m_rgGlyph[2], pFrame->m_pGlow);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x8C6);
            return hr;
        }
    }
    if (m_rgpButtons[ButtonClose])
    {
        // A close button alone has its own background.
        UINT others = CTLW_STYLE_MINEXISTS | CTLW_STYLE_MAXEXISTS | CTLW_STYLE_HELPEXISTS;
        hr = m_rgpButtons[ButtonClose]->SetVisualStates(
            (style & others) ? pFrame->m_rgCaptionStrip[2] : pFrame->m_rgCaptionStrip[3], glyphs.m_rgGlyph[0],
            pFrame->m_pGlowClose);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x8D2);
            return hr;
        }
        if (m_pWindowData->m_flags0 & WD0_GHOST)
            m_rgpButtons[ButtonClose]->SetGhost();
    }
    if (m_rgpButtons[ButtonHelp])
    {
        hr = m_rgpButtons[ButtonHelp]->SetVisualStates(pFrame->m_rgCaptionStrip[1], glyphs.m_rgGlyph[1],
                                                        pFrame->m_pGlow);
        if (FAILED(hr))
            MilTrace(hr, 0x8E0);
        else
            m_rgpButtons[ButtonHelp]->SetReverseRTLMirror(
                (m_pWindowData->m_dwThemeAttributes & WTNCA_NOMIRRORHELP) != 0);
    }
    return hr;
}

// 0x7FF72FA56F8 CTopLevelWindow::EnsureNonClientAreaButton
// Creates or removes the button the style asks for; an existing one only gets its enabled state.
HRESULT CTopLevelWindow::EnsureNonClientAreaButton(ButtonType type)
{
    HRESULT hr = S_OK;
    const ButtonInfo &info = c_rgButtonInfo[type];
    CButton *&pButton = m_rgpButtons[type];

    if (m_dwStyle & info.styleExists)
    {
        if (!pButton)
        {
            CButton *pNew = HeapNew<CButton>();
            if (!pNew)
            {
                hr = E_OUTOFMEMORY;
                MilTrace(hr, 0x15);
            }
            else
            {
                hr = pNew->Initialize(GetChannel());
                if (FAILED(hr))
                    MilTrace(hr, 0x15);
                else
                    pButton = pNew, pNew = nullptr;
                ReleaseInterface(pNew);
            }
            if (FAILED(hr))
            {
                MilTrace(hr, 0x908);
                return hr;
            }

            hr = m_pRootMesh->AddChild(pButton, true);
            if (FAILED(hr))
            {
                MilTrace(hr, 0x90A);
                return hr;
            }
            pButton->m_hitTestTag = info.hitTest;
        }
        pButton->SetEnabled((m_dwStyle & info.styleEnabled) != 0);
    }
    else if (pButton)
    {
        hr = m_pRootMesh->RemoveChild(pButton);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x915);
            return hr;
        }
        ReleaseInterface(pButton);
    }
    return hr;
}

// 0x7FF72FA57A8 CTopLevelWindow::UpdateWindowVisuals
// Creates, removes and refills everything the style decides: the 27 frame parts (in mesh order, the shadows only
// with drop shadows on), their opacities, the edges hidden under a sheet of glass, the buttons, the icon, the
// caption text and the client area.
HRESULT CTopLevelWindow::UpdateWindowVisuals()
{
    HRESULT hr;
    WindowFrame *pFrame = ChooseWindowFrame(m_dwStyle, false);
    bool fFrame = (m_dwStyle & CTLW_STYLE_FRAMES) != 0;
    bool fRTL = (m_dwStyle & CTLW_STYLE_RTL) != 0;
    m_pContentVisual->SetRTLMirror(fRTL);
    m_pNCRoot->SetRTLMirror(fRTL);

    CMeshImage *pPrevious = nullptr;
    for (UINT i = 0; i < c_cNonClientParts; i++)
    {
        CMeshImage *&pPart = m_rgpParts[i];
        if (fFrame)
        {
            if (!pPart)
            {
                hr = CMeshImage::Create(GetChannel(), &pPart);
                if (FAILED(hr))
                {
                    MilTrace(hr, 1798);
                    return hr;
                }
                hr = m_pRootMesh->InsertAfterMeshImage(pPart, pPrevious);
                if (FAILED(hr))
                {
                    MilTrace(hr, 1804);
                    return hr;
                }
            }
            CBitmapSource *pBitmap = pFrame ? GetWindowFramePart(pFrame, i) : nullptr;
            pPart->SetBitmapSource(pBitmap);
            if (i < PartShadowLeft || i > PartShadowBottom || Desk()->m_fDropShadow)
            {
                SIZE size = {};
                if (pBitmap)
                {
                    size.cx = pBitmap->m_cx;
                    size.cy = pBitmap->m_cy;
                }
                pPart->SetSize(size);
                pPrevious = pPart;
            }
            else
            {
                pPart->DisconnectFromParent();
                ReleaseInterface(pPart);
            }
        }
        else if (pPart)
        {
            pPart->DisconnectFromParent();
            ReleaseInterface(pPart);
        }
    }

    bool fSheet = IsSheetOfGlass();
    if (pFrame)
    {
        if (m_rgpParts[PartEnvironmentMap])
        {
            m_rgpParts[PartEnvironmentMap]->SetOpacity(
                Desk()->GetAdjustedEnvironmentMapOpacity(pFrame->m_envMapOpacity));
        }
        if (m_pEnvMapImage)
            UpdateEnvironmentMapVisuals(m_pEnvMapImage, true);
        if (m_rgpParts[PartHighlightLeft])
            m_rgpParts[PartHighlightLeft]->SetOpacity(pFrame->m_highlightOpacity);
        if (m_rgpParts[PartHighlightRight])
            m_rgpParts[PartHighlightRight]->SetOpacity(pFrame->m_highlightOpacityRight);
        if (m_rgpParts[PartHighlightRectLeft])
            m_rgpParts[PartHighlightRectLeft]->SetOpacity(pFrame->m_highlightOpacity);
        if (m_rgpParts[PartHighlightRectRight])
            m_rgpParts[PartHighlightRectRight]->SetOpacity(pFrame->m_highlightOpacityRight);
        if (m_rgpParts[PartSideHighlightLeft])
            m_rgpParts[PartSideHighlightLeft]->SetOpacity(fSheet ? 0.0f : pFrame->m_sideHighlightOpacity);
        if (m_rgpParts[PartSideHighlightRight])
            m_rgpParts[PartSideHighlightRight]->SetOpacity(fSheet ? 0.0f : pFrame->m_sideHighlightOpacity);
    }

    if (fFrame)
    {
        // Under a sheet of glass the grids lose their inner edges (the ones facing the client area).
        static const UINT c_rgSheetHidden[8] =
        {
            MeshHiddenMargins::Right | MeshHiddenMargins::Bottom,   // top-left
            MeshHiddenMargins::Bottom,                              // top
            MeshHiddenMargins::Left | MeshHiddenMargins::Bottom,    // top-right
            MeshHiddenMargins::Right,                               // left
            MeshHiddenMargins::Left,                                // right
            MeshHiddenMargins::Right | MeshHiddenMargins::Top,      // bottom-left
            MeshHiddenMargins::Top,                                 // bottom
            MeshHiddenMargins::Left | MeshHiddenMargins::Top,       // bottom-right
        };
        for (UINT i = 0; i < 8; i++)
        {
            UINT hidden = fSheet ? c_rgSheetHidden[i] : MeshHiddenMargins::None;
            m_rgpParts[PartTopLeft + i]->SetHiddenMargins(hidden);
            m_rgpParts[PartBorderTopLeft + i]->SetHiddenMargins(hidden);
        }
    }

    hr = UpdateButtonVisuals(pFrame);
    if (FAILED(hr))
    {
        MilTrace(hr, 1940);
        return hr;
    }

    if (m_dwStyle & (CTLW_STYLE_ICON | CTLW_STYLE_SYSMENU))
    {
        if (!m_pIconImage)
        {
            hr = CImage::Create(GetChannel(), &m_pIconImage);
            if (FAILED(hr))
            {
                MilTrace(hr, 1946);
                return hr;
            }
            hr = m_pContentVisual->InsertChildAfter(m_pIconImage, m_pRootMesh);
            if (FAILED(hr))
            {
                MilTrace(hr, 1947);
                return hr;
            }
            SetDirtyFlags(CTLW_DIRTY_ICON);
        }
        m_pIconImage->m_hitTestTag = (m_dwStyle & CTLW_STYLE_SYSMENU) ? HTSYSMENU : HTCAPTION;
        m_pIconImage->SetRTLMirror(fRTL);
    }
    else if (m_pIconImage)
    {
        CVisual *pParent = m_pIconImage->GetParent();
        if (pParent)
        {
            hr = pParent->RemoveChild(m_pIconImage);
            if (FAILED(hr))
            {
                MilTrace(hr, 1962);
                return hr;
            }
            SetDirtyFlags(CTLW_DIRTY_NCLAYOUT);
        }
        ReleaseInterface(m_pIconImage);
    }

    if (m_dwStyle & CTLW_STYLE_CAPTIONTEXT)
    {
        if (!m_pTitleText)
        {
            CText *pText = HeapNew<CText>();
            if (!pText)
            {
                hr = E_OUTOFMEMORY;
                MilTrace(hr, 0x15);
            }
            else
            {
                hr = pText->Initialize(GetChannel(), false);
                if (FAILED(hr))
                    MilTrace(hr, 0x15);
                else
                    m_pTitleText = pText, pText = nullptr;
                ReleaseInterface(pText);
            }
            if (FAILED(hr))
            {
                MilTrace(hr, 0x7B7);
                return hr;
            }
            m_pTitleText->SetTopLevelWindow(this);
            hr = m_pRootMesh->InsertChildAfter(m_pTitleText, nullptr);
            if (FAILED(hr))
            {
                MilTrace(hr, 1979);
                return hr;
            }
            SetDirtyFlags(CTLW_DIRTY_TITLE);
        }
        if (pFrame)
        {
            m_pTitleText->SetColor(pFrame->m_crCaptionText);
            m_pTitleText->SetGlowImage(pFrame->m_pCaptionGlow);
            m_pTitleText->SetGlowOpacity(pFrame->m_captionGlowOpacity);
        }
        m_pTitleText->SetFont(FrameMetrics::NonClient(m_pWindowData->m_dpi.dpiFrame).lfCaptionFont);
        m_pTitleText->SetRTLMirror(fRTL);
        m_pTitleText->SetRTLReading((m_dwStyle & CTLW_STYLE_RTLREADING) != 0);
        m_pTitleText->SetReverseAlignment((m_dwStyle & CTLW_STYLE_RIGHTALIGN) != 0);
    }
    else if (m_pTitleText)
    {
        hr = m_pRootMesh->RemoveChild(m_pTitleText);
        if (FAILED(hr))
        {
            MilTrace(hr, 2000);
            return hr;
        }
        ReleaseInterface(m_pTitleText);
    }

    hr = EnsureClientAreaNode();
    if (FAILED(hr))
        MilTrace(hr, 2048);
    return hr;
}

// 0x7FF72FA5AC8 CTopLevelWindow::UpdateNCAreaPositionsAndSizes
// Lays out the caption from the right (buttons, right to left) and the left (icon, then the text up to the
// buttons), then pins the frame parts.
HRESULT CTopLevelWindow::UpdateNCAreaPositionsAndSizes()
{
    if (m_pClientArea)
    {
        m_pNCRoot->SetInsetFromParentLeft(m_marClient.cxLeftWidth);
        m_pNCRoot->SetInsetFromParentTop(m_marClient.cyTopHeight);
        m_pNCRoot->SetInsetFromParentRight(m_marClient.cxRightWidth);
        m_pNCRoot->SetInsetFromParentBottom(m_marClient.cyBottomHeight);
        if (m_pClientBlurCanvas)
            m_pClientBlurCanvas->SetInsetFromParent(m_pNCRoot->m_insetFromParent);
    }

    int cxRightBorder = m_marClient.cxRightWidth;
    if (cxRightBorder <= 0)
        cxRightBorder = m_pWindowData->m_nBorderThicknessScaled;
    int left = m_marClient.cxLeftWidth;
    bool fClip = (m_flags & CTLW_MAXIMIZEDCLIP) != 0;
    const MARGINS &edge = fClip ? m_marClip : m_marOutside;
    int right = edge.cxRightWidth + 2;
    if (cxRightBorder - 2 > right)
        right = cxRightBorder - 2;

    bool fToolFrame = (m_dwStyle & CTLW_STYLE_TOOLFRAME) == CTLW_STYLE_TOOLFRAME;
    const UINT dpiFrame = m_pWindowData->m_dpi.dpiFrame;
    int cyButton;
    if (fToolFrame)
    {
        cyButton = FrameMetrics::NonClient(dpiFrame).iSmCaptionHeight;
    }
    else
    {
        int cyMax = ScaleCaptionHeight(c_flButtonHeightScale, dpiFrame);
        cyButton = m_marGlass.cyTopHeight - edge.cyTopHeight;
        if (cyMax < cyButton)
            cyButton = cyMax;
        if (cyButton < 0)
            cyButton = 0;
    }

    int top = edge.cyTopHeight;
    if (fToolFrame)
    {
        if (m_marClient.cyTopHeight - cyButton - 4 > top)
            top = m_marClient.cyTopHeight - cyButton - 4;
    }
    else if (fClip && m_marClip.cyTopHeight > m_marOutside.cyTopHeight)
    {
        top--;
    }
    else
    {
        top++;
    }

    HRESULT hr = UpdateNCAreaButton(ButtonClose, cyButton, top, &right);
    if (FAILED(hr))
    {
        MilTrace(hr, 0xB4D);
        return hr;
    }
    hr = UpdateNCAreaButton(ButtonMaximize, cyButton, top, &right);
    if (FAILED(hr))
    {
        MilTrace(hr, 0xB4E);
        return hr;
    }
    hr = UpdateNCAreaButton(ButtonMinimize, cyButton, top, &right);
    if (FAILED(hr))
    {
        MilTrace(hr, 0xB4F);
        return hr;
    }
    hr = UpdateNCAreaButton(ButtonHelp, cyButton, top, &right);
    if (FAILED(hr))
    {
        MilTrace(hr, 0xB50);
        return hr;
    }

    if (m_pIconImage)
    {
        SIZE size = {};
        if (m_pWindowData->m_qwIconA || !(m_dwStyle & CTLW_STYLE_ICON))
        {
            size.cx = FrameMetrics::SystemMetric(SM_CXSMICON, dpiFrame);
            size.cy = FrameMetrics::SystemMetric(SM_CYSMICON, dpiFrame);
        }
        hr = m_pIconImage->SetSize(&size);
        if (FAILED(hr))
        {
            MilTrace(hr, 0xB61);
            return hr;
        }
        m_pIconImage->SetInsetFromParentTop(edge.cyTopHeight +
                                            (m_marClient.cyTopHeight - m_pIconImage->m_size.cy - edge.cyTopHeight) / 2);
        m_pIconImage->SetInsetFromParentLeft(left);
        if (m_pIconImage->m_size.cx > 0)
            left += m_pIconImage->m_size.cx + 5;
    }

    if (m_pTitleText)
    {
        m_pTitleText->SetInsetFromParentTop(edge.cyTopHeight);
        m_pTitleText->SetInsetFromParentLeft(left);
        m_pTitleText->SetInsetFromParentRight(right);
        SIZE size = { m_pTitleText->m_size.cx, m_marClient.cyTopHeight - edge.cyTopHeight };
        hr = m_pTitleText->SetSize(&size);
        if (FAILED(hr))
        {
            MilTrace(hr, 0xBA4);
            return hr;
        }
        m_pTitleText->m_ptGlowInset.x = -edge.cxLeftWidth;
        m_pTitleText->m_ptGlowInset.y = -edge.cyTopHeight;
    }

    hr = UpdatePinnedParts();
    if (FAILED(hr))
        MilTrace(hr, 0xBAC);
    MitHitTest::MarkDirty(); // PORT10: refresh cached outer-strip caption button rects
    return hr;
}

// 0x7FF72FA5E14 CTopLevelWindow::UpdateNCAreaButton
// Tool windows have square buttons of the small caption height; the others are wider than the caption is high
// (close the widest) and as high as the caller computed. *pRight moves left past the button.
HRESULT CTopLevelWindow::UpdateNCAreaButton(ButtonType type, int cy, int top, int *pRight)
{
    HRESULT hr = S_OK;
    CButton *pButton = m_rgpButtons[type];
    if (!pButton)
        return hr;

    int cx;
    if ((m_dwStyle & CTLW_STYLE_TOOLFRAME) == CTLW_STYLE_TOOLFRAME)
    {
        cx = FrameMetrics::NonClient(m_pWindowData->m_dpi.dpiFrame).iSmCaptionHeight;
        cy = cx;
    }
    else
    {
        float factor;
        if (type == ButtonClose)
            factor = c_flCloseButtonWidth;
        else if ((type != ButtonMinimize || m_rgpButtons[ButtonHelp]) && type != ButtonHelp)
            factor = c_flMiddleButtonWidth;
        else
            factor = c_flEdgeButtonWidth;
        cx = ScaleCaptionHeight(factor, m_pWindowData->m_dpi.dpiFrame);
    }

    pButton->SetInsetFromParentTop(top);
    pButton->SetInsetFromParentRight(*pRight);
    SIZE size = { cx, cy };
    hr = pButton->SetSize(&size);
    if (FAILED(hr))
        MilTrace(hr, 0xBEA);
    else
        *pRight += pButton->m_size.cx;
    return hr;
}

// ---- Frame geometry -------------------------------------------------------------------------------------

// 0x7FF72FA8EBC CTopLevelWindow::GetActualWindowRect
// The window rectangle (at the origin with fOrigin) grown by the outside margins, or by the maximized clip margins
// when fUseClip is set and they apply.
RECT CTopLevelWindow::GetActualWindowRect(bool fOrigin, bool fUseClip) const
{
    RECT rc = m_pWindowData->m_rcVisual;
    if (fOrigin)
        OffsetRect(&rc, -rc.left, -rc.top);
    const MARGINS &margins = ((m_flags & CTLW_MAXIMIZEDCLIP) && fUseClip) ? m_marClip : m_marOutside;
    rc.left += margins.cxLeftWidth;
    rc.right -= margins.cxRightWidth;
    rc.top += margins.cyTopHeight;
    rc.bottom -= margins.cyBottomHeight;
    return rc;
}

// 0x7FF72FA9B78 CTopLevelWindow::GetWindowFramePart
// Without drop shadows a part's alternate bitmap (if it has one) is used.
CBitmapSource *CTopLevelWindow::GetWindowFramePart(WindowFrame *pFrame, UINT part)
{
    CBitmapSource *pBitmap = pFrame->m_parts[part][0];
    if (!Desk()->m_fDropShadow && pFrame->m_parts[part][1])
        pBitmap = pFrame->m_parts[part][1];
    return pBitmap;
}

// 0x7FF72FAA330 CTopLevelWindow::UpdateNCAreaHighlightGeometry
// The frame ring: the rounded window outline one pixel inside the outside margins, minus the client area
// (slightly rounded) unless the whole window is glass. The caller owns *phrgn.
HRESULT CTopLevelWindow::UpdateNCAreaHighlightGeometry(HRGN *phrgn)
{
    HRESULT hr = S_OK;
    HRGN hrgnClient = nullptr;
    WindowFrame *pFrame = ChooseWindowFrame(m_dwStyle, true);

    int left = m_marOutside.cxLeftWidth + 1;
    int top = m_marOutside.cyTopHeight + 1;
    int right = m_size.cx - m_marOutside.cxRightWidth - 1;
    if (left > right)
        right = left;
    int bottom = m_size.cy - m_marOutside.cyBottomHeight - 1;
    if (top > bottom)
        bottom = top;
    HRGN hrgnRing = CreateRoundRectRgnClamped(left, top, right + 1, bottom + 1, 2 * pFrame->m_cornerHalf,
                                              2 * pFrame->m_cornerHalf);
    if (!hrgnRing)
    {
        hr = HrFromLastErrorCheckQuota();
        TRACE_GDI(hr, 0x12E8);
        goto Cleanup;
    }

    hr = ApplyMaximizedClip(hrgnRing);
    if (FAILED(hr))
    {
        TRACE_GDI(hr, 0x12EA);
        goto Cleanup;
    }

    if (!IsSheetOfGlass())
    {
        int clientLeft = m_marGlass.cxLeftWidth - 1;
        int clientTop = m_marGlass.cyTopHeight - 1;
        int clientRight = m_size.cx - m_marGlass.cxRightWidth + 1;
        if (clientLeft > clientRight)
            clientRight = clientLeft;
        int clientBottom = m_size.cy - m_marGlass.cyBottomHeight + 1;
        if (clientTop > clientBottom)
            clientBottom = clientTop;
        hrgnClient = CreateRoundRectRgnClamped(clientLeft, clientTop, clientRight + 1, clientBottom + 1, 2, 2);
        if (!hrgnClient)
        {
            hr = HrFromLastErrorCheckQuota();
            TRACE_GDI(hr, 0x12FD);
            goto Cleanup;
        }
        SetLastError(0);
        if (!CombineRgn(hrgnRing, hrgnRing, hrgnClient, RGN_DIFF))
        {
            hr = HrFromLastError();
            TRACE_GDI(hr, 0x12FF);
            goto Cleanup;
        }
    }
    *phrgn = hrgnRing;
    hrgnRing = nullptr;

Cleanup:
    if (hrgnClient)
        DeleteObject(hrgnClient);
    if (hrgnRing)
        DeleteObject(hrgnRing);
    if (hr == WGXERR_WIN32ERROR)
        hr = E_OUTOFMEMORY;
    return hr;
}

// 0x7FF72FAA5A4 CTopLevelWindow::ApplyMaximizedClip
// Cuts the part of a maximized window that hangs off its monitor out of the region.
HRESULT CTopLevelWindow::ApplyMaximizedClip(HRGN hrgn)
{
    HRESULT hr = S_OK;
    if (!(m_flags & CTLW_MAXIMIZEDCLIP))
        return hr;

    int right = m_size.cx - m_marClip.cxRightWidth;
    if (m_marClip.cxLeftWidth > right)
        right = m_marClip.cxLeftWidth;
    int bottom = m_size.cy - m_marClip.cyBottomHeight;
    if (m_marClip.cyTopHeight > bottom)
        bottom = m_marClip.cyTopHeight;
    HRGN hrgnClip = CreateRectRgnClamped(m_marClip.cxLeftWidth, m_marClip.cyTopHeight, right, bottom);
    if (!hrgnClip)
    {
        hr = HrFromLastErrorCheckQuota();
        MilTrace(hr, 0x124B);
    }
    else
    {
        SetLastError(0);
        if (!CombineRgn(hrgn, hrgn, hrgnClip, RGN_AND))
        {
            hr = HrFromLastError();
            MilTrace(hr, 0x124D);
        }
        DeleteObject(hrgnClip);
    }
    return hr;
}

// Part of UpdateNCAreaGeometry (inlined in the binary): one glass band, cut to hrgnOutline, or by the maximized
// clip when that is NULL, into *ppGeometry. lines: the trace lines of the three steps.
HRESULT CTopLevelWindow::CreateGlassBand(const RECT &rc, HRGN hrgnOutline, CResource **ppGeometry,
                                         const UINT lines[3])
{
    HRESULT hr;
    HRGN hrgnBand = CreateRectRgnClamped(rc.left, rc.top, rc.right, rc.bottom);
    if (!hrgnBand)
    {
        hr = HrFromLastErrorCheckQuota();
        TRACE_GDI(hr, lines[0]);
        return hr;
    }
    if (hrgnOutline)
    {
        SetLastError(0);
        hr = CombineRgn(hrgnBand, hrgnBand, hrgnOutline, RGN_AND) ? S_OK : HrFromLastError();
    }
    else
    {
        hr = ApplyMaximizedClip(hrgnBand);
    }
    if (FAILED(hr))
    {
        TRACE_GDI(hr, lines[1]);
    }
    else
    {
        hr = ResourceHelper::CreateGeometryFromHRGN(hrgnBand, ppGeometry);
        if (FAILED(hr))
            TRACE_GDI(hr, lines[2]);
    }
    DeleteObject(hrgnBand);
    return hr;
}

// 0x7FF72FAA610 CTopLevelWindow::UpdateNCAreaGeometry
// The four glass bands around the client area, in the coordinates of the rectangle grown by the outside margins:
// the top and bottom bands span the width and follow the rounded outline, the side bands fill the height between
// them.
HRESULT CTopLevelWindow::UpdateNCAreaGeometry()
{
    HRESULT hr = S_OK;
    WindowFrame *pFrame = ChooseWindowFrame(m_dwStyle, true);
    RECT rc = GetActualWindowRect(true, false);

    int yTop = rc.top + m_marGlass.cyTopHeight - m_marOutside.cyTopHeight;
    int xLeft = rc.left + m_marGlass.cxLeftWidth - m_marOutside.cxLeftWidth;
    int xRight = rc.right - (m_marGlass.cxRightWidth - m_marOutside.cxRightWidth);
    int yBottom = rc.bottom - (m_marGlass.cyBottomHeight - m_marOutside.cyBottomHeight);
    int ySidesBottom = yTop > yBottom ? yTop : yBottom;
    int yBottomBand = yBottom < 0 ? 0 : yBottom;

    HRGN hrgnOutline = CreateRoundRectRgnClamped(rc.left, rc.top, rc.right + 1, rc.bottom + 1,
                                                 2 * pFrame->m_cornerHalf, 2 * pFrame->m_cornerHalf);
    if (!hrgnOutline)
    {
        hr = HrFromLastErrorCheckQuota();
        TRACE_GDI(hr, 0x128C);
        goto Cleanup;
    }
    hr = ApplyMaximizedClip(hrgnOutline);
    if (FAILED(hr))
    {
        TRACE_GDI(hr, 0x128E);
        goto Cleanup;
    }

    {
        // The top and bottom bands are cut to the outline, the side bands only by the maximized clip. The lines
        // are the original's trace lines for the region, the cut and the geometry.
        struct Band
        {
            RECT rc;
            bool fOutline;
            UINT geometry;      // m_rgpGlassGeom index
            UINT lines[3];
        };
        const Band bands[4] =
        {
            { { rc.left, rc.top, rc.right, yTop }, true, 0, { 0x1293, 4756, 4758 } },
            { { rc.left, yBottomBand, rc.right, rc.bottom }, true, 3, { 0x129D, 4766, 4768 } },
            { { rc.left, yTop, xLeft, ySidesBottom }, false, 1, { 0x12A8, 4777, 4778 } },
            { { xRight, yTop, rc.right, ySidesBottom }, false, 2, { 0x12AE, 4783, 4784 } },
        };
        for (UINT i = 0; i < ARRAYSIZE(bands) && SUCCEEDED(hr); i++)
        {
            hr = CreateGlassBand(bands[i].rc, bands[i].fOutline ? hrgnOutline : nullptr,
                                 &m_rgpGlassGeom[bands[i].geometry], bands[i].lines);
        }
    }

Cleanup:
    if (hrgnOutline)
        DeleteObject(hrgnOutline);
    if (hr == WGXERR_WIN32ERROR)
        hr = E_OUTOFMEMORY;
    return hr;
}

// ---- Layout, client area and input ----------------------------------------------------------------------

// 0x7FF72FAFBB0 CTopLevelWindow::UpdateLayout
// The content visual always has the window's size.
HRESULT CTopLevelWindow::UpdateLayout()
{
    HRESULT hr = m_pContentVisual->SetSize(&m_size);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x11B7);
        return hr;
    }
    hr = CVisual::UpdateLayout();
    if (FAILED(hr))
        MilTrace(hr, 0x11B9);
    return hr;
}

// 0x7FF72FAFED4 CTopLevelWindow::UpdateClientAreaBounds
HRESULT CTopLevelWindow::UpdateClientAreaBounds()
{
    HRESULT hr = EnsureClientAreaNode();
    if (FAILED(hr))
    {
        MilTrace(hr, 0x145A);
        return hr;
    }
    if (m_pClientArea)
    {
        MILCMD_WINDOWNODE_SETBOUNDS cmd = {};
        cmd.Type = MilCmdWindowNodeSetBounds;
        cmd.rcWindow = m_pWindowData->m_rcWindow;
        cmd.rcClient = m_pWindowData->m_rcClient;
        cmd.rcContent = m_pWindowData->m_rcContent;
        hr = m_pClientArea->GetVisualResource()->Send(&cmd, sizeof(cmd));
        if (FAILED(hr))
            MilTrace(hr, 0x1469);
    }
    return hr;
}

// 0x7FF72FAFFA4 CTopLevelWindow::UpdateClientBlur
// DwmEnableBlurBehindWindow: a canvas above the frame glass, inset like the client area, drawing glass in the
// blur region (or the client area minus the frame's glass margins), clipped to the clip region the window set.
// The environment map image is clipped to the same geometry. The instruction is rebuilt only when the canvas
// has none (OnBlurBehindUpdated clears it).
HRESULT CTopLevelWindow::UpdateClientBlur()
{
    HRESULT hr = S_OK;
    CResource *pBlurGeometry = nullptr;
    CResource *pGeometry = nullptr;
    CDrawGlassInstruction *pInstruction = nullptr;
    const CWindowData *pwd = m_pWindowData;

    if (!(pwd->m_flags1 & WD1_BLURBEHIND))
    {
        if (m_pClientBlurCanvas)
        {
            hr = m_pClientBlurCanvas->ClearInstructions();
            if (FAILED(hr))
            {
                MilTrace(hr, 0xD8E);
                return hr;
            }
        }
        if (m_pEnvMapImage)
        {
            hr = m_pEnvMapImage->SetIsVisible(false);
            if (FAILED(hr))
                MilTrace(hr, 0xD93);
        }
        return hr;
    }

    if (pwd->m_pClipResource)
    {
        ReleaseInterface(m_pClientBlurGeom);
    }
    else
    {
        int cxWindow = pwd->m_rcWindow.right - pwd->m_rcWindow.left;
        int cyWindow = pwd->m_rcWindow.bottom - pwd->m_rcWindow.top;
        if (cxWindow < 0)
            cxWindow = 0;
        if (cyWindow < 0)
            cyWindow = 0;
        int x = pwd->m_margGlassRaw.cxLeftWidth;
        int y = pwd->m_margGlassRaw.cyTopHeight;
        int cx = cxWindow - pwd->m_margClientRaw.cxRightWidth - pwd->m_margClientRaw.cxLeftWidth -
                 pwd->m_margGlassRaw.cxRightWidth - x;
        int cy = cyWindow - pwd->m_margClientRaw.cyBottomHeight - pwd->m_margClientRaw.cyTopHeight -
                 pwd->m_margGlassRaw.cyBottomHeight - y;
        if (cy < 0)
            cy = 0;
        if (cx < 0)
            cx = 0;
        hr = ResourceHelper::CreateRectangleGeometry(x, y, cx, cy, &m_pClientBlurGeom);
        if (FAILED(hr))
        {
            MilTrace(hr, 0xD2E);
            return hr;
        }
    }

    if (!m_pClientBlurCanvas)
    {
        hr = CCanvas::Create(GetChannel(), &m_pClientBlurCanvas);
        if (FAILED(hr))
        {
            MilTrace(hr, 0xD3B);
            return hr;
        }
        // PORT10: above the accent canvas too, when there is no frame glass (docs/accent-plan.md).
        hr = m_pContentVisual->InsertChildAfter(m_pClientBlurCanvas, m_pBlurCanvas ? m_pBlurCanvas : m_pAccentCanvas);
        if (FAILED(hr))
        {
            MilTrace(hr, 0xD3D);
            return hr;
        }
        if (m_pNCRoot)
            m_pClientBlurCanvas->SetInsetFromParent(m_pNCRoot->m_insetFromParent);
        if (!m_pEnvMapImage)
        {
            hr = CImage::Create(GetChannel(), &m_pEnvMapImage);
            if (FAILED(hr))
            {
                MilTrace(hr, 0xD49);
                return hr;
            }
            MARGINS fill = {};
            m_pEnvMapImage->SetInsetFromParent(fill);
            UpdateEnvironmentMapVisuals(m_pEnvMapImage, true);
        }
        hr = m_pClientBlurCanvas->AddChild(m_pEnvMapImage, true);
        if (FAILED(hr))
        {
            MilTrace(hr, 0xD51);
            return hr;
        }
        UpdateWindowScale();
    }

    if (m_pClientBlurCanvas->m_instructions.GetCount() == 0)
    {
        CResource *pClip = pwd->m_pClipResource ? pwd->m_pClipResource : m_pClientBlurGeom;
        HRGN hrgnBlur = nullptr;
        hr = pwd->m_pWindow->GetBlurBehindGeometry(&hrgnBlur);
        if (FAILED(hr))
        {
            MilTrace(hr, 0xD5F);
            return hr;
        }
        if (hrgnBlur)
        {
            hr = ResourceHelper::CreateGeometryFromHRGN(hrgnBlur, &pBlurGeometry);
            if (FAILED(hr))
            {
                MilTrace(hr, 0xD64);
                goto Cleanup;
            }
            hr = ResourceHelper::CreateCombinedGeometry(pBlurGeometry, pClip, MilCombineMode::Intersect, &pGeometry);
            if (FAILED(hr))
            {
                MilTrace(hr, 0xD70);
                goto Cleanup;
            }
        }
        else
        {
            pGeometry = pClip;
            if (pGeometry)
                pGeometry->AddRef();
        }

        hr = UpdateColorizationColor();
        if (FAILED(hr))
        {
            MilTrace(hr, 0xD77);
            goto Cleanup;
        }
        hr = CDrawGlassInstruction::Create(pGeometry, nullptr, nullptr, nullptr, m_pGlassColorRes, &pInstruction);
        if (FAILED(hr))
        {
            MilTrace(hr, 0xD7F);
            goto Cleanup;
        }
        hr = m_pClientBlurCanvas->AddInstruction(pInstruction);
        if (FAILED(hr))
        {
            MilTrace(hr, 3457);
            goto Cleanup;
        }
        hr = m_pEnvMapImage->SetGeometry(pGeometry);
        if (FAILED(hr))
        {
            MilTrace(hr, 3462);
            goto Cleanup;
        }
        hr = m_pEnvMapImage->SetIsVisible(true);
        if (FAILED(hr))
            MilTrace(hr, 3463);
    }

Cleanup:
    ReleaseInterface(pBlurGeometry);
    ReleaseInterface(pGeometry);
    ReleaseInterface(pInstruction);
    return hr;
}

// 0x7FF72FB0020 CTopLevelWindow::OnBlurBehindUpdated
void CTopLevelWindow::OnBlurBehindUpdated()
{
    if (m_pClientBlurCanvas)
        m_pClientBlurCanvas->ClearInstructions();
    SetDirtyFlags(CTLW_DIRTY_CLIENTBLUR);
}

// PORT10: UpdateAccent's fill with flag 4 (10240 udwm CAccent::_UpdateSolidFill 0x180035910): one rectangle per monitor
// (EnumDisplayMonitors, where 10240 walks its desktop manager's list), in window pixels, drawn with the accent's brush.
// With fSkipOrigin the monitor at (0, 0) is left out (flag 8).
struct AccentMonitorFills
{
    CCanvas *pCanvas;
    CResource *pBrush;
    const CWindowData *pWindowData;
    bool fSkipOrigin;
    HRESULT hr;
};

static BOOL CALLBACK AddAccentMonitorFill(HMONITOR, HDC, RECT *prcMonitor, LPARAM lParam)
{
    AccentMonitorFills *pFills = (AccentMonitorFills *)lParam;
    if (pFills->fSkipOrigin && prcMonitor->left == 0 && prcMonitor->top == 0)
        return TRUE;

    CResource *pGeometry = nullptr;
    CDrawGeometryInstruction *pFill = nullptr;
    const CWindowData *pwd = pFills->pWindowData;
    const float sx = pwd->m_scaleXAligned, sy = pwd->m_scaleYAligned;
    HRESULT hr = ResourceHelper::CreateRectangleGeometry(
        RoundToInt((float)(prcMonitor->left - pwd->m_rcVisual.left) / sx),
        RoundToInt((float)(prcMonitor->top - pwd->m_rcVisual.top) / sy),
        (int)ceilf((float)(prcMonitor->right - prcMonitor->left) / sx),
        (int)ceilf((float)(prcMonitor->bottom - prcMonitor->top) / sy), &pGeometry);
    if (SUCCEEDED(hr))
        hr = CDrawGeometryInstruction::Create(pFills->pBrush, pGeometry, &pFill);
    if (SUCCEEDED(hr))
        hr = pFills->pCanvas->AddInstruction(pFill);
    ReleaseInterface(pFill);
    ReleaseInterface(pGeometry);
    pFills->hr = hr;
    return SUCCEEDED(hr);
}

static HRESULT AddAccentMonitorFills(CCanvas *pCanvas, CResource *pBrush, const CWindowData *pWindowData,
                                     bool fSkipOrigin)
{
    AccentMonitorFills fills = { pCanvas, pBrush, pWindowData, fSkipOrigin, S_OK };
    EnumDisplayMonitors(nullptr, nullptr, AddAccentMonitorFill, (LPARAM)&fills);
    return fills.hr;
}

// PORT10: UpdateAccent without an accent: the canvas leaves the tree, with everything in it.
HRESULT CTopLevelWindow::RemoveAccent()
{
    if (!m_pAccentCanvas)
        return S_OK;
    HRESULT hr = m_pContentVisual->RemoveChild(m_pAccentCanvas);
    if (FAILED(hr))
        MilTrace(hr, 40044);
    RemoveAccentShadows();
    ReleaseAccentResources();
    ReleaseInterface(m_pAccentEnvMapImage);
    ReleaseInterface(m_pAccentCanvas);
    return hr;
}

// PORT10: UpdateAccent's canvas, empty: made at the bottom of the content visual, or cleared.
HRESULT CTopLevelWindow::EnsureAccentCanvas()
{
    if (m_pAccentCanvas)
    {
        HRESULT hr = m_pAccentCanvas->ClearInstructions();
        if (FAILED(hr))
            MilTrace(hr, 40047);
        return hr;
    }

    CCanvas *pCanvas = nullptr;
    HRESULT hr = CCanvas::Create(GetChannel(), &pCanvas);
    if (FAILED(hr))
    {
        MilTrace(hr, 40045);
        return hr;
    }
    hr = m_pContentVisual->InsertChildAfter(pCanvas, nullptr);     // the bottom
    if (FAILED(hr))
    {
        MilTrace(hr, 40046);
        pCanvas->Release();
        return hr;
    }
    m_pAccentCanvas = pCanvas;
    MARGINS fill = {};
    m_pAccentCanvas->SetInsetFromParent(fill);
    UpdateWindowScale();
    return hr;
}

// PORT10: what UpdateAccent's accent covers: the window region with flag 0x10, or the window rectangle, limited to the
// blur rectangle.
HRESULT CTopLevelWindow::CreateAccentGeometry(CResource **ppGeometry)
{
    const CWindowData *pwd = m_pWindowData;
    if ((pwd->m_accent.dwFlags & ACCENT_FLAG_CLIP) && pwd->m_pClipResource)
    {
        *ppGeometry = pwd->m_pClipResource;
        (*ppGeometry)->AddRef();
        return S_OK;
    }

    int cx = pwd->m_rcWindow.right - pwd->m_rcWindow.left;
    int cy = pwd->m_rcWindow.bottom - pwd->m_rcWindow.top;
    RECT rc = { 0, 0, cx > 0 ? cx : 0, cy > 0 ? cy : 0 };
    if (pwd->IsAccentClipped())     // the blur rectangle, here: the window region's case is above
        IntersectRect(&rc, &rc, &pwd->m_rcAccentBlur);
    HRESULT hr = ResourceHelper::CreateRectangleGeometry(rc.left, rc.top, rc.right - rc.left, rc.bottom - rc.top,
                                                         ppGeometry);
    if (FAILED(hr))
        MilTrace(hr, 40048);
    return hr;
}

// PORT10: the environment map over UpdateAccent's glass.
HRESULT CTopLevelWindow::ShowAccentEnvMap(CResource *pGeometry)
{
    HRESULT hr = S_OK;
    if (!m_pAccentEnvMapImage)
    {
        CImage *pImage = nullptr;
        hr = CImage::Create(GetChannel(), &pImage);
        if (FAILED(hr))
        {
            MilTrace(hr, 40053);
            return hr;
        }
        MARGINS fill = {};
        pImage->SetInsetFromParent(fill);
        hr = m_pAccentCanvas->AddChild(pImage, true);
        if (FAILED(hr))
        {
            MilTrace(hr, 40054);
            pImage->Release();
            return hr;
        }
        m_pAccentEnvMapImage = pImage;
    }
    UpdateEnvironmentMapVisuals(m_pAccentEnvMapImage, true);
    hr = m_pAccentEnvMapImage->SetGeometry(pGeometry);
    if (FAILED(hr))
        MilTrace(hr, 40055);
    return hr;
}

HRESULT CTopLevelWindow::RemoveAccentEnvMap()
{
    if (!m_pAccentEnvMapImage)
        return S_OK;
    HRESULT hr = m_pAccentCanvas->RemoveChild(m_pAccentEnvMapImage);
    if (FAILED(hr))
        MilTrace(hr, 40056);
    ReleaseInterface(m_pAccentEnvMapImage);
    return hr;
}

// PORT10: UpdateAccent's glass colorization (no reference): the window's own, or with flag 2 one of the accent's tint
// (0xAARRGGBB). parameters are the window's.
HRESULT CTopLevelWindow::GetAccentColorization(CGlassColorizationParameters parameters, DWORD argbTint,
                                               CGlassColorizationResources **ppColorization)
{
    HRESULT hr;
    const DWORD dwFlags = m_pWindowData->m_accent.dwFlags;
    if (dwFlags & ACCENT_FLAG_COLOR)
    {
        if (!m_pAccentColorRes)
        {
            hr = CGlassColorizationResources::Create(GetChannel(), &m_pAccentColorRes);
            if (FAILED(hr))
            {
                MilTrace(hr, 40049);
                return hr;
            }
        }
        // 0x800: 10240 draws the tint at opacity 0, over its blur. Here that is glass of the blur alone.
        BYTE alpha = (dwFlags & ACCENT_FLAG_NO_FILL) ? 0 : parameters.m_opaqueBlend ? 0xFF : (BYTE)(argbTint >> 24);
        parameters.m_color = ((DWORD)alpha << 24) | (argbTint & 0xFFFFFF);
        parameters.m_colorBalance = (UINT)(int)floorf((float)alpha / 255.0f * 100.0f + 0.5f);
        parameters.m_blurBalance = 100 - parameters.m_colorBalance;
        parameters.m_afterglowBalance = 0;
        hr = m_pAccentColorRes->Update(&parameters);
        *ppColorization = m_pAccentColorRes;
    }
    else
    {
        ReleaseInterface(m_pAccentColorRes);
        hr = UpdateColorizationColor();
        *ppColorization = m_pGlassColorRes;
    }
    if (FAILED(hr))
        MilTrace(hr, 40050);
    return hr;
}

// PORT10: UpdateAccent's states 3 and 4: glass, and in state 3 its environment map (19041's acrylic, 4, has none:
// docs/accent-plan.md section 9).
HRESULT CTopLevelWindow::DrawAccentGlass(CResource *pGeometry, const CGlassColorizationParameters &parameters,
                                         DWORD argbTint)
{
    ReleaseInterface(m_pAccentBrush);
    CGlassColorizationResources *pColorization = nullptr;
    HRESULT hr = GetAccentColorization(parameters, argbTint, &pColorization);
    if (FAILED(hr))
        return hr;

    CDrawGlassInstruction *pGlass = nullptr;
    hr = CDrawGlassInstruction::Create(pGeometry, nullptr, nullptr, nullptr, pColorization, &pGlass);
    if (FAILED(hr))
    {
        MilTrace(hr, 40051);
        return hr;
    }
    hr = m_pAccentCanvas->AddInstruction(pGlass);
    pGlass->Release();
    if (FAILED(hr))
    {
        MilTrace(hr, 40052);
        return hr;
    }
    return m_pWindowData->m_accent.dwState == ACCENT_STATE_GLASS ? ShowAccentEnvMap(pGeometry) : RemoveAccentEnvMap();
}

// PORT10: the brush of UpdateAccent's fill, in this colour (sRGB, straight alpha).
HRESULT CTopLevelWindow::UpdateAccentBrush(const float rgba[4])
{
    if (!m_pAccentBrush)
    {
        HRESULT hr = CResource::Create(TYPE_SOLIDCOLORBRUSH, GetChannel(), &m_pAccentBrush);
        if (FAILED(hr))
        {
            MilTrace(hr, 40057);
            return hr;
        }
    }
    MILCMD_SOLIDCOLORBRUSH cmd = {};
    cmd.Type = MilCmdSolidColorBrush;
    cmd.Opacity = 1.0;
    sRGBColorToscRGBColor(rgba, &cmd.Color.r);
    HRESULT hr = m_pAccentBrush->Send(&cmd, sizeof(cmd));
    if (FAILED(hr))
        MilTrace(hr, 40058);
    return hr;
}

// PORT10: UpdateAccent's states 1 and 2: a fill in the application's colour, or in state 2 without flag 2 in the glass
// colour.
HRESULT CTopLevelWindow::DrawAccentFill(CResource *pGeometry, const CGlassColorizationParameters &parameters,
                                        DWORD argbColor)
{
    const CWindowData *pwd = m_pWindowData;
    const ACCENT_POLICY &accent = pwd->m_accent;
    ReleaseInterface(m_pAccentColorRes);
    HRESULT hr = RemoveAccentEnvMap();
    if (accent.dwFlags & ACCENT_FLAG_NO_FILL)
    {
        ReleaseInterface(m_pAccentBrush);
        return hr;
    }

    const bool fGlassColor = accent.dwState == ACCENT_STATE_TRANSLUCENT && !(accent.dwFlags & ACCENT_FLAG_COLOR);
    float rgba[4];
    NormalizesRGBColor((const BYTE *)(fGlassColor ? &parameters.m_color : &argbColor), rgba);
    if (accent.dwState == ACCENT_STATE_OPAQUE || (fGlassColor && parameters.m_opaqueBlend))
        rgba[3] = 1.0f;
    hr = UpdateAccentBrush(rgba);
    if (FAILED(hr))
        return hr;

    // Flag 4 fills the monitors, unless a clip limits the accent: 10240 clips the monitor fills to it, which is the
    // clip's fill but where it reaches the monitor that flag 8 leaves out.
    if ((accent.dwFlags & ACCENT_FLAG_ALL_MONITORS) && !pwd->IsAccentClipped())
    {
        hr = AddAccentMonitorFills(m_pAccentCanvas, m_pAccentBrush, pwd,
                                   (accent.dwFlags & ACCENT_FLAG_SKIP_ORIGIN) != 0);
        if (FAILED(hr))
            MilTrace(hr, 40062);
        return hr;
    }

    CDrawGeometryInstruction *pFill = nullptr;
    hr = CDrawGeometryInstruction::Create(m_pAccentBrush, pGeometry, &pFill);
    if (FAILED(hr))
    {
        MilTrace(hr, 40059);
        return hr;
    }
    hr = m_pAccentCanvas->AddInstruction(pFill);
    if (FAILED(hr))
        MilTrace(hr, 40060);
    pFill->Release();
    return hr;
}

// PORT10: not in the original (10240 udwm 0x1800218B0 CTopLevelWindow::UpdateAccent, 0x180036BAC
// CAccent::UpdateAccentPolicy; docs/accent-plan.md decision 1). A window with an accent (states 1 to 3) has a canvas at
// the bottom of its content visual, under the frame glass and the client blur. It covers the window rectangle, or the
// window region with flag 0x10, in window pixels (the canvas has the window's scale). Without 0x10, the rectangle of
// DwmpUpdateAccentBlurRect limits it (10240's CAccent::UpdateAccentBlurRect 0x1800024C4 clips the accent to it: the
// taskbar thumbnails' window spans the screen, their glass only the thumbnails).
// - State 1: the colour, opaque.
// - State 2: the colour at its alpha. Without flag 2, Windows 7's effective glass colour for the window's activation
//   state instead, whatever the application's colour.
// - State 3: Windows 7 glass with the environment map, as the client blur draws it, in the user's colorization. With
//   flag 2 the tint is the glass colour, in a colorization of the accent's own: its alpha is the colour balance, the
//   rest is blur, and there is no afterglow.
// With transparency off (ColorizationOpaqueBlend), state 2's glass colour and the tint are opaque, as all glass is then.
// Flags 4, 8 and 0x800 as 10240's CAccent::_UpdateSolidFill (0x180035910) reads them (decision 7): with 4, the fill of
// states 1 and 2 covers every monitor (with 8, all but the monitor at the origin); with 0x800 neither the fill nor the
// tint is drawn. The drop shadows (0x20 to 0x100) are UpdateAccentShadows'. Each update rebuilds the instructions.
// Without an accent the canvas leaves the tree.
HRESULT CTopLevelWindow::UpdateAccent()
{
    const CWindowData *pwd = m_pWindowData;
    if (!pwd->HasAccent())
        return RemoveAccent();

    HRESULT hr = EnsureAccentCanvas();
    if (FAILED(hr))
        return hr;
    CResource *pGeometry = nullptr;
    hr = CreateAccentGeometry(&pGeometry);
    if (FAILED(hr))
        return hr;

    WindowFrame *pFrame = ChooseWindowFrame(m_dwStyle, true);
    CGlassColorizationParameters parameters;
    Desk()->GetEffectiveGlassColorizationParameters((pwd->m_flags1 & WD1_BLURBEHIND_MAXIMIZED) != 0,
                                                    (m_dwStyle & CTLW_STYLE_MAXIMIZED) != 0, false,
                                                    pFrame->m_colorizationAlpha, &parameters);
    // The application's colour (0xAABBGGRR) as Windows 7's ARGB.
    const DWORD dwColor = pwd->m_accent.dwColor;
    const DWORD argb = (dwColor & 0xFF00FF00) | ((dwColor & 0xFF) << 16) | ((dwColor >> 16) & 0xFF);

    const DWORD dwState = pwd->m_accent.dwState;
    if (dwState == ACCENT_STATE_GLASS || dwState == ACCENT_STATE_ACRYLIC)
        hr = DrawAccentGlass(pGeometry, parameters, argb);
    else
        hr = DrawAccentFill(pGeometry, parameters, argb);
    pGeometry->Release();
    if (FAILED(hr))
        return hr;

    hr = UpdateAccentShadows();
    if (FAILED(hr))
        MilTrace(hr, 40063);
    return hr;
}

// PORT10: not in the original (10240 udwm CAccent::_EnsureBorderShadowAtlas 0x1800356FC, _UpdateBorderShadowParts
// 0x180035D50, _UpdateBorderShadowForAccent 0x1800361DC; docs/accent-plan.md decision 6). The accent's drop shadows:
// Windows 7's frame shadow parts of the inactive normal frame (10240 takes its own inactive frame's), one outside each
// edge whose flag is set, in a mesh visual at the bottom of the accent canvas. As on 10240 they need:
// - 0x20, 0x40 or 0x80 (0x100 alone draws none);
// - "Show shadows under windows" (SPI_GETDROPSHADOW);
// - no clip (the window region with flag 0x10, or the rectangle of DwmpUpdateAccentBlurRect): 10240 clips the whole
//   accent, shadows included, to it.
// They are laid out as UpdatePinnedParts lays out the frame's own, around the window rectangle: the left and right
// shadows along the window's height, the top and bottom ones across its width and both side shadows' widths, so they
// carry the corners, as 10240's top and bottom strips do.
HRESULT CTopLevelWindow::UpdateAccentShadows()
{
    static const DWORD c_rgFlags[4] = { ACCENT_FLAG_SHADOW_LEFT, ACCENT_FLAG_SHADOW_TOP, ACCENT_FLAG_SHADOW_RIGHT,
                                        ACCENT_FLAG_SHADOW_BOTTOM };
    static const NCAreaPart c_rgParts[4] = { PartShadowLeft, PartShadowTop, PartShadowRight, PartShadowBottom };
    const CWindowData *pwd = m_pWindowData;
    const DWORD flags = pwd->m_accent.dwFlags;
    WindowFrame *pFrame = s_rgpwfWindowFrames.GetCount() > 1 ? s_rgpwfWindowFrames[1] : nullptr;

    if (!(flags & (ACCENT_FLAG_SHADOW_LEFT | ACCENT_FLAG_SHADOW_TOP | ACCENT_FLAG_SHADOW_RIGHT)) ||
        !Desk()->m_fDropShadow || !pFrame || pwd->IsAccentClipped())
    {
        RemoveAccentShadows();
        return S_OK;
    }

    HRESULT hr = S_OK;
    if (!m_pAccentShadowMesh)
    {
        CMesh2DVisual *pMesh = nullptr;
        hr = CMesh2DVisual::Create(GetChannel(), &pMesh);
        if (FAILED(hr))
        {
            MilTrace(hr, 40064);
            return hr;
        }
        hr = m_pAccentCanvas->InsertChildAfter(pMesh, nullptr);     // the bottom
        if (FAILED(hr))
        {
            MilTrace(hr, 40065);
            pMesh->Release();
            return hr;
        }
        m_pAccentShadowMesh = pMesh;
        MARGINS fill = {};
        m_pAccentShadowMesh->SetInsetFromParent(fill);
    }

    // The shadow sizes, as the frame's m_partSizes: left, top, right, bottom.
    int sizes[4] = {};
    for (UINT i = 0; i < 4; i++)
    {
        const CBitmapSource *pBitmap = pFrame->m_parts[c_rgParts[i]][0];
        if (pBitmap)
            sizes[i] = (i == 0 || i == 2) ? pBitmap->m_cx : pBitmap->m_cy;
    }
    const int U = c_unset;
    const MARGINS layout[4] =
    {
        { -sizes[0], U, 0, 0 },                                 // left (cxLeft, cxRight, cyTop, cyBottom)
        { -sizes[0], -sizes[2], -sizes[1], U },                 // top
        { U, -sizes[2], 0, 0 },                                 // right
        { -sizes[0], -sizes[2], U, -sizes[3] },                 // bottom
    };

    for (UINT i = 0; i < 4; i++)
    {
        CBitmapSource *pBitmap = (flags & c_rgFlags[i]) ? pFrame->m_parts[c_rgParts[i]][0] : nullptr;
        CMeshImage *&pImage = m_rgpAccentShadows[i];
        if (!pBitmap)
        {
            if (pImage)
            {
                pImage->DisconnectFromParent();
                ReleaseInterface(pImage);
            }
            continue;
        }
        if (!pImage)
        {
            hr = CMeshImage::Create(GetChannel(), &pImage);
            if (FAILED(hr))
            {
                MilTrace(hr, 40066);
                return hr;
            }
            hr = m_pAccentShadowMesh->AddMeshImage(pImage);
            if (FAILED(hr))
            {
                MilTrace(hr, 40067);
                ReleaseInterface(pImage);
                return hr;
            }
        }
        pImage->SetBitmapSource(pBitmap);
        SIZE size = { pBitmap->m_cx, pBitmap->m_cy };
        pImage->SetSize(size);
        pImage->SetInsetFromParent(layout[i]);
    }
    // The sizes just set are the bitmaps'; the layout stretches each image along its edge again.
    m_pAccentShadowMesh->SetDirtyFlags(CMESH2DVISUAL_DIRTY_MESHLAYOUT);
    return hr;
}

// PORT10: not in the original. Takes the accent's drop shadows away (UpdateAccentShadows).
void CTopLevelWindow::RemoveAccentShadows()
{
    for (UINT i = 0; i < ARRAYSIZE(m_rgpAccentShadows); i++)
    {
        if (m_rgpAccentShadows[i])
        {
            m_rgpAccentShadows[i]->DisconnectFromParent();
            ReleaseInterface(m_rgpAccentShadows[i]);
        }
    }
    if (m_pAccentShadowMesh)
    {
        if (m_pAccentCanvas)
        {
            HRESULT hr = m_pAccentCanvas->RemoveChild(m_pAccentShadowMesh);
            if (FAILED(hr))
                MilTrace(hr, 40068);
        }
        ReleaseInterface(m_pAccentShadowMesh);
    }
}

// PORT10: not in the original. The accent's resources that are updated in place: the fill's brush and the tint's
// colorization. A clone keeps those it draws with, so the window lets them go to it (CloneVisualTree).
void CTopLevelWindow::ReleaseAccentResources()
{
    ReleaseInterface(m_pAccentBrush);
    ReleaseInterface(m_pAccentColorRes);
}

// PORT10: not in the original (10240 udwm CWindowList::AccentPolicyChange 0x18002B1D0 reaches UpdateAccent). The
// window's accent policy changed (CWindowData::m_accent).
void CTopLevelWindow::OnAccentPolicyUpdated()
{
    SetDirtyFlags(CTLW_DIRTY_ACCENT);
}

// PORT10: computes the window's hit-test rectangle inflated by negative outside/clip margins. In window pixels it is the
// geometry UpdateWindowRegion passes to SetWindowRgnEx (< 15063); in screen pixels (fScreen) the one MitHitTest uses
// (>= 15063). Returns true iff the inflated rectangle extends outside the window's.
bool CTopLevelWindow::ComputeInflatedWindowRect(bool fScreen, RECT *prc) const
{
    CWindowData *pwd = m_pWindowData;
    if (!pwd || !pwd->m_hwnd)
        return false;

    const MARGINS &margins = (m_flags & CTLW_MAXIMIZEDCLIP) ? m_marClip : m_marOutside;
    const RECT &rcWindow = fScreen ? pwd->m_rcVisual : pwd->m_rcWindow;
    RECT rc = rcWindow;
    float sx = fScreen ? 1.0f : pwd->m_scaleX;
    if (fabsf(sx) >= c_flTimelineEpsilon)
    {
        if (margins.cxLeftWidth < 0)
            rc.left += RoundToInt((float)margins.cxLeftWidth / sx);
        if (margins.cxRightWidth < 0)
            rc.right -= RoundToInt((float)margins.cxRightWidth / sx);
    }
    float sy = fScreen ? 1.0f : pwd->m_scaleY;
    if (fabsf(sy) >= c_flTimelineEpsilon)
    {
        if (margins.cyTopHeight < 0)
            rc.top += RoundToInt((float)margins.cyTopHeight / sy);
        if (margins.cyBottomHeight < 0)
            rc.bottom -= RoundToInt((float)margins.cyBottomHeight / sy);
    }

    *prc = rc;
    return !EqualRect(&rc, &rcWindow);
}

// 0x7FF72FB0098 CTopLevelWindow::UpdateWindowRegion
// When the frame extends outside the window (negative outside margins), the window region grows by that much so
// clicks on it reach the window. The margins are in visual (scaled) pixels; the region is in window pixels.
void CTopLevelWindow::UpdateWindowRegion()
{
    CWindowData *pwd = m_pWindowData;
    if (!pwd->m_hwnd)
        return;

    // PORT10: from build 15063 on, extended frame hit-testing uses win32kbase's native MIT callback
    // (platform/MitHitTest.cpp) instead of SetWindowRgnEx (19041 removed tagWND::hrgnNewFrame so
    // SetWindowRgnEx(..., TRUE) corrupts hrgnClip).
    if (Platform::GetOsBuild() >= Platform::c_build15063)
    {
        m_flags |= CTLW_REGION_NONE;
        MitHitTest::MarkDirty();
        return;
    }

    RECT rc = {};
    BOOL fSame = !ComputeInflatedWindowRect(false, &rc);
    if (!(m_flags & CTLW_REGION_NONE) || !fSame)
    {
        HRGN hrgn = fSame ? nullptr : CreateRectRgnIndirect(&rc);
        if (!SetWindowRgnEx(pwd->m_hwnd, hrgn, TRUE) && hrgn)
            DeleteObject(hrgn);
        m_flags = (m_flags & ~CTLW_REGION_NONE) | (fSame ? CTLW_REGION_NONE : 0);
    }
}

// 0x7FF72FB01D0 CTopLevelWindow::OnGDISurfaceChange
void CTopLevelWindow::OnGDISurfaceChange()
{
    SetDirtyFlags(CTLW_DIRTY_GDISURFACE);
}

// 0x7FF72FB01FC CTopLevelWindow::UpdateGDISurface
HRESULT CTopLevelWindow::UpdateGDISurface()
{
    HRESULT hr;
    MILCMD_WINDOWNODE_SETSPRITEIMAGE cmd = { MilCmdWindowNodeSetSpriteImage, 0, 0 };
    if (m_pClientArea)
    {
        cmd.hSpriteImage = m_pWindowData->m_pGdiSurface->GetHandle();
        hr = m_pClientArea->GetVisualResource()->Send(&cmd, sizeof(cmd));
        if (FAILED(hr))
            MilTrace(hr, 0x148A);
    }
    else
    {
        hr = E_OUTOFMEMORY;
        MilTrace(hr, 0x1483);
    }
    return hr;
}

// 0x7FF72FB0270 CTopLevelWindow::OnWindowSizeUpdated
HRESULT CTopLevelWindow::OnWindowSizeUpdated()
{
    const RECT &rc = m_pWindowData->m_rcVisual;
    SIZE size = { rc.right - rc.left, rc.bottom - rc.top };
    if (size.cx < 0)
        size.cx = 0;
    if (size.cy < 0)
        size.cy = 0;
    HRESULT hr = SetSize(&size);
    if (FAILED(hr))
        MilTrace(hr, 0x4E7);
    else
        NotifyMouseLeave();
    return hr;
}

// 0x7FF72FB03F4 CTopLevelWindow::OnOffsetUpdated
void CTopLevelWindow::OnOffsetUpdated()
{
    POINT pt = { m_pWindowData->m_rcVisual.left, m_pWindowData->m_rcVisual.top };
    SetOffset(&pt);
    NotifyMouseLeave();
}

// 0x7FF72FB0470 CTopLevelWindow::UpdateInputTransform
// Tells win32k how the window is scaled on screen so it can map input. The identity is sent once, then only when
// the scale differs from 1. Failures for a destroyed or inaccessible window are not errors.
HRESULT CTopLevelWindow::UpdateInputTransform()
{
    HRESULT hr = S_OK;
    CWindowData *pwd = m_pWindowData;
    if (!pwd->m_hwnd)
        return hr;

    bool fIdentity = IsUnitScale(pwd->m_scaleX) && IsUnitScale(pwd->m_scaleY);
    if ((m_flags & CTLW_INPUTTRANSFORM_IDENTITY) && fIdentity)
        return hr;

    D2DMatrix matrix;
    D2DMatrixScaling(&matrix, pwd->m_scaleX, pwd->m_scaleY, 1.0f);
    SetLastError(0);
    if (UpdateWindowTransform(pwd->m_hwnd, &matrix, TRUE))
    {
        m_flags = (m_flags & ~CTLW_INPUTTRANSFORM_IDENTITY) | (fIdentity ? CTLW_INPUTTRANSFORM_IDENTITY : 0);
    }
    else
    {
        hr = HrFromLastError();
        MilInstrumentationCheckHR(5, c_rgIgnoreInputTransform, ARRAYSIZE(c_rgIgnoreInputTransform), hr, 0x1403);
        if (IsHRInList(hr, c_rgIgnoreInputTransform, ARRAYSIZE(c_rgIgnoreInputTransform)))
            hr = S_OK;
    }
    return hr;
}

// 0x7FF72FB0828 CTopLevelWindow::OnClientAreaUpdated
void CTopLevelWindow::OnClientAreaUpdated()
{
    SetDirtyFlags(CTLW_DIRTY_CLIENTAREA);
}

// 0x7FF72FB0838 CTopLevelWindow::OnWindowScaleUpdated
void CTopLevelWindow::OnWindowScaleUpdated()
{
    SetDirtyFlags(CTLW_DIRTY_SCALE);
}

// 0x7FF72FB0848 CTopLevelWindow::OnClientGlassUpdated
void CTopLevelWindow::OnClientGlassUpdated()
{
    SetDirtyFlags(CTLW_DIRTY_CLIENTGLASS);
}

// 0x7FF72FB0924 CTopLevelWindow::UpdateWindowScale
// The client side (NC root and client blur) is drawn at the pixel-aligned scale; a scaled client area is filtered.
void CTopLevelWindow::UpdateWindowScale()
{
    if (m_pNCRoot)
    {
        m_pNCRoot->SetScale(m_pWindowData->m_scaleXAligned, m_pWindowData->m_scaleYAligned);
        if (!IsUnitScale(m_pWindowData->m_scaleXAligned) || !IsUnitScale(m_pWindowData->m_scaleYAligned))
            m_pNCRoot->ClearInterpolationMode();
        else
            m_pNCRoot->SetInterpolationMode(0);
    }
    if (m_pClientBlurCanvas)
        m_pClientBlurCanvas->SetScale(m_pWindowData->m_scaleXAligned, m_pWindowData->m_scaleYAligned);
    if (m_pAccentCanvas)    // PORT10: docs/accent-plan.md
        m_pAccentCanvas->SetScale(m_pWindowData->m_scaleXAligned, m_pWindowData->m_scaleYAligned);
}

// ---- Construction ---------------------------------------------------------------------------------------

// 0x7FF72FB0A58 CTopLevelWindow::CTopLevelWindow
// The margins start invalid (-1) so the first validation sees a change.
CTopLevelWindow::CTopLevelWindow()
{
    m_stateFlags |= VISUAL_STATE_TOPLEVEL; // PORT10: O(1) type tag for MitHitTest::SyncFromWindowList
    m_flags |= CTLW_INPUTTRANSFORM_IDENTITY | CTLW_REGION_NONE;
    m_marClient.cxLeftWidth = -1;
    m_marClient.cxRightWidth = -1;
    m_marClient.cyTopHeight = -1;
    m_marClient.cyBottomHeight = -1;
    m_marOutside = m_marClient;
    m_marClip = m_marClient;
    m_marGlass = m_marClient;
}

// 0x7FF72FB0AC8 CTopLevelWindow::Initialize
// self -> content -> { frame mesh, NC root -> NC parent }. The content is added unconnected: ShowWindow connects
// it. A clone only gets its visual; CloneVisualTree fills in the rest.
HRESULT CTopLevelWindow::Initialize(MIL_CHANNEL__ *const pChannel, bool fClone)
{
    HRESULT hr = CVisual::Initialize(pChannel);
    if (FAILED(hr))
    {
        MilTrace(hr, 130);
        return hr;
    }
    if (fClone)
    {
        m_flags |= CTLW_CLONE;
        return hr;
    }

    hr = CCanvas::Create(pChannel, &m_pContentVisual);
    if (FAILED(hr))
    {
        MilTrace(hr, 134);
        return hr;
    }
    hr = CCanvas::Create(pChannel, &m_pNCParent);
    if (FAILED(hr))
    {
        MilTrace(hr, 135);
        return hr;
    }
    hr = CCanvas::Create(pChannel, &m_pNCRoot);
    if (FAILED(hr))
    {
        MilTrace(hr, 136);
        return hr;
    }

    {
        CTopLevelMesh2DVisual *pMesh = HeapNew<CTopLevelMesh2DVisual>();
        if (!pMesh)
        {
            hr = E_OUTOFMEMORY;
            MilTrace(hr, 0x20);
        }
        else
        {
            hr = pMesh->Initialize(pChannel);
            if (FAILED(hr))
                MilTrace(hr, 0x20);
            else
                m_pRootMesh = pMesh, pMesh = nullptr;
            ReleaseInterface(pMesh);
        }
        if (FAILED(hr))
        {
            MilTrace(hr, 137);
            return hr;
        }
    }

    hr = m_pContentVisual->AddChild(m_pRootMesh, true);
    if (FAILED(hr))
    {
        MilTrace(hr, 139);
        return hr;
    }
    hr = m_pContentVisual->AddChild(m_pNCRoot, true);
    if (FAILED(hr))
    {
        MilTrace(hr, 140);
        return hr;
    }
    hr = m_pNCRoot->AddChild(m_pNCParent, true);
    if (FAILED(hr))
    {
        MilTrace(hr, 141);
        return hr;
    }
    MARGINS fill = {};
    m_pNCParent->SetInsetFromParent(fill);
    m_pRootMesh->SetInsetFromParent(fill);
    hr = AddChild(m_pContentVisual, false);
    if (FAILED(hr))
    {
        MilTrace(hr, 149);
        return hr;
    }
    m_pNCRoot->m_hitTestTag = (UINT)-1;     // the client side is hit-tested by win32k
    return hr;
}

// 0x7FF72FB0E24 CTopLevelWindow::SetWindowData
void CTopLevelWindow::SetWindowData(CWindowData *pWindowData)
{
    m_pWindowData = pWindowData;
}

// 0x7FF72FB1254 CTopLevelWindow::Create
HRESULT CTopLevelWindow::Create(MIL_CHANNEL__ *const pChannel, CTopLevelWindow **ppWindow)
{
    HRESULT hr;
    if (!ppWindow)
    {
        hr = E_INVALIDARG;
        MilTrace(hr, 0xE4);
        return hr;
    }
    CTopLevelWindow *pWindow = HeapNew<CTopLevelWindow>();
    if (!pWindow)
    {
        hr = E_OUTOFMEMORY;
        MilTrace(hr, 0xE4);
        return hr;
    }
    hr = pWindow->Initialize(pChannel, false);
    if (FAILED(hr))
        MilTrace(hr, 0xE4);
    else
        *ppWindow = pWindow, pWindow = nullptr;
    ReleaseInterface(pWindow);
    return hr;
}

// 0x7FF72FB3AA0 CTopLevelWindow::GetLastNonClientMeshImage
// The highest-numbered frame part that exists (CText inserts its glow after it).
CMeshImage *CTopLevelWindow::GetLastNonClientMeshImage()
{
    for (UINT i = c_cNonClientParts; i > 0; i--)
    {
        if (m_rgpParts[i - 1])
            return m_rgpParts[i - 1];
    }
    return nullptr;
}

// 0x7FF72FB445C CTopLevelWindow::OnClientMarginsUpdated
void CTopLevelWindow::OnClientMarginsUpdated()
{
    SetDirtyFlags(CTLW_DIRTY_CLIENTMARGINS);
}

// 0x7FF72FB51E8 CTopLevelWindow::UpdateEnvironmentMapVisuals
// The client blur's environment map image: the env-map bitmap of the active or inactive frame.
void CTopLevelWindow::UpdateEnvironmentMapVisuals(CImage *pImage, bool fUnused)
{
    UNREFERENCED_PARAMETER(fUnused);
    WindowFrame *pFrame = (m_dwStyle & CTLW_STYLE_ACTIVE) ? s_rgpwfWindowFrames[0] : s_rgpwfWindowFrames[1];
    pImage->SetBitmapSource(pFrame->m_parts[PartEnvironmentMap][0]);
    pImage->SetOpacity(Desk()->GetAdjustedEnvironmentMapOpacity(pFrame->m_envMapOpacity));
}

// 0x7FF72FB563C CTopLevelWindow::OnSettingsUpdated
// CDesktopManager::UpdateSettings flags: metrics (1), theme (4) and system colours (8) re-theme the frame, the
// drop-shadow setting (0x100) changes the parts, colorization (0x10) only the glass colour.
void CTopLevelWindow::OnSettingsUpdated(ULONG flags)
{
    if ((flags & 4) || (flags & 9))
        SetDirtyFlags(CTLW_DIRTY_THEME | CTLW_DIRTY_NCLAYOUT);
    if (flags & 0x100)
        SetDirtyFlags(CTLW_DIRTY_SHADOW | CTLW_DIRTY_NCLAYOUT);
    if (flags & 0x10)
        SetDirtyFlags(CTLW_DIRTY_COLORIZATION);
}

// ---- Theme images ---------------------------------------------------------------------------------------

// 0x7FF72FB5E80 CTopLevelWindow::CleanupThemeStatics
void CTopLevelWindow::CleanupThemeStatics()
{
    ReleaseInterface(s_pbsEnvironmentMap);
    ReleaseInterface(s_pbsNonClientAtlas);
    for (UINT i = 0; i < s_rgpwfWindowFrames.GetCount(); i++)
    {
        WindowFrame *pFrame = s_rgpwfWindowFrames[i];
        if (pFrame)
        {
            pFrame->~WindowFrame();
            WPF::g_pProcessHeap->Free(pFrame);
        }
        s_rgpwfWindowFrames[i] = nullptr;
    }
    s_rgpwfWindowFrames.Reset();
}

// 0x7FF72FB5F2C CTopLevelWindow::WindowFrame::~WindowFrame
CTopLevelWindow::WindowFrame::~WindowFrame()
{
    for (UINT i = 0; i < ARRAYSIZE(m_rgCaptionStrip); i++)
        m_rgCaptionStrip[i].ReleaseContents(true);
    for (UINT d = 0; d < ARRAYSIZE(m_dpi); d++)
    {
        for (UINT i = 0; i < ARRAYSIZE(m_dpi[d].m_rgGlyph); i++)
            m_dpi[d].m_rgGlyph[i].ReleaseContents(true);
    }
    for (UINT v = 0; v < 2; v++)
    {
        for (UINT part = 0; part < c_cNonClientParts; part++)
            ReleaseInterface(m_parts[part][v]);
    }
    ReleaseInterface(m_pGlowClose);
    ReleaseInterface(m_pGlow);
    ReleaseInterface(m_pCaptionGlow);
}

// 0x7FF72FB63C0 CTopLevelWindow::ReadSystemColors
// The caption text colour of the normal and tool-window frames (the maximized ones take it from the theme).
void CTopLevelWindow::ReadSystemColors()
{
    COLORREF color = GetSysColor(COLOR_CAPTIONTEXT);
    s_rgpwfWindowFrames[4]->m_crCaptionText = color;
    s_rgpwfWindowFrames[0]->m_crCaptionText = color;
    color = GetSysColor(COLOR_CAPTIONTEXT);
    s_rgpwfWindowFrames[5]->m_crCaptionText = color;
    s_rgpwfWindowFrames[1]->m_crCaptionText = color;
}

// 0x7FF72FB642C CTopLevelWindow::ReadSystemMetrics
HRESULT CTopLevelWindow::ReadSystemMetrics()
{
    HRESULT hr = EnsureWindowFrames();
    if (FAILED(hr))
    {
        MilTrace(hr, 0x146);
        return hr;
    }
    s_marMinInflationThickness.cxLeftWidth = GetSystemMetrics(SM_CXBORDER);
    int cyBorder = GetSystemMetrics(SM_CYBORDER);
    FrameMetrics::Reset();
    s_marMinInflationThickness.cxRightWidth = s_marMinInflationThickness.cxLeftWidth;
    s_marMinInflationThickness.cyTopHeight = cyBorder;
    s_marMinInflationThickness.cyBottomHeight = cyBorder;
    return hr;
}

// 0x7FF72FB648C CTopLevelWindow::EnsureWindowFrames
// Creates the eight (empty) frames once; EnsureImages fills them.
HRESULT CTopLevelWindow::EnsureWindowFrames()
{
    HRESULT hr = S_OK;
    if (s_rgpwfWindowFrames.GetCount())
        return hr;

    for (UINT i = 0; i < c_cWindowFrames; i++)
    {
        WindowFrame *pFrame = HeapNew<WindowFrame>();
        if (!pFrame)
        {
            hr = E_OUTOFMEMORY;
            MilTrace(hr, 0x177);
            return hr;
        }
        HRESULT hrAdd = s_rgpwfWindowFrames.Add(pFrame);
        if (FAILED(hrAdd))
        {
            MilTrace(hrAdd, 0xBB);
            pFrame->~WindowFrame();     // leaked in the original
            WPF::g_pProcessHeap->Free(pFrame);
        }
    }
    return hr;
}

// 0x7FF72FB6D58 CTopLevelWindow::CreateBitmapsFromAtlasImageStrip
// Cuts a vertical strip of cStates equal images out of the atlas (one pixel trimmed on every side).
HRESULT CTopLevelWindow::CreateBitmapsFromAtlasImageStrip(void *const hTheme, int iPartId, UINT cStates,
                                                          MARGINS *pMargins, CBitmapSource **ppBitmaps)
{
    RECT rcStrip;
    HRESULT hr = GetThemeRect((HTHEME)hTheme, iPartId, 0, TMT_ATLASRECT, &rcStrip);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x2A7);
        return hr;
    }
    if (pMargins)
    {
        hr = GetThemeMargins((HTHEME)hTheme, nullptr, iPartId, 0, TMT_SIZINGMARGINS, nullptr, pMargins);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x2AB);
            return hr;
        }
    }

    UINT cyStrip = rcStrip.bottom - rcStrip.top < 0 ? 0 : (UINT)(rcStrip.bottom - rcStrip.top);
    int cyState = (int)(cyStrip / cStates);
    for (UINT i = 0; i < cStates; i++)
    {
        RECT rc = { rcStrip.left, rcStrip.top + (int)i * cyState, rcStrip.right, rcStrip.top + (int)(i + 1) * cyState };
        InflateRect(&rc, -1, -1);
        hr = CBitmapSource::Create(s_pbsNonClientAtlas, rc, pMargins, &ppBitmaps[i]);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x2C2);
            return hr;
        }
    }
    return hr;
}

// 0x7FF72FB6E64 CTopLevelWindow::CreateBitmapFromAtlas
HRESULT CTopLevelWindow::CreateBitmapFromAtlas(void *const hTheme, int iPartId, MARGINS *pMargins,
                                               CBitmapSource **ppBitmap)
{
    HRESULT hr;
    if (pMargins)
    {
        hr = GetThemeMargins((HTHEME)hTheme, nullptr, iPartId, 0, TMT_SIZINGMARGINS, nullptr, pMargins);
        if (FAILED(hr))
        {
            MilTrace(hr, 0xB2);
            return hr;
        }
    }
    RECT rc;
    hr = GetThemeRect((HTHEME)hTheme, iPartId, 0, TMT_ATLASRECT, &rc);
    if (FAILED(hr))
    {
        MilTrace(hr, 0xB6);
        return hr;
    }
    InflateRect(&rc, -1, -1);
    hr = CBitmapSource::Create(s_pbsNonClientAtlas, rc, pMargins, ppBitmap);
    if (FAILED(hr))
        MilTrace(hr, 0xBE);
    return hr;
}

// 0x7FF72FB7008 CTopLevelWindow::GetNCAreaHorizontalStripHelper
// A two-state horizontal strip (state 0 for frame A, 1 for frame B) cut into left cap, middle and right cap. The
// first pass fills the parts' bitmaps, the second their alternates (MapPartId's no-shadow variants).
HRESULT CTopLevelWindow::GetNCAreaHorizontalStripHelper(void *hTheme, int iPartId, int cxCap, NCAreaPart left,
                                                        NCAreaPart center, NCAreaPart right, WindowFrame *pFrameA,
                                                        WindowFrame *pFrameB)
{
    HRESULT hr = S_OK;
    const NCAreaPart parts[3] = { left, center, right };
    for (UINT variant = 0; variant < 2; variant++)
    {
        RECT rcStrip;
        hr = GetThemeRect((HTHEME)hTheme, MapPartId(iPartId, variant), 0, TMT_ATLASRECT, &rcStrip);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x480);
            return hr;
        }
        int cyState = rcStrip.bottom - rcStrip.top;
        if (cyState < 0)
            cyState = 0;
        cyState /= 2;

        for (UINT state = 0; state < 2; state++)
        {
            WindowFrame *pFrame = state == 0 ? pFrameA : pFrameB;
            RECT rc = { rcStrip.left, rcStrip.top + (int)state * cyState, rcStrip.right,
                        rcStrip.top + (int)(state + 1) * cyState };
            InflateRect(&rc, -1, -1);
            const RECT pieces[3] =
            {
                { rc.left, rc.top, rc.left + cxCap, rc.bottom },
                { rc.left + cxCap, rc.top, rc.right - cxCap, rc.bottom },
                { rc.right - cxCap, rc.top, rc.right, rc.bottom },
            };
            for (UINT i = 0; i < 3; i++)
            {
                hr = CBitmapSource::Create(s_pbsNonClientAtlas, pieces[i], nullptr, &pFrame->m_parts[parts[i]][variant]);
                if (FAILED(hr))
                {
                    MilTrace(hr, 0x4A6);
                    return hr;
                }
            }
        }
    }
    return hr;
}

// 0x7FF72FB7218 CTopLevelWindow::CreateGlyphsFromAtlas
// Four DPI sizes of each caption glyph (consecutive theme parts), four states each. Tool windows only have the
// close glyph, from their own parts.
HRESULT CTopLevelWindow::CreateGlyphsFromAtlas(void *const hTheme)
{
    struct GlyphParts
    {
        int iPartId;            // first of four DPI sizes
        int iPartIdToolFrame;   // frames 4 and 5; 0 = none
        UINT glyph;             // DPIImages::m_rgGlyph index
    };
    // unk_7FF72FE3F20 (the third column is the byte offset of the array in the binary)
    static const GlyphParts c_rgGlyphParts[5] =
    {
        { 12, 48, 0 },      // close
        { 17, 0, 1 },       // help
        { 21, 0, 2 },       // maximize
        { 25, 0, 3 },       // minimize
        { 29, 0, 4 },       // restore
    };

    HRESULT hr = S_OK;
    for (UINT row = 0; row < ARRAYSIZE(c_rgGlyphParts); row++)
    {
        for (UINT frame = 0; frame < c_cWindowFrames; frame++)
        {
            int iPartId = (frame == 4 || frame == 5) ? c_rgGlyphParts[row].iPartIdToolFrame : c_rgGlyphParts[row].iPartId;
            if (!iPartId)
                continue;
            for (UINT dpi = 0; dpi < 4; dpi++)
            {
                hr = CreateBitmapsFromAtlasImageStrip(
                    hTheme, iPartId + (int)dpi, 4, nullptr,
                    s_rgpwfWindowFrames[frame]->m_dpi[dpi].m_rgGlyph[c_rgGlyphParts[row].glyph]);
                if (FAILED(hr))
                {
                    MilTrace(hr, 0x133);
                    return hr;
                }
            }
        }
    }
    return hr;
}

// 0x7FF72FB72D8 CTopLevelWindow::CreateNCButtons
// The 4-state button backgrounds of a frame pair (A takes the odd parts, B the even ones). Each image keeps its
// part's content margins, which inset the glyph. Tool windows only have the close button's background.
HRESULT CTopLevelWindow::CreateNCButtons(void *const hTheme, WindowFrame *pFrameA, WindowFrame *pFrameB)
{
    struct StripPart
    {
        int iPartId;
        CBitmapSourceArray *pArray;
    };

    bool fToolFrame = pFrameA == s_rgpwfWindowFrames[4];
    const StripPart parts[8] =
    {
        { fToolFrame ? -1 : 3, &pFrameA->m_rgCaptionStrip[0] },
        { fToolFrame ? -1 : 4, &pFrameB->m_rgCaptionStrip[0] },
        { fToolFrame ? -1 : 5, &pFrameA->m_rgCaptionStrip[1] },
        { fToolFrame ? -1 : 6, &pFrameB->m_rgCaptionStrip[1] },
        { fToolFrame ? -1 : 7, &pFrameA->m_rgCaptionStrip[2] },
        { fToolFrame ? -1 : 8, &pFrameB->m_rgCaptionStrip[2] },
        { fToolFrame ? 45 : 9, &pFrameA->m_rgCaptionStrip[3] },
        { fToolFrame ? 46 : 10, &pFrameB->m_rgCaptionStrip[3] },
    };

    HRESULT hr = S_OK;
    for (UINT i = 0; i < ARRAYSIZE(parts); i++)
    {
        if (parts[i].iPartId == -1)
            continue;
        MARGINS sizing;
        hr = CreateBitmapsFromAtlasImageStrip(hTheme, parts[i].iPartId, 4, &sizing, *parts[i].pArray);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x312);
            return hr;
        }
        MARGINS content;
        hr = GetThemeMargins((HTHEME)hTheme, nullptr, parts[i].iPartId, 0, TMT_CONTENTMARGINS, nullptr, &content);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x313);
            return hr;
        }
        CBitmapSourceArray &images = *parts[i].pArray;
        for (UINT j = 0; j < images.GetCount(); j++)
            images[j]->m_contentMargins = content;
    }
    return hr;
}

// 0x7FF72FB74A8 CTopLevelWindow::MapPartId
// The parts drawn instead when drop shadows are off (index 1).
UINT CTopLevelWindow::MapPartId(UINT iPartId, UINT index)
{
    if (index == 1)
    {
        switch (iPartId)
        {
        case 1:
            return 59;
        case 56:
            return 58;
        case 62:
            return 70;
        case 63:
            return 71;
        }
    }
    return iPartId;
}

// The theme parts of each frame pair (dword_7FF72FE3F60, ..3FE0, ..4060, ..40D0), indexed by NCAreaPart. 0 = none.
static const int c_rgFramePartsNormal[28] =
{ 40, 34, 0, 43, 0, 0, 56, 0, 33, 41, 0, 1, 0, 34, 0, 0, 62, 0, 60, 61, 0, 63, 0, 35, 42, 57, 2, 0 };
static const int c_rgFramePartsMaximized[28] =
{ 40, 34, 0, 43, 0, 0, 56, 0, 33, 41, 0, 1, 0, 34, 0, 0, 62, 0, 60, 61, 0, 63, 0, 0, 0, 0, 0, 0 };
static const int c_rgFramePartsToolWindow[28] =
{ 40, 34, 0, 43, 0, 0, 54, 0, 52, 53, 0, 44, 0, 34, 0, 0, 66, 0, 64, 65, 0, 67, 0, 35, 42, 57, 2, 0 };
static const int c_rgFramePartsFlip3D[28] =
{ 40, 34, 0, 43, 0, 0, 39, 0, 37, 38, 0, 36, 0, 34, 0, 0, 62, 0, 60, 61, 0, 63, 0, 35, 42, 57, 2, 0 };
// The theme states of the active and inactive frame of a pair (dword_7FF72FE3FD0, ..4050).
static const int c_rgFrameStatesNormal[2] = { 1, 2 };
static const int c_rgFrameStatesMaximized[2] = { 3, 4 };

// 0x7FF72FB74D8 CTopLevelWindow::EnsureImages
// Loads the theme's atlas and cuts every frame bitmap out of it, once per theme (CleanupThemeStatics empties the
// frame list).
HRESULT CTopLevelWindow::EnsureImages(MIL_CHANNEL__ *const pChannel)
{
    HRESULT hr = S_OK;
    if (s_rgpwfWindowFrames.GetCount())
        return hr;

    void *hTheme = Desk()->m_hThemeDWM;
    HINSTANCE hInstance = Desk()->m_hThemeModule;
    CBitmapSource *pGlow = nullptr;
    MARGINS margins;
    UINT line;

    hr = EnsureWindowFrames();
    if (FAILED(hr))
    {
        line = 403;
        goto Failed;
    }
    hr = CBitmapSource::CreateCompressedBitmap(hInstance, hTheme, 0, pChannel, &s_pbsNonClientAtlas);
    if (FAILED(hr))
    {
        line = 411;
        goto Failed;
    }
    hr = GetNCAreaHelper(hTheme, c_rgFramePartsNormal, c_rgFrameStatesNormal, s_rgpwfWindowFrames[0],
                         s_rgpwfWindowFrames[1]);
    if (FAILED(hr))
    {
        line = 464;
        goto Failed;
    }
    hr = GetNCAreaHelper(hTheme, c_rgFramePartsMaximized, c_rgFrameStatesMaximized, s_rgpwfWindowFrames[2],
                         s_rgpwfWindowFrames[3]);
    if (FAILED(hr))
    {
        line = 512;
        goto Failed;
    }
    hr = GetThemeColor((HTHEME)hTheme, 56, 3, TMT_TEXTCOLOR, &s_rgpwfWindowFrames[2]->m_crCaptionText);
    if (FAILED(hr))
    {
        line = 520;
        goto Failed;
    }
    hr = GetThemeColor((HTHEME)hTheme, 56, 4, TMT_TEXTCOLOR, &s_rgpwfWindowFrames[3]->m_crCaptionText);
    if (FAILED(hr))
    {
        line = 527;
        goto Failed;
    }
    hr = GetNCAreaHelper(hTheme, c_rgFramePartsToolWindow, c_rgFrameStatesNormal, s_rgpwfWindowFrames[4],
                         s_rgpwfWindowFrames[5]);
    if (FAILED(hr))
    {
        line = 569;
        goto Failed;
    }
    hr = GetNCAreaHelper(hTheme, c_rgFramePartsFlip3D, c_rgFrameStatesNormal, s_rgpwfWindowFrames[6],
                         s_rgpwfWindowFrames[7]);
    if (FAILED(hr))
    {
        line = 611;
        goto Failed;
    }
    hr = CreateButtonGlowsFromAtlas(hTheme);
    if (FAILED(hr))
    {
        line = 617;
        goto Failed;
    }
    hr = CreateGlyphsFromAtlas(hTheme);
    if (FAILED(hr))
    {
        line = 620;
        goto Failed;
    }
    hr = CreateBitmapFromAtlas(hTheme, 40, nullptr, &s_pbsEnvironmentMap);
    if (FAILED(hr))
    {
        line = 625;
        goto Failed;
    }
    for (UINT i = 0; i < c_cWindowFrames; i++)
        ReplaceInterface(s_rgpwfWindowFrames[i]->m_parts[PartEnvironmentMap][0], s_pbsEnvironmentMap);

    // The caption text glow, shared by all frames, with its content margins as its outset.
    hr = CreateBitmapsFromAtlasImageStrip(hTheme, 55, 1, &margins, &pGlow);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x27D);
        return hr;
    }
    hr = GetThemeMargins((HTHEME)hTheme, nullptr, 55, 0, TMT_CONTENTMARGINS, nullptr, &margins);
    if (FAILED(hr))
    {
        ReleaseInterface(pGlow);    // leaked in the original
        line = 642;
        goto Failed;
    }
    pGlow->m_outset = margins;
    for (UINT i = 0; i < c_cWindowFrames; i++)
    {
        s_rgpwfWindowFrames[i]->m_pCaptionGlow = pGlow;
        pGlow->AddRef();
        s_rgpwfWindowFrames[i]->m_cornerHalf = (i == 4 || i == 5) ? 0 : 6;
    }
    pGlow->Release();
    return hr;

Failed:
    MilTrace(hr, line);
    return hr;
}

// 0x7FF72FB79E4 CTopLevelWindow::CreateButtonGlowsFromAtlas
// The hover glows of the caption buttons, shared by each frame pair (the Flip3D frames have none).
HRESULT CTopLevelWindow::CreateButtonGlowsFromAtlas(void *const hTheme)
{
    struct GlowParts
    {
        int iPartId;        // m_pGlow, -1 = none
        int iPartIdClose;   // m_pGlowClose
        UINT frameA;
        UINT frameB;
    };
    // unk_7FF72FEA278
    static const GlowParts c_rgGlowParts[3] =
    {
        { 16, 11, 0, 1 },
        { 16, 11, 2, 3 },
        { -1, 47, 4, 5 },
    };

    // The two glows of a row: part, frame member and trace line.
    struct Glow
    {
        int GlowParts::*piPartId;
        CBitmapSource *WindowFrame::*ppGlow;
        UINT line;
    };
    static const Glow c_rgGlows[2] =
    {
        { &GlowParts::iPartId, &WindowFrame::m_pGlow, 0xE4 },
        { &GlowParts::iPartIdClose, &WindowFrame::m_pGlowClose, 0xEF },
    };

    HRESULT hr = S_OK;
    MARGINS margins;
    for (UINT i = 0; i < ARRAYSIZE(c_rgGlowParts); i++)
    {
        const GlowParts &row = c_rgGlowParts[i];
        for (UINT j = 0; j < ARRAYSIZE(c_rgGlows); j++)
        {
            int iPartId = row.*c_rgGlows[j].piPartId;
            if (iPartId == -1)
                continue;
            CBitmapSource *pBitmap = nullptr;
            hr = CreateBitmapFromAtlas(hTheme, iPartId, &margins, &pBitmap);
            if (FAILED(hr))
            {
                MilTrace(hr, c_rgGlows[j].line);
                ReleaseInterface(pBitmap);
                return hr;
            }
            pBitmap->m_outset = margins;
            s_rgpwfWindowFrames[row.frameA]->*c_rgGlows[j].ppGlow = pBitmap;
            pBitmap->AddRef();
            s_rgpwfWindowFrames[row.frameB]->*c_rgGlows[j].ppGlow = pBitmap;
            pBitmap->AddRef();
            pBitmap->Release();
        }
    }
    return hr;
}

// GetThemeInt as a fraction (the theme stores percentages). Inlined in the binary; its trace line is 0x14B.
static HRESULT GetThemePercent(void *hTheme, int iPartId, int iStateId, int iPropId, float *pValue)
{
    int value = 0;
    HRESULT hr = GetThemeInt((HTHEME)hTheme, iPartId, iStateId, iPropId, &value);
    if (FAILED(hr))
        MilTrace(hr, 0x14B);
    else
        *pValue = (float)((double)value / 100.0);
    return hr;
}

// Theme integer properties of the DWMWindow parts (percentages).
const int TMT_DWM_OPACITY = 2430;               // per state: glow, environment map and highlight opacity
const int TMT_DWM_COLORIZATIONALPHA = 2432;

// A two-state strip of the atlas: state 0 becomes part's bitmap in frame A, state 1 in frame B.
static HRESULT CreatePartPair(void *hTheme, int iPartId, CTopLevelWindow::NCAreaPart part, MARGINS *pMargins,
                              CTopLevelWindow::WindowFrame *pFrameA, CTopLevelWindow::WindowFrame *pFrameB)
{
    CBitmapSource *rgBitmaps[2] = {};
    HRESULT hr = CTopLevelWindow::CreateBitmapsFromAtlasImageStrip(hTheme, iPartId, 2, pMargins, rgBitmaps);
    pFrameA->m_parts[part][0] = rgBitmaps[0];
    pFrameB->m_parts[part][0] = rgBitmaps[1];
    return hr;
}

// 0x7FF72FB7B20 CTopLevelWindow::GetNCAreaHelper
// Fills a frame pair (A active, B inactive) from its part table: the two frame grids with their nine-grid
// margins (corners take the edges' widths and the rows' heights), the highlights, the shadows, the opacities and
// the button backgrounds.
HRESULT CTopLevelWindow::GetNCAreaHelper(void *hTheme, const int *rgParts, const int *rgStates, WindowFrame *pFrameA,
                                         WindowFrame *pFrameB)
{
    MARGINS margins;
    MARGINS topLeft, topRight, bottomLeft, bottomRight;
    int cxCap;
    UINT line;

    // The glass grid: the caption part's content margin is the corners' width.
    HRESULT hr = GetThemeMargins((HTHEME)hTheme, nullptr, rgParts[PartTop], 0, TMT_CONTENTMARGINS, nullptr, &margins);
    if (FAILED(hr))
    {
        line = 843;
        goto Failed;
    }
    cxCap = margins.cxLeftWidth;

    hr = CreatePartPair(hTheme, rgParts[PartLeft], PartLeft, &margins, pFrameA, pFrameB);
    if (FAILED(hr))
    {
        line = 855;
        goto Failed;
    }
    topLeft.cxLeftWidth = bottomLeft.cxLeftWidth = margins.cxLeftWidth;
    topLeft.cxRightWidth = bottomLeft.cxRightWidth = margins.cxRightWidth;

    hr = CreatePartPair(hTheme, rgParts[PartRight], PartRight, &margins, pFrameA, pFrameB);
    if (FAILED(hr))
    {
        line = 864;
        goto Failed;
    }
    topRight.cxLeftWidth = bottomRight.cxLeftWidth = margins.cxLeftWidth;
    topRight.cxRightWidth = bottomRight.cxRightWidth = margins.cxRightWidth;

    hr = GetNCAreaHorizontalStripHelper(hTheme, rgParts[PartTop], cxCap, PartTopLeft, PartTop, PartTopRight, pFrameA,
                                        pFrameB);
    if (FAILED(hr))
    {
        line = 882;
        goto Failed;
    }
    hr = GetThemePercent(hTheme, rgParts[PartTop], rgStates[0], TMT_DWM_OPACITY, &pFrameA->m_captionGlowOpacity);
    if (FAILED(hr))
    {
        line = 885;
        goto Failed;
    }
    hr = GetThemePercent(hTheme, rgParts[PartTop], rgStates[1], TMT_DWM_OPACITY, &pFrameB->m_captionGlowOpacity);
    if (FAILED(hr))
    {
        line = 886;
        goto Failed;
    }
    hr = GetThemePercent(hTheme, rgParts[PartTop], rgStates[0], TMT_DWM_COLORIZATIONALPHA,
                         &pFrameA->m_colorizationAlpha);
    if (FAILED(hr))
    {
        line = 889;
        goto Failed;
    }
    hr = GetThemePercent(hTheme, rgParts[PartTop], rgStates[1], TMT_DWM_COLORIZATIONALPHA,
                         &pFrameB->m_colorizationAlpha);
    if (FAILED(hr))
    {
        line = 890;
        goto Failed;
    }
    hr = GetThemeMargins((HTHEME)hTheme, nullptr, rgParts[PartTop], 0, TMT_SIZINGMARGINS, nullptr, &margins);
    if (FAILED(hr))
    {
        line = 892;
        goto Failed;
    }
    SetSizingMargins(pFrameA, pFrameB, PartTop, margins);
    topLeft.cyTopHeight = topRight.cyTopHeight = margins.cyTopHeight;
    topLeft.cyBottomHeight = topRight.cyBottomHeight = margins.cyBottomHeight;

    hr = GetNCAreaHorizontalStripHelper(hTheme, rgParts[PartBottom], cxCap, PartBottomLeft, PartBottom,
                                        PartBottomRight, pFrameA, pFrameB);
    if (FAILED(hr))
    {
        line = 909;
        goto Failed;
    }
    hr = GetThemeMargins((HTHEME)hTheme, nullptr, rgParts[PartBottom], 0, TMT_SIZINGMARGINS, nullptr, &margins);
    if (FAILED(hr))
    {
        line = 911;
        goto Failed;
    }
    SetSizingMargins(pFrameA, pFrameB, PartBottom, margins);
    bottomLeft.cyTopHeight = bottomRight.cyTopHeight = margins.cyTopHeight;
    bottomLeft.cyBottomHeight = bottomRight.cyBottomHeight = margins.cyBottomHeight;
    SetSizingMargins(pFrameA, pFrameB, PartTopLeft, topLeft);
    SetSizingMargins(pFrameA, pFrameB, PartTopRight, topRight);
    SetSizingMargins(pFrameA, pFrameB, PartBottomLeft, bottomLeft);
    SetSizingMargins(pFrameA, pFrameB, PartBottomRight, bottomRight);

    // The border grid, the same way.
    hr = GetThemeMargins((HTHEME)hTheme, nullptr, rgParts[PartBorderTop], 0, TMT_CONTENTMARGINS, nullptr, &margins);
    if (FAILED(hr))
    {
        line = 925;
        goto Failed;
    }
    cxCap = margins.cxLeftWidth;

    hr = CreatePartPair(hTheme, rgParts[PartBorderLeft], PartBorderLeft, &margins, pFrameA, pFrameB);
    if (FAILED(hr))
    {
        line = 931;
        goto Failed;
    }
    topLeft.cxLeftWidth = bottomLeft.cxLeftWidth = margins.cxLeftWidth;
    topLeft.cxRightWidth = bottomLeft.cxRightWidth = margins.cxRightWidth;

    hr = CreatePartPair(hTheme, rgParts[PartBorderRight], PartBorderRight, &margins, pFrameA, pFrameB);
    if (FAILED(hr))
    {
        line = 940;
        goto Failed;
    }
    topRight.cxLeftWidth = bottomRight.cxLeftWidth = margins.cxLeftWidth;
    topRight.cxRightWidth = bottomRight.cxRightWidth = margins.cxRightWidth;

    hr = GetNCAreaHorizontalStripHelper(hTheme, rgParts[PartBorderTop], cxCap, PartBorderTopLeft, PartBorderTop,
                                        PartBorderTopRight, pFrameA, pFrameB);
    if (FAILED(hr))
    {
        line = 958;
        goto Failed;
    }
    hr = GetThemeMargins((HTHEME)hTheme, nullptr, rgParts[PartBorderTop], 0, TMT_SIZINGMARGINS, nullptr, &margins);
    if (FAILED(hr))
    {
        line = 960;
        goto Failed;
    }
    SetSizingMargins(pFrameA, pFrameB, PartBorderTop, margins);
    topLeft.cyTopHeight = topRight.cyTopHeight = margins.cyTopHeight;
    topLeft.cyBottomHeight = topRight.cyBottomHeight = margins.cyBottomHeight;

    hr = GetNCAreaHorizontalStripHelper(hTheme, rgParts[PartBorderBottom], cxCap, PartBorderBottomLeft,
                                        PartBorderBottom, PartBorderBottomRight, pFrameA, pFrameB);
    if (FAILED(hr))
    {
        line = 977;
        goto Failed;
    }
    hr = GetThemeMargins((HTHEME)hTheme, nullptr, rgParts[PartBorderBottom], 0, TMT_SIZINGMARGINS, nullptr, &margins);
    if (FAILED(hr))
    {
        line = 979;
        goto Failed;
    }
    SetSizingMargins(pFrameA, pFrameB, PartBorderBottom, margins);
    bottomLeft.cyTopHeight = bottomRight.cyTopHeight = margins.cyTopHeight;
    bottomLeft.cyBottomHeight = bottomRight.cyBottomHeight = margins.cyBottomHeight;
    SetSizingMargins(pFrameA, pFrameB, PartBorderTopLeft, topLeft);
    SetSizingMargins(pFrameA, pFrameB, PartBorderTopRight, topRight);
    SetSizingMargins(pFrameA, pFrameB, PartBorderBottomLeft, bottomLeft);
    SetSizingMargins(pFrameA, pFrameB, PartBorderBottomRight, bottomRight);

    // The caption highlights: one image for both sides (the right one is mirrored).
    hr = CreatePartPair(hTheme, rgParts[PartHighlightLeft], PartHighlightLeft, nullptr, pFrameA, pFrameB);
    if (FAILED(hr))
    {
        line = 995;
        goto Failed;
    }
    hr = GetThemePercent(hTheme, rgParts[PartHighlightLeft], rgStates[0], TMT_DWM_OPACITY,
                         &pFrameA->m_highlightOpacity);
    if (FAILED(hr))
    {
        line = 997;
        goto Failed;
    }
    hr = GetThemePercent(hTheme, rgParts[PartHighlightLeft], rgStates[1], TMT_DWM_OPACITY,
                         &pFrameB->m_highlightOpacity);
    if (FAILED(hr))
    {
        line = 999;
        goto Failed;
    }
    ReplaceInterface(pFrameA->m_parts[PartHighlightRight][0], pFrameA->m_parts[PartHighlightLeft][0]);
    pFrameA->m_highlightOpacityRight = pFrameA->m_highlightOpacity;
    ReplaceInterface(pFrameB->m_parts[PartHighlightRight][0], pFrameB->m_parts[PartHighlightLeft][0]);
    pFrameB->m_highlightOpacityRight = pFrameB->m_highlightOpacity;

    hr = CreatePartPair(hTheme, rgParts[PartHighlightRectLeft], PartHighlightRectLeft, nullptr, pFrameA, pFrameB);
    if (FAILED(hr))
    {
        line = 1008;
        goto Failed;
    }
    ReplaceInterface(pFrameA->m_parts[PartHighlightRectRight][0], pFrameA->m_parts[PartHighlightRectLeft][0]);
    ReplaceInterface(pFrameB->m_parts[PartHighlightRectRight][0], pFrameB->m_parts[PartHighlightRectLeft][0]);

    // The side highlights: their opacity comes from fixed states 1 and 2.
    hr = CreatePartPair(hTheme, rgParts[PartSideHighlightLeft], PartSideHighlightLeft, &margins, pFrameA, pFrameB);
    if (FAILED(hr))
    {
        line = 1015;
        goto Failed;
    }
    hr = GetThemePercent(hTheme, rgParts[PartSideHighlightLeft], 1, TMT_DWM_OPACITY, &pFrameA->m_sideHighlightOpacity);
    if (FAILED(hr))
    {
        line = 1017;
        goto Failed;
    }
    hr = GetThemePercent(hTheme, rgParts[PartSideHighlightLeft], 2, TMT_DWM_OPACITY, &pFrameB->m_sideHighlightOpacity);
    if (FAILED(hr))
    {
        line = 1019;
        goto Failed;
    }
    ReplaceInterface(pFrameA->m_parts[PartSideHighlightRight][0], pFrameA->m_parts[PartSideHighlightLeft][0]);
    ReplaceInterface(pFrameB->m_parts[PartSideHighlightRight][0], pFrameB->m_parts[PartSideHighlightLeft][0]);

    // The shadows.
    for (UINT part = PartShadowLeft; part <= PartShadowBottom; part++)
    {
        if (!rgParts[part])
            continue;
        hr = CreatePartPair(hTheme, rgParts[part], (NCAreaPart)part, &margins, pFrameA, pFrameB);
        if (FAILED(hr))
        {
            line = 1030;
            goto Failed;
        }
    }

    hr = GetThemePercent(hTheme, rgParts[PartEnvironmentMap], rgStates[0], TMT_DWM_OPACITY, &pFrameA->m_envMapOpacity);
    if (FAILED(hr))
    {
        line = 1037;
        goto Failed;
    }
    hr = GetThemePercent(hTheme, rgParts[PartEnvironmentMap], rgStates[1], TMT_DWM_OPACITY, &pFrameB->m_envMapOpacity);
    if (FAILED(hr))
    {
        line = 1038;
        goto Failed;
    }

    hr = CreateNCButtons(hTheme, pFrameA, pFrameB);
    if (FAILED(hr))
    {
        line = 1041;
        goto Failed;
    }
    return hr;

Failed:
    MilTrace(hr, line);
    return hr;
}

// 0x7FF72FB86F0 CTopLevelWindow::SetSizingMargins
// The nine-grid margins of a part's bitmaps (both variants) in both frames.
void CTopLevelWindow::SetSizingMargins(WindowFrame *pFrameA, WindowFrame *pFrameB, UINT part, MARGINS margins)
{
    for (UINT v = 0; v < 2; v++)
    {
        CBitmapSource *rgBitmaps[2] = { pFrameA->m_parts[part][v], pFrameB->m_parts[part][v] };
        for (UINT i = 0; i < 2; i++)
        {
            if (rgBitmaps[i])
                rgBitmaps[i]->m_nineGrid = margins;
        }
    }
}

// 0x7FF72FB9A80 CTopLevelWindow::CreateBitmapsFromAtlasImageStrip
// Appends cStates images to the array (which is empty for every caller: the images are written from its start).
HRESULT CTopLevelWindow::CreateBitmapsFromAtlasImageStrip(void *const hTheme, int iPartId, UINT cStates,
                                                          MARGINS *pMargins, DynArray<CBitmapSource *> &bitmaps)
{
    CBitmapSource **ppNew;
    HRESULT hr = bitmaps.AddMultiple(cStates, &ppNew);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x2D8);
        return hr;
    }
    memset(ppNew, 0, cStates * sizeof(*ppNew));     // uninitialized in the original
    hr = CreateBitmapsFromAtlasImageStrip(hTheme, iPartId, cStates, pMargins, bitmaps.GetData());
    if (FAILED(hr))
        MilTrace(hr, 0x2E0);
    return hr;
}

// 0x7FF72FB9B08 CTopLevelWindow::WindowFrame::WindowFrame (empty arrays; the rest is the zeroed allocation)
// 0x7FF72FB9BA8 CTopLevelWindow::WindowFrame::DPIImages::DPIImages

// ---- Lifetime -------------------------------------------------------------------------------------------

// 0x7FF72FBAFC0 CTopLevelWindow::StopLivePreviewAnimation
void CTopLevelWindow::StopLivePreviewAnimation()
{
    if (m_cLivePreviewAnimations)
    {
        m_cLivePreviewAnimations = 0;
        if (!(m_flags & CTLW_ICONICANIMATION))
            CDesktopManager::UnregisterForGlobalTimeChangeNotification(this);
        ReleaseInterface(m_pLivePreviewTimeline);
    }
}

// 0x7FF72FBB204 CTopLevelWindow::~CTopLevelWindow
// A window that set a region gives it back.
CTopLevelWindow::~CTopLevelWindow()
{
    StopIconicAnimation();
    StopLivePreviewAnimation();
    if (!(m_flags & (CTLW_REGION_NONE | CTLW_CLONE | CTLW_ICONIC)) &&
        Platform::GetOsBuild() < Platform::c_build15063) // PORT10: MitHitTest on 15063+
        SetWindowRgnEx(m_pWindowData->m_hwnd, nullptr, TRUE);

    for (UINT i = 0; i < ButtonCount; i++)
        ReleaseInterface(m_rgpButtons[i]);
    for (UINT i = 0; i < c_cNonClientParts; i++)
        ReleaseInterface(m_rgpParts[i]);
    for (UINT i = 0; i < ARRAYSIZE(m_rgpGlassGeom); i++)
        ReleaseInterface(m_rgpGlassGeom[i]);
    ReleaseInterface(m_pContentVisual);
    ReleaseInterface(m_pTitleText);
    ReleaseInterface(m_pNCParent);
    ReleaseInterface(m_pNCRoot);
    ReleaseInterface(m_pRootMesh);
    ReleaseInterface(m_pClientArea);
    ReleaseInterface(m_pIconImage);
    ReleaseInterface(m_pMouseOverVisual);
    ReleaseInterface(m_pCapturedButton);
    ReleaseInterface(m_pClientBlurGeom);
    ReleaseInterface(m_pClientBlurCanvas);
    ReleaseInterface(m_pEnvMapImage);
    ReleaseInterface(m_pBlurCanvas);
    ReleaseInterface(m_pGlassColorRes);
    ReleaseInterface(m_pLivePreviewTimeline);
    ReleaseAccentResources();       // PORT10: docs/accent-plan.md
    RemoveAccentShadows();
    ReleaseInterface(m_pAccentEnvMapImage);
    ReleaseInterface(m_pAccentCanvas);
}

// 0x7FF72FBB3F8 CTopLevelWindow::StopIconicAnimation
void CTopLevelWindow::StopIconicAnimation()
{
    if (m_flags & CTLW_ICONICANIMATION)
    {
        m_flags &= ~CTLW_ICONICANIMATION;
        if (!m_cLivePreviewAnimations)
            CDesktopManager::UnregisterForGlobalTimeChangeNotification(this);
    }
}

// 0x7FF72FBC228 CTopLevelWindow::OnClipUpdated
// The clip region only matters to the client blur, and (PORT10) to an accent clipped to it.
void CTopLevelWindow::OnClipUpdated()
{
    if (m_pWindowData->m_flags1 & WD1_BLURBEHIND)
        OnBlurBehindUpdated();
    if (m_pAccentCanvas && (m_pWindowData->m_accent.dwFlags & ACCENT_FLAG_CLIP))
        OnAccentPolicyUpdated();
}

// ---- Hit testing ----------------------------------------------------------------------------------------

// 0x7FF72FBCB90 CTopLevelWindow::DoHitTest
// Refines a hit on the frame itself (tag -2): the caption, the border outside the window, and for maximized
// windows the buttons and icon up to the screen edge. The icon of a normal window is easier to hit vertically.
bool CTopLevelWindow::DoHitTest(const POINT &pt, CVisual **ppHit, UINT *pTag)
{
    CVisual *pHit;
    UINT tag;
    CVisual::DoHitTest(pt, &pHit, &tag);
    if (pHit && tag == HITTEST_UNHANDLED)
    {
        if (pt.x >= m_marClient.cxLeftWidth && pt.x < m_size.cx - m_marClient.cxRightWidth &&
            pt.y >= m_pWindowData->m_nBorderThicknessScaled && pt.y < m_marClient.cyTopHeight)
            tag = HTCAPTION;

        const RECT &rcVisual = m_pWindowData->m_rcVisual;
        RECT rcWindow = { 0, 0, rcVisual.right - rcVisual.left, rcVisual.bottom - rcVisual.top };
        if (rcWindow.right < 0)
            rcWindow.right = 0;
        if (rcWindow.bottom < 0)
            rcWindow.bottom = 0;
        if (!PtInRect(&rcWindow, pt))
            tag = pt.y < 0 ? HTCAPTION : HTBORDER;

        if (m_dwStyle & CTLW_STYLE_MAXIMIZED)
        {
            POINT ptLocal = { (m_dwStyle & CTLW_STYLE_RTL) ? m_size.cx - pt.x - 1 : pt.x, pt.y };
            CVisual *rgpVisuals[5] = { m_pIconImage, m_rgpButtons[ButtonHelp], m_rgpButtons[ButtonMinimize],
                                       m_rgpButtons[ButtonMaximize], m_rgpButtons[ButtonClose] };
            for (UINT i = 0; i < ARRAYSIZE(rgpVisuals); i++)
            {
                CVisual *pVisual = rgpVisuals[i];
                if (!pVisual)
                    continue;
                RECT rc = { pVisual->m_offset.x, m_marClip.cyTopHeight, pVisual->m_offset.x + pVisual->m_size.cx,
                            pVisual->m_offset.y + pVisual->m_size.cy };
                if (pVisual == m_pIconImage)
                    rc.left = m_marClip.cxLeftWidth;
                else if (pVisual == m_rgpButtons[ButtonClose])
                    rc.right = m_size.cx - m_marClip.cxRightWidth;
                if (PtInRect(&rc, ptLocal))
                {
                    tag = pVisual->m_hitTestTag;
                    pHit = pVisual;
                }
            }
        }
        else if (m_pIconImage)
        {
            const UINT dpiFrame = m_pWindowData->m_dpi.dpiFrame;
            int cyCaption = FrameMetrics::SystemMetric(SM_CYSIZE, dpiFrame) - GetSystemMetrics(SM_CYEDGE);
            int cyExtra = (cyCaption - FrameMetrics::SystemMetric(SM_CYSMICON, dpiFrame)) / 2;
            if (cyExtra < 0)
                cyExtra = 0;
            if (cyExtra > 0)
            {
                CVisual *pIcon = m_pIconImage;
                RECT rc = { pIcon->m_offset.x, pIcon->m_offset.y - cyExtra, pIcon->m_offset.x + pIcon->m_size.cx,
                            pIcon->m_offset.y + cyExtra + pIcon->m_size.cy };
                if (PtInRect(&rc, pt))
                {
                    pHit = m_pIconImage;
                    tag = pHit->m_hitTestTag;
                }
            }
        }
    }
    *ppHit = pHit;
    *pTag = tag;
    return pHit != nullptr;
}

// 0x7FF72FBCFB4 CTopLevelWindow::HitTestQuery
// win32k's non-client hit test (pt in the parent's coordinates). hitTest is the element win32k tracks as pressed:
// while a button is captured, it only shows hover when the point is still over it.
void CTopLevelWindow::HitTestQuery(const POINT &pt, bool fButtonDown, UINT hitTest, UINT *pHitTest)
{
    CVisual *pHit = nullptr;
    POINT ptLocal;
    if (TransformFromParent(pt, &ptLocal))
        DoHitTest(ptLocal, &pHit, pHitTest);
    else
        *pHitTest = 0;

    UpdateCapturedButton(hitTest);
    CVisual *pOver;
    if (m_pCapturedButton)
        pOver = hitTest == *pHitTest ? m_pCapturedButton : nullptr;
    else
        pOver = pHit == this ? nullptr : pHit;
    ChangeMouseOver(pOver);
    if (m_pMouseOverVisual)
        m_pMouseOverVisual->OnMouseLeftButton(fButtonDown);
}

// 0x7FF72FBD268 CTopLevelWindow::GetTitleBarInfo
// WM_GETTITLEBARINFOEX for a DWM-drawn caption: the title bar rectangle and the state and rectangle of each
// button (rgstate/rgrect 2 minimize, 3 maximize, 4 help, 5 close).
void CTopLevelWindow::GetTitleBarInfo(TITLEBARINFOEX *pInfo, bool *pfHandled)
{
    // The buttons of rgstate/rgrect 2..5. (The binary's own style table, dword_7FF72FE4300, has the values of
    // c_rgButtonInfo.)
    static const UINT c_rgButtons[4] = { ButtonMinimize, ButtonMaximize, ButtonHelp, ButtonClose };

    if (!(m_dwStyle & CTLW_STYLE_FRAMES))
    {
        *pfHandled = false;
        return;
    }

    *pfHandled = true;
    memset(pInfo->rgstate, 0, sizeof(pInfo->rgstate));
    memset(pInfo->rgrect, 0, sizeof(pInfo->rgrect));
    pInfo->rgstate[0] |= STATE_SYSTEM_FOCUSABLE;
    if ((m_pWindowData->m_dwStyle & WS_CAPTION) != WS_CAPTION)
    {
        pInfo->rgstate[0] |= STATE_SYSTEM_INVISIBLE;
        return;
    }

    pInfo->rcTitleBar.left = m_marClient.cxLeftWidth;
    pInfo->rcTitleBar.top = RoundToInt((float)GetSystemMetrics(SM_CYDLGFRAME) * m_pWindowData->m_scaleY);
    pInfo->rcTitleBar.right = m_size.cx - m_marClient.cxRightWidth;
    pInfo->rcTitleBar.bottom = m_marClient.cyTopHeight;
    if (m_dwStyle & CTLW_STYLE_ICON)
    {
        if (m_dwStyle & CTLW_STYLE_RTL)
            pInfo->rcTitleBar.right -= m_pIconImage->m_size.cx;
        else
            pInfo->rcTitleBar.left += m_pIconImage->m_size.cx;
    }
    OffsetRect(&pInfo->rcTitleBar, m_pWindowData->m_rcVisual.left, m_pWindowData->m_rcVisual.top);
    pInfo->rgstate[1] = STATE_SYSTEM_INVISIBLE;

    for (int i = 2; i <= 5; i++)
    {
        UINT button = c_rgButtons[i - 2];
        DWORD &state = pInfo->rgstate[i];
        if (!(m_dwStyle & c_rgButtonInfo[button].styleExists))
            state |= STATE_SYSTEM_INVISIBLE;
        else if (!(m_dwStyle & c_rgButtonInfo[button].styleEnabled))
            state |= STATE_SYSTEM_UNAVAILABLE;
        // The original reads the button without checking it exists (it does once the style is validated).
        else if (m_rgpButtons[button] && m_rgpButtons[button]->m_state == CButton::Pressed)
            state |= STATE_SYSTEM_PRESSED;

        if (!(state & STATE_SYSTEM_INVISIBLE))
        {
            NCADORNMENT_INFO info;
            info.element = button;
            NcAdornmentInfoQuery(&info);
            pInfo->rgrect[i] = info.rcElement;
        }
    }
}

// 0x7FF72FBD444 CTopLevelWindow::NcAdornmentInfoQuery
// The screen rectangle of a caption element (0 help, 1 minimize, 2 maximize, 3 close, 4 icon), clipped to the
// visible window.
HRESULT CTopLevelWindow::NcAdornmentInfoQuery(NCADORNMENT_INFO *pInfo)
{
    HRESULT hr = E_INVALIDARG;
    CVisual *pVisual;
    if (pInfo->element < ButtonCount)       // the elements 0..3 are the ButtonType values
        pVisual = m_rgpButtons[pInfo->element];
    else if (pInfo->element == 4 && (m_dwStyle & CTLW_STYLE_ICON))
        pVisual = m_pIconImage;
    else
        return hr;

    if (pVisual)
    {
        D2DMatrix matrix;
        pVisual->GetLocalToWorldTransform(&matrix);
        D2DVector2 topLeft = { 0.0f, 0.0f };
        D2DVector2 bottomRight = { (float)pVisual->m_size.cx, (float)pVisual->m_size.cy };
        D3DXVec2TransformCoord(&topLeft, &topLeft, &matrix);
        D3DXVec2TransformCoord(&bottomRight, &bottomRight, &matrix);
        float left = topLeft.x;
        float right = bottomRight.x;
        if (left > right)
        {
            right = topLeft.x;
            left = bottomRight.x;
        }
        SetRect(&pInfo->rcElement, (int)left, (int)topLeft.y, (int)right, (int)bottomRight.y);
        hr = S_OK;

        RECT rcVisible = GetActualWindowRect(false, true);
        IntersectRect(&pInfo->rcElement, &pInfo->rcElement, &rcVisible);
    }
    return hr;
}

// 0x7FF72FBE510 CTopLevelWindow::GetMonitorRect
// The work area of the window's monitor.
bool CTopLevelWindow::GetMonitorRect(const RECT *prcWindow, RECT *prcMonitor)
{
    HMONITOR hMonitor = MonitorFromRect(prcWindow, MONITOR_DEFAULTTONULL);
    MONITORINFO mi;
    if (hMonitor)
    {
        mi.cbSize = sizeof(mi);
        if (GetMonitorInfoW(hMonitor, &mi))
        {
            *prcMonitor = mi.rcWork;
            return true;
        }
    }
    memset(prcMonitor, 0, sizeof(*prcMonitor));
    return false;
}

// 0x7FF72FBE5C0 CTopLevelWindow::UpdateClientAreaMaximizedClip
// The client node clips in client (unscaled) pixels.
HRESULT CTopLevelWindow::UpdateClientAreaMaximizedClip()
{
    HRESULT hr = S_OK;
    if (!m_pClientArea)
        return hr;

    MARGINS margins = m_marClip;
    float sx = m_pWindowData->m_scaleXAligned;
    float sy = m_pWindowData->m_scaleYAligned;
    if (!IsUnitScale(sx) || !IsUnitScale(sy))
    {
        margins.cxLeftWidth = (int)floorf((float)margins.cxLeftWidth / sx);
        margins.cxRightWidth = (int)floorf((float)margins.cxRightWidth / sx);
        margins.cyTopHeight = (int)floorf((float)margins.cyTopHeight / sy);
        margins.cyBottomHeight = (int)floorf((float)margins.cyBottomHeight / sy);
    }
    hr = m_pClientArea->SetMaximizedClipMargins((m_flags & CTLW_MAXIMIZEDCLIP) ? &margins : nullptr);
    if (FAILED(hr))
        MilTrace(hr, 0x14A6);
    return hr;
}

// ---- Clones and live preview ----------------------------------------------------------------------------

// A visual's bottom child. The original reads the children of the clones without checking that they exist.
static CVisual *FirstChild(CVisual *pVisual)
{
    return (pVisual && pVisual->m_children.GetCount()) ? pVisual->m_children.GetAt(0) : nullptr;
}

// 0x7FF72FBEAB0 CTopLevelWindow::CloneVisualTree
// A frozen copy (snapshot, Flip3D, Aero Peek): a clone-mode CTopLevelWindow holding copies of the children. The
// clone's content, NC root, NC parent and caption text are found by position in the copied tree. The source then
// drops its glass resources, which the clone's glass instruction now uses, and rebuilds them on next validation.
HRESULT CTopLevelWindow::CloneVisualTree(CVisual **ppClone)
{
    HRESULT hr;
    CTopLevelWindow *pClone = HeapNew<CTopLevelWindow>();
    if (!pClone)
    {
        hr = E_OUTOFMEMORY;
        MilTrace(hr, 0x14B9);
        return hr;
    }

    hr = pClone->Initialize(GetChannel(), true);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x14BA);
        goto Cleanup;
    }

    *ppClone = pClone;
    pClone->AddRef();
    hr = CVisual::CloneVisualTree(ppClone);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x14BE);
        goto Cleanup;
    }

    {
        CCanvas *pContent = static_cast<CCanvas *>(FirstChild(pClone));
        pClone->m_pContentVisual = pContent;
        if (pContent)
            pContent->AddRef();

        if (pContent && m_pNCRoot && !(m_pNCRoot->m_stateFlags & VISUAL_STATE_NOCLONE) &&
            pContent->m_children.GetCount())
        {
            CCanvas *pNCRoot = static_cast<CCanvas *>(pContent->m_children.GetAt(pContent->m_children.GetCount() - 1));
            pClone->m_pNCRoot = pNCRoot;
            if (pNCRoot)
                pNCRoot->AddRef();
            pClone->m_pNCParent = static_cast<CCanvas *>(FirstChild(pNCRoot));
            if (pClone->m_pNCParent)
                pClone->m_pNCParent->AddRef();
        }

        // The caption text is the first child of the frame mesh, which follows the glass canvases (and, PORT10, the
        // accent canvas).
        if (pContent && m_pTitleText && !(m_pTitleText->m_stateFlags & VISUAL_STATE_NOCLONE) && m_pRootMesh &&
            !(m_pRootMesh->m_stateFlags & VISUAL_STATE_NOCLONE))
        {
            UINT index = 0;
            if (m_pAccentCanvas && !(m_pAccentCanvas->m_stateFlags & VISUAL_STATE_NOCLONE))
                index++;
            if (m_pBlurCanvas && !(m_pBlurCanvas->m_stateFlags & VISUAL_STATE_NOCLONE))
                index++;
            if (m_pClientBlurCanvas && !(m_pClientBlurCanvas->m_stateFlags & VISUAL_STATE_NOCLONE))
                index++;
            CVisual *pMesh = index < pContent->m_children.GetCount() ? pContent->m_children.GetAt(index) : nullptr;
            pClone->m_pTitleText = static_cast<CText *>(FirstChild(pMesh));
            if (pClone->m_pTitleText)
                pClone->m_pTitleText->AddRef();
        }
    }

    pClone->m_marClient = m_marClient;
    pClone->m_marGlass = m_marGlass;
    pClone->m_marOutside = m_marOutside;
    pClone->m_marClip = m_marClip;
    memcpy(pClone->m_partSizes, m_partSizes, sizeof(m_partSizes));
    pClone->m_flags = (pClone->m_flags & ~CTLW_MAXIMIZEDCLIP) | (m_flags & CTLW_MAXIMIZEDCLIP);

    if (!(m_flags & CTLW_CLONING_LIVEPREVIEW))
    {
        if (m_pBlurCanvas)
            m_pBlurCanvas->ClearInstructions();
        for (UINT i = 0; i < ARRAYSIZE(m_rgpGlassGeom); i++)
            ReleaseInterface(m_rgpGlassGeom[i]);
        ReleaseInterface(m_pGlassColorRes);
        SetDirtyFlags(CTLW_DIRTY_CLIENTGLASS);
        // PORT10: the accent's too (docs/accent-plan.md). The clone draws with them, and with the glass colour released
        // above; the accent is rebuilt at the next validation.
        if (m_pAccentCanvas)
        {
            m_pAccentCanvas->ClearInstructions();
            ReleaseAccentResources();
            SetDirtyFlags(CTLW_DIRTY_ACCENT);
        }
    }

Cleanup:
    pClone->Release();
    return hr;
}

// 0x7FF72FC0FBC CTopLevelWindow::OnGlobalTimeUpdated
HRESULT CTopLevelWindow::OnGlobalTimeUpdated()
{
    if (m_flags & CTLW_ICONICANIMATION)
        m_pWindowData->m_pIconic->OnGlobalTimeUpdated();
    if (m_cLivePreviewAnimations)
        SetDirtyFlags(CTLW_DIRTY_LIVEPREVIEW);
    return S_OK;
}

// 0x7FF72FC1000 CTopLevelWindow::GetLivePreviewVisual
// What Aero Peek shows for a window: its snapshot (at the restore position when minimized), a live clone, or
// its iconic representation (minimized without a snapshot, or forced iconic). *ppVisual gets a reference.
HRESULT CTopLevelWindow::GetLivePreviewVisual(CWindowData *pWindowData, CTopLevelWindow **ppVisual,
                                              CWindowIconic **ppIconic)
{
    HRESULT hr = S_OK;
    *ppVisual = nullptr;
    *ppIconic = nullptr;

    if (!(pWindowData->m_flags1 & WD1_FORCE_ICONIC))
    {
        CWindowSnapshot *pSnapshot = pWindowData->m_pSnapshot;
        if (pSnapshot)
        {
            CTopLevelWindow *pVisual = static_cast<CTopLevelWindow *>(pSnapshot->m_pWindow);
            RECT rc = pSnapshot->m_pData->m_rcVisual;
            MARGINS clip = pVisual->m_marClip;
            if (pWindowData->IsMinimized())
            {
                hr = pWindowData->GetWindowRestoreRect(&rc, true);
                if (FAILED(hr))
                {
                    MilTrace(hr, 5398);
                    return hr;
                }
            }
            SetLastError(0);
            if (!OffsetRect(&rc, -clip.cxLeftWidth, -clip.cyTopHeight))
            {
                hr = HrFromLastError();
                MilTrace(hr, 5401);
                return hr;
            }
            pVisual->SetOffset((const POINT *)&rc);
            *ppVisual = pVisual;
            pVisual->AddRef();
            return hr;
        }
        if (pWindowData->m_pTopLevel && !pWindowData->IsMinimized())
        {
            hr = pWindowData->m_pTopLevel->CloneVisualTreeForLivePreview(false, false, ppVisual);
            if (FAILED(hr))
                MilTrace(hr, 5408);
            return hr;
        }
    }

    hr = CWindowIconic::Create(pWindowData, ppIconic, true);
    if (FAILED(hr))
    {
        MilTrace(hr, 5387);
        return hr;
    }
    *ppVisual = (*ppIconic)->m_pTopLevel;
    if (*ppVisual)
        (*ppVisual)->AddRef();
    return hr;
}

// 0x7FF72FC1140 CTopLevelWindow::UpdateLivePreviewAnimation
HRESULT CTopLevelWindow::UpdateLivePreviewAnimation()
{
    HRESULT hr;
    switch (m_livePreviewAnimation)
    {
    case LivePreviewAnimation::FlippedHide:
    case LivePreviewAnimation::FlippedShow:
        hr = LivePreviewAnimation_Flipped();
        if (FAILED(hr))
            MilTrace(hr, 4312);
        break;
    case LivePreviewAnimation::NormalToGlass:
    case LivePreviewAnimation::GlassToNormal:
        hr = LivePreviewAnimation_Animated();
        if (FAILED(hr))
            MilTrace(hr, 4317);
        break;
    default:
        hr = E_FAIL;
        MilTrace(hr, 4321);
        break;
    }
    return hr;
}

// 0x7FF72FC1184 CTopLevelWindow::LivePreviewAnimation_Animated
// The fade is applied to the visual's alpha directly, on top of its own opacity.
HRESULT CTopLevelWindow::LivePreviewAnimation_Animated()
{
    double opacity = m_opacity;
    MILCMD_VISUAL_SETALPHA cmd = { MilCmdVisualSetAlpha, 0, 0.0 };
    cmd.alpha = m_pLivePreviewTimeline->GetCurrentOpacity() * opacity;
    HRESULT hr = m_pVisualRes->Send(&cmd, sizeof(cmd));
    if (FAILED(hr))
        MilTrace(hr, 0x10B4);
    else if (m_pLivePreviewTimeline->IsFinished())
        StopLivePreviewAnimation();
    return hr;
}

// 0x7FF72FC135C CTopLevelWindow::UpdateTitle
// Aero Peek shows an MDI child's title on its owner's preview.
HRESULT CTopLevelWindow::UpdateTitle(const WCHAR *pszTitle)
{
    HRESULT hr = S_OK;
    if (m_pTitleText)
    {
        hr = m_pTitleText->SetText(pszTitle);
        if (FAILED(hr))
            MilTrace(hr, 0x131C);
    }
    return hr;
}

// 0x7FF72FC13BC CTopLevelWindow::StartLivePreviewAnimation
// Animations nest (the clock registration is shared with the iconic animation); the fades get Aero Peek's
// durations, the flips none.
HRESULT CTopLevelWindow::StartLivePreviewAnimation(LivePreviewAnimation::Enum animation)
{
    HRESULT hr = S_OK;
    m_livePreviewAnimation = animation;
    if (!m_cLivePreviewAnimations && !(m_flags & CTLW_ICONICANIMATION))
        CDesktopManager::RegisterForGlobalTimeChangeNotification(this);
    m_cLivePreviewAnimations++;

    double duration = 0.0;
    if (m_livePreviewAnimation == LivePreviewAnimation::NormalToGlass)
        duration = CLivePreview::GetAnimationDuration(LivePreviewAnimationDuration::InspectorWindow_NormalToGlass);
    else if (m_livePreviewAnimation == LivePreviewAnimation::GlassToNormal)
        duration = CLivePreview::GetAnimationDuration(LivePreviewAnimationDuration::InspectorWindow_GlassToNormal);

    if (!m_pLivePreviewTimeline)
    {
        m_pLivePreviewTimeline = HeapNew<CLivePreviewTimeline>();
        if (!m_pLivePreviewTimeline)
        {
            hr = E_OUTOFMEMORY;
            MilTrace(hr, 0x11E8);
            return hr;
        }
    }
    m_pLivePreviewTimeline->RestartTimeline(m_livePreviewAnimation, duration);
    return hr;
}

// 0x7FF72FC1948 CTopLevelWindow::CloneVisualTreeForLivePreview
// Aero Peek's clones. With fMeshOnly, only the frame mesh is cloned (as a canvas) and its content replaced by the
// peek instruction (frame without the parts Peek draws itself). Otherwise everything except the client blur is
// cloned; the frame glass only when it has an instruction, which fWithGlass replaces by one with fresh
// colorization resources. VISUAL_STATE_NOCLONE marks what is left out.
HRESULT CTopLevelWindow::CloneVisualTreeForLivePreview(bool fMeshOnly, bool fWithGlass, CTopLevelWindow **ppClone)
{
    HRESULT hr;
    bool fGlass = false;
    BYTE noClone = fMeshOnly ? VISUAL_STATE_NOCLONE : 0;

    if (m_pBlurCanvas)
    {
        fGlass = !fMeshOnly && m_pBlurCanvas->m_instructions.GetCount() != 0;
        m_pBlurCanvas->m_stateFlags = (m_pBlurCanvas->m_stateFlags & ~VISUAL_STATE_NOCLONE) |
                                      (fGlass ? 0 : VISUAL_STATE_NOCLONE);
    }
    // PORT10: the accent canvas (docs/accent-plan.md) too, so that the mesh-only clone's first child stays the mesh.
    CVisual *rgpExcluded[5] = { m_pClientBlurCanvas, m_pIconImage, m_pNCRoot, m_pTitleText, m_pAccentCanvas };
    for (UINT i = 0; i < ARRAYSIZE(rgpExcluded); i++)
    {
        if (rgpExcluded[i])
            rgpExcluded[i]->m_stateFlags = (rgpExcluded[i]->m_stateFlags & ~VISUAL_STATE_NOCLONE) | noClone;
    }
    for (UINT i = 0; i < ButtonCount; i++)
    {
        if (m_rgpButtons[i])
            m_rgpButtons[i]->m_stateFlags = (m_rgpButtons[i]->m_stateFlags & ~VISUAL_STATE_NOCLONE) | noClone;
    }
    if (m_pRootMesh)
        m_pRootMesh->m_fCloneAsCanvas = true;
    m_flags |= CTLW_CLONING_LIVEPREVIEW;

    hr = CloneVisualTree(reinterpret_cast<CVisual **>(ppClone));
    // BUG FIX (udwm.md Â§16.3): the original resets these flags only when the clone succeeded. (The buttons' flags
    // are left as they are, as in the original.)
    m_flags &= ~CTLW_CLONING_LIVEPREVIEW;
    if (m_pRootMesh)
        m_pRootMesh->m_fCloneAsCanvas = false;
    if (FAILED(hr))
    {
        MilTrace(hr, 0x156F);
        goto Cleanup;
    }

    if (fMeshOnly && m_pRootMesh)
    {
        CVisual *pMeshClone = FirstChild((*ppClone)->m_pContentVisual);
        if (pMeshClone)
        {
            CDrawMesh2DInstruction *pInstruction = nullptr;
            hr = pMeshClone->ClearInstructions();
            if (FAILED(hr))
            {
                MilTrace(hr, 0x157C);
                goto Cleanup;
            }
            hr = m_pRootMesh->GetInstructionForLivePreview((m_dwStyle & CTLW_STYLE_MAXIMIZED) == 0, &pInstruction);
            if (FAILED(hr))
            {
                MilTrace(hr, 0x1580);
                goto Cleanup;
            }
            hr = pMeshClone->AddInstruction(pInstruction);
            ReleaseInterface(pInstruction);     // leaked on failure in the original
            if (FAILED(hr))
            {
                MilTrace(hr, 0x1581);
                goto Cleanup;
            }
        }
    }

    if (fGlass && fWithGlass)
    {
        // PORT10: the frame glass follows the accent canvas, when the window has one (docs/accent-plan.md).
        CCanvas *pContentClone = (*ppClone)->m_pContentVisual;
        UINT iGlass = m_pAccentCanvas ? 1 : 0;
        CVisual *pGlassClone = (pContentClone && iGlass < pContentClone->m_children.GetCount())
                                   ? pContentClone->m_children.GetAt(iGlass) : nullptr;
        if (pGlassClone)
        {
            CDrawGlassInstruction *pInstruction = nullptr;
            hr = pGlassClone->ClearInstructions();
            if (FAILED(hr))
            {
                MilTrace(hr, 0x158E);
                goto Cleanup;
            }
            hr = GetGlassInstructionForLivePreview(&pInstruction);
            if (FAILED(hr))
            {
                MilTrace(hr, 0x158F);
                goto Cleanup;
            }
            hr = pGlassClone->AddInstruction(pInstruction);
            ReleaseInterface(pInstruction);     // leaked on failure in the original
            if (FAILED(hr))
            {
                MilTrace(hr, 0x1590);
                goto Cleanup;
            }
        }
    }

Cleanup:
    // BUG FIX (udwm.md Â§16.3): cleared on every path (the original skips this on failure).
    for (UINT i = 0; i < ARRAYSIZE(rgpExcluded); i++)
    {
        if (rgpExcluded[i])
            rgpExcluded[i]->m_stateFlags &= ~VISUAL_STATE_NOCLONE;
    }
    if (m_pBlurCanvas)
        m_pBlurCanvas->m_stateFlags &= ~VISUAL_STATE_NOCLONE;
    return hr;
}

// 0x7FF72FC2000 CTopLevelWindow::OnThumbnailRemoved
// The window's representation changes when its last thumbnail goes (the NC parent then holds only the client
// area, if any).
HRESULT CTopLevelWindow::OnThumbnailRemoved(CThumbnailVisual *pThumbnail)
{
    HRESULT hr = S_OK;
    if (!m_pNCParent)
        return hr;
    hr = m_pNCParent->RemoveChild(pThumbnail);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x5D2);
        return hr;
    }
    if (m_pNCParent->m_children.GetCount() == (m_pClientArea ? 1u : 0u))
    {
        hr = m_pWindowData->NotifyRepresentationChanged();
        if (FAILED(hr))
            MilTrace(hr, 0x5DB);
    }
    return hr;
}

// 0x7FF72FC3078 CTopLevelWindow::OnThumbnailAdded
// Thumbnails registered into this window draw above its client area.
HRESULT CTopLevelWindow::OnThumbnailAdded(CThumbnailVisual *pThumbnail)
{
    HRESULT hr = m_pNCParent->AddChild(pThumbnail, true);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x5B6);
        return hr;
    }
    if (m_pNCParent->m_children.GetCount() == (m_pClientArea ? 1u : 0u) + 1)
    {
        hr = m_pWindowData->NotifyRepresentationChanged();
        if (FAILED(hr))
            MilTrace(hr, 0x5BE);
    }
    return hr;
}

// 0x7FF72FC3EFC CTopLevelWindow::OnParametrizedRenderingChange
HRESULT CTopLevelWindow::OnParametrizedRenderingChange(bool fRenderForCapture, bool fContextualizedOpacity,
                                                       double opacity)
{
    HRESULT hr = SetRenderForCapture(fRenderForCapture);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x1658);
        return hr;
    }
    hr = SetHasContextualizedOpacity(fContextualizedOpacity);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x1659);
        return hr;
    }
    hr = ApplyContextualizedOpacityParameter(opacity);
    if (FAILED(hr))
        MilTrace(hr, 0x165A);
    return hr;
}

// 0x7FF72FD9BB0 CTopLevelWindow::ForceDisconnectClientArea
void CTopLevelWindow::ForceDisconnectClientArea()
{
    if (m_pClientArea)
    {
        CVisual *pParent = m_pClientArea->GetParent();
        if (pParent)
            pParent->RemoveChild(m_pClientArea);
        ReleaseInterface(m_pClientArea);
    }
}

// 0x7FF72FD9BF8 CTopLevelWindow::GetCornerRadius
int CTopLevelWindow::GetCornerRadius() const
{
    if (!(m_pWindowData->m_dwStyle & WS_POPUP))
    {
        WindowFrame *pFrame = ChooseWindowFrame(m_dwStyle, true);
        if (pFrame)
            return pFrame->m_cornerHalf;
    }
    return 0;
}

// 0x7FF72FD9C38 CTopLevelWindow::GetGlassInstructionForLivePreview
// The frame glass with its own colorization resources in live-preview mode.
HRESULT CTopLevelWindow::GetGlassInstructionForLivePreview(CDrawGlassInstruction **ppInstruction)
{
    CGlassColorizationResources *pResources = nullptr;
    WindowFrame *pFrame = ChooseWindowFrame(m_dwStyle, true);
    HRESULT hr = CGlassColorizationResources::Create(GetChannel(), &pResources);
    if (FAILED(hr))
    {
        MilTrace(hr, 0xC99);
    }
    else
    {
        hr = Desk()->SetGlassColorizationColorResource(pResources,
                                                       (m_pWindowData->m_flags1 & WD1_BLURBEHIND_MAXIMIZED) != 0,
                                                       (m_dwStyle & CTLW_STYLE_MAXIMIZED) != 0, true,
                                                       pFrame->m_colorizationAlpha);
        if (FAILED(hr))
        {
            MilTrace(hr, 0xCA1);
        }
        else
        {
            hr = CDrawGlassInstruction::Create(m_rgpGlassGeom[0], m_rgpGlassGeom[1], m_rgpGlassGeom[2],
                                               m_rgpGlassGeom[3], pResources, ppInstruction);
            if (FAILED(hr))
                MilTrace(hr, 0xCA8);
        }
    }
    ReleaseInterface(pResources);
    return hr;
}

// 0x7FF72FD9D5C CTopLevelWindow::LivePreviewAnimation_Flipped
// A window under the peeked one is hidden at once and shown again when the peek fade has finished.
HRESULT CTopLevelWindow::LivePreviewAnimation_Flipped()
{
    HRESULT hr = S_OK;
    if (m_livePreviewAnimation == LivePreviewAnimation::FlippedHide)
    {
        hr = ShowWindow(false);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x109C);
            return hr;
        }
        StopLivePreviewAnimation();
    }
    else if (m_livePreviewAnimation == LivePreviewAnimation::FlippedShow)
    {
        // Shown again once the peek has faded back (the timeline exists from CLivePreview::Initialize).
        if (Desk()->m_pLivePreview->m_pTimeline->IsFinished())
        {
            hr = ShowWindow(true);
            if (FAILED(hr))
            {
                MilTrace(hr, 0x10A4);
                return hr;
            }
            StopLivePreviewAnimation();
        }
    }
    return hr;
}

// 0x7FF72FD9E00 CTopLevelWindow::StartIconicAnimation
void CTopLevelWindow::StartIconicAnimation()
{
    if (!(m_flags & CTLW_ICONICANIMATION))
    {
        if (!m_cLivePreviewAnimations)
            CDesktopManager::RegisterForGlobalTimeChangeNotification(this);
        m_flags |= CTLW_ICONICANIMATION;
    }
}

// WS_EX_NOREDIRECTIONBITMAP, from Windows 8 on (the headers are set to Windows 7).
static const DWORD c_dwExStyleNoRedirectionBitmap = 0x00200000;

// Not in the original: the part of the window, on the screen, that nothing behind it shows through (empty: none). Aero
// Peek leaves out the windows it covers. The client area without the glass extended into it, or with opaque glass the
// whole window. None of it when the client area's alpha counts (the cases of dwmredir's UpdateIgnoreAlphaChannel), for a
// translucent window or one with a region, or without a redirection bitmap (its DirectComposition content may have holes).
RECT CTopLevelWindow::GetOpaqueRect() const
{
    RECT rc = {};
    const CWindowData *pwd = m_pWindowData;
    if (!pwd->m_pWindow || !pwd->m_pWindow->IsGDIContentOpaque() || (pwd->m_flags1 & WD1_BLURBEHIND) ||
        pwd->HasAccent() || pwd->m_pClipResource || (pwd->m_dwExStyle & c_dwExStyleNoRedirectionBitmap))
        return rc;
    if ((m_dwStyle & CTLW_STYLE_FRAMES) && IsFrameGlassOpaque())
        return GetActualWindowRect(false, true);

    rc = pwd->m_rcVisual;
    rc.left += m_marGlass.cxLeftWidth;
    rc.top += m_marGlass.cyTopHeight;
    rc.right -= m_marGlass.cxRightWidth;
    rc.bottom -= m_marGlass.cyBottomHeight;
    return rc;
}

// 0x7FF72FD9E34 CTopLevelWindow::GetLivePreviewWindowRect
// The visible window rectangle, plus its drop shadow unless it is a clipped maximized window.
RECT CTopLevelWindow::GetLivePreviewWindowRect(bool fIncludeShadow) const
{
    RECT rc = GetActualWindowRect(false, true);
    if (fIncludeShadow && !(m_flags & CTLW_MAXIMIZEDCLIP))
    {
        rc.left -= m_partSizes[0];
        rc.top -= m_partSizes[2];
        rc.right += m_partSizes[1];
        rc.bottom += m_partSizes[3];
    }
    return rc;
}
