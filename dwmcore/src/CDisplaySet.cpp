// docs/CDisplaySet.md

#include "CDisplaySet.h"
#include "CD3DModuleLoader.h"
#include "CDXGIAdapterLimited.h"
#include "CDXGIEnumeration.h"
#include "CDisplayManager.h"
#include "CDisplayRegKey.h"
#include "CGammaHandler.h"
#include "Instrumentation.h"
#include "platform/Adapters.h"
#include "platform/Log.h"
#include "platform/RemoteDisplay.h"
#include <winternl.h>
#include <d3dkmthk.h>

const MilGraphicsAccelerationCaps CDisplaySet::sc_NoAccelerationCaps = {};

// No ClearType, gamma level 1900 (the row with the handler's table), for drawing outside any display.
const DisplaySettings CDisplaySet::sc_hardCodedDisplaySettings = {
    0, 1900, 100, 1, FALSE, 0.33333334f, 21845.334f, FALSE, 9, reinterpret_cast<const BYTE *>(&g_GammaHandler.m_table),
};


// 0x7FF4E0F7DF0 CDisplaySet::operator new
void *CDisplaySet::operator new(size_t cb, size_t cPaths, size_t cModes)
{
    const HRESULT hrOverflow = HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
    if (cPaths > SIZE_MAX / sizeof(DISPLAYCONFIG_PATH_INFO))
    {
        DoStackCapture(hrOverflow, 970);
        return nullptr;
    }
    if (cModes > SIZE_MAX / sizeof(DISPLAYCONFIG_MODE_INFO))
    {
        DoStackCapture(hrOverflow, 971);
        return nullptr;
    }
    size_t cbPaths = cPaths * sizeof(DISPLAYCONFIG_PATH_INFO);
    size_t cbModes = cModes * sizeof(DISPLAYCONFIG_MODE_INFO);
    if (cbPaths + cb < cbPaths)
    {
        DoStackCapture(hrOverflow, 972);
        return nullptr;
    }
    if (cbModes + cbPaths + cb < cbModes)
    {
        DoStackCapture(hrOverflow, 973);
        return nullptr;
    }
    return WPF::g_pProcessHeap->Alloc(cbModes + cbPaths + cb);
}

// The constructor cannot fail; these are only what the matching operator new needs.
void CDisplaySet::operator delete(void *pv, void *pvPlacement)
{
    UNREFERENCED_PARAMETER(pv);
    UNREFERENCED_PARAMETER(pvPlacement);
}

void CDisplaySet::operator delete(void *pv, size_t cPaths, size_t cModes)
{
    UNREFERENCED_PARAMETER(cPaths);
    UNREFERENCED_PARAMETER(cModes);
    WPF::g_pProcessHeap->Free(pv);
}

// 0x7FF4E0F7E60 CDisplaySet::CDisplaySet
CDisplaySet::CDisplaySet(ULONG displayUniqueness, ULONG updateGeneration, ULONG adaptersUniqueness,
                         ULONG reservedGeneration, ULONG cPaths, ULONG cModes)
    : m_rgpDisplays(m_rgpInlineDisplays, ARRAYSIZE(m_rgpInlineDisplays))
{
    m_displayUniqueness = displayUniqueness;
    m_updateGeneration = updateGeneration;
    m_adaptersUniqueness = adaptersUniqueness;
    m_cRef = 1;
    m_reservedGeneration = reservedGeneration;
    m_fRemoteOrMirror = false;
    m_fNonWddm = false;
    m_cPaths = cPaths;
    m_cModes = cModes;
    m_rcBounds.left = 0;
    m_rcBounds.top = 0;
    m_rcBounds.right = 0;
    m_rcBounds.bottom = 0;
    memset(m_rgpGammaTables, 0, sizeof(m_rgpGammaTables));
    m_pPaths = reinterpret_cast<DISPLAYCONFIG_PATH_INFO *>(this + 1);
    m_pModes = reinterpret_cast<DISPLAYCONFIG_MODE_INFO *>(m_pPaths + m_cPaths);
}

// 0x7FF4E0F8800 CDisplaySet::~CDisplaySet
CDisplaySet::~CDisplaySet()
{
    for (UINT i = 0; i < ARRAYSIZE(m_rgpGammaTables); i++)
    {
        if (m_rgpGammaTables[i])
            WPF::g_pProcessHeap->Free(m_rgpGammaTables[i]);
    }
    for (int i = static_cast<int>(m_rgpDisplays.GetCount()) - 1; i >= 0; i--)
    {
        CDisplay *pDisplay = m_rgpDisplays[i];
        if (pDisplay)
        {
            pDisplay->~CDisplay();
            WPF::g_pProcessHeap->Free(pDisplay);
        }
    }
}

