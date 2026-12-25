#pragma once

// docs/CaptureMetaRTBitsResponse.md: the reply to MILCMD_METABITMAPRENDERTARGET_CAPTUREBITS
// (CComposition::MetaBitmapRenderTarget_CaptureBits, layer 8).

#include "ResponseItem.h"

class CSlaveOffScreenRenderTarget;
class IMilServerChannel;

class CaptureMetaRTBitsResponse : public ResponseItem
{
public:
    CaptureMetaRTBitsResponse(CPresentHistory *pPresentHistory, CSlaveOffScreenRenderTarget *pTarget,
                              IMilServerChannel *pChannel, UINT64 hSection);
    ~CaptureMetaRTBitsResponse() override;

    // Vtable (CaptureMetaRTBitsResponse::`vftable' 0x7FF4E175728).
    HRESULT PresentComplete() override;         // +0x18
protected:
    HRESULT SendFailure(HRESULT hr) override;   // +0x20

private:
    CSlaveOffScreenRenderTarget *m_pTarget;     // +0x20 a reference
    IMilServerChannel *m_pChannel;              // +0x28 a reference
    UINT64 m_hSection;                          // +0x30 the client's section (guess: meaning)
};
static_assert(sizeof(CaptureMetaRTBitsResponse) == 0x38, "CaptureMetaRTBitsResponse layout");
