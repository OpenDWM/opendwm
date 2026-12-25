#include "CDesktopManager.h"
#include "CDwmWinSqm.h"
#include "CBitmapSource.h"
#include "CDrawImageInstruction.h"
#include "CFlip3D.h"
#include "CFlip3DAccessible.h"
#include "CGlassColorizationResources.h"
#include "CGlyphCache.h"
#include "CIconicBitmapRegistry.h"
#include "CLivePreview.h"
#include "CMagnifierControl.h"
#include "CResource.h"
#include "CTopLevelWindow.h"
#include "CTransitionScheduler.h"
#include "CVisual.h"
#include "CWindowIconic.h"
#include "CWindowList.h"
#include "Globals.h"
#include "UdwmEtw.h"
#include "dwmredir.h"
#include "platform/ThemeSource.h"
#include "platform/Hosted.h"
#include "platform/Licensing.h"
#include "platform/MitHitTest.h"
#include "platform/Platform.h"
#include "platform/UserKeys.h"

// user32's private PaintMonitor (src/import/user32private.def): paints the desktop of one monitor.
extern "C" BOOL WINAPI PaintMonitor(HMONITOR hMonitor, HDC hdc, const RECT *prc);

// windowscodecs.dll: the WIC factory without COM activation.
extern "C" HRESULT WINAPI WICCreateImagingFactory_Proxy(UINT sdkVersion, IWICImagingFactory **ppFactory);


// 0x7FF72FE90D0 CDesktopManager::s_pDesktopManagerInstance (set by the constructor)
CDesktopManager *CDesktopManager::s_pDesktopManagerInstance;

// 0x7FF72FEA190 CDesktopManager::s_csDwmInstance
// 0x7FF72FBA698 _dynamic_initializer_for__CDesktopManager::s_csDwmInstance__
// 0x7FF72FE123C _dynamic_atexit_destructor_for__CDesktopManager::s_csDwmInstance__
CDwmCS CDesktopManager::s_csDwmInstance;

// 0x7FF72FEA4EC CDesktopManager::s_fFireAnimationFinished
BOOL CDesktopManager::s_fFireAnimationFinished;

// 0x7FF72FEA250 CDesktopManager::s_rgHotKeys: Win+Tab, Win+Shift+Tab, Win+Ctrl+Tab (sticky).
const CDesktopManager::HOTKEY CDesktopManager::s_rgHotKeys[3] = {
    { 0, MOD_WIN, VK_TAB },
    { 1, MOD_WIN | MOD_SHIFT, VK_TAB },
    { 2, MOD_WIN | MOD_CONTROL, VK_TAB },
};

// 0x7FF72FE90E0 g_pdmInstance
CDesktopManager *g_pdmInstance;

// 0x7FF72FE39E8: the SL policy value for each DwmFeature (slot 5 is unused).
static const WCHAR *const c_rgpszFeatureNames[7] = {
    L"Microsoft-Windows-DesktopWindowManager-Core-TransparencyAllowed",
    L"Microsoft-Windows-DesktopWindowManager-Core-ThumbnailsAllowed",
    L"Microsoft-Windows-DesktopWindowManager-Core-AnimatedTransitionsAllowed",
    L"Microsoft-Windows-DesktopWindowManager-Core-CompositionAllowed",
    L"Microsoft-Windows-DesktopWindowManager-Core-LivePreviewAllowed",
    nullptr,
    L"Microsoft-Windows-DesktopWindowManager-Core-Flip3dAllowed",
};

// 0x7FF72FEA2A8: the live-preview input window's property.
static const WCHAR c_szLivePreviewWindowProp[] = L"LivePreviewWindow";

// PORT10: dwm.exe's policy table (dwm 0x100014B60 c_rgPolicies; every default is 0), for RereadUserSettings.
static const struct
{
    const WCHAR *pszValue;
    DWORD dwFlag;
} c_rgPolicies[] = {
    {L"DisallowAnimations", DWM_POLICY_DISALLOW_ANIMATIONS},
    {L"DisallowColorizationColorChanges", DWM_POLICY_DISALLOW_COLORIZATION_COLOR_CHANGES},
    {L"DisallowComposition", DWM_POLICY_DISALLOW_COMPOSITION},
    {L"DisallowFlip3D", DWM_POLICY_DISALLOW_FLIP3D},
    {L"DefaultColorizationColorState", DWM_POLICY_DEFAULT_COLORIZATION_COLOR_STATE},
};

// Failures these lists name are not reported (the ignore lists MilInstrumentationCheckHR takes).
static const LONG c_rgIgnoreStartup[] = { (LONG)0x88980701 };                      // 0x7FF72FE46BC
static const LONG c_rgIgnoreInputHooks[] = { WGXERR_WIN32ERROR, E_HANDLE };        // 0x7FF72FE46D8
static const LONG c_rgIgnoreNotSupported[] = { HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED) };
static const LONG c_rgIgnoreClassExists[] = { HRESULT_FROM_WIN32(ERROR_CLASS_ALREADY_EXISTS) };
static const LONG c_rgIgnoreInput[] = { HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED), WGXERR_WIN32ERROR,
                                        HRESULT_FROM_WIN32(ERROR_ACCESS_DENIED) };

#define TRACE_IGNORING(list, hr, line) MilInstrumentationCheckHR(5, (list), ARRAYSIZE(list), (hr), (line))

// Opcode 66 on the desktop render target: create it over the whole desktop.
struct MILCMD_DESKTOPRENDERTARGET
{
    UINT Type;
    HMIL_RESOURCE Handle;
    ULONGLONG reserved08;
    UINT scaleX;            // +0x10 16.16 fixed point
    UINT scaleY;            // +0x14
    UINT reserved18[4];
    UINT usage;             // +0x28
    UINT fEnabled;          // +0x2C
};
static_assert(sizeof(MILCMD_DESKTOPRENDERTARGET) == 0x30, "MILCMD_DESKTOPRENDERTARGET");
const UINT MilCmdDesktopRenderTarget = 66;
const UINT MilCmdDesktopRenderTargetSetRoot = 69;     // {69, h, root visual handle or 0}
const UINT c_usagePremultiplied = 66584;               // 0x10418
const UINT c_usageDefault = 66588;                     // 0x1041C

// Opcode 125 on the shared ambient light: a white light.
struct MILCMD_AMBIENTLIGHT
{
    UINT Type;
    HMIL_RESOURCE Handle;
    float color[4];         // +0x08
    HMIL_RESOURCE hColorAnimations;
    UINT reserved;
};
static_assert(sizeof(MILCMD_AMBIENTLIGHT) == 0x20, "MILCMD_AMBIENTLIGHT");
const UINT MilCmdAmbientLight = 125;

// ---- Lifetime -------------------------------------------------------------------------------------------

// 0x7FF72FB8D04 CDesktopManager::CDesktopManager
// The instance is allocated zeroed. m_animTuning: pivot (0, 1, 0), opacity factor 0.85, start rotation (5, 8, -4)
// degrees, minimized-rectangle width factor 0.6 and x-offset factor 0.3 (CTopLevelWindow3D).
CDesktopManager::CDesktopManager()
{
    m_animTuning[0] = 0.0f;
    m_animTuning[2] = 0.0f;
    m_animTuning[1] = 1.0f;
    m_animTuning[3] = 0.85f;
    m_animTuning[4] = 5.0f;
    m_animTuning[5] = 8.0f;
    m_animTuning[6] = -4.0f;
    m_animTuning[7] = 0.6f;
    m_animTuning[8] = 0.3f;
    m_maxConcurrentTransitions = 10;
    s_pDesktopManagerInstance = this;
    m_fUsePremultRT = 1;
    UpdateWindowShadows();
}

// 0x7FF72FC00B0 CDesktopManager::~CDesktopManager
// The event thread must be gone already (NotifyRedirectionShutdown).
CDesktopManager::~CDesktopManager()
{
    if (m_pFlip3D)
        m_pFlip3D->ImmediateExitView();

    UINT cVisuals = m_globalTimeVisuals.GetCount();
    if (cVisuals)
    {
        CVisual **ppVisuals = nullptr;
        m_globalTimeVisuals.DetachData(sizeof(CVisual *), (void **)&ppVisuals);
        for (UINT i = 0; i < cVisuals; i++)
            ppVisuals[i]->Release();
        WPF::g_pProcessHeap->Free(ppVisuals);
    }

    if (m_pWindowList)
    {
        delete m_pWindowList;
        m_pWindowList = nullptr;
    }
    if (m_pTransitions)     // PORT10
    {
        delete m_pTransitions;
        m_pTransitions = nullptr;
    }
    ReleaseInterface(m_pFlip3D);
    ReleaseInterface(m_pLivePreview);
    ReleaseInterface(m_pSceneRootVisual);
    ReleaseInterface(m_pColorRootVisual);
    ReleaseInterface(m_pMagnifier);
    ReleaseInterface(m_pSharedAmbientLight);
    if (m_pGlyphCache)
    {
        m_pGlyphCache->~CGlyphCache();
        WPF::g_pProcessHeap->Free(m_pGlyphCache);
        m_pGlyphCache = nullptr;
    }
    if (m_pIconicRegistry)
    {
        delete m_pIconicRegistry;
        m_pIconicRegistry = nullptr;
    }
    ReleaseInterface(m_pDesktopRenderTarget);
    UnloadTheme();
    if (m_pChannel)
    {
        MilConnection_DestroyChannel(m_pChannel);
        m_pChannel = nullptr;
    }
    if (m_pWICFactory)
    {
        m_pWICFactory->Release();
        m_pWICFactory = nullptr;
    }
    s_pDesktopManagerInstance = nullptr;
}

// 0x7FF72FB8E78 CDesktopManager::Create
// The binary writes g_pdmInstance directly (its only caller passes &g_pdmInstance); the out parameter is honored.
HRESULT CDesktopManager::Create(const StartupInfo *pStartupInfo, CompositionInfo *pCompositionInfo,
                                CDesktopManager **ppDesktopManager)
{
    s_csDwmInstance.Enter();
    HRESULT hr;
    CDesktopManager *pDesktop = HeapNew<CDesktopManager>();
    if (!pDesktop)
    {
        hr = E_OUTOFMEMORY;
        TRACE_IGNORING(c_rgIgnoreStartup, hr, 0x3BA);
    }
    else
    {
        hr = pDesktop->Initialize(pStartupInfo, pCompositionInfo);
        if (FAILED(hr))
        {
            TRACE_IGNORING(c_rgIgnoreStartup, hr, 0x3BE);
            pDesktop->Release();
        }
        else
        {
            *ppDesktopManager = pDesktop;
        }
    }
    s_csDwmInstance.Leave();
    return hr;
}

