#pragma once

// docs/CComposition.md: the server's composition of one connection's channels: the channels attached to it, the batch
// dispatcher (ProcessCommandBatch) and the transport/partition/channel commands, the render targets, and the frame
// loop (layer 6 and later). Its views: CMILRefCountBase (+0x00), Partition (+0x10, the scheduler's), IMilBatchDevice
// (+0x30, where the channels submit their batches).

#include "CMILRefCountBase.h"
#include "Partition.h"
#include "IMilServerChannel.h"
#include "DynArray.h"
#include "CMilScheduleManager.h"
#include "CMmcssTask.h"
#include "CPresentHistory.h"
#include "CWatermarkStack.h"
#include "CLogicalSurfaceHandleMap.h"
#include "CBaseMatrix.h"
#include "CMilExpressionManager.h"

class CMilCommandBatch;
class CMilInteractionTrackerDuce;
class CMilProjectedShadowSceneDuce;
class CMilSlaveHandleTable;
class CMilSlaveResource;
class CMILFactory;
class CRenderTargetManager;
class CSlaveHWndRenderTarget;
class CWindowManager;
class CFlipChain;
class CMilBaseAnimationDuce;
class CMilVisual;
class CSurfaceManager;
struct IMilRedirectedGDISurfaceManager;
struct FRAME_TIME_INFO;

// One row of the dispatcher's checks (CComposition::ProcessCommandBatch), in the order they run. The lines are the
// original's DoStackCapture lines of each check.
namespace MilDispatchGate
{
    enum Enum : BYTE
    {
        GateNone,
        GateDeny2,      // refused when the marshal type is above 2 (remote): UCEERR_COMMANDTRANSPORTDENIED
        GateDeny3,      // refused when the marshal type is above 3
        GateSkip2,      // skipped when the marshal type is above 2
    };
}

struct MilDispatchEntry
{
    MILCMD opcode;
    UINT cbCommand;                 // exact, or the minimum of a command followed by data
    bool fVariable;
    MilDispatchGate::Enum gate;
    UINT optOffset;                 // an optional resource handle in the command (0: none)
    MIL_RESOURCE_TYPE optType;
    MIL_RESOURCE_TYPE handleType;   // the command's resource (+4); TYPE_NULL: a composition command
    WORD lineSize;
    WORD lineOpt;
    WORD lineGate;
    WORD lineHandle;
    WORD lineHandler;
    // PORT10: OpenDWM: a second type the optional handle may have (TYPE_NULL: none). VISUAL_SETTRANSFORM takes a 3D
    // transform too (docs/dcomp-plan.md §4).
    MIL_RESOURCE_TYPE optType2;
};

class CComposition : public CMILRefCountBase, public Partition, public IMilBatchDevice
{
public:
    DECLARE_PROCESS_HEAP_DELETE

    enum RENDERING_STATUS
    {
        // The values of the RenderStatusChange message; their meaning is not known yet (RenderingStatusFromHr: 1 for
        // an invalid display state or no device, 2 for an occluded output, 3 for S_OK).
        RenderingStatus0 = 0,
        RenderingStatus1 = 1,       // the initial status
        RenderingStatus2 = 2,
        RenderingStatus3 = 3,
    };

    // Vtable {for CMILRefCountBase} 0x7FF4E176200 (the slots below are pure in CComposition).
    // The Partition and IMilBatchDevice views reach these through the compiler's adjustor thunks (folded under
    // CCrossThreadComposition's names): 0x7FF4E0B117C AddRef`adjustor{16}', 0x7FF4E0B11A0 Release`adjustor{16}',
    // 0x7FF4E144EC0 AddRef`adjustor{48}', 0x7FF4E144F24 Release`adjustor{48}'.
    ULONG AddRef() override { return CMILRefCountBase::AddRef(); }      // +0x00 (and the IMilBatchDevice thunks)
    ULONG Release() override { return CMILRefCountBase::Release(); }    // +0x08
    ~CComposition() override;                                           // +0x10
    virtual void ScheduleCompositionPass() = 0;                         // +0x18
    virtual HRESULT OnBeginComposition() = 0;                           // +0x20
    virtual HRESULT OnEndComposition() = 0;                             // +0x28
    virtual void OnShutdownComposition() = 0;                           // +0x30
    virtual HRESULT OnZombieComposition() = 0;                          // +0x38
    virtual HRESULT ProcessPresentHistory() = 0;                        // +0x40

