// PORT10: DwmpDxGetWindowSharedSurface (#100) on 19041-19045, after 19041's dwmapi 0x180005FE0 (docs/Globals.md section
// 9.1.1).
//
// Windows 7 asks the DWM for a surface of its own when win32k's cannot be used: another adapter, or a format GDI lacks.
// 19041's D3D runtimes and kernel no longer present to such a surface, and the frames are lost. There dwmapi
// never asks: win32k's surface does for every format, 0x00263008 tells the runtime that it is on another adapter, and
// a caller that cannot present to win32k's surface at all (OpenGL drivers) gets a shared texture, which the kernel
// copies to the window.

#include "platform/DxSurface19041.h"

#include <d3d11.h>
#include <dxgi.h>

#include "ApiCommon.h"
#include "CDwmHwndData.h"
#include "DxRedirection.h"
#include "Messages.h"
#include "Registry.h"
#include "WPF.h"
#include "Win32kPrivate.h"
#include "platform/Platform.h"

namespace Platform
{
struct ProxySurface
{
    ULONGLONG luidAdapter;
    LONG cx;
    LONG cy;
    ID3D11Device *pDevice;
    ID3D11Texture2D *pTexture;
    HANDLE hShared;             // the texture's, not closed: it lives as long as the texture
    bool fHybridDiscrete;
};
}

