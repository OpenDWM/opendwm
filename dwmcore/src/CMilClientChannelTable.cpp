// docs/CMilClientChannelTable.md

#include "CMilClientChannelTable.h"
#include "Instrumentation.h"

// 0x7FF4E100BEC CMilClientChannelTable::CMilClientChannelTable
CMilClientChannelTable::CMilClientChannelTable() : HANDLE_TABLE(sizeof(CLIENT_CHANNEL_HANDLE_ENTRY))
{
    m_lock.m_fInitialized = false;
    m_cChannels = 0;
}

// 0x7FF4E11A728 CMilClientChannelTable::~CMilClientChannelTable
CMilClientChannelTable::~CMilClientChannelTable()
{
    m_lock.DeInit();
}

// 0x7FF4E0FFFA0 CMilClientChannelTable::Initialize
HRESULT CMilClientChannelTable::Initialize()
{
    return TraceHR(m_lock.Init(), 30);
}

// 0x7FF4E0E0270 CMilClientChannelTable::GetMasterTableEntry
HRESULT CMilClientChannelTable::GetMasterTableEntry(UINT id, CLIENT_CHANNEL_HANDLE_ENTRY **ppEntry)
{
    if (!ValidEntry(id))
    {
        DoStackCapture(E_HANDLE, 46);
        return E_HANDLE;
    }
    *ppEntry = EntryAt<CLIENT_CHANNEL_HANDLE_ENTRY>(id);
    return S_OK;
}

// 0x7FF4E0FE94C CMilClientChannelTable::GetNewChannelEntry
// A new channel id with its sync event.
HRESULT CMilClientChannelTable::GetNewChannelEntry(UINT *pId, CLIENT_CHANNEL_HANDLE_ENTRY **ppEntry)
{
    HRESULT hr;
    CCriticalSectionLock lock(&m_lock);
    CLIENT_CHANNEL_HANDLE_ENTRY *pEntry = nullptr;
    UINT id = 0;

    IFC(GetNewEntry(1, &id), 86);
    IFC(GetMasterTableEntry(id, &pEntry), 88);

    pEntry->pChannel = nullptr;
    pEntry->reserved10 = nullptr;
    pEntry->reserved18 = nullptr;
    SetLastError(0);
    pEntry->hSyncEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (!pEntry->hSyncEvent)
        IFCFAIL(HrFromLastError(), 93);

    m_cChannels++;
    *pId = id;
    *ppEntry = pEntry;

Cleanup:
    return hr;
}

// 0x7FF4E118A80 CMilClientChannelTable::DestroyHandle
// The caller has released the channel.
void CMilClientChannelTable::DestroyHandle(UINT id)
{
    CCriticalSectionLock lock(&m_lock);
    CLIENT_CHANNEL_HANDLE_ENTRY *pEntry = nullptr;

    HRESULT hr = GetMasterTableEntry(id, &pEntry);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 136);
    }
    else
    {
        CloseHandle(pEntry->hSyncEvent);
        HANDLE_TABLE::DestroyHandle(id);
        m_cChannels--;
    }
}
