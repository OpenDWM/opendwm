#include "AsyncFlushQueue.h"

#include "CMilWindowManager.h"
#include "Etw.h"
#include "Instrumentation.h"
#include "LpcTypes.h"

namespace
{
    const DWORD c_dwFlushTimeoutMs = 20000;

    enum AsyncFlushState
    {
        AsyncFlushStarted = 0,
        AsyncFlushTimedOut = 1,
        AsyncFlushReplied = 2,
        AsyncFlushAbandoned = 3,
    };

    // The first field of the event is the sender's pid.
    void TraceFlush(IPortMessage *pMessage, ULONG state)
    {
        if (EtwEnabled(RedirAsyncFlush_Info))
        {
            PORT_MESSAGE *pMsg = pMessage->GetPortMessage();
            Template_qq(Microsoft_Windows_Dwm_RedirHandle, &RedirAsyncFlush_Info, (ULONG)(ULONG_PTR)pMsg->ClientId.UniqueProcess, state);
        }
    }
}

// 0x7FF7198BFD0 AsyncFlushResponse::AsyncFlushResponse
AsyncFlushResponse::AsyncFlushResponse(DWORD dwDeadline, IPortMessage *pMessage, CMilWindowManager *)
    : m_dwDeadline(dwDeadline), m_pMessage(nullptr), m_pManager(&g_windowManager), m_pElement(nullptr)
{
    TraceFlush(pMessage, AsyncFlushStarted);
    m_pMessage = pMessage;
    if (pMessage)
        pMessage->AddRef();
}

// 0x7FF7198BC88 AsyncFlushResponse::~AsyncFlushResponse
AsyncFlushResponse::~AsyncFlushResponse()
{
    if (m_pMessage)
    {
        m_pMessage->Release();
        m_pMessage = nullptr;
    }
}

// 0x7FF7198BE4C AsyncFlushResponse::ReceivedResponse
HRESULT AsyncFlushResponse::ReceivedResponse(const MilMsgAsyncFlushReplyData *)
{
    TraceFlush(m_pMessage, AsyncFlushReplied);
    return m_pManager->CompleteAsyncFlush(m_pMessage, S_OK);
}

// 0x7FF7199561C AsyncFlushResponse::Timeout
HRESULT AsyncFlushResponse::Timeout()
{
    TraceFlush(m_pMessage, AsyncFlushTimedOut);
    return m_pManager->CompleteAsyncFlush(m_pMessage, HRESULT_FROM_WIN32(ERROR_TIMEOUT));
}

// 0x7FF719956A8 AsyncFlushResponse::Flush
HRESULT AsyncFlushResponse::Flush()
{
    TraceFlush(m_pMessage, AsyncFlushAbandoned);
    return m_pManager->CompleteAsyncFlush(m_pMessage, c_hrFlushAbandoned);
}

// 0x7FF7198763C AsyncFlushQueue::AsyncFlushQueue
// 0x7FF71995740 AsyncFlushQueue::~AsyncFlushQueue is m_table's destructor: nothing else.
AsyncFlushQueue::AsyncFlushQueue() : m_nextId(0)
{
    m_list.Flink = &m_list;
    m_list.Blink = &m_list;
}

// 0x7FF719810F0 AsyncFlushQueue::Tick
// Answers what is overdue, and returns the next deadline, or as far off as a tick can be. The comparison is by difference,
// so it survives the counter wrapping.
DWORD AsyncFlushQueue::Tick(DWORD dwNow)
{
    while (m_list.Flink != &m_list)
    {
        LIST_ENTRY *pFirst = m_list.Flink;
        AsyncFlushResponse *pResponse = CONTAINING_RECORD(pFirst, AsyncFlushResponse, m_link);
        if ((int)(pResponse->m_dwDeadline - dwNow) > 0)
            return pResponse->m_dwDeadline;

        m_list.Flink = pFirst->Flink;
        pFirst->Flink->Blink = &m_list;
        pResponse->Timeout();
        RemoveElement(pResponse);
    }
    return dwNow + 0x7FFFFFFF;
}

