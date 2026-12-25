#pragma once

#include "CVisual.h"
#include "CBitmapSourceArray.h"
#include "CLivePreviewTimeline.h"

class CBitmapSource;
class CButton;
class CCanvas;
class CClientArea;
class CDrawGlassInstruction;
class CGlassColorizationParameters;
class CGlassColorizationResources;
class CImage;
class CMesh2DVisual;
class CMeshImage;
class CText;
class CThumbnailVisual;
class CTopLevelMesh2DVisual;
class CWindowData;
class CWindowIconic;
struct NCADORNMENT_INFO;

// CTopLevelWindow dirty bits (on top of CVisual's). ValidateVisual handles them in a fixed order.
enum : DWORD
{
    CTLW_DIRTY_NCLAYOUT       = 0x1000,     // position the caption elements and the frame parts
    CTLW_DIRTY_CLIENTMARGINS  = 0x2000,
    CTLW_DIRTY_CLIENTGLASS    = 0x4000,     // DwmExtendFrameIntoClientArea margins
    CTLW_DIRTY_STYLE          = 0x8000,
    CTLW_DIRTY_TITLE          = 0x10000,
    CTLW_DIRTY_ICON           = 0x20000,
    CTLW_DIRTY_SCALE          = 0x40000,
    CTLW_DIRTY_CLIENTBLUR     = 0x80000,    // DwmEnableBlurBehindWindow
    CTLW_DIRTY_COLORIZATION   = 0x100000,
    CTLW_DIRTY_THEME          = 0x200000,   // theme, metrics or system colours changed
    CTLW_DIRTY_CLIENTAREA     = 0x400000,
    CTLW_DIRTY_LIVEPREVIEW    = 0x800000,   // a live-preview animation is running
    CTLW_DIRTY_SHADOW         = 0x1000000,  // the drop-shadow setting changed
    CTLW_DIRTY_GDISURFACE     = 0x2000000,
    CTLW_DIRTY_CONTENTBOUNDS  = 0x4000000,
    CTLW_DIRTY_ACCENT         = 0x8000000,  // PORT10: the accent policy, or the window region it is clipped to

    CTLW_DIRTY_MARGINSANDSTYLE = CTLW_DIRTY_CLIENTMARGINS | CTLW_DIRTY_CLIENTGLASS | CTLW_DIRTY_STYLE |
                                 CTLW_DIRTY_CLIENTAREA,
};

// CTopLevelWindow::m_flags bits.
enum : BYTE
{
    CTLW_INPUTTRANSFORM_IDENTITY = 0x01,    // win32k has the identity input transform
    CTLW_REGION_NONE             = 0x02,    // the window region is cleared (no outside margins)
    CTLW_MAXIMIZEDCLIP           = 0x04,    // m_marClip is in use: the maximized window overhangs its monitor
    CTLW_CLONE                   = 0x08,    // a clone (CloneVisualTree): only the base validation runs
    CTLW_CLONING_LIVEPREVIEW     = 0x10,    // inside CloneVisualTreeForLivePreview
    CTLW_ICONIC                  = 0x20,    // the visual of a CWindowIconic: no window region, no SWR notification
    CTLW_ICONICANIMATION         = 0x40,    // registered for the clock on behalf of the CWindowIconic
};

