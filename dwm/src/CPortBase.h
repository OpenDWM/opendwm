#pragma once

// docs/CPortBase.md: a serial LPC server on one thread. Routes messages, tracks connections and counts them per process.

#include <stddef.h>

#include "CGenericTableMap.h"
#include "DynArrayImpl.h"
#include "LpcTypes.h"
#include "WPF.h"

class CPortMessage;

class CPortBase
{
public:
    DECLARE_PROCESS_HEAP_DELETE

    static const LONG MILINSTRUMENTATIONHRESULTLIST[8];     // 0x10001B670

    CPortBase();

    // Vtable 0x100015080: the deleting destructor, then these, in this order.
    virtual ~CPortBase();
    virtual HRESULT ProcessConnect(CPortMessage *pMessage, bool *pfConnected) = 0;
    virtual HRESULT ProcessCommand(CPortMessage *pMessage, const PORT_CONTEXT *pContext) = 0;
    virtual HRESULT ProcessDisconnect(PORT_CONTEXT *pContext, bool fLastOfProcess) = 0;
    virtual HRESULT ReplyToSyncMsg(PORT_MESSAGE *pMsg, bool fWriteStopEvent) = 0;
    virtual HRESULT WaitForMultipleObjects(DWORD *pdwIndex);

    HRESULT StartPortThread(HANDLE hPort, bool fUnused);
    HRESULT StopPortThread(bool fUnused);
    void ClosePort();
    HRESULT WaitOnPortThread();
    HRESULT PortThreadInternal();
    HRESULT RoutePacket(CPortMessage *pMessage, PORT_CONTEXT *pContext, int &fContinue);

protected:
    // PROTOCOL: wProtocolMajor/Minor are the connection's OpenDWM protocol version (docs/protocol.md), 0.0 for none.
    HRESULT PortCompleteConnect(PORT_MESSAGE *pMsg, void *pvClient, USHORT wProtocolMajor = 0, USHORT wProtocolMinor = 0);
    void PortCompleteDisconnect(PORT_CONTEXT *pContext);

    int m_fThreadRunning;       // +0x08
    HANDLE m_hPort;             // +0x10 the connection port
    HANDLE m_hThread;           // +0x18

private:
    struct CLIENTMAPELEMENT
    {
        DWORD dwProcessId;
        LONG cConnections;
    };

    static DWORD WINAPI PortThread(void *pv);
    static void LayoutCheck();

    HRESULT InternalProcessCommand(CPortMessage *pMessage, const PORT_CONTEXT *pContext, int &fContinue);
    void InternalProcessConnect(CPortMessage *pMessage);
    void InternalProcessDisconnect(PORT_CONTEXT *pContext);
    void RemoveClient(PORT_CONTEXT *pContext);

    DynArrayUntracked<PORT_CONTEXT *> m_rgClients;  // +0x20
    RTL_GENERIC_TABLE m_clientMap;                  // +0x40
};
static_assert(sizeof(CPortBase) == 0x88, "CPortBase layout");
