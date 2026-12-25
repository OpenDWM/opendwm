// docs/CMILTransportGroup.md

#include "CMILTransportGroup.h"
#include "CMILGroupNotificationTransport.h"
#include "CTransportCmdPacker.h"
#include "Instrumentation.h"

// 0x7FF4E1435F0 CMILTransportGroup::CMILTransportGroup
CMILTransportGroup::CMILTransportGroup(IMilCommandTransport *pPrimary)
{
    m_cTransports = 1;
    m_lock.m_fInitialized = false;
    m_cRef = 1;
    m_pPrimary = pPrimary;
    if (pPrimary)
        pPrimary->AddRef();
    m_secondaries.Blink = &m_secondaries;
    m_secondaries.Flink = &m_secondaries;
    m_primaryMarshalType = pPrimary->GetMarshalType();
}

// 0x7FF4E14369C CMILTransportGroup::~CMILTransportGroup (deleting destructor 0x7FF4E14365C)
CMILTransportGroup::~CMILTransportGroup()
{
    CloseHandle(m_hVersionEvent);
    m_lock.DeInit();
}

// 0x7FF4E1436DC CMILTransportGroup::Create
HRESULT CMILTransportGroup::Create(IMilCommandTransport *pPrimary, CMILTransportGroup **ppGroup)
{
    HRESULT hr;
    CMILTransportGroup *pGroup = HeapNewClear<CMILTransportGroup>(pPrimary);
    if (!pGroup)
    {
        hr = E_OUTOFMEMORY;
        DoStackCapture(hr, 76);
        return hr;
    }

    hr = pGroup->Initialize();
    if (FAILED(hr))
    {
        DoStackCapture(hr, 78);
    }
    else
    {
        *ppGroup = pGroup;
        pGroup->AddRef();
    }
    pGroup->Release();
    return hr;
}

// 0x7FF4E14377C CMILTransportGroup::Initialize
HRESULT CMILTransportGroup::Initialize()
{
    HRESULT hr;
    IFC(m_lock.Init(), 110);
    SetLastError(0);
    m_hVersionEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!m_hVersionEvent)
        IFCFAIL(HrFromLastError(), 122);
Cleanup:
    return hr;
}

// 0x7FF4E143800 CMILTransportGroup::PostPacket
// A version request goes to every member; the group answers the client itself once all have replied (at most 1 s),
// with "supported" only when every member supports the version.
HRESULT CMILTransportGroup::PostPacket(UCE_RDP_HEADER *pPacket)
{
    HRESULT hr;

    if (pPacket->cmdType != MilRdpControl::VersionRequest)
    {
        IFC(PostPacketImpl(pPacket), 191);
        return hr;
    }

    if (m_cTransports > 0x7FFFFFFF)
    {
        m_cPendingVersionReplies = -1;
        IFCFAIL(HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW), 151);
    }
    m_cPendingVersionReplies = m_cTransports;
    m_fVersionSupported = true;

    IFC(PostPacketImpl(pPacket), 164);

    SetLastError(0);
    if (WaitForSingleObject(m_hVersionEvent, 1000) != WAIT_OBJECT_0)
        IFCFAIL(HrFromLastError(), 173);

    IFC(CTransportCmdPacker::PostVersionReplyNotification(m_pNotify, m_fVersionSupported), 183);

Cleanup:
    return hr;
}

