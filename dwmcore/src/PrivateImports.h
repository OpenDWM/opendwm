#pragma once

// Globals.md 1.7: the Windows 7 private user32/gdi32 entry points (src/import/*.def). They do not exist on later
// Windows (user32's SfmDx* are gone), so the host tests link fakes of them (tests/FakeWin7Imports.cpp) and the built
// DLL loads only on Windows 7. Prototypes are reconstructed from the calls (guess: parameter types).

#include "dwmcore.h"
#include <dxgiformat.h>

// The statistics SfmDxSetSwapChainStats reports for a swap chain's buffer (24 bytes, on the stack in
// CPartitionVerticalBlankScheduler::ConfirmTokens).
struct SFMDX_SWAPCHAIN_STATS
{
    DWORD presentId;            // +0x00 the buffer's present (0 for the first, unnamed call)
    DWORD presentRefreshCount;  // +0x04 the refresh the frame was confirmed at
    DWORD syncRefreshCount;     // +0x08 the same
    DWORD fUnused;              // +0x0C 1 for the tokens the composition did not use
    UINT64 qpcSync;             // +0x10 the confirmation's QPC time
};
static_assert(sizeof(SFMDX_SWAPCHAIN_STATS) == 24, "SFMDX_SWAPCHAIN_STATS layout");

// What SfmDxOpenSwapChain writes.
struct SFMDX_SWAPCHAIN_DATA
{
    LUID luidAdapter;           // +0x00
    UINT width;                 // +0x08
    UINT height;                // +0x0C
    DXGI_FORMAT format;         // +0x10
    HMONITOR hMonitor;          // +0x18
    UINT reserved20[2];
    UINT cBuffers;              // +0x28
    struct
    {
        void *hShared;          // +0x00
        HANDLE hEvent;          // +0x08 replaced by the event opened by name
    } rgBuffers[31];            // +0x30
};
static_assert(offsetof(SFMDX_SWAPCHAIN_DATA, cBuffers) == 0x28, "SFMDX_SWAPCHAIN_DATA layout");
static_assert(offsetof(SFMDX_SWAPCHAIN_DATA, rgBuffers) == 0x30, "SFMDX_SWAPCHAIN_DATA layout");

extern "C" {
// USER32 (by name).
BOOL WINAPI SfmDxSetSwapChainStats(const UINT64 *phSwapChain, const SFMDX_SWAPCHAIN_STATS *pStats);
BOOL WINAPI SfmDxOpenSwapChain(const UINT64 *phSwapChain, UINT *pcMaxBuffers, SFMDX_SWAPCHAIN_DATA *pData, UINT64 *pAccess);
BOOL WINAPI SfmDxReleaseSwapChain(const UINT64 *phSwapChain, BOOL fNotifyDwm);
BOOL WINAPI SfmDxSetSwapChainBindingStatus(const UINT64 *phSwapChain, BOOL fBound);
BOOL WINAPI SfmDxQuerySwapChainBindingStatus(const UINT64 *phSwapChain, BOOL *pfBound, ULONG *pcPending);
void WINAPI SfmDxReportPendingBindingsToDwm();
BOOL WINAPI DwmGetDxRgn(UINT64 hWindow, UINT index, HRGN *phrgn);                // #1553
// GDI32 (by ordinal).
BOOL WINAPI DwmHLsurfSetUpdatedId(UINT64 hSurface, const UINT64 *pUpdateId);     // #1002
BOOL WINAPI DwmHLSurfSetSignalOnDirty(UINT64 hSurface, UINT64 hShared, UINT64 luid, UINT value);    // #1000
BOOL WINAPI DwmGetSurfaceData(UINT64 hSurface, void *pData);                    // #1003
BOOL WINAPI DwmGetRedirectionStyle(UINT64 hSurface, void *pStyle);              // #1006
BOOL WINAPI DwmHLSurfGetDirtyRgn(UINT64 hSurface, UINT64 id, HRGN *phrgnDirty, HRGN *phrgnVisible, UINT64 *pResult);   // #1007
// 0x7FF4E0E2E14 DwmHLSurfOpenCompositorRef, 0x7FF4E0F0990 DwmHLSurfCloseCompositorRef (import thunks)
BOOL WINAPI DwmHLSurfOpenCompositorRef(UINT64 hSurface);                        // #1009
BOOL WINAPI DwmHLSurfCloseCompositorRef(UINT64 hSurface);                       // #1010
BOOL WINAPI DwmGetNotificationTokens(UINT cbBuffer, UINT *pcTokens, BYTE *pBuffer);  // #1011
UINT WINAPI DwmQueryCompositionId();                                            // #1005
UINT WINAPI DrvQueryAdapterPopulationUniqueness();                              // #1004 adapters added or removed
ULONG WINAPI GdiEntry13();                                                      // (by name) the display uniqueness
}
