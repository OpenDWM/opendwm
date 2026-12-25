#pragma once

// A same-thread composition with a fake server channel, and command batches for it (CommandTests.cpp's harness, also
// used by GlyphBlurTests.cpp to make glyph caches and runs through the real commands).

#include "Test.h"
#include "milcore.h"
#include "CComposition.h"
#include "CMilExpressionValue.h"
#include "CSameThreadComposition.h"
#include "CMilCommandBatch.h"
#include "CMilSlaveHandleTable.h"
#include "CWindowManager.h"
#include "WPF.h"

#include <string.h>

namespace TestServer
{
// The server end of a channel: records the messages and flushes the composition sends it. An expression's state change
// points at its value, which lasts as long as the call: the record keeps a copy.
class FakeChannel : public IMilServerChannel
{
public:
    HRESULT PostMessageToChannel(const MIL_MESSAGE *pMessage) override
    {
        if (m_cMessages < ARRAYSIZE(m_rgMessages))
        {
            MIL_MESSAGE &message = m_rgMessages[m_cMessages];
            message = *pMessage;
            if (pMessage->type == MilMessageClass::ExpressionStateChange)
            {
                UINT c = GetExpressionTypeChannelCount(pMessage->expressionStateChange.valueType);
                memcpy(m_rgrgfValues[m_cMessages], pMessage->expressionStateChange.pValue, c * sizeof(float));
                message.expressionStateChange.pValue = m_rgrgfValues[m_cMessages];
            }
        }
        m_cMessages++;
        return S_OK;
    }
    void SignalFinishedFlush(HRESULT hr) override
    {
        m_cFlushes++;
        m_hrLastFlush = hr;
    }
    CMilSlaveHandleTable *GetChannelTable() override { return m_pTable; }
    CComposition *GetComposition() override { return m_pComposition; }
    void SetServerSideFlushEvent(HANDLE hEvent) override { UNREFERENCED_PARAMETER(hEvent); }
    MilMarshalType::Enum GetMarshalType() override { return m_marshalType; }
    ULONG AddRef() override { return ++m_cRef; }
    ULONG Release() override { return --m_cRef; }
    HRESULT SubmitBatch(CMilCommandBatch **ppBatch) override
    {
        UNREFERENCED_PARAMETER(ppBatch);
        return E_NOTIMPL;
    }

    LONG m_cRef = 1;
    CMilSlaveHandleTable *m_pTable = nullptr;
    CComposition *m_pComposition = nullptr;
    MilMarshalType::Enum m_marshalType = MilMarshalType::SameThread;
    UINT m_cFlushes = 0;
    HRESULT m_hrLastFlush = S_OK;
    MIL_MESSAGE m_rgMessages[16];
    float m_rgrgfValues[16][16];
    UINT m_cMessages = 0;
};

// A same-thread composition with one attached channel (id 1).
struct Server
{
    CWindowManager *pWindowManager = nullptr;
    CSameThreadComposition *pComposition = nullptr;
    FakeChannel channel;
    bool fReady = false;

    explicit Server(MilMarshalType::Enum marshalType = MilMarshalType::SameThread)
    {
        CHECK_EQ(CWindowManager::Create(nullptr, &pWindowManager), S_OK);
        CHECK_EQ(CSameThreadComposition::Create(marshalType, nullptr, pWindowManager, nullptr, &pComposition), S_OK);
        channel.m_pTable = HeapNew<CMilSlaveHandleTable>();
        if (!pWindowManager || !pComposition || !channel.m_pTable)
            return;
        channel.m_pTable->AddRef();
        channel.m_pComposition = pComposition;
        channel.m_marshalType = marshalType;
        CHECK_EQ(SubmitControl(MilBatchKind::AttachChannel), S_OK);
        fReady = true;
    }

    ~Server()
    {
        if (fReady)
        {
            pComposition->CleanupOnShutdown(true);          // what the composition thread does on the way out
            channel.m_pTable->ReleaseHandleTableEntries(pComposition);
            CHECK_EQ(SubmitControl(MilBatchKind::DetachChannel), S_OK);
        }
        if (channel.m_pTable)
            channel.m_pTable->Release();
        if (pComposition)
            pComposition->Release();
        if (pWindowManager)
            pWindowManager->Release();
    }

    HRESULT SubmitControl(MilBatchKind::Enum kind)
    {
        CMilCommandBatch *pBatch = nullptr;
        HRESULT hr = AllocBatch(0, &pBatch);
        if (FAILED(hr))
            return hr;
        pBatch->m_kind = kind;
        pBatch->m_channelId = 1;
        pBatch->SetChannelPtr(&channel);
        return pComposition->GetBatchDevice()->SubmitBatch(&pBatch);
    }

    CMilSlaveHandleTable *Table() { return channel.m_pTable; }
};

// A batch of commands for a server.
struct Batch
{
    CMilCommandBatch *pBatch = nullptr;

    Batch() { CHECK_EQ(AllocBatch(0, &pBatch), S_OK); }
    ~Batch() { FreeBatch(pBatch); }

    void Add(const void *pvCommand, UINT cbCommand)
    {
        CHECK_EQ(pBatch->EnsureItem(cbCommand), S_OK);
        CHECK_EQ(pBatch->BeginAddEndItem(pvCommand, cbCommand), S_OK);
    }
    void AddWithData(const void *pvCommand, UINT cbCommand, const void *pvData, UINT cbData)
    {
        CHECK_EQ(pBatch->EnsureItem(cbCommand + cbData), S_OK);
        CHECK_EQ(pBatch->BeginItem(), S_OK);
        CHECK_EQ(pBatch->AddItemData(pvCommand, cbCommand), S_OK);
        if (cbData)
            CHECK_EQ(pBatch->AddItemData(pvData, cbData), S_OK);
        CHECK_EQ(pBatch->EndItem(), S_OK);
    }
    void Create(UINT h, MIL_RESOURCE_TYPE type)
    {
        MILCMD_CHANNEL_CREATERESOURCE cmd = { MilCmdChannelCreateResource, h, type };
        Add(&cmd, sizeof(cmd));
    }

    HRESULT Submit(Server &server)
    {
        pBatch->SetChannelPtr(&server.channel);
        HRESULT hr = server.pComposition->GetBatchDevice()->SubmitBatch(&pBatch);
        CHECK(pBatch == nullptr);
        return hr;
    }
};
}