// 0x7FF4E1438D8 CMILTransportGroup::PostPacketImpl
// Each secondary gets its own copy (a failing one is dropped from the group), then the primary the original.
HRESULT CMILTransportGroup::PostPacketImpl(UCE_RDP_HEADER *pPacket)
{
    HRESULT hr;
    CCriticalSectionLock lock(&m_lock);
    void *pvCopy = nullptr;

    IFC(WPF::HrAlloc(0, pPacket->cbSize, &pvCopy), 235);

    for (LIST_ENTRY *pEntry = m_secondaries.Flink; pEntry != &m_secondaries;)
    {
        SECONDARY *pSecondary = CONTAINING_RECORD(pEntry, SECONDARY, link);
        pEntry = pEntry->Flink;
        memcpy(pvCopy, pPacket, pPacket->cbSize);
        IMilCommandTransport *pTransport = pSecondary->pTransport;
        HRESULT hrPost = pTransport->PostPacket(static_cast<UCE_RDP_HEADER *>(pvCopy));
        if (FAILED(hrPost))
        {
            DoStackCapture(hrPost, 260);
            IFC(RemoveSecondaryTransport(pTransport), 264);
        }
    }

    if (m_fPrimaryOpen)
        IFC(m_pPrimary->PostPacket(pPacket), 276);

Cleanup:
    GpFree(pvCopy);
    return hr;
}

// 0x7FF4E1439E0 CMILTransportGroup::Open
// Every member is opened with its own CMILGroupNotificationTransport; the primary's forwards to pNotify.
HRESULT CMILTransportGroup::Open(IMilNotificationTransport *pNotify)
{
    HRESULT hr;
    CCriticalSectionLock lock(&m_lock);

    m_pNotify = pNotify;
    if (pNotify)
        pNotify->AddRef();

    IFC(CreateNotificationTransports(pNotify), 318);

    for (LIST_ENTRY *pEntry = m_secondaries.Flink; pEntry != &m_secondaries;)
    {
        SECONDARY *pSecondary = CONTAINING_RECORD(pEntry, SECONDARY, link);
        pEntry = pEntry->Flink;
        IFC(pSecondary->pTransport->Open(pSecondary->pNotify), 336);
        pSecondary->fOpen = true;
    }

    IFC(m_pPrimary->Open(m_pPrimaryNotify), 345);
    m_fPrimaryOpen = true;

Cleanup:
    if (FAILED(hr))
        Close();
    return hr;
}

// 0x7FF4E143ACC CMILTransportGroup::Close
void CMILTransportGroup::Close()
{
    CCriticalSectionLock lock(&m_lock);

    ReleaseSecondaryTransports();
    if (m_fPrimaryOpen)
    {
        m_pPrimary->Close();
        if (m_pPrimary)
        {
            m_pPrimary->Release();
            m_pPrimary = nullptr;
        }
        if (m_pPrimaryNotify)
        {
            m_pPrimaryNotify->Release();
            m_pPrimaryNotify = nullptr;
        }
        m_fPrimaryOpen = false;
    }
    if (m_pNotify)
    {
        m_pNotify->Release();
        m_pNotify = nullptr;
    }
}

// 0x7FF4E143B60 CMILTransportGroup::IsTransportConnected
bool CMILTransportGroup::IsTransportConnected()
{
    return m_fPrimaryOpen && m_pPrimary->IsTransportConnected();
}

// 0x7FF4E143B90 CMILTransportGroup::GetMarshalType
// The highest of the members'.
MilMarshalType::Enum CMILTransportGroup::GetMarshalType()
{
    CCriticalSectionLock lock(&m_lock);
    int marshalType = m_primaryMarshalType;
    for (LIST_ENTRY *pEntry = m_secondaries.Flink; pEntry != &m_secondaries;)
    {
        SECONDARY *pSecondary = CONTAINING_RECORD(pEntry, SECONDARY, link);
        pEntry = pEntry->Flink;
        int secondaryType = pSecondary->pTransport->GetMarshalType();
        if (secondaryType > marshalType)
            marshalType = secondaryType;
    }
    return static_cast<MilMarshalType::Enum>(marshalType);
}

