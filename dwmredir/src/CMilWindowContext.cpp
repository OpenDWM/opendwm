#include "CMilWindowContext.h"

#include "CDxSharedHandleManager.h"
#include "CMilWindowManager.h"
#include "DuceHelper.h"
#include "Etw.h"
#include "Globals.h"
#include "Instrumentation.h"
#include "RedirectionCommands.h"
#include "milcore.h"
#include "platform/Hosted.h"
#include "platform/Os.h"
#include "platform/Platform.h"
#include <math.h>

using namespace WindowContextFlags;

namespace
{
    const LONG c_rgAttributeExpected[] = {E_NOTIMPL};   // 0x7FF71997B90

    HRESULT TraceAttribute(HRESULT hr, UINT line)
    {
        MilInstrumentationCheckHR(5, c_rgAttributeExpected, 1, hr, line);
        return hr;
    }

    const int c_gwlExStyle2 = (int)0xF0000000;

    // The compositing mode of a sprite: 0x40 is a monochrome cursor with pixels that invert the screen.
    // PORT10: win32k's image of it (vSpDwmMaskToARGB; 10240 win32kfull 0x1C02635A4, 19041's has the same table) has
    // Windows 7's alpha inverted: black FF000000, transparent 00000000, white 00FFFFFF, inverting FFFFFFFF. Windows 7's
    // blend (INV_DEST_COLOR, SRC_ALPHA) draws a black box of it; the one with INV_SRC_ALPHA, DirectComposition's
    // DESTINATION_INVERT, draws it right.
    MilCompositingMode::Enum GetSpriteCompositingMode(UINT uSpriteFlags)
    {
        if (!(uSpriteFlags & 0x40))
            return MilCompositingMode::SourceOver;
        return Platform::GetOsBuild() >= Platform::c_build10240 ? MilCompositingMode::DCompDestinationInvert
                                                                : MilCompositingMode::DestInvert;
    }

    const LONG c_rgTimingExpected[] = {(LONG)0x8000000A, (LONG)0x88982F0C, (LONG)0x88980092, (LONG)0x88980094};    // 0x7FF71998DE8

    HRESULT TraceTiming(HRESULT hr, UINT line)
    {
        MilInstrumentationCheckHR(5, c_rgTimingExpected, ARRAYSIZE(c_rgTimingExpected), hr, line);
        return hr;
    }

    // PROTOCOL 1.2: the Flip3D policy our dwmapi keeps in a property of the window (RedirectionCommands.h), or the
    // default. user32 reads it through the kernel (NtUserGetProp), so any window's, whatever its process or desktop.
    FLIP3DRENDERPOLICY ReadFlip3DPolicyProperty(HWND hwnd)
    {
        HANDLE h = GetPropW(hwnd, MAKEINTATOM(c_atomFlip3DPolicy));
        return static_cast<FLIP3DRENDERPOLICY>(static_cast<DWORD>(reinterpret_cast<ULONG_PTR>(h)));
    }
}

// ---- Creation -----------------------------------------------------------------------------------------------------------------

// 0x7FF7198254C CMilWindowContext::Create
HRESULT CMilWindowContext::Create(CMilWindowContext **ppContext)
{
    void *pv = WPF::g_pProcessHeap->AllocClear(sizeof(CMilWindowContext));
    if (!pv)
        return TraceHR(E_OUTOFMEMORY, 0xAB2);
    *ppContext = new (pv) CMilWindowContext();
    return S_OK;
}

// 0x7FF71982890 CMilWindowContext::CreateWin32
HRESULT CMilWindowContext::CreateWin32(HWND hwnd, CMilWindowContext **ppContext)
{
    HRESULT hr = Create(ppContext);
    if (FAILED(hr))
        return TraceHR(hr, 0xAC8);
    if (hwnd)
    {
        (*ppContext)->m_hwnd = hwnd;
        (*ppContext)->m_dwFlags |= Win32Window;
    }
    return hr;
}

// 0x7FF719825A0 CMilWindowContext::CMilWindowContext
// The memory comes zeroed from Create. The original asserts m_hwnd == 0 and m_hsprite == 0 here, which that guarantees.
CMilWindowContext::CMilWindowContext()
{
    m_dwFlags |= DpiAware;
    m_pManager = &g_windowManager;
    AddRef();
    ResetSpriteAttributes();
}

// 0x7FF71983520 CMilWindowContext::~CMilWindowContext
// 0x7FF719834D4 is the thunk for the second base. Client data still set means a sprite the client never heard die.
CMilWindowContext::~CMilWindowContext()
{
    g_windowManager.SetCloaked(this, false);    // PORT10
    g_windowManager.SetAccentPolicy(this, ACCENT_POLICY());     // PORT10: forgets it
    if (m_pClientData)
        NotifyDestroy();
    ReleaseResources();
    g_windowManager.ForgetDCompWindow(this);    // PORT10
    g_windowManager.ForgetDxWindow(this);
    g_windowManager.ClearRigidTopMove(this);
    for (UINT i = 0; i < m_rgChildren.m_cCount; ++i)
    {
        CMilWindowContext *pChild = static_cast<CMilWindowContext **>(m_rgChildren.m_pData)[i];
        pChild->SetParent(nullptr);
        pChild->Release();
    }
    FreeHeap(m_pPresentParameters);
}

// 0x7FF71981BE8 CMilWindowContext::ResetSpriteAttributes
void CMilWindowContext::ResetSpriteAttributes()
{
    m_dwFlags &= ~WindowContextFlags::HasSprite;
    m_rguCachedAttributes[0] = 0;
    m_rguCachedAttributes[1] = 0;
    m_rguCachedAttributes[2] = 0;
    reinterpret_cast<BYTE *>(m_rguCachedAttributes)[6] = 0xFF;
    m_uSpriteFlags = 0;
    m_dwFlags &= ~HasSpriteClip;
}

// Inlined in NotifyChildCreate. dwExStyle2 (PORT10): OpenDWM's ChildCreate brings it; Windows 7's ChildCreate does not,
// and its 0 is what the context held.
void CMilWindowContext::SetCreateWindowAttributes(int fDpiAware, const RECT *prc, DWORD dwStyle, DWORD dwExStyle, DWORD dwClassStyle,
                                                  DWORD dwExStyle2)
{
    m_dwFlags &= ~DpiAware;
    m_dwFlags |= fDpiAware ? DpiAware : 0;
    m_rcWindow = *prc;
    UpdateClientRect(prc);
    m_dwExStyle = dwExStyle;
    m_dwStyle = dwStyle;
    m_dwClassStyle = dwClassStyle;
    m_dwExStyle2 = dwExStyle2;
}

// Inlined in CreateSprite. tagMINIWINDOWINFO: two RECTs, styles at +32 and +36, a foreground flag at +40.
void CMilWindowContext::SetCreateSpriteAttributes(const RECT *prc, const void *pInfo, UINT flags)
{
    const BYTE *pb = static_cast<const BYTE *>(pInfo);
    m_rcWindow = *prc;
    UpdateClientRect(prc);
    m_dwFlags = (m_dwFlags & ~Foreground) | (*reinterpret_cast<const UINT *>(pb + 40) ? Foreground : 0);
    m_dwStyle = *reinterpret_cast<const DWORD *>(pb + 32);
    m_dwExStyle = *reinterpret_cast<const DWORD *>(pb + 36);
    m_dwFlags = (m_dwFlags & ~Visible) | (flags & 1);
    m_uSpriteFlags = (m_uSpriteFlags & ~0x80u) | (flags & 0x80);
}

// Inlined in ShowSprite.
void CMilWindowContext::SetVisible(int fVisible)
{
    m_dwFlags &= ~Visible;
    m_dwFlags |= fVisible != 0;
}

// 0x7FF71981270 CMilWindowContext::GetDwmRedirectionClient
IDwmRedirectionClient *CMilWindowContext::GetDwmRedirectionClient()
{
    return m_pManager->GetClient();
}

// 0x7FF71981300 CMilWindowContext::GetChannel
HRESULT CMilWindowContext::GetChannel(MIL_CHANNEL__ **ppChannel)
{
    return m_pManager->GetChannel(ppChannel);
}

// ---- IDwmWindow -----------------------------------------------------------------------------------------------------------------

// 0x7FF71982C70 CMilWindowContext::SetClientData
void CMilWindowContext::SetClientData(void *pv)
{
    m_pClientData = pv;
}

// 0x7FF71981170 CMilWindowContext::GetClientData
void *CMilWindowContext::GetClientData()
{
    return m_pClientData;
}

// 0x7FF71981A20 CMilWindowContext::GetSpriteHandle
HSPRITE CMilWindowContext::GetSpriteHandle()
{
    return m_hSprite;
}

// 0x7FF71981A90 CMilWindowContext::GetWindowHandle
HWND CMilWindowContext::GetWindowHandle()
{
    return m_hwnd;
}

// 0x7FF71981638 CMilWindowContext::GetStyle
DWORD CMilWindowContext::GetStyle()
{
    return m_dwStyle;
}

// 0x7FF71981628 CMilWindowContext::GetExStyle
DWORD CMilWindowContext::GetExStyle()
{
    return m_dwExStyle;
}

// 0x7FF71981618 CMilWindowContext::GetClsStyle
DWORD CMilWindowContext::GetClsStyle()
{
    return m_dwClassStyle;
}

// 0x7FF71993984 CMilWindowContext::GetExStyle2
DWORD CMilWindowContext::GetExStyle2()
{
    return m_dwExStyle2;
}

// 0x7FF71982CFC CMilWindowContext::IsVisible
// PORT10: and on the shown desktop (CMilWindowManager::DesktopSwitch). On Windows 7 every window is on it. A cloaked
// window stays visible, as on 10240 (0x1800061A0): the client hears that state apart (IsCloaked, SetCloaked).
bool CMilWindowContext::IsVisible()
{
    return (m_dwFlags & Visible) != 0 && !g_windowManager.IsOnHiddenDesktop(this);
}

// 0x7FF71982D1C CMilWindowContext::GetRect
void CMilWindowContext::GetRect(RECT *prc)
{
    *prc = m_rcWindow;
}

// 0x7FF71982D0C CMilWindowContext::GetClientRect
void CMilWindowContext::GetClientRect(RECT *prc)
{
    *prc = m_rcClient;
}

// 0x7FF71982CA4 CMilWindowContext::GetContentRect
void CMilWindowContext::GetContentRect(RECT *prc)
{
    *prc = m_rcWindow;
    MARGINS margins;
    GetClientMargins(&margins);
    prc->left += margins.cxLeftWidth;
    prc->right -= margins.cxRightWidth;
    prc->top += margins.cyTopHeight;
    prc->bottom -= margins.cyBottomHeight;
}

// 0x7FF71981CC8 CMilWindowContext::GetClientMargins
// A window that paints its own frame has none, as the frame is its client area to dwmredir.
void CMilWindowContext::GetClientMargins(MARGINS *pMargins)
{
    if (!(m_compositionInfo.dwFlags & CompositionInfoFlags::AllowNCPaint) && (m_dwFlags & NcRendering))
    {
        *pMargins = m_marginsContent;
    }
    else
    {
        pMargins->cxLeftWidth = 0;
        pMargins->cxRightWidth = 0;
        pMargins->cyTopHeight = 0;
        pMargins->cyBottomHeight = 0;
    }
}

// 0x7FF71982CF0 CMilWindowContext::GetBorderThickness
int CMilWindowContext::GetBorderThickness()
{
    return m_iBorderThickness;
}

// 0x7FF71982E30 CMilWindowContext::IsDpiAware
bool CMilWindowContext::IsDpiAware()
{
    return (m_dwFlags & DpiAware) != 0;
}

// 0x7FF71982C60 CMilWindowContext::IsForeground
bool CMilWindowContext::IsForeground()
{
    return (m_dwFlags & Foreground) != 0;
}

// 0x7FF719816E0 CMilWindowContext::GetSourceConstantAlpha
BYTE CMilWindowContext::GetSourceConstantAlpha()
{
    return reinterpret_cast<const BYTE *>(m_rguCachedAttributes)[6];
}

// 0x7FF71984A90 CMilWindowContext::GetClientGlassMargins
// With AllowNCPaint the frame is the client's, so the glass grows by it. A sum that overflowed means "the whole window".
void CMilWindowContext::GetClientGlassMargins(MARGINS *pMargins)
{
    *pMargins = m_marginsGlass;
    if (m_compositionInfo.dwFlags & CompositionInfoFlags::AllowNCPaint)
    {
        pMargins->cxLeftWidth = (int)((UINT)pMargins->cxLeftWidth + (UINT)m_marginsContent.cxLeftWidth);
        pMargins->cxRightWidth = (int)((UINT)pMargins->cxRightWidth + (UINT)m_marginsContent.cxRightWidth);
        pMargins->cyTopHeight = (int)((UINT)pMargins->cyTopHeight + (UINT)m_marginsContent.cyTopHeight);
        pMargins->cyBottomHeight = (int)((UINT)pMargins->cyBottomHeight + (UINT)m_marginsContent.cyBottomHeight);
        if (pMargins->cxLeftWidth < 0)
            pMargins->cxLeftWidth = 0x7FFFFFFF;
        if (pMargins->cxRightWidth < 0)
            pMargins->cxRightWidth = 0x7FFFFFFF;
        if (pMargins->cyTopHeight < 0)
            pMargins->cyTopHeight = 0x7FFFFFFF;
        if (pMargins->cyBottomHeight < 0)
            pMargins->cyBottomHeight = 0x7FFFFFFF;
    }
}

// 0x7FF71981660 CMilWindowContext::ShouldNcRender
bool CMilWindowContext::ShouldNcRender()
{
    return (m_dwFlags & NcRendering) != 0;
}

// 0x7FF71981644 CMilWindowContext::IsNonClientRTLLayout
bool CMilWindowContext::IsNonClientRTLLayout()
{
    return (m_compositionInfo.dwFlags & CompositionInfoFlags::NonClientRTLLayout) != 0;
}

// 0x7FF71988320 CMilWindowContext::HasDXContent
// PORT10: or DirectComposition content, the window's targets or those of the windows connected under its node (D2h): for
// udwm, content its GDI bitmap does not hold, which a representation of the window (Flip3D, the minimize animation) draws
// from the window's tree, as it draws DX content (CWindowData::IsSimpleClientArea). 10240's HasDXContent (0x180005DA0)
// counts no targets: its udwm has neither.
bool CMilWindowContext::HasDXContent()
{
    return (m_dwFlags & HasDxContent) || m_rgDxChildren.m_cCount || g_windowManager.HasDCompTargets(this) ||
           g_windowManager.HasDCompConnectionsTo(this);
}

// 0x7FF71993738 CMilWindowContext::HasProtectedContent
bool CMilWindowContext::HasProtectedContent()
{
    return (m_uSpriteFlags >> 7) & 1;
}

// 0x7FF71984388 CMilWindowContext::IsGDIContentOpaque
bool CMilWindowContext::IsGDIContentOpaque()
{
    const BYTE *pb = reinterpret_cast<const BYTE *>(m_rguCachedAttributes);
    return !((pb[0] & 1) || pb[7] == AC_SRC_ALPHA || pb[6] != 0xFF);
}

// 0x7FF71982D94 CMilWindowContext::ShouldForceIconicRepresentation
bool CMilWindowContext::ShouldForceIconicRepresentation()
{
    return (m_compositionInfo.dwFlags & CompositionInfoFlags::ForceIconic) || (m_dwFlags & ForceIconicInternal) ||
           (m_compositionInfo.dwFlags & CompositionInfoFlags::VideoOverlayActive);
}

// 0x7FF71982E1C CMilWindowContext::GetFlip3DWindowPolicy
// PROTOCOL 1.2: the window's property (our dwmapi's, every build) before win32k's attribute (Windows' own dwmapi,
// Windows 7 only), unless the property is the default.
FLIP3DRENDERPOLICY CMilWindowContext::GetFlip3DWindowPolicy()
{
    return m_flip3dPolicyProperty != FLIP3D_POLICY_DEFAULT ? m_flip3dPolicyProperty : m_compositionInfo.flip3dPolicy;
}

// 0x7FF71982E08 CMilWindowContext::HasIconicBitmap
bool CMilWindowContext::HasIconicBitmap()
{
    return (m_compositionInfo.dwFlags & CompositionInfoFlags::HasIconicBitmap) != 0;
}

// 0x7FF71982DF4 CMilWindowContext::ShouldForceTransitionsDisabled
bool CMilWindowContext::ShouldForceTransitionsDisabled()
{
    return (m_compositionInfo.dwFlags & CompositionInfoFlags::TransitionsForceDisabled) != 0;
}

// 0x7FF71982DE0 CMilWindowContext::IsExcludedFromLivePreview
bool CMilWindowContext::IsExcludedFromLivePreview()
{
    return (m_compositionInfo.dwFlags & CompositionInfoFlags::ExcludedFromLivePreview) != 0;
}

// 0x7FF71982DC0 CMilWindowContext::IsForceActiveWindowAppearance
bool CMilWindowContext::IsForceActiveWindowAppearance()
{
    return (m_compositionInfo.dwFlags & CompositionInfoFlags::ForceActiveWindowAppearance) != 0;
}

// 0x7FF719939A0 CMilWindowContext::IsPeekDisallowed
bool CMilWindowContext::IsPeekDisallowed()
{
    return (m_compositionInfo.dwFlags & CompositionInfoFlags::DisallowPeek) != 0;
}

// 0x7FF71985988 CMilWindowContext::IsDeviceBitmap
bool CMilWindowContext::IsDeviceBitmap()
{
    return (m_dwFlags & DeviceBitmap) != 0;
}

// 0x7FF71985790 CMilWindowContext::GetClientNode
HRESULT CMilWindowContext::GetClientNode(MIL_CHANNEL__ *pChannel, UINT *phNode)
{
    // PORT10: a node that hangs under another window's is not the client's (ConnectChild).
    if (g_windowManager.IsDCompConnected(this))
    {
        *phNode = 0;
        return S_OK;
    }
    MIL_CHANNEL__ *pOwn = nullptr;
    HRESULT hr = GetChannel(&pOwn);
    if (FAILED(hr))
        return TraceHR(hr, 0x107F);
    hr = MilResource_DuplicateHandle(pOwn, m_hNode, pChannel, phNode);
    if (FAILED(hr))
        return TraceHR(hr, 0x1084);
    hr = MilChannel_CommitChannel(pOwn);
    if (FAILED(hr))
        TraceHR(hr, 0x1086);
    return hr;
}

// 0x7FF7198CA80 CMilWindowContext::GetClientNodeClone
// A second node with the same content, for flip 3D and peek. m_hNode points at the clone while RefreshNodeProperties runs, so that it
// fills the clone. A window with a sprite clip gives that clip to the clone and takes an empty one, with no release of the old handle:
// dwmredir.md section 11, item 12. A failed release of the clone goes round the loop, and says ClipChange again.
// PORT10: with the DirectComposition content (D2h), as 10240's (0x180007D90) clones it: the windows connected under the node, and
// the node's targets (dwmcore's part).
HRESULT CMilWindowContext::GetClientNodeClone(MIL_CHANNEL__ *pChannel, UINT *phNode)
{
    const HMIL_RESOURCE hNodeOld = m_hNode;
    MIL_CHANNEL__ *pOwn = nullptr;
    HMIL_RESOURCE hClone = 0;
    HMIL_RESOURCE hEmptyClip = 0;
    bool fClipChanged = false;

    HRESULT hr = GetChannel(&pOwn);
    if (FAILED(hr))
    {
        TraceHR(hr, 0x10A6);
        goto Restore;
    }

    if (m_hSpriteClip)
    {
        fClipChanged = true;
        hr = CreateEmptyClipRegion(pOwn, &hEmptyClip);
        if (FAILED(hr))
        {
            TraceHR(hr, 0x10B9);
            goto Restore;
        }
        hr = DuceHelper::WindowNode_SetSpriteClip(pOwn, hNodeOld, hEmptyClip, !(m_dwFlags & ClipFromWindow));
        if (FAILED(hr))
        {
            TraceHR(hr, 0x10C3);
            goto Restore;
        }
    }

    hr = DuceHelper::WindowNode_Create(pOwn, nullptr, nullptr, static_cast<MilWindowTargetCachingMode::Enum>(0), &hClone);
    if (FAILED(hr))
    {
        TraceHR(hr, 0x10CA);
        goto Restore;
    }
    m_hNode = hClone;

    for (UINT i = 0; i < m_rgDxChildren.m_cCount; ++i)
    {
        HMIL_RESOURCE hChild = 0;
        hr = static_cast<CMilWindowContext **>(m_rgDxChildren.m_pData)[i]->GetClientNodeClone(pOwn, &hChild);
        if (FAILED(hr))
        {
            TraceHR(hr, 0x10D5);
            goto Restore;
        }
        hr = DuceHelper::Visual_InsertChildAt(pOwn, hClone, hChild, i);
        if (FAILED(hr))
        {
            TraceHR(hr, 0x10DA);
            goto Restore;
        }
        hr = DuceHelper::ReleaseResource(pOwn, hChild);
        if (FAILED(hr))
        {
            TraceHR(hr, 0x10E0);
            goto Restore;
        }
    }
    {
        // PORT10 (D2h): the windows connected under the node, after the DX children, as 10240's clone has them. Its
        // targets come with WindowNode_CopyCompositorOwnedResources: they are dwmcore's (CWindowNode::CopyDCompTargets).
        UINT index = m_rgDxChildren.m_cCount;
        if (g_windowManager.HasDCompConnectionsTo(this))
            hr = CloneConnectedWindows(pOwn, this, hClone, &index);
        if (FAILED(hr))
        {
            TraceHR(hr, 40182);
            goto Restore;
        }
    }

    hr = RefreshNodeProperties(pOwn, false);
    if (FAILED(hr))
    {
        TraceHR(hr, 0x10E7);
        goto Restore;
    }
    {
        RECT rcContent;
        GetContentRect(&rcContent);
        hr = DuceHelper::WindowNode_SetBounds(pOwn, hClone, &m_rcWindow, &m_rcClient, &rcContent);
    }
    if (FAILED(hr))
    {
        TraceHR(hr, 0x10F0);
        goto Restore;
    }
    hr = DuceHelper::WindowNode_CopyCompositorOwnedResources(pOwn, hClone, hNodeOld);
    if (FAILED(hr))
    {
        TraceHR(hr, 0x10F7);
        goto Restore;
    }
    hr = DuceHelper::Visual_SetTransform(pOwn, hClone, m_hDxTransform);
    if (FAILED(hr))
    {
        TraceHR(hr, 0x1100);
        goto Restore;
    }
    {
        // PORT10 (D2h): a connected window's clone at its offset in its ancestor's clone (10240: RefreshChildOffset).
        const CMilWindowManager::DCompWindow *pWindow = g_windowManager.FindDCompWindow(this);
        if (pWindow && pWindow->pAncestor)
        {
            hr = RefreshChildOffset(pOwn, pWindow->pAncestor, false);
            if (FAILED(hr))
            {
                TraceHR(hr, 40183);
                goto Restore;
            }
            if (pWindow->hScale)
            {
                hr = DuceHelper::Visual_SetTransform(pOwn, hClone, pWindow->hScale);
                if (SUCCEEDED(hr))
                    hr = DuceHelper::Visual_SetCompositingMode(pOwn, hClone, static_cast<MilCompositingMode::Enum>(0), true);
            }
            if (SUCCEEDED(hr) && IsLayeredChild())
                hr = DuceHelper::Visual_SetAlpha(pOwn, hClone, GetSourceConstantAlpha() / 255.0);
            if (FAILED(hr))
            {
                TraceHR(hr, 40184);
                goto Restore;
            }
        }
    }
    if (pOwn == pChannel)
    {
        *phNode = hClone;
        hClone = 0;
    }
    else
    {
        hr = MilResource_DuplicateHandle(pOwn, hClone, pChannel, phNode);
        if (FAILED(hr))
        {
            TraceHR(hr, 0x110A);
            goto Restore;
        }
        hr = MilChannel_CommitChannel(pOwn);
        if (FAILED(hr))
            TraceHR(hr, 0x110C);
    }

Restore:
    for (;;)
    {
        m_hNode = hNodeOld;
        m_hSpriteClip = hEmptyClip;
        if (fClipChanged)
            GetDwmRedirectionClient()->ClipChange(this);
        if (!hClone || !pOwn)
            break;
        hr = DuceHelper::ReleaseResource(pOwn, hClone);
        if (SUCCEEDED(hr))
            break;
        TraceHR(hr, 0x1123);
    }
    return hr;
}

// 0x7FF719864A8 CMilWindowContext::GetBlurBehindGeometry
HRESULT CMilWindowContext::GetBlurBehindGeometry(HRGN *phrgn)
{
    *phrgn = m_hrgnBlurBehind;
    return S_OK;
}

// 0x7FF719853BC CMilWindowContext::GetClipGeometry
HRESULT CMilWindowContext::GetClipGeometry(MIL_CHANNEL__ *pChannel, UINT *phGeometry)
{
    HMIL_RESOURCE hDuplicate = 0;
    HRESULT hr = S_OK;
    if (m_hSpriteClip)
    {
        MIL_CHANNEL__ *pOwn = nullptr;
        hr = GetChannel(&pOwn);
        if (FAILED(hr))
            return TraceHR(hr, 0x114F);
        HMIL_RESOURCE h = 0;
        hr = MilResource_DuplicateHandle(pOwn, m_hSpriteClip, pChannel, &h);
        if (FAILED(hr))
            return TraceHR(hr, 0x1156);
        hr = MilChannel_CommitChannel(pOwn);
        if (FAILED(hr))
            return TraceHR(hr, 0x1158);
        hDuplicate = h;
    }
    *phGeometry = hDuplicate;
    return hr;
}

// 0x7FF719858B8 CMilWindowContext::GetGDISurface
HRESULT CMilWindowContext::GetGDISurface(MIL_CHANNEL__ *pChannel, UINT *phSurface)
{
    HMIL_RESOURCE hDuplicate = 0;
    HRESULT hr = S_OK;
    if (m_hGdiSprite)
    {
        MIL_CHANNEL__ *pOwn = nullptr;
        hr = GetChannel(&pOwn);
        if (FAILED(hr))
            return TraceHR(hr, 0x1179);
        HMIL_RESOURCE h = 0;
        hr = MilResource_DuplicateHandle(pOwn, m_hGdiSprite, pChannel, &h);
        if (FAILED(hr))
            return TraceHR(hr, 0x117E);
        hr = MilChannel_CommitChannel(pOwn);
        if (FAILED(hr))
            return TraceHR(hr, 0x1180);
        hDuplicate = h;
    }
    *phSurface = hDuplicate;
    return hr;
}

