// docs/CMILGroupNotificationTransport.md

#include "CMILGroupNotificationTransport.h"
#include "CMILTransportGroup.h"
#include "CTransportCmdPacker.h"
#include "Instrumentation.h"

// 0x7FF4E14678C CMILGroupNotificationTransport::CMILGroupNotificationTransport
CMILGroupNotificationTransport::CMILGroupNotificationTransport(CMILTransportGroup *pGroup,
                                                               IMilNotificationTransport *pNotify, bool fForward)
{
    m_fForward = fForward;
    m_pGroup = pGroup;
    if (pGroup)
        pGroup->AddRef();
    m_pNotify = pNotify;
    if (pNotify)
        pNotify->AddRef();
}

// 0x7FF4E146838 CMILGroupNotificationTransport::~CMILGroupNotificationTransport (deleting destructor thunk
// 0x7FF4E146AEC)
CMILGroupNotificationTransport::~CMILGroupNotificationTransport()
{
    if (m_pGroup)
    {
        m_pGroup->Release();
        m_pGroup = nullptr;
    }
    if (m_pNotify)
    {
        m_pNotify->Release();
        m_pNotify = nullptr;
    }
}

// 0x7FF4E14689C CMILGroupNotificationTransport::Create
HRESULT CMILGroupNotificationTransport::Create(CMILTransportGroup *pGroup, IMilNotificationTransport *pNotify,
                                               bool fForward, CMILGroupNotificationTransport **ppTransport)
{
    CMILGroupNotificationTransport *pTransport =
        HeapNewClear<CMILGroupNotificationTransport>(pGroup, pNotify, fForward);
    if (!pTransport)
    {
        DoStackCapture(E_OUTOFMEMORY, 79);
        return E_OUTOFMEMORY;
    }
    *ppTransport = pTransport;
    pTransport->AddRef();
    return S_OK;
}

// 0x7FF4E140930 [thunk]:CMILGroupNotificationTransport::QueryInterface (folded; adjustor 0x7FF4E140920)
HRESULT STDMETHODCALLTYPE CMILGroupNotificationTransport::QueryInterface(REFIID riid, void **ppv)
{
    return InternalQueryInterface(riid, ppv);
}

// 0x7FF4E0B1274 CMILGroupNotificationTransport::AddRef (folded; adjustor 0x7FF4E140910)
ULONG STDMETHODCALLTYPE CMILGroupNotificationTransport::AddRef()
{
    return InternalAddRef();
}

// 0x7FF4E0B1284 CMILGroupNotificationTransport::Release
ULONG STDMETHODCALLTYPE CMILGroupNotificationTransport::Release()
{
    return InternalRelease();
}

// 0x7FF4E146938 CMILGroupNotificationTransport::HrFindInterface
HRESULT CMILGroupNotificationTransport::HrFindInterface(REFIID riid, void **ppv)
{
    if (!ppv)
        return E_INVALIDARG;
    if (riid != IID_IMilNotificationTransport)
        return E_NOINTERFACE;
    *ppv = static_cast<IMilNotificationTransport *>(this);
    return S_OK;
}

// 0x7FF4E146980 CMILGroupNotificationTransport::PostMessageToClient
// The first version reply (or a connection lost before it) goes to the group, never to the client: the group
// answers the client itself. A second version reply is malformed.
HRESULT CMILGroupNotificationTransport::PostMessageToClient(const UCE_RDP_HEADER *pPacket)
{
    HRESULT hr;
    const MIL_MESSAGE *pMessage = nullptr;
    const void *pvData = nullptr;
    UINT cbData = 0;

    IFC(CTransportCmdPacker::ParseNotificationPacket(pPacket, &pMessage, &cbData, &pvData), 148);

    if (pPacket->cmdType == MilRdpControl::ControlNotification && pMessage->type == MilMessageClass::VersionReply)
    {
        bool fSupported = false;
        if (m_fVersionReplied)
            IFCFAIL(UCEERR_MALFORMEDPACKET, 166);
        m_fVersionReplied = true;
        IFC(CTransportCmdPacker::CheckVersionReply(pMessage, pvData, cbData, &fSupported), 180);
        IFC(m_pGroup->SupportedVersionCallback(fSupported), 182);
    }
    else
    {
        if (!m_fVersionReplied && pPacket->cmdType == MilRdpControl::ControlNotification &&
            (pMessage->type == MilMessageClass::ConnectionLost || pMessage->type == MilMessageClass::Invalid))
        {
            m_fVersionReplied = true;
            IFC(m_pGroup->SupportedVersionCallback(false), 203);
        }
        if (m_fForward)
            IFC(m_pNotify->PostMessageToClient(pPacket), 214);
    }

Cleanup:
    return hr;
}

// 0x7FF4E146AB0 CMILGroupNotificationTransport::GetMarshalType
// The client's, for the primary's sink; 0 for the others.
HRESULT CMILGroupNotificationTransport::GetMarshalType(MilMarshalType::Enum *pType)
{
    HRESULT hr = S_OK;
    *pType = static_cast<MilMarshalType::Enum>(0);
    if (m_fForward)
        hr = TraceHR(m_pNotify->GetMarshalType(pType), 233);
    return hr;
}
