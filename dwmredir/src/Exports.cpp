// The 14 exports and the gateway: docs/Globals.md section 2, docs/dwmredir.md sections 2 and 4.

#include "Exports.h"

#include <string.h>

#include "CMilWindowManager.h"
#include "CRedirectionInfo.h"
#include "CWin32Redirection.h"
#include "Instrumentation.h"
#include "LpcTypes.h"
#include "WPF.h"

namespace
{
    const UINT c_uDwmVersion = 0x1EB79ED4;

    // IMilRedirectedGDISurfaceManager, as far as it is used here.
    struct IComObject
    {
        virtual HRESULT QueryInterface(void *, void **) = 0;
        virtual ULONG AddRef() = 0;
        virtual ULONG Release() = 0;
    };

    // HRESULT_FROM_WIN32(ERROR_BAD_LENGTH): the size checks are exact.
    const HRESULT c_hrBadLength = HRESULT_FROM_WIN32(ERROR_BAD_LENGTH);

    // The lists passed to MilInstrumentationCheckHR by the routers. E_NOTIMPL is in them because it only ever means "not mine".
    const LONG c_rgKernelAsyncExpected[] = {E_NOTIMPL, c_hrBadLength};                          // 0x7FF7199C870
    const LONG c_rgKernelSyncExpected[] = {E_NOTIMPL, c_hrBadLength};                           // 0x7FF7199C878
    const LONG c_rgUserSyncExpected[] = {E_NOTIMPL, c_hrBadLength};                             // 0x7FF7199C880
    const LONG c_rgDispatchExpected[] = {c_hrBadLength, E_ACCESSDENIED};                        // 0x7FF7199C888
    const LONG c_rgUserAsyncExpected[] = {E_NOTIMPL, c_hrBadLength, E_ACCESSDENIED};            // 0x7FF7199C890
    const LONG c_rgTransportExpected[] = {(LONG)0x88980415, c_hrTransportUnavailable};          // 0x7FF71997B28

    template <size_t c>
    void TraceList(const LONG (&rg)[c], HRESULT hr, UINT line)
    {
        MilInstrumentationCheckHR(5, rg, c, hr, line);
    }

    // Keeps the first failure.
    void Accumulate(HRESULT &hrResult, HRESULT hr)
    {
        if (SUCCEEDED(hrResult) && FAILED(hr))
            hrResult = hr;
    }

    template <typename T>
    T *PayloadOf(PORT_MESSAGE *pMsg)
    {
        return reinterpret_cast<T *>(pMsg + 1);
    }

    template <typename T>
    T *UserPayloadOf(PORT_MESSAGE *pMsg)
    {
        return reinterpret_cast<T *>(CommandOf(pMsg) + 1);
    }

    HRESULT CheckSize(PORT_MESSAGE *pMsg, SHORT cb)
    {
        return pMsg->DataLength != cb ? c_hrBadLength : S_OK;
    }

    DWORD ProcessIdOf(PORT_MESSAGE *pMsg)
    {
        return (DWORD)(ULONG_PTR)pMsg->ClientId.UniqueProcess;
    }

    DWORD ThreadIdOf(PORT_MESSAGE *pMsg)
    {
        return (DWORD)(ULONG_PTR)pMsg->ClientId.UniqueThread;
    }
}