// 0x7FF71984BB0 CMilWindowContext::GetSourceModifications
// pColorKey is left alone with no colour key.
void CMilWindowContext::GetSourceModifications(MilSourceModification::FlagsEnum *pFlags, DWORD *pColorKey)
{
    *pFlags = MilSourceModification::None;
    if (m_rguCachedAttributes[0] & 1)
    {
        *pFlags = MilSourceModification::ColorKey;
        *pColorKey = m_rguCachedAttributes[2];
    }
    else if (m_dwFlags & IgnoreAlphaChannel)
    {
        *pFlags = MilSourceModification::IgnoreAlpha;
    }
}

// 0x7FF7198CEE4 CMilWindowContext::IsRenderForCapture
bool CMilWindowContext::IsRenderForCapture()
{
    return (m_dwFlags & Win32Window) || !(reinterpret_cast<const BYTE *>(m_rguCachedAttributes)[3] & 1);
}

// 0x7FF7198CED0 CMilWindowContext::GetNeedsContextualizedOpacity
bool CMilWindowContext::GetNeedsContextualizedOpacity()
{
    return (m_dwFlags & NeedsContextualizedOpacity) != 0;
}

// 0x7FF7198CEB8 CMilWindowContext::GetContextualizedOpacity
double CMilWindowContext::GetContextualizedOpacity()
{
    return (m_dwFlags & Win32Window) ? 1.0 : 0.0;
}

// PORT10: not in the original (10240 dwmredir 0x1800062C0 CWindowContext::IsCloaked). The manager keeps the state
// (SetCloaked).
bool CMilWindowContext::IsCloaked()
{
    return g_windowManager.IsCloaked(this);
}

// PORT10: not in the original (10240 dwmredir 0x18000EBB0 CWindowContext::GetAccentPolicy). The manager keeps the policy
// (SetAccentPolicy).
ACCENT_POLICY CMilWindowContext::GetAccentPolicy()
{
    return g_windowManager.GetAccentPolicy(this);
}

// ---- Tree -----------------------------------------------------------------------------------------------------------------------

// 0x7FF71981A78 CMilWindowContext::SetParent
void CMilWindowContext::SetParent(CMilWindowContext *pParent)
{
    m_pParent = pParent;
}

// 0x7FF71981424 CMilWindowContext::FindTopLevelAncestor
// The ancestor whose parent is the desktop, this included. Null when the chain does not reach a desktop.
CMilWindowContext *CMilWindowContext::FindTopLevelAncestor()
{
    CMilWindowContext *pContext = this;
    for (CMilWindowContext *pParent = m_pParent; pParent; pParent = pParent->m_pParent)
    {
        if (pParent->IsDesktop())
            return pContext;
        pContext = pParent;
    }
    return nullptr;
}

// PORT10: not in the original (19041 dwmredir CWindowContext::IsSynchronizedLayoutInProgressOnToplevelAncestor
// 0x1800039D4). While a layout-synchronized window (a UWP frame) is resized, win32k holds its UpdateSprite and the
// application's DirectComposition batch back until both are done, but its child windows' messages come at once. Until the
// UpdateSprite is here, nothing of the window's subtree is placed or clipped anew (UpdateSprite does it then): applied at
// once, the next step's size cut the content still shown. 19041 waits for the next UpdateSprite after its timeout
// (s_qpcSynchronizedLayoutTimeout, half a second); here the wait itself ends with it.
static const DWORD c_msSyncLayoutTimeout = 500;

bool CMilWindowContext::IsSynchronizedLayoutInProgress()
{
    const CMilWindowContext *pTop = FindTopLevelAncestor();
    return pTop && pTop->m_syncLayout == SyncLayoutInProgress &&
        GetTickCount() - pTop->m_dwSyncLayoutStart < c_msSyncLayoutTimeout;
}

// PORT10: not in the original. At the end of a synchronized resize, whether the top-level window already has another
// rectangle than its UpdateSprite's: the next step has begun, and what user32 says of the subtree is that step's. Then the
// messages' rectangles count (19041's dwmredir works from the messages alone). Ask after reading from user32.
bool CMilWindowContext::HasWindowMovedOn()
{
    const CMilWindowContext *pTop = FindTopLevelAncestor();
    if (!pTop || pTop->m_syncLayout != SyncLayoutEnding)
        return false;
    RECT rc;
    return !pTop->ReadWindowRect(&rc) || !EqualRect(&rc, &pTop->m_rcWindow);
}

// 0x7FF71981404 CMilWindowContext::VerifyLinked
BOOL CMilWindowContext::VerifyLinked()
{
    return FindTopLevelAncestor() != nullptr;
}

// PORT10: not in the original (19041 dwmredir's IsChildLayeredWindow 0x18000B6F0). Since Windows 8 a child window can be
// layered, and win32k makes one of a child whose DPI awareness is not its parent's: it has a sprite of its own, and is
// drawn as a part of its ancestor (ValidateDCompChild). Windows 7 links a former top-level window before its sprite goes.
bool CMilWindowContext::IsLayeredChild()
{
    return !Platform::IsWin7() && HasSprite() && (m_dwExStyle & WS_EX_LAYERED) && m_pParent && !m_pParent->IsDesktop();
}

// 0x7FF71982070 CMilWindowContext::InsertChild
// With a sibling: before it if fAtEnd is set, else after it. With none: the end if fAtEnd is set, else the start.
HRESULT CMilWindowContext::InsertChild(CMilWindowContext *pChild, CMilWindowContext *pSibling, int fAtEnd)
{
    UINT index;
    if (pSibling)
    {
        CMilWindowContext **ppChildren = static_cast<CMilWindowContext **>(m_rgChildren.m_pData);
        for (index = 0; index < m_rgChildren.m_cCount; ++index)
        {
            if (pSibling == ppChildren[index])
                break;
        }
        if (index == m_rgChildren.m_cCount)
            return HRESULT_FROM_WIN32(ERROR_INVALID_HANDLE);
        if (!fAtEnd)
            ++index;
    }
    else
    {
        index = fAtEnd ? m_rgChildren.m_cCount : 0;
    }

    HRESULT hr = m_rgChildren.InsertAt(pChild, index);
    if (SUCCEEDED(hr))
    {
        pChild->AddRef();
        pChild->SetParent(this);
    }
    return hr;
}

// 0x7FF71981DF4 CMilWindowContext::RemoveChild
// The child loses its parent and a reference even when the array did not hold it: E_FAIL is all that says so.
HRESULT CMilWindowContext::RemoveChild(CMilWindowContext *pChild)
{
    bool fFound = false;
    CMilWindowContext **ppChildren = static_cast<CMilWindowContext **>(m_rgChildren.m_pData);
    UINT index = 0;
    while (index < m_rgChildren.m_cCount && pChild != ppChildren[index])
        ++index;
    if (index < m_rgChildren.m_cCount)
    {
        for (; index < m_rgChildren.m_cCount - 1; ++index)
            ppChildren[index] = ppChildren[index + 1];
        --m_rgChildren.m_cCount;
        fFound = true;
    }
    pChild->SetParent(nullptr);
    pChild->Release();
    return fFound ? S_OK : E_FAIL;
}

// ---- Node and resources ---------------------------------------------------------------------------------------------------------

// 0x7FF71984F04 CMilWindowContext::EnsureWindowRootNode
HRESULT CMilWindowContext::EnsureWindowRootNode()
{
    if (m_hNode)
        return S_OK;

    MIL_CHANNEL__ *pChannel = nullptr;
    HRESULT hr = GetChannel(&pChannel);
    if (FAILED(hr))
        return TraceHR(hr, 0x186);

    HMIL_RESOURCE hNode = 0;
    const bool fCrossMachine = DuceHelper::IsCrossMachineChannel(pChannel);
    hr = DuceHelper::WindowNode_Create(pChannel, m_hSprite, m_hwnd, static_cast<MilWindowTargetCachingMode::Enum>(fCrossMachine), &hNode);
    if (FAILED(hr))
    {
        TraceHR(hr, 0x19A);
    }
    else
    {
        m_hNode = hNode;
        if (!(m_dwFlags & HasSpriteClip) && (m_dwFlags & Win32Window) && FAILED(hr = RefreshSpriteClip(pChannel)))
        {
            TraceHR(hr, 0x1AA);
        }
        else if (FAILED(hr = RefreshDxClip(pChannel, nullptr)))
        {
            TraceHR(hr, 0x1AD);
        }
        else if (FAILED(hr = RefreshNodeProperties(pChannel, true)))
        {
            TraceHR(hr, 0x1AF);
        }
        else
        {
            hr = MilChannel_CommitChannel(pChannel);
            if (SUCCEEDED(hr))
                return hr;
            TraceHR(hr, 0x1B1);
        }
    }

    if (hNode)
    {
        DuceHelper::ReleaseResource(pChannel, hNode);
        m_hNode = 0;
    }
    return hr;
}

// PORT10: OpenDWM (docs/dcomp-plan.md D2f; 10240 dwmredir CWindowContext::CreateDCompositionHwndTarget 0x180006938, which
// ensures the node first). Placing, ordering and clipping the target are dwmcore's (CWindowNode). udwm learns that the
// window has content beyond its GDI bitmap (HasDXContent). Then, as 10240 ends with ValidateSubtree: a child window's node
// hangs under its visual ancestor's (D2h), and a window below it whose node hung higher hangs under this one now.
HRESULT CMilWindowContext::AttachDCompTarget(bool fTopmost, HANDLE hTarget)
{
    MIL_CHANNEL__ *pChannel = nullptr;
    HRESULT hr = EnsureWindowRootNode();
    if (SUCCEEDED(hr))
        hr = GetChannel(&pChannel);
    if (FAILED(hr))
    {
        if (hTarget)
            CloseHandle(hTarget);
        return TraceHR(hr, 40031);
    }
    hr = DuceHelper::WindowNode_AttachDCompTarget(pChannel, m_hNode, fTopmost, hTarget);
    if (FAILED(hr))
    {
        if (hTarget)
            CloseHandle(hTarget);
        return TraceHR(hr, 40032);
    }
    hr = g_windowManager.SetDCompTarget(this, fTopmost, true);
    if (SUCCEEDED(hr))
        hr = NotifyDXContentChange();
    if (SUCCEEDED(hr))      // the subtree's validation makes the targets' clips too (RefreshDCompTargetClip)
        hr = VerifyLinked() ? DxValidateSubtree(pChannel) : RefreshDCompTargetClip(pChannel);
    if (FAILED(hr))
        TraceHR(hr, 40034);
    hr = MilChannel_CommitChannel(pChannel);
    if (FAILED(hr))
        TraceHR(hr, 40033);
    return hr;
}

// PORT10: not in the original (10240 dwmredir CWindowContext::RefreshHwndTargetClip 0x18000A4B0). The clip of each of
// the window's DirectComposition targets (docs/dcomp-plan.md D2g, SendDCompTargetClip), again. 10240 does it when it makes
// a target, in ValidateSubtree (0x180009500; ours: DxValidateSubtree, and a connected child window's RefreshChildPlacement),
// so also on a show (NotifyShowSprite 0x180007410), a cloak change (SetCloaked 0x1800075B0), and a move or size of a
// window with connected child windows (UpdateSprite 0x1800089A0). Ours also when the window's region or a child node's
// bounds change. As 10240's, not while the top-level window is being destroyed: its hide would empty the clips (its
// visible region is), and the close animation draws what the targets show (udwm's snapshot, CWindowNode::CopyDCompTargets).
HRESULT CMilWindowContext::RefreshDCompTargetClip(MIL_CHANNEL__ *pChannel)
{
    const CMilWindowManager::DCompWindow *pWindow = m_hNode ? g_windowManager.FindDCompWindow(this) : nullptr;
    if (!pWindow || IsDestroyingTopLevelAncestor() || IsSynchronizedLayoutInProgress())
        return S_OK;
    for (UINT bit = 1; bit <= 2; ++bit)
    {
        if (pWindow->targets & bit)
        {
            HRESULT hr = SendDCompTargetClip(pChannel, bit == 2);
            if (FAILED(hr))
                return hr;
        }
    }
    return S_OK;
}

// PORT10: not in the original (10240 dwmredir CWindowContext::CreateHwndTargetClip 0x180009DB0). One target's clip: the
// visible region of the window's client area as win32k computes it (GetWindowRgnEx 0x13: the client area, its visible
// region, not mirrored, in window coordinates; 10240 win32kfull NtUserGetWindowRgnEx 0x1C0058450 hands it to CalcVisRgn),
// without the child windows for the bottom target of a WS_CLIPCHILDREN window (| 4) and without the siblings of a
// WS_CLIPSIBLINGS window (| 8), moved to the client area's origin, where the targets are. When win32k gives none, the
// window's visible region as GetWindowVisibleRegion reads it (screen coordinates); with neither, an empty clip: nothing
// shows. An empty region of a hung window's ghost leaves the clip as it was, as DxCreateClip does.
// Where win32k reports the region (19041, CMilWindowManager::NotifyDCompTargetRgnChange), it is the one reported last:
// 19041's dwmredir (CreateHwndTargetClip 0x180002B60) never asks either. Each question waits for win32k's lock.
HRESULT CMilWindowContext::SendDCompTargetClip(MIL_CHANNEL__ *pChannel, bool fTopmost)
{
    UINT uFlags = 0x13;
    if (!fTopmost && (m_dwStyle & WS_CLIPCHILDREN))
        uFlags |= 4;
    if (m_dwStyle & WS_CLIPSIBLINGS)
        uFlags |= 8;
    HRGN hrgn = CreateRectRgn(0, 0, 0, 0);
    if (!hrgn)
        return TraceHR(E_OUTOFMEMORY, 40071);
    HRESULT hr = S_OK;
    bool fNone = false;
    const HRGN hrgnReported = g_windowManager.FindDCompWindow(this)->rghrgnReported[fTopmost ? 1 : 0];
    if (hrgnReported ? CombineRgn(hrgn, hrgnReported, nullptr, RGN_COPY) != ERROR
                     : GetWindowRgnEx(m_hwnd, hrgn, uFlags) != ERROR)
    {
        OffsetRgn(hrgn, m_rcWindow.left - m_rcClient.left, m_rcWindow.top - m_rcClient.top);
    }
    else
    {
        HRGN hrgnVisible = nullptr;
        hr = GetWindowVisibleRegion(&hrgnVisible);
        if (FAILED(hr))
        {
            DeleteObject(hrgn);
            return TraceHR(hr, 40074);
        }
        if (hrgnVisible)
        {
            DeleteObject(hrgn);
            hrgn = hrgnVisible;
            OffsetRgn(hrgn, -m_rcClient.left, -m_rcClient.top);
        }
        else
        {
            fNone = true;           // hrgn stays empty
        }
    }
    // The region is the next resize step's: the whole client area until that step's own UpdateSprite.
    if (HasWindowMovedOn())
    {
        fNone = false;
        DeleteObject(hrgn);
        hrgn = CreateRectRgn(0, 0, m_rcClient.right - m_rcClient.left, m_rcClient.bottom - m_rcClient.top);
        if (!hrgn)
            return TraceHR(E_OUTOFMEMORY, 40079);
    }

    RECT rcBox;
    CMilWindowContext *pTop = nullptr;
    if (!fNone && GetRgnBox(hrgn, &rcBox) == NULLREGION && (pTop = FindTopLevelAncestor()) != nullptr &&
        GhostWindowFromHungWindow(pTop->m_hwnd))
    {
        DeleteObject(hrgn);
        return S_OK;
    }
    RGNDATA *pData = nullptr;
    hr = HrgnToRgnData(hrgn, &pData);
    if (FAILED(hr))
        TraceHR(hr, 40072);
    else
    {
        const UINT cbData = sizeof(RGNDATAHEADER) + pData->rdh.nCount * sizeof(RECT);
        const RGNDATA *pSend = pData;
        if (g_windowManager.UpdateDCompTargetClipCache(this, fTopmost, &pData, cbData))
        {
            hr = DuceHelper::WindowNode_SetDCompTargetClip(pChannel, m_hNode, fTopmost, pSend);
            if (FAILED(hr))
                TraceHR(hr, 40073);
        }
    }
    DeleteObject(hrgn);
    if (pData)
        FreeHeap(pData);
    return hr;
}

// PORT10: not in the original. The targets' clips on the window's own channel, committed: for a show or a cloak change,
// where 10240 validates the window's subtree (RefreshDCompTargetClip). Nothing for a window without targets.
HRESULT CMilWindowContext::RefreshDCompTargetClipAndCommit()
{
    if (!m_hNode || !g_windowManager.HasDCompTargets(this))
        return S_OK;
    MIL_CHANNEL__ *pChannel = nullptr;
    HRESULT hr = GetChannel(&pChannel);
    if (FAILED(hr))
        return TraceHR(hr, 40075);
    hr = RefreshDCompTargetClip(pChannel);
    if (FAILED(hr))
        TraceHR(hr, 40076);
    hr = MilChannel_CommitChannel(pChannel);
    if (FAILED(hr))
        TraceHR(hr, 40077);
    return hr;
}

HRESULT CMilWindowContext::DetachDCompTarget(bool fTopmost)
{
    if (!m_hNode)
        return S_OK;
    MIL_CHANNEL__ *pChannel = nullptr;
    HRESULT hr = GetChannel(&pChannel);
    if (FAILED(hr))
        return TraceHR(hr, 40041);
    hr = DuceHelper::WindowNode_DetachDCompTarget(pChannel, m_hNode, fTopmost);
    if (FAILED(hr))
        return TraceHR(hr, 40042);
    hr = g_windowManager.SetDCompTarget(this, fTopmost, false);
    // PORT10 (D2h; 10240's DestroyDCompositionHwndTarget 0x180006760): a child window's node that holds nothing more lets
    // go of its ancestor's, and goes.
    if (SUCCEEDED(hr) && !IsChildOfDesktop() && !HasSprite() && !m_hSurface && !(m_dwFlags & (HasDxContent | DxChild)) &&
        !m_rgDxChildren.m_cCount && !g_windowManager.HasDCompTargets(this) && !g_windowManager.HasDCompConnectionsTo(this))
    {
        hr = DisconnectChild(pChannel);
        g_windowManager.ForgetDCompWindow(this);
        if (SUCCEEDED(hr))
            hr = DetachWindowNode();
        if (SUCCEEDED(hr))
            hr = DuceHelper::ReleaseResource(pChannel, m_hNode);
        if (SUCCEEDED(hr))
            m_hNode = 0;
    }
    if (SUCCEEDED(hr))
        hr = NotifyDXContentChange();
    if (FAILED(hr))
        TraceHR(hr, 40044);
    hr = MilChannel_CommitChannel(pChannel);
    if (FAILED(hr))
        TraceHR(hr, 40043);
    return hr;
}

// ---- PORT10: DirectComposition targets on child windows (docs/dcomp-plan.md D2h) --------------------------------------------
//
// 10240's dwmredir hangs a child window's node, which holds the window's targets, under the node of its visual ancestor: the
// nearest window above it that is top-level or has a node of its own (ConnectChild 0x180009C04), at the child window's
// offset. It is Windows 7's DX children (DxConnectChild: under the top-level window's node) made general. Ours does it for
// the windows with targets, and keeps Windows 7's DX children as they were; the connection lives in the window manager's
// side table (CMilWindowManager::DCompWindow), as this class keeps Windows 7's layout.

// 10240 dwmredir CWindowContext::CalcVisualAncestor (0x180009328).
CMilWindowContext *CMilWindowContext::CalcVisualAncestor()
{
    CMilWindowContext *pAncestor = m_pParent;
    while (pAncestor && !pAncestor->IsDesktop() && !pAncestor->IsChildOfDesktop() && !pAncestor->m_hNode)
        pAncestor = pAncestor->m_pParent;
    return pAncestor && !pAncestor->IsDesktop() ? pAncestor : nullptr;
}

// 10240's CWindowContext +0x144, which NotifySubtreeLink (0x180006040) keeps: the connected windows this one stands for
// among its siblings. One when it is connected; with a node and not connected, none (its own hang under it); without a node,
// those below it.
UINT CMilWindowContext::CountConnectedWindows()
{
    if (g_windowManager.IsDCompConnected(this))
        return 1;
    if (m_hNode)
        return 0;
    UINT c = 0;
    for (UINT i = 0; i < m_rgChildren.m_cCount; ++i)
        c += static_cast<CMilWindowContext **>(m_rgChildren.m_pData)[i]->CountConnectedWindows();
    return c;
}

// 10240 dwmredir CWindowContext::ConnectChild (0x180009C04): under the visual ancestor's node, after the connected windows
// below this one. 10240 keeps a window's children bottom to top (its InsertChild 0x18000DA80 reversed Windows 7's order);
// ours keeps Windows 7's, top to bottom: the windows below are those after this one among its siblings, level by level up
// to the ancestor. The index leaves the ancestor's targets out: dwmcore keeps them at the bottom and the top of its children
// (CWindowNode). Then udwm learns that the ancestor's content changed, as Windows 7's DxConnectChild tells it of the
// top-level window's (10240: NotifyChildContentChange on the top-level window).
HRESULT CMilWindowContext::ConnectChild(MIL_CHANNEL__ *pChannel)
{
    CMilWindowContext *pAncestor = m_hNode ? CalcVisualAncestor() : nullptr;
    if (!pAncestor)
        return S_OK;
    HRESULT hr = pAncestor->EnsureWindowRootNode();
    if (FAILED(hr))
        return TraceHR(hr, 40101);

    UINT index = 0;
    for (CMilWindowContext *pChild = this; pChild != pAncestor; pChild = pChild->m_pParent)
    {
        const DynArray<CMilWindowContext *> &siblings = pChild->m_pParent->m_rgChildren;
        CMilWindowContext **ppSiblings = static_cast<CMilWindowContext **>(siblings.m_pData);
        UINT i = 0;
        while (i < siblings.m_cCount && ppSiblings[i] != pChild)
            ++i;
        for (++i; i < siblings.m_cCount; ++i)
            index += ppSiblings[i]->CountConnectedWindows();
    }

    hr = GetDwmRedirectionClient()->ForceDisconnectClientNode(this);
    if (FAILED(hr))
        return TraceHR(hr, 40102);
    hr = DuceHelper::Visual_InsertChildAt(pChannel, pAncestor->m_hNode, m_hNode, index);
    if (FAILED(hr))
        return TraceHR(hr, 40103);
    hr = g_windowManager.SetDCompConnection(this, pAncestor, pAncestor->m_hNode);
    if (FAILED(hr))
        return TraceHR(hr, 40105);
    if (HasSprite())
        g_windowManager.FindDCompWindowMutable(this)->fClientNodeTaken = true;
    // What udwm does for a sprite: the node shows its GDI bitmap, at its opacity.
    if (IsLayeredChild())
    {
        hr = RefreshSpriteClipAndNodeProperties(pChannel);
        if (SUCCEEDED(hr))
            hr = DuceHelper::Visual_SetAlpha(pChannel, m_hNode, GetSourceConstantAlpha() / 255.0);
        if (FAILED(hr))
            return TraceHR(hr, 40106);
    }
    hr = pAncestor->NotifyDXContentChange();
    if (FAILED(hr))
        TraceHR(hr, 40104);
    return hr;
}

// 10240 dwmredir CWindowContext::DisconnectChild (0x180009B34), and udwm learns of it as Windows 7's DxDisconnectChild
// tells it.
HRESULT CMilWindowContext::DisconnectChild(MIL_CHANNEL__ *pChannel)
{
    const CMilWindowManager::DCompWindow *pWindow = g_windowManager.FindDCompWindow(this);
    if (!pWindow || !pWindow->pAncestor)
        return S_OK;
    CMilWindowContext *pAncestor = pWindow->pAncestor;
    HRESULT hr = S_OK;
    if (m_hNode && pWindow->hAncestorNode)
        hr = DuceHelper::Visual_RemoveChild(pChannel, pWindow->hAncestorNode, m_hNode);
    if (FAILED(hr))
        return TraceHR(hr, 40111);
    if (pWindow->hScale)
    {
        if (m_hNode)
            hr = DuceHelper::Visual_SetTransform(pChannel, m_hNode, 0);
        if (SUCCEEDED(hr) && m_hNode)
            hr = DuceHelper::Visual_SetCompositingMode(pChannel, m_hNode,
                                                       GetSpriteCompositingMode(m_uSpriteFlags), false);
        if (SUCCEEDED(hr))
            hr = DuceHelper::ReleaseResource(pChannel, pWindow->hScale);
        if (FAILED(hr))
            return TraceHR(hr, 40113);
        g_windowManager.FindDCompWindowMutable(this)->hScale = 0;
    }
    g_windowManager.SetDCompConnection(this, nullptr, 0);
    hr = pAncestor->NotifyDXContentChange();
    if (FAILED(hr))
        TraceHR(hr, 40112);
    return hr;
}

// 10240 dwmredir CWindowContext::UnlinkSubtree (0x180014674): a window with a node lets go of its ancestor's (its own
// connected windows stay under it); one without, those below it.
HRESULT CMilWindowContext::DisconnectSubtree(MIL_CHANNEL__ *pChannel)
{
    if (m_hNode)
        return DisconnectChild(pChannel);
    for (UINT i = 0; i < m_rgChildren.m_cCount; ++i)
    {
        HRESULT hr = static_cast<CMilWindowContext **>(m_rgChildren.m_pData)[i]->DisconnectSubtree(pChannel);
        if (FAILED(hr))
            return TraceHR(hr, 40121);
    }
    return S_OK;
}

// A point of a window of one DPI in the coordinates of another's, by way of the screen (ScreenToWindowCoordinates).
static void WindowToWindowCoordinates(const WINDOW_DPI &from, const WINDOW_DPI &to, double *px, double *py)
{
    if (!memcmp(&from, &to, sizeof(from)))
        return;
    const POINT origin = {};
    if (from.scale != 0.0)
    {
        const POINT &ptPhysical = from.HasOrigins() ? from.ptPhysical : origin;
        const POINT &ptLogical = from.HasOrigins() ? from.ptLogical : origin;
        *px = (*px - ptLogical.x) * from.scale + ptPhysical.x;
        *py = (*py - ptLogical.y) * from.scale + ptPhysical.y;
    }
    if (to.scale != 0.0)
    {
        const POINT &ptPhysical = to.HasOrigins() ? to.ptPhysical : origin;
        const POINT &ptLogical = to.HasOrigins() ? to.ptLogical : origin;
        *px = (*px - ptPhysical.x) / to.scale + ptLogical.x;
        *py = (*py - ptPhysical.y) / to.scale + ptLogical.y;
    }
}

// PORT10: not in the original (19041's IsChildWindowDpiBoundary 0x180003F90). How many of the ancestor's units one of this
// window's is: another DPI awareness, another scale.
double CMilWindowContext::GetChildScale(const CMilWindowContext *pAncestor) const
{
    const double own = FindDpi().scale;
    const double ancestor = pAncestor->FindDpi().scale;
    return (own != 0.0 ? own : 1.0) / (ancestor != 0.0 ? ancestor : 1.0);
}

