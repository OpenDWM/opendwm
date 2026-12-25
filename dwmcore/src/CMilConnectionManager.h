#pragma once

// docs/CMilConnectionManager.md: HMIL_CONNECTIONMANAGER__ in the exports (MilTransport_InitializeConnectionManager).
// Holds the surface manager and the server connection manager; reference counted at +0x28.

#include "milcore.h"
#include "WPF.h"

class CMilServerConnectionManager;
struct IMilRedirectedGDISurfaceManager;

class CMilConnectionManager
{
public:
    DECLARE_PROCESS_HEAP_DELETE

    static HRESULT CreateConnectionManager(IMilRedirectedGDISurfaceManager *pSurfaceManager,
                                           CMilConnectionManager **ppManager);

    explicit CMilConnectionManager(IMilRedirectedGDISurfaceManager *pSurfaceManager);
    virtual ~CMilConnectionManager();           // vtable 0x7FF4E17FAE0: the deleting destructor only

    HRESULT InitializeTransportManager();
    HRESULT NotifyHostedDwmOfHostEvent(const UCE_RDP_HEADER *pPacket);

    // MilTransport_ShutDownConnectionManager.
    void Release()
    {
        if (InterlockedExchangeAdd(&m_cRef, -1) == 1)
            delete this;
    }

    CMilServerConnectionManager *GetServerConnectionManager() const { return m_pServerManager; }

private:
    IUnknown *m_pReserved08;                            // +0x08 never set; released by the destructor
    IUnknown *m_pReserved10;                            // +0x10 never set; released by the destructor
    IMilRedirectedGDISurfaceManager *m_pSurfaceManager; // +0x18 a reference
    CMilServerConnectionManager *m_pServerManager;      // +0x20 a reference
    volatile LONG m_cRef;                               // +0x28
};
static_assert(sizeof(CMilConnectionManager) == 0x30, "CMilConnectionManager layout");