// 0x7FF72FB8F1C CDesktopManager::Initialize
// docs/udwm.md section 2. On failure everything set up so far with dwmredir is undone; the destructor does the
// rest.
HRESULT CDesktopManager::Initialize(const StartupInfo *pStartupInfo, CompositionInfo *pCompositionInfo)
{
    HANDLE hEvent = nullptr;
    bool fChannelUnregistered = false;  // created, not yet handed to dwmredir
    bool fChannelRegistered = false;    // DwmRedirectionManagerSetClientChannel ran
    bool fRedirectionStarted = false;   // DwmRedirectionManagerInitialize succeeded
    HRESULT hr;

    m_bRedirShuttingDown = 0;
    m_startupFlags0 = pStartupInfo->dwPreferences;
    m_startupFlags1 = pStartupInfo->dwPolicies;
    m_compositionAssessmentResult = pStartupInfo->dwCompositionAssessmentResult;
    m_cxMaxTexture = pStartupInfo->cxMaxTexture;
    m_cyMaxTexture = pStartupInfo->cyMaxTexture;
    m_hConnection = pCompositionInfo->hConnection;

    void *pv = WPF::g_pProcessHeap->AllocClear(sizeof(CWindowList));
    m_pWindowList = pv ? new (pv) CWindowList() : nullptr;
    if (!m_pWindowList)
    {
        hr = E_OUTOFMEMORY;
        TRACE_IGNORING(c_rgIgnoreStartup, hr, 0xA1);
        return hr;
    }
    // PORT10: not in the original (docs/CTransitionScheduler.md).
    pv = WPF::g_pProcessHeap->AllocClear(sizeof(CTransitionScheduler));
    m_pTransitions = pv ? new (pv) CTransitionScheduler() : nullptr;
    if (!m_pTransitions)
    {
        hr = E_OUTOFMEMORY;
        TRACE_IGNORING(c_rgIgnoreStartup, hr, 0x4F00);
        return hr;
    }

    SetPriorityClass(GetCurrentProcess(), DwmGetPriorityClass());
    ANIMATIONINFO animation = { sizeof(animation), 0 };
    if (SystemParametersInfoW(SPI_GETANIMATION, sizeof(animation), &animation, 0))
    {
        bool fMinAnimate = animation.iMinAnimate != 0;
        if (s_pDesktopManagerInstance->m_startupFlags1 & DWM_POLICY_DISALLOW_ANIMATIONS)
            fMinAnimate = false;
        s_pDesktopManagerInstance->m_bMinAnimateEnabled = fMinAnimate;
    }

    hr = DwmRedirectionManagerInitialize(pCompositionInfo, m_pWindowList, pStartupInfo->pfnTriggeredInfoNotification,
                                         &m_pRedirectionManager);
    if (FAILED(hr))
    {
        TRACE_IGNORING(c_rgIgnoreStartup, hr, 0xB8);
        goto Cleanup;
    }
    fRedirectionStarted = true;

    hr = MilConnection_CreateChannel(m_hConnection, pCompositionInfo->pChannel, &m_pChannel);
    if (FAILED(hr))
    {
        TRACE_IGNORING(c_rgIgnoreStartup, hr, 0xC0);
        goto Cleanup;
    }
    fChannelUnregistered = true;
    hr = MilChannel_GetMarshalType(m_pChannel, &m_marshalType);
    if (FAILED(hr))
    {
        TRACE_IGNORING(c_rgIgnoreStartup, hr, 0xC3);
        goto Cleanup;
    }
    DwmRedirectionManagerSetClientChannel(m_pChannel);
    fChannelRegistered = true;
    fChannelUnregistered = false;

    m_pGlyphCache = HeapNew<CGlyphCache>(m_pChannel);
    if (!m_pGlyphCache)
    {
        hr = E_OUTOFMEMORY;
        TRACE_IGNORING(c_rgIgnoreStartup, hr, 207);
        goto Cleanup;
    }
    hr = m_pGlyphCache->Init();
    if (FAILED(hr))
    {
        TRACE_IGNORING(c_rgIgnoreStartup, hr, 0xD0);
        goto Cleanup;
    }

    pv = WPF::g_pProcessHeap->AllocClear(sizeof(CIconicBitmapRegistry));
    m_pIconicRegistry = pv ? new (pv) CIconicBitmapRegistry() : nullptr;
    if (!m_pIconicRegistry)
    {
        hr = E_OUTOFMEMORY;
        TRACE_IGNORING(c_rgIgnoreStartup, hr, 211);
        goto Cleanup;
    }
    hr = m_pIconicRegistry->Init();
    if (FAILED(hr))
    {
        TRACE_IGNORING(c_rgIgnoreStartup, hr, 0xD4);
        goto Cleanup;
    }

    m_dpiX = pStartupInfo->dpiX;
    m_dpiY = pStartupInfo->dpiY;
    if (s_pDesktopManagerInstance->m_startupFlags0 & DWM_PREF_USE_DPI_SCALING)
    {
        m_dpiScaleX = (double)pStartupInfo->dpiX / 96.0;
        m_dpiScaleY = (double)pStartupInfo->dpiY / 96.0;
    }
    else
    {
        m_dpiScaleX = 1.0;
        m_dpiScaleY = 1.0;
    }
    if (McGenEventEnabled(UdwmStartup_Info))
        Template_qqqgg(&UdwmStartup_Info, m_startupFlags0, m_startupFlags1, 1, m_dpiScaleX, m_dpiScaleY);

    hr = WICCreateImagingFactory_Proxy(WINCODEC_SDK_VERSION1, &m_pWICFactory);
    if (FAILED(hr))
    {
        TRACE_IGNORING(c_rgIgnoreStartup, hr, 0xE9);
        goto Cleanup;
    }

    {
        CFlip3D *pFlip3D = HeapNew<CFlip3D>();
        if (!pFlip3D)
        {
            hr = E_OUTOFMEMORY;
            MilTrace(hr, 0x7F);
        }
        else
        {
            hr = pFlip3D->Initialize(m_pChannel);
            if (FAILED(hr))
            {
                MilTrace(hr, 0x7F);
                pFlip3D->Release();
            }
            else
            {
                m_pFlip3D = pFlip3D;
            }
        }
        if (FAILED(hr))
        {
            TRACE_IGNORING(c_rgIgnoreStartup, hr, 0xEB);
            goto Cleanup;
        }
    }

    {
        ULONG settings = 0xD;   // metrics, theme, system colors
        if (pStartupInfo->fAssessmentRecommendsOpaqueBlend)
            settings = 0x3D;    // + colorization, opaque fallback
        if (pStartupInfo->fPowerStateRecommendsOpaqueBlend)
            settings |= 0x50;   // + colorization, power mode
        hr = UpdateSettings(settings);
        if (FAILED(hr))
        {
            TRACE_IGNORING(c_rgIgnoreStartup, hr, 0x105);
            goto Cleanup;
        }
    }

    {
        CLivePreview *pLivePreview = HeapNew<CLivePreview>();
        if (!pLivePreview)
        {
            hr = E_OUTOFMEMORY;
            MilTrace(hr, 0x71);
        }
        else
        {
            hr = pLivePreview->Initialize(m_pChannel);
            if (FAILED(hr))
            {
                MilTrace(hr, 0x71);
                pLivePreview->Release();
            }
            else
            {
                m_pLivePreview = pLivePreview;
            }
        }
        if (FAILED(hr))
        {
            TRACE_IGNORING(c_rgIgnoreStartup, hr, 0x108);
            goto Cleanup;
        }
    }

    hr = CreateRenderTargetAndRootVisual();
    if (FAILED(hr))
    {
        TRACE_IGNORING(c_rgIgnoreStartup, hr, 0x114);
        goto Cleanup;
    }

    // The event thread signals the event once its window classes are registered; if it exits instead, its
    // handle is signaled.
    SetLastError(0);
    hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!hEvent)
    {
        hr = HrFromLastError();
        TRACE_IGNORING(c_rgIgnoreStartup, hr, 287);
        goto Cleanup;
    }
    SetLastError(0);
    m_hEventThread = CreateThread(nullptr, 0, DwmEventThreadProc, hEvent, 0, nullptr);
    if (!m_hEventThread)
    {
        hr = HrFromLastError();
        TRACE_IGNORING(c_rgIgnoreStartup, hr, 296);
        goto Cleanup;
    }
    {
        HANDLE rgHandles[2] = { hEvent, m_hEventThread };
        SetLastError(0);
        if (WaitForMultipleObjects(2, rgHandles, FALSE, INFINITE) != WAIT_OBJECT_0)
        {
            hr = HrFromLastError();
            TRACE_IGNORING(c_rgIgnoreStartup, hr, 314);
        }
    }
    // PORT10: extended Aero frame hit-testing on build 15063+ via native MIT callbacks (platform/MitHitTest.cpp).
    if (SUCCEEDED(hr))
        MitHitTest::Start(GetThreadId(m_hEventThread), pStartupInfo->hwndNotify);

Cleanup:
    if (FAILED(hr))
    {
        if (fChannelRegistered)
            DwmRedirectionManagerSetClientChannel(nullptr);
        if (fChannelUnregistered)
        {
            MilConnection_DestroyChannel(m_pChannel);
            m_pChannel = nullptr;
        }
        if (fRedirectionStarted)
        {
            NotifyRedirectionShutdown();
            DwmRedirectionManagerShutdown();
        }
    }
    if (hEvent)
        CloseHandle(hEvent);
    return hr;
}

// 0x7FF72FB93C0 CDesktopManager::CreateRenderTargetAndRootVisual
// color root (whole desktop, no z-buffer, the color-transform root) -> magnifier root -> scene root.
HRESULT CDesktopManager::CreateRenderTargetAndRootVisual()
{
    HRESULT hr = CVisual::Create(m_pChannel, &m_pColorRootVisual);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x2B5);
        return hr;
    }
    SIZE size = { INT_MAX, INT_MAX };
    hr = m_pColorRootVisual->SetSize(&size);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x2BC);
        return hr;
    }
    m_pColorRootVisual->DisableZBuffer();
    m_pColorRootVisual->SetColorTransformRoot();

    hr = CVisual::Create(m_pChannel, &m_pSceneRootVisual);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x2C8);
        return hr;
    }
    hr = CMagnifierControl::Create(m_pChannel, m_pDesktopRenderTarget, m_pColorRootVisual, m_pSceneRootVisual,
                                   &m_pMagnifier);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x2D3);
        return hr;
    }
    hr = m_pColorRootVisual->AddChild(m_pMagnifier->GetMagRootVisual(), true);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x2DC);
        return hr;
    }
    hr = m_pColorRootVisual->RenderRecursive();
    if (FAILED(hr))
    {
        MilTrace(hr, 0x2E2);
        return hr;
    }
    hr = MilChannel_CommitChannel(m_pChannel);
    if (FAILED(hr))
        MilTrace(hr, 0x2E4);
    return hr;
}

