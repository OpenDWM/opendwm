// Connections and channels end to end.
//
// ServerEndToEnd_*: our client over our server (the cross-thread transport, marshal types 2 and 4), with the
// composition stub (layer 5) recording the batches it gets: the item streams must be the client's, and the handle,
// sync-flush, duplicate and release paths must work.

#include "Diff.h"
#include "milcore.h"
#include "IMilCommandTransport.h"
#include "IMilNotificationTransport.h"
#include "CMilCommandBatch.h"
#include "CMilChannel.h"
#include "CMilConnection.h"
#include "CMilCrossThreadTransport.h"
#include "CConnectionContext.h"
#include "CComposition.h"
#include "CMilServerChannel.h"
#include "CMilSlaveHandleTable.h"
#include "CMilSlaveResource.h"
#include "CTransportCmdPacker.h"
#include "Startup.h"

namespace
{
    // The exports a scenario uses, from our build or from the original.
    struct MilApi
    {
        decltype(&MilTransport_CreateFromPacketTransport) CreateFromPacketTransport;
        decltype(&MilConnection_CreateChannel) CreateChannel;
        decltype(&MilConnection_DestroyChannel) DestroyChannel;
        decltype(&MilChannel_SetReceiveBroadcastMessages) SetReceiveBroadcastMessages;
        decltype(&MilResource_CreateOrAddRefOnChannel) CreateOrAddRefOnChannel;
        decltype(&MilResource_ReleaseOnChannel) ReleaseOnChannel;
        decltype(&MilResource_DuplicateHandle) DuplicateHandle;
        decltype(&MilResource_SendCommand) SendCommand;
        decltype(&MilChannel_BeginCommand) BeginCommand;
        decltype(&MilChannel_AppendCommandData) AppendCommandData;
        decltype(&MilChannel_EndCommand) EndCommand;
        decltype(&MilChannel_CommitChannel) CommitChannel;
        decltype(&MilComposition_SyncFlush) SyncFlush;
        decltype(&MilComposition_PeekNextMessage) PeekNextMessage;
        decltype(&MilComposition_WaitForNextMessage) WaitForNextMessage;
        decltype(&MilChannel_SendSyncCommand) SendSyncCommand;
        decltype(&MilChannel_GetMarshalType) GetMarshalType;
        decltype(&MilConnection_HandleSfmEventOnPartition) HandleSfmEventOnPartition;
        decltype(&MilConnection_ClearSfmEventOnPartition) ClearSfmEventOnPartition;
        decltype(&MilTransport_Release) TransportRelease;
    };

    MilApi OurApi()
    {
        MilApi api;
        api.CreateFromPacketTransport = MilTransport_CreateFromPacketTransport;
        api.CreateChannel = MilConnection_CreateChannel;
        api.DestroyChannel = MilConnection_DestroyChannel;
        api.SetReceiveBroadcastMessages = MilChannel_SetReceiveBroadcastMessages;
        api.CreateOrAddRefOnChannel = MilResource_CreateOrAddRefOnChannel;
        api.ReleaseOnChannel = MilResource_ReleaseOnChannel;
        api.DuplicateHandle = MilResource_DuplicateHandle;
        api.SendCommand = MilResource_SendCommand;
        api.BeginCommand = MilChannel_BeginCommand;
        api.AppendCommandData = MilChannel_AppendCommandData;
        api.EndCommand = MilChannel_EndCommand;
        api.CommitChannel = MilChannel_CommitChannel;
        api.SyncFlush = MilComposition_SyncFlush;
        api.PeekNextMessage = MilComposition_PeekNextMessage;
        api.WaitForNextMessage = MilComposition_WaitForNextMessage;
        api.SendSyncCommand = MilChannel_SendSyncCommand;
        api.GetMarshalType = MilChannel_GetMarshalType;
        api.HandleSfmEventOnPartition = MilConnection_HandleSfmEventOnPartition;
        api.ClearSfmEventOnPartition = MilConnection_ClearSfmEventOnPartition;
        api.TransportRelease = MilTransport_Release;
        return api;
    }