// The style mask (GetCurrentStyle, m_dwStyle). The button "exists" and "enabled" bits are in the button table.
enum : UINT
{
    CTLW_STYLE_NCRENDERING   = 0x01,
    CTLW_STYLE_TOOLFRAME     = 0x02,        // small-caption (tool window) frame
    CTLW_STYLE_FRAME         = 0x04,        // normal frame
    CTLW_STYLE_FRAMES        = CTLW_STYLE_TOOLFRAME | CTLW_STYLE_FRAME,
    CTLW_STYLE_CAPTIONTEXT   = 0x08,
    CTLW_STYLE_MAXIMIZED     = 0x20,
    CTLW_STYLE_ACTIVE        = 0x40,
    CTLW_STYLE_SYSMENU       = 0x80,        // the icon opens the system menu (WTNCA_NOSYSMENU clear)
    CTLW_STYLE_MINEXISTS     = 0x100,
    CTLW_STYLE_MAXEXISTS     = 0x200,
    CTLW_STYLE_CLOSEEXISTS   = 0x400,
    CTLW_STYLE_HELPEXISTS    = 0x800,
    CTLW_STYLE_MINENABLED    = 0x1000,
    CTLW_STYLE_MAXENABLED    = 0x2000,
    CTLW_STYLE_CLOSEENABLED  = 0x4000,
    CTLW_STYLE_HELPENABLED   = 0x8000,
    CTLW_STYLE_ICON          = 0x10000,     // the icon is drawn (WTNCA_NODRAWICON clear)
    CTLW_STYLE_RTL           = 0x20000,     // mirrored layout
    CTLW_STYLE_MINIMIZED     = 0x40000,
    CTLW_STYLE_RTLREADING    = 0x80000,     // the layout direction differs from WS_EX_RTLREADING
    CTLW_STYLE_RIGHTALIGN    = 0x100000,    // WS_EX_RIGHT
    CTLW_STYLE_FLIP3D        = 0x200000,
};

// docs/CTopLevelWindow.md: the composition visual of one top-level window (or of a clone of one): client area,
// frame parts, glass, caption text, icon and caption buttons, all derived from the window's CWindowData.
class CTopLevelWindow : public CVisual
{
public:
    static const UINT c_cNonClientParts = 27;
    static const UINT c_cWindowFrames = 8;

    enum ButtonType
    {
        ButtonHelp = 0,
        ButtonMinimize = 1,
        ButtonMaximize = 2,
        ButtonClose = 3,
        ButtonCount = 4,
    };

    // The 27 frame parts (m_rgpParts, WindowFrame::m_parts). Names are from their layout (guess).
    enum NCAreaPart
    {
        PartEnvironmentMap = 0,
        PartHighlightLeft = 1,          // 1, 2: the caption highlight, clipped to the frame shape
        PartHighlightRight = 2,
        PartSideHighlightLeft = 3,
        PartSideHighlightRight = 4,
        PartTopLeft = 5,                // 5..12: the glass frame as a 3x3 grid without its centre
        PartTop = 6,
        PartTopRight = 7,
        PartLeft = 8,
        PartRight = 9,
        PartBottomLeft = 10,
        PartBottom = 11,
        PartBottomRight = 12,
        PartHighlightRectLeft = 13,     // 13, 14: the caption highlight, unclipped
        PartHighlightRectRight = 14,
        PartBorderTopLeft = 15,         // 15..22: the frame border, same grid
        PartBorderTop = 16,
        PartBorderTopRight = 17,
        PartBorderLeft = 18,
        PartBorderRight = 19,
        PartBorderBottomLeft = 20,
        PartBorderBottom = 21,
        PartBorderBottomRight = 22,
        PartShadowLeft = 23,            // 23..26: the drop shadow outside the frame
        PartShadowRight = 24,
        PartShadowTop = 25,
        PartShadowBottom = 26,
    };

    // The bitmaps of one frame kind (s_rgpwfWindowFrames, docs "WindowFrame").
    struct WindowFrame
    {
        // The glyphs of one DPI size.
        struct DPIImages
        {
            CBitmapSourceArray m_rgGlyph[5];    // close, help, maximize, minimize, restore (alternate)
        };

        CBitmapSourceArray m_rgCaptionStrip[4]; // +0x00 4-state button backgrounds
        CBitmapSource *m_pGlowClose;            // +0x80
        CBitmapSource *m_pGlow;                 // +0x88 the other buttons
        DPIImages m_dpi[4];                     // +0x90
        CBitmapSource *m_parts[27][2];          // +0x310 [part][0 = with drop shadows, 1 = without (or NULL)]
        COLORREF m_crCaptionText;               // +0x4C0
        CBitmapSource *m_pCaptionGlow;          // +0x4C8
        float m_captionGlowOpacity;             // +0x4D0
        float m_envMapOpacity;                  // +0x4D4
        float m_highlightOpacity;               // +0x4D8
        float m_highlightOpacityRight;          // +0x4DC
        float m_sideHighlightOpacity;           // +0x4E0
        float m_colorizationAlpha;              // +0x4E4
        int m_cornerHalf;                       // +0x4E8 the corner ellipse is 2x this

