#include "CTopLevelWindow3D.h"
#include "CDesktopManager.h"
#include "CDrawScene3DInstruction.h"
#include "CBitmapSource.h"
#include "CFlip3D.h"
#include "CImage.h"
#include "CLivePreview.h"
#include "CResource.h"
#include "CTimeline.h"
#include "CTopLevelWindow.h"
#include "CTransitionScheduler.h"
#include "CWindowData.h"
#include "CWindowList.h"
#include "D2DMath.h"
#include "D2DVector3.h"
#include "Globals.h"
#include "UdwmEtw.h"

// user32's private GetWindowMinimizeRect (src/import/user32private.def): the window's taskbar button.
extern "C" BOOL WINAPI GetWindowMinimizeRect(HWND hwnd, RECT *prc);

#pragma pack(push, 4)

// Opcode 8: the partition's tuning scheme (sent straight to the channel, the second DWORD is not a handle).
struct MILCMD_PARTITION_SETTUNINGSCHEME
{
    UINT Type;
    UINT Scheme;
    UINT fEnable;
};
static_assert(sizeof(MILCMD_PARTITION_SETTUNINGSCHEME) == 12, "MILCMD_PARTITION_SETTUNINGSCHEME");

// Opcode 122.
struct MILCMD_SCENE3D
{
    UINT Type;
    HMIL_RESOURCE Handle;
    MilPointAndSizeD Viewport;  // +0x08
    HMIL_RESOURCE hModel;       // +0x28
    HMIL_RESOURCE hCamera;      // +0x2C
    HMIL_RESOURCE hReserved;    // +0x30 never set by udwm
};
static_assert(sizeof(MILCMD_SCENE3D) == 0x34, "MILCMD_SCENE3D");

// Opcode 123.
struct MILCMD_MATRIXCAMERA
{
    UINT Type;
    HMIL_RESOURCE Handle;
    D2DMatrix ViewMatrix;       // +0x08
    D2DMatrix ProjectionMatrix; // +0x48
    HMIL_RESOURCE hTransform;   // +0x88 never set by udwm
};
static_assert(sizeof(MILCMD_MATRIXCAMERA) == 0x8C, "MILCMD_MATRIXCAMERA");

#pragma pack(pop)

// 0x7FF72FEA1F8: the show, minimize and restore duration (seconds).
static const double c_transitionDuration = 0.25;
// The close duration.
static const double c_destroyDuration = 0.166;

// The SWR flags of the 3D window (0xB8).
static const UINT c_swrFlags3D =
    SWRUsage::Model3D | SWRUsage::AmbientLight | SWRUsage::ForceLive | SWRUsage::WithoutShadow;

// Whether Aero Peek currently shows the window.
static bool IsInLivePreview(CWindowData *pWindowData)
{
    CLivePreview *pLivePreview = CDesktopManager::s_pDesktopManagerInstance->m_pLivePreview;
    return pLivePreview->m_fActive && pWindowData && pLivePreview->_IsInLivePreview(pWindowData);
}

// 0x7FF72FB11D0 CTopLevelWindow3D::CTopLevelWindow3D
CTopLevelWindow3D::CTopLevelWindow3D()
{
}

// 0x7FF72FBB5D8 CTopLevelWindow3D::~CTopLevelWindow3D
CTopLevelWindow3D::~CTopLevelWindow3D()
{
    ReleaseSceneObjects();
    StopAnimation();
}

// 0x7FF72FB1208 CTopLevelWindow3D::Initialize
HRESULT CTopLevelWindow3D::Initialize(MIL_CHANNEL__ *const pChannel)
{
    HRESULT hr = CVisual::Initialize(pChannel);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x36);
        return hr;
    }
    DisableTrilinearFiltering();
    DisableAnisotropicFiltering();
    DisablePrefiltering();
    return hr;
}

// 0x7FF72FA7CA0 CTopLevelWindow3D::SetParent
// Taken out of the tree, the animation stops.
HRESULT CTopLevelWindow3D::SetParent(CVisual *pParent)
{
    HRESULT hr = CVisual::SetParent(pParent);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x420);
        return hr;
    }
    if (!pParent)
    {
        hr = StopAnimation();
        if (FAILED(hr))
            MilTrace(hr, 0x425);
    }
    return hr;
}

// 0x7FF72FAB730 CTopLevelWindow3D::OnGlobalTimeUpdated
HRESULT CTopLevelWindow3D::OnGlobalTimeUpdated()
{
    SetDirtyFlags(TLW3D_DIRTY_ANIMATION);
    return S_OK;
}

// 0x7FF72FAB650 CTopLevelWindow3D::OnSWRInvalidated
void CTopLevelWindow3D::OnSWRInvalidated(const CSecondaryWindowRepresentation *pSWR)
{
    UNREFERENCED_PARAMETER(pSWR);
    SetDirtyFlags(TLW3D_DIRTY_SWR);
}

// 0x7FF72FAEED4 CTopLevelWindow3D::OnSizeChanged
void CTopLevelWindow3D::OnSizeChanged(const CSecondaryWindowRepresentation *pSWR)
{
    UNREFERENCED_PARAMETER(pSWR);
    OnWindowSizeUpdated();
}

// 0x7FF72FAEEE4 CTopLevelWindow3D::OnWindowSizeUpdated
void CTopLevelWindow3D::OnWindowSizeUpdated()
{
    m_fSceneDirty = true;
}

