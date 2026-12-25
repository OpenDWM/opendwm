#pragma once

// docs/CMediaControl.md: a named shared-memory block (0x7C bytes) of counters for external performance tools.
// g_pMediaControl points to the instance once Create succeeded.

#include "WPF.h"

// The shared block after its version DWORD (view + 4). Only the fields dwmcore writes are named.
struct CMediaControlFile
{
    DWORD rgdwReserved0[4];     // +0x00
    DWORD dwFrameRate;          // +0x10 frames per second (CCrossThreadComposition::DbgEndPerformanceDataCollection)
    DWORD dwAddedRectRate;      // +0x14 CDirtyRegion2::UpdatePerFrameStatistics
    DWORD dwComposeTimePercent; // +0x18 the share of the time spent composing
    // Per-frame counters of the D3D device ({last frame, maximum, running total}, CD3DDeviceLevel1::Present).
    DWORD dwTrianglesLast;      // +0x1C primitives drawn in the last frame
    DWORD dwTrianglesMax;       // +0x20
    DWORD dwTrianglesTotal;     // +0x24
    DWORD dwPixelsFilledLast;   // +0x28 g_lPixelsFilledPerFrame
    DWORD dwPixelsFilledMax;    // +0x2C
    DWORD dwPixelsFilledTotal;  // +0x30
    DWORD dwTextureUpdatesLast; // +0x34 g_dwTextureUpdatesPerFrame
    DWORD dwTextureUpdatesMax;  // +0x38
    DWORD dwTextureUpdatesTotal; // +0x3C
    // The video memory of the D3D resources (CD3DResourceManager::AddToVideoMemoryUsage), all devices together.
    DWORD dwVideoMemory;        // +0x40
    DWORD dwVideoMemoryLow;     // +0x44 low-water mark
    DWORD dwVideoMemoryPeak;    // +0x48
    DWORD rgdwReserved1[2];     // +0x4C
    DWORD dwValue0;             // +0x54 (view +0x58) per-frame value, folded into dwMax0
    DWORD dwMax0;               // +0x58 (view +0x5C)
    DWORD dwValue1;             // +0x5C (view +0x60)
    DWORD dwMax1;               // +0x60 (view +0x64)
    DWORD rgdwReserved2[3];     // +0x64
    DWORD fDisablePrefiltering; // +0x70 nonzero: bitmaps are not prefiltered (CHwBitmapColorSource; guess: name)
};
static_assert(offsetof(CMediaControlFile, dwValue0) == 0x54, "CMediaControlFile layout");

// Vtable 0x7FF4E182E88 (the destructor).
class CMediaControl
{
public:
    static HRESULT Create(const WCHAR *pszName, CMediaControl **ppControl);
    virtual ~CMediaControl();

    CMediaControlFile *GetDataPtr();
    void UpdatePerFrameCounters();

    DECLARE_PROCESS_HEAP_DELETE

private:
    CMediaControl();
    HRESULT Initialize(const WCHAR *pszName);
    void UpdateMaxValuePair(DWORD *pdwMax, DWORD *pdwValue);

    HANDLE m_hMapping;      // +0x08
    BYTE *m_pView;          // +0x10 the version DWORD (3), then CMediaControlFile
};
static_assert(sizeof(CMediaControl) == 0x18, "CMediaControl layout");

extern CMediaControl *g_pMediaControl;     // 0x7FF4E189118
