#pragma once

// One remote surface (docs/DWMIndirect.md): the composed desktop in a section, copied into a remote display device's
// DC on every update, with frame escapes around it where the build has them, and paced by a sync thread of its own.
//
// The original derives from CTSUnknown (an aggregatable COM base with an object registry) and is 0x178 bytes; here it
// is a plain reference-counted implementation of IDWMRemotingIndirect.

#include "RemotingIndirect.h"

class RdsDWMDirectUpdateProcessor;

class DWMIndirect : public IDWMRemotingIndirect
{
public:
    // DwmIndirectCreate's work: a new surface, initialized, with one reference.
    static HRESULT Create(const DWMIndirectCreateContext &context, IDWMRemotingIndirect **ppIndirect);

    // IUnknown
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void **ppv) override;
    ULONG STDMETHODCALLTYPE AddRef() override;
    ULONG STDMETHODCALLTYPE Release() override;

    // IDWMRemotingIndirect
    HRESULT STDMETHODCALLTYPE UpdateSurface(HRGN hrgnDirty, const DWMIndirectMoveMetaData *pMoves, UINT cMoves) override;
    HRESULT STDMETHODCALLTYPE GetLastUpdateCount(UINT *pcUpdates) override;
    HRESULT STDMETHODCALLTYPE GetUpdateStatistics(DWMIndirectUpdateStatistics *pStatistics) override;
    HRESULT STDMETHODCALLTYPE WaitForUpdateSync() override;
    HRESULT STDMETHODCALLTYPE UpdateSurfaceEx(const void *pMetaData, UINT cMetaData) override;

private:
    DWMIndirect();
    ~DWMIndirect();

    HRESULT Init(const DWMIndirectCreateContext &context);
    void CopyInTarget(const DWMIndirectMoveMetaData &move);
    void CopyRegion(HRGN hrgn);
    void DrawDebugRegion(HRGN hrgn);
    void UpdatePresentStats();
    void CheckShownDesktop();
    static DWORD WINAPI SyncThread(void *pv);

    LONG m_cRef;
    HANDLE m_hSection;                  // original +0x38, owned
    HDC m_hdcDisplay;                   // original +0x40, the remote display device's DC
    HDC m_hdcMem;                       // original +0x48, holds m_hbmSurface
    HBITMAP m_hbmSurface;               // original +0x50, a DIB section on m_hSection
    void *m_pvBits;                     // original +0x58
    int m_cx;                           // original +0x60
    int m_cy;                           // original +0x64, negative: top-down
    HANDLE m_hSyncThread;               // original +0x68
    HANDLE m_hSyncEvent;                // original +0x70, set on every sync tick (auto-reset)
    volatile LONG m_fStopSync;          // original +0x78
    CRITICAL_SECTION m_csSync;          // original +0x80, guards the sync fields below
    UINT m_cPresents;                   // original +0xA8 and +0xAC
    UINT m_cSyncs;                      // original +0xB0
    LARGE_INTEGER m_qpcLastSync;        // original +0xB8
    UINT m_cSyncsAtLastPresent;         // original +0xC0
    UINT m_iDebugPen;                   // original +0xD8
    BYTE m_bDebugHatch;                 // original +0xDC
    HPEN m_rghpenDebug[3];              // original +0xE0: red, green, blue
    HRGN m_hrgnFull;                    // original +0x120, the whole surface
    UINT m_msFrameInterval;             // original +0x128, the sync period (registry DWMFRAMEINTERVAL, default 31)
    WCHAR m_szDevice[32];               // original +0x12C
    RdsDWMDirectUpdateProcessor *m_pProcessor;  // original +0x170, nullptr where there are no frame escapes

    // OpenDWM's (Windows 7, Platform::ShowsComposedDesktop): the display DC is drawn into by the sync thread too.
    CRITICAL_SECTION m_csOutput;        // guards the display DC and m_fWholeSurface
    bool m_fWholeSurface;               // the display showed another desktop: the next copy is the whole surface
};
