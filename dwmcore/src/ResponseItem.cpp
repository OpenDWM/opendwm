// docs/ResponseItem.md.

#include "ResponseItem.h"
#include "CPresentHistory.h"
#include "Instrumentation.h"

// 0x7FF4E10ED70 ResponseItem::ResponseItem
// The creator's reference.
ResponseItem::ResponseItem(CPresentHistory *pPresentHistory)
    : m_pPresentHistory(pPresentHistory), m_cDxSurfaceReferences(1), m_hrFailure(S_OK)
{
    AddRef();
}

// 0x7FF4E10D4D4 ResponseItem::~ResponseItem
ResponseItem::~ResponseItem()
{
    m_pPresentHistory = nullptr;
}

// 0x7FF4E141DE0 ResponseItem::AdjustCaptureRef
// The binary's only caller passes 0 (the store is a constant there).
void ResponseItem::AdjustCaptureRef(UINT cReferences)
{
    m_cDxSurfaceReferences = cReferences;
}

void ResponseItem::SetFailure(HRESULT hr)
{
    if (m_hrFailure >= 0)
    {
        m_hrFailure = hr;
        HRESULT hrSend = SendFailure(hr);
        if (FAILED(hrSend))
            DoStackCapture(hrSend, 95);
    }
}

// 0x7FF4E10EB9C ResponseItem::DxSurfaceReferenceReachedZero
// Waits for the next present, unless a failure was already sent.
void ResponseItem::DxSurfaceReferenceReachedZero()
{
    if (m_hrFailure >= 0)
    {
        HRESULT hr = m_pPresentHistory->QueuePostPresentResponse(this);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 87);
            SetFailure(hr);
        }
    }
}
