#pragma once

#include "CGenericTableMap.h"
#include "CTimeline.h"
#include "CVisual.h"
#include "D2DMath.h"

class CResource;
class CWindowData;
struct Flip3DWindow;

// CFlip3D dirty bits (on top of CVisual's).
enum : DWORD
{
    FLIP3D_DIRTY_SWR        = 0x0080,   // validate the windows' SWRs
    FLIP3D_DIRTY_STRUCTURE  = 0x1000,   // window order and the model list
    FLIP3D_DIRTY_CAMERA     = 0x2000,
    FLIP3D_DIRTY_MODELS     = 0x4000,   // window transforms and opacities, the scene
    FLIP3D_DIRTY_WASH       = 0x8000,   // the desktop's darkening
};

// CFlip3D::m_flags
enum : BYTE
{
    FLIP3D_STICKY           = 0x01,     // Win+Ctrl+Tab: stays up when the Win key is released
    FLIP3D_WINKEY_LAST      = 0x02,     // the last key pressed was a Win key
    FLIP3D_MONITOR_DIRTY    = 0x04,     // the scene's viewport needs resending
    FLIP3D_ROTATE_BACKWARD  = 0x08,     // the running step moves the front window to the back
    FLIP3D_ROTATING         = 0x10,     // the first half of a rotation step (the incoming window is drawn)
};

// CFlip3D::m_state
enum Flip3DState : UINT
{
    Flip3DIdle = 0,
    Flip3DEntering = 1,
    Flip3DSelecting = 2,        // exiting while rotating to the chosen window
    Flip3DExiting = 3,
    Flip3DActive = 4,
    Flip3DRotatingToWindow = 5, // Home key / accSelect
};

// docs/CFlip3D.md: Flip3D (Win+Tab). While shown, the windows are drawn as 3D models in a scene over the darkened
// desktop, stacked along a Bezier curve; the keyboard, wheel and mouse rotate the stack and pick a window.
class CFlip3D : public CVisual
{
public:
    HRESULT Initialize(MIL_CHANNEL__ *const pChannel) override;               // 1
    HRESULT ValidateVisual() override;                                          // 3
    HRESULT OnGlobalTimeUpdated() override;                                     // 12

    HRESULT EnterView(bool fSticky);
    HRESULT BeginExitView();
    void ImmediateExitView();
    HRESULT OnActivate(bool fActive);
    HRESULT OnDisplayChange();
    HRESULT OnWindowCreate(CWindowData *pWindowData);
    void OnWindowDestroy(CWindowData *pWindowData);
    void OnWindowMoveSize(CWindowData *pWindowData);
    HRESULT OnWindowOwnerChanged(CWindowData *pWindowData);
    HRESULT OnWindowShowHide(CWindowData *pWindowData, bool *pfInView);
    HRESULT ProcessKeyboardInput(bool fDown, ULONG vk, bool fRepeat);
    HRESULT ProcessMouseMove(const POINT &pt, ULONG fButton, ULONG keys);
    HRESULT ProcessMouseWheel(int delta, bool fHorizontal);
    HRESULT RotateList(int delta);

    // Used by CFlip3DAccessible.
    Flip3DWindow *GetFrontWindow();
    Flip3DWindow *GetBackWindow();
    Flip3DWindow *GetWindowByIndex(int index);
    UINT DistanceBetween(const Flip3DWindow *pFrom, const Flip3DWindow *pTo, bool fForward);
    Flip3DWindow *HitTest3DScene(const POINT &pt);
    HRESULT SelectWindow(Flip3DWindow *pWindow);
    HRESULT BeginRotateToWindow(const Flip3DWindow *pWindow);

    // Used by Flip3DWindow.
    static void NormalizeWindowSize(D2DVector2 *pSize, const MilPointAndSizeD *pWorkArea);
    bool AreAllQualifiedWindowsVisible() const;

    CFlip3D();

protected:
    ~CFlip3D() override;

    HRESULT EnterViewEncrypted(bool fSticky);
    void DeactivateTimeline(CTimeline<float> **ppTimeline);
    HRESULT ActivateTimeline(CTimeline<float> **ppTimeline, double duration, float from, float to, int easing);
    bool QualifiesForView(CWindowData *pWindowData);
    bool ShouldBeHidden(const CWindowData *pWindowData);
    bool IsVisibleInView(const Flip3DWindow *pWindow);
    Flip3DWindow *WindowBeingFlipped();
    void InitializeModelAndCamera();
    HRESULT AddNewWindowToBack(CWindowData *pWindowData);
    void RemoveWindowFromView(Flip3DWindow *pWindow);
    HRESULT MoveAllEnabledWindowsAboveFlip3D();
    void DestroyWindow(Flip3DWindow *pWindow);
    HRESULT UpdateMonitorRect();
    HRESULT EnsureInstructions();
    HRESULT UpdateScene3D();
    HRESULT UpdateCamera();
    HRESULT UpdateDesktopWash();
    HRESULT UpdateStructure();
    void GetWorldFromParametric(float t, Flip3DWindow *pWindow);
    HRESULT UpdateModels();
    HRESULT TickRepeatedRotate();
    void StopRotation();
    HRESULT SelectFrontWindow();
    Flip3DWindow *LookupWindow(CWindowData *pWindowData);

