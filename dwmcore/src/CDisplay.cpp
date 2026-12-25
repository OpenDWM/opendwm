// docs/CDisplay.md

#include "CDisplay.h"
#include "CD3DDeviceTable.h"
#include "CDirect3DCaps.h"
#include "CDisplayRegKey.h"
#include "CDisplaySet.h"
#include "CDXGIAdapterLimited.h"
#include "CDXGIEnumeration.h"
#include "GraphicsAccelerationTier.h"
#include "Instrumentation.h"
#include "RemoteOutput.h"
#include <winternl.h>
#include <d3dkmthk.h>

// 0x7FF4E0F8F58 CDisplay::CDisplay
CDisplay::CDisplay(const CDisplaySet *pDisplaySet, UINT uIndex, const DISPLAY_DEVICEW *pDevice, LUID luidAdapter,
                   UINT hAdapter, UINT uVidPnSourceId, UINT driverVersion, UINT umdVersion)
{
    m_pDisplaySet = pDisplaySet;
    m_uIndex = uIndex;
    m_dwStateFlags = pDevice->StateFlags;
    memcpy(m_szDeviceName, pDevice->DeviceName, sizeof(m_szDeviceName));
    m_hMonitor = nullptr;
    m_pOutput = nullptr;
    m_cbVideoMemory = 0;
    m_fRemoteOutput = 0;
    m_fIndirect = 0;
    m_szInstalledDisplayDrivers[0] = 0;
    m_uVendorId = 0;
    m_uDeviceId = 0;
    m_mode.Width = 0;
    m_mode.Height = 0;
    m_mode.RefreshRate.Numerator = 0;
    m_mode.RefreshRate.Denominator = 1;
    m_mode.Format = DXGI_FORMAT_UNKNOWN;
    m_mode.ScanlineOrdering = DXGI_MODE_SCANLINE_ORDER_UNSPECIFIED;
    m_mode.Scaling = DXGI_MODE_SCALING_UNSPECIFIED;
    m_rotation = 0;

    // DeviceKey is "\Registry\Machine\System\...": the key is under HKLM, past the 18 characters of the prefix.
    size_t cch = 0;
    while (cch < ARRAYSIZE(pDevice->DeviceKey) && pDevice->DeviceKey[cch])
        cch++;
    if (cch < ARRAYSIZE(pDevice->DeviceKey) && cch > 18)
    {
        CDisplayRegKey key(pDevice->DeviceKey + 18);
        key.ReadDWORD(L"HardwareInformation.MemorySize", &m_cbVideoMemory);
        if (!key.ReadString(L"InstalledDisplayDrivers", sizeof(m_szInstalledDisplayDrivers),
                            m_szInstalledDisplayDrivers))
        {
            m_szInstalledDisplayDrivers[0] = 0;
        }
    }

    m_caps = CDisplaySet::sc_NoAccelerationCaps;
    m_luidAdapter = luidAdapter;
    m_luidSource = luidAdapter;
    m_featureLevel = 0;
    m_hAdapter = hAdapter;
    m_uVidPnSourceId = uVidPnSourceId;
    m_driverVersion = driverVersion;
    m_umdVersion = umdVersion;
}

// 0x7FF4E0F8888 CDisplay::~CDisplay
CDisplay::~CDisplay()
{
    if (m_hAdapter)
    {
        D3DKMT_CLOSEADAPTER close = {};
        close.hAdapter = m_hAdapter;
        D3DKMTCloseAdapter(&close);
    }
    if (m_pOutput)
        m_pOutput->Release();
}

// 0x7FF4E0F934C CDisplay::SetMonitorInfo
HRESULT CDisplay::SetMonitorInfo(HMONITOR hMonitor, const RECT *prc)
{
    if (m_hMonitor)
    {
        DoStackCapture(MILERR_DISPLAYSTATEINVALID, 2556);
        return MILERR_DISPLAYSTATEINVALID;
    }
    m_hMonitor = hMonitor;
    m_rcDisplay.left = prc->left;
    m_rcDisplay.top = prc->top;
    m_rcDisplay.right = prc->right;
    m_rcDisplay.bottom = prc->bottom;
    return S_OK;
}

