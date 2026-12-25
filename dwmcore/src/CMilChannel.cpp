// docs/CMilChannel.md

#include "CMilChannel.h"
#include "CMilCommandBatch.h"
#include "CMilConnection.h"
#include "Instrumentation.h"

// 0x7FF4E0FEE50 CMilChannel::CMilChannel
// Holds a reference on the connection. The count starts at 1 (Create balances it).
CMilChannel::CMilChannel(CMilConnection *pConnection, UINT channelId)
{
    m_messageLock.m_fInitialized = false;
    m_sendLock.m_fInitialized = false;
    m_pConnection = pConnection;
    if (pConnection)
        pConnection->AddRef();
    m_channelId = channelId;
    m_messages.Blink = &m_messages;
    m_messages.Flink = &m_messages;
    m_cRef = 1;
}

// 0x7FF4E118CE0 CMilChannel::~CMilChannel
CMilChannel::~CMilChannel()
{
    if (m_pConnection)
    {
        m_pConnection->Release();
        m_pConnection = nullptr;
    }
    if (m_hMessageEvent)
        CloseHandle(m_hMessageEvent);

    while (m_messages.Flink != &m_messages)
    {
        LIST_ENTRY *pEntry = m_messages.Flink;
        m_messages.Flink = pEntry->Flink;
        pEntry->Flink->Blink = &m_messages;
        GpFree(pEntry);
    }

    FreeBatch(m_pRecorder);
    m_pRecorder = nullptr;

    m_sendLock.DeInit();
    m_messageLock.DeInit();
}

// 0x7FF4E0FED50 CMilChannel::Create
HRESULT CMilChannel::Create(CMilConnection *pConnection, UINT channelId, CMilChannel **ppChannel)
{
    HRESULT hr;
    CMilChannel *pChannel = HeapNewClear<CMilChannel>(pConnection, channelId);
    if (!pChannel)
    {
        hr = E_OUTOFMEMORY;
        DoStackCapture(hr, 903);
        return hr;
    }

    hr = pChannel->Initialize();
    if (FAILED(hr))
    {
        DoStackCapture(hr, 912);
    }
    else
    {
        *ppChannel = pChannel;
        pChannel->AddRef();
    }
    pChannel->Release();
    return hr;
}

// 0x7FF4E0FEDDC CMilChannel::Initialize
HRESULT CMilChannel::Initialize()
{
    HRESULT hr;
    IFC(m_messageLock.Init(), 85);

    SetLastError(0);
    m_hMessageEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (!m_hMessageEvent)
        IFCFAIL(HrFromLastError(), 86);

    IFC(m_sendLock.Init(), 87);

Cleanup:
    return hr;
}

// 0x7FF4E0D6F84 CMilChannel::FlushCommands
// Hands the recorded batch to the connection (CMilConnection::SubmitBatch), which takes it.
HRESULT CMilChannel::FlushCommands()
{
    HRESULT hr = S_OK;
    if (m_pRecorder)
    {
        m_pRecorder->m_channelId = m_channelId;
        hr = m_pConnection->GetBatchDevice()->SubmitBatch(&m_pRecorder);
        if (FAILED(hr))
            DoStackCapture(hr, 786);
    }
    return hr;
}

// 0x7FF4E0D6FB0 CMilChannel::Commit
// Sends the recorded commands, then frees the client handles released since the last commit.
HRESULT CMilChannel::Commit()
{
    HRESULT hr;
    CCriticalSectionLock lock(&m_sendLock);

    if (m_flags & MilChannelFlag_CommandOpen)
        IFCFAIL(UCEERR_MISSINGENDCOMMAND, 688);

    IFC(FlushCommands(), 691);

    m_handleTable.FlushChannelHandles(m_hPendingRelease);
    m_hPendingRelease = 0;

Cleanup:
    return hr;
}

