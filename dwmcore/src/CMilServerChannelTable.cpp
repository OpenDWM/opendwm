// docs/CMilServerChannelTable.md

#include "CMilServerChannelTable.h"
#include "CMilServerChannel.h"
#include "Instrumentation.h"

// 0x7FF4E100DC8 CMilServerChannelTable::CMilServerChannelTable
CMilServerChannelTable::CMilServerChannelTable() : HANDLE_TABLE(sizeof(SERVER_CHANNEL_HANDLE_ENTRY))
{
}

// 0x7FF4E1199A0 CMilServerChannelTable::~CMilServerChannelTable
// The channels are gone by now (CConnectionContext::RemoveChannelFromTable).
CMilServerChannelTable::~CMilServerChannelTable()
{
}

// 0x7FF4E0DA8FC CMilServerChannelTable::GetSlaveTableEntry
HRESULT CMilServerChannelTable::GetSlaveTableEntry(UINT id, SERVER_CHANNEL_HANDLE_ENTRY **ppEntry)
{
    if (!ValidEntry(id))
    {
        DoStackCapture(E_HANDLE, 101);
        return E_HANDLE;
    }
    *ppEntry = EntryAt<SERVER_CHANNEL_HANDLE_ENTRY>(id);
    return S_OK;
}

// 0x7FF4E0FE424 CMilServerChannelTable::GetServerChannelTableEntry
HRESULT CMilServerChannelTable::GetServerChannelTableEntry(UINT id, SERVER_CHANNEL_HANDLE_ENTRY **ppEntry)
{
    if (!ValidEntry(id))
    {
        DoStackCapture(E_HANDLE, 45);
        return E_HANDLE;
    }
    *ppEntry = EntryAt<SERVER_CHANNEL_HANDLE_ENTRY>(id);
    return S_OK;
}

// 0x7FF4E0DA8A8 CMilServerChannelTable::GetServerChannel
// No reference is added.
HRESULT CMilServerChannelTable::GetServerChannel(UINT id, CMilServerChannel **ppChannel)
{
    HRESULT hr;
    SERVER_CHANNEL_HANDLE_ENTRY *pEntry = nullptr;

    IFC(GetSlaveTableEntry(id, &pEntry), 79);
    if (!pEntry->pChannel)
        IFCFAIL(E_HANDLE, 83);
    *ppChannel = pEntry->pChannel;

Cleanup:
    return hr;
}

// 0x7FF4E0FF390 CMilServerChannelTable::AssignChannelEntry
// Takes the client's channel id.
HRESULT CMilServerChannelTable::AssignChannelEntry(UINT id)
{
    return TraceHR(AssignEntry(id, 1), 30);
}

// 0x7FF4E118E30 CMilServerChannelTable::DestroyHandle
// Releases the channel and frees the id (the composition reference is the caller's).
void CMilServerChannelTable::DestroyHandle(UINT id)
{
    SERVER_CHANNEL_HANDLE_ENTRY *pEntry = nullptr;
    HRESULT hr = GetSlaveTableEntry(id, &pEntry);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 61);
        return;
    }
    if (pEntry->pChannel)
    {
        pEntry->pChannel->GetBatchDevice()->Release();
        pEntry->pChannel = nullptr;
    }
    HANDLE_TABLE::DestroyHandle(id);
}
