#pragma once

// docs/CDisplay.md: one output of a display set: its GDI device, monitor, mode, adapter and text settings.

#include "dwmcore.h"
#include "CMILFactory.h"
#include "DisplayId.h"
#include "DisplaySettings.h"
#include "TMilRect.h"
#include <dxgi.h>

class CDisplaySet;
class CDXGIEnumeration;

class CDisplay
{
    friend class CDisplaySet;

public:
    const CDisplaySet *GetDisplaySet() const { return m_pDisplaySet; }
    UINT GetIndex() const { return m_uIndex; }
    HMONITOR GetMonitor() const { return m_hMonitor; }
    IDXGIOutput *GetOutputNoRef() const { return m_pOutput; }
    const CMILSurfaceRect &GetDisplayRect() const { return m_rcDisplay; }
    const WCHAR *GetDeviceName() const { return m_szDeviceName; }
    DWORD GetStateFlags() const { return m_dwStateFlags; }
    const DisplaySettings &GetSettings() const { return m_settings; }
    LUID GetLuid() const { return m_luidAdapter; }
    UINT GetVidPnSourceId() const { return m_uVidPnSourceId; }
    const DXGI_MODE_DESC &GetMode() const { return m_mode; }
    UINT GetRotation() const { return m_rotation; }
    // The session's remote display, which rdsdwmdr shows (CDisplaySet::EnumerateDevices, docs/CDWMOffScreenSwapChain.md).
    bool IsRemoteOutput() const { return m_fRemoteOutput != 0; }
    // PORT10: an indirect display (an IddCx driver's: the WDDM remote display, USB and virtual monitors), rendered by
    // its DXGI output's adapter, which GetLuid gives (CDisplaySet::EnumerateDevices, ../../docs/rdp-plan.md §8.4).
    bool IsIndirect() const { return m_fIndirect != 0; }

    void CalcSwapChainParameters(DWORD dwFlags, HWND hwnd, DXGI_SWAP_CHAIN_DESC *pDesc, UINT *puSyncInterval) const;

private:
    CDisplay(const CDisplaySet *pDisplaySet, UINT uIndex, const DISPLAY_DEVICEW *pDevice, LUID luidAdapter,
             UINT hAdapter, UINT uVidPnSourceId, UINT driverVersion, UINT umdVersion);
    ~CDisplay();

    HRESULT SetMonitorInfo(HMONITOR hMonitor, const RECT *prc);
    HRESULT ReadMode(const CDXGIEnumeration *pEnumeration);
    HRESULT ReadRemoteMode();
    HRESULT MatchPnPId(const CDXGIEnumeration *pEnumeration);
    void ReadGraphicsAccelerationCaps(const CDXGIEnumeration *pEnumeration);
    bool IsEquivalentTo(const CDisplay *pOther) const;

public:
    const CDisplaySet *m_pDisplaySet;       // +0x000 no reference
    UINT m_uIndex;                          // +0x008
    HMONITOR m_hMonitor;                    // +0x010
    IDXGIOutput *m_pOutput;                 // +0x018 AddRef'd (ArrangeDXAdapters)
    CMILSurfaceRect m_rcDisplay;            // +0x020 desktop coordinates
    WCHAR m_szDeviceName[32];               // +0x030
    DWORD m_dwStateFlags;                   // +0x070
    DisplaySettings m_settings;             // +0x078
    DWORD m_cbVideoMemory;                  // +0x0A8 HardwareInformation.MemorySize
    BYTE m_fRemoteOutput;                   // +0x0AC OpenDWM's (padding in the original): IsRemoteOutput
    BYTE m_fIndirect;                       // +0x0AD OpenDWM's (padding in the original): IsIndirect
    WCHAR m_szInstalledDisplayDrivers[260]; // +0x0AE
    UINT m_featureLevel;                    // +0x2B8 D3D10_FEATURE_LEVEL1
    LUID m_luidAdapter;                     // +0x2BC the adapter that renders the display (ArrangeDXAdapters)
    UINT m_hAdapter;                        // +0x2C4 D3DKMT_HANDLE, closed by the destructor
    UINT m_uVidPnSourceId;                  // +0x2C8
    UINT m_driverVersion;                   // +0x2CC KMTQAITYPE_DRIVERVERSION
    UINT m_umdVersion;                      // +0x2D0 KMTUMDVERSION: 1 with a D3D10 user-mode driver, else 0
    UINT m_uVendorId;                       // +0x2D4
    UINT m_uDeviceId;                       // +0x2D8
    DXGI_MODE_DESC m_mode;                  // +0x2DC
    UINT m_rotation;                        // +0x2F8 DISPLAYCONFIG_ROTATION
    MilGraphicsAccelerationCaps m_caps;     // +0x2FC
    LUID m_luidSource;                      // +0x320 OpenDWM's: the adapter of the display's source, opened from its
                                            //        name, whose paths and modes QueryDisplayConfig gives (ReadMode):
                                            //        m_luidAdapter's, but an indirect display's is the indirect
                                            //        display adapter
};
static_assert(offsetof(CDisplay, m_settings) == 0x78, "CDisplay layout");
static_assert(offsetof(CDisplay, m_cbVideoMemory) == 0xA8, "CDisplay layout");
static_assert(offsetof(CDisplay, m_szInstalledDisplayDrivers) == 0xAE, "CDisplay layout");
static_assert(offsetof(CDisplay, m_featureLevel) == 0x2B8, "CDisplay layout");
static_assert(offsetof(CDisplay, m_mode) == 0x2DC, "CDisplay layout");
static_assert(offsetof(CDisplay, m_caps) == 0x2FC, "CDisplay layout");
static_assert(offsetof(CDisplay, m_luidSource) == 0x320, "CDisplay layout");
static_assert(sizeof(CDisplay) == 0x328, "CDisplay layout");

void CalcRenderTargetFormat(DXGI_FORMAT fmtDisplay, DWORD dwFlags, DXGI_FORMAT *pFormat);
