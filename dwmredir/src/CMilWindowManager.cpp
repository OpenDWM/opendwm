#include "CMilWindowManager.h"

#include <winternl.h>

#include "CDummyDwmRedirectionClient.h"
#include "CMilWindowContext.h"
#include "DuceHelper.h"
#include "Globals.h"
#include "Instrumentation.h"
#include "LpcTypes.h"
#include "RedirectionCommands.h"

namespace
{
    // The lists passed to MilInstrumentationCheckHR: with flag 1 and not flag 2, the failures not worth a stack capture.
    const LONG c_rgTransportUnavailable[] = {c_hrTransportUnavailable};                                 // 0x7FF71999034
    const LONG c_rgMmcssExpected[] = {c_hrTransportUnavailable, c_hrCompositionDisabled};               // 0x7FF71999038
    const LONG c_rgTuningExpected[] = {c_hrTransportUnavailable, (LONG)0x80070006, c_hrCompositionDisabled};  // 0x7FF71999040
    const LONG c_rgAttributeExpected[] = {(LONG)0x80070006, E_NOTIMPL};                                 // 0x7FF71997B98
    const LONG c_rgExtendExpected[] = {(LONG)0x80070006};                                               // 0x7FF71998FF4
    const LONG c_rgBlurExpected[] = {E_INVALIDARG, (LONG)0x80070006};                                   // 0x7FF71998FF8
    const LONG c_rgCaptureExpected[] = {                                                                // 0x7FF7199C980
        (LONG)0x8007000E, (LONG)0x8007000E, (LONG)0x80070008, (LONG)0x800705AA, (LONG)0x800705AF, (LONG)0xD000009A,
        (LONG)0xD000012D, (LONG)0xD0000017, (LONG)0xD0000044, (LONG)0x88980416, (LONG)0x88980421, (LONG)0x88980413};
    const LONG c_rgSnapshotExpected[] = {                                                               // 0x7FF7199CB48
        (LONG)0x8007000E, (LONG)0x8007000E, (LONG)0x80070008, (LONG)0x800705AA, (LONG)0x800705AF, (LONG)0xD000009A,
        (LONG)0xD000012D, (LONG)0xD0000017, (LONG)0xD0000044, (LONG)0x88980416, (LONG)0x88980413};

    template <size_t c>
    void TraceList(const LONG (&rg)[c], HRESULT hr, UINT line)
    {
        MilInstrumentationCheckHR(5, rg, c, hr, line);
    }

    const HRESULT c_hrInvalidPriority = HRESULT_FROM_WIN32(ERROR_INVALID_PRIORITY);

    // A sync handler's answer about a window while there are no windows: what LookupContext would say.
    const HRESULT c_hrNoSuchWindow = HRESULT_FROM_WIN32(ERROR_INVALID_HANDLE);

    // ntddk.h's VM_COUNTERS, with what ShouldHibernateDwm reads.
    const int c_ProcessVmCounters = 3;
    struct VM_COUNTERS_SIZES
    {
        SIZE_T PeakVirtualSize;
        SIZE_T VirtualSize;
        ULONG PageFaultCount;
        SIZE_T PeakWorkingSetSize;
        SIZE_T WorkingSetSize;
        SIZE_T rest[6];
    };
    static_assert(sizeof(VM_COUNTERS_SIZES) == 0x58, "VM_COUNTERS layout");

    const UINT64 c_cbHibernateLimit = 0x6400000;    // 100 MB
}

// 0x7FF71987468 _dynamic_initializer_for__g_windowManager__
// 0x7FF71996640 _dynamic_atexit_destructor_for__g_windowManager__
CMilWindowManager g_windowManager;

// 0x7FF71987550 CMilWindowManager::CMilWindowManager
// 0x7FF719945B4 CMilWindowManager::~CMilWindowManager is the members' destructors: nothing else.
CMilWindowManager::CMilWindowManager()
    : m_pChannel(nullptr), m_hRenderTarget(0), m_hConnection(nullptr), m_pClientChannel(nullptr),
      m_pClient(&g_dummyRedirectionClient), m_pRoot(nullptr), m_fMmcssEnabled(false), m_cVideos(0),
      m_hwndShownDesktop(nullptr), m_rigidTopMove{}
{
}

// ---- Lookups ------------------------------------------------------------------------------------------------------------------

// 0x7FF719813B8 CMilWindowManager::LookupContext(HWND__ *,CMilWindowContext * *)
HRESULT CMilWindowManager::LookupContext(HWND hwnd, CMilWindowContext **ppContext)
{
    HWND_WINDOW_CONTEXT_MAP_ENTRY key = {hwnd, nullptr};
    HWND_WINDOW_CONTEXT_MAP_ENTRY *pEntry = static_cast<HWND_WINDOW_CONTEXT_MAP_ENTRY *>(RtlLookupElementGenericTable(&m_windows.m_table, &key));
    if (!pEntry)
        return c_hrNoSuchWindow;
    *ppContext = pEntry->pContext;
    return S_OK;
}

// 0x7FF719816F0 CMilWindowManager::LookupContext(HSPRITE__ *,CMilWindowContext * *)
HRESULT CMilWindowManager::LookupContext(HSPRITE hSprite, CMilWindowContext **ppContext)
{
    HWND_WINDOW_CONTEXT_MAP_ENTRY key = {hSprite, nullptr};
    HWND_WINDOW_CONTEXT_MAP_ENTRY *pEntry = static_cast<HWND_WINDOW_CONTEXT_MAP_ENTRY *>(RtlLookupElementGenericTable(&m_sprites.m_table, &key));
    if (!pEntry)
        return c_hrNoSuchWindow;
    *ppContext = pEntry->pContext;
    return S_OK;
}

// 0x7FF71995320 CMilWindowManager::LookupSprite
IDwmWindow *CMilWindowManager::LookupSprite(HSPRITE hSprite)
{
    CMilWindowContext *pContext = nullptr;
    HRESULT hr = LookupContext(hSprite, &pContext);
    return SUCCEEDED(hr) ? pContext->AsWindow() : nullptr;
}

// 0x7FF71982D2C CMilWindowManager::LookupWindow
IDwmWindow *CMilWindowManager::LookupWindow(HWND hwnd)
{
    CMilWindowContext *pContext = nullptr;
    LookupContext(hwnd, &pContext);
    return reinterpret_cast<IDwmWindow *>(pContext);
}

// ---- Lifetime -----------------------------------------------------------------------------------------------------------------

// 0x7FF71986DB4 CMilWindowManager::InitDwm
HRESULT CMilWindowManager::InitDwm(IDwmRedirectionClient *pClient, HMIL_CONNECTION__ *hConnection,
                                   HRESULT (*const pfnCallback)(const MIL_MESSAGE *))
{
    const WCHAR szName[] = L"Window Manager";

    m_lock.Enter();

    // A bounded copy, inlined, with room for 15 characters.
    WCHAR *pszTarget = m_mmTask.szTaskName;
    for (const WCHAR *pszSource = szName; pszTarget < m_mmTask.szTaskName + 15 && *pszSource; ++pszSource)
        *pszTarget++ = *pszSource;
    *pszTarget = 0;

    m_mmTask.hTask = nullptr;
    m_mmTask.dwTaskIndex = 0;
    m_mmTask.priority = AVRT_PRIORITY_NORMAL;
    m_pfnCallback = pfnCallback;
    m_pClient = pClient ? pClient : &g_desktopControlRedirectionClient;

    HRESULT hr = g_windowManager.EnsureRootWindow();
    if (FAILED(hr))
    {
        TraceHR(hr, 0xED);
    }
    else
    {
        if (hConnection)
        {
            MilTransport_AddRef(hConnection);
            m_hConnection = hConnection;
        }
        m_deviceState = MilCompositionDeviceState::NoDevice;
    }

    m_lock.Leave();
    return hr;
}

// 0x7FF7198C2D8 CMilWindowManager::DeInitDwm
// Sprites first, then windows, then what the transport holds. The client hears of each context it knows. The first failure is
// the result, and nothing stops the teardown.
HRESULT CMilWindowManager::DeInitDwm()
{
    HRESULT hrResult = S_OK;

    m_lock.Enter();

    g_windowManager.RevertMmTask();
    m_hwndShownDesktop = nullptr;   // PORT10
    m_rgCloaked.m_cCount = 0;       // PORT10
    m_rgCloaked.ShrinkToSize(sizeof(const CMilWindowContext *));
    m_rgAccents.m_cCount = 0;       // PORT10
    m_rgAccents.ShrinkToSize(sizeof(AccentWindow));
    for (UINT i = 0; i < m_rgDCompWindows.GetCount(); ++i)
    {
        if (m_rgDCompWindows[i].rgpClipData[0])
            FreeHeap(m_rgDCompWindows[i].rgpClipData[0]);
        if (m_rgDCompWindows[i].rgpClipData[1])
            FreeHeap(m_rgDCompWindows[i].rgpClipData[1]);
        for (HRGN hrgn : m_rgDCompWindows[i].rghrgnReported)
            if (hrgn)
                DeleteObject(hrgn);
    }
    m_rgDCompWindows.m_cCount = 0;  // PORT10
    m_rgDCompWindows.ShrinkToSize(sizeof(DCompWindow));
    for (UINT i = 0; i < m_rgDxWindows.GetCount(); ++i)
    {
        if (m_rgDxWindows[i].pClipData)
            FreeHeap(m_rgDxWindows[i].pClipData);
        if (m_rgDxWindows[i].hrgnReported)
            DeleteObject(m_rgDxWindows[i].hrgnReported);
    }
    m_rgDxWindows.m_cCount = 0;
    m_rgDxWindows.ShrinkToSize(sizeof(DxWindowState));
    ClearRigidTopMove();

    void *pvRestart = nullptr;
    while (!RtlIsGenericTableEmpty(&m_sprites.m_table))
    {
        HWND_WINDOW_CONTEXT_MAP_ENTRY *pEntry =
            static_cast<HWND_WINDOW_CONTEXT_MAP_ENTRY *>(RtlEnumerateGenericTableWithoutSplaying(&m_sprites.m_table, &pvRestart));
        CMilWindowContext *pContext = pEntry->pContext;
        HRESULT hr = m_pClient->DestroySprite(pContext->AsWindow());
        if (FAILED(hr))
            TraceHR(hr, 0x11F);
        if (SUCCEEDED(hrResult) && FAILED(hr))
            hrResult = hr;
        pContext->Release();
        RtlDeleteElementGenericTable(&m_sprites.m_table, pEntry);
        pvRestart = nullptr;
    }

    for (;;)
    {
        pvRestart = nullptr;
        if (RtlIsGenericTableEmpty(&m_windows.m_table))
            break;
        HWND_WINDOW_CONTEXT_MAP_ENTRY *pEntry =
            static_cast<HWND_WINDOW_CONTEXT_MAP_ENTRY *>(RtlEnumerateGenericTableWithoutSplaying(&m_windows.m_table, &pvRestart));
        CMilWindowContext *pContext = pEntry->pContext;
        CMilWindowContext *pParent = pContext->GetParent();
        HRESULT hr = m_pClient->DestroyWindow(pContext->AsWindow());
        if (FAILED(hr))
            TraceHR(hr, 0x135);
        if (SUCCEEDED(hrResult) && FAILED(hr))
            hrResult = hr;
        if (pParent)
            pParent->RemoveChild(pContext);
        pContext->Release();
        RtlDeleteElementGenericTable(&m_windows.m_table, pEntry);
    }

    if (m_pRoot)
    {
        m_pRoot->Release();
        m_pRoot = nullptr;
    }

    m_flushQueue.Flush();

    if (m_pChannel)
    {
        HRESULT hr = DuceHelper::Composition_RegisterForNotifications(m_pChannel, FALSE);
        if (FAILED(hr))
            TraceHR(hr, 0x15D);
        if (SUCCEEDED(hrResult) && FAILED(hr))
            hrResult = hr;
        hr = MilConnection_DestroyChannel(m_pChannel);
        if (FAILED(hr))
            TraceHR(hr, 0x161);
        if (SUCCEEDED(hrResult) && FAILED(hr))
            hrResult = hr;
        m_pChannel = nullptr;
    }

    if (m_hConnection)
    {
        MilTransport_Release(m_hConnection);
        m_hConnection = nullptr;
    }

    m_pClientChannel = nullptr;
    m_pClient = &g_dummyRedirectionClient;

    if (m_pFeedbackReader)
    {
        m_pFeedbackReader->DeletingDestructor(1);
        m_pFeedbackReader = nullptr;
    }

    m_rgPendingWrites.m_cCount = 0;
    m_rgPendingWrites.ShrinkToSize(sizeof(UINT));

    m_lock.Leave();
    return hrResult;
}

// 0x7FF71986C60 CMilWindowManager::EnsureRootWindow
HRESULT CMilWindowManager::EnsureRootWindow()
{
    return m_pRoot ? S_OK : CMilWindowContext::Create(&m_pRoot);
}

// 0x7FF71986F24 CMilWindowManager::SetClientChannel
void CMilWindowManager::SetClientChannel(MIL_CHANNEL__ *pChannel)
{
    CGuard guard(m_lock);
    m_pClientChannel = pChannel;
}

