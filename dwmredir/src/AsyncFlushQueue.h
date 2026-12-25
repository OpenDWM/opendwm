#pragma once

// docs/AsyncFlushQueue.md: the flushes held for the compositor's answer, by id in a table and by deadline in a list.

#include <stddef.h>

#include "CGenericTableMap.h"

class AsyncFlushResponse;
class CMilWindowManager;
struct IPortMessage;

struct AsyncFlushTableElement
{
    UINT id;                            // +0x00 the key
    AsyncFlushResponse *pResponse;      // +0x08
};

// What the compositor answers, MIL_MESSAGE from +8.
struct MilMsgAsyncFlushReplyData
{
    UINT id;
};

// One held flush. It owns a reference on the message from construction to destruction.
class AsyncFlushResponse
{
public:
    AsyncFlushResponse(DWORD dwDeadline, IPortMessage *pMessage, CMilWindowManager *pManager);
    ~AsyncFlushResponse();

    HRESULT ReceivedResponse(const MilMsgAsyncFlushReplyData *pData);
    HRESULT Timeout();
    HRESULT Flush();

    LIST_ENTRY m_link;                      // +0x00
    DWORD m_dwDeadline;                     // +0x10
    IPortMessage *m_pMessage;               // +0x18
    CMilWindowManager *m_pManager;          // +0x20
    AsyncFlushTableElement *m_pElement;     // +0x28
};
static_assert(sizeof(AsyncFlushResponse) == 48, "AsyncFlushResponse layout");
static_assert(offsetof(AsyncFlushResponse, m_pElement) == 0x28, "AsyncFlushResponse layout");

class AsyncFlushQueue
{
public:
    AsyncFlushQueue();

    HRESULT AddElement(IPortMessage *pMessage, CMilWindowManager *pManager, AsyncFlushResponse **ppResponse, UINT *pId);
    void RemoveElement(AsyncFlushResponse *pResponse);
    HRESULT AsyncFlushReceived(const MilMsgAsyncFlushReplyData *pData);
    HRESULT Flush();
    DWORD Tick(DWORD dwNow);

    // The write-to-screen queue draws its ids from the same counter, so an answer's id says which of the two it is for.
    UINT NextId() { return ++m_nextId; }

private:
    void RemoveEntry(AsyncFlushTableElement *pElement);

    CGenericTableMap<UINT, AsyncFlushTableElement> m_table;     // +0x00
    LIST_ENTRY m_list;                                          // +0x48 in deadline order: each is 20 seconds from its start
    UINT m_nextId;                                              // +0x58
};
static_assert(sizeof(AsyncFlushQueue) == 0x60, "AsyncFlushQueue layout");