// 0x7FF71981310 DwmProcessKernelOnlyAsyncMessage
// From win32k, which does not wait, so the handlers' results go nowhere.
static HRESULT DwmProcessKernelOnlyAsyncMessage(PORT_MESSAGE *pMsg)
{
#define KERNEL_CASE(id, line, type, handler)                                        \
    case id:                                                                        \
        hr = CheckSize(pMsg, sizeof(type));                                         \
        if (SUCCEEDED(hr))                                                          \
        {                                                                           \
            CWin32Redirection::handler(PayloadOf<type>(pMsg), pMsg->MessageId);     \
            return hr;                                                              \
        }                                                                           \
        TraceList(c_rgKernelAsyncExpected, hr, line);                               \
        return hr;

    HRESULT hr = E_NOTIMPL;
    switch (CommandOf(pMsg)->uCommand)
    {
    KERNEL_CASE(0x40000002, 444, MILCMD_DWM_REDIRECTION_CREATESPRITE, CreateSprite)
    KERNEL_CASE(0x40000003, 451, MILCMD_DWM_REDIRECTION_DESTROYSPRITE, DestroySprite)
    KERNEL_CASE(0x40000004, 458, MILCMD_DWM_REDIRECTION_DIRTYSPRITE, DirtySprite)
    KERNEL_CASE(0x40000005, 465, MILCMD_DWM_REDIRECTION_ZORDERSPRITE, ZorderSprite)
    KERNEL_CASE(0x40000006, 472, MILCMD_DWM_REDIRECTION_UPDATESPRITE, UpdateSprite)
    KERNEL_CASE(0x40000007, 479, MILCMD_DWM_REDIRECTION_SHOWSPRITE, ShowSprite)
    KERNEL_CASE(0x4000000C, 493, MILCMD_DWM_REDIRECTION_NOTIFYACTIVATIONCHANGE, NotifyActivationChange)
    KERNEL_CASE(0x40000010, 507, MILCMD_DWM_REDIRECTION_NOTIFYCHILDCREATE, NotifyChildCreate)
    KERNEL_CASE(0x40000011, 514, MILCMD_DWM_REDIRECTION_NOTIFYCHILDLINK, NotifyChildLink)
    KERNEL_CASE(0x40000012, 521, MILCMD_DWM_REDIRECTION_NOTIFYCHILDUNLINK, NotifyChildUnlink)
    KERNEL_CASE(0x40000013, 528, MILCMD_DWM_REDIRECTION_NOTIFYCHILDDESTROY, NotifyChildDestroy)
    KERNEL_CASE(0x40000014, 535, MILCMD_DWM_REDIRECTION_NOTIFYCHILDMOVESIZE, NotifyChildMoveSize)
    KERNEL_CASE(0x40000015, 542, MILCMD_DWM_REDIRECTION_NOTIFYCHILDSTYLECHANGE, NotifyChildStyleChange)
    KERNEL_CASE(0x40000016, 548, MILCMD_DWM_REDIRECTION_NOTIFYCHILDCLIPRGNCHANGE, NotifyChildClipRgnChange)
    KERNEL_CASE(0x40000034, 500, MILCMD_DWM_REDIRECTION_NOTIFYGHOSTCHANGE, NotifyGhostChange)
    KERNEL_CASE(0x40000037, 486, MILCMD_DWM_REDIRECTION_NOTIFYOWNERCHANGE, NotifyOwnerChange)
    KERNEL_CASE(0x40000038, 568, MILCMD_DWM_REDIRECTION_SETTUNINGSCHEME, SetTuningScheme)
    KERNEL_CASE(0x4000003F, 575, MILCMD_DWM_REDIRECTION_DXBINDSWAPCHAIN, DxBindSwapChain)
    KERNEL_CASE(0x40000043, 611, MILCMD_DWM_REDIRECTION_SFMCREATELOGICALSURFACE, SFMCreateLogicalSurface)
    KERNEL_CASE(0x40000044, 618, MILCMD_DWM_REDIRECTION_SFMDESTROYLOGICALSURFACE, SFMDestroyLogicalSurface)
    KERNEL_CASE(0x40000045, 625, MILCMD_DWM_REDIRECTION_SFMLOGICALSURFACEUPDATECLIP, SFMLogicalSurfaceUpdateClip)
    KERNEL_CASE(0x8000000A, 555, MILCMD_SNAPSHOT_WINDOW, SnapshotWindow)
    // PORT10: not in the original. OpenDWM's DirectComposition hwnd targets (docs/dcomp-plan.md D2f).
    KERNEL_CASE(c_uOpenDwmCreateDCompTarget, 40061, MILCMD_OPENDWM_CREATEDCOMPTARGET, CreateDCompTarget)
    KERNEL_CASE(c_uOpenDwmDestroyDCompTarget, 40062, MILCMD_OPENDWM_DESTROYDCOMPTARGET, DestroyDCompTarget)
    KERNEL_CASE(c_uOpenDwmRegisterSharedThumbnail, 40063, MILCMD_OPENDWM_REGISTERSHAREDTHUMBNAIL, RegisterSharedThumbnail)
    KERNEL_CASE(c_uOpenDwmRegisterSharedVirtualDesktop, 40064, MILCMD_OPENDWM_REGISTERSHAREDVIRTUALDESKTOP,
                RegisterSharedVirtualDesktop)
    // PORT10: not in the original. OpenDWM's FlipEx content (docs/win10-plan.md section 4).
    KERNEL_CASE(c_uOpenDwmDxBindCompositionSurface, 40065, MILCMD_OPENDWM_DXBINDCOMPOSITIONSURFACE,
                DxBindCompositionSurface)
    // PORT10: not in the original. OpenDWM's ChildCreate, with the window's ExStyle2.
    KERNEL_CASE(c_uOpenDwmChildCreate, 40066, MILCMD_OPENDWM_NOTIFYCHILDCREATE, NotifyChildCreateEx)
    // PORT10: not in the original. OpenDWM's window DPI (docs/dpi-plan.md).
    KERNEL_CASE(c_uOpenDwmWindowDpi, 40068, MILCMD_OPENDWM_WINDOWDPI, WindowDpi)

    // PORT10: not in the original. The visible region of a DirectComposition target changed (19041).
    case c_uOpenDwmTargetRgnChange:
    {
        const auto *pCommand = PayloadOf<MILCMD_OPENDWM_TARGETRGNCHANGE>(pMsg);
        const UINT cb = (USHORT)pMsg->DataLength;
        if (cb < sizeof(*pCommand) ||
            cb - sizeof(*pCommand) != (pCommand->cRects == ~0u ? 0ull : pCommand->cRects * (ULONGLONG)sizeof(RECT)))
        {
            hr = c_hrBadLength;
            TraceList(c_rgKernelAsyncExpected, hr, 40069);
            return hr;
        }
        CWin32Redirection::NotifyDCompTargetRgnChange(pCommand, pMsg->MessageId);
        return S_OK;
    }

    case 0x8000000B:
        hr = CheckSize(pMsg, sizeof(UINT));
        if (SUCCEEDED(hr))
        {
            CWin32Redirection::RecreateDisplaySet();
            return hr;
        }
        TraceList(c_rgKernelAsyncExpected, hr, 562);
        return hr;

    // Ours only if the first field is 0 and SetWindowAttribute does not pass.
    case 0x40000029:
        if ((USHORT)pMsg->DataLength <= 24)
        {
            hr = c_hrBadLength;
            TraceList(c_rgKernelAsyncExpected, hr, 0x24D);
        }
        else if (PayloadOf<MILCMD_DWM_WINDOWATTRIBUTE>(pMsg)->uFirst == 0)
        {
            LONG hrAttribute;
            CWin32Redirection::SetWindowAttribute(PayloadOf<MILCMD_DWM_WINDOWATTRIBUTE>(pMsg), pMsg->MessageId, &hrAttribute);
            if (hrAttribute != E_NOTIMPL)
                return S_OK;
        }
        return hr;
    }
    return hr;
#undef KERNEL_CASE
}