// PORT10: not in the original (19041's UpdateChildWindowDpiTransformAndOptions 0x18001402C).
HRESULT CMilWindowContext::RefreshChildScale(MIL_CHANNEL__ *pChannel, const CMilWindowContext *pAncestor)
{
    CMilWindowManager::DCompWindow *pWindow = g_windowManager.FindDCompWindowMutable(this);
    const double scale = GetChildScale(pAncestor);
    if (scale == (pWindow->hScale ? pWindow->scale : 1.0))
        return S_OK;
    HMIL_RESOURCE hScale = 0;
    HRESULT hr = S_OK;
    if (scale != 1.0)
        hr = DuceHelper::CreateScaleTransform(pChannel, scale, &hScale);
    if (FAILED(hr))
        return TraceHR(hr, 40134);
    hr = DuceHelper::Visual_SetTransform(pChannel, m_hNode, hScale);
    if (SUCCEEDED(hr))
        hr = DuceHelper::Visual_SetCompositingMode(pChannel, m_hNode, GetSpriteCompositingMode(m_uSpriteFlags),
                                                   hScale != 0);
    if (FAILED(hr))
    {
        if (hScale)
            DuceHelper::ReleaseResource(pChannel, hScale);
        return TraceHR(hr, 40135);
    }
    const HMIL_RESOURCE hOld = pWindow->hScale;
    pWindow->hScale = hScale;
    pWindow->scale = scale;
    if (hOld)
        hr = DuceHelper::ReleaseResource(pChannel, hOld);
    if (FAILED(hr))
        TraceHR(hr, 40136);
    return hr;
}

// 10240 dwmredir CWindowContext::RefreshChildOffset (0x18000A2EC): the node at the offset of the window's content from its
// ancestor's, the corners read from GetWindowRect as GetChildOffset (0x18000A158) and Windows 7's GetDxOffset read them.
// The window's rectangles, read the same way, are kept for its node's bounds. When user32 is a resize step ahead
// (HasWindowMovedOn), the rectangles are the messages'.
HRESULT CMilWindowContext::RefreshChildOffset(MIL_CHANNEL__ *pChannel, CMilWindowContext *pAncestor, bool fUseCache)
{
    RECT rcWindow = {};
    RECT rcClient = {};
    RECT rcAncestor = {};
    ReadWindowRect(&rcWindow);
    ReadClientRect(&rcClient);
    pAncestor->ReadWindowRect(&rcAncestor);
    if (HasWindowMovedOn())
    {
        rcAncestor = pAncestor->m_rcWindow;
    }
    else
    {
        m_rcWindow = rcWindow;
        m_rcClient = rcClient;
    }
    RECT rcContent;
    GetContentRect(&rcContent);
    MARGINS margins;
    pAncestor->GetClientMargins(&margins);
    double offX = rcContent.left;
    double offY = rcContent.top;
    WindowToWindowCoordinates(FindDpi(), pAncestor->FindDpi(), &offX, &offY);
    offX -= rcAncestor.left + margins.cxLeftWidth;
    offY -= rcAncestor.top + margins.cyTopHeight;
    CMilWindowManager::DCompWindow *pWindow = fUseCache ? g_windowManager.FindDCompWindowMutable(this) : nullptr;
    if (pWindow && pWindow->fHasOffset && pWindow->lastOffsetX == offX && pWindow->lastOffsetY == offY)
        return S_OK;
    HRESULT hr = DuceHelper::Visual_SetOffset(pChannel, m_hNode, offX, offY);
    if (FAILED(hr))
    {
        TraceHR(hr, 40131);
    }
    else if (pWindow)
    {
        pWindow->fHasOffset = true;
        pWindow->lastOffsetX = offX;
        pWindow->lastOffsetY = offY;
    }
    return hr;
}

// The offset, then, as 10240's dwmredir puts the targets at the client area's origin itself (RefreshHwndTargetOffset
// 0x18000A3A8) and our dwmcore places them from the node's bounds (CWindowNode::PlaceDCompTargets), the window's rectangles
// go to its node, and its targets' clip follows them.
HRESULT CMilWindowContext::RefreshChildPlacement(MIL_CHANNEL__ *pChannel, CMilWindowContext *pAncestor)
{
    if (IsSynchronizedLayoutInProgress())
        return S_OK;
    HRESULT hr = RefreshChildOffset(pChannel, pAncestor);
    if (SUCCEEDED(hr))
        hr = RefreshChildScale(pChannel, pAncestor);
    if (FAILED(hr))
        return hr;
    RECT rcContent;
    GetContentRect(&rcContent);
    hr = DuceHelper::WindowNode_SetBounds(pChannel, m_hNode, &m_rcWindow, &m_rcClient, &rcContent);
    if (FAILED(hr))
        return TraceHR(hr, 40132);
    hr = RefreshDCompTargetClip(pChannel);
    if (FAILED(hr))
        TraceHR(hr, 40133);
    return hr;
}

// 10240 dwmredir CWindowContext::ValidateSubtree (0x180009500), its connection and offset, for a window with targets. A
// child window's node hangs under its visual ancestor's, connected again when that changed (another window, or its node
// made anew), and follows its window. A top-level window's node is udwm's; a window no longer linked, or without targets,
// hangs nowhere. A layered child window's hangs the same way, its GDI bitmap with it. A cloaked window's lets go
// (SetCloaked 0x1800075B0, flag 0x400).
HRESULT CMilWindowContext::ValidateDCompChild(MIL_CHANNEL__ *pChannel)
{
    const CMilWindowManager::DCompWindow *pWindow = g_windowManager.FindDCompWindow(this);
    const bool fLayered = IsLayeredChild();
    if (!pWindow && !fLayered)
        return S_OK;
    HRESULT hr = S_OK;
    if (fLayered && (m_dwFlags & DxChild))
    {
        hr = DxDisconnectChild(pChannel);
        if (SUCCEEDED(hr))
            hr = RefreshTransform(pChannel);
        if (FAILED(hr))
            return TraceHR(hr, 40144);
    }
    CMilWindowContext *pAncestor = nullptr;
    if ((fLayered || pWindow->targets) && m_hNode && !IsChildOfDesktop() && !(m_dwFlags & DxChild) &&
        !g_windowManager.IsCloaked(this) && VerifyLinked())
    {
        pAncestor = CalcVisualAncestor();
    }
    if (pWindow && pWindow->pAncestor && (pWindow->pAncestor != pAncestor || pWindow->hAncestorNode != pAncestor->m_hNode))
    {
        hr = DisconnectChild(pChannel);
        if (FAILED(hr))
            return TraceHR(hr, 40141);
    }
    if (!pAncestor)
    {
        // A sprite that is a top-level window's now: udwm shows it, from its node as udwm knows it.
        if (pWindow && pWindow->fClientNodeTaken && IsChildOfDesktop() && HasSprite())
        {
            g_windowManager.FindDCompWindowMutable(this)->fClientNodeTaken = false;
            hr = DuceHelper::Visual_SetOffset(pChannel, m_hNode, 0.0, 0.0);
            if (SUCCEEDED(hr))
                hr = DuceHelper::Visual_SetAlpha(pChannel, m_hNode, 1.0);
            if (SUCCEEDED(hr))
                hr = RefreshSpriteClipAndNodeProperties(pChannel);
            if (SUCCEEDED(hr))
                hr = NotifyDXContentChange();
            if (SUCCEEDED(hr))
                hr = NotifyGDISurfaceChange();
            if (FAILED(hr))
                TraceHR(hr, 40145);
        }
        return hr;
    }
    if (!g_windowManager.IsDCompConnected(this))
    {
        hr = ConnectChild(pChannel);
        if (FAILED(hr))
            return TraceHR(hr, 40142);
    }
    hr = RefreshChildPlacement(pChannel, pAncestor);
    if (FAILED(hr))
        TraceHR(hr, 40143);
    return hr;
}

// 10240 dwmredir CWindowContext::GetClientNodeClone (0x180007D90), its loop over the windows connected under the node: their
// clones go onto hClone from *pIndex on, bottom to top, the order 10240 keeps them in. Ours finds them in z-order: the
// children from the bottom (the last of Windows 7's order), and below a child without a node, its own.
HRESULT CMilWindowContext::CloneConnectedWindows(MIL_CHANNEL__ *pChannel, const CMilWindowContext *pAncestor,
                                                 HMIL_RESOURCE hClone, UINT *pIndex)
{
    for (UINT i = m_rgChildren.m_cCount; i != 0; --i)
    {
        CMilWindowContext *pChild = static_cast<CMilWindowContext **>(m_rgChildren.m_pData)[i - 1];
        const CMilWindowManager::DCompWindow *pWindow = g_windowManager.FindDCompWindow(pChild);
        HRESULT hr = S_OK;
        if (pWindow && pWindow->pAncestor == pAncestor)
        {
            HMIL_RESOURCE hChild = 0;
            hr = pChild->GetClientNodeClone(pChannel, &hChild);
            if (SUCCEEDED(hr))
                hr = DuceHelper::Visual_InsertChildAt(pChannel, hClone, hChild, (*pIndex)++);
            if (hChild)
                DuceHelper::ReleaseResource(pChannel, hChild);
        }
        else if (!pChild->m_hNode)
        {
            hr = pChild->CloneConnectedWindows(pChannel, pAncestor, hClone, pIndex);
        }
        if (FAILED(hr))
            return TraceHR(hr, 40181);
    }
    return S_OK;
}

// 0x7FF719834A0 CMilWindowContext::DetachWindowNode
HRESULT CMilWindowContext::DetachWindowNode()
{
    if (!m_hNode)
        return S_OK;

    MIL_CHANNEL__ *pChannel = nullptr;
    HRESULT hr = GetChannel(&pChannel);
    if (FAILED(hr))
        return TraceHR(hr, 0x1DC);
    hr = DuceHelper::WindowNode_Detach(pChannel, m_hNode);
    if (FAILED(hr))
        return TraceHR(hr, 0x1DD);
    hr = MilChannel_CommitChannel(pChannel);
    if (FAILED(hr))
        TraceHR(hr, 0x1DE);
    return hr;
}

// 0x7FF71982FC0 CMilWindowContext::UpdateSpriteHandle
HRESULT CMilWindowContext::UpdateSpriteHandle(HSPRITE hSprite)
{
    m_dwFlags &= ~WindowContextFlags::HasSprite;
    m_hSprite = hSprite;
    m_dwFlags |= hSprite ? WindowContextFlags::HasSprite : 0;

    if (EtwEnabled(RedirProcessLogicalSurface_GotLogicalSurface))
        Template_xxx(Microsoft_Windows_Dwm_RedirHandle, &RedirProcessLogicalSurface_GotLogicalSurface, reinterpret_cast<ULONGLONG>(m_hSurface),
                     reinterpret_cast<ULONGLONG>(hSprite), reinterpret_cast<ULONGLONG>(m_hwnd));

    if (!m_hNode)
        return S_OK;

    MIL_CHANNEL__ *pChannel = nullptr;
    HRESULT hr = GetChannel(&pChannel);
    if (FAILED(hr))
        return TraceHR(hr, 0x12D);
    hr = DuceHelper::WindowNode_UpdateSpriteHandle(pChannel, m_hNode, m_hSprite);
    if (FAILED(hr))
        TraceHR(hr, 0x130);
    return hr;
}

// 0x7FF71982410 CMilWindowContext::ResetSpriteObjects
// Nothing to do when neither handle is set, which is the only path with no commit after GetChannel.
HRESULT CMilWindowContext::ResetSpriteObjects()
{
    MIL_CHANNEL__ *pChannel = nullptr;
    HRESULT hr = GetChannel(&pChannel);
    if (FAILED(hr))
        return TraceHR(hr, 0x155);

    if (m_hGdiSprite)
    {
        hr = DuceHelper::ReleaseResource(pChannel, m_hGdiSprite);
        if (FAILED(hr))
            return TraceHR(hr, 0x160);
        m_hGdiSprite = 0;
    }
    else if (!m_hSpriteClip)
    {
        return hr;
    }

    if (m_hSpriteClip)
    {
        hr = DuceHelper::ReleaseResource(pChannel, m_hSpriteClip);
        if (FAILED(hr))
            return TraceHR(hr, 0x166);
        m_hSpriteClip = 0;
    }

    hr = RefreshNodeProperties(pChannel, true);
    if (FAILED(hr))
        return TraceHR(hr, 0x16A);
    hr = MilChannel_CommitChannel(pChannel);
    if (FAILED(hr))
        TraceHR(hr, 0x16B);
    return hr;
}

// 0x7FF719835D4 CMilWindowContext::ReleaseResources
// It returns at the first failure, leaking the rest (dwmredir.md section 11, item 7). A transport that is gone counts as success.
HRESULT CMilWindowContext::ReleaseResources()
{
    MIL_CHANNEL__ *pChannel = nullptr;
    HRESULT hr = GetChannel(&pChannel);
    if (FAILED(hr))
    {
        if (hr == c_hrTransportUnavailable)
            return S_OK;
        return TraceHR(hr, 0x104);
    }

    if ((m_dwFlags & DxChild) && FAILED(hr = DxDisconnectChild(pChannel)))
        return TraceHR(hr, 0x9D);

    // PORT10 (D2h; 10240's ReleaseResources 0x18000B130): the node lets go of its ancestor's, and of the child windows'
    // nodes that hang under it, which hang elsewhere when next validated.
    if (FAILED(hr = DisconnectChild(pChannel)))
        return TraceHR(hr, 40151);
    if (m_hNode)
    {
        for (UINT i = 0; i < g_windowManager.GetDCompWindowCount(); ++i)
        {
            const CMilWindowManager::DCompWindow &window = g_windowManager.GetDCompWindow(i);
            if (window.pAncestor == this && window.pContext->m_hNode &&
                FAILED(hr = DuceHelper::Visual_RemoveChild(pChannel, m_hNode, window.pContext->m_hNode)))
            {
                return TraceHR(hr, 40152);
            }
        }
    }
    g_windowManager.ForgetDCompConnectionsTo(this);

    if (m_hNode)
    {
        for (UINT i = 0; i < m_rgDxChildren.m_cCount; ++i)
        {
            CMilWindowContext *pChild = static_cast<CMilWindowContext **>(m_rgDxChildren.m_pData)[i];
            hr = DuceHelper::Visual_RemoveChild(pChannel, m_hNode, pChild->m_hNode);
            if (FAILED(hr))
                return TraceHR(hr, 0xA6);
            pChild->m_dwFlags &= ~DxChild;
            pChild->m_pDxHost = nullptr;
            g_windowManager.ClearDxTransformCache(pChild);
        }
    }
    m_rgDxChildren.m_cCount = 0;
    m_rgDxChildren.ShrinkToSize(sizeof(CMilWindowContext *));

    if (m_hNode)
    {
        hr = DetachWindowNode();
        if (FAILED(hr))
            return TraceHR(hr, 0xB5);
        hr = DuceHelper::ReleaseResource(pChannel, m_hNode);
        if (FAILED(hr))
            return TraceHR(hr, 0xB7);
        m_hNode = 0;
    }

    struct
    {
        HMIL_RESOURCE *phResource;
        UINT line;
    } const rgFirst[] = {{&m_hLogicalSurfaceImage, 0xBD}, {&m_hFlipModelSurface, 0xC3}, {&m_hGdiSprite, 0xC9}, {&m_hDxImage, 0xCF}, {&m_hPreviousDxImage, 0xD5}};
    for (const auto &entry : rgFirst)
    {
        if (*entry.phResource)
        {
            hr = DuceHelper::ReleaseResource(pChannel, *entry.phResource);
            if (FAILED(hr))
                return TraceHR(hr, entry.line);
            *entry.phResource = 0;
        }
    }

    hr = ReleaseOutstandingSharedSurface(pChannel);
    if (FAILED(hr))
        return TraceHR(hr, 0xD9);

    if (m_hrgnBlurBehind)
    {
        DeleteObject(m_hrgnBlurBehind);
        m_hrgnBlurBehind = nullptr;
    }

    struct
    {
        HMIL_RESOURCE *phResource;
        UINT line;
    } const rgSecond[] = {{&m_hSecondResource, 0xDF}, {&m_hSpriteClip, 0xE5}, {&m_hDxClip, 0xEB}, {&m_hDxTransform, 0xF1}};
    for (const auto &entry : rgSecond)
    {
        if (*entry.phResource)
        {
            hr = DuceHelper::ReleaseResource(pChannel, *entry.phResource);
            if (FAILED(hr))
                return TraceHR(hr, entry.line);
            *entry.phResource = 0;
        }
    }
    g_windowManager.ClearDxClipCache(this);
    g_windowManager.ClearDxTransformCache(this);

    hr = DestroySharedHandleManager(pChannel);
    if (FAILED(hr))
        return TraceHR(hr, 0xF5);

    if (m_fPlayingVideo)
        m_pManager->PlayingVideo(false);

    hr = MilChannel_CommitChannel(pChannel);
    if (FAILED(hr))
        TraceHR(hr, 0xFC);
    return hr;
}

// 0x7FF71981D3C CMilWindowContext::ReleaseOutstandingSharedSurface
HRESULT CMilWindowContext::ReleaseOutstandingSharedSurface(MIL_CHANNEL__ *pChannel)
{
    if (m_hOutstandingSurface)
    {
        HRESULT hr = DuceHelper::ReleaseResource(pChannel, m_hOutstandingSurface);
        if (FAILED(hr))
            return TraceHR(hr, 0x16C0);
    }
    m_hOutstandingSurface = 0;
    m_dwOutstandingThread = 0;
    return S_OK;
}

// 0x7FF7198374C CMilWindowContext::DestroySharedHandleManager
// With no channel given it fetches one, and then commits; the commit's result replaces any earlier failure. A failure keeps the recreate
// flag.
HRESULT CMilWindowContext::DestroySharedHandleManager(MIL_CHANNEL__ *pChannelIn)
{
    HRESULT hr = S_OK;
    MIL_CHANNEL__ *pChannel = pChannelIn;
    if (!m_pSharedHandleManager)
    {
        m_fRecreateManager = false;
    }
    else if (!pChannel && FAILED(hr = GetChannel(&pChannel)))
    {
        TraceHR(hr, 0x165A);
    }
    else if (FAILED(hr = ReleaseOutstandingSharedSurface(pChannel)))
    {
        TraceHR(hr, 0x165D);
    }
    else
    {
        // BUG FIX (dwmredir.md section 11, item 13): Destroy frees the manager whatever its releases return, and the original keeps the
        // pointer when the second release fails, to use and free it again later.
        hr = m_pSharedHandleManager->Destroy(pChannel);
        m_pSharedHandleManager = nullptr;
        if (FAILED(hr))
            TraceHR(hr, 0x165E);
        else
            m_fRecreateManager = false;
    }

    if (pChannel && !pChannelIn)
    {
        // BUG FIX (dwmredir.md section 11, item 10): the original repeats a failed commit until it succeeds. dwmcore's fails only with a
        // broken channel, so that hangs the port thread.
        hr = MilChannel_CommitChannel(pChannel);
        if (FAILED(hr))
            TraceHR(hr, 0x1666);
    }
    return hr;
}

// 0x7FF71984CB0 CMilWindowContext::HasDxClip
BOOL CMilWindowContext::HasDxClip()
{
    return ((m_dwFlags & FlipModelSurface) || (m_dwFlags & LogicalSurface) || m_uDxClipMode == 1) && m_hDxClip;
}

// 0x7FF719848B0 CMilWindowContext::RefreshNodeProperties
// The reconciliation point (dwmredir.md section 7). fImages says whether the images are to be set too, not only the clips.
HRESULT CMilWindowContext::RefreshNodeProperties(MIL_CHANNEL__ *pChannel, bool fImages)
{
    if (!m_hNode)
        return S_OK;

    HRESULT hr = S_OK;
    if (m_hDxImage || m_hGdiSprite || HasDxClip())
    {
        if (fImages)
        {
            hr = SetGDISpriteImage(pChannel, false, false);
            if (FAILED(hr))
                return TraceHR(hr, 0x6A2);

            HMIL_RESOURCE hImage = m_hDxImage;
            if ((m_dwFlags & HasDxContent) && m_hPreviousDxImage && m_hPreviousDxImage != hImage)
                hImage = m_hPreviousDxImage;
            hr = DuceHelper::WindowNode_SetDxImage(pChannel, m_hNode, hImage);
            if (FAILED(hr))
                return TraceHR(hr, 0x6B8);
        }
        hr = DuceHelper::WindowNode_SetDxClip(pChannel, m_hNode, m_hDxClip);
        if (FAILED(hr))
            return TraceHR(hr, 0x6BD);
    }

    if (fImages && m_hLogicalSurfaceImage)
    {
        hr = DuceHelper::WindowNode_SetLogicalSurfaceImage(pChannel, m_hNode, m_hLogicalSurfaceImage);
        if (FAILED(hr))
            return TraceHR(hr, 0x6CA);
    }

    MARGINS margins;
    if (!m_fBlurBehind)
        GetClientGlassMargins(&margins);
    hr = DuceHelper::WindowNode_SetAlphaMargins(pChannel, m_hNode, m_fBlurBehind ? nullptr : &margins);
    if (FAILED(hr))
        return TraceHR(hr, 0x6D9);

    hr = DuceHelper::WindowNode_SetSpriteClip(pChannel, m_hNode, m_hSpriteClip, !(m_dwFlags & ClipFromWindow));
    if (FAILED(hr))
        return TraceHR(hr, 0x6E1);

    MILCMD_WINDOWNODE_SETSOURCEMODIFICATIONS command = {};
    command.type = MilCmdWindowNodeSetSourceModifications;
    command.handle = m_hNode;
    MilSourceModification::FlagsEnum flags;
    DWORD dwColorKey = 0;
    GetSourceModifications(&flags, &dwColorKey);
    command.flags = flags;
    command.colorKeyMin = dwColorKey & 0xFFFFFF;
    command.colorKeyMax = dwColorKey | 0xFF000000;
    hr = MilResource_SendCommand(&command, sizeof(command), pChannel);
    if (FAILED(hr))
        TraceHR(hr, 0x6EE);
    return hr;
}

// ---- Geometry -------------------------------------------------------------------------------------------------------------------

// 0x7FF71981C1C CMilWindowContext::UpdateClientRect
// The client rectangle is what is given, clipped to the window. Null reclips the one there is. True if it changed.
bool CMilWindowContext::UpdateClientRect(const RECT *prc)
{
    const RECT rcOld = m_rcClient;
    const RECT *prcNew = prc ? prc : &rcOld;
    m_rcClient.left = prcNew->left > m_rcWindow.left ? prcNew->left : m_rcWindow.left;
    m_rcClient.right = prcNew->right < m_rcWindow.right ? prcNew->right : m_rcWindow.right;
    m_rcClient.top = prcNew->top > m_rcWindow.top ? prcNew->top : m_rcWindow.top;
    m_rcClient.bottom = prcNew->bottom < m_rcWindow.bottom ? prcNew->bottom : m_rcWindow.bottom;
    return !EqualRect(&rcOld, &m_rcClient);
}

// 0x7FF71981954 CMilWindowContext::UpdateContentMargins
HRESULT CMilWindowContext::UpdateContentMargins(const MARGINS &margins, int iBorderThickness, bool *pfChanged)
{
    if (m_marginsContent.cxLeftWidth == margins.cxLeftWidth && m_marginsContent.cxRightWidth == margins.cxRightWidth &&
        m_marginsContent.cyTopHeight == margins.cyTopHeight && m_marginsContent.cyBottomHeight == margins.cyBottomHeight &&
        m_iBorderThickness == iBorderThickness)
    {
        if (pfChanged)
            *pfChanged = false;
        return S_OK;
    }
    if (pfChanged)
        *pfChanged = true;

    m_iBorderThickness = iBorderThickness;
    m_marginsContent = margins;
    HRESULT hr = NotifyClientRectChange();
    if (FAILED(hr))
        return TraceHR(hr, 0x1462);
    if (m_compositionInfo.dwFlags & CompositionInfoFlags::AllowNCPaint)
    {
        hr = NotifyClientGlassChange();
        if (FAILED(hr))
            TraceHR(hr, 0x146B);
    }
    return hr;
}

// 0x7FF71982948 CMilWindowContext::UpdateSurfaceOffsets
// The result of the commit at the end replaces any earlier failure.
// BUG FIX (dwmredir.md section 11, item 10): the original repeats a failed commit until it succeeds, as DestroySharedHandleManager's.
HRESULT CMilWindowContext::UpdateSurfaceOffsets()
{
    if (IsSynchronizedLayoutInProgress())       // PORT10: as 19041's (0x180007190)
        return S_OK;
    HRESULT hr = S_OK;
    MIL_CHANNEL__ *pChannel = nullptr;
    MARGINS margins;
    GetClientMargins(&margins);

    do
    {
        if (m_dwFlags & WindowContextFlags::HasSprite)
        {
            hr = NotifyMoveSize();
            if (FAILED(hr))
                return TraceHR(hr, 0xFFC);
        }
        else if (m_hNode)
        {
            hr = GetChannel(&pChannel);
            if (FAILED(hr))
            {
                TraceHR(hr, 0x1000);
                break;
            }
            RECT rcContent;
            GetContentRect(&rcContent);
            hr = DuceHelper::WindowNode_SetBounds(pChannel, m_hNode, &m_rcWindow, &m_rcClient, &rcContent);
            if (SUCCEEDED(hr))
                hr = RefreshDCompTargetClip(pChannel);  // PORT10: the client area's origin moved (nothing on Windows 7)
        }

        if ((m_dwFlags & HasDxContent) && m_hPreviousDxImage && m_hPreviousDxImage != m_hDxImage)
        {
            hr = GetChannel(&pChannel);
            if (FAILED(hr))
            {
                TraceHR(hr, 0x1015);
                break;
            }
            hr = DuceHelper::WindowRedirection_FlipChain_UpdateMargins(pChannel, m_hPreviousDxImage, margins);
            if (FAILED(hr))
            {
                TraceHR(hr, 0x1019);
                break;
            }
        }

        if (m_hGdiSprite)
        {
            hr = GetChannel(&pChannel);
            if (FAILED(hr))
            {
                TraceHR(hr, 0x101E);
                break;
            }
            hr = DuceHelper::WindowRedirection_GdiSpriteBitmap_UpdateMargins(pChannel, m_hGdiSprite, margins);
            if (FAILED(hr))
            {
                TraceHR(hr, 0x1022);
                break;
            }
        }

        if (m_hLogicalSurfaceImage)
        {
            hr = GetChannel(&pChannel);
            if (FAILED(hr))
            {
                TraceHR(hr, 0x1027);
                break;
            }
            hr = DuceHelper::WindowRedirection_GdiSpriteBitmap_UpdateMargins(pChannel, m_hLogicalSurfaceImage, margins);
            if (FAILED(hr))
            {
                TraceHR(hr, 0x102B);
                break;
            }
        }

        if (m_hDxImage)
        {
            hr = GetChannel(&pChannel);
            if (FAILED(hr))
            {
                TraceHR(hr, 0x1030);
                break;
            }
            hr = DuceHelper::WindowRedirection_FlipChain_UpdateMargins(pChannel, m_hDxImage, margins);
            if (FAILED(hr))
            {
                TraceHR(hr, 0x1034);
                break;
            }
        }

        if (m_hGdiSprite || m_hDxImage)
        {
            hr = RefreshNodeProperties(pChannel, true);
            if (FAILED(hr))
                TraceHR(hr, 0x103A);
        }
    } while (false);

    if (pChannel)
    {
        hr = MilChannel_CommitChannel(pChannel);
        if (FAILED(hr))
            TraceHR(hr, 0x1040);
    }
    return hr;
}