// 0x7FF72FB0428 CTopLevelWindow3D::OnOffsetUpdated
// A minimized window keeps the position it had (the restore animation starts there).
// PORT10: a window a transition storyboard tracks stays where it was until the storyboard ends (CTransitionScheduler).
void CTopLevelWindow3D::OnOffsetUpdated()
{
    if (!m_fMinimized)
    {
        m_offset3D.x = m_pWindowData->m_rcVisual.left;
        m_offset3D.y = m_pWindowData->m_rcVisual.top;
        m_fSceneDirty = true;
    }
    if (CTransitionScheduler::IsHeld(m_pWindowData) && !IsInTransition())
        HoldTransition();
}

// 0x7FF72FAAEDC CTopLevelWindow3D::SetHighSchedulerPriority
// While transitions run, the in-process composition partition uses tuning scheme 1.
HRESULT CTopLevelWindow3D::SetHighSchedulerPriority(bool fHigh)
{
    HRESULT hr = S_OK;
    CDesktopManager *pDesk = CDesktopManager::s_pDesktopManagerInstance;
    if (pDesk->m_marshalType == MilMarshalType::CrossThread)
    {
        MILCMD_PARTITION_SETTUNINGSCHEME cmd;
        cmd.Type = MilCmdPartitionSetTuningScheme;
        cmd.Scheme = 1;
        cmd.fEnable = fHigh;
        hr = MilResource_SendCommand(&cmd, sizeof(cmd), pDesk->m_pChannel);
        if (FAILED(hr))
            MilTrace(hr, 0x386);
    }
    return hr;
}

// 0x7FF72FA3338 CTopLevelWindow3D::ShouldShowTransition
// Transitions are for visible, captioned, non-tool windows with animations on, not during startup, at most
// m_maxConcurrentTransitions at once (a running one may continue), outside Flip3D and Aero Peek.
// PORT10: and not cloaked, as 10240's (0x180027BB4).
bool CTopLevelWindow3D::ShouldShowTransition()
{
    CWindowData *pWindowData = m_pWindowData;
    BYTE flags0 = pWindowData->m_flags0;
    if (flags0 & WD0_TRANSITIONS_DISABLED)
        return false;
    if (flags0 & WD0_ANIMATIONS_DISABLED)
        return false;
    CDesktopManager *pDesk = CDesktopManager::s_pDesktopManagerInstance;
    if (pDesk->m_startupFlags0 & DWM_PREF_STARTUP_IN_PROGRESS)
        return false;
    if ((pWindowData->m_dwStyle & WS_CAPTION) != WS_CAPTION)
        return false;
    if (pWindowData->m_dwExStyle & WS_EX_TOOLWINDOW)
        return false;
    if (!(flags0 & WD0_VISIBLE) || pWindowData->IsCloaked())
        return false;
    if (!pDesk->m_bMinAnimateEnabled)
        return false;
    if (pDesk->m_cWindowTransitions >= (UINT)pDesk->m_maxConcurrentTransitions
        && (!m_pTimeline || m_pTimeline->IsFinished()))
        return false;
    if (pDesk->m_pFlip3D->m_state)
        return false;
    if (IsInLivePreview(m_pWindowData) || !CDesktopManager::IsFeatureEnabled(DwmFeatureAnimatedTransitions))
        return false;
    return true;
}

// 0x7FF72FAEC00 CTopLevelWindow3D::StartAnimation
// A running animation is restarted with the new type. Minimize and restore fly to and from the taskbar button;
// without one, a restore is not animated and a minimize fades out like a close.
HRESULT CTopLevelWindow3D::StartAnimation(CurrentAnimationType type, double duration, int easing)
{
    HRESULT hr = S_OK;
    CDesktopManager *pDesk = CDesktopManager::s_pDesktopManagerInstance;
    if (pDesk->m_startupFlags0 & DWM_PREF_STARTUP_IN_PROGRESS)
        return hr;

    EtwAnimationStart(type, m_pWindowData->m_hwnd);
    m_pWindowData->m_flags3 &= ~WD3_SKIP_RESTORE_TRANSITION;
    if (m_pTimeline)
    {
        m_pTimeline->Restart(duration);
    }
    else
    {
        m_pTimeline = HeapNew<CTimeline<float>>(duration, 0.0f, 1.0f, easing);
        if (!m_pTimeline)
        {
            hr = E_OUTOFMEMORY;
            MilTrace(hr, 0x3AA);
            return hr;
        }
        if (SUCCEEDED(CDesktopManager::RegisterForGlobalTimeChangeNotification(this)))
            pDesk->m_cWindowTransitions++;
    }
    SetHighSchedulerPriority(true);
    m_animation = type;
    memset(&m_rcMinimize, 0, sizeof(m_rcMinimize));
    if (m_animation == AnimationMinimize || m_animation == AnimationRestore)
    {
        GetWindowMinimizeRect(m_pWindowData->m_hwnd, &m_rcMinimize);
        if (IsRectEmpty(&m_rcMinimize))
        {
            if (m_animation != AnimationMinimize)
            {
                StopAnimation();
                return hr;
            }
            m_animation = AnimationDestroy;
        }
    }
    SetDirtyFlags(TLW3D_DIRTY_ANIMATION);
    return hr;
}