    void EnsureOurLock()
    {
        if (!g_csCompositionEngine.IsInitialized())
            g_csCompositionEngine.Init();
    }

    // A growing byte log.
    struct ByteLog
    {
        BYTE *pb = nullptr;
        size_t cb = 0;
        size_t cbCapacity = 0;

        void Append(const void *pv, size_t cbAppend)
        {
            if (cb + cbAppend > cbCapacity)
            {
                size_t cbNew = (cb + cbAppend) * 2 + 256;
                BYTE *pbNew = static_cast<BYTE *>(malloc(cbNew));
                if (pb)
                    memcpy(pbNew, pb, cb);
                free(pb);
                pb = pbNew;
                cbCapacity = cbNew;
            }
            memcpy(pb + cb, pv, cbAppend);
            cb += cbAppend;
        }

        ~ByteLog() { free(pb); }
    };

    // The item bytes of a batch (its block list, then its current block).
    void AppendBatchItems(ByteLog *pLog, CMilCommandBatch *pBatch)
    {
        const LIST_ENTRY *pHead = pBatch->GetBlockList();
        for (const LIST_ENTRY *pEntry = pHead->Flink; pEntry != pHead; pEntry = pEntry->Flink)
        {
            const MilDataBlock *pBlock = CONTAINING_RECORD(pEntry, MilDataBlock, link);
            pLog->Append(pBlock->data, pBlock->cbUsed);
        }
        if (pBatch->m_pCurrent)
            pLog->Append(pBatch->m_pCurrent->data, pBatch->m_pCurrent->cbUsed);
    }

    // A transport that records every packet and answers like a server: the version reply, a SyncFlushReply for each
    // SYNCFLUSH, and a SyncReply before the flush reply of a CHANNEL_REQUESTTIER. A same-process batch (type 8) is
    // logged as the type-7 packet it would be, and freed.
    class CRecordingTransport : public IMilCommandTransport
    {
    public:
        explicit CRecordingTransport(MilMarshalType::Enum marshalType) : m_marshalType(marshalType) {}

        HRESULT PostPacket(UCE_RDP_HEADER *pPacket) override
        {
            if (pPacket->cmdType == MilRdpControl::BatchPointer)
            {
                CMilCommandBatch *pBatch = *reinterpret_cast<CMilCommandBatch **>(reinterpret_cast<BYTE *>(pPacket) + 16);
                ByteLog items;
                AppendBatchItems(&items, pBatch);
                MilRequestPacket header = {};
                header.header.cmdType = MilRdpControl::Batch;
                header.header.cbSize = static_cast<UINT>(16 + items.cb);
                header.param1 = reinterpret_cast<MilRequestPacket *>(pPacket)->param1;
                m_log.Append(&header, sizeof(header));
                m_log.Append(items.pb, items.cb);
                FreeBatch(pBatch);
                Answer(header.param1, items.pb, items.cb);
                return S_OK;
            }

            m_log.Append(pPacket, pPacket->cbSize);
            if (pPacket->cmdType == MilRdpControl::VersionRequest)
                CTransportCmdPacker::PostVersionReplyNotification(m_pSink, true);
            else if (pPacket->cmdType == MilRdpControl::Batch)
                Answer(reinterpret_cast<MilRequestPacket *>(pPacket)->param1, reinterpret_cast<BYTE *>(pPacket) + 16,
                       pPacket->cbSize - 16);
            return S_OK;
        }

        HRESULT Open(IMilNotificationTransport *pNotify) override
        {
            m_pSink = pNotify;
            return S_OK;
        }
        void Close() override { m_fClosed = true; }
        bool IsTransportConnected() override { return true; }
        MilMarshalType::Enum GetMarshalType() override { return m_marshalType; }
        ULONG AddRef() override { return InterlockedIncrement(&m_cRef); }
        ULONG Release() override { return InterlockedDecrement(&m_cRef); }

