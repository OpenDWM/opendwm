// docs/Globals.md section 9: DWM thumbnails (layer 5). A thumbnail handle is the value of a process-wide counter; on the
// wire it is its low dword with this process's id (docs/dwmapi.md sections 4.1 and 12.5).

#include "Exports.h"

#include <string.h>

#include "ApiCommon.h"
#include "CApiPortClient.h"
#include "Messages.h"
#include "WPF.h"
#include "Win32kPrivate.h"
#include "platform/Platform.h"
#include "protocol/OpenDwmProtocol.h"

volatile LONG g_cThumbnailIds;     // 0x7FF70F6E144

namespace
{
    DWM_THUMBNAIL_ID ThumbnailId(HTHUMBNAIL hThumbnail)
    {
        DWM_THUMBNAIL_ID id = {(DWORD)(ULONG_PTR)hThumbnail, GetCurrentProcessId()};
        return id;
    }
}

// 0x7FF70F648A0 DwmpRegisterThumbnail
// #124 (dwm.exe's ghost windows, explorer, AltTab): both windows top-level and different, the destination this
// process's (line 0x62); then a new id and 0x4000001D (line 0x72). *phThumbnailId is set (not checked for null) when
// the DWM accepts. udwm rejects non-zero reserved values. No ETW.
HRESULT WINAPI DwmpRegisterThumbnail(HWND hwndDestination, HWND hwndSource, DWORD dwReserved1, DWORD dwReserved2,
                                     PHTHUMBNAIL phThumbnailId)
{
    HRESULT hr;
    bool fValid = false;
    if (IsTopLevelWindow(hwndDestination) && IsTopLevelWindow(hwndSource) && hwndDestination != hwndSource)
    {
        DWORD dwCurrentProcessId = GetCurrentProcessId();
        DWORD dwProcessId = 0;
        fValid = GetWindowThreadProcessId(hwndDestination, &dwProcessId) && dwProcessId == dwCurrentProcessId;
    }
    if (!fValid)
    {
        hr = E_INVALIDARG;
        CheckApiHR(c_rgApiListArgs, hr, 0x62);
        return hr;
    }

    ULONGLONG ullId = (ULONG)InterlockedIncrement(&g_cThumbnailIds);
    DWM_REGISTER_THUMBNAIL message;
    message.uCommand = DWMCMD_REGISTER_THUMBNAIL;
    message.hwndDestination = hwndDestination;
    message.hwndSource = hwndSource;
    message.dwReserved1 = dwReserved1;
    message.dwReserved2 = dwReserved2;
    message.id = ThumbnailId((HTHUMBNAIL)ullId);
    LONG hrReply;
    hr = g_PortClient.SendRequest(&message, sizeof(message), &hrReply, nullptr, 0);
    if (FAILED(hr))
    {
        CheckApiHR(c_rgApiListArgs, hr, 0x72);
        return hr;
    }
    hr = hrReply;
    if (SUCCEEDED(hr))
        *phThumbnailId = (HTHUMBNAIL)ullId;
    return hr;
}

// 0x7FF70F68860 DwmRegisterThumbnail
// #147: #124 with no reserved values. Line 0x43.
HRESULT WINAPI DwmRegisterThumbnail(HWND hwndDestination, HWND hwndSource, PHTHUMBNAIL phThumbnailId)
{
    ApiEventStart(ApiRegisterThumbnail_Start);
    HRESULT hr = DwmpRegisterThumbnail(hwndDestination, hwndSource, 0, 0, phThumbnailId);
    if (FAILED(hr))
        CheckApiHR(c_rgApiListArgs, hr, 0x43);
    ApiEventStop(ApiRegisterThumbnail_Stop, hr);
    return hr;
}