// 0x7FF7198BE00 AsyncFlushQueue::RemoveElement
void AsyncFlushQueue::RemoveElement(AsyncFlushResponse *pResponse)
{
    if (pResponse)
    {
        RtlDeleteElementGenericTable(&m_table.m_table, pResponse->m_pElement);
        pResponse->m_link.Blink->Flink = pResponse->m_link.Flink;
        pResponse->m_link.Flink->Blink = pResponse->m_link.Blink;
        pResponse->~AsyncFlushResponse();
        WPF::g_pProcessHeap->Free(pResponse);
    }
}

// 0x7FF7198BED0 AsyncFlushQueue::AddElement
HRESULT AsyncFlushQueue::AddElement(IPortMessage *pMessage, CMilWindowManager *, AsyncFlushResponse **ppResponse, UINT *pId)
{
    void *pv = WPF::g_pProcessHeap->Alloc(sizeof(AsyncFlushResponse));
    if (!pv)
        return TraceHR(E_OUTOFMEMORY, 0x13D);
    AsyncFlushResponse *pResponse = new (pv) AsyncFlushResponse(GetTickCount() + c_dwFlushTimeoutMs, pMessage, &g_windowManager);

    AsyncFlushTableElement element;
    element.id = ++m_nextId;
    element.pResponse = pResponse;
    void *pInserted = RtlInsertElementGenericTable(&m_table.m_table, &element, sizeof(element), nullptr);
    if (!pInserted)
    {
        MilInstrumentationCheckHR(5, nullptr, 0, E_OUTOFMEMORY, 0x144);
        pResponse->~AsyncFlushResponse();
        WPF::g_pProcessHeap->Free(pResponse);
        return E_OUTOFMEMORY;
    }

    pResponse->m_pElement = static_cast<AsyncFlushTableElement *>(pInserted);
    *ppResponse = pResponse;
    pResponse->m_link.Flink = &m_list;
    pResponse->m_link.Blink = m_list.Blink;
    m_list.Blink->Flink = &pResponse->m_link;
    m_list.Blink = &pResponse->m_link;
    *pId = pResponse->m_pElement->id;
    return S_OK;
}

// 0x7FF7198C04C AsyncFlushQueue::AsyncFlushReceived
// An id that is not held is no failure: it timed out already.
HRESULT AsyncFlushQueue::AsyncFlushReceived(const MilMsgAsyncFlushReplyData *pData)
{
    AsyncFlushTableElement key = {pData->id, nullptr};
    AsyncFlushTableElement *pElement = static_cast<AsyncFlushTableElement *>(RtlLookupElementGenericTable(&m_table.m_table, &key));
    if (!pElement)
        return S_OK;
    HRESULT hr = pElement->pResponse->ReceivedResponse(pData);
    if (FAILED(hr))
        TraceHR(hr, 0xF7);
    RemoveEntry(pElement);
    return hr;
}

// 0x7FF7198C0D0 AsyncFlushQueue::RemoveEntry
void AsyncFlushQueue::RemoveEntry(AsyncFlushTableElement *pElement)
{
    if (pElement)
        RemoveElement(pElement->pResponse);
}

// 0x7FF7198C280 AsyncFlushQueue::Flush
// The result is the last response's.
HRESULT AsyncFlushQueue::Flush()
{
    HRESULT hr = S_OK;
    for (;;)
    {
        void *pvRestart = nullptr;
        AsyncFlushTableElement *pElement =
            static_cast<AsyncFlushTableElement *>(RtlEnumerateGenericTableWithoutSplaying(&m_table.m_table, &pvRestart));
        if (!pElement)
            return hr;
        hr = pElement->pResponse->Flush();
        if (FAILED(hr))
            TraceHR(hr, 0x114);
        RemoveEntry(pElement);
    }
}