// ---- Style and non-client rendering ---------------------------------------------------------------------------------------------

// Inlined in NotifyCreateWindow, OnStyleChanged, SetNcRenderingPolicy and UpdateSprite.
bool CMilWindowContext::UsesNcFrameByDefault() const
{
    return (m_dwStyle & WS_CAPTION) == WS_CAPTION || (m_dwStyle & WS_THICKFRAME);
}

bool CMilWindowContext::ComputeNcRendering() const
{
    if (!(m_uSpriteFlags & 2) && (m_dwFlags & WindowContextFlags::HasSprite))
        return false;
    if (!IsChildOfDesktop())
        return false;
    if (m_compositionInfo.dwFlags & CompositionInfoFlags::NcRenderingExiled)
        return false;
    if (m_compositionInfo.ncRenderingPolicy == DWMNCRP_DISABLED)
        return false;
    return m_compositionInfo.ncRenderingPolicy == DWMNCRP_ENABLED || (m_dwFlags & NcStyle);
}

// 0x7FF719827E0 CMilWindowContext::NotifyCreateWindow
HRESULT CMilWindowContext::NotifyCreateWindow()
{
    // PORT10: 10240's GetWindowCompositionInfo writes 40 bytes into this 24-byte field, and says whether the window is
    // cloaked and gives its accent policy (platform/Os.h): the state a window has before its first cloak or accent message,
    // and after a DWM restart. The client reads both when it learns of the window. Before any sprite, so the surface's
    // pixel format and alpha rule (HasAccent) see the accent.
    bool fCloaked = false;
    ACCENT_POLICY accent = {};
    if (Os::GetWindowCompositionInfoWin7(m_hwnd, &m_compositionInfo, &fCloaked, &accent) && fCloaked)
        g_windowManager.SetCloaked(this, true);
    g_windowManager.SetAccentPolicy(this, accent);  // all zero (none) unless the build gave one (Os.h)
    // PROTOCOL 1.2: and our dwmapi's Flip3D policy, which the window may have had since before this DWM started.
    m_flip3dPolicyProperty = ReadFlip3DPolicyProperty(m_hwnd);
    m_dwFlags &= ~NcStyle;
    m_dwFlags |= UsesNcFrameByDefault() ? NcStyle : 0;
    m_dwFlags = (m_dwFlags & ~NcRendering) | (ComputeNcRendering() ? NcRendering : 0);
    if (m_dwFlags & WindowContextFlags::HasSprite)
    {
        HRESULT hr = GetDwmRedirectionClient()->CreateWindow(this);
        if (FAILED(hr))
            TraceHR(hr, 0x11B9);
        return hr;
    }
    return S_OK;
}

// 0x7FF71985658 CMilWindowContext::NotifyCreateSprite
HRESULT CMilWindowContext::NotifyCreateSprite()
{
    HRESULT hr = GetDwmRedirectionClient()->CreateSprite(this);
    if (FAILED(hr))
        return TraceHR(hr, 0x11CA);
    hr = OnStyleChanged();
    if (FAILED(hr))
        return TraceHR(hr, 0x11CB);
    hr = NotifyClientRectChange();
    if (FAILED(hr))
        return TraceHR(hr, 0x11CC);
    if (m_uSpriteFlags & 0x80)
    {
        hr = NotifyProtectionChange(true);
        if (FAILED(hr))
            TraceHR(hr, 0x11D1);
    }
    return hr;
}

// 0x7FF71981540 CMilWindowContext::NotifyStyleChange
HRESULT CMilWindowContext::NotifyStyleChange(int nIndex, DWORD dwValue)
{
    HRESULT hr;
    switch (nIndex)
    {
    case GWL_STYLE:
        if ((dwValue ^ m_dwStyle) & WS_MINIMIZE)
        {
            hr = SetForceIconicRepresentationInternal();
            if (FAILED(hr))
                return TraceHR(hr, 5089);
        }
        m_dwStyle = dwValue;
        break;
    case GWL_EXSTYLE:
        m_dwExStyle = dwValue;
        break;
    case c_gwlExStyle2:
        m_dwExStyle2 = dwValue;
        break;
    case GCL_STYLE:
        m_dwClassStyle = dwValue;
        hr = GetDwmRedirectionClient()->StyleChange(this);
        if (FAILED(hr))
            TraceHR(hr, 5109);
        return hr;
    default:
        return TraceHR(E_INVALIDARG, 0x13FA);
    }

    hr = OnStyleChanged();
    if (FAILED(hr))
        TraceHR(hr, 5103);
    return hr;
}

// 0x7FF7198159C CMilWindowContext::OnStyleChanged
HRESULT CMilWindowContext::OnStyleChanged()
{
    const bool fNcStyle = UsesNcFrameByDefault();
    HRESULT hr;
    if (fNcStyle != ((m_dwFlags & NcStyle) != 0))
    {
        m_dwFlags = (m_dwFlags & ~NcStyle) | (fNcStyle ? NcStyle : 0);
        if (m_compositionInfo.ncRenderingPolicy == DWMNCRP_USEWINDOWSTYLE)
        {
            hr = EnableNcRendering(ComputeNcRendering(), false);
            if (FAILED(hr))
                return TraceHR(hr, 0x13B3);
        }
    }

    hr = GetDwmRedirectionClient()->StyleChange(this);
    if (FAILED(hr))
        TraceHR(hr, 0x13B7);
    return hr;
}

// 0x7FF71982018 CMilWindowContext::EnableNcRendering
// WM_DWMNCRENDERINGCHANGED goes to the window after the change.
HRESULT CMilWindowContext::EnableNcRendering(bool fEnable, bool fNotifyStyle)
{
    if (((m_dwFlags & NcRendering) != 0) == fEnable)
        return S_OK;

    m_dwFlags = (m_dwFlags & ~NcRendering) | (fEnable ? NcRendering : 0);
    HRESULT hr = NotifyClientRectChange();
    if (FAILED(hr))
        return TraceHR(hr, 0x11EC);

    PostNcRenderingChanged(fEnable);
    if (fNotifyStyle)
    {
        hr = OnStyleChanged();
        if (FAILED(hr))
            TraceHR(hr, 0x11F4);
    }
    return hr;
}

// Inlined in EnableNcRendering.
void CMilWindowContext::PostNcRenderingChanged(bool fEnable)
{
    m_dwFlags |= NcRenderingTold;
    PostMessageW(m_hwnd, WM_DWMNCRENDERINGCHANGED, fEnable, 0);
}

// 0x7FF719821F8 CMilWindowContext::UpdateNcRenderingState
HRESULT CMilWindowContext::UpdateNcRenderingState()
{
    return EnableNcRendering(IsNCRenderingEnabled(m_hwnd), true);
}

// ---- Notifications --------------------------------------------------------------------------------------------------------------

// 0x7FF71983980 CMilWindowContext::NotifyDestroy
HRESULT CMilWindowContext::NotifyDestroy()
{
    HRESULT hr = GetDwmRedirectionClient()->DestroySprite(this);
    if (FAILED(hr))
        TraceHR(hr, 0x1441);
    return hr;
}

// 0x7FF71982F20 CMilWindowContext::NotifyShow
HRESULT CMilWindowContext::NotifyShow()
{
    HRESULT hr = GetDwmRedirectionClient()->ShowHide(this);
    // PORT10: the targets' clips follow the window's visible region (10240's NotifyShowSprite 0x180007410 validates the
    // window's subtree). Nothing on Windows 7.
    if (SUCCEEDED(hr))
        hr = RefreshDCompTargetClipAndCommit();
    return hr;
}

// 0x7FF71982AF0 CMilWindowContext::NotifyMoveSize
HRESULT CMilWindowContext::NotifyMoveSize()
{
    HRESULT hr = GetDwmRedirectionClient()->MoveSize(this);
    if (FAILED(hr))
        TraceHR(hr, 0x141F);
    return hr;
}

// 0x7FF71982AA0 CMilWindowContext::NotifyClientRectChange
HRESULT CMilWindowContext::NotifyClientRectChange()
{
    HRESULT hr = GetDwmRedirectionClient()->ClientMarginsChange(this);
    if (FAILED(hr))
        return TraceHR(hr, 0x147D);
    hr = UpdateSurfaceOffsets();
    if (FAILED(hr))
        TraceHR(hr, 0x147E);
    return hr;
}

// 0x7FF71987998 CMilWindowContext::NotifyClientGlassChange
HRESULT CMilWindowContext::NotifyClientGlassChange()
{
    HRESULT hr = GetDwmRedirectionClient()->ClientGlassChange(this);
    if (FAILED(hr))
        TraceHR(hr, 0x1513);
    return hr;
}

// PORT10: not in the original. The top-most layered child window under this one, as win32k finds it (19041 win32kfull
// GetNextLayeredWindowSubtree 0x1C00D1340).
CMilWindowContext *CMilWindowContext::FindTopLayeredChild()
{
    CMilWindowContext **ppChildren = static_cast<CMilWindowContext **>(m_rgChildren.m_pData);
    for (UINT i = 0; i < m_rgChildren.m_cCount; ++i)
    {
        if (CMilWindowContext *pChild = ppChildren[i]->FindTopLayeredChild())
            return pChild;
        if (ppChildren[i]->IsLayeredChild())
            return ppChildren[i];
    }
    return nullptr;
}

// PORT10: not in the original (19041 dwmredir's NotifyZorder 0x180004160, 10240's 0x1800070A0). win32k can name a layered
// child window as the one below, also a child of a window without a sprite (Firefox's compositor window in a hidden popup).
// win32k sends no z-order for such a child when the hidden window moves, so the client has it at an old place: the one below
// is then the next window that has a sprite. A child of a window with a sprite moves with it, and stays the one below.
CMilWindowContext *CMilWindowContext::GetZorderNeighbour(CMilWindowContext *pInsertAfter)
{
    if (!pInsertAfter || !pInsertAfter->IsLayeredChild() || IsLayeredChild())
        return pInsertAfter;
    CMilWindowContext *pTop = pInsertAfter->FindTopLevelAncestor();
    if (!pTop || pTop->HasSprite())
        return pInsertAfter;
    const CMilWindowContext *pDesktop = pTop->m_pParent;
    CMilWindowContext **ppWindows = static_cast<CMilWindowContext **>(pDesktop->m_rgChildren.m_pData);
    bool fBelow = false;
    for (UINT i = 0; i < pDesktop->m_rgChildren.m_cCount; ++i)      // top to bottom
    {
        CMilWindowContext *pWindow = ppWindows[i];
        if (fBelow && pWindow != this && pWindow->HasSprite())
        {
            CMilWindowContext *pChild = pWindow->FindTopLayeredChild();
            return pChild ? pChild : pWindow;
        }
        if (pWindow == pTop)
            fBelow = true;
    }
    return nullptr;
}

// 0x7FF7198337C CMilWindowContext::NotifyZorder
HRESULT CMilWindowContext::NotifyZorder(CMilWindowContext *pInsertAfter)
{
    pInsertAfter = GetZorderNeighbour(pInsertAfter);    // PORT10
    HRESULT hr = GetDwmRedirectionClient()->ZOrder(this, pInsertAfter);
    if (FAILED(hr))
        TraceHR(hr, 0x1431);
    return hr;
}

// 0x7FF71983458 CMilWindowContext::NotifyActivationChange
HRESULT CMilWindowContext::NotifyActivationChange(int fActive)
{
    m_dwFlags &= ~Foreground;
    m_dwFlags |= fActive ? Foreground : 0;
    HRESULT hr = GetDwmRedirectionClient()->ActivationChange(this);
    if (FAILED(hr))
        TraceHR(hr, 0x140F);
    return hr;
}

// 0x7FF719843B8 CMilWindowContext::NotifyAlphaChange
HRESULT CMilWindowContext::NotifyAlphaChange()
{
    HRESULT hr = GetDwmRedirectionClient()->AlphaChange(this);
    if (FAILED(hr))
        TraceHR(hr, 0x1523);
    // PORT10: a layered child window's node is not udwm's (19041's NotifyAlphaChange 0x180009BA8). UpdateSprite commits.
    MIL_CHANNEL__ *pChannel = nullptr;
    if (SUCCEEDED(hr) && IsLayeredChild() && g_windowManager.IsDCompConnected(this) && SUCCEEDED(hr = GetChannel(&pChannel)))
    {
        hr = DuceHelper::Visual_SetAlpha(pChannel, m_hNode, GetSourceConstantAlpha() / 255.0);
        if (FAILED(hr))
            TraceHR(hr, 40107);
    }
    return hr;
}

// 0x7FF71988340 CMilWindowContext::NotifyDXContentChange
HRESULT CMilWindowContext::NotifyDXContentChange()
{
    HRESULT hr = GetDwmRedirectionClient()->DXContentChange(this);
    if (FAILED(hr))
        TraceHR(hr, 0x1573);
    return hr;
}

// 0x7FF71985954 CMilWindowContext::NotifyGDISurfaceChange
HRESULT CMilWindowContext::NotifyGDISurfaceChange()
{
    HRESULT hr = GetDwmRedirectionClient()->GDISurfaceChange(this);
    if (FAILED(hr))
        TraceHR(hr, 0x15BC);
    return hr;
}

// 0x7FF7198CF10 CMilWindowContext::NotifyParametrizedRendering
HRESULT CMilWindowContext::NotifyParametrizedRendering()
{
    HRESULT hr = GetDwmRedirectionClient()->ParametrizedRenderingChange(this);
    if (FAILED(hr))
        TraceHR(hr, 0x1706);
    return hr;
}

// 0x7FF71993690 CMilWindowContext::NotifyProtectionChange
HRESULT CMilWindowContext::NotifyProtectionChange(bool fProtected)
{
    MIL_CHANNEL__ *pChannel = nullptr;
    HRESULT hr = GetChannel(&pChannel);
    if (FAILED(hr))
        return TraceHR(hr, 0x1535);
    hr = DuceHelper::WindowNode_ProtectContent(pChannel, m_hNode, fProtected);
    if (FAILED(hr))
        return TraceHR(hr, 0x1538);
    hr = GetDwmRedirectionClient()->ContentProtectionChange(this);
    if (FAILED(hr))
        TraceHR(hr, 0x153A);
    return hr;
}

// 0x7FF71993220 CMilWindowContext::NotifyGhostChange
// The ghost (this) takes the frame extension and blur behind of the hung window it stands for. The region is copied, as each
// context owns its own.
HRESULT CMilWindowContext::NotifyGhostChange(CMilWindowContext *pSource)
{
    HRESULT hr = GetDwmRedirectionClient()->GhostChange(this);
    if (FAILED(hr))
        return TraceHR(hr, 3680);

    hr = WinUpdateExtendFrameIntoClientAreaRequest(pSource->m_marginsGlass);
    if (FAILED(hr))
        return TraceHR(hr, 3683);

    if (pSource->m_fBlurBehind)
    {
        DWM_BLURBEHIND blurBehind = {};
        blurBehind.dwFlags = DWM_BB_ENABLE;
        blurBehind.fEnable = TRUE;
        if (pSource->m_hrgnBlurBehind)
        {
            blurBehind.hRgnBlur = CreateRectRgn(0, 0, 0, 0);
            SetLastError(0);
            if (!CombineRgn(blurBehind.hRgnBlur, pSource->m_hrgnBlurBehind, pSource->m_hrgnBlurBehind, RGN_COPY))
                return TraceHR(HrFromLastError(), 3699);
            blurBehind.dwFlags |= DWM_BB_BLURREGION;
        }
        hr = WinUpdateBlurBehindWindowRequest(&blurBehind);
        if (FAILED(hr))
            TraceHR(hr, 3703);
    }
    return hr;
}

// ---- Attributes -----------------------------------------------------------------------------------------------------------------

// 0x7FF719846AC CMilWindowContext::SetWindowAttribute
// The attribute at +0x10, its size at +0x14, its value at +0x18. A size that is not 4 is ERROR_BAD_LENGTH with no trace.
HRESULT CMilWindowContext::SetWindowAttribute(const MILCMD_DWM_WINDOWATTRIBUTE *pCommand)
{
    const UINT *pu = reinterpret_cast<const UINT *>(pCommand);
    const UINT uAttribute = pu[4];
    const bool fKnown = uAttribute == 2 || uAttribute == 3 || uAttribute == 4 || uAttribute == 6 || uAttribute == 7 || uAttribute == 8 ||
                        uAttribute == 10 || uAttribute == 12 || (uAttribute >= 14 && uAttribute <= 17) ||
                        uAttribute == c_uOpenDwmAttributeCloaked || uAttribute == c_uOpenDwmAttributeAccentPolicy;   // PORT10
    if (!fKnown)
        return TraceAttribute(E_NOTIMPL, 4707);
    // PORT10: the accent policy is 16 bytes, as 10240 takes it (CWindowContext::SetWindowAttribute 0x1800077F0).
    if (pu[5] != (uAttribute == c_uOpenDwmAttributeAccentPolicy ? sizeof(ACCENT_POLICY) : 4))
        return HRESULT_FROM_WIN32(ERROR_BAD_LENGTH);

    const UINT uValue = pu[6];
    const bool f = uValue != 0;
    HRESULT hr;
    UINT line;
    switch (uAttribute)
    {
    case 2:
        hr = SetNcRenderingPolicy(uValue);
        line = 4632;
        break;
    case 3:
        hr = SetTransitionsForceDisabled(f);
        line = 4667;
        break;
    case 4:
        hr = SetAllowNCPaint(f);
        line = 4639;
        break;
    case 6:
        hr = SetNonClientRTLLayout(f);
        line = 4646;
        break;
    case 7:
        hr = SetForceIconicRepresentation(f);
        line = 4660;
        break;
    case 8:
        hr = SetFlip3DPolicy(static_cast<FLIP3DRENDERPOLICY>(uValue));
        line = 4653;
        break;
    case 10:
        hr = SetHasIconicBitmap(f);
        line = 4674;
        break;
    case 12:
        hr = SetNcRenderingExiled(f);
        line = 4625;
        break;
    case 14:
        hr = SetExcludedFromLivePreview(f);
        line = 4681;
        break;
    case 15:
        hr = SetVideoOverlayActive(f);
        line = 4688;
        break;
    case 16:
        hr = SetForceActiveWindowAppearance(f);
        line = 4695;
        break;
    case c_uOpenDwmAttributeCloaked:    // PORT10: not in the original (the line is ours too)
        hr = SetCloaked(f);
        line = 4710;
        break;
    case c_uOpenDwmAttributeAccentPolicy:   // PORT10: not in the original (the line is ours too)
        hr = SetAccentPolicy(*reinterpret_cast<const ACCENT_POLICY *>(pu + 6));
        line = 4711;
        break;
    default:
        hr = SetDisallowPeek(f);
        line = 4702;
        break;
    }
    if (FAILED(hr))
        TraceAttribute(hr, line);
    return hr;
}

// PORT10: not in the original (10240 dwmredir 0x1800075B0 CWindowContext::SetCloaked). A change goes to the client
// (CloakChange), which keeps a shown, cloaked window's visual where it is, hidden. The manager keeps the state: the
// context has the original's size and no byte to spare. A child window's node leaves its ancestor's, or comes back.
HRESULT CMilWindowContext::SetCloaked(bool f)
{
    if (g_windowManager.IsCloaked(this) == f)
        return S_OK;
    HRESULT hr = g_windowManager.SetCloaked(this, f);
    if (FAILED(hr))
        return hr;
    hr = GetDwmRedirectionClient()->CloakChange(this);
    if (FAILED(hr))
        return TraceHR(hr, 0x15A8);
    if (g_windowManager.FindDCompWindow(this) || IsLayeredChild())
        return DxValidate();
    return RefreshDCompTargetClipAndCommit();
}

// PORT10: not in the original (10240 dwmredir 0x180007748 CWindowContext::SetAccentPolicy). A change of the first 12 bytes
// (an animation id alone is none, and is not kept, as on 10240) goes to the client (AccentPolicyChange), then to the alpha
// rule (HasAccent). 10240's also tells the client AlphaChange, from which this stack's udwm reads the constant alpha only,
// which the accent leaves alone. The manager keeps the policy: the context has the original's size.
HRESULT CMilWindowContext::SetAccentPolicy(const ACCENT_POLICY &policy)
{
    const ACCENT_POLICY old = g_windowManager.GetAccentPolicy(this);
    if (old.dwState == policy.dwState && old.dwFlags == policy.dwFlags && old.dwColor == policy.dwColor)
        return S_OK;
    HRESULT hr = g_windowManager.SetAccentPolicy(this, policy);
    if (FAILED(hr))
        return hr;
    hr = GetDwmRedirectionClient()->AccentPolicyChange(this);
    if (FAILED(hr))
        return TraceHR(hr, 0x14CF);
    hr = UpdatePixelFormatAndIgnoreAlpha();
    if (FAILED(hr))
        TraceHR(hr, 0x14D0);
    return hr;
}

// PORT10: not in the original (19041 dwmredir 0x180004790 CWindowContext::SetDpiInfo).
HRESULT CMilWindowContext::SetDpi(const WINDOW_DPI &dpi)
{
    if (!memcmp(&m_dpi, &dpi, sizeof(dpi)))
        return S_OK;
    m_dpi = dpi;
    g_windowManager.ClearRigidTopMove(this);
    HRESULT hr = GetDwmRedirectionClient()->DpiChange(this);
    if (FAILED(hr))
        return TraceHR(hr, 40146);
    return DxValidate();        // the child windows' nodes, and this one's if it is one
}

// The window's DPI: a child without a sprite has none of its own, and its top-level window's applies.
const WINDOW_DPI &CMilWindowContext::FindDpi() const
{
    for (const CMilWindowContext *p = this; p; p = p->m_pParent)
    {
        if (p->m_dpi.scale != 0.0)
            return p->m_dpi;
    }
    return m_dpi;
}

// A screen rectangle in pixels in the coordinates of a window of this DPI: the inverse of udwm's placement
// (CWindowList::OnPositionChange). Exact for a scale of 1 or more, which win32k rounds from whole numbers.
static void ScreenToWindowCoordinates(const WINDOW_DPI &dpi, RECT *prc)
{
    if (dpi.scale == 0.0)
        return;
    const POINT origin = {};
    const POINT &ptPhysical = dpi.HasOrigins() ? dpi.ptPhysical : origin;
    const POINT &ptLogical = dpi.HasOrigins() ? dpi.ptLogical : origin;
    prc->left = static_cast<LONG>(floor((prc->left - ptPhysical.x) / dpi.scale + 0.5)) + ptLogical.x;
    prc->top = static_cast<LONG>(floor((prc->top - ptPhysical.y) / dpi.scale + 0.5)) + ptLogical.y;
    prc->right = static_cast<LONG>(floor((prc->right - ptPhysical.x) / dpi.scale + 0.5)) + ptLogical.x;
    prc->bottom = static_cast<LONG>(floor((prc->bottom - ptPhysical.y) / dpi.scale + 0.5)) + ptLogical.y;
}

// In the coordinates of the sprite's messages. win32k scales those of a GDI-scaled window, whose surface is a whole number
// of times its size: dpiWindow is that many times its DPI.
static void ToSpriteCoordinates(const WINDOW_DPI &dpi, UINT dpiRead, RECT *prc)
{
    if (!dpiRead)
    {
        ScreenToWindowCoordinates(dpi, prc);
    }
    else if (dpi.dpiWindow > dpiRead)
    {
        prc->left = MulDiv(prc->left, dpi.dpiWindow, dpiRead);
        prc->top = MulDiv(prc->top, dpi.dpiWindow, dpiRead);
        prc->right = MulDiv(prc->right, dpi.dpiWindow, dpiRead);
        prc->bottom = MulDiv(prc->bottom, dpi.dpiWindow, dpiRead);
    }
}

BOOL CMilWindowContext::ReadWindowRect(RECT *prc) const
{
    UINT dpiRead = 0;
    if (!Os::ReadWindowRect(m_hwnd, false, prc, &dpiRead))
        return FALSE;
    ToSpriteCoordinates(FindDpi(), dpiRead, prc);
    return TRUE;
}

void CMilWindowContext::ReadClientRect(RECT *prc) const
{
    UINT dpiRead = 0;
    Os::ReadWindowRect(m_hwnd, true, prc, &dpiRead);
    ToSpriteCoordinates(FindDpi(), dpiRead, prc);
}

bool CMilWindowContext::MatchesLiveRigidTranslation(int dx, int dy, RECT *prcLive) const
{
    RECT rcLive = {};
    if (!ReadWindowRect(&rcLive))
        return false;
    if ((rcLive.right - rcLive.left) != (m_rcWindow.right - m_rcWindow.left) ||
        (rcLive.bottom - rcLive.top) != (m_rcWindow.bottom - m_rcWindow.top) ||
        (rcLive.left - m_rcWindow.left) != dx || (rcLive.top - m_rcWindow.top) != dy)
    {
        return false;
    }
    if (prcLive)
        *prcLive = rcLive;
    return true;
}

// 0x7FF71987790 CMilWindowContext::SetNcRenderingExiled
HRESULT CMilWindowContext::SetNcRenderingExiled(bool f)
{
    if (((m_compositionInfo.dwFlags & CompositionInfoFlags::NcRenderingExiled) != 0) == f)
        return S_OK;
    m_compositionInfo.dwFlags ^= CompositionInfoFlags::NcRenderingExiled;
    HRESULT hr = UpdateNcRenderingState();
    if (FAILED(hr))
        TraceHR(hr, 0x1284);
    return hr;
}

// 0x7FF719867B4 CMilWindowContext::SetNcRenderingPolicy
// Forcing on (2) ignores the conditions that USEWINDOWSTYLE (0) checks: the frame goes on any window.
HRESULT CMilWindowContext::SetNcRenderingPolicy(UINT policy)
{
    if (policy > 2)
        return TraceHR(E_INVALIDARG, 0x1299);
    HRESULT hr = S_OK;
    if (m_compositionInfo.ncRenderingPolicy != policy)
    {
        m_compositionInfo.ncRenderingPolicy = policy;
        hr = EnableNcRendering(policy ? policy == DWMNCRP_ENABLED : ComputeNcRendering(), true);
        if (FAILED(hr))
            TraceHR(hr, 0x12A3);
    }

    // BUG FIX (dwmredir.md section 11, item 16): uxtheme asked win32k while the window was created, and heard that the DWM draws
    // the frame. A program that disables it at once can be ahead of ChildCreate or ChildLink, which then read the new state from
    // win32k: nothing changes here, the original tells the window nothing, and nobody paints its frame. Told once only: a
    // program may set the policy again when it hears of it.
    if (policy == DWMNCRP_DISABLED && (m_dwFlags & (NcStyle | NcRendering | NcRenderingTold)) == NcStyle)
        PostNcRenderingChanged(false);
    return hr;
}