// 0x7FF70F647F4 DwmUnregisterThumbnail
// #153: 0x4000001F, no argument check. Line 0xD3.
HRESULT WINAPI DwmUnregisterThumbnail(HTHUMBNAIL hThumbnailId)
{
    ApiEventStart(ApiUnregisterThumbnail_Start);
    DWM_UNREGISTER_THUMBNAIL message;
    message.uCommand = DWMCMD_UNREGISTER_THUMBNAIL;
    message.id = ThumbnailId(hThumbnailId);
    LONG hrReply;
    HRESULT hr = g_PortClient.SendRequest(&message, sizeof(message), &hrReply, nullptr, 0);
    if (FAILED(hr))
        CheckApiHR(c_rgApiListPort, hr, 0xD3);
    else
        hr = hrReply;
    ApiEventStop(ApiUnregisterThumbnail_Stop, hr);
    return hr;
}

// 0x7FF70F627F0 DwmUpdateThumbnailProperties
// #154: a non-zero handle, properties with flags, and each rectangle whose flag is set not inverted (line 0xA5); then
// 0x4000001E with the first 45 bytes of the properties (docs/dwmapi.md section 12.4). Line 0xB0.
HRESULT WINAPI DwmUpdateThumbnailProperties(HTHUMBNAIL hThumbnailId, const DWM_THUMBNAIL_PROPERTIES *ptnProperties)
{
    HRESULT hr;
    ApiEventStart(ApiUpdateThumbnailProperties_Start);
    if (!hThumbnailId || !ptnProperties || !ptnProperties->dwFlags ||
        ((ptnProperties->dwFlags & DWM_TNP_RECTDESTINATION) &&
         (ptnProperties->rcDestination.right < ptnProperties->rcDestination.left ||
          ptnProperties->rcDestination.bottom < ptnProperties->rcDestination.top)) ||
        ((ptnProperties->dwFlags & DWM_TNP_RECTSOURCE) &&
         (ptnProperties->rcSource.right < ptnProperties->rcSource.left ||
          ptnProperties->rcSource.bottom < ptnProperties->rcSource.top)))
    {
        hr = E_INVALIDARG;
        CheckApiHR(c_rgApiListArgs, hr, 0xA5);
    }
    else
    {
        DWM_UPDATE_THUMBNAIL_PROPERTIES message;
        message.uCommand = DWMCMD_UPDATE_THUMBNAIL_PROPERTIES;
        message.id = ThumbnailId(hThumbnailId);
        memcpy(message.rgbProperties, ptnProperties, sizeof(message.rgbProperties));
        LONG hrReply;
        hr = g_PortClient.SendRequest(&message, sizeof(message), &hrReply, nullptr, 0);
        if (FAILED(hr))
            CheckApiHR(c_rgApiListArgs, hr, 0xB0);
        else
            hr = hrReply;
    }
    ApiEventStop(ApiUpdateThumbnailProperties_Stop, hr);
    return hr;
}

// 0x7FF70F649E8 DwmQueryThumbnailSourceSize
// #146: 0x40000021, the reply's SIZE at +0xC copied out on success. Lines 0xF0 (null), 0xF9 (send). Writes
// ApipQueryThumbnailSourceSize's events.
HRESULT WINAPI DwmQueryThumbnailSourceSize(HTHUMBNAIL hThumbnail, PSIZE pSize)
{
    HRESULT hr;
    ApiEventStart(ApipQueryThumbnailSourceSize_Start);
    if (!pSize)
    {
        hr = E_INVALIDARG;
        CheckApiHR(c_rgApiListArgs, hr, 0xF0);
    }
    else
    {
        DWM_QUERY_THUMBNAIL_SOURCE_SIZE message = {};
        message.uCommand = DWMCMD_QUERY_THUMBNAIL_SOURCE_SIZE;
        message.id = ThumbnailId(hThumbnail);
        LONG hrReply;
        hr = g_PortClient.SendRequest(&message, sizeof(message), &hrReply, &message, sizeof(message));
        if (FAILED(hr))
        {
            CheckApiHR(c_rgApiListArgs, hr, 0xF9);
        }
        else
        {
            hr = hrReply;
            if (SUCCEEDED(hr))
                *pSize = message.size;
        }
    }
    ApiEventStop(ApipQueryThumbnailSourceSize_Stop, hr);
    return hr;
}

