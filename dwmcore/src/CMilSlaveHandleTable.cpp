// docs/CMilSlaveHandleTable.md

#include "CMilSlaveHandleTable.h"
#include "CComposition.h"
#include "CMilCyclicResourceListEntry.h"
#include "CMilSlaveResource.h"
#include "CResourceFactory.h"
#include "Instrumentation.h"

// 0x7FF4E0FF48C CMilSlaveHandleTable::CMilSlaveHandleTable
CMilSlaveHandleTable::CMilSlaveHandleTable() : m_table(sizeof(HANDLE_ENTRY))
{
    m_pComposition = nullptr;
    m_fHasExpressions = false;
    m_cyclicResources.Blink = &m_cyclicResources;
    m_cyclicResources.Flink = &m_cyclicResources;
}

// 0x7FF4E118A00 CMilSlaveHandleTable::~CMilSlaveHandleTable
CMilSlaveHandleTable::~CMilSlaveHandleTable()
{
    ReleaseHandleTableEntries(nullptr);
    BreakLinksForCyclicResources();
}

// 0x7FF4E0DAEC8 CMilSlaveHandleTable::GetEntry
CMilSlaveHandleTable::HANDLE_ENTRY *CMilSlaveHandleTable::GetEntry(UINT h) const
{
    return m_table.ValidEntry(h) ? m_table.EntryAt<HANDLE_ENTRY>(h) : nullptr;
}

// 0x7FF4E0DAC60 CMilSlaveHandleTable::GetResource
// The resource of a handle when it is of the type (resource->IsOfType); no reference is added.
CMilSlaveResource *CMilSlaveHandleTable::GetResource(UINT h, MIL_RESOURCE_TYPE type) const
{
    if (m_table.ValidEntry(h))
    {
        CMilSlaveResource *pResource = m_table.EntryAt<HANDLE_ENTRY>(h)->pResource;
        if (pResource && pResource->IsOfType(type))
            return pResource;
    }
    return nullptr;
}

// 0x7FF4E0DAE58 CMilSlaveHandleTable::GetObjectType
MIL_RESOURCE_TYPE CMilSlaveHandleTable::GetObjectType(UINT h)
{
    return static_cast<MIL_RESOURCE_TYPE>(m_table.GetObjectType(h));
}

// 0x7FF4E0DBAA4 CMilSlaveHandleTable::DeleteHandle
// Releases the handle's resource and frees the entry. E_HANDLE (no trace) when the handle is not in use.
HRESULT CMilSlaveHandleTable::DeleteHandle(UINT h)
{
    HANDLE_ENTRY *pEntry = GetEntry(h);
    if (!pEntry || !pEntry->type)
        return E_HANDLE;

    if (pEntry->pResource)
    {
        pEntry->pResource->Release();
        pEntry->pResource = nullptr;
    }
    m_table.DestroyHandle(h);
    return S_OK;
}

// 0x7FF4E0DC330 CMilSlaveHandleTable::AllocateEntryAtHandle
// Takes the entry of the handle the client chose; it must be free.
HRESULT CMilSlaveHandleTable::AllocateEntryAtHandle(UINT h, MIL_RESOURCE_TYPE type, HANDLE_ENTRY **ppEntry)
{
    HRESULT hr = m_table.AssignEntry(h, type);
    if (SUCCEEDED(hr))
    {
        HANDLE_ENTRY *pEntry = m_table.EntryAt<HANDLE_ENTRY>(h);
        *ppEntry = pEntry;
        pEntry->pResource = nullptr;
    }
    return hr;
}

// 0x7FF4E0DC5A0 CMilSlaveHandleTable::InitializeHandle
// Stores the resource in its (allocated) entry, with a reference.
HRESULT CMilSlaveHandleTable::InitializeHandle(UINT h, CMilSlaveResource *pResource)
{
    HANDLE_ENTRY *pEntry = GetEntry(h);
    if (!pEntry)
        return E_HANDLE;
    pEntry->pResource = pResource;
    pResource->AddRef();
    return S_OK;
}

// 0x7FF4E0DC4C4 CMilSlaveHandleTable::CreateEmptyResource
// CHANNEL_CREATERESOURCE: allocates the client's handle, creates the resource (HWND targets through
// AllocateAndCreateHWndTarget) and initializes it. *ppResource gets the creation reference.
HRESULT CMilSlaveHandleTable::CreateEmptyResource(CComposition *pComposition, IMilServerChannel *pChannel,
                                                  const MILCMD_CHANNEL_CREATERESOURCE *pCmd,
                                                  CMilSlaveResource **ppResource)
{
    HRESULT hr;
    CMilSlaveResource *pResource = nullptr;
    HANDLE_ENTRY *pEntry = nullptr;

    if (pCmd->resType == TYPE_HWNDRENDERTARGET || pCmd->resType == TYPE_DESKTOPRENDERTARGET)
    {
        hr = AllocateAndCreateHWndTarget(pComposition, pChannel, pCmd, &pResource);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 71);
            goto Cleanup;
        }
    }
    else
    {
        IFC(AllocateEntryAtHandle(pCmd->handle, pCmd->resType, &pEntry), 50);

        hr = CResourceFactory::Create(pComposition, this, pCmd->resType, &pResource);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 57);
            goto Cleanup;
        }
    }

    IFC(pResource->Initialize(), 79);
    IFC(InitializeHandle(pCmd->handle, pResource), 80);

    *ppResource = pResource;
    pResource = nullptr;
    pEntry = nullptr;