// 0x7FF72FBFD4C CDesktopManager::NotifyRedirectionShutdown
// Stops drawing and ends the event thread. The lock is dropped while waiting so the thread can finish its exit
// path, which takes it.
HRESULT CDesktopManager::NotifyRedirectionShutdown()
{
    m_bRedirShuttingDown = 1;
    HRESULT hr = s_pDesktopManagerInstance->EnableRenderTargetImpl(false);
    if (FAILED(hr))
        MilTrace(hr, 0x169);
    s_pDesktopManagerInstance->m_startupFlags0 |= DWM_PREF_STARTUP_IN_PROGRESS;
    EtwDescriptorEvent(UdwmShutdownMessage_Info);
    DestroyDesktopWindowReplacement();

    // PORT10: stop the MIT hit-test thread before tearing down the event thread it posts to, dropping
    // s_csDwmInstance while waiting (matching m_hEventThread below).
    s_csDwmInstance.Leave();
    MitHitTest::Stop();
    s_csDwmInstance.Enter();

    if (m_hEventThread)
    {
        SetLastError(0);
        if (!PostThreadMessageW(GetThreadId(m_hEventThread), WM_QUIT, 0, 0))
        {
            hr = HrFromLastError();
            MilTrace(hr, 0x174);
        }
        if (SUCCEEDED(hr))
        {
            s_csDwmInstance.Leave();
            SetLastError(0);
            if (WaitForSingleObject(m_hEventThread, INFINITE) != WAIT_OBJECT_0)
            {
                hr = HrFromLastError();
                MilTrace(hr, 0x17E);
            }
            s_csDwmInstance.Enter();
        }
        if (m_hEventThread)
        {
            CloseHandle(m_hEventThread);
            m_hEventThread = nullptr;
        }
    }
    return hr;
}

// ---- Settings, theme, colorization ---------------------------------------------------------------------

// 0x7FF72FB5418 CDesktopManager::UpdateSettings
// Flags: 0x1 metrics, 0x2 desktop replacement, 0x4 theme (implies colorization), 0x8 system colors,
// 0x10 colorization, 0x20 opaque fallback, 0x40 power mode, 0x100 drop shadows.
HRESULT CDesktopManager::UpdateSettings(ULONG flags)
{
    bool fColorization = (flags & 0x10) != 0;
    HRESULT hr = S_OK;
    // PORT10: Windows 7 takes the preference and policy bits from StartupInfo only. From Windows 10 on, the user's keys
    // arrive after StartupInfo was filled, with a settings change (docs/win10-plan.md section 6), so each change reads
    // them again, before the colorization below uses them.
    if (!Platform::IsWin7())
        RereadUserSettings();
    if (flags & 0x1)
    {
        m_nonClientMetrics.cbSize = sizeof(m_nonClientMetrics);
        SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(m_nonClientMetrics), &m_nonClientMetrics, 0);
        m_vsLeft = GetSystemMetrics(SM_XVIRTUALSCREEN);
        m_vsTop = GetSystemMetrics(SM_YVIRTUALSCREEN);
        m_vsWidth = GetSystemMetrics(SM_CXVIRTUALSCREEN);
        m_vsHeight = GetSystemMetrics(SM_CYVIRTUALSCREEN);
        hr = CTopLevelWindow::ReadSystemMetrics();
        if (FAILED(hr))
        {
            MilTrace(hr, 0xA72);
            return hr;
        }
        hr = s_pDesktopManagerInstance->m_pFlip3D->OnDisplayChange();
        if (FAILED(hr))
        {
            MilTrace(hr, 0xA73);
            return hr;
        }
    }
    if (flags & 0x4)
    {
        UnloadTheme();
        hr = LoadTheme();
        if (FAILED(hr))
            return hr;
        fColorization = true;
    }
    if (fColorization)
        SetupColorization((flags & 0x20) != 0, (flags & 0x40) != 0);
    if (flags & 0x8)
        CTopLevelWindow::ReadSystemColors();
    if ((flags & 0x2) && m_fDesktopReplacementWanted)
    {
        DestroyDesktopWindowReplacement();
        CreateDesktopWindowReplacement();
    }
    if (flags & 0x100)
        UpdateWindowShadows();
    // PORT10: DirectComposition's backdrops draw the glass of an active window's frame: dwmcore gets it again after each
    // change of theme (4) or colorization. Windows 7 has no DirectComposition.
    if (!Platform::IsWin7() && ((flags & 0x4) || fColorization))
        UpdateBackdropGlass();
    return hr;
}

// PORT10: not in the original. The bits udwm uses after startup, read with dwm.exe's lookups (ReadRegistrySettings):
// AnimationsShiftKey from the user's key, then HKLM; each policy from HKLM, then the user's policy key; 0 when
// absent. UseDPIScaling only sizes the startup, so it stays StartupInfo's. 10240's udwm asks dwm.exe's settings
// manager on each use (CDesktopManager::CheckAnyPreference 0x1800197F0, CheckAnyPolicy 0x180009178), and redoes
// m_bMinAnimateEnabled as Initialize does (10240 UpdateSettings 0x18001BA18, flag 0x200, which its sign-in sends).
void CDesktopManager::RereadUserSettings()
{
    DWORD dwValue = 0;
    DwmRegGetPreferenceDword(L"AnimationsShiftKey", &dwValue);
    if (dwValue)
        m_startupFlags0 |= DWM_PREF_ANIMATIONS_SHIFT_KEY;
    else
        m_startupFlags0 &= ~DWM_PREF_ANIMATIONS_SHIFT_KEY;

    for (UINT i = 0; i < ARRAYSIZE(c_rgPolicies); i++)
    {
        dwValue = 0;
        DwmRegGetPolicyDword(c_rgPolicies[i].pszValue, &dwValue);
        if (dwValue)
            m_startupFlags1 |= c_rgPolicies[i].dwFlag;
        else
            m_startupFlags1 &= ~c_rgPolicies[i].dwFlag;
    }

    ANIMATIONINFO animation = { sizeof(animation), 0 };
    if (SystemParametersInfoW(SPI_GETANIMATION, sizeof(animation), &animation, 0))
        m_bMinAnimateEnabled = animation.iMinAnimate != 0 && !(m_startupFlags1 & DWM_POLICY_DISALLOW_ANIMATIONS);
}

// 0x7FF72FB8DC4 CDesktopManager::UpdateWindowShadows
// BUG FIX (udwm.md §16.1): SPI_GETDROPSHADOW writes a 4-byte BOOL, which the original lets overwrite the three
// flag bytes after m_fDropShadow.
void CDesktopManager::UpdateWindowShadows()
{
    BOOL fDropShadow = FALSE;
    SystemParametersInfoW(SPI_GETDROPSHADOW, 0, &fDropShadow, 0);
    m_fDropShadow = fDropShadow != FALSE;
}

// 0x7FF72FB98BC CDesktopManager::LoadTheme
// Any failure is reported as 0x88980701 after a stack capture.
HRESULT CDesktopManager::LoadTheme()
{
    HRESULT hr;
    UINT line;
    WCHAR szThemeFile[MAX_PATH];

    SetLastError(0);
    // PORT10: the theme source; its System backend is the original OpenThemeData(nullptr, L"DWMWindow").
    m_hThemeDWM = ThemeSource::OpenTheme(L"DWMWindow");
    if (!m_hThemeDWM)
    {
        hr = HrFromLastError();
        line = 407;
        goto Failed;
    }
    // PORT10: System backend: GetCurrentThemeName(szThemeFile, MAX_PATH, nullptr, 0, nullptr, 0). File backend: the
    // loaded .msstyles, opened below as a datafile so that GetThemeStream finds stream 213 in it.
    hr = ThemeSource::GetThemeFileName(szThemeFile, MAX_PATH);
    if (FAILED(hr))
    {
        line = 410;
        goto Failed;
    }
    SetLastError(0);
    m_hThemeModule = LoadLibraryExW(szThemeFile, nullptr, LOAD_LIBRARY_AS_DATAFILE);
    if (!m_hThemeModule)
    {
        hr = HrFromLastError();
        line = 411;
        goto Failed;
    }
    hr = CTopLevelWindow::EnsureImages(m_pChannel);
    if (FAILED(hr))
    {
        line = 414;
        goto Failed;
    }
    hr = CWindowIconic::EnsureThemeStatics();
    if (FAILED(hr))
    {
        line = 415;
        goto Failed;
    }
    hr = GetThemeInt(m_hThemeDWM, 0, 0, 2431, &m_themeColorA);
    if (FAILED(hr))
    {
        line = 418;
        goto Failed;
    }
    hr = GetThemeInt(m_hThemeDWM, 56, 1, 2431, &m_themeColorB);
    if (FAILED(hr))
    {
        line = 419;
        goto Failed;
    }
    hr = GetThemeInt(m_hThemeDWM, 56, 3, 2431, &m_themeColorC);
    if (FAILED(hr))
    {
        line = 420;
        goto Failed;
    }
    return hr;

Failed:
    DoStackCapture(hr, line);
    return (HRESULT)0x88980701;
}

// 0x7FF72FB5E24 CDesktopManager::UnloadTheme
void CDesktopManager::UnloadTheme()
{
    CTopLevelWindow::CleanupThemeStatics();
    CWindowIconic::CleanupThemeStatics();
    if (m_pTransitions)
        m_pTransitions->CloseTheme();   // PORT10: the session theme's animations (docs/CTransitionScheduler.md)
    if (m_hThemeDWM)
    {
        // PORT10: CloseThemeData, then (File backend) the loaded file is freed: the theme statics above are gone.
        ThemeSource::CloseTheme(m_hThemeDWM);
        m_hThemeDWM = nullptr;
    }
    if (m_hThemeModule)
    {
        FreeLibrary(m_hThemeModule);
        m_hThemeModule = nullptr;
    }
}

// 0x7FF72FB78AC CDesktopManager::SetupColorization
// The user's colorization, else the policy default (when the policy asks for it), else the built-in default.
// In power mode the glass is opaque unless ColorizationMaxPowerOpaqueBlend says otherwise; without user values
// fOpaqueFallback decides.
void CDesktopManager::SetupColorization(bool fOpaqueFallback, bool fPowerMode)
{
    m_bColorizationPowerMode = fPowerMode;
    HRESULT hr = E_FAIL;
    m_colorization.ResetToDefaults();
    if (!(s_pDesktopManagerInstance->m_startupFlags1 & DWM_POLICY_DISALLOW_COLORIZATION_COLOR_CHANGES))
        hr = DwmpReadColorizationParameters(m_colorization.AsArray());

    if (FAILED(hr) && (s_pDesktopManagerInstance->m_startupFlags1 & DWM_POLICY_DEFAULT_COLORIZATION_COLOR_STATE))
    {
        DWORD alpha = 0, red = 0, green = 0, blue = 0;
        DwmRegGetPolicyDword(L"DefaultColorizationColorAlpha", &alpha);
        DwmRegGetPolicyDword(L"DefaultColorizationColorRed", &red);
        DwmRegGetPolicyDword(L"DefaultColorizationColorGreen", &green);
        DwmRegGetPolicyDword(L"DefaultColorizationColorBlue", &blue);
        m_colorization.ResetToDefaults();
        m_colorization.m_color = blue | ((green | ((red | 0xFFFFFF00) << 8)) << 8);
        UINT balance = 100 * alpha / 0xFF;
        m_colorization.m_colorBalance = balance;
        m_colorization.m_blurBalance = 100 - balance;
    }

    if (fPowerMode)
    {
        DWORD value = 0;
        LSTATUS status = DwmRegGetPreferenceDword(L"ColorizationMaxPowerOpaqueBlend", &value);
        if (status != ERROR_SUCCESS)
            value = 1;
        hr = E_FAIL;
        m_colorization.m_opaqueBlend = value != 0;
    }
    else if (FAILED(hr))
    {
        m_colorization.m_opaqueBlend = fOpaqueFallback;
    }
    ApplyColorizationParameters(&m_colorization, SUCCEEDED(hr), true);
}

