#pragma once

// docs/CMilMasterHandleTable.md: the client handle table of one CMilChannel (embedded at +0x18). Allocates the resource
// handles, counts the client's references and sends the create/delete/duplicate commands. All master tables share
// g_csCompositionEngine. The handles are the server's handles as well (CMilSlaveHandleTable).

#include "HANDLE_TABLE.h"
#include "milcore.h"

class CMilChannel;

class CMilMasterHandleTable : public HANDLE_TABLE
{
public:
    // 12 bytes.
    struct HANDLE_ENTRY
    {
        DWORD type;             // +0x00 MIL_RESOURCE_TYPE; 0 = free
        UINT cRef;              // +0x04 the client's references
        UINT hNextPending;      // +0x08 the channel's list of handles to free at the next commit
    };

    CMilMasterHandleTable();

    void FlushChannelHandles(UINT hPending);
    HRESULT ReleaseOnChannel(CMilChannel *pChannel, UINT h, int *pfDeleted);
    HRESULT CreateOrAddRefOnChannel(CMilChannel *pChannel, MIL_RESOURCE_TYPE type, UINT *ph);
    HRESULT DuplicateHandle(CMilChannel *pChannel, UINT h, CMilChannel *pTargetChannel, UINT *phDuplicate);

private:
    HANDLE_ENTRY *GetEntry(UINT h) const;
};
static_assert(sizeof(CMilMasterHandleTable::HANDLE_ENTRY) == 12, "CMilMasterHandleTable::HANDLE_ENTRY");
static_assert(sizeof(CMilMasterHandleTable) == 0x20, "CMilMasterHandleTable layout");
