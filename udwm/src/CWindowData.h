#pragma once

#include "DynArrayImpl.h"
#include "dwmredir.h"

class CBaseObject;
class CBitmapSource;
class CResource;
class CTopLevelWindow;
class CTopLevelWindow3D;
class CWindowSnapshot;
class CWindowIconic;
class CSecondaryWindowRepresentation;
class CThumbnailData;
class CWindowData;

// WindowRepresentationType
enum WindowRepresentationType
{
    WindowRepresentationNone = 0,
    WindowRepresentationLive = 1,       // the window's CTopLevelWindow
    WindowRepresentationSnapshot = 2,   // CWindowSnapshot
    WindowRepresentationIconic = 3,     // CWindowIconic
};

// docs/CWindowRepresentation.md: which record and which representation of it.
struct CWindowRepresentation
{
    CWindowData *GetRepresentationWindowData() const;

    CWindowData *m_pWindowData;
    WindowRepresentationType m_type;
};

// CWindowData::m_flags0..m_flags4 bits (docs/CWindowData.md "Flag bytes").
enum : BYTE
{
    WD0_VISIBLE                 = 0x01,
    WD0_FOREGROUND              = 0x02,
    WD0_SPRITE_DESTROY_PENDING  = 0x04,
    WD0_DPIAWARE                = 0x08,
    WD0_NCRENDERING             = 0x10,
    WD0_TRANSITIONS_DISABLED    = 0x20,
    WD0_ANIMATIONS_DISABLED     = 0x40,
    WD0_GHOST                   = 0x80,

    WD1_RTL_NONCLIENT           = 0x01,
    WD1_FORCE_ICONIC            = 0x02,
    WD1_IN_FLIP3D               = 0x04,
    WD1_MAXIMIZED               = 0x08,
    WD1_BLURBEHIND              = 0x10,
    WD1_BLURBEHIND_MAXIMIZED    = 0x20,
    WD1_DXCONTENT               = 0x40,
    WD1_GDI_OPAQUE              = 0x80,

    WD2_TRACKS_OWNED            = 0x01,
    WD2_IN_OWNER_SWR            = 0x02,
    WD2_HAS_ICONIC_BITMAP       = 0x04, // DWMWA_HAS_ICONIC_BITMAP: the app supplies iconic bitmaps
    WD2_ICONIC_DISPLAYFRAME     = 0x08, // DWM_SIT_DISPLAYFRAME of the last iconic bitmap
    WD2_ICONIC_REQUEST_PENDING  = 0x10, // WM_DWMSENDICONICTHUMBNAIL sent, no answer yet
    WD2_ICONIC_REQUEST_EXPIRED  = 0x20, // the request timed out (10 s); the icon is shown
    WD2_SQM_TRACKED             = 0x40,
    WD2_EXCLUDED_FROM_PEEK      = 0x80,

    WD3_PEEK_NO_CLONE_B         = 0x01, // Aero Peek: no glass clone (no caption, a region, a tool window, ...)
    WD3_PEEK_NO_CLONE_A         = 0x02, // Aero Peek: no fading clone (over the limits, or covered)
    WD3_INIT_CONTEXTUAL_OPACITY = 0x04,
    WD3_SQM_ELIGIBLE            = 0x08,
    WD3_DEVICE_BITMAP           = 0x10,
    WD3_SKIP_RESTORE_TRANSITION = 0x40, // restored from Aero Peek: no restore animation
    WD3_FORCE_ACTIVE_APPEARANCE = 0x80,

    WD4_PROTECTED_CONTENT       = 0x01,
    WD4_DISALLOW_PEEK           = 0x02,
    WD4_PARAMETRIZED_RENDERING  = 0x04,
    WD4_RENDER_FOR_CAPTURE      = 0x08,
    WD4_NEEDS_CONTEXTUAL_OPACITY = 0x10,
    // PORT10: not in the original (10240 keeps it in CWindowData+556 bit 0): shown but not to be seen. The window keeps
    // its visual in the scene, hidden (CTopLevelWindow::ShowWindow). Never set on Windows 7.
    WD4_CLOAKED                 = 0x20,
    // PORT10: not in the original: m_crImmersiveIconic holds the immersive window's iconic colour (the shell's, or its
    // logo's). Never set on Windows 7.
    WD4_IMMERSIVE_ICONIC_COLOR  = 0x40,
};

// PORT10: the ExStyle2 bit of an immersive window (10240 udwm CWindowData::IsImmersiveWindow 0x180017EE0).
const DWORD c_dwExStyle2Immersive = 0x400000;