// 0x7FF71986A28 CMilWindowManager::SetClientRenderTarget
HRESULT CMilWindowManager::SetClientRenderTarget(MIL_CHANNEL__ *pChannel, UINT hRenderTarget)
{
    HRESULT hr = S_OK;
    CGuard guard(m_lock);
    if (pChannel)
    {
        hr = MilResource_DuplicateHandle(pChannel, hRenderTarget, m_pChannel, &m_hRenderTarget);
        if (FAILED(hr))
            return TraceHR(hr, 0x988);
        hr = MilChannel_CommitChannel(pChannel);
        if (FAILED(hr))
            TraceHR(hr, 0x98A);
    }
    else
    {
        m_hRenderTarget = 0;
    }
    return hr;
}

// 0x7FF71981290 CMilWindowManager::GetChannel
// Created on first use, a sibling of the client's. A channel that failed halfway stays, and the next call takes it as it is.
HRESULT CMilWindowManager::GetChannel(MIL_CHANNEL__ **ppChannel)
{
    if (!m_hConnection)
    {
        *ppChannel = nullptr;
        TraceList(c_rgTransportUnavailable, c_hrTransportUnavailable, 0xA30);
        return c_hrTransportUnavailable;
    }
    if (!m_pClientChannel)
    {
        *ppChannel = nullptr;
        TraceList(c_rgTransportUnavailable, c_hrTransportUnavailable, 0xA38);
        return c_hrTransportUnavailable;
    }
    if (!m_pChannel)
    {
        HRESULT hr = MilConnection_CreateChannel(m_hConnection, m_pClientChannel, &m_pChannel);
        if (FAILED(hr))
        {
            TraceList(c_rgTransportUnavailable, hr, 2622);
            return hr;
        }
        hr = MilChannel_SetReceiveBroadcastMessages(m_pChannel, true);
        if (FAILED(hr))
        {
            TraceList(c_rgTransportUnavailable, hr, 2624);
            return hr;
        }
        hr = DuceHelper::Composition_RegisterForNotifications(m_pChannel, TRUE);
        if (FAILED(hr))
        {
            TraceList(c_rgTransportUnavailable, hr, 2627);
            return hr;
        }
    }
    *ppChannel = m_pChannel;
    return S_OK;
}

// ---- Back channel -------------------------------------------------------------------------------------------------------------

// 0x7FF71981010 CMilWindowManager::WaitForMultipleObjects
// Waits, drains the channel whenever the wait said so, and returns once something else was signalled and the channel is empty.
HRESULT CMilWindowManager::WaitForMultipleObjects(DWORD cHandles, const HANDLE *phHandles, DWORD *pdwIndex)
{
    bool fWaiting = true;
    bool fDraining = false;
    HRESULT hr = S_OK;

    for (;;)
    {
        if (fDraining)
        {
            MIL_MESSAGE message;
            memset(&message, 0, sizeof(message));
            BOOL fMessage = FALSE;
            if (m_pChannel && SUCCEEDED(MilComposition_PeekNextMessage(m_pChannel, &message, sizeof(message), &fMessage)) && fMessage)
            {
                hr = g_windowManager.ProcessBackChannelMessage(&message);
                if (FAILED(hr))
                    return TraceHR(hr, 2051);
            }
            fDraining = fMessage != FALSE;
        }
        else
        {
            if (m_pChannel)
            {
                DWORD dwNow = GetTickCount();
                DWORD dwDue = m_flushQueue.Tick(dwNow);
                hr = MilComposition_WaitForNextMessage(m_pChannel, cHandles, phHandles, FALSE, dwDue - dwNow, pdwIndex);
                if (FAILED(hr))
                    return TraceHR(hr, 2080);
            }
            else
            {
                SetLastError(0);
                DWORD dwResult = ::WaitForMultipleObjects(cHandles, phHandles, FALSE, INFINITE);
                *pdwIndex = dwResult;
                if (dwResult == WAIT_FAILED)
                    return TraceHR(HrFromLastError(), 2090);
            }

            if (*pdwIndex == cHandles)
                fDraining = true;
            else if (*pdwIndex != WAIT_TIMEOUT)
                fWaiting = false;
        }

        if (!fWaiting && !fDraining)
            return hr;
    }
}

// 0x7FF71983CA0 CMilWindowManager::ProcessBackChannelMessage
HRESULT CMilWindowManager::ProcessBackChannelMessage(const MIL_MESSAGE *pMessage)
{
    HRESULT hr = S_OK;
    const int type = pMessage->type;
    const UINT *puMessage = reinterpret_cast<const UINT *>(pMessage);

    m_lock.Enter();
    switch (type)
    {
    case 4:
    case 6:
    case 7:
    case 12:
    case 14:
    case 15:
        if (m_pfnCallback)
        {
            hr = m_pfnCallback(pMessage);
            if (FAILED(hr))
                TraceHR(hr, 0xB9B);
        }
        break;

    case MilMessageClass::RenderStatusChange:
        g_windowManager.ProcessDeviceStateChange(static_cast<MilCompositionDeviceState::Enum>(puMessage[3]));
        hr = m_pClient->ProcessBackChannelMessage(pMessage);
        if (FAILED(hr))
            TraceHR(hr, 0xBA1);
        break;

    case MilMessageClass::RoundTripReply:
        hr = m_pClient->ProcessBackChannelMessage(pMessage);
        if (FAILED(hr))
            TraceHR(hr, 0xBA5);
        break;

    case MilMessageClass::AsyncFlushReply:
    {
        // A write-to-screen id goes off the list without a word. Anything else is a held flush.
        UINT i = 0;
        const UINT cPending = m_rgPendingWrites.GetCount();
        while (i < cPending && puMessage[2] != m_rgPendingWrites[i])
            ++i;
        if (i < cPending)
        {
            for (; i < cPending - 1; ++i)
                m_rgPendingWrites[i] = m_rgPendingWrites[i + 1];
            m_rgPendingWrites.m_cCount = cPending - 1;
        }
        else
        {
            hr = m_flushQueue.AsyncFlushReceived(reinterpret_cast<const MilMsgAsyncFlushReplyData *>(puMessage + 2));
            if (FAILED(hr))
                TraceHR(hr, 0xBAD);
        }
        break;
    }
    }
    m_lock.Leave();
    return hr;
}

// 0x7FF719866B8 CMilWindowManager::ProcessDeviceStateChange
// What the compositor says about the device. Nothing here reports a failure.
void CMilWindowManager::ProcessDeviceStateChange(MilCompositionDeviceState::Enum state)
{
    if (m_deviceState == static_cast<UINT>(state))
        return;

    switch (state)
    {
    case MilCompositionDeviceState::Normal:
        if (m_fMmcssEnabled)
            g_windowManager.ApplyMmTask();
        if (m_cVideos > 0)
            g_windowManager.SetTuningScheme(TUNING_SCHEME_VIDEO, true);
        g_windowManager.ProcessSharedSurfaceValidations();
        break;

    case MilCompositionDeviceState::NoDevice:
        g_windowManager.SetSharedSurfacesWithDxContentToInvalid();
        break;

    case MilCompositionDeviceState::Occluded:
        if (m_fMmcssEnabled)
            g_windowManager.RevertMmTask();
        if (m_cVideos > 0)
            g_windowManager.SetTuningScheme(TUNING_SCHEME_VIDEO, false);
        break;
    }
    m_deviceState = state;
}

// 0x7FF71986730 CMilWindowManager::ProcessSharedSurfaceValidations
void CMilWindowManager::ProcessSharedSurfaceValidations()
{
    void *pvRestart = nullptr;
    while (HWND_WINDOW_CONTEXT_MAP_ENTRY *pEntry =
               static_cast<HWND_WINDOW_CONTEXT_MAP_ENTRY *>(RtlEnumerateGenericTableWithoutSplaying(&m_windows.m_table, &pvRestart)))
    {
        pEntry->pContext->ValidateDxSharedSurface();
    }
}

// 0x7FF7199465C CMilWindowManager::SetSharedSurfacesWithDxContentToInvalid
void CMilWindowManager::SetSharedSurfacesWithDxContentToInvalid()
{
    void *pvRestart = nullptr;
    while (HWND_WINDOW_CONTEXT_MAP_ENTRY *pEntry =
               static_cast<HWND_WINDOW_CONTEXT_MAP_ENTRY *>(RtlEnumerateGenericTableWithoutSplaying(&m_windows.m_table, &pvRestart)))
    {
        if (pEntry->pContext->HasDXContent())
            pEntry->pContext->MarkSharedSurfaceInvalid();
    }
}

// ---- Flush --------------------------------------------------------------------------------------------------------------------

// 0x7FF7198BD1C CMilWindowManager::AsyncFlush
// The reply goes async first. Any failure is answered to the sender at once, so the message always gets its one reply, and the
// result here says nothing about that. The id of the process is the token the compositor flushes for.
HRESULT CMilWindowManager::AsyncFlush(DWORD dwProcessId, IPortMessage *pMessage)
{
    UINT id = 0;
    MIL_CHANNEL__ *pChannel = nullptr;
    AsyncFlushResponse *pResponse = nullptr;

    pMessage->SetMessageReplyAsync();

    HRESULT hr = m_flushQueue.AddElement(pMessage, &g_windowManager, &pResponse, &id);
    if (FAILED(hr))
    {
        TraceHR(hr, 0xA6B);
    }
    else
    {
        hr = g_windowManager.GetChannel(&pChannel);
        if (FAILED(hr))
        {
            TraceHR(hr, 0xA6D);
        }
        else
        {
            hr = DuceHelper::Transport_AsyncFlush(pChannel, dwProcessId, id);
            if (FAILED(hr))
            {
                TraceHR(hr, 0xA72);
            }
            else
            {
                hr = MilChannel_CommitChannel(pChannel);
                if (FAILED(hr))
                    TraceHR(hr, 0xA73);
                else
                    pResponse = nullptr;
            }
        }
    }

    if (FAILED(hr))
    {
        HRESULT hrComplete = g_windowManager.CompleteAsyncFlush(pMessage, hr);
        if (FAILED(hrComplete))
            TraceHR(hrComplete, 0xA82);
    }
    m_flushQueue.RemoveElement(pResponse);
    return S_OK;
}

// 0x7FF7198BE7C CMilWindowManager::CompleteAsyncFlush
HRESULT CMilWindowManager::CompleteAsyncFlush(IPortMessage *pMessage, HRESULT hrResult)
{
    PORT_MESSAGE *pMsg = pMessage->GetPortMessage();
    pMsg->DataLength = 8;
    CommandOf(pMsg)->hr = hrResult;
    pMsg->TotalLength = 48;
    HRESULT hr = pMessage->ReplyToRequest();
    if (FAILED(hr))
        TraceHR(hr, 0xAA6);
    return hr;
}

// 0x7FF7198C9D4 CMilWindowManager::QueuePendingWriteToScreenUpdate
// Its caller is DirtySprite, in layer 6.
HRESULT CMilWindowManager::QueuePendingWriteToScreenUpdate(MIL_CHANNEL__ *pChannel)
{
    UINT id = m_flushQueue.NextId();
    HRESULT hr = DuceHelper::Transport_AsyncFlush(pChannel, 0, id);
    if (FAILED(hr))
        return TraceHR(hr, 0xABE);
    hr = m_rgPendingWrites.Add(id);
    if (FAILED(hr))
        TraceHR(hr, 0xAC0);
    return hr;
}

// 0x7FF71984358 CMilWindowManager::WaitForPendingWriteToScreenUpdates
HRESULT CMilWindowManager::WaitForPendingWriteToScreenUpdates(MIL_CHANNEL__ *pChannel)
{
    HRESULT hr = S_OK;
    if (m_rgPendingWrites.GetCount())
    {
        m_rgPendingWrites.m_cCount = 0;
        m_rgPendingWrites.ShrinkToSize(sizeof(UINT));
        hr = MilComposition_SyncFlush(pChannel);
        if (FAILED(hr))
            TraceHR(hr, 0xAD8);
    }
    return hr;
}

// ---- Scheduling ---------------------------------------------------------------------------------------------------------------

// 0x7FF71988F44 CMilWindowManager::EnableMMCSS
// Remembers the wish, and applies it only while the device is up: ProcessDeviceStateChange does it otherwise.
HRESULT CMilWindowManager::EnableMMCSS(bool fEnable)
{
    HRESULT hr = S_OK;
    if (fEnable)
    {
        if (m_deviceState == MilCompositionDeviceState::Normal && !m_fMmcssEnabled)
        {
            hr = g_windowManager.ApplyMmTask();
            if (FAILED(hr))
                TraceList(c_rgMmcssExpected, hr, 0xC34);
        }
    }
    else if (m_fMmcssEnabled)
    {
        hr = g_windowManager.RevertMmTask();
        if (FAILED(hr))
            TraceList(c_rgMmcssExpected, hr, 0xC3A);
    }
    m_fMmcssEnabled = fEnable;
    return hr == c_hrTransportUnavailable ? c_hrCompositionDisabled : hr;
}

// 0x7FF71988FC8 CMilWindowManager::PlayingVideo
// A count of videos. The first one needs the device up, and the last one ends the scheme in any state.
HRESULT CMilWindowManager::PlayingVideo(bool fPlaying)
{
    if (fPlaying)
    {
        ++m_cVideos;
        if (m_deviceState == MilCompositionDeviceState::Normal && m_cVideos == 1)
            SetTuningScheme(TUNING_SCHEME_VIDEO, true);
    }
    else
    {
        --m_cVideos;
        if (m_cVideos == 0)
            SetTuningScheme(TUNING_SCHEME_VIDEO, false);
    }
    return S_OK;
}