// 0x7FF4E0B1C0C CDisplaySet::Release
void CDisplaySet::Release() const
{
    CDisplaySet *pThis = const_cast<CDisplaySet *>(this);
    if (InterlockedDecrement(&pThis->m_cRef) == 0)
    {
        pThis->~CDisplaySet();
        WPF::g_pProcessHeap->Free(pThis);
    }
}

// 0x7FF4E0B1F50 CDisplaySet::IsUpToDate
bool CDisplaySet::IsUpToDate() const
{
    bool fDisplay = CD3DModuleLoader::GetDisplayUniqueness() == m_displayUniqueness;
    bool fUpdate = m_updateGeneration == g_DisplayManager.m_updateGeneration;
    bool fAdapters = CD3DModuleLoader::GetAdaptersUniqueness() == m_adaptersUniqueness;
    return fDisplay && fUpdate && fAdapters && m_reservedGeneration == g_DisplayManager.m_reservedGeneration;
}

// 0x7FF4E0C0F1C CDisplaySet::GetDisplaySettings
// The defaults for an index outside the set (DisplayId::None).
const DisplaySettings *CDisplaySet::GetDisplaySettings(UINT uIndex) const
{
    if (uIndex >= m_rgpDisplays.GetCount())
        return &m_defaultSettings;
    return &m_rgpDisplays[uIndex]->m_settings;
}

// 0x7FF4E0DB2E8 CDisplaySet::Display
const CDisplay *CDisplaySet::Display(UINT uIndex) const
{
    return m_rgpDisplays[uIndex];
}

// 0x7FF4E0E9DF0 CDisplaySet::GetDisplayIndexFromDisplayId
HRESULT CDisplaySet::GetDisplayIndexFromDisplayId(DisplayId id, UINT *puIndex) const
{
    *puIndex = id.m_value;
    if (id.m_value >= m_rgpDisplays.GetCount())
    {
        DoStackCapture(E_INVALIDARG, 1310);
        return E_INVALIDARG;
    }
    return S_OK;
}

// 0x7FF4E0FD2E0 CDisplaySet::GetDisplay
// The binary ignores uIndex (every caller passes 0; it only checks that the set has a display).
HRESULT CDisplaySet::GetDisplay(UINT uIndex, const CDisplay **ppDisplay) const
{
    if (uIndex >= m_rgpDisplays.GetCount())
    {
        DoStackCapture(E_FAIL, 1197);
        return E_FAIL;
    }
    *ppDisplay = m_rgpDisplays[uIndex];
    AddRef();
    return S_OK;
}

// 0x7FF4E10F710 CDisplaySet::GetDisplayIndexFromAdapterLUID
// The last display on the adapter.
HRESULT CDisplaySet::GetDisplayIndexFromAdapterLUID(LUID luid, UINT *puIndex) const
{
    for (UINT i = m_rgpDisplays.GetCount(); i != 0;)
    {
        i--;
        LUID luidDisplay = m_rgpDisplays[i]->m_luidAdapter;
        if (luidDisplay.LowPart == luid.LowPart && luidDisplay.HighPart == luid.HighPart)
        {
            *puIndex = i;
            return S_OK;
        }
    }
    DoStackCapture(MILERR_ADAPTER_NOT_FOUND, 1240);
    return MILERR_ADAPTER_NOT_FOUND;
}

// 0x7FF4E111FD0 CDisplaySet::GetDisplayIndexFromMonitor
HRESULT CDisplaySet::GetDisplayIndexFromMonitor(HMONITOR hMonitor, UINT *puIndex) const
{
    for (UINT i = m_rgpDisplays.GetCount(); i != 0;)
    {
        i--;
        if (m_rgpDisplays[i]->m_hMonitor == hMonitor)
        {
            *puIndex = i;
            return S_OK;
        }
    }
    DoStackCapture(E_INVALIDARG, 1276);
    return E_INVALIDARG;
}

