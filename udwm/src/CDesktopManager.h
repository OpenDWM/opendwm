#pragma once

// docs/CDesktopManager.md: the process-wide singleton. It owns the MIL channel, the redirection manager, the scene
// root, the window list, Flip3D and live preview, the theme and colorization state, and the DWM event thread.

#include "CBaseObject.h"
#include "CGlassColorizationParameters.h"
#include "DynArrayImpl.h"
#include "milcore.h"
#include <wincodec.h>
#include <uxtheme.h>

class CGlassColorizationResources;
class CResource;
class CVisual;
class CMagnifierControl;
class CGlyphCache;
class CIconicBitmapRegistry;
class CWindowList;
class CTransitionScheduler;
class CFlip3D;
class CFlip3DAccessible;
class CLivePreview;
struct IDwmRedirectionManager;
struct MILCMD_DWM_REDIRECTION_ACTIVATELIVEPREVIEW;

// The recursive lock every entry point takes (CDwmCS in the binary). Initialized by a static
// constructor, deleted by its atexit destructor.
class CDwmCS
{
public:
    CDwmCS() { InitializeCriticalSection(&m_cs); }
    ~CDwmCS() { DeleteCriticalSection(&m_cs); }

    void Enter() { EnterCriticalSection(&m_cs); }
    void Leave() { LeaveCriticalSection(&m_cs); }

    CRITICAL_SECTION m_cs;
};

// The licensing (SL) policy features, docs/CDesktopManager.md "IsFeatureEnabled". 0..4 are cached.
enum DwmFeature
{
    DwmFeatureTransparency = 0,
    DwmFeatureThumbnails = 1,
    DwmFeatureAnimatedTransitions = 2,
    DwmFeatureComposition = 3,
    DwmFeatureLivePreview = 4,
    DwmFeatureFlip3D = 6,
};

// The event thread's messages (thread messages unless noted).
enum : UINT
{
    WM_DWM_STARTANIMATIONS          = WM_USER,      // wake up: animations may restart
    WM_DWM_STARTORSTOPFLIP3D        = WM_USER + 1,
    WM_DWM_REGISTERHOTKEYS          = WM_USER + 2,
    WM_DWM_SWITCHTOWINDOW           = WM_USER + 3,
    WM_DWM_SETFOREGROUNDWINDOW      = WM_USER + 4,  // posted to the input windows
    WM_DWM_ACTIVATELIVEPREVIEW      = WM_USER + 5,
    WM_DWM_MITNCACTION              = WM_USER + 6,  // PORT10: wParam = MitNcAction* (platform/MitHitTest.cpp)
};

// The request PostActivateLivePreview hands to the event thread (heap block, freed there).
struct LivePreviewRequest
{
    UINT fActivate;     // +0x00
    HWND hwndPeek;      // +0x08
    HWND hwndOwner;     // +0x10
    UINT trigger;       // +0x18 LIVEPREVIEW_TRIGGER; 2 = from the taskbar (guess)
    UINT flags;         // +0x1C
};
static_assert(sizeof(LivePreviewRequest) == 32, "LivePreviewRequest layout");

enum LIVEPREVIEW_TRIGGER : UINT;

class CDesktopManager : public CBaseObject
{
public:
    static HRESULT Create(const StartupInfo *pStartupInfo, CompositionInfo *pCompositionInfo,
                          CDesktopManager **ppDesktopManager);

    // 0x7FF72FAAE80 CDesktopManager::GetGlobalTime
    static double GetGlobalTime() { return s_pDesktopManagerInstance->m_globalTime; }

    static HRESULT RegisterForGlobalTimeChangeNotification(CVisual *pVisual);
    static bool UnregisterForGlobalTimeChangeNotification(CVisual *pVisual);
    static bool IsFeatureEnabled(DwmFeature feature);
    static bool IsLivePreviewAllowed();
    static bool AdjustDesktopWindowSize(HWND hwnd, RECT *prc);
    static HRESULT GetSharedAmbientLight(CResource **ppLight);
    static HRESULT RegisterHotkeys(bool fRegister);
    static HRESULT EnableGlobalInputHooks(bool fEnable);
    static HRESULT EnableLivePreviewInputHooks(bool fEnable, bool fZeroSize);
    static HRESULT SetForegroundWindowAsync(HWND hwndTarget, HWND hwnd, bool fShow);
    static HRESULT ActivateLivePreview(LivePreviewRequest *pRequest);