// 0x7FF71986534 CMilWindowContext::SetForceActiveWindowAppearance
HRESULT CMilWindowContext::SetForceActiveWindowAppearance(bool f)
{
    if (((m_compositionInfo.dwFlags & CompositionInfoFlags::ForceActiveWindowAppearance) != 0) == f)
        return S_OK;
    m_compositionInfo.dwFlags ^= CompositionInfoFlags::ForceActiveWindowAppearance;
    HRESULT hr = GetDwmRedirectionClient()->ForceActiveWindowAppearanceChange(this);
    if (FAILED(hr))
        TraceHR(hr, 0x131F);
    return hr;
}

// 0x7FF719865E8 CMilWindowContext::SetExcludedFromLivePreview
// The event fires whether or not the value changed, and not after a failed notification.
HRESULT CMilWindowContext::SetExcludedFromLivePreview(bool f)
{
    HRESULT hr = S_OK;
    if (((m_compositionInfo.dwFlags & CompositionInfoFlags::ExcludedFromLivePreview) != 0) != f)
    {
        m_compositionInfo.dwFlags ^= CompositionInfoFlags::ExcludedFromLivePreview;
        hr = GetDwmRedirectionClient()->LivePreviewExcludeChange(this);
        if (FAILED(hr))
            return TraceHR(hr, 0x130A);
    }
    if (EtwEnabled(RedirSetLivePreviewExcludeHwnd_Info))
        Template_pt(Microsoft_Windows_Dwm_RedirHandle, &RedirSetLivePreviewExcludeHwnd_Info, m_hwnd, f);
    return hr;
}

// 0x7FF719868B4 CMilWindowContext::SetFlip3DPolicy
// The comparison is with "is it not default", so setting 2 over 2 notifies again, and 1 over 1 does not. Kept.
HRESULT CMilWindowContext::SetFlip3DPolicy(FLIP3DRENDERPOLICY policy)
{
    if ((UINT)(m_compositionInfo.flip3dPolicy != 0) == (UINT)policy)
        return S_OK;
    m_compositionInfo.flip3dPolicy = policy;
    HRESULT hr = GetDwmRedirectionClient()->Flip3DWindowPolicyChange(this);
    if (FAILED(hr))
        TraceHR(hr, 0x12EA);
    return hr;
}

// PROTOCOL 1.2: not in the original. Our dwmapi wrote the window's Flip3D policy property (0x4F00001A): read it again,
// and tell the client when the policy it sees changes.
HRESULT CMilWindowContext::RefreshFlip3DPolicyProperty()
{
    const FLIP3DRENDERPOLICY before = GetFlip3DWindowPolicy();
    m_flip3dPolicyProperty = ReadFlip3DPolicyProperty(m_hwnd);
    if (GetFlip3DWindowPolicy() == before)
        return S_OK;
    HRESULT hr = GetDwmRedirectionClient()->Flip3DWindowPolicyChange(this);
    if (FAILED(hr))
        TraceHR(hr, 0x12EA);
    return hr;
}

// 0x7FF7198CD7C CMilWindowContext::SetForceIconicRepresentation
HRESULT CMilWindowContext::SetForceIconicRepresentation(bool f)
{
    if (((m_compositionInfo.dwFlags & CompositionInfoFlags::ForceIconic) != 0) == f)
        return S_OK;
    m_compositionInfo.dwFlags ^= CompositionInfoFlags::ForceIconic;
    HRESULT hr = GetDwmRedirectionClient()->ForceIconicRepresentationChange(this);
    if (FAILED(hr))
        TraceHR(hr, 0x1346);
    return hr;
}

// 0x7FF71982F94 CMilWindowContext::SetForceIconicRepresentationInternal
// Its only caller passes false, and LTCG dropped the argument.
HRESULT CMilWindowContext::SetForceIconicRepresentationInternal()
{
    if (!(m_dwFlags & ForceIconicInternal))
        return S_OK;
    m_dwFlags &= ~ForceIconicInternal;
    HRESULT hr = GetDwmRedirectionClient()->ForceIconicRepresentationChange(this);
    if (FAILED(hr))
        TraceHR(hr, 0x1382);
    return hr;
}

// 0x7FF719935B8 CMilWindowContext::SetVideoOverlayActive
HRESULT CMilWindowContext::SetVideoOverlayActive(bool f)
{
    if (((m_compositionInfo.dwFlags & CompositionInfoFlags::VideoOverlayActive) != 0) == f)
        return S_OK;
    m_compositionInfo.dwFlags ^= CompositionInfoFlags::VideoOverlayActive;
    HRESULT hr = GetDwmRedirectionClient()->ForceIconicRepresentationChange(this);
    if (FAILED(hr))
        TraceHR(hr, 0x1399);
    return hr;
}

// 0x7FF7198CE0C CMilWindowContext::SetHasIconicBitmap
HRESULT CMilWindowContext::SetHasIconicBitmap(bool f)
{
    if (((m_compositionInfo.dwFlags & CompositionInfoFlags::HasIconicBitmap) != 0) == f)
        return S_OK;
    m_compositionInfo.dwFlags ^= CompositionInfoFlags::HasIconicBitmap;
    HRESULT hr = GetDwmRedirectionClient()->HasIconicBitmapChange(this);
    if (FAILED(hr))
        TraceHR(hr, 0x135A);
    return hr;
}

// 0x7FF71993368 CMilWindowContext::SetAllowNCPaint
HRESULT CMilWindowContext::SetAllowNCPaint(bool f)
{
    if (((m_compositionInfo.dwFlags & CompositionInfoFlags::AllowNCPaint) != 0) == f)
        return S_OK;
    m_compositionInfo.dwFlags ^= CompositionInfoFlags::AllowNCPaint;

    MIL_CHANNEL__ *pChannel = nullptr;
    HRESULT hr = GetChannel(&pChannel);
    if (FAILED(hr))
        return TraceHR(hr, 0x12BB);
    hr = NotifyClientRectChange();
    if (FAILED(hr))
        return TraceHR(hr, 0x12BC);
    hr = RefreshNodeProperties(pChannel, true);
    if (FAILED(hr))
        return TraceHR(hr, 0x12BD);
    hr = NotifyClientGlassChange();
    if (FAILED(hr))
        return TraceHR(hr, 0x12BE);
    hr = MilChannel_CommitChannel(pChannel);
    if (FAILED(hr))
        TraceHR(hr, 0x12BF);
    return hr;
}

// 0x7FF71993450 CMilWindowContext::SetNonClientRTLLayout
HRESULT CMilWindowContext::SetNonClientRTLLayout(bool f)
{
    if (((m_compositionInfo.dwFlags & CompositionInfoFlags::NonClientRTLLayout) != 0) == f)
        return S_OK;
    m_compositionInfo.dwFlags ^= CompositionInfoFlags::NonClientRTLLayout;
    HRESULT hr = GetDwmRedirectionClient()->StyleChange(this);
    if (FAILED(hr))
        TraceHR(hr, 0x12D6);
    return hr;
}

// 0x7FF719934C4 CMilWindowContext::SetDisallowPeek
HRESULT CMilWindowContext::SetDisallowPeek(bool f)
{
    if (((m_compositionInfo.dwFlags & CompositionInfoFlags::DisallowPeek) != 0) == f)
        return S_OK;
    m_compositionInfo.dwFlags ^= CompositionInfoFlags::DisallowPeek;
    HRESULT hr = GetDwmRedirectionClient()->DisallowPeekChange(this);
    if (FAILED(hr))
        TraceHR(hr, 0x1332);
    return hr;
}

// 0x7FF71993540 CMilWindowContext::SetTransitionsForceDisabled
HRESULT CMilWindowContext::SetTransitionsForceDisabled(bool f)
{
    if (((m_compositionInfo.dwFlags & CompositionInfoFlags::TransitionsForceDisabled) != 0) == f)
        return S_OK;
    m_compositionInfo.dwFlags ^= CompositionInfoFlags::TransitionsForceDisabled;
    HRESULT hr = GetDwmRedirectionClient()->TransitionsForceDisabledChange(this);
    if (FAILED(hr))
        TraceHR(hr, 0x136E);
    return hr;
}

// 0x7FF719878F4 CMilWindowContext::WinUpdateExtendFrameIntoClientAreaRequest
// Any negative margin means the whole window.
HRESULT CMilWindowContext::WinUpdateExtendFrameIntoClientAreaRequest(const MARGINS &margins)
{
    if (margins.cxLeftWidth < 0 || margins.cxRightWidth < 0 || margins.cyTopHeight < 0 || margins.cyBottomHeight < 0)
    {
        m_marginsGlass.cxLeftWidth = 0x7FFFFFFF;
        m_marginsGlass.cxRightWidth = 0x7FFFFFFF;
        m_marginsGlass.cyTopHeight = 0x7FFFFFFF;
        m_marginsGlass.cyBottomHeight = 0x7FFFFFFF;
    }
    else
    {
        m_marginsGlass = margins;
    }

    DxClientGlassUpdated();
    HRESULT hr = NotifyClientGlassChange();
    if (FAILED(hr))
        return TraceHR(hr, 0xE01);

    MIL_CHANNEL__ *pChannel = nullptr;
    hr = GetChannel(&pChannel);
    if (FAILED(hr))
        return TraceHR(hr, 0xE03);
    hr = RefreshNodeProperties(pChannel, true);
    if (FAILED(hr))
        TraceHR(hr, 0xE04);
    return hr;
}

// 0x7FF7198638C CMilWindowContext::WinUpdateBlurBehindWindowRequest
// The context owns the region from here on.
HRESULT CMilWindowContext::WinUpdateBlurBehindWindowRequest(const DWM_BLURBEHIND *pBlurBehind)
{
    if (pBlurBehind->dwFlags & DWM_BB_ENABLE)
    {
        if (m_fBlurBehind != pBlurBehind->fEnable)
        {
            m_fBlurBehind = pBlurBehind->fEnable;
            if (!m_fBlurBehind && m_hrgnBlurBehind)
            {
                DeleteObject(m_hrgnBlurBehind);
                m_hrgnBlurBehind = nullptr;
            }
        }
    }
    if (pBlurBehind->dwFlags & DWM_BB_BLURREGION)
    {
        if (m_hrgnBlurBehind)
        {
            DeleteObject(m_hrgnBlurBehind);
            m_hrgnBlurBehind = nullptr;
        }
        m_hrgnBlurBehind = pBlurBehind->hRgnBlur;
    }

    HRESULT hr = GetDwmRedirectionClient()->BlurBehindChange(this, pBlurBehind);
    if (FAILED(hr))
        return TraceHR(hr, 0xE31);

    DxClientGlassUpdated();
    const bool fFormatChanged = UpdatePixelFormat();
    const bool fIgnoreAlphaChanged = UpdateIgnoreAlphaChannel();
    if (fFormatChanged || fIgnoreAlphaChanged)
    {
        MIL_CHANNEL__ *pChannel = nullptr;
        hr = GetChannel(&pChannel);
        if (FAILED(hr))
            return TraceHR(hr, 0xE3F);
        if (fFormatChanged && m_hGdiSprite)
        {
            hr = RecreateSurface(pChannel, false);
            if (FAILED(hr))
                TraceHR(hr, 0xE47);
        }
        else if (fIgnoreAlphaChanged)
        {
            hr = RefreshNodeProperties(pChannel, true);
            if (FAILED(hr))
                TraceHR(hr, 0xE4B);
        }
        // BUG FIX (dwmredir.md section 11, item 15): the original stops here, and udwm's copy of the bitmap and the alpha
        // rule stayed the old ones: a window that turned blur behind on after it was shown was opaque black in Flip3D and in
        // its snapshots. Tell the client, as UpdatePixelFormatAndIgnoreAlpha does.
        if (SUCCEEDED(hr) && (m_dwFlags & WindowContextFlags::HasSprite) && m_hGdiSprite)
            hr = NotifyGDISurfaceChange();
    }
    return hr;
}

// ---- Pixel format ---------------------------------------------------------------------------------------------------------------

// 0x7FF71983F44 CMilWindowContext::ChooseSurfacePixelFormat
void CMilWindowContext::ChooseSurfacePixelFormat(DXGI_FORMAT *pFormat)
{
    const BYTE *pb = reinterpret_cast<const BYTE *>(m_rguCachedAttributes);
    // PORT10: and an accent (HasAccent), as on 10240 (CWindowContext::UpdatePixelFormat 0x18000ACAC).
    if (pb[7] == AC_SRC_ALPHA || m_fBlurBehind || !(pb[0] & 1) || HasAccent())
        *pFormat = DXGI_FORMAT_B8G8R8A8_UNORM;
    else
        *pFormat = DXGI_FORMAT_B8G8R8X8_UNORM;
}

// 0x7FF71983F20 CMilWindowContext::UpdatePixelFormat
bool CMilWindowContext::UpdatePixelFormat()
{
    const DXGI_FORMAT formatOld = m_format;
    ChooseSurfacePixelFormat(&m_format);
    return formatOld != m_format;
}

// 0x7FF71983ED8 CMilWindowContext::UpdateIgnoreAlphaChannel
bool CMilWindowContext::UpdateIgnoreAlphaChannel()
{
    const bool fOld = (m_dwFlags & IgnoreAlphaChannel) != 0;
    const BYTE *pb = reinterpret_cast<const BYTE *>(m_rguCachedAttributes);
    m_dwFlags |= IgnoreAlphaChannel;
    // PORT10: and an accent (HasAccent), as on 10240 (CWindowContext::UpdateIgnoreAlphaChannel 0x18000AC50).
    if (pb[7] == AC_SRC_ALPHA || m_fBlurBehind || (pb[0] & 1) || HasAccent())
        m_dwFlags &= ~IgnoreAlphaChannel;
    return fOld != ((m_dwFlags & IgnoreAlphaChannel) != 0);
}

// PORT10: not in the original (10240 dwmredir 0x180008854 CWindowContext::UpdatePixelFormatAndIgnoreAlpha), for an accent
// change; WinUpdateBlurBehindWindowRequest does the same inline. A new pixel format recreates a GDI sprite's surface; a new
// alpha rule alone refreshes the node.
// Either way a context with a sprite and a bitmap then tells the client (GDISurfaceChange), which reads the bitmap and the
// alpha rule (GetGDISurface, GetSourceModifications) only then. Without it udwm kept the old ones: the recreate places a new
// bitmap on the node itself (SetGDISpriteImage, forced), and the node's refresh is not udwm's. Flip3D's client brush and the
// window's snapshots, which draw udwm's copy, showed the window's transparent pixels opaque black (docs/accent-plan.md step 5;
// dwmredir.md section 11, item 15).
HRESULT CMilWindowContext::UpdatePixelFormatAndIgnoreAlpha()
{
    const bool fFormatChanged = UpdatePixelFormat();
    const bool fIgnoreAlphaChanged = UpdateIgnoreAlphaChannel();
    if (!fFormatChanged && !fIgnoreAlphaChanged)
        return S_OK;
    MIL_CHANNEL__ *pChannel = nullptr;
    HRESULT hr = GetChannel(&pChannel);
    if (FAILED(hr))
        return TraceHR(hr, 0xF64);
    if (fFormatChanged && m_hGdiSprite)
    {
        hr = RecreateSurface(pChannel, false);
        if (FAILED(hr))
            TraceHR(hr, 0xF6A);
    }
    else if (fIgnoreAlphaChanged)
    {
        hr = RefreshNodeProperties(pChannel, true);
        if (FAILED(hr))
            TraceHR(hr, 0xF6E);
    }
    if (SUCCEEDED(hr) && (m_dwFlags & WindowContextFlags::HasSprite) && m_hGdiSprite)
        hr = NotifyGDISurfaceChange();
    return hr;
}

// PORT10: not in the original. Any accent state counts in the alpha rule, as on 10240, where the window's transparent
// pixels show its accent. Windows 7 has none.
bool CMilWindowContext::HasAccent()
{
    return g_windowManager.GetAccentPolicy(this).dwState != 0;
}

// ---- DX, as far as a window with no DX goes ---------------------------------------------------------------------------------------

// 0x7FF719814AC CMilWindowContext::DxValidate
// From the parent (when fFromParent is true and not top-level), or from the window itself.
HRESULT CMilWindowContext::DxValidate(bool fFromParent)
{
    if (!VerifyLinked())
        return S_OK;
    CMilWindowContext *pStart = (!fFromParent || IsChildOfDesktop()) ? this : m_pParent;
    if (!pStart)
        return S_OK;

    MIL_CHANNEL__ *pChannel = nullptr;
    HRESULT hr = GetChannel(&pChannel);
    if (FAILED(hr))
        return TraceHR(hr, 0xEA0);
    hr = pStart->DxValidateSubtree(pChannel);
    if (FAILED(hr))
        return TraceHR(hr, 0xEA1);
    hr = MilChannel_CommitChannel(pChannel);
    if (FAILED(hr))
        TraceHR(hr, 0xEA2);
    return hr;
}

// 0x7FF71981460 CMilWindowContext::DxValidateSubtree
// A window's rectangles, clip, transform and place in the tree, for it and everything below, after anything that can move them.
HRESULT CMilWindowContext::DxValidateSubtree(MIL_CHANNEL__ *pChannel)
{
    // PORT10: a window with DirectComposition targets: its node's connection and place (D2h), and its targets' clips (a
    // connected child window's come with its place), as 10240 validates them here, in its ValidateSubtree 0x180009500.
    // Nothing on Windows 7.
    HRESULT hr = ValidateDCompChild(pChannel);
    if (FAILED(hr))
        return TraceHR(hr, 40161);
    if (!g_windowManager.IsDCompConnected(this))
    {
        hr = RefreshDCompTargetClip(pChannel);
        if (FAILED(hr))
            return TraceHR(hr, 40162);
    }
    if (m_dwFlags & HasDxContent)
    {
        DxUpdateRects();
        hr = UpdateSurfaceOffsets();
        if (FAILED(hr))
            return TraceHR(hr, 0x973);

        if ((m_dwFlags & DxChild) && m_pDxHost != FindDxHost())
        {
            if (IsChildOfDesktop())
            {
                hr = RefreshTransform(pChannel);
                if (FAILED(hr))
                    return TraceHR(hr, 0x98B);
                m_dwFlags &= ~DxConnected;
            }
            hr = DxDisconnectChild(pChannel);
            if (FAILED(hr))
                return TraceHR(hr, 0x98F);
        }

        if (!IsChildOfDesktop() && !(m_dwFlags & DxChild) && !IsLayeredChild())     // PORT10: ValidateDCompChild's
        {
            m_dwFlags |= DxConnected;
            hr = DxConnectChild(pChannel);
            if (FAILED(hr))
                return TraceHR(hr, 0x99A);
        }

        bool fChanged = false;
        hr = RefreshDxClip(pChannel, &fChanged);
        if (FAILED(hr))
            return TraceHR(hr, 0x9A1);
        if (fChanged)
        {
            hr = RefreshNodeProperties(pChannel, true);
            if (FAILED(hr))
                return TraceHR(hr, 0x9A5);
        }
        hr = RefreshTransform(pChannel);
        if (FAILED(hr))
            return TraceHR(hr, 0x9A8);
        if (m_hNode)
        {
            hr = DuceHelper::WindowNode_NotifyVisRgnUpdate(pChannel, m_hNode);
            if (FAILED(hr))
                return TraceHR(hr, 0x9B1);
        }
    }

    for (UINT i = 0; i < m_rgChildren.m_cCount; ++i)
    {
        hr = static_cast<CMilWindowContext **>(m_rgChildren.m_pData)[i]->DxValidateSubtree(pChannel);
        if (FAILED(hr))
            return TraceHR(hr, 0x9BA);
    }
    return hr;
}

// 0x7FF71986770 CMilWindowContext::ValidateDxSharedSurface
void CMilWindowContext::ValidateDxSharedSurface()
{
    if (m_dwFlags & SharedSurfaceInvalid)
    {
        InvalidateRect(m_hwnd, nullptr, TRUE);
        m_dwFlags &= ~SharedSurfaceInvalid;
    }
}

// 0x7FF7199374C CMilWindowContext::GetCompositionTimingInfo
// 0x8000000C for a window. Asking for timing turns the top-level window's logical surface to the blt model first, and makes a ring if
// there is none, so a window with DX content gets a flip chain here.
HRESULT CMilWindowContext::GetCompositionTimingInfo(_DWM_TIMING_INFO_EX *pInfo)
{
    CMilWindowContext *pTop = FindTopLevelAncestor();
    if (pTop)
        pTop->ForceVistaBlt();

    MIL_CHANNEL__ *pChannel = nullptr;
    HRESULT hr = GetChannel(&pChannel);
    if (FAILED(hr))
        return TraceTiming(hr, 0x15E6);
    SharedDisplaySurfaceFlags flags;
    flags.flags = 0x80000000;
    hr = EnsureSharedHandleManager(pChannel, nullptr, flags);
    if (FAILED(hr))
        return TraceTiming(hr, 0x15EA);
    hr = m_pSharedHandleManager->GetCompositionTimingInfo(pChannel, pInfo, m_pPresentParameters);
    if (FAILED(hr))
        TraceTiming(hr, 0x15EE);
    return hr;
}

// 0x7FF71993818 CMilWindowContext::ModifyFrameDuration
// 0x8000000F. Only for a window with DX content, queued present parameters that do not use a source rate, and a surface updated: the flip
// chain of that surface hears it first, then the ring's newest frame, then a commit.
HRESULT CMilWindowContext::ModifyFrameDuration(int fRelative, int cRefreshes)
{
    HRESULT hr = S_OK;
    if (!(m_dwFlags & HasDxContent) || !m_pPresentParameters || m_pPresentParameters->fUseSourceRate || !m_hPreviousDxImage)
        return hr;

    MIL_CHANNEL__ *pChannel = nullptr;
    hr = GetChannel(&pChannel);
    if (FAILED(hr))
        return TraceHR(hr, 0x1609);
    SharedDisplaySurfaceFlags flags;
    flags.flags = 0x80000000;
    hr = EnsureSharedHandleManager(pChannel, nullptr, flags);
    if (FAILED(hr))
        return TraceHR(hr, 0x160D);
    hr = DuceHelper::WindowRedirection_FlipChain_ModifyFrameDuration(pChannel, m_hPreviousDxImage, fRelative, cRefreshes);
    if (FAILED(hr))
        return TraceHR(hr, 0x1612);
    m_pSharedHandleManager->ModifyFrameDuration(fRelative, cRefreshes);
    hr = MilChannel_CommitChannel(pChannel);
    if (FAILED(hr))
        TraceHR(hr, 0x1618);
    return hr;
}

// 0x7FF7199392C CMilWindowContext::SetFrameDuration
// 0x80000010: under the same conditions as ModifyFrameDuration, only the stored parameters change, for the frames to come.
HRESULT CMilWindowContext::SetFrameDuration(int cRefreshes)
{
    if ((m_dwFlags & HasDxContent) && m_pPresentParameters && !m_pPresentParameters->fUseSourceRate && m_hPreviousDxImage)
        m_pPresentParameters->cRefreshesPerFrame = cRefreshes;
    return S_OK;
}

// 0x7FF7199395C CMilWindowContext::ForceVistaBlt
// Present flag 1 on the logical surface, through gdi32 (DwmHLsurfSetPresentFlags, ordinal 1001).
void CMilWindowContext::ForceVistaBlt()
{
    if (m_hSurface)
        DwmHLsurfSetPresentFlags(m_hSurface, 1);
}

// 0x7FF71993634 CMilWindowContext::GetVideoMemory
// The sprite's surface at 4 bytes a pixel, plus what the client says it holds. The original leaves the client's value uninitialised
// if the client fails, as the inert clients do; here it is 0.
UINT64 CMilWindowContext::GetVideoMemory()
{
    UINT64 cb = 0;
    if (m_hSprite)
    {
        int cx = m_rcClient.right - m_rcClient.left;
        int cy = m_rcClient.bottom - m_rcClient.top;
        if (cy < 0)
            cy = 0;
        if (cx < 0)
            cx = 0;
        cb = (UINT64)(__int64)(4 * cx * cy);
    }
    unsigned __int64 cbClient = 0;
    GetDwmRedirectionClient()->GetClientVideoMemory(this, &cbClient);
    return cb + cbClient;
}

// ---- Sprite content (layer 6) -------------------------------------------------------------------------------------------------------

// 0x7FF71985890 CMilWindowContext::SetRedirectionStyle
// Style 0 clears IgnoreAlphaChannel as well. The caller recomputes that bit straight after.
void CMilWindowContext::SetRedirectionStyle(UINT style)
{
    if (style)
    {
        m_dwFlags &= ~DeviceBitmap;
        m_dwFlags |= style == 2 ? DeviceBitmap : 0;
    }
    else
    {
        m_dwFlags &= ~(DeviceBitmap | IgnoreAlphaChannel);
    }
}

// 0x7FF7198599C CMilWindowContext::RecreateSurface
// fNew: UpdateSprite brought a new surface. Otherwise the content is the old one in a new format, and the bitmap is told to take it
// all (flags 6). Both end with the clips and the node's properties.
// PORT10: so is the bitmap of a new surface that is complete (19041 dwmredir's RecreateSurface 0x18000900C has the same
// argument, and its dwmcore then takes the surface's dirty region at once, CGdiSpriteBitmap::RegisterForSignaling
// 0x180033848). Left to wait for its first GDI token, a frame or so later, the node showed the old surface in the new
// rectangle meanwhile.
__declspec(noinline) HRESULT CMilWindowContext::RecreateSurface(MIL_CHANNEL__ *pChannel, bool fNew, bool fComplete)
{
    SetRedirectionStyle(m_uRedirectionStyle);
    UpdatePixelFormat();
    UpdateIgnoreAlphaChannel();

    HRESULT hr = CreateSurface(pChannel, m_format, !fNew);
    if (FAILED(hr))
        return TraceHR(hr, 0xF5E);
    if (!fNew || (fComplete && m_hGdiSprite))
    {
        hr = DuceHelper::WindowRedirection_GdiSpriteBitmap_NotifyDirty(pChannel, m_hGdiSprite, 6, 0);
        if (FAILED(hr))
            return TraceHR(hr, 0xF6E);
    }
    if (!(m_dwFlags & HasSpriteClip) && (m_dwFlags & Win32Window))
    {
        hr = RefreshSpriteClip(pChannel);
        if (FAILED(hr))
            return TraceHR(hr, 0xF76);
    }
    hr = RefreshDxClip(pChannel, nullptr);
    if (FAILED(hr))
        return TraceHR(hr, 0xF79);
    hr = RefreshNodeProperties(pChannel, true);
    if (FAILED(hr))
        TraceHR(hr, 0xF7B);
    return hr;
}