        // A notification to the client (type 10 to a channel, 11 broadcast).
        void Notify(MilRdpControl::Enum type, UINT channelId, MilMessageClass::Enum messageClass, UINT value)
        {
            UCE_RDP_HEADER *pPacket = nullptr;
            MIL_MESSAGE *pMessage = nullptr;
            CTransportCmdPacker::AllocateNotification(type, messageClass, 0, &pPacket, &pMessage, nullptr);
            reinterpret_cast<MilNotificationPacket *>(pPacket)->channelId = channelId;
            pMessage->reply.hr = static_cast<HRESULT>(value);
            pMessage->reply.cbData = value * 3;
            m_pSink->PostMessageToClient(pPacket);
            GpFree(pPacket);
        }

        ByteLog m_log;
        IMilNotificationTransport *m_pSink = nullptr;
        MilMarshalType::Enum m_marshalType;
        volatile LONG m_cRef = 1;
        bool m_fClosed = false;

    private:
        void Answer(UINT channelId, const BYTE *pbItems, size_t cbItems)
        {
            size_t at = 0;
            while (at + 8 <= cbItems)
            {
                UINT cbItem = *reinterpret_cast<const UINT *>(pbItems + at);
                UINT opcode = *reinterpret_cast<const UINT *>(pbItems + at + 4);
                if (opcode == MilCmdChannelRequestTier)
                    Notify(MilRdpControl::ChannelNotification, channelId, MilMessageClass::SyncReply, 0);
                if (opcode == MilCmdTransportSyncFlush)
                    Notify(MilRdpControl::ChannelNotification, channelId, MilMessageClass::SyncFlushReply, 0);
                if (cbItem < 8)
                    break;
                at += cbItem;
            }
        }
    };

    // What a scenario returns besides the packets.
    struct ScenarioResults
    {
        HRESULT rgHr[64];
        UINT rgValue[64];
        UINT cHr = 0;
        UINT cValue = 0;

        void Hr(HRESULT hr) { rgHr[cHr++] = hr; }
        void Value(UINT value) { rgValue[cValue++] = value; }
    };

    struct ConnectionHandles
    {
        HMIL_CONNECTION__ *pConnection = nullptr;
        MIL_CHANNEL__ *pChannel1 = nullptr;
        MIL_CHANNEL__ *pChannel2 = nullptr;
    };

