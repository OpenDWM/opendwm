#pragma once

// docs/CSurfaceManager.md: the DX side of the redirected surfaces (g_SfmSurfaceManager, the composition's
// GetSfmSurfaceManager): the swap chain bindings, the flip-model surfaces, the present-history tokens that no surface has
// claimed yet, the DX blt events, and the capture-bits response that waits for the outstanding DX updates.

#include "DynArray.h"
#include <dxgiformat.h>

class CComposition;
class CDxFlipModelSurface;
class CaptureBitsResponse;
struct _D3DKMT_PRESENTHISTORYTOKEN;

// What DxOpenSwapChain returns (0x218 bytes on the caller's stack).
#pragma pack(push, 4)
struct DWM_SWAPCHAIN_INFO
{
    LUID luidAdapter;           // +0x00
    UINT width;                 // +0x08
    UINT height;                // +0x0C
    DXGI_FORMAT format;         // +0x10
    HMONITOR hMonitor;          // +0x14
    UINT reserved1C[2];
    UINT cBuffers;              // +0x24
    void *rgShared[31];         // +0x28
    HANDLE rgEvents[31];        // +0x120
};
#pragma pack(pop)
static_assert(offsetof(DWM_SWAPCHAIN_INFO, cBuffers) == 0x24, "DWM_SWAPCHAIN_INFO layout");
static_assert(offsetof(DWM_SWAPCHAIN_INFO, rgEvents) == 0x120, "DWM_SWAPCHAIN_INFO layout");
static_assert(sizeof(DWM_SWAPCHAIN_INFO) == 0x218, "DWM_SWAPCHAIN_INFO layout");

// A token no surface has claimed yet: a heap copy (GpFree'd), and how many frames tried it again (10240's
// CLegacySurfaceManager::UnclaimedToken).
struct UnclaimedToken
{
    UINT cAttempts;
    void *pToken;
};

class CSurfaceManager
{
public:
    CSurfaceManager();

    bool IsUpdatePollingRequired() const;
    void SetCaptureBitsResponse(CaptureBitsResponse *pResponse);
    void FlushCaptureResponse();
    void ApplyUpdates();
    void GetUnusedTokens(LIST_ENTRY *pList);
    void AddTokensForFrame(LIST_ENTRY *pLink);

    HRESULT ProcessUnclaimedTokens(CComposition *pComposition);
    HRESULT ProcessPresentHistoryToken(_D3DKMT_PRESENTHISTORYTOKEN *pToken, CComposition *pComposition);
    void SignalDxBltEvents();
    HRESULT AddDxBltEventId(UINT64 id);
    void CleanupUnclaimedTokens();
    HRESULT RecreateTexturesForFlipModelSurfaces();
    HRESULT EnsureTexturesForFlipModelSurfaces();

    HRESULT AddDxFlipModelSurface(CDxFlipModelSurface *pSurface);
    void RemoveDxFlipModelSurface(CDxFlipModelSurface *pSurface);
    HRESULT DxOpenSwapChain(UINT64 hSwapChain, DWM_SWAPCHAIN_INFO *pInfo, UINT *pAccess);
    HRESULT DxReleaseSwapChain(UINT64 hSwapChain, bool fNotifyDwm);
    HRESULT DxSetSwapChainBindingStatus(UINT64 hSwapChain, bool fBound);
    HRESULT DxQuerySwapChainBindingStatus(UINT64 hSwapChain, bool *pfBound, ULONG *pcPending);

private:
    void ReleaseCaptureBitsResponse();
    HRESULT ProcessPresentHistoryTokenInternal(_D3DKMT_PRESENTHISTORYTOKEN *pToken, CComposition *pComposition,
                                               bool *pfClaimed);

public:
    DynArray<CDxFlipModelSurface *, 0> m_flipSurfaces;  // +0x00
    DynArray<UnclaimedToken, 0> m_unclaimedTokens;      // +0x20
    DynArray<UINT64, 0> m_dxBltEventIds;                // +0x40 signaled after the frame
    UINT m_cPollingSurfaces;                            // +0x60 tokens waiting in the flip-model surfaces
    CaptureBitsResponse *m_pCaptureResponse;            // +0x68 a reference and a DX surface reference
    UINT m_cCaptureFrames;                              // +0x70 frames since the capture was queued
    UINT m_cMaxCaptureFrames;                           // +0x74 (8) the capture is answered after this many
    LIST_ENTRY m_unusedTokens;                          // +0x78
    BYTE m_reserved88[8];                               // +0x88
};
static_assert(offsetof(CSurfaceManager, m_dxBltEventIds) == 0x40, "CSurfaceManager layout");
static_assert(offsetof(CSurfaceManager, m_pCaptureResponse) == 0x68, "CSurfaceManager layout");
static_assert(offsetof(CSurfaceManager, m_unusedTokens) == 0x78, "CSurfaceManager layout");
static_assert(sizeof(CSurfaceManager) == 0x90, "CSurfaceManager layout");

extern CSurfaceManager g_SfmSurfaceManager;     // 0x7FF4E189470
