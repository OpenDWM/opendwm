#include "CRedirectionState.h"

#include <string.h>

#include "CDwmAppHost.h"
#include "CPortMessage.h"
#include "Etw.h"
#include "Globals.h"
#include "Instrumentation.h"
#include "platform/Hosted.h"
#include "platform/MessageView.h"
#include "platform/UserKeys.h"

namespace
{
    const HRESULT c_hrCompositionWillNotRun = (HRESULT)0x88980700;  // ProcessInput turns it into success
    const HRESULT c_hrRemotingNotEnabled = (HRESULT)0x88980416;
    const HRESULT c_hrTransportUnavailable = (HRESULT)0x88980415;
    const HRESULT c_hrCompositionDisabled = (HRESULT)0x80263001;    // DWM_E_COMPOSITIONDISABLED
    const HRESULT c_hrBadLength = (HRESULT)0x80070018;              // ERROR_BAD_LENGTH

    const LONG c_rgHandleExpected[] = {c_hrCompositionWillNotRun};  // 0x1000156B0
    const LONG c_rgTransportExpected[] = {c_hrTransportUnavailable, c_hrRemotingNotEnabled, c_hrCompositionWillNotRun};  // 0x100014D00

    const UINT c_uProtocolHibernating = 0xFFFF;

    // Session protocol 0, or hibernating, which also leaves the session on the console.
    bool IsConsoleProtocol()
    {
        return CDwmAppHost::s_protocolType == c_uProtocolHibernating || CDwmAppHost::s_protocolType == 0;
    }

    void CheckHandleResult(HRESULT hr, UINT uLine)
    {
        if (FAILED(hr))
            MilInstrumentationCheckHR(5, c_rgHandleExpected, ARRAYSIZE(c_rgHandleExpected), hr, uLine);
    }

    void CheckTransportResult(HRESULT hr, UINT uLine)
    {
        if (FAILED(hr))
            MilInstrumentationCheckHR(5, c_rgTransportExpected, ARRAYSIZE(c_rgTransportExpected), hr, uLine);
    }

    void CheckResult(HRESULT hr, UINT uLine)
    {
        if (FAILED(hr))
            MilInstrumentationCheckHR(5, nullptr, 0, hr, uLine);
    }

    // Teardown goes on after a failure and keeps the earliest one.
    void KeepFirst(HRESULT *phr, HRESULT hr)
    {
        if (SUCCEEDED(*phr) && FAILED(hr))
            *phr = hr;
    }
}

void CRedirectionState::LayoutCheck()
{
    static_assert(offsetof(CRedirectionState, m_client) == 0x08, "CRedirectionState layout");
    static_assert(offsetof(CRedirectionState, m_info) == 0x60, "CRedirectionState layout");
    static_assert(offsetof(CRedirectionState, m_fStartedWithoutDisplay) == 0x188, "CRedirectionState layout");
    static_assert(offsetof(CRedirectionState, m_fShouldEnableComposition) == 0x18A, "CRedirectionState layout");
    static_assert(offsetof(CRedirectionState, m_capabilities) == 0x18C, "CRedirectionState layout");
    static_assert(offsetof(CRedirectionState, m_fCapabilitiesValid) == 0x1B8, "CRedirectionState layout");
    static_assert(offsetof(CRedirectionState, m_uEnvironmentChangedMessage) == 0x1BC, "CRedirectionState layout");
}

// 0x100005A90 CRedirectionState::CRedirectionState
CRedirectionState::CRedirectionState()
    : m_state(RedirectionState::Idle), m_client(0, nullptr), m_fStartedWithoutDisplay(false), m_fUdwmStarted(false),
      m_fShouldEnableComposition(false), m_fCapabilitiesValid(false), m_fCompositionCapable(false)
{
    m_uEnvironmentChangedMessage = RegisterWindowMessageW(L"DwmRedirectionEnvironmentChangedHint");
    memset(&m_capabilities, 0, sizeof(m_capabilities));
}

// 0x100005BA0 CRedirectionState::SetClientPort
void CRedirectionState::SetClientPort(HANDLE hPort)
{
    if (m_client.IsConnected())
        m_client.Disconnect();
    if (hPort)
        m_client.ConnectWithPort(hPort);
}

// 0x10000F17C CRedirectionState::IsCompositionActive
bool CRedirectionState::IsCompositionActive() const
{
    return m_state == RedirectionState::HasDesktopComposition;
}