    // The channel and resource calls of a client, on an open connection. pTransport (when given) injects
    // notifications.
    void RunChannelScenario(const MilApi &api, ConnectionHandles *pHandles, CRecordingTransport *pTransport,
                            ScenarioResults *pResults)
    {
        HMIL_CONNECTION__ *pConnection = pHandles->pConnection;
        MIL_CHANNEL__ *pChannel1 = nullptr;
        MIL_CHANNEL__ *pChannel2 = nullptr;
        pResults->Hr(api.CreateChannel(pConnection, nullptr, &pChannel1));
        pResults->Hr(api.CreateChannel(pConnection, pChannel1, &pChannel2));
        pHandles->pChannel1 = pChannel1;
        pHandles->pChannel2 = pChannel2;
        pResults->Hr(api.SetReceiveBroadcastMessages(pChannel2, true));

        MilMarshalType::Enum marshalType = static_cast<MilMarshalType::Enum>(0);
        pResults->Hr(api.GetMarshalType(pChannel1, &marshalType));
        pResults->Value(marshalType);

        UINT h1 = 0, h2 = 0, h3 = 0;
        pResults->Hr(api.CreateOrAddRefOnChannel(pChannel1, TYPE_DOUBLERESOURCE, &h1));
        pResults->Hr(api.CreateOrAddRefOnChannel(pChannel1, TYPE_DOUBLERESOURCE, &h1));
        pResults->Hr(api.CreateOrAddRefOnChannel(pChannel1, TYPE_RENDERDATA, &h3));
        pResults->Value(h1);
        pResults->Value(h3);

        struct
        {
            UINT type;
            UINT handle;
            double value;
        } doubleCommand = { MilCmdDoubleResource, h1, 1.5 };
        pResults->Hr(api.SendCommand(&doubleCommand, sizeof(doubleCommand), pChannel1));

        UINT renderData[3] = { MilCmdRenderData, h3, 12 };
        // One render-data record {size, instruction, 0} of an instruction the server skips (layer 5 parses it).
        UINT payload[3] = { 12, 0x7F, 0 };
        pResults->Hr(api.BeginCommand(pChannel1, renderData, sizeof(renderData), sizeof(payload)));
        pResults->Hr(api.AppendCommandData(pChannel1, payload, sizeof(payload)));
        pResults->Hr(api.EndCommand(pChannel1));
        // EndCommand without BeginCommand.
        pResults->Hr(api.EndCommand(pChannel1));

        pResults->Hr(api.DuplicateHandle(pChannel1, h1, pChannel2, &h2));
        pResults->Value(h2);

        int fDeleted = -1;
        pResults->Hr(api.ReleaseOnChannel(pChannel1, h1, &fDeleted));
        pResults->Value(fDeleted);
        pResults->Hr(api.ReleaseOnChannel(pChannel1, h1, &fDeleted));
        pResults->Value(fDeleted);
        pResults->Hr(api.ReleaseOnChannel(pChannel1, 0, &fDeleted));     // handle 0: E_INVALIDARG

        pResults->Hr(api.CommitChannel(pChannel1));
        pResults->Hr(api.CommitChannel(pChannel2));
        pResults->Hr(api.SyncFlush(pChannel1));

        // A handle freed by the commit is reused.
        UINT h4 = 0;
        pResults->Hr(api.CreateOrAddRefOnChannel(pChannel1, TYPE_SOLIDCOLORBRUSH, &h4));
        pResults->Value(h4);
        pResults->Hr(api.CommitChannel(pChannel1));

        if (pTransport)
        {
            pTransport->Notify(MilRdpControl::ChannelNotification, 1, MilMessageClass::RenderStatusChange, 7);
            pTransport->Notify(MilRdpControl::BroadcastNotification, 0, MilMessageClass::TierChange, 9);
        }
        MIL_MESSAGE message;
        int fRetrieved = -1;
        for (int i = 0; i < 2; i++)
        {
            memset(&message, 0xCC, sizeof(message));
            pResults->Hr(api.PeekNextMessage(pChannel1, &message, sizeof(message), &fRetrieved));
            pResults->Value(fRetrieved);
            pResults->Value(message.type);
            pResults->Value(message.reply.hr);
            memset(&message, 0xCC, sizeof(message));
            pResults->Hr(api.PeekNextMessage(pChannel2, &message, 20, &fRetrieved));
            pResults->Value(fRetrieved);
            pResults->Value(message.type);
            pResults->Value(message.reply.hr);
        }

        DWORD dwResult = 0;
        pResults->Hr(api.WaitForNextMessage(pChannel1, 0, nullptr, FALSE, 0, &dwResult));
        pResults->Value(dwResult);

        if (pTransport)
        {
            UINT requestTier[2] = { MilCmdChannelRequestTier, 0 };
            memset(&message, 0xCC, sizeof(message));
            pResults->Hr(api.SendSyncCommand(requestTier, sizeof(requestTier), pChannel1, &message, sizeof(message)));
            pResults->Value(message.type);
        }

        pResults->Hr(api.HandleSfmEventOnPartition(pConnection, pChannel1));
        pResults->Hr(api.ClearSfmEventOnPartition(pConnection, pChannel1));
    }
}

namespace
{
    // The server objects behind a client connection made over a cross-thread transport.
    CConnectionContext *ServerContext(HMIL_CONNECTION__ *pConnection)
    {
        CMilConnection *pMilConnection = reinterpret_cast<CMilConnection *>(pConnection);
        return static_cast<CMilCrossThreadTransport *>(pMilConnection->GetTransport())->GetConnectionContext();
    }

    // The item bytes the server's compositions received, per channel (CComposition::s_pfnBatchObserver).
    struct ObservedChannel
    {
        IMilServerChannel *pChannel;
        ByteLog items;
    };
    ObservedChannel s_rgObserved[8];
    UINT s_cObserved;