        ~WindowFrame();
    };

    static HRESULT Create(MIL_CHANNEL__ *const pChannel, CTopLevelWindow **ppWindow);
    static UINT GetCurrentStyle(const CWindowData *pWindowData, bool fForce);
    static void CalculateOutsideMargins(CWindowData *pWindowData, UINT style, MARGINS *pMargins);
    static HRESULT EnsureImages(MIL_CHANNEL__ *const pChannel);
    static void CleanupThemeStatics();
    static void ReadSystemColors();
    static HRESULT ReadSystemMetrics();
    static HRESULT GetLivePreviewVisual(CWindowData *pWindowData, CTopLevelWindow **ppVisual,
                                        CWindowIconic **ppIconic);
    static HRESULT CreateBitmapsFromAtlasImageStrip(void *const hTheme, int iPartId, UINT cStates, MARGINS *pMargins,
                                                    CBitmapSource **ppBitmaps);
    static HRESULT CreateBitmapsFromAtlasImageStrip(void *const hTheme, int iPartId, UINT cStates, MARGINS *pMargins,
                                                    DynArray<CBitmapSource *> &bitmaps);

    // vtable (CVisual's slots 0..18, then slot 19)
    HRESULT ValidateVisual() override;                                          // 3
    HRESULT UpdateLayout() override;                                            // 6
    bool DoHitTest(const POINT &pt, CVisual **ppHit, UINT *pTag) override;     // 11
    HRESULT OnGlobalTimeUpdated() override;                                     // 12
    HRESULT CloneVisualTree(CVisual **ppClone) override;                        // 15
protected:
    virtual HRESULT Initialize(MIL_CHANNEL__ *const pChannel, bool fClone);     // 19
    using CVisual::Initialize;

public:
    CMeshImage *GetLastNonClientMeshImage();
    void SetWindowData(CWindowData *pWindowData);
    HRESULT ShowWindow(bool fShow);
    RECT GetActualWindowRect(bool fOrigin, bool fUseClip) const;
    RECT GetLivePreviewWindowRect(bool fIncludeShadow) const;
    RECT GetOpaqueRect() const;
    int GetCornerRadius() const;

    void OnWindowStyleUpdated();
    void OnTitleUpdated();
    void OnSourceConstantAlphaUpdated();
    void OnColorizationUpdated();
    void OnContentBoundsUpdated();
    void OnIconUpdated();
    void OnBlurBehindUpdated();
    void OnGDISurfaceChange();
    HRESULT OnWindowSizeUpdated();
    void OnOffsetUpdated();
    void OnClientAreaUpdated();
    void OnWindowScaleUpdated();
    void OnClientGlassUpdated();
    void OnClientMarginsUpdated();
    void OnSettingsUpdated(ULONG flags);
    void OnClipUpdated();
    void OnAccentPolicyUpdated();   // PORT10
    bool ComputeInflatedWindowRect(bool fScreen, RECT *prc) const; // PORT10
    HRESULT OnParametrizedRenderingChange(bool fRenderForCapture, bool fContextualizedOpacity, double opacity);
    HRESULT OnThumbnailAdded(CThumbnailVisual *pThumbnail);
    HRESULT OnThumbnailRemoved(CThumbnailVisual *pThumbnail);
    void ForceDisconnectClientArea();
    void NotifyMouseLeave();
    void HitTestQuery(const POINT &pt, bool fButtonDown, UINT hitTest, UINT *pHitTest);
    void GetTitleBarInfo(TITLEBARINFOEX *pInfo, bool *pfHandled);
    HRESULT NcAdornmentInfoQuery(NCADORNMENT_INFO *pInfo);
    HRESULT UpdateTitle(const WCHAR *pszTitle);
    HRESULT UpdateOcclusionHints();

