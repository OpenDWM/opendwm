// docs/CComposition.md

#include "CComposition.h"
#include "CaptureBitsResponse.h"
#include "CaptureMetaRTBitsResponse.h"
#include "CSlaveHWndRenderTarget.h"
#include "CSlaveOffScreenRenderTarget.h"
#include "CD3DDeviceTable.h"
#include "CMilCommandBatch.h"
#include "CMilDataStreamReader.h"
#include "CMilSlaveHandleTable.h"
#include "CMilSlaveResource.h"
#include "CMILFactory.h"
#include "CPartitionManager.h"
#include "CPartitionThread.h"
#include "FRAME_TIME_INFO.h"
#include "CSurfaceManager.h"
#include "CDisplayManager.h"
#include "NtDll.h"
#include "CRenderTargetManager.h"
#include "CSlaveHWndRenderTarget.h"
#include "CWindowRenderTarget.h"
#include "CSlaveOffScreenRenderTarget.h"
#include "CWindowManager.h"
#include "CWindowNode.h"
#include "CMilGdiSpriteBitmap.h"
#include "CFlipChain.h"
#include "CDxFlipModelSurface.h"
#include "CMilSlaveBitmap.h"
#include "CMilSlaveRenderData.h"
#include "CMilVisualGroupDuce.h"
#include "CMilTileBrushDuce.h"
#include "CMilSolidColorBrushDuce.h"
#include "CMilLinearGradientBrushDuce.h"
#include "CMilImageBrushDuce.h"
#include "CMilSlaveGlyphCache.h"
#include "CGlyphRunResource.h"
#include "CMilMeshGeometry2DDuce.h"
#include "CMilGeometry2DGroupDuce.h"
#include "CMilCachedVisualImageDuce.h"
#include "CMilScene3DDuce.h"
#include "CMilMatrixCameraDuce.h"
#include "CMilModel3DGroupDuce.h"
#include "CMilAmbientLightDuce.h"
#include "CMilGeometryModel3DDuce.h"
#include "CMilMeshGeometry3DDuce.h"
#include "CMilMatrixTransform3DDuce.h"
#include "CMilTransformGroupDuce.h"
#include "CMilTranslateTransformDuce.h"
#include "CMilScaleTransformDuce.h"
#include "CMilMatrixTransformDuce.h"
#include "CMilRectangleGeometryDuce.h"
#include "CMilCombinedGeometryDuce.h"
#include "CMilPathGeometryDuce.h"
#include "CMilTranslateTransform3DDuce.h"
#include "CMilRotateTransform3DDuce.h"
#include "CMilScaleTransform3DDuce.h"
#include "CMilRotateTransformDuce.h"
#include "CMilSkewTransformDuce.h"
#include "CMilComponentTransform3DDuce.h"
#include "CMilGeometryGroupDuce.h"
#include "CMilPrimitiveColorDuce.h"
#include "CMilPrimitiveDuce.h"
#include "CMilTransform3DGroupDuce.h"
#include "MilProperties.h"
#include "CMilVisualReferenceControllerDuce.h"
#include "CMilComponentTransform2DDuce.h"
#include "CMilRegionGeometryDuce.h"
#include "CMilCompositionBrushDuce.h"
#include "CMilEffectGroupDuce.h"
#include "CMilEffectTemplateDuce.h"
#include "CMilFilterEffectDuce.h"
#include "CMilPrimitiveGroupDuce.h"
#include "CMilCompositionSurfaceBitmapDuce.h"
#include "CMilHwndBitmapDuce.h"
#include "CMilSharedSectionDuce.h"
#include "CMilAnimationDuce.h"
#include "CMilAnimationTriggerDuce.h"
#include "CMilPropertyBagDuce.h"
#include "CMilScalarDuce.h"
#include "CMilExpressionDuce.h"
#include "CMilKeyframeAnimationDuce.h"
#include "CMilNaturalAnimationDuce.h"
#include "CMilConditionalExpressionDuce.h"
#include "CMilInteractionTrackerDuce.h"
#include "CMilManipulationTransformDuce.h"
#include "CMilNode.h"
#include "CMilNodeGeometryDuce.h"
#include "CMilInteractionDuce.h"
#include "CMilInteractionSourceDuce.h"
#include "TMilSlaveValue.h"
#include "IMilRedirectedGDISurfaceManager.h"
#include "Registry.h"
#include "Instrumentation.h"
#include "EtwEvents.h"
#include "platform/DragRegions.h"
#include "ProjectedShadow.h"

CComposition::PFN_BATCH_OBSERVER CComposition::s_pfnBatchObserver = nullptr;

// 0x7FF4E101400 CComposition::CComposition
// Starts with one reference (the caller's Create releases it after taking its own).
CComposition::CComposition(MilMarshalType::Enum marshalType, IMilRedirectedGDISurfaceManager *pSurfaceManager,
                           CWindowManager *pWindowManager, CWindowManager *pHostWindowManager)
    : m_attachedChannels(nullptr, 0), m_flushChannels(nullptr, 0), m_notificationChannels(nullptr, 0),
      m_roundTrips(nullptr, 0), m_animateResources(nullptr, 0), m_animations(nullptr, 0)
{
    // The allocation is zeroed (AllocClear in Create).
    m_link.Flink = nullptr;
    m_link.Blink = nullptr;
    m_hrStatus = S_OK;
    m_state = 0;
    m_marshalType = marshalType;
    m_schedulerType = MilScheduleType::Thread;
    m_renderingStatus = RenderingStatus1;

    m_pSurfaceManager = pSurfaceManager;
    if (pSurfaceManager)
        pSurfaceManager->AddRef();
    m_pWindowManager = pWindowManager;
    if (pWindowManager)
        pWindowManager->AddRef();
    m_pHostWindowManager = pHostWindowManager;
    if (pHostWindowManager)
        pHostWindowManager->AddRef();
    m_fQpcSupported = QueryPerformanceFrequency(&m_qpcFrequency);
    m_pBackdropGlass = nullptr;     // PORT10: OpenDWM's (Composition_SetBackdropGlass)
    AddRef();
}

// 0x7FF4E119A40 CComposition::~CComposition
CComposition::~CComposition()
{
    m_flushChannels.SetCount(0);
    for (UINT i = 0; i < m_attachedChannels.GetCount(); i++)
    {
        if (m_attachedChannels[i])
            m_attachedChannels[i]->GetBatchDevice()->Release();
    }
    m_attachedChannels.SetCount(0);
    m_attachedChannels.ShrinkToSize(sizeof(IMilServerChannel *));
    ReleaseNotificationChannels();
    m_animateResources.SetCount(0);
    if (m_pSurfaceManager)
    {
        m_pSurfaceManager->Release();
        m_pSurfaceManager = nullptr;
    }
    if (m_pWindowManager)
    {
        m_pWindowManager->Release();
        m_pWindowManager = nullptr;
    }
    if (m_pHostWindowManager)
    {
        m_pHostWindowManager->Release();
        m_pHostWindowManager = nullptr;
    }
    if (m_pFactory)
    {
        m_pFactory->Release();
        m_pFactory = nullptr;
    }
    if (m_pRenderTargetManager)
    {
        m_pRenderTargetManager->Release();
        m_pRenderTargetManager = nullptr;
    }
    if (m_pBackdropGlass)       // PORT10: OpenDWM's (Composition_SetBackdropGlass)
    {
        WPF::g_pProcessHeap->Free(m_pBackdropGlass);
        m_pBackdropGlass = nullptr;
    }
    GetSfmSurfaceManager()->CleanupUnclaimedTokens();
    for (;;)
    {
        void *pRestart = nullptr;
        void *pEntry = RtlEnumerateGenericTableWithoutSplaying(&m_logicalSurfaces.m_table, &pRestart);
        if (!pEntry)
            break;
        RtlDeleteElementGenericTable(&m_logicalSurfaces.m_table, pEntry);
    }
}

// 0x7FF4E101220 CComposition::Initialize
HRESULT CComposition::Initialize()
{
    HRESULT hr;
    CMILFactory *pFactory = nullptr;

    IFC(CMILFactory::Create(&pFactory), 145);
    IFC(CRenderTargetManager::Create(this, &m_pRenderTargetManager), 151);
    m_presentHistory.m_pComposition = this;
    m_pFactory = pFactory;
    pFactory = nullptr;
    hr = S_OK;

Cleanup:
    if (pFactory)
        pFactory->Release();
    return hr;
}

// 0x7FF4E0DB550 CComposition::GetDesktopTargetNoAddRef
// The window manager's desktop target, or the host window manager's when this one has none.
CSlaveHWndRenderTarget *CComposition::GetDesktopTargetNoAddRef()
{
    CSlaveHWndRenderTarget *pTarget = m_pWindowManager->GetDesktopTargetNoAddRef();
    if (!pTarget && m_pHostWindowManager)
        pTarget = m_pHostWindowManager->GetDesktopTargetNoAddRef();
    return pTarget;
}

// 0x7FF4E0FE7F4 CComposition::SetDesktopTarget
void CComposition::SetDesktopTarget(CSlaveHWndRenderTarget *pTarget)
{
    m_pWindowManager->SetDesktopTarget(pTarget);
}

// 0x7FF4E0DAA3C CComposition::ProcessPartitionCommand
// Batch kinds: 1 commands (processed, or dropped when !fProcess), 2 attach, 3 detach, 4/5 surface notifications on/off.
HRESULT CComposition::ProcessPartitionCommand(CMilCommandBatch *pBatch, bool fProcess)
{
    HRESULT hr = S_OK;

    switch (pBatch->m_kind)
    {
    case MilBatchKind::Commands:
        if (fProcess)
            return TraceHR(ProcessCommandBatch(pBatch), 253);
        pBatch->SetChannelPtr(nullptr);
        FreeBatch(pBatch);
        return S_OK;

    case MilBatchKind::AttachChannel:
        hr = AttachChannel(pBatch->m_channelId, pBatch->GetChannelPtr());
        if (FAILED(hr))
            DoStackCapture(hr, 273);
        else
            pBatch->SetChannelPtr(nullptr);
        break;

    case MilBatchKind::DetachChannel:
        hr = DetachChannel(pBatch->m_channelId);
        if (FAILED(hr))
            DoStackCapture(hr, 282);
        else
            pBatch->SetChannelPtr(nullptr);
        break;

    case MilBatchKind::SurfaceNotificationOn:
        m_fSurfaceNotification = true;
        if (g_pPartitionManager)
            g_pPartitionManager->RegisterPartitionForSurfaceNotification(this);
        break;

    case MilBatchKind::SurfaceNotificationOff:
        m_fSurfaceNotification = false;
        if (g_pPartitionManager)
            g_pPartitionManager->UnRegisterPartitionForSurfaceNotification(this);
        break;
    }

    // The control batches are deleted here (their channel reference, if still held, goes with them).
    FreeBatch(pBatch);
    return hr;
}

// 0x7FF4E0FF760 CComposition::AttachChannel
// The attached-channel array is indexed by channel id and grows with NULL entries.
HRESULT CComposition::AttachChannel(UINT channelId, IMilServerChannel *pChannel)
{
    HRESULT hr = S_OK;
    if (channelId >= 0x10000 || (channelId < m_attachedChannels.GetCount() && m_attachedChannels[channelId]))
        return TraceHR(E_INVALIDARG, 2283);

    if (channelId >= m_attachedChannels.GetCount())
    {
        UINT cAdd = channelId - m_attachedChannels.GetCount() + 1;
        IMilServerChannel **ppNew = nullptr;
        hr = m_attachedChannels.AddMultiple(cAdd, &ppNew);
        if (FAILED(hr))
            DoStackCapture(hr, 224);
        else if (cAdd)
            memset(ppNew, 0, sizeof(IMilServerChannel *) * cAdd);
        if (FAILED(hr))
            return TraceHR(hr, 2296);
    }
    m_attachedChannels[channelId] = pChannel;
    pChannel->GetBatchDevice()->AddRef();
    return hr;
}

// 0x7FF4E1187A4 CComposition::DetachChannel
// Drops the channel's references: the notification list's (if registered), the attached array's and the one
// GetAttachedChannel just took. Trailing empty slots of the array are removed.
HRESULT CComposition::DetachChannel(UINT channelId)
{
    IMilServerChannel *pChannel = nullptr;
    HRESULT hr = GetAttachedChannel(channelId, &pChannel);
    if (FAILED(hr))
        return TraceHR(hr, 2328);

    if (m_notificationChannels.Remove(pChannel))
        pChannel->GetBatchDevice()->Release();
    pChannel->GetBatchDevice()->Release();
    pChannel->GetBatchDevice()->Release();

    m_attachedChannels[channelId] = nullptr;
    bool fShrunk = false;
    while (m_attachedChannels.GetCount() && !m_attachedChannels.Last())
    {
        hr = m_attachedChannels.RemoveAt(m_attachedChannels.GetCount() - 1);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 381);
            return TraceHR(hr, 2362);
        }
        fShrunk = true;
    }
    if (fShrunk)
        m_attachedChannels.ShrinkToSize(sizeof(IMilServerChannel *));
    return hr;
}

// 0x7FF4E0E1734 CComposition::GetAttachedChannel
// AddRef'd.
HRESULT CComposition::GetAttachedChannel(UINT channelId, IMilServerChannel **ppChannel)
{
    if (channelId < 0x10000 && channelId < m_attachedChannels.GetCount() && m_attachedChannels[channelId])
    {
        IMilServerChannel *pChannel = m_attachedChannels[channelId];
        pChannel->GetBatchDevice()->AddRef();
        *ppChannel = pChannel;
        return S_OK;
    }
    return TraceHR(E_INVALIDARG, 2401);
}

// 0x7FF4E1195D0 CComposition::ReleaseNotificationChannels
void CComposition::ReleaseNotificationChannels()
{
    for (UINT i = 0; i < m_notificationChannels.GetCount(); i++)
        m_notificationChannels[i]->GetBatchDevice()->Release();
    m_notificationChannels.SetCount(0);
    m_notificationChannels.ShrinkToSize(sizeof(IMilServerChannel *));
}

// 0x7FF4E0E35A4 CComposition::NotifyHelper
// Posts the message to every registered channel; returns the first failure.
HRESULT CComposition::NotifyHelper(MIL_MESSAGE *pMessage)
{
    HRESULT hrResult = S_OK;
    for (UINT i = 0; i < m_notificationChannels.GetCount(); i++)
    {
        HRESULT hr = m_notificationChannels[i]->PostMessageToChannel(pMessage);
        if (FAILED(hr))
            DoStackCapture(hr, 2795);
        if (SUCCEEDED(hrResult) && FAILED(hr))
            hrResult = hr;
    }
    return hrResult;
}

// 0x7FF4E0F7D80 CComposition::NotifyTierChange
void CComposition::NotifyTierChange()
{
    MIL_MESSAGE message;
    memset(&message, 0, sizeof(message));
    message.type = MilMessageClass::TierChange;
    ULONG tier = message.tierChange.tier;
    m_pFactory->QueryCurrentGraphicsAccelerationCaps(true, &tier,
                                                     reinterpret_cast<MilGraphicsAccelerationCaps *>(
                                                         message.tierChange.caps));
    message.tierChange.tier = tier;
    NotifyHelper(&message);
}

// 0x7FF4E147730 CComposition::NotifyRenderStatus
HRESULT CComposition::NotifyRenderStatus(HRESULT hrStatus)
{
    MIL_MESSAGE message;
    memset(&message, 0, sizeof(message));
    message.type = MilMessageClass::RenderStatus;
    message.reply.hr = hrStatus;
    return TraceHR(NotifyHelper(&message), 1048);
}

// 0x7FF4E0B1B40 CComposition::RenderingStatusFromHr
CComposition::RENDERING_STATUS CComposition::RenderingStatusFromHr(HRESULT hr)
{
    if (hr == MILERR_DISPLAYSTATEINVALID || hr == MILERR_NO_HARDWARE_DEVICE)
        return RenderingStatus1;
    if (hr == S_OK)
        return RenderingStatus3;
    return hr == DXGI_STATUS_OCCLUDED ? RenderingStatus2 : RenderingStatus1;
}

// 0x7FF4E0B1EB0 CComposition::ProcessRenderingStatus
// Status 0/1: enabled (MMCSS again after a device loss); 2: device lost (a composition pass is scheduled); 3: the
// device is back (the DX and GDI surfaces are recreated). A change is broadcast as RenderStatusChange {old, new}.
void CComposition::ProcessRenderingStatus(int status)
{
    int oldStatus = m_renderingStatus;
    int newStatus = oldStatus;
    if (status >= 0)
    {
        if (status <= 1)
        {
            newStatus = RenderingStatus1;
            if (oldStatus == RenderingStatus2)
            {
                HRESULT hr = m_mmcssTask.Apply();
                if (FAILED(hr))
                    DoStackCapture(hr, 2714);
            }
        }
        else if (status == 2)
        {
            ScheduleCompositionPass();
            newStatus = RenderingStatus2;
            if (oldStatus == RenderingStatus0)
                m_mmcssTask.Revert();
        }
        else if (status == 3)
        {
            newStatus = RenderingStatus0;
            if (oldStatus != RenderingStatus2)
            {
                HRESULT hr = m_mmcssTask.Apply();
                if (FAILED(hr))
                    DoStackCapture(hr, 2691);
            }
            if (oldStatus == RenderingStatus1)
            {
                HRESULT hr = m_logicalSurfaces.RecreateTexturesForDeviceBitmaps();
                if (FAILED(hr))
                    DoStackCapture(hr, 2699);
                hr = GetSfmSurfaceManager()->RecreateTexturesForFlipModelSurfaces();
                if (FAILED(hr))
                    DoStackCapture(hr, 2700);
            }
        }
    }

    m_renderingStatus = newStatus;
    if (newStatus != oldStatus)
    {
        // The scheduler resets with the next frame once rendering works again.
        if (m_pFrame && newStatus == RenderingStatus1)
            m_pFrame->m_fNewScheme = true;
        MIL_MESSAGE message;
        memset(&message, 0, sizeof(message));
        message.type = MilMessageClass::RenderStatusChange;
        message.renderStatusChange.oldStatus = oldStatus;
        message.renderStatusChange.newStatus = newStatus;
        NotifyHelper(&message);
    }
    if (m_pFrame && newStatus == RenderingStatus2 && m_roundTrips.GetCount())
        m_pFrame->m_fNewScheme = true;
}

// 0x7FF4E147BA0 CComposition::RegisterAnimateResource
HRESULT CComposition::RegisterAnimateResource(CFlipChain *pFlipChain)
{
    return TraceHR(m_animateResources.Add(pFlipChain), 2502);
}

// 0x7FF4E147C28 CComposition::UnregisterAnimateResource
HRESULT CComposition::UnregisterAnimateResource(CFlipChain *pFlipChain)
{
    if (!m_animateResources.Remove(pFlipChain))
        return TraceHR(E_INVALIDARG, 2526);
    return S_OK;
}

// 0x7FF4E147E28 CComposition::CleanupOnShutdown
void CComposition::CleanupOnShutdown(bool fReleaseDesktopTarget)
{
    OnShutdownComposition();
    CD3DDeviceTable::GetD3DDeviceTable()->DestroyResources();
    ReleaseNotificationChannels();
    m_pRenderTargetManager->ReleaseTargets();
    if (fReleaseDesktopTarget)
        SetDesktopTarget(nullptr);
    for (UINT i = 0; i < m_attachedChannels.GetCount(); i++)
    {
        IMilServerChannel *pChannel = m_attachedChannels[i];
        if (pChannel)
            pChannel->GetChannelTable()->ReleaseHandleTableEntries(this);
    }
}

// 0x7FF4E0B1D9C CComposition::FlushChannels
// Answers the sync flushes (and with fAll every attached channel) with the partition's status. While a capture waits
// for presents, only fAll answers.
void CComposition::FlushChannels(bool fAll)
{
    if (m_presentHistory.m_cCaptureFrames && !fAll)
        return;
    for (UINT i = 0; i < m_flushChannels.GetCount(); i++)
    {
        IMilServerChannel *pChannel = m_flushChannels[i];
        pChannel->SignalFinishedFlush(m_hrStatus);
        pChannel->GetBatchDevice()->Release();
    }
    m_flushChannels.SetCount(0);
    m_flushChannels.ShrinkToSize(sizeof(IMilServerChannel *));
    if (fAll)
    {
        for (UINT i = 0; i < m_attachedChannels.GetCount(); i++)
        {
            if (m_attachedChannels[i])
                m_attachedChannels[i]->SignalFinishedFlush(m_hrStatus);
        }
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// The batch handlers.

// 0x7FF4E10BFB4 CComposition::Transport_SyncFlush
// The channel waits until FlushChannels (after the batch, or after the frame) signals it.
HRESULT CComposition::Transport_SyncFlush(IMilServerChannel *pChannel, CMilSlaveHandleTable *pTable,
                                          const MILCMD_TRANSPORT_SYNCFLUSH *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    UNREFERENCED_PARAMETER(pCmd);
    HRESULT hr = m_flushChannels.Add(pChannel);
    if (FAILED(hr))
        return TraceHR(hr, 1393);
    pChannel->GetBatchDevice()->AddRef();
    return hr;
}

// 0x7FF4E147790 CComposition::Transport_DestroyResourcesOnChannel
// Every channel's resources go (the command's channel id is not read).
HRESULT CComposition::Transport_DestroyResourcesOnChannel(IMilServerChannel *pChannel, CMilSlaveHandleTable *pTable,
                                                          const MILCMD_TRANSPORT_DESTROYRESOURCESONCHANNEL *pCmd)
{
    UNREFERENCED_PARAMETER(pChannel);
    UNREFERENCED_PARAMETER(pTable);
    UNREFERENCED_PARAMETER(pCmd);
    CleanupOnShutdown(false);
    return S_OK;
}

// 0x7FF4E0E6928 CComposition::Transport_RoundTripRequest
// Queued until the end of the frame (CCrossThreadComposition::ProcessRoundTripRequest answers it).
HRESULT CComposition::Transport_RoundTripRequest(IMilServerChannel *pChannel, CMilSlaveHandleTable *pTable,
                                                 const MILCMD_TRANSPORT_ROUNDTRIPREQUEST *pCmd)
{
    UNREFERENCED_PARAMETER(pChannel);
    UNREFERENCED_PARAMETER(pTable);
    ROUNDTRIP_RECORD record = { pCmd->requestId, 1, 0 };
    HRESULT hr = TraceHR(m_roundTrips.Add(record), 1437);
    if (SUCCEEDED(hr))
        ETW_EVENT(Template_qqx, EVTDESC_SCHEDULE_ROUNDTRIPREQUEST_STATE, record.state, record.requestId, record.frame);
    return hr;
}

// 0x7FF4E11C220 CComposition::Transport_AsyncFlush
HRESULT CComposition::Transport_AsyncFlush(IMilServerChannel *pChannel, CMilSlaveHandleTable *pTable,
                                           const MILCMD_TRANSPORT_ASYNCFLUSH *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    return m_presentHistory.AddAsyncFlushResponse(pChannel, pCmd->flushId, pCmd->tokenId);
}

// 0x7FF4E0FE5C8 CComposition::Partition_RegisterForNotifications
// Registering again is a no-op; a new registration gets the current rendering status as {status, status}.
HRESULT CComposition::Partition_RegisterForNotifications(IMilServerChannel *pChannel, CMilSlaveHandleTable *pTable,
                                                         const MILCMD_PARTITION_REGISTERFORNOTIFICATIONS *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    UINT i = m_notificationChannels.Find(pChannel);
    if (pCmd->fRegister)
    {
        if (i == m_notificationChannels.GetCount())
        {
            HRESULT hr = m_notificationChannels.Add(pChannel);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 1219);
            }
            else
            {
                pChannel->GetBatchDevice()->AddRef();
                MIL_MESSAGE message;
                memset(&message, 0, sizeof(message));
                message.type = MilMessageClass::RenderStatusChange;
                message.renderStatusChange.oldStatus = m_renderingStatus;
                message.renderStatusChange.newStatus = m_renderingStatus;
                NotifyHelper(&message);
            }
        }
    }
    else if (i < m_notificationChannels.GetCount())
    {
        m_notificationChannels.Remove(pChannel);
        pChannel->GetBatchDevice()->Release();
    }
    return S_OK;
}