// 0x7FF71983204 DwmProcessKernelOnlySyncRequest
static HRESULT DwmProcessKernelOnlySyncRequest(IPortMessage *pMessage)
{
    HRESULT hr = E_NOTIMPL;
    PORT_MESSAGE *pMsg = pMessage->GetPortMessage();
    switch (CommandOf(pMsg)->uCommand)
    {
    case 0x80000006:
        hr = CheckSize(pMsg, sizeof(MILCMD_CAPTURE_SCREENBITS));
        if (FAILED(hr))
        {
            TraceList(c_rgKernelSyncExpected, hr, 669);
            return hr;
        }
        CWin32Redirection::CaptureScreenBits(PayloadOf<MILCMD_CAPTURE_SCREENBITS>(pMsg), PayloadOf<MILCMD_CAPTURE_SCREENBITSREPLY>(pMsg));
        pMsg->DataLength = 20;
        pMsg->TotalLength = 60;
        return hr;

    case 0x80000011:
        hr = CheckSize(pMsg, sizeof(UINT));
        if (FAILED(hr))
        {
            TraceList(c_rgKernelSyncExpected, hr, 678);
            return hr;
        }
        hr = g_windowManager.AsyncFlush(ProcessIdOf(pMsg), pMessage);
        if (FAILED(hr))
            TraceList(c_rgKernelSyncExpected, hr, 681);
        return hr;

    // PORT10: not in the original. The switch, the client's scene, and then the reply once that scene has been
    // composed (10240 dwmredir 0x18000D52C: the same order), so the sender goes on with the new desktop on screen.
    case c_uOpenDwmDesktopSwitch:
        hr = CheckSize(pMsg, sizeof(MILCMD_OPENDWM_DESKTOPSWITCH));
        if (FAILED(hr))
        {
            TraceList(c_rgKernelSyncExpected, hr, 681);
            return hr;
        }
        hr = g_windowManager.DesktopSwitch(PayloadOf<MILCMD_OPENDWM_DESKTOPSWITCH>(pMsg)->hwndDesktop);
        if (SUCCEEDED(hr))
        {
            g_windowManager.Lock().Enter();
            hr = g_windowManager.GetClient()->UpdateScene();
            g_windowManager.Lock().Leave();
        }
        if (FAILED(hr))
            TraceList(c_rgKernelSyncExpected, hr, 681);
        return g_windowManager.AsyncFlush(ProcessIdOf(pMsg), pMessage);
    }
    return hr;
}

