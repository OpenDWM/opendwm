#pragma once

// docs/CMilSlaveHandleTable.md: the server handle table of one channel: the client's handles to the resources created
// for them. Owned by the CMilServerChannel; the composition that processes the channel's batches is at +0x30.

#include "CMILRefCountBase.h"
#include "HANDLE_TABLE.h"
#include "milcore.h"

class CComposition;
class CMilSlaveResource;
class IMilServerChannel;

class CMilSlaveHandleTable : public CMILRefCountBase
{
public:
    // 16 bytes.
    struct HANDLE_ENTRY
    {
        DWORD type;                     // +0x00 MIL_RESOURCE_TYPE; 0 = free
        DWORD reserved;
        CMilSlaveResource *pResource;   // +0x08 a reference
    };

    CMilSlaveHandleTable();
    ~CMilSlaveHandleTable() override;

    CMilSlaveResource *GetResource(UINT h, MIL_RESOURCE_TYPE type) const;
    MIL_RESOURCE_TYPE GetObjectType(UINT h);
    HRESULT DeleteHandle(UINT h);
    HRESULT CreateEmptyResource(CComposition *pComposition, IMilServerChannel *pChannel,
                                const MILCMD_CHANNEL_CREATERESOURCE *pCmd, CMilSlaveResource **ppResource);
    HRESULT DuplicateHandle(IMilServerChannel *pChannel, UINT h, IMilServerChannel *pTargetChannel, UINT hDuplicate);
    bool ReleaseHandleTableEntries(CComposition *pComposition);

    void SetComposition(CComposition *pComposition) { m_pComposition = pComposition; }
    LIST_ENTRY *GetCyclicResourceList() { return &m_cyclicResources; }

protected:
    HANDLE_ENTRY *GetEntry(UINT h) const;
    HRESULT AllocateEntryAtHandle(UINT h, MIL_RESOURCE_TYPE type, HANDLE_ENTRY **ppEntry);
    HRESULT InitializeHandle(UINT h, CMilSlaveResource *pResource);
    HRESULT AllocateAndCreateHWndTarget(CComposition *pComposition, IMilServerChannel *pChannel,
                                        const MILCMD_CHANNEL_CREATERESOURCE *pCmd, CMilSlaveResource **ppResource);

private:
    void BreakLinksForCyclicResources();

public:
    HANDLE_TABLE m_table;               // +0x10
    CComposition *m_pComposition;       // +0x30 set by CComposition::ProcessCommandBatch for each batch
    LIST_ENTRY m_cyclicResources;       // +0x38 CMilCyclicResourceListEntry links
    bool m_fHasExpressions;             // +0x48 OpenDWM: its commands may change what expressions read
};
static_assert(sizeof(CMilSlaveHandleTable::HANDLE_ENTRY) == 16, "CMilSlaveHandleTable::HANDLE_ENTRY");
static_assert(offsetof(CMilSlaveHandleTable, m_table) == 0x10, "CMilSlaveHandleTable layout");
static_assert(offsetof(CMilSlaveHandleTable, m_pComposition) == 0x30, "CMilSlaveHandleTable layout");
static_assert(offsetof(CMilSlaveHandleTable, m_cyclicResources) == 0x38, "CMilSlaveHandleTable layout");
static_assert(sizeof(CMilSlaveHandleTable) == 0x50, "CMilSlaveHandleTable layout");