// PORT10: CWindowData::m_transitionTarget, 10240's DWMTRANSITION_TARGET and its flags, as the kernel sends them
// (docs/CTransitionScheduler.md).
const DWORD TRANSITION_TARGET_MASK = 0xFFF;
const DWORD TRANSITION_TARGET_NONE = 0xFFF;
enum : DWORD
{
    TRANSITION_GUTTER_RIGHT     = 0x00008000,   // the transitions' gutter bitmap is drawn right of the window
    TRANSITION_GUTTER_LEFT      = 0x00010000,   // ... and left of it (10240 udwm 0x18008C4D4)
    TRANSITION_NO_SNAPSHOT      = 0x00080000,   // an exit target without a snapshot
    TRANSITION_END_RECT         = 0x00800000,   // m_rgTransitionRects[3] is the end rectangle
    TRANSITION_BEGIN_RECT       = 0x01000000,   // m_rgTransitionRects[1] is the begin rectangle
    TRANSITION_KEPT             = 0x02000000,   // survives a new target
    TRANSITION_SNAPSHOT_TAKEN   = 0x04000000,
    TRANSITION_ENTER            = 0x10000000,
    TRANSITION_EXIT             = 0x20000000,
    TRANSITION_STICKY           = 0x40000000,   // not reset when a storyboard ends
    TRANSITION_OWNED            = 0x80000000,   // an owned window that moves with its owner (DwmTransitionOwnedWindow)
};

// PORT10: CWindowData::m_transitionFlags (docs/CTransitionScheduler.md).
enum : BYTE
{
    WDT_BEGIN_SHOWN             = 0x01, // shown (visible, not cloaked) when tracking began
    WDT_SNAPSHOT                = 0x02, // the scheduler took m_pSnapshot (an exit target) and clears it
    WDT_BEGIN_RECORDED          = 0x04, // m_rcTransitionBegin and WDT_BEGIN_SHOWN hold this setup's begin state
};

// PORT10: what udwm reads of an ACCENT_POLICY (dwmredir.h; docs/accent-plan.md section 3 and decisions 5 to 8). States 1
// to 4 draw; 0 and any other draw nothing. Only 19041's state 4 reaches the record (platform/Accent.h, section 9).
enum : DWORD
{
    ACCENT_STATE_OPAQUE         = 1,    // an opaque fill of the colour
    ACCENT_STATE_TRANSLUCENT    = 2,    // a fill of the colour at its alpha
    ACCENT_STATE_GLASS          = 3,    // Windows 7 glass (10240: a blur of what is behind)
    ACCENT_STATE_ACRYLIC        = 4,    // 19041: acrylic, drawn as 3 without the environment map (platform/Accent.h)

    ACCENT_FLAG_COLOR           = 0x02, // the colour is the application's (state 2), a tint (state 3)
    ACCENT_FLAG_ALL_MONITORS    = 0x04, // states 1 and 2: the fill covers every monitor instead of the window
    ACCENT_FLAG_SKIP_ORIGIN     = 0x08, // with 0x04, not the monitor at (0, 0); nothing is occluded
    ACCENT_FLAG_CLIP            = 0x10, // clipped to the window region
    ACCENT_FLAG_SHADOW_LEFT     = 0x20, // a drop shadow outside the left edge
    ACCENT_FLAG_SHADOW_TOP      = 0x40, // ... the top edge
    ACCENT_FLAG_SHADOW_RIGHT    = 0x80, // ... the right edge
    ACCENT_FLAG_SHADOW_BOTTOM   = 0x100,// ... the bottom edge (alone, it draws nothing)
    ACCENT_FLAG_NO_FILL         = 0x800,// the fill and the tint have no opacity
};

// docs/CWindowData.md: the per-window record CWindowList keeps in sync with dwmredir's IDwmWindow.
class CWindowData
{
public:
    CWindowData();

    HRESULT SetTitle(const WCHAR *pszTitle, int cch);
    void ForceDisconnectClientNode();
    void EstablishPixelAlignedScale(bool *pfChanged);
    HRESULT OnWindowSizeUpdated();
    HRESULT NotifySWROfMarginOrSizeChange(bool fLive, bool fIconic);
    void OnWindowStyleUpdated();
    void OnColorizationUpdated();
    HRESULT OnVisibilityUpdated();
    void SetInFlip3D(bool fInFlip3D);
    POINT GetOffsetToOwner();
    CWindowData *GetMDIOwner();
    HRESULT GetWindowRestoreRect(RECT *prc, bool fUseSnapshotMonitor);

