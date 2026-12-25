#pragma once

// docs/CMilRedirectedGDISurface.md: the handle of one redirected surface (HLSURF), forwarding to win32k.

#include "CMILCOMBase.h"
#include "IMilRedirectedGDISurface.h"

class CMilSurfaceManager;

class CMilRedirectedGDISurface : public IMilRedirectedGDISurface, public CMILCOMBase
{
public:
    CMilRedirectedGDISurface(UINT64 hSurface, CMilSurfaceManager *pManager);
    ~CMilRedirectedGDISurface() override;

    DECLARE_MIL_COM_BASE
    HRESULT HrFindInterface(REFIID riid, void **ppv) override;      // CMilSurfaceManager's body in the binary

    HRESULT GetInformation(RedirectGDISurfaceInformationClass cls, ULONG *pcb, void *pvBuffer) override;
    HRESULT SetInformation(RedirectGDISurfaceInformationClass cls, ULONG cb, void *pvBuffer) override;

    UINT64 m_hSurface;                  // +0x18
    CMilSurfaceManager *m_pManager;     // +0x20 no reference; its table holds this object without one
};
static_assert(sizeof(CMilRedirectedGDISurface) == 40, "CMilRedirectedGDISurface layout");