// 0x7FF70F68980 DwmpQueryThumbnailType
// #114 (explorer): 0x40000040, the reply's type at +0xC. Lines 0x121 (null), 0x12A (send), 0x12B (reply). No ETW.
HRESULT WINAPI DwmpQueryThumbnailType(HTHUMBNAIL hThumbnail, DWORD *pdwType)
{
    HRESULT hr;
    if (!pdwType)
    {
        hr = E_INVALIDARG;
        CheckApiHR(c_rgApiListAccess, hr, 0x121);
        return hr;
    }

    DWM_QUERY_THUMBNAIL_TYPE message;
    message.uCommand = DWMCMD_QUERY_THUMBNAIL_TYPE;
    message.dwType = 0;
    message.id = ThumbnailId(hThumbnail);
    LONG hrReply;
    hr = g_PortClient.SendRequest(&message, sizeof(message), &hrReply, &message, sizeof(message));
    if (FAILED(hr))
    {
        CheckApiHR(c_rgApiListAccess, hr, 0x12A);
        return hr;
    }
    hr = hrReply;
    if (FAILED(hr))
    {
        CheckApiHR(c_rgApiListAccess, hr, 0x12B);
        return hr;
    }
    *pdwType = message.dwType;
    return hr;
}

// ---- PORT10: 10240's shared thumbnail visuals (docs/dcomp-plan.md D5a) --------------------------------------------

namespace
{
    // dcomp's desktop device partner interface, which a DirectComposition device answers (10240 dcomp: CDevice's
    // QueryInterface gives its +0x10, whose vtable is the one for IDCompositionDesktopDevicePartner3, 0x18008E618): the two
    // slots used here, by their offsets. dcomp makes an IDCompositionVisual2 only for a device of DCompositionCreateDevice2
    // or later (CVisualProxy::QueryInterface, IsVersionSupported).
    const IID IID_IDCompositionDesktopDevicePartner =
        {0xd14b6158, 0xc3fa, 0x4bce, {0x9c, 0x1f, 0xb6, 0x1d, 0x86, 0x65, 0xea, 0xb0}};
    const IID IID_IDCompositionVisual2 = {0xe8de1639, 0x4331, 0x4b26, {0xbc, 0x5f, 0x6a, 0x32, 0x1d, 0x34, 0x7a, 0x85}};
    const UINT c_slotCreateSharedResource = 0xD8 / sizeof(void *);       // (REFIID, void **)
    const UINT c_slotOpenSharedResourceHandle = 0xE0 / sizeof(void *);   // (IUnknown *, HANDLE *)
    typedef HRESULT(STDMETHODCALLTYPE *PFN_CreateSharedResource)(IUnknown *pThis, REFIID riid, void **ppv);
    typedef HRESULT(STDMETHODCALLTYPE *PFN_OpenSharedResourceHandle)(IUnknown *pThis, IUnknown *pResource,
                                                                     HANDLE *phResource);

    template <typename PFN>
    PFN Slot(IUnknown *pInterface, UINT slot)
    {
        return reinterpret_cast<PFN>((*reinterpret_cast<void ***>(pInterface))[slot]);
    }

    // dcomp #1018 (win32kbase NtDCompositionRegisterThumbnailVisual 0x1C0003210): the kernel checks the properties again
    // and sends the DWM RegisterSharedThumbnailVisual (0x40000050) with the visual's handle opened in the DWM's process.
    // Its flags: 1 the source is a desktop, 2 notify the destination of the source's size, 4 visible, 8 the source's
    // client area only.
    typedef HRESULT(WINAPI *PFN_RegisterThumbnailVisual)(HWND hwndDestination, HWND hwndSource, DWORD dwFlags,
                                                         DWORD dwPropertyFlags, const RECT *prcDestination,
                                                         const RECT *prcSource, BYTE opacity, const LARGE_INTEGER *pId,
                                                         HANDLE hVisual);

    bool IsHwndInProcess(HWND hwnd)
    {
        DWORD dwProcessId = 0;
        return GetWindowThreadProcessId(hwnd, &dwProcessId) && dwProcessId == GetCurrentProcessId();
    }