// 0x7FF4E1109E0 CComposition::Partition_SetCurrentMmTask
HRESULT CComposition::Partition_SetCurrentMmTask(IMilServerChannel *pChannel, CMilSlaveHandleTable *pTable,
                                                 const MILCMD_PARTITION_SETCURRENTMMTASK *pCmd)
{
    UNREFERENCED_PARAMETER(pChannel);
    UNREFERENCED_PARAMETER(pTable);
    BYTE task[sizeof(pCmd->task)];
    memcpy(task, pCmd->task, sizeof(task));
    return TraceHR(m_mmcssTask.Set(reinterpret_cast<const DWM_MMTASK *>(task)), 1276);
}

// 0x7FF4E101F40 CComposition::Partition_SetMemoryPriority
HRESULT CComposition::Partition_SetMemoryPriority(IMilServerChannel *pChannel, CMilSlaveHandleTable *pTable,
                                                  const MILCMD_PARTITION_SETMEMORYPRIORITY *pCmd)
{
    UNREFERENCED_PARAMETER(pChannel);
    UNREFERENCED_PARAMETER(pTable);
    m_fHighMemoryPriority = pCmd->fHigh != 0;
    return S_OK;
}

// 0x7FF4E0E4664 CComposition::Partition_SetTuningScheme
HRESULT CComposition::Partition_SetTuningScheme(IMilServerChannel *pChannel, CMilSlaveHandleTable *pTable,
                                                const MILCMD_PARTITION_SETTUNINGSCHEME *pCmd)
{
    UNREFERENCED_PARAMETER(pChannel);
    UNREFERENCED_PARAMETER(pTable);
    // The g_pPartitionManager test is not in the original (the batch tests run compositions without one).
    if (pCmd->scheme < 3 && g_pPartitionManager)
        g_pPartitionManager->RequestTuningSchemeChange((TUNING_SCHEME)pCmd->scheme, pCmd->fEnable != 0);
    return S_OK;
}

// PORT10: not in the original. OpenDWM's PARTITION_FORCERENDER (0x4F50), which dwmredir sends for our dwmapi's #143
// DwmpEnableDDASupport (protocol 1.5; 10240 dwmredir CWindowManager::RenderDesktopForDDA 0x1800190F0): the desktop
// target's next frame is rendered in full, as the DirectComposition decoder does for the kernel's PARTITION_FORCERENDER
// (platform/DCompDecoder.cpp, ActForceRender). The batch that brings it makes the frame (dwmcore.md section 9).
HRESULT CComposition::Partition_ForceRender(IMilServerChannel *pChannel, CMilSlaveHandleTable *pTable,
                                            const MILCMD_PARTITION_FORCERENDER *pCmd)
{
    UNREFERENCED_PARAMETER(pChannel);
    UNREFERENCED_PARAMETER(pTable);
    UNREFERENCED_PARAMETER(pCmd);
    CSlaveHWndRenderTarget *pDesktop = GetDesktopTargetNoAddRef();
    if (pDesktop)
        pDesktop->m_fNeedsFullRender = true;
    return S_OK;
}

// PORT10: not in the original. OpenDWM's COMPOSITION_SETBACKDROPGLASS (0x4F79, docs/accent-plan.md section 9), which
// udwm sends off Windows 7 after each change of theme or colorization (CDesktopManager::UpdateBackdropGlass): the glass
// DirectComposition's acrylic and backdrop brushes draw until the next (CDrawingContext::DrawBackdropBlur).
HRESULT CComposition::Composition_SetBackdropGlass(IMilServerChannel *pChannel, CMilSlaveHandleTable *pTable,
                                                   const MILCMD_COMPOSITION_SETBACKDROPGLASS *pCmd)
{
    UNREFERENCED_PARAMETER(pChannel);
    UNREFERENCED_PARAMETER(pTable);
    if (!m_pBackdropGlass)
    {
        HRESULT hr = WPF::HrAlloc(0, sizeof(*m_pBackdropGlass), &m_pBackdropGlass);
        if (FAILED(hr))
            return TraceHR(hr, 44604);
    }
    *m_pBackdropGlass = *pCmd;
    return S_OK;
}

// 0x7FF4E147ED0 CComposition::Partition_VariablePayload
// Answers with a 4096-byte DataReply of 0xFE bytes (a transport test); on failure, an empty reply with the error.
HRESULT CComposition::Partition_VariablePayload(IMilServerChannel *pChannel, CMilSlaveHandleTable *pTable,
                                                const MILCMD_PARTITION_VARIABLEPAYLOAD *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    UNREFERENCED_PARAMETER(pCmd);
    MIL_MESSAGE message;
    memset(&message, 0, sizeof(message));
    message.type = MilMessageClass::DataReply;
    void *pvPayload = nullptr;
    HRESULT hr = WPF::HrAlloc(0, 4096, &pvPayload);
    if (SUCCEEDED(hr))
    {
        message.reply.hr = hr;
        message.reply.cbData = 4096;
        message.reply.pvData = pvPayload;
        memset(pvPayload, 0xFE, 4096);
        hr = pChannel->PostMessageToChannel(&message);
        if (SUCCEEDED(hr))
            goto Cleanup;
        DoStackCapture(hr, 3179);
    }
    else
    {
        DoStackCapture(hr, 3169);
    }
    message.reply.pvData = nullptr;
    message.reply.cbData = 0;
    message.reply.hr = hr;
    {
        HRESULT hrPost = pChannel->PostMessageToChannel(&message);
        if (FAILED(hrPost))
            DoStackCapture(hrPost, 3194);
    }
Cleanup:
    GpFree(pvPayload);
    return hr;
}

// 0x7FF4E0FD584 CComposition::Channel_RequestTier
// The tier, the caps and WinSAT's video memory numbers, sent to the requesting channel.
HRESULT CComposition::Channel_RequestTier(IMilServerChannel *pChannel, CMilSlaveHandleTable *pTable,
                                          const MILCMD_CHANNEL_REQUESTTIER *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    static const WCHAR c_szWinSAT[] = L"Software\\Microsoft\\Windows NT\\CurrentVersion\\WinSAT";

    MIL_MESSAGE message;
    memset(&message, 0, sizeof(message));
    message.type = MilMessageClass::TierChange;
    message.tierChange.fRequested = pCmd->fReturnCommonMinimum;
    ULONG tier = message.tierChange.tier;
    m_pFactory->QueryCurrentGraphicsAccelerationCaps(pCmd->fReturnCommonMinimum != 0, &tier,
                                                     reinterpret_cast<MilGraphicsAccelerationCaps *>(
                                                         message.tierChange.caps));
    DWORD bandwidth = 0;
    DWORD size = 0;
    message.tierChange.tier = tier;
    message.tierChange.videoMemoryBandwidth =
        RegGetHKLMDword(c_szWinSAT, L"VideoMemoryBandwidth", &bandwidth) ? bandwidth : 0;
    message.tierChange.videoMemorySize = RegGetHKLMDword(c_szWinSAT, L"VideoMemorySize", &size) ? size : 0;
    return TraceHR(pChannel->PostMessageToChannel(&message), 1763);
}

// 0x7FF4E0DC46C CComposition::Channel_CreateResource
// Glyph runs are created by GLYPHRUN_CREATE; a CREATERESOURCE of type 0x14 is ignored.
HRESULT CComposition::Channel_CreateResource(IMilServerChannel *pChannel, CMilSlaveHandleTable *pTable,
                                             const MILCMD_CHANNEL_CREATERESOURCE *pCmd)
{
    HRESULT hr = S_OK;
    CMilSlaveResource *pResource = nullptr;
    if (pCmd->resType != TYPE_GLYPHRUN)
    {
        hr = pTable->CreateEmptyResource(this, pChannel, pCmd, &pResource);
        if (FAILED(hr))
            DoStackCapture(hr, 1634);
        if (pResource)
            pResource->Release();
    }
    return hr;
}

// 0x7FF4E0DB944 CComposition::Channel_DeleteResource
// The handle's type must be the command's, where a window render target (0x1A, 0x1B) also answers to the HWND target
// types it was created as (0x18, 0x19). Render targets leave the target manager first.
HRESULT CComposition::Channel_DeleteResource(IMilServerChannel *pChannel, CMilSlaveHandleTable *pTable,
                                             const MILCMD_CHANNEL_DELETERESOURCE *pCmd)
{
    UNREFERENCED_PARAMETER(pChannel);
    HRESULT hr;
    MIL_RESOURCE_TYPE type = pCmd->resType;
    if (pTable->GetObjectType(pCmd->handle) == TYPE_WINDOWRENDERTARGET && type == TYPE_HWNDRENDERTARGET)
        type = TYPE_WINDOWRENDERTARGET;
    if (pTable->GetObjectType(pCmd->handle) == TYPE_WINDOWRENDERTARGET_1B && pCmd->resType == TYPE_DESKTOPRENDERTARGET)
        type = TYPE_WINDOWRENDERTARGET_1B;

    CMilSlaveResource *pResource = pTable->GetResource(pCmd->handle, type);
    if (!pResource || pTable->GetObjectType(pCmd->handle) != type)
        return TraceHR(UCEERR_MALFORMEDPACKET, 1529);

    switch (type)
    {
    case TYPE_DESKTOPRENDERTARGET:
        SetDesktopTarget(nullptr);
        // fall through
    case TYPE_HWNDRENDERTARGET:
    case TYPE_OFFSCREENRENDERTARGET:
        m_pRenderTargetManager->RemoveRenderTarget(static_cast<CRenderTarget *>(pResource));
        break;

    case TYPE_WINDOWRENDERTARGET_1B:
        hr = static_cast<CWindowRenderTarget *>(pResource)->Detach();
        if (FAILED(hr))
            return TraceHR(hr, 1566);
        break;

    default:
        break;
    }

    hr = ReleaseResource(pTable, pCmd->handle, pResource, false);
    if (FAILED(hr))
        return TraceHR(hr, 1572);
    return hr;
}

// 0x7FF4E0DBA34 CComposition::ReleaseResource
// With fDetach, window render targets and window nodes are detached first; a glyph run is disabled. Then the handle
// goes.
HRESULT CComposition::ReleaseResource(CMilSlaveHandleTable *pTable, UINT h, CMilSlaveResource *pResource, bool fDetach)
{
    HRESULT hr;
    if (fDetach)
    {
        if (pResource->IsOfType(TYPE_WINDOWRENDERTARGET_1B) || pResource->IsOfType(TYPE_WINDOWRENDERTARGET))
        {
            hr = static_cast<CWindowRenderTarget *>(pResource)->Detach();
            if (FAILED(hr))
                return TraceHR(hr, 3066);
        }
        else if (pResource->IsOfType(TYPE_WINDOWNODE))
        {
            hr = static_cast<CWindowNode *>(pResource)->Detach();
            if (FAILED(hr))
                return TraceHR(hr, 3080);
        }
    }
    if (pResource->IsOfType(TYPE_GLYPHRUN))
        static_cast<CGlyphRunResource *>(pResource)->Disable();
    return TraceHR(pTable->DeleteHandle(h), 3110);
}

// 0x7FF4E0E1988 CComposition::Channel_DuplicateHandle
HRESULT CComposition::Channel_DuplicateHandle(IMilServerChannel *pChannel, CMilSlaveHandleTable *pTable,
                                              const MILCMD_CHANNEL_DUPLICATEHANDLE *pCmd)
{
    IMilServerChannel *pTargetChannel = nullptr;
    HRESULT hr = GetAttachedChannel(pCmd->targetChannel, &pTargetChannel);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 1671);
    }
    else
    {
        hr = pTable->DuplicateHandle(pChannel, pCmd->original, pTargetChannel, pCmd->duplicate);
        if (FAILED(hr))
            DoStackCapture(hr, 1679);
    }
    if (pTargetChannel)
        pTargetChannel->GetBatchDevice()->Release();
    return hr;
}

// 0x7FF4E102358 CComposition::HwndTarget_Create
// The handle was created as an HWND target (0x18, 0x19) or, in a remote session, as a window render target (0x1A, or
// 0x1B for the desktop, which then names window 1).
HRESULT CComposition::HwndTarget_Create(IMilServerChannel *pChannel, CMilSlaveHandleTable *pTable,
                                        const MILCMD_HWNDTARGET_CREATE *pCmd)
{
    UNREFERENCED_PARAMETER(pChannel);
    HRESULT hr;
    MIL_RESOURCE_TYPE type = pTable->GetObjectType(pCmd->handle);
    if (type == TYPE_HWNDRENDERTARGET || type == TYPE_DESKTOPRENDERTARGET)
    {
        CSlaveHWndRenderTarget *pTarget =
            static_cast<CSlaveHWndRenderTarget *>(pTable->GetResource(pCmd->handle, TYPE_HWNDRENDERTARGET));
        if (!pTarget)
            return TraceHR(UCEERR_MALFORMEDPACKET, 2083);
        pTarget->ProcessCreate(pTable, pCmd);
        if (type == TYPE_DESKTOPRENDERTARGET)
            SetDesktopTarget(pTarget);
        return TraceHR(m_pRenderTargetManager->AddRenderTarget(pTarget), 2105);
    }
    if (pTable->GetObjectType(pCmd->handle) == TYPE_WINDOWRENDERTARGET)
    {
        CWindowRenderTarget *pTarget =
            static_cast<CWindowRenderTarget *>(pTable->GetResource(pCmd->handle, TYPE_WINDOWRENDERTARGET));
        if (!pTarget)
            return TraceHR(UCEERR_MALFORMEDPACKET, 2116);
        hr = pTarget->ProcessCreate(pTable, pCmd);
        return TraceHR(hr, 2122);
    }
    if (pTable->GetObjectType(pCmd->handle) == TYPE_WINDOWRENDERTARGET_1B)
    {
        CWindowRenderTarget *pTarget =
            static_cast<CWindowRenderTarget *>(pTable->GetResource(pCmd->handle, TYPE_WINDOWRENDERTARGET_1B));
        if (!pTarget)
            return TraceHR(UCEERR_MALFORMEDPACKET, 2135);
        // The original writes the window into the (const) command in place.
        MILCMD_HWNDTARGET_CREATE cmd = *pCmd;
        cmd.hwnd = 1;
        const_cast<MILCMD_HWNDTARGET_CREATE *>(pCmd)->hwnd = 1;
        hr = pTarget->ProcessCreate(pTable, &cmd);
        return TraceHR(hr, 2143);
    }
    return TraceHR(UCEERR_MALFORMEDPACKET, 2148);
}

// 0x7FF4E10EA60 CComposition::Target_CaptureBits
// The reply waits for the outstanding present (CaptureBitsResponse). Without a desktop target a desktop capture fails
// at once with a reply.
HRESULT CComposition::Target_CaptureBits(IMilServerChannel *pChannel, CMilSlaveHandleTable *pTable,
                                         const MILCMD_TARGET_CAPTUREBITS *pCmd)
{
    HRESULT hr = S_OK;
    MilPointAndSizeL rect = pCmd->rect;
    CSlaveHWndRenderTarget *pTarget;
    if (pTable->GetObjectType(pCmd->handle) == TYPE_WINDOWRENDERTARGET_1B)
        pTarget = GetDesktopTargetNoAddRef();
    else
        pTarget = static_cast<CSlaveHWndRenderTarget *>(pTable->GetResource(pCmd->handle, TYPE_HWNDRENDERTARGET));

    if (!pTarget)
    {
        if (pTable->GetObjectType(pCmd->handle) == TYPE_WINDOWRENDERTARGET_1B)
        {
            MIL_MESSAGE message;
            memset(&message, 0, sizeof(message));
            message.type = MilMessageClass::CaptureBitsReply;
            message.captureBits.hr = E_FAIL;
            pChannel->PostMessageToChannel(&message);
            return hr;
        }
        return TraceHR(UCEERR_MALFORMEDPACKET, 1829);
    }

    void *pv = WPF::g_pProcessHeap->Alloc(sizeof(CaptureBitsResponse));
    CaptureBitsResponse *pResponse =
        pv ? new (pv) CaptureBitsResponse(&m_presentHistory, pTarget, pChannel, rect,
                                          static_cast<DXGI_FORMAT>(pCmd->format), pCmd->hSection)
           : nullptr;
    if (!pResponse)
        return TraceHR(E_OUTOFMEMORY, 1841);

    hr = m_presentHistory.AddCaptureBitsResponse(pResponse);
    if (FAILED(hr))
        DoStackCapture(hr, 1843);
    pResponse->ReleaseDxSurfaceReference();
    pResponse->Release();
    return hr;
}

// 0x7FF4E1477B0 CComposition::MetaBitmapRenderTarget_CaptureBits
HRESULT CComposition::MetaBitmapRenderTarget_CaptureBits(IMilServerChannel *pChannel, CMilSlaveHandleTable *pTable,
                                                         const MILCMD_METABITMAPRENDERTARGET_CAPTUREBITS *pCmd)
{
    HRESULT hr;
    UINT line;
    CaptureMetaRTBitsResponse *pResponse = nullptr;
    CSlaveOffScreenRenderTarget *pTarget = nullptr;
    MILCMD_TARGET_INVALIDATE invalidate;
    memset(&invalidate, 0, sizeof(invalidate));
    invalidate.type = 71;

    if (pTable->GetObjectType(pCmd->handle) == TYPE_OFFSCREENRENDERTARGET)
        pTarget = static_cast<CSlaveOffScreenRenderTarget *>(pTable->GetResource(pCmd->handle, TYPE_OFFSCREENRENDERTARGET));
    if (!pTarget)
    {
        hr = UCEERR_MALFORMEDPACKET;
        line = 1894;
        goto Failed;
    }

    // PORT10: OpenDWM's slicer (docs/magnifier-plan.md §8; 10240 0x1800E31FC). Bit 1 asks for the slicer's result:
    // it stops, and the reply goes at once with its HRESULT and the slices taken. Nothing is rendered.
    if (pCmd->flags & 2)
    {
        MIL_MESSAGE message;
        memset(&message, 0, sizeof(message));
        message.type = static_cast<MilMessageClass::Enum>(17);
        message.magnifierReply.hr = pTarget->StopSlicer(&message.magnifierReply.cSlices);
        return TraceHR(pChannel->PostMessageToChannel(&message), 1960);
    }

    invalidate.rc.right = pCmd->uWidth;
    invalidate.rc.bottom = pCmd->uHeight;
    hr = pTarget->ProcessInvalidate(pTable, &invalidate, nullptr, 0);
    if (FAILED(hr))
    {
        line = 1902;
        goto Failed;
    }
    hr = pTarget->ProcessUpdateParams(pTable, reinterpret_cast<const MAGN_UPDATE_TEXTURES_PARAM *>(pCmd->params));
    if (FAILED(hr))
    {
        line = 1904;
        goto Failed;
    }
    {
        MilVisualRenderParameter parameter;
        memset(&parameter, 0, sizeof(parameter));
        parameter.type = 3;
        parameter.uValue20 = (pCmd->flags & 1) ? 0 : 1;
        hr = pTarget->AddRndrParam(&parameter);
    }
    if (FAILED(hr))
    {
        line = (pCmd->flags & 1) ? 1910 : 1915;
        goto Failed;
    }

    {
        void *pv = WPF::g_pProcessHeap->Alloc(sizeof(CaptureMetaRTBitsResponse));
        pResponse = pv ? new (pv) CaptureMetaRTBitsResponse(&m_presentHistory, pTarget, pChannel, pCmd->hSection) : nullptr;
    }
    if (!pResponse)
    {
        hr = E_OUTOFMEMORY;
        line = 1923;
        goto Failed;
    }
    pResponse->AdjustCaptureRef(0);
    hr = m_presentHistory.QueuePostPresentResponse(pResponse);
    if (FAILED(hr))
    {
        line = 1927;
        goto Failed;
    }
    ETW_EVENT(Template_xxddffff, EVTDESC_ETWGUID_METABITMAPRENDERTARGET_CAPTUREBITS_Start, pTarget->m_hwnd, pCmd->hSection,
              *reinterpret_cast<const INT32 *>(&pCmd->params[0]), *reinterpret_cast<const INT32 *>(&pCmd->params[4]),
              static_cast<FLOAT>(*reinterpret_cast<const double *>(&pCmd->params[8])),
              static_cast<FLOAT>(*reinterpret_cast<const double *>(&pCmd->params[16])),
              static_cast<FLOAT>(*reinterpret_cast<const double *>(&pCmd->params[24])),
              static_cast<FLOAT>(*reinterpret_cast<const double *>(&pCmd->params[32])));
    goto Cleanup;

Failed:
    DoStackCapture(hr, line);
    {
        MIL_MESSAGE message;
        memset(&message, 0, sizeof(message));
        message.type = static_cast<MilMessageClass::Enum>(17);
        message.reply.hr = hr;
        HRESULT hrPost = pChannel->PostMessageToChannel(&message);
        if (FAILED(hrPost))
        {
            DoStackCapture(hrPost, 1956);
            if (SUCCEEDED(hr))
                hr = hrPost;
        }
    }

Cleanup:
    if (pResponse)
        pResponse->Release();
    return hr;
}

