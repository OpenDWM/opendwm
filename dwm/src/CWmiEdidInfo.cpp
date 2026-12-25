#include "CWmiEdidInfo.h"

#include <math.h>
#include <string.h>

#include "CDwmAppHost.h"
#include "CWmiInstance.h"
#include "DwmImports.h"
#include "Globals.h"
#include "Instrumentation.h"

// The original calls msvcrt's, and the import stays.
#pragma function(sqrt)

namespace
{
    const DWORD c_cchDeviceId = 200;
    const DWORD c_dwSqmEdidInfo = 0xD03;

    // A monitor's StateFlags: DISPLAY_DEVICE_ACTIVE and DISPLAY_DEVICE_ATTACHED, which the SDK does not name for a monitor.
    const DWORD c_dwMonitorInUse = 3;

    const WCHAR c_szDefaultMonitor[] = L"\\\\?\\DISPLAY#Default_Monitor#";

    const GUID c_guidListedSourceModes = {0x6DC76655, 0x063C, 0x4524, {0xA8, 0x62, 0xB8, 0x41, 0x0C, 0x26, 0x28, 0x1B}};
    const GUID c_guidBasicDisplayParams = {0x9831B7E6, 0x09AC, 0x491F, {0x8D, 0x07, 0x3C, 0x3D, 0x64, 0x9D, 0x82, 0x40}};

    // WmiMonitorBasicDisplayParams, 11 bytes is what GetCore must find.
    struct WMI_BASIC_DISPLAY_PARAMS
    {
        BYTE bVideoInputType;           // +0x00
        BYTE bMaxHorizontalImageSize;   // +0x01 cm
        BYTE bMaxVerticalImageSize;     // +0x02 cm
        BYTE rgbRest[8];
    };
    static_assert(sizeof(WMI_BASIC_DISPLAY_PARAMS) == 11, "WMI_BASIC_DISPLAY_PARAMS layout");

    // VideoModeDescriptor of WmiMonitorListedSupportedSourceModes.
    struct WMI_VIDEO_MODE
    {
        BYTE rgbFirst[0x14];
        WORD wHorizontalActivePixels;   // +0x14
        WORD wVerticalActivePixels;     // +0x16
        BYTE rgbRest[0x20];
    };
    static_assert(sizeof(WMI_VIDEO_MODE) == 0x38, "WMI_VIDEO_MODE layout");

    // WmiMonitorListedSupportedSourceModes. 60 bytes is what GetCore must find: room for one mode, whatever iPreferred is.
    #pragma pack(push, 2)
    struct WMI_SOURCE_MODES
    {
        WORD cModes;                    // +0x00
        WORD iPreferred;                // +0x02
        WMI_VIDEO_MODE rgModes[1];      // +0x04
    };
    #pragma pack(pop)
    static_assert(sizeof(WMI_SOURCE_MODES) == 60, "WMI_SOURCE_MODES layout");
}