// 0x7FF72FB7950 CDesktopManager::ApplyColorizationParameters
void CDesktopManager::ApplyColorizationParameters(const CGlassColorizationParameters *pParameters, bool fLoaded,
                                                  bool fNotify)
{
    if (pParameters != &m_colorization)
        m_colorization = *pParameters;
    m_colorization.Apply(!IsFeatureEnabled(DwmFeatureTransparency), m_bColorizationPowerMode != 0, fLoaded, fNotify);
}

// 0x7FF72FA409C CDesktopManager::GetEffectiveGlassColorizationParameters
// The theme's base color: opaque glass, maximized windows (when the caller follows maximization, or forces it),
// or normal.
void CDesktopManager::GetEffectiveGlassColorizationParameters(bool fMaximizedAware, bool fForceMaximized,
                                                              bool fNoFactor, float factor,
                                                              CGlassColorizationParameters *pParameters)
{
    *pParameters = m_colorization;
    GpCC color;
    if (m_colorization.m_opaqueBlend)
        color.argb = (DWORD)m_themeColorA;
    else if ((fMaximizedAware && m_fAnyWindowMaximized) || fForceMaximized)
        color.argb = (DWORD)m_themeColorC;
    else
        color.argb = (DWORD)m_themeColorB;
    pParameters->AdjustWindowColorization(&color, factor, m_colorization.m_opaqueBlend != 0, fNoFactor);
}

// 0x7FF72FA4420 CDesktopManager::SetGlassColorizationColorResource
HRESULT CDesktopManager::SetGlassColorizationColorResource(CGlassColorizationResources *pResources,
                                                           bool fMaximizedAware, bool fForceMaximized,
                                                           bool fNoFactor, float factor)
{
    CGlassColorizationParameters parameters;
    s_pDesktopManagerInstance->GetEffectiveGlassColorizationParameters(fMaximizedAware, fForceMaximized, fNoFactor,
                                                                       factor, &parameters);
    HRESULT hr = pResources->Update(&parameters);
    if (FAILED(hr))
        MilTrace(hr, 0x285);
    return hr;
}

// 0x7FF72FA8E98 CDesktopManager::GetAdjustedEnvironmentMapOpacity
float CDesktopManager::GetAdjustedEnvironmentMapOpacity(float opacity) const
{
    return (float)((double)(int)m_colorization.m_glassReflectionIntensity / 50.0) * opacity;
}

// PORT10: not in the original. DirectComposition's acrylic and backdrop brushes draw as an accent's state 3 does,
// without its environment map (docs/accent-plan.md section 9; dwmcore CDrawingContext::DrawBackdropBlur): dwmcore gets
// the glass of an active, normal window's frame in the user's colorization (as CTopLevelWindow::UpdateColorizationColor
// and CGlassColorizationResources::Update give it). Without frames (no theme) nothing is sent; a failure is traced, and
// the backdrops keep the last glass.
void CDesktopManager::UpdateBackdropGlass()
{
    if (!CTopLevelWindow::s_rgpwfWindowFrames.GetCount() || !CTopLevelWindow::s_rgpwfWindowFrames[0])
        return;
    CTopLevelWindow::WindowFrame *pFrame = CTopLevelWindow::s_rgpwfWindowFrames[0];
    CGlassColorizationParameters parameters;
    GetEffectiveGlassColorizationParameters(false, false, false, pFrame->m_colorizationAlpha, &parameters);

    MILCMD_COMPOSITION_SETBACKDROPGLASS cmd = {};
    cmd.Type = MilCmdCompositionSetBackdropGlass;
    parameters.GetColor_scRGB((D3DCOLORVALUE *)&cmd.glassColor);
    parameters.GetAfterglow_scRGB((D3DCOLORVALUE *)&cmd.afterglowColor);
    cmd.colorBalance = (float)parameters.m_colorBalance / 100.0f;
    cmd.afterglowBalance = (float)parameters.m_afterglowBalance / 100.0f;
    cmd.blurBalance = (float)parameters.m_blurBalance / 100.0f;
    cmd.fOpaqueBlend = parameters.m_opaqueBlend != 0;
    HRESULT hr = MilResource_SendCommand(&cmd, sizeof(cmd), m_pChannel);
    if (FAILED(hr))
        MilTrace(hr, 40302);
}

// 0x7FF72FA7BE0 CDesktopManager::IsFeatureEnabled
// Features 0..4 are read once and cached.
bool CDesktopManager::s_fFeaturesCached;
bool CDesktopManager::s_rgfFeaturesEnabled[5];

bool CDesktopManager::IsFeatureEnabled(DwmFeature feature)
{
    if (!s_fFeaturesCached)
    {
        for (UINT i = 0; i < ARRAYSIZE(s_rgfFeaturesEnabled); i++)
        {
            s_rgfFeaturesEnabled[i] = SLGetHelper(c_rgpszFeatureNames[i]);
            // PORT10: 10240's policy has no CompositionAllowed or ThumbnailsAllowed (platform/Licensing.h).
            if (!s_rgfFeaturesEnabled[i])
                s_rgfFeaturesEnabled[i] = Licensing::IsDroppedFeatureAllowed(c_rgpszFeatureNames[i]);
        }
        s_fFeaturesCached = true;
    }
    if (feature >= 5)
        return SLGetHelper(c_rgpszFeatureNames[feature]);
    return s_rgfFeaturesEnabled[feature];
}

// 0x7FF72FBF8E4 CDesktopManager::IsLivePreviewAllowed
// EnableAeroPeek (HKCU, then HKLM, default on), the animation policy and the licensing feature.
bool CDesktopManager::IsLivePreviewAllowed()
{
    DWORD value = 0;
    DWORD cb = sizeof(value);
    // PORT10: the user's key (platform/UserKeys.h); on Windows 7, RegGetValueW(HKEY_CURRENT_USER, ...) as it was.
    if (UserKeys::GetDword(false, L"Software\\Microsoft\\Windows\\DWM", L"EnableAeroPeek", RRF_RT_REG_DWORD, &value) !=
        ERROR_SUCCESS)
    {
        cb = sizeof(value);
        if (RegGetValueW(HKEY_LOCAL_MACHINE, L"Software\\Microsoft\\Windows\\DWM", L"EnableAeroPeek",
                         RRF_RT_REG_DWORD, nullptr, &value, &cb) != ERROR_SUCCESS)
            value = 1;
    }
    if (value && !(s_pDesktopManagerInstance->m_startupFlags1 & DWM_POLICY_DISALLOW_ANIMATIONS))
        return IsFeatureEnabled(DwmFeatureLivePreview);
    return false;
}

// ---- Scene and animation clock --------------------------------------------------------------------------

// 0x7FF72FA10B0 CDesktopManager::UpdateSceneImpl
// Renders the scene and commits. While animations are registered but idle, a round trip first makes sure the
// previous frame reached dwmcore (the reply restarts them, CWindowList::ProcessBackChannelMessage).
HRESULT CDesktopManager::UpdateSceneImpl()
{
    CDesktopManager *pDesk = s_pDesktopManagerInstance;
    HRESULT hr = pDesk->m_pSceneRootVisual->RenderRecursive();
    if (FAILED(hr))
    {
        MilTrace(hr, 0x3F1);
        return hr;
    }
    // PORT10: not in the original: the thumbnails in applications' DirectComposition trees (docs/dcomp-plan.md D5a).
    hr = pDesk->m_pWindowList->RenderSharedThumbnails();
    if (FAILED(hr))
        return hr;
    pDesk->m_pWindowList->DestroyPendingSprites();
    // PORT10: publish the updated front-to-back window geometry to the MIT hit-test table (build 15063+).
    MitHitTest::SyncFromWindowList(pDesk->m_pWindowList);
    if (!pDesk->m_bAnimationsActive && pDesk->m_globalTimeVisuals.GetCount() && !pDesk->m_bRoundTripPending)
    {
        pDesk->m_bRoundTripPending = 1;
        hr = pDesk->SendRoundTripRequest(nullptr);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x406);
            return hr;
        }
    }
    hr = MilChannel_CommitChannel(pDesk->m_pChannel);
    if (FAILED(hr))
        MilTrace(hr, 0x409);
    return hr;
}

// 0x7FF72FAB8F0 CDesktopManager::SendRoundTripRequest
HRESULT CDesktopManager::SendRoundTripRequest(UINT *pCounter)
{
    UINT cmd[2] = { MilCmdTransportRoundTripRequest, m_roundTripCounter++ };
    HRESULT hr = MilResource_SendCommand(cmd, sizeof(cmd), m_pChannel);
    if (FAILED(hr))
        MilTrace(hr, 0x3D9);
    else if (pCounter)
        *pCounter = cmd[1];
    return hr;
}

// 0x7FF72FAB9EC CDesktopManager::PostStartAnimations
HRESULT CDesktopManager::PostStartAnimations()
{
    HRESULT hr = S_OK;
    m_bRoundTripPending = 0;
    SetLastError(0);
    if (!PostThreadMessageW(GetThreadId(m_hEventThread), WM_DWM_STARTANIMATIONS, 0, 0))
    {
        hr = HrFromLastError();
        MilTrace(hr, 0x41F);
    }
    return hr;
}

// 0x7FF72FAAE5C CDesktopManager::CheckForActiveAnimations
bool CDesktopManager::CheckForActiveAnimations()
{
    CDesktopManager *pDesk = s_pDesktopManagerInstance;
    bool fActive = pDesk->m_globalTimeVisuals.GetCount() && !pDesk->m_bRoundTripPending;
    pDesk->m_bAnimationsActive = fActive;
    return fActive;
}

// 0x7FF72FAB204 CDesktopManager::ProcessAnimationTick
// The elapsed time uses the low 32 bits of the counters, as in the binary.
HRESULT CDesktopManager::ProcessAnimationTick(LARGE_INTEGER *pLastTick, LARGE_INTEGER *pFrequency, bool *pfDirty)
{
    s_csDwmInstance.Enter();
    HRESULT hr = S_OK;
    if (s_pDesktopManagerInstance)
    {
        LARGE_INTEGER now = {};
        SetLastError(0);
        if (QueryPerformanceCounter(&now))
        {
            if (pLastTick->QuadPart == -1)
                *pLastTick = now;
            double dt = (double)(int)(now.LowPart - pLastTick->LowPart) / (double)(int)pFrequency->QuadPart;
            EtwDescriptorEvent(UdwmAnimation_Info);
            hr = s_pDesktopManagerInstance->UpdateGlobalTime(dt, pfDirty);
            if (FAILED(hr))
                MilTrace(hr, 0x4D5);
            else
                *pLastTick = now;
        }
        else
        {
            hr = HrFromLastError();
            MilTrace(hr, 0x4CB);
        }
    }
    s_csDwmInstance.Leave();
    return hr;
}