    // Vtable {for Partition} 0x7FF4E176250 (EnqueueBatch and ActivatePendingBatches are pure here).
    HRESULT Compose(bool *pfPresent, FRAME_TIME_INFO *pFrameTime) override;                     // +0x18
    HRESULT WaitForVBlank() override;                                                           // +0x20
    bool ForceNewDisplayState() override;                                                       // +0x28
    HRESULT CheckDeviceState() override;                                                        // +0x30
    HRESULT Present(CPartitionManager *pManager, FRAME_TIME_INFO *pFrameTime) override;         // +0x38
    void FlushChannels(bool fAll) override;                                                     // +0x40
    HRESULT GetDesktopPresentStatistics(UINT *pcDisplays, DXGI_FRAME_STATISTICS *pStats) override;  // +0x48
    HRESULT GetDesktopLastPresentCount(UINT *pcDisplays, UINT *pPresentCounts) override;       // +0x50
    HRESULT GetDesktopNumberOfDisplays(UINT *pcDisplays) override;                              // +0x58
    void GetDesktopStats(DIAG_MEM_STATS **ppStats) override;                                    // +0x60
    void UsePresentHistory(bool fUse) override;                                                 // +0x68
    HRESULT NotifyPartitionIsZombie() override;                                                 // +0x70
    int GetCompositionDeviceState() override;                                                   // +0x80
    HRESULT ProcessPostPresent() override;                                                      // +0x88
    void ProcessPostCompose(LIST_ENTRY *pUnusedTokens) override;                                // +0xA0

    IMilBatchDevice *GetBatchDevice() { return static_cast<IMilBatchDevice *>(this); }
    MilMarshalType::Enum GetMarshalType() const { return m_marshalType; }
    CMilScheduleManager *GetScheduleManager() { return &m_scheduleManager; }
    CMILFactory *GetFactory() const { return m_pFactory; }
    CWatermarkStack<MilVisualRenderParameter *, 8, 2, 4> *GetRenderParameterStack(UINT type)
    {
        return &m_renderParameterStacks[type];
    }
    CSlaveHWndRenderTarget *GetDesktopTargetNoAddRef();
    void SetDesktopTarget(CSlaveHWndRenderTarget *pTarget);

    HRESULT ReleaseResource(CMilSlaveHandleTable *pTable, UINT h, CMilSlaveResource *pResource, bool fDetach);
    HRESULT GetAttachedChannel(UINT channelId, IMilServerChannel **ppChannel);
    HRESULT NotifyHelper(MIL_MESSAGE *pMessage);
    void NotifyTierChange();
    HRESULT NotifyRenderStatus(HRESULT hr);
    void ProcessRenderingStatus(int status);
    static RENDERING_STATUS RenderingStatusFromHr(HRESULT hr);
    HRESULT RegisterAnimateResource(CFlipChain *pFlipChain);
    HRESULT UnregisterAnimateResource(CFlipChain *pFlipChain);
    void CleanupOnShutdown(bool fReleaseDesktopTarget);

    CSurfaceManager *GetSfmSurfaceManager();
    UINT64 GetTotalSysmemAvailable();

    static const MilDispatchEntry *GetDispatchTable(UINT *pcEntries);
    static const UINT c_lineUnknownOpcode = 3792;   // an opcode the dispatcher does not handle