// 0x100002EB8 CWmiEdidInfo::RecordEdidInfo
HRESULT CWmiEdidInfo::RecordEdidInfo(WCHAR *pszDevice, DWORD dwWidth, DWORD dwHeight, DWORD dwLogPixels)
{
    static const LONG s_rgExpected[] = {(LONG)0x80070005, (LONG)0x80071068, (LONG)0x80071069, (LONG)0x8007106F};    // 0x10001B2A8

    WCHAR szPnPId[c_cchDeviceId] = {};

    DISPLAY_DEVICEW device;
    device.cb = sizeof(device);
    if (!EnumDisplayDevicesW(pszDevice, 0, &device, EDD_GET_DEVICE_INTERFACE_NAME))
        return S_OK;

    CMonitorDescription monitor;
    HRESULT hr = StringCchCopyW(monitor.szInstanceName, ARRAYSIZE(monitor.szInstanceName), L"");
    if (FAILED(hr))
    {
        MilInstrumentationCheckHR(5, s_rgExpected, ARRAYSIZE(s_rgExpected), hr, 0x13F);
    }
    else if ((device.StateFlags & c_dwMonitorInUse) == c_dwMonitorInUse)
    {
        // A monitor with no id, or the default monitor, has no EDID. It still gets a record, of zeros. The limit is 200 as
        // for every id here, although DeviceID has 128: a full one runs on into DeviceKey, which is in the structure.
        SIZE_T cchDeviceId;
        bool fHasEdid = StringLengthWithin(device.DeviceID, c_cchDeviceId, &cchDeviceId) && cchDeviceId &&
                        _wcsnicmp(device.DeviceID, c_szDefaultMonitor, ARRAYSIZE(c_szDefaultMonitor) - 1) != 0;

        UINT uLine = 0;
        if (fHasEdid)
        {
            if (FAILED(hr = GetWmiInstanceId(device.DeviceID, monitor.szInstanceName, c_cchDeviceId)))
                uLine = 0x16B;
            else if (FAILED(hr = GetEdidModes(&monitor)))
                uLine = 0x16E;
            else if (FAILED(hr = GetEdidBasicDisplayParams(&monitor)))
                uLine = 0x171;
            else if (FAILED(hr = GetPnPId(device.DeviceID, szPnPId, c_cchDeviceId)))
                uLine = 0x178;
        }

        if (uLine)
        {
            MilInstrumentationCheckHR(5, s_rgExpected, ARRAYSIZE(s_rgExpected), hr, uLine);
        }
        else
        {
            SQM_STREAM_ENTRY_EX rgEntries[10] = {};
            for (SQM_STREAM_ENTRY_EX &entry : rgEntries)
            {
                entry.cbEntry = sizeof(entry);
                entry.dwType = 1;
            }

            if (fHasEdid)
            {
                rgEntries[0].dwValue = monitor.dwActiveWidth;
                rgEntries[1].dwValue = monitor.dwActiveHeight;
                rgEntries[4].dwValue = CalculateDPI(monitor.dwImageWidthCm * 100.0 / 254.0, monitor.dwImageHeightCm * 100.0 / 254.0,
                                                    monitor.dwActiveWidth, monitor.dwActiveHeight);
                rgEntries[6].dwValue = monitor.dwImageHeightCm;
                rgEntries[7].dwValue = monitor.dwImageWidthCm;
            }

            rgEntries[2].dwValue = dwWidth;
            rgEntries[3].dwValue = dwHeight;
            rgEntries[5].dwValue = dwLogPixels;
            rgEntries[8].dwType = 2;
            rgEntries[8].pszValue = szPnPId[0] ? szPnPId : L"(null)";
            rgEntries[9].dwValue = CDwmAppHost::s_fProcessingModeChange ? 1 : 0;
            WinSqmAddToStreamEx(nullptr, c_dwSqmEdidInfo, ARRAYSIZE(rgEntries), rgEntries, 0);
        }
    }

    return IsHRInList(hr, s_rgExpected, ARRAYSIZE(s_rgExpected)) ? S_OK : hr;
}

// 0x100007000 CWmiEdidInfo::GetEdidBasicDisplayParams
HRESULT CWmiEdidInfo::GetEdidBasicDisplayParams(CMonitorDescription *pMonitor)
{
    static const LONG s_rgExpected[] = {(LONG)0x80070005, (LONG)0x80071068, (LONG)0x80071069, (LONG)0x8007106F};    // 0x10001B288

    CWmiInstance instance;
    WMI_BASIC_DISPLAY_PARAMS *pParams = nullptr;
    HRESULT hr = instance.Open(pMonitor->szInstanceName, c_guidBasicDisplayParams);
    if (FAILED(hr))
    {
        MilInstrumentationCheckHR(5, s_rgExpected, ARRAYSIZE(s_rgExpected), hr, 0xDA);
        return hr;
    }

    hr = instance.Get(&pParams);
    if (FAILED(hr))
    {
        MilInstrumentationCheckHR(5, s_rgExpected, ARRAYSIZE(s_rgExpected), hr, 0xDB);
        return hr;
    }

    pMonitor->dwImageWidthCm = pParams->bMaxHorizontalImageSize;
    pMonitor->dwImageHeightCm = pParams->bMaxVerticalImageSize;
    return hr;
}

