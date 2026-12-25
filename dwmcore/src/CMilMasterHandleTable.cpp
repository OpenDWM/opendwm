// docs/CMilMasterHandleTable.md

#include "CMilMasterHandleTable.h"
#include "CMilChannel.h"
#include "Instrumentation.h"
#include "Startup.h"

// 0x7FF4E0FEEC4 CMilMasterHandleTable::CMilMasterHandleTable
CMilMasterHandleTable::CMilMasterHandleTable() : HANDLE_TABLE(sizeof(HANDLE_ENTRY))
{
}

// 0x7FF4E0D9CE0 CMilMasterHandleTable::GetEntry
CMilMasterHandleTable::HANDLE_ENTRY *CMilMasterHandleTable::GetEntry(UINT h) const
{
    return ValidEntry(h) ? EntryAt<HANDLE_ENTRY>(h) : nullptr;
}

// 0x7FF4E0D7028 CMilMasterHandleTable::FlushChannelHandles
// Frees the handles released since the last commit (the server was told in the batch just sent).
void CMilMasterHandleTable::FlushChannelHandles(UINT hPending)
{
    CCriticalSectionLock lock(&g_csCompositionEngine);
    while (hPending)
    {
        UINT hNext = EntryAt<HANDLE_ENTRY>(hPending)->hNextPending;
        DestroyHandle(hPending);
        hPending = hNext;
    }
}

// 0x7FF4E0DB024 CMilMasterHandleTable::ReleaseOnChannel
// Drops one reference; the last one sends CHANNEL_DELETERESOURCE and queues the handle for the next commit.
HRESULT CMilMasterHandleTable::ReleaseOnChannel(CMilChannel *pChannel, UINT h, int *pfDeleted)
{
    HRESULT hr = S_OK;
    CCriticalSectionLock lock(&g_csCompositionEngine);

    if (pfDeleted)
        *pfDeleted = 0;

    HANDLE_ENTRY *pEntry = GetEntry(h);
    if (!pEntry || pEntry->cRef == 0)
    {
        hr = E_UNEXPECTED;
        MilUnexpectedError(E_UNEXPECTED, L"ReleaseOnChannel was called on a resource that is not anymore on this channel");
        DoStackCapture(hr, 290);
        return hr;
    }

    if (pEntry->type)
    {
        if (pEntry->cRef == 1)
        {
            MILCMD_CHANNEL_DELETERESOURCE cmd;
            cmd.type = MilCmdChannelDeleteResource;
            cmd.handle = h;
            cmd.resType = static_cast<MIL_RESOURCE_TYPE>(pEntry->type);
            hr = pChannel->SendCommand(&cmd, sizeof(cmd));
            if (FAILED(hr))
            {
                DoStackCapture(hr, 308);
                return hr;
            }

            pEntry->hNextPending = pChannel->m_hPendingRelease;
            pChannel->m_hPendingRelease = h;
            if (pfDeleted)
                *pfDeleted = 1;
        }
        pEntry->cRef--;
    }
    return hr;
}

// 0x7FF4E0DB180 CMilMasterHandleTable::CreateOrAddRefOnChannel
// *ph != 0: one more reference on that handle. Otherwise a new handle, announced with CHANNEL_CREATERESOURCE.
HRESULT CMilMasterHandleTable::CreateOrAddRefOnChannel(CMilChannel *pChannel, MIL_RESOURCE_TYPE type, UINT *ph)
{
    HRESULT hr = S_OK;
    CCriticalSectionLock lock(&g_csCompositionEngine);

    if (*ph)
    {
        HANDLE_ENTRY *pEntry = GetEntry(*ph);
        if (!pEntry)
            IFCFAIL(E_HANDLE, 140);
        pEntry->cRef++;
        return hr;
    }

    {
        UINT h = 0;
        IFC(GetNewEntry(type, &h), 87);

        HANDLE_ENTRY *pEntry = GetEntry(h);
        if (!pEntry)
            IFCFAIL(E_HANDLE, 99);

        MILCMD_CHANNEL_CREATERESOURCE cmd;
        cmd.type = MilCmdChannelCreateResource;
        cmd.handle = h;
        cmd.resType = static_cast<MIL_RESOURCE_TYPE>(pEntry->type);
        hr = pChannel->SendCommand(&cmd, sizeof(cmd));
        if (FAILED(hr))
        {
            DoStackCapture(hr, 113);
            DestroyHandle(h);
        }
        else
        {
            pEntry->cRef = 1;
            *ph = h;
        }
    }

Cleanup:
    return hr;
}

// 0x7FF4E0E1884 CMilMasterHandleTable::DuplicateHandle
// A handle in the target channel's table for the same server resource: CHANNEL_DUPLICATEHANDLE goes on this channel.
HRESULT CMilMasterHandleTable::DuplicateHandle(CMilChannel *pChannel, UINT h, CMilChannel *pTargetChannel,
                                               UINT *phDuplicate)
{
    HRESULT hr = S_OK;
    CCriticalSectionLock lock(&g_csCompositionEngine);

    HANDLE_ENTRY *pEntry = GetEntry(h);
    if (!pEntry)
        IFCFAIL(E_HANDLE, 184);

    {
        CMilMasterHandleTable *pTargetTable = &pTargetChannel->m_handleTable;
        UINT hDuplicate = 0;
        IFC(pTargetTable->GetNewEntry(pEntry->type, &hDuplicate), 193);

        HANDLE_ENTRY *pNewEntry = pTargetTable->GetEntry(hDuplicate);
        if (!pNewEntry)
            IFCFAIL(E_HANDLE, 202);

        MILCMD_CHANNEL_DUPLICATEHANDLE cmd;
        cmd.type = MilCmdChannelDuplicateHandle;
        cmd.original = h;
        cmd.targetChannel = pTargetChannel->m_channelId;
        cmd.duplicate = hDuplicate;
        hr = pChannel->SendCommand(&cmd, sizeof(cmd));
        if (FAILED(hr))
        {
            DoStackCapture(hr, 223);
            pTargetTable->DestroyHandle(hDuplicate);
        }
        else
        {
            pNewEntry->cRef = 1;
            *phDuplicate = hDuplicate;
        }
    }

Cleanup:
    return hr;
}
