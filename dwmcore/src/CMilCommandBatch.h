#pragma once

// docs/CMilCommandBatch.md: one batch of commands, the item stream plus its routing. The client channel records into
// it; the server queues it (SLIST, CCrossThreadComposition) and walks it with CMilDataBlockReader. 96 bytes (AllocBatch).

#include "CMilDataStreamWriter.h"

class IMilServerChannel;

// What a batch carries (CComposition::ProcessPartitionCommand switches on it). (guess: names)
namespace MilBatchKind
{
    enum Enum
    {
        Commands = 1,
        AttachChannel = 2,              // CConnectionContext::OpenChannel
        DetachChannel = 3,              // CConnectionContext::CloseChannel
        SurfaceNotificationOn = 4,      // CConnectionContext::HandleSFMEvent(fSet)
        SurfaceNotificationOff = 5,
    };
}

class CMilCommandBatch : public CMilDataStreamWriter
{
public:
    CMilCommandBatch();
    ~CMilCommandBatch();

    void SetChannelPtr(IMilServerChannel *pChannel);
    IMilServerChannel *GetChannelPtr() const { return m_pChannel; }

    SLIST_ENTRY m_link;                 // +0x30 the composition's pending-batch list
    UINT m_kind;                        // +0x40 MilBatchKind
    IMilServerChannel *m_pChannel;      // +0x48 AddRef'd through its IMilBatchDevice view
    UINT m_channelId;                   // +0x50
    // PORT10: OpenDWM's, in the original's padding (CCrossThreadComposition::EnqueueBatch).
    bool m_fOrdered;                    // +0x54 holds a command whose order with the applications' batches matters
    UINT64 m_sequence;                  // +0x58 its place in the composition's queue (from 1)
};
static_assert(offsetof(CMilCommandBatch, m_link) == 0x30, "CMilCommandBatch layout");
static_assert(offsetof(CMilCommandBatch, m_kind) == 0x40, "CMilCommandBatch layout");
static_assert(offsetof(CMilCommandBatch, m_pChannel) == 0x48, "CMilCommandBatch layout");
static_assert(offsetof(CMilCommandBatch, m_channelId) == 0x50, "CMilCommandBatch layout");
static_assert(offsetof(CMilCommandBatch, m_sequence) == 0x58, "CMilCommandBatch layout");
static_assert(sizeof(CMilCommandBatch) == 0x60, "CMilCommandBatch layout");

HRESULT AllocBatch(UINT cbInitial, CMilCommandBatch **ppBatch);
void FreeBatch(CMilCommandBatch *pBatch);