// 0x7FF71983114 DwmProcessSyncRequest
static HRESULT DwmProcessSyncRequest(IPortMessage *pMessage, const _REMOTE_PORT_VIEW *pView)
{
    HRESULT hr = E_NOTIMPL;
    PORT_MESSAGE *pMsg = pMessage->GetPortMessage();
    LONG *phrReply = &CommandOf(pMsg)->hr;
    switch (CommandOf(pMsg)->uCommand)
    {
    case 0x40000019:
        hr = CheckSize(pMsg, 36);
        if (FAILED(hr))
        {
            TraceList(c_rgUserSyncExpected, hr, 740);
            return hr;
        }
        CWin32Redirection::NotifyExtendFrameIntoClientAreaRequest(
            UserPayloadOf<MILCMD_DWM_REDIRECTION_NOTIFYEXTENDFRAMEINTOCLIENTAREAREQUEST>(pMsg), pMsg->MessageId, phrReply);
        SetReplyLength(pMsg, 8);
        return hr;

    case 0x40000020:
        hr = CheckSize(pMsg, 36);
        if (FAILED(hr))
        {
            TraceList(c_rgUserSyncExpected, hr, 750);
            return hr;
        }
        CWin32Redirection::NotifyBlurBehindWindowRequest(UserPayloadOf<MILCMD_DWM_REDIRECTION_NOTIFYBLURBEHINDWINDOWREQUEST>(pMsg), pView,
                                                         pMsg->MessageId, phrReply);
        SetReplyLength(pMsg, 8);
        return hr;

    case 0x80000001:
        hr = CheckSize(pMsg, 48);
        if (FAILED(hr))
        {
            TraceList(c_rgUserSyncExpected, hr, 727);
            return hr;
        }
        CWin32Redirection::DxGetWindowSharedSurface(ProcessIdOf(pMsg), ThreadIdOf(pMsg), UserPayloadOf<MILCMD_DX_GETSHAREDSURFACE>(pMsg),
                                                    UserPayloadOf<MILCMD_DX_GETSHAREDSURFACEREPLY>(pMsg), pMsg->MessageId, phrReply);
        SetReplyLength(pMsg, 36);
        return hr;

    case 0x8000000C:
        hr = CheckSize(pMsg, 20);
        if (FAILED(hr))
        {
            TraceList(c_rgUserSyncExpected, hr, 761);
            return hr;
        }
        CWin32Redirection::DwmGetCompositionTimingInfo(ProcessIdOf(pMsg), ThreadIdOf(pMsg), UserPayloadOf<MILCMD_VIDEO_GETCOMPOSITIONTIMINGINFO>(pMsg),
                                                       pView, pMsg->MessageId, phrReply);
        return hr;

    case 0x8000000D:
        hr = CheckSize(pMsg, 60);
        if (FAILED(hr))
        {
            TraceList(c_rgUserSyncExpected, hr, 772);
            return hr;
        }
        CWin32Redirection::DwmSetPresentParameters(ProcessIdOf(pMsg), ThreadIdOf(pMsg), UserPayloadOf<MILCMD_VIDEO_SETPRESENTPARAMETERS>(pMsg),
                                                   UserPayloadOf<MILCMD_VIDEO_SETPRESENTPARAMETERS_REPLY>(pMsg), pMsg->MessageId, phrReply);
        SetReplyLength(pMsg, 16);
        return hr;

    case 0x80000011:
        hr = CheckSize(pMsg, 12);
        if (FAILED(hr))
        {
            TraceList(c_rgUserSyncExpected, hr, 785);
            return hr;
        }
        hr = g_windowManager.AsyncFlush(ProcessIdOf(pMsg), pMessage);
        if (FAILED(hr))
            TraceList(c_rgUserSyncExpected, hr, 788);
        return hr;

    // PROTOCOL 1.5: not in the original. Our dwmapi's #143 DwmpEnableDDASupport, from any process: the desktop's next
    // frame in full. The result is the reply's, as 10240's dwm.exe answers with DwmRenderDesktopForDDA's.
    case c_uOpenDwmEnableDDASupport:
        hr = CheckSize(pMsg, 8 + sizeof(MILCMD_OPENDWM_ENABLEDDASUPPORT));
        if (FAILED(hr))
        {
            TraceList(c_rgUserSyncExpected, hr, 40067);
            return hr;
        }
        *phrReply = g_windowManager.RenderDesktopForDDA();
        SetReplyLength(pMsg, 8);
        return hr;
    }
    return hr;
}

