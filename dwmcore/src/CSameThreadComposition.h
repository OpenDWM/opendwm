#pragma once

// docs/CSameThreadComposition.md: the composition of a same-thread connection: batches are processed on the
// submitting thread, and sync flushes answered right after.

#include "CComposition.h"

class CSameThreadComposition : public CComposition
{
public:
    static HRESULT Create(MilMarshalType::Enum marshalType, IMilRedirectedGDISurfaceManager *pSurfaceManager,
                          CWindowManager *pWindowManager, CWindowManager *pHostWindowManager,
                          CSameThreadComposition **ppComposition);

    // 0x7FF4E144CC4 CSameThreadComposition::CSameThreadComposition
    CSameThreadComposition(MilMarshalType::Enum marshalType, IMilRedirectedGDISurfaceManager *pSurfaceManager,
                           CWindowManager *pWindowManager, CWindowManager *pHostWindowManager)
        : CComposition(marshalType, pSurfaceManager, pWindowManager, pHostWindowManager)
    {
    }
    ~CSameThreadComposition() override {}           // 0x7FF4E144D4C

    // Vtable {for CMILRefCountBase} 0x7FF4E176000: the frame callbacks do nothing.
    void ScheduleCompositionPass() override {}      // +0x18 0x7FF4E0B44CC
    HRESULT OnBeginComposition() override { return S_OK; }     // +0x20 0x7FF4E0B44A8
    HRESULT OnEndComposition() override { return S_OK; }       // +0x28 0x7FF4E0B44A8
    void OnShutdownComposition() override {}        // +0x30 0x7FF4E0B44CC
    HRESULT OnZombieComposition() override { return S_OK; }    // +0x38 0x7FF4E0B44A8
    HRESULT ProcessPresentHistory() override { return S_OK; }  // +0x40 0x7FF4E0B44A8

    // Vtable {for Partition} 0x7FF4E176050: there is no queue.
    void EnqueueBatch(CMilCommandBatch *pBatch) override { UNREFERENCED_PARAMETER(pBatch); }  // +0x78 0x7FF4E0B44CC
    void ActivatePendingBatches() override {}       // +0x98 0x7FF4E0B44CC

    // IMilBatchDevice (vtable 0x7FF4E1826A8)
    HRESULT SubmitBatch(CMilCommandBatch **ppBatch) override;
};
static_assert(sizeof(CSameThreadComposition) == sizeof(CComposition), "CSameThreadComposition layout");     // OpenDWM: CComposition's; the original's is 784
