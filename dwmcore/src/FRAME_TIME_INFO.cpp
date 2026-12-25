// docs/FRAME_TIME_INFO.md.

#include "FRAME_TIME_INFO.h"

// 0x7FF4E0B2C20 FRAME_TIME_INFO::~FRAME_TIME_INFO
FRAME_TIME_INFO::~FRAME_TIME_INFO()
{
    for (UINT i = 0; i < m_tokens.GetCount(); i++)
        GpFree(m_tokens[i]);
    m_tokens.SetCount(0);
    m_tokens.ShrinkToSize(sizeof(ConfirmPresentHistoryToken *));
}

// 0x7FF4E110920 FRAME_TIME_INFO::AddTokenForRenderContent
// Keeps a heap copy of the token.
HRESULT FRAME_TIME_INFO::AddTokenForRenderContent(const ConfirmPresentHistoryToken *pToken)
{
    ConfirmPresentHistoryToken *pCopy = nullptr;
    HRESULT hr = WPF::HrAlloc(0, sizeof(ConfirmPresentHistoryToken), &pCopy);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 47);
    }
    else
    {
        memcpy(pCopy, pToken, sizeof(ConfirmPresentHistoryToken));
        hr = m_tokens.Add(pCopy);
        if (FAILED(hr))
            DoStackCapture(hr, 55);
        else
            pCopy = nullptr;
    }
    if (pCopy)
        GpFree(pCopy);
    return hr;
}

// 0x7FF4E0B2358 FRAME_TIME_INFO::SwapArrayTokens
// Exchanges the storage, capacity and count with the frame's array (the inline storage fields stay).
void FRAME_TIME_INFO::SwapArrayTokens(DynArray<ConfirmPresentHistoryToken *, 0> &tokens)
{
    void *pData = m_tokens.m_pData;
    m_tokens.m_pData = tokens.m_pData;
    tokens.m_pData = pData;
    UINT c = m_tokens.m_cCapacity;
    m_tokens.m_cCapacity = tokens.m_cCapacity;
    tokens.m_cCapacity = c;
    c = m_tokens.m_cCount;
    m_tokens.m_cCount = tokens.m_cCount;
    tokens.m_cCount = c;
}

// 0x7FF4E0B238C FRAME_TIME_INFO::GetListUnusedTokens
// Moves the unused tokens to pList (which must be empty: its old entries are lost).
void FRAME_TIME_INFO::GetListUnusedTokens(LIST_ENTRY *pList)
{
    LIST_ENTRY *pHead = &m_unusedTokens;
    if (pHead->Flink != pHead)
    {
        LIST_ENTRY *pLast = pHead->Blink;
        pList->Flink = pHead;
        pList->Blink = pLast;
        pLast->Flink = pList;
        pHead->Blink = pList;
        LIST_ENTRY *pFirst = pHead->Flink;
        pList->Flink = pFirst;
        pFirst->Blink = pList;
        pHead->Blink = pHead;
        pHead->Flink = pHead;
    }
}
