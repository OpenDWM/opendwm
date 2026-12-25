#pragma once

// docs/CPortClient.md: the client end of an LPC port, on another process's port or on this process's own.

#include <stddef.h>

#include "LpcTypes.h"
#include "WPF.h"

class CPortClient
{
public:
    DECLARE_PROCESS_HEAP_DELETE

    static const LONG MILINSTRUMENTATIONHRESULTLIST[8];     // 0x100015370

    CPortClient(UINT cbClientView, HANDLE hSection);
    virtual ~CPortClient();

    HRESULT ConnectWithName(const WCHAR *pszPort, const WCHAR *pszConnectionInfo);
    HRESULT ConnectWithPort(HANDLE hPort);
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
    bool m_fOwnsPort;               // +0x38 false after ConnectWithPort
    UINT m_cbClientView;            // +0x3C
    HANDLE m_hSection;              // +0x40
    PORT_VIEW *m_pClientView;       // +0x48
    HANDLE m_hHeap;                 // +0x50
};
static_assert(sizeof(CPortClient) == 0x58, "CPortClient layout");
