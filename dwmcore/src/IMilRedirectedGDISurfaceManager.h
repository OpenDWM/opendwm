#pragma once

// The surface manager dwmredir creates (MilTransport_CreateSurfaceManager, CMilSurfaceManager); IID
// {D28AC838-2A23-4908-80FD-DC1857A3AE65}. The composition reads the DX present history through it (layer 6); the
// implementation is CMilSurfaceManager (layer 10). Vtable CMilSurfaceManager::`vftable'{for
// `IMilRedirectedGDISurfaceManager'} 0x7FF4E176480.

#include "dwmcore.h"

extern const IID IID_IMilRedirectedGDISurfaceManager;  // 0x7FF4E180E38

struct IMilRedirectedGDISurface;

struct IMilRedirectedGDISurfaceManager : public IUnknown
{
    // Up to cbBuffer bytes of D3DKMT_PRESENTHISTORYTOKENs; *pcTokens 0 when there are no more.
    virtual HRESULT GetPresentHistory(UINT cbBuffer, BYTE *pBuffer, UINT *pcTokens) = 0;    // +0x18
    virtual HRESULT ResetPresentHistory() = 0;                                              // +0x20
    virtual HRESULT UsePresentHistory(bool fUse) = 0;                                       // +0x28
    virtual HRESULT UsingPresentHistory(int *pfUsing) = 0;                                  // +0x30
    virtual HRESULT GetRedirSurface(UINT64 hSurface, IMilRedirectedGDISurface **ppSurface) = 0;    // +0x38
};
