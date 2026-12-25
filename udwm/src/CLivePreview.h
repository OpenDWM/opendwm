#pragma once

#include "CVisual.h"

class CLivePreviewTimeline;
class CTopLevelWindow;
class CWindowData;
class CWindowIconic;

namespace LivePreviewAnimationDuration
{
    enum Enum
    {
        NormalToGlass = 0,
        GlassToNormal = 1,
        InspectorWindow_NormalToGlass = 2,
        InspectorWindow_GlassToNormal = 3,
    };
}

// The state of a peeked window's visual (LivePreviewWindow::state).
namespace LivePreviewWindowState
{
    enum Enum
    {
        Normal = 0,     // shown at full opacity
        Glass = 1,      // faded out (another window is peeked)
    };
}

// docs/CLivePreview.md: Aero Peek. While active, every window is replaced by two clones: one that fades out
// (container A, opacity) and a glass-only one that fades in (container B, 1 - opacity), drawn through cached
// visual images per monitor. The peeked windows (and their owned windows) are shown by live-preview visuals
// inserted into the scene.
class CLivePreview : public CVisual
{
public:
    // 0x7FF72FE2888: the pooled 1.0f literal (CLAUDE.md, "Pitfalls").
    static const float ms_opacityGlassSheet;
    static const float ms_animationDuration_NormalToGlass;                  // 0x7FF72FE434C
    static const float ms_animationDuration_InspectorWindow_NormalToGlass;  // 0x7FF72FE4350

    static float GetAnimationDuration(LivePreviewAnimationDuration::Enum duration);

    HRESULT Initialize(MIL_CHANNEL__ *const pChannel) override;                 // 1
    HRESULT ValidateVisual() override;                                          // 3
    HRESULT ValidateVisualPostSubgraph() override;                              // 4
    HRESULT OnGlobalTimeUpdated() override;                                     // 12

    HRESULT Activate(bool fActivate, HWND hwndPeek, HWND hwndOwner, bool fFromTaskbar, UINT mode);
    void OnAlphaChange(const CWindowData *pWindowData, BYTE alpha);
    bool OnNotifyRoundTripReply(UINT counter);
    HRESULT OnWindowShowHide(CWindowData *pWindowData, bool *pfInPreview, bool fHiding);
    void OnWindowTitleChange(const CWindowData *pWindowData);
    bool _IsInLivePreview(const CWindowData *pWindowData);

    CLivePreview();

    // One collected window (array A).
    struct LivePreviewWindow
    {
        CWindowData *pWindowData;       // +0x00
        CVisual *pCloneA;               // +0x08 in container A (fades out)
        CVisual *pCloneB;               // +0x10 in container B (glass, fades in)
        bool fTrulyMaximized;           // +0x18
        HMONITOR hMonitor;              // +0x20
    };

    // One peeked window's visual in the scene (array B).
    struct LivePreviewOpaqueWindow
    {
        CTopLevelWindow *pVisual;       // +0x00 the live-preview visual (GetLivePreviewVisual)
        CWindowData *pWindowData;       // +0x08
        CWindowIconic *pIconic;         // +0x10 owned
        HWND hwnd;                      // +0x18
        HWND hwndPeek;                  // +0x20 the window it is shown for (itself, or its owner)
        LivePreviewWindowState::Enum state;     // +0x28
    };

    // The cached visual images of one monitor (array C).
    struct LivePreviewResource
    {
        RECT rcA;                       // +0x00 the windows with a clone A on this monitor
        CResource *pGeometryA;          // +0x10
        CResource *pImageA;             // +0x18 TYPE_CACHEDVISUALIMAGE of container A
        CResource *pBrushA;             // +0x20 CCachedVisualImageBrushResource
        RECT rcB;                       // +0x28 the windows with a clone B
        CResource *pGeometryB;          // +0x38
        CResource *pImageB;             // +0x40
        CResource *pBrushB;             // +0x48
        RECT rcRegion;                  // +0x50 bounds of hrgnRegion
        HRGN hrgnRegion;                // +0x60 the rounded windows with a clone B (only while updating)
        CResource *pRegionGeometry;     // +0x68 the environment map is drawn into it, under container B
        RECT rcMonitor;                 // +0x70
        bool fHasA;                     // +0x80
        bool fHasB;                     // +0x81
    };

protected:
    ~CLivePreview() override;

