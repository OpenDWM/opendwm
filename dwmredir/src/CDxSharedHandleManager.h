#pragma once

// docs/CDxSharedHandleManager.md: the shared surface ring of one window with windowed DX content (dwmredir.md section 8). It holds a
// flip chain and the window's node, and talks to dwmcore's CFlipChain through two MROW rows: this side writes SharedBufferDataDwm, and
// reads SharedBufferDataFlipChain through a reader dwmcore hands back in InitializeSharedHandleDataObjects.
//
// Layer 7 has the ring; layer 8 adds the blt model's update, the timing query and the frame durations.

#include <stddef.h>
#include <dxgiformat.h>

#include "CMrowReader.h"
#include "DynArrayImpl.h"
#include "SharedBufferDataFlipChain.h"
#include "milcore.h"

struct _DWM_TIMING_INFO_EX;

// The slots dwmredir calls on a reader that dwmcore made: its deleting destructor, GetReadPointer and ReleaseReadPointer. The object is
// dwmcore's, so nothing here may assume more of its vtable.
template <typename T>
struct IMrowRowReader
{
    DECLARE_PROCESS_HEAP_DELETE
    virtual ~IMrowRowReader() {}                                        // +0x00
    virtual HRESULT GetReadPointer(int fWait, const T **ppData) = 0;    // +0x08
    virtual HRESULT ReleaseReadPointer(const T *pData) = 0;             // +0x10
};

class CDxSharedHandleManager
{
public:
    DECLARE_PROCESS_HEAP_DELETE

    // One frame given to the compositor and not yet seen to retire: its token and its duration in refreshes, -1 for unknown.
    struct FrameInFlight
    {
        ULARGE_INTEGER token;   // +0x00
        int cRefreshes;         // +0x08
        UINT reserved;          // +0x0C stack padding in the original
    };
    static_assert(sizeof(FrameInFlight) == 16, "FrameInFlight layout");

    static HRESULT Create(MIL_CHANNEL__ *pChannel, SharedDisplaySurfaceFlags flags, RECT *prc, HMIL_RESOURCE hFlipChain, HMIL_RESOURCE hNode,
                          CDxSharedHandleManager **ppManager);
    HRESULT Destroy(MIL_CHANNEL__ *pChannel);

    HRESULT GetSharedHandle(MIL_CHANNEL__ *pChannel, LUID luidAdapter, HMONITOR hMonitor, bool fWaitForFree, SharedDisplaySurfaceFlags flags,
                            void **phSurface, DXGI_FORMAT *pFormat, unsigned __int64 *puUpdate);
    HRESULT MarkSharedHandleBltPending(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hUnused, unsigned __int64 uToken, SharedDisplaySurfaceFlags flags,
                                       const RECT *prcDirty, ULONG dwProcessId, int cRefreshes);

    // Layer 8
    HRESULT UpdateRedirBltSurfaceValid(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hDxImage, LUID luidAdapter, void *hSurface, unsigned __int64 uToken,
                                       SharedDisplaySurfaceFlags flags, const RECT *prcDirty, ULONG dwProcessId, int cRefreshes);
    HRESULT GetCompositionTimingInfo(MIL_CHANNEL__ *pChannel, _DWM_TIMING_INFO_EX *pInfo, const DWM_PRESENT_PARAMETERS *pParameters);
    void ModifyFrameDuration(int fRelative, int cRefreshes);

    HMIL_RESOURCE GetFlipChain() const { return m_hFlipChain; }
    unsigned __int64 GetUpdateCount() const { return m_dwmData.token; }

private:
    friend struct CDxSharedHandleManagerLayout;

    ~CDxSharedHandleManager();
    HRESULT Initialize(MIL_CHANNEL__ *pChannel, SharedDisplaySurfaceFlags flags, RECT *prc, HMIL_RESOURCE hFlipChain, HMIL_RESOURCE hNode);
    HRESULT GetUpdatedFlipChainData();
    void RetireFramesInFlight();
    void SendUpdatedDwmData();
    void UpdateFramesInFlight(ULARGE_INTEGER token, int cRefreshes);
    void AdvanceRing(unsigned __int64 uToken, int cRefreshes);
    HRESULT ShareSurfEntryIndexFromLuidAndMonitor(LUID luidAdapter, HMONITOR hMonitor, bool fMonitorSpecific, UINT *piEntry);
    HRESULT GetIndexOfBufferToShare(bool fWaitForFree, UINT *piBuffer);
    UINT GetAvailableEmptyBuffers(bool fStrict);

