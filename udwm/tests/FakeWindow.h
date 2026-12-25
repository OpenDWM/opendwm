#pragma once

// Fakes for dwmredir's side of the window notifications (IDwmWindow, IDwmRedirectionManager) and the desktop
// manager state CWindowList needs; shared by the window tests.

#include "Test.h"
#include "FakeDwmcore.h"
#include "CDesktopManager.h"
#include "CFlip3D.h"
#include "CIconicBitmapRegistry.h"
#include "CLivePreview.h"
#include "CVisual.h"
#include "CWindowData.h"
#include "CWindowList.h"
#include "dwmredir.h"

// dwmredir's CMilWindowContext, with settable state.
class FakeWindow : public IDwmWindow
{
public:
    explicit FakeWindow(HWND hwnd, RECT rc = { 10, 20, 110, 220 })
        : m_hwnd(hwnd), m_rc(rc)
    {
    }

    void SetClientData(void *pv) override { m_pClientData = pv; }
    void *GetClientData() override { return m_pClientData; }
    HSPRITE GetSpriteHandle() override { return m_hSprite; }
    HWND GetWindowHandle() override { return m_hwnd; }
    DWORD GetStyle() override { return m_style; }
    DWORD GetExStyle() override { return m_exStyle; }
    DWORD GetClsStyle() override { return 0; }
    bool IsVisible() override { return m_fVisible; }
    void GetRect(RECT *prc) override { *prc = m_rc; }
    void GetClientRect(RECT *prc) override { *prc = m_rc; }
    void GetContentRect(RECT *prc) override { *prc = m_rc; }
    void GetClientMargins(MARGINS *pMargins) override { *pMargins = m_clientMargins; }
    int GetBorderThickness() override { return 4; }
    bool IsDpiAware() override { return m_fDpiAware; }
    bool IsForeground() override { return false; }
    BYTE GetSourceConstantAlpha() override { return 0xFF; }
    void GetClientGlassMargins(MARGINS *pMargins) override { *pMargins = MARGINS(); }
    bool ShouldNcRender() override { return true; }
    bool IsNonClientRTLLayout() override { return false; }
    bool HasDXContent() override { return false; }
    bool HasProtectedContent() override { return false; }
    bool IsGDIContentOpaque() override { return m_fGdiOpaque; }
    bool ShouldForceIconicRepresentation() override { return false; }
    FLIP3DRENDERPOLICY GetFlip3DWindowPolicy() override { return FLIP3D_POLICY_DEFAULT; }
    bool HasIconicBitmap() override { return m_fIconicBitmap; }
    bool ShouldForceTransitionsDisabled() override { return false; }
    bool IsExcludedFromLivePreview() override { return false; }
    bool IsForceActiveWindowAppearance() override { return false; }
    bool IsPeekDisallowed() override { return false; }
    bool IsDeviceBitmap() override { return false; }
    HRESULT GetClientNode(MIL_CHANNEL__ *, UINT *phNode) override { *phNode = 0; return S_OK; }
    HRESULT GetClientNodeClone(MIL_CHANNEL__ *, UINT *phNode) override { *phNode = 0; return S_OK; }
    HRESULT GetBlurBehindGeometry(HRGN *phrgn) override { *phrgn = m_hrgnBlur; return S_OK; }
    HRESULT GetClipGeometry(MIL_CHANNEL__ *, UINT *phGeometry) override { *phGeometry = 0; return S_OK; }
    HRESULT GetGDISurface(MIL_CHANNEL__ *, UINT *phSurface) override { *phSurface = 0; return S_OK; }
    void GetSourceModifications(MilSourceModification::FlagsEnum *pFlags, DWORD *pColorKey) override
    {
        *pFlags = MilSourceModification::None;
        *pColorKey = 0;
    }
    DWORD GetExStyle2() override { return m_exStyle2; }
    bool IsRenderForCapture() override { return false; }
    bool GetNeedsContextualizedOpacity() override { return false; }
    double GetContextualizedOpacity() override { return 1.0; }
    bool IsCloaked() override { return m_fCloaked; }    // PORT10: OpenDWM's slot
    ACCENT_POLICY GetAccentPolicy() override { return m_accent; }   // PORT10: OpenDWM's slot
    WINDOW_DPI GetDpi() override { return m_dpi; }  // PORT10: OpenDWM's slot

    CWindowData *Data() const { return (CWindowData *)m_pClientData; }