// 0x7FF7198482C DwmProcessAsyncMessage
// An unknown id is the client's. The four below are dwm.exe talking to itself: anyone else is refused, and the client never
// hears of it.
static HRESULT DwmProcessAsyncMessage(PORT_MESSAGE *pMsg)
{
#define USER_CASE(id, line, size, type, handler)                                                                        \
    case id:                                                                                                            \
        hr = CheckSize(pMsg, size);                                                                                     \
        if (SUCCEEDED(hr))                                                                                              \
            CWin32Redirection::handler(ProcessIdOf(pMsg), ThreadIdOf(pMsg), UserPayloadOf<type>(pMsg), pMsg->MessageId);\
        else                                                                                                            \
            TraceList(c_rgUserAsyncExpected, hr, line);                                                                 \
        return hr;

    HRESULT hr;
    switch (CommandOf(pMsg)->uCommand)
    {
    USER_CASE(0x80000003, 0x157, 48, MILCMD_DX_UPDATESHAREDSURFACE, DxUpdateWindowSharedSurface)
    USER_CASE(0x80000004, 0x17C, 72, MILCMD_DX_UPDATEBLTREDIRECTIONSURFACE, DxUpdateWindowRedirBltSurface)
    USER_CASE(0x80000005, 0x185, 24, MILCMD_DX_SETCONTENTHOSTINGINFO, DxSetContentHostingInfo)
    USER_CASE(0x8000000F, 0x161, 28, MILCMD_DX_MODIFYFRAMEDURATION, DxModifyFrameDuration)
    USER_CASE(0x80000010, 0x16B, 24, MILCMD_DX_SETFRAMEDURATION, DxSetFrameDuration)

    case 0x40000038:
        hr = CheckSize(pMsg, 20);
        if (SUCCEEDED(hr))
            CWin32Redirection::SetTuningScheme(UserPayloadOf<MILCMD_DWM_REDIRECTION_SETTUNINGSCHEME>(pMsg), pMsg->MessageId);
        else
            TraceList(c_rgUserAsyncExpected, hr, 0x175);
        return hr;

    case 0x40000022:
    case 0x40000023:
    case 0x4000002E:
    case 0x4000002F:
        return ProcessIdOf(pMsg) == GetCurrentProcessId() ? E_NOTIMPL : E_ACCESSDENIED;

    // PORT10: not in the original. dwm.exe naming the desktop that is shown when it starts.
    case c_uOpenDwmDesktopSwitch:
        if (ProcessIdOf(pMsg) != GetCurrentProcessId())
            return E_ACCESSDENIED;
        hr = CheckSize(pMsg, 8 + sizeof(MILCMD_OPENDWM_DESKTOPSWITCH));
        if (SUCCEEDED(hr))
            hr = g_windowManager.DesktopSwitch(UserPayloadOf<MILCMD_OPENDWM_DESKTOPSWITCH>(pMsg)->hwndDesktop);
        else
            TraceList(c_rgUserAsyncExpected, hr, 0x175);
        return hr;

    // PROTOCOL 1.2: not in the original. Our dwmapi's DWMWA_FLIP3D_POLICY, from any process.
    case c_uOpenDwmFlip3DPolicyChange:
        hr = CheckSize(pMsg, 8 + sizeof(MILCMD_OPENDWM_FLIP3DPOLICYCHANGE));
        if (SUCCEEDED(hr))
            hr = g_windowManager.Flip3DPolicyChange(UserPayloadOf<MILCMD_OPENDWM_FLIP3DPOLICYCHANGE>(pMsg)->hwnd);
        else
            TraceList(c_rgUserAsyncExpected, hr, 0x175);
        return hr;
    }
    return E_NOTIMPL;
#undef USER_CASE
}

