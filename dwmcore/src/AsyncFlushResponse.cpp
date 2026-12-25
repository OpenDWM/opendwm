// docs/AsyncFlushResponse.md.

#include "AsyncFlushResponse.h"
#include "CPresentHistory.h"
#include "IMilServerChannel.h"
#include "Instrumentation.h"

// 0x7FF4E11C2E4 AsyncFlushResponse::AsyncFlushResponse
AsyncFlushResponse::AsyncFlushResponse(CPresentHistory *pPresentHistory, IMilServerChannel *pChannel, UINT flushId)
    : ResponseItem(pPresentHistory), m_pChannel(pChannel), m_flushId(flushId)
{
    if (pChannel)
        pChannel->GetBatchDevice()->AddRef();
}

// 0x7FF4E11C364 AsyncFlushResponse::~AsyncFlushResponse
AsyncFlushResponse::~AsyncFlushResponse()
{
    m_pPresentHistory = nullptr;
    if (m_pChannel)
    {
        m_pChannel->GetBatchDevice()->Release();
        m_pChannel = nullptr;
    }
}

// 0x7FF4E11C3A8 AsyncFlushResponse::PresentComplete
HRESULT AsyncFlushResponse::PresentComplete()
{
    HRESULT hr = m_pPresentHistory->AsyncFlushCompletion(m_pChannel, m_flushId, S_OK);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 73);
        SetFailure(hr);
    }
    return hr;
}

// 0x7FF4E148150 AsyncFlushResponse::SendFailure
HRESULT AsyncFlushResponse::SendFailure(HRESULT hr)
{
    return m_pPresentHistory->AsyncFlushCompletion(m_pChannel, m_flushId, hr);
}