    template <typename T, typename... Args> friend T *HeapNew(Args... args);

public:
    BYTE m_flags;                           // +0xE0 FLIP3D_*
    UINT m_state;                           // +0xE4 Flip3DState
    CVisual *m_pBackgroundVisual;           // +0xE8 the darkened desktop (a rectangle)
    CVisual *m_pSceneVisual;                // +0xF0 draws m_pScene3D
    D2DMatrix m_matEyeToWorld;              // +0xF8 inverse of m_matView
    D2DMatrix m_matView;                    // +0x138
    D2DMatrix m_matProjection;              // +0x178
    CResource *m_pScene3D;                  // +0x1B8 TYPE_SCENE3D
    CResource *m_pCamera;                   // +0x1C0 TYPE_MATRIXCAMERA
    CResource *m_pModelGroup;               // +0x1C8 TYPE_MODEL3DGROUP: the ambient light and the windows
    CResource *m_pWashOpacity;              // +0x1D0 TYPE_DOUBLERESOURCE
    Flip3DWindow *m_pPressedWindow;         // +0x1D8 under the left button when it went down
    Flip3DWindow *m_pHomeWindow;            // +0x1E0 the front window when the view opened (Home key)
    Flip3DWindow *m_pRotateTarget;          // +0x1E8 Flip3DRotatingToWindow's target
    Flip3DWindow *m_pSelectedWindow;        // +0x1F0 the window to switch to on exit
    Flip3DWindow *m_pFlipOutgoing;          // +0x1F8 the rotation step's two windows
    Flip3DWindow *m_pFlipIncoming;          // +0x200
    CTimeline<float> *m_pEnterExitTimeline; // +0x208 0 -> 1 entering, 1 -> 0 leaving
    CTimeline<float> *m_pRotateTimeline;    // +0x210 one rotation step, 0 -> 1
    RECT m_rcVirtualScreen;                 // +0x218
    MilPointAndSizeD m_workArea;            // +0x228 the primary monitor's work area
    LIST_ENTRY m_windows;                   // +0x248 Flip3DWindow::m_link, head = back
    RTL_GENERIC_TABLE m_windowTable;        // +0x258 the Flip3DWindow elements, by CWindowData
    UINT m_cWindows;                        // +0x2A0
    UINT m_cMaxVisible;                     // +0x2A4 10
    float m_rotateStep;                     // +0x2A8 duration of a repeated step; its sign is the direction
    int m_wheelAccumulator;                 // +0x2AC in wheel units (120 a step)
    UINT m_vkRepeat;                        // +0x2B0 the key held down (auto-repeat)
    D2DVector3 m_curveA;                    // +0x2B4 the stack's quadratic Bezier (back)
    D2DVector3 m_curveB;                    // +0x2C0
    D2DVector3 m_curveC;                    // +0x2CC (front)
    D2DVector3 m_sizeCurve;                 // +0x2D8 window size scale by how much of the screen it fills
    D2DVector3 m_cameraOffset;              // +0x2E4
    D2DVector3 m_cameraAngles;              // +0x2F0 pitch, yaw, roll (radians)
    float m_cameraScale;                    // +0x2FC projection size in the view
};
static_assert(offsetof(CFlip3D, m_state) == 0xE4, "CFlip3D layout");
static_assert(offsetof(CFlip3D, m_matEyeToWorld) == 0xF8, "CFlip3D layout");
static_assert(offsetof(CFlip3D, m_pScene3D) == 0x1B8, "CFlip3D layout");
static_assert(offsetof(CFlip3D, m_pEnterExitTimeline) == 0x208, "CFlip3D layout");
static_assert(offsetof(CFlip3D, m_rcVirtualScreen) == 0x218, "CFlip3D layout");
static_assert(offsetof(CFlip3D, m_workArea) == 0x228, "CFlip3D layout");
static_assert(offsetof(CFlip3D, m_windows) == 0x248, "CFlip3D layout");
static_assert(offsetof(CFlip3D, m_windowTable) == 0x258, "CFlip3D layout");
static_assert(offsetof(CFlip3D, m_cWindows) == 0x2A0, "CFlip3D layout");
static_assert(offsetof(CFlip3D, m_curveA) == 0x2B4, "CFlip3D layout");
static_assert(offsetof(CFlip3D, m_cameraScale) == 0x2FC, "CFlip3D layout");
static_assert(sizeof(CFlip3D) == 0x300, "CFlip3D layout");
