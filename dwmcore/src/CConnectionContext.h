#pragma once

// docs/CConnectionContext.md: the server end of one client connection. Receives the client's packets
// (SendPacketToConnection), owns the connection's server channels, and sends notifications back through the client's
// notification transport (PostMessageToClient, which is also what the server channels post through).

#include "CMILCOMBase.h"
#include "CMilServerChannelTable.h"
#include "CCriticalSection.h"
#include "IMilNotificationTransport.h"

class CComposition;
class CMilCommandBatch;
class CMilServerChannel;
class CMilServerConnectionManager;
class CWindowManager;
class IMilServerChannel;
struct IMilRedirectedGDISurfaceManager;

class CConnectionContext : public IMilNotificationTransport, public CMILCOMBase
{
public:
    CConnectionContext(MilMarshalType::Enum marshalType, IMilNotificationTransport *pTransport,
                       IMilRedirectedGDISurfaceManager *pSurfaceManager, CMilServerConnectionManager *pManager);
    ~CConnectionContext() override;

    // IUnknown and CMILCOMBase (the folded thunks 0x7FF4E140930/0x7FF4E0B1274/0x7FF4E0B1284 and
    // 0x7FF4E140920/0x7FF4E140910/0x7FF4E141170 in the original's vtables 0x7FF4E1764E8 and 0x7FF4E17FB18).
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void **ppv) override { return InternalQueryInterface(riid, ppv); }
    ULONG STDMETHODCALLTYPE AddRef() override { return InternalAddRef(); }
    ULONG STDMETHODCALLTYPE Release() override { return InternalRelease(); }
    HRESULT HrFindInterface(REFIID riid, void **ppv) override;

    // IMilNotificationTransport
    HRESULT PostMessageToClient(const UCE_RDP_HEADER *pPacket) override;
    HRESULT GetMarshalType(MilMarshalType::Enum *pType) override;
    virtual HRESULT RemoveChannelFromTable(UINT channelId);         // +0x28

    HRESULT Initialize();
    HRESULT SendPacketToConnection(const UCE_RDP_HEADER *pPacket, const void *pvData, UINT cbData);
    void Close();
    HRESULT ShutDownAllChannels();
    CWindowManager *GetWindowManager();

    DWORD GetGeneration() const { return m_generation; }
    BOOL IsDwmConnection() const { return m_fIsDwm; }

private:
    HRESULT SendBatchToChannel(UINT channelId, CMilCommandBatch *pBatch);
    HRESULT SendDataToChannel(UINT channelId, const void *pvData, UINT cbData);
    HRESULT GetServerChannel(UINT channelId, IMilServerChannel **ppChannel);
    HRESULT GetOwningComposition(UINT parentChannelId, IMilRedirectedGDISurfaceManager *pSurfaceManager,
                                 CComposition **ppComposition);
    HRESULT OpenChannel(UINT channelId, UINT parentChannelId);
    HRESULT AssignChannelInTable(UINT channelId, UINT parentChannelId, CMilServerChannel *pChannel,
                                 CComposition *pComposition);
    HRESULT CloseChannel(UINT channelId);
    HRESULT CloseChannelForced(UINT channelId, int fLast);
    HRESULT HandleSFMEvent(UINT channelId, int fSet);
    HRESULT OnVersionRequest();
    HRESULT OnVersionAnnouncement(ULONG version);
    HRESULT EnsureRecorder();

public:
    UINT m_cChannels;                                   // +0x18
    CMilCommandBatch *m_pRecorder;                      // +0x20 CloseChannelForced's batch
    HANDLE m_hFlushEvent;                               // +0x28 CloseChannelForced waits on it
    CMilServerChannelTable m_channelTable;              // +0x30
    CWindowManager *m_pWindowManager;                   // +0x50 of the connection's generation (a reference)
    IMilNotificationTransport *m_pTransport;            // +0x58 the client's notification transport (a reference)
    CCriticalSection m_lock;                            // +0x60 sending
    BOOL m_fConnected;                                  // +0x90
    IMilRedirectedGDISurfaceManager *m_pSurfaceManager; // +0x98 a reference
    CMilServerConnectionManager *m_pManager;            // +0xA0 a reference (its count at +0x38)
    MilMarshalType::Enum m_marshalType;                 // +0xA8
    DWORD m_generation;                                 // +0xAC the hello's generation
    BOOL m_fIsDwm;                                      // +0xB0 hello flag 1
    BOOL m_fIsHost;                                     // +0xB4 hello flag 2
};
static_assert(offsetof(CConnectionContext, m_cChannels) == 0x18, "CConnectionContext layout");
static_assert(offsetof(CConnectionContext, m_pRecorder) == 0x20, "CConnectionContext layout");
static_assert(offsetof(CConnectionContext, m_channelTable) == 0x30, "CConnectionContext layout");
static_assert(offsetof(CConnectionContext, m_pWindowManager) == 0x50, "CConnectionContext layout");
static_assert(offsetof(CConnectionContext, m_pTransport) == 0x58, "CConnectionContext layout");
static_assert(offsetof(CConnectionContext, m_lock) == 0x60, "CConnectionContext layout");
static_assert(offsetof(CConnectionContext, m_fConnected) == 0x90, "CConnectionContext layout");
static_assert(offsetof(CConnectionContext, m_marshalType) == 0xA8, "CConnectionContext layout");
static_assert(offsetof(CConnectionContext, m_fIsHost) == 0xB4, "CConnectionContext layout");
static_assert(sizeof(CConnectionContext) == 0xB8, "CConnectionContext layout");