// 0x7FF4E0F7950 CDisplaySet::Init
HRESULT CDisplaySet::Init(const CDXGIEnumeration *pEnumeration)
{
    HRESULT hr;
    if (m_cPaths)
    {
        hr = HRESULT_FROM_WIN32(QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &m_cPaths, m_pPaths, &m_cModes, m_pModes, nullptr));
        if (FAILED(hr))
        {
            DoStackCapture(hr, 1113);
            return hr;
        }
    }
    hr = EnumerateDevices();
    if (FAILED(hr))
    {
        DoStackCapture(hr, 1117);
        return hr;
    }
    hr = EnumerateMonitors();
    if (FAILED(hr))
    {
        DoStackCapture(hr, 1119);
        return hr;
    }
    hr = ArrangeDXAdapters(pEnumeration);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 1121);
        return hr;
    }
    hr = ReadDisplayModes(pEnumeration);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 1123);
        return hr;
    }
    ComputeDisplayBounds();
    hr = ReadDefaultDisplaySettings();
    if (FAILED(hr))
    {
        DoStackCapture(hr, 1127);
        return hr;
    }
    hr = ReadIndividualDisplaySettings();
    if (FAILED(hr))
    {
        DoStackCapture(hr, 1129);
        return hr;
    }
    hr = ReadGraphicsAccelerationCaps(pEnumeration);
    if (FAILED(hr))
        DoStackCapture(hr, 1131);
    return hr;
}

// 0x7FF4E0F7ACC CDisplaySet::ReadGraphicsAccelerationCaps
HRESULT CDisplaySet::ReadGraphicsAccelerationCaps(const CDXGIEnumeration *pEnumeration)
{
    HRESULT hr = S_OK;
    for (UINT i = 0; i < m_rgpDisplays.GetCount(); i++)
    {
        hr = m_rgpDisplays[i]->MatchPnPId(pEnumeration);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 2116);
            break;
        }
        m_rgpDisplays[i]->ReadGraphicsAccelerationCaps(pEnumeration);
    }
    return hr;
}

template <typename T>
static T Smaller(T a, T b)
{
    return b < a ? b : a;
}

// 0x7FF4E0F7C1C CDisplaySet::GetGraphicsAccelerationCaps
// No caps with no display or a remote or mirror one. On request, the minimum over the displays, except the bit depth,
// which stays the first display's.
void CDisplaySet::GetGraphicsAccelerationCaps(bool fReturnCommonMinimum, ULONG *pTier,
                                              MilGraphicsAccelerationCaps *pCaps) const
{
    if (pTier)
        *pTier = m_displayUniqueness;

    MilGraphicsAccelerationCaps caps;
    UINT cDisplays = m_rgpDisplays.GetCount();
    if (!cDisplays || m_fRemoteOrMirror)
    {
        caps = sc_NoAccelerationCaps;
    }
    else
    {
        caps = m_rgpDisplays[0]->m_caps;
        if (fReturnCommonMinimum)
        {
            for (UINT i = 1; i < cDisplays; i++)
            {
                const MilGraphicsAccelerationCaps &other = m_rgpDisplays[i]->m_caps;
                caps.TierValue = Smaller(caps.TierValue, other.TierValue);
                caps.fHasWDDMSupport = Smaller(caps.fHasWDDMSupport, other.fHasWDDMSupport);
                caps.MaxTextureWidth = Smaller(caps.MaxTextureWidth, other.MaxTextureWidth);
                caps.MaxTextureHeight = Smaller(caps.MaxTextureHeight, other.MaxTextureHeight);
                caps.PixelShaderVersion = Smaller(caps.PixelShaderVersion, other.PixelShaderVersion);
                caps.VertexShaderVersion = Smaller(caps.VertexShaderVersion, other.VertexShaderVersion);
                caps.fWindowCompatibleMode = Smaller(caps.fWindowCompatibleMode, other.fWindowCompatibleMode);
                caps.fReserved1C = Smaller(caps.fReserved1C, other.fReserved1C);
            }
        }
    }
    *pCaps = caps;
}

// 0x7FF4E0F7CD0 CDisplaySet::IsEquivalentTo
bool CDisplaySet::IsEquivalentTo(const CDisplaySet *pOther) const
{
    if (m_fRemoteOrMirror != pOther->m_fRemoteOrMirror || !m_rcBounds.IsEquivalentTo(pOther->m_rcBounds))
        return false;
    UINT cDisplays = m_rgpDisplays.GetCount();
    if (cDisplays != pOther->m_rgpDisplays.GetCount())
        return false;
    for (UINT i = 0; i < cDisplays; i++)
    {
        if (!m_rgpDisplays[i]->IsEquivalentTo(pOther->m_rgpDisplays[i]))
            return false;
    }
    return true;
}

// 0x7FF4E0F969C CDisplaySet::UpdateUniqueness
// The adapter counters are not copied, as in the binary: an equivalent set made after an adapter change stays out of
// date until the next rebuild.
void CDisplaySet::UpdateUniqueness(const CDisplaySet *pOther) const
{
    m_displayUniqueness = pOther->m_displayUniqueness;
    m_updateGeneration = pOther->m_updateGeneration;
}