    // Allocated with Alloc, not AllocClear: Create zeroes only these.
    IMrowRowReader<SharedBufferDataFlipChain> *m_pFlipChainReader;  // +0x00 dwmcore's, from InitializeSharedHandleDataObjects
    CLocalMrowWriter<SharedBufferDataDwm> *m_pWriter;               // +0x08 the row this side publishes
    SharedBufferDataDwm m_dwmData;                  // +0x10 what was last published: update count, last index, next index, last token
    SharedBufferDataFlipChain m_flipChainData;      // +0x28 the flip chain's row, as last read
    HMIL_RESOURCE m_hFlipChain;                     // +0x90 a reference
    HMIL_RESOURCE m_hNode;                          // +0x94 a reference
    unsigned __int64 m_uRefusedUpdate;              // +0x98 the update count at the last refusal
    LUID m_luidShared;                              // +0xA0 the adapter of the last surface handed out
    UINT m_cRefusals;                               // +0xA8 refusals since that update count, or towards a reset
    bool m_fResetPending;                           // +0xAC the update count's low half wrapped
    void *m_hSharedSurface;                         // +0xB0 the last surface handed out, until its update
    DXGI_FORMAT m_formatShared;                     // +0xB8
    IMrowRowReader<_DWM_TIMING_INFO_EX> *m_pTimingReader;   // +0xC0 dwmcore's, from the first GetCompositionTimingInfo
    UINT m_uC8;                                     // +0xC8 zeroed by Create, read by nothing
    DynArray<FrameInFlight> m_rgFramesInFlight;     // +0xD0 count at +0xE8, only with more than one buffer; oldest first
};

struct CDxSharedHandleManagerLayout
{
    static_assert(sizeof(CDxSharedHandleManager) == 240, "CDxSharedHandleManager layout");
    static_assert(offsetof(CDxSharedHandleManager, m_pWriter) == 0x08, "CDxSharedHandleManager layout");
    static_assert(offsetof(CDxSharedHandleManager, m_dwmData) == 0x10, "CDxSharedHandleManager layout");
    static_assert(offsetof(CDxSharedHandleManager, m_flipChainData) == 0x28, "CDxSharedHandleManager layout");
    static_assert(offsetof(CDxSharedHandleManager, m_hFlipChain) == 0x90, "CDxSharedHandleManager layout");
    static_assert(offsetof(CDxSharedHandleManager, m_hNode) == 0x94, "CDxSharedHandleManager layout");
    static_assert(offsetof(CDxSharedHandleManager, m_uRefusedUpdate) == 0x98, "CDxSharedHandleManager layout");
    static_assert(offsetof(CDxSharedHandleManager, m_luidShared) == 0xA0, "CDxSharedHandleManager layout");
    static_assert(offsetof(CDxSharedHandleManager, m_cRefusals) == 0xA8, "CDxSharedHandleManager layout");
    static_assert(offsetof(CDxSharedHandleManager, m_fResetPending) == 0xAC, "CDxSharedHandleManager layout");
    static_assert(offsetof(CDxSharedHandleManager, m_hSharedSurface) == 0xB0, "CDxSharedHandleManager layout");
    static_assert(offsetof(CDxSharedHandleManager, m_formatShared) == 0xB8, "CDxSharedHandleManager layout");
    static_assert(offsetof(CDxSharedHandleManager, m_pTimingReader) == 0xC0, "CDxSharedHandleManager layout");
    static_assert(offsetof(CDxSharedHandleManager, m_uC8) == 0xC8, "CDxSharedHandleManager layout");
    static_assert(offsetof(CDxSharedHandleManager, m_rgFramesInFlight) == 0xD0, "CDxSharedHandleManager layout");
};