// 0x7FF72FA33A0 CTopLevelWindow3D::StopAnimation
// The window's own visual comes back (unless it is hidden or in Aero Peek); after a close the sprite goes.
// PORT10: a transition's play goes, and the snapshot the scheduler took for it unless a storyboard still holds the window.
HRESULT CTopLevelWindow3D::StopAnimation()
{
    CDesktopManager *pDesk = CDesktopManager::s_pDesktopManagerInstance;
    if (m_pPlay)
    {
        WPF::g_pProcessHeap->Free(m_pPlay);
        m_pPlay = nullptr;
    }
    if (m_animation == AnimationTransition && !CTransitionScheduler::IsHeld(m_pWindowData))
        CTransitionScheduler::ReleaseSnapshot(m_pWindowData);
    if (m_pTimeline)
    {
        EtwAnimationStop(m_animation, m_pWindowData->m_hwnd);
        ReleaseInterface(m_pTimeline);
        if (CDesktopManager::UnregisterForGlobalTimeChangeNotification(this))
            pDesk->m_cWindowTransitions--;
        m_animation = AnimationNone;
        SetHighSchedulerPriority(false);
    }

    ReleaseTransitionGutters();     // PORT10
    HRESULT hr = ClearInstructions();
    if (FAILED(hr))
    {
        MilTrace(hr, 0x3F5);
        return hr;
    }
    ReleaseSceneObjects();
    SetOpacity(1.0);

    CWindowData *pWindowData = m_pWindowData;
    if (pWindowData->m_flags0 & WD0_SPRITE_DESTROY_PENDING)
    {
        hr = pDesk->m_pWindowList->QueueDestroySprite(pWindowData);
        if (FAILED(hr))
            MilTrace(hr, 0x40A);
    }
    else
    {
        bool fVisible = (pWindowData->m_flags0 & WD0_VISIBLE) != 0;
        if (!fVisible || !IsInLivePreview(pWindowData))
        {
            hr = pWindowData->m_pTopLevel->ShowWindow(fVisible);
            if (FAILED(hr))
                MilTrace(hr, 0x405);
        }
    }
    return hr;
}

// 0x7FF72FA3430 CTopLevelWindow3D::ReleaseSceneObjects
void CTopLevelWindow3D::ReleaseSceneObjects()
{
    ReleaseInterface(m_pScene);
    ReleaseInterface(m_pCamera);
    ReleaseInterface(m_pSWR);
}

// 0x7FF72FA3620 CTopLevelWindow3D::OnZOrderUpdated
// During a show, restore or close animation (or when forced) this visual sits right above the window's own.
HRESULT CTopLevelWindow3D::OnZOrderUpdated(bool fForce)
{
    HRESULT hr = S_OK;
    if (fForce || m_animation == AnimationShow || m_animation == AnimationRestore || m_animation == AnimationDestroy
        || m_animation == AnimationTransition)
    {
        CTopLevelWindow *pTopLevel = m_pWindowData->m_pTopLevel;
        if (pTopLevel->GetParent())
        {
            hr = CDesktopManager::s_pDesktopManagerInstance->m_pSceneRootVisual->m_children.InsertRelative(
                this, pTopLevel, true, true);
            if (FAILED(hr))
                MilTrace(hr, 0x118);
        }
    }
    return hr;
}

// 0x7FF72FA1F64 CTopLevelWindow3D::OnWindowStyleUpdated
// Minimizing and restoring start their transitions; without one the window is shown at once.
HRESULT CTopLevelWindow3D::OnWindowStyleUpdated()
{
    HRESULT hr = S_OK;
    bool fMinimized = (m_pWindowData->m_dwStyle & WS_MINIMIZE) != 0;
    if (m_fMinimized == fMinimized)
        return hr;
    m_fMinimized = fMinimized;

    if (ShouldShowTransition())
    {
        if (m_fMinimized)
        {
            if (!(m_pWindowData->m_flags0 & WD0_GHOST))
            {
                hr = StartAnimation(AnimationMinimize, c_transitionDuration, 0);
                if (FAILED(hr))
                {
                    MilTrace(hr, 0x13A);
                    return hr;
                }
            }
        }
        else if (m_pWindowData->m_flags3 & WD3_SKIP_RESTORE_TRANSITION)
        {
            hr = m_pWindowData->m_pTopLevel->ShowWindow(true);
            if (FAILED(hr))
            {
                MilTrace(hr, 0x141);
                return hr;
            }
            m_pWindowData->m_flags3 &= ~WD3_SKIP_RESTORE_TRANSITION;
        }
        else
        {
            hr = StartAnimation(AnimationRestore, c_transitionDuration, 3);
            if (FAILED(hr))
            {
                MilTrace(hr, 0x147);
                return hr;
            }
        }
        hr = OnZOrderUpdated(true);
        if (FAILED(hr))
            MilTrace(hr, 0x14E);
    }
    else if (!CDesktopManager::s_pDesktopManagerInstance->m_pFlip3D->m_state)
    {
        if (!IsInLivePreview(m_pWindowData))
        {
            hr = m_pWindowData->m_pTopLevel->ShowWindow(true);
            if (FAILED(hr))
                MilTrace(hr, 0x155);
        }
    }
    return hr;
}