// 0x7FF719893B8 CMilWindowManager::SetTuningScheme
HRESULT CMilWindowManager::SetTuningScheme(TUNING_SCHEME scheme, bool fEnable)
{
    CGuard guard(m_lock);
    MIL_CHANNEL__ *pChannel = nullptr;
    HRESULT hr = GetChannel(&pChannel);
    if (FAILED(hr))
    {
        TraceList(c_rgTuningExpected, hr, 0xCF9);
        return hr;
    }
    hr = DuceHelper::Composition_SetTuningScheme(pChannel, scheme, fEnable);
    if (FAILED(hr))
    {
        TraceList(c_rgTuningExpected, hr, 0xCFA);
        return hr;
    }
    hr = MilChannel_CommitChannel(pChannel);
    if (FAILED(hr))
        TraceList(c_rgTuningExpected, hr, 0xCFB);
    return hr;
}

// 0x7FF71989580 CMilWindowManager::RevertMmTask
HRESULT CMilWindowManager::RevertMmTask()
{
    MIL_CHANNEL__ *pChannel = nullptr;
    CGuard guard(m_lock);
    if (m_mmTask.hTask)
    {
        AvRevertMmThreadCharacteristics(m_mmTask.hTask);
        m_mmTask.dwTaskIndex = 0;
        m_mmTask.hTask = nullptr;
    }
    HRESULT hr = g_windowManager.GetChannel(&pChannel);
    if (FAILED(hr))
    {
        TraceList(c_rgTransportUnavailable, hr, 0xC16);
        return hr;
    }
    hr = DuceHelper::Composition_SetCurrentMmTask(pChannel, nullptr);
    if (FAILED(hr))
    {
        TraceList(c_rgTransportUnavailable, hr, 0xC17);
        return hr;
    }
    hr = MilChannel_CommitChannel(pChannel);
    if (FAILED(hr))
        TraceList(c_rgTransportUnavailable, hr, 0xC18);
    return hr;
}

// 0x7FF719896B0 CMilWindowManager::ApplyMmTask
HRESULT CMilWindowManager::ApplyMmTask()
{
    HRESULT hr = S_OK;
    MIL_CHANNEL__ *pChannel = nullptr;
    UINT line = 0;

    CGuard guard(m_lock);
    if (!m_mmTask.szTaskName[0] || m_mmTask.hTask)
        return S_OK;

    SetLastError(0);
    m_mmTask.hTask = AvSetMmThreadCharacteristicsW(m_mmTask.szTaskName, &m_mmTask.dwTaskIndex);
    if (!m_mmTask.hTask)
    {
        hr = HrFromLastError();
        line = 3024;
    }
    else
    {
        SetLastError(0);
        if (!AvSetMmThreadPriority(m_mmTask.hTask, m_mmTask.priority))
        {
            hr = HrFromLastError();
            line = 3028;
        }
        else if (FAILED(hr = g_windowManager.GetChannel(&pChannel)))
        {
            line = 3034;
        }
        else if (FAILED(hr = DuceHelper::Composition_SetCurrentMmTask(pChannel, &m_mmTask)))
        {
            line = 3035;
        }
        else if (FAILED(hr = MilChannel_CommitChannel(pChannel)))
        {
            line = 3036;
        }
    }

    if (FAILED(hr))
    {
        TraceList(c_rgTransportUnavailable, hr, line);
        if (hr == c_hrInvalidPriority)
            m_mmTask.priority = AVRT_PRIORITY_NORMAL;
        else if (m_mmTask.hTask)
            g_windowManager.RevertMmTask();
    }
    return hr;
}

// 0x7FF71986FE0 CMilWindowManager::LockMemoryAllocations
HRESULT CMilWindowManager::LockMemoryAllocations(bool fLock)
{
    MIL_CHANNEL__ *pChannel = nullptr;
    HRESULT hr = g_windowManager.GetChannel(&pChannel);
    if (FAILED(hr))
    {
        TraceList(c_rgMmcssExpected, hr, 0xC8F);
        return hr;
    }
    hr = DuceHelper::Composition_LockMemoryAllocations(pChannel, fLock);
    if (FAILED(hr))
    {
        TraceList(c_rgMmcssExpected, hr, 0xC91);
        return hr;
    }
    hr = MilChannel_CommitChannel(pChannel);
    if (FAILED(hr))
        TraceList(c_rgMmcssExpected, hr, 0xC92);
    return hr;
}

// 0x7FF71995170 CMilWindowManager::RecreateDisplaySet
HRESULT CMilWindowManager::RecreateDisplaySet()
{
    HRESULT hr = S_OK;
    CGuard guard(m_lock);
    MIL_CHANNEL__ *pChannel = nullptr;
    if (m_hRenderTarget)
    {
        hr = g_windowManager.GetChannel(&pChannel);
        if (FAILED(hr))
        {
            TraceList(c_rgTransportUnavailable, hr, 0x7CA);
            return hr;
        }
        hr = DuceHelper::CompositionTarget_RecreateDisplaySet(pChannel, m_hRenderTarget);
        if (FAILED(hr))
            TraceList(c_rgTransportUnavailable, hr, 0x7CD);
    }
    return hr;
}

// 0x7FF71995354 CMilWindowManager::ShouldHibernateDwm
// The registry decides if it says 1 or 2 (1 hibernates); otherwise 100 MB of working set and video memory is the limit.
HRESULT CMilWindowManager::ShouldHibernateDwm(bool *pfHibernate)
{
    HRESULT hr = S_OK;
    VM_COUNTERS_SIZES counters;
    CGuard guard(m_lock);
    *pfHibernate = false;

    DWORD dwAlways = 0;
    if (DwmRegGetPreferenceDword(L"AlwaysHibernateThumbnails", &dwAlways) != ERROR_SUCCESS || dwAlways == 0)
    {
        if (NtQueryInformationProcess(GetCurrentProcess(), static_cast<PROCESSINFOCLASS>(c_ProcessVmCounters), &counters,
                                      sizeof(counters), nullptr) >= 0)
        {
            void *pvRestart = nullptr;
            UINT64 cbVideo = 0;
            while (HWND_WINDOW_CONTEXT_MAP_ENTRY *pEntry =
                       static_cast<HWND_WINDOW_CONTEXT_MAP_ENTRY *>(RtlEnumerateGenericTableWithoutSplaying(&m_windows.m_table, &pvRestart)))
            {
                cbVideo += pEntry->pContext->GetVideoMemory();
            }
            *pfHibernate = cbVideo + counters.WorkingSetSize <= c_cbHibernateLimit;
        }
        else
        {
            hr = E_FAIL;
            TraceHR(hr, 0xB00);
        }
    }
    else
    {
        *pfHibernate = dwAlways == 1;
    }
    return hr;
}

// 0x7FF7198804C CMilWindowManager::CaptureScreenBits
// Moved here from layer 6, as it needs no window. With no render target, the capture's own result carries the failure.
HRESULT CMilWindowManager::CaptureScreenBits(int x, int y, int cx, int cy, unsigned __int64 hSection, DXGI_FORMAT *pFormat, void **phSection,
                                             LONG *phr)
{
    HRESULT hr = S_OK;
    CGuard guard(m_lock);
    MIL_CHANNEL__ *pChannel = nullptr;
    void *hResult = nullptr;

    if (!m_hRenderTarget)
    {
        *phr = c_hrNoRenderTarget;
        return S_OK;
    }

    hr = g_windowManager.GetChannel(&pChannel);
    if (FAILED(hr))
    {
        TraceList(c_rgCaptureExpected, hr, 0x6CD);
        return hr;
    }
    hr = DuceHelper::CompositionTarget_CaptureBits(pChannel, m_hRenderTarget, x, y, cx, cy, hSection, pFormat, &hResult, phr);
    if (FAILED(hr))
        TraceList(c_rgCaptureExpected, hr, 0x6D8);
    else if (*phr >= 0)
        *phSection = hResult;
    return hr;
}

// ---- Identity -----------------------------------------------------------------------------------------------------------------

// Inlined in the two below.
// BUG FIX (dwmredir.md section 11, item 11): when the table still has the handle, of a window whose destruction failed, the original
// leaves that one's context in it, and the new window is never found. Ours puts the new context in its place.
bool CMilWindowManager::AddContext(RTL_GENERIC_TABLE *pTable, void *key, CMilWindowContext *pContext)
{
    HWND_WINDOW_CONTEXT_MAP_ENTRY entry = {key, pContext};
    BOOLEAN fNew = FALSE;
    auto *pEntry = static_cast<HWND_WINDOW_CONTEXT_MAP_ENTRY *>(RtlInsertElementGenericTable(pTable, &entry, sizeof(entry), &fNew));
    if (!pEntry)
        return false;
    pContext->AddRef();
    if (!fNew)
    {
        CMilWindowContext *pStale = pEntry->pContext;
        pEntry->pContext = pContext;
        pStale->Release();
    }
    return true;
}

// 0x7FF719828F0 CMilWindowManager::AddWindowContextForWindow
HRESULT CMilWindowManager::AddWindowContextForWindow(CMilWindowContext *pContext, HWND hwnd)
{
    return AddContext(&m_windows.m_table, hwnd, pContext) ? S_OK : TraceHR(E_OUTOFMEMORY, 0x9B9);
}

// 0x7FF719838A4 CMilWindowManager::RemoveWindowContextForWindow
void CMilWindowManager::RemoveWindowContextForWindow(CMilWindowContext *pContext)
{
    HWND_WINDOW_CONTEXT_MAP_ENTRY key = {pContext->GetWindowHandle(), nullptr};
    if (RtlDeleteElementGenericTable(&m_windows.m_table, &key))
        pContext->Release();
}

// 0x7FF71985600 CMilWindowManager::AddWindowContextForSprite
HRESULT CMilWindowManager::AddWindowContextForSprite(CMilWindowContext *pContext, HSPRITE hSprite)
{
    return AddContext(&m_sprites.m_table, hSprite, pContext) ? S_OK : TraceHR(E_OUTOFMEMORY, 0x9EE);
}

// 0x7FF71983ACC CMilWindowManager::RemoveWindowContextForSprite
void CMilWindowManager::RemoveWindowContextForSprite(CMilWindowContext *pContext)
{
    HWND_WINDOW_CONTEXT_MAP_ENTRY key = {pContext->GetSpriteHandle(), nullptr};
    if (RtlDeleteElementGenericTable(&m_sprites.m_table, &key))
        pContext->Release();
}

// ---- About a window -----------------------------------------------------------------------------------------------------------
//
// The stubs take the message and do nothing, as their layer's content does not exist yet. A stub that answers a sync message
// says what LookupContext says about a window that does not exist.

// Inlined in CreateSprite.
HRESULT CMilWindowManager::AttachSprite(CMilWindowContext *pContext, HSPRITE hSprite, const RECT *prc, UINT flags, const void *pInfo)
{
    HRESULT hr = AddWindowContextForSprite(pContext, hSprite);
    if (FAILED(hr))
        return TraceHR(hr, 0x1DF);
    hr = pContext->UpdateSpriteHandle(hSprite);
    if (FAILED(hr))
        return TraceHR(hr, 0x1E4);

    pContext->SetCreateSpriteAttributes(prc, pInfo, flags);

    hr = pContext->EnsureWindowRootNode();
    if (FAILED(hr))
        return TraceHR(hr, 0x1F9);
    hr = pContext->NotifyCreateSprite();
    if (FAILED(hr))
        return TraceHR(hr, 0x1FB);
    return hr;
}

// 0x7FF7198548C CMilWindowManager::CreateSprite
// With no HWND the context is held by the sprite table alone.
// BUG FIX: when a step fails for such a sprite, the original keeps the creation reference too.
HRESULT CMilWindowManager::CreateSprite(HSPRITE hSprite, HWND hwnd, const RECT *prc, UINT flags, const void *pInfo)
{
    CGuard guard(m_lock);

    CMilWindowContext *pContext = nullptr;
    HRESULT hr;
    if (hwnd)
    {
        hr = LookupContext(hwnd, &pContext);
        if (FAILED(hr))
            return TraceHR(hr, 0x1CC);
        hr = AttachSprite(pContext, hSprite, prc, flags, pInfo);
        if (SUCCEEDED(hr) && FAILED(hr = pContext->DxValidate()))
            TraceHR(hr, 0x206);
    }
    else
    {
        hr = CMilWindowContext::Create(&pContext);
        if (FAILED(hr))
            return TraceHR(hr, 0x1D6);
        hr = AttachSprite(pContext, hSprite, prc, flags, pInfo);
        pContext->Release();
    }
    return hr;
}

// 0x7FF71983A08 CMilWindowManager::DestroySprite
// A failed notification leaves the sprite in the table, invisible.
HRESULT CMilWindowManager::DestroySprite(HSPRITE hSprite)
{
    CGuard guard(m_lock);

    CMilWindowContext *pContext = nullptr;
    HRESULT hr = LookupContext(hSprite, &pContext);
    if (FAILED(hr))
        return TraceHR(hr, 0x225);

    pContext->AddRef();
    ClearRigidTopMove(pContext);
    pContext->ClearVisible();
    hr = pContext->NotifyDestroy();
    if (FAILED(hr))
    {
        TraceHR(hr, 0x231);
    }
    else
    {
        pContext->ResetSpriteAttributes();
        RemoveWindowContextForSprite(pContext);
        hr = pContext->UpdateSpriteHandle(nullptr);
        if (FAILED(hr))
            TraceHR(hr, 0x243);
        // PORT10: a child window that is layered no more lets go of its ancestor's node.
        if (SUCCEEDED(hr) && IsDCompConnected(pContext))
        {
            hr = pContext->DxValidate();
            if (FAILED(hr))
                TraceHR(hr, 40172);
        }
    }
    pContext->Release();
    return hr;
}