// 0x7FF72FAB310 CDesktopManager::UpdateGlobalTime
// Advances the clock (20x slower while Shift is down, when that preference is set) and ticks every registered
// visual. Without visuals, pending iconic bitmap requests are serviced instead.
HRESULT CDesktopManager::UpdateGlobalTime(double dt, bool *pfDirty)
{
    CDesktopManager *pDesk = s_pDesktopManagerInstance;
    HRESULT hr = S_OK;
    if ((pDesk->m_startupFlags0 & DWM_PREF_ANIMATIONS_SHIFT_KEY) && (GetKeyState(VK_SHIFT) & 0xFF80))
        dt /= 20.0;
    UINT cVisuals = pDesk->m_globalTimeVisuals.GetCount();
    pDesk->m_globalTime += dt;
    if (pDesk->m_pTransitions)
        pDesk->m_pTransitions->CheckTimeouts();     // PORT10: storyboards that never end (docs/CTransitionScheduler.md)
    if (cVisuals)
    {
        *pfDirty = true;
        // BUG FIX (udwm.md §16.14): the original iterates over the count taken before the loop even if a callback
        // unregisters; this also stops at the current count so it never reads a removed entry.
        for (UINT i = 0; i < cVisuals && i < pDesk->m_globalTimeVisuals.GetCount(); i++)
        {
            hr = pDesk->m_globalTimeVisuals[i]->OnGlobalTimeUpdated();
            if (FAILED(hr))
            {
                MilTrace(hr, 0x4A4);
                return hr;
            }
        }
    }
    else if (pDesk->m_fIconicRequestsPending)
    {
        hr = s_pDesktopManagerInstance->m_pIconicRegistry->ProcessTick();
        if (FAILED(hr))
            MilTrace(hr, 0x4AA);
    }
    return hr;
}

// 0x7FF72FAB88C CDesktopManager::RegisterForGlobalTimeChangeNotification
// The visual gets OnGlobalTimeUpdated on every animation tick until it unregisters. The list holds a reference.
HRESULT CDesktopManager::RegisterForGlobalTimeChangeNotification(CVisual *pVisual)
{
    DynArray<CVisual *> &visuals = s_pDesktopManagerInstance->m_globalTimeVisuals;
    HRESULT hr;
    if (visuals.GetCount() + 1 < visuals.GetCount())
    {
        hr = HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
        MilTrace(hr, 0xB0);
    }
    else
    {
        hr = visuals.Add(pVisual);
        if (FAILED(hr))
            MilTrace(hr, 0xBB);
    }
    if (FAILED(hr))
    {
        MilTrace(hr, 0x462);
        return hr;
    }
    pVisual->AddRef();
    return hr;
}

// 0x7FF72FAB3D0 CDesktopManager::UnregisterForGlobalTimeChangeNotification
// Returns whether the visual was registered.
bool CDesktopManager::UnregisterForGlobalTimeChangeNotification(CVisual *pVisual)
{
    if (!s_pDesktopManagerInstance->m_globalTimeVisuals.Remove(pVisual))
        return false;
    pVisual->Release();
    return true;
}

// ---- The event thread -----------------------------------------------------------------------------------

// 0x7FF72FAABF0 CDesktopManager::DwmEventThreadProc
// Runs the hotkeys, the Flip3D and live-preview input windows, the thread messages and the 10 ms animation timer.
// The timer runs while animations are active (or iconic bitmap requests are pending); otherwise the thread waits
// for messages only. A failure ends the thread with exception 0x8898009F.
DWORD WINAPI CDesktopManager::DwmEventThreadProc(void *pvEvent)
{
    LARGE_INTEGER lastTick = {};
    LARGE_INTEGER frequency = {};
    bool fTimerActive = false;
    bool fCleanup = false;
    ATOM atomFlip3D = 0;
    ATOM atomLivePreview = 0;
    HRESULT hr;

    SetLastError(0);
    HANDLE hTimer = CreateWaitableTimerW(nullptr, FALSE, nullptr);
    if (!hTimer)
    {
        hr = HrFromLastError();
        MilTrace(hr, 0x53A);
        goto Exit;
    }

    SetLastError(0);
    if (!QueryPerformanceFrequency(&frequency))
    {
        hr = HrFromLastError();
        MilTrace(hr, 1340);
        goto CloseTimer;
    }
    hr = RegisterHotkeys(true);
    if (FAILED(hr))
    {
        MilTrace(hr, 1342);
        goto CloseTimer;
    }
    hr = RegisterWindowClass(L"Flip3D", DwmInputWndProc, &atomFlip3D);
    if (FAILED(hr))
    {
        MilTrace(hr, 1344);
        goto CloseTimer;
    }
    hr = RegisterWindowClass(L"LivePreview", DwmLivePreviewWndProc, &atomLivePreview);
    if (FAILED(hr))
    {
        MilTrace(hr, 1345);
        goto CloseTimer;
    }
    SetLastError(0);
    if (!SetEvent(pvEvent))
    {
        hr = HrFromLastError();
        MilTrace(hr, 1352);
        goto CloseTimer;
    }

    fCleanup = true;
    for (;;)
    {
        MSG msg = {};
        bool fActive = false;
        bool fKeepTicking = false;
        bool fUpdateScene = false;

        s_csDwmInstance.Enter();
        if (s_pDesktopManagerInstance)
        {
            fActive = s_pDesktopManagerInstance->CheckForActiveAnimations();
            fKeepTicking = fActive || s_pDesktopManagerInstance->m_fIconicRequestsPending;
            if (EtwEventEnabled(Microsoft_Windows_Dwm_UdwmHandle, &UdwmAllAnimationFinished_Info))
            {
                // UdwmAllAnimationFinished_Info on the falling edge.
                if (fActive)
                {
                    s_fFireAnimationFinished = TRUE;
                }
                else if (s_fFireAnimationFinished == TRUE)
                {
                    EtwDescriptorEvent(UdwmAllAnimationFinished_Info);
                    s_fFireAnimationFinished = FALSE;
                }
            }
        }
        s_csDwmInstance.Leave();

        DWORD cHandles = 1;
        bool fSkipWait = false;
        if (fKeepTicking)
        {
            if (!fTimerActive)
            {
                LARGE_INTEGER dueTime = {};
                SetLastError(0);
                if (!SetWaitableTimer(hTimer, &dueTime, 10, nullptr, nullptr, FALSE))
                {
                    hr = HrFromLastError();
                    MilTrace(hr, 0x591);
                    break;
                }
                lastTick.QuadPart = -1;
                fTimerActive = true;
            }
        }
        else
        {
            // Animations just stopped: cancel the timer and go round once more without waiting.
            fSkipWait = fTimerActive;
            cHandles = 0;
            if (fTimerActive)
            {
                SetLastError(0);
                if (!CancelWaitableTimer(hTimer))
                {
                    hr = HrFromLastError();
                    MilTrace(hr, 0x57D);
                    break;
                }
                fTimerActive = false;
            }
        }

        if (fSkipWait)
        {
            fUpdateScene = fActive;
        }
        else
        {
            DWORD result = MsgWaitForMultipleObjectsEx(cHandles, cHandles ? &hTimer : nullptr, INFINITE, QS_ALLINPUT,
                                                       MWMO_INPUTAVAILABLE);
            if (result == WAIT_OBJECT_0 + cHandles)
            {
                bool fQuit = false;
                while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
                {
                    if (msg.message == WM_QUIT)
                    {
                        fQuit = true;
                        break;
                    }
                    DispatchMessageW(&msg);
                    if (!msg.hwnd)
                        HandleThreadMessage(msg.message, msg.wParam, msg.lParam);
                }
                if (fQuit)
                    break;
            }
            else if (fTimerActive && result == WAIT_OBJECT_0)
            {
                bool fDirty = false;
                hr = ProcessAnimationTick(&lastTick, &frequency, &fDirty);
                if (FAILED(hr))
                {
                    MilTrace(hr, 0x5B5);
                    break;
                }
                fUpdateScene = fDirty;
            }
        }

        if (fUpdateScene)
        {
            s_csDwmInstance.Enter();
            if (s_pDesktopManagerInstance)
            {
                hr = s_pDesktopManagerInstance->UpdateSceneImpl();
                if (FAILED(hr))
                {
                    MilTrace(hr, 0x5C7);
                    s_csDwmInstance.Leave();
                    break;
                }
            }
            s_csDwmInstance.Leave();
        }
    }

CloseTimer:
    CloseHandle(hTimer);
    if (fCleanup)
    {
        s_csDwmInstance.Enter();
        if (s_pDesktopManagerInstance)
        {
            EnableGlobalInputHooks(false);
            if (atomFlip3D)
                UnregisterClassW(MAKEINTATOM(atomFlip3D), g_hInstance);
            EnableLivePreviewInputHooks(false, false);
            if (atomLivePreview)
                UnregisterClassW(MAKEINTATOM(atomLivePreview), g_hInstance);
            CDesktopManager *pDesk = s_pDesktopManagerInstance;
            if (pDesk->m_pFlip3DAccessible)
            {
                pDesk->m_pFlip3DAccessible->GetAccessible()->Release();
                pDesk->m_pFlip3DAccessible = nullptr;
            }
            if (pDesk->m_bComInitialized)
            {
                CoUninitialize();
                pDesk->m_bComInitialized = 0;
            }
        }
        s_csDwmInstance.Leave();
    }

Exit:
    if (FAILED(hr))
    {
        ULONG_PTR argument = (ULONG_PTR)hr;
        RaiseException(0x8898009F, 0, 1, &argument);
    }
    return (DWORD)hr;
}

// 0x7FF72FAB820 CDesktopManager::HandleThreadMessage
// Win+Tab hotkeys and WM_USER+1 start (or, for WM_USER+1 while active, stop) Flip3D unless live preview is up.
void CDesktopManager::HandleThreadMessage(UINT message, WPARAM wParam, LPARAM lParam)
{
    if (message == WM_DWM_STARTORSTOPFLIP3D || (message == WM_HOTKEY && wParam <= 2))
    {
        if (s_pDesktopManagerInstance->m_pLivePreview->m_fActive)
            return;
        s_csDwmInstance.Enter();
        if (message == WM_DWM_STARTORSTOPFLIP3D && s_pDesktopManagerInstance->m_pFlip3D->m_state && !lParam)
        {
            HRESULT hr = StopFlip3D();
            if (FAILED(hr))
                TRACE_IGNORING(c_rgIgnoreNotSupported, hr, 0x775);
        }
        else
        {
            bool fSticky = message == WM_DWM_STARTORSTOPFLIP3D || wParam == 2;
            HRESULT hr = StartFlip3D(fSticky);
            if (FAILED(hr))
                TRACE_IGNORING(c_rgIgnoreNotSupported, hr, 0x77B);
        }
        s_csDwmInstance.Leave();
        return;
    }

    switch (message)
    {
    case WM_DWM_REGISTERHOTKEYS:
        RegisterHotkeys(wParam != 0);
        break;
    case WM_DWM_SWITCHTOWINDOW:
    {
        HWND hwnd = (HWND)wParam;
        if (!IsWindowEnabled(hwnd))
            hwnd = GetLastActivePopup(GetAncestor(hwnd, GA_ROOTOWNER));
        SwitchToThisWindow(hwnd, TRUE);
        break;
    }
    case WM_DWM_ACTIVATELIVEPREVIEW:
        s_csDwmInstance.Enter();
        ActivateLivePreview((LivePreviewRequest *)wParam);
        s_csDwmInstance.Leave();
        break;
    case WM_DWM_MITNCACTION:    // PORT10: platform/MitHitTest.cpp
        MitHitTest::HandleEventThreadAction(wParam);
        break;
    }
}