// 0x7FF72FAF644 CTopLevelWindow3D::ShowWindow
// Showing a new window may fade it in. Hiding ends any animation except a minimize, which plays to the end.
// PORT10: a cloaked window is hidden as for fShow false, as 10240's (0x180027A80). A window a transition storyboard tracks
// keeps its begin state, and one playing a transition plays on: its state shows when the transition ends (StopAnimation).
HRESULT CTopLevelWindow3D::ShowWindow(bool fShow, bool fTransition)
{
    HRESULT hr = S_OK;
    if (IsInTransition() || CTransitionScheduler::IsHeld(m_pWindowData))
        return HoldTransition();
    CTopLevelWindow *pTopLevel = m_pWindowData->m_pTopLevel;
    if (fShow && !m_pWindowData->IsCloaked())
    {
        if (fTransition && ShouldShowTransition())
        {
            hr = pTopLevel->ShowWindow(false);
            if (FAILED(hr))
            {
                MilTrace(hr, 0x7B);
                return hr;
            }
            hr = StartAnimation(AnimationShow, c_transitionDuration, 1);
            if (FAILED(hr))
            {
                MilTrace(hr, 0x7D);
                return hr;
            }
            hr = OnZOrderUpdated(false);
            if (FAILED(hr))
                MilTrace(hr, 0x7F);
        }
        else if (!m_pTimeline)
        {
            if (!IsInLivePreview(m_pWindowData))
            {
                hr = pTopLevel->ShowWindow(true);
                if (FAILED(hr))
                    MilTrace(hr, 0x85);
            }
        }
    }
    else if (!m_pTimeline || m_animation != AnimationMinimize)
    {
        hr = StopAnimation();
        if (FAILED(hr))
        {
            MilTrace(hr, 0x92);
            return hr;
        }
        hr = m_pWindowData->m_pTopLevel->ShowWindow(false);
        if (FAILED(hr))
            MilTrace(hr, 0x94);
    }
    return hr;
}

// 0x7FF72FBAF70 CTopLevelWindow3D::BeginDestroySprite
// A closing window (not minimized) fades out first; *pfImmediate tells the caller to destroy the sprite now.
// PORT10: a window a transition holds or plays goes when its transition ends (StopAnimation).
HRESULT CTopLevelWindow3D::BeginDestroySprite(bool *pfImmediate)
{
    HRESULT hr = S_OK;
    bool fImmediate = true;
    if (IsInTransition() || CTransitionScheduler::IsHeld(m_pWindowData))
    {
        hr = HoldTransition();
        *pfImmediate = !IsInTransition();
        return hr;
    }
    if (ShouldShowTransition() && !(m_pWindowData->m_dwStyle & WS_MINIMIZE))
    {
        if (!m_pTimeline || m_animation != AnimationMinimize)
        {
            hr = m_pWindowData->m_pTopLevel->ShowWindow(false);
            if (FAILED(hr))
            {
                MilTrace(hr, 0xB7);
                goto Done;
            }
            hr = StartAnimation(AnimationDestroy, c_destroyDuration, 2);
            if (FAILED(hr))
            {
                MilTrace(hr, 0xB9);
                goto Done;
            }
            hr = OnZOrderUpdated(false);
            if (FAILED(hr))
            {
                MilTrace(hr, 0xBB);
                goto Done;
            }
        }
        fImmediate = false;
    }
Done:
    *pfImmediate = fImmediate;
    return hr;
}

// 0x7FF72FAB668 CTopLevelWindow3D::ValidateVisual
// Each frame of an animation hides the window's own visual and draws the scene instead; at the end the animation
// stops.
HRESULT CTopLevelWindow3D::ValidateVisual()
{
    HRESULT hr = S_OK;
    if (m_dirtyFlags & TLW3D_DIRTY_ANIMATION)
    {
        if (!m_pTimeline || m_pTimeline->IsFinished())
        {
            hr = StopAnimation();
            if (FAILED(hr))
            {
                MilTrace(hr, 0x182);
                return hr;
            }
        }
        else
        {
            hr = m_pWindowData->m_pTopLevel->ShowWindow(false);
            if (FAILED(hr))
            {
                MilTrace(hr, 0x172);
                return hr;
            }
            hr = UpdateScene3D();
            if (FAILED(hr))
            {
                MilTrace(hr, 0x174);
                return hr;
            }
            if (!m_instructions.GetCount())
            {
                CDrawScene3DInstruction *pInstruction = nullptr;
                hr = CDrawScene3DInstruction::Create(m_pScene, &pInstruction);
                if (FAILED(hr))
                {
                    MilTrace(hr, 0x179);
                    return hr;
                }
                hr = AddInstruction(pInstruction);
                if (FAILED(hr))
                {
                    // The original leaks the instruction here.
                    MilTrace(hr, 0x17B);
                    pInstruction->Release();
                    return hr;
                }
                pInstruction->Release();
            }
        }
        m_dirtyFlags &= ~TLW3D_DIRTY_ANIMATION;
    }

    hr = CVisual::ValidateVisual();
    if (FAILED(hr))
    {
        MilTrace(hr, 0x189);
        return hr;
    }
    if (m_dirtyFlags & TLW3D_DIRTY_SWR)
    {
        if (m_pSWR)
        {
            hr = m_pSWR->Validate();
            if (FAILED(hr))
            {
                MilTrace(hr, 0x192);
                return hr;
            }
        }
        m_dirtyFlags &= ~TLW3D_DIRTY_SWR;
    }
    return hr;
}

