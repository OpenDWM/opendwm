#pragma once

// docs/SharedBufferDataFlipChain.md: what dwmcore's flip chain publishes through a row, read by CDxSharedHandleManager. The layout
// is dwmcore's. dwmredir keeps a local copy of a row, which owns a heap copy of the surface entries.

#include <windows.h>
#include <dxgiformat.h>
#include <stddef.h>

struct SharedBufferDataFlipChain
{
    // One adapter and monitor's shared handles, one per buffer (88 bytes).
    struct SharedSurfaceEntry
    {
        LUID luidAdapter;       // +0x00
        HMONITOR hMonitor;      // +0x08
        bool fMonitorSpecific;  // +0x10
        DXGI_FORMAT format;     // +0x14
        void *rgHandles[8];     // +0x18
    };
    static_assert(sizeof(SharedSurfaceEntry) == 88, "SharedSurfaceEntry layout");

    SharedBufferDataFlipChain();
    ~SharedBufferDataFlipChain();

    HRESULT Copy(const SharedBufferDataFlipChain &source);

    UINT m_tokenId;                         // +0x00
    UINT m_cBuffers;                        // +0x04
    UINT m_iDisplay;                        // +0x08
    UINT m_iRetire;                         // +0x0C
    UINT m_cPending;                        // +0x10
    ULARGE_INTEGER m_tokenPending;          // +0x18
    ULARGE_INTEGER m_tokenComplete;         // +0x20
    UINT64 m_qpcComplete;                   // +0x28
    UINT64 m_qpcFrame;                      // +0x30
    void *m_pOwner;                         // +0x38
    BYTE m_flags;                           // +0x40 bit 0: device lost, bit 1: wrong monitor
    LUID m_luidAdapter;                     // +0x44
    HMONITOR m_hMonitor;                    // +0x50
    UINT m_cEntries;                        // +0x58
    SharedSurfaceEntry *m_pEntries;         // +0x60
};
static_assert(offsetof(SharedBufferDataFlipChain, m_flags) == 0x40, "SharedBufferDataFlipChain layout");
static_assert(offsetof(SharedBufferDataFlipChain, m_hMonitor) == 0x50, "SharedBufferDataFlipChain layout");
static_assert(sizeof(SharedBufferDataFlipChain) == 0x68, "SharedBufferDataFlipChain layout");