// 0x1000066F0 CRedirectionState::InvalidateGraphicsCapabilities
void CRedirectionState::InvalidateGraphicsCapabilities()
{
    m_fCapabilitiesValid = false;
}

// 0x100006940 CRedirectionState::IsCompositionCapable
bool CRedirectionState::IsCompositionCapable()
{
    GetGraphicsCapabilities(nullptr);
    return m_fCompositionCapable;
}

// 0x100006D74 CRedirectionState::SendSwitchRedirectionState
HRESULT CRedirectionState::SendSwitchRedirectionState(RedirectionStateSwitchInput::Enum input)
{
    const ULONG c_uCommand = 0x40000024;
    DWORD rgdw[2] = {c_uCommand, (DWORD)input};
    HRESULT hr = m_client.SendComplexAsyncRequest(c_uCommand, rgdw, sizeof(rgdw));
    CheckResult(hr, 0x613);
    return hr;
}

// 0x100001240 CRedirectionState::DispatchMilMessage
// Below state 3 nobody can handle the message: it fails with DWM_E_COMPOSITIONDISABLED, which is the sender's answer and
// not a failure of this port.
HRESULT CRedirectionState::DispatchMilMessage(CPortMessage *pMessage, const REMOTE_PORT_VIEW *pView)
{
    HRESULT hr = c_hrCompositionDisabled;
    if (m_state > RedirectionState::Ready)
    {
        hr = DwmRedirectionManagerDispatchMessage(pMessage, pView);
        if (SUCCEEDED(hr))
            return hr;
        MilInstrumentationCheckHR(5, nullptr, 0, hr, 0x5E9);
    }

    HRESULT hrFail = DwmRedirectionManagerFailMessage(pMessage, hr);
    CheckResult(hrFail, 0x5F0);
    return hr == c_hrCompositionDisabled ? S_OK : hr;
}

