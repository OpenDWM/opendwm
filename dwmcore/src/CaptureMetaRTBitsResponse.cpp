// docs/CaptureMetaRTBitsResponse.md.

#include "CaptureMetaRTBitsResponse.h"
#include "CPresentHistory.h"
#include "CSlaveOffScreenRenderTarget.h"
#include "IMilServerChannel.h"
#include "Instrumentation.h"

// 0x7FF4E14A5A8 CaptureMetaRTBitsResponse::CaptureMetaRTBitsResponse
CaptureMetaRTBitsResponse::CaptureMetaRTBitsResponse(CPresentHistory *pPresentHistory,
                                                     CSlaveOffScreenRenderTarget *pTarget, IMilServerChannel *pChannel,
                                                     UINT64 hSection)
    : ResponseItem(pPresentHistory), m_pTarget(pTarget), m_pChannel(nullptr), m_hSection(hSection)
{
    if (pTarget)
        pTarget->AddRef();
    m_pChannel = pChannel;
    if (pChannel)
        pChannel->GetBatchDevice()->AddRef();
}

// 0x7FF4E14A650 CaptureMetaRTBitsResponse::~CaptureMetaRTBitsResponse
CaptureMetaRTBitsResponse::~CaptureMetaRTBitsResponse()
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

// 0x7FF4E14A6A8 CaptureMetaRTBitsResponse::PresentComplete
HRESULT CaptureMetaRTBitsResponse::PresentComplete()
{
    HRESULT hrCapture = S_OK;
    HRESULT hr = m_pTarget->CompleteCaptureResponse(m_pChannel, m_hSection, &hrCapture);
    if (FAILED(hr))
        return TraceHR(hr, 215);
    if (FAILED(hrCapture))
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
            DoStackCapture(hr, 224);
    }
    return hr;
}

// 0x7FF4E14A730 CaptureMetaRTBitsResponse::SendFailure
HRESULT CaptureMetaRTBitsResponse::SendFailure(HRESULT hr)
{
    return m_pTarget->CaptureResponseFailure(m_pChannel, m_hSection, hr);
}