    bool IsValidRect(const RECT &rc)
    {
        return rc.right >= rc.left && rc.bottom >= rc.top;
    }

    // dcomp #1027 (win32kbase NtDCompositionRegisterVirtualDesktopVisual 0x1C00D57F0): the kernel sends the DWM
    // RegisterSharedVirtualDesktopVisual (0x40000051) with the visual's handle opened in the DWM's process.
    typedef HRESULT(WINAPI *PFN_RegisterVirtualDesktopVisual)(HWND hwndDestination, const LARGE_INTEGER *pId,
                                                              HANDLE hVisual);

    // The device steps 10240's #147 and #163 share: dcomp's internal interface of the caller's device, a visual shared
    // with the DWM on it (an IDCompositionVisual2), and a handle to that visual for the kernel. rgLines are the caller's
    // instrumentation lines: no interface, a null one, the visual, the handle. On failure nothing is left to release.
    HRESULT CreateSharedVisual(IUnknown *pDCompDevice, const UINT (&rgLines)[4], IUnknown **ppVisual, HANDLE *phVisual)
    {
        *ppVisual = nullptr;
        *phVisual = nullptr;
        IUnknown *pDevice = nullptr;
        HRESULT hr =
            pDCompDevice->QueryInterface(IID_IDCompositionDesktopDevicePartner, reinterpret_cast<void **>(&pDevice));
        if (FAILED(hr))
        {
            CheckApiHR(c_rgApiListArgs, hr, rgLines[0]);
            return hr;
        }
        if (!pDevice)
        {
            hr = E_INVALIDARG;
            CheckApiHR(c_rgApiListArgs, hr, rgLines[1]);
            return hr;
        }
        IUnknown *pVisual = nullptr;
        hr = Slot<PFN_CreateSharedResource>(pDevice, c_slotCreateSharedResource)(pDevice, IID_IDCompositionVisual2,
                                                                                 reinterpret_cast<void **>(&pVisual));
        if (FAILED(hr))
        {
            CheckApiHR(c_rgApiListArgs, hr, rgLines[2]);
        }
        else
        {
            hr = Slot<PFN_OpenSharedResourceHandle>(pDevice, c_slotOpenSharedResourceHandle)(pDevice, pVisual,
                                                                                             phVisual);
            if (FAILED(hr))
            {
                CheckApiHR(c_rgApiListArgs, hr, rgLines[3]);
                pVisual->Release();
                *phVisual = nullptr;
            }
            else
            {
                *ppVisual = pVisual;
            }
        }
        pDevice->Release();
        return hr;
    }

    // The next id of this process's thumbnail counter, which DwmRegisterThumbnail's ids come from too, with the process.
    LARGE_INTEGER NewThumbnailId()
    {
        LARGE_INTEGER id;
        id.LowPart = (ULONG)InterlockedIncrement(&g_cThumbnailIds);
        id.HighPart = (LONG)GetCurrentProcessId();
        return id;
    }
}

