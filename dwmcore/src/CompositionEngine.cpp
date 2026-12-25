// Globals.md 2.3: the composition engine and the scheduler's helpers.

#include "CompositionEngine.h"
#include "CPartitionManager.h"
#include "CDisplayManager.h"
#include "Startup.h"
#include "Instrumentation.h"
#include "platform/KernelFrame.h"
#include <strsafe.h>
#include <setupapi.h>
#include <wchar.h>
#include <stdlib.h>

LONG g_cRefInitialization;      // 0x7FF4E1890D0

// 0x7FF4E10013C EnsurePartitionManager
// The first caller creates the manager (MilCompositionEngine_InitializePartitionManager).
HRESULT EnsurePartitionManager(int priority, void *hDxEvent, MilScheduleType::Enum scheduleType)
{
    HRESULT hr = S_OK;
    g_csCompositionEngine.Enter();
    if (!g_cRefInitialization++)
    {
        hr = CPartitionManager::Create(priority, hDxEvent, scheduleType, &g_pPartitionManager);
        if (FAILED(hr))
            DoStackCapture(hr, 124);
        else
            g_DisplayManager.IncrementUseRef();
    }
    g_csCompositionEngine.Leave();
    return hr;
}

// 0x7FF4E119D58 ReleasePartitionManager
// The last caller stops the worker and deletes the manager.
void ReleasePartitionManager()
{
    g_csCompositionEngine.Enter();
    if (!--g_cRefInitialization && g_pPartitionManager)
    {
        g_pPartitionManager->Shutdown();
        // PORT10: the kernel's DirectComposition connection ends with the engine, as 10240's (platform/KernelFrame.h):
        // after Shutdown, whose worker no longer runs frames, and before the delete, because the decoder may hold the
        // desktop composition's last reference, and its destructor reaches the manager. Nothing on Windows 7.
        KernelFrame::Stop();
        delete g_pPartitionManager;
        g_pPartitionManager = nullptr;
    }
    g_csCompositionEngine.Leave();
}

// 0x7FF4E101950 UpdateSchedulerSettings
HRESULT UpdateSchedulerSettings(int priority, MilScheduleType::Enum scheduleType)
{
    g_csCompositionEngine.Enter();
    HRESULT hr = TraceHR(g_pPartitionManager->UpdateSchedulerSettings(priority, scheduleType), 203);
    g_csCompositionEngine.Leave();
    return hr;
}

// 0x7FF4E0FB360 GetCompositionEngineFeedbackReader
HRESULT GetCompositionEngineFeedbackReader(CMrowReader<_DWM_TIMING_INFO_EX> **ppReader)
{
    g_csCompositionEngine.Enter();
    HRESULT hr = TraceHR(g_pPartitionManager->GetFeedbackReader(ppReader), 224);
    g_csCompositionEngine.Leave();
    return hr;
}

// 0x7FF4E112AC8 GetCompositionEngineComposedEventId
HRESULT GetCompositionEngineComposedEventId(UINT *pId)
{
    g_csCompositionEngine.Enter();
    HRESULT hr = TraceHR(g_pPartitionManager->GetComposedEventId(pId), 243);
    g_csCompositionEngine.Leave();
    return hr;
}

// 0x7FF4E1170DC OpenComposedEvent
// The binary's only caller passes EVENT_MODIFY_STATE (the access is a constant there).
HRESULT OpenComposedEvent(UINT compositionId, DWORD access, HANDLE *phEvent)
{
    WCHAR szName[26];
    if (SUCCEEDED(StringCchPrintfW(szName, ARRAYSIZE(szName), L"%s%x", L"DwmComposedEvent_", compositionId)))
    {
        *phEvent = OpenEventW(access, FALSE, szName);
        if (!*phEvent)
            return TraceHR(DWM_E_COMPOSITIONDISABLED, 52);
    }
    return S_OK;
}

// ---------------------------------------------------------------------------------------------------------------------
// The chipset of the first PCI device (the MilShipAssert of a QPC that keeps going backwards reports it).

// GUID_DEVCLASS_SYSTEM (devguid.h), {4d36e97d-e325-11ce-bfc1-08002be10318}.
static const GUID c_guidDevClassSystem = { 0x4d36e97d, 0xe325, 0x11ce, { 0xbf, 0xc1, 0x08, 0x00, 0x2b, 0xe1, 0x03, 0x18 } };