// 0x7FF4E0F9408 CDisplay::ReadMode
// Nothing to read when the set has a mirror, remote or non-WDDM display (the set has no composition then). The
// session's remote display, which OpenDWM composes, has a mode of its own (ReadRemoteMode).
HRESULT CDisplay::ReadMode(const CDXGIEnumeration *pEnumeration)
{
    UNREFERENCED_PARAMETER(pEnumeration);

    if (m_fRemoteOutput)
        return ReadRemoteMode();

    CDisplaySet *pSet = const_cast<CDisplaySet *>(m_pDisplaySet);
    if (pSet->HasRemoteOrMirrorDisplay() || pSet->HasNonWddmDisplay())
        return S_OK;

    // PORT10: by the source's adapter, which for an indirect display is not the adapter that renders it (m_luidSource).
    DISPLAYCONFIG_SOURCE_MODE *pMode;
    DISPLAYCONFIG_PATH_TARGET_INFO *pTarget;
    HRESULT hr = pSet->FindDispConfigMode(m_luidSource, m_uVidPnSourceId, &pMode);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 2623);
        return hr;
    }
    hr = pSet->FindDispConfigPathTarget(m_luidSource, m_uVidPnSourceId, &pTarget);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 2627);
        return hr;
    }

    if (pTarget->rotation == DISPLAYCONFIG_ROTATION_ROTATE90 || pTarget->rotation == DISPLAYCONFIG_ROTATION_ROTATE270)
    {
        m_mode.Width = pMode->height;
        m_mode.Height = pMode->width;
    }
    else
    {
        m_mode.Width = pMode->width;
        m_mode.Height = pMode->height;
    }
    m_mode.RefreshRate.Numerator = pTarget->refreshRate.Numerator;
    m_mode.RefreshRate.Denominator = pTarget->refreshRate.Denominator;

    // The bit depth is the last field of the caps.
    switch (pMode->pixelFormat)
    {
    case DISPLAYCONFIG_PIXELFORMAT_8BPP:
        m_caps.BitsPerPixel = 8;
        break;
    case DISPLAYCONFIG_PIXELFORMAT_16BPP:
        m_caps.BitsPerPixel = 16;
        break;
    case DISPLAYCONFIG_PIXELFORMAT_24BPP:
        m_caps.BitsPerPixel = 24;
        break;
    case DISPLAYCONFIG_PIXELFORMAT_32BPP:
        m_caps.BitsPerPixel = 32;
        break;
    case DISPLAYCONFIG_PIXELFORMAT_NONGDI:
        m_caps.BitsPerPixel = 0;
        break;
    default:
        break;
    }

    if (m_caps.BitsPerPixel < 32)
    {
        m_mode.Format = DXGI_FORMAT_UNKNOWN;
        DoStackCapture(MILERR_DISPLAYSTATEINVALID, 2694);
        return MILERR_DISPLAYSTATEINVALID;
    }
    m_mode.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    m_rotation = pTarget->rotation;
    m_mode.ScanlineOrdering = static_cast<DXGI_MODE_SCANLINE_ORDER>(pTarget->scanLineOrdering);
    m_mode.Scaling = DXGI_MODE_SCALING_UNSPECIFIED;
    return hr;
}

// OpenDWM's (10240 dwmcore: CDisplaySet::EnumerateOutputs 0x180076A00 loads rdsdwmdr for an indirect output and keeps
// DwmIndirectOutput for its mode)
// The remote display's mode: what rdsdwmdr says of its output (60 Hz, BGRA, progressive), the size and depth GDI has
// for the device, no rotation. Below 32 bpp there is no composition, as for a console display.
HRESULT CDisplay::ReadRemoteMode()
{
    DXGI_MODE_DESC mode = {};
    HRESULT hr = RemoteOutput::GetOutputMode(m_szDeviceName, &mode);
    if (FAILED(hr))
    {
        DoStackCapture(hr, __LINE__);
        return MILERR_DISPLAYSTATEINVALID;
    }
    DEVMODEW devmode = {};
    devmode.dmSize = sizeof(devmode);
    if (!EnumDisplaySettingsW(m_szDeviceName, ENUM_CURRENT_SETTINGS, &devmode))
    {
        DoStackCapture(MILERR_DISPLAYSTATEINVALID, __LINE__);
        return MILERR_DISPLAYSTATEINVALID;
    }

    m_mode = mode;
    m_mode.Width = devmode.dmPelsWidth;
    m_mode.Height = devmode.dmPelsHeight;
    m_caps.BitsPerPixel = devmode.dmBitsPerPel;
    m_rotation = DISPLAYCONFIG_ROTATION_IDENTITY;
    if (m_caps.BitsPerPixel < 32)
    {
        m_mode.Format = DXGI_FORMAT_UNKNOWN;
        DoStackCapture(MILERR_DISPLAYSTATEINVALID, __LINE__);
        return MILERR_DISPLAYSTATEINVALID;
    }
    return S_OK;
}