// 0x7FF71985A68 CMilWindowContext::CreateSurface
// The window's size comes from the surface. An empty surface makes no bitmap, and keeps any old one. The failure of
// SetGDISpriteImage is noted, and replaced by the release's result if there is an old bitmap.
HRESULT CMilWindowContext::CreateSurface(MIL_CHANNEL__ *pChannel, DXGI_FORMAT format, bool fSetImage)
{
    // PORT10: a window without a redirection bitmap (docs/dcomp-plan.md Qd3, D2f) gets a surface handle with a 0x0 size: it
    // keeps the window's size (UpdateSprite's), and its node, which udwm shows, holds its DirectComposition targets.
    // Windows 7 has no such window. In hosted mode no window has a surface handle, and nothing changes: hosted mode shows
    // frames only, and composes no DirectComposition.
    if (HasNoRedirectionBitmap() && m_hSurface)
    {
        HRESULT hr = EnsureWindowRootNode();
        if (FAILED(hr))
            TraceHR(hr, 40051);
        return hr;
    }
    m_rcWindow.right = m_rcWindow.left + m_cxSurface;
    m_rcWindow.bottom = m_rcWindow.top + m_cySurface;
    UpdateClientRect(nullptr);
    if (!m_cxSurface || !m_cySurface)
        return S_OK;
    // PORT10: hosted mode (docs/win10-plan.md, Phase 3) has no redirection surfaces, only sizes: no GDI sprite bitmap.
    // dwmcore's would open the null HLSURF (DwmHLSurfOpenCompositorRef), which only the registered DWM may, and its
    // failure ends the render thread. win32k never sends a sized surface with a null HLSURF.
    if (!m_hSurface && Hosted::IsHosted())
        return S_OK;

    HRESULT hr = EnsureWindowRootNode();
    if (FAILED(hr))
        return TraceHR(hr, 0xEFC);

    MARGINS margins;
    GetClientMargins(&margins);
    HMIL_RESOURCE hBitmap = 0;
    hr = DuceHelper::WindowRedirection_GdiSpriteBitmap_Create(pChannel, m_hSprite, m_hSurface, margins, format, &hBitmap);
    if (FAILED(hr))
        return TraceHR(hr, 0xF0A);

    const HMIL_RESOURCE hOld = m_hGdiSprite;
    m_hGdiSprite = hBitmap;
    NotifyClientRectChange();
    hr = SetGDISpriteImage(pChannel, true, fSetImage);
    if (FAILED(hr))
        TraceHR(hr, 0xF21);
    if (hOld)
    {
        hr = DuceHelper::ReleaseResource(pChannel, hOld);
        if (FAILED(hr))
            TraceHR(hr, 0xF27);
    }
    return hr;
}

// 0x7FF71984D50 CMilWindowContext::SetGDISpriteImage
// A context with a sprite leaves the image to the client, unless fForce: the client shows the bitmap through GetGDISurface.
__declspec(noinline) HRESULT CMilWindowContext::SetGDISpriteImage(MIL_CHANNEL__ *pChannel, bool fNotify, bool fForce)
{
    HRESULT hr = S_OK;
    // PORT10: or a layered child window's (19041's SetGDISpriteImage 0x180009204).
    if (!(m_dwFlags & WindowContextFlags::HasSprite) || fForce ||
        (IsLayeredChild() && g_windowManager.IsDCompConnected(this)))
    {
        hr = DuceHelper::WindowNode_SetSpriteImage(pChannel, m_hNode, m_hGdiSprite);
        if (FAILED(hr))
            TraceHR(hr, 0x15A5);
    }
    else if (fNotify)
    {
        hr = NotifyGDISurfaceChange();
        if (FAILED(hr))
            TraceHR(hr, 0x15A9);
    }
    return hr;
}

bool CMilWindowContext::HasDxContentInSubtree() const
{
    if (m_dwFlags & HasDxContent)
        return true;
    for (UINT i = 0; i < m_rgChildren.m_cCount; ++i)
    {
        if (static_cast<CMilWindowContext **>(m_rgChildren.m_pData)[i]->HasDxContentInSubtree())
            return true;
    }
    return false;
}

bool CMilWindowContext::HasDxOrDCompInSubtree() const
{
    if ((m_dwFlags & HasDxContent) || g_windowManager.FindDCompWindow(this))
        return true;
    for (UINT i = 0; i < m_rgChildren.m_cCount; ++i)
    {
        if (static_cast<CMilWindowContext **>(m_rgChildren.m_pData)[i]->HasDxOrDCompInSubtree())
            return true;
    }
    return false;
}

bool CMilWindowContext::HasUntrackedSubtreeClips() const
{
    if ((m_dwFlags & HasDxContent) && IsDxClipRgnPollingRequired())
    {
        if ((m_dwFlags & LogicalSurface) || !g_windowManager.GetDxReportedRgn(this))
            return true;
    }
    if (const CMilWindowManager::DCompWindow *pWindow = g_windowManager.FindDCompWindow(this))
    {
        if ((pWindow->targets & 1) && !pWindow->rghrgnReported[0])
            return true;
        if ((pWindow->targets & 2) && !pWindow->rghrgnReported[1])
            return true;
    }
    for (UINT i = 0; i < m_rgChildren.m_cCount; ++i)
    {
        if (static_cast<CMilWindowContext **>(m_rgChildren.m_pData)[i]->HasUntrackedSubtreeClips())
            return true;
    }
    return false;
}

bool CMilWindowContext::AreSubtreeStatesReadyForRigidMove()
{
    if (const CMilWindowManager::DCompWindow *pWindow = g_windowManager.FindDCompWindow(this))
    {
        if ((pWindow->targets & 1) && !pWindow->rgpClipData[0])
            return false;
        if ((pWindow->targets & 2) && !pWindow->rgpClipData[1])
            return false;
        if (!IsChildOfDesktop() && (pWindow->targets || IsLayeredChild()))
        {
            CMilWindowContext *pAncestor = CalcVisualAncestor();
            if (!pAncestor || pWindow->pAncestor != pAncestor || pWindow->hAncestorNode != pAncestor->m_hNode ||
                !pWindow->fHasOffset)
                return false;
        }
    }
    if (m_dwFlags & HasDxContent)
    {
        if (!m_hNode || (m_dwFlags & LogicalSurface))
            return false;
        const CMilWindowManager::DxWindowState *pDx = g_windowManager.FindDxWindow(this);
        if (!IsChildOfDesktop() && !IsLayeredChild())
        {
            if (!(m_dwFlags & DxChild) || !m_pDxHost || m_pDxHost != FindDxHost() || !pDx || !pDx->fHasTransform)
                return false;
        }
        if (IsDxClipRgnPollingRequired() && (!m_hDxClip || !pDx || !pDx->fHasClip))
            return false;
    }
    for (UINT i = 0; i < m_rgChildren.m_cCount; ++i)
    {
        if (!static_cast<CMilWindowContext **>(m_rgChildren.m_pData)[i]->AreSubtreeStatesReadyForRigidMove())
            return false;
    }
    return true;
}

// 0x7FF719840AC CMilWindowContext::UpdateSprite
// Where shadow, content and projection meet. The order below is the asm's, as each step is visible to udwm or to the compositor.
HRESULT CMilWindowContext::UpdateSprite(UINT *pFlags, const void *pInfo, void *pCachedAttributes, HLSURF hSurface, UINT style, DWORD cx, DWORD cy)
{
    // PORT10: a synchronized resize starts, and ends with the UpdateSprite win32k held back for it, or with the first one
    // after the timeout (19041's UpdateSprite 0x180006120; IsSynchronizedLayoutInProgress). Nothing on earlier builds.
    if (*pFlags & OpenDwmSpriteFlags::SynchronizedLayout)
    {
        if (m_syncLayout != SyncLayoutInProgress)
        {
            m_syncLayout = SyncLayoutInProgress;
            m_dwSyncLayoutStart = GetTickCount();
        }
        return S_OK;
    }
    const bool fComplete = (*pFlags & OpenDwmSpriteFlags::SurfaceComplete) != 0;
    *pFlags &= ~static_cast<UINT>(OpenDwmSpriteFlags::SurfaceComplete);
    const bool fSyncLayoutEnded = m_syncLayout == SyncLayoutInProgress && (fComplete || !IsSynchronizedLayoutInProgress());
    if (fSyncLayoutEnded)
        m_syncLayout = SyncLayoutNone;

    const UINT uOldFlags = m_uSpriteFlags;
    const RECT rcOldWindow = m_rcWindow;
    const RECT rcOldClient = m_rcClient;
    const DWORD dwOldStyle = m_dwStyle;
    const DWORD dwOldExStyle = m_dwExStyle;
    const bool fNewSurface = (*pFlags & 0x10) != 0;
    bool fMoved = false;
    bool fColorKeyChanged = false;
    bool fClipsRefreshed = false;
    bool fParametrized = false;

    MIL_CHANNEL__ *pChannel = nullptr;
    HRESULT hr = GetChannel(&pChannel);
    if (FAILED(hr))
        return TraceHR(hr, 0xC33);

    if (!(m_uSpriteFlags & 0x20))
    {
        hr = m_pManager->WaitForPendingWriteToScreenUpdates(pChannel);
        if (FAILED(hr))
            return TraceHR(hr, 0xC37);
    }

    if (fNewSurface)
    {
        m_hSurface = hSurface;
        m_uRedirectionStyle = style;
        m_cxSurface = cx;
        m_cySurface = cy;
    }
    *pFlags &= ~0x10u;
    m_uSpriteFlags = *pFlags;

    // tagMINIWINDOWINFO: two RECTs, then the styles at +0x20 and +0x24.
    const BYTE *pbInfo = static_cast<const BYTE *>(pInfo);
    const RECT *prcClient = nullptr;
    if (pbInfo)
    {
        hr = NotifyStyleChange(GWL_STYLE, *reinterpret_cast<const DWORD *>(pbInfo + 0x20));
        if (FAILED(hr))
            return TraceHR(hr, 0xC50);
        hr = NotifyStyleChange(GWL_EXSTYLE, *reinterpret_cast<const DWORD *>(pbInfo + 0x24));
        if (FAILED(hr))
            return TraceHR(hr, 0xC51);
        const RECT *prcWindow = reinterpret_cast<const RECT *>(pbInfo);
        if (!EqualRect(prcWindow, &m_rcWindow))
        {
            fMoved = true;
            m_rcWindow = *prcWindow;
        }
        prcClient = prcWindow + 1;
    }
    if (fMoved || (prcClient && !EqualRect(prcClient, &m_rcClient)))
    {
        if (UpdateClientRect(prcClient))
            fMoved = true;
    }

    // _SpriteCachedAttributes: flags, the blend at +4 with its constant alpha at +6, the colour key at +8. Bit 1 of the flags says the
    // blend is meant: without it the alpha is 255.
    BYTE *pbNew = static_cast<BYTE *>(pCachedAttributes);
    const BYTE *pbOld = reinterpret_cast<const BYTE *>(m_rguCachedAttributes);
    const UINT uNew = *reinterpret_cast<const UINT *>(pbNew);
    if (!(uNew & 2))
        pbNew[6] = 0xFF;
    const bool fAlphaChanged = pbOld[6] != pbNew[6];
    const bool fColorKeyToggled = ((pbOld[0] ^ uNew) & 1) != 0;
    if (fColorKeyToggled || ((uNew & 1) && m_rguCachedAttributes[2] != *reinterpret_cast<const UINT *>(pbNew + 8)))
        fColorKeyChanged = true;
    if (!(m_dwFlags & Win32Window) && ((m_rguCachedAttributes[0] ^ uNew) & 0x1000000))
    {
        fParametrized = true;
        m_dwFlags ^= (m_dwFlags ^ ((uNew >> 24) << 14)) & NeedsContextualizedOpacity;
    }
    memcpy(m_rguCachedAttributes, pbNew, sizeof(m_rguCachedAttributes));

    const bool fFormatChanged = UpdatePixelFormat();
    const bool fIgnoreAlphaChanged = UpdateIgnoreAlphaChannel();
    if (fAlphaChanged || fColorKeyToggled)
        NotifyAlphaChange();
    if (fParametrized)
        NotifyParametrizedRendering();

    bool fBounds = fMoved || fSyncLayoutEnded;
    bool fSources = fColorKeyChanged;
    if (fNewSurface || (fFormatChanged && m_hGdiSprite) || (fColorKeyToggled && (m_rguCachedAttributes[0] & 1) && m_hGdiSprite))
    {
        hr = RecreateSurface(pChannel, fNewSurface, fComplete);
        if (FAILED(hr))
            return TraceHR(hr, 0xCCB);
        fSources = false;
        fBounds = true;
    }

    if ((*pFlags ^ uOldFlags) & 0x80)
    {
        hr = NotifyProtectionChange((m_uSpriteFlags & 0x80) != 0);
        if (FAILED(hr))
            return TraceHR(hr, 0xCE5);
    }
    if ((*pFlags ^ uOldFlags) & 8)
    {
        hr = RefreshSpriteClip(pChannel);
        if (FAILED(hr))
            return TraceHR(hr, 0xCED);
        hr = RefreshDxClip(pChannel, nullptr);
        if (FAILED(hr))
            return TraceHR(hr, 0xCEE);
        fClipsRefreshed = true;
    }
    if ((*pFlags ^ uOldFlags) & 2)
    {
        hr = EnableNcRendering(ComputeNcRendering(), true);
        if (FAILED(hr))
            return TraceHR(hr, 0xCFE);
    }
    if ((*pFlags ^ uOldFlags) & 0x40)
    {
        const CMilWindowManager::DCompWindow *pWindow = g_windowManager.FindDCompWindow(this);
        hr = DuceHelper::Visual_SetCompositingMode(pChannel, m_hNode, GetSpriteCompositingMode(*pFlags),
                                                   pWindow && pWindow->hScale);
        if (FAILED(hr))
            return TraceHR(hr, 0xD13);
    }
    if ((*pFlags ^ uOldFlags) & 0x20)
    {
        hr = DuceHelper::WindowNode_SetComposeOnce(pChannel, m_hNode, (*pFlags >> 5) & 1);
        if (FAILED(hr))
            return TraceHR(hr, 0xD1A);
    }

    // RefreshNodeProperties' result is not looked at.
    if (fSources || fClipsRefreshed || fIgnoreAlphaChanged)
    {
        RefreshNodeProperties(pChannel, true);
        if (fSources)
        {
            hr = NotifyGDISurfaceChange();
            if (FAILED(hr))
                return TraceHR(hr, 0xD2D);
        }
    }
    if (fBounds && m_hNode)
    {
        g_windowManager.ClearRigidTopMove(this);
        hr = UpdateSurfaceOffsets();
        if (FAILED(hr))
            return TraceHR(hr, 0xD3B);
        // PORT10: a window with connected child windows validates its subtree, as 10240's UpdateSprite (0x1800089A0) does
        // for one (its +0x128 count): the children follow it, and its targets' clips are made again. Nothing on Windows 7.
        // On a pure rigid translation where every DX/DComp clip and connection is already cached and either win32k pushes
        // all visible regions (19041+) or the window stays strictly inside the virtual screen, skip redundant subtree
        // validation and tell the immediately following NotifyChildMoveSize(this) to skip DxValidate too.
        // At the end of a synchronized resize the whole subtree, which waited for it, follows (19041's UpdateChildClips
        // 0x18001C8E0). A connected window (a layered child) follows its own sprite too.
        const bool fConnected = g_windowManager.IsDCompConnected(this);
        const bool fHasDComp = fSyncLayoutEnded || fConnected || g_windowManager.HasDCompConnectionsTo(this);
        const bool fHasDx = HasDxContentInSubtree();
        if (fHasDComp || fHasDx)
        {
            const bool fPureTranslation = fMoved && !fConnected && !fSyncLayoutEnded && !fNewSurface && !fClipsRefreshed &&
                dwOldStyle == m_dwStyle && dwOldExStyle == m_dwExStyle &&
                IsRigidRectTranslation(rcOldWindow, m_rcWindow, rcOldClient, m_rcClient);
            bool fSkipValidate = false;
            if (fPureTranslation && AreSubtreeStatesReadyForRigidMove())
            {
                bool fClipsInvariant = !HasUntrackedSubtreeClips();
                if (!fClipsInvariant)
                {
                    const int vx = GetSystemMetrics(SM_XVIRTUALSCREEN);
                    const int vy = GetSystemMetrics(SM_YVIRTUALSCREEN);
                    const int vr = vx + GetSystemMetrics(SM_CXVIRTUALSCREEN);
                    const int vb = vy + GetSystemMetrics(SM_CYVIRTUALSCREEN);
                    fClipsInvariant = rcOldWindow.left >= vx && rcOldWindow.top >= vy && rcOldWindow.right <= vr &&
                        rcOldWindow.bottom <= vb && m_rcWindow.left >= vx && m_rcWindow.top >= vy &&
                        m_rcWindow.right <= vr && m_rcWindow.bottom <= vb;
                }
                if (fClipsInvariant)
                {
                    if (IsChildOfDesktop())
                        g_windowManager.MarkRigidTopSpriteUpdated(this, m_rcWindow);
                    fSkipValidate = true;
                }
            }
            if (!fSkipValidate && fHasDComp)
            {
                if (fSyncLayoutEnded)
                    m_syncLayout = SyncLayoutEnding;
                hr = DxValidateSubtree(pChannel);
                if (fSyncLayoutEnded)
                    m_syncLayout = SyncLayoutNone;
                if (FAILED(hr))
                    return TraceHR(hr, 40163);
            }
        }
    }
    hr = MilChannel_CommitChannel(pChannel);
    if (FAILED(hr))
        TraceHR(hr, 0xD3E);
    return hr;
}

// 0x7FF7198C890 CMilWindowContext::DirtySprite
// Only remote sessions and write-to-screen sprites get here (dwmredir.md section 7). Marshal type 2 tells the bitmap, 3 sends the dirty
// rectangles itself, and any other only collects the regions, to throw them away.
HRESULT CMilWindowContext::DirtySprite(ULONG flags, unsigned __int64 token)
{
    MIL_CHANNEL__ *pChannel = nullptr;
    HRGN hrgnDirty = nullptr;
    HRGN hrgnVisible = nullptr;
    int fUnused = 0;
    RGNDATA *pDirty = nullptr;
    RGNDATA *pVisible = nullptr;
    MilMarshalType::Enum marshalType = static_cast<MilMarshalType::Enum>(0);

    HRESULT hr = GetChannel(&pChannel);
    if (FAILED(hr))
    {
        TraceHR(hr, 0xD5A);
        goto Done;
    }
    if (!m_hNode)
        goto Done;

    if (!(m_uSpriteFlags & 0x20))
    {
        hr = m_pManager->WaitForPendingWriteToScreenUpdates(pChannel);
        if (FAILED(hr))
        {
            TraceHR(hr, 0xD60);
            goto Done;
        }
    }

    hr = MilChannel_GetMarshalType(pChannel, &marshalType);
    if (FAILED(hr))
    {
        TraceHR(hr, 0xD63);
        goto Done;
    }

    if (marshalType == 2)
    {
        if (m_hGdiSprite)
        {
            hr = DuceHelper::WindowRedirection_GdiSpriteBitmap_NotifyDirty(pChannel, m_hGdiSprite, flags, token);
            if (FAILED(hr))
            {
                TraceHR(hr, 0xD72);
                goto Done;
            }
        }
    }
    else if (marshalType == 3)
    {
        // PORT10: gdi32 #1007 takes nine arguments on 10240 (platform/Os.h).
        Os::HLSurfGetDirtyRgn(m_hSurface, token, flags & 1 ? &hrgnDirty : nullptr, flags & 2 ? &hrgnVisible : nullptr,
                              &fUnused);
        if (hrgnDirty)
        {
            hr = HrgnToRgnData(hrgnDirty, &pDirty);
            if (FAILED(hr))
            {
                TraceHR(hr, 0xD83);
                goto Free;
            }
            // nCount is sign-extended before the multiplication is checked.
            const unsigned __int64 cRects = static_cast<unsigned __int64>(static_cast<__int64>(static_cast<int>(pDirty->rdh.nCount)));
            if (cRects > 0x0FFFFFFFFFFFFFFFull)
            {
                hr = c_hrArithmeticOverflow;
                TraceHR(hr, 0xD92);
                goto Free;
            }
            const UINT cbRects = 16 * static_cast<UINT>(cRects);
            MILCMD_WINDOWNODE_ADDDIRTYREGION command = {MilCmdWindowNodeAddDirtyRegion, m_hNode, pDirty->rdh.nCount};
            hr = MilChannel_BeginCommand(pChannel, &command, sizeof(command), cbRects);
            if (FAILED(hr))
            {
                TraceHR(hr, 0xD9B);
                goto Free;
            }
            HRESULT hrAppend = MilChannel_AppendCommandData(pChannel, pDirty->Buffer, cbRects);
            if (FAILED(hrAppend))
                TraceHR(hrAppend, 0xD9F);
            hr = MilChannel_EndCommand(pChannel);
            if (FAILED(hr))
            {
                TraceHR(hr, 0xDA0);
                goto Free;
            }
        }
        if (hrgnVisible && (m_dwFlags & HasSpriteClip))
        {
            hr = HrgnToRgnData(hrgnVisible, &pVisible);
            if (FAILED(hr))
            {
                TraceHR(hr, 0xDA5);
                goto Free;
            }
            hr = UpdateGeometryFromRegionData(pChannel, pVisible, m_hSpriteClip);
            if (FAILED(hr))
            {
                TraceHR(hr, 0xDA8);
                goto Free;
            }
        }
    }
    else
    {
        // PORT10: gdi32 #1007 takes nine arguments on 10240 (platform/Os.h).
        Os::HLSurfGetDirtyRgn(m_hSurface, token, &hrgnDirty, &hrgnVisible, &fUnused);
    }

    if (m_uSpriteFlags & 0x20)
    {
        hr = m_pManager->QueuePendingWriteToScreenUpdate(pChannel);
        if (FAILED(hr))
        {
            TraceHR(hr, 0xDC0);
            goto Free;
        }
    }
    hr = MilChannel_CommitChannel(pChannel);
    if (FAILED(hr))
        TraceHR(hr, 0xDC3);

Free:
    if (pDirty)
        FreeHeap(pDirty);
    if (pVisible)
        FreeHeap(pVisible);
Done:
    if (hrgnDirty)
        DeleteObject(hrgnDirty);
    if (hrgnVisible)
        DeleteObject(hrgnVisible);
    return hr;
}

// ---- Clips (layer 6) ----------------------------------------------------------------------------------------------------------------

// 0x7FF719861A0 CMilWindowContext::CreateEmptyClipRegion
HRESULT CMilWindowContext::CreateEmptyClipRegion(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE *phGeometry)
{
    HMIL_RESOURCE hGeometry = 0;
    RGNDATA data;
    memset(&data, 0, sizeof(data));
    data.rdh.dwSize = sizeof(RGNDATAHEADER);
    HRESULT hr = DuceHelper::CreateOrUpdateGeometryFromRegionData(pChannel, &data, &hGeometry);
    if (FAILED(hr))
    {
        TraceHR(hr, 0xBFB);
        if (hGeometry)
            DuceHelper::ReleaseResource(pChannel, hGeometry);
        return hr;
    }
    *phGeometry = hGeometry;
    return hr;
}

// 0x7FF71985058 CMilWindowContext::GetClipRegion
// No handle means no clip: the window has no region, or one rectangle that is the window itself.
HRESULT CMilWindowContext::GetClipRegion(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE *phGeometry)
{
    SetLastError(0);
    HRGN hrgn = CreateRectRgn(0, 0, 0, 0);
    if (!hrgn)
    {
        HRESULT hrLast = HRESULT_FROM_WIN32(GetLastError());
        if (hrLast >= 0)
            hrLast = CheckGUIHandleQuota(0, E_OUTOFMEMORY, c_hrWin32Error);
        return TraceHR(hrLast, 0xB67);
    }

    HRESULT hr = S_OK;
    RGNDATA *pData = nullptr;
    HMIL_RESOURCE hGeometry = 0;
    // PORT10: a layered child window shows only within its parent: the part of it that win32k calls visible (flag 2), less
    // its siblings above if it clips them (8), as 10240's (0x180009030) asks for and 19041's win32k sends
    // (CVisRgnTrackerProp::UpdateTrackerRegion 0x1C00E7828). 0x20 on 19041: times the scale of a GDI-scaled window.
    UINT uRegionFlags = 1;
    if (IsLayeredChild())
        uRegionFlags |= 2 | (m_dwStyle & WS_CLIPSIBLINGS ? 8 : 0);
    if (Platform::GetOsBuild() >= Platform::c_build19041)
        uRegionFlags |= 0x20;
    const int iType = GetWindowRgnEx(m_hwnd, hrgn, uRegionFlags);
    if (iType == NULLREGION)
    {
        hr = CreateEmptyClipRegion(pChannel, &hGeometry);
        if (FAILED(hr))
        {
            TraceHR(hr, 0xB76);
            goto Failed;
        }
    }
    else if (iType != ERROR)
    {
        hr = HrgnToRgnData(hrgn, &pData);
        if (FAILED(hr))
        {
            TraceHR(hr, 0xB8D);
            goto Free;
        }
        if (pData->rdh.nCount)
        {
            RECT rc;
            rc.left = 0;
            rc.top = 0;
            rc.right = m_rcWindow.right - m_rcWindow.left;
            if (rc.right < 0)
                rc.right = 0;
            rc.bottom = m_rcWindow.bottom - m_rcWindow.top;
            if (rc.bottom < 0)
                rc.bottom = 0;
            if (pData->rdh.nCount != 1 || !EqualRect(reinterpret_cast<const RECT *>(pData->Buffer), &rc))
            {
                hr = DuceHelper::CreateOrUpdateGeometryFromRegionData(pChannel, pData, &hGeometry);
                if (FAILED(hr))
                {
                    TraceHR(hr, 0xBB8);
                    goto Failed;
                }
            }
        }
        else
        {
            hr = CreateEmptyClipRegion(pChannel, &hGeometry);
            if (FAILED(hr))
            {
                TraceHR(hr, 0xBA4);
                goto Failed;
            }
        }
    }
    *phGeometry = hGeometry;
    goto Free;

Failed:
    if (hGeometry)
        DuceHelper::ReleaseResource(pChannel, hGeometry);
Free:
    DeleteObject(hrgn);
    if (pData)
        FreeHeap(pData);
    return hr;
}