// 0x100001410 CRedirectionState::ProcessCommand
// The messages CSessionPort::ProcessCommand does not handle itself. docs/dwm.md section 4 has the table. The line numbers
// are decimal here because the original's failure paths share them through one call.
HRESULT CRedirectionState::ProcessCommand(CPortMessage *pMessage, const PORT_CONTEXT *pContext)
{
    HRESULT hr = S_OK;
    PORT_MESSAGE *pHeader = pMessage->GetPortMessage();
    LPC_COMMAND_MESSAGE *pCommand = reinterpret_cast<LPC_COMMAND_MESSAGE *>(pHeader);
    DWORD *pdwPayload = reinterpret_cast<DWORD *>(pCommand + 1);
    const SHORT wType = pHeader->Type;
    const bool fKernel = wType < 0;
    const DWORD dwSender = (DWORD)(ULONG_PTR)pHeader->ClientId.UniqueProcess;

    auto Length = [&](SHORT cb, UINT uLine) -> bool {
        if (pHeader->DataLength == cb)
            return true;
        hr = c_hrBadLength;
        MilInstrumentationCheckHR(5, nullptr, 0, hr, uLine);
        return false;
    };
    auto Denied = [&](UINT uLine) -> HRESULT {
        hr = E_ACCESSDENIED;
        MilInstrumentationCheckHR(5, nullptr, 0, hr, uLine);
        return hr;
    };
    auto Result = [&](HRESULT hrCall, UINT uLine) -> HRESULT {
        hr = hrCall;
        CheckResult(hr, uLine);
        return hr;
    };

    if ((wType & c_wLpcTypeMask) == LPC_REQUEST)
    {
        switch (pCommand->uCommand)
        {
        case 0x4000000D:
            if (!Length(12, 1405))
                return hr;
            pCommand->hr = m_info.ProcessRedirectionGetTransportAttributes(
                reinterpret_cast<MILCMD_DWM_REDIRECTION_GETTRANSPORTATTRIBUTESREPLY *>(pdwPayload));
            pHeader->DataLength = 20;
            pHeader->TotalLength = 60;
            return hr;

        case 0x4000001B:
            // The reply is the point: it proves that everything before it was handled.
            if (fKernel)
                Length(4, 1464);
            return hr;

        case 0x4000001C:
        {
            if (!Length(16, 1415))
                return hr;
            bool fNotify = false;
            if (FAILED(Result(m_info.ProcessRequestEnableChange(dwSender, pdwPayload[1], false, &fNotify), 1424)))
                return hr;
            if (fNotify)
                Result(ProcessInput(RedirectionStateSwitchInput::HintRequestEnableChange), 1428);
            return hr;
        }

        case 0x4000002D:
            if (!Length(16, 1446))
                return hr;
            pCommand->hr = m_info.EnableMMCSS(dwSender, pdwPayload[1] != 0, false);
            m_info.PlayingVideo(dwSender, pdwPayload[1] != 0, false);
            return hr;

        case 0x40000030:
            if (!Length(20, 1435))
                return hr;
            pdwPayload[2] = CDwmAppHost::IsCompositionCapable();
            pCommand->hr = S_OK;
            return hr;

        default:
            // PORT10: the message's own view, when it brought one (platform/MessageView.h).
            return Result(DispatchMilMessage(pMessage, MessageView::Of(pHeader, &pContext->view)), 1472);
        }
    }

    if ((wType & c_wLpcTypeMask) == LPC_DATAGRAM)
    {
        switch (pCommand->uCommand)
        {
        case 0x4000001C:
        {
            if (!fKernel)
                return Denied(0x556);
            if (!Length(8, 1342))
                return hr;
            bool fNotify = false;
            if (FAILED(Result(m_info.ProcessRequestEnableChange(4, (UINT)pCommand->hr, false, &fNotify), 1355)))
                return hr;
            if (fNotify)
                Result(ProcessInput(RedirectionStateSwitchInput::HintRequestEnableChange), 1361);
            return hr;
        }

        case 0x40000024:
            if (dwSender != GetCurrentProcessId())
                return Denied(0x507);
            if (!Length(16, 1273))
                return hr;
            if ((int)pdwPayload[1] >= 6)
            {
                hr = E_INVALIDARG;
                MilInstrumentationCheckHR(5, nullptr, 0, hr, 1280);
                return hr;
            }
            return Result(ProcessInput((RedirectionStateSwitchInput::Enum)pdwPayload[1]), 1283);

        case 0x4000002A:
            // From any process: dwmapi's #103, with which the theme control panel restarts composition.
            CDwmAppHost::Restart();
            return hr;

        case 0x40000032:
            if (!fKernel || !Length(8, 1309))
                return hr;
            return Result(HandleProtocolChange((UINT)pCommand->hr), 1312);

        case 0x40000033:
        {
            if (!fKernel || !Length(4, 1327))
                return hr;
            bool fRemain = false;
            hr = DwmRedirectionManagerShouldRemainOnHibernate(&fRemain);
            if (SUCCEEDED(hr))
            {
                if (fRemain)
                    return hr;
            }
            else
            {
                MilInstrumentationCheckHR(5, nullptr, 0, hr, 0x532);
            }
            return Result(HandleProtocolChange(c_uProtocolHibernating), 1334);
        }

        case 0x40000039:
            if (dwSender != GetCurrentProcessId())
                return Denied(0x512);
            return Result(CDwmAppHost::ProcessModeChange(), 1294);

        case 0x4000003A:
            if (fKernel)
                Result(CDwmAppHost::OnDisplayChange(true), 1319);
            return hr;

        case 0x40000046:
        {
            if (!fKernel)
                return Denied(0x56A);
            if (!Length(8, 1373))
                return hr;
            MIL_MESSAGE message;
            message.type = 6;
            message.hr = pCommand->hr;
            return Result(CDwmAppHost::OnTriggeredInfoNotification(&message), 1382);
        }

        default:
            // PORT10: as for requests (platform/MessageView.h).
            return Result(DispatchMilMessage(pMessage, MessageView::Of(pHeader, &pContext->view)), 1394);
        }
    }

    return hr;
}

// 0x1000063E8 CRedirectionState::ProcessClientDisconnect
// A process that goes away gives up everything it held. Each table is released even when another fails.
HRESULT CRedirectionState::ProcessClientDisconnect(DWORD dwProcessId)
{
    bool fNotify = false;
    HRESULT hr = m_info.ProcessRequestEnableChange(dwProcessId, 1, true, &fNotify);
    CheckResult(hr, 0x637);

    HRESULT hrMmcss = m_info.EnableMMCSS(dwProcessId, false, true);
    CheckResult(hrMmcss, 0x640);
    KeepFirst(&hr, hrMmcss);

    HRESULT hrVideo = m_info.PlayingVideo(dwProcessId, false, true);
    CheckResult(hrVideo, 0x646);
    KeepFirst(&hr, hrVideo);

    if (fNotify)
    {
        HRESULT hrInput = ProcessInput(RedirectionStateSwitchInput::HintRequestEnableChange);
        CheckResult(hrInput, 0x64A);
        KeepFirst(&hr, hrInput);
    }
    return hr;
}