    HRESULT StartLivePreviewAnimation(LivePreviewAnimation::Enum animation);
    void StopLivePreviewAnimation();
    void StartIconicAnimation();
    void StopIconicAnimation();
    HRESULT CloneVisualTreeForLivePreview(bool fMeshOnly, bool fWithGlass, CTopLevelWindow **ppClone);
    HRESULT GetGlassInstructionForLivePreview(CDrawGlassInstruction **ppInstruction);

protected:
    CTopLevelWindow();
    ~CTopLevelWindow() override;

    template <typename T, typename... Args> friend T *HeapNew(Args... args);
    friend class CAnimatedGlassSheet;   // reads the frame parts (GetWindowFramePart is private in the original too)

private:
    static HRESULT EnsureWindowFrames();
    static CBitmapSource *GetWindowFramePart(WindowFrame *pFrame, UINT part);
    static HRESULT CreateBitmapFromAtlas(void *const hTheme, int iPartId, MARGINS *pMargins, CBitmapSource **ppBitmap);
    static HRESULT GetNCAreaHorizontalStripHelper(void *hTheme, int iPartId, int cxCap, NCAreaPart left,
                                                  NCAreaPart center, NCAreaPart right, WindowFrame *pFrameA,
                                                  WindowFrame *pFrameB);
    static HRESULT GetNCAreaHelper(void *hTheme, const int *rgParts, const int *rgStates, WindowFrame *pFrameA,
                                   WindowFrame *pFrameB);
    static void SetSizingMargins(WindowFrame *pFrameA, WindowFrame *pFrameB, UINT part, MARGINS margins);
    static HRESULT CreateGlyphsFromAtlas(void *const hTheme);
    static HRESULT CreateNCButtons(void *const hTheme, WindowFrame *pFrameA, WindowFrame *pFrameB);
    static HRESULT CreateButtonGlowsFromAtlas(void *const hTheme);
    static UINT MapPartId(UINT iPartId, UINT index);