// 0x7FF71984E48 CMilWindowContext::RefreshSpriteClip
__declspec(noinline) HRESULT CMilWindowContext::RefreshSpriteClip(MIL_CHANNEL__ *pChannel)
{
    HMIL_RESOURCE hNew = 0;
    HRESULT hr = S_OK;
    if (m_hNode)
    {
        m_dwFlags &= ~HasSpriteClip;
        HMIL_RESOURCE h = 0;
        if ((m_uSpriteFlags & 8) && (m_dwFlags & WindowContextFlags::HasSprite) &&
            (!DuceHelper::IsCrossMachineChannel(pChannel) || (m_uSpriteFlags & 0x20)))
        {
            m_dwFlags |= HasSpriteClip;
            hr = CreateEmptyClipRegion(pChannel, &h);
            if (FAILED(hr))
                return TraceHR(hr, 0x719);
            m_dwFlags &= ~ClipFromWindow;
        }
        else
        {
            hr = GetClipRegion(pChannel, &h);
            if (FAILED(hr))
                return TraceHR(hr, 0x723);
            m_dwFlags &= ~ClipFromWindow;
            m_dwFlags |= h ? ClipFromWindow : 0;
        }
        hNew = h;
    }

    if (hNew != m_hSpriteClip)
    {
        if (m_hSpriteClip)
        {
            hr = DuceHelper::ReleaseResource(pChannel, m_hSpriteClip);
            if (FAILED(hr))
                return TraceHR(hr, 0x734);
        }
        m_hSpriteClip = hNew;
        hr = GetDwmRedirectionClient()->ClipChange(this);
        if (FAILED(hr))
            TraceHR(hr, 0x738);
    }
    if (SUCCEEDED(hr))
        hr = RefreshDCompTargetClip(pChannel);      // PORT10: the targets follow the region (nothing on Windows 7)
    return hr;
}

// 0x7FF71984590 CMilWindowContext::RefreshSpriteClipAndNodeProperties
HRESULT CMilWindowContext::RefreshSpriteClipAndNodeProperties(MIL_CHANNEL__ *pChannel)
{
    HRESULT hr = RefreshSpriteClip(pChannel);
    if (FAILED(hr))
        return TraceHR(hr, 0x670);
    hr = RefreshNodeProperties(pChannel, true);
    if (FAILED(hr))
        TraceHR(hr, 0x671);
    return hr;
}

// 0x7FF71984500 CMilWindowContext::UpdateChildClipRgn
HRESULT CMilWindowContext::UpdateChildClipRgn()
{
    MIL_CHANNEL__ *pChannel = nullptr;
    HRESULT hr = GetChannel(&pChannel);
    if (FAILED(hr))
        return TraceHR(hr, 0xB43);
    if ((!(m_dwFlags & HasSpriteClip) && (m_dwFlags & Win32Window)) || !(m_dwFlags & WindowContextFlags::HasSprite) ||
        DuceHelper::IsCrossMachineChannel(pChannel))
    {
        hr = RefreshSpriteClipAndNodeProperties(pChannel);
        if (FAILED(hr))
            return TraceHR(hr, 0xB49);
        hr = MilChannel_CommitChannel(pChannel);
        if (FAILED(hr))
            TraceHR(hr, 0xB4A);
    }
    return hr;
}

// ---- The DX tree, as far as a bound swap chain reaches it: each is on the GDI tapes, so it is layer 6's and not 7's ------------------

// 0x7FF71984C74 CMilWindowContext::IsDxClipRgnPollingRequired
BOOL CMilWindowContext::IsDxClipRgnPollingRequired() const
{
    if (m_dwFlags & FlipModelSurface)
        return TRUE;
    return m_pPresentParameters || (m_dwFlags & LogicalSurface) || m_uDxClipMode == 1;
}

// 0x7FF71988C50 CMilWindowContext::IsDestroyingTopLevelAncestor
bool CMilWindowContext::IsDestroyingTopLevelAncestor()
{
    CMilWindowContext *pTop = FindTopLevelAncestor();
    return pTop && (!IsWindow(pTop->m_hwnd) || IsWindowInDestroy(pTop->m_hwnd));
}

// 0x7FF71984C08 CMilWindowContext::RefreshDxClip
// A window with nothing to poll loses its clip.
__declspec(noinline) HRESULT CMilWindowContext::RefreshDxClip(MIL_CHANNEL__ *pChannel, bool *pfChanged)
{
    HRESULT hr = S_OK;
    bool fChanged = false;
    if (IsDxClipRgnPollingRequired())
    {
        if (!IsDestroyingTopLevelAncestor() && m_hNode)
        {
            HMIL_RESOURCE hClip = 0;
            hr = DxCreateClip(pChannel, &hClip);
            if (FAILED(hr))
                return TraceHR(hr, 0x75F);
            if (hClip && hClip != m_hDxClip)
            {
                if (m_hDxClip)
                {
                    hr = DuceHelper::ReleaseResource(pChannel, m_hDxClip);
                    if (FAILED(hr))
                    {
                        g_windowManager.ClearDxClipCache(this);
                        return TraceHR(hr, 0x76A);
                    }
                }
                m_hDxClip = hClip;
                fChanged = true;
            }
        }
    }
    else if (m_hDxClip)
    {
        hr = DuceHelper::ReleaseResource(pChannel, m_hDxClip);
        if (FAILED(hr))
            return TraceHR(hr, 0x77C);
        m_hDxClip = 0;
        g_windowManager.ClearDxClipCache(this);
        fChanged = true;
    }
    if (pfChanged)
        *pfChanged = fChanged;
    return hr;
}

// PORT10: 19041+ UpdateVisRgn type 1 pushed a new visible region for a DX swap-chain window; refresh and commit if changed.
HRESULT CMilWindowContext::RefreshDxClipAndCommit()
{
    if (!m_hNode || !(m_dwFlags & HasDxContent) || IsSynchronizedLayoutInProgress())
        return S_OK;
    MIL_CHANNEL__ *pChannel = nullptr;
    HRESULT hr = GetChannel(&pChannel);
    if (FAILED(hr))
        return TraceHR(hr, 40211);
    bool fChanged = false;
    hr = RefreshDxClip(pChannel, &fChanged);
    if (FAILED(hr))
        return TraceHR(hr, 40212);
    if (fChanged)
    {
        hr = RefreshNodeProperties(pChannel, true);
        if (FAILED(hr))
            return TraceHR(hr, 40213);
        hr = DuceHelper::WindowNode_NotifyVisRgnUpdate(pChannel, m_hNode);
        if (FAILED(hr))
            return TraceHR(hr, 40214);
        hr = MilChannel_CommitChannel(pChannel);
        if (FAILED(hr))
            TraceHR(hr, 40215);
    }
    return hr;
}

// 0x7FF71988E20 CMilWindowContext::GetWindowVisibleRegion
// *phrgn is left alone on a failure, and null means "nothing visible".
HRESULT CMilWindowContext::GetWindowVisibleRegion(HRGN *phrgn)
{
    static const LONG c_rgExpected[] = {(LONG)0x80070578};  // 0x7FF7199C054, ERROR_INVALID_WINDOW_HANDLE

    HRESULT hr = S_OK;
    HRGN hrgn = nullptr;
    HDC hdc = GetDC(m_hwnd);
    if (!hdc)
    {
        *phrgn = nullptr;
    }
    else
    {
        SetLastError(0);
        hrgn = CreateRectRgn(0, 0, 0, 0);
        if (!hrgn)
        {
            hr = HRESULT_FROM_WIN32(GetLastError());
            if (hr >= 0)
                hr = CheckGUIHandleQuota(0, E_OUTOFMEMORY, c_hrWin32Error);
            MilInstrumentationCheckHR(5, c_rgExpected, 1, hr, 0x83B);
        }
        else if ((m_dwFlags & WindowContextFlags::HasSprite) && !(m_uSpriteFlags & 2))
        {
            if (!GetWindowRgnEx(m_hwnd, hrgn, 1))
            {
                DeleteObject(hrgn);
                SetLastError(0);
                hrgn = CreateRectRgnIndirect(&m_rcWindow);
                if (!hrgn)
                {
                    hr = HRESULT_FROM_WIN32(GetLastError());
                    if (hr >= 0)
                        hr = CheckGUIHandleQuota(0, E_OUTOFMEMORY, c_hrWin32Error);
                    MilInstrumentationCheckHR(5, c_rgExpected, 1, hr, 0x84E);
                }
            }
            if (hrgn)
            {
                *phrgn = hrgn;
                hrgn = nullptr;
            }
        }
        else if (GetRandomRgn(hdc, hrgn, SYSRGN) == 1)
        {
            *phrgn = hrgn;
            hrgn = nullptr;
        }
        else
        {
            *phrgn = nullptr;
        }
    }
    if (hdc)
        ReleaseDC(m_hwnd, hdc);
    if (hrgn)
        DeleteObject(hrgn);
    return hr;
}

// 0x7FF71988CA8 CMilWindowContext::DxCreateClip
// The region in screen coordinates, moved to the content's origin. A ghost's empty region leaves *phClip at 0, which is no change.
// PORT10: on 19041+ where win32k pushes the visible region (0x4F000027, type 1, in window coordinates), use it directly
// without calling GetDC/GetRandomRgn/ReleaseDC under win32k's lock (19041 dwmredir CWindowContext::DxCreateClip 0x18000CE24).
// On every build, if the resulting clip matches the cached RGNDATA (or empty clip) already in m_hDxClip, reuse m_hDxClip.
HRESULT CMilWindowContext::DxCreateClip(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE *phClip)
{
    HMIL_RESOURCE hClip = 0;
    HRGN hrgn = nullptr;
    RGNDATA *pData = nullptr;
    HRESULT hr = S_OK;
    bool fEmpty = false;

    HRGN hrgnReported = !(m_dwFlags & LogicalSurface) ? g_windowManager.GetDxReportedRgn(this) : nullptr;
    if (hrgnReported)
    {
        RECT rcBox;
        CMilWindowContext *pTop;
        if (GetRgnBox(hrgnReported, &rcBox) == NULLREGION)
        {
            if ((pTop = FindTopLevelAncestor()) != nullptr && GhostWindowFromHungWindow(pTop->m_hwnd))
            {
                *phClip = 0;
                return S_OK;
            }
            fEmpty = true;
        }
        else
        {
            hr = HrgnToRgnData(hrgnReported, &pData);
            if (FAILED(hr))
            {
                TraceHR(hr, 0x8D2);
                goto Done;
            }
            MARGINS margins;
            GetClientMargins(&margins);
            if (margins.cxLeftWidth || margins.cyTopHeight)
            {
                OffsetRect(&pData->rdh.rcBound, -margins.cxLeftWidth, -margins.cyTopHeight);
                RECT *prc = reinterpret_cast<RECT *>(pData->Buffer);
                for (DWORD i = 0; i < pData->rdh.nCount; ++i)
                    OffsetRect(&prc[i], -margins.cxLeftWidth, -margins.cyTopHeight);
            }
        }
    }
    else
    {
        hr = GetWindowVisibleRegion(&hrgn);
        if (FAILED(hr))
        {
            TraceHR(hr, 0x889);
            goto Done;
        }
        if (hrgn)
        {
            RECT rcBox;
            CMilWindowContext *pTop;
            if (GetRgnBox(hrgn, &rcBox) == NULLREGION && (pTop = FindTopLevelAncestor()) != nullptr &&
                GhostWindowFromHungWindow(pTop->m_hwnd))
            {
                *phClip = 0;
                goto Done;
            }
            if (m_dwFlags & LogicalSurface)
            {
                // The original does not initialise the rectangle, so a failed GetWindowRect offsets the region by what the stack held
                // (0x7FF7198E9B4). Here it is 0.
                HRGN hrgnDx = nullptr;
                RECT rcShared = {};
                ReadWindowRect(&rcShared);
                if (!DwmGetDxRgn(m_hwnd, 32, &hrgnDx) || !hrgnDx)
                {
                    *phClip = 0;
                    goto Done;
                }
                DeleteObject(hrgn);
                hrgn = hrgnDx;
                OffsetRgn(hrgn, rcShared.left, rcShared.top);
            }
            RECT rc = {};
            ReadWindowRect(&rc);
            MARGINS margins;
            GetClientMargins(&margins);
            OffsetRgn(hrgn, -(rc.left + margins.cxLeftWidth), -(rc.top + margins.cyTopHeight));
            hr = HrgnToRgnData(hrgn, &pData);
            if (FAILED(hr))
            {
                TraceHR(hr, 0x8D2);
                goto Done;
            }
        }
        else
        {
            fEmpty = true;
        }
    }

    if (fEmpty)
    {
        if (m_hDxClip && g_windowManager.MatchesDxClipCache(this, true, nullptr, 0))
        {
            *phClip = m_hDxClip;
            goto Done;
        }
        hr = CreateEmptyClipRegion(pChannel, &hClip);
        if (FAILED(hr))
            goto Done;
        g_windowManager.SetDxClipCache(this, true, nullptr, 0);
        *phClip = hClip;
    }
    else
    {
        const UINT cbData = sizeof(RGNDATAHEADER) + pData->rdh.nCount * sizeof(RECT);
        if (m_hDxClip && g_windowManager.MatchesDxClipCache(this, false, pData, cbData))
        {
            *phClip = m_hDxClip;
            goto Done;
        }
        hr = DuceHelper::CreateOrUpdateGeometryFromRegionData(pChannel, pData, &hClip);
        if (FAILED(hr))
        {
            TraceHR(hr, 0x8E0);
            goto Done;
        }
        g_windowManager.SetDxClipCache(this, false, &pData, cbData);
        *phClip = hClip;
    }

Done:
    if (hrgn)
        DeleteObject(hrgn);
    if (pData)
        FreeHeap(pData);
    return hr;
}

// 0x7FF71988278 CMilWindowContext::DxUpdateRects
// From win32k itself. A window with a sprite has its window rectangle from UpdateSprite, and takes only the client's.
void CMilWindowContext::DxUpdateRects()
{
    RECT rcClient = {};
    ReadClientRect(&rcClient);
    const bool fSprite = (m_dwFlags & WindowContextFlags::HasSprite) != 0;
    m_rcClient = rcClient;
    if (!fSprite)
    {
        RECT rcWindow = {};
        ReadWindowRect(&rcWindow);
        m_rcWindow = rcWindow;
        UpdateClientRect(&rcClient);
        NotifyClientRectChange();
    }
}

// 0x7FF71988550 CMilWindowContext::GetDxOffset
// From the host's content to this window's.
void CMilWindowContext::GetDxOffset(int *px, int *py)
{
    RECT rc = {};
    RECT rcHost = {};
    MARGINS margins;
    ReadWindowRect(&rc);
    m_pDxHost->ReadWindowRect(&rcHost);
    GetClientMargins(&margins);
    rc.left += margins.cxLeftWidth;
    rc.top += margins.cyTopHeight;
    m_pDxHost->GetClientMargins(&margins);
    *px = rc.left - (margins.cxLeftWidth + rcHost.left);
    *py = rc.top - (margins.cyTopHeight + rcHost.top);
}

// 0x7FF71988380 CMilWindowContext::RefreshTransform
HRESULT CMilWindowContext::RefreshTransform(MIL_CHANNEL__ *pChannel)
{
    if (!(m_dwFlags & DxChild) && !m_hDxTransform)
        return S_OK;

    HRESULT hr = S_OK;
    HMIL_RESOURCE hTransform = 0;
    bool fHasOffset = false;
    int x = 0;
    int y = 0;
    if (m_hNode)
    {
        if (m_pDxHost)
        {
            GetDxOffset(&x, &y);
            fHasOffset = true;
            if (g_windowManager.MatchesDxTransformCache(this, x, y) && ((x == 0 && y == 0) == (m_hDxTransform == 0)))
                return S_OK;
            if (x || y)
            {
                hr = DuceHelper::CreateTranslateTransform(pChannel, x, y, &hTransform);
                if (FAILED(hr))
                {
                    TraceHR(hr, 0x7BC);
                    goto Done;
                }
            }
        }
        hr = DuceHelper::Visual_SetTransform(pChannel, m_hNode, hTransform);
        if (FAILED(hr))
        {
            TraceHR(hr, 0x7C6);
            goto Done;
        }
    }
    if (m_hDxTransform)
    {
        hr = DuceHelper::ReleaseResource(pChannel, m_hDxTransform);
        if (FAILED(hr))
        {
            TraceHR(hr, 0x7CF);
            goto Done;
        }
    }
    m_hDxTransform = hTransform;
    if (fHasOffset)
        g_windowManager.SetDxTransformCache(this, x, y);
    else
        g_windowManager.ClearDxTransformCache(this);

Done:
    if (FAILED(hr) && hTransform)
        DuceHelper::ReleaseResource(pChannel, hTransform);
    return hr;
}

// PORT10: not in the original. The window whose node a DX child's hangs under: its top-level window, or a layered child
// window between the two, whose node is scaled and clipped for all below it.
CMilWindowContext *CMilWindowContext::FindDxHost()
{
    CMilWindowContext *pHost = FindTopLevelAncestor();
    if (!pHost)
        return nullptr;
    for (CMilWindowContext *p = m_pParent; p && p != pHost; p = p->m_pParent)
    {
        if (p->IsLayeredChild())
            return p;
    }
    return pHost;
}

// 0x7FF719888D4 CMilWindowContext::DxConnectChild
// The child's node goes under the top-level window's, at the front.
HRESULT CMilWindowContext::DxConnectChild(MIL_CHANNEL__ *pChannel)
{
    if ((m_dwFlags & DxChild) || !m_hNode)
        return S_OK;
    CMilWindowContext *pTop = FindDxHost();
    if (!pTop)
        return S_OK;

    HRESULT hr = pTop->EnsureWindowRootNode();
    if (FAILED(hr))
        return TraceHR(hr, 0x91D);
    hr = GetDwmRedirectionClient()->ForceDisconnectClientNode(this);
    if (FAILED(hr))
        return TraceHR(hr, 0x91F);
    hr = DuceHelper::Visual_InsertChildAt(pChannel, pTop->m_hNode, m_hNode, 0);
    if (FAILED(hr))
        return TraceHR(hr, 0x924);
    hr = pTop->m_rgDxChildren.Add(this);
    if (FAILED(hr))
        return TraceHR(hr, 0x926);
    m_dwFlags |= DxChild;
    m_pDxHost = pTop;
    hr = pTop->NotifyDXContentChange();
    if (FAILED(hr))
        TraceHR(hr, 0x92B);
    return hr;
}

// 0x7FF71988A48 CMilWindowContext::DxDisconnectChild
__declspec(noinline) HRESULT CMilWindowContext::DxDisconnectChild(MIL_CHANNEL__ *pChannel)
{
    if (!(m_dwFlags & DxChild) || !m_pDxHost || !m_pDxHost->m_hNode)
        return S_OK;

    HRESULT hr = DuceHelper::Visual_RemoveChild(pChannel, m_pDxHost->m_hNode, m_hNode);
    if (FAILED(hr))
        return TraceHR(hr, 0x949);

    SetLastError(0);
    DynArray<CMilWindowContext *> &children = m_pDxHost->m_rgDxChildren;
    UINT i = 0;
    while (i < children.m_cCount && children[i] != this)
        ++i;
    if (i >= children.m_cCount)
        return TraceHR(HrFromLastError(), 0x94B);
    for (; i + 1 < children.m_cCount; ++i)
        children[i] = children[i + 1];
    --children.m_cCount;

    hr = m_pDxHost->NotifyDXContentChange();
    if (FAILED(hr))
        return TraceHR(hr, 0x94D);
    m_pDxHost = nullptr;
    m_dwFlags &= ~DxChild;
    g_windowManager.ClearDxTransformCache(this);
    return hr;
}

// 0x7FF7198535C CMilWindowContext::DxClientGlassUpdated
__declspec(noinline) void CMilWindowContext::DxClientGlassUpdated()
{
    if (!(m_dwFlags & HasDxContent))
        return;
    if (!m_pPresentParameters &&
        (m_fBlurBehind || m_marginsGlass.cxLeftWidth > 0 || m_marginsGlass.cxRightWidth > 0 || m_marginsGlass.cyTopHeight > 0 || m_marginsGlass.cyBottomHeight > 0))
    {
        return;
    }
    if (HasAlphaChannel(m_formatDx))
        InvalidateRect(m_hwnd, nullptr, FALSE);
}

// 0x7FF719890D0 CMilWindowContext::ConnectDxRedirectionResource
HRESULT CMilWindowContext::ConnectDxRedirectionResource()
{
    MIL_CHANNEL__ *pChannel = nullptr;
    HRESULT hr = GetChannel(&pChannel);
    if (FAILED(hr))
        return TraceHR(hr, 0x4D7);

    if (!(m_dwFlags & HasDxContent))
    {
        m_dwFlags |= HasDxContent;
        DxUpdateRects();
        if (IsChildOfDesktop())
        {
            hr = NotifyDXContentChange();
            if (FAILED(hr))
                return TraceHR(hr, 0x4E4);
        }
        else if (VerifyLinked())
        {
            m_dwFlags |= DxConnected;
            hr = DxConnectChild(pChannel);
            if (FAILED(hr))
                return TraceHR(hr, 0x4ED);
            hr = RefreshTransform(pChannel);
            if (FAILED(hr))
                return TraceHR(hr, 0x4EE);
        }
    }

    bool fChanged = false;
    hr = RefreshDxClip(pChannel, &fChanged);
    if (FAILED(hr))
        return TraceHR(hr, 0x4F5);
    if (fChanged)
    {
        hr = RefreshNodeProperties(pChannel, true);
        if (FAILED(hr))
            TraceHR(hr, 0x4F9);
    }
    return hr;
}

// 0x7FF719891F0 CMilWindowContext::DxBindSwapChain
// Null unbinds. win32k sends a bind for a swap chain at each start, so this runs in GDI sessions too.
HRESULT CMilWindowContext::DxBindSwapChain(unsigned __int64 hSwapChain)
{
    MIL_CHANNEL__ *pChannel = nullptr;
    HMIL_RESOURCE hSurface = 0;
    HRESULT hr = GetChannel(&pChannel);
    if (FAILED(hr))
        return TraceHR(hr, 0x5C1);
    hr = EnsureWindowRootNode();
    if (FAILED(hr))
        return TraceHR(hr, 0x5C3);

    if (hSwapChain)
    {
        hr = DuceHelper::DxFlipModelSurface_Create(pChannel, hSwapChain, &hSurface);
        if (FAILED(hr))
        {
            TraceHR(hr, 0x5C9);
            goto Failed;
        }
        m_dwFlags |= FlipModelSurface;
        m_uDxClipMode = 1;
        hr = ConnectDxRedirectionResource();
        if (FAILED(hr))
        {
            TraceHR(hr, 0x5CE);
            goto Failed;
        }
    }

    hr = DuceHelper::WindowNode_SetDxFlipModelSurface(pChannel, m_hNode, hSurface);
    if (FAILED(hr))
    {
        TraceHR(hr, 0x5D3);
        goto Failed;
    }
    if (m_hFlipModelSurface)
    {
        hr = DuceHelper::ReleaseResource(pChannel, m_hFlipModelSurface);
        if (FAILED(hr))
        {
            TraceHR(hr, 0x5DB);
            goto Failed;
        }
    }
    m_hFlipModelSurface = hSurface;
    hSurface = 0;
    if (m_hFlipModelSurface)
        return hr;
    m_uDxClipMode = 0;
    m_dwFlags &= ~FlipModelSurface;
    g_windowManager.ClearDxReportedRgn(this);

Failed:
    if (hSurface)
        DuceHelper::ReleaseResource(pChannel, hSurface);
    return hr;
}

// PORT10: OpenDWM's FlipEx content (docs/win10-plan.md section 4, "Windowed DX content on 10240"), as 10240's
// CWindowContext::DxBindSwapChain (0x18000C2BC): Windows 7's flip-model steps of DxBindSwapChain (the DX clip that follows
// the window's DX region, and its DX content for udwm and for its parent's node), then the swap chain's composition
// surface for dwmcore (WINDOWNODE_SETCOMPOSITIONSURFACE) in place of a flip-model surface. 0 unbinds, as Windows 7's.
HRESULT CMilWindowContext::DxBindCompositionSurface(HANDLE hSurface)
{
    MIL_CHANNEL__ *pChannel = nullptr;
    HRESULT hr = GetChannel(&pChannel);
    if (SUCCEEDED(hr))
        hr = EnsureWindowRootNode();
    if (SUCCEEDED(hr) && hSurface)
    {
        m_dwFlags |= FlipModelSurface;
        m_uDxClipMode = 1;
        hr = ConnectDxRedirectionResource();
    }
    if (SUCCEEDED(hr))
        hr = DuceHelper::WindowNode_SetCompositionSurface(pChannel, m_hNode, hSurface);
    if (FAILED(hr))
    {
        if (hSurface)
            CloseHandle(hSurface);
        return TraceHR(hr, 40202);
    }
    if (!hSurface)
    {
        m_uDxClipMode = 0;
        m_dwFlags &= ~FlipModelSurface;
        g_windowManager.ClearDxReportedRgn(this);
    }
    hr = MilChannel_CommitChannel(pChannel);
    if (FAILED(hr))
        TraceHR(hr, 40203);
    return hr;
}

// ---- The shared surface ring (layer 7) -----------------------------------------------------------------------------------------------

namespace
{
    const HRESULT c_hrNotReadyForDx = (HRESULT)0x88982F0C;      // not linked, or the desktop
    const HRESULT c_hrRemoteChannel = (HRESULT)0x88980092;      // the channel crosses machines
    const HRESULT c_hrOtherThread = (HRESULT)0x88980095;        // another thread holds the outstanding surface: try again

    const LONG c_rgSharedSurfaceExpected[] = {c_hrNotReadyForDx, c_hrRemoteChannel, E_PENDING, E_INVALIDARG,                 // 0x7FF71997C38
                                              (LONG)0x88980091, c_hrOtherThread, (LONG)0x8898009A, (LONG)0x8898009E};
    const LONG c_rgReadyExpected[] = {c_hrNotReadyForDx, c_hrRemoteChannel};                                                // 0x7FF71998DC8
    const LONG c_rgEnsureExpected[] = {E_PENDING, c_hrNotReadyForDx, c_hrRemoteChannel, (LONG)0x8898009A};                   // 0x7FF71998DD0

    HRESULT TraceSharedSurface(HRESULT hr, UINT line)
    {
        MilInstrumentationCheckHR(5, c_rgSharedSurfaceExpected, ARRAYSIZE(c_rgSharedSurfaceExpected), hr, line);
        return hr;
    }

    HRESULT TraceEnsure(HRESULT hr, UINT line)
    {
        MilInstrumentationCheckHR(5, c_rgEnsureExpected, ARRAYSIZE(c_rgEnsureExpected), hr, line);
        return hr;
    }

    HRESULT TraceReady(HRESULT hr, UINT line)
    {
        MilInstrumentationCheckHR(5, c_rgReadyExpected, ARRAYSIZE(c_rgReadyExpected), hr, line);
        return hr;
    }
}