// 0x100007198 CWmiEdidInfo::GetWmiInstanceId
// \\?\DISPLAY#DELA06F#5&1a2b&0&UID256#{e6f07b5f-...} gives DISPLAY\DELA06F\5&1A2B&0&UID256_0. An id with no backslash or
// no # gives S_OK and leaves the output as it is. cchInstanceId is built in as 200 in the original.
HRESULT CWmiEdidInfo::GetWmiInstanceId(const WCHAR *pszDeviceId, WCHAR *pszInstanceId, DWORD cchInstanceId)
{
    WCHAR szDeviceId[c_cchDeviceId] = {};
    WCHAR szPath[c_cchDeviceId] = {};

    HRESULT hr = StringCchCopyW(szDeviceId, ARRAYSIZE(szDeviceId), pszDeviceId);
    if (FAILED(hr))
    {
        MilInstrumentationCheckHR(5, nullptr, 0, hr, 0x51);
        return hr;
    }

    const WCHAR *pszSlash = wcsrchr(szDeviceId, L'\\');
    if (!pszSlash)
        return hr;

    hr = StringCchCopyW(szPath, ARRAYSIZE(szPath), pszSlash + 1);
    if (FAILED(hr))
    {
        MilInstrumentationCheckHR(5, nullptr, 0, hr, 0x58);
        return hr;
    }

    const WCHAR *pszHash = wcsrchr(szPath, L'#');
    if (!pszHash)
        return hr;

    if (wcsncpy_s(pszInstanceId, cchInstanceId, szPath, static_cast<DWORD>(wcslen(szPath) - wcslen(pszHash))) != 0)
    {
        MilInstrumentationCheckHR(5, nullptr, 0, E_FAIL, 0x7C);
        return E_FAIL;
    }

    while (WCHAR *pszNext = wcschr(pszInstanceId, L'#'))
        *pszNext = L'\\';

    hr = StringCchCatW(pszInstanceId, cchInstanceId, L"_0");
    if (FAILED(hr))
    {
        MilInstrumentationCheckHR(5, nullptr, 0, hr, 0x75);
        return hr;
    }

    _wcsupr_s(pszInstanceId, cchInstanceId);
    return hr;
}

// 0x1000073B0 CWmiEdidInfo::CalculateDPI
// The sum of the squares wraps at 32 bits, and its conversion is from 64 bits, so it is never negative.
DWORD CWmiEdidInfo::CalculateDPI(double dWidthInches, double dHeightInches, DWORD dwWidth, DWORD dwHeight)
{
    double dDiagonalInches = sqrt(dWidthInches * dWidthInches + dHeightInches * dHeightInches);
    if (dDiagonalInches == 0.0)
        return 0;

    DWORD dwSquares = dwHeight * dwHeight + dwWidth * dwWidth;
    return static_cast<DWORD>(static_cast<LONGLONG>(sqrt(static_cast<double>(static_cast<LONGLONG>(dwSquares))) / dDiagonalInches));
}

// 0x100007428 CWmiEdidInfo::GetEdidModes
HRESULT CWmiEdidInfo::GetEdidModes(CMonitorDescription *pMonitor)
{
    static const LONG s_rgExpected[] = {(LONG)0x80070005, (LONG)0x80071068, (LONG)0x80071069, (LONG)0x8007106F};    // 0x10001B298

    CWmiInstance instance;
    WMI_SOURCE_MODES *pModes = nullptr;
    HRESULT hr = instance.Open(pMonitor->szInstanceName, c_guidListedSourceModes);
    if (FAILED(hr))
    {
        MilInstrumentationCheckHR(5, s_rgExpected, ARRAYSIZE(s_rgExpected), hr, 0x102);
        return hr;
    }

    hr = instance.Get(&pModes);
    if (FAILED(hr))
    {
        MilInstrumentationCheckHR(5, s_rgExpected, ARRAYSIZE(s_rgExpected), hr, 0x103);
        return hr;
    }

    if (pModes->iPreferred >= pModes->cModes)
    {
        pMonitor->dwActiveWidth = 0;
        pMonitor->dwActiveHeight = 0;
        return hr;
    }

    WMI_VIDEO_MODE mode;
    memcpy(&mode, &pModes->rgModes[pModes->iPreferred], sizeof(mode));
    pMonitor->dwActiveHeight = mode.wVerticalActivePixels;
    pMonitor->dwActiveWidth = mode.wHorizontalActivePixels;
    return hr;
}

// 0x1000076B0 CWmiEdidInfo::GetPnPId
// The seven characters after \\?\DISPLAY#. cchPnPId is built in as 200 in the original.
HRESULT CWmiEdidInfo::GetPnPId(const WCHAR *pszDeviceId, WCHAR *pszPnPId, DWORD cchPnPId)
{
    const SIZE_T c_cchPrefix = 12;

    WCHAR szDeviceId[c_cchDeviceId] = {};
    HRESULT hr = StringCchCopyW(szDeviceId, ARRAYSIZE(szDeviceId), pszDeviceId);
    if (FAILED(hr))
    {
        MilInstrumentationCheckHR(5, nullptr, 0, hr, 0xA4);
        return hr;
    }

    SIZE_T cch;
    UINT uLine = 0;
    if (!StringLengthWithin(szDeviceId, ARRAYSIZE(szDeviceId), &cch) || cch < 20)
        uLine = 0xAE;
    else if (wcsncpy_s(pszPnPId, cchPnPId, szDeviceId + c_cchPrefix, 7) != 0)
        uLine = 0xB7;

    if (uLine)
    {
        hr = E_FAIL;
        MilInstrumentationCheckHR(5, nullptr, 0, hr, uLine);
    }
    return hr;
}