// 0x7FF4E0F7F10 CDisplaySet::EnumerateDevices
// A CDisplay per attached device; mirror devices are noted and skipped. A remote or non-WDDM device is noted too
// (OpenDWM: but neither the session's remote output nor, PORT10, an indirect display).
HRESULT CDisplaySet::EnumerateDevices()
{
    HRESULT hr = S_OK;
    CDisplay *pDisplay = nullptr;
    D3DKMT_OPENADAPTERFROMGDIDISPLAYNAME openAdapter = {};
    D3DKMT_QUERYADAPTERINFO queryInfo = {};
    UINT driverVersion = 0;
    D3DKMT_UMDFILENAMEINFO umdInfo;     // only its Version is used
    DISPLAY_DEVICEW device = {};

    for (DWORD iDevice = 0;; iDevice++, memset(&device, 0, sizeof(device)))
    {
        device.cb = sizeof(device);
        if (!EnumDisplayDevicesW(nullptr, iDevice, &device, 2))
            break;

        // Flag 2 (undocumented) makes Windows report 0x800000, the WDDM device bit.
        DWORD dwState = device.StateFlags;
        if (!(dwState & DISPLAY_DEVICE_ATTACHED_TO_DESKTOP))
            continue;
        // The session's remote display, which OpenDWM composes off screen for rdsdwmdr (docs/CDWMOffScreenSwapChain.md):
        // a display like the others, with no adapter of its own (ArrangeDXAdapters gives it its output's). Any other
        // remote, mirror or non-WDDM display keeps the set from composing, as in Windows 7.
        bool fRemoteOutput = !(dwState & DISPLAY_DEVICE_MIRRORING_DRIVER) &&
                             Platform::IsRemoteDisplayDriver(device.DeviceString);
        if (!fRemoteOutput)
        {
            if (!(dwState & 0x800000))      // DISPLAY_DEVICE_ACC_DRIVER
                m_fNonWddm = true;
            if (dwState & DISPLAY_DEVICE_MIRRORING_DRIVER)
            {
                m_fRemoteOrMirror = true;
                continue;
            }
        }

        hr = ValidateDeviceName(device.DeviceName, sizeof(device.DeviceName));
        if (FAILED(hr))
        {
            DoStackCapture(hr, 1393);
            break;
        }

        NTSTATUS status;
        bool fIndirect = false;
        if ((dwState & 0x800000) && !fRemoteOutput)
        {
            memcpy(openAdapter.DeviceName, device.DeviceName, sizeof(openAdapter.DeviceName));
            status = D3DKMTOpenAdapterFromGdiDisplayName(&openAdapter);
            if (status < 0)
            {
                hr = status | 0x10000000;
                DoStackCapture(hr, 1399);
                break;
            }
            // PORT10: an indirect display (an IddCx driver's: the WDDM remote display RdpIdd, USB and virtual monitors)
            // is a display like the others, a WDDM one, remote or not: its adapter renders nothing, the adapter of its
            // DXGI output does (../../docs/rdp-plan.md §8.4). ArrangeDXAdapters gives it that adapter and its driver
            // version; the indirect display adapter is not asked for its versions. Never on Windows 7.
            fIndirect = Platform::IsIndirectDisplayAdapter(openAdapter.hAdapter);
        }
        if (fIndirect)
        {
            driverVersion = 0;
            umdInfo.Version = KMTUMDVERSION_DX9;
        }
        else if ((dwState & 0x800000) && !fRemoteOutput)
        {
            queryInfo.hAdapter = openAdapter.hAdapter;
            queryInfo.Type = KMTQAITYPE_DRIVERVERSION;
            queryInfo.PrivateDriverDataSize = sizeof(driverVersion);
            queryInfo.pPrivateDriverData = &driverVersion;
            status = D3DKMTQueryAdapterInfo(&queryInfo);
            if (status < 0)
            {
                hr = status | 0x10000000;
                DoStackCapture(hr, 1406);
                break;
            }
            umdInfo.Version = KMTUMDVERSION_DX10;
            queryInfo.hAdapter = openAdapter.hAdapter;
            queryInfo.Type = KMTQAITYPE_UMDRIVERNAME;
            queryInfo.pPrivateDriverData = &umdInfo;
            queryInfo.PrivateDriverDataSize = sizeof(umdInfo);
            status = D3DKMTQueryAdapterInfo(&queryInfo);
            if (status == static_cast<NTSTATUS>(0xC000000D))    // STATUS_INVALID_PARAMETER: no D3D10 driver
            {
                umdInfo.Version = KMTUMDVERSION_DX9;
            }
            else if (status < 0)
            {
                hr = status | 0x10000000;
                DoStackCapture(hr, 1423);
                break;
            }
        }
        else
        {
            openAdapter.hAdapter = 0;
            openAdapter.AdapterLuid.LowPart = 0;
            openAdapter.AdapterLuid.HighPart = 0;
            openAdapter.VidPnSourceId = 0;
            umdInfo.Version = KMTUMDVERSION_DX9;
        }
        // A remote display that is neither keeps the set from composing (above).
        if ((dwState & DISPLAY_DEVICE_REMOTE) && !fRemoteOutput && !fIndirect)
            m_fRemoteOrMirror = true;

        void *pv = WPF::g_pProcessHeap->Alloc(sizeof(CDisplay));
        pDisplay = pv ? new (pv) CDisplay(this, m_rgpDisplays.GetCount(), &device, openAdapter.AdapterLuid,
                                          openAdapter.hAdapter, openAdapter.VidPnSourceId, driverVersion,
                                          umdInfo.Version)
                      : nullptr;
        if (!pDisplay)
        {
            hr = E_OUTOFMEMORY;
            DoStackCapture(hr, 1445);
            break;
        }
        openAdapter.hAdapter = 0;       // the display closes it now
        pDisplay->m_fRemoteOutput = fRemoteOutput;
        pDisplay->m_fIndirect = fIndirect;

        hr = m_rgpDisplays.Add(pDisplay);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 1449);
            break;
        }
        pDisplay = nullptr;
    }

    if (openAdapter.hAdapter)
    {
        D3DKMT_CLOSEADAPTER close = {};
        close.hAdapter = openAdapter.hAdapter;
        D3DKMTCloseAdapter(&close);
    }
    if (pDisplay)
    {
        pDisplay->~CDisplay();
        WPF::g_pProcessHeap->Free(pDisplay);
    }
    return hr;
}