// 0x7FF4E147A80 CComposition::MetaBitmapRenderTarget_Create
HRESULT CComposition::MetaBitmapRenderTarget_Create(IMilServerChannel *pChannel, CMilSlaveHandleTable *pTable,
                                                    const MILCMD_METABITMAPRENDERTARGET_CREATE *pCmd)
{
    UNREFERENCED_PARAMETER(pChannel);
    HRESULT hr;
    UINT h = reinterpret_cast<const UINT *>(pCmd)[1];
    CSlaveOffScreenRenderTarget *pTarget =
        static_cast<CSlaveOffScreenRenderTarget *>(pTable->GetResource(h, TYPE_OFFSCREENRENDERTARGET));
    if (!pTarget)
        return TraceHR(UCEERR_MALFORMEDPACKET, 2186);
    IFC(pTarget->ProcessCreate(pTable, pCmd), 2189);
    IFC(m_pRenderTargetManager->AddRenderTarget(pTarget), 2195);
Cleanup:
    return hr;
}

// 0x7FF4E0F3660 CComposition::GlyphRun_Create
// The run is created here (type 0x14 cannot be created by CREATERESOURCE), or updated when the handle exists.
HRESULT CComposition::GlyphRun_Create(IMilServerChannel *pChannel, CMilSlaveHandleTable *pTable,
                                      const MILCMD_GLYPHRUN_CREATE *pCmd, const void *pvData, UINT cbData)
{
    HRESULT hr;
    if (pTable->GetObjectType(pCmd->handle) != TYPE_NULL)
    {
        CGlyphRunResource *pRun = static_cast<CGlyphRunResource *>(pTable->GetResource(pCmd->handle, TYPE_GLYPHRUN));
        if (!pRun)
            return TraceHR(UCEERR_MALFORMEDPACKET, 2025);
        return TraceHR(pRun->ProcessCreate(pTable, pCmd, pvData, cbData), 2034);
    }

    MILCMD_CHANNEL_CREATERESOURCE create = { MilCmdChannelCreateResource, pCmd->handle, TYPE_GLYPHRUN };
    CMilSlaveResource *pResource = nullptr;
    hr = pTable->CreateEmptyResource(this, pChannel, &create, &pResource);
    if (FAILED(hr))
        return TraceHR(hr, 2007);
    hr = static_cast<CGlyphRunResource *>(pResource)->ProcessCreate(pTable, pCmd, pvData, cbData);
    if (FAILED(hr))
        DoStackCapture(hr, 2012);
    // BUG FIX (dwmcore.md §16.20): the original releases the creation reference only on success, which leaks the new
    // run when ProcessCreate fails (the handle table holds its own reference either way).
    pResource->Release();
    return hr;
}

// 0x7FF4E147B20 CComposition::Sprite_NotifyDirty
// Only for a session that hosts another (the hosted window manager); otherwise ignored.
HRESULT CComposition::Sprite_NotifyDirty(IMilServerChannel *pChannel, CMilSlaveHandleTable *pTable,
                                         const MILCMD_SPRITE_NOTIFYDIRTY *pCmd)
{
    UNREFERENCED_PARAMETER(pChannel);
    CWindowManager *pHosted = nullptr;
    if (FAILED(m_pWindowManager->FindHostedWindowManager(&pHosted)))
        return S_OK;
    HRESULT hr = pHosted->DirtySprite(this, pTable, pCmd->hSprite, pCmd->param);
    if (FAILED(hr))
        return TraceHR(hr, 2232);
    return S_OK;
}

// ---------------------------------------------------------------------------------------------------------------------
// The dispatcher (CComposition::ProcessCommandBatch, 0x7FF4E0DAA88). Each command is checked in this order, every
// failure traced with its own line of the original:
//   1. its size (exactly cbCommand, or at least cbCommand for a command followed by data): UCEERR_MALFORMEDPACKET;
//   2. an optional resource handle in the command (0 or a resource of optType): UCEERR_MALFORMEDPACKET;
//   3. the marshal-type gate: some commands are refused in a remote session (UCEERR_COMMANDTRANSPORTDENIED), a few
//      are skipped there;
//   4. the command's resource (the handle at +4, of handleType): UCEERR_MALFORMEDPACKET;
//   5. the handler.

namespace
{
    using namespace MilDispatchGate;