// 0x7FF72FB67F8 CDesktopManager::RegisterWindowClass
// A class left over from an earlier start counts as success.
HRESULT CDesktopManager::RegisterWindowClass(const WCHAR *pszClassName, WNDPROC pfnWndProc, ATOM *pAtom)
{
    WNDCLASSW wc = {};
    wc.lpszClassName = pszClassName;
    wc.lpfnWndProc = pfnWndProc;
    wc.hInstance = g_hInstance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    SetLastError(0);
    *pAtom = RegisterClassW(&wc);
    if (*pAtom)
        return S_OK;

    HRESULT hr = HrFromLastError();
    TRACE_IGNORING(c_rgIgnoreClassExists, hr, 0x4FF);
    return hr == HRESULT_FROM_WIN32(ERROR_CLASS_ALREADY_EXISTS) ? S_OK : hr;
}

// 0x7FF72FB5BF4 CDesktopManager::RegisterHotkeys
// Hotkeys belong to the event thread; other threads post the request there.
HRESULT CDesktopManager::RegisterHotkeys(bool fRegister)
{
    CDesktopManager *pDesk = s_pDesktopManagerInstance;
    if ((pDesk->m_bHotkeysRegistered != 0) == fRegister || !pDesk->m_hEventThread)
        return S_OK;
    if (GetCurrentThreadId() != GetThreadId(pDesk->m_hEventThread))
    {
        pDesk->PostRegisterHotkeys(fRegister);
        return S_OK;
    }

    pDesk->m_bHotkeysRegistered = fRegister;
    for (UINT i = 0; i < ARRAYSIZE(s_rgHotKeys); i++)
    {
        SetLastError(0);
        BOOL fOk = fRegister ? RegisterHotKey(nullptr, s_rgHotKeys[i].id, s_rgHotKeys[i].fsModifiers, s_rgHotKeys[i].vk)
                             : UnregisterHotKey(nullptr, s_rgHotKeys[i].id);
        if (!fOk)
        {
            HRESULT hr = HrFromLastError();
            // PORT10: on Windows 10 Task View owns Win+Tab, and in hosted mode the running DWM holds these hotkeys.
            // A failed registration would end the event thread (DwmEventThreadProc raises 0x8898009F); Flip3D's
            // hotkeys are out of scope there (docs/win10-plan.md §1), so a key someone else has is skipped.
            if (fRegister && hr == HRESULT_FROM_WIN32(ERROR_HOTKEY_ALREADY_REGISTERED) &&
                (!Platform::IsWin7() || Hosted::IsHosted()))
                continue;
            MilTrace(hr, fRegister ? 2790 : 2794);
            return hr;
        }
    }
    return S_OK;
}

// 0x7FF72FD1C20 CDesktopManager::PostRegisterHotkeys
void CDesktopManager::PostRegisterHotkeys(bool fRegister)
{
    PostThreadMessageW(GetThreadId(s_pDesktopManagerInstance->m_hEventThread), WM_DWM_REGISTERHOTKEYS, fRegister, 0);
}

// ---- Input windows --------------------------------------------------------------------------------------

// 0x7FF72FBFAE4 CDesktopManager::EnableInputHooksHelper
// The input window is a topmost tool popup over the virtual screen (or zero-size). Hotkeys are off while it
// exists, since it takes the keyboard.
HRESULT CDesktopManager::EnableInputHooksHelper(bool fEnable, bool fZeroSize, const WCHAR *pszClassName, HWND *phwnd)
{
    HRESULT hr = S_OK;
    if (!s_pDesktopManagerInstance)
        return hr;

    if (!fEnable)
    {
        if (!*phwnd)
            return hr;
        // The input window's procedure locked the foreground while it held it; let it go with the window.
        LockSetForegroundWindow(LSFW_UNLOCK);
        PostMessageW(*phwnd, WM_CLOSE, 0, 0);
        *phwnd = nullptr;
        RegisterHotkeys(true);
        return hr;
    }

    SendNotifyMessageW(GetForegroundWindow(), WM_CANCELMODE, 0, 0);
    HWND hwnd;
    if (fZeroSize)
    {
        hwnd = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, pszClassName, nullptr, WS_POPUP, 0, 0, 0, 0, nullptr,
                               nullptr, g_hInstance, nullptr);
    }
    else
    {
        CDesktopManager *pDesk = s_pDesktopManagerInstance;
        hwnd = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, pszClassName, nullptr, WS_POPUP, pDesk->m_vsLeft,
                               pDesk->m_vsTop, pDesk->m_vsWidth, pDesk->m_vsHeight, nullptr, nullptr, g_hInstance,
                               nullptr);
    }
    if (!hwnd)
    {
        hr = E_HANDLE;
        TRACE_IGNORING(c_rgIgnoreInputHooks, hr, 0x8E0);
    }
    else
    {
        *phwnd = hwnd;
        if (!fZeroSize)
        {
            hr = SetForegroundWindowAsync(hwnd, hwnd, true);
            if (FAILED(hr))
                TRACE_IGNORING(c_rgIgnoreInputHooks, hr, 0x8E9);
            else
                SetCursor(LoadCursorW(nullptr, IDC_ARROW));
        }
        if (SUCCEEDED(hr))
        {
            RegisterHotkeys(false);
            return hr;
        }
    }
    EnableInputHooksHelper(false, false, pszClassName, phwnd);
    return hr;
}

// 0x7FF72FBFB8C CDesktopManager::EnableGlobalInputHooks
HRESULT CDesktopManager::EnableGlobalInputHooks(bool fEnable)
{
    return EnableInputHooksHelper(fEnable, false, L"Flip3D", &s_pDesktopManagerInstance->m_hwndFlip3DHook);
}

// 0x7FF72FBFBB0 CDesktopManager::EnableLivePreviewInputHooks
HRESULT CDesktopManager::EnableLivePreviewInputHooks(bool fEnable, bool fZeroSize)
{
    CDesktopManager *pDesk = s_pDesktopManagerInstance;
    if (!fEnable)
    {
        pDesk->m_pIconicRegistry->OnLivePreviewDismissed();
        if (pDesk->m_hwndLivePreviewHook)
            RemovePropW(pDesk->m_hwndLivePreviewHook, c_szLivePreviewWindowProp);
    }
    HRESULT hr = EnableInputHooksHelper(fEnable, fZeroSize, L"LivePreview", &pDesk->m_hwndLivePreviewHook);
    if (fEnable && pDesk->m_hwndLivePreviewHook)
        SetPropW(pDesk->m_hwndLivePreviewHook, c_szLivePreviewWindowProp, (HANDLE)1);
    return hr;
}

// 0x7FF72FD1B64 CDesktopManager::SetForegroundWindowAsync
// The input window brings hwnd to the top itself (WM_USER+4), outside the DWM lock.
HRESULT CDesktopManager::SetForegroundWindowAsync(HWND hwndTarget, HWND hwnd, bool fShow)
{
    HRESULT hr = S_OK;
    if (s_pDesktopManagerInstance && s_pDesktopManagerInstance->m_hEventThread && hwndTarget)
    {
        SetLastError(0);
        if (!PostMessageW(hwndTarget, WM_DWM_SETFOREGROUNDWINDOW, (WPARAM)hwnd, fShow))
        {
            hr = HrFromLastError();
            MilTrace(hr, 0xA10);
        }
    }
    return hr;
}

// SetWindowPos for WM_USER+4: topmost, without moving, sizing or activating; shown or not.
static BOOL MakeTopmost(HWND hwnd, LPARAM fShow)
{
    UINT flags = SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | (fShow ? SWP_SHOWWINDOW : 0);
    return SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0, flags);
}

// 0x7FF72FD1318 CDesktopManager::DwmInputWndProc
// The Flip3D input window: keyboard and mouse go to Flip3D; losing activation, a screen saver or a cancel ends
// it; WM_GETOBJECT serves the accessibility tree. Ignored while Flip3D is exiting.
LRESULT CALLBACK CDesktopManager::DwmInputWndProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    s_csDwmInstance.Enter();
    CFlip3D *pFlip3D = s_pDesktopManagerInstance->m_pFlip3D;
    LRESULT result = 0;
    bool fDefault = true;
    bool fExit = false;
    HRESULT hr;

    if (pFlip3D->m_state == 2 || pFlip3D->m_state == 3)
        goto Default;

    switch (message)
    {
    case WM_MOUSEMOVE:
    case WM_LBUTTONDOWN:
    case WM_LBUTTONUP:
    case WM_MOUSEWHEEL:
    case WM_MOUSEHWHEEL:
    case WM_KEYDOWN:
    case WM_KEYUP:
    case WM_SYSKEYDOWN:
    case WM_SYSKEYUP:
        hr = ProcessInput(message, wParam, lParam);
        fDefault = false;
        if (FAILED(hr))
            TRACE_IGNORING(c_rgIgnoreInput, hr, 0x683);
        result = FAILED(hr);
        break;

    case WM_APPCOMMAND:
    {
        UINT command = GET_APPCOMMAND_LPARAM(lParam);
        if (command == APPCOMMAND_BROWSER_BACKWARD || command == APPCOMMAND_BROWSER_FORWARD)
        {
            if (!pFlip3D->m_state)
                goto Default;
            hr = pFlip3D->RotateList(command == APPCOMMAND_BROWSER_BACKWARD ? 120 : -120);
            if (FAILED(hr))
                TRACE_IGNORING(c_rgIgnoreInput, hr, 0x638);
            result = SUCCEEDED(hr);
            s_csDwmInstance.Leave();
            return result;
        }
        if (command == 54)  // APPCOMMAND_DWM_FLIP3D
        {
            HandleThreadMessage(WM_DWM_STARTORSTOPFLIP3D, 0, 0);
            s_csDwmInstance.Leave();
            return result;
        }
        goto Default;
    }

    case WM_DWM_SETFOREGROUNDWINDOW:
        s_csDwmInstance.Leave();
        SetLastError(0);
        if (!MakeTopmost((HWND)wParam, lParam))
        {
            hr = HrFromLastError();
            TRACE_IGNORING(c_rgIgnoreInput, hr, 0x658);
            fExit = (HWND)wParam == hwnd;
        }
        s_csDwmInstance.Enter();
        break;

    case WM_SYSCOMMAND:
        if ((wParam & 0xFFF0) != SC_SCREENSAVE)
            goto Default;
        fExit = true;
        break;

    case WM_ACTIVATE:
        hr = pFlip3D->OnActivate(LOWORD(wParam) != 0);
        if (FAILED(hr))
            TRACE_IGNORING(c_rgIgnoreInput, hr, 1689);
        goto Default;

    case WM_CANCELMODE:
        fExit = true;
        break;

    case WM_WINDOWPOSCHANGED:
        if (!(((const WINDOWPOS *)lParam)->flags & SWP_SHOWWINDOW))
            goto Default;
        s_csDwmInstance.Leave();
        SetLastError(0);
        if (SetForegroundWindow(hwnd))
        {
            LockSetForegroundWindow(LSFW_LOCK);     // until EnableInputHooksHelper closes the window
        }
        else
        {
            hr = HrFromLastError();
            TRACE_IGNORING(c_rgIgnoreInput, hr, 0x667);
            fExit = true;
        }
        s_csDwmInstance.Enter();
        break;

    case WM_GETOBJECT:
    {
        if ((LONG)lParam != OBJID_CLIENT && (LONG)lParam != 0)
            goto Default;
        CDesktopManager *pDesk = s_pDesktopManagerInstance;
        if (!pDesk->m_bComInitialized)
        {
            hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
            if (FAILED(hr))
            {
                MilInstrumentationCheckHR(4, c_rgIgnoreInput, ARRAYSIZE(c_rgIgnoreInput), hr, 0x6A6);
            }
            else
            {
                pDesk->m_bComInitialized = 1;
                if (!pDesk->m_pFlip3DAccessible)
                {
                    hr = CFlip3DAccessible::Create(&pDesk->m_pFlip3DAccessible);
                    if (FAILED(hr))
                    {
                        MilInstrumentationCheckHR(4, c_rgIgnoreInput, ARRAYSIZE(c_rgIgnoreInput), hr, 1710);
                        goto Default;
                    }
                }
            }
        }
        if (!pDesk->m_pFlip3DAccessible)
            goto Default;
        IAccessible *pAccessible = nullptr;
        hr = pDesk->m_pFlip3DAccessible->GetAccessible()->QueryInterface(IID_IAccessible, (void **)&pAccessible);
        if (FAILED(hr))
        {
            TRACE_IGNORING(c_rgIgnoreInput, hr, 1719);
            goto Default;
        }
        result = LresultFromObject(IID_IAccessible, wParam, pAccessible);
        pAccessible->Release();
        s_csDwmInstance.Leave();
        return result;
    }

    default:
        goto Default;
    }

    if (fExit)
    {
        hr = pFlip3D->BeginExitView();
        if (FAILED(hr))
            TRACE_IGNORING(c_rgIgnoreInput, hr, 0x6C7);
    }
    if (!fDefault)
    {
        s_csDwmInstance.Leave();
        return result;
    }

