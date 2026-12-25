#pragma once

// The fake DWM of docs/plan.md ("Testing", layer 3): real LPC servers in the test process. g_uxsms stands for uxsms's
// \UxSmsApiPort (request 2 hands out the session port's name, 0x40000025 answers DwmpIsSessionDWM), g_session for the
// DWM's session port, which answers every request with S_OK and the request's payload, each byte xored with 0xFF. Both
// record every message's raw bytes (the id, the HRESULT slot and the payload) into the Fakes trace. Either can be
// stopped (every connection closed, as when the DWM dies) and started again between two calls.
//
// The servers live in this session's \BaseNamedObjects, which needs no privilege. \UxSmsApiPort is a literal in the
// root directory, so Shims points this executable's NtConnectPort at a shim that redirects that one name to g_uxsms and
// records every connect (docs/plan.md, "Open decisions"). The servers' own ntdll calls go through GetProcAddress, never
// through a patched import slot.

#include <windows.h>

#include "LpcTypes.h"

namespace FakeDwm
{
    class Server;

    // Handles one request or datagram. pMsg is edited in place into the reply; return false to send no reply (a
    // datagram never gets one). pvView is the client's extra-data section as this process maps it, or null.
    typedef bool (*PFN_HANDLER)(Server *pServer, LPC_COMMAND_MESSAGE *pMsg, void *pvView, SIZE_T cbView);

    class Server
    {
    public:
        Server(const char *pszLabel, PFN_HANDLER pfnHandler);

        // Creates the port under a new name and starts the port thread.
        bool Start();
        // Disconnects every client, closes the port and ends the thread, as when the DWM dies between two calls.
        void Stop();

        const WCHAR *Name() const { return m_szName; }
        void CopyName(WCHAR *psz, size_t cch) { wcscpy_s(psz, cch, m_szName); }
        const char *Label() const { return m_pszLabel; }

        // Waits until the server has seen cMessages messages since the last ResetCounts().
        bool WaitForMessages(LONG cMessages, DWORD dwTimeout = 5000);
        // Waits until the server has seen cDisconnects disconnects since the last ResetCounts().
        bool WaitForDisconnects(LONG cDisconnects, DWORD dwTimeout = 5000);
        void ResetCounts();

        volatile LONG m_cConnects;
        volatile LONG m_cConnectRequests;   // every connection request handled (accepted or refused), never reset
        volatile LONG m_cDisconnects;
        volatile LONG m_cMessages;
        bool m_fRefuse;             // refuse every connection
        bool m_fLog;                // record into the Fakes trace (default true)

    private:
        struct Connection
        {
            HANDLE hPort;
            REMOTE_PORT_VIEW view;
            bool fInUse;
        };

        static DWORD WINAPI ThreadProc(void *pv);
        void Run();
        bool CreatePort();
        void Accept(PORT_MESSAGE *pMsg);
        void CloseAll();

        const char *m_pszLabel;
        PFN_HANDLER m_pfnHandler;
        WCHAR m_szName[128];
        HANDLE m_hPort;
        HANDLE m_hThread;
        bool m_fStopping;
        Connection m_rgConnections[64];
    };

    // What g_session does beyond its answer. ResetScript() restores the defaults.
    struct Script
    {
        bool fRecordView;           // record the first 16 bytes of the view with each request
        // Every accepted connection (docs/protocol.md): answer a client's hello as our DWM does, with this version (by
        // default, true and ours; false: leave it, as Windows' own DWM does). The original sends no hello.
        bool fAnswerHello;
        USHORT wAnswerMajor;
        USHORT wAnswerMinor;
    };
    extern Script g_script;
    void ResetScript();

    // PROTOCOL: the last OpenDWM hello a client sent through the NtConnectPort shim, and what came back in its buffer.
    // The shim leaves the hello out of its trace line (docs/protocol.md).
    struct HelloRecord
    {
        LONG cSent;                 // hellos sent since ResetHello()
        BYTE rgbSent[8];
        ULONG cbSent;
        BYTE rgbBack[8];
        ULONG cbBack;
        WCHAR szPort[128];          // the name the client asked for
    };
    extern HelloRecord g_hello;
    void ResetHello();

    extern Server g_uxsms;
    extern Server g_session;

    // Both servers running, both counts reset, the default script.
    bool StartBoth();
    void StopBoth();

    // The NtConnectPort shim in this executable, for the scope.
    class Shims
    {
    public:
        Shims();
        ~Shims();

    private:
        void *m_pfnOwn;
    };
}