    // Read from the original's dispatcher; in opcode order.
    const MilDispatchEntry c_rgDispatch[] =
    {
    { MilCmdTransportSyncFlush,                      4, false, GateNone,   0, TYPE_NULL,                   TYPE_NULL,                    15,    0,    0,    0,   26 },
    { MilCmdTransportDestroyResourcesOnChannel,      8, false, GateNone,   0, TYPE_NULL,                   TYPE_NULL,                    34,    0,    0,    0,   45 },
    { MilCmdTransportRoundTripRequest,               8, false, GateNone,   0, TYPE_NULL,                   TYPE_NULL,                    53,    0,    0,    0,   64 },
    { MilCmdTransportAsyncFlush,                    12, false, GateNone,   0, TYPE_NULL,                   TYPE_NULL,                    72,    0,    0,    0,   83 },
    { MilCmdPartitionRegisterForNotifications,       8, false, GateNone,   0, TYPE_NULL,                   TYPE_NULL,                    91,    0,    0,    0,  102 },
    { MilCmdPartitionSetCurrentMmTask,             148, false, GateSkip2,  0, TYPE_NULL,                   TYPE_NULL,                   110,    0,    0,    0,  131 },
    { MilCmdPartitionSetMemoryPriority,              8, false, GateSkip2,  0, TYPE_NULL,                   TYPE_NULL,                   139,    0,    0,    0,  160 },
    { MilCmdPartitionSetTuningScheme,               12, false, GateSkip2,  0, TYPE_NULL,                   TYPE_NULL,                   168,    0,    0,    0,  189 },
    { MilCmdChannelRequestTier,                      8, false, GateNone,   0, TYPE_NULL,                   TYPE_NULL,                   197,    0,    0,    0,  208 },
    { MilCmdChannelCreateResource,                  12, false, GateNone,   0, TYPE_NULL,                   TYPE_NULL,                   216,    0,    0,    0,  227 },
    { MilCmdChannelDeleteResource,                  12, false, GateNone,   0, TYPE_NULL,                   TYPE_NULL,                   235,    0,    0,    0,  246 },
    { MilCmdChannelDuplicateHandle,                 16, false, GateNone,   0, TYPE_NULL,                   TYPE_NULL,                   254,    0,    0,    0,  265 },
    { MilCmdBitmapSource,                           36, false, GateDeny2,  0, TYPE_NULL,                   TYPE_BITMAPSOURCE,           273,    0,  287,  299,  303 },
    { MilCmdBitmapPixels,                           52, true,  GateNone,   0, TYPE_NULL,                   TYPE_BITMAPSOURCE,           311,    0,    0,  329,  333 },
    { MilCmdBitmapCompressedPixels,                 24, true,  GateNone,   0, TYPE_NULL,                   TYPE_BITMAPSOURCE,           341,    0,    0,  359,  363 },
    { MilCmdBitmapCompressedSource,                 48, false, GateDeny2,  0, TYPE_NULL,                   TYPE_BITMAPSOURCE,           371,    0,  385,  397,  401 },
    { MilCmdBitmapSection,                          56, false, GateDeny3,  0, TYPE_NULL,                   TYPE_BITMAPSOURCE,           409,    0,  423,  435,  439 },
    { MilCmdDoubleResource,                         16, false, GateNone,   0, TYPE_NULL,                   TYPE_DOUBLERESOURCE,         447,    0,    0,  462,  466 },
    { MilCmdColorResource,                          24, false, GateNone,   0, TYPE_NULL,                   TYPE_COLORRESOURCE,          474,    0,    0,  489,  493 },
    { MilCmdPointResource,                          24, false, GateNone,   0, TYPE_NULL,                   TYPE_POINTRESOURCE,          501,    0,    0,  516,  520 },
    { MilCmdRectResource,                           40, false, GateNone,   0, TYPE_NULL,                   TYPE_RECTRESOURCE,           528,    0,    0,  543,  547 },
    { MilCmdSizeResource,                           24, false, GateNone,   0, TYPE_NULL,                   TYPE_SIZERESOURCE,           555,    0,    0,  570,  574 },
    { MilCmdMatrixResource,                         56, false, GateNone,   0, TYPE_NULL,                   TYPE_MATRIXRESOURCE,         582,    0,    0,  597,  601 },
    { MilCmdColorTransformResource,                108, false, GateNone,   0, TYPE_NULL,                   TYPE_COLORTRANSFORMRESOURCE, 609,    0,    0,  624,  628 },
    { MilCmdRenderData,                             12, true,  GateNone,   0, TYPE_NULL,                   TYPE_RENDERDATA,             636,    0,    0,  654,  658 },
    { MilCmdTileBrushSetSourceModifications,        20, false, GateNone,   0, TYPE_NULL,                   TYPE_TILEBRUSH,              666,    0,    0,  681,  685 },
    { MilCmdTargetSetFlags,                          8, false, GateNone,   0, TYPE_NULL,                   TYPE_VISUAL,                 693,    0,    0,  708,  712 },
    { MilCmdVisualSetOffset,                        32, false, GateNone,   0, TYPE_NULL,                   TYPE_VISUAL,                 720,    0,    0,  735,  739 },
    { MilCmdVisualSetTransform,                     12, false, GateNone,   8, TYPE_TRANSFORM,              TYPE_VISUAL,                 747,  764,    0,  777,  781, TYPE_TRANSFORM3D },
    { MilCmdVisualSetClip,                          12, false, GateNone,   8, TYPE_GEOMETRY,               TYPE_VISUAL,                 789,  806,    0,  819,  823 },
    { MilCmdVisualSetAlpha,                         16, false, GateNone,   0, TYPE_NULL,                   TYPE_VISUAL,                 831,    0,    0,  846,  850 },
    { MilCmdVisualSetRenderOptions,                 28, false, GateNone,   0, TYPE_NULL,                   TYPE_VISUAL,                 858,    0,    0,  873,  877 },
    { MilCmdVisualSetContent,                       12, false, GateNone,   8, TYPE_RENDERDATA,             TYPE_VISUAL,                 885,  902,    0,  915,  919, TYPE_DCOMPCONTENT },
    { MilCmdVisualRemoveAllChildren,                 8, false, GateNone,   0, TYPE_NULL,                   TYPE_VISUAL,                 927,    0,    0,  942,  946 },
    { MilCmdVisualRemoveChild,                      12, false, GateNone,   8, TYPE_VISUAL,                 TYPE_VISUAL,                 954,  971,    0,  984,  988 },
    { MilCmdVisualInsertChildAt,                    16, false, GateNone,   8, TYPE_VISUAL,                 TYPE_VISUAL,                 996, 1013,    0, 1026, 1030 },
    { MilCmdVisualSetColorTransform,                12, false, GateNone,   8, TYPE_COLORTRANSFORMRESOURCE, TYPE_VISUAL,                1038, 1055,    0, 1068, 1072 },
    { MilCmdVisualAddRenderParameter,               48, false, GateNone,   0, TYPE_NULL,                   TYPE_VISUAL,                1080,    0,    0, 1095, 1099 },
    { MilCmdVisualRemoveRenderParameter,            12, false, GateNone,   0, TYPE_NULL,                   TYPE_VISUAL,                1107,    0,    0, 1122, 1126 },
    { MilCmdVisualSetContextualizedOpacity,         12, false, GateNone,   0, TYPE_NULL,                   TYPE_VISUAL,                1134,    0,    0, 1149, 1153 },
    { MilCmdVisualSetColorTransformRoot,            12, false, GateNone,   0, TYPE_NULL,                   TYPE_VISUAL,                1161,    0,    0, 1176, 1180 },
    { MilCmdVisualSetRenderForCapture,              12, false, GateNone,   0, TYPE_NULL,                   TYPE_VISUAL,                1188,    0,    0, 1203, 1207 },
    { MilCmdWindowNodeCreate,                       28, false, GateNone,   0, TYPE_NULL,                   TYPE_WINDOWNODE,            1215,    0,    0, 1230, 1234 },
    { MilCmdWindowNodeDetach,                        8, false, GateNone,   0, TYPE_NULL,                   TYPE_WINDOWNODE,            1242,    0,    0, 1257, 1261 },
    { MilCmdWindowNodeFlushDxUpdates,                8, false, GateDeny2,  0, TYPE_NULL,                   TYPE_WINDOWNODE,            1269,    0, 1283, 1295, 1299 },
    { MilCmdWindowNodeSetBounds,                    56, false, GateNone,   0, TYPE_NULL,                   TYPE_WINDOWNODE,            1307,    0,    0, 1322, 1326 },
    { MilCmdWindowNodeAddDirtyRegion,               12, true,  GateNone,   0, TYPE_NULL,                   TYPE_WINDOWNODE,            1334,    0,    0, 1352, 1356 },
    { MilCmdWindowNodeUpdateSpriteHandle,           16, false, GateNone,   0, TYPE_NULL,                   TYPE_WINDOWNODE,            1364,    0,    0, 1379, 1383 },
    { MilCmdWindowNodeNotifyDxUpdate,               64, false, GateDeny2,  8, TYPE_FLIPCHAIN,              TYPE_WINDOWNODE,            1391, 1408, 1420, 1432, 1436 },
    { MilCmdWindowNodeSetSpriteImage,               12, false, GateNone,   8, TYPE_GDISPRITEBITMAP,        TYPE_WINDOWNODE,            1444, 1461,    0, 1474, 1478 },
    { MilCmdWindowNodeSetDxImage,                   12, false, GateSkip2,  8, TYPE_FLIPCHAIN,              TYPE_WINDOWNODE,            1486, 1503,    0, 1526, 1530 },
    { MilCmdWindowNodeSetLogicalSurfaceImage,       12, false, GateNone,   8, TYPE_GDISPRITEBITMAP,        TYPE_WINDOWNODE,            1538, 1555,    0, 1568, 1572 },
    { MilCmdWindowNodeSetSpriteClip,                16, false, GateNone,  12, TYPE_PATHGEOMETRY,           TYPE_WINDOWNODE,            1580, 1597,    0, 1610, 1614 },
    { MilCmdWindowNodeSetDxClip,                    12, false, GateNone,   8, TYPE_GEOMETRY,               TYPE_WINDOWNODE,            1622, 1639,    0, 1652, 1656 },
    { MilCmdWindowNodeSetSourceModifications,       20, false, GateNone,   0, TYPE_NULL,                   TYPE_WINDOWNODE,            1664,    0,    0, 1679, 1683 },
    { MilCmdWindowNodeSetAlphaMargins,              24, false, GateNone,   0, TYPE_NULL,                   TYPE_WINDOWNODE,            1691,    0,    0, 1706, 1710 },
    { MilCmdWindowNodeSetComposeOnce,               12, false, GateNone,   0, TYPE_NULL,                   TYPE_WINDOWNODE,            1718,    0,    0, 1733, 1737 },
    { MilCmdWindowNodeCopyCompositorOwnedResources, 12, false, GateNone,   8, TYPE_WINDOWNODE,             TYPE_WINDOWNODE,            1745, 1762,    0, 1775, 1779 },
    { MilCmdWindowNodeSetMaximizedClipMargins,      24, false, GateNone,   0, TYPE_NULL,                   TYPE_WINDOWNODE,            1787,    0,    0, 1802, 1806 },
    { MilCmdWindowNodeNotifyVisRgnUpdate,            8, false, GateNone,   0, TYPE_NULL,                   TYPE_WINDOWNODE,            1814,    0,    0, 1829, 1833 },
    { MilCmdWindowNodeSetDxAlpha,                   12, false, GateDeny2,  0, TYPE_NULL,                   TYPE_WINDOWNODE,            1841,    0, 1855, 1867, 1871 },
    { MilCmdWindowNodeSetDxFlipModelSurface,        12, false, GateDeny2,  0, TYPE_NULL,                   TYPE_WINDOWNODE,            1879,    0, 1893, 1905, 1909 },
    { MilCmdWindowNodeProtectContent,               12, false, GateNone,   0, TYPE_NULL,                   TYPE_WINDOWNODE,            1917,    0,    0, 1932, 1936 },
    { MilCmdWindowNodeNotifyDxImmediateUpdate,      60, false, GateDeny2,  8, TYPE_FLIPCHAIN,              TYPE_WINDOWNODE,            1944, 1961, 1973, 1985, 1989 },
    { MilCmdVisualGroup,                            16, true,  GateNone,   0, TYPE_NULL,                   TYPE_VISUALGROUP,           1997,    0,    0, 2015, 2019 },
    { MilCmdHwndTargetCreate,                       48, false, GateNone,   0, TYPE_NULL,                   TYPE_NULL,                  2027,    0,    0,    0, 2038 },
    { MilCmdTargetUpdateWindowSettings,             68, false, GateNone,   0, TYPE_NULL,                   TYPE_RENDERTARGET,          2046,    0,    0, 2061, 2065 },
    { MilCmdHwndTargetRecreateDisplaySet,            8, false, GateDeny2,  0, TYPE_NULL,                   TYPE_HWNDRENDERTARGET,      2073,    0, 2087, 2099, 2103 },
    { MilCmdTargetSetRoot,                          12, false, GateNone,   8, TYPE_VISUAL,                 TYPE_RENDERTARGET,          2111, 2128,    0, 2141, 2145 },
    { MilCmdTargetSetClearColor,                    24, false, GateNone,   0, TYPE_NULL,                   TYPE_RENDERTARGET,          2153,    0,    0, 2168, 2172 },
    { MilCmdTargetInvalidate,                       24, true,  GateNone,   0, TYPE_NULL,                   TYPE_RENDERTARGET,          2180,    0,    0, 2198, 2202 },
    { MilCmdTargetOp72,                             12, false, GateNone,   0, TYPE_NULL,                   TYPE_RENDERTARGET,          2210,    0,    0, 2225, 2229 },
    { MilCmdTargetCaptureBits,                      36, false, GateNone,   0, TYPE_NULL,                   TYPE_NULL,                  2237,    0,    0,    0, 2248 },
    { MilCmdMetaBitmapRenderTargetCaptureBits,      72, false, GateNone,   0, TYPE_NULL,                   TYPE_NULL,                  2256,    0,    0,    0, 2267 },
    { MilCmdMetaBitmapRenderTargetCreate,          224, false, GateNone,   0, TYPE_NULL,                   TYPE_NULL,                  2275,    0,    0,    0, 2286 },
    { MilCmdMetaBitmapRenderTargetSetTransform,     12, false, GateNone,   8, TYPE_TRANSFORM,              TYPE_OFFSCREENRENDERTARGET, 2294, 2311,    0, 2324, 2328 },
    { MilCmdMetaBitmapRenderTargetSetColorTransform, 12, false, GateNone,  8, TYPE_COLORTRANSFORMRESOURCE, TYPE_OFFSCREENRENDERTARGET, 2336, 2353,    0, 2366, 2370 },
    { MilCmdMetaBitmapRenderTarget,                216, false, GateNone,   0, TYPE_NULL,                   TYPE_OFFSCREENRENDERTARGET, 2378,    0,    0, 2393, 2397 },
    { MilCmdPartitionVariablePayload,                4, false, GateNone,   0, TYPE_NULL,                   TYPE_NULL,                  2405,    0,    0,    0, 2416 },
    { MilCmdMetaBitmapRenderTargetSetFilterList,    12, false, GateNone,   8, TYPE_VISUALGROUP,            TYPE_OFFSCREENRENDERTARGET, 2424, 2441,    0, 2454, 2458 },
    { MilCmdGlyphCacheOp81,                          8, false, GateNone,   0, TYPE_NULL,                   TYPE_GLYPHCACHE,            2466,    0,    0, 2481, 2485 },
    { MilCmdGlyphCacheAddBitmaps,                   16, true,  GateNone,   0, TYPE_NULL,                   TYPE_GLYPHCACHE,            2493,    0,    0, 2511, 2515 },
    { MilCmdGlyphCacheRemoveBitmaps,                16, true,  GateNone,   0, TYPE_NULL,                   TYPE_GLYPHCACHE,            2523,    0,    0, 2541, 2545 },
    { MilCmdGlyphRunCreate,                         20, true,  GateNone,   8, TYPE_GLYPHCACHE,             TYPE_NULL,                  2553, 2573,    0,    0, 2582 },
    { MilCmdGlyphRunAddRealization,                 16, false, GateNone,   0, TYPE_NULL,                   TYPE_GLYPHRUN,              2590,    0,    0, 2605, 2609 },
    { MilCmdGlyphRunRemoveRealization,              12, false, GateNone,   0, TYPE_NULL,                   TYPE_GLYPHRUN,              2617,    0,    0, 2632, 2636 },
    { MilCmdGdiSpriteBitmap,                        24, false, GateNone,   0, TYPE_NULL,                   TYPE_GDISPRITEBITMAP,       2644,    0,    0, 2659, 2663 },
    { MilCmdGdiSpriteBitmapUpdateMargins,           24, false, GateNone,   0, TYPE_NULL,                   TYPE_GDISPRITEBITMAP,       2671,    0,    0, 2686, 2690 },
    { MilCmdGdiSpriteBitmapUpdateSurface,           12, false, GateNone,   0, TYPE_NULL,                   TYPE_GDISPRITEBITMAP,       2698,    0,    0, 2713, 2717 },
    { MilCmdGdiSpriteBitmapUnmapSection,             8, false, GateNone,   0, TYPE_NULL,                   TYPE_GDISPRITEBITMAP,       2725,    0,    0, 2740, 2744 },
    { MilCmdGdiSpriteBitmapNotifyDirty,             20, false, GateNone,   0, TYPE_NULL,                   TYPE_GDISPRITEBITMAP,       2752,    0,    0, 2767, 2771 },
    { MilCmdFlipChainCreate,                        20, false, GateSkip2,  0, TYPE_NULL,                   TYPE_FLIPCHAIN,             2779,    0,    0, 2804, 2808 },
    { MilCmdFlipChainInitializeSharedDataObjects,   64, false, GateDeny2,  0, TYPE_NULL,                   TYPE_FLIPCHAIN,             2816,    0, 2830, 2842, 2846 },
    { MilCmdFlipChainRequestSharedHandle,           28, false, GateDeny2,  0, TYPE_NULL,                   TYPE_FLIPCHAIN,             2854,    0, 2868, 2880, 2884 },
    { MilCmdFlipChainUpdateMargins,                 24, false, GateDeny2,  0, TYPE_NULL,                   TYPE_FLIPCHAIN,             2892,    0, 2906, 2918, 2922 },
    { MilCmdFlipChainSetPresentParameters,          64, false, GateDeny2,  0, TYPE_NULL,                   TYPE_FLIPCHAIN,             2930,    0, 2944, 2956, 2960 },
    { MilCmdFlipChainGetCompositionTimingInfo,      24, false, GateDeny2,  0, TYPE_NULL,                   TYPE_FLIPCHAIN,             2968,    0, 2982, 2994, 2998 },
    { MilCmdFlipChainModifyFrameDuration,           16, false, GateDeny2,  0, TYPE_NULL,                   TYPE_FLIPCHAIN,             3006,    0, 3020, 3032, 3036 },
    { MilCmdFlipChainResetSourceFrameCounters,       8, false, GateDeny2,  0, TYPE_NULL,                   TYPE_FLIPCHAIN,             3044,    0, 3058, 3070, 3074 },
    { MilCmdDxFlipModelSurface,                     16, false, GateDeny2,  0, TYPE_NULL,                   TYPE_DXFLIPMODELSURFACE,    3082,    0, 3096, 3108, 3112 },
    { MilCmdSpriteNotifyDirty,                      20, false, GateNone,   0, TYPE_NULL,                   TYPE_NULL,                  3120,    0,    0,    0, 3131 },
    { MilCmdMeshGeometry2DSetConstantOpacity,       12, false, GateNone,   0, TYPE_NULL,                   TYPE_MESHGEOMETRY2D,        3139,    0,    0, 3154, 3158 },
    { MilCmdCachedVisualImageFreeze,                 8, false, GateNone,   0, TYPE_NULL,                   TYPE_CACHEDVISUALIMAGE,     3166,    0,    0, 3181, 3185 },
    { MilCmdScene3D,                                52, false, GateNone,   0, TYPE_NULL,                   TYPE_SCENE3D,               3193,    0,    0, 3210, 3214 },
    { MilCmdMatrixCamera,                          140, false, GateNone,   0, TYPE_NULL,                   TYPE_MATRIXCAMERA,          3222,    0,    0, 3239, 3243 },
    { MilCmdModel3DGroup,                           16, true,  GateNone,   0, TYPE_NULL,                   TYPE_MODEL3DGROUP,          3251,    0,    0, 3271, 3275 },
    { MilCmdAmbientLight,                           32, false, GateNone,   0, TYPE_NULL,                   TYPE_AMBIENTLIGHT,          3283,    0,    0, 3300, 3304 },
    { MilCmdGeometryModel3D,                        20, false, GateNone,   0, TYPE_NULL,                   TYPE_GEOMETRYMODEL3D,       3312,    0,    0, 3329, 3333 },
    { MilCmdMeshGeometry3D,                         24, true,  GateNone,   0, TYPE_NULL,                   TYPE_MESHGEOMETRY3D,        3341,    0,    0, 3361, 3365 },
    { MilCmdMeshGeometry2D,                         24, true,  GateNone,   0, TYPE_NULL,                   TYPE_MESHGEOMETRY2D,        3373,    0,    0, 3393, 3397 },
    { MilCmdGeometry2DGroup,                        12, true,  GateNone,   0, TYPE_NULL,                   TYPE_GEOMETRY2DGROUP,       3405,    0,    0, 3425, 3429 },
    { MilCmdMatrixTransform3D,                      72, false, GateNone,   0, TYPE_NULL,                   TYPE_MATRIXTRANSFORM3D,     3437,    0,    0, 3454, 3458 },
    { MilCmdCachedVisualImage,                      84, false, GateNone,   0, TYPE_NULL,                   TYPE_CACHEDVISUALIMAGE,     3466,    0,    0, 3483, 3487 },
    { MilCmdTransformGroup,                         12, true,  GateNone,   0, TYPE_NULL,                   TYPE_TRANSFORMGROUP,        3495,    0,    0, 3515, 3519 },
    { MilCmdTranslateTransform,                     32, false, GateNone,   0, TYPE_NULL,                   TYPE_TRANSLATETRANSFORM,    3527,    0,    0, 3544, 3548 },
    { MilCmdScaleTransform,                         56, false, GateNone,   0, TYPE_NULL,                   TYPE_SCALETRANSFORM,        3556,    0,    0, 3573, 3577 },
    { MilCmdMatrixTransform,                        60, false, GateNone,   0, TYPE_NULL,                   TYPE_MATRIXTRANSFORM,       3585,    0,    0, 3602, 3606 },
    { MilCmdRectangleGeometry,                      44, false, GateNone,   0, TYPE_NULL,                   TYPE_RECTANGLEGEOMETRY,     3614,    0,    0, 3631, 3635 },
    { MilCmdCombinedGeometry,                       20, false, GateNone,   0, TYPE_NULL,                   TYPE_COMBINEDGEOMETRY,      3643,    0,    0, 3660, 3664 },
    { MilCmdPathGeometry,                           16, true,  GateNone,   0, TYPE_NULL,                   TYPE_PATHGEOMETRY,          3672,    0,    0, 3692, 3696 },
    { MilCmdSolidColorBrush,                        48, false, GateNone,   0, TYPE_NULL,                   TYPE_SOLIDCOLORBRUSH,       3704,    0,    0, 3721, 3725 },
    { MilCmdLinearGradientBrush,                    84, true,  GateNone,   0, TYPE_NULL,                   TYPE_LINEARGRADIENTBRUSH,   3733,    0,    0, 3753, 3757 },
    { MilCmdImageBrush,                            148, false, GateNone,   0, TYPE_NULL,                   TYPE_IMAGEBRUSH,            3765,    0,    0, 3782, 3786 },
    // OpenDWM's own commands (milcore.h). No original: their trace lines are OpenDWM's, from 40000.
    { MilCmdVisualSetSize,                          24, false, GateNone,   0, TYPE_NULL,                   TYPE_VISUAL,               40001,    0,    0, 40002, 40003 },
    { MilCmdVisualSetRelativeOffset,                24, false, GateNone,   0, TYPE_NULL,                   TYPE_VISUAL,               40011,    0,    0, 40012, 40013 },
    { MilCmdVisualSetRelativeSize,                  24, false, GateNone,   0, TYPE_NULL,                   TYPE_VISUAL,               40021,    0,    0, 40022, 40023 },
    { MilCmdTranslateTransform3D,                   32, false, GateNone,   0, TYPE_NULL,                   TYPE_TRANSLATETRANSFORM3D, 40031,    0,    0, 40032, 40033 },
    { MilCmdRotateTransform3D,                      64, false, GateNone,   0, TYPE_NULL,                   TYPE_ROTATETRANSFORM3D,    40041,    0,    0, 40042, 40043 },
    { MilCmdTransform3DGroup,                       12, true,  GateNone,   0, TYPE_NULL,                   TYPE_TRANSFORM3DGROUP,     40051,    0,    0, 40052, 40053 },
    { MilCmdEffectGroup,                            24, false, GateNone,  20, TYPE_TRANSFORM3D,            TYPE_EFFECTGROUP,          40061, 40062,    0, 40063, 40064, TYPE_TRANSFORM },
    { MilCmdVisualSetEffect,                        12, false, GateNone,   0, TYPE_NULL,                   TYPE_VISUAL,               40071,     0,    0, 40073, 40074 },
    { MilCmdSharedSection,                          20, false, GateNone,   0, TYPE_NULL,                   TYPE_SHAREDSECTION,        40081,    0,    0, 40082, 40083 },
    { MilCmdPrimitiveGroupAddPrimitives,            20, false, GateNone,   8, TYPE_SHAREDSECTION,          TYPE_PRIMITIVEGROUP,       40091, 40092,    0, 40093, 40094 },
    { MilCmdPrimitiveGroupSetDirtyRect,             12, true,  GateNone,   0, TYPE_NULL,                   TYPE_PRIMITIVEGROUP,       40131,    0,    0, 40132, 40133 },
    { MilCmdPrimitiveGroupSetBoundsRect,            24, false, GateNone,   0, TYPE_NULL,                   TYPE_PRIMITIVEGROUP,       40141,    0,    0, 40142, 40143 },
    { MilCmdCompositionSurfaceBitmap,               20, false, GateNone,   0, TYPE_NULL,                   TYPE_COMPOSITIONSURFACEBITMAP, 40151, 0,   0, 40152, 40153 },
    { MilCmdPrimitiveGroupAddSurfaceResources,      12, true,  GateNone,   0, TYPE_NULL,                   TYPE_PRIMITIVEGROUP,       40161,    0,    0, 40162, 40163 },
    { MilCmdPrimitiveGroupClearSurfaceResources,     8, false, GateNone,   0, TYPE_NULL,                   TYPE_PRIMITIVEGROUP,       40171,    0,    0, 40172, 40173 },
    { MilCmdWindowNodeAttachDCompTarget,            20, false, GateNone,   0, TYPE_NULL,                   TYPE_WINDOWNODE,           40181,    0,    0, 40182, 40183 },
    { MilCmdWindowNodeDetachDCompTarget,            12, false, GateNone,   0, TYPE_NULL,                   TYPE_WINDOWNODE,           40191,    0,    0, 40192, 40193 },
    { MilCmdWindowNodeSetDCompTargetClip,           16, true,  GateNone,   0, TYPE_NULL,                   TYPE_WINDOWNODE,           40211,    0,    0, 40212, 40213 },
    { MilCmdAnimationAddBinding,                    16, false, GateNone,   0, TYPE_NULL,                   TYPE_BASEANIMATION,        40221,    0,    0, 40222, 40223 },
    { MilCmdAnimationRemoveBinding,                 16, false, GateNone,   0, TYPE_NULL,                   TYPE_BASEANIMATION,        40231,    0,    0, 40232, 40233 },
    { MilCmdAnimationSetBeginTime,                  16, false, GateNone,   0, TYPE_NULL,                   TYPE_ANIMATION,            40241,    0,    0, 40242, 40243 },
    { MilCmdAnimationSetPrimitives,                 20, false, GateNone,   8, TYPE_SHAREDSECTION,          TYPE_ANIMATION,            40251, 40252,    0, 40253, 40254 },
    { MilCmdAnimationSetHandoff,                    48, false, GateNone,  20, TYPE_ANIMATION,              TYPE_ANIMATION,            40261, 40262,    0, 40263, 40264 },
    { MilCmdAnimationSetPaused,                     12, false, GateNone,   0, TYPE_NULL,                   TYPE_ANIMATION,            40271,    0,    0, 40272, 40273 },
    { MilCmdAnimationSetSeek,                       24, false, GateNone,   0, TYPE_NULL,                   TYPE_ANIMATION,            40281,    0,    0, 40282, 40283 },
    { MilCmdAnimationSetInstance,                    8, false, GateNone,   0, TYPE_NULL,                   TYPE_ANIMATION,            40291,    0,    0, 40292, 40293 },
    { MilCmdManipulationTransformSetComponents,     56, false, GateNone,   0, TYPE_NULL,                   TYPE_MANIPULATIONTRANSFORM, 40311,   0,    0, 40312, 40313 },
    { MilCmdAnimationSetCallbackId,                 12, false, GateNone,   0, TYPE_NULL,                   TYPE_ANIMATION,            40321,    0,    0, 40322, 40323 },
    { MilCmdAnimationAddTimeEvents,                  8, true,  GateNone,   0, TYPE_NULL,                   TYPE_ANIMATION,            40331,    0,    0, 40332, 40333 },
    { MilCmdAnimationClearTimeEvents,                8, false, GateNone,   0, TYPE_NULL,                   TYPE_ANIMATION,            40341,    0,    0, 40342, 40343 },
    { MilCmdVisualSetModes,                         36, false, GateNone,   0, TYPE_NULL,                   TYPE_VISUAL,               41111,    0,    0, 41112, 41113 },
    { MilCmdVisualSetModesToDefault,                 8, false, GateNone,   0, TYPE_NULL,                   TYPE_VISUAL,               41121,    0,    0, 41122, 41123 },
    { MilCmdRectangleGeometrySetRadii,              40, false, GateNone,   0, TYPE_NULL,                   TYPE_RECTANGLEGEOMETRY,    41311,    0,    0, 41312, 41313 },
    { MilCmdFilterEffectSetInputs,                  16, true,  GateNone,   0, TYPE_NULL,                   TYPE_FILTEREFFECT,         41411,    0,    0, 41412, 41413 },
    { MilCmdGaussianBlurEffect,                     20, false, GateNone,   0, TYPE_NULL,                   TYPE_GAUSSIANBLUREFFECT,   41421,    0,    0, 41422, 41423 },
    { MilCmdColorMatrixEffect,                      96, false, GateNone,   0, TYPE_NULL,                   TYPE_COLORMATRIXEFFECT,    41431,    0,    0, 41432, 41433 },
    { MilCmdHueRotationEffect,                      12, false, GateNone,   0, TYPE_NULL,                   TYPE_HUEROTATIONEFFECT,    41441,    0,    0, 41442, 41443 },
    { MilCmdSaturationEffect,                       12, false, GateNone,   0, TYPE_NULL,                   TYPE_SATURATIONEFFECT,     41451,    0,    0, 41452, 41453 },
    { MilCmdVisualAttachToSharedVisual,             16, false, GateNone,   0, TYPE_NULL,                   TYPE_VISUAL,               41711,    0,    0, 41712, 41713 },
    { MilCmdVisualDetachFromSharedVisual,            8, false, GateNone,   0, TYPE_NULL,                   TYPE_VISUAL,               41721,    0,    0, 41722, 41723 },
    { MilCmdVisualSetTransformParent,               16, false, GateNone,   8, TYPE_VISUAL,                 TYPE_VISUAL,               41731, 41734,    0, 41732, 41733, TYPE_VISUALREFERENCECONTROLLER },
    { MilCmdScaleTransform3D,                       56, false, GateNone,   0, TYPE_NULL,                   TYPE_SCALETRANSFORM3D,     41742,    0,    0, 41743, 41744 },
    { MilCmdRotateTransform,                        32, false, GateNone,   0, TYPE_NULL,                   TYPE_ROTATETRANSFORM,      41782,    0,    0, 41783, 41784 },
    { MilCmdSkewTransform,                          40, false, GateNone,   0, TYPE_NULL,                   TYPE_SKEWTRANSFORM,        41792,    0,    0, 41793, 41794 },
    { MilCmdComponentTransform3D,                  184, false, GateNone,   0, TYPE_NULL,                   TYPE_COMPONENTTRANSFORM3D, 41802,    0,    0, 41803, 41804 },
    { MilCmdGeometrySetTransform,                   56, false, GateNone,   0, TYPE_NULL,                   TYPE_GEOMETRY,             41842,    0,    0, 41843, 41844 },
    { MilCmdGeometryGroup,                          16, true,  GateNone,   0, TYPE_NULL,                   TYPE_GEOMETRYGROUP,        41852,    0,    0, 41853, 41854 },
    { MilCmdVisualSetOpacity,                       12, false, GateNone,   0, TYPE_NULL,                   TYPE_VISUAL,               41862,    0,    0, 41863, 41864 },
    { MilCmdVisualSetOptions,                       16, false, GateNone,   0, TYPE_NULL,                   TYPE_VISUAL,               41872,    0,    0, 41873, 41874 },
    { MilCmdVisualSetHeatMapMode,                   28, false, GateNone,   0, TYPE_NULL,                   TYPE_VISUAL,               41882,    0,    0, 41883, 41884 },
    { MilCmdVisualSetRedrawRegionMode,              12, false, GateNone,   0, TYPE_NULL,                   TYPE_VISUAL,               41892,    0,    0, 41893, 41894 },
    { MilCmdPrimitiveColorSetValue,                 24, false, GateNone,   0, TYPE_NULL,                   TYPE_PRIMITIVECOLOR,       41932,    0,    0, 41933, 41934 },
    { MilCmdPrimitiveGroupAddColorResources,        12, true,  GateNone,   0, TYPE_NULL,                   TYPE_PRIMITIVEGROUP,       41942,    0,    0, 41943, 41944 },
    { MilCmdPrimitiveGroupClearColorResources,       8, false, GateNone,   0, TYPE_NULL,                   TYPE_PRIMITIVEGROUP,       41952,    0,    0, 41953, 41954 },
    { MilCmdPrimitiveColorStateUpdate,              24, false, GateNone,   0, TYPE_NULL,                   TYPE_PRIMITIVE,            41972,    0,    0, 41973, 41974 },
    { MilCmdPrimitiveSurfaceStateUpdate,           104, false, GateNone,   0, TYPE_NULL,                   TYPE_PRIMITIVE,            41982,    0,    0, 41983, 41984 },
    { MilCmdBrightnessEffect,                   24, false, GateNone,   0, TYPE_NULL,                   TYPE_BRIGHTNESSEFFECT,     42011,    0,    0, 42012, 42013 },
    { MilCmdShadowEffect,                       32, false, GateNone,   0, TYPE_NULL,                   TYPE_SHADOWEFFECT,         42021,    0,    0, 42022, 42023 },
    { MilCmdTurbulenceEffect,                   48, false, GateNone,   0, TYPE_NULL,                   TYPE_TURBULENCEEFFECT,     42031,    0,    0, 42032, 42033 },
    { MilCmdFloodEffect,                        24, false, GateNone,   0, TYPE_NULL,                   TYPE_FLOODEFFECT,          42041,    0,    0, 42042, 42043 },
    { MilCmdArithmeticCompositeEffect,          28, false, GateNone,   0, TYPE_NULL,                   TYPE_ARITHMETICCOMPOSITEEFFECT, 42051,    0,    0, 42052, 42053 },
    { MilCmdLinearTransferEffect,               60, false, GateNone,   0, TYPE_NULL,                   TYPE_LINEARTRANSFEREFFECT, 42061,    0,    0, 42062, 42063 },
    { MilCmdTableTransferEffect,                28, false, GateNone,   0, TYPE_NULL,                   TYPE_TABLETRANSFEREFFECT,  42071,    0,    0, 42072, 42073 },
    { MilCmdTableTransferEffectUpdateTable,     16, true , GateNone,   0, TYPE_NULL,                   TYPE_TABLETRANSFEREFFECT,  42081,    0,    0, 42082, 42083 },
    { MilCmdCompositeEffect,                    12, false, GateNone,   0, TYPE_NULL,                   TYPE_COMPOSITEEFFECT,      42091,    0,    0, 42092, 42093 },
    { MilCmdBlendEffect,                        12, false, GateNone,   0, TYPE_NULL,                   TYPE_BLENDEFFECT,          42101,    0,    0, 42102, 42103 },
    { MilCmdAffineTransform2DEffect,            44, false, GateNone,   0, TYPE_NULL,                   TYPE_AFFINETRANSFORM2DEFFECT, 42111,    0,    0, 42112, 42113 },
    { MilCmdMetaBitmapRenderTargetSetSlicer,    32, false, GateNone,   0, TYPE_NULL,                   TYPE_OFFSCREENRENDERTARGET, 42121,    0,    0, 42122, 42123 },
    { MilCmdWindowNodeSetCompositionSurface,    16, false, GateNone,   0, TYPE_NULL,                   TYPE_WINDOWNODE,           42131,    0,    0, 42132, 42133 },
    { MilCmdHwndBitmap,                         16, false, GateNone,   0, TYPE_NULL,                   TYPE_HWNDBITMAP,           43511,    0,    0, 43512, 43513 },
    { MilCmdScalarSetValue,                        12, false, GateNone,   0, TYPE_NULL,                   TYPE_SCALAR,               44051,    0,    0, 44052, 44053 },
    { MilCmdAnimationSetTrigger,                   12, false, GateNone,   0, TYPE_NULL,                   TYPE_ANIMATION,            44061,    0,    0, 44062, 44063 },
    { MilCmdAnimationTriggerTrigger,               16, false, GateNone,   0, TYPE_NULL,                   TYPE_ANIMATIONTRIGGER,     44071,    0,    0, 44072, 44073 },
    { MilCmdPropertyBagSetScalarProperty,          20, false, GateNone,   0, TYPE_NULL,                   TYPE_PROPERTYBAG,          44081,    0,    0, 44082, 44083 },
    { MilCmdPropertyBagSetVector2Property,         24, false, GateNone,   0, TYPE_NULL,                   TYPE_PROPERTYBAG,          44091,    0,    0, 44092, 44093 },
    { MilCmdPropertyBagSetVector3Property,         28, false, GateNone,   0, TYPE_NULL,                   TYPE_PROPERTYBAG,          44101,    0,    0, 44102, 44103 },
    { MilCmdPropertyBagSetVector4Property,         32, false, GateNone,   0, TYPE_NULL,                   TYPE_PROPERTYBAG,          44111,    0,    0, 44112, 44113 },
    { MilCmdPropertyBagSetMatrix3x2Property,       40, false, GateNone,   0, TYPE_NULL,                   TYPE_PROPERTYBAG,          44121,    0,    0, 44122, 44123 },
    { MilCmdPropertyBagSetMatrix4x4Property,       80, false, GateNone,   0, TYPE_NULL,                   TYPE_PROPERTYBAG,          44131,    0,    0, 44132, 44133 },
    { MilCmdCachedVisualImageSnapshot,              8, false, GateNone,   0, TYPE_NULL,                   TYPE_CACHEDVISUALIMAGE,    44134,    0,    0, 44135, 44136 },
    { MilCmdPartitionForceRender,                   4, false, GateNone,   0, TYPE_NULL,                   TYPE_NULL,                 44141,    0,    0,    0, 44142 },
    { MilCmdBaseExpressionSetTarget,                32, false, GateNone,   0, TYPE_NULL,                   TYPE_BASEEXPRESSION,       44151,    0,    0, 44152, 44153 },
    { MilCmdBaseExpressionSetBindingBroken,         12, false, GateNone,   0, TYPE_NULL,                   TYPE_BASEEXPRESSION,       44154,    0,    0, 44155, 44156 },
    { MilCmdExpressionSetNodesInfo,                 52, false, GateNone,   0, TYPE_NULL,                   TYPE_EXPRESSION,           44157,    0,    0, 44158, 44159 },
    { MilCmdKeyframeAnimationSetKeyframeData,       40, false, GateNone,   0, TYPE_NULL,                   TYPE_KEYFRAMEANIMATION,    44160,    0,    0, 44161, 44162 },
    { MilCmdKeyframeAnimationAddExpressionResources, 12, true,  GateNone,   0, TYPE_NULL,                   TYPE_KEYFRAMEANIMATION,    44163,    0,    0, 44164, 44165 },
    { MilCmdKeyframeAnimationUpdatePlaybackState,   24, false, GateNone,   0, TYPE_NULL,                   TYPE_KEYFRAMEANIMATION,    44166,    0,    0, 44167, 44168 },
    { MilCmdNotificationResourceSetCallbackId,      12, false, GateNone,   0, TYPE_NULL,                   TYPE_NOTIFICATIONRESOURCE, 44169,    0,    0, 44170, 44171 },
    { MilCmdVisualSetPropertyChangeMask,            12, false, GateNone,   0, TYPE_NULL,                   TYPE_VISUAL,               44172,    0,    0, 44173, 44174 },
    { MilCmdResourceSetScalarProperty,              16, false, GateNone,   0, TYPE_NULL,                   TYPE_NULL,                 44175,    0,    0, 44176, 44177 },
    { MilCmdResourceSetValueProperty,               80, false, GateNone,   0, TYPE_NULL,                   TYPE_NULL,                 44178,    0,    0, 44179, 44180 },
    { MilCmdGeometrySetTransformResource,           12, false, GateNone,   0, TYPE_NULL,                   TYPE_GEOMETRY,             44181,    0,    0, 44182, 44183 },
    { MilCmdEffectGroupSetTransform3D,              12, false, GateNone,   0, TYPE_NULL,                   TYPE_EFFECTGROUP,          44184,    0,    0, 44185, 44186 },
    { MilCmdEffectGroupSetFlags,                    12, false, GateNone,   0, TYPE_NULL,                   TYPE_EFFECTGROUP,          44187,    0,    0, 44188, 44189 },
    { MilCmdTransformGroupAppend,                   12, true,  GateNone,   0, TYPE_NULL,                   TYPE_TRANSFORMGROUP,       44190,    0,    0, 44191, 44192 },
    { MilCmdTransform3DGroupAppend,                 12, true,  GateNone,   0, TYPE_NULL,                   TYPE_TRANSFORM3DGROUP,     44193,    0,    0, 44194, 44195 },
    { MilCmdVisualSetVisible,                       12, false, GateNone,   0, TYPE_NULL,                   TYPE_VISUAL,               44196,    0,    0, 44197, 44198 },
    { MilCmdRectangleGeometrySetMode,               16, false, GateNone,   0, TYPE_NULL,                   TYPE_RECTANGLEGEOMETRY,    44199,    0,    0, 44200, 44201 },
    { MilCmdVisualReferenceController,              12, false, GateNone,   0, TYPE_NULL,                   TYPE_VISUALREFERENCECONTROLLER, 44205, 0, 0, 44206, 44207 },
    { MilCmdSpriteVisualSetBrush,                   12, false, GateNone,   0, TYPE_NULL,                   TYPE_VISUAL,               44208,    0,    0, 44209, 44210 },
    { MilCmdColorBrushSetColor,                     24, false, GateNone,   0, TYPE_NULL,                   TYPE_COLORBRUSH,           44211,    0,    0, 44212, 44213 },
    { MilCmdSurfaceBrushSetSurface,                 28, false, GateNone,   0, TYPE_NULL,                   TYPE_SURFACEBRUSH,         44214,    0,    0, 44215, 44216 },
    { MilCmdSurfaceBrushSetStretch,                 12, false, GateNone,   0, TYPE_NULL,                   TYPE_SURFACEBRUSH,         44217,    0,    0, 44218, 44219 },
    { MilCmdSurfaceBrushSetAlignment,               16, false, GateNone,   0, TYPE_NULL,                   TYPE_SURFACEBRUSH,         44220,    0,    0, 44221, 44222 },
    { MilCmdSurfaceBrushSetTransform,               12, false, GateNone,   0, TYPE_NULL,                   TYPE_SURFACEBRUSH,         44223,    0,    0, 44224, 44225 },
    { MilCmdSurfaceBrushSetInterpolation,           12, false, GateNone,   0, TYPE_NULL,                   TYPE_SURFACEBRUSH,         44226,    0,    0, 44227, 44228 },
    { MilCmdNineGridBrushSetSource,                 12, false, GateNone,   0, TYPE_NULL,                   TYPE_NINEGRIDBRUSH,        44229,    0,    0, 44230, 44231 },
    { MilCmdNineGridBrushSetInset,                  16, false, GateNone,   0, TYPE_NULL,                   TYPE_NINEGRIDBRUSH,        44232,    0,    0, 44233, 44234 },
    { MilCmdNineGridBrushSetHollow,                 12, false, GateNone,   0, TYPE_NULL,                   TYPE_NINEGRIDBRUSH,        44235,    0,    0, 44236, 44237 },
    { MilCmdMaskBrushSetSource,                     12, false, GateNone,   0, TYPE_NULL,                   TYPE_MASKBRUSH,            44238,    0,    0, 44239, 44240 },
    { MilCmdMaskBrushSetMask,                       12, false, GateNone,   0, TYPE_NULL,                   TYPE_MASKBRUSH,            44241,    0,    0, 44242, 44243 },
    { MilCmdEffectBrushSetInput,                    16, false, GateNone,   0, TYPE_NULL,                   TYPE_EFFECTBRUSH,          44244,    0,    0, 44245, 44246 },
    { MilCmdEffectBrushSetPropertySet,              12, false, GateNone,   0, TYPE_NULL,                   TYPE_EFFECTBRUSH,          44247,    0,    0, 44248, 44249 },
    { MilCmdRegionGeometrySetRects,                 12, true,  GateNone,   0, TYPE_NULL,                   TYPE_REGIONGEOMETRY,       44250,    0,    0, 44253, 44254 },
    { MilCmdBaseExpressionSetTarget19041,           40, false, GateNone,   0, TYPE_NULL,                   TYPE_BASEEXPRESSION,       44255,    0,    0, 44256, 44257 },
    { MilCmdExpressionSetReferenceInfo,             16, true,  GateNone,   0, TYPE_NULL,                   TYPE_EXPRESSION,           44258,    0,    0, 44259, 44260 },
    { MilCmdExpressionSetSources,                   16, true,  GateNone,   0, TYPE_NULL,                   TYPE_EXPRESSION,           44261,    0,    0, 44262, 44263 },
    { MilCmdExpressionSetNodesInfo19041,            44, false, GateNone,   0, TYPE_NULL,                   TYPE_EXPRESSION,           44264,    0,    0, 44265, 44266 },
    { MilCmdKeyframeAnimationSetKeyframeData19041,  52, false, GateNone,   0, TYPE_NULL,                   TYPE_KEYFRAMEANIMATION,    44267,    0,    0, 44268, 44269 },
    { MilCmdKeyframeAnimationSetPlaybackRate,       12, false, GateNone,   0, TYPE_NULL,                   TYPE_KEYFRAMEANIMATION,    44270,    0,    0, 44271, 44272 },
    { MilCmdKeyframeAnimationSetProgress,           12, false, GateNone,   0, TYPE_NULL,                   TYPE_KEYFRAMEANIMATION,    44273,    0,    0, 44274, 44275 },
    { MilCmdCompositionSetBackdropGlass,            52, false, GateNone,   0, TYPE_NULL,                   TYPE_NULL,                 44605,    0,    0,    0, 44607 },
    { MilCmdInteractionSetInputSink,                32, false, GateNone,   0, TYPE_NULL,                   TYPE_INTERACTION,          44610,    0,    0, 44611, 44612 },
    { MilCmdInteractionSetMouseConfiguration,       12, false, GateNone,   0, TYPE_NULL,                   TYPE_INTERACTION,          44613,    0,    0, 44614, 44615 },
    { MilCmdVisualSetInteraction,                   12, false, GateNone,   8, TYPE_INTERACTION,            TYPE_VISUAL,               44616, 44617,    0, 44618, 44619 },
    { MilCmdVisualSetWindowBackgroundTreatment,     12, false, GateNone,   0, TYPE_NULL,                   TYPE_VISUAL,               44620,    0,    0, 44621, 44622 },
    { MilCmdResourceSetUInt,                        16, false, GateNone,   0, TYPE_NULL,                   TYPE_NULL,                 44640,    0,    0, 44641, 44642 },
    { MilCmdResourceSetReference,                   16, false, GateNone,   0, TYPE_NULL,                   TYPE_NULL,                 44643,    0,    0, 44644, 44645 },
    { MilCmdResourceSetArray,                       20, true,  GateNone,   0, TYPE_NULL,                   TYPE_NULL,                 44646,    0,    0, 44647, 44648 },
    { MilCmdSurfaceBrushSetSnapToPixels,            12, false, GateNone,   0, TYPE_NULL,                   TYPE_SURFACEBRUSH,         44753,    0,    0, 44754, 44755 },
    { MilCmdEffectTemplate,                         20, false, GateNone,   0, TYPE_NULL,                   TYPE_EFFECTTEMPLATE,       44812,    0,    0, 44813, 44814 },
    { MilCmdEffectBrushSetTemplate,                 12, false, GateNone,   0, TYPE_NULL,                   TYPE_EFFECTBRUSH,          44815,    0,    0, 44816, 44817 },
    { MilCmdKeyframeAnimationSetPathData,           16, true,  GateNone,   0, TYPE_NULL,                   TYPE_KEYFRAMEANIMATION,    44860,    0,    0, 44861, 44862 },
    { MilCmdKeyframeAnimationSetProgressBehavior,   12, false, GateNone,   0, TYPE_NULL,                   TYPE_KEYFRAMEANIMATION,    44863,    0,    0, 44864, 44865 },
    { MilCmdKeyframeAnimationSetSeekState,          28, false, GateNone,   0, TYPE_NULL,                   TYPE_KEYFRAMEANIMATION,    44866,    0,    0, 44867, 44868 },
    { MilCmdNaturalAnimationSetBounceParameters,    16, false, GateNone,   0, TYPE_NULL,                   TYPE_NATURALANIMATION,     44895,    0,    0, 44896, 44897 },
    { MilCmdNaturalAnimationSetCommonParameters,    32, false, GateNone,   0, TYPE_NULL,                   TYPE_NATURALANIMATION,     44898,    0,    0, 44899, 44900 },
    { MilCmdNaturalAnimationSetSpringParameters,    16, false, GateNone,   0, TYPE_NULL,                   TYPE_NATURALANIMATION,     44901,    0,    0, 44902, 44903 },
    { MilCmdBaseExpressionAddInitialValueExpressions, 12, true, GateNone,  0, TYPE_NULL,                   TYPE_BASEEXPRESSION,       44914,    0,    0, 44915, 44916 },
    { MilCmdBaseExpressionSetInitialValueExpression, 8, false, GateNone,   0, TYPE_NULL,                   TYPE_BASEEXPRESSION,       44917,    0,    0, 44918, 44919 },
    { MilCmdInteractionTrackerSetRequestedPosition, 28, false, GateNone,   0, TYPE_NULL,                   TYPE_INTERACTIONTRACKER,   44944,    0,    0, 44945, 44946 },
    { MilCmdInteractionTrackerSetRequestedDeltaPosition, 28, false, GateNone,   0, TYPE_NULL,                   TYPE_INTERACTIONTRACKER,   44947,    0,    0, 44948, 44949 },
    { MilCmdInteractionTrackerSetRequestedScale,    24, false, GateNone,   0, TYPE_NULL,                   TYPE_INTERACTIONTRACKER,   44950,    0,    0, 44951, 44952 },
    { MilCmdInteractionTrackerSetPositionAnimation, 32, false, GateNone,   0, TYPE_NULL,                   TYPE_INTERACTIONTRACKER,   44953,    0,    0, 44954, 44955 },
    { MilCmdInteractionTrackerSetScaleAnimation,    32, false, GateNone,   0, TYPE_NULL,                   TYPE_INTERACTIONTRACKER,   44956,    0,    0, 44957, 44958 },
    { MilCmdInteractionTrackerApplyPositionImpulse, 20, false, GateNone,   0, TYPE_NULL,                   TYPE_INTERACTIONTRACKER,   44959,    0,    0, 44960, 44961 },
    { MilCmdInteractionTrackerApplyScaleImpulse,    24, false, GateNone,   0, TYPE_NULL,                   TYPE_INTERACTIONTRACKER,   44962,    0,    0, 44963, 44964 },
    { MilCmdInteractionTrackerApplyPositionShift,   12, true,  GateNone,   0, TYPE_NULL,                   TYPE_INTERACTIONTRACKER,   44965,    0,    0, 44966, 44967 },
    { MilCmdInteractionTrackerSetCallbackMask,      12, false, GateNone,   0, TYPE_NULL,                   TYPE_INTERACTIONTRACKER,   44968,    0,    0, 44969, 44970 },
    { MilCmdInteractionTrackerSetDecayRates,        20, false, GateNone,   0, TYPE_NULL,                   TYPE_INTERACTIONTRACKER,   44971,    0,    0, 44972, 44973 },
    { MilCmdInteractionTrackerSetInertiaModifiers,  20, true,  GateNone,   0, TYPE_NULL,                   TYPE_INTERACTIONTRACKER,   44974,    0,    0, 44975, 44976 },
    { MilCmdInteractionTrackerSetCenterPointX,      12, false, GateNone,   0, TYPE_NULL,                   TYPE_INTERACTIONTRACKER,   44977,    0,    0, 44978, 44979 },
    { MilCmdInteractionTrackerSetCenterPointY,      12, false, GateNone,   0, TYPE_NULL,                   TYPE_INTERACTIONTRACKER,   44980,    0,    0, 44981, 44982 },
    { MilCmdInteractionTrackerDwmStarted,           24, false, GateNone,   0, TYPE_NULL,                   TYPE_INTERACTIONTRACKER,   44983,    0,    0, 44984, 44985 },
    { MilCmdInteractionTrackerDwmRestartCompleted,   8, false, GateNone,   0, TYPE_NULL,                   TYPE_INTERACTIONTRACKER,   44986,    0,    0, 44987, 44988 },
    { MilCmdConditionalExpressionAddConditions,     12, true,  GateNone,   0, TYPE_NULL,                   TYPE_CONDITIONALEXPRESSION, 44989,    0,    0, 44990, 44991 },
    { MilCmdConditionalExpressionSetDefault,        12, false, GateNone,   0, TYPE_NULL,                   TYPE_CONDITIONALEXPRESSION, 44992,    0,    0, 44993, 44994 },
    { MilCmdConditionalExpressionSetSelection,      12, false, GateNone,   0, TYPE_NULL,                   TYPE_CONDITIONALEXPRESSION, 44995,    0,    0, 44996, 44997 },
    { MilCmdInteractionTrackerSetBinding,           16, false, GateNone,   0, TYPE_NULL,                   TYPE_INTERACTIONTRACKER,   45026,    0,    0, 45027, 45028 },
    { MilCmdInteractionSetProcess,                  12, false, GateNone,   0, TYPE_NULL,                   TYPE_INTERACTION,          45033,    0,    0, 45034, 45035 },
    { MilCmdInteractionSetPointerConfiguration,     20, false, GateNone,   0, TYPE_NULL,                   TYPE_INTERACTION,          45036,    0,    0, 45037, 45038 },
    { MilCmdInteractionSetRails,                    16, false, GateNone,   0, TYPE_NULL,                   TYPE_INTERACTION,          45039,    0,    0, 45040, 45041 },
    { MilCmdInteractionCapture,                     24, false, GateNone,   0, TYPE_NULL,                   TYPE_INTERACTION,          45042,    0,    0, 45043, 45044 },
    { MilCmdInteractionSourceSetModifiers,          28, false, GateNone,   0, TYPE_NULL,                   TYPE_INTERACTIONSOURCE,    45045,    0,    0, 45046, 45047 },
    { MilCmdInteractionSourceSetSettings,           32, false, GateNone,   0, TYPE_NULL,                   TYPE_INTERACTIONSOURCE,    45048,    0,    0, 45049, 45050 },
    { MilCmdInteractionTrackerSetSources,           12, true,  GateNone,   0, TYPE_NULL,                   TYPE_INTERACTIONTRACKER,   45051,    0,    0, 45052, 45053 },
    { MilCmdInteractionSetHoverSource,              12, false, GateNone,   0, TYPE_NULL,                   TYPE_INTERACTION,          45066,    0,    0, 45067, 45068 },
    };