// 0x7FF72FB4614 CTopLevelWindow3D::GetFinalMinRect
// Where a minimizing window ends: a rectangle of the window's aspect, 0.6 of the button's width, standing on
// the button's top edge 0.3 of its width from the left (CDesktopManager m_animTuning[7], [8]).
void CTopLevelWindow3D::GetFinalMinRect(const RECT *prcMinimize, float aspect, MilPointAndSizeF *pRect)
{
    CDesktopManager *pDesk = CDesktopManager::s_pDesktopManagerInstance;
    int cx = prcMinimize->right - prcMinimize->left;
    if (cx < 0)
        cx = 0;
    float width = (float)cx * pDesk->m_animTuning[7];
    pRect->Width = width;
    float height = width * aspect;
    pRect->Height = height;
    pRect->X = width * pDesk->m_animTuning[8] + (float)prcMinimize->left;
    pRect->Y = (float)prcMinimize->top - height;
}

// 0x7FF72FABCA0 CTopLevelWindow3D::GetCurrentMinRect
// The window's rectangle, shrunk toward the final minimize rectangle by progress. *pDelta is how far the
// interpolated position has moved; *pRect keeps the window's own position.
void CTopLevelWindow3D::GetCurrentMinRect(float progress, MilPointAndSizeF *pRect, MilPoint2D *pDelta)
{
    MilPointAndSizeF rectLocal;
    MilPoint2D deltaLocal;
    if (!pRect)
        pRect = &rectLocal;
    if (!pDelta)
        pDelta = &deltaLocal;

    RECT rc = m_pSWR->GetRelativeWindowRect();
    pRect->X = (float)(rc.left + m_offset3D.x);
    pRect->Y = (float)(rc.top + m_offset3D.y);
    pRect->Width = (float)(rc.right - rc.left < 0 ? 0 : rc.right - rc.left);
    pRect->Height = (float)(rc.bottom - rc.top < 0 ? 0 : rc.bottom - rc.top);
    if (progress == 0.0f || IsRectEmpty(&m_rcMinimize))
    {
        pDelta->Y = 0.0;
        pDelta->X = 0.0;
        return;
    }

    MilPointAndSizeF final;
    GetFinalMinRect(&m_rcMinimize, pRect->Height / pRect->Width, &final);
    float remaining = 1.0f - progress;
    pDelta->X = (double)(pRect->X * remaining + final.X * progress - pRect->X);
    pDelta->Y = (double)(pRect->Y * remaining + final.Y * progress - pRect->Y);
    float height = remaining * pRect->Height + final.Height * progress;
    pRect->Width = remaining * pRect->Width + final.Width * progress;
    pRect->Height = height;
}

// 0x7FF72FABEC0 CTopLevelWindow3D::UpdateCameraResource
// A camera at z = 1 looking at the window: the window's centre maps to the origin and its size to 1 x 1 (y up).
HRESULT CTopLevelWindow3D::UpdateCameraResource(MIL_CHANNEL__ *pChannel)
{
    HRESULT hr = S_OK;
    bool fCreated = false;
    if (!m_pCamera)
    {
        hr = CResource::Create(TYPE_MATRIXCAMERA, pChannel, &m_pCamera);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x1CB);
            return hr;
        }
        fCreated = true;
    }
    if (m_fSceneDirty || fCreated)
    {
        MILCMD_MATRIXCAMERA cmd;
        memset(&cmd, 0, sizeof(cmd));
        cmd.Type = MilCmdMatrixCamera;

        D2DVector3 eye(0.0f, 0.0f, 1.0f);
        D2DVector3 at(0.0f, 0.0f, 0.0f);
        D2DVector3 up(0.0f, 1.0f, 0.0f);
        D2DMatrix view;
        D2DMatrixLookAtRH(&view, &eye, &at, &up);
        // BUG FIX (udwm.md §16.22): the original's near plane was at distance 1 (PerspectiveRH(1, 1, 1, 1000000)),
        // where the window rests, and it pushed the window 0.01 behind it (the translation's z, -0.0099999998), which
        // drew the window at 1/1.01 of its size: a 1% jump where the 3D copy hands over to the window's own visual,
        // at the end of a show and the start of a close. The near plane moves to 0.5 instead, with the same field of
        // view, so the window at rest has its exact size and lies 0.5 behind the near plane. Every transition only
        // moves the window away from the camera.
        D2DMatrix projection;
        D2DMatrixPerspectiveRH(&projection, 0.5f, 0.5f, 0.5f, 1000000.0f);

        RECT rc = m_pSWR->GetRelativeWindowRect();
        int cx = rc.right - rc.left < 0 ? 0 : rc.right - rc.left;
        int cy = rc.bottom - rc.top < 0 ? 0 : rc.bottom - rc.top;
        D2DMatrix transform;
        D2DMatrixTranslation(&transform, (float)-(rc.left + m_offset3D.x) - (float)cx * 0.5f,
                             (float)-(rc.top + m_offset3D.y) - (float)cy * 0.5f, 0.0f);
        if (cx > 0 && cy > 0)
        {
            D2DMatrix scale;
            D2DMatrixScaling(&scale, 1.0f / (float)cx, -1.0f / (float)cy, 1.0f);
            D2DMatrixMultiply(&transform, &transform, &scale);
        }
        D2DMatrixMultiply(&view, &view, &transform);
        cmd.ViewMatrix = view;
        cmd.ProjectionMatrix = projection;
        hr = m_pCamera->Send(&cmd, sizeof(cmd));
        if (FAILED(hr))
            MilTrace(hr, 0x215);
    }
    return hr;
}