// 0x100001D50 CRedirectionState::GetGraphicsCapabilities
// Queries the device once, until InvalidateGraphicsCapabilities, starting the transport for it when there is none.
bool CRedirectionState::GetGraphicsCapabilities(GraphicsCapabilities *pCapabilities)
{
    if (!m_fCapabilitiesValid)
    {
        bool fStarted = false;
        bool fCapable = false;
        memset(&m_capabilities, 0, sizeof(m_capabilities));
        if (m_state == RedirectionState::Idle && SUCCEEDED(StartTransport()))
        {
            m_state = RedirectionState::Ready;
            fStarted = true;
        }

        if (m_info.pChannel)
            fCapable = CDwmAppHost::VerifyGraphicsCapabilities(m_info.pChannel, &m_capabilities);
        else
            m_capabilities.dwReason = 0x4000232A;

        if (fStarted)
            StopTransport();

        m_fCompositionCapable = fCapable || m_capabilities.dwReason == 0x40002339 || m_capabilities.dwReason == 0x40002338;
        // BUG FIX (dwm.md 10.4): state 1 has no channel to ask, so its answer says nothing about the device.
        m_fCapabilitiesValid = m_state != RedirectionState::Restarting;
    }

    if (pCapabilities)
        memcpy(pCapabilities, &m_capabilities, sizeof(m_capabilities));
    return m_capabilities.fVerified;
}

// 0x100001E54 CRedirectionState::HandleProtocolChange
HRESULT CRedirectionState::HandleProtocolChange(UINT uProtocol)
{
    HRESULT hr = S_OK;
    if (CDwmAppHost::s_protocolType != uProtocol)
    {
        CDwmAppHost::s_protocolType = uProtocol;
        InvalidateGraphicsCapabilities();
        hr = CDwmAppHost::ProcessModeChange();
        CheckResult(hr, 0x662);
    }
    return hr;
}

// 0x1000023D8 CRedirectionState::NotifyOnDisqualification
// One notification per configuration: the signature in the registry remembers the last one the user saw.
void CRedirectionState::NotifyOnDisqualification(GraphicsCapabilities *pCapabilities)
{
    bool fTransparency = false;
    switch (pCapabilities->dwReason)
    {
    case 0:
    {
        DWM_COLORIZATION_PARAMS params;
        if (!pCapabilities->fDisplayModesOk || !pCapabilities->fAssessmentRecommendsOpaque ||
            SUCCEEDED(DwmpReadColorizationParameters(&params)))
        {
            return;
        }
        fTransparency = true;
        break;
    }

    case 0x4000232C:
    case 0x4000232E:
    case 0x40002338:
    case 0x40002344:
        break;

    default:
        return;
    }

    const WCHAR *pszValue = fTransparency ? L"LastDisqualifiedTransparencySignature" : L"LastDisqualifiedCompositionSignature";
    // The result is not checked: without the value the original compares with what was on the stack.
    DWORD dwSignature = 0;
    DwmRegGetPreferenceDword(pszValue, &dwSignature);
    if (pCapabilities->cTotalPixels != dwSignature)
    {
        if (m_fShouldEnableComposition)
            CDwmAppHost::s_disqualifiedNotification.Show(fTransparency);
        UserKeys::SetDword(c_szDwmRegistryKey, pszValue, pCapabilities->cTotalPixels);  // PORT10: the user's key
    }
}