// 0x7FF4E0F9638 CDisplay::MatchPnPId
HRESULT CDisplay::MatchPnPId(const CDXGIEnumeration *pEnumeration)
{
    CDXGIAdapterLimited *pAdapter = nullptr;
    HRESULT hr = pEnumeration->GetAdapterNoRefFromLuid(m_luidAdapter, &pAdapter);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 2909);
        return hr;
    }
    m_uVendorId = pAdapter->GetDesc().VendorId;
    m_uDeviceId = pAdapter->GetDesc().DeviceId;
    return hr;
}

// 0x7FF4E0F89F4 CDisplay::ReadGraphicsAccelerationCaps
// The caps stay "none" (bit depth apart) without an adapter or a device on it.
void CDisplay::ReadGraphicsAccelerationCaps(const CDXGIEnumeration *pEnumeration)
{
    CDXGIAdapterLimited *pAdapter = nullptr;
    CDirect3DCaps caps;
    m_caps.fWindowCompatibleMode = 1;
    m_caps.fReserved1C = 1;
    if (SUCCEEDED(pEnumeration->GetAdapterNoRefFromLuid(m_luidAdapter, &pAdapter)) &&
        SUCCEEDED(CD3DDeviceTable::GetD3DDeviceTable()->GetDeviceCapsForAdapter(pAdapter, &caps)))
    {
        m_caps.MaxTextureWidth = caps.m_uMaxTextureWidth;
        m_caps.MaxTextureHeight = caps.m_uMaxTextureHeight;
        m_caps.fHasWDDMSupport = 1;
        m_caps.PixelShaderVersion = caps.m_uPixelShaderVersion;
        m_caps.VertexShaderVersion = caps.m_uVertexShaderVersion;
        m_caps.TierValue = GraphicsAccelerationTier::GetTier(m_cbVideoMemory, caps);
        m_featureLevel = caps.m_featureLevel;
    }
}

// 0x7FF4E0F96B0 CDisplay::IsEquivalentTo
// Shader versions compare only as "at least 2". The rest of the text settings, the driver versions and the adapter
// handle do not count.
bool CDisplay::IsEquivalentTo(const CDisplay *pOther) const
{
    if (m_uIndex != pOther->m_uIndex || m_luidAdapter.LowPart != pOther->m_luidAdapter.LowPart ||
        m_luidAdapter.HighPart != pOther->m_luidAdapter.HighPart || m_hMonitor != pOther->m_hMonitor ||
        !m_rcDisplay.IsEquivalentTo(pOther->m_rcDisplay))
    {
        return false;
    }
    return wcscmp(m_szDeviceName, pOther->m_szDeviceName) == 0 && m_dwStateFlags == pOther->m_dwStateFlags &&
           m_settings.PixelStructure == pOther->m_settings.PixelStructure &&
           m_settings.GammaLevel == pOther->m_settings.GammaLevel &&
           m_settings.ClearTypeLevel == pOther->m_settings.ClearTypeLevel &&
           m_settings.TextContrastLevel == pOther->m_settings.TextContrastLevel &&
           m_cbVideoMemory == pOther->m_cbVideoMemory && m_uVendorId == pOther->m_uVendorId &&
           m_uDeviceId == pOther->m_uDeviceId && memcmp(&m_mode, &pOther->m_mode, sizeof(m_mode)) == 0 &&
           m_rotation == pOther->m_rotation && m_caps.TierValue == pOther->m_caps.TierValue &&
           m_caps.fHasWDDMSupport == pOther->m_caps.fHasWDDMSupport &&
           (m_caps.PixelShaderVersion >= 2) == (pOther->m_caps.PixelShaderVersion >= 2) &&
           (m_caps.VertexShaderVersion >= 2) == (pOther->m_caps.VertexShaderVersion >= 2) &&
           m_caps.MaxTextureWidth == pOther->m_caps.MaxTextureWidth &&
           m_caps.MaxTextureHeight == pOther->m_caps.MaxTextureHeight &&
           m_caps.fWindowCompatibleMode == pOther->m_caps.fWindowCompatibleMode &&
           m_caps.fReserved1C == pOther->m_caps.fReserved1C && m_caps.BitsPerPixel == pOther->m_caps.BitsPerPixel;
}