// 0x7FF4E16BFA8 GetFirstPciDevice
// The instance id of the first present system device whose id contains "PCI" (setupapi.dll is loaded for it).
static bool GetFirstPciDevice(UINT cchId, WCHAR *pszId)
{
    UNREFERENCED_PARAMETER(cchId);  // the binary always passes 260 and uses that
    typedef HDEVINFO(WINAPI * PFN_GETCLASSDEVS)(const GUID *, PCWSTR, HWND, DWORD);
    typedef BOOL(WINAPI * PFN_ENUMDEVICEINFO)(HDEVINFO, DWORD, PSP_DEVINFO_DATA);
    typedef BOOL(WINAPI * PFN_GETDEVICEINSTANCEID)(HDEVINFO, PSP_DEVINFO_DATA, PWSTR, DWORD, PDWORD);
    typedef BOOL(WINAPI * PFN_DESTROYDEVICEINFOLIST)(HDEVINFO);

    bool fFound = false;
    HMODULE hSetupApi = LoadLibraryW(L"setupapi.dll");
    if (!hSetupApi)
        return false;
    PFN_GETCLASSDEVS pfnGetClassDevs =
        reinterpret_cast<PFN_GETCLASSDEVS>(GetProcAddress(hSetupApi, "SetupDiGetClassDevsW"));
    PFN_ENUMDEVICEINFO pfnEnumDeviceInfo =
        reinterpret_cast<PFN_ENUMDEVICEINFO>(GetProcAddress(hSetupApi, "SetupDiEnumDeviceInfo"));
    PFN_GETDEVICEINSTANCEID pfnGetDeviceInstanceId =
        reinterpret_cast<PFN_GETDEVICEINSTANCEID>(GetProcAddress(hSetupApi, "SetupDiGetDeviceInstanceIdW"));
    PFN_DESTROYDEVICEINFOLIST pfnDestroyDeviceInfoList =
        reinterpret_cast<PFN_DESTROYDEVICEINFOLIST>(GetProcAddress(hSetupApi, "SetupDiDestroyDeviceInfoList"));
    if (pfnGetClassDevs && pfnEnumDeviceInfo && pfnGetDeviceInstanceId && pfnDestroyDeviceInfoList)
    {
        HDEVINFO hDevInfo = pfnGetClassDevs(&c_guidDevClassSystem, nullptr, nullptr, DIGCF_PRESENT);
        if (hDevInfo != INVALID_HANDLE_VALUE)
        {
            SP_DEVINFO_DATA data;
            data.cbSize = sizeof(SP_DEVINFO_DATA);
            for (DWORD i = 0; !fFound; i++)
            {
                if (!pfnEnumDeviceInfo(hDevInfo, i, &data))
                    break;
                if (pfnGetDeviceInstanceId(hDevInfo, &data, pszId, 260, nullptr))
                {
                    pszId[259] = 0;
                    fFound = wcsstr(pszId, L"PCI") != nullptr;
                }
            }
            pfnDestroyDeviceInfoList(hDevInfo);
        }
    }
    FreeLibrary(hSetupApi);
    return fFound;
}

// 0x7FF4E16C128 FindAndParseField
// The hex value after "<field>...\_" up to the next '&' ("PCI\VEN_8086&DEV_2E10&..."), or 0.
static DWORD FindAndParseField(WCHAR *pszId, const WCHAR *pszField)
{
    WCHAR *pField = wcsstr(pszId, pszField);
    if (pField)
    {
        WCHAR *pValue = wcschr(pField, L'_');
        if (pValue)
        {
            WCHAR *pEnd = wcschr(pValue + 1, L'&');
            if (pEnd)
            {
                *pEnd = 0;
                DWORD value = (DWORD)wcstol(pValue + 1, nullptr, 16);
                *pEnd = L'&';
                return value;
            }
        }
    }
    return 0;
}

// 0x7FF4E16C1B0 ParseDeviceInstanceForVenDev
static DWORD ParseDeviceInstanceForVenDev(WCHAR *pszId)
{
    DWORD vendor = FindAndParseField(pszId, L"VEN_");
    return (vendor << 16) | FindAndParseField(pszId, L"DEV_");
}

// 0x7FF4E16C1F0 GetChipSetInfo
// (vendor << 16) | device, read once.
DWORD GetChipSetInfo()
{
    static DWORD s_chipSetInfo;     // 0x7FF4E195350
    if (!s_chipSetInfo)
    {
        WCHAR szId[264];
        if (!GetFirstPciDevice(260, szId))
            return s_chipSetInfo;
        // (The original terminates the id at [259] again; GetFirstPciDevice already did.)
        s_chipSetInfo = ParseDeviceInstanceForVenDev(szId);
    }
    return s_chipSetInfo;
}