    void ObserveBatch(CComposition *pComposition, CMilCommandBatch *pBatch)
    {
        UNREFERENCED_PARAMETER(pComposition);
        IMilServerChannel *pChannel = pBatch->GetChannelPtr();
        UINT i = 0;
        while (i < s_cObserved && s_rgObserved[i].pChannel != pChannel)
            i++;
        if (i == s_cObserved)
        {
            if (s_cObserved == ARRAYSIZE(s_rgObserved))
                return;
            s_rgObserved[s_cObserved++].pChannel = pChannel;
        }
        AppendBatchItems(&s_rgObserved[i].items, pBatch);
    }

    void StartObserving()
    {
        for (UINT i = 0; i < s_cObserved; i++)
        {
            free(s_rgObserved[i].items.pb);
            s_rgObserved[i] = ObservedChannel();
        }
        s_cObserved = 0;
        CComposition::s_pfnBatchObserver = ObserveBatch;
    }

    void ServerItems(CConnectionContext *pContext, UINT channelId, ByteLog *pLog)
    {
        SERVER_CHANNEL_HANDLE_ENTRY *pEntry = nullptr;
        if (FAILED(pContext->m_channelTable.GetServerChannelTableEntry(channelId, &pEntry)))
            return;
        for (UINT i = 0; i < s_cObserved; i++)
        {
            if (s_rgObserved[i].pChannel == static_cast<IMilServerChannel *>(pEntry->pChannel))
                pLog->Append(s_rgObserved[i].items.pb, s_rgObserved[i].items.cb);
        }
    }

    // Cross-thread batches are processed by the partition's worker: waits (up to 5 s) until the compositions of the
    // context's channels have no work left.
    void WaitForPartitionsIdle(CConnectionContext *pContext)
    {
        const DWORD work = PartitionState_HasWork;
        for (UINT channelId = 1; channelId <= 2; channelId++)
        {
            SERVER_CHANNEL_HANDLE_ENTRY *pEntry = nullptr;
            if (FAILED(pContext->m_channelTable.GetServerChannelTableEntry(channelId, &pEntry)) || !pEntry->pComposition)
                continue;
            for (UINT i = 0; i < 5000 && (pEntry->pComposition->m_state & work); i++)
                Sleep(1);
            CHECK_EQ(pEntry->pComposition->m_state & work, 0u);
        }
    }

    // The type-7 packets of a channel in a recording transport's log: their items.
    void LoggedItems(const ByteLog &log, UINT channelId, ByteLog *pItems)
    {
        size_t at = 0;
        while (at + 16 <= log.cb)
        {
            const MilRequestPacket *pPacket = reinterpret_cast<const MilRequestPacket *>(log.pb + at);
            if (pPacket->header.cmdType == MilRdpControl::Batch && pPacket->param1 == channelId)
                pItems->Append(log.pb + at + 16, pPacket->header.cbSize - 16);
            at += pPacket->header.cbSize;
        }
    }

