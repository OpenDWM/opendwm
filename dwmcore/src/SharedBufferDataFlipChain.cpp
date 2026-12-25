// docs/SharedBufferDataFlipChain.md.

#include "SharedBufferDataFlipChain.h"

// 0x7FF4E115828 SharedBufferDataFlipChain::SharedBufferDataFlipChain
SharedBufferDataFlipChain::SharedBufferDataFlipChain() : m_cEntries(0), m_pEntries(nullptr)
{
}

// 0x7FF4E112C30 SharedBufferDataFlipChain::SharedBufferDataFlipChain
SharedBufferDataFlipChain::SharedBufferDataFlipChain(UINT tokenId, UINT cBuffers, UINT iDisplay, UINT iRetire,
                                                     UINT cPending, ULARGE_INTEGER tokenPending,
                                                     ULARGE_INTEGER tokenComplete, UINT64 unused, UINT64 qpcFrame,
                                                     void *pOwner, bool fFlag0, bool fFlag1, LUID luidAdapter,
                                                     HMONITOR hMonitor)
{
    UNREFERENCED_PARAMETER(unused);
    m_flags = 0;
    m_iRetire = iRetire;
    m_tokenId = tokenId;
    m_cPending = cPending;
    m_cBuffers = cBuffers;
    m_tokenPending = tokenPending;
    m_iDisplay = iDisplay;
    m_tokenComplete = tokenComplete;
    m_qpcFrame = qpcFrame;
    m_qpcComplete = 0;
    m_pOwner = pOwner;
    m_cEntries = 0;
    m_pEntries = nullptr;
    m_flags |= (BYTE)(fFlag0 | (2 * fFlag1));
    m_luidAdapter = luidAdapter;
    m_hMonitor = hMonitor;
}

// 0x7FF4E112E20 SharedBufferDataFlipChain::~SharedBufferDataFlipChain
SharedBufferDataFlipChain::~SharedBufferDataFlipChain()
{
    WPF::g_pProcessHeap->Free(m_pEntries);
}

// 0x7FF4E112F38 SharedBufferDataFlipChain::Copy
HRESULT SharedBufferDataFlipChain::Copy(const SharedBufferDataFlipChain &source)
{
    SIZE_T cbEntries = sizeof(SharedSurfaceEntry) * (SIZE_T)source.m_cEntries;
    if (source.m_cEntries > m_cEntries)
    {
        HRESULT hr = WPF::g_pProcessHeap->Realloc(reinterpret_cast<void **>(&m_pEntries), cbEntries);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 127);
            return hr;
        }
    }
    SharedSurfaceEntry *pEntries = m_pEntries;
    memcpy(this, &source, 0x60);
    m_pEntries = pEntries;
    memcpy(m_pEntries, source.m_pEntries, cbEntries);
    return S_OK;
}
