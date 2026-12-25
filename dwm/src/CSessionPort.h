#pragma once

// docs/CSessionPort.md: the port of this session. Everything that talks to the DWM comes through here, and the process
// sends itself its own work through it.

#include <stddef.h>

#include "CPortBase.h"
#include "CRedirectionState.h"

class CSessionPort : public CPortBase
{
public:
    CSessionPort();
    ~CSessionPort() override;

    HRESULT ReplyToSyncMsg(PORT_MESSAGE *pMsg, bool fWriteStopEvent) override;

    HRESULT InitializePort(HWND hWndNotify, WCHAR *pszPortName, DWORD cchPortName);
    HRESULT TerminatePort();
    HRESULT SetSessionInitInfo(const SESSION_INIT &init);
    void WatchChoice();
    HRESULT NotifySettingsChange(DWORD dwFlags);
    HRESULT NotifyPolicyChange();
    HRESULT SwitchRedirectionState(RedirectionStateSwitchInput::Enum input, bool fAsync);
    void InvalidateGraphicsCapabilities();
    bool IsCompositionCapable();
    bool IsCompositionActive();

protected:
    HRESULT WaitForMultipleObjects(DWORD *pdwIndex) override;

private:
    static void LayoutCheck();
    __declspec(noreturn) static void CALLBACK TerminateIfOrphaned(void *pv, BOOLEAN fTimedOut);
    __declspec(noreturn) static void CALLBACK StepAside(void *pv, BOOLEAN fTimedOut);

    HRESULT ProcessConnect(CPortMessage *pMessage, bool *pfConnected) override;
    HRESULT ProcessCommand(CPortMessage *pMessage, const PORT_CONTEXT *pContext) override;
    HRESULT ProcessDisconnect(PORT_CONTEXT *pContext, bool fLastOfProcess) override;

    HWND m_hWndNotify;                      // +0x88
    DWORD m_dwSessionId;                    // +0x90
    ULONG_PTR m_dwServiceProcessId;         // +0x98
    HANDLE m_hServiceProcess;               // +0xA0
    HANDLE m_hEvent;                        // +0xA8
    CRedirectionState m_redirectionState;   // +0xB0
};
static_assert(sizeof(CSessionPort) == 0x270, "CSessionPort layout");