Cleanup:
    if (FAILED(hr))
    {
        if (pEntry)
            DeleteHandle(pCmd->handle);
        if (pResource)
            pResource->Release();
    }
    return hr;
}

// 0x7FF4E1025B0 CMilSlaveHandleTable::AllocateAndCreateHWndTarget
// The HWND targets depend on the marshal type: a remote (TS) composition gets window render targets instead.
// 0x18 -> 0x1A when the marshal type is 4; 0x19 -> 0x19 up to marshal type 2, else 0x1B.
HRESULT CMilSlaveHandleTable::AllocateAndCreateHWndTarget(CComposition *pComposition, IMilServerChannel *pChannel,
                                                          const MILCMD_CHANNEL_CREATERESOURCE *pCmd,
                                                          CMilSlaveResource **ppResource)
{
    UNREFERENCED_PARAMETER(pChannel);
    HRESULT hr;
    HANDLE_ENTRY *pEntry = nullptr;
    CMilSlaveResource *pResource = nullptr;
    MIL_RESOURCE_TYPE type = TYPE_NULL;

    if (pCmd->resType == TYPE_HWNDRENDERTARGET)
    {
        type = TYPE_HWNDRENDERTARGET;
        if (pComposition->GetMarshalType() == MilMarshalType::Remote)
            type = TYPE_WINDOWRENDERTARGET;
    }
    else if (pCmd->resType == TYPE_DESKTOPRENDERTARGET)
    {
        type = TYPE_WINDOWRENDERTARGET_1B;
        if (static_cast<int>(pComposition->GetMarshalType()) <= MilMarshalType::CrossThread)
            type = TYPE_DESKTOPRENDERTARGET;
    }

    hr = AllocateEntryAtHandle(pCmd->handle, type, &pEntry);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 512);
    }
    else
    {
        hr = CResourceFactory::Create(pComposition, this, type, &pResource);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 519);
        }
        else
        {
            pEntry = nullptr;
            *ppResource = pResource;
            pResource = nullptr;
        }
    }

    if (FAILED(hr))
    {
        if (pEntry)
            DeleteHandle(pCmd->handle);
        if (pResource)
            pResource->Release();
    }
    return hr;
}

// 0x7FF4E0E1A14 CMilSlaveHandleTable::DuplicateHandle
// CHANNEL_DUPLICATEHANDLE: the target channel's handle hDuplicate refers to this table's resource h.
HRESULT CMilSlaveHandleTable::DuplicateHandle(IMilServerChannel *pChannel, UINT h, IMilServerChannel *pTargetChannel,
                                              UINT hDuplicate)
{
    UNREFERENCED_PARAMETER(pChannel);
    HRESULT hr;
    HANDLE_ENTRY *pNewEntry = nullptr;
    CMilSlaveHandleTable *pTargetTable = pTargetChannel->GetChannelTable();

    IFC(pTargetTable->AllocateEntryAtHandle(hDuplicate, GetObjectType(h), &pNewEntry), 345);

    {
        HANDLE_ENTRY *pEntry = GetEntry(h);
        if (!pEntry)
            IFCFAIL(E_POINTER, 354);
        if (!pEntry->pResource)
            IFCFAIL(E_POINTER, 355);

        pNewEntry->pResource = pEntry->pResource;
        pEntry->pResource->AddRef();
    }

Cleanup:
    return hr;
}

// 0x7FF4E1188C0 CMilSlaveHandleTable::ReleaseHandleTableEntries
// Releases every resource: through the composition (which detaches windows and targets) or, without one (the
// destructor), directly. Returns whether there was any.
bool CMilSlaveHandleTable::ReleaseHandleTableEntries(CComposition *pComposition)
{
    bool fReleased = false;
    for (UINT h = 0; h < m_table.GetCapacity(); h++)
    {
        HANDLE_ENTRY *pEntry = GetEntry(h);
        if (pEntry && pEntry->pResource)
        {
            if (pComposition)
            {
                pComposition->ReleaseResource(this, h, pEntry->pResource, true);
            }
            else
            {
                pEntry->pResource->Release();
                m_table.DestroyHandle(h);
            }
            fReleased = true;
        }
    }
    return fReleased;
}

// 0x7FF4E118A40 CMilSlaveHandleTable::BreakLinksForCyclicResources
// The group resources still alive hold each other: each one drops its references to the others.
void CMilSlaveHandleTable::BreakLinksForCyclicResources()
{
    while (m_cyclicResources.Flink != &m_cyclicResources)
    {
        LIST_ENTRY *pLink = m_cyclicResources.Flink;
        m_cyclicResources.Flink = pLink->Flink;
        pLink->Flink->Blink = &m_cyclicResources;

        CMilCyclicResourceListEntry *pEntry = CONTAINING_RECORD(pLink, CMilCyclicResourceListEntry, m_link);
        pEntry->m_link.Flink = &pEntry->m_link;
        pEntry->m_link.Blink = &pEntry->m_link;

        CMilSlaveResource *pResource = pEntry->GetResource();
        pResource->AddRef();
        pResource->UnRegisterNotifiers();
        pResource->NotifyOnChanged(NotificationEventArgs::None);
        pResource->Release();
    }
}