// PORT10: 10240's 0x180002E00 DwmpCreateSharedThumbnailVisual (#147). The destination is a top-level window of this
// process; the source a top-level or layered window, other than the destination, unless the flags' bit 0 (a desktop)
// is set; the properties must place the thumbnail at (0, 0), visible (DWM_TNP_RECTDESTINATION | DWM_TNP_VISIBLE), with
// valid rectangles (line 0xBA). Then a shared visual on the caller's device (0xC3, 0xC7: no internal interface, 0xCC,
// 0xCF), a new thumbnail id, and the kernel's registration (0xE7). The visual and the id are the caller's only once the
// DWM was told. A build without DirectComposition (Windows 7) has none of it: E_NOTIMPL, as the stub before it.
HRESULT WINAPI DwmpCreateSharedThumbnailVisual(HWND hwndDestination, HWND hwndSource, DWORD dwThumbnailFlags,
                                               const DWM_THUMBNAIL_PROPERTIES *pProperties, IUnknown *pDCompDevice,
                                               void **ppVisual, PHTHUMBNAIL phThumbnailId)
{
    PFN_RegisterThumbnailVisual pfnRegister =
        PLATFORM_CALL(DCompositionRegisterThumbnailVisual, PFN_RegisterThumbnailVisual);
    if (!pfnRegister)
        return E_NOTIMPL;

    HRESULT hr = E_INVALIDARG;
    if (!ppVisual || !pDCompDevice || !IsTopLevelWindow(hwndDestination) ||
        (!(dwThumbnailFlags & 1) && !IsTopLevelWindow(hwndSource) &&
         !(GetWindowLongPtrW(hwndSource, GWL_EXSTYLE) & WS_EX_LAYERED)) ||
        hwndDestination == hwndSource || !IsHwndInProcess(hwndDestination) || !pProperties ||
        ((pProperties->dwFlags & DWM_TNP_RECTSOURCE) && !IsValidRect(pProperties->rcSource)) ||
        (pProperties->dwFlags & (DWM_TNP_RECTDESTINATION | DWM_TNP_VISIBLE)) !=
            (DWM_TNP_RECTDESTINATION | DWM_TNP_VISIBLE) ||
        !pProperties->fVisible || !IsValidRect(pProperties->rcDestination) || pProperties->rcDestination.left ||
        pProperties->rcDestination.top)
    {
        CheckApiHR(c_rgApiListArgs, hr, 0xBA);
        return hr;
    }
    *ppVisual = nullptr;

    IUnknown *pVisual = nullptr;
    HANDLE hVisual = nullptr;
    static const UINT c_rgDeviceLines[4] = {0xC3, 0xC7, 0xCC, 0xCF};
    hr = CreateSharedVisual(pDCompDevice, c_rgDeviceLines, &pVisual, &hVisual);
    if (SUCCEEDED(hr))
    {
        LARGE_INTEGER id = NewThumbnailId();
        DWORD dwFlags = (dwThumbnailFlags & ~0xCu) | 4;
        if ((pProperties->dwFlags & DWM_TNP_SOURCECLIENTAREAONLY) && pProperties->fSourceClientAreaOnly)
            dwFlags |= 8;
        hr = pfnRegister(hwndDestination, hwndSource, dwFlags, pProperties->dwFlags, &pProperties->rcDestination,
                         &pProperties->rcSource, pProperties->opacity, &id, hVisual);
        if (FAILED(hr))
        {
            if (Platform::GetOsBuild() >= Platform::c_build19041)
                hr |= 0x10000000;
            CheckApiHR(c_rgApiListArgs, hr, 0xE7);
        }
        else
        {
            *ppVisual = pVisual;
            pVisual = nullptr;
            *phThumbnailId = (HTHUMBNAIL)(ULONG_PTR)id.LowPart;
        }
    }
    if (pVisual)
        pVisual->Release();
    if (hVisual)
        CloseHandle(hVisual);
    return hr;
}

// PORT10: 10240's 0x180003940 DwmpQueryWindowThumbnailSourceSize (#162). The size a thumbnail of hwnd shows at
// DWM_TNP_RECTDESTINATION's scale 1: the window without its shadow, or its client area. 10240's shell asks it for each
// window before its DwmpCreateSharedThumbnailVisual (Alt+Tab, Task View: docs/dcomp-plan.md D5a). Line 0x21D (null),
// 0x227 (send). 10240 sends 0x40000023; ours OpenDWM 1.1's 0x4F000014, which a DWM of protocol 1.0 lacks: E_NOTIMPL then,
// as the stub before it. Any build: the DWM answers it whether or not there is DirectComposition.
HRESULT WINAPI DwmpQueryWindowThumbnailSourceSize(HWND hwnd, BOOL fSourceClientAreaOnly, SIZE *pSize)
{
    HRESULT hr;
    if (!pSize)
    {
        hr = E_INVALIDARG;
        CheckApiHR(c_rgApiListArgs, hr, 0x21D);
        return hr;
    }
    DWM_QUERY_WINDOW_THUMBNAIL_SOURCE_SIZE message = {};
    message.uCommand = DWMCMD_OPENDWM_QUERY_WINDOW_THUMBNAIL_SOURCE_SIZE;
    message.hwnd = hwnd;
    message.fSourceClientAreaOnly = fSourceClientAreaOnly;
    LONG hrReply;
    hr = g_PortClient.SendRequest(&message, sizeof(message), &hrReply, &message, sizeof(message),
                                  OpenDwmProtocol::c_wMinorSharedVisuals);
    if (FAILED(hr))
    {
        CheckApiHR(c_rgApiListArgs, hr, 0x227);
        return hr;
    }
    hr = hrReply;
    if (SUCCEEDED(hr))
        *pSize = message.size;
    return hr;
}