    void *m_pClientData = nullptr;
    HSPRITE m_hSprite = (HSPRITE)1;
    HWND m_hwnd;
    RECT m_rc;
    DWORD m_style = WS_VISIBLE | WS_CAPTION;
    DWORD m_exStyle = 0;
    DWORD m_exStyle2 = 0;           // 0x400000: immersive (PORT10)
    bool m_fVisible = true;
    bool m_fCloaked = false;
    ACCENT_POLICY m_accent = {};
    WINDOW_DPI m_dpi = {};
    bool m_fDpiAware = false;
    bool m_fGdiOpaque = true;
    bool m_fIconicBitmap = false;
    MARGINS m_clientMargins = { 8, 8, 30, 8 };
    HRGN m_hrgnBlur = nullptr;      // returned by GetBlurBehindGeometry, still owned here
};

// dwmredir's CMilWindowManager: maps HWNDs to the fake windows.
class FakeManager : public IDwmRedirectionManager
{
public:
    IDwmWindow *LookupSprite(HSPRITE) override { return nullptr; }
    IDwmWindow *LookupWindow(HWND hwnd) override
    {
        for (UINT i = 0; i < m_cWindows; i++)
        {
            if (m_rgpWindows[i]->m_hwnd == hwnd)
                return m_rgpWindows[i];
        }
        return nullptr;
    }

    void Add(FakeWindow *pWindow) { m_rgpWindows[m_cWindows++] = pWindow; }

    FakeWindow *m_rgpWindows[8] = {};
    UINT m_cWindows = 0;
};

// The desktop-manager state CWindowList uses: the scene root, the window list, Flip3D, live preview and the
// iconic registry (all stubs below layer 4).
class WindowListFixture
{
public:
    WindowListFixture()
    {
        CDesktopManager *pDesk = CDesktopManager::s_pDesktopManagerInstance;
        CVisual::Create(g_pFakeChannel, &pDesk->m_pSceneRootVisual);
        pDesk->m_pFlip3D = HeapNew<CFlip3D>();
        pDesk->m_pFlip3D->Initialize(g_pFakeChannel);
        pDesk->m_pLivePreview = HeapNew<CLivePreview>();
        pDesk->m_pLivePreview->Initialize(g_pFakeChannel);
        pDesk->m_pIconicRegistry = HeapNew<CIconicBitmapRegistry>();
        pDesk->m_pRedirectionManager = &m_manager;
        m_pList = HeapNew<CWindowList>();
        pDesk->m_pWindowList = m_pList;
        m_pDesk = pDesk;
    }

    ~WindowListFixture()
    {
        delete m_pList;
        // Cleared before CFlip3D goes: ~CFlip3D's ImmediateExitView walks the list when there is one.
        m_pDesk->m_pWindowList = nullptr;
        delete m_pDesk->m_pIconicRegistry;
        ReleaseInterface(m_pDesk->m_pLivePreview);
        ReleaseInterface(m_pDesk->m_pFlip3D);
        ReleaseInterface(m_pDesk->m_pSceneRootVisual);
        m_pDesk->m_pIconicRegistry = nullptr;
        m_pDesk->m_pRedirectionManager = nullptr;
        m_pDesk->m_fAnyWindowMaximized = 0;
    }

    // dwmredir's sequence for a new top-level window: the record, the sprite (shows it if visible).
    void Create(FakeWindow &window)
    {
        m_manager.Add(&window);
        CHECK_EQ(m_pList->CreateWindow(&window), S_OK);
        CHECK_EQ(m_pList->CreateSprite(&window), S_OK);
    }

    void Destroy(FakeWindow &window)
    {
        CHECK_EQ(m_pList->DestroySprite(&window), S_OK);
        CHECK_EQ(m_pList->DestroyWindow(&window), S_OK);
    }

    UINT ListCount()
    {
        UINT c = 0;
        for (LIST_ENTRY *p = m_pList->m_listHead.Flink; p != &m_pList->m_listHead; p = p->Flink)
            c++;
        return c;
    }

    CVisual *SceneChild(UINT i) { return m_pDesk->m_pSceneRootVisual->m_children.GetAt(i); }
    UINT SceneCount() { return m_pDesk->m_pSceneRootVisual->m_children.GetCount(); }

    CDesktopManager *m_pDesk;
    CWindowList *m_pList;
    FakeManager m_manager;
};

// CDesktopManager's private parts the tests drive.
class CDesktopManagerTestAccess
{
public:
    static HRESULT UpdateGlobalTime(double dt, bool *pfDirty)
    {
        return CDesktopManager::s_pDesktopManagerInstance->UpdateGlobalTime(dt, pfDirty);
    }
    static bool CheckForActiveAnimations()
    {
        return CDesktopManager::s_pDesktopManagerInstance->CheckForActiveAnimations();
    }
    // Overrides the licensing (SL) answer of IsFeatureEnabled for features 0..4.
    static void SetFeatureEnabled(DwmFeature feature, bool fEnabled)
    {
        CDesktopManager::IsFeatureEnabled(feature);
        CDesktopManager::s_rgfFeaturesEnabled[feature] = fEnabled;
    }
};