// 0x7FF7198A8D8 CMilWindowContext::GetSharedSurfaceHandle
// 0x80000001. The window has DX content from here on, whatever the outcome.
HRESULT CMilWindowContext::GetSharedSurfaceHandle(DWORD dwProcessId, DWORD dwThreadId, LUID luidAdapter, HMONITOR hMonitor, UINT flags,
                                                  DXGI_FORMAT *pFormat, void **phSurface, unsigned __int64 *puUpdate)
{
    MIL_CHANNEL__ *pChannel = nullptr;
    HRESULT hr = GetChannel(&pChannel);
    if (FAILED(hr))
        return TraceSharedSurface(hr, 0x3CC);
    hr = ReadyForDx(pChannel);
    if (FAILED(hr))
        return TraceSharedSurface(hr, 0x3CF);
    m_dwFlags |= HasDxContent;
    hr = InternalGetSharedSurfaceHandle(pChannel, dwProcessId, dwThreadId, luidAdapter, hMonitor, flags, pFormat, phSurface, puUpdate);
    if (FAILED(hr))
        return TraceSharedSurface(hr, 0x3E1);
    hr = MilChannel_CommitChannel(pChannel);
    if (FAILED(hr))
        TraceSharedSurface(hr, 0x3E3);
    return hr;
}

// 0x7FF7198A6CC CMilWindowContext::ReadyForDx
HRESULT CMilWindowContext::ReadyForDx(MIL_CHANNEL__ *pChannel)
{
    if (DuceHelper::IsCrossMachineChannel(pChannel))
    {
        MilInstrumentationCheckHR(5, c_rgReadyExpected, ARRAYSIZE(c_rgReadyExpected), c_hrRemoteChannel, 0x1FC);
        return c_hrRemoteChannel;
    }
    if (!VerifyLinked() || (m_dwFlags & Desktop))
    {
        MilInstrumentationCheckHR(5, c_rgReadyExpected, ARRAYSIZE(c_rgReadyExpected), c_hrNotReadyForDx, 0x20B);
        return c_hrNotReadyForDx;
    }
    return S_OK;
}

// 0x7FF7198A9CC CMilWindowContext::InternalGetSharedSurfaceHandle
// The DX image follows the window's size and format first. One surface is outstanding at a time, and only the thread that asked for it may
// ask again, which gives the first one back. The surface gets a reference of its own (dwmredir.md section 11, item 1: a failed AddRef still
// hands it out, with no record). The process id is not used.
HRESULT CMilWindowContext::InternalGetSharedSurfaceHandle(MIL_CHANNEL__ *pChannel, DWORD, DWORD dwThreadId, LUID luidAdapter, HMONITOR hMonitor,
                                                          UINT flags, DXGI_FORMAT *pFormat, void **phSurface, unsigned __int64 *puUpdate)
{
    void *hSurface = nullptr;
    DXGI_FORMAT format = DXGI_FORMAT_UNKNOWN;
    unsigned __int64 uUpdate = 0;

    if (!m_fPlayingVideo && (flags & 2))
    {
        m_fPlayingVideo = true;
        m_pManager->PlayingVideo(true);
    }

    HRESULT hr = DxResizeMove(pChannel, pFormat);
    if (FAILED(hr))
        return TraceSharedSurface(hr, 0x345);

    if (m_hOutstandingSurface)
    {
        if (dwThreadId != m_dwOutstandingThread)
            return TraceSharedSurface(c_hrOtherThread, 0x356);
        hr = ReleaseOutstandingSharedSurface(pChannel);
        if (FAILED(hr))
            return TraceSharedSurface(hr, 0x35A);
    }

    if (!m_hDxImage)
        return TraceSharedSurface(E_PENDING, 0x362);
    if (m_pSharedHandleManager && m_pSharedHandleManager->GetFlipChain() != m_hDxImage)
        m_fRecreateManager = true;

    SharedDisplaySurfaceFlags sharedFlags;
    sharedFlags.flags = (flags & 8) ? 8 : 0;
    if (hMonitor)
        sharedFlags.flags |= 0x80000000;
    hr = EnsureSharedHandleManager(pChannel, pFormat, sharedFlags);
    if (FAILED(hr))
        return TraceSharedSurface(hr, 0x384);

    hr = m_pSharedHandleManager->GetSharedHandle(pChannel, luidAdapter, hMonitor, (flags & 1) != 0, sharedFlags, &hSurface, &format, &uUpdate);
    if (FAILED(hr))
        return TraceSharedSurface(hr, 0x391);

    *phSurface = hSurface;
    *pFormat = format;
    *puUpdate = uUpdate;
    if (SUCCEEDED(DuceHelper::AddRefResource(pChannel, m_hDxImage)))
    {
        m_dwOutstandingThread = dwThreadId;
        m_hOutstandingSurface = m_hDxImage;
        m_rcOutstanding = m_rcWindow;
    }
    return hr;
}

// 0x7FF7198A71C CMilWindowContext::EnsureSharedHandleManager
// A window without a DX image gets one first, if it has DX content. A manager for an older image, or one marked for recreation, is replaced.
HRESULT CMilWindowContext::EnsureSharedHandleManager(MIL_CHANNEL__ *pChannel, DXGI_FORMAT *pFormat, SharedDisplaySurfaceFlags flags)
{
    DXGI_FORMAT formatLocal = DXGI_FORMAT_UNKNOWN;
    DXGI_FORMAT *pFormatUsed = pFormat ? pFormat : &formatLocal;
    HRESULT hr = S_OK;

    if (!m_hDxImage)
    {
        if (m_dwFlags & HasDxContent)
        {
            hr = DxResizeMove(pChannel, pFormatUsed);
            if (FAILED(hr))
                return TraceEnsure(hr, 0x168F);
        }
        if (!m_hDxImage)
            return TraceEnsure(E_PENDING, 0x1695);
    }

    if (m_fRecreateManager || (m_pSharedHandleManager && m_hDxImage != m_pSharedHandleManager->GetFlipChain()))
    {
        hr = DestroySharedHandleManager(pChannel);
        if (FAILED(hr))
            return TraceEnsure(hr, 0x169F);
    }

    if (!m_pSharedHandleManager)
    {
        hr = CDxSharedHandleManager::Create(pChannel, flags, &m_rcWindow, m_hDxImage, m_hNode, &m_pSharedHandleManager);
        if (FAILED(hr))
            TraceEnsure(hr, 0x16A8);
    }
    return hr;
}

// 0x7FF7198A7A4 CMilWindowContext::DxResizeMove
// The DX image is made again when the window's size, as user32 has it now, or the format has changed. A DX child is connected to its host
// then. A child's bounds are sent when the image was made again or the window has moved. GetWindowRect's failure leaves an empty rectangle.
HRESULT CMilWindowContext::DxResizeMove(MIL_CHANNEL__ *pChannel, DXGI_FORMAT *pFormat)
{
    RECT rc = {};
    bool fRecreated = false;
    ReadWindowRect(&rc);
    const UINT cx = rc.right - rc.left;
    const UINT cy = rc.bottom - rc.top;
    const bool fMoved = rc.left != m_rcWindow.left || rc.top != m_rcWindow.top;
    DxUpdateRects();
    ChooseBltModelSurfacePixelFormat(pFormat);

    HRESULT hr = S_OK;
    if (!m_hDxImage || cx != m_cxDx || cy != m_cyDx || *pFormat != m_formatDx)
    {
        hr = DxRecreateSurface(pChannel, cx, cy, *pFormat);
        if (FAILED(hr))
            return TraceHR(hr, 0x241);
        if (!IsChildOfDesktop())
        {
            m_dwFlags |= DxConnected;
            hr = DxConnectChild(pChannel);
            if (FAILED(hr))
                return TraceHR(hr, 0x246);
            hr = RefreshTransform(pChannel);
            if (FAILED(hr))
                return TraceHR(hr, 0x247);
        }
        hr = MilChannel_CommitChannel(pChannel);
        if (FAILED(hr))
            return TraceHR(hr, 0x24A);
        fRecreated = true;
    }

    if (!IsChildOfDesktop() && (fRecreated || fMoved) && m_hNode)
    {
        RECT rcContent;
        GetContentRect(&rcContent);
        hr = DuceHelper::WindowNode_SetBounds(pChannel, m_hNode, &m_rcWindow, &m_rcClient, &rcContent);
    }
    return hr;
}

// 0x7FF7198A8B0 CMilWindowContext::ChooseBltModelSurfacePixelFormat
// Alpha for a top-level window with glass in its client area and no present parameters.
HRESULT CMilWindowContext::ChooseBltModelSurfacePixelFormat(DXGI_FORMAT *pFormat)
{
    if (IsChildOfDesktop() && !m_pPresentParameters &&
        (m_fBlurBehind || m_marginsGlass.cxLeftWidth > 0 || m_marginsGlass.cxRightWidth > 0 || m_marginsGlass.cyTopHeight > 0 ||
         m_marginsGlass.cyBottomHeight > 0))
        *pFormat = DXGI_FORMAT_B8G8R8A8_UNORM;
    else
        *pFormat = DXGI_FORMAT_B8G8R8X8_UNORM;
    return S_OK;
}

// 0x7FF7198B4FC CMilWindowContext::DxRecreateSurface
// Replaces the DX image with a flip chain of the new size. The old image goes, and with it the outstanding surface (its result is not
// looked at). With present parameters, the chain gets them again, starting from the refresh the timing reports (layer 8). A size of zero
// stops after the release.
HRESULT CMilWindowContext::DxRecreateSurface(MIL_CHANNEL__ *pChannel, UINT cx, UINT cy, DXGI_FORMAT format)
{
    if (EtwEnabled(RedirDxResize_Info))
    {
        Template_pqqpqqp(Microsoft_Windows_Dwm_RedirHandle, &RedirDxResize_Info, m_hwnd, m_cxDx, m_cyDx, reinterpret_cast<const void *>((INT_PTR)m_formatDx), cx, cy,
                         reinterpret_cast<const void *>((INT_PTR)format));
    }

    DWM_PRESENT_PARAMETERS parameters;
    memset(&parameters, 0, sizeof(parameters));
    if (m_pPresentParameters)
        memcpy(&parameters, m_pPresentParameters, sizeof(parameters));

    HRESULT hr = S_OK;
    if (m_hDxImage)
    {
        if (m_pPresentParameters)
        {
            struct
            {
                UINT cbSize;
                BYTE rgb[0x138];
            } timing;
            timing.cbSize = 0x13C;
            memset(timing.rgb, 0, sizeof(timing.rgb));
            if (SUCCEEDED(GetCompositionTimingInfo(reinterpret_cast<_DWM_TIMING_INFO_EX *>(&timing))))
                memcpy(&parameters.cRefreshStart, timing.rgb + 0xE8, sizeof(parameters.cRefreshStart));
        }
        hr = DuceHelper::ReleaseResource(pChannel, m_hDxImage);
        if (FAILED(hr))
            return TraceHR(hr, 0xFB6);
        m_hDxImage = 0;
        ReleaseOutstandingSharedSurface(pChannel);
    }

    m_cxDx = cx;
    m_cyDx = cy;
    if (!cx || !cy)
        return hr;

    MARGINS margins;
    GetClientMargins(&margins);
    hr = EnsureWindowRootNode();
    if (FAILED(hr))
        return TraceHR(hr, 0xFC4);
    hr = DuceHelper::WindowRedirection_FlipChain_Create(pChannel, format, cx, cy, margins, &m_hDxImage);
    if (FAILED(hr))
        return TraceHR(hr, 0xFCB);
    if (m_pPresentParameters)
    {
        parameters.fQueue = -parameters.fQueue;
        hr = SetPresentParametersInternal(pChannel, &parameters);
        if (FAILED(hr))
            return TraceHR(hr, 0xFD3);
    }
    if (m_formatDx != format)
    {
        m_formatDx = format;
        hr = DuceHelper::WindowNode_SetDxAlpha(pChannel, m_hNode, HasAlphaChannel(format));
        if (FAILED(hr))
            return TraceHR(hr, 0xFDC);
    }
    hr = RefreshDxClip(pChannel, nullptr);
    if (FAILED(hr))
        return TraceHR(hr, 0xFDF);
    hr = RefreshNodeProperties(pChannel, true);
    if (FAILED(hr))
        TraceHR(hr, 0xFE1);
    return hr;
}

// 0x7FF71993008 CMilWindowContext::SetPresentParametersInternal
// The window counts as having DX content from here on. A DX image gets the parameters after its node's DX updates are flushed, and the
// flip chain's answer 0x08980004 asks for a new ring. The copy is replaced, or dropped when the parameters are not queued, and the DX clip
// follows: queued parameters make it polled.
HRESULT CMilWindowContext::SetPresentParametersInternal(MIL_CHANNEL__ *pChannel, DWM_PRESENT_PARAMETERS *pParameters)
{
    const HRESULT c_hrRecreateRing = (HRESULT)0x08980004;

    m_dwFlags |= HasDxContent;
    bool fChanged = false;
    HRESULT hr;
    if (m_hDxImage)
    {
        if (m_hNode)
        {
            hr = DuceHelper::WindowNode_FlushDxUpdates(pChannel, m_hNode);
            if (FAILED(hr))
                return TraceReady(hr, 0x614);
        }
        hr = DuceHelper::WindowRedirection_FlipChain_SetPresentParameters(pChannel, m_hDxImage, pParameters);
        if (FAILED(hr))
            return TraceReady(hr, 0x619);
        m_fRecreateManager = hr == c_hrRecreateRing;
    }

    FreeHeap(m_pPresentParameters);
    m_pPresentParameters = nullptr;
    m_uDxClipMode = DxClipMode::None;
    if (pParameters->fQueue)
    {
        hr = WPF::HrAlloc(0, sizeof(DWM_PRESENT_PARAMETERS), reinterpret_cast<void **>(&m_pPresentParameters));
        if (FAILED(hr))
            return TraceReady(hr, 0x62B);
        memcpy(m_pPresentParameters, pParameters, sizeof(DWM_PRESENT_PARAMETERS));
        m_uDxClipMode = DxClipMode::Polled;
    }

    hr = RefreshDxClip(pChannel, &fChanged);
    if (FAILED(hr))
        return TraceReady(hr, 0x634);
    if (fChanged)
    {
        hr = RefreshNodeProperties(pChannel, true);
        if (FAILED(hr))
            TraceReady(hr, 0x638);
    }
    return hr;
}

// 0x7FF71993170 CMilWindowContext::SetPresentParameters
// 0x8000000D. Parameters that are not queued, for a window that has none, change nothing.
HRESULT CMilWindowContext::SetPresentParameters(DWM_PRESENT_PARAMETERS *pParameters)
{
    HRESULT hr = S_OK;
    if (!pParameters->fQueue && !m_pPresentParameters)
        return hr;

    MIL_CHANNEL__ *pChannel = nullptr;
    hr = GetChannel(&pChannel);
    if (FAILED(hr))
        return TraceReady(hr, 0x65A);
    hr = ReadyForDx(pChannel);
    if (FAILED(hr))
        return TraceReady(hr, 0x65D);
    hr = SetPresentParametersInternal(pChannel, pParameters);
    if (FAILED(hr))
        TraceReady(hr, 0x65F);
    return hr;
}

// 0x7FF7198A2E0 CMilWindowContext::UpdateSharedSurface
// 0x80000003: the client has drawn into the outstanding surface. Only from the thread that has it, and only for the update count it was
// given; then a dirty rectangle inside the window as it was then goes to the ring, and the surface becomes the image shown while the next
// one fills. Anything else just gives the surface back. A window not connected as a DX child tells udwm its DX content changed.
HRESULT CMilWindowContext::UpdateSharedSurface(DWORD dwProcessId, DWORD dwThreadId, unsigned __int64 uUpdate, UINT flags, const RECT *prcDirty)
{
    HRESULT hr = S_OK;
    if (m_hOutstandingSurface && dwThreadId == m_dwOutstandingThread)
    {
        MIL_CHANNEL__ *pChannel = nullptr;
        hr = GetChannel(&pChannel);
        if (FAILED(hr))
            return TraceHR(hr, 0x3FF);

        if (m_pSharedHandleManager && m_pSharedHandleManager->GetUpdateCount() == uUpdate)
        {
            const HMIL_RESOURCE hSurface = m_hOutstandingSurface;
            int cRefreshes = -1;
            RECT rc = {0, 0, m_rcOutstanding.right - m_rcOutstanding.left, m_rcOutstanding.bottom - m_rcOutstanding.top};
            const DWM_PRESENT_PARAMETERS *pParameters = m_pPresentParameters;
            if (pParameters && !pParameters->fUseSourceRate)
                cRefreshes = pParameters->cRefreshesPerFrame;
            IntersectRect(&rc, &rc, prcDirty);
            int cxDirty = rc.right - rc.left;
            if (cxDirty < 0)
                cxDirty = 0;
            if (cxDirty > 0)
            {
                int cyDirty = rc.bottom - rc.top;
                if (cyDirty < 0)
                    cyDirty = 0;
                if (cyDirty > 0)
                {
                    SharedDisplaySurfaceFlags sharedFlags;
                    sharedFlags.flags = flags & 8;
                    hr = m_pSharedHandleManager->MarkSharedHandleBltPending(pChannel, m_hOutstandingSurface, uUpdate, sharedFlags, &rc, dwProcessId, cRefreshes);
                    if (FAILED(hr))
                        return TraceHR(hr, 0x426);
                    if (m_hPreviousDxImage)
                    {
                        hr = DuceHelper::ReleaseResource(pChannel, m_hPreviousDxImage);
                        if (FAILED(hr))
                            return TraceHR(hr, 0x42D);
                    }
                    m_dwOutstandingThread = 0;
                    m_hPreviousDxImage = m_hOutstandingSurface;
                    m_hOutstandingSurface = 0;
                    m_rcPreviousDxImage = m_rcOutstanding;
                }
            }
            m_fRecreateManager |= hSurface != m_hDxImage;
        }

        hr = ReleaseOutstandingSharedSurface(pChannel);
        if (FAILED(hr))
            return TraceHR(hr, 0x445);
        hr = RefreshNodeProperties(pChannel, true);
        if (FAILED(hr))
            return TraceHR(hr, 0x44B);
        hr = MilChannel_CommitChannel(pChannel);
        if (FAILED(hr))
            return TraceHR(hr, 0x44D);
    }

    if (!(m_dwFlags & DxConnected))
    {
        hr = NotifyDXContentChange();
        if (FAILED(hr))
            TraceHR(hr, 0x455);
    }
    return hr;
}

// ---- The other DX paths (layer 8) ---------------------------------------------------------------------------------------------------

// 0x7FF719929F4 CMilWindowContext::UpdateRedirBltSurface
// 0x80000004, the blt model: with flag 0x20 the client's surface holds a new frame. The dirty rectangle, inside the window as it was when a
// surface was last handed out, goes to the ring with the flags 0x68 and the frame's duration from the present parameters (-1 without),
// then a commit, even for an empty rectangle. The thread id and monitor are not used. A window not connected as a DX child tells udwm.
HRESULT CMilWindowContext::UpdateRedirBltSurface(DWORD dwProcessId, DWORD, LUID luidAdapter, HMONITOR, void *hSurface, unsigned __int64 uToken,
                                                 UINT flags, const RECT *prcDirty)
{
    HRESULT hr = S_OK;
    if (flags & 0x20)
    {
        MIL_CHANNEL__ *pChannel = nullptr;
        hr = GetChannel(&pChannel);
        if (FAILED(hr))
            return TraceHR(hr, 0x472);

        int cRefreshes = -1;
        RECT rc = {0, 0, m_rcOutstanding.right - m_rcOutstanding.left, m_rcOutstanding.bottom - m_rcOutstanding.top};
        if (m_pPresentParameters && !m_pPresentParameters->fUseSourceRate)
            cRefreshes = m_pPresentParameters->cRefreshesPerFrame;
        IntersectRect(&rc, &rc, prcDirty);
        int cxDirty = rc.right - rc.left;
        if (cxDirty < 0)
            cxDirty = 0;
        // BUG FIX (dwmredir.md section 11, item 14): the original calls the ring whether or not there is one. A rectangle that is not empty
        // means a surface was handed out, so a ring was made then; but a later EnsureSharedHandleManager that fails in Create leaves none,
        // and the original then reads through a null pointer.
        if (cxDirty > 0 && m_pSharedHandleManager)
        {
            int cyDirty = rc.bottom - rc.top;
            if (cyDirty < 0)
                cyDirty = 0;
            if (cyDirty > 0)
            {
                SharedDisplaySurfaceFlags sharedFlags;
                sharedFlags.flags = flags & 0x68;
                hr = m_pSharedHandleManager->UpdateRedirBltSurfaceValid(pChannel, m_hDxImage, luidAdapter, hSurface, uToken, sharedFlags, &rc,
                                                                        dwProcessId, cRefreshes);
                if (FAILED(hr))
                    return TraceHR(hr, 0x494);
            }
        }
        hr = MilChannel_CommitChannel(pChannel);
        if (FAILED(hr))
            return TraceHR(hr, 0x497);
    }

    if (!(m_dwFlags & DxConnected))
    {
        hr = NotifyDXContentChange();
        if (FAILED(hr))
            TraceHR(hr, 0x49F);
    }
    return hr;
}

// 0x7FF71992B88 CMilWindowContext::SetContentHostingInformation
// 0x80000005: flag 1 says the content is hosted, which makes the DX clip polled. Only a change does anything; a logical surface's mode (2)
// counts as a change either way.
HRESULT CMilWindowContext::SetContentHostingInformation(UINT flags)
{
    MIL_CHANNEL__ *pChannel = nullptr;
    const UINT uMode = flags & 1;
    HRESULT hr = GetChannel(&pChannel);
    if (FAILED(hr))
        return TraceHR(hr, 0x4B9);
    if (m_uDxClipMode == uMode)
        return hr;

    m_uDxClipMode = uMode;
    bool fChanged = false;
    hr = RefreshDxClip(pChannel, &fChanged);
    if (FAILED(hr))
        return TraceHR(hr, 0x4C1);
    if (fChanged)
    {
        hr = RefreshNodeProperties(pChannel, true);
        if (FAILED(hr))
            return TraceHR(hr, 0x4C5);
    }
    hr = MilChannel_CommitChannel(pChannel);
    if (FAILED(hr))
        TraceHR(hr, 0x4C8);
    return hr;
}

// 0x7FF71992C58 CMilWindowContext::BindLogicalSurface
// 0x40000043. A surface becomes a DX redirected surface in the window's format and margins, connected as DX content, and the node's
// logical surface image; null takes the image away and leaves the mode. On a failure after the new image exists, it is released and the
// mode and flag cleared, even where the node already shows it or the old image's release was what failed.
HRESULT CMilWindowContext::BindLogicalSurface(HLSURF hSurface)
{
    MIL_CHANNEL__ *pChannel = nullptr;
    HMIL_RESOURCE hImage = 0;
    HMIL_RESOURCE hNew = 0;
    HRESULT hr = GetChannel(&pChannel);
    if (FAILED(hr))
        return TraceHR(hr, 0x509);
    hr = EnsureWindowRootNode();
    if (FAILED(hr))
        return TraceHR(hr, 0x50F);

    if (hSurface)
    {
        MARGINS margins;
        DXGI_FORMAT format;
        GetClientMargins(&margins);
        ChooseSurfacePixelFormat(&format);
        UpdateIgnoreAlphaChannel();
        hr = DuceHelper::DxRedirectedSurface_Create(pChannel, hSurface, format, margins, &hNew);
        if (FAILED(hr))
        {
            TraceHR(hr, 0x536);
            hImage = hNew;
            goto Failed;
        }
        m_dwFlags |= LogicalSurface;
        m_uDxClipMode = DxClipMode::LogicalSurface;
        hr = ConnectDxRedirectionResource();
        if (FAILED(hr))
        {
            TraceHR(hr, 0x545);
            hImage = hNew;
            goto Failed;
        }
        hImage = hNew;
    }

    hr = DuceHelper::WindowNode_SetLogicalSurfaceImage(pChannel, m_hNode, hImage);
    if (FAILED(hr))
    {
        TraceHR(hr, 0x54A);
        goto Failed;
    }
    if (m_hLogicalSurfaceImage)
    {
        hr = DuceHelper::ReleaseResource(pChannel, m_hLogicalSurfaceImage);
        if (FAILED(hr))
        {
            TraceHR(hr, 0x54E);
            goto Failed;
        }
    }
    m_hLogicalSurfaceImage = hImage;
    hImage = 0;

Failed:
    if (hImage)
    {
        m_uDxClipMode = DxClipMode::None;
        m_dwFlags &= ~LogicalSurface;
        DuceHelper::ReleaseResource(pChannel, hImage);
    }
    return hr;
}

// 0x7FF71992E04 CMilWindowContext::UnBindLogicalSurface
// 0x40000044. Only with a logical surface bound: it stops being DX content (and a DX child), and the node's image goes.
HRESULT CMilWindowContext::UnBindLogicalSurface()
{
    HRESULT hr = S_OK;
    MIL_CHANNEL__ *pChannel = nullptr;
    if (!(m_dwFlags & LogicalSurface))
        return hr;

    hr = GetChannel(&pChannel);
    if (FAILED(hr))
        return TraceHR(hr, 0x56C);
    m_uDxClipMode = DxClipMode::None;
    m_dwFlags &= ~(LogicalSurface | HasDxContent);
    if (VerifyLinked())
    {
        hr = DxDisconnectChild(pChannel);
        if (FAILED(hr))
            return TraceHR(hr, 0x57C);
    }
    hr = RefreshTransform(pChannel);
    if (FAILED(hr))
        return TraceHR(hr, 0x57F);
    hr = DuceHelper::WindowNode_SetLogicalSurfaceImage(pChannel, m_hNode, 0);
    if (FAILED(hr))
        return TraceHR(hr, 0x583);
    if (m_hLogicalSurfaceImage)
    {
        hr = DuceHelper::ReleaseResource(pChannel, m_hLogicalSurfaceImage);
        if (FAILED(hr))
            return TraceHR(hr, 0x587);
    }
    m_hLogicalSurfaceImage = 0;
    hr = MilChannel_CommitChannel(pChannel);
    if (FAILED(hr))
        TraceHR(hr, 0x58C);
    return hr;
}

// 0x7FF71992F20 CMilWindowContext::LogicalSurfaceUpdateClip
// 0x40000045. The DX clip is refreshed and set on the node whether or not it changed, then the same for each DX child (whose results are
// not looked at, and each of which commits), then a commit.
HRESULT CMilWindowContext::LogicalSurfaceUpdateClip()
{
    MIL_CHANNEL__ *pChannel = nullptr;
    HRESULT hr = GetChannel(&pChannel);
    if (FAILED(hr))
        return TraceHR(hr, 0x59B);
    bool fChanged = false;
    hr = RefreshDxClip(pChannel, &fChanged);
    if (FAILED(hr))
        return TraceHR(hr, 0x59D);
    hr = DuceHelper::WindowNode_SetDxClip(pChannel, m_hNode, m_hDxClip);
    if (FAILED(hr))
        return TraceHR(hr, 0x5A1);
    for (UINT i = 0; i < m_rgDxChildren.m_cCount; ++i)
        static_cast<CMilWindowContext **>(m_rgDxChildren.m_pData)[i]->LogicalSurfaceUpdateClip();
    hr = MilChannel_CommitChannel(pChannel);
    if (FAILED(hr))
        TraceHR(hr, 0x5A8);
    return hr;
}