Default:
    s_csDwmInstance.Leave();
    return DefWindowProcW(hwnd, message, wParam, lParam);
}

// 0x7FF72FC0C14 CDesktopManager::DwmLivePreviewWndProc
// The live-preview input window: losing activation, a cancel or releasing the Windows key ends the preview.
LRESULT CALLBACK CDesktopManager::DwmLivePreviewWndProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    s_csDwmInstance.Enter();
    bool fDeactivate = false;
    bool fDefault = true;

    switch (message)
    {
    case WM_ACTIVATE:
        fDeactivate = LOWORD(wParam) == 0;
        break;
    case WM_CANCELMODE:
        fDeactivate = true;
        break;
    case WM_WINDOWPOSCHANGED:
        if (((const WINDOWPOS *)lParam)->flags & SWP_SHOWWINDOW)
        {
            s_csDwmInstance.Leave();
            SetLastError(0);
            if (SetForegroundWindow(hwnd))
            {
                LockSetForegroundWindow(LSFW_LOCK);     // until EnableInputHooksHelper closes the window
            }
            else
            {
                MilTrace(HrFromLastError(), 0x725);
                fDeactivate = true;
            }
            s_csDwmInstance.Enter();
        }
        break;
    case WM_KEYUP:
        if (wParam == VK_LWIN || wParam == VK_RWIN)
        {
            fDeactivate = true;
            fDefault = false;
        }
        break;
    case WM_DWM_SETFOREGROUNDWINDOW:
        s_csDwmInstance.Leave();
        SetLastError(0);
        if (!MakeTopmost((HWND)wParam, lParam))
        {
            MilTrace(HrFromLastError(), 0x709);
            fDeactivate = (HWND)wParam == hwnd;
        }
        fDefault = false;
        s_csDwmInstance.Enter();
        break;
    }

    if (fDeactivate)
        s_pDesktopManagerInstance->m_pLivePreview->Activate(false, nullptr, nullptr, true, 0);
    s_csDwmInstance.Leave();
    return fDefault ? DefWindowProcW(hwnd, message, wParam, lParam) : 0;
}

// 0x7FF72FD1930 CDesktopManager::ProcessInput
// Forwards the input window's keyboard and mouse to Flip3D (client coordinates).
HRESULT CDesktopManager::ProcessInput(UINT message, WPARAM wParam, LPARAM lParam)
{
    s_csDwmInstance.Enter();
    HRESULT hr = S_OK;
    CFlip3D *pFlip3D = s_pDesktopManagerInstance->m_pFlip3D;
    switch (message)
    {
    case WM_KEYDOWN:
    case WM_SYSKEYDOWN:
    case WM_KEYUP:
    case WM_SYSKEYUP:
        hr = pFlip3D->ProcessKeyboardInput(message == WM_KEYDOWN || message == WM_SYSKEYDOWN, (ULONG)wParam,
                                           (lParam & 0x40000000) != 0);
        if (FAILED(hr))
            MilTrace(hr, 0x832);
        break;
    case WM_MOUSEMOVE:
    case WM_LBUTTONDOWN:
    case WM_LBUTTONUP:
    {
        POINT pt = { (short)LOWORD(lParam), (short)HIWORD(lParam) };
        hr = pFlip3D->ProcessMouseMove(pt, message != WM_MOUSEMOVE, LOWORD(wParam));
        if (FAILED(hr))
            MilTrace(hr, 0x83B);
        break;
    }
    case WM_MOUSEWHEEL:
    case WM_MOUSEHWHEEL:
        hr = pFlip3D->ProcessMouseWheel(GET_WHEEL_DELTA_WPARAM(wParam), message == WM_MOUSEHWHEEL);
        if (FAILED(hr))
            MilTrace(hr, 0x841);
        break;
    }
    s_csDwmInstance.Leave();
    return hr;
}

// ---- Flip3D and live preview ----------------------------------------------------------------------------

// 0x7FF72FD1AA4 CDesktopManager::StartFlip3D
HRESULT CDesktopManager::StartFlip3D(bool fSticky)
{
    HRESULT hr = S_OK;
    if (s_pDesktopManagerInstance)
    {
        hr = s_pDesktopManagerInstance->m_pFlip3D->EnterView(fSticky);
        if (FAILED(hr))
            TRACE_IGNORING(c_rgIgnoreNotSupported, hr, 0x923);
    }
    return hr;
}

// 0x7FF72FD1B18 CDesktopManager::StopFlip3D
HRESULT CDesktopManager::StopFlip3D()
{
    HRESULT hr = S_OK;
    if (s_pDesktopManagerInstance)
    {
        hr = s_pDesktopManagerInstance->m_pFlip3D->BeginExitView();
        if (FAILED(hr))
            MilTrace(hr, 0x933);
    }
    return hr;
}

// 0x7FF72FD188C CDesktopManager::PostStartOrStopFlip3D
// The argument is ignored in the binary.
HRESULT CDesktopManager::PostStartOrStopFlip3D(bool fUnused)
{
    UNREFERENCED_PARAMETER(fUnused);
    HRESULT hr = S_OK;
    if (!m_hEventThread)
    {
        hr = E_FAIL;
        MilTrace(hr, 0x7AF);
        return hr;
    }
    SetLastError(0);
    if (!PostThreadMessageW(GetThreadId(m_hEventThread), WM_DWM_STARTORSTOPFLIP3D, 0, 0))
    {
        hr = HrFromLastError();
        MilTrace(hr, 0x7B7);
    }
    return hr;
}

// 0x7FF72FB60C0 CDesktopManager::PostActivateLivePreview
// The request goes to the event thread, which owns the input window.
// BUG FIX (udwm.md §16.11): the original leaks the request when the post fails.
HRESULT CDesktopManager::PostActivateLivePreview(const MILCMD_DWM_REDIRECTION_ACTIVATELIVEPREVIEW *pMessage)
{
    HRESULT hr = S_OK;
    if (pMessage->fActivate)
        SQMLivePreviewTrigger((LIVEPREVIEW_TRIGGER)pMessage->trigger);
    if (!m_hEventThread)
    {
        hr = E_FAIL;
        MilTrace(hr, 0x7DE);
        return hr;
    }

    LivePreviewRequest *pRequest = (LivePreviewRequest *)WPF::g_pProcessHeap->Alloc(sizeof(LivePreviewRequest));
    if (!pRequest)
    {
        hr = E_OUTOFMEMORY;
        MilTrace(hr, 0x7E7);
        return hr;
    }
    pRequest->fActivate = pMessage->fActivate;
    pRequest->hwndPeek = pMessage->hwndPeek;
    pRequest->hwndOwner = pMessage->hwndOwner;
    pRequest->trigger = pMessage->trigger;
    pRequest->flags = pMessage->flags;
    SetLastError(0);
    if (!PostThreadMessageW(GetThreadId(m_hEventThread), WM_DWM_ACTIVATELIVEPREVIEW, (WPARAM)pRequest, 0))
    {
        hr = HrFromLastError();
        MilTrace(hr, 0x7F4);
        WPF::g_pProcessHeap->Free(pRequest);
    }
    return hr;
}

// 0x7FF72FB61B0 CDesktopManager::ActivateLivePreview
// Frees the request.
// BUG FIX (udwm.md §16.11): the original only frees it when Activate succeeds.
HRESULT CDesktopManager::ActivateLivePreview(LivePreviewRequest *pRequest)
{
    HRESULT hr = s_pDesktopManagerInstance->m_pLivePreview->Activate(pRequest->fActivate != 0, pRequest->hwndPeek,
                                                                     pRequest->hwndOwner, pRequest->trigger == 2,
                                                                     pRequest->flags);
    if (FAILED(hr))
        MilTrace(hr, 0x813);
    WPF::g_pProcessHeap->Free(pRequest);
    return hr;
}

// 0x7FF72FC0F48 CDesktopManager::SQMLivePreviewTrigger
// SQM stream 4017 records what triggered a live preview.
void CDesktopManager::SQMLivePreviewTrigger(LIVEPREVIEW_TRIGGER trigger)
{
    if (WinSqmIsOptedIn_CachedInDwm())
    {
        SQM_STREAM_ENTRY entry = {};
        entry.dwType = 1;
        entry.dwValue = (DWORD)trigger;
        WinSqmAddToStream(nullptr, 4017, 1, &entry);
    }
}

// ---- Render target and desktop replacement -----------------------------------------------------------

// 0x7FF72FB5CF0 CDesktopManager::EnableRenderTargetImpl
// Creates or releases the desktop render target, and tells dwmredir.
HRESULT CDesktopManager::EnableRenderTargetImpl(bool fEnable)
{
    CDesktopManager *pDesk = s_pDesktopManagerInstance;
    HRESULT hr = S_OK;
    if (fEnable == (pDesk->m_pDesktopRenderTarget != nullptr))
        return hr;

    if (fEnable)
    {
        hr = pDesk->CreateDesktopRenderTarget();
        if (FAILED(hr))
        {
            MilTrace(hr, 0x379);
            return hr;
        }
        if (pDesk->m_fDesktopReplacementWanted)
            pDesk->CreateDesktopWindowReplacement();
    }
    else
    {
        pDesk->ReleaseDesktopRenderTarget();
        if (pDesk->m_fDesktopReplacementWanted)
            pDesk->DestroyDesktopWindowReplacement();
    }

    CResource *pTarget = pDesk->m_pDesktopRenderTarget;
    hr = DwmRedirectionManagerSetClientRenderTarget(pTarget ? pTarget->GetChannel() : nullptr, GetHandle(pTarget));
    if (FAILED(hr))
        MilTrace(hr, 0x397);
    return hr;
}

