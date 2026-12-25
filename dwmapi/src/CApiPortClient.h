#pragma once

// docs/CApiPortClient.md, docs/dwmapi.md sections 3 and 5: the lazily connected, lock-protected holder of the DWM
// session port connection, and its optional extra-data section.

#include <stddef.h>

#include "CPortClient.h"

// The port every connection starts from: uxsms's, which hands out the session's DWM port (docs/dwmapi.md section 3.6).
// A literal in the root object directory; the host tests redirect it in their NtConnectPort shim.
extern const WCHAR c_szUxSmsApiPort[];

class CApiPortClient
{
public:
    static const LONG MILINSTRUMENTATIONHRESULTLIST[1];     // 0x7FF70F6BB50

    explicit CApiPortClient(UINT cbExtraData);
    ~CApiPortClient();

    // The per-call clients (blur behind, iconic bitmaps) are destroyed, then freed through the process heap.
    DECLARE_PROCESS_HEAP_DELETE

    // Sends payload (whose first dword is the message id) and waits for the reply. *phrReply is the server's HRESULT,
    // translated, when the send succeeds. PROTOCOL: a request of a later OpenDWM protocol minor names it
    // (wMinProtocolMinor); a connection of a lower minor sends nothing and returns E_NOTIMPL (docs/protocol.md).
    HRESULT SendRequest(const void *pvPayload, SHORT cbPayload, LONG *phrReply, void *pvReply, SHORT cbReply,
                        USHORT wMinProtocolMinor = 0);
    // Sends payload asynchronously. PROTOCOL: as SendRequest, a connection of a lower minor than wMinProtocolMinor
    // sends nothing and returns E_NOTIMPL.
    HRESULT SendNotification(void *pvPayload, SHORT cbPayload, USHORT wMinProtocolMinor = 0);
    // Returns the extra-data view with m_cs held on success: the caller leaves m_cs when it is done (docs/dwmapi.md
    // section 5).
    HRESULT LockExtraDataPointer(UINT cb, void **ppv);

    static HRESULT Translate(HRESULT hr);

    CRITICAL_SECTION *Lock() { return &m_cs; }

private:
    static void LayoutCheck();

    bool IsConnected();
    HRESULT EnsureConnected();
    void Disconnect();
    HRESULT EnsureExtraDataSection();
    void ReleaseExtraDataSection();

    UINT m_cbExtraData;                 // +0x00 the section's size; 0 for none
    void *m_pvExtraData;                // +0x08 its view in this process
    HANDLE m_hSection;                  // +0x10
    CPortClientRefCounted *m_pClient;   // +0x18 null until the first send
    CRITICAL_SECTION m_cs;              // +0x20
    bool m_fDestroyed;                  // +0x48 set by the destructor: every later send is DWM_E_COMPOSITIONDISABLED
    USHORT m_wProtocolMinor;            // +0x4A PROTOCOL: m_pClient's OpenDWM protocol minor (padding in the original)
};
static_assert(sizeof(CApiPortClient) == 0x50, "CApiPortClient layout");

// The size of g_PortClientWithData's section: the SP1 DWM_TIMING_INFO (DwmpGetCompositionTimingInfoEx).
const UINT c_cbTimingInfoExtraData = 0x13C;

extern CApiPortClient g_PortClientWithData;     // 0x7FF70F6E7C0
extern CApiPortClient g_PortClient;             // 0x7FF70F6E0C0