    const MilDispatchEntry *FindDispatchEntry(UINT opcode)
    {
        UINT lo = 0;
        UINT hi = ARRAYSIZE(c_rgDispatch);
        while (lo < hi)
        {
            UINT mid = (lo + hi) / 2;
            if (static_cast<UINT>(c_rgDispatch[mid].opcode) < opcode)
                lo = mid + 1;
            else
                hi = mid;
        }
        return lo < ARRAYSIZE(c_rgDispatch) && static_cast<UINT>(c_rgDispatch[lo].opcode) == opcode ? &c_rgDispatch[lo]
                                                                                                    : nullptr;
    }

    // Calls a resource's handler with the command cast to the handler's own command type.
    template <typename C, typename R, typename T, typename Cmd>
    HRESULT Invoke(R *pResource, HRESULT (C::*pfn)(T *, const Cmd *), CMilSlaveHandleTable *pTable, const void *pv)
    {
        return (static_cast<C *>(pResource)->*pfn)(pTable, static_cast<const Cmd *>(pv));
    }

    template <typename C, typename R, typename T, typename Cmd>
    HRESULT InvokeData(R *pResource, HRESULT (C::*pfn)(T *, const Cmd *, const void *, UINT),
                       CMilSlaveHandleTable *pTable, const void *pv, const void *pvData, UINT cbData)
    {
        return (static_cast<C *>(pResource)->*pfn)(pTable, static_cast<const Cmd *>(pv), pvData, cbData);
    }
}

// 0x7FF4E0DAA88 CComposition::ProcessCommandBatch
// Runs the commands of a batch in order. The first failure stops the batch: it is traced at its line, reported with
// MilUnexpectedError (except out-of-memory) and returned. The batch is freed either way.
HRESULT CComposition::ProcessCommandBatch(CMilCommandBatch *pBatch)
{
    HRESULT hr;
    UINT line = 0;
    IMilServerChannel *pChannel = pBatch->GetChannelPtr();
    CMilSlaveHandleTable *pTable = pChannel->GetChannelTable();
    pTable->SetComposition(this);
    if (pTable->m_fHasExpressions)
        m_expressionManager.SetChanged();
    ETW_EVENT(Template_x, EVTDESC_MILEVENT_MEDIA_UCE_PROCESSQUEUEEVENT, pBatch->GetWrittenByteCount());

    if (s_pfnBatchObserver)
        s_pfnBatchObserver(this, pBatch);

    pBatch->LinkCurrentBlock();
    {
        CMilDataBlockReader reader(pBatch->GetBlockList());
        UINT opcode = 0;
        void *pvCommand = nullptr;
        UINT cbCommand = 0;

        hr = reader.GetFirstItemSafe(&opcode, &pvCommand, &cbCommand);
        if (FAILED(hr))
        {
            line = 362;
        }
        else
        {
            while (hr != S_FALSE)
            {
                hr = DispatchCommand(pChannel, pTable, opcode, pvCommand, cbCommand, &line);
                if (FAILED(hr))
                    break;
                hr = reader.GetNextItemSafe(&opcode, &pvCommand, &cbCommand);
                if (FAILED(hr))
                {
                    line = 473;
                    break;
                }
            }
            if (hr == S_FALSE)
                hr = S_OK;
        }
    }

    if (FAILED(hr))
    {
        DoStackCapture(hr, line);
        if (!IsOOM(hr))
            MilUnexpectedError(hr, L"batch processing error");
    }
    pBatch->SetChannelPtr(nullptr);
    FreeBatch(pBatch);
    return hr;
}

// One command of ProcessCommandBatch: the checks of its table entry, then its handler. On failure *pLine is the
// original's line of the check (the caller traces it).
HRESULT CComposition::DispatchCommand(IMilServerChannel *pChannel, CMilSlaveHandleTable *pTable, UINT opcode,
                                      const void *pvCommand, UINT cbCommand, UINT *pLine)
{
    const MilDispatchEntry *pEntry = FindDispatchEntry(opcode);
    if (!pEntry)
    {
        *pLine = c_lineUnknownOpcode;
        return UCEERR_MALFORMEDPACKET;
    }

    if (pEntry->fVariable ? cbCommand < pEntry->cbCommand : cbCommand != pEntry->cbCommand)
    {
        *pLine = pEntry->lineSize;
        return UCEERR_MALFORMEDPACKET;
    }

    const UINT *pdw = static_cast<const UINT *>(pvCommand);
    if (pEntry->optOffset)
    {
        UINT hOpt = pdw[pEntry->optOffset / 4];
        if (hOpt && !pTable->GetResource(hOpt, pEntry->optType) &&
            !(pEntry->optType2 != TYPE_NULL && pTable->GetResource(hOpt, pEntry->optType2)))     // PORT10: optType2
        {
            *pLine = pEntry->lineOpt;
            return UCEERR_MALFORMEDPACKET;
        }
    }

    switch (pEntry->gate)
    {
    case GateDeny2:
        if (static_cast<int>(m_marshalType) > 2)
        {
            *pLine = pEntry->lineGate;
            return UCEERR_COMMANDTRANSPORTDENIED;
        }
        break;
    case GateDeny3:
        if (static_cast<int>(m_marshalType) > 3)
        {
            *pLine = pEntry->lineGate;
            return UCEERR_COMMANDTRANSPORTDENIED;
        }
        break;
    case GateSkip2:
        if (static_cast<int>(m_marshalType) > 2)
            return S_OK;
        break;
    default:
        break;
    }

    CMilSlaveResource *pResource = nullptr;
    if (pEntry->handleType != TYPE_NULL)
    {
        pResource = pTable->GetResource(pdw[1], pEntry->handleType);
        if (!pResource)
        {
            *pLine = pEntry->lineHandle;
            return UCEERR_MALFORMEDPACKET;
        }
    }

    const void *pvData = static_cast<const BYTE *>(pvCommand) + pEntry->cbCommand;
    UINT cbData = cbCommand - pEntry->cbCommand;
    HRESULT hr = CallHandler(pChannel, pTable, opcode, pResource, pvCommand, pvData, cbData);
    if (FAILED(hr))
        *pLine = pEntry->lineHandler;
    return hr;
}

// PORT10: OpenDWM (CComposition.h): one command the DirectComposition decoder made, with the checks of its table entry.
HRESULT CComposition::ProcessDecodedCommand(IMilServerChannel *pChannel, const void *pvCommand, UINT cbCommand,
                                            UINT *pLine)
{
    CMilSlaveHandleTable *pTable = pChannel->GetChannelTable();
    pTable->SetComposition(this);
    m_expressionManager.SetChanged();
    *pLine = 0;
    return DispatchCommand(pChannel, pTable, *static_cast<const UINT *>(pvCommand), pvCommand, cbCommand, pLine);
}

// The dispatcher's checks, in opcode order (for the tests).
const MilDispatchEntry *CComposition::GetDispatchTable(UINT *pcEntries)
{
    *pcEntries = ARRAYSIZE(c_rgDispatch);
    return c_rgDispatch;
}