// 0x100002508 CRedirectionState::ShouldEnableComposition
bool CRedirectionState::ShouldEnableComposition()
{
    HRESULT hr = S_OK;
    bool fEnable = false;

    EnterCriticalSection(&CDwmAppHost::s_csRun);
    if (EtwEnabled(Microsoft_Windows_Dwm_Dwm_Provider_Context, CompositionEnabledByPolicy))
        Template_q(Microsoft_Windows_Dwm_DwmHandle, &CompositionEnabledByPolicy, CDwmAppHost::s_fCompositionEnabledByPolicy);

    if (m_info.IsDesktopCompositionOverridden())
    {
        CDwmAppHost::ReportEventAsync(EVENTLOG_INFORMATION_TYPE, 0x40002335, nullptr);
    }
    else if (CDwmAppHost::s_fCompositionEnabledByPolicy)
    {
        GraphicsCapabilities capabilities;
        bool fVerified = GetGraphicsCapabilities(&capabilities);
        if (capabilities.dwReason == 0x40002333 && m_state == RedirectionState::HasDesktopComposition)
            CDwmAppHost::NotifySettingsChangeDisabledAsync();

        bool fOpaque = capabilities.fDisplayModesOk && capabilities.fAssessmentRecommendsOpaque;
        if (fOpaque != CDwmAppHost::s_fAssessmentRecommendsOpaqueBlend)
        {
            CDwmAppHost::s_fAssessmentRecommendsOpaqueBlend = fOpaque;
            hr = CDwmAppHost::ProcessPotentialOpacityChange(fOpaque ? 0x20 : 0);
            if (FAILED(hr))
                MilInstrumentationCheckHR(5, nullptr, 0, hr, 0x3EC);
            else if (fOpaque)
                CDwmAppHost::ReportEventAsync(EVENTLOG_INFORMATION_TYPE, 0x4000233D, nullptr);
        }
        if (SUCCEEDED(hr))
            NotifyOnDisqualification(&capabilities);

        fEnable = SUCCEEDED(hr) && fVerified;
    }

    LeaveCriticalSection(&CDwmAppHost::s_csRun);
    return fEnable;
}

// 0x100002588 CRedirectionState::ProcessInput
// docs/dwm.md section 5 has the table.
HRESULT CRedirectionState::ProcessInput(RedirectionStateSwitchInput::Enum input)
{
    HRESULT hr = S_OK;
    if (EtwEnabled(Microsoft_Windows_Dwm_Dwm_Provider_Context, RedirectionStateAndInput))
        Template_qq(Microsoft_Windows_Dwm_DwmHandle, &RedirectionStateAndInput, m_state, input);

    if (CDwmAppHost::s_fIsStarterEdition)
    {
        MilInstrumentationCheckHR(5, c_rgHandleExpected, ARRAYSIZE(c_rgHandleExpected), c_hrCompositionWillNotRun, 0x7E);
    }
    else
    {
        switch (input)
        {
        case RedirectionStateSwitchInput::HintPolicyOrModeChanged:
            hr = HandlePolicyOrModeChange();
            CheckHandleResult(hr, 0x84);
            break;

        case RedirectionStateSwitchInput::HintTransportChanged:
            hr = RestartTransportAndRedirection();
            CheckHandleResult(hr, 0x88);
            break;

        case RedirectionStateSwitchInput::RedirectionStopped:
            m_state = RedirectionState::Idle;
            hr = HandlePolicyOrModeChange();
            CheckHandleResult(hr, 0x8E);
            break;

        case RedirectionStateSwitchInput::Shutdown:
            hr = StopRedirection();
            CheckHandleResult(hr, 0x92);
            break;

        default:
            if (m_state == RedirectionState::HasDesktopComposition && m_info.IsDesktopCompositionOverridden())
            {
                hr = HandlePolicyOrModeChange();
                CheckHandleResult(hr, 0x9B);
            }
            else if (m_state != RedirectionState::HasDesktopComposition && !m_info.IsDesktopCompositionOverridden())
            {
                hr = HandlePolicyOrModeChange();
                CheckHandleResult(hr, 0xA2);
            }
            break;
        }
    }

    if (hr == c_hrCompositionWillNotRun)
        hr = S_OK;

    if (EtwEnabled(Microsoft_Windows_Dwm_Dwm_Provider_Context, RedirectionStateOutput))
        Template_q(Microsoft_Windows_Dwm_DwmHandle, &RedirectionStateOutput, m_state);
    return hr;
}