    HRESULT _EnsureResources();
    void _ReleasePerMonitorResources();
    HRESULT _ClearAnimationOpaqueVisuals();
    bool _IsEligibleForLivePreview(const CWindowData *pWindowData);
    HRESULT _HideExistingVisuals(bool fGlass);
    HRESULT _StartAnimateOpaqueVisuals(const CWindowData *pWindowData, bool fSnap);
    HRESULT _AnimateOpaqueVisuals(bool fPeek, CWindowData *pWindowData);
    HRESULT _SetupWindowPreview(CWindowData *pWindowData, HWND hwndPeek, bool fSkipIfPresent,
                                LivePreviewWindowState::Enum state, CVisual *pSibling, bool fInsertBefore);
    HRESULT _SetupOwneePreview(const CWindowData *pWindowData, HWND hwndPeek, LivePreviewWindowState::Enum state);
    void _ClearAnimatedVisuals();
    HRESULT _FadeInToNormal();
    HRESULT _CleanupClonedVisualTree();
    HRESULT _CollectWindows();
    HRESULT _FadeOutToGlass(const CWindowData *pTarget);
    HRESULT _UpdateInstructions();
    HRESULT _UpdateResources();
    static BOOL CALLBACK s_UpdateResourcesForMonitor(HMONITOR hMonitor, HDC hdc, RECT *prcMonitor, LPARAM lParam);
    HRESULT _UpdateResourcesForMonitor(LivePreviewResource *pResource);
    CTopLevelWindow *_FindLivePreviewWindow(HWND hwnd);
    HRESULT _UpdateResourcesForMonitorHelper(const CTopLevelWindow *pTopLevel, LivePreviewResource *pResource);
    bool _IsTrulyMaximized(const CWindowData *pWindowData);
    static bool _IsCoveredBy(const CWindowData *pWindowData, const CWindowData *pFront);

    template <typename T, typename... Args> friend T *HeapNew(Args... args);

public:
    BYTE m_fActive;                         // +0xE0
    UINT m_mode;                            // +0xE4 Activate's mode (reported with the first-frame event)
    DynArray<LivePreviewWindow> m_windows;  // +0xE8 A: every collected window, top to bottom
    DynArray<LivePreviewOpaqueWindow> m_opaqueWindows;  // +0x108 B: the peeked windows
    DynArray<LivePreviewResource> m_monitors;           // +0x128 C
    CLivePreviewTimeline *m_pTimeline;      // +0x148 the peek fade
    CResource *m_pOpacityA;                 // +0x150 TYPE_DOUBLERESOURCE: the fade's opacity
    CResource *m_pOpacityB;                 // +0x158 1 - opacity
    CResource *m_pEnvironmentBrush;         // +0x160 the environment map, drawn into the glass region
    CResource *m_pEnvironmentViewport;      // +0x168 the virtual screen
    CVisual *m_pCloneContainerA;            // +0x170
    CVisual *m_pCloneContainerB;            // +0x178
    CTopLevelWindow *m_pTargetTopLevel;     // +0x180 not referenced: the window the peek visuals go under
    UINT m_cFrames;                         // +0x188 frames of the running fade
    UINT m_cWindows;                        // +0x18C windows with a clone (at most 30)
    UINT m_cClones;                         // +0x190 clone A count (at most 10)
    UINT m_idStopRoundTrip;                 // +0x194 -1 when none
    UINT m_idFirstFrameRoundTrip;           // +0x198 -1 when none
    UINT m_state;                           // +0x19C LivePreviewAnimation NormalToGlass (3) or GlassToNormal (4)
};
static_assert(sizeof(CLivePreview::LivePreviewWindow) == 0x28, "LivePreviewWindow layout");
static_assert(sizeof(CLivePreview::LivePreviewOpaqueWindow) == 0x30, "LivePreviewOpaqueWindow layout");
static_assert(offsetof(CLivePreview::LivePreviewResource, hrgnRegion) == 0x60, "LivePreviewResource layout");
static_assert(offsetof(CLivePreview::LivePreviewResource, rcMonitor) == 0x70, "LivePreviewResource layout");
static_assert(sizeof(CLivePreview::LivePreviewResource) == 0x88, "LivePreviewResource layout");
static_assert(offsetof(CLivePreview, m_fActive) == 0xE0, "CLivePreview layout");
static_assert(offsetof(CLivePreview, m_windows) == 0xE8, "CLivePreview layout");
static_assert(offsetof(CLivePreview, m_monitors) == 0x128, "CLivePreview layout");
static_assert(offsetof(CLivePreview, m_pTimeline) == 0x148, "CLivePreview layout");
static_assert(offsetof(CLivePreview, m_pTargetTopLevel) == 0x180, "CLivePreview layout");
static_assert(offsetof(CLivePreview, m_state) == 0x19C, "CLivePreview layout");
static_assert(sizeof(CLivePreview) == 0x1A0, "CLivePreview layout");