// 0x7FF4E0F8E7C CDisplaySet::ValidateDeviceName
// The binary ignores cbName: every caller passes the 64 bytes of DISPLAY_DEVICEW::DeviceName.
HRESULT CDisplaySet::ValidateDeviceName(const WCHAR *pszName, size_t cbName)
{
    size_t cchMax = cbName / sizeof(WCHAR);
    size_t cch = 0;
    while (cch < cchMax && pszName[cch])
        cch++;
    if (cch == cchMax)
    {
        DoStackCapture(E_INVALIDARG, 1741);
        return E_INVALIDARG;
    }
    if (cch == 0)
    {
        DoStackCapture(E_INVALIDARG, 1746);
        return E_INVALIDARG;
    }
    return S_OK;
}

// 0x7FF4E0F8040 CDisplaySet::GetMonitorDescription
HRESULT CDisplaySet::GetMonitorDescription(HMONITOR hMonitor, MONITORINFOEXW *pInfo)
{
    HRESULT hr = S_OK;
    pInfo->cbSize = sizeof(*pInfo);
    SetLastError(0);
    if (!GetMonitorInfoW(hMonitor, pInfo))
    {
        hr = InspectLastError();
        if (FAILED(hr))
            DoStackCapture(hr, 1589);
    }
    return hr;
}

// 0x7FF4E0F8298 CDisplaySet::EnumerateMonitors
// Every display must get a monitor.
HRESULT CDisplaySet::EnumerateMonitors()
{
    struct
    {
        HRESULT hr;
        CDisplaySet *pThis;
    } context = { S_OK, this };

    SetLastError(0);
    BOOL fOk = EnumDisplayMonitors(nullptr, nullptr, MonitorEnumProc, reinterpret_cast<LPARAM>(&context));
    HRESULT hr = context.hr;
    if (FAILED(hr))
    {
        DoStackCapture(hr, 1494);
        return hr;
    }
    if (!fOk)
    {
        hr = InspectLastError();
        if (FAILED(hr))
        {
            DoStackCapture(hr, 1499);
            return hr;
        }
    }
    for (int i = static_cast<int>(m_rgpDisplays.GetCount()) - 1; i >= 0; i--)
    {
        if (!m_rgpDisplays[i]->m_hMonitor)
        {
            hr = MILERR_DISPLAYSTATEINVALID;
            DoStackCapture(hr, 1511);
            return hr;
        }
    }
    return hr;
}

// 0x7FF4E0F8324 CDisplaySet::MonitorEnumProc
BOOL CALLBACK CDisplaySet::MonitorEnumProc(HMONITOR hMonitor, HDC hdc, LPRECT prc, LPARAM lParam)
{
    UNREFERENCED_PARAMETER(hdc);

    struct Context
    {
        HRESULT hr;
        CDisplaySet *pThis;
    };
    Context *pContext = reinterpret_cast<Context *>(lParam);

    MONITORINFOEXW info;
    HRESULT hr = GetMonitorDescription(hMonitor, &info);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 1546);
    }
    else
    {
        CDisplay *pDisplay = pContext->pThis->FindDisplayByName(&info);
        if (pDisplay)
        {
            hr = pDisplay->SetMonitorInfo(hMonitor, prc);
            if (FAILED(hr))
                DoStackCapture(hr, 1552);
        }
    }
    pContext->hr = hr;
    return SUCCEEDED(hr);
}

