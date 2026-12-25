#pragma once

// docs/CMilServerChannelTable.md: a connection's server channels by channel id (CConnectionContext +0x30), with the
// composition each one submits to.

#include "HANDLE_TABLE.h"

class CMilServerChannel;
class CComposition;

// 24 bytes.
struct SERVER_CHANNEL_HANDLE_ENTRY
{
    DWORD type;                     // +0x00 1 when used
    UINT parentChannelId;           // +0x04 the channel whose composition this one shares (0: its own)
    CMilServerChannel *pChannel;    // +0x08 a reference
    CComposition *pComposition;     // +0x10 a reference
};
static_assert(sizeof(SERVER_CHANNEL_HANDLE_ENTRY) == 24, "SERVER_CHANNEL_HANDLE_ENTRY");

class CMilServerChannelTable : public HANDLE_TABLE
{
public:
    CMilServerChannelTable();
    ~CMilServerChannelTable();

    HRESULT GetServerChannel(UINT id, CMilServerChannel **ppChannel);
    HRESULT GetServerChannelTableEntry(UINT id, SERVER_CHANNEL_HANDLE_ENTRY **ppEntry);
    HRESULT AssignChannelEntry(UINT id);
    void DestroyHandle(UINT id);

private:
    HRESULT GetSlaveTableEntry(UINT id, SERVER_CHANNEL_HANDLE_ENTRY **ppEntry);
};
static_assert(sizeof(CMilServerChannelTable) == 0x20, "CMilServerChannelTable layout");