// 0x100002618 CRedirectionState::HandlePolicyOrModeChange
HRESULT CRedirectionState::HandlePolicyOrModeChange()
{
    HRESULT hr = S_OK;
    if (m_state == RedirectionState::Restarting)
        return hr;

    if (m_state == RedirectionState::Idle)
    {
        hr = StartTransport();
        if (FAILED(hr))
        {
            CheckHandleResult(hr, 0xE3);
            return hr;
        }
    }

    m_fShouldEnableComposition = ShouldEnableComposition();
    // OpenDWM (docs/rdp-plan.md I4): composition that started without a display starts again once one is there, so
    // that udwm has its texture limits (StartupInfo, which udwm reads once; 0 without a display, which empties
    // thumbnails). The rest, the targets and the kernel frame's adapters, follows a display change by itself.
    bool fRestartForDisplay = m_fStartedWithoutDisplay && m_capabilities.cDisplays != 0;
    if (fRestartForDisplay)
        Hosted::Log(L"composition started without a display; %u now: restart", m_capabilities.cDisplays);
    if (m_fShouldEnableComposition && m_state == RedirectionState::HasDesktopComposition && !fRestartForDisplay)
    {
        if (EtwEnabled(Microsoft_Windows_Dwm_Udwm_Provider_Context, UdwmRefreshDesktopComposition_Info))
            TemplateEventDescriptor(Microsoft_Windows_Dwm_UdwmHandle, &UdwmRefreshDesktopComposition_Info);
        hr = m_client.SendSimpleAsyncRequest(0x4000002E);
        if (FAILED(hr))
        {
            CheckHandleResult(hr, 0x100);
            return hr;
        }
    }
    else
    {
        hr = RestartRedirection();
        if (FAILED(hr))
        {
            CheckHandleResult(hr, m_fShouldEnableComposition ? 0x10B : 0x11C);
            return hr;
        }
    }

    if (m_state == RedirectionState::Ready)
    {
        hr = StopTransport();
        CheckHandleResult(hr, 0x124);
    }
    return hr;
}

// 0x100002650 CRedirectionState::RestartRedirection
HRESULT CRedirectionState::RestartRedirection()
{
    HRESULT hr = S_OK;
    if (m_state == RedirectionState::Restarting)
        return hr;

    if (m_state == RedirectionState::Ready)
    {
        hr = StartRedirection();
        CheckHandleResult(hr, 0x16E);
    }
    else
    {
        hr = RestartTransportAndRedirection();
        CheckHandleResult(hr, 0x17B);
    }
    return hr;
}

// 0x1000026A0 CRedirectionState::StartRedirection
// A failed bring-up ends here: the result is StopRedirection's.
HRESULT CRedirectionState::StartRedirection()
{
    HRESULT hr = S_OK;
    if (m_fShouldEnableComposition)
    {
        hr = StartDesktopComposition();
        if (FAILED(hr))
        {
            CheckHandleResult(hr, 0x1A1);
            CDwmAppHost::ReportEventAsync(EVENTLOG_INFORMATION_TYPE, 0x4000232A, nullptr);
            hr = StopRedirection();
            CheckHandleResult(hr, 0x1AF);
        }
    }
    return hr;
}

// 0x100002A60 CRedirectionState::StartTransport
// OpenDWM (docs/rdp-plan.md D8): always the local transport. Windows 7's refused a remote session whose client could not
// draw its remoted scene (IsRemotingEnabled, 0x88980416 at line 0x205) and otherwise asked dwmredir for the TS transport
// (StartupInfo +0x10, dwmcore's CMilTsTransport, the client composing). A remote session is composed here now and goes
// out through rdsdwmdr (D4); whether it composes is VerifyGraphicsCapabilities' remote rule (D7).
HRESULT CRedirectionState::StartTransport()
{
    StartupInfo startupInfo;
    memset(&startupInfo, 0, sizeof(startupInfo));

    HRESULT hr = DwmInitializeTransport(&startupInfo, &m_info);
    if (FAILED(hr))
    {
        CheckTransportResult(hr, 0x20E);
    }
    else
    {
        hr = MilConnection_CreateChannel(m_info.hConnection, nullptr, &m_info.pChannel);
        if (FAILED(hr))
        {
            CheckTransportResult(hr, 0x213);
        }
        else
        {
            hr = MilConnection_HandleSfmEventOnPartition(m_info.hConnection, m_info.pChannel);
            if (FAILED(hr))
            {
                CheckTransportResult(hr, 0x219);
            }
            else
            {
                m_state = RedirectionState::Ready;
                if (EtwEnabled(Microsoft_Windows_Dwm_Udwm_Provider_Context, UdwmEstablishTransport_Start))
                    TemplateEventDescriptor(Microsoft_Windows_Dwm_UdwmHandle, &UdwmEstablishTransport_Start);
            }
        }
    }

    if (FAILED(hr))
    {
        if (hr == c_hrTransportUnavailable || hr == c_hrRemotingNotEnabled)
        {
            UINT uLine = hr == c_hrTransportUnavailable ? 0x239 : 0x230;
            hr = c_hrCompositionWillNotRun;
            CheckTransportResult(hr, uLine);
        }
        CheckTransportResult(StopTransport(), 0x246);
    }
    return hr;
}