// 0x7FF4E0F83D0 CDisplaySet::FindDisplayByName
CDisplay *CDisplaySet::FindDisplayByName(const MONITORINFOEXW *pInfo)
{
    for (int i = static_cast<int>(m_rgpDisplays.GetCount()) - 1; i >= 0; i--)
    {
        if (wcscmp(pInfo->szDevice, m_rgpDisplays[i]->m_szDeviceName) == 0)
            return m_rgpDisplays[i];
    }
    return nullptr;
}

// 0x7FF4E0F9310 CDisplaySet::FindDisplayByHMonitor
CDisplay *CDisplaySet::FindDisplayByHMonitor(HMONITOR hMonitor, UINT *puIndex)
{
    for (int i = static_cast<int>(m_rgpDisplays.GetCount()) - 1; i >= 0; i--)
    {
        if (m_rgpDisplays[i]->m_hMonitor == hMonitor)
        {
            if (puIndex)
                *puIndex = i;
            return m_rgpDisplays[i];
        }
    }
    return nullptr;
}

// 0x7FF4E0F8094 CDisplaySet::ArrangeDXAdapters
// Sorts the displays into DXGI order and gives each its output. A set that does not match the enumeration means
// the enumeration is out of date.
HRESULT CDisplaySet::ArrangeDXAdapters(const CDXGIEnumeration *pEnumeration)
{
    UINT cOutputs = 0;
    for (UINT iAdapter = 0; iAdapter < pEnumeration->GetAdapterCount(); iAdapter++)
        cOutputs += pEnumeration->GetAdapterNoRef(iAdapter)->GetOutputCount();
    if (cOutputs != m_rgpDisplays.GetCount())
    {
        DoStackCapture(MILERR_DXGI_ENUMERATION_OUT_OF_SYNC, 1786);
        return MILERR_DXGI_ENUMERATION_OUT_OF_SYNC;
    }

    UINT iNext = 0;
    for (UINT iAdapter = 0; iAdapter < pEnumeration->GetAdapterCount(); iAdapter++)
    {
        CDXGIAdapterLimited *pAdapter = pEnumeration->GetAdapterNoRef(iAdapter);
        for (UINT iOutput = 0; iOutput < pAdapter->GetOutputCount(); iOutput++)
        {
            UINT iFound;
            CDisplay *pDisplay = FindDisplayByHMonitor(pAdapter->GetOutputDesc(iOutput).Monitor, &iFound);
            if (!pDisplay)
            {
                DoStackCapture(MILERR_DXGI_ENUMERATION_OUT_OF_SYNC, 1846);
                return MILERR_DXGI_ENUMERATION_OUT_OF_SYNC;
            }
            if (iNext != iFound)
            {
                CDisplay *pOther = m_rgpDisplays[iNext];
                m_rgpDisplays[iNext] = pDisplay;
                pDisplay->m_uIndex = iNext;
                m_rgpDisplays[iFound] = pOther;
                pOther->m_uIndex = iFound;
            }
            LUID luidDisplay = m_rgpDisplays[iNext]->m_luidAdapter;
            const LUID &luidAdapter = pAdapter->GetLuid();
            if (m_rgpDisplays[iNext]->m_fRemoteOutput)
            {
                // The adapter whose output shows the remote display renders it (on Windows 7 and 10240 alike, the
                // console's adapter: ../../docs/rdp-plan.md step 1).
                m_rgpDisplays[iNext]->m_luidAdapter = luidAdapter;
            }
            else if (m_rgpDisplays[iNext]->m_fIndirect)
            {
                // PORT10: so does an indirect display's (../../docs/rdp-plan.md §8.2: the WDDM remote display's
                // output is the console adapter's), with that adapter's driver version (CDXGIAdapterLimited).
                PlatformLog::Write(L"displays: %s is indirect: adapter %08X:%08X renders it (its own %08X:%08X)",
                                   m_rgpDisplays[iNext]->m_szDeviceName, (UINT)luidAdapter.HighPart,
                                   (UINT)luidAdapter.LowPart, (UINT)luidDisplay.HighPart, (UINT)luidDisplay.LowPart);
                m_rgpDisplays[iNext]->m_luidAdapter = luidAdapter;
                m_rgpDisplays[iNext]->m_driverVersion = pAdapter->GetDriverVersion();
            }
            else if (luidDisplay.LowPart != luidAdapter.LowPart || luidDisplay.HighPart != luidAdapter.HighPart)
            {
                DoStackCapture(MILERR_DXGI_ENUMERATION_OUT_OF_SYNC, 1831);
                return MILERR_DXGI_ENUMERATION_OUT_OF_SYNC;
            }
            IDXGIOutput *pOutput = pAdapter->GetOutputNoRef(iOutput);
            pOutput->AddRef();
            pDisplay->m_pOutput = pOutput;
            iNext++;
        }
    }
    return S_OK;
}