// 0x7FF4E0D710C CMilChannel::WaitForNextMessage
// Commits, then waits on the caller's handles and the channel's message event (the last one); returns at once with
// *pdwResult = nCount when a message is queued.
HRESULT CMilChannel::WaitForNextMessage(DWORD nCount, void *const *pHandles, BOOL fWaitAll, DWORD dwTimeout,
                                        DWORD *pdwResult)
{
    HRESULT hr;
    HANDLE rgHandles[MAXIMUM_WAIT_OBJECTS];

    if (nCount > MAXIMUM_WAIT_OBJECTS - 1)
        IFCFAIL(E_INVALIDARG, 1235);

    IFC(Commit(), 1238);

    m_messageLock.Enter();
    if (m_messages.Flink != &m_messages)
    {
        m_messageLock.Leave();
        *pdwResult = nCount;
        return hr;
    }
    if (m_fMessageEventSet)
    {
        ResetEvent(m_hMessageEvent);
        m_fMessageEventSet = false;
    }
    memcpy(rgHandles, pHandles, sizeof(HANDLE) * nCount);
    rgHandles[nCount] = m_hMessageEvent;
    m_messageLock.Leave();

    SetLastError(0);
    *pdwResult = WaitForMultipleObjects(nCount + 1, rgHandles, fWaitAll, dwTimeout);
    if (*pdwResult == WAIT_FAILED)
        IFCFAIL(HrFromLastError(), 1278);

Cleanup:
    return hr;
}

// 0x7FF4E0D9F10 CMilChannel::BeginItem
HRESULT CMilChannel::BeginItem()
{
    return m_pRecorder->BeginItem();
}

// 0x7FF4E0D9FBC CMilChannel::EndItem
HRESULT CMilChannel::EndItem()
{
    return m_pRecorder->EndItem();
}

// 0x7FF4E0DA09C CMilChannel::AddItemData
HRESULT CMilChannel::AddItemData(void *pv, UINT cb)
{
    return m_pRecorder->AddItemData(pv, cb);
}

// 0x7FF4E0D9F30 CMilChannel::SendCommand
HRESULT CMilChannel::SendCommand(void *pvCommand, UINT cbCommand)
{
    HRESULT hr;
    IFC(BeginCommand(pvCommand, cbCommand, 0), 299);
    IFC(EndCommand(), 300);
Cleanup:
    return hr;
}

// 0x7FF4E0D9FD0 CMilChannel::BeginCommand
// Opens an item with the command and room for cbExtra more bytes (AppendCommandData). The send lock stays held until
// EndCommand. A BITMAP_SECTION command carries a section handle, which SendHandleRecord duplicates.
HRESULT CMilChannel::BeginCommand(void *pvCommand, UINT cbCommand, UINT cbExtra)
{
    HRESULT hr;

    if (m_flags & MilChannelFlag_CommandOpen)
    {
        hr = UCEERR_MISSINGENDCOMMAND;
        DoStackCapture(hr, 408);
        // BUG FIX (dwmcore.md §16.11): the original leaves the send lock here although this call did not enter it.
        return hr;
    }

    m_sendLock.Enter();

    if (cbCommand < 4)
    {
        hr = UCEERR_MALFORMEDPACKET;
        DoStackCapture(hr, 420);
    }
    else if (*static_cast<UINT *>(pvCommand) == MilCmdBitmapSection)
    {
        hr = SendHandleRecord(pvCommand, reinterpret_cast<unsigned __int64 *>(static_cast<BYTE *>(pvCommand) + 0x20),
                              cbCommand, cbExtra);
        if (SUCCEEDED(hr))
            m_flags |= MilChannelFlag_CommandOpen;
        else
            DoStackCapture(hr, 432);
    }
    else
    {
        UINT cbTotal = cbCommand + cbExtra;
        if (cbTotal < cbCommand)
        {
            hr = HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
            DoStackCapture(hr, 445);
        }
        else if (FAILED(hr = EnsureSize(cbTotal)))
        {
            DoStackCapture(hr, 447);
        }
        else if (FAILED(hr = BeginItem()))
        {
            DoStackCapture(hr, 453);
        }
        else
        {
            hr = AddItemData(pvCommand, cbCommand);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 455);
                HRESULT hrEnd = EndItem();
                if (FAILED(hrEnd))
                    DoStackCapture(hrEnd, 462);
            }
            else
            {
                m_flags |= MilChannelFlag_CommandOpen;
                // PORT10: a transition's snapshot is rendered among the applications' batches in the order they were
                // submitted (CCrossThreadComposition::EnqueueBatch).
                if (*static_cast<UINT *>(pvCommand) == MilCmdCachedVisualImageSnapshot)
                    m_pRecorder->m_fOrdered = true;
            }
            // BUG FIX (dwmcore.md §16.11): the original sets the open flag also when AddItemData failed (after closing
            // the item and releasing the send lock), so every later BeginCommand fails and EndCommand would leave a lock
            // it does not hold.
        }
    }

    if (FAILED(hr))
        m_sendLock.Leave();
    return hr;
}