// 0x7FF72FAC3DC CTopLevelWindow3D::UpdateScene3D
HRESULT CTopLevelWindow3D::UpdateScene3D()
{
    HRESULT hr = S_OK;
    MIL_CHANNEL__ *pChannel = GetChannel();
    m_fSceneDirty = true;
    if (!m_pSWR)
    {
        hr = CSecondaryWindowRepresentation::Create(c_swrFlags3D, this, m_pWindowData, &m_pSWR);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x1AF);
            return hr;
        }
    }
    hr = UpdateCameraResource(pChannel);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x1B2);
        return hr;
    }
    hr = UpdateScene3DResource(pChannel);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x1B4);
        return hr;
    }
    hr = UpdateAnimatedResources();
    if (FAILED(hr))
    {
        MilTrace(hr, 0x1B6);
        return hr;
    }
    m_fSceneDirty = false;
    return hr;
}

// 0x7FF72FAC630 CTopLevelWindow3D::UpdateScene3DResource
// The scene's viewport is the window; during a minimize or restore it moves with the shrinking rectangle.
HRESULT CTopLevelWindow3D::UpdateScene3DResource(MIL_CHANNEL__ *pChannel)
{
    HRESULT hr = S_OK;
    bool fCreated = false;
    if (!m_pScene)
    {
        hr = CResource::Create(TYPE_SCENE3D, pChannel, &m_pScene);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x229);
            return hr;
        }
        fCreated = true;
    }
    if (!m_fSceneDirty && !fCreated)
        return hr;

    MILCMD_SCENE3D cmd;
    memset(&cmd, 0, sizeof(cmd));
    cmd.Type = MilCmdScene3D;
    RECT rc = m_pSWR->GetRelativeWindowRect();
    cmd.Viewport.X = (double)(rc.left + m_offset3D.x);
    cmd.Viewport.Y = (double)(rc.top + m_offset3D.y);
    cmd.Viewport.Width = (double)(rc.right - rc.left < 0 ? 0 : rc.right - rc.left);
    cmd.Viewport.Height = (double)(rc.bottom - rc.top < 0 ? 0 : rc.bottom - rc.top);
    if (m_animation == AnimationMinimize || m_animation == AnimationRestore)
    {
        float progress = m_pTimeline ? m_pTimeline->GetCurrentValue() : 0.0f;
        if (m_animation == AnimationRestore)
            progress = 1.0f - progress;
        MilPoint2D delta;
        GetCurrentMinRect(progress, nullptr, &delta);
        cmd.Viewport.X = cmd.Viewport.X + delta.X;
        cmd.Viewport.Y = cmd.Viewport.Y + delta.Y;
    }
    else if (m_animation == AnimationTransition)
    {
        // PORT10: the camera maps the window to the viewport, so the viewport is where the transition draws it: at the
        // frame's corner, scaled around the frame's origin (a fraction of the window).
        TransitionFrame frame;
        GetTransitionFrame(&frame);
        const RECT &rcWindow = m_pWindowData->m_rcVisual;
        double scaleX = frame.scaleX > 0.0001 ? frame.scaleX : 0.0001;
        double scaleY = frame.scaleY > 0.0001 ? frame.scaleY : 0.0001;
        double x = frame.x + rc.left;
        double y = frame.y + rc.top;
        double originX = frame.x + frame.originX * (rcWindow.right - rcWindow.left);
        double originY = frame.y + frame.originY * (rcWindow.bottom - rcWindow.top);
        cmd.Viewport.X = originX + (x - originX) * scaleX;
        cmd.Viewport.Y = originY + (y - originY) * scaleY;
        cmd.Viewport.Width *= scaleX;
        cmd.Viewport.Height *= scaleY;
    }
    cmd.hCamera = m_pCamera->GetHandle();

    CResource *pModel = nullptr;
    hr = m_pSWR->GetModel3D(&pModel);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x24D);
    }
    else
    {
        cmd.hModel = pModel->GetHandle();
        hr = m_pScene->Send(&cmd, sizeof(cmd));
        if (FAILED(hr))
            MilTrace(hr, 0x250);
    }
    if (pModel)
        pModel->Release();
    return hr;
}