namespace
{
const HRESULT c_hrRetry = (HRESULT)0x88980095;
const HRESULT c_hrGdiRedirectionSurface = (HRESULT)0x00263005;     // DWM_S_GDI_REDIRECTION_SURFACE
const HRESULT c_hrBltViaGdi = (HRESULT)0x00263008;                 // the surface is another adapter's: blt through GDI
const HRESULT c_hrNoSurface = (HRESULT)0x80070001;                 // win32k: the window has no redirection surface

// #100's flags (DxRedirection.cpp), and 0x80: the caller can present to another adapter's surface.
const DWORD c_dwFlagBltEvent = 0x01;
const DWORD c_dwFlagRestricted = 0x08;      // the content may not be shown here: black
const DWORD c_dwFlagLocal = 0x10;
const DWORD c_dwFlagCrossAdapter = 0x80;

const DWORD c_dwSurfaceCrossAdapter = 4;    // DwmGetDxSharedSurface's flag, in: make the surface shareable across adapters

template <class T>
void Release(T *&p)
{
    if (p)
        p->Release();
    p = nullptr;
}

// dxgi's internal IDXGIAdapterInternal (name guess): what kind of adapter of a hybrid system it is.
struct __declspec(uuid("1ae9fb77-7181-4326-8c90-8ebc69f0aef8")) IAdapterHybridType : IUnknown
{
    virtual UINT STDMETHODCALLTYPE GetHybridType() = 0;     // 3: the discrete one
};

FARPROC SystemExport(LPCWSTR pszDll, LPCSTR pszName)
{
    HMODULE hModule = LoadLibraryExW(pszDll, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);    // stays loaded
    return hModule ? GetProcAddress(hModule, pszName) : nullptr;
}

// 19041 dwmapi 0x1800114DC (its first half): a device on the adapter.
HRESULT CreateProxyDevice(Platform::ProxySurface *pProxy)
{
    typedef HRESULT(WINAPI * PFN_CreateDXGIFactory)(REFIID, void **);
    PFN_CreateDXGIFactory pfnFactory = (PFN_CreateDXGIFactory)SystemExport(L"dxgi.dll", "CreateDXGIFactory");
    PFN_D3D11_CREATE_DEVICE pfnDevice = (PFN_D3D11_CREATE_DEVICE)SystemExport(L"d3d11.dll", "D3D11CreateDevice");
    if (!pfnFactory || !pfnDevice)
        return E_FAIL;

    IDXGIFactory *pFactory = nullptr;
    HRESULT hr = pfnFactory(__uuidof(IDXGIFactory), (void **)&pFactory);
    if (FAILED(hr))
        return hr;

    hr = E_INVALIDARG;          // no such adapter
    IDXGIAdapter *pAdapter = nullptr;
    for (UINT i = 0; SUCCEEDED(pFactory->EnumAdapters(i, &pAdapter)); ++i)
    {
        DXGI_ADAPTER_DESC desc;
        if (SUCCEEDED(pAdapter->GetDesc(&desc)) &&
            (((ULONGLONG)(DWORD)desc.AdapterLuid.HighPart << 32) | desc.AdapterLuid.LowPart) == pProxy->luidAdapter)
        {
            const D3D_FEATURE_LEVEL rgLevels[] = {D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0,
                                                  D3D_FEATURE_LEVEL_9_3, D3D_FEATURE_LEVEL_9_2, D3D_FEATURE_LEVEL_9_1};
            hr = pfnDevice(pAdapter, D3D_DRIVER_TYPE_UNKNOWN, nullptr, 0, rgLevels, ARRAYSIZE(rgLevels), D3D11_SDK_VERSION,
                           &pProxy->pDevice, nullptr, nullptr);
            IAdapterHybridType *pHybrid = nullptr;
            if (SUCCEEDED(pAdapter->QueryInterface(__uuidof(IAdapterHybridType), (void **)&pHybrid)))
            {
                pProxy->fHybridDiscrete = pHybrid->GetHybridType() == 3;
                pHybrid->Release();
            }
            Release(pAdapter);
            break;
        }
        Release(pAdapter);
    }
    pFactory->Release();
    return hr;
}

// 19041 dwmapi 0x1800114DC (its second half): a shared texture of the window's size.
HRESULT CreateProxyTexture(Platform::ProxySurface *pProxy)
{
    D3D11_TEXTURE2D_DESC desc = {};
    desc.Width = pProxy->cx;
    desc.Height = pProxy->cy;
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    desc.MiscFlags = D3D11_RESOURCE_MISC_SHARED;
    HRESULT hr = pProxy->pDevice->CreateTexture2D(&desc, nullptr, &pProxy->pTexture);
    if (FAILED(hr))
        return hr;
    IDXGIResource *pResource = nullptr;
    hr = pProxy->pTexture->QueryInterface(__uuidof(IDXGIResource), (void **)&pResource);
    if (SUCCEEDED(hr))
    {
        hr = pResource->GetSharedHandle(&pProxy->hShared);
        pResource->Release();
    }
    return hr;
}

// 19041 dwmapi 0x1800114DC GetProxyRedirectionSurface: the window's proxy surface, made again when the window's size or
// the adapter changed or the device was lost. 19041 keeps one per adapter; ours keeps the last one.
HRESULT GetProxySurface(HWND hwnd, ULONGLONG luidAdapter, HANDLE *phSurface, bool *pfHybridDiscrete)
{
    RECT rc = {};
    GetWindowRect(hwnd, &rc);
    const LONG cx = rc.right - rc.left;
    const LONG cy = rc.bottom - rc.top;

    EnterCriticalSection(CDwmHwndData::s_cs);
    CDwmHwndData *pData;
    HRESULT hr = CDwmHwndData::InsertElement(hwnd, &pData);
    if (SUCCEEDED(hr))
    {
        Platform::ProxySurface *pProxy = pData->m_pProxySurface;
        if (pProxy && (pProxy->luidAdapter != luidAdapter || FAILED(pProxy->pDevice->GetDeviceRemovedReason())))
        {
            Platform::DestroyProxySurface(pProxy);
            pData->m_pProxySurface = pProxy = nullptr;
        }
        if (!pProxy)
        {
            pProxy = static_cast<Platform::ProxySurface *>(WPF::g_pProcessHeap->Alloc(sizeof(*pProxy)));
            if (pProxy)
            {
                memset(pProxy, 0, sizeof(*pProxy));
                pProxy->luidAdapter = luidAdapter;
                hr = CreateProxyDevice(pProxy);
            }
            else
            {
                hr = E_OUTOFMEMORY;
            }
        }
        if (SUCCEEDED(hr) && (!pProxy->pTexture || pProxy->cx != cx || pProxy->cy != cy))
        {
            Release(pProxy->pTexture);
            pProxy->cx = cx;
            pProxy->cy = cy;
            hr = CreateProxyTexture(pProxy);
        }
        if (SUCCEEDED(hr))
        {
            *phSurface = pProxy->hShared;
            *pfHybridDiscrete = pProxy->fHybridDiscrete;
        }
        else
        {
            Platform::DestroyProxySurface(pProxy);
            pProxy = nullptr;
        }
        pData->m_pProxySurface = pProxy;
    }
    LeaveCriticalSection(CDwmHwndData::s_cs);
    return hr;
}

// 19041 dwmapi 0x1800113B0 DrawBlack
void DrawBlack(HWND hwnd)
{
    RECT rc;
    HDC hdc = GetDC(hwnd);
    if (!hdc)
        return;
    if (GetClientRect(hwnd, &rc))
        PatBlt(hdc, 0, 0, rc.right, rc.bottom, BLACKNESS);
    ReleaseDC(hwnd, hdc);
}

// win32k's own surface. S_FALSE: win32k failed, there is none to present to.
HRESULT GetGdiSurface(HWND hwnd, ULONGLONG luidAdapter, DWORD dwFlags, DWM_DX_SHARED_SURFACE_REPLY *pReply)
{
    ULONGLONG luidSurface = luidAdapter;
    DWORD dwSurfaceFlags = (dwFlags & c_dwFlagCrossAdapter) ? c_dwSurfaceCrossAdapter : 0;
    ULONGLONG ullHandle = 0;
    HRESULT hr = S_OK;
    SetLastError(0);
    if (!DwmGetDxSharedSurface(hwnd, &pReply->ullSurface, &luidSurface, &pReply->dwFormat, &dwSurfaceFlags, &ullHandle))
    {
        hr = HrFromLastError();
        DoStackCapture(hr, 0x2AA);
        pReply->ullSurface = 0;
        if (hr != c_hrNoSurface)
            return S_FALSE;
    }
    else if (!pReply->ullSurface)
    {
        return c_hrRetry;
    }

    if (dwFlags & c_dwFlagBltEvent)
    {
        HANDLE hBltEvent = nullptr;
        EnterCriticalSection(CDwmHwndData::s_cs);
        CDwmHwndData *pData = CDwmHwndData::FindElement(hwnd);
        if (pData && pData->m_ullDxUpdateId == pReply->ullSurface)
        {
            hBltEvent = pData->m_hDxBltEvent;
            ullHandle = pData->m_ullDxBltEventId;
        }
        LeaveCriticalSection(CDwmHwndData::s_cs);
        if (hBltEvent)
        {
            WaitForSingleObject(hBltEvent, 30);
        }
        else
        {
            HRESULT hrEvent = UpdateDxBltEvent(hwnd, pReply->ullSurface, &hBltEvent, &ullHandle);
            if (FAILED(hrEvent))
            {
                DoStackCapture(hrEvent, 0x2DE);
                return hrEvent;
            }
        }
    }
    pReply->ullHandle = ullHandle;
    if (FAILED(hr) || (luidSurface != luidAdapter && !(dwFlags & c_dwFlagCrossAdapter)))
        return c_hrBltViaGdi;
    return c_hrGdiRedirectionSurface;
}
}