// 0x7FF4E0DBFAC CMilChannel::AppendCommandData
HRESULT CMilChannel::AppendCommandData(void *pvData, UINT cbData)
{
    HRESULT hr;
    if (!(m_flags & MilChannelFlag_CommandOpen))
        IFCFAIL(UCEERR_MISSINGBEGINCOMMAND, 508);
    IFC(AddItemData(pvData, cbData), 511);
Cleanup:
    return hr;
}

// 0x7FF4E0D9F74 CMilChannel::EndCommand
HRESULT CMilChannel::EndCommand()
{
    if (!(m_flags & MilChannelFlag_CommandOpen))
    {
        DoStackCapture(UCEERR_MISSINGBEGINCOMMAND, 539);
        return UCEERR_MISSINGBEGINCOMMAND;
    }
    EndItem();
    m_flags &= ~MilChannelFlag_CommandOpen;
    m_sendLock.Leave();
    return S_OK;
}

// 0x7FF4E0DA0B0 CMilChannel::EnsureSize
// Room for an item of cb bytes in the recorder.
HRESULT CMilChannel::EnsureSize(UINT cb)
{
    HRESULT hr;
    IFC(EnsureRecorder(), 724);
    IFC(m_pRecorder->EnsureItem(cb), 732);
Cleanup:
    return hr;
}

// 0x7FF4E0DA104 CMilChannel::EnsureRecorder
// The recorder is created on demand (the connection takes it on each commit).
HRESULT CMilChannel::EnsureRecorder()
{
    HRESULT hr = S_OK;
    if (!m_pRecorder)
    {
        hr = AllocBatch(0x1000, &m_pRecorder);
        if (FAILED(hr))
            DoStackCapture(hr, 755);
    }
    return hr;
}

// 0x7FF4E141A00 CMilChannel::SendHandleRecord
// Records a BITMAP_SECTION command whose section handle (*phSection) is replaced, in the record only, by a duplicate
// the server owns. The record is left open (BeginCommand marks it so).
HRESULT CMilChannel::SendHandleRecord(void *pvCommand, unsigned __int64 *phSection, UINT cbCommand, UINT cbExtra)
{
    HRESULT hr;
    HANDLE hDuplicate = nullptr;

    unsigned __int64 hSection = *phSection <= 0xFFFFFFFF ? *phSection : ~0ull;
    if (hSection)
    {
        SetLastError(0);
        HANDLE hProcess = GetCurrentProcess();
        if (!::DuplicateHandle(GetCurrentProcess(), reinterpret_cast<HANDLE>(hSection), hProcess, &hDuplicate, 0,
                               FALSE, DUPLICATE_SAME_ACCESS))
        {
            IFCFAIL(HrFromLastError(), 345);
        }
    }

    IFC(EnsureSize(cbCommand + cbExtra), 352);

    if (hSection)
        *phSection = reinterpret_cast<unsigned __int64>(hDuplicate);

    {
        HRESULT hrBegin = BeginItem();
        if (FAILED(hrBegin))
            DoStackCapture(hrBegin, 364);
    }
    hr = AddItemData(pvCommand, cbCommand);
    if (FAILED(hr))
        DoStackCapture(hr, 365);

    // The duplicate now belongs to the record; the caller's command gets its own handle back.
    *phSection = hSection;
    hDuplicate = nullptr;

Cleanup:
    if (hDuplicate)
        CloseHandle(hDuplicate);
    return hr;
}