// The handler of each opcode (the resource has been checked against the entry's type).
HRESULT CComposition::CallHandler(IMilServerChannel *pChannel, CMilSlaveHandleTable *pTable, UINT opcode,
                                  CMilSlaveResource *pResource, const void *pv, const void *pvData, UINT cbData)
{
    CMilSlaveResource *r = pResource;
    CMilSlaveHandleTable *t = pTable;

    switch (opcode)
    {
    // Transport, partition and channel commands.
    case MilCmdTransportSyncFlush:
        return Transport_SyncFlush(pChannel, t, static_cast<const MILCMD_TRANSPORT_SYNCFLUSH *>(pv));
    case MilCmdTransportDestroyResourcesOnChannel:
        return Transport_DestroyResourcesOnChannel(pChannel, t,
                                                   static_cast<const MILCMD_TRANSPORT_DESTROYRESOURCESONCHANNEL *>(pv));
    case MilCmdTransportRoundTripRequest:
        return Transport_RoundTripRequest(pChannel, t, static_cast<const MILCMD_TRANSPORT_ROUNDTRIPREQUEST *>(pv));
    case MilCmdTransportAsyncFlush:
        return Transport_AsyncFlush(pChannel, t, static_cast<const MILCMD_TRANSPORT_ASYNCFLUSH *>(pv));
    case MilCmdPartitionRegisterForNotifications:
        return Partition_RegisterForNotifications(pChannel, t,
                                                  static_cast<const MILCMD_PARTITION_REGISTERFORNOTIFICATIONS *>(pv));
    case MilCmdPartitionSetCurrentMmTask:
        return Partition_SetCurrentMmTask(pChannel, t, static_cast<const MILCMD_PARTITION_SETCURRENTMMTASK *>(pv));
    case MilCmdPartitionSetMemoryPriority:
        return Partition_SetMemoryPriority(pChannel, t, static_cast<const MILCMD_PARTITION_SETMEMORYPRIORITY *>(pv));
    case MilCmdPartitionSetTuningScheme:
        return Partition_SetTuningScheme(pChannel, t, static_cast<const MILCMD_PARTITION_SETTUNINGSCHEME *>(pv));
    case MilCmdPartitionForceRender:
        return Partition_ForceRender(pChannel, t, static_cast<const MILCMD_PARTITION_FORCERENDER *>(pv));
    case MilCmdCompositionSetBackdropGlass:
        return Composition_SetBackdropGlass(pChannel, t, static_cast<const MILCMD_COMPOSITION_SETBACKDROPGLASS *>(pv));
    case MilCmdChannelRequestTier:
        return Channel_RequestTier(pChannel, t, static_cast<const MILCMD_CHANNEL_REQUESTTIER *>(pv));
    case MilCmdChannelCreateResource:
        return Channel_CreateResource(pChannel, t, static_cast<const MILCMD_CHANNEL_CREATERESOURCE *>(pv));
    case MilCmdChannelDeleteResource:
        return Channel_DeleteResource(pChannel, t, static_cast<const MILCMD_CHANNEL_DELETERESOURCE *>(pv));
    case MilCmdChannelDuplicateHandle:
        return Channel_DuplicateHandle(pChannel, t, static_cast<const MILCMD_CHANNEL_DUPLICATEHANDLE *>(pv));
    case MilCmdHwndTargetCreate:
        return HwndTarget_Create(pChannel, t, static_cast<const MILCMD_HWNDTARGET_CREATE *>(pv));
    case MilCmdTargetCaptureBits:
        return Target_CaptureBits(pChannel, t, static_cast<const MILCMD_TARGET_CAPTUREBITS *>(pv));
    case MilCmdMetaBitmapRenderTargetCaptureBits:
        return MetaBitmapRenderTarget_CaptureBits(pChannel, t,
                                                  static_cast<const MILCMD_METABITMAPRENDERTARGET_CAPTUREBITS *>(pv));
    case MilCmdMetaBitmapRenderTargetCreate:
        return MetaBitmapRenderTarget_Create(pChannel, t, static_cast<const MILCMD_METABITMAPRENDERTARGET_CREATE *>(pv));
    case MilCmdPartitionVariablePayload:
        return Partition_VariablePayload(pChannel, t, static_cast<const MILCMD_PARTITION_VARIABLEPAYLOAD *>(pv));
    case MilCmdGlyphRunCreate:
        return GlyphRun_Create(pChannel, t, static_cast<const MILCMD_GLYPHRUN_CREATE *>(pv), pvData, cbData);
    case MilCmdSpriteNotifyDirty:
        return Sprite_NotifyDirty(pChannel, t, static_cast<const MILCMD_SPRITE_NOTIFYDIRTY *>(pv));

    // Bitmaps.
    case MilCmdBitmapSource:
        return Invoke(r, &CMilSlaveBitmap::ProcessSource, t, pv);
    case MilCmdBitmapPixels:
        return InvokeData(r, &CMilSlaveBitmap::ProcessPixels, t, pv, pvData, cbData);
    case MilCmdBitmapCompressedPixels:
        return InvokeData(r, &CMilSlaveBitmap::ProcessCompressedPixels, t, pv, pvData, cbData);
    case MilCmdBitmapCompressedSource:
        return Invoke(r, &CMilSlaveBitmap::ProcessCompressedSource, t, pv);
    case MilCmdBitmapSection:
        return Invoke(r, &CMilSlaveBitmap::ProcessSection, t, pv);      // vtable +0x80

    // Value resources.
    case MilCmdDoubleResource:
        return Invoke(r, &CMilSlaveDouble::ProcessUpdate, t, pv);
    case MilCmdColorResource:
        return Invoke(r, &CMilSlaveColor::ProcessUpdate, t, pv);
    case MilCmdPointResource:
        return Invoke(r, &CMilSlavePoint::ProcessUpdate, t, pv);
    case MilCmdRectResource:
        return Invoke(r, &CMilSlaveRect::ProcessUpdate, t, pv);
    case MilCmdSizeResource:
        return Invoke(r, &CMilSlaveSize::ProcessUpdate, t, pv);
    case MilCmdMatrixResource:
        return Invoke(r, &CMilSlaveMatrix::ProcessUpdate, t, pv);
    case MilCmdColorTransformResource:
        return Invoke(r, &CMilSlaveColorTransform::ProcessUpdate, t, pv);

    case MilCmdRenderData:
        return InvokeData(r, &CMilSlaveRenderData::ProcessUpdate, t, pv, pvData, cbData);
    case MilCmdTileBrushSetSourceModifications:
        return Invoke(r, &CMilTileBrushDuce::ProcessSetSourceModifications, t, pv);
    case MilCmdTargetSetFlags:
        return CRenderTarget::ProcessSetFlags(t, static_cast<const MILCMD_TARGET_SETFLAGS *>(pv));

    // Visuals (+0x48..+0x68 through the vtable).
    case MilCmdVisualSetOffset:
        return Invoke(r, &CMilVisual::ProcessSetOffset, t, pv);
    case MilCmdVisualSetTransform:
        return Invoke(r, &CMilVisual::ProcessSetTransform, t, pv);
    case MilCmdVisualSetClip:
        return Invoke(r, &CMilVisual::ProcessSetClip, t, pv);
    case MilCmdVisualSetAlpha:
        return Invoke(r, &CMilVisual::ProcessSetAlpha, t, pv);
    case MilCmdVisualSetRenderOptions:
        return Invoke(r, &CMilVisual::ProcessSetRenderOptions, t, pv);
    case MilCmdVisualSetContent:
        return Invoke(r, &CMilVisual::ProcessSetContent, t, pv);
    case MilCmdVisualRemoveAllChildren:
        return Invoke(r, &CMilVisual::ProcessRemoveAllChildren, t, pv);
    case MilCmdVisualRemoveChild:
        return Invoke(r, &CMilVisual::ProcessRemoveChild, t, pv);
    case MilCmdVisualInsertChildAt:
        return Invoke(r, &CMilVisual::ProcessInsertChildAt, t, pv);
    case MilCmdVisualSetColorTransform:
        return Invoke(r, &CMilVisual::ProcessSetColorTransform, t, pv);
    case MilCmdVisualAddRenderParameter:
        return Invoke(r, &CMilVisual::ProcessAddRenderParameter, t, pv);
    case MilCmdVisualRemoveRenderParameter:
        return Invoke(r, &CMilVisual::ProcessRemoveRenderParameter, t, pv);
    case MilCmdVisualSetContextualizedOpacity:
        return Invoke(r, &CMilVisual::ProcessSetContextualizedOpacity, t, pv);
    case MilCmdVisualSetColorTransformRoot:
        return Invoke(r, &CMilVisual::ProcessSetColorTransformRoot, t, pv);
    case MilCmdVisualSetRenderForCapture:
        return Invoke(r, &CMilVisual::ProcessSetRenderForCapture, t, pv);

    // Window nodes.
    case MilCmdWindowNodeCreate:
        return Invoke(r, &CWindowNode::ProcessCreate, t, pv);
    case MilCmdWindowNodeDetach:
        return Invoke(r, &CWindowNode::ProcessDetach, t, pv);
    case MilCmdWindowNodeFlushDxUpdates:
        return Invoke(r, &CWindowNode::ProcessFlushDxUpdates, t, pv);
    case MilCmdWindowNodeSetBounds:
        return Invoke(r, &CWindowNode::ProcessSetBounds, t, pv);
    case MilCmdWindowNodeAddDirtyRegion:
        return InvokeData(r, &CWindowNode::ProcessAddDirtyRegion, t, pv, pvData, cbData);
    case MilCmdWindowNodeUpdateSpriteHandle:
        return Invoke(r, &CWindowNode::ProcessUpdateSpriteHandle, t, pv);
    case MilCmdWindowNodeNotifyDxUpdate:
        return Invoke(r, &CWindowNode::ProcessNotifyDxUpdate, t, pv);
    case MilCmdWindowNodeSetSpriteImage:
        return Invoke(r, &CWindowNode::ProcessSetSpriteImage, t, pv);
    case MilCmdWindowNodeSetDxImage:
        return Invoke(r, &CWindowNode::ProcessSetDxImage, t, pv);
    case MilCmdWindowNodeSetLogicalSurfaceImage:
        return Invoke(r, &CWindowNode::ProcessSetLogicalSurfaceImage, t, pv);
    case MilCmdWindowNodeSetSpriteClip:
        return Invoke(r, &CWindowNode::ProcessSetSpriteClip, t, pv);
    case MilCmdWindowNodeSetDxClip:
        return Invoke(r, &CWindowNode::ProcessSetDxClip, t, pv);
    case MilCmdWindowNodeSetSourceModifications:
        return Invoke(r, &CWindowNode::ProcessSetSourceModifications, t, pv);
    case MilCmdWindowNodeSetAlphaMargins:
        return Invoke(r, &CWindowNode::ProcessSetAlphaMargins, t, pv);
    case MilCmdWindowNodeSetComposeOnce:
        return Invoke(r, &CWindowNode::ProcessSetComposeOnce, t, pv);
    case MilCmdWindowNodeCopyCompositorOwnedResources:
        return Invoke(r, &CWindowNode::ProcessCopyCompositorOwnedResources, t, pv);
    case MilCmdWindowNodeSetMaximizedClipMargins:
        return Invoke(r, &CWindowNode::ProcessSetMaximizedClipMargins, t, pv);
    case MilCmdWindowNodeNotifyVisRgnUpdate:
        return Invoke(r, &CWindowNode::ProcessNotifyVisRgnUpdate, t, pv);
    case MilCmdWindowNodeSetDxAlpha:
        return Invoke(r, &CWindowNode::ProcessSetDxAlpha, t, pv);
    case MilCmdWindowNodeSetDxFlipModelSurface:
        return Invoke(r, &CWindowNode::ProcessSetDxFlipModelSurface, t, pv);
    case MilCmdWindowNodeProtectContent:
        return Invoke(r, &CWindowNode::ProcessProtectContent, t, pv);
    case MilCmdWindowNodeNotifyDxImmediateUpdate:
        return Invoke(r, &CWindowNode::ProcessNotifyDxImmediateUpdate, t, pv);

    case MilCmdVisualGroup:
        return InvokeData(r, &CMilVisualGroupDuce::ProcessUpdate, t, pv, pvData, cbData);

    // Render targets (+0x60..+0x80 through the vtable).
    case MilCmdTargetUpdateWindowSettings:
        return Invoke(r, &CRenderTarget::ProcessUpdateWindowSettings, t, pv);
    case MilCmdHwndTargetRecreateDisplaySet:
        return Invoke(r, &CSlaveHWndRenderTarget::ProcessRecreateDisplaySet, t, pv);
    case MilCmdTargetSetRoot:
        return Invoke(r, &CRenderTarget::ProcessSetRoot, t, pv);
    case MilCmdTargetSetClearColor:
        return Invoke(r, &CRenderTarget::ProcessSetClearColor, t, pv);
    case MilCmdTargetInvalidate:
        return InvokeData(r, &CRenderTarget::ProcessInvalidate, t, pv, pvData, cbData);
    case MilCmdTargetOp72:
        return Invoke(r, &CRenderTarget::ProcessOp72, t, pv);
    case MilCmdMetaBitmapRenderTargetSetTransform:
        return Invoke(r, &CSlaveOffScreenRenderTarget::ProcessSetTransform, t, pv);
    case MilCmdMetaBitmapRenderTargetSetColorTransform:
        return Invoke(r, &CSlaveOffScreenRenderTarget::ProcessSetColorTransform, t, pv);
    case MilCmdMetaBitmapRenderTarget:
        return Invoke(r, &CSlaveOffScreenRenderTarget::ProcessUpdate, t, pv);
    case MilCmdMetaBitmapRenderTargetSetFilterList:
        return Invoke(r, &CSlaveOffScreenRenderTarget::ProcessSetFilterList, t, pv);
    case MilCmdMetaBitmapRenderTargetSetSlicer:     // PORT10: OpenDWM's (docs/magnifier-plan.md §8)
        return Invoke(r, &CSlaveOffScreenRenderTarget::ProcessSetSlicer, t, pv);

    // Glyphs.
    case MilCmdGlyphCacheOp81:
        return S_OK;    // the folded `return S_OK` (0x7FF4E0B44A8)
    case MilCmdGlyphCacheAddBitmaps:
        return InvokeData(r, &CMilSlaveGlyphCache::ProcessAddBitmaps, t, pv, pvData, cbData);
    case MilCmdGlyphCacheRemoveBitmaps:
        return InvokeData(r, &CMilSlaveGlyphCache::ProcessRemoveBitmaps, t, pv, pvData, cbData);
    case MilCmdGlyphRunAddRealization:
        return Invoke(r, &CGlyphRunResource::ProcessAddRealization, t, pv);
    case MilCmdGlyphRunRemoveRealization:
        return Invoke(r, &CGlyphRunResource::ProcessRemoveRealization, t, pv);

    // GDI sprite bitmaps (+0x88..+0xA8 through the vtable), flip chains and DX flip-model surfaces.
    case MilCmdGdiSpriteBitmap:
        return Invoke(r, &CMilGdiSpriteBitmap::ProcessUpdate, t, pv);
    case MilCmdGdiSpriteBitmapUpdateMargins:
        return Invoke(r, &CMilGdiSpriteBitmap::ProcessUpdateMargins, t, pv);
    case MilCmdGdiSpriteBitmapUpdateSurface:
        return Invoke(r, &CMilGdiSpriteBitmap::ProcessUpdateSurface, t, pv);
    case MilCmdGdiSpriteBitmapUnmapSection:
        return Invoke(r, &CMilGdiSpriteBitmap::ProcessUnmapSection, t, pv);
    case MilCmdGdiSpriteBitmapNotifyDirty:
        return Invoke(r, &CMilGdiSpriteBitmap::ProcessNotifyDirty, t, pv);
    case MilCmdFlipChainCreate:
        return Invoke(r, &CFlipChain::ProcessCreate, t, pv);
    case MilCmdFlipChainInitializeSharedDataObjects:
        return Invoke(r, &CFlipChain::ProcessInitializeSharedDataObjects, t, pv);
    case MilCmdFlipChainRequestSharedHandle:
        return Invoke(r, &CFlipChain::ProcessRequestSharedHandle, t, pv);
    case MilCmdFlipChainUpdateMargins:
        return Invoke(r, &CFlipChain::ProcessUpdateMargins, t, pv);
    case MilCmdFlipChainSetPresentParameters:
        return Invoke(r, &CFlipChain::ProcessSetPresentParameters, t, pv);
    case MilCmdFlipChainGetCompositionTimingInfo:
        return Invoke(r, &CFlipChain::ProcessGetCompositionTimingInfo, t, pv);
    case MilCmdFlipChainModifyFrameDuration:
        return Invoke(r, &CFlipChain::ProcessModifyFrameDuration, t, pv);
    case MilCmdFlipChainResetSourceFrameCounters:
        return Invoke(r, &CFlipChain::ProcessResetSourceFrameCounters, t, pv);
    case MilCmdDxFlipModelSurface:
        return Invoke(r, &CDxFlipModelSurface::ProcessUpdate, t, pv);

    case MilCmdMeshGeometry2DSetConstantOpacity:
        return Invoke(r, &CMilMeshGeometry2DDuce::ProcessSetConstantOpacity, t, pv);
    case MilCmdCachedVisualImageFreeze:
        return Invoke(r, &CMilCachedVisualImageDuce::ProcessFreeze, t, pv);
    case MilCmdCachedVisualImageSnapshot:      // PORT10: OpenDWM's
        return Invoke(r, &CMilCachedVisualImageDuce::ProcessSnapshot, t, pv);

    // 3D.
    case MilCmdScene3D:
        return Invoke(r, &CMilScene3DDuce::ProcessUpdate, t, pv);
    case MilCmdMatrixCamera:
        return Invoke(r, &CMilMatrixCameraDuce::ProcessUpdate, t, pv);
    case MilCmdModel3DGroup:
        return InvokeData(r, &CMilModel3DGroupDuce::ProcessUpdate, t, pv, pvData, cbData);
    case MilCmdAmbientLight:
        return Invoke(r, &CMilAmbientLightDuce::ProcessUpdate, t, pv);
    case MilCmdGeometryModel3D:
        return Invoke(r, &CMilGeometryModel3DDuce::ProcessUpdate, t, pv);
    case MilCmdMeshGeometry3D:
        return InvokeData(r, &CMilMeshGeometry3DDuce::ProcessUpdate, t, pv, pvData, cbData);
    case MilCmdMatrixTransform3D:
        return Invoke(r, &CMilMatrixTransform3DDuce::ProcessUpdate, t, pv);

    // 2D meshes, cached visual images, transforms, geometries, brushes.
    case MilCmdMeshGeometry2D:
        return InvokeData(r, &CMilMeshGeometry2DDuce::ProcessUpdate, t, pv, pvData, cbData);
    case MilCmdGeometry2DGroup:
        return InvokeData(r, &CMilGeometry2DGroupDuce::ProcessUpdate, t, pv, pvData, cbData);
    case MilCmdCachedVisualImage:
        return Invoke(r, &CMilCachedVisualImageDuce::ProcessUpdate, t, pv);
    case MilCmdTransformGroup:
        return InvokeData(r, &CMilTransformGroupDuce::ProcessUpdate, t, pv, pvData, cbData);
    case MilCmdTranslateTransform:
        return Invoke(r, &CMilTranslateTransformDuce::ProcessUpdate, t, pv);
    case MilCmdScaleTransform:
        return Invoke(r, &CMilScaleTransformDuce::ProcessUpdate, t, pv);
    case MilCmdMatrixTransform:
        return Invoke(r, &CMilMatrixTransformDuce::ProcessUpdate, t, pv);
    case MilCmdRectangleGeometry:
        return Invoke(r, &CMilRectangleGeometryDuce::ProcessUpdate, t, pv);
    case MilCmdCombinedGeometry:
        return Invoke(r, &CMilCombinedGeometryDuce::ProcessUpdate, t, pv);
    case MilCmdPathGeometry:
        return InvokeData(r, &CMilPathGeometryDuce::ProcessUpdate, t, pv, pvData, cbData);
    case MilCmdSolidColorBrush:
        return Invoke(r, &CMilSolidColorBrushDuce::ProcessUpdate, t, pv);
    case MilCmdLinearGradientBrush:
        return InvokeData(r, &CMilLinearGradientBrushDuce::ProcessUpdate, t, pv, pvData, cbData);
    case MilCmdImageBrush:
        return Invoke(r, &CMilImageBrushDuce::ProcessUpdate, t, pv);

    // OpenDWM's own.
    case MilCmdVisualSetSize:
        return Invoke(r, &CMilVisual::ProcessSetSize, t, pv);
    case MilCmdVisualSetRelativeOffset:
        return Invoke(r, &CMilVisual::ProcessSetRelativeOffset, t, pv);
    case MilCmdVisualSetRelativeSize:
        return Invoke(r, &CMilVisual::ProcessSetRelativeSize, t, pv);
    case MilCmdTranslateTransform3D:
        return Invoke(r, &CMilTranslateTransform3DDuce::ProcessUpdate, t, pv);
    case MilCmdRotateTransform3D:
        return Invoke(r, &CMilRotateTransform3DDuce::ProcessUpdate, t, pv);
    case MilCmdTransform3DGroup:
        return InvokeData(r, &CMilTransform3DGroupDuce::ProcessUpdate, t, pv, pvData, cbData);
    case MilCmdEffectGroup:
        return Invoke(r, &CMilEffectGroupDuce::ProcessUpdate, t, pv);
    case MilCmdVisualSetEffect:
        return Invoke(r, &CMilVisual::ProcessSetEffect, t, pv);
    case MilCmdSharedSection:
        return Invoke(r, &CMilSharedSectionDuce::ProcessUpdate, t, pv);
    case MilCmdPrimitiveGroupAddPrimitives:
        return Invoke(r, &CMilPrimitiveGroupDuce::ProcessAddPrimitives, t, pv);
    case MilCmdPrimitiveGroupSetDirtyRect:
        return InvokeData(r, &CMilPrimitiveGroupDuce::ProcessSetDirtyRect, t, pv, pvData, cbData);
    case MilCmdPrimitiveGroupSetBoundsRect:
        return Invoke(r, &CMilPrimitiveGroupDuce::ProcessSetBoundsRect, t, pv);
    case MilCmdCompositionSurfaceBitmap:
        return Invoke(r, &CMilCompositionSurfaceBitmapDuce::ProcessUpdate, t, pv);
    case MilCmdHwndBitmap:
        return Invoke(r, &CMilHwndBitmapDuce::ProcessUpdate, t, pv);
    case MilCmdPrimitiveGroupAddSurfaceResources:
        return InvokeData(r, &CMilPrimitiveGroupDuce::ProcessAddSurfaceResources, t, pv, pvData, cbData);
    case MilCmdPrimitiveGroupClearSurfaceResources:
        return Invoke(r, &CMilPrimitiveGroupDuce::ProcessClearSurfaceResources, t, pv);
    case MilCmdWindowNodeAttachDCompTarget:
        return Invoke(r, &CWindowNode::ProcessAttachDCompTarget, t, pv);
    case MilCmdWindowNodeDetachDCompTarget:
        return Invoke(r, &CWindowNode::ProcessDetachDCompTarget, t, pv);
    case MilCmdWindowNodeSetDCompTargetClip:
        return InvokeData(r, &CWindowNode::ProcessSetDCompTargetClip, t, pv, pvData, cbData);
    case MilCmdWindowNodeSetCompositionSurface:     // PORT10: OpenDWM's FlipEx content (docs/win10-plan.md §4)
        return Invoke(r, &CWindowNode::ProcessSetCompositionSurface, t, pv);
    case MilCmdAnimationAddBinding:
        return Invoke(r, &CMilBaseAnimationDuce::ProcessAddBinding, t, pv);
    case MilCmdAnimationRemoveBinding:
        return Invoke(r, &CMilBaseAnimationDuce::ProcessRemoveBinding, t, pv);
    case MilCmdAnimationSetBeginTime:
        return Invoke(r, &CMilAnimationDuce::ProcessSetBeginTime, t, pv);
    case MilCmdAnimationSetPrimitives:
        return Invoke(r, &CMilAnimationDuce::ProcessSetPrimitives, t, pv);
    case MilCmdAnimationSetHandoff:
        return Invoke(r, &CMilAnimationDuce::ProcessSetHandoff, t, pv);
    case MilCmdAnimationSetPaused:
        return Invoke(r, &CMilAnimationDuce::ProcessSetPaused, t, pv);
    case MilCmdAnimationSetSeek:
        return Invoke(r, &CMilAnimationDuce::ProcessSetSeek, t, pv);
    case MilCmdAnimationSetInstance:
        return Invoke(r, &CMilAnimationDuce::ProcessSetInstance, t, pv);
    case MilCmdManipulationTransformSetComponents:
        return Invoke(r, &CMilManipulationTransformDuce::ProcessSetComponents, t, pv);
    case MilCmdAnimationSetCallbackId:
        return static_cast<CMilAnimationDuce *>(r)->ProcessSetCallbackId(
            pChannel, t, static_cast<const MILCMD_ANIMATION_SETCALLBACKID *>(pv));
    case MilCmdAnimationAddTimeEvents:
        return InvokeData(r, &CMilAnimationDuce::ProcessAddTimeEvents, t, pv, pvData, cbData);
    case MilCmdAnimationClearTimeEvents:
        return Invoke(r, &CMilAnimationDuce::ProcessClearTimeEvents, t, pv);
    case MilCmdAnimationSetTrigger:
        return Invoke(r, &CMilAnimationDuce::ProcessSetTrigger, t, pv);
    case MilCmdAnimationTriggerTrigger:
        return Invoke(r, &CMilAnimationTriggerDuce::ProcessTrigger, t, pv);
    case MilCmdScalarSetValue:
        return Invoke(r, &CMilScalarDuce::ProcessSetValue, t, pv);
    case MilCmdPropertyBagSetScalarProperty:
    case MilCmdPropertyBagSetVector2Property:
    case MilCmdPropertyBagSetVector3Property:
    case MilCmdPropertyBagSetVector4Property:
    case MilCmdPropertyBagSetMatrix3x2Property:
    case MilCmdPropertyBagSetMatrix4x4Property:
        return Invoke(r, &CMilPropertyBagDuce::ProcessSetProperty, t, pv);
    case MilCmdBaseExpressionSetTarget:
        return static_cast<CMilBaseExpressionDuce *>(r)->ProcessSetTarget(
            pChannel, static_cast<const MILCMD_BASEEXPRESSION_SETTARGET *>(pv));
    case MilCmdBaseExpressionSetBindingBroken:
        return static_cast<CMilBaseExpressionDuce *>(r)->ProcessSetBindingBroken(
            static_cast<const MILCMD_BASEEXPRESSION_SETBINDINGBROKEN *>(pv));
    case MilCmdExpressionSetNodesInfo:
        return static_cast<CMilExpressionDuce *>(r)->ProcessSetNodesInfo(
            pChannel, t, static_cast<const MILCMD_EXPRESSION_SETNODESINFO *>(pv));
    case MilCmdKeyframeAnimationSetKeyframeData:
        return static_cast<CMilKeyframeAnimationDuce *>(r)->ProcessSetKeyframeData(
            pChannel, t, static_cast<const MILCMD_KEYFRAMEANIMATION_SETKEYFRAMEDATA *>(pv));
    case MilCmdKeyframeAnimationAddExpressionResources:
        return InvokeData(r, &CMilKeyframeAnimationDuce::ProcessAddExpressionResources, t, pv, pvData, cbData);
    case MilCmdKeyframeAnimationUpdatePlaybackState:
        return static_cast<CMilKeyframeAnimationDuce *>(r)->ProcessUpdatePlaybackState(
            static_cast<const MILCMD_KEYFRAMEANIMATION_UPDATEPLAYBACKSTATE *>(pv));
    case MilCmdNotificationResourceSetCallbackId:
    {
        // 10240's type 92: a visual's (CPropertyChangeResource) or a base expression's (CNotificationResource).
        const MILCMD_NOTIFICATIONRESOURCE_SETCALLBACKID *pCmd =
            static_cast<const MILCMD_NOTIFICATIONRESOURCE_SETCALLBACKID *>(pv);
        if (r->IsOfType(TYPE_VISUAL))
            return static_cast<CMilVisual *>(r)->ProcessSetCallbackId(pChannel, pCmd);
        if (r->IsOfType(TYPE_INTERACTIONTRACKER))
            return static_cast<CMilInteractionTrackerDuce *>(r)->ProcessSetCallbackId(pChannel, pCmd);
        return static_cast<CMilBaseExpressionDuce *>(r)->ProcessSetCallbackId(pChannel, pCmd);
    }
    case MilCmdVisualSetPropertyChangeMask:
        return Invoke(r, &CMilVisual::ProcessSetPropertyChangeMask, t, pv);
    case MilCmdResourceSetScalarProperty:
    {
        const auto *pCmd = static_cast<const MILCMD_RESOURCE_SETSCALARPROPERTY *>(pv);
        MIL_RESOURCE_TYPE type = t->GetObjectType(pCmd->handle);
        CMilSlaveResource *pTarget = type != TYPE_NULL ? t->GetResource(pCmd->handle, type) : nullptr;
        if (!pTarget)
            return TraceHR(UCEERR_MALFORMEDPACKET, 44202);
        return MilProperties::Set(pTarget, type, pCmd->property, MilExpressionType::Scalar, &pCmd->value);
    }
    case MilCmdResourceSetValueProperty:
    {
        const auto *pCmd = static_cast<const MILCMD_RESOURCE_SETVALUEPROPERTY *>(pv);
        MIL_RESOURCE_TYPE type = t->GetObjectType(pCmd->handle);
        CMilSlaveResource *pTarget = type != TYPE_NULL ? t->GetResource(pCmd->handle, type) : nullptr;
        if (!pTarget)
            return TraceHR(UCEERR_MALFORMEDPACKET, 44203);
        return MilProperties::Set(pTarget, type, pCmd->property, pCmd->valueType, pCmd->rgf);
    }
    case MilCmdGeometrySetTransformResource:
        if (r->IsOfType(TYPE_GEOMETRYGROUP))
            return Invoke(r, &CMilGeometryGroupDuce::ProcessSetTransformResource, t, pv);
        if (r->IsOfType(TYPE_RECTANGLEGEOMETRY))
            return Invoke(r, &CMilRectangleGeometryDuce::ProcessSetTransformResource, t, pv);
        if (r->IsOfType(TYPE_REGIONGEOMETRY))
            return Invoke(r, &CMilRegionGeometryDuce::ProcessSetTransformResource, t, pv);
        if (r->GetMilNode())
            return Invoke(r, &CMilNodeGeometryDuce::ProcessSetTransformResource, t, pv);
        return TraceHR(UCEERR_MALFORMEDPACKET, 44204);
    case MilCmdEffectGroupSetTransform3D:
        return Invoke(r, &CMilEffectGroupDuce::ProcessSetTransform3D, t, pv);
    case MilCmdEffectGroupSetFlags:
        return Invoke(r, &CMilEffectGroupDuce::ProcessSetFlags, t, pv);
    case MilCmdTransformGroupAppend:
        return InvokeData(r, &CMilTransformGroupDuce::ProcessAppend, t, pv, pvData, cbData);
    case MilCmdTransform3DGroupAppend:
        return InvokeData(r, &CMilTransform3DGroupDuce::ProcessAppend, t, pv, pvData, cbData);
    case MilCmdVisualSetVisible:
        return Invoke(r, &CMilVisual::ProcessSetVisible, t, pv);
    case MilCmdRectangleGeometrySetMode:
        return Invoke(r, &CMilRectangleGeometryDuce::ProcessSetMode, t, pv);
    case MilCmdVisualReferenceController:
        return Invoke(r, &CMilVisualReferenceControllerDuce::ProcessUpdate, t, pv);
    case MilCmdSpriteVisualSetBrush:
        return Invoke(r, &CMilVisual::ProcessSetBrush, t, pv);
    case MilCmdColorBrushSetColor:
        return Invoke(r, &CMilColorBrushDuce::ProcessSetColor, t, pv);
    case MilCmdSurfaceBrushSetSurface:
        return Invoke(r, &CMilSurfaceBrushDuce::ProcessSetSurface, t, pv);
    case MilCmdSurfaceBrushSetStretch:
        return Invoke(r, &CMilSurfaceBrushDuce::ProcessSetStretch, t, pv);
    case MilCmdSurfaceBrushSetAlignment:
        return Invoke(r, &CMilSurfaceBrushDuce::ProcessSetAlignment, t, pv);
    case MilCmdSurfaceBrushSetTransform:
        return Invoke(r, &CMilSurfaceBrushDuce::ProcessSetTransform, t, pv);
    case MilCmdSurfaceBrushSetSnapToPixels:
        return Invoke(r, &CMilSurfaceBrushDuce::ProcessSetSnapToPixels, t, pv);
    case MilCmdEffectTemplate:
        return Invoke(r, &CMilEffectTemplateDuce::ProcessUpdate, t, pv);
    case MilCmdEffectBrushSetTemplate:
        return Invoke(r, &CMilEffectBrushDuce::ProcessSetTemplate, t, pv);
    case MilCmdSurfaceBrushSetInterpolation:
        return Invoke(r, &CMilSurfaceBrushDuce::ProcessSetInterpolation, t, pv);
    case MilCmdNineGridBrushSetSource:
        return Invoke(r, &CMilNineGridBrushDuce::ProcessSetSource, t, pv);
    case MilCmdNineGridBrushSetInset:
        return Invoke(r, &CMilNineGridBrushDuce::ProcessSetInset, t, pv);
    case MilCmdNineGridBrushSetHollow:
        return Invoke(r, &CMilNineGridBrushDuce::ProcessSetHollow, t, pv);
    case MilCmdMaskBrushSetSource:
        return Invoke(r, &CMilMaskBrushDuce::ProcessSetSource, t, pv);
    case MilCmdMaskBrushSetMask:
        return Invoke(r, &CMilMaskBrushDuce::ProcessSetMask, t, pv);
    case MilCmdEffectBrushSetInput:
        return Invoke(r, &CMilEffectBrushDuce::ProcessSetInput, t, pv);
    case MilCmdEffectBrushSetPropertySet:
        return Invoke(r, &CMilEffectBrushDuce::ProcessSetPropertySet, t, pv);
    case MilCmdRegionGeometrySetRects:
        return InvokeData(r, &CMilRegionGeometryDuce::ProcessSetRects, t, pv, pvData, cbData);
    case MilCmdInteractionSetInputSink:
        return Invoke(r, &CMilInteractionDuce::ProcessSetInputSink, t, pv);
    case MilCmdInteractionSetMouseConfiguration:
        return Invoke(r, &CMilInteractionDuce::ProcessSetMouseConfiguration, t, pv);
    case MilCmdVisualSetInteraction:
        return CMilInteractionDuce::ProcessVisualSetInteraction(static_cast<CMilVisual *>(r), t,
                                                                static_cast<const MILCMD_VISUAL_SETINTERACTION *>(pv));
    case MilCmdVisualSetWindowBackgroundTreatment:
        return Invoke(r, &CMilVisual::ProcessSetWindowBackgroundTreatment, t, pv);
    case MilCmdResourceSetUInt:
    case MilCmdResourceSetReference:
    case MilCmdResourceSetArray:
    {
        const HMIL_RESOURCE h = static_cast<const MILCMD_RESOURCE_SETUINT *>(pv)->handle;
        MIL_RESOURCE_TYPE type = t->GetObjectType(h);
        CMilSlaveResource *pTarget = type != TYPE_NULL ? t->GetResource(h, type) : nullptr;
        CMilNode *pNode = pTarget ? pTarget->GetMilNode() : nullptr;
        if (!pNode)
            return TraceHR(UCEERR_MALFORMEDPACKET, 44649);
        if (opcode == MilCmdResourceSetUInt)
            return pNode->ProcessSetUInt(static_cast<const MILCMD_RESOURCE_SETUINT *>(pv));
        if (opcode == MilCmdResourceSetReference)
            return pNode->ProcessSetReference(t, static_cast<const MILCMD_RESOURCE_SETREFERENCE *>(pv));
        return pNode->ProcessSetArray(t, static_cast<const MILCMD_RESOURCE_SETARRAY *>(pv), pvData, cbData);
    }
    case MilCmdBaseExpressionSetTarget19041:
        return static_cast<CMilBaseExpressionDuce *>(r)->ProcessSetTarget19041(
            pChannel, static_cast<const MILCMD_BASEEXPRESSION_SETTARGET19041 *>(pv));
    case MilCmdExpressionSetReferenceInfo:
        return static_cast<CMilExpressionDuce *>(r)->ProcessSetReferenceInfo(
            static_cast<const MILCMD_EXPRESSION_SETREFERENCEINFO *>(pv), pvData, cbData);
    case MilCmdExpressionSetSources:
        return static_cast<CMilExpressionDuce *>(r)->ProcessSetSources(
            static_cast<const MILCMD_EXPRESSION_SETSOURCES *>(pv), pvData, cbData);
    case MilCmdExpressionSetNodesInfo19041:
        return static_cast<CMilExpressionDuce *>(r)->ProcessSetNodesInfo19041(
            pChannel, t, static_cast<const MILCMD_EXPRESSION_SETNODESINFO19041 *>(pv));
    case MilCmdKeyframeAnimationSetKeyframeData19041:
        return static_cast<CMilKeyframeAnimationDuce *>(r)->ProcessSetKeyframeData19041(
            pChannel, t, static_cast<const MILCMD_KEYFRAMEANIMATION_SETKEYFRAMEDATA19041 *>(pv));
    case MilCmdKeyframeAnimationSetPlaybackRate:
        return static_cast<CMilKeyframeAnimationDuce *>(r)->ProcessSetPlaybackRate(
            static_cast<const MILCMD_KEYFRAMEANIMATION_SETFLOAT *>(pv));
    case MilCmdKeyframeAnimationSetProgress:
        return static_cast<CMilKeyframeAnimationDuce *>(r)->ProcessSetProgress(
            static_cast<const MILCMD_KEYFRAMEANIMATION_SETFLOAT *>(pv));
    case MilCmdKeyframeAnimationSetPathData:
        return InvokeData(r, &CMilKeyframeAnimationDuce::ProcessSetPathData, t, pv, pvData, cbData);
    case MilCmdKeyframeAnimationSetProgressBehavior:
        return static_cast<CMilKeyframeAnimationDuce *>(r)->ProcessSetProgressBehavior(
            static_cast<const MILCMD_KEYFRAMEANIMATION_SETPROGRESSBEHAVIOR *>(pv));
    case MilCmdKeyframeAnimationSetSeekState:
        return static_cast<CMilKeyframeAnimationDuce *>(r)->ProcessSetSeekState(
            static_cast<const MILCMD_KEYFRAMEANIMATION_SETSEEKSTATE *>(pv));
    case MilCmdNaturalAnimationSetBounceParameters:
        return static_cast<CMilNaturalAnimationDuce *>(r)->ProcessSetBounceParameters(
            static_cast<const MILCMD_NATURALANIMATION_SETMOTION *>(pv));
    case MilCmdNaturalAnimationSetCommonParameters:
        return static_cast<CMilNaturalAnimationDuce *>(r)->ProcessSetCommonParameters(
            static_cast<const MILCMD_NATURALANIMATION_SETCOMMONPARAMETERS *>(pv));
    case MilCmdBaseExpressionAddInitialValueExpressions:
        return InvokeData(r, &CMilBaseExpressionDuce::ProcessAddInitialValueExpressions, t, pv, pvData, cbData);
    case MilCmdBaseExpressionSetInitialValueExpression:
        return static_cast<CMilBaseExpressionDuce *>(r)->ProcessSetInitialValueExpression();
    case MilCmdNaturalAnimationSetSpringParameters:
        return static_cast<CMilNaturalAnimationDuce *>(r)->ProcessSetSpringParameters(
            static_cast<const MILCMD_NATURALANIMATION_SETMOTION *>(pv));
    case MilCmdInteractionTrackerSetRequestedPosition:
        return static_cast<CMilInteractionTrackerDuce *>(r)->ProcessSetRequestedPosition(
            static_cast<const MILCMD_INTERACTIONTRACKER_REQUESTPOSITION *>(pv));
    case MilCmdInteractionTrackerSetRequestedDeltaPosition:
        return static_cast<CMilInteractionTrackerDuce *>(r)->ProcessSetRequestedDeltaPosition(
            static_cast<const MILCMD_INTERACTIONTRACKER_REQUESTPOSITION *>(pv));
    case MilCmdInteractionTrackerSetRequestedScale:
        return static_cast<CMilInteractionTrackerDuce *>(r)->ProcessSetRequestedScale(
            static_cast<const MILCMD_INTERACTIONTRACKER_REQUESTSCALE *>(pv));
    case MilCmdInteractionTrackerSetPositionAnimation:
        return Invoke(r, &CMilInteractionTrackerDuce::ProcessSetRequestedPositionAnimation, t, pv);
    case MilCmdInteractionTrackerSetScaleAnimation:
        return Invoke(r, &CMilInteractionTrackerDuce::ProcessSetRequestedScaleAnimation, t, pv);
    case MilCmdInteractionTrackerApplyPositionImpulse:
        return static_cast<CMilInteractionTrackerDuce *>(r)->ProcessApplyPositionImpulse(
            static_cast<const MILCMD_INTERACTIONTRACKER_POSITIONIMPULSE *>(pv));
    case MilCmdInteractionTrackerApplyScaleImpulse:
        return static_cast<CMilInteractionTrackerDuce *>(r)->ProcessApplyScaleImpulse(
            static_cast<const MILCMD_INTERACTIONTRACKER_REQUESTSCALE *>(pv));
    case MilCmdInteractionTrackerApplyPositionShift:
        return InvokeData(r, &CMilInteractionTrackerDuce::ProcessApplyPositionShift, t, pv, pvData, cbData);
    case MilCmdInteractionTrackerSetCallbackMask:
        return static_cast<CMilInteractionTrackerDuce *>(r)->ProcessSetCallbackMask(
            static_cast<const MILCMD_INTERACTIONTRACKER_SETCALLBACKMASK *>(pv));
    case MilCmdInteractionTrackerSetDecayRates:
        return static_cast<CMilInteractionTrackerDuce *>(r)->ProcessSetDecayRates(
            static_cast<const MILCMD_INTERACTIONTRACKER_SETDECAYRATES *>(pv));
    case MilCmdInteractionTrackerSetInertiaModifiers:
        return InvokeData(r, &CMilInteractionTrackerDuce::ProcessSetInertiaModifiers, t, pv, pvData, cbData);
    case MilCmdInteractionTrackerSetCenterPointX:
    case MilCmdInteractionTrackerSetCenterPointY:
        return static_cast<CMilInteractionTrackerDuce *>(r)->ProcessSetInertiaCenterPoint(
            t, opcode - MilCmdInteractionTrackerSetCenterPointX,
            static_cast<const MILCMD_INTERACTIONTRACKER_SETCENTERPOINT *>(pv));
    case MilCmdInteractionTrackerDwmStarted:
        return static_cast<CMilInteractionTrackerDuce *>(r)->ProcessDwmStarted(
            static_cast<const MILCMD_INTERACTIONTRACKER_DWMSTARTED *>(pv));
    case MilCmdInteractionTrackerDwmRestartCompleted:
        return static_cast<CMilInteractionTrackerDuce *>(r)->ProcessDwmRestartCompleted();
    case MilCmdInteractionTrackerSetBinding:
        return Invoke(r, &CMilInteractionTrackerDuce::ProcessSetBinding, t, pv);
    case MilCmdInteractionTrackerSetSources:
        return InvokeData(r, &CMilInteractionTrackerDuce::ProcessSetSources, t, pv, pvData, cbData);
    case MilCmdInteractionSetProcess:
        return Invoke(r, &CMilInteractionDuce::ProcessSetProcess, t, pv);
    case MilCmdInteractionSetPointerConfiguration:
        return Invoke(r, &CMilInteractionDuce::ProcessSetPointerConfiguration, t, pv);
    case MilCmdInteractionSetRails:
        return Invoke(r, &CMilInteractionDuce::ProcessSetRails, t, pv);
    case MilCmdInteractionCapture:
        return Invoke(r, &CMilInteractionDuce::ProcessCapture, t, pv);
    case MilCmdInteractionSetHoverSource:
        return Invoke(r, &CMilInteractionDuce::ProcessSetHoverSource, t, pv);
    case MilCmdInteractionSourceSetModifiers:
        return Invoke(r, &CMilInteractionSourceDuce::ProcessSetModifiers, t, pv);
    case MilCmdInteractionSourceSetSettings:
        return Invoke(r, &CMilInteractionSourceDuce::ProcessSetSettings, t, pv);
    case MilCmdConditionalExpressionAddConditions:
        return InvokeData(r, &CMilConditionalExpressionDuce::ProcessAddConditions, t, pv, pvData, cbData);
    case MilCmdConditionalExpressionSetDefault:
        return Invoke(r, &CMilConditionalExpressionDuce::ProcessSetDefault, t, pv);
    case MilCmdConditionalExpressionSetSelection:
        return static_cast<CMilConditionalExpressionDuce *>(r)->ProcessSetSelection(
            static_cast<const MILCMD_CONDITIONALEXPRESSION_SETSELECTION *>(pv));
    case MilCmdVisualSetModes:
        return Invoke(r, &CMilVisual::ProcessSetModes, t, pv);
    case MilCmdVisualSetModesToDefault:
        return Invoke(r, &CMilVisual::ProcessSetModesToDefault, t, pv);
    case MilCmdRectangleGeometrySetRadii:
        return Invoke(r, &CMilRectangleGeometryDuce::ProcessSetRadii, t, pv);
    case MilCmdFilterEffectSetInputs:
        return InvokeData(r, &CMilFilterEffectDuce::ProcessSetInputs, t, pv, pvData, cbData);
    case MilCmdGaussianBlurEffect:
        return Invoke(r, &CMilFilterEffectDuce::ProcessGaussianBlur, t, pv);
    case MilCmdColorMatrixEffect:
        return Invoke(r, &CMilFilterEffectDuce::ProcessColorMatrix, t, pv);
    case MilCmdHueRotationEffect:
        return Invoke(r, &CMilFilterEffectDuce::ProcessHueRotation, t, pv);
    case MilCmdSaturationEffect:
        return Invoke(r, &CMilFilterEffectDuce::ProcessSaturation, t, pv);
    case MilCmdVisualAttachToSharedVisual:
        return Invoke(r, &CMilVisual::ProcessAttachToSharedVisual, t, pv);
    case MilCmdVisualDetachFromSharedVisual:
        return Invoke(r, &CMilVisual::ProcessDetachFromSharedVisual, t, pv);
    case MilCmdVisualSetTransformParent:
        return Invoke(r, &CMilVisual::ProcessSetTransformParent, t, pv);
    case MilCmdScaleTransform3D:
        return Invoke(r, &CMilScaleTransform3DDuce::ProcessUpdate, t, pv);
    case MilCmdRotateTransform:
        return Invoke(r, &CMilRotateTransformDuce::ProcessUpdate, t, pv);
    case MilCmdSkewTransform:
        return Invoke(r, &CMilSkewTransformDuce::ProcessUpdate, t, pv);
    case MilCmdComponentTransform3D:
        return Invoke(r, &CMilComponentTransform3DDuce::ProcessUpdate, t, pv);
    case MilCmdGeometrySetTransform:
        // OpenDWM's clips, a rectangle geometry or a geometry group, hold the transform (ClipTransform.h); 10240 keeps
        // it in every CGeometry, but only clips receive it (CBaseClipMarshaler).
        if (r->IsOfType(TYPE_GEOMETRYGROUP))
            return Invoke(r, &CMilGeometryGroupDuce::ProcessSetTransform, t, pv);
        if (r->IsOfType(TYPE_RECTANGLEGEOMETRY))
            return Invoke(r, &CMilRectangleGeometryDuce::ProcessSetTransform, t, pv);
        return TraceHR(UCEERR_MALFORMEDPACKET, 41845);
    case MilCmdGeometryGroup:
        return InvokeData(r, &CMilGeometryGroupDuce::ProcessUpdate, t, pv, pvData, cbData);
    case MilCmdVisualSetOpacity:
        return Invoke(r, &CMilVisual::ProcessSetOpacity, t, pv);
    case MilCmdVisualSetOptions:
        return Invoke(r, &CMilVisual::ProcessSetOptions, t, pv);
    case MilCmdVisualSetHeatMapMode:
        return Invoke(r, &CMilVisual::ProcessSetHeatMapMode, t, pv);
    case MilCmdVisualSetRedrawRegionMode:
        return Invoke(r, &CMilVisual::ProcessSetRedrawRegionMode, t, pv);
    case MilCmdPrimitiveColorSetValue:
        return Invoke(r, &CMilPrimitiveColorDuce::ProcessSetValue, t, pv);
    case MilCmdPrimitiveGroupAddColorResources:
        return InvokeData(r, &CMilPrimitiveGroupDuce::ProcessAddColorResources, t, pv, pvData, cbData);
    case MilCmdPrimitiveGroupClearColorResources:
        return Invoke(r, &CMilPrimitiveGroupDuce::ProcessClearColorResources, t, pv);
    case MilCmdPrimitiveColorStateUpdate:
        return Invoke(r, &CMilPrimitiveDuce::ProcessColorStateUpdate, t, pv);
    case MilCmdPrimitiveSurfaceStateUpdate:
        return Invoke(r, &CMilPrimitiveDuce::ProcessSurfaceStateUpdate, t, pv);
    case MilCmdBrightnessEffect:
        return Invoke(r, &CMilFilterEffectDuce::ProcessBrightness, t, pv);
    case MilCmdShadowEffect:
        return Invoke(r, &CMilFilterEffectDuce::ProcessShadow, t, pv);
    case MilCmdTurbulenceEffect:
        return Invoke(r, &CMilFilterEffectDuce::ProcessTurbulence, t, pv);
    case MilCmdFloodEffect:
        return Invoke(r, &CMilFilterEffectDuce::ProcessFlood, t, pv);
    case MilCmdArithmeticCompositeEffect:
        return Invoke(r, &CMilFilterEffectDuce::ProcessArithmeticComposite, t, pv);
    case MilCmdLinearTransferEffect:
        return Invoke(r, &CMilFilterEffectDuce::ProcessLinearTransfer, t, pv);
    case MilCmdTableTransferEffect:
        return Invoke(r, &CMilFilterEffectDuce::ProcessTableTransfer, t, pv);
    case MilCmdTableTransferEffectUpdateTable:
        return InvokeData(r, &CMilFilterEffectDuce::ProcessUpdateTable, t, pv, pvData, cbData);
    case MilCmdCompositeEffect:
        return Invoke(r, &CMilFilterEffectDuce::ProcessComposite, t, pv);
    case MilCmdBlendEffect:
        return Invoke(r, &CMilFilterEffectDuce::ProcessBlend, t, pv);
    case MilCmdAffineTransform2DEffect:
        return Invoke(r, &CMilFilterEffectDuce::ProcessAffineTransform2D, t, pv);
    }
    return UCEERR_MALFORMEDPACKET;
}