    void RunServerEndToEnd(MilMarshalType::Enum marshalType)
    {
        EnsureOurLock();
        // Cross-thread compositions process their batches on the partition manager's worker (layer 6).
        CHECK_EQ(MilCompositionEngine_InitializePartitionManager(0, nullptr, MilScheduleType::Thread), S_OK);
        HMIL_CONNECTIONMANAGER__ *pManager = nullptr;
        CHECK_EQ(MilTransport_InitializeConnectionManager(nullptr, &pManager), S_OK);
        if (!pManager)
            return;

        // The client: MilTransport_Create for cross-thread, a packet transport for the remote marshal type.
        ConnectionHandles handles;
        if (marshalType == MilMarshalType::CrossThread)
        {
            MIL_TRANSPORT_PARAMETERS parameters = {};
            parameters.type = 1;
            parameters.marshalType = marshalType;
            parameters.generation = 5;
            parameters.fIsDwm = TRUE;
            CHECK_EQ(MilTransport_Create(pManager, &parameters, sizeof(parameters), &handles.pConnection), S_OK);
            // Wrong sizes.
            HMIL_CONNECTION__ *pBad = nullptr;
            CHECK_EQ(MilTransport_Create(pManager, &parameters, 16, &pBad), E_INVALIDARG);
            CHECK_EQ(MilTransport_Create(pManager, &parameters, 40, &pBad), E_INVALIDARG);
            CHECK_EQ(MilTransport_Create(pManager, nullptr, 32, &pBad), E_INVALIDARG);
        }
        else
        {
            HMIL_COMMANDTRANSPORT__ *pTransport = nullptr;
            CHECK_EQ(MilCrossThreadPacketTransport_Create(pManager, marshalType, &pTransport), S_OK);
            CHECK_EQ(MilTransport_CreateFromPacketTransport(pManager, pTransport, &handles.pConnection), S_OK);
            MilCommandTransport_Release(pTransport);
        }
        if (!handles.pConnection)
            return;

        CConnectionContext *pContext = ServerContext(handles.pConnection);
        StartObserving();
        CHECK(pContext->m_fConnected);
        CHECK_EQ(pContext->m_marshalType, marshalType);
        CHECK_EQ(pContext->GetGeneration(), marshalType == MilMarshalType::CrossThread ? 5u : 0u);

        // The same channel calls with a recording transport give the expected item streams.
        CRecordingTransport recording(marshalType);
        ConnectionHandles recordingHandles;
        MilApi api = OurApi();
        ScenarioResults recordingResults, serverResults;
        api.CreateFromPacketTransport(reinterpret_cast<HMIL_CONNECTIONMANAGER__ *>(1),
                                      reinterpret_cast<HMIL_COMMANDTRANSPORT__ *>(
                                          static_cast<IMilCommandTransport *>(&recording)),
                                      &recordingHandles.pConnection);
        RunChannelScenario(api, &recordingHandles, nullptr, &recordingResults);
        RunChannelScenario(api, &handles, nullptr, &serverResults);
        WaitForPartitionsIdle(pContext);

        CHECK_EQ(recordingResults.cHr, serverResults.cHr);
        for (UINT i = 0; i < recordingResults.cHr && i < serverResults.cHr; i++)
            CHECK_EQ(recordingResults.rgHr[i], serverResults.rgHr[i]);
        for (UINT i = 0; i < recordingResults.cValue && i < serverResults.cValue; i++)
            CHECK_EQ(recordingResults.rgValue[i], serverResults.rgValue[i]);

        for (UINT channelId = 1; channelId <= 2; channelId++)
        {
            ByteLog expected, received;
            LoggedItems(recording.m_log, channelId, &expected);
            ServerItems(pContext, channelId, &received);
            CHECK_EQ(expected.cb, received.cb);
            CHECK(expected.cb == received.cb && SameBits(expected.pb, received.pb, expected.cb));
        }

        // The server's handle tables: channel 1 has the render data (h3) and the brush (h4); channel 2 the duplicate of
        // the double (h2), which survived the release on channel 1 (h1).
        UINT h1 = serverResults.rgValue[1], h3 = serverResults.rgValue[2], h2 = serverResults.rgValue[3];
        UINT h4 = serverResults.rgValue[6];
        CHECK_EQ(h1, 1u);
        CHECK_EQ(h3, 2u);
        CHECK_EQ(h2, 1u);
        CHECK_EQ(h4, 3u);
        SERVER_CHANNEL_HANDLE_ENTRY *pEntry1 = nullptr;
        SERVER_CHANNEL_HANDLE_ENTRY *pEntry2 = nullptr;
        CHECK_EQ(pContext->m_channelTable.GetServerChannelTableEntry(1, &pEntry1), S_OK);
        CHECK_EQ(pContext->m_channelTable.GetServerChannelTableEntry(2, &pEntry2), S_OK);
        if (pEntry1 && pEntry2)
        {
            CMilSlaveHandleTable *pTable1 = pEntry1->pChannel->GetChannelTable();
            CMilSlaveHandleTable *pTable2 = pEntry2->pChannel->GetChannelTable();
            CHECK(pTable1->GetResource(h3, TYPE_RENDERDATA) != nullptr);
            CHECK(pTable1->GetResource(h3, TYPE_VISUAL) == nullptr);
            CHECK(pTable1->GetResource(h4, TYPE_SOLIDCOLORBRUSH) != nullptr);
            CHECK(pTable1->GetResource(h1, TYPE_DOUBLERESOURCE) == nullptr);
            CHECK(pTable2->GetResource(h2, TYPE_DOUBLERESOURCE) != nullptr);
            // Channel 2 shares channel 1's composition (it was created with channel 1 as its parent).
            CHECK(pEntry1->pComposition == pEntry2->pComposition);
            CHECK_EQ(pEntry2->parentChannelId, 1u);
        }

        CHECK_EQ(MilConnection_DestroyChannel(recordingHandles.pChannel2), S_OK);
        CHECK_EQ(MilConnection_DestroyChannel(recordingHandles.pChannel1), S_OK);
        MilTransport_Release(recordingHandles.pConnection);

        CHECK_EQ(MilConnection_DestroyChannel(handles.pChannel2), S_OK);
        CHECK_EQ(MilConnection_DestroyChannel(handles.pChannel1), S_OK);
        CHECK_EQ(pContext->m_cChannels, 0u);
        CHECK_EQ(MilTransport_DisconnectTransport(handles.pConnection), S_OK);
        CHECK_EQ(MilTransport_ShutDownConnectionManager(pManager), S_OK);
        CHECK_EQ(MilCompositionEngine_DeinitializePartitionManager(), S_OK);
        CComposition::s_pfnBatchObserver = nullptr;
    }
}

