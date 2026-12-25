#pragma once

// docs/CPortClient.md (../dwm/docs/CPortClient.md for the class; this file's notes for this build): the client end of
// an LPC port. Copied from ../dwm/src/CPortClient.h and checked against this binary, an SP1 build compiled separately:
// the constructor's view arguments are real here, and ConnectWithName never sends connection information.

#include <stddef.h>

#include "LpcTypes.h"
#include "WPF.h"

class CPortClient
{
public:
    DECLARE_PROCESS_HEAP_DELETE

    static const LONG MILINSTRUMENTATIONHRESULTLIST[8];     // 0x7FF70F6BB30

    CPortClient(UINT cbClientView, HANDLE hSection);
    virtual ~CPortClient();

    HRESULT ConnectWithName(const WCHAR *pszPort, const WCHAR *pszConnectionInfo);
    // PROTOCOL: ConnectWithName's connect with binary connection information (docs/protocol.md). The server may answer
    // over it: on success *pcbInfo bytes of its answer are in pvInfo.
    HRESULT ConnectWithInfo(const WCHAR *pszPort, void *pvInfo, ULONG *pcbInfo);
    void Disconnect();
    bool IsConnected();

    HRESULT SendSimpleAsyncRequest(ULONG uCommand);
    HRESULT SendComplexAsyncRequest(ULONG uCommand, const void *pvData, SHORT cbData);
    HRESULT SendComplexSyncRequest(ULONG uCommand, const void *pvData, SHORT cbData, void *pvReply, SHORT cbReply,
                                   LONG *phrReply);

private:
    static void LayoutCheck();

    NTSTATUS CheckStatus(NTSTATUS status);
    HRESULT ConnectWithNameNative(const WCHAR *pszPort, const WCHAR *pszConnectionInfo);
    HRESULT SendSimpleAsyncRequestWow64(ULONG uCommand);
    HRESULT SendComplexAsyncRequestWow64(ULONG uCommand, const void *pvData, SHORT cbData);
    HRESULT SendComplexSyncRequestNative(ULONG uCommand, const void *pvData, SHORT cbData, void *pvReply, SHORT cbReply,
                                         LONG *phrReply);

    HRESULT (CPortClient::*m_pfnConnectWithName)(const WCHAR *, const WCHAR *);             // +0x08
    HRESULT (CPortClient::*m_pfnSendSimpleAsyncRequest)(ULONG);                             // +0x10
    HRESULT (CPortClient::*m_pfnSendComplexAsyncRequest)(ULONG, const void *, SHORT);       // +0x18
    HRESULT (CPortClient::*m_pfnSendComplexSyncRequest)(ULONG, const void *, SHORT, void *, SHORT, LONG *);    // +0x20
    volatile LONG m_fPortDead;      // +0x28
    HANDLE m_hPort;                 // +0x30
    bool m_fOwnsPort;               // +0x38
    UINT m_cbClientView;            // +0x3C
    HANDLE m_hSection;              // +0x40
    PORT_VIEW *m_pClientView;       // +0x48
    HANDLE m_hHeap;                 // +0x50
};
static_assert(sizeof(CPortClient) == 0x58, "CPortClient layout");

// CPortClient with a reference count, for CApiPortClient's connection (docs/dwmapi.md section 3.1). AddRef and
// Release are inlined at every use in the original; the last Release calls the deleting destructor (slot 0, flag 1).
class CPortClientRefCounted : public CPortClient
{
public:
    CPortClientRefCounted(UINT cbClientView, HANDLE hSection) : CPortClient(cbClientView, hSection), m_cRef(1) {}

    void AddRef() { InterlockedIncrement(&m_cRef); }
    void Release()
    {
        if (InterlockedDecrement(&m_cRef) == 0)
            delete this;
    }

    volatile LONG m_cRef;           // +0x58
};
static_assert(sizeof(CPortClientRefCounted) == 0x60, "CPortClientRefCounted layout");