// PORT10: 10240's 0x180009FF0 DwmpCreateSharedVirtualDesktopVisual (#163; docs/dcomp-plan.md D5b). A visual made on the
// caller's DirectComposition device that the DWM draws a virtual desktop into: the windows of hwndDestination's desktop
// that the next DwmpUpdateSharedVirtualDesktopVisual chooses. The destination is a window of this process (line 0x118);
// then the device steps of #147 (0x121, 0x125, 0x12A, 0x12D), a new thumbnail id (DwmUnregisterThumbnail takes it), and
// the kernel's registration (0x137), whose failure 10240 returns with FACILITY_NT's bit set, as here. A build without
// DirectComposition (Windows 7) has none of it: E_NOTIMPL, as the stub before it.
HRESULT WINAPI DwmpCreateSharedVirtualDesktopVisual(HWND hwndDestination, IUnknown *pDCompDevice, void **ppVisual,
                                                    PHTHUMBNAIL phThumbnailId)
{
    PFN_RegisterVirtualDesktopVisual pfnRegister =
        PLATFORM_CALL(DCompositionRegisterVirtualDesktopVisual, PFN_RegisterVirtualDesktopVisual);
    if (!pfnRegister)
        return E_NOTIMPL;

    HRESULT hr = E_INVALIDARG;
    if (!ppVisual || !pDCompDevice || !phThumbnailId || !IsHwndInProcess(hwndDestination))
    {
        CheckApiHR(c_rgApiListArgs, hr, 0x118);
        return hr;
    }
    *ppVisual = nullptr;

    IUnknown *pVisual = nullptr;
    HANDLE hVisual = nullptr;
    static const UINT c_rgDeviceLines[4] = {0x121, 0x125, 0x12A, 0x12D};
    hr = CreateSharedVisual(pDCompDevice, c_rgDeviceLines, &pVisual, &hVisual);
    if (SUCCEEDED(hr))
    {
        LARGE_INTEGER id = NewThumbnailId();
        hr = pfnRegister(hwndDestination, &id, hVisual);
        if (FAILED(hr))
        {
            hr |= 0x10000000;
            CheckApiHR(c_rgApiListArgs, hr, 0x137);
        }
        else
        {
            *ppVisual = pVisual;
            pVisual = nullptr;
            *phThumbnailId = (HTHUMBNAIL)(ULONG_PTR)id.LowPart;
        }
    }
    if (pVisual)
        pVisual->Release();
    if (hVisual)
        CloseHandle(hVisual);
    return hr;
}