TEST(ServerEndToEnd_CrossThread)
{
    RunServerEndToEnd(MilMarshalType::CrossThread);
}

TEST(ServerEndToEnd_Remote)
{
    RunServerEndToEnd(MilMarshalType::Remote);
}

// The host-event broadcast reaches the DWM's connection (hello flag 1) as a type-11 packet.
TEST(ServerEndToEnd_HostEvent)
{
    EnsureOurLock();
    CHECK_EQ(MilCompositionEngine_InitializePartitionManager(0, nullptr, MilScheduleType::Thread), S_OK);
    HMIL_CONNECTIONMANAGER__ *pManager = nullptr;
    CHECK_EQ(MilTransport_InitializeConnectionManager(nullptr, &pManager), S_OK);
    MIL_TRANSPORT_PARAMETERS parameters = {};
    parameters.type = 1;
    parameters.fIsDwm = TRUE;
    HMIL_CONNECTION__ *pConnection = nullptr;
    CHECK_EQ(MilTransport_Create(pManager, &parameters, sizeof(parameters), &pConnection), S_OK);
    MIL_CHANNEL__ *pChannel = nullptr;
    CHECK_EQ(MilConnection_CreateChannel(pConnection, nullptr, &pChannel), S_OK);
    CHECK_EQ(MilChannel_SetReceiveBroadcastMessages(pChannel, true), S_OK);

    CHECK_EQ(MilConnectionManager_NotifyHostEvent(pManager, MilMessageClass::HostEvent15, 42), S_OK);
    MIL_MESSAGE message;
    int fRetrieved = 0;
    CHECK_EQ(MilComposition_PeekNextMessage(pChannel, &message, sizeof(message), &fRetrieved), S_OK);
    CHECK_EQ(fRetrieved, 1);
    CHECK_EQ(message.type, MilMessageClass::HostEvent15);
    CHECK_EQ(*reinterpret_cast<long *>(message.data), 42);

    CHECK_EQ(MilConnection_DestroyChannel(pChannel), S_OK);
    CHECK_EQ(MilTransport_DisconnectTransport(pConnection), S_OK);
    CHECK_EQ(MilTransport_ShutDownConnectionManager(pManager), S_OK);
    CHECK_EQ(MilCompositionEngine_DeinitializePartitionManager(), S_OK);
}
