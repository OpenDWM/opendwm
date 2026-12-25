#pragma once

// docs/CDisplaySet.md: a reference-counted snapshot of the display configuration: one CDisplay per output, in DXGI
// adapter and output order, the QueryDisplayConfig arrays, the desktop bounds and the text settings.

#include "CDisplay.h"
#include "DynArray.h"

class CDXGIEnumeration;
struct GammaTable;

class CDisplaySet
{
    friend class CDisplayManager;
    friend class CDisplay;

public:
    static const MilGraphicsAccelerationCaps sc_NoAccelerationCaps;     // (all zero)
    static const DisplaySettings sc_hardCodedDisplaySettings;           // 0x7FF4E17E280

    void AddRef() const { InterlockedIncrement(const_cast<volatile LONG *>(&m_cRef)); }
    void Release() const;

    UINT GetDisplayCount() const { return m_rgpDisplays.GetCount(); }
    const CMILSurfaceRect &GetBounds() const { return m_rcBounds; }
    const CDisplay *Display(UINT uIndex) const;
    HRESULT GetDisplay(UINT uIndex, const CDisplay **ppDisplay) const;      // references the set
    const DisplaySettings *GetDisplaySettings(UINT uIndex) const;
    HRESULT GetDisplayIndexFromDisplayId(DisplayId id, UINT *puIndex) const;
    HRESULT GetDisplayIndexFromAdapterLUID(LUID luid, UINT *puIndex) const;
    HRESULT GetDisplayIndexFromMonitor(HMONITOR hMonitor, UINT *puIndex) const;
    void GetGraphicsAccelerationCaps(bool fReturnCommonMinimum, ULONG *pTier, MilGraphicsAccelerationCaps *pCaps) const;

    bool HasRemoteOrMirrorDisplay() const { return m_fRemoteOrMirror; }
    bool HasNonWddmDisplay() const { return m_fNonWddm; }

    HRESULT FindDispConfigMode(LUID luid, UINT uSourceId, DISPLAYCONFIG_SOURCE_MODE **ppMode);
    HRESULT FindDispConfigPathTarget(LUID luid, UINT uSourceId, DISPLAYCONFIG_PATH_TARGET_INFO **ppTarget);

    static HRESULT InspectLastError();

private:
    CDisplaySet(ULONG displayUniqueness, ULONG updateGeneration, ULONG adaptersUniqueness, ULONG reservedGeneration,
                ULONG cPaths, ULONG cModes);
    ~CDisplaySet();

    static void *operator new(size_t cb, size_t cPaths, size_t cModes);
    static void *operator new(size_t, void *pv) { return pv; }
    static void operator delete(void *pv, size_t cPaths, size_t cModes);
    static void operator delete(void *pv, void *pvPlacement);

    HRESULT Init(const CDXGIEnumeration *pEnumeration);
    HRESULT EnumerateDevices();
    HRESULT EnumerateMonitors();
    HRESULT ArrangeDXAdapters(const CDXGIEnumeration *pEnumeration);
    HRESULT ReadDisplayModes(const CDXGIEnumeration *pEnumeration);
    void ComputeDisplayBounds();
    HRESULT ReadDefaultDisplaySettings();
    HRESULT ReadIndividualDisplaySettings();
    HRESULT ReadGraphicsAccelerationCaps(const CDXGIEnumeration *pEnumeration);
    HRESULT CompileSettings(DisplaySettings &settings);

public:
    bool IsUpToDate() const;
private:
    bool IsEquivalentTo(const CDisplaySet *pOther) const;
    void UpdateUniqueness(const CDisplaySet *pOther) const;

    CDisplay *FindDisplayByName(const MONITORINFOEXW *pInfo);
    CDisplay *FindDisplayByHMonitor(HMONITOR hMonitor, UINT *puIndex);

    static HRESULT GetMonitorDescription(HMONITOR hMonitor, MONITORINFOEXW *pInfo);
    static BOOL CALLBACK MonitorEnumProc(HMONITOR hMonitor, HDC hdc, LPRECT prc, LPARAM lParam);
    static HRESULT ValidateDeviceName(const WCHAR *pszName, size_t cbName);

public:
    mutable volatile LONG m_cRef;           // +0x000
    mutable ULONG m_displayUniqueness;      // +0x004
    mutable ULONG m_updateGeneration;       // +0x008 CDisplayManager::ScheduleUpdate's counter
    ULONG m_adaptersUniqueness;             // +0x00C
    ULONG m_reservedGeneration;             // +0x010 CDisplayManager's second counter, which nothing changes
    bool m_fRemoteOrMirror;                 // +0x014
    bool m_fNonWddm;                        // +0x015
    CMILSurfaceRect m_rcBounds;             // +0x018
    DynArray<CDisplay *> m_rgpDisplays;     // +0x028
    CDisplay *m_rgpInlineDisplays[4];       // +0x048
    DisplaySettings m_defaultSettings;      // +0x068
    GammaTable *m_rgpGammaTables[13];       // +0x098
    UINT32 m_cPaths;                        // +0x100
    UINT32 m_cModes;                        // +0x104
    DISPLAYCONFIG_PATH_INFO *m_pPaths;      // +0x108 the arrays follow the object
    DISPLAYCONFIG_MODE_INFO *m_pModes;      // +0x110
};
static_assert(offsetof(CDisplaySet, m_rgpDisplays) == 0x28, "CDisplaySet layout");
static_assert(offsetof(CDisplaySet, m_defaultSettings) == 0x68, "CDisplaySet layout");
static_assert(offsetof(CDisplaySet, m_rgpGammaTables) == 0x98, "CDisplaySet layout");
static_assert(offsetof(CDisplaySet, m_cPaths) == 0x100, "CDisplaySet layout");
static_assert(sizeof(CDisplaySet) == 0x118, "CDisplaySet layout");