// 0x7FF7198C810 CMilWindowManager::DirtySprite
HRESULT CMilWindowManager::DirtySprite(MILCMD_DWM_REDIRECTION_DIRTYSPRITE *pCommand)
{
    CGuard guard(m_lock);

    CMilWindowContext *pContext = nullptr;
    HRESULT hr = LookupContext(pCommand->hSprite, &pContext);
    if (FAILED(hr))
        return TraceHR(hr, 0x25F);
    hr = pContext->DirtySprite(pCommand->uToken, pCommand->uValue);
    if (FAILED(hr))
        TraceHR(hr, 0x261);
    return hr;
}

// 0x7FF719832D4 CMilWindowManager::ZOrderSprite
// An unknown sprite is not an error, and an unknown neighbour is.
HRESULT CMilWindowManager::ZOrderSprite(HSPRITE hSprite, HSPRITE hSpriteInsertAfter)
{
    CGuard guard(m_lock);

    CMilWindowContext *pContext = nullptr;
    CMilWindowContext *pInsertAfter = nullptr;
    if (FAILED(LookupContext(hSprite, &pContext)))
        return S_OK;
    if (hSpriteInsertAfter)
    {
        HRESULT hr = LookupContext(hSpriteInsertAfter, &pInsertAfter);
        if (FAILED(hr))
            return TraceHR(hr, 0x331);
    }
    HRESULT hr = pContext->NotifyZorder(pInsertAfter);
    if (FAILED(hr))
        TraceHR(hr, 0x337);
    return hr;
}

// 0x7FF71984000 CMilWindowManager::UpdateSprite
// No check here: an unknown sprite is said by nothing.
HRESULT CMilWindowManager::UpdateSprite(HSPRITE hSprite, void *pFlags, void *pInfo, void *pCachedAttributes, HLSURF hSurface, UINT style, DWORD cx, DWORD cy)
{
    CGuard guard(m_lock);

    CMilWindowContext *pContext = nullptr;
    HRESULT hr = LookupContext(hSprite, &pContext);
    if (SUCCEEDED(hr))
        hr = pContext->UpdateSprite(static_cast<UINT *>(pFlags), pInfo, pCachedAttributes, hSurface, style, cx, cy);
    return hr;
}

// 0x7FF71982E9C CMilWindowManager::ShowSprite
HRESULT CMilWindowManager::ShowSprite(HSPRITE hSprite, int fShow)
{
    CGuard guard(m_lock);

    CMilWindowContext *pContext = nullptr;
    HRESULT hr = LookupContext(hSprite, &pContext);
    if (SUCCEEDED(hr))
    {
        ClearRigidTopMove(pContext);
        pContext->SetVisible(fShow);
        hr = pContext->NotifyShow();
        if (FAILED(hr))
            TraceHR(hr, 0x2A2);
    }
    return hr;
}

// PORT10: not in the original. Whether the window belongs to a desktop other than the shown one. A window that is under no
// desktop window (not linked yet) is not hidden.
bool CMilWindowManager::IsOnHiddenDesktop(const CMilWindowContext *pContext) const
{
    if (!m_hwndShownDesktop)
        return false;
    while (pContext && !pContext->IsDesktop())
        pContext = pContext->GetParent();
    return pContext && pContext->GetHwnd() != m_hwndShownDesktop;
}

// PORT10: not in the original. The cloaked windows, a handful at most (the shell's surfaces between uses).
bool CMilWindowManager::IsCloaked(const CMilWindowContext *pContext) const
{
    for (UINT i = 0; i < m_rgCloaked.GetCount(); ++i)
    {
        if (m_rgCloaked[i] == pContext)
            return true;
    }
    return false;
}

HRESULT CMilWindowManager::SetCloaked(const CMilWindowContext *pContext, bool fCloaked)
{
    const UINT cCloaked = m_rgCloaked.GetCount();
    UINT i = 0;
    while (i < cCloaked && m_rgCloaked[i] != pContext)
        ++i;
    if (fCloaked)
        return i < cCloaked ? S_OK : m_rgCloaked.Add(pContext);
    if (i < cCloaked)
    {
        m_rgCloaked[i] = m_rgCloaked[cCloaked - 1];
        m_rgCloaked.m_cCount = cCloaked - 1;
    }
    return S_OK;
}

// PORT10: not in the original. The accent policies (CMilWindowManager.h).
ACCENT_POLICY CMilWindowManager::GetAccentPolicy(const CMilWindowContext *pContext) const
{
    for (UINT i = 0; i < m_rgAccents.GetCount(); ++i)
    {
        if (m_rgAccents[i].pContext == pContext)
            return m_rgAccents[i].policy;
    }
    const ACCENT_POLICY none = {};
    return none;
}

HRESULT CMilWindowManager::SetAccentPolicy(const CMilWindowContext *pContext, const ACCENT_POLICY &policy)
{
    const UINT cAccents = m_rgAccents.GetCount();
    UINT i = 0;
    while (i < cAccents && m_rgAccents[i].pContext != pContext)
        ++i;
    const ACCENT_POLICY none = {};
    if (memcmp(&policy, &none, sizeof(policy)) != 0)
    {
        if (i < cAccents)
        {
            m_rgAccents[i].policy = policy;
            return S_OK;
        }
        const AccentWindow window = {pContext, policy};
        return m_rgAccents.Add(window);
    }
    if (i < cAccents)
    {
        m_rgAccents[i] = m_rgAccents[cAccents - 1];
        m_rgAccents.m_cCount = cAccents - 1;
    }
    return S_OK;
}

// PORT10: not in the original. The windows with targets (CMilWindowManager.h).
const CMilWindowManager::DCompWindow *CMilWindowManager::FindDCompWindow(const CMilWindowContext *pContext) const
{
    for (UINT i = 0; i < m_rgDCompWindows.GetCount(); ++i)
    {
        if (m_rgDCompWindows[i].pContext == pContext)
            return &m_rgDCompWindows[i];
    }
    return nullptr;
}

CMilWindowManager::DCompWindow *CMilWindowManager::FindDCompWindowMutable(const CMilWindowContext *pContext)
{
    return const_cast<DCompWindow *>(FindDCompWindow(pContext));
}

bool CMilWindowManager::HasDCompTargets(const CMilWindowContext *pContext) const
{
    const DCompWindow *pWindow = FindDCompWindow(pContext);
    return pWindow && pWindow->targets;
}

// An entry without targets stays while its node is connected (CMilWindowContext::DetachDCompTarget lets it go).
HRESULT CMilWindowManager::SetDCompTarget(const CMilWindowContext *pContext, bool fTopmost, bool fHas)
{
    const UINT bit = fTopmost ? 2 : 1;
    const UINT slot = fTopmost ? 1 : 0;
    DCompWindow *pWindow = FindDCompWindowMutable(pContext);
    if (!pWindow)
    {
        if (!fHas)
            return S_OK;
        DCompWindow window = {};
        window.pContext = pContext;
        window.targets = bit;
        return m_rgDCompWindows.Add(window);
    }
    if (pWindow->rgpClipData[slot])
    {
        FreeHeap(pWindow->rgpClipData[slot]);
        pWindow->rgpClipData[slot] = nullptr;
        pWindow->rgcbClipData[slot] = 0;
    }
    if (pWindow->rghrgnReported[slot])
    {
        DeleteObject(pWindow->rghrgnReported[slot]);
        pWindow->rghrgnReported[slot] = nullptr;
    }
    pWindow->targets = fHas ? pWindow->targets | bit : pWindow->targets & ~bit;
    if (!pWindow->targets && !pWindow->pAncestor)
        ForgetDCompWindow(pContext);
    return S_OK;
}

// A layered child window without targets gets its entry here, and keeps it until it goes.
HRESULT CMilWindowManager::SetDCompConnection(const CMilWindowContext *pContext, CMilWindowContext *pAncestor,
                                              HMIL_RESOURCE hAncestorNode)
{
    DCompWindow *pWindow = FindDCompWindowMutable(pContext);
    if (!pWindow)
    {
        if (!pAncestor)
            return S_OK;
        DCompWindow window = {};
        window.pContext = pContext;
        window.pAncestor = pAncestor;
        window.hAncestorNode = hAncestorNode;
        return m_rgDCompWindows.Add(window);
    }
    pWindow->pAncestor = pAncestor;
    pWindow->hAncestorNode = pAncestor ? hAncestorNode : 0;
    pWindow->fHasOffset = false;
    return S_OK;
}

bool CMilWindowManager::UpdateDCompTargetClipCache(const CMilWindowContext *pContext, bool fTopmost, RGNDATA **ppData,
                                                   UINT cbData)
{
    DCompWindow *pWindow = FindDCompWindowMutable(pContext);
    if (!pWindow || !ppData || !*ppData)
        return true;
    const UINT slot = fTopmost ? 1 : 0;
    if (pWindow->rgpClipData[slot] && pWindow->rgcbClipData[slot] == cbData &&
        memcmp(pWindow->rgpClipData[slot], *ppData, cbData) == 0)
        return false;
    if (pWindow->rgpClipData[slot])
        FreeHeap(pWindow->rgpClipData[slot]);
    pWindow->rgpClipData[slot] = *ppData;
    pWindow->rgcbClipData[slot] = cbData;
    *ppData = nullptr;
    return true;
}

// PORT10: OpenDWM's 0x4F000027 (19041 dwmredir CWindowContext::UpdateVisRgn 0x180003830). win32k tracks the region of
// every DComp target and DX swap-chain window (type 1 = bottom DComp target and DX clip; type 0 = topmost DComp target)
// and reports each change, so the clip is made of what it reported last and win32k is not asked for it
// (CMilWindowContext::SendDCompTargetClip / DxCreateClip). A region that came without its rectangles is asked for.
static HRGN BuildRegionFromRects(UINT cRects, const RECT *prc)
{
    if (cRects == ~0u)
        return nullptr;
    HRGN hrgn = CreateRectRgn(0, 0, 0, 0);
    for (UINT i = 0; hrgn && i < cRects; ++i)
    {
        HRGN hrgnRect = CreateRectRgnIndirect(&prc[i]);
        if (!hrgnRect || CombineRgn(hrgn, hrgn, hrgnRect, RGN_OR) == ERROR)
        {
            DeleteObject(hrgn);
            hrgn = nullptr;
        }
        if (hrgnRect)
            DeleteObject(hrgnRect);
    }
    return hrgn;
}

HRESULT CMilWindowManager::NotifyDCompTargetRgnChange(HWND hwnd, bool fTopmost, UINT cRects, const RECT *prc)
{
    CGuard guard(m_lock);
    CMilWindowContext *pContext = nullptr;
    if (FAILED(LookupContext(hwnd, &pContext)))
        return S_OK;
    HRESULT hr = S_OK;
    DCompWindow *pWindow = FindDCompWindowMutable(pContext);
    if (pWindow && (pWindow->targets & (fTopmost ? 2 : 1)))
    {
        HRGN &hrgn = pWindow->rghrgnReported[fTopmost ? 1 : 0];
        if (hrgn)
            DeleteObject(hrgn);
        hrgn = BuildRegionFromRects(cRects, prc);
        hr = pContext->RefreshDCompTargetClipAndCommit();
        if (FAILED(hr))
            TraceHR(hr, 40209);
    }
    // Type 1 (!fTopmost) is also the tracked visible region of a DX swap-chain window (19041 win32kfull
    // CVisRgnTrackerProp::Update 0x1C00E773C bit 0x02, dwmredir CWindowContext::UpdateVisRgn 0x180003830).
    if (!fTopmost && pContext->HasDxContentFlag())
    {
        if (DxWindowState *pDx = EnsureDxWindow(pContext))
        {
            if (pDx->hrgnReported)
                DeleteObject(pDx->hrgnReported);
            pDx->hrgnReported = BuildRegionFromRects(cRects, prc);
        }
        HRESULT hrDx = pContext->RefreshDxClipAndCommit();
        if (FAILED(hrDx))
        {
            TraceHR(hrDx, 40210);
            if (SUCCEEDED(hr))
                hr = hrDx;
        }
    }
    return hr;
}

const CMilWindowManager::DxWindowState *CMilWindowManager::FindDxWindow(const CMilWindowContext *pContext) const
{
    for (UINT i = 0; i < m_rgDxWindows.GetCount(); ++i)
    {
        if (m_rgDxWindows[i].pContext == pContext)
            return &m_rgDxWindows[i];
    }
    return nullptr;
}

CMilWindowManager::DxWindowState *CMilWindowManager::FindDxWindowMutable(const CMilWindowContext *pContext)
{
    for (UINT i = 0; i < m_rgDxWindows.GetCount(); ++i)
    {
        if (m_rgDxWindows[i].pContext == pContext)
            return &m_rgDxWindows[i];
    }
    return nullptr;
}

CMilWindowManager::DxWindowState *CMilWindowManager::EnsureDxWindow(const CMilWindowContext *pContext)
{
    if (DxWindowState *pState = FindDxWindowMutable(pContext))
        return pState;
    DxWindowState state = {};
    state.pContext = pContext;
    if (FAILED(m_rgDxWindows.Add(state)))
        return nullptr;
    return &m_rgDxWindows[m_rgDxWindows.GetCount() - 1];
}