// 0x10000379C CRedirectionState::StartDesktopComposition
// Under s_csRun, so udwm starts with it held. Any failure unwinds what was done and reports 0x88980700.
HRESULT CRedirectionState::StartDesktopComposition()
{
    static const LONG s_rgExpected[] = {c_hrCompositionWillNotRun, (LONG)0x8007001F};       // 0x10001B418
    static const LONG s_rgClientExpected[] = {(LONG)0x80070032, (LONG)0x88980701};          // 0x10001B258

    EnterCriticalSection(&CDwmAppHost::s_csRun);

    StartupInfo startupInfo;
    memset(&startupInfo, 0, sizeof(startupInfo));
    if (CDwmAppHost::s_dwPreferences & 2)
    {
        HDC hdc = GetDC(nullptr);
        if (hdc)
        {
            startupInfo.dpiX = GetDeviceCaps(hdc, LOGPIXELSX);
            startupInfo.dpiY = GetDeviceCaps(hdc, LOGPIXELSY);
            ReleaseDC(nullptr, hdc);
        }
    }
    startupInfo.dwPreferences = CDwmAppHost::s_dwPreferences;
    startupInfo.dwPolicies = CDwmAppHost::s_dwPolicies;
    m_info.fHasComposition = true;
    startupInfo.fAssessmentRecommendsOpaqueBlend = CDwmAppHost::s_fAssessmentRecommendsOpaqueBlend;
    startupInfo.fPowerStateRecommendsOpaqueBlend = CDwmAppHost::s_fPowerStateRecommendsOpaqueBlend;
    startupInfo.pfnTriggeredInfoNotification = CDwmAppHost::OnTriggeredInfoNotification;
    startupInfo.dwCompositionAssessmentResult = CDwmAppHost::s_compositionAssessmentResult;
    startupInfo.cxMaxTexture = m_capabilities.cxMaxTexture;
    startupInfo.cyMaxTexture = m_capabilities.cyMaxTexture;
    startupInfo.hwndNotify = CDwmAppHost::s_hWndNotify;

    auto Check = [](HRESULT hrStep, UINT uLine) {
        if (FAILED(hrStep))
            MilInstrumentationCheckHR(5, s_rgExpected, ARRAYSIZE(s_rgExpected), hrStep, uLine);
    };

    HRESULT hr = MilCompositionEngine_UpdateSchedulerSettings(DwmGetThreadPriority(), c_nMilScheduleTypeVerticalBlank);
    Check(hr, 0x2EF);
    if (SUCCEEDED(hr))
    {
        if (IsConsoleProtocol())
            D3DKMTSetProcessSchedulingPriorityClass(GetCurrentProcess(), 5);

        hr = m_info.EnsurexDWM();
        Check(hr, 0x2FD);
    }
    if (SUCCEEDED(hr))
    {
        CDwmAppHost::s_disabledCompositionUI.Deactivate();
        hr = m_info.pfnStartup(&startupInfo, &m_info);
        if (FAILED(hr))
            MilInstrumentationCheckHR(5, s_rgClientExpected, ARRAYSIZE(s_rgClientExpected), hr, 0x313);
    }
    if (SUCCEEDED(hr))
    {
        m_fUdwmStarted = true;
        if (CDwmAppHost::s_dwPreferences & 0x40)
        {
            CDwmAppHost::s_fLockingAllocations = false;
            hr = DwmRedirectionManagerLockMemoryAllocations(false);
            Check(hr, 0x320);
        }
        else if (IsConsoleProtocol())
        {
            CDwmAppHost::s_fLockingAllocations = true;
            hr = DwmRedirectionManagerLockMemoryAllocations(true);
            Check(hr, 0x327);
        }
    }
    if (SUCCEEDED(hr))
    {
        hr = m_info.KernelRedirectionStartup(&m_client);
        Check(hr, 0x32F);
    }
    if (SUCCEEDED(hr))
    {
        if (EtwEnabled(Microsoft_Windows_Dwm_Udwm_Provider_Context, UdwmEstablishDesktopComposition_Start))
            TemplateEventDescriptor(Microsoft_Windows_Dwm_UdwmHandle, &UdwmEstablishDesktopComposition_Start);
        m_state = RedirectionState::HasDesktopComposition;
        m_fStartedWithoutDisplay = m_capabilities.cDisplays == 0;
    }
    else
    {
        Check(StopDesktopComposition(true), 0x33B);
        hr = c_hrCompositionWillNotRun;
        Check(hr, 0x33C);
    }

    LeaveCriticalSection(&CDwmAppHost::s_csRun);
    return hr;
}