    // PORT10: OpenDWM, for the DirectComposition decoder (platform/DCompDecoder.h), on the composition thread: the
    // kernel's channels, attached without a connection, and one decoded command run on a channel with the dispatcher's
    // checks (*pLine: the line of the check that failed).
    HRESULT AttachDecoderChannel(UINT channelId, IMilServerChannel *pChannel) { return AttachChannel(channelId, pChannel); }
    HRESULT DetachDecoderChannel(UINT channelId) { return DetachChannel(channelId); }
    HRESULT ProcessDecodedCommand(IMilServerChannel *pChannel, const void *pvCommand, UINT cbCommand, UINT *pLine);

    // OpenDWM's animations and scalars (docs/CMilBaseAnimationDuce.md), as 10240's composition runs them. The frame's
    // time (QPC): when the frame being composed is meant to be shown (10240's CComposition +472, set in
    // OnBeginComposition 0x1800219F0), the clock of every animation; ProcessComposition sets it before the batches. The
    // registered ones are evaluated, last registered first, before the render targets render (10240: PreRender
    // 0x1800212F0).
    UINT64 GetFrameTime() const { return m_qpcFrameTime; }
    void SetFrameTime(UINT64 qpcFrameTime) { m_qpcFrameTime = qpcFrameTime; }
    HRESULT RegisterAnimation(CMilBaseAnimationDuce *pAnimation);
    void UnregisterAnimation(CMilBaseAnimationDuce *pAnimation);
    void UpdateAnimations();
    // OpenDWM's expressions (docs/CMilExpressionManager.md), computed after the animations each frame.
    CMilExpressionManager *GetExpressionManager() { return &m_expressionManager; }
    // OpenDWM (docs/accent-plan.md section 9): the glass DirectComposition's backdrops draw, udwm's last
    // COMPOSITION_SETBACKDROPGLASS (nullptr: none has come).
    const MILCMD_COMPOSITION_SETBACKDROPGLASS *GetBackdropGlass() const { return m_pBackdropGlass; }

    // OpenDWM's redraw regions (docs/dcomp-plan.md D7b; CDrawingContext::DrawRedrawRegion): the colour of this frame's,
    // one of four that follow each other frame by frame (10240: 0x1800E2FE8). A D2D colour: sRGB, not premultiplied.
    D3DCOLORVALUE CurrentRedrawRegionColor();

    // Test hook (not in the original): called with every command batch before it is processed.
    typedef void (*PFN_BATCH_OBSERVER)(CComposition *pComposition, CMilCommandBatch *pBatch);
    static PFN_BATCH_OBSERVER s_pfnBatchObserver;

protected:
    CComposition(MilMarshalType::Enum marshalType, IMilRedirectedGDISurfaceManager *pSurfaceManager,
                 CWindowManager *pWindowManager, CWindowManager *pHostWindowManager);

    HRESULT Initialize();
    HRESULT ProcessPartitionCommand(CMilCommandBatch *pBatch, bool fProcess);
    HRESULT ProcessComposition(bool *pfPresent);
    HRESULT Render(bool *pfPresent);
    bool AreAnimateUpdatesRequired();
    UINT UpdateAnimateResources();
    HRESULT ProcessCommandBatch(CMilCommandBatch *pBatch);
    HRESULT AttachChannel(UINT channelId, IMilServerChannel *pChannel);
    HRESULT DetachChannel(UINT channelId);
    void ReleaseNotificationChannels();

