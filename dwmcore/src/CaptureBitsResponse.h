#pragma once

// docs/CaptureBitsResponse.md: the reply to MILCMD_TARGET_CAPTUREBITS (CComposition::Target_CaptureBits, layer 8): the
// desktop target's bits once the outstanding DX updates are presented.

#include "ResponseItem.h"
#include "dwmcore.h"
#include <dxgiformat.h>

class CSlaveHWndRenderTarget;
class IMilServerChannel;

class CaptureBitsResponse : public ResponseItem
{
public:
    CaptureBitsResponse(CPresentHistory *pPresentHistory, CSlaveHWndRenderTarget *pTarget, IMilServerChannel *pChannel,
                        const MilPointAndSizeL &rect, DXGI_FORMAT format, UINT64 hSection);
    ~CaptureBitsResponse() override;

    // Vtable (CaptureBitsResponse::`vftable' 0x7FF4E175700).
    HRESULT PresentComplete() override;         // +0x18

    UINT64 GetSection() const { return m_hSection; }

protected:
    HRESULT SendFailure(HRESULT hr) override;   // +0x20

private:
    CSlaveHWndRenderTarget *m_pTarget;          // +0x20 a reference
    IMilServerChannel *m_pChannel;              // +0x28 a reference
    MilPointAndSizeL m_rect;                    // +0x30
    DXGI_FORMAT m_format;                       // +0x40
    UINT64 m_hSection;                          // +0x48 the client's section; 0: not kept by CSurfaceManager
};
static_assert(sizeof(CaptureBitsResponse) == 0x50, "CaptureBitsResponse layout");
