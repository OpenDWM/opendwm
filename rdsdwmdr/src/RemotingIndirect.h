#pragma once

// The contract between OpenDWM's dwmcore and OpenDWM's rdsdwmdr (docs/rdsdwmdr.md §2): the exports, the create
// context, IDWMRemotingIndirect and its structures. Taken from 10240's rdsdwmdr.dll and dwmcore.dll
// (../docs/rdp-plan.md D3) and ours since: a change lands in both modules at once ("Our modules, our contracts").
// dwmcore keeps a copy of this file (the projects share no source).
//
// 10240's IDWMRemotingIndirectEx (RemoteApp's window surfaces, UpdateSurfaceEx) is not part of it yet
// (../docs/rdp-plan.md D2): QueryInterface does not hand it out and UpdateSurfaceEx fails with E_NOTIMPL.

#include <windows.h>
#include <dxgi.h>

// DwmIndirectCreate's argument, 32 bytes, passed by value.
struct DWMIndirectCreateContext
{
    HANDLE hSection;        // +0x00 the surface: 4 * cx * |cy| bytes, 32 bpp. rdsdwmdr owns the handle from the call on
    ULONG_PTR reserved;     // +0x08 not read
    PCWSTR pszDevice;       // +0x10 the remote display device the surface is for (\\.\DISPLAYn); copied, 31 characters
    INT cx;                 // +0x18
    INT cy;                 // +0x1C negative: a top-down surface
};
static_assert(sizeof(DWMIndirectCreateContext) == 0x20, "DWMIndirectCreateContext");

// A screen-to-screen move inside the display, done before the dirty region is copied. 32 bytes.
struct DWMIndirectMoveMetaData
{
    RECT rcSource;          // +0x00
    POINT ptDelta;          // +0x10 where it goes, relative to rcSource
    HRGN hrgnClip;          // +0x18 the destination's clip, or NULL
};
static_assert(sizeof(DWMIndirectMoveMetaData) == 0x20, "DWMIndirectMoveMetaData");

// GetUpdateStatistics' answer: DXGI_FRAME_STATISTICS for the off-screen swap chain. 24 bytes.
struct DWMIndirectUpdateStatistics
{
    UINT PresentCount;          // +0x00 surface updates so far
    UINT PresentRefreshCount;   // +0x04 SyncRefreshCount at the last update
    UINT SyncRefreshCount;      // +0x08 rdsdwmdr's own sync ticks so far (its vblank)
    LARGE_INTEGER SyncQPCTime;  // +0x10 QueryPerformanceCounter at the last tick
};
static_assert(sizeof(DWMIndirectUpdateStatistics) == 0x18, "DWMIndirectUpdateStatistics");

// rdsdwmdr 0x18000B520 IID_IDWMRemotingIndirect
MIDL_INTERFACE("44f8e9e3-6c7f-421a-b550-57b481d1b531")
IDWMRemotingIndirect : public IUnknown
{
    // +0x18: copies the moves, then the dirty region (or, after a reconnect, the whole surface) to the display.
    virtual HRESULT STDMETHODCALLTYPE UpdateSurface(HRGN hrgnDirty, const DWMIndirectMoveMetaData *pMoves,
                                                    UINT cMoves) = 0;
    // +0x20: the number of updates so far.
    virtual HRESULT STDMETHODCALLTYPE GetLastUpdateCount(UINT *pcUpdates) = 0;
    // +0x28
    virtual HRESULT STDMETHODCALLTYPE GetUpdateStatistics(DWMIndirectUpdateStatistics *pStatistics) = 0;
    // +0x30: blocks until rdsdwmdr's next sync tick (the swap chain's WaitForVBlank).
    virtual HRESULT STDMETHODCALLTYPE WaitForUpdateSync() = 0;
    // +0x38: RemoteApp's window surfaces (IDWMRemotingIndirectEx's). E_NOTIMPL.
    virtual HRESULT STDMETHODCALLTYPE UpdateSurfaceEx(const void *pMetaData, UINT cMetaData) = 0;
};

// The exports, by name (rdsdwmdr.def).
typedef HRESULT(WINAPI *PFN_DwmIndirectCreate)(DWMIndirectCreateContext context, IDWMRemotingIndirect **ppIndirect);
typedef HRESULT(WINAPI *PFN_DwmIndirectOutput)(PCWSTR pszDevice, DXGI_MODE_DESC *pMode);
typedef void(WINAPI *PFN_DwmIndirectSetDebugFlag)(DWORD dwFlag);

extern "C" {
HRESULT WINAPI DwmIndirectCreate(DWMIndirectCreateContext context, IDWMRemotingIndirect **ppIndirect);
HRESULT WINAPI DwmIndirectOutput(PCWSTR pszDevice, DXGI_MODE_DESC *pMode);
void WINAPI DwmIndirectSetDebugFlag(DWORD dwFlag);
}
