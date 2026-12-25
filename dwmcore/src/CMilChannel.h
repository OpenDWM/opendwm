#pragma once

// docs/CMilChannel.md: the client (sending) end of one channel. Records commands into a batch (CMilCommandBatch at
// +0xD0), owns the client handle table, queues the server's notifications, and does sync flushes and sync commands
// through its CMilConnection. MIL_CHANNEL__ in the exports is this class.

#include "CMILRefCountBase.h"
#include "CMilMasterHandleTable.h"
#include "CCriticalSection.h"
#include "milcore.h"

class CMilConnection;
class CMilCommandBatch;

// m_flags. (guess: names)
enum : BYTE
{
    MilChannelFlag_SyncFlushing         = 0x01,     // in SyncFlush
    MilChannelFlag_CommandOpen          = 0x02,     // between BeginCommand and EndCommand (the send lock is held)
    MilChannelFlag_ReceiveBroadcast     = 0x04,     // MilChannel_SetReceiveBroadcastMessages
    MilChannelFlag_ConnectionLost       = 0x08,     // CMilConnection::OnConnectionLostNotification
};

class CMilChannel : public CMILRefCountBase
{
public:
    static HRESULT Create(CMilConnection *pConnection, UINT channelId, CMilChannel **ppChannel);

    HRESULT Commit();
    HRESULT WaitForNextMessage(DWORD nCount, void *const *pHandles, BOOL fWaitAll, DWORD dwTimeout, DWORD *pdwResult);
    HRESULT SendCommand(void *pvCommand, UINT cbCommand);
    HRESULT BeginCommand(void *pvCommand, UINT cbCommand, UINT cbExtra);
    HRESULT AppendCommandData(void *pvData, UINT cbData);
    HRESULT EndCommand();
    HRESULT ReleaseOnChannel(UINT h, int *pfDeleted);
    HRESULT CreateOrAddRefOnChannel(MIL_RESOURCE_TYPE type, UINT *ph);
    HRESULT DuplicateHandle(UINT h, CMilChannel *pTargetChannel, UINT *phDuplicate);
    HRESULT PostMessageToChannel(const MIL_MESSAGE *pMessage);
    HRESULT PeekNextMessage(MIL_MESSAGE *pMessage, unsigned __int64 cbMessage, int *pfMessageRetrieved);
    HRESULT SyncFlush(bool fWait);
    HRESULT SendSyncCommand(const void *pvCommand, UINT cbCommand, MIL_MESSAGE *pReply, UINT cbReply);
    HRESULT FreeSyncCommandReplay(MIL_MESSAGE *pReply, UINT cbReply);
    HRESULT SetNotificationWindow(HWND hwnd, UINT message);
    HRESULT Destroy();

    CMilConnection *GetConnection() const { return m_pConnection; }
    UINT GetChannelId() const { return m_channelId; }

    CMilChannel(CMilConnection *pConnection, UINT channelId);
    ~CMilChannel();

private:
    HRESULT Initialize();
    HRESULT FlushCommands();
    HRESULT BeginItem();
    HRESULT EndItem();
    HRESULT AddItemData(void *pv, UINT cb);
    HRESULT EnsureSize(UINT cb);
    HRESULT EnsureRecorder();
    HRESULT SendHandleRecord(void *pvCommand, unsigned __int64 *phSection, UINT cbCommand, UINT cbExtra);

public:
    // A queued notification: 80 bytes.
    struct MESSAGE_NODE
    {
        LIST_ENTRY link;                // +0x00
        MIL_MESSAGE message;            // +0x10
    };

    UINT m_hPendingRelease;             // +0x10 the handles to free at the next commit (CMilMasterHandleTable)
    CMilMasterHandleTable m_handleTable;    // +0x18
    CMilConnection *m_pConnection;      // +0x38 a reference
    UINT m_channelId;                   // +0x40
    LIST_ENTRY m_messages;              // +0x48 MESSAGE_NODEs
    HANDLE m_hMessageEvent;             // +0x58 auto-reset; set when the message list stops being empty
    CCriticalSection m_messageLock;     // +0x60 the message list and the notification window
    MIL_MESSAGE m_syncReply;            // +0x90 the reply of SendSyncCommand (a SyncReply notification)
    CMilCommandBatch *m_pRecorder;      // +0xD0
    CCriticalSection m_sendLock;        // +0xD8 held from BeginCommand to EndCommand
    HWND m_hwndNotify;                  // +0x108
    UINT m_notifyMessage;               // +0x110 posted to m_hwndNotify when the message list stops being empty
    BYTE m_flags;                       // +0x114
    bool m_fMessageEventSet;            // +0x115 the event was set since the last wait began (m_messageLock)
    HRESULT m_hrSync;                   // +0x118 the failure the server reported (CMilConnection::HandleRenderThreadFailures)
};
static_assert(offsetof(CMilChannel, m_hPendingRelease) == 0x10, "CMilChannel layout");
static_assert(offsetof(CMilChannel, m_handleTable) == 0x18, "CMilChannel layout");
static_assert(offsetof(CMilChannel, m_pConnection) == 0x38, "CMilChannel layout");
static_assert(offsetof(CMilChannel, m_channelId) == 0x40, "CMilChannel layout");
static_assert(offsetof(CMilChannel, m_messages) == 0x48, "CMilChannel layout");
static_assert(offsetof(CMilChannel, m_messageLock) == 0x60, "CMilChannel layout");
static_assert(offsetof(CMilChannel, m_syncReply) == 0x90, "CMilChannel layout");
static_assert(offsetof(CMilChannel, m_pRecorder) == 0xD0, "CMilChannel layout");
static_assert(offsetof(CMilChannel, m_sendLock) == 0xD8, "CMilChannel layout");
static_assert(offsetof(CMilChannel, m_hwndNotify) == 0x108, "CMilChannel layout");
static_assert(offsetof(CMilChannel, m_flags) == 0x114, "CMilChannel layout");
static_assert(offsetof(CMilChannel, m_hrSync) == 0x118, "CMilChannel layout");
static_assert(sizeof(CMilChannel) == 0x120, "CMilChannel layout");
static_assert(sizeof(CMilChannel::MESSAGE_NODE) <= 80, "CMilChannel::MESSAGE_NODE");
