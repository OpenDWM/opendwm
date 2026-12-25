// docs/CSameThreadComposition.md

#include "CSameThreadComposition.h"
#include "CMilCommandBatch.h"

// 0x7FF4E144D80 CSameThreadComposition::Create
// (The original allocates with AllocClear; the constructor starts with a reference, released after Create's own.)
HRESULT CSameThreadComposition::Create(MilMarshalType::Enum marshalType,
                                       IMilRedirectedGDISurfaceManager *pSurfaceManager,
                                       CWindowManager *pWindowManager, CWindowManager *pHostWindowManager,
                                       CSameThreadComposition **ppComposition)
{
    HRESULT hr;
    CSameThreadComposition *pComposition =
        HeapNewClear<CSameThreadComposition>(marshalType, pSurfaceManager, pWindowManager, pHostWindowManager);
    if (!pComposition)
        return TraceHR(E_OUTOFMEMORY, 85);

    hr = pComposition->Initialize();
    if (FAILED(hr))
    {
        DoStackCapture(hr, 87);
    }
    else
    {
        *ppComposition = pComposition;
        pComposition->AddRef();
    }
    pComposition->Release();
    return hr;
}

// 0x7FF4E144E3C CSameThreadComposition::SubmitBatch
// Processes the batch now and answers the sync flushes it asked for.
HRESULT CSameThreadComposition::SubmitBatch(CMilCommandBatch **ppBatch)
{
    CMilCommandBatch *pBatch = *ppBatch;
    PartitionManagerLog(0xD0000000, (DWORD)(ULONG_PTR)pBatch);
    HRESULT hr = ProcessPartitionCommand(pBatch, true);
    if (FAILED(hr))
        DoStackCapture(hr, 133);
    FlushChannels(false);
    PartitionManagerLog(0xA0000000, (DWORD)(ULONG_PTR)pBatch);
    *ppBatch = nullptr;
    return hr;
}
