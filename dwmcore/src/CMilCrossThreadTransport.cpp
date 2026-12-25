// docs/CMilCrossThreadTransport.md

#include "CMilCrossThreadTransport.h"
#include "CConnectionContext.h"
#include "CMilServerConnectionManager.h"
#include "Instrumentation.h"

// 0x7FF4E10088C CMilCrossThreadTransport::CMilCrossThreadTransport
// The marshal type is clamped to 1..4; 0 means CrossThread.
CMilCrossThreadTransport::CMilCrossThreadTransport(CMilServerConnectionManager *pManager,
                                                   MilMarshalType::Enum marshalType)
{
    m_pManager = pManager;
    if (pManager)
        pManager->AddRef();

    if (marshalType)
    {
        int type = static_cast<int>(marshalType);
        if (type < 1)
            type = 1;
        if (type > 4)
            type = 4;
        m_marshalType = static_cast<MilMarshalType::Enum>(type);
    }
    else
    {
        m_marshalType = MilMarshalType::CrossThread;
    }
    m_cRef = 1;
}

// 0x7FF4E11A858 CMilCrossThreadTransport::~CMilCrossThreadTransport (deleting destructor 0x7FF4E11A818)
// Shuts the connection's channels down (waiting for their resources to go) before letting the server end go.
CMilCrossThreadTransport::~CMilCrossThreadTransport()
{
    if (m_pConnection)
    {
        m_pConnection->ShutDownAllChannels();
        if (m_pConnection)
        {
            m_pConnection->Release();
            m_pConnection = nullptr;
        }
        m_pConnection = nullptr;
    }
    if (m_pManager)
    {
        m_pManager->Release();
        m_pManager = nullptr;
    }
}

// 0x7FF4E10081C CMilCrossThreadTransport::CreatePacketTransport
HRESULT CMilCrossThreadTransport::CreatePacketTransport(CMilServerConnectionManager *pManager,
                                                        MilMarshalType::Enum marshalType,
                                                        CMilCrossThreadTransport **ppTransport)
{
    CMilCrossThreadTransport *pTransport = HeapNewClear<CMilCrossThreadTransport>(pManager, marshalType);
    if (!pTransport)
    {
        DoStackCapture(E_OUTOFMEMORY, 97);
        return E_OUTOFMEMORY;
    }
    *ppTransport = pTransport;
    return S_OK;
}

// 0x7FF4E0D9DB0 CMilCrossThreadTransport::PostPacket
// Ignored before Open. The data after the 16-byte header goes along (NULL when there is none).
HRESULT CMilCrossThreadTransport::PostPacket(UCE_RDP_HEADER *pPacket)
{
    HRESULT hr = S_OK;
    if (m_fConnected)
    {
        if (pPacket->cbSize < 16)
            IFCFAIL(UCEERR_MALFORMEDPACKET, 132);
        IFC(m_pConnection->SendPacketToConnection(pPacket,
                                                  pPacket->cbSize != 16 ? reinterpret_cast<BYTE *>(pPacket) + 16 : nullptr,
                                                  pPacket->cbSize - 16), 145);
    }
Cleanup:
    return hr;
}

// 0x7FF4E100A74 CMilCrossThreadTransport::Open
// Opens the server end; its notifications go to pNotify (the client's CMilConnection).
HRESULT CMilCrossThreadTransport::Open(IMilNotificationTransport *pNotify)
{
    HRESULT hr = m_pManager->OpenConnection(m_marshalType, pNotify, &m_pConnection);
    if (FAILED(hr))
        DoStackCapture(hr, 173);
    else
        m_fConnected = true;
    return hr;
}

// 0x7FF4E11A5D4 CMilCrossThreadTransport::Close
void CMilCrossThreadTransport::Close()
{
    m_pConnection->Close();
}

// 0x7FF4E10C020 CMilCrossThreadTransport::IsTransportConnected
bool CMilCrossThreadTransport::IsTransportConnected()
{
    return m_fConnected;
}

// 0x7FF4E0D723C CMilCrossThreadTransport::GetMarshalType
MilMarshalType::Enum CMilCrossThreadTransport::GetMarshalType()
{
    return m_marshalType;
}

// 0x7FF4E0FFE78 CMilCrossThreadTransport::AddRef
ULONG CMilCrossThreadTransport::AddRef()
{
    return InterlockedIncrement(&m_cRef);
}

// 0x7FF4E0FFE48 CMilCrossThreadTransport::Release
ULONG CMilCrossThreadTransport::Release()
{
    ULONG cRef = InterlockedDecrement(&m_cRef);
    if (cRef == 0)
        delete this;
    return cRef;
}