    bool UpdateStyle();
    bool IsSheetOfGlass();
    bool UpdateMargins();
    HRESULT UpdateMarginsAndStyle(bool fThemeChanged, bool fShadowChanged, bool *pfMarginsChanged,
                                  bool *pfStyleChanged, bool *pfFrameChanged);
    bool UpdateMarginsDependentOnStyle();
    HRESULT UpdateTitle();
    void ChangeMouseOver(CVisual *pVisual);
    void UpdateCapturedButton(UINT hitTest);
    HRESULT UpdateIcon();
    HRESULT UpdateEnvironmentMapViewPort();
    WindowFrame *ChooseWindowFrame(UINT style, bool fForce) const;
    bool IsFrameGlassOpaque() const;
    HRESULT UpdateBlurBehind();
    HRESULT UpdateColorizationColor();
    HRESULT EnsureClientAreaNode();
    HRESULT UpdateHighlights();
    HRESULT SetHighlightGeometry(const RECT &rc, const MilPointAndSizeL &viewport, HRGN hrgnRing, NCAreaPart rectPart,
                                 NCAreaPart part, bool fMirror, UINT lineCreate, UINT lineCombine);
    void UpdateSideHighlights();
    HRESULT UpdatePinnedParts();
    HRESULT UpdateButtonVisuals(const WindowFrame *pFrame);
    HRESULT EnsureNonClientAreaButton(ButtonType type);
    HRESULT UpdateWindowVisuals();
    HRESULT UpdateNCAreaPositionsAndSizes();
    HRESULT UpdateNCAreaButton(ButtonType type, int cy, int top, int *pRight);
    HRESULT UpdateNCAreaHighlightGeometry(HRGN *phrgn);
    HRESULT ApplyMaximizedClip(HRGN hrgn);
    HRESULT UpdateNCAreaGeometry();
    HRESULT CreateGlassBand(const RECT &rc, HRGN hrgnOutline, CResource **ppGeometry, const UINT lines[3]);
    HRESULT UpdateClientAreaBounds();
    HRESULT UpdateClientBlur();
    HRESULT UpdateAccent();         // PORT10, as the accent's others below
    HRESULT RemoveAccent();
    HRESULT EnsureAccentCanvas();
    HRESULT CreateAccentGeometry(CResource **ppGeometry);
    HRESULT ShowAccentEnvMap(CResource *pGeometry);
    HRESULT RemoveAccentEnvMap();
    HRESULT GetAccentColorization(CGlassColorizationParameters parameters, DWORD argbTint,
                                  CGlassColorizationResources **ppColorization);
    HRESULT DrawAccentGlass(CResource *pGeometry, const CGlassColorizationParameters &parameters, DWORD argbTint);
    HRESULT UpdateAccentBrush(const float rgba[4]);
    HRESULT DrawAccentFill(CResource *pGeometry, const CGlassColorizationParameters &parameters, DWORD argbColor);
    HRESULT UpdateAccentShadows();  // PORT10
    void RemoveAccentShadows();     // PORT10
    void ReleaseAccentResources();  // PORT10
    void UpdateWindowRegion();
    HRESULT UpdateGDISurface();
    HRESULT UpdateInputTransform();
    void UpdateWindowScale();
    void UpdateEnvironmentMapVisuals(CImage *pImage, bool fUnused);
    bool GetMonitorRect(const RECT *prcWindow, RECT *prcMonitor);
    HRESULT UpdateClientAreaMaximizedClip();
    HRESULT UpdateLivePreviewAnimation();
    HRESULT LivePreviewAnimation_Animated();
    HRESULT LivePreviewAnimation_Flipped();

public:
    static CBitmapSource *s_pbsNonClientAtlas;          // 0x7FF72FE90E8
    static CBitmapSource *s_pbsEnvironmentMap;          // 0x7FF72FE90F0
    static MARGINS s_marMinInflationThickness;          // 0x7FF72FE9110
    static DynArray<WindowFrame *> s_rgpwfWindowFrames; // 0x7FF72FE9120

