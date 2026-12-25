#pragma once

// docs/dwmredir.md section 2: the two inert clients. g_dummyRedirectionClient is the client when no one has initialized, and
// g_desktopControlRedirectionClient replaces a null client between Initialize and shutdown. Every slot returns S_OK, apart from
// GetWindowBounds and GetClientVideoMemory, which return E_NOTIMPL: the binary has one function for each of those two answers.

#include "dwmredir.h"

class CDummyDwmRedirectionClient : public IDwmRedirectionClient
{
public:
    HRESULT CreateWindow(IDwmWindow *) override;
    HRESULT DestroyWindow(IDwmWindow *) override;
    HRESULT CreateSprite(IDwmWindow *) override;
    HRESULT DestroySprite(IDwmWindow *) override;
    HRESULT ShowHide(IDwmWindow *) override;
    HRESULT MoveSize(IDwmWindow *) override;
    HRESULT ZOrder(IDwmWindow *, IDwmWindow *) override;
    HRESULT ReparentingFromDesktop(IDwmWindow *) override;
    HRESULT StyleChange(IDwmWindow *) override;
    HRESULT OwnerChange(IDwmWindow *, IDwmWindow *) override;
    HRESULT ClientMarginsChange(IDwmWindow *) override;
    HRESULT ClientGlassChange(IDwmWindow *) override;
    HRESULT ActivationChange(IDwmWindow *) override;
    HRESULT AlphaChange(IDwmWindow *) override;
    HRESULT BlurBehindChange(IDwmWindow *, const DWM_BLURBEHIND *) override;
    HRESULT ClipChange(IDwmWindow *) override;
    HRESULT DXContentChange(IDwmWindow *) override;
    HRESULT ContentProtectionChange(IDwmWindow *) override;
    HRESULT GDISurfaceChange(IDwmWindow *) override;
    HRESULT GhostChange(IDwmWindow *) override;
    HRESULT ForceIconicRepresentationChange(IDwmWindow *) override;
    HRESULT Flip3DWindowPolicyChange(IDwmWindow *) override;
    HRESULT ForceDisconnectClientNode(IDwmWindow *) override;
    HRESULT HasIconicBitmapChange(IDwmWindow *) override;
    HRESULT TransitionsForceDisabledChange(IDwmWindow *) override;
    HRESULT LivePreviewExcludeChange(IDwmWindow *) override;
    HRESULT ForceActiveWindowAppearanceChange(IDwmWindow *) override;
    HRESULT DisallowPeekChange(IDwmWindow *) override;
    HRESULT GetWindowBounds(HWND, RECT *) override;
    HRESULT GetClientVideoMemory(IDwmWindow *, unsigned __int64 *) override;
    HRESULT ProcessAsyncDwmMessage(DWMCMD, const void *, UINT, bool) override;
    HRESULT ProcessSyncDwmMessage(DWMCMD, void *, UINT, bool, DWORD, const _REMOTE_PORT_VIEW *, LONG *, UINT *) override;
    HRESULT ProcessBackChannelMessage(const MIL_MESSAGE *) override;
    HRESULT UpdateScene() override;
    HRESULT ParametrizedRenderingChange(IDwmWindow *) override;
    HRESULT CloakChange(IDwmWindow *) override;     // PORT10: not in the original
    HRESULT AccentPolicyChange(IDwmWindow *) override;      // PORT10: not in the original
    HRESULT DpiChange(IDwmWindow *) override;               // PORT10: not in the original
    HRESULT RegisterSharedVirtualDesktopVisual(HWND, LARGE_INTEGER, HANDLE) override;
    HRESULT RegisterSharedThumbnailVisual(HWND, HWND, BOOL, BOOL, const DWM_THUMBNAIL_PROPERTIES &, LARGE_INTEGER,
                                          HANDLE hVisual) override;    // PORT10: not in the original
};

class CDesktopControlRedirectionClient : public CDummyDwmRedirectionClient
{
};

extern CDummyDwmRedirectionClient g_dummyRedirectionClient;                 // 0x7FF7199C9E0
extern CDesktopControlRedirectionClient g_desktopControlRedirectionClient;  // 0x7FF7199C9E8