// ---------------------------------------------------------------------------------------------------------------------
// The frame (Partition vtable; docs/dwmcore.md section 9).

static const HRESULT s_rgNoDeviceIgnore[] = { MILERR_NO_HARDWARE_DEVICE };     // 0x7FF4E17F9D8

// 0x7FF4E0B1B70 CComposition::GetSfmSurfaceManager
CSurfaceManager *CComposition::GetSfmSurfaceManager()
{
    return &g_SfmSurfaceManager;
}

// 0x7FF4E0B13FC CComposition::Compose
// A zombie only drains its batches. Positive results (DXGI_STATUS_OCCLUDED) become S_OK.
HRESULT CComposition::Compose(bool *pfPresent, FRAME_TIME_INFO *pFrameTime)
{
    PartitionManagerLog(0xE0000000, (DWORD)(ULONG_PTR)this);
    m_pFrame = pFrameTime;
    bool fPresent = false;
    if (pFrameTime)
        pFrameTime->m_fNewScheme |= m_renderingStatus == RenderingStatus1;
    HRESULT hr;
    if (m_state & PartitionState_Zombie)
    {
        hr = OnZombieComposition();
        if (FAILED(hr))
            DoStackCapture(hr, 892);
        else
            *pfPresent = false;
    }
    else
    {
        hr = ProcessComposition(&fPresent);
        if (FAILED(hr))
            DoStackCapture(hr, 884);
        else
            *pfPresent = fPresent;
    }
    m_pFrame = nullptr;
    return SUCCEEDED(hr) ? S_OK : hr;
}