    // The batch handlers of the transport, partition and channel commands.
    HRESULT Transport_SyncFlush(IMilServerChannel *pChannel, CMilSlaveHandleTable *pTable,
                                const MILCMD_TRANSPORT_SYNCFLUSH *pCmd);
    HRESULT Transport_DestroyResourcesOnChannel(IMilServerChannel *pChannel, CMilSlaveHandleTable *pTable,
                                                const MILCMD_TRANSPORT_DESTROYRESOURCESONCHANNEL *pCmd);
    HRESULT Transport_RoundTripRequest(IMilServerChannel *pChannel, CMilSlaveHandleTable *pTable,
                                       const MILCMD_TRANSPORT_ROUNDTRIPREQUEST *pCmd);
    HRESULT Transport_AsyncFlush(IMilServerChannel *pChannel, CMilSlaveHandleTable *pTable,
                                 const MILCMD_TRANSPORT_ASYNCFLUSH *pCmd);
    HRESULT Partition_RegisterForNotifications(IMilServerChannel *pChannel, CMilSlaveHandleTable *pTable,
                                               const MILCMD_PARTITION_REGISTERFORNOTIFICATIONS *pCmd);
    HRESULT Partition_SetCurrentMmTask(IMilServerChannel *pChannel, CMilSlaveHandleTable *pTable,
                                       const MILCMD_PARTITION_SETCURRENTMMTASK *pCmd);
    HRESULT Partition_SetMemoryPriority(IMilServerChannel *pChannel, CMilSlaveHandleTable *pTable,
                                        const MILCMD_PARTITION_SETMEMORYPRIORITY *pCmd);
    HRESULT Partition_SetTuningScheme(IMilServerChannel *pChannel, CMilSlaveHandleTable *pTable,
                                      const MILCMD_PARTITION_SETTUNINGSCHEME *pCmd);
    HRESULT Partition_ForceRender(IMilServerChannel *pChannel, CMilSlaveHandleTable *pTable,
                                  const MILCMD_PARTITION_FORCERENDER *pCmd);       // PORT10
    HRESULT Composition_SetBackdropGlass(IMilServerChannel *pChannel, CMilSlaveHandleTable *pTable,
                                         const MILCMD_COMPOSITION_SETBACKDROPGLASS *pCmd);     // PORT10
    HRESULT Partition_VariablePayload(IMilServerChannel *pChannel, CMilSlaveHandleTable *pTable,
                                      const MILCMD_PARTITION_VARIABLEPAYLOAD *pCmd);
    HRESULT Channel_RequestTier(IMilServerChannel *pChannel, CMilSlaveHandleTable *pTable,
                                const MILCMD_CHANNEL_REQUESTTIER *pCmd);
    HRESULT Channel_CreateResource(IMilServerChannel *pChannel, CMilSlaveHandleTable *pTable,
                                   const MILCMD_CHANNEL_CREATERESOURCE *pCmd);
    HRESULT Channel_DeleteResource(IMilServerChannel *pChannel, CMilSlaveHandleTable *pTable,
                                   const MILCMD_CHANNEL_DELETERESOURCE *pCmd);
    HRESULT Channel_DuplicateHandle(IMilServerChannel *pChannel, CMilSlaveHandleTable *pTable,
                                    const MILCMD_CHANNEL_DUPLICATEHANDLE *pCmd);
    HRESULT HwndTarget_Create(IMilServerChannel *pChannel, CMilSlaveHandleTable *pTable,
                              const MILCMD_HWNDTARGET_CREATE *pCmd);
    HRESULT Target_CaptureBits(IMilServerChannel *pChannel, CMilSlaveHandleTable *pTable,
                               const MILCMD_TARGET_CAPTUREBITS *pCmd);
    HRESULT MetaBitmapRenderTarget_CaptureBits(IMilServerChannel *pChannel, CMilSlaveHandleTable *pTable,
                                               const MILCMD_METABITMAPRENDERTARGET_CAPTUREBITS *pCmd);
    HRESULT MetaBitmapRenderTarget_Create(IMilServerChannel *pChannel, CMilSlaveHandleTable *pTable,
                                          const MILCMD_METABITMAPRENDERTARGET_CREATE *pCmd);
    HRESULT GlyphRun_Create(IMilServerChannel *pChannel, CMilSlaveHandleTable *pTable,
                            const MILCMD_GLYPHRUN_CREATE *pCmd, const void *pvData, UINT cbData);
    HRESULT Sprite_NotifyDirty(IMilServerChannel *pChannel, CMilSlaveHandleTable *pTable,
                               const MILCMD_SPRITE_NOTIFYDIRTY *pCmd);