bool CMilWindowManager::MatchesDxClipCache(const CMilWindowContext *pContext, bool fEmpty, const RGNDATA *pData, UINT cbData) const
{
    const DxWindowState *pState = FindDxWindow(pContext);
    if (!pState || !pState->fHasClip)
        return false;
    if (fEmpty)
        return pState->fEmptyClip;
    return !pState->fEmptyClip && pState->pClipData && pData && pState->cbClipData == cbData &&
        memcmp(pState->pClipData, pData, cbData) == 0;
}

void CMilWindowManager::SetDxClipCache(const CMilWindowContext *pContext, bool fEmpty, RGNDATA **ppData, UINT cbData)
{
    DxWindowState *pState = EnsureDxWindow(pContext);
    if (!pState)
        return;
    if (pState->pClipData)
    {
        FreeHeap(pState->pClipData);
        pState->pClipData = nullptr;
        pState->cbClipData = 0;
    }
    pState->fHasClip = true;
    pState->fEmptyClip = fEmpty;
    if (!fEmpty && ppData && *ppData)
    {
        pState->pClipData = *ppData;
        pState->cbClipData = cbData;
        *ppData = nullptr;
    }
}

void CMilWindowManager::ClearDxClipCache(const CMilWindowContext *pContext)
{
    if (DxWindowState *pState = FindDxWindowMutable(pContext))
    {
        if (pState->pClipData)
        {
            FreeHeap(pState->pClipData);
            pState->pClipData = nullptr;
            pState->cbClipData = 0;
        }
        pState->fHasClip = false;
        pState->fEmptyClip = false;
    }
}

bool CMilWindowManager::MatchesDxTransformCache(const CMilWindowContext *pContext, int x, int y) const
{
    const DxWindowState *pState = FindDxWindow(pContext);
    return pState && pState->fHasTransform && pState->lastTransformX == x && pState->lastTransformY == y;
}

void CMilWindowManager::SetDxTransformCache(const CMilWindowContext *pContext, int x, int y)
{
    if (DxWindowState *pState = EnsureDxWindow(pContext))
    {
        pState->fHasTransform = true;
        pState->lastTransformX = x;
        pState->lastTransformY = y;
    }
}

void CMilWindowManager::ClearDxTransformCache(const CMilWindowContext *pContext)
{
    if (DxWindowState *pState = FindDxWindowMutable(pContext))
        pState->fHasTransform = false;
}

HRGN CMilWindowManager::GetDxReportedRgn(const CMilWindowContext *pContext) const
{
    const DxWindowState *pState = FindDxWindow(pContext);
    return pState ? pState->hrgnReported : nullptr;
}

void CMilWindowManager::ClearDxReportedRgn(const CMilWindowContext *pContext)
{
    if (DxWindowState *pState = FindDxWindowMutable(pContext))
    {
        if (pState->hrgnReported)
        {
            DeleteObject(pState->hrgnReported);
            pState->hrgnReported = nullptr;
        }
    }
}

void CMilWindowManager::ForgetDxWindow(const CMilWindowContext *pContext)
{
    const UINT cWindows = m_rgDxWindows.GetCount();
    for (UINT i = 0; i < cWindows; ++i)
    {
        if (m_rgDxWindows[i].pContext == pContext)
        {
            if (m_rgDxWindows[i].pClipData)
                FreeHeap(m_rgDxWindows[i].pClipData);
            if (m_rgDxWindows[i].hrgnReported)
                DeleteObject(m_rgDxWindows[i].hrgnReported);
            m_rgDxWindows[i] = m_rgDxWindows[cWindows - 1];
            m_rgDxWindows.m_cCount = cWindows - 1;
            return;
        }
    }
}

void CMilWindowManager::ClearRigidTopMove(const CMilWindowContext *pTop)
{
    if (!pTop || m_rigidTopMove.pTop == pTop)
        m_rigidTopMove = {};
}

bool CMilWindowManager::TryMatchRigidTopMove(const CMilWindowContext *pTop, int dx, int dy)
{
    if (!pTop)
        return false;
    if (m_rigidTopMove.fPending && m_rigidTopMove.pTop == pTop && m_rigidTopMove.dx == dx && m_rigidTopMove.dy == dy)
        return true;
    RECT rcLive = {};
    if (!pTop->MatchesLiveRigidTranslation(dx, dy, &rcLive))
        return false;
    m_rigidTopMove.pTop = pTop;
    m_rigidTopMove.dx = dx;
    m_rigidTopMove.dy = dy;
    m_rigidTopMove.rcTarget = rcLive;
    m_rigidTopMove.fPending = true;
    m_rigidTopMove.fSkipTopMove = false;
    return true;
}

void CMilWindowManager::MarkRigidTopSpriteUpdated(const CMilWindowContext *pTop, const RECT &rcWindow)
{
    m_rigidTopMove.pTop = pTop;
    m_rigidTopMove.dx = 0;
    m_rigidTopMove.dy = 0;
    m_rigidTopMove.rcTarget = rcWindow;
    m_rigidTopMove.fPending = false;
    m_rigidTopMove.fSkipTopMove = true;
}

bool CMilWindowManager::ConsumeRigidTopMoveSize(const CMilWindowContext *pTop, const RECT &rcWindow)
{
    if (m_rigidTopMove.fSkipTopMove && m_rigidTopMove.pTop == pTop && EqualRect(&m_rigidTopMove.rcTarget, &rcWindow))
    {
        m_rigidTopMove = {};
        return true;
    }
    return false;
}

void CMilWindowManager::ForgetDCompConnectionsTo(const CMilWindowContext *pAncestor)
{
    for (UINT i = 0; i < m_rgDCompWindows.GetCount(); ++i)
    {
        if (m_rgDCompWindows[i].pAncestor == pAncestor)
        {
            m_rgDCompWindows[i].pAncestor = nullptr;
            m_rgDCompWindows[i].hAncestorNode = 0;
            m_rgDCompWindows[i].fHasOffset = false;
        }
    }
}

bool CMilWindowManager::HasDCompConnectionsTo(const CMilWindowContext *pAncestor) const
{
    for (UINT i = 0; i < m_rgDCompWindows.GetCount(); ++i)
    {
        if (m_rgDCompWindows[i].pAncestor == pAncestor)
            return true;
    }
    return false;
}

bool CMilWindowManager::IsDCompConnected(const CMilWindowContext *pContext) const
{
    const DCompWindow *pWindow = FindDCompWindow(pContext);
    return pWindow && pWindow->pAncestor;
}

bool CMilWindowManager::HasDCompConnections() const
{
    for (UINT i = 0; i < m_rgDCompWindows.GetCount(); ++i)
    {
        if (m_rgDCompWindows[i].pAncestor)
            return true;
    }
    return false;
}

void CMilWindowManager::ForgetDCompWindow(const CMilWindowContext *pContext)
{
    ForgetDCompConnectionsTo(pContext);
    const UINT cWindows = m_rgDCompWindows.GetCount();
    for (UINT i = 0; i < cWindows; ++i)
    {
        if (m_rgDCompWindows[i].pContext == pContext)
        {
            if (m_rgDCompWindows[i].rgpClipData[0])
                FreeHeap(m_rgDCompWindows[i].rgpClipData[0]);
            if (m_rgDCompWindows[i].rgpClipData[1])
                FreeHeap(m_rgDCompWindows[i].rgpClipData[1]);
            for (HRGN hrgn : m_rgDCompWindows[i].rghrgnReported)
                if (hrgn)
                    DeleteObject(hrgn);
            m_rgDCompWindows[i] = m_rgDCompWindows[cWindows - 1];
            m_rgDCompWindows.m_cCount = cWindows - 1;
            return;
        }
    }
}

// PROTOCOL 1.2: not in the original. 0x4F00001A, from our dwmapi's DwmSetWindowAttribute(DWMWA_FLIP3D_POLICY): the
// window's context reads the property again. A window without a context yet reads it when it gets one
// (CMilWindowContext::NotifyCreateWindow), so there is nothing to do for it.
HRESULT CMilWindowManager::Flip3DPolicyChange(HWND hwnd)
{
    CGuard guard(m_lock);
    CMilWindowContext *pContext = nullptr;
    if (FAILED(LookupContext(hwnd, &pContext)))
        return S_OK;
    return pContext->RefreshFlip3DPolicyProperty();
}

// PORT10: not in the original (10240 dwmredir 0x18000D52C CWindowManager::DesktopSwitch tells its udwm, which keeps a
// visual tree per desktop). Here the windows of every other desktop become invisible, which is what Windows 7's win32k
// did by composing one desktop at a time: IsVisible answers for the shown desktop only, and the client hears ShowHide
// for each sprite whose answer changed. udwm hides and shows such a window at once, without a transition.
HRESULT CMilWindowManager::DesktopSwitch(HWND hwndDesktop)
{
    CGuard guard(m_lock);
    HRESULT hrResult = S_OK;
    if (hwndDesktop == m_hwndShownDesktop)
        return hrResult;

    const HWND hwndBefore = m_hwndShownDesktop;
    void *pvRestart = nullptr;
    for (;;)
    {
        HWND_WINDOW_CONTEXT_MAP_ENTRY *pEntry =
            static_cast<HWND_WINDOW_CONTEXT_MAP_ENTRY *>(RtlEnumerateGenericTableWithoutSplaying(&m_sprites.m_table, &pvRestart));
        if (!pEntry)
            break;
        CMilWindowContext *pContext = pEntry->pContext;
        m_hwndShownDesktop = hwndBefore;
        const bool fBefore = pContext->IsVisible();
        m_hwndShownDesktop = hwndDesktop;
        if (pContext->IsVisible() != fBefore)
        {
            HRESULT hr = pContext->NotifyShow();
            if (FAILED(hr))
                TraceHR(hr, 0x2A2);
            if (SUCCEEDED(hrResult) && FAILED(hr))
                hrResult = hr;
        }
    }
    m_hwndShownDesktop = hwndDesktop;
    return hrResult;
}

// 0x7FF719833E4 CMilWindowManager::NotifyActivationChange
HRESULT CMilWindowManager::NotifyActivationChange(HWND hwnd, int fActive)
{
    CGuard guard(m_lock);

    CMilWindowContext *pContext = nullptr;
    HRESULT hr = LookupContext(hwnd, &pContext);
    if (SUCCEEDED(hr))
    {
        hr = pContext->NotifyActivationChange(fActive);
        if (FAILED(hr))
            TraceHR(hr, 0x2E2);
    }
    return hr;
}

// PROTOCOL 1.5: not in the original. Our dwmapi's #143 DwmpEnableDDASupport (OpenDWM's 0x4F00001F), as 10240's
// CWindowManager::RenderDesktopForDDA (dwmredir 0x1800190F0, which its dwm.exe calls through the export
// DwmRenderDesktopForDDA) does it: PARTITION_FORCERENDER on the manager's channel, committed. dwmcore renders the
// desktop's next frame in full (CComposition::Partition_ForceRender). A remote channel sends nothing.
HRESULT CMilWindowManager::RenderDesktopForDDA()
{
    CGuard guard(m_lock);
    MIL_CHANNEL__ *pChannel = nullptr;
    HRESULT hr = GetChannel(&pChannel);
    if (FAILED(hr))
        return TraceHR(hr, 0xD12);
    hr = DuceHelper::Composition_ForceRender(pChannel);
    if (FAILED(hr))
        return TraceHR(hr, 0xD17);
    hr = MilChannel_CommitChannel(pChannel);
    if (FAILED(hr))
        TraceHR(hr, 0xD18);
    return hr;
}

// 0x7FF719826C4 CMilWindowManager::NotifyChildCreate
// The parent HWND is not looked up: it may not exist yet at bring-up (dwmredir.md section 5, rule 2). It only says "desktop" by
// being null, and the link comes later.
HRESULT CMilWindowManager::NotifyChildCreate(HWND hwnd, HWND hwndParent, DWORD dwStyle, DWORD dwExStyle, DWORD dwClassStyle, int fDpiAware, RECT *prc,
                                             DWORD dwExStyle2)
{
    CGuard guard(m_lock);

    CMilWindowContext *pContext = nullptr;
    HRESULT hr = CMilWindowContext::CreateWin32(hwnd, &pContext);
    do
    {
        if (FAILED(hr))
        {
            TraceHR(hr, 0x357);
            break;
        }
        hr = AddWindowContextForWindow(pContext, hwnd);
        if (FAILED(hr))
        {
            TraceHR(hr, 0x358);
            break;
        }
        if (!hwndParent)
        {
            pContext->MarkDesktop();
            hr = EnsureRootWindow();
            if (FAILED(hr))
            {
                TraceHR(hr, 0x361);
                break;
            }
            hr = m_pRoot->InsertChild(pContext, nullptr, TRUE);
            if (FAILED(hr))
            {
                TraceHR(hr, 0x362);
                break;
            }
        }
        pContext->SetCreateWindowAttributes(fDpiAware, prc, dwStyle, dwExStyle, dwClassStyle, dwExStyle2);
        hr = pContext->NotifyCreateWindow();
        if (FAILED(hr))
            TraceHR(hr, 0x374);
    } while (false);

    if (pContext)
        pContext->Release();
    return hr;
}

