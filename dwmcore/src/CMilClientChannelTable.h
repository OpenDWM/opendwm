#pragma once

// docs/CMilClientChannelTable.md: the client connection's channels (CMilConnection +0x20), by channel id. Each entry
// holds the CMilChannel and its sync-flush event. The ids are the server's channel ids as well.

#include "HANDLE_TABLE.h"
#include "CCriticalSection.h"

class CMilChannel;

// 40 bytes.
struct CLIENT_CHANNEL_HANDLE_ENTRY
{
    DWORD type;                 // +0x00 1 when used
    DWORD reserved;
    CMilChannel *pChannel;      // +0x08 a reference
    void *reserved10;           // +0x10 (zeroed)
    void *reserved18;           // +0x18 (zeroed)
    HANDLE hSyncEvent;          // +0x20 auto-reset; set when the server's sync-flush reply arrives
};
static_assert(sizeof(CLIENT_CHANNEL_HANDLE_ENTRY) == 40, "CLIENT_CHANNEL_HANDLE_ENTRY");

class CMilClientChannelTable : public HANDLE_TABLE
{
public:
    CMilClientChannelTable();
    ~CMilClientChannelTable();

    HRESULT Initialize();
    HRESULT GetMasterTableEntry(UINT id, CLIENT_CHANNEL_HANDLE_ENTRY **ppEntry);
    HRESULT GetNewChannelEntry(UINT *pId, CLIENT_CHANNEL_HANDLE_ENTRY **ppEntry);
    void DestroyHandle(UINT id);

private:
    UINT m_cChannels;           // +0x20
    CCriticalSection m_lock;    // +0x28
};
static_assert(sizeof(CMilClientChannelTable) == 0x58, "CMilClientChannelTable layout");