    void ClearSnapshot(bool fNotify, bool fUnused);
    HRESULT SnapshotWindow();
    WindowRepresentationType GetIdealWindowRepresentationType() const;
    bool HasNonTrivialRepresentation() const;
    void GetIdealWindowRepresentation(bool fForceLive, CWindowRepresentation *pRepresentation);
    CWindowData *GetRepresentationWindowData(WindowRepresentationType type);
    HRESULT AddSecondaryWindowRepresentationToPrimary(CSecondaryWindowRepresentation *pSWR);
    HRESULT AddSecondaryWindowRepresentation(CSecondaryWindowRepresentation *pSWR, WindowRepresentationType type,
                                             bool fAddToList);
    void RemoveSecondaryWindowRepresentation(CSecondaryWindowRepresentation *pSWR, WindowRepresentationType type,
                                             bool fRemoveFromList);
    void RemoveSecondaryWindowRepresentation(CSecondaryWindowRepresentation *pSWR);
    HRESULT ChangeSecondaryWindowRepresentation(CSecondaryWindowRepresentation *pSWR,
                                                CWindowRepresentation *pOldRepresentation);
    HRESULT CreateOrUpdateGDIClientAreaBrush(const CResource *pOpacity, CResource **ppBrush);

    void CheckOwnedWindowEligibility();
    void CheckOwnedWindowEligibilityForOwner();
    void TrackOwnedWindows(bool fTrack);
    bool ShouldBeIncludedInOwnerSWR() const;
    void UpdateOwnerLists(bool fIncluded);
    HRESULT NotifyRepresentationChanged();
    bool IsSimpleClientArea();

    bool IsMinimized() const { return (m_dwStyle & WS_MINIMIZE) != 0; }
    bool IsVisible() const { return (m_flags0 & WD0_VISIBLE) != 0; }
    bool IsCloaked() const { return (m_flags4 & WD4_CLOAKED) != 0; }   // PORT10
    bool IsImmersiveWindow() const;     // PORT10
    bool HasAccent() const { return m_accent.dwState >= ACCENT_STATE_OPAQUE && m_accent.dwState <= ACCENT_STATE_ACRYLIC; }   // PORT10
    // PORT10: the accent is clipped: to the window region with flag 0x10, else to m_rcAccentBlur when it is not empty
    // (docs/accent-plan.md section 3). A clipped accent draws no occlusion, no monitor fills and no shadows.
    bool IsAccentClipped() const
    {
        return (m_accent.dwFlags & ACCENT_FLAG_CLIP) ? m_pClipResource != nullptr : !IsRectEmpty(&m_rcAccentBlur);
    }

