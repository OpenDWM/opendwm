// docs/CCommonRegistryData.md

#include "CCommonRegistryData.h"
#include "Registry.h"

BOOL CCommonRegistryData::m_fUseD3D10DebugLayer;
BOOL CCommonRegistryData::m_fForce10Level9;
BOOL CCommonRegistryData::m_fForce10OnWDDM1_0;
float CCommonRegistryData::m_flBlurSigma = 3.0f;

// 0x7FF4E1060E4 CCommonRegistryData::InitializeFromRegistry
// Each value replaces the current one only when it is a REG_DWORD. Always S_OK.
HRESULT CCommonRegistryData::InitializeFromRegistry()
{
    HKEY hKey = nullptr;
    if (SUCCEEDED(GetAvalonRegistrySettingsKey(&hKey, TRUE)))
    {
        DWORD value = 0;
        if (RegReadDWORD(hKey, L"UseD3DDebugLayer", &value))
            m_fUseD3D10DebugLayer = value;
        value = 0;
        if (RegReadDWORD(hKey, L"Force10Level9", &value))
            m_fForce10Level9 = value;
        value = 0;
        if (RegReadDWORD(hKey, L"Force10OnWDDM1_0", &value))
            m_fForce10OnWDDM1_0 = value;
    }
    if (hKey)
        RegCloseKey(hKey);
    return S_OK;
}