// 0x7FF4E0B14A4 CComposition::ProcessComposition
// The display state first (a new display set releases the targets), the composition's batches, the present history
// and the device; then the render pass. When nothing is presented the post-present responses go out at once.
HRESULT CComposition::ProcessComposition(bool *pfPresent)
{
    HRESULT hr;
    bool fTierChanged = false;
    DisplayStateComparison::Enum comparison = DisplayStateComparison::Same;
    *pfPresent = false;
    bool fForce = ForceNewDisplayState();
    HRESULT hrDisplay = g_DisplayManager.UpdateDisplayState(fForce, &fTierChanged, &comparison);
    if (FAILED(hrDisplay))
        DoStackCapture(hrDisplay, 602);
    bool fRelease = fForce;
    if (fTierChanged)
        NotifyTierChange();
    if (comparison == DisplayStateComparison::Changed)
        fRelease = true;
    else if (comparison == DisplayStateComparison::Invalid)
        ProcessRenderingStatus(RenderingStatus1);

    if (fRelease)
        IFC(m_pRenderTargetManager->ReleaseTargetsForDisplayChange(), 656);
    // OpenDWM: the frame's time, before the batches (10240's CCrossThreadComposition::OnBeginComposition 0x1800219F0):
    // the frame record's, the time the frame is meant to be shown; without one, now.
    if (m_pFrame && m_pFrame->m_pFrame)
    {
        SetFrameTime(m_pFrame->m_pFrame->m_qpcFrameTime);
    }
    else
    {
        LARGE_INTEGER qpc;
        QueryPerformanceCounter(&qpc);
        SetFrameTime(static_cast<UINT64>(qpc.QuadPart));
    }
    IFC(OnBeginComposition(), 662);
    IFC(ProcessPresentHistory(), 667);
    hr = CheckDeviceState();
    if (hr == DXGI_STATUS_OCCLUDED)
        goto Cleanup;
    if (hrDisplay == MILERR_DISPLAYSTATEINVALID || hrDisplay == MILERR_NO_HARDWARE_DEVICE)
    {
        IFC(m_pRenderTargetManager->NotifyInvalidDisplaySet(), 704);
        goto Cleanup;
    }
    // As the original: a failure of CheckDeviceState other than an occluded output is not reported here.
    hr = hrDisplay;
    if (FAILED(hrDisplay))
    {
        DoStackCapture(hrDisplay, 711);
    }
    else
    {
        HRESULT hrRender = Render(pfPresent);
        if (FAILED(hrRender))
            DoStackCapture(hrRender, 737);
        // PORT10: the drag regions the Master Input Thread hit-tests, from the tree this pass rendered
        // (platform/DragRegions.h). Nothing without DirectComposition drag interactions.
        DragRegions::Update(this, *pfPresent);
        IFC(OnEndComposition(), 742);
        hr = hrRender;
    }

Cleanup:
    if (!*pfPresent)
    {
        HRESULT hrPost = m_presentHistory.ProcessPostPresentResponse();
        if (FAILED(hrPost))
            DoStackCapture(hrPost, 764);
        if (SUCCEEDED(hr) && FAILED(hrPost))
            hr = hrPost;
        if (hr == DXGI_STATUS_OCCLUDED)
            m_pRenderTargetManager->DestroyReleasedVideoMemoryResources();
    }
    return hr;
}

// 0x7FF4E0C1824 CComposition::Render
// The timers of the schedule manager, the flip chains' animation values, then the targets.
HRESULT CComposition::Render(bool *pfPresent)
{
    *pfPresent = false;
    m_scheduleManager.Tick();
    UpdateAnimateResources();
    return TraceHR(m_pRenderTargetManager->Render(pfPresent), 945);
}

// 0x7FF4E0C1644 CComposition::AreAnimateUpdatesRequired
// OpenDWM: an animation that runs asks for the next frame too (10240's AreAnimateUpdatesRequired 0x18000D6D0).
bool CComposition::AreAnimateUpdatesRequired()
{
    bool fAnimate = false;
    for (UINT i = 0; i < m_animateResources.GetCount() && !fAnimate; i++)
        m_animateResources[i]->IsAnimate(&fAnimate);
    for (UINT i = 0; i < m_animations.GetCount() && !fAnimate; i++)
        fAnimate = m_animations[i]->IsAnimate();
    // OpenDWM: and while a keyframe animation plays (10240's CExpressionManager +0x60).
    if (!fAnimate)
        fAnimate = m_expressionManager.IsPlaying();
    return fAnimate;
}

// 0x7FF4E0C1948 CComposition::UpdateAnimateResources
// Returns the number of flip chains whose values changed. OpenDWM: then the animations, then the expressions (10240:
// PreRender 0x1800212F0, after ProcessAnimateResources).
UINT CComposition::UpdateAnimateResources()
{
    UINT cUpdated = 0;
    if (m_pFrame)
    {
        for (UINT i = 0; i < m_animateResources.GetCount(); i++)
        {
            if (m_animateResources[i]->UpdateAnimateValues(m_pFrame))
                cUpdated++;
        }
    }
    UpdateAnimations();
    m_expressionManager.Update(this);
    CMilProjectedShadowSceneDuce::UpdateAll(this);
    return cUpdated;
}

// OpenDWM: 10240's CComposition::RegisterAnimateResource (0x18004BE80), for OpenDWM's animations and scalars.
HRESULT CComposition::RegisterAnimation(CMilBaseAnimationDuce *pAnimation)
{
    return TraceHR(m_animations.Add(pAnimation), 40301);
}

// OpenDWM: 10240's CComposition::UnregisterAnimateResource (0x18004BD78).
void CComposition::UnregisterAnimation(CMilBaseAnimationDuce *pAnimation)
{
    if (!m_animations.Remove(pAnimation))
        DoStackCapture(E_INVALIDARG, 40302);
}

// OpenDWM: 10240's animation pass in CCrossThreadComposition::PreRender (0x1800212F0), last registered first. An
// animation at its end and a scalar that has set its value unregister themselves, and an animation that lets go of its
// handoff source may take that source out of the list: each index is checked against the count again.
void CComposition::UpdateAnimations()
{
    if (m_animations.GetCount())
        m_expressionManager.SetChanged();
    for (UINT i = m_animations.GetCount(); i-- > 0;)
    {
        if (i < m_animations.GetCount())
            m_animations[i]->UpdateAnimateValues();
    }
}

// 0x7FF4E0B3ACC CComposition::WaitForVBlank
HRESULT CComposition::WaitForVBlank()
{
    return m_pRenderTargetManager->WaitForVBlank();
}

// 0x7FF4E0B1724 CComposition::ForceNewDisplayState
bool CComposition::ForceNewDisplayState()
{
    return m_pRenderTargetManager->ForceNewDisplayState();
}

// 0x7FF4E0B1E40 CComposition::CheckDeviceState
HRESULT CComposition::CheckDeviceState()
{
    ETW_EVENT0(EVTDESC_MILEVENT_MEDIA_UCE_CHECKDEVICESTATE_Start);
    HRESULT hr = m_pRenderTargetManager->CheckDeviceState();
    ETW_EVENT0(EVTDESC_MILEVENT_MEDIA_UCE_CHECKDEVICESTATE_Stop);
    ProcessRenderingStatus(RenderingStatusFromHr(hr));
    return hr;
}

// 0x7FF4E0C2A78 CComposition::Present
// An occluded output (rendering status 2) presents nothing.
HRESULT CComposition::Present(CPartitionManager *pManager, FRAME_TIME_INFO *pFrameTime)
{
    UNREFERENCED_PARAMETER(pManager);
    HRESULT hr;
    LARGE_INTEGER qpc;
    m_pFrame = pFrameTime;
    if (m_renderingStatus == RenderingStatus2)
    {
        hr = DXGI_STATUS_OCCLUDED;
    }
    else
    {
        qpc.QuadPart = 0;
        if (m_fQpcSupported)
            QueryPerformanceCounter(&qpc);
        ETW_EVENT(Template_xx, EVTDESC_MILEVENT_MEDIA_UCE_PRESENTEVENT_Start, reinterpret_cast<UINT64>(this), qpc.QuadPart);
        hr = m_pRenderTargetManager->Present();
        if (FAILED(hr))
        {
            DoStackCapture(hr, 1119);
            goto Cleanup;
        }
        hr = ProcessPostPresent();
        if (FAILED(hr))
        {
            DoStackCapture(hr, 1121);
            goto Cleanup;
        }
    }
    qpc.QuadPart = 0;
    if (m_fQpcSupported)
        QueryPerformanceCounter(&qpc);
    ETW_EVENT(Template_xx, EVTDESC_MILEVENT_MEDIA_UCE_PRESENTEVENT_Stop, reinterpret_cast<UINT64>(this), qpc.QuadPart);
Cleanup:
    m_pFrame = nullptr;
    return hr;
}

// 0x7FF4E0C3270 CComposition::ProcessPostPresent
HRESULT CComposition::ProcessPostPresent()
{
    return TraceHR(m_presentHistory.ProcessPostPresentResponse(), 1165);
}

// 0x7FF4E0B39D0 CComposition::GetDesktopPresentStatistics
// MILERR_NO_HARDWARE_DEVICE without a desktop target.
HRESULT CComposition::GetDesktopPresentStatistics(UINT *pcDisplays, DXGI_FRAME_STATISTICS *pStats)
{
    HRESULT hr = MILERR_NO_HARDWARE_DEVICE;
    CSlaveHWndRenderTarget *pTarget = m_pRenderTargetManager->GetDesktopRenderTarget();
    if (pTarget)
    {
        hr = pTarget->GetPresentStatistics(pcDisplays, pStats);
        if (FAILED(hr))
            MilInstrumentationCheckHR(MILINSTRUMENTATION_STACKCAPTURE, s_rgNoDeviceIgnore,
                                      ARRAYSIZE(s_rgNoDeviceIgnore), hr, 2826);
        pTarget->Release();
    }
    return hr;
}

// 0x7FF4E0C347C CComposition::GetDesktopLastPresentCount
HRESULT CComposition::GetDesktopLastPresentCount(UINT *pcDisplays, UINT *pPresentCounts)
{
    HRESULT hr = MILERR_NO_HARDWARE_DEVICE;
    CSlaveHWndRenderTarget *pTarget = m_pRenderTargetManager->GetDesktopRenderTarget();
    if (pTarget)
    {
        hr = pTarget->GetLastPresentCount(pcDisplays, pPresentCounts);
        if (FAILED(hr))
            MilInstrumentationCheckHR(MILINSTRUMENTATION_STACKCAPTURE, s_rgNoDeviceIgnore,
                                      ARRAYSIZE(s_rgNoDeviceIgnore), hr, 2857);
        pTarget->Release();
    }
    return hr;
}

// 0x7FF4E147D98 CComposition::GetDesktopNumberOfDisplays
HRESULT CComposition::GetDesktopNumberOfDisplays(UINT *pcDisplays)
{
    HRESULT hr = MILERR_NO_HARDWARE_DEVICE;
    CSlaveHWndRenderTarget *pTarget = m_pRenderTargetManager->GetDesktopRenderTarget();
    if (pTarget)
    {
        hr = pTarget->GetNumberOfDisplays(pcDisplays);
        if (FAILED(hr))
            MilInstrumentationCheckHR(MILINSTRUMENTATION_STACKCAPTURE, s_rgNoDeviceIgnore,
                                      ARRAYSIZE(s_rgNoDeviceIgnore), hr, 2887);
        pTarget->Release();
    }
    return hr;
}

// 0x7FF4E0C6EC0 CComposition::GetDesktopStats
void CComposition::GetDesktopStats(DIAG_MEM_STATS **ppStats)
{
    *ppStats = &m_memoryStats;
}

// 0x7FF4E0B3430 CComposition::UsePresentHistory
void CComposition::UsePresentHistory(bool fUse)
{
    m_pSurfaceManager->UsePresentHistory(fUse);
}

// 0x7FF4E0B2C80 CComposition::GetCompositionDeviceState
int CComposition::GetCompositionDeviceState()
{
    return m_renderingStatus;
}

// 0x7FF4E0B27F8 CComposition::ProcessPostCompose
// The DX blt events, and the tokens no frame used (for ConfirmTokens).
void CComposition::ProcessPostCompose(LIST_ENTRY *pUnusedTokens)
{
    CSurfaceManager *pSurfaceManager = GetSfmSurfaceManager();
    pSurfaceManager->SignalDxBltEvents();
    pSurfaceManager->GetUnusedTokens(pUnusedTokens);
}

// 0x7FF4E147CB8 CComposition::NotifyPartitionIsZombie
// Releases everything and tells every attached channel (PartitionIsZombie with the failure). Fails when a channel could
// not be told (the manager then keeps the notification pending).
HRESULT CComposition::NotifyPartitionIsZombie()
{
    HRESULT hr = S_OK;
    UINT cFailed = 0;
    CleanupOnShutdown(true);
    FlushChannels(true);
    if (m_attachedChannels.GetCount())
    {
        for (UINT i = 0; i < m_attachedChannels.GetCount(); i++)
        {
            IMilServerChannel *pChannel = m_attachedChannels[i];
            if (!pChannel)
                continue;
            cFailed++;
            MIL_MESSAGE message;
            memset(&message, 0, sizeof(message));
            message.type = MilMessageClass::PartitionIsZombie;
            message.reply.hr = m_hrStatus;
            HRESULT hrPost = pChannel->PostMessageToChannel(&message);
            if (SUCCEEDED(hrPost))
                cFailed--;
            else
                DoStackCapture(hrPost, 2634);
        }
        if (cFailed)
        {
            hr = UCEERR_RENDERTHREADFAILURE;
            DoStackCapture(hr, 2661);
        }
    }
    return hr;
}

// 0x7FF4E0C67F4 CComposition::GetTotalSysmemAvailable
// The physical memory (pages times page size, as a 32-bit product), read once.
UINT64 CComposition::GetTotalSysmemAvailable()
{
    if (!m_totalSysmem)
    {
        SYSTEM_BASIC_INFORMATION_DWM info;
        memset(&info, 0, sizeof(info));
        NtQuerySystemInformation(SystemBasicInformation, &info, sizeof(info), nullptr);
        m_totalSysmem = (UINT)(info.NumberOfPhysicalPages * info.PageSize);
    }
    return m_totalSysmem;
}

// OpenDWM: 10240's CComposition::CurrentRedrawRegionColor (0x1800E2FE8; docs/dcomp-plan.md D7b). Redraw regions take
// the next of four colours (10240's, D2D's Blue, Yellow, Green and Purple at 0.4 alpha) once per frame, so the
// rectangles of consecutive frames tell apart. A D2D colour: sRGB, not premultiplied.
D3DCOLORVALUE CComposition::CurrentRedrawRegionColor()
{
    static const D3DCOLORVALUE c_rgColors[4] = {
        {0.0f, 0.0f, 1.0f, 0.4f},
        {1.0f, 1.0f, 0.0f, 0.4f},
        {0.0f, 0.50196081f, 0.0f, 0.4f},
        {0.50196081f, 0.0f, 0.50196081f, 0.4f},
    };
    if (m_qpcFrameTime != m_qpcRedrawRegionFrame)
    {
        m_qpcRedrawRegionFrame = m_qpcFrameTime;
        m_iRedrawRegionColor = (m_iRedrawRegionColor + 1) % ARRAYSIZE(c_rgColors);
    }
    return c_rgColors[m_iRedrawRegionColor];
}
