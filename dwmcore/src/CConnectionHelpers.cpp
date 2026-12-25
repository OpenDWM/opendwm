// docs/CConnectionHelpers.md

#include "CConnectionHelpers.h"
#include "CMilConnection.h"
#include "CMilConnectionManager.h"
#include "CMilCrossThreadTransport.h"
#include "CMILTransportGroup.h"
#include "CTransportHelpers.h"
#include "Instrumentation.h"

// 0x7FF4E100534 CConnectionHelpers::CreateConnectionFromTransport
// A client connection on the transport, after the handshake.
HRESULT CConnectionHelpers::CreateConnectionFromTransport(IMilCommandTransport *pTransport,
                                                          const MIL_TRANSPORT_PARAMETERS *pParameters,
                                                          CMilConnection **ppConnection)
{
    HRESULT hr;
    CMilConnection *pConnection = HeapNewClear<CMilConnection>(pTransport);
    if (!pConnection)
    {
        hr = E_OUTOFMEMORY;
        DoStackCapture(hr, 126);
        return hr;
    }

    pConnection->AddRef();
    hr = pConnection->InitializeClientTransport(pParameters);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 130);
        pConnection->Release();
    }
    else
    {
        *ppConnection = pConnection;
    }
    return hr;
}

// 0x7FF4E100790 CConnectionHelpers::CreatePacketTransport
// Type 1: a CMilCrossThreadTransport to this manager's server. fGroup wraps it in a CMILTransportGroup.
//
// OpenDWM (../../docs/rdp-plan.md D8): Windows 7's type 2, a CMilTsTransport, is gone, and type 2 is E_UNEXPECTED like
// any other. It carried a remote session's commands over the WTS dynamic virtual channel "dwmprox" to the client's own
// dwmcore, which composed the session (Windows 7's DWM remoting); a remote session is composed here now and goes out
// through rdsdwmdr (D4). docs/CMilTsTransport.md describes the original class. Its functions, removed:
// 0x7FF4E142190 CMilTsTransport::CMilTsTransport, 0x7FF4E1421EC ~CMilTsTransport (deleting destructor 0x7FF4E1421AC),
// 0x7FF4E142220 CMilTsTransport::CreatePacketTransport, 0x7FF4E142280 CMilTsTransport::ThreadMain,
// 0x7FF4E142298 CMilTsTransport::BackChannelThread, 0x7FF4E1424A8 CMilTsTransport::ShutdownHelper,
// 0x7FF4E142530 CMilTsTransport::ReadPacketFromChannel, 0x7FF4E1425BC CMilTsTransport::PostPacket,
// 0x7FF4E142660 CMilTsTransport::Open, 0x7FF4E142888 CMilTsTransport::Close,
// 0x7FF4E142898 CMilTsTransport::IsTransportConnected, 0x7FF4E1428A4 CMilTsTransport::GetMarshalType,
// 0x7FF4E1428B0 CMilTsTransport::TranslateCaptureReply, 0x7FF4E142AA4 CMilTsTransport::TranslateMetaRTCaptureReply,
// 0x7FF4E14303C CMilTsTransport::TranslateVariablePayloadReply,
// 0x7FF4E14317C CMilTsTransport::TranslateReplyAndPostMessageToClient,
// 0x7FF4E143260 CMilTsTransport::PostSimpleTransportNotificationToClient,
// 0x7FF4E1432E4 CMilTsTransport::DynVirtualChanRead, 0x7FF4E1434D8 CMilTsTransport::DynVirtualChanWrite,
// 0x7FF4E1435DC CMilTsTransport::AddRef, 0x7FF4E1435AC CMilTsTransport::Release.
HRESULT CConnectionHelpers::CreatePacketTransport(CMilConnectionManager *pManager,
                                                  const MIL_TRANSPORT_PARAMETERS *pParameters,
                                                  IMilCommandTransport **ppTransport)
{
    HRESULT hr;
    IMilCommandTransport *pTransport = nullptr;

    if (pParameters->type == 1)
    {
        CMilCrossThreadTransport *pCrossThread = nullptr;
        IFC(CMilCrossThreadTransport::CreatePacketTransport(pManager->GetServerConnectionManager(),
                                                            static_cast<MilMarshalType::Enum>(pParameters->marshalType),
                                                            &pCrossThread), 175);
        pTransport = pCrossThread;
    }
    else
    {
        hr = E_UNEXPECTED;
        DoStackCapture(hr, 193);
        return hr;
    }

    if (pParameters->fGroup)
    {
        CMILTransportGroup *pGroup = nullptr;
        IFC(InitializeTransportGroup(pTransport, pParameters, &pGroup), 209);
        pTransport->Release();
        pTransport = pGroup;
        if (pGroup)
        {
            pGroup->AddRef();
            pGroup->Release();
        }
    }

    *ppTransport = pTransport;
    pTransport = nullptr;

Cleanup:
    if (FAILED(hr) && pTransport)
        pTransport->Close();
    if (pTransport)
        pTransport->Release();
    return hr;
}

// 0x7FF4E1417B8 CConnectionHelpers::InitializeTransportGroup
HRESULT CConnectionHelpers::InitializeTransportGroup(IMilCommandTransport *pTransport,
                                                     const MIL_TRANSPORT_PARAMETERS *pParameters,
                                                     CMILTransportGroup **ppGroup)
{
    UNREFERENCED_PARAMETER(pParameters);
    CMILTransportGroup *pGroup = nullptr;
    HRESULT hr = CMILTransportGroup::Create(pTransport, &pGroup);
    if (SUCCEEDED(hr))
    {
        *ppGroup = pGroup;
        pGroup = nullptr;
    }
    else
    {
        DoStackCapture(hr, 261);
    }
    if (pGroup)
        delete pGroup;
    return hr;
}

// 0x7FF4E14169C CConnectionHelpers::CreateTransportParameters
// The default parameters of this session: the generation and connected state from DwmGetTransportAttributes (connected
// when it is not available). fLocal is not read since ../../docs/rdp-plan.md D8: Windows 7 chose the TS transport
// (type 2) when the DWM reported remoting and fLocal was clear; OpenDWM's DWM composes remote sessions itself and never
// reports remoting.
HRESULT CConnectionHelpers::CreateTransportParameters(bool fLocal, MIL_TRANSPORT_PARAMETERS **ppParameters,
                                                      unsigned __int64 *pcbParameters)
{
    UNREFERENCED_PARAMETER(fLocal);
    HRESULT hr;
    MIL_TRANSPORT_PARAMETERS *pParameters = nullptr;
    int fIsRemoting = 0;
    int fIsConnected = 0;
    ULONG generation = 0;

    hr = CTransportHelpers::GetTransportParameters(&fIsRemoting, &fIsConnected, &generation);
    if (hr == E_INVALIDARG || hr == DWM_E_COMPOSITIONDISABLED)
        fIsConnected = 1;

    hr = WPF::HrAlloc(0, sizeof(MIL_TRANSPORT_PARAMETERS), &pParameters);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 71);
    }
    else
    {
        memset(pParameters, 0, sizeof(*pParameters));
        pParameters->fConnected = fIsConnected;
        pParameters->generation = generation;
        *ppParameters = pParameters;
        *pcbParameters = sizeof(MIL_TRANSPORT_PARAMETERS);
        pParameters = nullptr;
    }

    GpFree(pParameters);
    return hr;
}