// PORT10: 10240's 0x18000AAF0 DwmpUpdateSharedVirtualDesktopVisual (#164; docs/dcomp-plan.md D5b). Which windows a
// virtual desktop thumbnail shows, and how: the desktop's windows that are not cloaked, but those of phwndsExcluded,
// and those of phwndsIncluded although cloaked (the windows of a virtual desktop that is not shown), the part prcSource
// of the screen, at pSize. The windows travel in a section of their own, on a client made for the call, as 10240's
// (0x164: no client; 0x165: no section; 0x17C: send). 10240 sends 0x40000052; ours OpenDWM 1.1's 0x4F000016, which a
// DWM of protocol 1.0 lacks: E_NOTIMPL then. 10240 reads prcSource and pSize unchecked; here they are checked (0x15A).
HRESULT WINAPI DwmpUpdateSharedVirtualDesktopVisual(HTHUMBNAIL hThumbnailId, const HWND *phwndsIncluded,
                                                    UINT cIncluded, const HWND *phwndsExcluded, UINT cExcluded,
                                                    const RECT *prcSource, const SIZE *pSize)
{
    HRESULT hr = E_INVALIDARG;
    if (!prcSource || !pSize || (cIncluded && !phwndsIncluded) || (cExcluded && !phwndsExcluded) ||
        cIncluded > 0x10000 || cExcluded > 0x10000)
    {
        CheckApiHR(c_rgApiListArgs, hr, 0x15A);
        return hr;
    }
    const UINT cb = 8 * (cIncluded + cExcluded);
    CApiPortClient *pClient = HeapNew<CApiPortClient>(cb);
    if (!pClient)
    {
        hr = E_OUTOFMEMORY;
        CheckApiHR(c_rgApiListArgs, hr, 0x164);
        return hr;
    }
    void *pvView = nullptr;
    hr = cb ? pClient->LockExtraDataPointer(cb, &pvView) : S_OK;
    if (FAILED(hr))
    {
        CheckApiHR(c_rgApiListArgs, hr, 0x165);
    }
    else
    {
        ULONGLONG *pullView = static_cast<ULONGLONG *>(pvView);
        for (UINT i = 0; i < cIncluded; i++)
            pullView[i] = (ULONGLONG)(ULONG_PTR)phwndsIncluded[i];
        for (UINT i = 0; i < cExcluded; i++)
            pullView[cIncluded + i] = (ULONGLONG)(ULONG_PTR)phwndsExcluded[i];

        DWM_UPDATE_SHARED_VIRTUAL_DESKTOP_VISUAL message = {};
        message.uCommand = DWMCMD_OPENDWM_UPDATE_SHARED_VIRTUAL_DESKTOP_VISUAL;
        message.id = ThumbnailId(hThumbnailId);
        message.cIncluded = cIncluded;
        message.cExcluded = cExcluded;
        message.rcSource = *prcSource;
        message.cx = (double)pSize->cx;
        message.cy = (double)pSize->cy;
        LONG hrReply;
        hr = pClient->SendRequest(&message, sizeof(message), &hrReply, nullptr, 0,
                                  OpenDwmProtocol::c_wMinorSharedVisuals);
        if (FAILED(hr))
            CheckApiHR(c_rgApiListArgs, hr, 0x17C);
        else
            hr = hrReply;
        if (pvView)
            LeaveCriticalSection(pClient->Lock());
    }
    delete pClient;
    return hr;
}

// PORT10: 10240's 0x18000AA50 DwmpUpdateDesktopThumbnail (#142). The default desktop's thumbnail, through win32k:
// user32's UpdateDefaultDesktopThumbnail, a system call. win32k reads both rectangles (they are required), refuses a
// window that is not a composed top-level one (ERROR_INVALID_HANDLE) and a caller or window on another desktop than the
// default input desktop (ERROR_ACCESS_DENIED), and sends the DWM 0x40000049 {hwnd, both rectangles, the flag, the
// value}. Its failure is HRESULT_FROM_WIN32 of the last error, as 10240's. Without the call (Windows 7): E_NOTIMPL, the
// stub's result. Our DWM drops the message (docs/dwmapi-stubs-plan.md). 10240's ApipUpdateDesktopThumbnail events are
// not written.
HRESULT WINAPI DwmpUpdateDesktopThumbnail(HWND hwnd, const RECT *prc1, const RECT *prc2, BOOLEAN fFlag, DWORD dwValue)
{
    typedef BOOL(WINAPI *PFN_UpdateDefaultDesktopThumbnail)(HWND hwnd, const RECT *prc1, const RECT *prc2,
                                                             BOOLEAN fFlag, DWORD dwValue);
    PFN_UpdateDefaultDesktopThumbnail pfnUpdate =
        PLATFORM_CALL(UpdateDefaultDesktopThumbnail, PFN_UpdateDefaultDesktopThumbnail);
    if (!pfnUpdate)
        return E_NOTIMPL;
    if (pfnUpdate(hwnd, prc1, prc2, fFlag, dwValue))
        return S_OK;
    return HRESULT_FROM_WIN32(GetLastError());
}