    HRESULT UpdateSceneImpl();
    HRESULT UpdateSettings(ULONG flags);
    void RereadUserSettings();                  // PORT10: not in the original
    HRESULT SendRoundTripRequest(UINT *pCounter);
    HRESULT PostStartAnimations();
    HRESULT PostActivateLivePreview(const MILCMD_DWM_REDIRECTION_ACTIVATELIVEPREVIEW *pMessage);
    HRESULT PostStartOrStopFlip3D(bool fUnused);
    void PostRegisterHotkeys(bool fRegister);
    HRESULT NotifyRedirectionShutdown();
    void ShowDesktopWindowReplacement(bool fShow);
    void UpdateWindowShadows();
    void ApplyColorizationParameters(const CGlassColorizationParameters *pParameters, bool fLoaded, bool fNotify);
    void GetEffectiveGlassColorizationParameters(bool fMaximizedAware, bool fForceMaximized, bool fNoFactor,
                                                 float factor, CGlassColorizationParameters *pParameters);
    HRESULT SetGlassColorizationColorResource(CGlassColorizationResources *pResources, bool fMaximizedAware,
                                              bool fForceMaximized, bool fNoFactor, float factor);
    float GetAdjustedEnvironmentMapOpacity(float opacity) const;
    void UpdateBackdropGlass();                 // PORT10: not in the original (docs/accent-plan.md section 9)
    HRESULT ModeChangeImpl();
    HRESULT EnableRenderTargetImpl(bool fEnable);

    MIL_CHANNEL__ *GetChannel() const { return m_pChannel; }
    IWICImagingFactory *GetWICFactory() const { return m_pWICFactory; }

    static CDesktopManager *s_pDesktopManagerInstance;  // 0x7FF72FE90D0
    static CDwmCS s_csDwmInstance;                      // 0x7FF72FEA190

protected:
    CDesktopManager();
    ~CDesktopManager() override;

    template <typename T, typename... Args> friend T *HeapNew(Args... args);
    friend class CDesktopManagerTestAccess;    // tests/FakeWindow.h

private:
    struct HOTKEY
    {
        int id;
        UINT fsModifiers;
        UINT vk;
    };
    static const HOTKEY s_rgHotKeys[3];                 // 0x7FF72FEA250
    static BOOL s_fFireAnimationFinished;               // 0x7FF72FEA4EC
    static bool s_fFeaturesCached;                      // 0x7FF72FE9088 IsFeatureEnabled
    static bool s_rgfFeaturesEnabled[5];                // 0x7FF72FEA1F0

    static DWORD WINAPI DwmEventThreadProc(void *pvEvent);
    static HRESULT ProcessAnimationTick(LARGE_INTEGER *pLastTick, LARGE_INTEGER *pFrequency, bool *pfDirty);
    static void HandleThreadMessage(UINT message, WPARAM wParam, LPARAM lParam);
    static HRESULT RegisterWindowClass(const WCHAR *pszClassName, WNDPROC pfnWndProc, ATOM *pAtom);
    static HRESULT EnableInputHooksHelper(bool fEnable, bool fZeroSize, const WCHAR *pszClassName, HWND *phwnd);
    static LRESULT CALLBACK DwmInputWndProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam);
    static LRESULT CALLBACK DwmLivePreviewWndProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam);
    static HRESULT ProcessInput(UINT message, WPARAM wParam, LPARAM lParam);
    static HRESULT StartFlip3D(bool fSticky);
    static HRESULT StopFlip3D();
    static void SQMLivePreviewTrigger(LIVEPREVIEW_TRIGGER trigger);
    static BOOL CALLBACK CreateDesktopWindowForMonitor(HMONITOR hMonitor, HDC hdc, RECT *prcMonitor, LPARAM lParam);

    HRESULT Initialize(const StartupInfo *pStartupInfo, CompositionInfo *pCompositionInfo);
    HRESULT CreateRenderTargetAndRootVisual();
    HRESULT CreateDesktopRenderTarget();
    HRESULT ReleaseDesktopRenderTarget();
    bool CheckForActiveAnimations();
    HRESULT UpdateGlobalTime(double dt, bool *pfDirty);
    HRESULT LoadTheme();
    void UnloadTheme();
    void SetupColorization(bool fOpaqueFallback, bool fPowerMode);
    void CreateDesktopWindowReplacement();
    void DestroyDesktopWindowReplacement();

