// docs/CaptureBitsResponse.md.

#include "CaptureBitsResponse.h"
#include "CPresentHistory.h"
#include "CSlaveHWndRenderTarget.h"
#include "IMilServerChannel.h"
#include "Instrumentation.h"

// 0x7FF4E10ECF0 CaptureBitsResponse::CaptureBitsResponse
CaptureBitsResponse::CaptureBitsResponse(CPresentHistory *pPresentHistory, CSlaveHWndRenderTarget *pTarget,
                                         IMilServerChannel *pChannel, const MilPointAndSizeL &rect,
                                         DXGI_FORMAT format, UINT64 hSection)
    : ResponseItem(pPresentHistory), m_pTarget(pTarget), m_pChannel(nullptr), m_rect(rect), m_format(format),
      m_hSection(hSection)
{
    if (pTarget)
        pTarget->AddRef();
    m_pChannel = pChannel;
    if (pChannel)
        pChannel->GetBatchDevice()->AddRef();
}

// 0x7FF4E10D480 CaptureBitsResponse::~CaptureBitsResponse
CaptureBitsResponse::~CaptureBitsResponse()
{
    m_pPresentHistory = nullptr;
    if (m_pTarget)
    {
        m_pTarget->Release();
        m_pTarget = nullptr;
    }
    if (m_pChannel)
    {
        m_pChannel->GetBatchDevice()->Release();
        m_pChannel = nullptr;
    }
}

// 0x7FF4E10C67C CaptureBitsResponse::PresentComplete
// A capture that failed is sent as a failure; the present history may flush the channels again.
HRESULT CaptureBitsResponse::PresentComplete()
{
    HRESULT hrCapture = S_OK;
    HRESULT hr = m_pTarget->CompleteCaptureResponse(m_pChannel, m_rect, m_format, &hrCapture);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 91);
    }
    else if (FAILED(hrCapture))
    {
        hr = S_OK;
        if (m_hrFailure >= 0)
        {
            m_hrFailure = hrCapture;
            hr = SendFailure(hrCapture);
            if (FAILED(hr))
                DoStackCapture(hr, 95);
        }
        if (FAILED(hr))
            DoStackCapture(hr, 100);
    }
    m_pPresentHistory->m_cCaptureFrames = 0;
    return hr;
}

// 0x7FF4E14A584 CaptureBitsResponse::SendFailure
HRESULT CaptureBitsResponse::SendFailure(HRESULT hr)
{
    m_pPresentHistory->m_cCaptureFrames = 0;
    return m_pTarget->CaptureResponseFailure(m_pChannel, 0, hr);
}
