#pragma once

// docs/CRedirectionState.md: the state machine of docs/dwm.md section 5. Runs on the port thread.

#include <stddef.h>

#include "CPortClient.h"
#include "CRedirectionInfo.h"
#include "LpcTypes.h"

class CPortMessage;

namespace RedirectionStateSwitchInput
{
    enum Enum
    {
        HintPolicyOrModeChanged = 0,
        HintTransportChanged = 1,
        StartRedirection = 2,
        RedirectionStopped = 3,
        Shutdown = 4,
        HintRequestEnableChange = 5,
    };
}

namespace RedirectionState
{
    enum Enum
    {
        Idle = 0,
        Restarting = 1,
        Ready = 2,
        HasDesktopComposition = 3,
    };
}

struct GraphicsCapabilities
{
    bool fDisplayModesOk;               // +0x00 after assessment: transparency possible
    bool fAssessmentRecommendsOpaque;   // +0x01
    UINT cxLargestDisplay;              // +0x04
    UINT cyLargestDisplay;              // +0x08
    UINT cxMaxTexture;                  // +0x0C
    UINT cyMaxTexture;                  // +0x10
    UINT cDisplays;                     // +0x14
    UINT cTotalPixels;                  // +0x18 also the disqualification signature
    DWORD rgdwTier[2];                  // +0x1C from the tier reply, into the assessment
    bool fVerified;                     // +0x24
    DWORD dwReason;                     // +0x28 docs/dwm.md section 6
};
static_assert(sizeof(GraphicsCapabilities) == 0x2C, "GraphicsCapabilities layout");
static_assert(offsetof(GraphicsCapabilities, cTotalPixels) == 0x18, "GraphicsCapabilities layout");
static_assert(offsetof(GraphicsCapabilities, fVerified) == 0x24, "GraphicsCapabilities layout");
static_assert(offsetof(GraphicsCapabilities, dwReason) == 0x28, "GraphicsCapabilities layout");

class CRedirectionState
{
public:
    CRedirectionState();

    void SetClientPort(HANDLE hPort);
    void SetSessionEvent(HANDLE hEvent) { m_info.hSessionEvent = hEvent; }
    bool IsCompositionActive() const;
    void InvalidateGraphicsCapabilities();
    HRESULT SendSwitchRedirectionState(RedirectionStateSwitchInput::Enum input);

    bool IsCompositionCapable();
    HRESULT ProcessCommand(CPortMessage *pMessage, const PORT_CONTEXT *pContext);
    HRESULT ProcessClientDisconnect(DWORD dwProcessId);
    HRESULT ProcessInput(RedirectionStateSwitchInput::Enum input);

private:
    static void LayoutCheck();

    HRESULT DispatchMilMessage(CPortMessage *pMessage, const REMOTE_PORT_VIEW *pView);
    bool GetGraphicsCapabilities(GraphicsCapabilities *pCapabilities);
    HRESULT HandleProtocolChange(UINT uProtocol);
    void NotifyOnDisqualification(GraphicsCapabilities *pCapabilities);
    bool ShouldEnableComposition();
    HRESULT HandlePolicyOrModeChange();
    HRESULT RestartRedirection();
    HRESULT StartRedirection();
    HRESULT StartTransport();
    HRESULT StartDesktopComposition();
    HRESULT StopDesktopComposition(bool fSkipKernel);
    HRESULT RestartTransportAndRedirection();
    HRESULT StopRedirection();
    HRESULT StopTransport();

    int m_state;                                // +0x00 RedirectionState::Enum
    CPortClient m_client;                       // +0x08 on this process's own port
    CRedirectionInfo m_info;                    // +0x60
    bool m_fStartedWithoutDisplay;              // +0x188 OpenDWM (unused in the original): composition started with no
                                                //        display attached (docs/rdp-plan.md I4)
    bool m_fUdwmStarted;                        // +0x189 ordinal 101 succeeded
    bool m_fShouldEnableComposition;            // +0x18A the last verdict
    GraphicsCapabilities m_capabilities;        // +0x18C
    bool m_fCapabilitiesValid;                  // +0x1B8
    bool m_fCompositionCapable;                 // +0x1B9
    UINT m_uEnvironmentChangedMessage;          // +0x1BC
};
static_assert(sizeof(CRedirectionState) == 0x1C0, "CRedirectionState layout");