public:
    BYTE m_fUsePremultRT;                       // +0x10 (guess) set to 1 in the ctor
    BYTE m_fDesktopReplacementWanted;           // +0x11
    bool m_fDropShadow;                         // +0x12 SPI_GETDROPSHADOW
    BYTE m_bAnimationsActive;                   // +0x13
    BYTE m_bRoundTripPending;                   // +0x14
    BYTE m_bRedirShuttingDown;                  // +0x15
    BYTE m_bComInitialized;                     // +0x16
    BYTE m_bColorizationPowerMode;              // +0x17
    BYTE m_fAnyWindowMaximized;                 // +0x18
    BYTE m_bHotkeysRegistered;                  // +0x19
    BYTE m_bMinAnimateEnabled;                  // +0x1A
    BYTE m_fIconicRequestsPending;              // +0x1B
    UINT m_cWindowTransitions;                  // +0x1C running CTopLevelWindow3D animations
    MIL_CHANNEL__ *m_pChannel;                  // +0x20
    MilMarshalType::Enum m_marshalType;         // +0x28
    HMIL_CONNECTION__ *m_hConnection;           // +0x30
    IDwmRedirectionManager *m_pRedirectionManager;  // +0x38
    CResource *m_pDesktopRenderTarget;          // +0x40
    UINT m_cxMaxTexture;                        // +0x48
    UINT m_cyMaxTexture;                        // +0x4C
    CVisual *m_pColorRootVisual;                // +0x50
    CMagnifierControl *m_pMagnifier;            // +0x58
    CVisual *m_pSceneRootVisual;                // +0x60
    CGlyphCache *m_pGlyphCache;                 // +0x68
    CIconicBitmapRegistry *m_pIconicRegistry;   // +0x70
    CResource *m_pSharedAmbientLight;           // +0x78
    IWICImagingFactory *m_pWICFactory;          // +0x80
    NONCLIENTMETRICSW m_nonClientMetrics;       // +0x88
    int m_vsLeft;                               // +0x280 SM_XVIRTUALSCREEN
    int m_vsTop;                                // +0x284 SM_YVIRTUALSCREEN
    int m_vsWidth;                              // +0x288 SM_CXVIRTUALSCREEN
    int m_vsHeight;                             // +0x28C SM_CYVIRTUALSCREEN
    double m_dpiScaleX;                         // +0x290
    double m_dpiScaleY;                         // +0x298
    CWindowList *m_pWindowList;                 // +0x2A0
    CFlip3D *m_pFlip3D;                         // +0x2A8
    CFlip3DAccessible *m_pFlip3DAccessible;     // +0x2B0
    int m_themeColorA;                          // +0x2B8 DWMWindow part 0 state 0, TMT 2431 (opaque)
    int m_themeColorB;                          // +0x2BC part 56 state 1 (normal)
    int m_themeColorC;                          // +0x2C0 part 56 state 3 (maximized)
    CLivePreview *m_pLivePreview;               // +0x2C8
    CGlassColorizationParameters m_colorization;    // +0x2D0
    double m_globalTime;                        // +0x2F0 animation clock, seconds
    DynArray<CVisual *> m_globalTimeVisuals;    // +0x2F8
    DWORD m_startupFlags0;                      // +0x318 StartupInfo::dwPreferences
    DWORD m_startupFlags1;                      // +0x31C StartupInfo::dwPolicies
    DWORD m_dpiX;                               // +0x320
    DWORD m_dpiY;                               // +0x324
    HTHEME m_hThemeDWM;                         // +0x328
    HMODULE m_hThemeModule;                     // +0x330
    HANDLE m_hEventThread;                      // +0x338
    HWND m_hwndFlip3DHook;                      // +0x340
    HWND m_hwndLivePreviewHook;                 // +0x348
    DWORD m_compositionAssessmentResult;        // +0x350
    float m_animTuning[9];                      // +0x354 minimize animation tuning (ctor constants)
    int m_maxConcurrentTransitions;             // +0x378 10
    DWORD m_roundTripCounter;                   // +0x37C
    CTransitionScheduler *m_pTransitions;       // +0x380 PORT10: 10240's transitions (docs/CTransitionScheduler.md)
};
static_assert(offsetof(CDesktopManager, m_fDropShadow) == 0x12, "CDesktopManager layout");
static_assert(offsetof(CDesktopManager, m_pChannel) == 0x20, "CDesktopManager layout");
static_assert(offsetof(CDesktopManager, m_marshalType) == 0x28, "CDesktopManager layout");
static_assert(offsetof(CDesktopManager, m_cxMaxTexture) == 0x48, "CDesktopManager layout");
static_assert(offsetof(CDesktopManager, m_pWICFactory) == 0x80, "CDesktopManager layout");
static_assert(offsetof(CDesktopManager, m_vsLeft) == 0x280, "CDesktopManager layout");
static_assert(offsetof(CDesktopManager, m_pWindowList) == 0x2A0, "CDesktopManager layout");
static_assert(offsetof(CDesktopManager, m_colorization) == 0x2D0, "CDesktopManager layout");
static_assert(offsetof(CDesktopManager, m_globalTime) == 0x2F0, "CDesktopManager layout");
static_assert(offsetof(CDesktopManager, m_globalTimeVisuals) == 0x2F8, "CDesktopManager layout");
static_assert(offsetof(CDesktopManager, m_startupFlags0) == 0x318, "CDesktopManager layout");
static_assert(offsetof(CDesktopManager, m_hThemeDWM) == 0x328, "CDesktopManager layout");
static_assert(offsetof(CDesktopManager, m_compositionAssessmentResult) == 0x350, "CDesktopManager layout");
static_assert(offsetof(CDesktopManager, m_maxConcurrentTransitions) == 0x378, "CDesktopManager layout");
static_assert(offsetof(CDesktopManager, m_pTransitions) == 0x380, "CDesktopManager layout");
static_assert(sizeof(CDesktopManager) == 0x388, "CDesktopManager layout");

// 0x7FF72FE90E0 g_pdmInstance: the instance DwmClientStartup creates (owns one reference).
extern CDesktopManager *g_pdmInstance;

// Holds CDesktopManager::s_csDwmInstance for a scope (every notification and DWM message handler takes it).
class CDwmLock
{
public:
    CDwmLock() { CDesktopManager::s_csDwmInstance.Enter(); }
    ~CDwmLock() { CDesktopManager::s_csDwmInstance.Leave(); }
};

// The singleton, for code that reads its fields.
inline CDesktopManager *Desk()
{
    return CDesktopManager::s_pDesktopManagerInstance;
}
