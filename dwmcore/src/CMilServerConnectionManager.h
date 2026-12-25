#pragma once

// docs/CMilServerConnectionManager.md: the server's connections (CConnectionContext), the surface manager they share,
// and the host connection. Owned by CMilConnectionManager (+0x20) and referenced by every transport and connection
// (its count at +0x38).

#include "DynArray.h"
#include "milcore.h"

class CConnectionContext;
class CWindowManager;
struct IMilNotificationTransport;
struct IMilRedirectedGDISurfaceManager;

class CMilServerConnectionManager
{
public:
    DECLARE_PROCESS_HEAP_DELETE

    CMilServerConnectionManager();
    virtual ~CMilServerConnectionManager();     // vtable 0x7FF4E17FB10: the deleting destructor only

    HRESULT InitializeConnectionManager(IMilRedirectedGDISurfaceManager *pSurfaceManager);
    HRESULT OpenConnection(MilMarshalType::Enum marshalType, IMilNotificationTransport *pTransport,
                           CConnectionContext **ppConnection);
    HRESULT GetWindowManagerForGeneration(DWORD generation, CConnectionContext *pConnection,
                                          CWindowManager **ppWindowManager);
    HRESULT NotifyHostedDwmOfHostEvent(const UCE_RDP_HEADER *pPacket);
    CConnectionContext *GetHostConnection();
    void SetHostConnection(CConnectionContext *pConnection);

    // The reference count at +0x38 (inlined by every holder).
    void AddRef() { InterlockedIncrement(&m_cRef); }
    void Release()
    {
        if (InterlockedExchangeAdd(&m_cRef, -1) == 1)
            delete this;
    }

    // Inlined in ~CConnectionContext: removes the connection from the list.
    void RemoveConnection(CConnectionContext *pConnection);

private:
    HRESULT FindConnectionIndex(DWORD generation, UINT *pIndex);
    HRESULT FindDwmConnection(CConnectionContext **ppConnection);

    DynArray<CConnectionContext *> m_connections;           // +0x08 not references
    IMilRedirectedGDISurfaceManager *m_pSurfaceManager;     // +0x28 a reference
    CConnectionContext *m_pHostConnection;                  // +0x30 not a reference
    volatile LONG m_cRef;                                   // +0x38
};
static_assert(sizeof(CMilServerConnectionManager) == 0x40, "CMilServerConnectionManager layout");