// 0x7FF4E0DAFA4 CMilChannel::ReleaseOnChannel
HRESULT CMilChannel::ReleaseOnChannel(UINT h, int *pfDeleted)
{
    HRESULT hr;
    CCriticalSectionLock lock(&m_sendLock);
    if (m_flags & MilChannelFlag_CommandOpen)
        IFCFAIL(UCEERR_MISSINGENDCOMMAND, 267);
    IFC(m_handleTable.ReleaseOnChannel(this, h, pfDeleted), 270);
Cleanup:
    return hr;
}

// 0x7FF4E0DB100 CMilChannel::CreateOrAddRefOnChannel
HRESULT CMilChannel::CreateOrAddRefOnChannel(MIL_RESOURCE_TYPE type, UINT *ph)
{
    HRESULT hr;
    CCriticalSectionLock lock(&m_sendLock);
    if (m_flags & MilChannelFlag_CommandOpen)
        IFCFAIL(UCEERR_MISSINGENDCOMMAND, 153);
    IFC(m_handleTable.CreateOrAddRefOnChannel(this, type, ph), 162);
Cleanup:
    return hr;
}

// 0x7FF4E0E17E0 CMilChannel::DuplicateHandle
// Both channels must belong to the same connection.
HRESULT CMilChannel::DuplicateHandle(UINT h, CMilChannel *pTargetChannel, UINT *phDuplicate)
{
    HRESULT hr;
    CCriticalSectionLock lock(&m_sendLock);
    if (m_flags & MilChannelFlag_CommandOpen)
        IFCFAIL(UCEERR_MISSINGENDCOMMAND, 212);
    if (pTargetChannel->m_pConnection != m_pConnection)
        IFCFAIL(E_INVALIDARG, 222);
    IFC(m_handleTable.DuplicateHandle(this, h, pTargetChannel, phDuplicate), 234);
Cleanup:
    return hr;
}

// 0x7FF4E0E34F0 CMilChannel::PostMessageToChannel
// Queues a notification; posts the notification window's message and sets the event when the queue was empty: a wait
// starts only on an empty queue. (The original sets the event for every message.)
HRESULT CMilChannel::PostMessageToChannel(const MIL_MESSAGE *pMessage)
{
    HRESULT hr;
    MESSAGE_NODE *pNode = nullptr;

    hr = WPF::HrAlloc(0, 80, &pNode);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 1045);
        return hr;
    }

    memcpy(&pNode->message, pMessage, sizeof(MIL_MESSAGE));

    m_messageLock.Enter();
    bool fWasEmpty = m_messages.Flink == &m_messages;
    if (fWasEmpty && m_hwndNotify)
        PostMessageW(m_hwndNotify, m_notifyMessage, 0, 0);
    LIST_ENTRY *pBlink = m_messages.Blink;
    pNode->link.Flink = &m_messages;
    pNode->link.Blink = pBlink;
    pBlink->Flink = &pNode->link;
    m_messages.Blink = &pNode->link;
    if (fWasEmpty)
    {
        SetEvent(m_hMessageEvent);
        m_fMessageEventSet = true;
    }
    m_messageLock.Leave();
    return hr;
}