// 0x7FF719811A0 DwmRedirectionManagerDispatchMessage
// Routes one message by its sender and kind. E_NOTIMPL from a router means that the message is the client's. Any handled message
// ends in UpdateScene, whose result is the result; a message that was refused does not. A user sender's id and HRESULT do not
// reach the client, and its reply length comes back with them added.
HRESULT DwmRedirectionManagerDispatchMessage(IPortMessage *pMessage, const _REMOTE_PORT_VIEW *pView)
{
    PORT_MESSAGE *pMsg = pMessage->GetPortMessage();
    const bool fKernel = pMsg->Type < 0;
    IDwmRedirectionClient *pClient = g_windowManager.GetClient();
    CMilWindowManager::CLock &lock = g_windowManager.Lock();
    const SHORT type = pMsg->Type & c_wLpcTypeMask;
    HRESULT hr;

    if (type == LPC_REQUEST)
    {
        hr = fKernel ? DwmProcessKernelOnlySyncRequest(pMessage) : DwmProcessSyncRequest(pMessage, pView);
        if (hr == E_NOTIMPL)
        {
            lock.Enter();
            UINT cb = (UINT)(int)pMsg->DataLength;
            if (!fKernel)
            {
                if (cb < 8)
                {
                    hr = c_hrArithmeticOverflow;
                    TraceList(c_rgDispatchExpected, hr, 0x387);
                    lock.Leave();
                    return hr;
                }
                cb -= 8;
            }
            void *pv = fKernel ? static_cast<void *>(PayloadOf<void>(pMsg)) : UserPayloadOf<void>(pMsg);
            LONG *phrReply = fKernel ? nullptr : &CommandOf(pMsg)->hr;
            UINT cbReply = 0;
            hr = pClient->ProcessSyncDwmMessage(static_cast<DWMCMD>(CommandOf(pMsg)->uCommand), pv, cb, fKernel, ProcessIdOf(pMsg), pView, phrReply,
                                                &cbReply);
            if (SUCCEEDED(hr))
            {
                if (!fKernel)
                    cbReply += 8;
                SetReplyLength(pMsg, (SHORT)cbReply);
                LpcVerifyOutgoingPayloadSize(pMsg);
            }
            lock.Leave();
        }
    }
    else if (type == LPC_DATAGRAM)
    {
        hr = fKernel ? DwmProcessKernelOnlyAsyncMessage(pMsg) : DwmProcessAsyncMessage(pMsg);
        if (hr == E_NOTIMPL)
        {
            lock.Enter();
            UINT cb = (UINT)(int)pMsg->DataLength;
            if (!fKernel)
            {
                if (cb < 8)
                {
                    hr = c_hrArithmeticOverflow;
                    TraceList(c_rgDispatchExpected, hr, 0x364);
                    lock.Leave();
                    return hr;
                }
                cb -= 8;
            }
            const void *pv = fKernel ? static_cast<void *>(PayloadOf<void>(pMsg)) : UserPayloadOf<void>(pMsg);
            hr = pClient->ProcessAsyncDwmMessage(static_cast<DWMCMD>(CommandOf(pMsg)->uCommand), pv, cb, fKernel);
            lock.Leave();
        }
    }
    else
    {
        hr = S_OK;
    }

    if (SUCCEEDED(hr))
    {
        lock.Enter();
        hr = pClient->UpdateScene();
        lock.Leave();
    }
    return hr;
}