    BYTE m_flags;                                   // +0xE0
    UINT m_cLivePreviewAnimations;                  // +0xE4
    LivePreviewAnimation::Enum m_livePreviewAnimation;  // +0xE8
    CCanvas *m_pContentVisual;                      // +0xF0
    CTopLevelMesh2DVisual *m_pRootMesh;             // +0xF8
    CCanvas *m_pBlurCanvas;                         // +0x100
    CCanvas *m_pClientBlurCanvas;                   // +0x108
    CImage *m_pEnvMapImage;                         // +0x110
    CMeshImage *m_rgpParts[c_cNonClientParts];      // +0x118
    CClientArea *m_pClientArea;                     // +0x1F0
    CButton *m_rgpButtons[ButtonCount];             // +0x1F8 help, minimize, maximize, close
    CText *m_pTitleText;                            // +0x218
    CImage *m_pIconImage;                           // +0x220
    CCanvas *m_pNCParent;                           // +0x228 the client area and thumbnails
    CCanvas *m_pNCRoot;                             // +0x230 inset by the client margins
    CResource *m_rgpGlassGeom[4];                   // +0x238 top, left, right, bottom
    CResource *m_pClientBlurGeom;                   // +0x258
    CGlassColorizationResources *m_pGlassColorRes;  // +0x260
    UINT m_dwStyle;                                 // +0x268 GetCurrentStyle
    MARGINS m_marClient;                            // +0x26C the client area's insets (CWindowData +0x40)
    MARGINS m_marGlass;                             // +0x27C the client area plus its glass
    MARGINS m_marOutside;                           // +0x28C the glass outside the window frame (<= 0)
    MARGINS m_marClip;                              // +0x29C the part of a maximized window off its monitor
    int m_partSizes[4];                             // +0x2AC shadow sizes: left, right, top, bottom
    CLivePreviewTimeline *m_pLivePreviewTimeline;   // +0x2C0
    CWindowData *m_pWindowData;                     // +0x2C8 not owned
    CVisual *m_pMouseOverVisual;                    // +0x2D0
    CButton *m_pCapturedButton;                     // +0x2D8
    // PORT10: not in the original. The accent (docs/accent-plan.md), only while the window has one (UpdateAccent).
    CCanvas *m_pAccentCanvas;                       // +0x2E0 the bottom child of the content visual
    CImage *m_pAccentEnvMapImage;                   // +0x2E8 state 3 (not 4): the glass's environment map
    CResource *m_pAccentBrush;                      // +0x2F0 states 1 and 2: the fill
    CGlassColorizationResources *m_pAccentColorRes; // +0x2F8 states 3 and 4 with a tint: the glass colour
    CMesh2DVisual *m_pAccentShadowMesh;             // +0x300 the drop shadows, the bottom child of the accent canvas
    CMeshImage *m_rgpAccentShadows[4];              // +0x308 left, top, right, bottom, in m_pAccentShadowMesh
};
static_assert(offsetof(CTopLevelWindow, m_flags) == 0xE0, "CTopLevelWindow layout");
static_assert(offsetof(CTopLevelWindow, m_cLivePreviewAnimations) == 0xE4, "CTopLevelWindow layout");
static_assert(offsetof(CTopLevelWindow, m_pContentVisual) == 0xF0, "CTopLevelWindow layout");
static_assert(offsetof(CTopLevelWindow, m_rgpParts) == 0x118, "CTopLevelWindow layout");
static_assert(offsetof(CTopLevelWindow, m_pClientArea) == 0x1F0, "CTopLevelWindow layout");
static_assert(offsetof(CTopLevelWindow, m_pTitleText) == 0x218, "CTopLevelWindow layout");
static_assert(offsetof(CTopLevelWindow, m_rgpGlassGeom) == 0x238, "CTopLevelWindow layout");
static_assert(offsetof(CTopLevelWindow, m_dwStyle) == 0x268, "CTopLevelWindow layout");
static_assert(offsetof(CTopLevelWindow, m_marClip) == 0x29C, "CTopLevelWindow layout");
static_assert(offsetof(CTopLevelWindow, m_pLivePreviewTimeline) == 0x2C0, "CTopLevelWindow layout");
static_assert(offsetof(CTopLevelWindow, m_pCapturedButton) == 0x2D8, "CTopLevelWindow layout");
static_assert(offsetof(CTopLevelWindow, m_pAccentCanvas) == 0x2E0, "CTopLevelWindow layout");
static_assert(offsetof(CTopLevelWindow, m_pAccentShadowMesh) == 0x300, "CTopLevelWindow layout");
static_assert(sizeof(CTopLevelWindow) == 0x328, "CTopLevelWindow layout");

static_assert(sizeof(CTopLevelWindow::WindowFrame::DPIImages) == 0xA0, "DPIImages layout");
static_assert(offsetof(CTopLevelWindow::WindowFrame, m_pGlowClose) == 0x80, "WindowFrame layout");
static_assert(offsetof(CTopLevelWindow::WindowFrame, m_dpi) == 0x90, "WindowFrame layout");
static_assert(offsetof(CTopLevelWindow::WindowFrame, m_parts) == 0x310, "WindowFrame layout");
static_assert(offsetof(CTopLevelWindow::WindowFrame, m_crCaptionText) == 0x4C0, "WindowFrame layout");
static_assert(offsetof(CTopLevelWindow::WindowFrame, m_pCaptionGlow) == 0x4C8, "WindowFrame layout");
static_assert(offsetof(CTopLevelWindow::WindowFrame, m_colorizationAlpha) == 0x4E4, "WindowFrame layout");
static_assert(offsetof(CTopLevelWindow::WindowFrame, m_cornerHalf) == 0x4E8, "WindowFrame layout");
static_assert(sizeof(CTopLevelWindow::WindowFrame) == 0x4F0, "WindowFrame layout");