// 0x7FF71982294 CMilWindowManager::NotifyChildLink
// hwndInsertAfter: 0 the start, 1 the end, otherwise after that sibling. Leaving the desktop is what the client hears of as a
// reparenting, and the window's sprite objects go with it.
HRESULT CMilWindowManager::NotifyChildLink(HWND hwnd, HWND hwndParent, HWND hwndInsertAfter)
{
    CGuard guard(m_lock);

    CMilWindowContext *pChild = nullptr;
    CMilWindowContext *pParent = nullptr;
    CMilWindowContext *pSibling = nullptr;
    HRESULT hr = LookupContext(hwnd, &pChild);
    if (FAILED(hr))
        return TraceHR(hr, 0x39E);
    hr = LookupContext(hwndParent, &pParent);
    if (FAILED(hr))
        return TraceHR(hr, 0x39F);
    ClearRigidTopMove();

    int fAtEnd = 0;
    if (hwndInsertAfter == reinterpret_cast<HWND>(1))
    {
        fAtEnd = 1;
    }
    else if (hwndInsertAfter)
    {
        hr = LookupContext(hwndInsertAfter, &pSibling);
        if (FAILED(hr))
            return TraceHR(hr, 0x3BD);
    }

    hr = pParent->InsertChild(pChild, pSibling, fAtEnd);
    if (FAILED(hr))
        return TraceHR(hr, 0x3C6);
    hr = pChild->UpdateNcRenderingState();
    if (FAILED(hr))
        return TraceHR(hr, 0x3CB);

    if (!pChild->IsChildOfDesktop())
    {
        hr = m_pClient->ReparentingFromDesktop(pChild->AsWindow());
        if (FAILED(hr))
            return TraceHR(hr, 0x3D9);
        // PORT10: a layered child window keeps its sprite and its images (19041's NotifyChildLink 0x1800078E0). Each change
        // of its place among its siblings links it again.
        if (!pChild->IsLayeredChild())
            hr = pChild->ResetSpriteObjects();
        if (FAILED(hr))
            return TraceHR(hr, 0x3DA);
    }
    hr = pChild->DxValidate();
    if (FAILED(hr))
        TraceHR(hr, 0x3E0);
    return hr;
}

// 0x7FF71981E90 CMilWindowManager::NotifyChildUnlink
// The parent named in the message is not used. The context's own is.
HRESULT CMilWindowManager::NotifyChildUnlink(HWND hwnd, HWND)
{
    CGuard guard(m_lock);

    CMilWindowContext *pChild = nullptr;
    HRESULT hr = LookupContext(hwnd, &pChild);
    if (FAILED(hr))
        return TraceHR(hr, 0x3F8);

    CMilWindowContext *pParent = pChild->GetParent();
    if (!pParent)
        return hr;
    ClearRigidTopMove();
    // PORT10 (docs/dcomp-plan.md D2h; 10240's NotifyChildUnlink 0x180003BE0): the window's nodes that hang under another
    // window's let go. Nothing on Windows 7.
    if (HasDCompConnections())
    {
        MIL_CHANNEL__ *pChannel = nullptr;
        hr = GetChannel(&pChannel);
        if (SUCCEEDED(hr))
            hr = pChild->DisconnectSubtree(pChannel);
        if (FAILED(hr))
            TraceHR(hr, 40171);
    }
    hr = pParent->RemoveChild(pChild);
    if (FAILED(hr))
        return TraceHR(hr, 0x40F);

    if (!pParent->IsDesktop() && pParent->VerifyLinked())
    {
        MIL_CHANNEL__ *pChannel = nullptr;
        hr = GetChannel(&pChannel);
        if (FAILED(hr))
            return TraceHR(hr, 0x418);
        hr = pParent->DxValidateSubtree(pChannel);
        if (FAILED(hr))
            return TraceHR(hr, 0x419);
        hr = MilChannel_CommitChannel(pChannel);
        if (FAILED(hr))
            TraceHR(hr, 0x41A);
    }
    return hr;
}

// 0x7FF719837F4 CMilWindowManager::NotifyChildDestroy
HRESULT CMilWindowManager::NotifyChildDestroy(HWND hwnd)
{
    CGuard guard(m_lock);

    CMilWindowContext *pContext = nullptr;
    HRESULT hr = LookupContext(hwnd, &pContext);
    if (FAILED(hr))
        return TraceHR(hr, 0x431);

    ClearRigidTopMove();
    hr = m_pClient->DestroyWindow(pContext->AsWindow());
    if (FAILED(hr))
        return TraceHR(hr, 0x436);

    CMilWindowContext *pParent = pContext->GetParent();
    if (pParent)
    {
        hr = pParent->RemoveChild(pContext);
        if (FAILED(hr))
            return TraceHR(hr, 0x444);
    }
    hr = pContext->DetachWindowNode();
    if (FAILED(hr))
        return TraceHR(hr, 0x44B);
    RemoveWindowContextForWindow(pContext);
    return hr;
}

// 0x7FF71981870 CMilWindowManager::NotifyChildMoveSize
// A window with a sprite, or below the top level, gets its rectangles from UpdateSprite: here only the margins and the DX tree move.
HRESULT CMilWindowManager::NotifyChildMoveSize(MILCMD_DWM_REDIRECTION_NOTIFYCHILDMOVESIZE *pCommand)
{
    CGuard guard(m_lock);

    CMilWindowContext *pContext = nullptr;
    HRESULT hr = LookupContext(pCommand->hwnd, &pContext);
    if (FAILED(hr))
        return TraceHR(hr, 0x465);

    MARGINS margins;
    margins.cxLeftWidth = pCommand->rcContent.left - pCommand->rcWindow.left;
    margins.cxRightWidth = pCommand->rcWindow.right - pCommand->rcContent.right;
    margins.cyTopHeight = pCommand->rcContent.top - pCommand->rcWindow.top;
    margins.cyBottomHeight = pCommand->rcWindow.bottom - pCommand->rcContent.bottom;
    bool fMarginsChanged = false;
    hr = pContext->UpdateContentMargins(margins, pCommand->iBorderThickness, &fMarginsChanged);
    if (FAILED(hr))
        return TraceHR(hr, 0x471);

    if (!pContext->HasSprite() && pContext->IsChildOfDesktop())
    {
        pContext->SetWindowRect(pCommand->rcWindow);
        pContext->UpdateClientRect(&pCommand->rcClient);
        hr = pContext->NotifyMoveSize();
        if (FAILED(hr))
            return TraceHR(hr, 0x47E);
        hr = pContext->NotifyClientRectChange();
        if (FAILED(hr))
            return TraceHR(hr, 0x47F);
    }
    else if (pContext->HasSprite() && pContext->IsChildOfDesktop())
    {
        // UpdateSprite already handled an invariant rigid translation for this exact window rect (and every child
        // rect was already shifted without relative movement): skip redundant top-level DxValidate.
        if (!fMarginsChanged && ConsumeRigidTopMoveSize(pContext, pCommand->rcWindow))
            return S_OK;
        ClearRigidTopMove(pContext);
    }
    else if (!pContext->HasSprite() && !pContext->IsChildOfDesktop())
    {
        RECT rcOldWin = {}, rcOldCli = {};
        pContext->GetRect(&rcOldWin);
        pContext->GetClientRect(&rcOldCli);
        pContext->SetWindowRect(pCommand->rcWindow);
        pContext->UpdateClientRect(&pCommand->rcClient);

        CMilWindowContext *pParent = pContext->GetParent();
        if (!fMarginsChanged && EqualRect(&pCommand->rcWindow, &rcOldWin) && EqualRect(&pCommand->rcClient, &rcOldCli) &&
            pParent && pParent->AreSubtreeStatesReadyForRigidMove())
        {
            return S_OK;
        }

        // A child subtree with no DX/DComp content cannot require polling any sibling's clip when all DX/DComp clips
        // under pParent are pushed by win32k (19041+ UpdateVisRgn) or none exist.
        if (!pContext->HasDxOrDCompInSubtree() && pParent && !pParent->HasUntrackedSubtreeClips())
            return S_OK;

        // Rigid top-level translation (win32k sends ChildMoveSize for every child before UpdateSprite(top)):
        // verify the top-level window translated by the exact same (dx, dy) once per move instead of walking the
        // subtree and polling GetDC/GetRandomRgn for each child.
        const int dx = pCommand->rcWindow.left - rcOldWin.left;
        const int dy = pCommand->rcWindow.top - rcOldWin.top;
        const bool fPureShift = !fMarginsChanged && (dx != 0 || dy != 0) &&
            CMilWindowContext::IsRigidRectTranslation(rcOldWin, pCommand->rcWindow, rcOldCli, pCommand->rcClient);
        if (fPureShift)
        {
            CMilWindowContext *pTop = pContext->FindTopLevelAncestor();
            if (pTop && pTop->HasSprite() && pTop->IsVisible() && !pTop->IsSynchronizedLayoutInProgress() &&
                pTop->AreSubtreeStatesReadyForRigidMove() && TryMatchRigidTopMove(pTop, dx, dy))
            {
                return S_OK;
            }
        }

        // When every DX/DComp clip in pParent's subtree is pushed by win32k, a move/resize of pContext only needs to
        // validate pContext's own subtree rather than climbing to pParent and re-walking siblings.
        if (pParent && !pParent->HasUntrackedSubtreeClips())
        {
            hr = pContext->DxValidate(false);
            if (FAILED(hr))
                TraceHR(hr, 40218);
            return hr;
        }
    }
    hr = pContext->DxValidate();
    if (FAILED(hr))
        TraceHR(hr, 0x485);
    return hr;
}

// PORT10: OpenDWM (docs/dcomp-plan.md D2f). A window this manager does not know has its target handle closed here.
HRESULT CMilWindowManager::CreateDCompTarget(HWND hwnd, bool fTopmost, HANDLE hTarget)
{
    CGuard guard(m_lock);
    CMilWindowContext *pContext = nullptr;
    HRESULT hr = LookupContext(hwnd, &pContext);
    if (FAILED(hr))
    {
        if (hTarget)
            CloseHandle(hTarget);
        return TraceHR(hr, 40011);
    }
    hr = pContext->AttachDCompTarget(fTopmost, hTarget);
    if (FAILED(hr))
        TraceHR(hr, 40012);
    return hr;
}

HRESULT CMilWindowManager::DestroyDCompTarget(HWND hwnd, bool fTopmost)
{
    CGuard guard(m_lock);
    CMilWindowContext *pContext = nullptr;
    HRESULT hr = LookupContext(hwnd, &pContext);
    if (FAILED(hr))
        return TraceHR(hr, 40021);
    hr = pContext->DetachDCompTarget(fTopmost);
    if (FAILED(hr))
        TraceHR(hr, 40022);
    return hr;
}

// PORT10: OpenDWM (docs/dcomp-plan.md D5a). The client draws the thumbnail and takes the handle. 10240's dwmredir first
// checks that it knows the source window (unless it is a desktop) and brings the visual onto its own channel for the
// client; ours leaves the window to the client (udwm knows its windows) and the visual to dwmcore, through the client.
HRESULT CMilWindowManager::RegisterSharedThumbnail(HWND hwndDestination, HWND hwndSource, BOOL fDesktop, BOOL fNotify,
                                                   const DWM_THUMBNAIL_PROPERTIES &properties, LARGE_INTEGER id,
                                                   HANDLE hVisual)
{
    CGuard guard(m_lock);
    HRESULT hr = m_pClient->RegisterSharedThumbnailVisual(hwndDestination, hwndSource, fDesktop, fNotify, properties, id,
                                                          hVisual);
    if (FAILED(hr))
        TraceHR(hr, 40191);
    return hr;
}

// PORT10: OpenDWM (docs/dcomp-plan.md D5b). As RegisterSharedThumbnail: the client shows the virtual desktop and takes the
// handle (10240's dwmredir brings the visual onto its own channel first; ours leaves it to dwmcore, through the client).
HRESULT CMilWindowManager::RegisterSharedVirtualDesktop(HWND hwndDestination, LARGE_INTEGER id, HANDLE hVisual)
{
    CGuard guard(m_lock);
    HRESULT hr = m_pClient->RegisterSharedVirtualDesktopVisual(hwndDestination, id, hVisual);
    if (FAILED(hr))
        TraceHR(hr, 40192);
    return hr;
}

// 0x7FF7198179C CMilWindowManager::NotifyChildStyleChange
HRESULT CMilWindowManager::NotifyChildStyleChange(HWND hwnd, int nIndex, DWORD dwValue)
{
    CGuard guard(m_lock);

    CMilWindowContext *pContext = nullptr;
    HRESULT hr = LookupContext(hwnd, &pContext);
    if (FAILED(hr))
        return TraceHR(hr, 0x49B);
    ClearRigidTopMove();
    hr = pContext->NotifyStyleChange(nIndex, dwValue);
    if (FAILED(hr))
        return TraceHR(hr, 0x49D);
    hr = pContext->DxValidate();
    if (FAILED(hr))
        TraceHR(hr, 0x4A2);
    return hr;
}

// 0x7FF71984480 CMilWindowManager::NotifyChildClipRgnChange
HRESULT CMilWindowManager::NotifyChildClipRgnChange(HWND hwnd)
{
    CGuard guard(m_lock);

    CMilWindowContext *pContext = nullptr;
    HRESULT hr = LookupContext(hwnd, &pContext);
    if (FAILED(hr))
        return TraceHR(hr, 0x4B7);
    hr = pContext->UpdateChildClipRgn();
    if (FAILED(hr))
        return TraceHR(hr, 0x4B9);
    hr = pContext->DxValidate();
    if (FAILED(hr))
        TraceHR(hr, 0x4BE);
    return hr;
}

