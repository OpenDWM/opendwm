// docs/SharedBufferDataFlipChain.md.

#include "SharedBufferDataFlipChain.h"

#include <string.h>

#include "Instrumentation.h"
#include "WPF.h"

// 0x7FF7198B0C4 SharedBufferDataFlipChain::SharedBufferDataFlipChain
SharedBufferDataFlipChain::SharedBufferDataFlipChain() : m_cEntries(0), m_pEntries(nullptr)
{
}

// 0x7FF71989DF0 SharedBufferDataFlipChain::~SharedBufferDataFlipChain
SharedBufferDataFlipChain::~SharedBufferDataFlipChain()
{
    WPF::g_pProcessHeap->Free(m_pEntries);
}

// 0x7FF71989E08 SharedBufferDataFlipChain::Copy
// The entry buffer only grows. On failure this record is unchanged.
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
    memcpy(this, &source, offsetof(SharedBufferDataFlipChain, m_pEntries));
    memcpy(m_pEntries, source.m_pEntries, cbEntries);
    return S_OK;
}
