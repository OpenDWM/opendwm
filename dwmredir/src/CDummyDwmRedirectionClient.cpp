#include "CDummyDwmRedirectionClient.h"

CDummyDwmRedirectionClient g_dummyRedirectionClient;                // 0x7FF7199C9E0
CDesktopControlRedirectionClient g_desktopControlRedirectionClient; // 0x7FF7199C9E8

// 0x7FF7199459C CDummyDwmRedirectionClient::DisallowPeekChange: the binary folds every S_OK slot into this one.
#define INERT_SLOT(name, ...)                                       \
    HRESULT CDummyDwmRedirectionClient::name(__VA_ARGS__)           \
    {                                                               \
        return S_OK;                                                \
    }

INERT_SLOT(CreateWindow, IDwmWindow *)
INERT_SLOT(DestroyWindow, IDwmWindow *)
INERT_SLOT(CreateSprite, IDwmWindow *)
INERT_SLOT(DestroySprite, IDwmWindow *)
INERT_SLOT(ShowHide, IDwmWindow *)
INERT_SLOT(MoveSize, IDwmWindow *)
INERT_SLOT(ZOrder, IDwmWindow *, IDwmWindow *)
INERT_SLOT(ReparentingFromDesktop, IDwmWindow *)
INERT_SLOT(StyleChange, IDwmWindow *)
INERT_SLOT(OwnerChange, IDwmWindow *, IDwmWindow *)
INERT_SLOT(ClientMarginsChange, IDwmWindow *)
INERT_SLOT(ClientGlassChange, IDwmWindow *)
INERT_SLOT(ActivationChange, IDwmWindow *)
INERT_SLOT(AlphaChange, IDwmWindow *)
INERT_SLOT(BlurBehindChange, IDwmWindow *, const DWM_BLURBEHIND *)
INERT_SLOT(ClipChange, IDwmWindow *)
INERT_SLOT(DXContentChange, IDwmWindow *)
INERT_SLOT(ContentProtectionChange, IDwmWindow *)
INERT_SLOT(GDISurfaceChange, IDwmWindow *)
INERT_SLOT(GhostChange, IDwmWindow *)
INERT_SLOT(ForceIconicRepresentationChange, IDwmWindow *)
INERT_SLOT(Flip3DWindowPolicyChange, IDwmWindow *)
INERT_SLOT(ForceDisconnectClientNode, IDwmWindow *)
INERT_SLOT(HasIconicBitmapChange, IDwmWindow *)
INERT_SLOT(TransitionsForceDisabledChange, IDwmWindow *)
INERT_SLOT(LivePreviewExcludeChange, IDwmWindow *)
INERT_SLOT(ForceActiveWindowAppearanceChange, IDwmWindow *)
INERT_SLOT(DisallowPeekChange, IDwmWindow *)
INERT_SLOT(ProcessAsyncDwmMessage, DWMCMD, const void *, UINT, bool)
INERT_SLOT(ProcessSyncDwmMessage, DWMCMD, void *, UINT, bool, DWORD, const _REMOTE_PORT_VIEW *, LONG *, UINT *)
INERT_SLOT(ProcessBackChannelMessage, const MIL_MESSAGE *)
INERT_SLOT(UpdateScene)
INERT_SLOT(ParametrizedRenderingChange, IDwmWindow *)
INERT_SLOT(CloakChange, IDwmWindow *)      // PORT10: OpenDWM's slot (dwmredir.h)
INERT_SLOT(AccentPolicyChange, IDwmWindow *)       // PORT10: OpenDWM's slot (dwmredir.h)
INERT_SLOT(DpiChange, IDwmWindow *)                // PORT10: OpenDWM's slot (dwmredir.h)

// PORT10: OpenDWM's slot (dwmredir.h). Without a client nobody shows the thumbnail: its handle is closed.
HRESULT CDummyDwmRedirectionClient::RegisterSharedThumbnailVisual(HWND, HWND, BOOL, BOOL, const DWM_THUMBNAIL_PROPERTIES &,
                                                                  LARGE_INTEGER, HANDLE hVisual)
{
    if (hVisual)
        CloseHandle(hVisual);
    return E_NOTIMPL;
}

// PORT10: OpenDWM's slot (dwmredir.h). Without a client nobody shows the virtual desktop: its handle is closed.
HRESULT CDummyDwmRedirectionClient::RegisterSharedVirtualDesktopVisual(HWND, LARGE_INTEGER, HANDLE hVisual)
{
    if (hVisual)
        CloseHandle(hVisual);
    return E_NOTIMPL;
}

// 0x7FF719945A8 CDummyDwmRedirectionClient::GetClientVideoMemory, in both slots.
HRESULT CDummyDwmRedirectionClient::GetWindowBounds(HWND, RECT *)
{
    return E_NOTIMPL;
}

HRESULT CDummyDwmRedirectionClient::GetClientVideoMemory(IDwmWindow *, unsigned __int64 *)
{
    return E_NOTIMPL;
}