// 0x7FF4E153FAC CalcRenderTargetFormat
void CalcRenderTargetFormat(DXGI_FORMAT fmtDisplay, DWORD dwFlags, DXGI_FORMAT *pFormat)
{
    if (dwFlags & 0x20)
        *pFormat = DXGI_FORMAT_R16G16B16A16_FLOAT;
    else if (fmtDisplay != DXGI_FORMAT_R10G10B10A2_UNORM || (dwFlags & 0x40) || !(dwFlags & 0x80))
        *pFormat = DXGI_FORMAT_R8G8B8A8_UNORM;
    else
        *pFormat = DXGI_FORMAT_R10G10B10A2_UNORM;
}

// 0x7FF4E0FC4B8 CDisplay::CalcSwapChainParameters
// Flag 0x10: an exclusive output in the display's mode, its sides swapped for 0x10000000. Otherwise a 1x1 windowed
// chain (the window sizes it later).
void CDisplay::CalcSwapChainParameters(DWORD dwFlags, HWND hwnd, DXGI_SWAP_CHAIN_DESC *pDesc, UINT *puSyncInterval) const
{
    pDesc->BufferDesc.RefreshRate.Numerator = 0;
    pDesc->BufferDesc.RefreshRate.Denominator = 0;
    pDesc->BufferDesc.ScanlineOrdering = m_mode.ScanlineOrdering;
    pDesc->BufferDesc.Scaling = m_mode.Scaling;
    pDesc->OutputWindow = hwnd;
    if (dwFlags & 0x10)
    {
        pDesc->Windowed = FALSE;
        if (dwFlags & 0x10000000)
        {
            pDesc->BufferDesc.Width = m_mode.Height;
            pDesc->BufferDesc.Height = m_mode.Width;
        }
        else
        {
            pDesc->BufferDesc.Width = m_mode.Width;
            pDesc->BufferDesc.Height = m_mode.Height;
        }
        pDesc->BufferDesc.RefreshRate = m_mode.RefreshRate;
        pDesc->BufferDesc.Format = m_mode.Format;
    }
    else
    {
        pDesc->Windowed = TRUE;
        pDesc->BufferDesc.Width = 1;
        pDesc->BufferDesc.Height = 1;
        CalcRenderTargetFormat(m_mode.Format, dwFlags, &pDesc->BufferDesc.Format);
        pDesc->BufferDesc.RefreshRate.Numerator = 0;
        pDesc->BufferDesc.RefreshRate.Denominator = 1;
    }
    pDesc->SampleDesc.Quality = 0;
    pDesc->SampleDesc.Count = 1;
    if (dwFlags & 0x400)
    {
        pDesc->BufferCount = 2;
        pDesc->SwapEffect = DXGI_SWAP_EFFECT_SEQUENTIAL;
    }
    else
    {
        pDesc->BufferCount = 1;
        pDesc->SwapEffect = (dwFlags & 8) ? DXGI_SWAP_EFFECT_SEQUENTIAL : DXGI_SWAP_EFFECT_DISCARD;
    }
    pDesc->Flags = 0;
    pDesc->BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT | DXGI_USAGE_BACK_BUFFER;
    if (m_featureLevel >= D3D10_FEATURE_LEVEL_10_0)
        pDesc->BufferUsage |= DXGI_USAGE_SHADER_INPUT;
    if (dwFlags & 0x800)
        pDesc->Flags = DXGI_SWAP_CHAIN_FLAG_NONPREROTATED;
    *puSyncInterval = (dwFlags & 4) ? 0 : 1;
}
