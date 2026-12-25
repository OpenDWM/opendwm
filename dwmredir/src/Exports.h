#pragma once

// The 14 exports (docs/Globals.md section 2). Their decorated names are the contract with src/dwmredir.def.

#include <windows.h>

struct StartupInfo;
struct CompositionInfo;
struct IPortMessage;
struct _REMOTE_PORT_VIEW;
struct IDwmRedirectionClient;
struct IDwmRedirectionManager;
struct MIL_CHANNEL__;
struct MIL_MESSAGE;

HRESULT DwmInitializeTransport(const StartupInfo *pStartupInfo, CompositionInfo *pCompositionInfo);
HRESULT DwmRedirectionManagerDispatchMessage(IPortMessage *pMessage, const _REMOTE_PORT_VIEW *pView);
HRESULT DwmRedirectionManagerEnableMMCSS(bool fEnable);
HRESULT DwmRedirectionManagerFailMessage(IPortMessage *pMessage, HRESULT hrFailure);
HRESULT DwmRedirectionManagerInitialize(CompositionInfo *pCompositionInfo, IDwmRedirectionClient *pClient,
                                        HRESULT (*pfnBackChannelCallback)(const MIL_MESSAGE *),
                                        IDwmRedirectionManager **ppManager);
HRESULT DwmRedirectionManagerLockMemoryAllocations(bool fLock);
HRESULT DwmRedirectionManagerPlayingVideo(bool fPlaying);
void DwmRedirectionManagerSetClientChannel(MIL_CHANNEL__ *pChannel);
HRESULT DwmRedirectionManagerSetClientRenderTarget(MIL_CHANNEL__ *pChannel, UINT hRenderTarget);
HRESULT DwmRedirectionManagerShouldRemainOnHibernate(bool *pfRemain);
HRESULT DwmRedirectionManagerShutdown();
HRESULT DwmRedirectionManagerWaitForMultipleObjects(DWORD cHandles, const HANDLE *phHandles, DWORD *pdwIndex);
HRESULT DwmShutdownTransport(CompositionInfo *pCompositionInfo);
HRESULT DwmVersionCheck(UINT uVersion);
