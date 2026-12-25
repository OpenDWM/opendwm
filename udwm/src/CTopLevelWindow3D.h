#pragma once

#include "CSecondaryWindowRepresentation.h"
#include "CVisual.h"

class CImage;
class CResource;
template <typename T> class CTimeline;
class CWindowData;
struct D2DMatrix;
struct TransitionFrame;
struct TransitionPlay;

// CTopLevelWindow3D::m_dirtyFlags bits (above CVisual's).
enum : DWORD
{
    TLW3D_DIRTY_SWR = 0x80,         // validate the SWR
    TLW3D_DIRTY_ANIMATION = 0x1000, // advance the animation (set every clock tick while it runs)
};

// docs/CTopLevelWindow3D.md: a window's 3D companion. While a show, minimize, restore or close transition runs, the
// window's own visual is hidden and this visual draws the window's SWR in a perspective scene.
class CTopLevelWindow3D : public CVisual, public ISecondaryWindowRepresentationChangedListener
{
public:
    // CTopLevelWindow3D::CurrentAnimationType
    enum CurrentAnimationType
    {
        AnimationNone = 0,
        AnimationShow = 1,
        AnimationMinimize = 2,
        AnimationRestore = 3,
        AnimationDestroy = 4,
        // PORT10: not in the original. 10240's transitions (CTransitionScheduler): the window held at the begin state of a
        // storyboard being set up (m_pPlay NULL), or playing the theme's transforms (m_pPlay).
        AnimationTransition = 5,
    };

    static HRESULT SetHighSchedulerPriority(bool fHigh);
    static void GetFinalMinRect(const RECT *prcMinimize, float aspect, MilPointAndSizeF *pRect);

    HRESULT ShowWindow(bool fShow, bool fTransition);
    HRESULT BeginDestroySprite(bool *pfImmediate);
    void OnOffsetUpdated();
    void OnWindowSizeUpdated();
    HRESULT OnWindowStyleUpdated();
    HRESULT OnZOrderUpdated(bool fForce);

    // PORT10: not in the original (docs/CTransitionScheduler.md).
    HRESULT HoldTransition();
    HRESULT PlayTransition(TransitionPlay *pPlay);     // takes pPlay (WPF::g_pProcessHeap)
    HRESULT ReleaseTransition();
    HRESULT PrepareTransitionSnapshot();
    bool IsInTransition() const { return m_animation == AnimationTransition; }
    bool IsTransitionHeld() const { return m_animation == AnimationTransition && !m_pPlay; }

    // CVisual
    HRESULT Initialize(MIL_CHANNEL__ *const pChannel) override;                 // 1
    HRESULT ValidateVisual() override;                                          // 3
    HRESULT SetParent(CVisual *pParent) override;                               // 5
    HRESULT OnGlobalTimeUpdated() override;                                     // 12

    // ISecondaryWindowRepresentationChangedListener
    void OnSWRInvalidated(const CSecondaryWindowRepresentation *pSWR) override;
    void OnSizeChanged(const CSecondaryWindowRepresentation *pSWR) override;

    CTopLevelWindow3D();

protected:
    ~CTopLevelWindow3D() override;

private:
    bool ShouldShowTransition();
    HRESULT StartAnimation(CurrentAnimationType type, double duration, int easing);
    HRESULT StopAnimation();
    void ReleaseSceneObjects();
    void GetCurrentMinRect(float progress, MilPointAndSizeF *pRect, MilPoint2D *pDelta);
    HRESULT UpdateCameraResource(MIL_CHANNEL__ *pChannel);
    HRESULT UpdateScene3D();
    HRESULT UpdateScene3DResource(MIL_CHANNEL__ *pChannel);
    HRESULT UpdateAnimatedResources();
    void CreateTransformMatrix(D2DMatrix *pMatrix, const MilPoint3F &pivot, const MilPoint3F &rotation,
                               const MilPoint3F &offset, float progress);
    void GetTransitionFrame(TransitionFrame *pFrame);     // PORT10
    HRESULT UpdateTransitionGutters(const TransitionFrame &frame);     // PORT10
    void ReleaseTransitionGutters();                    // PORT10

public:
    bool m_fMinimized;                  // +0xE8 the window's last WS_MINIMIZE state
    bool m_fSceneDirty;                 // +0xE9 resend the camera and the scene
    POINT m_offset3D;                   // +0xEC the window's position (not updated while minimized)
    RECT m_rcMinimize;                  // +0xF4 the taskbar button (GetWindowMinimizeRect); empty: none
    CWindowData *m_pWindowData;         // +0x108
    CResource *m_pScene;                // +0x110 TYPE_SCENE3D
    CResource *m_pCamera;               // +0x118 TYPE_MATRIXCAMERA
    CSecondaryWindowRepresentation *m_pSWR;  // +0x120
    CTimeline<float> *m_pTimeline;      // +0x128 0 to 1 over the animation, NULL when idle
    CurrentAnimationType m_animation;   // +0x130
    TransitionPlay *m_pPlay;            // +0x138 PORT10: AnimationTransition's play; NULL while held or idle
    CImage *m_rgpGutters[2];            // +0x140 PORT10: the play's gutters, left and right (children of this visual)
};
static_assert(offsetof(CTopLevelWindow3D, m_fMinimized) == 0xE8, "CTopLevelWindow3D layout");
static_assert(offsetof(CTopLevelWindow3D, m_offset3D) == 0xEC, "CTopLevelWindow3D layout");
static_assert(offsetof(CTopLevelWindow3D, m_rcMinimize) == 0xF4, "CTopLevelWindow3D layout");
static_assert(offsetof(CTopLevelWindow3D, m_pWindowData) == 0x108, "CTopLevelWindow3D layout");
static_assert(offsetof(CTopLevelWindow3D, m_animation) == 0x130, "CTopLevelWindow3D layout");
static_assert(offsetof(CTopLevelWindow3D, m_pPlay) == 0x138, "CTopLevelWindow3D layout");
static_assert(offsetof(CTopLevelWindow3D, m_rgpGutters) == 0x140, "CTopLevelWindow3D layout");
static_assert(sizeof(CTopLevelWindow3D) == 0x150, "CTopLevelWindow3D layout");
