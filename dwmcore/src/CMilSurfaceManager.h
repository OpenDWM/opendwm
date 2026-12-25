#pragma once

// docs/CMilSurfaceManager.md: what dwmredir creates (MilTransport_CreateSurfaceManager): the table of redirected surfaces,
// and the present history: the GDI notification tokens and, per adapter, the kernel's present history.

#include "CGenericTableMap.h"
#include "CMILCOMBase.h"
#include "DynArray.h"
#include "IMilRedirectedGDISurfaceManager.h"

class CMilSurfaceManager : public IMilRedirectedGDISurfaceManager, public CMILCOMBase
{
public:
    static HRESULT Create(IMilRedirectedGDISurfaceManager **ppManager);

    CMilSurfaceManager();
    ~CMilSurfaceManager() override;

    DECLARE_MIL_COM_BASE
    HRESULT HrFindInterface(REFIID riid, void **ppv) override;

    HRESULT GetPresentHistory(UINT cbBuffer, BYTE *pBuffer, UINT *pcTokens) override;       // +0x18
    HRESULT ResetPresentHistory() override;                                                 // +0x20
    HRESULT UsePresentHistory(bool fUse) override;                                          // +0x28
    HRESULT UsingPresentHistory(int *pfUsing) override;                                     // +0x30
    HRESULT GetRedirSurface(UINT64 hSurface, IMilRedirectedGDISurface **ppSurface) override;   // +0x38

    void RemoveRedirSurface(UINT64 hSurface);

private:
    // One source of tokens. The first has no adapter: it stands for the GDI notification tokens.
    struct PresentHistorySource
    {
        UINT hAdapter;      // +0x00
        LUID luidAdapter;   // +0x04
        HANDLE hEvent;      // +0x10 the adapter's present queue event
    };
    static_assert(sizeof(PresentHistorySource) == 24, "PresentHistorySource layout");

    struct SurfaceEntry
    {
        UINT64 hSurface;
        IMilRedirectedGDISurface *pSurface;     // no reference
    };

    HRESULT InitializePresentHistory();

public:
    DynArray<PresentHistorySource, 0> m_sources;    // +0x18
    bool m_fUsePresentHistory;                      // +0x38
    RTL_GENERIC_TABLE m_surfaces;                   // +0x40
};
static_assert(offsetof(CMilSurfaceManager, m_sources) == 0x18, "CMilSurfaceManager layout");
static_assert(offsetof(CMilSurfaceManager, m_fUsePresentHistory) == 0x38, "CMilSurfaceManager layout");
static_assert(offsetof(CMilSurfaceManager, m_surfaces) == 0x40, "CMilSurfaceManager layout");
static_assert(sizeof(CMilSurfaceManager) == 136, "CMilSurfaceManager layout");