// 0x100006A84 CRedirectionState::StopDesktopComposition
// Goes through every step and keeps the first failure.
HRESULT CRedirectionState::StopDesktopComposition(bool fSkipKernel)
{
    HRESULT hr = S_OK;
    if (!fSkipKernel)
    {
        hr = m_info.KernelRedirectionShutdown();
        CheckResult(hr, 0x360);
    }

    if (m_fUdwmStarted)
    {
        HRESULT hrStep = m_info.pfnStopRedirection();
        CheckResult(hrStep, 0x366);
        KeepFirst(&hr, hrStep);

        hrStep = DwmRedirectionManagerShutdown();
        CheckResult(hrStep, 0x369);
        KeepFirst(&hr, hrStep);

        hrStep = m_info.pfnShutdown();
        CheckResult(hrStep, 0x36C);
        KeepFirst(&hr, hrStep);

        m_fUdwmStarted = false;
    }

    if (EtwEnabled(Microsoft_Windows_Dwm_Udwm_Provider_Context, UdwmEstablishDesktopComposition_Stop))
        TemplateEventDescriptor(Microsoft_Windows_Dwm_UdwmHandle, &UdwmEstablishDesktopComposition_Stop);

    m_info.fHasComposition = false;
    m_fStartedWithoutDisplay = false;
    m_state = RedirectionState::Ready;
    if (IsConsoleProtocol())
    {
        SYSTEM_INFO systemInfo;
        GetSystemInfo(&systemInfo);
        SetProcessWorkingSetSize(GetCurrentProcess(), 50 * systemInfo.dwPageSize, 345 * systemInfo.dwPageSize);
        D3DKMTSetProcessSchedulingPriorityClass(GetCurrentProcess(), 2);
    }
    return hr;
}

// 0x100006BF8 CRedirectionState::RestartTransportAndRedirection
// Input 3 arrives after everything already queued. That is the purpose of state 1.
HRESULT CRedirectionState::RestartTransportAndRedirection()
{
    HRESULT hr = S_OK;
    if (m_state == RedirectionState::Restarting)
        return hr;

    hr = StopRedirection();
    if (FAILED(hr))
    {
        CheckHandleResult(hr, 0x145);
        return hr;
    }

    hr = SendSwitchRedirectionState(RedirectionStateSwitchInput::RedirectionStopped);
    if (FAILED(hr))
        CheckHandleResult(hr, 0x147);
    else
        m_state = RedirectionState::Restarting;
    return hr;
}

// 0x100006C4C CRedirectionState::StopRedirection
HRESULT CRedirectionState::StopRedirection()
{
    HRESULT hr = S_OK;
    if (m_state == RedirectionState::HasDesktopComposition)
    {
        hr = StopDesktopComposition(false);
        CheckResult(hr, 0x1D2);
    }

    if (m_state == RedirectionState::Ready)
    {
        HRESULT hrTransport = StopTransport();
        CheckResult(hrTransport, 0x1D9);
        KeepFirst(&hr, hrTransport);
    }
    return hr;
}

// 0x100006DD0 CRedirectionState::StopTransport
HRESULT CRedirectionState::StopTransport()
{
    HRESULT hr = S_OK;
    if (m_info.pChannel)
    {
        hr = MilConnection_ClearSfmEventOnPartition(m_info.hConnection, m_info.pChannel);
        CheckResult(hr, 0x266);

        HRESULT hrDestroy = MilConnection_DestroyChannel(m_info.pChannel);
        CheckResult(hrDestroy, 0x26B);
        KeepFirst(&hr, hrDestroy);
        m_info.pChannel = nullptr;
    }

    if (m_info.hConnection)
    {
        HRESULT hrShutdown = DwmShutdownTransport(&m_info);
        CheckResult(hrShutdown, 0x276);
        KeepFirst(&hr, hrShutdown);
    }

    m_state = RedirectionState::Idle;
    if (EtwEnabled(Microsoft_Windows_Dwm_Udwm_Provider_Context, UdwmEstablishTransport_Stop))
        TemplateEventDescriptor(Microsoft_Windows_Dwm_UdwmHandle, &UdwmEstablishTransport_Stop);
    return hr;
}