// 0x7FF4E0F8224 CDisplaySet::ReadDisplayModes
HRESULT CDisplaySet::ReadDisplayModes(const CDXGIEnumeration *pEnumeration)
{
    HRESULT hr = S_OK;
    UINT cDisplays = m_rgpDisplays.GetCount();
    for (UINT i = 0; i < cDisplays; i++)
    {
        hr = m_rgpDisplays[i]->ReadMode(pEnumeration);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 1882);
            break;
        }
    }
    return hr;
}

// 0x7FF4E0F842C CDisplaySet::ComputeDisplayBounds
void CDisplaySet::ComputeDisplayBounds()
{
    for (UINT i = 0; i < m_rgpDisplays.GetCount(); i++)
        m_rcBounds.Union(m_rgpDisplays[i]->m_rcDisplay);
}

// 0x7FF4E0F8600 CDisplaySet::ReadDefaultDisplaySettings
// ClearType from the system parameters: orientation 1 is RGB, 0 BGR.
HRESULT CDisplaySet::ReadDefaultDisplaySettings()
{
    BOOL fSmoothing = FALSE;
    UINT smoothingType = FE_FONTSMOOTHINGSTANDARD;
    UINT orientation = FE_FONTSMOOTHINGORIENTATIONRGB;
    SystemParametersInfoW(SPI_GETFONTSMOOTHING, 0, &fSmoothing, 0);
    SystemParametersInfoW(SPI_GETFONTSMOOTHINGTYPE, 0, &smoothingType, 0);
    SystemParametersInfoW(SPI_GETFONTSMOOTHINGORIENTATION, 0, &orientation, 0);

    m_defaultSettings.GammaLevel = 1900;
    m_defaultSettings.ClearTypeLevel = 100;
    m_defaultSettings.TextContrastLevel = 1;
    DWORD pixelStructure = orientation == 0 ? 2 : 0;
    if (orientation == FE_FONTSMOOTHINGORIENTATIONRGB)
        pixelStructure = 1;
    m_defaultSettings.PixelStructure = (fSmoothing && smoothingType == FE_FONTSMOOTHINGCLEARTYPE) ? pixelStructure : 0;
    HRESULT hr = CompileSettings(m_defaultSettings);
    if (FAILED(hr))
        DoStackCapture(hr, 1956);
    return hr;
}

// 0x7FF4E0F8488 CDisplaySet::ReadIndividualDisplaySettings
// The defaults, overridden by the display's Avalon.Graphics keys.
HRESULT CDisplaySet::ReadIndividualDisplaySettings()
{
    HRESULT hr = S_OK;
    for (UINT i = 0; i < m_rgpDisplays.GetCount(); i++)
    {
        CDisplay *pDisplay = m_rgpDisplays[i];
        DisplaySettings &settings = pDisplay->m_settings;
        settings.PixelStructure = m_defaultSettings.PixelStructure;
        settings.GammaLevel = m_defaultSettings.GammaLevel;
        settings.ClearTypeLevel = m_defaultSettings.ClearTypeLevel;
        settings.TextContrastLevel = m_defaultSettings.TextContrastLevel;
        if (pDisplay->m_dwStateFlags & DISPLAY_DEVICE_MIRRORING_DRIVER)
        {
            settings.PixelStructure = 0;
        }
        else
        {
            if (pDisplay->m_caps.BitsPerPixel < 16)
            {
                settings.PixelStructure = 0;
                settings.GammaLevel = 1000;
            }
            else
            {
                CDisplayRegKey keyMachine(HKEY_LOCAL_MACHINE, pDisplay->m_szDeviceName);
                keyMachine.ReadDWORD(L"PixelStructure", &settings.PixelStructure);
                keyMachine.ReadDWORD(L"GammaLevel", &settings.GammaLevel);
            }
            CDisplayRegKey keyUser(HKEY_CURRENT_USER, pDisplay->m_szDeviceName);
            keyUser.ReadDWORD(L"ClearTypeLevel", &settings.ClearTypeLevel);
            keyUser.ReadDWORD(L"TextContrastLevel", &settings.TextContrastLevel);
            if (settings.TextContrastLevel > 6)
                settings.TextContrastLevel = 6;
        }
        hr = CompileSettings(settings);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 2083);
            break;
        }
    }
    return hr;
}