// 0x7FF71981B44 CMilWindowManager::NotifyOwnerChange
// An unknown owner is no owner. The client's failure is noted, and not returned.
HRESULT CMilWindowManager::NotifyOwnerChange(HWND hwnd, HWND hwndOwner)
{
    CGuard guard(m_lock);

    CMilWindowContext *pContext = nullptr;
    HRESULT hr = LookupContext(hwnd, &pContext);
    if (SUCCEEDED(hr))
    {
        CMilWindowContext *pOwner = nullptr;
        if (FAILED(LookupContext(hwndOwner, &pOwner)))
            pOwner = nullptr;
        HRESULT hrClient = m_pClient->OwnerChange(pContext->AsWindow(), pOwner ? pOwner->AsWindow() : nullptr);
        if (FAILED(hrClient))
            TraceHR(hrClient, 0x2C6);
    }
    return hr;
}

// 0x7FF719946AC CMilWindowManager::NotifyGhostChange
// The second window is the ghost, and takes what the first has.
HRESULT CMilWindowManager::NotifyGhostChange(HWND hwndFirst, HWND hwndSecond)
{
    CGuard guard(m_lock);

    CMilWindowContext *pGhost = nullptr;
    CMilWindowContext *pSource = nullptr;
    HRESULT hr = LookupContext(hwndSecond, &pGhost);
    if (FAILED(hr))
        return TraceHR(hr, 0x2F8);
    hr = LookupContext(hwndFirst, &pSource);
    if (FAILED(hr))
        return TraceHR(hr, 0x2FB);
    hr = pGhost->NotifyGhostChange(pSource);
    if (FAILED(hr))
        TraceHR(hr, 0x2FD);
    return hr;
}

// 0x7FF7198787C CMilWindowManager::NotifyExtendFrameIntoClientAreaRequest
HRESULT CMilWindowManager::NotifyExtendFrameIntoClientAreaRequest(HWND hwnd, const MARGINS &margins)
{
    CGuard guard(m_lock);

    CMilWindowContext *pContext = nullptr;
    HRESULT hr = LookupContext(hwnd, &pContext);
    if (FAILED(hr))
    {
        TraceList(c_rgExtendExpected, hr, 0x4D7);
        return hr;
    }
    hr = pContext->WinUpdateExtendFrameIntoClientAreaRequest(margins);
    if (FAILED(hr))
        TraceList(c_rgExtendExpected, hr, 0x4D9);
    return hr;
}

// 0x7FF719862E0 CMilWindowManager::NotifyBlurBehindWindowRequest
// A region in the port view replaces the handle, which means nothing in this process. dwmredir.md section 11, item 8.
HRESULT CMilWindowManager::NotifyBlurBehindWindowRequest(HWND hwnd, const DWM_BLURBEHIND *pBlurBehind, const RGNDATA *pRegion)
{
    CGuard guard(m_lock);

    DWM_BLURBEHIND blurBehind;
    memcpy(&blurBehind, pBlurBehind, sizeof(blurBehind));

    CMilWindowContext *pContext = nullptr;
    HRESULT hr = LookupContext(hwnd, &pContext);
    if (FAILED(hr))
    {
        TraceList(c_rgBlurExpected, hr, 1270);
        return hr;
    }

    if ((blurBehind.dwFlags & DWM_BB_BLURREGION) && pRegion)
    {
        const DWORD cRects = pRegion->rdh.nCount;
        if (cRects)
        {
            if (!blurBehind.fEnable)
            {
                TraceList(c_rgBlurExpected, E_INVALIDARG, 1290);
                return E_INVALIDARG;
            }
            SetLastError(0);
            HRGN hrgn = ExtCreateRegion(nullptr, sizeof(RECT) * (cRects + 2), pRegion);
            if (!hrgn)
            {
                hr = HrFromLastError();
                TraceList(c_rgBlurExpected, hr, 1285);
                return hr;
            }
            blurBehind.hRgnBlur = hrgn;
        }
    }

    hr = pContext->WinUpdateBlurBehindWindowRequest(&blurBehind);
    if (FAILED(hr))
        TraceList(c_rgBlurExpected, hr, 1294);
    return hr;
}

// 0x7FF71984634 CMilWindowManager::SetWindowAttribute
HRESULT CMilWindowManager::SetWindowAttribute(HWND hwnd, const MILCMD_DWM_WINDOWATTRIBUTE *pCommand)
{
    CGuard guard(m_lock);

    CMilWindowContext *pContext = nullptr;
    HRESULT hr = LookupContext(hwnd, &pContext);
    if (FAILED(hr))
    {
        TraceList(c_rgAttributeExpected, hr, 0x528);
        return hr;
    }
    hr = pContext->SetWindowAttribute(pCommand);
    if (FAILED(hr))
        TraceList(c_rgAttributeExpected, hr, 0x52A);
    return hr;
}

// 0x7FF71989178 CMilWindowManager::DxBindSwapChain
HRESULT CMilWindowManager::DxBindSwapChain(HWND hwnd, unsigned __int64 hSwapChain)
{
    CGuard guard(m_lock);

    CMilWindowContext *pContext = nullptr;
    HRESULT hr = LookupContext(hwnd, &pContext);
    if (FAILED(hr))
        return TraceHR(hr, 0x667);
    ClearRigidTopMove();
    hr = pContext->DxBindSwapChain(hSwapChain);
    if (FAILED(hr))
        TraceHR(hr, 0x668);
    return hr;
}

// PORT10: OpenDWM's FlipEx content (docs/win10-plan.md section 4; 10240's CWindowManager::DxBindSwapChain 0x18000C02C,
// which closes the handle of a window it does not know).
HRESULT CMilWindowManager::DxBindCompositionSurface(HWND hwnd, HANDLE hSurface)
{
    CGuard guard(m_lock);
    CMilWindowContext *pContext = nullptr;
    HRESULT hr = LookupContext(hwnd, &pContext);
    if (FAILED(hr))
    {
        if (hSurface)
            CloseHandle(hSurface);
        return TraceHR(hr, 40205);
    }
    ClearRigidTopMove();
    hr = pContext->DxBindCompositionSurface(hSurface);
    if (FAILED(hr))
        TraceHR(hr, 40206);
    return hr;
}

// PORT10: not in the original (10240 dwmredir CWindowManager::NotifySpriteDpiChange 0x180003830).
HRESULT CMilWindowManager::SetWindowDpi(HSPRITE hSprite, const WINDOW_DPI &dpi)
{
    CGuard guard(m_lock);
    CMilWindowContext *pContext = nullptr;
    HRESULT hr = LookupContext(hSprite, &pContext);
    if (FAILED(hr))
        return TraceHR(hr, 40207);
    hr = pContext->SetDpi(dpi);
    if (FAILED(hr))
        TraceHR(hr, 40208);
    return hr;
}

// 0x7FF71989AC8 CMilWindowManager::GetDxWindowSharedSurface
// 0x80000001. With the device not up, or no local channel, the window is marked so that it repaints when the device comes back
// (ProcessSharedSurfaceValidations), and the client is refused; with the device in state 2, the refusal is reported as success, with no
// surface. The composed event id is answered whatever happened.
HRESULT CMilWindowManager::GetDxWindowSharedSurface(DWORD dwProcessId, DWORD dwThreadId, HWND hwnd, LUID luid, HMONITOR hMonitor, UINT flags,
                                                    DXGI_FORMAT *pFormat, void **phSurface, unsigned __int64 *puToken, UINT *puEventId)
{
    static const LONG c_rgExpected[] = {                                                                // 0x7FF7199C950
        c_hrCompositionDisabled, (LONG)0x80070578, (LONG)0x80070006, (LONG)0x8000000A, (LONG)0x80070005, E_INVALIDARG,
        (LONG)0x88982F0C, (LONG)0x88980092, (LONG)0x88980091, (LONG)0x88980095, (LONG)0x8898009A, (LONG)0x8898009E};

    CGuard guard(m_lock);

    *phSurface = nullptr;
    CMilWindowContext *pContext = nullptr;
    HRESULT hr = LookupContext(hwnd, &pContext);
    if (FAILED(hr))
    {
        TraceList(c_rgExpected, hr, 0x56E);
    }
    else if (m_deviceState || !m_pChannel || DuceHelper::IsCrossMachineChannel(m_pChannel))
    {
        hr = c_hrCompositionDisabled;
        TraceList(c_rgExpected, hr, 0x574);
        pContext->MarkSharedSurfaceInvalid();
        if (m_deviceState == MilCompositionDeviceState::Occluded && m_pChannel && !DuceHelper::IsCrossMachineChannel(m_pChannel))
            hr = S_OK;
    }
    else
    {
        hr = pContext->GetSharedSurfaceHandle(dwProcessId, dwThreadId, luid, hMonitor, flags, pFormat, phSurface, puToken);
        if (FAILED(hr))
            TraceList(c_rgExpected, hr, 0x591);
    }
    MilCompositionEngine_GetComposedEventId(puEventId);
    return hr;
}

// 0x7FF7198A230 CMilWindowManager::UpdateDxWindowSharedSurface
// 0x80000003. An unknown window is not an error here.
HRESULT CMilWindowManager::UpdateDxWindowSharedSurface(DWORD dwProcessId, DWORD dwThreadId, HWND hwnd, unsigned __int64 uToken, UINT flags,
                                                       const RECT *prc)
{
    static const LONG c_rgExpected[] = {c_hrCompositionDisabled, (LONG)0x80070578, (LONG)0x80070005};    // 0x7FF7199C8A0

    CGuard guard(m_lock);

    HRESULT hr = S_OK;
    CMilWindowContext *pContext = nullptr;
    if (SUCCEEDED(LookupContext(hwnd, &pContext)))
    {
        hr = pContext->UpdateSharedSurface(dwProcessId, dwThreadId, uToken, flags, prc);
        if (FAILED(hr))
            TraceList(c_rgExpected, hr, 0x5D3);
    }
    return hr;
}

// 0x7FF71994764 CMilWindowManager::UpdateDxWindowRedirBltSurface
// 0x80000004. An unknown window is not an error here.
HRESULT CMilWindowManager::UpdateDxWindowRedirBltSurface(DWORD dwProcessId, DWORD dwThreadId, HWND hwnd, LUID luid, HMONITOR hMonitor, void *hSurface,
                                                         unsigned __int64 uToken, UINT flags, const RECT *prcDirty)
{
    static const LONG c_rgExpected[] = {c_hrCompositionDisabled, (LONG)0x80070578, (LONG)0x80070005};    // 0x7FF7199CB28

    CGuard guard(m_lock);

    HRESULT hr = S_OK;
    CMilWindowContext *pContext = nullptr;
    if (SUCCEEDED(LookupContext(hwnd, &pContext)))
    {
        hr = pContext->UpdateRedirBltSurface(dwProcessId, dwThreadId, luid, hMonitor, hSurface, uToken, flags, prcDirty);
        if (FAILED(hr))
            TraceList(c_rgExpected, hr, 0x618);
    }
    return hr;
}

// 0x7FF7199487C CMilWindowManager::SetContentHostingInformation
// 0x80000005. An unknown window is not an error here.
HRESULT CMilWindowManager::SetContentHostingInformation(DWORD, DWORD, HWND hwnd, UINT flags)
{
    static const LONG c_rgExpected[] = {c_hrCompositionDisabled, (LONG)0x80070578, (LONG)0x80070005};    // 0x7FF7199CB38

    CGuard guard(m_lock);

    HRESULT hr = S_OK;
    CMilWindowContext *pContext = nullptr;
    if (SUCCEEDED(LookupContext(hwnd, &pContext)))
    {
        hr = pContext->SetContentHostingInformation(flags);
        if (FAILED(hr))
            TraceList(c_rgExpected, hr, 0x64E);
    }
    return hr;
}

// 0x7FF71983DA4 CMilWindowManager::GetCompositionTimingInfo
// Came forward from layer 8: dwmapi asks for the global form (no window) in GDI sessions, and that needs only the feedback reader. The
// form for a window goes to CMilWindowContext::GetCompositionTimingInfo, which is layer 8's. Only a device that is up (state 0) and a
// local channel answer.
HRESULT CMilWindowManager::GetCompositionTimingInfo(DWORD, DWORD, HWND hwnd, _DWM_TIMING_INFO_EX *pInfo)
{
    static const LONG c_rgExpected[] = {                                                                // 0x7FF7199C8B0
        c_hrCompositionDisabled, (LONG)0x80070578, (LONG)0x80070006, (LONG)0x80070005, (LONG)0x8000000A, (LONG)0x88982F0C,
        (LONG)0x88980092, (LONG)0x88980094};
    const UINT c_cbInfo = 316;

    CGuard guard(m_lock);

    HRESULT hr;
    if (m_deviceState || !m_pChannel || DuceHelper::IsCrossMachineChannel(m_pChannel))
    {
        hr = c_hrCompositionDisabled;
        TraceList(c_rgExpected, hr, 2153);
        return hr;
    }

    if (hwnd)
    {
        BYTE rgbInfo[328];
        *reinterpret_cast<UINT *>(rgbInfo) = c_cbInfo;
        CMilWindowContext *pContext = nullptr;
        hr = LookupContext(hwnd, &pContext);
        if (FAILED(hr))
        {
            TraceList(c_rgExpected, hr, 2174);
            return hr;
        }
        hr = pContext->GetCompositionTimingInfo(reinterpret_cast<_DWM_TIMING_INFO_EX *>(rgbInfo));
        if (FAILED(hr))
        {
            TraceList(c_rgExpected, hr, 2175);
            return hr;
        }
        memcpy(pInfo, rgbInfo, c_cbInfo);
        return hr;
    }

    if (!m_pFeedbackReader)
    {
        hr = MilCompositionEngine_GetFeedbackReader(reinterpret_cast<void **>(&m_pFeedbackReader));
        if (FAILED(hr))
        {
            TraceList(c_rgExpected, hr, 2159);
            return hr;
        }
    }
    const void *pvRow = nullptr;
    hr = m_pFeedbackReader->Read(0, &pvRow);
    if (FAILED(hr))
    {
        TraceList(c_rgExpected, hr, 2162);
        return hr;
    }
    memcpy(pInfo, pvRow, c_cbInfo);
    *reinterpret_cast<UINT *>(pInfo) = c_cbInfo;
    m_pFeedbackReader->Unlock(pvRow);
    return hr;
}