    LIST_ENTRY m_link;                          // +0x00 window list (bottom to top)
    WCHAR *m_pszTitle;                          // +0x10 m_szTitleInline or a heap buffer
    IDwmWindow *m_pWindow;                      // +0x18 NULL once destroyed
    HSPRITE m_hSprite;                          // +0x20
    HWND m_hwnd;                                // +0x28 NULL for HWND-less sprites
    RECT m_rcVisual;                            // +0x30 DPI-scaled, offset-corrected window rect
    int m_margClientScaled[4];                  // +0x40 left, right, top, bottom
    int m_margGlassScaled[4];                   // +0x50 left, right, top, bottom
    int m_nBorderThicknessScaled;               // +0x60
    DWORD m_dwStyle;                            // +0x64
    DWORD m_dwExStyle;                          // +0x68
    DWORD m_dwClsStyle;                         // +0x6C
    UINT m_hClientNode;                         // +0x70 dwmcore client node handle
    ULONGLONG m_qwIconA;                        // +0x78
    ULONGLONG m_qwIconB;                        // +0x80
    FLIP3DRENDERPOLICY m_flip3DPolicy;          // +0x88
    float m_scaleX;                             // +0x8C
    float m_scaleY;                             // +0x90
    float m_scaleXAligned;                      // +0x94
    float m_scaleYAligned;                      // +0x98
    RECT m_rcWindow;                            // +0x9C
    RECT m_rcClient;                            // +0xAC
    RECT m_rcContent;                           // +0xBC
    MARGINS m_margClientRaw;                    // +0xCC
    MARGINS m_margGlassRaw;                     // +0xDC
    int m_nBorderThicknessRaw;                  // +0xEC
    BYTE m_bSourceAlpha;                        // +0xF0
    DWORD m_dwThemeAttributes;                  // +0xF4
    BYTE m_reservedF8[8];
    CResource *m_pClipResource;                 // +0x100
    MilSourceModification::FlagsEnum m_sourceModifications;    // +0x108
    COLORREF m_crColorKey;                      // +0x10C
    CResource *m_pGdiSurface;                   // +0x110
    CBitmapSource *m_pIconicBitmap;             // +0x118 the app's iconic thumbnail (CIconicBitmapRegistry)
    CTopLevelWindow *m_pTopLevel;               // +0x120
    CTopLevelWindow3D *m_p3D;                   // +0x128
    CWindowSnapshot *m_pSnapshot;               // +0x130
    CWindowIconic *m_pIconic;                   // +0x138
    DynArray<CSecondaryWindowRepresentation *> m_swrs;  // +0x140
    int m_cPrimaryRefs;                         // +0x160
    DynArray<CThumbnailData *> m_thumbsOut;     // +0x168 thumbnails displayed in this window
    DynArray<CThumbnailData *> m_thumbsIn;      // +0x188 thumbnails of this window
    CWindowData *m_pOwner;                      // +0x1A8
    DynArray<CWindowData *> m_ownedWindows;     // +0x1B0 bottom to top
    BYTE m_flags0;                              // +0x1D0
    BYTE m_flags1;                              // +0x1D1
    BYTE m_flags2;                              // +0x1D2
    BYTE m_flags3;                              // +0x1D3
    BYTE m_flags4;                              // +0x1D4
    double m_contextualizedOpacity;             // +0x1D8
    WCHAR m_szTitleInline[26];                  // +0x1E0
    ACCENT_POLICY m_accent;                     // +0x214 PORT10: not in the original (IDwmWindow::GetAccentPolicy)
    RECT m_rcAccentBlur;                        // +0x224 PORT10: DwmpUpdateAccentBlurRect's, in window pixels; empty: none
    // PORT10: not in the original: 10240's transitions (docs/CTransitionScheduler.md). The kernel's target (10240: +568)
    // and its five rectangles (+572), and what a storyboard remembers of the window from when it began tracking it.
    DWORD m_transitionTarget;                   // +0x234 DWMTRANSITION_TARGET in the low 12 bits (0xFFF: none) and flags
    RECT m_rgTransitionRects[5];                // +0x238 screen pixels; [1] and [3] are the begin and end rectangles
    RECT m_rcTransitionBegin;                   // +0x288 m_rcVisual when tracking began
    WORD m_transitionTracking;                  // +0x298 bit i: storyboard slot i tracks the window
    BYTE m_transitionFlags;                     // +0x29A WDT_*
    COLORREF m_crImmersiveIconic;               // +0x29C PORT10: with WD4_IMMERSIVE_ICONIC_COLOR (10240: +168)
    WINDOW_DPI m_dpi;                           // +0x2A0 PORT10: IDwmWindow::GetDpi; all zero: the session's DPI
};
static_assert(offsetof(CWindowData, m_rcVisual) == 0x30, "CWindowData layout");
static_assert(offsetof(CWindowData, m_hClientNode) == 0x70, "CWindowData layout");
static_assert(offsetof(CWindowData, m_flip3DPolicy) == 0x88, "CWindowData layout");
static_assert(offsetof(CWindowData, m_rcWindow) == 0x9C, "CWindowData layout");
static_assert(offsetof(CWindowData, m_nBorderThicknessRaw) == 0xEC, "CWindowData layout");
static_assert(offsetof(CWindowData, m_dwThemeAttributes) == 0xF4, "CWindowData layout");
static_assert(offsetof(CWindowData, m_pClipResource) == 0x100, "CWindowData layout");
static_assert(offsetof(CWindowData, m_pGdiSurface) == 0x110, "CWindowData layout");
static_assert(offsetof(CWindowData, m_pTopLevel) == 0x120, "CWindowData layout");
static_assert(offsetof(CWindowData, m_swrs) == 0x140, "CWindowData layout");
static_assert(offsetof(CWindowData, m_cPrimaryRefs) == 0x160, "CWindowData layout");
static_assert(offsetof(CWindowData, m_thumbsIn) == 0x188, "CWindowData layout");
static_assert(offsetof(CWindowData, m_ownedWindows) == 0x1B0, "CWindowData layout");
static_assert(offsetof(CWindowData, m_flags0) == 0x1D0, "CWindowData layout");
static_assert(offsetof(CWindowData, m_contextualizedOpacity) == 0x1D8, "CWindowData layout");
static_assert(offsetof(CWindowData, m_szTitleInline) == 0x1E0, "CWindowData layout");
static_assert(offsetof(CWindowData, m_accent) == 0x214, "CWindowData layout");
static_assert(offsetof(CWindowData, m_rcAccentBlur) == 0x224, "CWindowData layout");
static_assert(offsetof(CWindowData, m_transitionTarget) == 0x234, "CWindowData layout");
static_assert(offsetof(CWindowData, m_rcTransitionBegin) == 0x288, "CWindowData layout");
static_assert(offsetof(CWindowData, m_crImmersiveIconic) == 0x29C, "CWindowData layout");
static_assert(sizeof(CWindowData) == 0x2C8, "CWindowData layout");

// Frees a record allocated by HeapNew<CWindowData>: its title buffer, its arrays and the block (the destructor
// the binary inlines into CWindowList::ImmediateDestroyWindow, ~CWindowSnapshot and ~CWindowIconic).
void FreeWindowData(CWindowData *pWindowData);