// 0x7FF7198C430 DwmRedirectionManagerFailMessage
// Fills in a failed reply, for dwm.exe to send. Async messages have none, and of the kernel's only a capture is answered here.
HRESULT DwmRedirectionManagerFailMessage(IPortMessage *pMessage, HRESULT hrFailure)
{
    PORT_MESSAGE *pMsg = pMessage->GetPortMessage();
    if ((pMsg->Type & c_wLpcTypeMask) != LPC_REQUEST)
        return S_OK;
    if (pMsg->Type < 0)
    {
        if (CommandOf(pMsg)->uCommand != 0x80000006)
            return S_OK;
        if (pMsg->DataLength != 32)
            return TraceHR(c_hrBadLength, 0x42B);
        pMsg->DataLength = 20;
        pMsg->TotalLength = 60;
    }
    else
    {
        pMsg->DataLength = 8;
        pMsg->TotalLength = 48;
    }
    CommandOf(pMsg)->hr = hrFailure;
    return S_OK;
}

// 0x7FF71986B0C DwmInitializeTransport
// Partition manager, surface manager, connection manager, transport. An ordinary failure leaves what was started: see
// docs/dwmredir.md section 11, item 4. The cleanup below runs only for a failure that still returned a connection.
HRESULT DwmInitializeTransport(const StartupInfo *pStartupInfo, CompositionInfo *pCompositionInfo)
{
    IMilRedirectedGDISurfaceManager *pSurfaceManager = nullptr;
    HMIL_CONNECTION__ *hConnection = nullptr;
    MIL_TRANSPORT_PARAMETERS *pParameters = nullptr;

    MilCoreClientIsDwm();
    HRESULT hr = MilCompositionEngine_InitializePartitionManager(0, pCompositionInfo->hSessionEvent, 1);
    if (FAILED(hr))
    {
        TraceList(c_rgTransportExpected, hr, 0x76);
    }
    else if (FAILED(hr = MilTransport_CreateSurfaceManager(&pSurfaceManager)))
    {
        TraceList(c_rgTransportExpected, hr, 0x79);
    }
    else if (FAILED(hr = MilTransport_InitializeConnectionManager(pSurfaceManager, &pCompositionInfo->hConnectionManager)))
    {
        TraceList(c_rgTransportExpected, hr, 0x7C);
    }
    else if (FAILED(hr = WPF::HrAlloc(0, sizeof(MIL_TRANSPORT_PARAMETERS), reinterpret_cast<void **>(&pParameters))))
    {
        TraceList(c_rgTransportExpected, hr, 0x80);
    }
    else
    {
        memset(pParameters, 0, sizeof(*pParameters));
        pParameters->uTransport = pStartupInfo->dwTransport;
        pParameters->uOne = 1;
        // OpenDWM (../docs/rdp-plan.md D8): always the default transport. Windows 7 asked for type 2, the TS transport
        // (dwmcore's CMilTsTransport, the client composing), when dwm.exe set StartupInfo +0x10 for a remote session;
        // a remote session is composed here now.
        hr = MilTransport_Create(pCompositionInfo->hConnectionManager, pParameters, sizeof(*pParameters), &hConnection);
        if (FAILED(hr))
        {
            TraceList(c_rgTransportExpected, hr, 0x90);
        }
        else
        {
            pCompositionInfo->hConnection = hConnection;
            hConnection = nullptr;
        }
    }

    if (pSurfaceManager)
    {
        reinterpret_cast<IComObject *>(pSurfaceManager)->Release();
        pSurfaceManager = nullptr;
    }

    if (hConnection)
    {
        HRESULT hrStep = (HRESULT)MilTransport_Release(hConnection);
        if (FAILED(hrStep))
            TraceList(c_rgTransportExpected, hrStep, 0x9B);
        Accumulate(hr, hrStep);
        hrStep = MilTransport_ShutDownConnectionManager(pCompositionInfo->hConnectionManager);
        if (FAILED(hrStep))
            TraceList(c_rgTransportExpected, hrStep, 0x9C);
        Accumulate(hr, hrStep);
    }

    FreeHeap(pParameters);
    return hr;
}