// 0x7FF4E0F86CC CDisplaySet::CompileSettings
// The derived fields, and the set's gamma table for the level (shared by the displays that use it).
HRESULT CDisplaySet::CompileSettings(DisplaySettings &settings)
{
    settings.fClearTypeOn = settings.PixelStructure != 0;
    UINT uIndex = settings.GammaLevel <= 1000 ? 0 : (settings.GammaLevel - 1000) / 100;
    if (uIndex > 12)
        uIndex = 12;
    settings.uGammaIndex = uIndex;

    float rExponent = static_cast<float>(static_cast<INT64>(settings.ClearTypeLevel)) * 0.0033333334f;
    settings.gammaExponent = rExponent;
    if (settings.PixelStructure == 2)
        settings.gammaExponent = -rExponent;
    settings.gammaFixed = settings.gammaExponent * 65536.0f;
    settings.fSimpleRamp = settings.PixelStructure == 1 && settings.ClearTypeLevel == 100;

    if (!m_rgpGammaTables[uIndex])
    {
        GammaTable *pTable = static_cast<GammaTable *>(WPF::g_pProcessHeap->Alloc(sizeof(GammaTable)));
        m_rgpGammaTables[uIndex] = pTable;
        if (!pTable)
        {
            DoStackCapture(E_OUTOFMEMORY, 2009);
            return E_OUTOFMEMORY;
        }
        CGammaHandler::CalculateGammaTable(pTable, settings.uGammaIndex);
    }
    settings.pGammaTable = reinterpret_cast<const BYTE *>(m_rgpGammaTables[uIndex]);
    return S_OK;
}

// 0x7FF4E0F93A0 CDisplaySet::FindDispConfigMode
HRESULT CDisplaySet::FindDispConfigMode(LUID luid, UINT uSourceId, DISPLAYCONFIG_SOURCE_MODE **ppMode)
{
    for (UINT i = 0; i < m_cModes; i++)
    {
        DISPLAYCONFIG_MODE_INFO &mode = m_pModes[i];
        if (mode.infoType == DISPLAYCONFIG_MODE_INFO_TYPE_SOURCE && mode.adapterId.LowPart == luid.LowPart &&
            mode.adapterId.HighPart == luid.HighPart && mode.id == uSourceId)
        {
            *ppMode = &mode.sourceMode;
            return S_OK;
        }
    }
    return MILERR_DISPLAYSTATEINVALID;
}

// 0x7FF4E0F9540 CDisplaySet::FindDispConfigPathTarget
// The source's path whose target is available, in use and not forced (bit 1 of targetAvailable, as tested).
HRESULT CDisplaySet::FindDispConfigPathTarget(LUID luid, UINT uSourceId, DISPLAYCONFIG_PATH_TARGET_INFO **ppTarget)
{
    for (UINT i = 0; i < m_cPaths; i++)
    {
        DISPLAYCONFIG_PATH_INFO &path = m_pPaths[i];
        if (path.sourceInfo.adapterId.LowPart == luid.LowPart && path.sourceInfo.adapterId.HighPart == luid.HighPart &&
            path.sourceInfo.id == uSourceId && path.targetInfo.targetAvailable &&
            (path.targetInfo.statusFlags & DISPLAYCONFIG_TARGET_IN_USE) && !(path.targetInfo.targetAvailable & 2))
        {
            *ppTarget = &path.targetInfo;
            return S_OK;
        }
    }
    return MILERR_DISPLAYSTATEINVALID;
}

// 0x7FF4E153FF0 CDisplaySet::InspectLastError
// A desktop switch or an invalid monitor handle is a display change. S_OK never comes back: no last error is one too.
HRESULT CDisplaySet::InspectLastError()
{
    DWORD dwError = GetLastError();
    HRESULT hr;
    if (dwError == ERROR_INVALID_MONITOR_HANDLE || dwError == ERROR_INVALID_PRINTER_NAME)
    {
        DoStackCapture(MILERR_DISPLAYSTATEINVALID, 1690);
        return MILERR_DISPLAYSTATEINVALID;
    }
    hr = HRESULT_FROM_WIN32(dwError);
    if (SUCCEEDED(hr))
    {
        DoStackCapture(MILERR_DISPLAYSTATEINVALID, 1705);
        return MILERR_DISPLAYSTATEINVALID;
    }
    return hr;
}