// 0x7FF72FB64B8 CDesktopManager::CreateDesktopRenderTarget
// The render target draws the color root.
// BUG FIX (udwm.md §16.12): on failure the original releases it but leaves the pointer set.
HRESULT CDesktopManager::CreateDesktopRenderTarget()
{
    HRESULT hr = CResource::Create(TYPE_DESKTOPRENDERTARGET, m_pChannel, &m_pDesktopRenderTarget);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x30F);
        goto Failed;
    }
    {
        MILCMD_DESKTOPRENDERTARGET cmd = {};
        cmd.Type = MilCmdDesktopRenderTarget;
        cmd.scaleX = 0x10000;
        cmd.scaleY = 0x10000;
        cmd.usage = m_fUsePremultRT ? c_usagePremultiplied : c_usageDefault;
        cmd.fEnabled = 1;
        // PORT10: hosted mode (docs/win10-plan.md, Phase 3): the desktop goes into dwm.exe's host window, not onto the
        // screen. Without the full-screen flag 0x10 dwmcore builds a CDesktopHWNDRenderTarget for the window. 0x400
        // (two buffers, the back one refreshed from the front, CDrawingContext::CopyFrontToBackBuffer) only exists
        // for the full-screen target: the window target's CopyFrontToBackBuffer is MILERR_INVALIDCALL, which ends the
        // render thread. Its one-buffer sequential swap chain (0x8) keeps its content between presents instead.
        HWND hwndHost = Hosted::GetHostWindow();
        if (hwndHost)
        {
            cmd.reserved08 = reinterpret_cast<ULONGLONG>(hwndHost);
            cmd.usage &= ~(0x10u | 0x400u);
        }
        hr = m_pDesktopRenderTarget->Send(&cmd, sizeof(cmd));
        if (FAILED(hr))
        {
            MilTrace(hr, 0x32F);
            goto Failed;
        }
        if (hwndHost)
        {
            // PORT10: TARGET_UPDATEWINDOWSETTINGS (opcode 67, 68 bytes; dwmcore MILCMD_TARGET_UPDATEWINDOWSETTINGS):
            // as a child target dwmcore takes the window's client rectangle itself each frame
            // (CSlaveHWndRenderTarget::CalculateWindowRect), so the host can move and resize. Opaque, rendering on.
            UINT rgSettings[17] = {};
            rgSettings[0] = 67;
            const float c_flOne = 1.0f;
            memcpy(&rgSettings[8], &c_flOne, sizeof(c_flOne));     // +0x20 constant alpha
            rgSettings[9] = 1;                                      // +0x24 isChild
            rgSettings[11] = 1;                                     // +0x2C renderingEnabled
            hr = m_pDesktopRenderTarget->Send(rgSettings, sizeof(rgSettings));
            if (FAILED(hr))
            {
                MilTrace(hr, 0x32F);
                goto Failed;
            }
        }
    }
    {
        UINT cmd[3] = { MilCmdDesktopRenderTargetSetRoot, 0, GetHandle(m_pColorRootVisual->GetVisualResource()) };
        hr = m_pDesktopRenderTarget->Send(cmd, sizeof(cmd));
        if (FAILED(hr))
        {
            MilTrace(hr, 0x334);
            goto Failed;
        }
    }
    hr = m_pMagnifier->SetRenderTarget(m_pDesktopRenderTarget);
    if (SUCCEEDED(hr))
        return hr;
    MilTrace(hr, 0x337);

Failed:
    ReleaseInterface(m_pDesktopRenderTarget);
    return hr;
}

// 0x7FF72FBFEDC CDesktopManager::ReleaseDesktopRenderTarget
HRESULT CDesktopManager::ReleaseDesktopRenderTarget()
{
    HRESULT hr = S_OK;
    if (!m_pDesktopRenderTarget)
        return hr;

    hr = m_pMagnifier->SetRenderTarget(nullptr);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x351);
        return hr;
    }
    UINT cmd[3] = { MilCmdDesktopRenderTargetSetRoot, 0, 0 };
    hr = m_pDesktopRenderTarget->Send(cmd, sizeof(cmd));
    if (FAILED(hr))
    {
        MilTrace(hr, 0x35B);
        return hr;
    }
    ReleaseInterface(m_pDesktopRenderTarget);
    return hr;
}

// 0x7FF72FC3D30 CDesktopManager::ModeChangeImpl
// The display mode changed: repaint the desktop replacement.
HRESULT CDesktopManager::ModeChangeImpl()
{
    CDesktopManager *pDesk = s_pDesktopManagerInstance;
    if (pDesk->m_fDesktopReplacementWanted)
    {
        pDesk->DestroyDesktopWindowReplacement();
        pDesk->CreateDesktopWindowReplacement();
    }
    return S_OK;
}

// 0x7FF72FB5B30 CDesktopManager::ShowDesktopWindowReplacement
// udwm paints the desktop wallpaper itself while there is no visible shell window (never during shutdown).
void CDesktopManager::ShowDesktopWindowReplacement(bool fShow)
{
    bool fWanted = fShow && !m_bRedirShuttingDown;
    if ((m_fDesktopReplacementWanted != 0) == fWanted)
        return;
    m_fDesktopReplacementWanted = fWanted;
    if (fWanted)
        CreateDesktopWindowReplacement();
    else
        DestroyDesktopWindowReplacement();
}

// 0x7FF72FB5B58 CDesktopManager::DestroyDesktopWindowReplacement
void CDesktopManager::DestroyDesktopWindowReplacement()
{
    if (m_pSceneRootVisual)
        m_pSceneRootVisual->ClearInstructions();
}

// 0x7FF72FB9EE4 CDesktopManager::CreateDesktopWindowReplacement
void CDesktopManager::CreateDesktopWindowReplacement()
{
    if (!m_pSceneRootVisual->m_instructions.GetCount())
        EnumDisplayMonitors(nullptr, nullptr, CreateDesktopWindowForMonitor, 0);
}

// 0x7FF72FB9F14 CDesktopManager::CreateDesktopWindowForMonitor
// Paints the monitor's desktop (PaintMonitor) into a bitmap and draws it on the scene root. Always continues the
// enumeration.
BOOL CALLBACK CDesktopManager::CreateDesktopWindowForMonitor(HMONITOR hMonitor, HDC hdc, RECT *prcMonitor, LPARAM lParam)
{
    UNREFERENCED_PARAMETER(hdc);
    UNREFERENCED_PARAMETER(lParam);
    IWICBitmap *pWICBitmap = nullptr;
    CBitmapSource *pBitmap = nullptr;
    CDrawImageInstruction *pInstruction = nullptr;
    HRESULT hr;

    int cx = prcMonitor->right - prcMonitor->left;
    int cy = prcMonitor->bottom - prcMonitor->top;
    if (cy < 0)
        cy = 0;
    if (cx < 0)
        cx = 0;
    HRGN hrgnClip = CreateRectRgn(0, 0, cx, cy);
    SetLastError(0);
    HBITMAP hBitmap = CreateBitmap(cx, cy, 1, 32, nullptr);
    if (!hBitmap)
    {
        DoStackCapture(HrFromLastError(), 0x954);
        goto Cleanup;
    }
    {
        HDC hdcMem = CreateCompatibleDC(nullptr);
        HGDIOBJ hOld = SelectObject(hdcMem, hBitmap);
        SelectClipRgn(hdcMem, hrgnClip);
        SetWindowOrgEx(hdcMem, prcMonitor->left, prcMonitor->top, nullptr);
        SetLastError(0);
        if (!PaintMonitor(hMonitor, hdcMem, prcMonitor))
        {
            DoStackCapture(HrFromLastError(), 2398);
        }
        else
        {
            CDesktopManager *pDesk = s_pDesktopManagerInstance;
            hr = pDesk->m_pWICFactory->CreateBitmapFromHBITMAP(hBitmap, nullptr, WICBitmapIgnoreAlpha, &pWICBitmap);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 2400);
            }
            else if (FAILED(hr = CBitmapSource::Create(pWICBitmap, nullptr, pDesk->m_pChannel, &pBitmap)))
            {
                DoStackCapture(hr, 0x962);
            }
            else if (FAILED(hr = CDrawImageInstruction::Create(pBitmap, prcMonitor, &pInstruction)))
            {
                DoStackCapture(hr, 0x964);
            }
            else if (FAILED(hr = pDesk->m_pSceneRootVisual->AddInstruction(pInstruction)))
            {
                DoStackCapture(hr, 2406);
            }
        }
        if (hdcMem)
        {
            SelectObject(hdcMem, hOld);
            SelectClipRgn(hdcMem, nullptr);
            DeleteDC(hdcMem);
        }
        DeleteObject(hBitmap);
    }

Cleanup:
    if (hrgnClip)
        DeleteObject(hrgnClip);
    ReleaseInterface(pBitmap);
    if (pWICBitmap)
        pWICBitmap->Release();
    ReleaseInterface(pInstruction);
    return TRUE;
}

// 0x7FF72FAD7B0 CDesktopManager::AdjustDesktopWindowSize
// The shell window covers the primary monitor. For other windows only the origin is reset.
bool CDesktopManager::AdjustDesktopWindowSize(HWND hwnd, RECT *prc)
{
    if (hwnd != s_pDesktopManagerInstance->m_pWindowList->m_hwndShell)
    {
        prc->left = 0;
        prc->top = 0;
        return false;
    }
    MONITORINFO mi;
    mi.cbSize = sizeof(mi);
    if (!GetMonitorInfoW(MonitorFromWindow(nullptr, MONITOR_DEFAULTTOPRIMARY), &mi))
        return false;
    *prc = mi.rcMonitor;
    return true;
}

// 0x7FF72FAEBB0 CDesktopManager::GetSharedAmbientLight
// A white ambient light shared by the 3D scenes, created on first use. Returns a new reference.
HRESULT CDesktopManager::GetSharedAmbientLight(CResource **ppLight)
{
    CDesktopManager *pDesk = s_pDesktopManagerInstance;
    HRESULT hr = S_OK;
    if (!pDesk->m_pSharedAmbientLight)
    {
        hr = CResource::Create(TYPE_AMBIENTLIGHT, pDesk->m_pChannel, &pDesk->m_pSharedAmbientLight);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x9AB);
            return hr;
        }
        MILCMD_AMBIENTLIGHT cmd = {};
        cmd.Type = MilCmdAmbientLight;
        const float c_white = CLivePreview::ms_opacityGlassSheet;
        cmd.color[0] = c_white;
        cmd.color[1] = c_white;
        cmd.color[2] = c_white;
        cmd.color[3] = c_white;
        hr = pDesk->m_pSharedAmbientLight->Send(&cmd, sizeof(cmd));
        if (FAILED(hr))
        {
            MilTrace(hr, 0x9B5);
            return hr;
        }
    }
    *ppLight = pDesk->m_pSharedAmbientLight;
    if (*ppLight)
        (*ppLight)->AddRef();
    return hr;
}
