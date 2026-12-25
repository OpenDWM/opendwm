// docs/CMilCommandBatch.md

#include "CMilCommandBatch.h"
#include "IMilServerChannel.h"
#include "Instrumentation.h"

// 0x7FF4E0DA600 CMilCommandBatch::CMilCommandBatch
// The other fields are zero: every batch comes from AllocClear (AllocBatch and the server's direct allocations).
CMilCommandBatch::CMilCommandBatch()
{
    m_kind = MilBatchKind::Commands;
}

// 0x7FF4E0DA93C CMilCommandBatch::~CMilCommandBatch
// The channel reference is not dropped here (the consumers clear it with SetChannelPtr(NULL)).
CMilCommandBatch::~CMilCommandBatch()
{
}

// 0x7FF4E0D9D30 CMilCommandBatch::SetChannelPtr
void CMilCommandBatch::SetChannelPtr(IMilServerChannel *pChannel)
{
    if (m_pChannel)
    {
        m_pChannel->GetBatchDevice()->Release();
        m_pChannel = nullptr;
    }
    m_pChannel = pChannel;
    if (pChannel)
        pChannel->GetBatchDevice()->AddRef();
}

// 0x7FF4E0DA460 AllocBatch
// A batch whose first block holds cbInitial bytes (none when 0).
HRESULT AllocBatch(UINT cbInitial, CMilCommandBatch **ppBatch)
{
    HRESULT hr;
    CMilCommandBatch *pBatch = HeapNewClear<CMilCommandBatch>();
    if (!pBatch)
    {
        hr = E_OUTOFMEMORY;
        DoStackCapture(hr, 41);
        return hr;
    }

    hr = pBatch->Initialize(cbInitial);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 43);
    }
    else
    {
        *ppBatch = pBatch;
        pBatch = nullptr;
    }

    FreeBatch(pBatch);
    return hr;
}

// 0x7FF4E0DA9B0 FreeBatch
void FreeBatch(CMilCommandBatch *pBatch)
{
    if (pBatch)
    {
        pBatch->~CMilCommandBatch();
        WPF::g_pProcessHeap->Free(pBatch);
    }
}