// 0x7FF72FAC470 CTopLevelWindow3D::UpdateAnimatedResources
// The frame's transform and opacity. With t the timeline value (0 to 1):
// - show: tilted back 5 degrees around the window's middle and pushed away, straightening while it fades in;
// - minimize / restore: shrinking toward (growing from) the taskbar button, rotated around the bottom-left edge
//   (m_animTuning[0..2]) by up to (5, 8, -4) degrees and faded to 0.85 (m_animTuning[3..6]);
// - close: tipping over its bottom edge by 5 and 2 degrees while it fades out.
HRESULT CTopLevelWindow3D::UpdateAnimatedResources()
{
    HRESULT hr;
    float progress = 0.0f;
    double opacity = 1.0;
    MilPoint3F offset = { 0.0f, 0.0f, 0.0f };
    MilPoint3F rotation = { 0.0f, 0.0f, 0.0f };
    MilPoint3F pivot = { 0.0f, 0.5f, 0.0f };
    float t = m_pTimeline ? m_pTimeline->GetCurrentValue() : 0.0f;
    const float *tuning = CDesktopManager::s_pDesktopManagerInstance->m_animTuning;

    switch (m_animation)
    {
    case AnimationShow:
        opacity = t;
        rotation.X = (1.0f - t) * -5.0f;
        offset.Y = (1.0f - t) * -0.017f;
        offset.Z = (1.0f - t) * -0.1f;
        break;
    case AnimationMinimize:
        t = 1.0f - t;
        // fall through
    case AnimationRestore:
        progress = 1.0f - t;
        pivot.X = tuning[0];
        pivot.Y = tuning[1];
        pivot.Z = tuning[2];
        opacity = t * tuning[3];
        rotation.X = (1.0f - t) * tuning[4];
        rotation.Y = (1.0f - t) * tuning[5];
        rotation.Z = (1.0f - t) * tuning[6];
        break;
    case AnimationDestroy:
        pivot.Y = CLivePreview::ms_opacityGlassSheet;
        rotation.Y = t * 2.0f;
        rotation.X = t * 5.0f;
        rotation.Z = t * 0.0f;
        opacity = 1.0f - t;
        break;
    case AnimationTransition:
    {
        // PORT10: flat; the viewport places and scales it (UpdateScene3DResource).
        TransitionFrame frame;
        GetTransitionFrame(&frame);
        opacity = frame.alpha;
        HRESULT hrGutters = UpdateTransitionGutters(frame);
        if (FAILED(hrGutters))
            MilTrace(hrGutters, 0x4F09);
        break;
    }
    default:
        break;
    }

    D2DMatrix matrix;
    CreateTransformMatrix(&matrix, pivot, rotation, offset, progress);
    hr = m_pSWR->SetTransform3D(matrix);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x2AE);
        return hr;
    }
    hr = m_pSWR->SetOpacity(opacity);
    if (FAILED(hr))
        MilTrace(hr, 0x2AF);
    return hr;
}

// 0x7FF72FAC804 CTopLevelWindow3D::CreateTransformMatrix
// Rotates the unit window (the SWR's mesh, 0..1) around the pivot (degrees: yaw = y, pitch = x, roll = z),
// moves it by the offset, then scales and places it at the current minimize rectangle.
void CTopLevelWindow3D::CreateTransformMatrix(D2DMatrix *pMatrix, const MilPoint3F &pivot, const MilPoint3F &rotation,
                                              const MilPoint3F &offset, float progress)
{
    const float c_degToRad = 0.017453292f;
    D2DMatrix temp;
    D2DMatrixTranslation(pMatrix, -pivot.X, -pivot.Y, -pivot.Z);
    D2DMatrixRotationYawPitchRoll(&temp, rotation.Y * c_degToRad, rotation.X * c_degToRad, rotation.Z * c_degToRad);
    D2DMatrixMultiply(pMatrix, pMatrix, &temp);
    D2DMatrixTranslation(&temp, pivot.X + offset.X, offset.Y + pivot.Y, offset.Z + pivot.Z);
    D2DMatrixMultiply(pMatrix, pMatrix, &temp);

    MilPointAndSizeF rect;
    GetCurrentMinRect(progress, &rect, nullptr);
    D2DMatrixScaling(&temp, rect.Width, rect.Height, 1.0f);
    D2DMatrixMultiply(pMatrix, pMatrix, &temp);
    D2DMatrixTranslation(&temp, rect.X, rect.Y, 0.0f);
    D2DMatrixMultiply(pMatrix, pMatrix, &temp);
}

// PORT10: not in the original (docs/CTransitionScheduler.md). The window's own visual is hidden and this one draws it at its
// begin state, unless it already holds or plays a transition. Without an animation (during startup) the window shows its
// state at once.
HRESULT CTopLevelWindow3D::HoldTransition()
{
    HRESULT hr = m_pWindowData->m_pTopLevel->ShowWindow(false);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x4F00);
        return hr;
    }
    if (IsInTransition())
        return hr;
    hr = StartAnimation(AnimationTransition, CTransitionScheduler::c_holdLimit, 0);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x4F01);
        return hr;
    }
    if (!IsInTransition())
        return StopAnimation();
    hr = OnZOrderUpdated(true);
    if (FAILED(hr))
        MilTrace(hr, 0x4F02);
    return hr;
}

// PORT10: not in the original. The theme's transforms play from now, for their length.
HRESULT CTopLevelWindow3D::PlayTransition(TransitionPlay *pPlay)
{
    if (m_pPlay)
        WPF::g_pProcessHeap->Free(m_pPlay);
    m_pPlay = pPlay;
    HRESULT hr = m_pWindowData->m_pTopLevel->ShowWindow(false);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x4F03);
        return hr;
    }
    hr = StartAnimation(AnimationTransition, CTransitionScheduler::GetDuration(*pPlay), 0);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x4F04);
        return hr;
    }
    if (!IsInTransition())
        return StopAnimation();
    hr = OnZOrderUpdated(true);
    if (FAILED(hr))
        MilTrace(hr, 0x4F05);
    return hr;
}

// PORT10: not in the original. A held or playing transition ends now; the window shows its state.
HRESULT CTopLevelWindow3D::ReleaseTransition()
{
    return IsInTransition() ? StopAnimation() : S_OK;
}