// 0x7FF71995210 CMilWindowManager::SetPresentParameters
// 0x8000000D. Only a device that is up (state 0) and a local channel take them.
HRESULT CMilWindowManager::SetPresentParameters(DWORD, DWORD, HWND hwnd, DWM_PRESENT_PARAMETERS *pParameters)
{
    static const LONG c_rgExpected[] = {                                                                // 0x7FF7199CB78
        c_hrCompositionDisabled, (LONG)0x80070578, (LONG)0x80070005, (LONG)0x80070006, (LONG)0x88982F0C, (LONG)0x88980092};

    CGuard guard(m_lock);

    HRESULT hr;
    CMilWindowContext *pContext = nullptr;
    if (m_deviceState || !m_pChannel || DuceHelper::IsCrossMachineChannel(m_pChannel))
    {
        hr = c_hrCompositionDisabled;
        TraceList(c_rgExpected, hr, 2212);
        return hr;
    }
    hr = LookupContext(hwnd, &pContext);
    if (FAILED(hr))
    {
        TraceList(c_rgExpected, hr, 2214);
        return hr;
    }
    hr = pContext->SetPresentParameters(pParameters);
    if (FAILED(hr))
        TraceList(c_rgExpected, hr, 2216);
    return hr;
}

// 0x7FF7199546C CMilWindowManager::ModifyFrameDuration
// 0x8000000F. The result goes nowhere: the message is asynchronous.
HRESULT CMilWindowManager::ModifyFrameDuration(HWND hwnd, int fRelative, int cRefreshes)
{
    CGuard guard(m_lock);

    HRESULT hr;
    CMilWindowContext *pContext = nullptr;
    if (m_deviceState || !m_pChannel || DuceHelper::IsCrossMachineChannel(m_pChannel))
    {
        hr = c_hrCompositionDisabled;
        TraceList(c_rgTuningExpected, hr, 3251);
        return hr;
    }
    hr = LookupContext(hwnd, &pContext);
    if (FAILED(hr))
    {
        TraceList(c_rgTuningExpected, hr, 3253);
        return hr;
    }
    hr = pContext->ModifyFrameDuration(fRelative, cRefreshes);
    if (FAILED(hr))
        TraceList(c_rgTuningExpected, hr, 3254);
    return hr;
}

// 0x7FF7199554C CMilWindowManager::SetFrameDuration
// 0x80000010.
HRESULT CMilWindowManager::SetFrameDuration(HWND hwnd, int cRefreshes)
{
    CGuard guard(m_lock);

    HRESULT hr;
    CMilWindowContext *pContext = nullptr;
    if (m_deviceState || !m_pChannel || DuceHelper::IsCrossMachineChannel(m_pChannel))
    {
        hr = c_hrCompositionDisabled;
        TraceList(c_rgTuningExpected, hr, 3286);
        return hr;
    }
    hr = LookupContext(hwnd, &pContext);
    if (FAILED(hr))
    {
        TraceList(c_rgTuningExpected, hr, 3288);
        return hr;
    }
    hr = pContext->SetFrameDuration(cRefreshes);
    if (FAILED(hr))
        TraceList(c_rgTuningExpected, hr, 3290);
    return hr;
}

// 0x7FF71994934 CMilWindowManager::SFMCreateLogicalSurface
// 0x40000043, from win32k (DwmAsyncCreateLogicalSurfaceResources).
HRESULT CMilWindowManager::SFMCreateLogicalSurface(HWND hwnd, HLSURF hSurface)
{
    CGuard guard(m_lock);

    CMilWindowContext *pContext = nullptr;
    HRESULT hr = LookupContext(hwnd, &pContext);
    if (FAILED(hr))
        return TraceHR(hr, 0x67A);
    hr = pContext->BindLogicalSurface(hSurface);
    if (FAILED(hr))
        TraceHR(hr, 0x67C);
    return hr;
}

// 0x7FF719949C8 CMilWindowManager::SFMDestroyLogicalSurface
// 0x40000044 (DwmAsyncDestroyLogicalSurfaceResources).
HRESULT CMilWindowManager::SFMDestroyLogicalSurface(HWND hwnd)
{
    CGuard guard(m_lock);

    CMilWindowContext *pContext = nullptr;
    HRESULT hr = LookupContext(hwnd, &pContext);
    if (FAILED(hr))
        return TraceHR(hr, 0x68D);
    hr = pContext->UnBindLogicalSurface();
    if (FAILED(hr))
        TraceHR(hr, 0x68F);
    return hr;
}

// 0x7FF71994A50 CMilWindowManager::SFMLogicalSurfaceUpdateClip
// 0x40000045 (DwmAsyncLogicalSurfaceUpdateClip). The surface in the message is not used.
HRESULT CMilWindowManager::SFMLogicalSurfaceUpdateClip(HWND hwnd, HLSURF)
{
    CGuard guard(m_lock);

    CMilWindowContext *pContext = nullptr;
    HRESULT hr = LookupContext(hwnd, &pContext);
    if (FAILED(hr))
        return TraceHR(hr, 0x6A1);
    hr = pContext->LogicalSurfaceUpdateClip();
    if (FAILED(hr))
        TraceHR(hr, 0x6A3);
    return hr;
}

// 0x7FF71994AD4 CMilWindowManager::SnapshotWindow
// 0x8000000A, from win32k's xxxSnapWindow (Alt+PrintScreen). The window's bounds as udwm draws them, clipped to the virtual screen,
// are captured from the render target into a section, mapped as a top-down 32 bpp DIB, copied to a screen-compatible bitmap, and
// that bitmap goes on the clipboard as CF_BITMAP. The result is the last failure, or the capture's own result on success. An empty
// intersection is not a failure: nothing is captured and the client's answer is returned.
HRESULT CMilWindowManager::SnapshotWindow(HWND hwnd)
{
    CGuard guard(m_lock);

    void *hSection = nullptr;
    DXGI_FORMAT format = DXGI_FORMAT_B8G8R8X8_UNORM;
    LONG hrCapture = S_OK;
    RECT rcWindow;

    HRESULT hr = m_pClient->GetWindowBounds(hwnd, &rcWindow);
    if (FAILED(hr))
    {
        TraceList(c_rgSnapshotExpected, hr, 0x71B);
        return hr;
    }

    RECT rcScreen;
    rcScreen.left = GetSystemMetrics(SM_XVIRTUALSCREEN);
    rcScreen.top = GetSystemMetrics(SM_YVIRTUALSCREEN);
    rcScreen.right = rcScreen.left + GetSystemMetrics(SM_CXVIRTUALSCREEN);
    rcScreen.bottom = rcScreen.top + GetSystemMetrics(SM_CYVIRTUALSCREEN);
    if (!IntersectRect(&rcWindow, &rcScreen, &rcWindow))
        return hr;

    int cx = rcWindow.right - rcWindow.left;
    if (cx < 0)
        cx = 0;
    int cy = rcWindow.bottom - rcWindow.top;
    if (cy < 0)
        cy = 0;

    hr = g_windowManager.CaptureScreenBits(rcWindow.left, rcWindow.top, cx, cy, 0, &format, &hSection, &hrCapture);
    if (FAILED(hr))
    {
        TraceList(c_rgSnapshotExpected, hr, 0x737);
    }
    else if (FAILED(hrCapture))
    {
        hr = hrCapture;
        TraceList(c_rgSnapshotExpected, hr, 0x743);
    }
    else
    {
        hr = hrCapture;
        HDC hdcScreen = nullptr;
        HDC hdcBitmap = nullptr;    // the clipboard's bitmap
        HDC hdcDib = nullptr;       // the captured bits
        HBITMAP hbmDib = nullptr;
        HBITMAP hbmCopy = nullptr;
        HGDIOBJ hDibOld = nullptr;
        HGDIOBJ hCopyOld = nullptr;

        SetLastError(0);
        hdcScreen = GetDC(nullptr);
        if (!hdcScreen)
        {
            hr = HrFromLastError();
            TraceList(c_rgSnapshotExpected, hr, 0x748);
            goto ReleaseScreen;
        }
        SetLastError(0);
        hdcBitmap = CreateCompatibleDC(hdcScreen);
        if (!hdcBitmap)
        {
            hr = HRESULT_FROM_WIN32(GetLastError());
            if (hr >= 0)
                hr = CheckGUIHandleQuota(0, E_OUTOFMEMORY, c_hrWin32Error);
            TraceList(c_rgSnapshotExpected, hr, 0x749);
            goto DeleteDCs;
        }
        SetLastError(0);
        hdcDib = CreateCompatibleDC(hdcScreen);
        if (!hdcDib)
        {
            hr = HRESULT_FROM_WIN32(GetLastError());
            if (hr >= 0)
                hr = CheckGUIHandleQuota(0, E_OUTOFMEMORY, c_hrWin32Error);
            TraceList(c_rgSnapshotExpected, hr, 0x74A);
            goto DeleteDCs;
        }

        {
            // biSize is the whole BITMAPINFO's size, 44, not the header's 40: gdi32 takes any size of at least 40.
            BITMAPINFO bmi;
            static_assert(sizeof(bmi) == 0x2C, "BITMAPINFO");
            memset(&bmi, 0, sizeof(bmi));
            bmi.bmiHeader.biSize = sizeof(bmi);
            bmi.bmiHeader.biWidth = cx;
            bmi.bmiHeader.biHeight = -cy;
            bmi.bmiHeader.biPlanes = 1;
            bmi.bmiHeader.biBitCount = 32;
            bmi.bmiHeader.biCompression = BI_RGB;
            void *pvBits;
            SetLastError(0);
            hbmDib = CreateDIBSection(hdcDib, &bmi, DIB_RGB_COLORS, &pvBits, hSection, 0);
        }
        if (!hbmDib)
        {
            hr = HRESULT_FROM_WIN32(GetLastError());
            if (hr >= 0)
                hr = CheckGUIHandleQuota(0, E_OUTOFMEMORY, c_hrWin32Error);
            TraceList(c_rgSnapshotExpected, hr, 0x75E);
            goto DeleteDib;
        }
        SetLastError(0);
        hbmCopy = CreateCompatibleBitmap(hdcScreen, cx, cy);
        if (!hbmCopy)
        {
            hr = HRESULT_FROM_WIN32(GetLastError());
            if (hr >= 0)
                hr = CheckGUIHandleQuota(0, E_OUTOFMEMORY, c_hrWin32Error);
            TraceList(c_rgSnapshotExpected, hr, 0x765);
            goto DeleteCopy;
        }

        hDibOld = SelectObject(hdcDib, hbmDib);
        hCopyOld = SelectObject(hdcBitmap, hbmCopy);
        SetLastError(0);
        if (!BitBlt(hdcBitmap, 0, 0, cx, cy, hdcDib, 0, 0, SRCCOPY))
        {
            hr = HrFromLastError();
            TraceList(c_rgSnapshotExpected, hr, 0x775);
        }
        else
        {
            // Deselected before it goes to the clipboard, which takes it on success.
            hbmCopy = static_cast<HBITMAP>(SelectObject(hdcBitmap, hCopyOld));
            hCopyOld = nullptr;
            SetLastError(0);
            const BOOL fOpen = OpenClipboard(nullptr);
            UINT line = 0;
            if (!fOpen)
            {
                line = 0x77E;
            }
            else
            {
                SetLastError(0);
                if (!EmptyClipboard())
                {
                    line = 0x77F;
                }
                else
                {
                    SetLastError(0);
                    if (SetClipboardData(CF_BITMAP, hbmCopy))
                        hbmCopy = nullptr;
                    else
                        line = 0x780;
                }
            }
            if (line)
            {
                hr = HrFromLastError();
                TraceList(c_rgSnapshotExpected, hr, line);
            }
            if (!fOpen)
                goto DeselectDib;
            CloseClipboard();
        }
        if (hCopyOld)
            hbmCopy = static_cast<HBITMAP>(SelectObject(hdcBitmap, hCopyOld));
    DeselectDib:
        if (hDibOld)
            hbmDib = static_cast<HBITMAP>(SelectObject(hdcDib, hDibOld));
    DeleteCopy:
        if (hbmCopy)
            DeleteObject(hbmCopy);
    DeleteDib:
        if (hbmDib)
            DeleteObject(hbmDib);
    DeleteDCs:
        if (hdcBitmap)
            DeleteDC(hdcBitmap);
        if (hdcDib)
            DeleteDC(hdcDib);
    ReleaseScreen:
        if (hdcScreen)
            ReleaseDC(nullptr, hdcScreen);
    }

    if (hSection)
        CloseHandle(hSection);
    return hr;
}