// 0x7FF7198C4A0 DwmShutdownTransport
HRESULT DwmShutdownTransport(CompositionInfo *pCompositionInfo)
{
    HRESULT hrResult = S_OK;
    HRESULT hr = MilTransport_DisconnectTransport(pCompositionInfo->hConnection);
    if (FAILED(hr))
    {
        TraceHR(hr, 0xBB);
        hrResult = hr;
    }
    hr = MilTransport_ShutDownConnectionManager(pCompositionInfo->hConnectionManager);
    if (FAILED(hr))
        TraceHR(hr, 0xBC);
    Accumulate(hrResult, hr);
    hr = MilCompositionEngine_DeinitializePartitionManager();
    if (FAILED(hr))
        TraceHR(hr, 0xBD);
    Accumulate(hrResult, hr);
    pCompositionInfo->hConnectionManager = nullptr;
    pCompositionInfo->hConnection = nullptr;
    return hrResult;
}

// 0x7FF71986C90 DwmVersionCheck
HRESULT DwmVersionCheck(UINT uVersion)
{
    HRESULT hr = MilVersionCheck(MIL_SDK_VERSION);
    if (FAILED(hr))
        return TraceHR(hr, 0x38);
    if (uVersion != c_uDwmVersion)
        return TraceHR(c_hrVersionMismatch, 0x48);
    return hr;
}

// 0x7FF71986D60 DwmRedirectionManagerInitialize
HRESULT DwmRedirectionManagerInitialize(CompositionInfo *pCompositionInfo, IDwmRedirectionClient *pClient,
                                        HRESULT (*pfnBackChannelCallback)(const MIL_MESSAGE *), IDwmRedirectionManager **ppManager)
{
    HRESULT hr = g_windowManager.InitDwm(pClient, pCompositionInfo->hConnection, pfnBackChannelCallback);
    if (FAILED(hr))
        TraceHR(hr, 0xE9);
    else if (ppManager)
        *ppManager = &g_windowManager;
    return hr;
}

// 0x7FF7198C0F0 DwmRedirectionManagerShutdown
HRESULT DwmRedirectionManagerShutdown()
{
    HRESULT hr = g_windowManager.DeInitDwm();
    if (FAILED(hr))
        TraceHR(hr, 0x11A);
    return hr;
}

// 0x7FF71981180 DwmRedirectionManagerWaitForMultipleObjects
HRESULT DwmRedirectionManagerWaitForMultipleObjects(DWORD cHandles, const HANDLE *phHandles, DWORD *pdwIndex)
{
    return g_windowManager.WaitForMultipleObjects(cHandles, phHandles, pdwIndex);
}

// 0x7FF71988F30 DwmRedirectionManagerEnableMMCSS
HRESULT DwmRedirectionManagerEnableMMCSS(bool fEnable)
{
    return g_windowManager.EnableMMCSS(fEnable);
}

// 0x7FF71988FB4 DwmRedirectionManagerPlayingVideo
HRESULT DwmRedirectionManagerPlayingVideo(bool fPlaying)
{
    return g_windowManager.PlayingVideo(fPlaying);
}

// 0x7FF71986FC0 DwmRedirectionManagerLockMemoryAllocations
HRESULT DwmRedirectionManagerLockMemoryAllocations(bool fLock)
{
    return g_windowManager.LockMemoryAllocations(fLock);
}

// 0x7FF71986F10 DwmRedirectionManagerSetClientChannel
void DwmRedirectionManagerSetClientChannel(MIL_CHANNEL__ *pChannel)
{
    g_windowManager.SetClientChannel(pChannel);
}

// 0x7FF719869F8 DwmRedirectionManagerSetClientRenderTarget
HRESULT DwmRedirectionManagerSetClientRenderTarget(MIL_CHANNEL__ *pChannel, UINT hRenderTarget)
{
    HRESULT hr = g_windowManager.SetClientRenderTarget(pChannel, hRenderTarget);
    if (FAILED(hr))
        TraceHR(hr, 0x40F);
    return hr;
}

// 0x7FF71992970 DwmRedirectionManagerShouldRemainOnHibernate
HRESULT DwmRedirectionManagerShouldRemainOnHibernate(bool *pfRemain)
{
    return g_windowManager.ShouldHibernateDwm(pfRemain);
}