    // One item of the dispatcher (DispatchCommand returns the line of a failure, 0 on success).
    HRESULT DispatchCommand(IMilServerChannel *pChannel, CMilSlaveHandleTable *pTable, UINT opcode,
                            const void *pvCommand, UINT cbCommand, UINT *pLine);
    HRESULT CallHandler(IMilServerChannel *pChannel, CMilSlaveHandleTable *pTable, UINT opcode,
                        CMilSlaveResource *pResource, const void *pvCommand, const void *pvData, UINT cbData);

public:
    // A round trip waiting for the end of the frame (16 bytes).
    struct ROUNDTRIP_RECORD
    {
        UINT requestId;     // +0x00
        UINT state;         // +0x04 0 answered; 1 queued; 2 waiting for frame m_frame to be confirmed
        UINT64 frame;       // +0x08 the frame after the one being composed when the request was seen
    };

    // +0x00 CMILRefCountBase, +0x10 Partition, +0x30 IMilBatchDevice
    CLogicalSurfaceHandleMap m_logicalSurfaces;         // +0x38
    CMILFactory *m_pFactory;                            // +0x90
    CMilScheduleManager m_scheduleManager;              // +0x98
    CRenderTargetManager *m_pRenderTargetManager;       // +0xB0
    IMilRedirectedGDISurfaceManager *m_pSurfaceManager; // +0xB8
    CWindowManager *m_pWindowManager;                   // +0xC0
    CWindowManager *m_pHostWindowManager;               // +0xC8
    CMmcssTask m_mmcssTask;                             // +0xD0
    CPresentHistory m_presentHistory;                   // +0xF8
    MilMarshalType::Enum m_marshalType;                 // +0x198
    DynArray<IMilServerChannel *, 1> m_attachedChannels;    // +0x1A0 indexed by channel id; a reference on each
    BOOL m_fQpcSupported;                               // +0x1C0
    LARGE_INTEGER m_qpcFrequency;                       // +0x1C8
    UINT64 m_utcFrameStart;                             // +0x1D0 the last composed frame's (OnBeginComposition)
    UINT64 m_qpcFrameStart;                             // +0x1D8
    UINT m_schedulerType;                               // +0x1E0 the frame's MilScheduleType; 1 until a frame
    int m_renderingStatus;                              // +0x1E4 RENDERING_STATUS; 1
    FRAME_TIME_INFO *m_pFrame;                          // +0x1E8 during Compose and Present
    DIAG_MEM_STATS m_memoryStats;                       // +0x1F0
    UINT64 m_totalSysmem;                               // +0x1F8 GetTotalSysmemAvailable's cache
    bool m_fHighMemoryPriority;                         // +0x200
    DynArray<IMilServerChannel *, 1> m_flushChannels;   // +0x208 waiting on a sync flush; a reference on each
    DynArray<IMilServerChannel *, 1> m_notificationChannels;   // +0x228 a reference on each
    DynArray<ROUNDTRIP_RECORD, 0> m_roundTrips;         // +0x248
    bool m_fSurfaceNotification;                        // +0x268
    DynArray<CFlipChain *, 0> m_animateResources;       // +0x270
    CWatermarkStack<MilVisualRenderParameter *, 8, 2, 4> m_renderParameterStacks[4];   // +0x290 by parameter type
    // OpenDWM (not in the original, whose size is 0x310): the frame's time and the animations that run, no references.
    UINT64 m_qpcFrameTime;                              // +0x310
    DynArray<CMilBaseAnimationDuce *, 0> m_animations;  // +0x318
    // OpenDWM (docs/dcomp-plan.md D7b): DirectComposition's redraw regions take the next of four colours with each new
    // frame (10240's +1136, +1144; CurrentRedrawRegionColor): the frame time they last took one for, and its index.
    UINT64 m_qpcRedrawRegionFrame;                      // +0x338
    UINT m_iRedrawRegionColor;                          // +0x340
    // OpenDWM (docs/dcomp-plan.md D7e2): the expressions with a target, and the keyframe animations that play (10240's
    // +168, a pointer to its CExpressionManager).
    CMilExpressionManager m_expressionManager;          // +0x348
    // OpenDWM (docs/accent-plan.md section 9): udwm's last COMPOSITION_SETBACKDROPGLASS, on the process heap from the
    // first one on.
    MILCMD_COMPOSITION_SETBACKDROPGLASS *m_pBackdropGlass;
    // OpenDWM (19041 CComposition +0x360, ManageTransformParentChildList): visuals that currently have a transform
    // parent, no references, so CPreComputeContext can dirty them when their transform parent's chain moves.
    DynArray<CMilVisual *, 0> m_transformParentVisuals;
    CMilProjectedShadowSceneDuce *m_pShadowScenes;      // OpenDWM (docs/ProjectedShadow.md): all, no references
    CMilInteractionTrackerDuce *m_pTrackers;            // OpenDWM (docs/CMilInteractionTrackerDuce.md): all, no references
};
static_assert(offsetof(CComposition, m_logicalSurfaces) == 0x38, "CComposition layout");
static_assert(offsetof(CComposition, m_pFactory) == 0x90, "CComposition layout");
static_assert(offsetof(CComposition, m_scheduleManager) == 0x98, "CComposition layout");
static_assert(offsetof(CComposition, m_pRenderTargetManager) == 0xB0, "CComposition layout");
static_assert(offsetof(CComposition, m_pWindowManager) == 0xC0, "CComposition layout");
static_assert(offsetof(CComposition, m_mmcssTask) == 0xD0, "CComposition layout");
static_assert(offsetof(CComposition, m_presentHistory) == 0xF8, "CComposition layout");
static_assert(offsetof(CComposition, m_marshalType) == 0x198, "CComposition layout");
static_assert(offsetof(CComposition, m_attachedChannels) == 0x1A0, "CComposition layout");
static_assert(offsetof(CComposition, m_qpcFrequency) == 0x1C8, "CComposition layout");
static_assert(offsetof(CComposition, m_renderingStatus) == 0x1E4, "CComposition layout");
static_assert(offsetof(CComposition, m_pFrame) == 0x1E8, "CComposition layout");
static_assert(offsetof(CComposition, m_memoryStats) == 0x1F0, "CComposition layout");
static_assert(offsetof(CComposition, m_fHighMemoryPriority) == 0x200, "CComposition layout");
static_assert(offsetof(CComposition, m_flushChannels) == 0x208, "CComposition layout");
static_assert(offsetof(CComposition, m_notificationChannels) == 0x228, "CComposition layout");
static_assert(offsetof(CComposition, m_roundTrips) == 0x248, "CComposition layout");
static_assert(offsetof(CComposition, m_fSurfaceNotification) == 0x268, "CComposition layout");
static_assert(offsetof(CComposition, m_animateResources) == 0x270, "CComposition layout");
static_assert(offsetof(CComposition, m_renderParameterStacks) == 0x290, "CComposition layout");
static_assert(offsetof(CComposition, m_qpcFrameTime) == 0x310, "CComposition layout");
static_assert(offsetof(CComposition, m_qpcRedrawRegionFrame) == 0x338, "CComposition layout");
static_assert(offsetof(CComposition, m_expressionManager) == 0x348, "CComposition layout");
static_assert(offsetof(CComposition, m_pBackdropGlass) == 0x348 + sizeof(CMilExpressionManager), "CComposition layout");
static_assert(sizeof(CComposition) == 0x348 + sizeof(CMilExpressionManager) + 0x38, "CComposition layout");   // the
                                                                                                // original's is 0x310