// 0x7FF4E0E3670 CMilChannel::PeekNextMessage
// Takes the oldest notification: copies min(cbMessage, 60) bytes, or zeroes them when there is none.
HRESULT CMilChannel::PeekNextMessage(MIL_MESSAGE *pMessage, unsigned __int64 cbMessage, int *pfMessageRetrieved)
{
    CCriticalSectionLock lock(&m_messageLock);
    SIZE_T cbCopy = cbMessage < sizeof(MIL_MESSAGE) ? static_cast<SIZE_T>(cbMessage) : sizeof(MIL_MESSAGE);

    if (m_messages.Flink == &m_messages)
    {
        *pfMessageRetrieved = 0;
        memset(pMessage, 0, cbCopy);
    }
    else
    {
        LIST_ENTRY *pEntry = m_messages.Flink;
        m_messages.Flink = pEntry->Flink;
        pEntry->Flink->Blink = &m_messages;
        memcpy(pMessage, &CONTAINING_RECORD(pEntry, MESSAGE_NODE, link)->message, cbCopy);
        GpFree(pEntry);
        *pfMessageRetrieved = 1;
    }
    return S_OK;
}

// 0x7FF4E10BE10 CMilChannel::SyncFlush
// Sends a SYNCFLUSH, commits and waits for the server's reply (CMilConnection::SynchronizeChannel). A failure the
// server reported meanwhile is returned; with fWait, a lost connection is UCEERR_TRANSPORTDISCONNECTED.
HRESULT CMilChannel::SyncFlush(bool fWait)
{
    HRESULT hr;
    m_flags |= MilChannelFlag_SyncFlushing;

    IFC(m_pConnection->SynchronizeChannel(m_channelId, fWait), 991);

    hr = m_hrSync;
    if (FAILED(hr))
        IFCFAIL(hr, 1002);

    if (fWait && (m_flags & MilChannelFlag_ConnectionLost))
        IFCFAIL(UCEERR_TRANSPORTDISCONNECTED, 1012);

Cleanup:
    m_flags &= ~MilChannelFlag_SyncFlushing;
    return hr;
}

// 0x7FF4E10C5D0 CMilChannel::SendSyncCommand
// Sends a command and waits for the server's SyncReply, which CMilConnection copies to m_syncReply.
HRESULT CMilChannel::SendSyncCommand(const void *pvCommand, UINT cbCommand, MIL_MESSAGE *pReply, UINT cbReply)
{
    HRESULT hr;
    memset(&m_syncReply, 0, sizeof(m_syncReply));

    IFC(SendCommand(const_cast<void *>(pvCommand), cbCommand), 590);
    IFC(SyncFlush(true), 598);

    if (pReply)
        memcpy(pReply, &m_syncReply, cbReply < sizeof(MIL_MESSAGE) ? cbReply : sizeof(MIL_MESSAGE));

Cleanup:
    return hr;
}

// 0x7FF4E141B4C CMilChannel::FreeSyncCommandReplay
// Frees the data of a successful DataReply / SyncReply unless it is inline (CMilConnection::PostMessageToClient copies
// the data to the heap).
HRESULT CMilChannel::FreeSyncCommandReplay(MIL_MESSAGE *pReply, UINT cbReply)
{
    UNREFERENCED_PARAMETER(cbReply);
    if ((pReply->type == MilMessageClass::DataReply || pReply->type == MilMessageClass::SyncReply) &&
        pReply->reply.hr >= 0 && pReply->reply.cbData)
    {
        const void *pvData = pReply->reply.pvData;
        if (pvData != reinterpret_cast<BYTE *>(pReply) + sizeof(MIL_MESSAGE))
            GpFree(const_cast<void *>(pvData));
    }
    return S_OK;
}

// 0x7FF4E141B88 CMilChannel::SetNotificationWindow
HRESULT CMilChannel::SetNotificationWindow(HWND hwnd, UINT message)
{
    CCriticalSectionLock lock(&m_messageLock);
    m_hwndNotify = hwnd;
    m_notifyMessage = message;
    return S_OK;
}

// 0x7FF4E118B4C CMilChannel::Destroy
// Flushes (without waiting for a lost connection), tells the server, and drops the creator's reference.
HRESULT CMilChannel::Destroy()
{
    SyncFlush(false);
    HRESULT hr = m_pConnection->DestroyChannel(m_channelId);
    if (FAILED(hr))
        DoStackCapture(hr, 953);
    Release();
    return hr;
}