// 0x7FF4E143C04 CMILTransportGroup::RemoveSecondaryTransport
// E_INVALIDARG when the transport is not a member.
HRESULT CMILTransportGroup::RemoveSecondaryTransport(IMilCommandTransport *pTransport)
{
    HRESULT hr = E_INVALIDARG;
    CCriticalSectionLock lock(&m_lock);

    for (LIST_ENTRY *pEntry = m_secondaries.Flink; pEntry != &m_secondaries;)
    {
        SECONDARY *pSecondary = CONTAINING_RECORD(pEntry, SECONDARY, link);
        pEntry = pEntry->Flink;
        if (pSecondary->pTransport == pTransport)
        {
            pSecondary->link.Blink->Flink = pSecondary->link.Flink;
            pSecondary->link.Flink->Blink = pSecondary->link.Blink;
            m_cTransports--;
            if (pSecondary->pTransport)
            {
                pSecondary->pTransport->Release();
                pSecondary->pTransport = nullptr;
            }
            if (pSecondary->pNotify)
            {
                pSecondary->pNotify->Release();
                pSecondary->pNotify = nullptr;
            }
            WPF::g_pProcessHeap->Free(pSecondary);
            hr = S_OK;
            break;
        }
    }
    return hr;
}

// 0x7FF4E143CD0 CMILTransportGroup::ReleaseSecondaryTransports
void CMILTransportGroup::ReleaseSecondaryTransports()
{
    CCriticalSectionLock lock(&m_lock);
    while (m_secondaries.Flink != &m_secondaries)
    {
        LIST_ENTRY *pEntry = m_secondaries.Flink;
        m_secondaries.Flink = pEntry->Flink;
        pEntry->Flink->Blink = &m_secondaries;
        m_cTransports--;

        SECONDARY *pSecondary = CONTAINING_RECORD(pEntry, SECONDARY, link);
        if (pSecondary->fOpen)
            pSecondary->pTransport->Close();
        if (pSecondary->pTransport)
        {
            pSecondary->pTransport->Release();
            pSecondary->pTransport = nullptr;
        }
        if (pSecondary->pNotify)
        {
            pSecondary->pNotify->Release();
            pSecondary->pNotify = nullptr;
        }
        WPF::g_pProcessHeap->Free(pSecondary);
    }
}

// 0x7FF4E143D80 CMILTransportGroup::CreateNotificationTransports
// The secondaries' sinks only report the version; the primary's also forwards to pNotify.
HRESULT CMILTransportGroup::CreateNotificationTransports(IMilNotificationTransport *pNotify)
{
    HRESULT hr;

    for (LIST_ENTRY *pEntry = m_secondaries.Flink; pEntry != &m_secondaries;)
    {
        SECONDARY *pSecondary = CONTAINING_RECORD(pEntry, SECONDARY, link);
        pEntry = pEntry->Flink;
        CMILGroupNotificationTransport *pSink = nullptr;
        IFC(CMILGroupNotificationTransport::Create(this, nullptr, false, &pSink), 645);
        pSecondary->pNotify = pSink;
        if (pSink)
        {
            pSink->AddRef();
            pSink->Release();
        }
    }

    IFC(CMILGroupNotificationTransport::Create(this, pNotify, true, &m_pPrimaryNotify), 662);

Cleanup:
    return hr;
}

// 0x7FF4E143E40 CMILTransportGroup::SupportedVersionCallback
// A member's version reply; the last one wakes PostPacket.
HRESULT CMILTransportGroup::SupportedVersionCallback(bool fSupported)
{
    HRESULT hr = S_OK;
    if (!fSupported)
        m_fVersionSupported = false;
    if (InterlockedDecrement(&m_cPendingVersionReplies) == 0)
    {
        SetLastError(0);
        if (!SetEvent(m_hVersionEvent))
        {
            hr = HrFromLastError();
            DoStackCapture(hr, 704);
        }
    }
    return hr;
}

// 0x7FF4E143EE4 CMILTransportGroup::AddRef
ULONG CMILTransportGroup::AddRef()
{
    return InterlockedIncrement(&m_cRef);
}

// 0x7FF4E143EB0 CMILTransportGroup::Release
ULONG CMILTransportGroup::Release()
{
    ULONG cRef = InterlockedDecrement(&m_cRef);
    if (cRef == 0)
        delete this;
    return cRef;
}
