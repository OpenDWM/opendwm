#pragma once

// The server end of a channel as the composition sees it (docs/CMilServerChannel.md): IMilChannelNotification (the
// replies), IMilBatchDevice (where a batch goes; also implemented by CMilConnection on the client side and by the
// compositions), and IMilServerChannel, which is both (IMilServerChannel::`vftable' 0x7FF4E17FA50 / CMilServerChannel).

#include "milcore.h"

class CMilCommandBatch;
class CMilSlaveHandleTable;
class CComposition;

// Vtables: CMilServerChannel {for IMilBatchDevice} 0x7FF4E17E708, CMilConnection {for IMilBatchDevice} 0x7FF4E17E780,
// CComposition {for IMilBatchDevice} 0x7FF4E17FB50.
struct IMilBatchDevice
{
    virtual ULONG AddRef() = 0;                                         // +0x00
    virtual ULONG Release() = 0;                                        // +0x08
    // Takes the batch: *ppBatch is set to NULL when the device keeps or frees it.
    virtual HRESULT SubmitBatch(CMilCommandBatch **ppBatch) = 0;        // +0x10
};

// CMilServerChannel {for IMilChannelNotification} 0x7FF4E17E6D8.
struct IMilChannelNotification
{
    virtual HRESULT PostMessageToChannel(const MIL_MESSAGE *pMessage) = 0;      // +0x00
    virtual void SignalFinishedFlush(HRESULT hr) = 0;                           // +0x08
    virtual CMilSlaveHandleTable *GetChannelTable() = 0;                        // +0x10
    virtual CComposition *GetComposition() = 0;                                 // +0x18
    virtual void SetServerSideFlushEvent(HANDLE hEvent) = 0;                    // +0x20
    virtual MilMarshalType::Enum GetMarshalType() = 0;                          // +0x28
};

// The IMilChannelNotification view is the primary (+0x00), the IMilBatchDevice view +0x08.
class IMilServerChannel : public IMilChannelNotification, public IMilBatchDevice
{
public:
    IMilBatchDevice *GetBatchDevice() { return static_cast<IMilBatchDevice *>(this); }
};