void Platform::DestroyProxySurface(ProxySurface *pProxy)
{
    if (!pProxy)
        return;
    Release(pProxy->pTexture);
    Release(pProxy->pDevice);
    WPF::g_pProcessHeap->Free(pProxy);
}

bool Platform::IsDxSurfaceLocal()
{
    return GetOsBuild() >= c_build19041;
}

HRESULT Platform::GetSharedSurface19041(HWND hwnd, ULONGLONG luidAdapter, DWORD dwFlags,
                                        DWM_DX_SHARED_SURFACE_REPLY *pReply)
{
    if ((dwFlags & (c_dwFlagLocal | c_dwFlagRestricted)) == c_dwFlagLocal)
    {
        HRESULT hrGdi = GetGdiSurface(hwnd, luidAdapter, dwFlags, pReply);
        if (hrGdi != S_FALSE)
            return hrGdi;
    }

    if (!IsThreadDesktopComposited())
        return c_hrCompositionDisabled;

    if (dwFlags & c_dwFlagBltEvent)
    {
        // No event for these presents: at most one a composed frame.
        HANDLE hComposedEvent = nullptr;
        OpenComposedEvent(DwmQueryCompositionId(), SYNCHRONIZE, &hComposedEvent);
        if (hComposedEvent)
        {
            WaitForSingleObject(hComposedEvent, 30);
            CloseHandle(hComposedEvent);
        }
        else
        {
            Sleep(30);
        }
    }

    if (dwFlags & c_dwFlagRestricted)
        DrawBlack(hwnd);
    if (dwFlags & (c_dwFlagRestricted | c_dwFlagLocal))
        return S_OK;                // no surface: the runtime skips the present

    HANDLE hSurface = nullptr;
    bool fHybridDiscrete = false;
    HRESULT hr = GetProxySurface(hwnd, luidAdapter, &hSurface, &fHybridDiscrete);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 0x38E);
        return hr;
    }
    if (fHybridDiscrete)
    {
        // As 19041 does, for its effect alone: win32k makes the window's surface shareable across adapters, so that the
        // kernel can copy the texture into it (guess).
        ULONGLONG ullSurface, ullHandle, luid = luidAdapter;
        DWORD dwFormat, dwSurfaceFlags = c_dwSurfaceCrossAdapter;
        DwmGetDxSharedSurface(hwnd, &ullSurface, &luid, &dwFormat, &dwSurfaceFlags, &ullHandle);
    }
    pReply->ullSurface = (ULONG_PTR)hSurface;
    pReply->dwFormat = DXGI_FORMAT_B8G8R8A8_UNORM;
    // The present's handle: the texture, the window it is for, and the bit that says so.
    pReply->ullHandle = (ULONG_PTR)hSurface | ((ULONGLONG)(ULONG_PTR)hwnd << 32) | 0x8000000000000000ull;
    return S_OK;
}
