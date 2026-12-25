#pragma once

// docs/CWmiEdidInfo.md: what SQM is told about the primary monitor. Only reached when the user opted in.

#include <windows.h>

// What RecordEdidInfo collects. A class in the original, with no methods left.
struct CMonitorDescription
{
    WCHAR szInstanceName[200];  // +0x000 the WMI instance, from GetWmiInstanceId
    DWORD dwImageWidthCm;       // +0x190 MaxHorizontalImageSize
    DWORD dwImageHeightCm;      // +0x194 MaxVerticalImageSize
    DWORD dwActiveWidth;        // +0x198 the preferred mode's HorizontalActivePixels
    DWORD dwActiveHeight;       // +0x19C the preferred mode's VerticalActivePixels
};
static_assert(sizeof(CMonitorDescription) == 0x1A0, "CMonitorDescription layout");

class CWmiEdidInfo
{
public:
    HRESULT RecordEdidInfo(WCHAR *pszDevice, DWORD dwWidth, DWORD dwHeight, DWORD dwLogPixels);

    // Private in the original. Public for the tests: access is part of an MSVC name.
    HRESULT GetWmiInstanceId(const WCHAR *pszDeviceId, WCHAR *pszInstanceId, DWORD cchInstanceId);
    HRESULT GetEdidModes(CMonitorDescription *pMonitor);
    HRESULT GetEdidBasicDisplayParams(CMonitorDescription *pMonitor);
    HRESULT GetPnPId(const WCHAR *pszDeviceId, WCHAR *pszPnPId, DWORD cchPnPId);
    DWORD CalculateDPI(double dWidthInches, double dHeightInches, DWORD dwWidth, DWORD dwHeight);
};
