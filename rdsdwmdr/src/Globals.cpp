// Free functions and globals (docs/Globals.md).

#include "Globals.h"

#include <stdlib.h>
#include <string.h>

// 0x18000E768 g_uiDwmDirectRenderingFlags
UINT g_uiDwmDirectRenderingFlags;

// 0x18000A0D8 operator new
// The original's own: msvcrt's malloc, no new handler loop (nothing in it allocates large).
void *__cdecl operator new(size_t cb)
{
    return malloc(cb);
}

// 0x18000A0CC operator delete
void __cdecl operator delete(void *pv)
{
    free(pv);
}

// 0x180001E7C ReadRegistryUINT
// The original's first parameter is never read (the key is always WinStations'); the original also fails with
// E_POINTER on a null name or value, which no caller passes.
HRESULT ReadRegistryUINT(PCWSTR pszSetting, UINT *puVal)
{
    HKEY hKey = nullptr;
    LSTATUS status = RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\Terminal Server\\WinStations",
                                   0, KEY_READ, &hKey);
    if (status != ERROR_SUCCESS)
        return HRESULT_FROM_WIN32(status);

    DWORD dwType, dwValue, cbData = sizeof(dwValue);
    if (RegQueryValueExW(hKey, pszSetting, nullptr, &dwType, reinterpret_cast<BYTE *>(&dwValue), &cbData) ==
        ERROR_SUCCESS)
        *puVal = dwValue;
    RegCloseKey(hKey);
    return S_OK;
}

// 0x180009F84 GetRDPMirrorDeviceName
// 10240's and 19041-19045's remote display driver is "RDPUDD Chained DD". GetRDPMirrorDeviceName runs only where
// Platform::HasFrameEscapes() (the escapes' device); Windows 7's driver, "RDPDD Chained DD", takes no escapes.
HRESULT GetRDPMirrorDeviceName(PWSTR pszDevice, size_t cchDevice)
{
    for (DWORD i = 0;; ++i)
    {
        DISPLAY_DEVICEW device;
        ZeroMemory(&device, sizeof(device));
        device.cb = sizeof(device);
        if (!EnumDisplayDevicesW(nullptr, i, &device, 0))
            return E_UNEXPECTED;
        if (wcscmp(L"RDPUDD Chained DD", device.DeviceString) == 0)
        {
            // StringCchCopyW: a name that does not fit is cut and fails.
            size_t cch = wcslen(device.DeviceName);
            HRESULT hr = S_OK;
            if (cch >= cchDevice)
            {
                cch = cchDevice - 1;
                hr = HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER);     // STRSAFE_E_INSUFFICIENT_BUFFER
            }
            memcpy(pszDevice, device.DeviceName, cch * sizeof(WCHAR));
            pszDevice[cch] = 0;
            return hr;
        }
    }
}

// 0x180009E00 SendToDisplayDriverEx
// ExtEscape's result: > 0 is S_OK; 0 (the driver does not know the escape) is E_NOTIMPL; < 0 is the last error as an
// HRESULT, or E_FAIL when there is none. A DC that cannot be created gives its last error, or E_FAIL.
HRESULT SendToDisplayDriverEx(int cbIn, const void *pvIn, PCWSTR pszDevice)
{
    PCWSTR pszDriver = pszDevice;
    if (!pszDevice)
    {
        pszDriver = L"DISPLAY";
    }

    HDC hdc = CreateDCW(pszDriver, pszDevice, nullptr, nullptr);
    if (!hdc)
    {
        HRESULT hr = HRESULT_FROM_WIN32(GetLastError());
        return SUCCEEDED(hr) ? E_FAIL : hr;
    }

    SetLastError(ERROR_SUCCESS);
    int iResult = ExtEscape(hdc, 0x101C, cbIn, static_cast<LPCSTR>(pvIn), 0, nullptr);
    DeleteDC(hdc);
    if (iResult > 0)
        return S_OK;
    if (iResult == 0)
        return E_NOTIMPL;
    DWORD dwError = GetLastError();
    return dwError ? HRESULT_FROM_WIN32(dwError) : E_FAIL;
}

// 0x180003D7C DrawRectangleToDC
void DrawRectangleToDC(HDC hdc, RECT rc, HPEN hpen, BYTE bHatch)
{
    POINT rgpt[5] = {{rc.left, rc.top}, {rc.right, rc.top}, {rc.right, rc.bottom}, {rc.left, rc.bottom},
                     {rc.left, rc.top}};
    HGDIOBJ hOld = SelectObject(hdc, hpen);
    Polyline(hdc, rgpt, ARRAYSIZE(rgpt));
    if (bHatch != 1)
    {
        for (LONG x = rc.left + 15; x < rc.right; x += 15)
        {
            MoveToEx(hdc, x, rc.top, nullptr);
            LineTo(hdc, x, rc.bottom);
        }
    }
    if (bHatch >= 1)
    {
        for (LONG y = rc.top + 15; y < rc.bottom; y += 15)
        {
            MoveToEx(hdc, rc.left, y, nullptr);
            LineTo(hdc, rc.right, y);
        }
    }
    SelectObject(hdc, hOld);
}

// 0x180001A84 EnumerateOutputs
// The mode is all rdsdwmdr knows of the remote display: 60 Hz, BGRA, progressive, centred. Width and height stay the
// caller's. The result is the last EnumOutputs result (DXGI_ERROR_NOT_FOUND when no output has the name), or S_OK.
HRESULT EnumerateOutputs(IDXGIAdapter1 *pAdapter, PCWSTR pszDevice, DXGI_MODE_DESC *pMode)
{
    HRESULT hr;
    IDXGIOutput *pOutput = nullptr;
    for (UINT i = 0; SUCCEEDED(hr = pAdapter->EnumOutputs(i, &pOutput)); ++i)
    {
        DXGI_OUTPUT_DESC desc;
        pOutput->GetDesc(&desc);
        bool fMatch = wcscmp(pszDevice, desc.DeviceName) == 0;
        pOutput->Release();
        if (fMatch)
        {
            pMode->RefreshRate.Numerator = 60000;
            pMode->RefreshRate.Denominator = 1000;
            pMode->Format = DXGI_FORMAT_B8G8R8A8_UNORM;
            pMode->ScanlineOrdering = DXGI_MODE_SCANLINE_ORDER_PROGRESSIVE;
            pMode->Scaling = DXGI_MODE_SCALING_CENTERED;
            return S_OK;
        }
    }
    return hr;
}