// PORT10: not in the original. The scheduler has just taken an exit's snapshot: the representation and its parts are
// built now, so their images are rendered in the tag's own batch (CSecondaryWindowRepresentation::IsTransitionSnapshot),
// not when the window hides, by when its application may have emptied its content (the Action Center does).
HRESULT CTopLevelWindow3D::PrepareTransitionSnapshot()
{
    HRESULT hr = S_OK;
    if (!m_pSWR)
    {
        hr = CSecondaryWindowRepresentation::Create(c_swrFlags3D, this, m_pWindowData, &m_pSWR);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x4F06);
            return hr;
        }
    }
    CResource *pModel = nullptr;
    hr = m_pSWR->GetModel3D(&pModel);
    ReleaseInterface(pModel);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x4F07);
        return hr;
    }
    hr = m_pSWR->Validate();
    if (FAILED(hr))
        MilTrace(hr, 0x4F08);
    return hr;
}

// PORT10: not in the original. The transitions' gutter (CTransitionScheduler::TransitionBitmap) beside a playing window
// whose target asks for it, placed as 10240's CTransitionVisualController::CreateGutterAnimationComponentsForRect (udwm
// 0x18008C4D4) places it: as high as the window, as wide as the bitmap's aspect makes it, against the window's left or
// right edge, with the window's opacity. 10240 animates each gutter from beside the begin rectangle to beside the end
// rectangle; here it follows the window's frame, which goes the same way.
HRESULT CTopLevelWindow3D::UpdateTransitionGutters(const TransitionFrame &frame)
{
    CTransitionScheduler *pTransitions = CDesktopManager::s_pDesktopManagerInstance->m_pTransitions;
    CBitmapSource *pBitmap = pTransitions ? pTransitions->GetGutterBitmap() : nullptr;
    if (!m_pPlay || !m_pPlay->gutter || !pBitmap || pBitmap->m_cx <= 0 || pBitmap->m_cy <= 0)
    {
        ReleaseTransitionGutters();
        return S_OK;
    }

    // The window's rectangle in this frame (UpdateScene3DResource's viewport).
    const RECT &rcWindow = m_pWindowData->m_rcVisual;
    double cxWindow = rcWindow.right - rcWindow.left < 0 ? 0 : rcWindow.right - rcWindow.left;
    double cyWindow = rcWindow.bottom - rcWindow.top < 0 ? 0 : rcWindow.bottom - rcWindow.top;
    double scaleX = frame.scaleX > 0.0001 ? frame.scaleX : 0.0001;
    double scaleY = frame.scaleY > 0.0001 ? frame.scaleY : 0.0001;
    double left = frame.x + frame.originX * cxWindow * (1.0 - scaleX);
    double top = frame.y + frame.originY * cyWindow * (1.0 - scaleY);
    int cyGutter = (int)(cyWindow * scaleY + 0.5);
    int cxGutter = MulDiv(pBitmap->m_cx, cyGutter, pBitmap->m_cy);

    static const DWORD c_rgSides[2] = { TRANSITION_GUTTER_LEFT, TRANSITION_GUTTER_RIGHT };
    HRESULT hr = S_OK;
    for (UINT i = 0; i < 2; i++)
    {
        CImage *&pGutter = m_rgpGutters[i];
        if (!(m_pPlay->gutter & c_rgSides[i]))
        {
            if (pGutter)
            {
                RemoveChild(pGutter);
                ReleaseInterface(pGutter);
            }
            continue;
        }
        if (!pGutter)
        {
            hr = CImage::Create(CDesktopManager::s_pDesktopManagerInstance->m_pChannel, &pGutter);
            if (FAILED(hr))
            {
                MilTrace(hr, 0x4F0A);
                return hr;
            }
            hr = AddChild(pGutter, true);
            if (FAILED(hr))
            {
                MilTrace(hr, 0x4F0B);
                ReleaseInterface(pGutter);
                return hr;
            }
        }
        hr = pGutter->SetBitmapSource(pBitmap);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x4F0C);
            return hr;
        }
        int x = i == 0 ? (int)(left + 0.5) - cxGutter : (int)(left + cxWindow * scaleX + 0.5);
        POINT pt = { x, (int)(top + 0.5) };
        SIZE size = { cxGutter, cyGutter };
        pGutter->SetOffset(&pt);
        hr = pGutter->SetSize(&size);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x4F0D);
            return hr;
        }
        pGutter->SetOpacity(frame.alpha);
    }
    return hr;
}

// PORT10: not in the original. The gutters go with the play.
void CTopLevelWindow3D::ReleaseTransitionGutters()
{
    for (CImage *&pGutter : m_rgpGutters)
    {
        if (pGutter)
        {
            RemoveChild(pGutter);
            ReleaseInterface(pGutter);
        }
    }
}

// PORT10: not in the original. The held state, or the play at the timeline's offset.
void CTopLevelWindow3D::GetTransitionFrame(TransitionFrame *pFrame)
{
    if (!m_pPlay)
    {
        CTransitionScheduler::GetHoldFrame(m_pWindowData, pFrame);
        return;
    }
    double offset = 0.0;
    if (m_pTimeline)
        m_pTimeline->GetTimelineOffset(CDesktopManager::GetGlobalTime(), &offset);
    CTransitionScheduler::Evaluate(*m_pPlay, offset * 1000.0, pFrame);
}
