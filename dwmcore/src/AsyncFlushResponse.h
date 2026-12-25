#pragma once

// docs/AsyncFlushResponse.md: the reply to MILCMD_TRANSPORT_ASYNCFLUSH, an AsyncFlushReply once the DX surface updates
// outstanding at the flush have been presented.

#include "ResponseItem.h"

class IMilServerChannel;

class AsyncFlushResponse : public ResponseItem
{
public:
    AsyncFlushResponse(CPresentHistory *pPresentHistory, IMilServerChannel *pChannel, UINT flushId);
    ~AsyncFlushResponse() override;

    // Vtable (AsyncFlushResponse::`vftable' 0x7FF4E1756A8).
    HRESULT PresentComplete() override;         // +0x18
protected:
    HRESULT SendFailure(HRESULT hr) override;   // +0x20

private:
    IMilServerChannel *m_pChannel;              // +0x20 a reference
    UINT m_flushId;                             // +0x28
};
static_assert(sizeof(AsyncFlushResponse) == 0x30, "AsyncFlushResponse layout");
