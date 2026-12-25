// PORT10: the kernel side of composition surfaces (DCompSurfaces.h; docs/dcomp-plan.md D2e).

#include "platform/DCompSurfaces.h"

#include <string.h>
#include <d3d10_1.h>
#include <d3d11_1.h>

#include "CBitmapOfDeviceBitmaps.h"
#include "CComposition.h"
#include "CD3DDeviceLevel1.h"
#include "CD3DDeviceManager.h"
#include "CD3DVidMemOnlyTexture.h"
#include "CDXGIAdapterLimited.h"
#include "CHwBitmapCache.h"
#include "CHwDeviceBitmapColorSource.h"
#include "CMILMatrix.h"
#include "CMilCompositionSurfaceBitmapDuce.h"
#include "WPF.h"
#include "platform/DCompDump.h"
#include "platform/Log.h"
#include "platform/Platform.h"

namespace
{
typedef HRESULT(WINAPI *PFN_ValidateHandle)(HANDLE hSurface, LUID *pLuid);
typedef HRESULT(WINAPI *PFN_QueryBinding)(HANDLE hSurface, UINT64 binding, void *pInfo);
typedef HRESULT(WINAPI *PFN_QueryBindingByAddr)(HANDLE hSurface, const UINT64 *pBinding, void *pInfo);
typedef HRESULT(WINAPI *PFN_OpenSwapChainHandles)(HANDLE hSurface, UINT64 binding, void *pInfo);
typedef HRESULT(WINAPI *PFN_OpenSwapChainHandlesByAddr)(HANDLE hSurface, const UINT64 *pBinding, void *pInfo);
// dcomp #508 (NtQueryCompositionSurfaceRenderingRealization, win32kbase 0x1C0057E20; 19041 win32u by name): the
// surface's rendering buffer as a CSM_SURFACE_UPDATE record (10240: no dirty region; 19041 opens one, deleted here).
typedef HRESULT(WINAPI *PFN_QueryRenderingRealization)(HANDLE hSurface, void *pUpdate);
// dcomp #515 (win32kbase NtDCompositionSignalGpuFence 0x1C006E750): the fence of the buffer of the update {LUID, binding}
// of the open kernel frame, signalled with the update's value (CCompositionFrame::SignalGpuFence 0x1C006E8F4).
typedef HRESULT(WINAPI *PFN_SignalGpuFenceInFrame)(UINT64 frameId, LUID luid, UINT64 binding, UINT64 fence);

const UINT c_cMaxBuffers = 32;
const UINT c_cMaxLogged = 20;
const UINT c_alphaStraight = 2;     // DXGI_ALPHA_MODE_STRAIGHT; 1 premultiplied, 0 and 3 ignore (opaque)
const UINT c_alphaIgnore = 3;       // DXGI_ALPHA_MODE_IGNORE

// The slots of 10240's d3d11 IDXGIDeviceDWM that its dwmcore calls; the IID is the build's (DCompStream::SurfaceFormat).
// ReleaseResources signals each fence with its value once the device's GPU work so far is done.
struct DwmReleaseResource
{
    UINT64 type;            // 0: a fence (CCompositionSurfaceInfo::ProcessSurfaceUpdate 0x180070748)
    void *pFence;
    UINT64 value;
};
struct IDXGIDeviceDWM : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OpenFenceByHandle(HANDLE hFence, void *const *ppReserved, UINT reserved,
                                                        void **ppFence) = 0;
    virtual HRESULT STDMETHODCALLTYPE ReleaseResources(const DwmReleaseResource *pResources, UINT64 cResources) = 0;
    virtual HRESULT STDMETHODCALLTYPE CloseFence(void *pFence) = 0;
};

UINT U32(const BYTE *p)
{
    UINT u;
    memcpy(&u, p, sizeof(u));
    return u;
}

UINT64 U64(const BYTE *p)
{
    UINT64 u;
    memcpy(&u, p, sizeof(u));
    return u;
}

DCompSurfaces::Counts s_counts;
UINT s_cLogged;

void LogFailure(const wchar_t *pszWhat, HRESULT hr)
{
    ++s_counts.failed;
    if (s_cLogged++ < c_cMaxLogged)
        PlatformLog::Write(L"surfaces: %s failed 0x%08X", pszWhat, (UINT)hr);
}
}

namespace
{
// An update's buffer attributes that change what is drawn (DCompStream::SurfaceFormat).
struct Attributes
{
    UINT alphaMode;
    UINT rotation;                                  // DXGI_MODE_ROTATION
    UINT sourceMode;                                // 0: the source rectangle, rotation and matrix hold
    int rgSourceRect[4];
    float rgMatrix[6];                              // m11, m12, m21, m22, dx, dy
};
}

namespace DCompSurfaces
{
struct Surface
{
    LONG cRef;
    LUID luid;
    HANDLE hSurface;                                // our duplicate
    UINT64 binding;                                 // the binding the buffers are of; 0: none
    bool fSwapChain;                                // the binding is a swap chain's (else one buffer's)
    bool fUnsupported;                              // the binding has a type we do not open (YUV, single without handle)
    UINT alphaMode;                                 // the attributes' alpha mode the buffers were opened with
    CBitmapOfDeviceBitmaps *rgpBuffers[c_cMaxBuffers];  // references; nullptr: not opened
    UINT rgIndices[c_cMaxBuffers];                  // each buffer's realization: its index and adapter LUID (FindBuffer)
    UINT64 rgAdapters[c_cMaxBuffers];
    UINT cBuffers;
    UINT current;                                   // the buffer shown, or c_cMaxBuffers
    // A reference to the device the buffers are open on, or nullptr. The buffers' textures don't hold it (CD3DResource),
    // and its last Release destroys them: after a restart of the DWM, the first frame binds every surface before the
    // render target has made its device, so GetDevice makes it and the surface may be its only holder.
    CD3DDeviceLevel1 *pBufferDevice;
    Attributes attributes;                          // the shown update's
    CD3DDeviceLevel1 *pFenceDevice;                 // a reference: the device the swap chain's fence is open on
    void *pFence;                                   // its IDXGIDeviceDWM fence, or nullptr
    CMilCompositionSurfaceBitmapDuce **rgpListeners;    // no references
    UINT cListeners, cListenerSlots;
};
}

namespace
{
using DCompSurfaces::Surface;

Surface **s_rgpSurfaces;
UINT s_cSurfaces, s_cSurfaceSlots;

Surface *Find(LUID luid)
{
    for (UINT i = 0; i < s_cSurfaces; ++i)
    {
        Surface *p = *(s_rgpSurfaces + i);
        if (p->luid.LowPart == luid.LowPart && p->luid.HighPart == luid.HighPart)
            return p;
    }
    return nullptr;
}

// The device's IDXGIDeviceDWM, a reference; nullptr when the build names none or the device has none.
IDXGIDeviceDWM *QueryDeviceDwm(CD3DDeviceLevel1 *pDevice)
{
    const DCompStream::SurfaceFormat *pFormat = DCompStream::SurfacesForBuild(Platform::GetOsBuild());
    IDXGIDeviceDWM *pDeviceDwm = nullptr;
    if (!pFormat || IsEqualGUID(pFormat->iidDeviceDwm, GUID_NULL) ||
        FAILED(pDevice->GetD3DDeviceNoRef()->QueryInterface(pFormat->iidDeviceDwm, (void **)&pDeviceDwm)))
        return nullptr;
    return pDeviceDwm;
}

// 10240's CCompositionSurfaceInfo::CBindInfo::OpenGPUFence (0x18000DF88): the swap chain's fence, open on the device its
// buffers are. A failure leaves its fences to the kernel (10240 fails the binding).
void OpenFence(Surface *p, CD3DDeviceLevel1 *pDevice, HANDLE hFence)
{
    IDXGIDeviceDWM *pDeviceDwm = QueryDeviceDwm(pDevice);
    if (!pDeviceDwm)
        return;
    HRESULT hr = pDeviceDwm->OpenFenceByHandle(hFence, nullptr, 0, &p->pFence);
    pDeviceDwm->Release();
    if (FAILED(hr))
    {
        LogFailure(L"IDXGIDeviceDWM::OpenFenceByHandle", hr);
        p->pFence = nullptr;
        return;
    }
    pDevice->AddRef();
    p->pFenceDevice = pDevice;
}

// 10240's CBindInfo::CloseGPUFence (0x1800732C4).
void CloseFence(Surface *p)
{
    if (p->pFence)
    {
        if (IDXGIDeviceDWM *pDeviceDwm = QueryDeviceDwm(p->pFenceDevice))
        {
            pDeviceDwm->CloseFence(p->pFence);
            pDeviceDwm->Release();
        }
        p->pFence = nullptr;
    }
    if (p->pFenceDevice)
        p->pFenceDevice->Release();
    p->pFenceDevice = nullptr;
}

// A taken update's fence, signalled on the GPU timeline (10240's ProcessSurfaceUpdate: IDXGIDeviceDWM::ReleaseResources
// with the fence its binding opened). False when the binding has no open fence or the call fails.
bool ReleaseFenceOnGpu(Surface *p, UINT64 fence)
{
    if (!p->pFence)
        return false;
    IDXGIDeviceDWM *pDeviceDwm = QueryDeviceDwm(p->pFenceDevice);
    if (!pDeviceDwm)
        return false;
    const DwmReleaseResource release = {0, p->pFence, fence};
    p->pFenceDevice->Enter();
    HRESULT hr = pDeviceDwm->ReleaseResources(&release, 1);
    p->pFenceDevice->Leave();
    pDeviceDwm->Release();
    if (FAILED(hr))
    {
        LogFailure(L"IDXGIDeviceDWM::ReleaseResources", hr);
        return false;
    }
    ++s_counts.fencesOnGpu;
    return true;
}

void ReleaseBuffers(Surface *p)
{
    CloseFence(p);
    for (UINT i = 0; i < p->cBuffers; ++i)
    {
        if (p->rgpBuffers[i])
            p->rgpBuffers[i]->Release();
        p->rgpBuffers[i] = nullptr;
        p->rgIndices[i] = 0;
        p->rgAdapters[i] = 0;
    }
    p->cBuffers = 0;
    p->current = c_cMaxBuffers;
    p->binding = 0;
    p->fSwapChain = false;
    p->fUnsupported = false;
    if (p->pBufferDevice)
        p->pBufferDevice->Release();
    p->pBufferDevice = nullptr;
}

// The buffers' device became unusable (CD3DDeviceLevel1::MarkUnusable: a display change, a lost device), which destroyed
// their textures with every resource of the device: what they draw is gone, and the render targets render with another
// device.
bool BuffersLost(const Surface *p)
{
    return p->pBufferDevice && FAILED(p->pBufferDevice->GetDeviceState());
}

void Destroy(Surface *p)
{
    for (UINT i = 0; i < s_cSurfaces; ++i)
    {
        if (*(s_rgpSurfaces + i) == p)
        {
            *(s_rgpSurfaces + i) = *(s_rgpSurfaces + s_cSurfaces - 1);
            --s_cSurfaces;
            break;
        }
    }
    ReleaseBuffers(p);
    if (p->hSurface)
        CloseHandle(p->hSurface);
    if (p->rgpListeners)
        WPF::g_pProcessHeap->Free(p->rgpListeners);
    WPF::g_pProcessHeap->Free(p);
}

// The device a binding's buffers open on, a reference: the composition's key (CSlaveHWndRenderTarget's) on the adapter
// the buffers are on, as 10240 opens each buffer on the device of its realization's adapter (CD3DDeviceManager::
// OpenSharedHandleAsD2DBitmap 0x180077550), and fails for an adapter it does not have (ValidateAdapterLuid 0x180077728).
// CD3DDeviceManager matches neither the window nor the flags.
// BUG FIX: every buffer was opened on the first display's device, whose OpenSharedResource1 refuses a buffer of another
// adapter (E_INVALIDARG): explorer's DirectUI dialogs (Critical Error, Shell_Dialog) render on WARP, the Basic Render
// Driver adapter, and showed white. On its own adapter's device the buffer is a device bitmap of that device, which
// Windows 7's pipeline draws on the display's device through system memory (CBitmapOfDeviceBitmaps::Lock reads it back),
// as 10240 copies it to a bitmap of the target's adapter (CD2DBitmapCache::GetBitmapInternalNoRef 0x180079BA0).
HRESULT GetDevice(CComposition *pComposition, UINT64 adapter, CD3DDeviceLevel1 **ppDevice)
{
    GUID key = {};
    memcpy(&key, &pComposition, sizeof(pComposition));
    LUID luid;
    memcpy(&luid, &adapter, sizeof(luid));
    CD3DDeviceManager *pManager = CD3DDeviceManager::Get();
    HRESULT hr = pManager->GetD3DDeviceCreationParams(key, nullptr, 0x10, luid, ppDevice);
    CD3DDeviceManager::Release();
    if (FAILED(hr))
        LogFailure(L"the device", hr);
    return hr;
}

// A buffer's texture, opened from its NT handle on the device (Qd1: the D3D10.1 device is a D3D11 device, whose
// OpenSharedResource1 takes the handle; the texture is an ID3D10Texture2D too), as a device bitmap. The handle stays
// the caller's.
HRESULT OpenBuffer(CD3DDeviceLevel1 *pDevice, HANDLE hBuffer, UINT alphaMode, CBitmapOfDeviceBitmaps **ppBitmap)
{
    ID3D11Device1 *pDevice11 = nullptr;
    ID3D11Texture2D *pTexture11 = nullptr;
    ID3D10Texture2D *pTexture = nullptr;
    CD3DVidMemOnlyTexture *pVidMem = nullptr;
    CBitmapOfDeviceBitmaps *pBitmap = nullptr;
    CHwBitmapCache *pCache = nullptr;
    CHwDeviceBitmapColorSource *pSource = nullptr;
    D3D10_TEXTURE2D_DESC desc;

    pDevice->Enter();
    HRESULT hr = pDevice->GetD3DDeviceNoRef()->QueryInterface(__uuidof(ID3D11Device1), (void **)&pDevice11);
    if (SUCCEEDED(hr))
        hr = pDevice11->OpenSharedResource1(hBuffer, __uuidof(ID3D11Texture2D), (void **)&pTexture11);
    if (SUCCEEDED(hr))
        hr = pTexture11->QueryInterface(__uuidof(ID3D10Texture2D), (void **)&pTexture);
    if (SUCCEEDED(hr))
    {
        pTexture->GetDesc(&desc);
        hr = CD3DVidMemOnlyTexture::Create(pTexture, false, pDevice, &pVidMem);
    }
    if (SUCCEEDED(hr))
        hr = CBitmapOfDeviceBitmaps::Create(desc.Width, desc.Height, desc.Format, alphaMode != c_alphaStraight,
                                            ColorSpace_sRGB, &pBitmap);
    if (SUCCEEDED(hr))
        hr = CHwBitmapCache::GetCache(pDevice, pBitmap, nullptr, true, &pCache);
    if (SUCCEEDED(hr))
    {
        CMilRectU rcValid(0, 0, desc.Width, desc.Height);
        hr = pCache->CreateColorSourceForTexture(desc.Format, 0, DisplayId::None, rcValid, pVidMem, &pSource);
        if (SUCCEEDED(hr))
            hr = pBitmap->SetDeviceBitmapColorSource(0, DisplayId::None, pSource->m_hSharedHandle, pSource);
        if (SUCCEEDED(hr))
        {
            pBitmap->AddUpdateRect(pSource->m_hSharedHandle, rcValid);
            *ppBitmap = pBitmap;
            pBitmap = nullptr;
            ++s_counts.buffersOpened;
        }
    }
    pDevice->Leave();
    if (FAILED(hr))
        LogFailure(L"opening a buffer", hr);

    if (pSource)
        pSource->Release();
    if (pCache)
        pCache->Release();
    if (pBitmap)
        pBitmap->Release();
    if (pVidMem)
        pVidMem->Release();
    if (pTexture)
        pTexture->Release();
    if (pTexture11)
        pTexture11->Release();
    if (pDevice11)
        pDevice11->Release();
    return hr;
}

// The surface's buffers for a binding (10240 dwmcore CCompositionSurfaceInfo::CBindInfo::Initialize 0x1800737E0): one
// buffer, whose realization the binding holds, or a swap chain's, whose handles OpenSwapChainHandleInfo gives; each with
// its realization's index and adapter, and opened on that adapter's device (GetDevice). Every handle the kernel opened in
// this process is closed here. A failure leaves no binding, as 10240's: the next update binds again.
HRESULT Bind(Surface *p, CComposition *pComposition, const DCompStream::SurfaceFormat &f, UINT64 binding,
             UINT alphaMode)
{
    ReleaseBuffers(p);
    ++s_counts.bindings;

    CD3DDeviceLevel1 *pDevice = nullptr;
    BYTE *pInfo = static_cast<BYTE *>(WPF::g_pProcessHeap->AllocClear(f.cbBinding + f.cbSwapChainHandles));
    HRESULT hr = E_OUTOFMEMORY;
    if (pInfo)
    {
        if (f.fBindingByAddress)
        {
            PFN_QueryBindingByAddr pfn = PLATFORM_CALL(QueryCompositionSurfaceBinding, PFN_QueryBindingByAddr);
            hr = pfn ? pfn(p->hSurface, &binding, pInfo) : E_NOTIMPL;
        }
        else
        {
            PFN_QueryBinding pfn = PLATFORM_CALL(QueryCompositionSurfaceBinding, PFN_QueryBinding);
            hr = pfn ? pfn(p->hSurface, binding, pInfo) : E_NOTIMPL;
        }
    }
    if (FAILED(hr))
    {
        LogFailure(L"QueryCompositionSurfaceBinding", hr);
        goto Done;
    }

    {
        UINT type = U32(pInfo + f.ibBindingType);
        const BYTE *pBuffers = pInfo + f.ibBuffers;
        if (type == f.bindingSingle)
        {
            HANDLE hBuffer = reinterpret_cast<HANDLE>(U64(pBuffers + f.ibRealizationHandle));
            p->rgIndices[0] = U32(pBuffers + f.ibRealizationIndex);
            p->rgAdapters[0] = U64(pBuffers + f.ibRealizationAdapter);
            p->cBuffers = 1;
            if (U32(pBuffers) != f.typeDxHandle || !hBuffer)
            {
                ++s_counts.unsupported;
                p->fUnsupported = true;
            }
            else
            {
                hr = GetDevice(pComposition, p->rgAdapters[0], &pDevice);
                if (SUCCEEDED(hr))
                    hr = OpenBuffer(pDevice, hBuffer, alphaMode, &p->rgpBuffers[0]);
            }
            if (hBuffer)
                CloseHandle(hBuffer);
        }
        else if (type == f.bindingSwapChain ||
                 (f.bindingCompositionSwapChain && type == f.bindingCompositionSwapChain))
        {
            if (f.bindingCompositionSwapChain && type == f.bindingCompositionSwapChain &&
                f.ibCompositionSwapChainStatsHandle != DCompStream::c_ibNone)
            {
                HANDLE hStats = reinterpret_cast<HANDLE>(U64(pInfo + f.ibCompositionSwapChainStatsHandle));
                if (hStats && hStats != INVALID_HANDLE_VALUE)
                    CloseHandle(hStats);
            }
            UINT cBuffers = U32(pBuffers + f.ibSwapChainCount);
            if ((f.ibSwapChainType != DCompStream::c_ibNone && U32(pBuffers + f.ibSwapChainType) != f.typeDxHandle) ||
                !cBuffers)
            {
                ++s_counts.unsupported;
                p->fUnsupported = true;
            }
            else
            {
                // The device of the first buffer's adapter: the client's device made them all.
                hr = GetDevice(pComposition, U64(pBuffers + f.ibSwapChainBuffers + f.ibSwapChainBufferAdapter),
                               &pDevice);
                if (FAILED(hr))
                    goto Done;
                p->fSwapChain = true;
                BYTE *pHandles = pInfo + f.cbBinding;
                if (f.fBindingByAddress)
                {
                    PFN_OpenSwapChainHandlesByAddr pfn =
                        PLATFORM_CALL(OpenCompositionSurfaceSwapChainHandleInfo, PFN_OpenSwapChainHandlesByAddr);
                    hr = pfn ? pfn(p->hSurface, &binding, pHandles) : E_NOTIMPL;
                }
                else
                {
                    PFN_OpenSwapChainHandles pfn =
                        PLATFORM_CALL(OpenCompositionSurfaceSwapChainHandleInfo, PFN_OpenSwapChainHandles);
                    hr = pfn ? pfn(p->hSurface, binding, pHandles) : E_NOTIMPL;
                }
                if (FAILED(hr))
                {
                    LogFailure(L"OpenCompositionSurfaceSwapChainHandleInfo", hr);
                    goto Done;
                }
                if (f.ibSwapChainFence != DCompStream::c_ibNone)
                {
                    HANDLE hFence = reinterpret_cast<HANDLE>(U64(pHandles + f.ibSwapChainFence));
                    if (hFence)
                    {
                        OpenFence(p, pDevice, hFence);
                        CloseHandle(hFence);
                    }
                }
                UINT cHandles = U32(pHandles + f.ibSwapChainHandleCount);
                if (cHandles > f.cMaxSwapChainHandles)
                    cHandles = f.cMaxSwapChainHandles;
                for (UINT i = 0; i < cHandles; ++i)
                {
                    HANDLE hBuffer = reinterpret_cast<HANDLE>(U64(pHandles + f.ibSwapChainHandles + 8 * i));
                    if (i < c_cMaxBuffers)
                    {
                        p->rgIndices[i] = i;
                        if (i < cBuffers && i < f.cMaxSwapChainHandles)
                            p->rgAdapters[i] = U64(pBuffers + f.ibSwapChainBuffers + f.cbSwapChainBuffer * i +
                                                   f.ibSwapChainBufferAdapter);
                        if (hBuffer && SUCCEEDED(hr))       // a failure fails the binding; the handles still close
                            hr = OpenBuffer(pDevice, hBuffer, alphaMode, &p->rgpBuffers[i]);
                    }
                    if (hBuffer)
                        CloseHandle(hBuffer);
                }
                p->cBuffers = cHandles < c_cMaxBuffers ? cHandles : c_cMaxBuffers;
            }
        }
        else
        {
            ++s_counts.unsupported;
            p->fUnsupported = true;
        }
    }

Done:
    if (pInfo)
        WPF::g_pProcessHeap->Free(pInfo);
    if (FAILED(hr))
    {
        ReleaseBuffers(p);
    }
    else
    {
        p->binding = binding;
        p->alphaMode = alphaMode;
        p->pBufferDevice = pDevice;     // BUG FIX: released here before, which could destroy the buffers just opened
        pDevice = nullptr;
    }
    if (pDevice)
        pDevice->Release();
    for (UINT i = 0; i < p->cBuffers && i < c_cMaxBuffers; ++i)
    {
        UINT width = 0, height = 0;
        if (p->rgpBuffers[i])
            p->rgpBuffers[i]->GetSize(&width, &height);
        DCompDump::TraceLine(L"surface %08X:%08X bind %llX (0x%08X): buffer %u index %u adapter %llX %ux%u",
                             p->luid.HighPart, p->luid.LowPart, binding, (UINT)hr, i, p->rgIndices[i],
                             p->rgAdapters[i], width, height);
    }
    return hr;
}

// The buffer an update names: on 10240 by its realization's index and adapter (FindRealizationNoRef 0x180073248, for a
// DX handle); on 19041 by its index alone (EnsureRealization 0x18009D3A4). c_cMaxBuffers when none.
UINT FindBuffer(const Surface *p, const DCompStream::SurfaceFormat &f, const BYTE *pRecord)
{
    if (f.ibRealization == DCompStream::c_ibNone)
    {
        UINT index = U32(pRecord + f.ibUpdateIndex);
        for (UINT i = 0; i < p->cBuffers; ++i)
        {
            if (p->rgpBuffers[i] && p->rgIndices[i] == index)
                return i;
        }
        return c_cMaxBuffers;
    }
    const BYTE *pRealization = pRecord + f.ibRealization;
    if (U32(pRealization) != f.typeDxHandle)
        return c_cMaxBuffers;
    UINT index = U32(pRealization + f.ibRealizationIndex);
    UINT64 adapter = U64(pRealization + f.ibRealizationAdapter);
    for (UINT i = 0; i < p->cBuffers; ++i)
    {
        if (p->rgpBuffers[i] && p->rgIndices[i] == index && p->rgAdapters[i] == adapter)
            return i;
    }
    return c_cMaxBuffers;
}

// prcDirty: the part of the shown buffer that changed, in its pixels; nullptr: what the surface shows changed.
void Notify(Surface *p, const CMilRectF *prcDirty)
{
    for (UINT i = 0; i < p->cListeners; ++i)
        (*(p->rgpListeners + i))->OnSurfaceUpdated(prcDirty);
}

Attributes ReadAttributes(const DCompStream::SurfaceFormat &f, const BYTE *pRecord, bool fSwapChainAttributes)
{
    const BYTE *pb = pRecord + f.ibAttributes;
    Attributes a;
    a.alphaMode = U32(pb);
    a.rotation = U32(pb + f.ibRotation);
    a.sourceMode = f.ibSourceMode != DCompStream::c_ibNone ? U32(pb + f.ibSourceMode)
                                                           : (fSwapChainAttributes ? 0u : 1u);
    memcpy(a.rgSourceRect, pb + f.ibSourceRect, sizeof(a.rgSourceRect));
    memcpy(a.rgMatrix, pb + f.ibMatrix, sizeof(a.rgMatrix));
    return a;
}

// The part of an update's buffer that changed: its dirty region's box and the rectangle a scroll filled, within the
// buffer. False when the update names no region (0, or 1 for the whole buffer, as 10240's UpdateRenderingRealization
// 0x18006FFD0 takes them).
bool GetDirtyRect(const DCompStream::SurfaceFormat &f, const BYTE *pRecord, UINT width, UINT height, CMilRectF *prc)
{
    HRGN hrgnDirty = reinterpret_cast<HRGN>(U64(pRecord + f.ibDirtyRegion));
    RECT rcBox;
    if ((UINT_PTR)hrgnDirty < 2 || GetRgnBox(hrgnDirty, &rcBox) == ERROR)
        return false;
    CMilRectF rc(static_cast<float>(rcBox.left), static_cast<float>(rcBox.top), static_cast<float>(rcBox.right),
                 static_cast<float>(rcBox.bottom));
    if (U32(pRecord + f.ibScroll))
    {
        int rgScroll[4];
        memcpy(rgScroll, pRecord + f.ibScroll + 4, sizeof(rgScroll));
        rc.Union(CMilRectF(static_cast<float>(rgScroll[0]), static_cast<float>(rgScroll[1]),
                           static_cast<float>(rgScroll[2]), static_cast<float>(rgScroll[3])));
    }
    rc.Intersect(CMilRectF(0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height)));
    *prc = rc;
    return true;
}
}

DCompSurfaces::Surface *DCompSurfaces::Resolve(HANDLE hSurface)
{
    PFN_ValidateHandle pfn = PLATFORM_CALL(ValidateCompositionSurfaceHandle, PFN_ValidateHandle);
    LUID luid = {};
    if (!hSurface || !pfn)
        return nullptr;
    HRESULT hr = pfn(hSurface, &luid);
    if (FAILED(hr))
    {
        LogFailure(L"ValidateCompositionSurfaceHandle", hr);
        return nullptr;
    }
    ++s_counts.resolved;
    if (Surface *p = Find(luid))
    {
        ++p->cRef;
        return p;
    }

    if (s_cSurfaces == s_cSurfaceSlots)
    {
        UINT cSlots = s_cSurfaceSlots ? s_cSurfaceSlots * 2 : 32;
        void *pv = WPF::g_pProcessHeap->AllocClear(sizeof(Surface *) * cSlots);
        if (!pv)
            return nullptr;
        if (s_rgpSurfaces)
        {
            memcpy(pv, s_rgpSurfaces, sizeof(Surface *) * s_cSurfaces);
            WPF::g_pProcessHeap->Free(s_rgpSurfaces);
        }
        s_rgpSurfaces = static_cast<Surface **>(pv);
        s_cSurfaceSlots = cSlots;
    }
    Surface *p = static_cast<Surface *>(WPF::g_pProcessHeap->AllocClear(sizeof(Surface)));
    if (!p)
        return nullptr;
    // The kernel's handle is its sender's (KernelFrame closes it after the command): the surface keeps a copy of its own.
    if (!DuplicateHandle(GetCurrentProcess(), hSurface, GetCurrentProcess(), &p->hSurface, 0, FALSE,
                         DUPLICATE_SAME_ACCESS))
    {
        LogFailure(L"DuplicateHandle", HRESULT_FROM_WIN32(GetLastError()));
        WPF::g_pProcessHeap->Free(p);
        return nullptr;
    }
    p->cRef = 1;
    p->luid = luid;
    p->current = c_cMaxBuffers;
    *(s_rgpSurfaces + s_cSurfaces) = p;
    ++s_cSurfaces;
    return p;
}

void DCompSurfaces::AddRef(Surface *pSurface)
{
    ++pSurface->cRef;
}

void DCompSurfaces::Release(Surface *pSurface)
{
    if (--pSurface->cRef == 0)
        Destroy(pSurface);
}

IMILBitmapSource *DCompSurfaces::GetBitmapNoRef(Surface *pSurface)
{
    if (pSurface->current >= pSurface->cBuffers || !pSurface->rgpBuffers[pSurface->current])
        return nullptr;
    return pSurface->rgpBuffers[pSurface->current]->GetIMILBitmap();
}

// 10240's CDxHandleBitmapRealization::GetTransform (0x180046F30): translate, then rotate (CBaseMatrix::Rotate90
// 0x180123E00 takes (x, y) to (-y, x), Rotate270 0x180123D88 to (y, -x)) back into the part's box, then the matrix.
void DCompSurfaces::GetShownPart(Surface *pSurface, CMilRectF *prcSource, CMILMatrix *pBufferToSurface)
{
    pBufferToSurface->SetToIdentity();
    *prcSource = CMilRectF(0.0f, 0.0f, 0.0f, 0.0f);
    IMILBitmapSource *pBitmap = GetBitmapNoRef(pSurface);
    UINT width = 0, height = 0;
    if (!pBitmap || FAILED(pBitmap->GetSize(&width, &height)))
        return;
    *prcSource = CMilRectF(0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height));
    const Attributes &a = pSurface->attributes;
    if (a.sourceMode)
        return;
    const int *rc = a.rgSourceRect;
    if (rc[2] > rc[0] && rc[3] > rc[1])
    {
        *prcSource = CMilRectF(static_cast<float>(rc[0]), static_cast<float>(rc[1]), static_cast<float>(rc[2]),
                               static_cast<float>(rc[3]));
        pBufferToSurface->m[12] = -prcSource->left;
        pBufferToSurface->m[13] = -prcSource->top;
    }
    const float w = prcSource->right - prcSource->left, h = prcSource->bottom - prcSource->top;
    CMILMatrix rotation;
    rotation.SetToIdentity();
    switch (a.rotation)
    {
    case DXGI_MODE_ROTATION_ROTATE90:       // (y, w - x)
        rotation.m[0] = 0.0f, rotation.m[1] = -1.0f, rotation.m[4] = 1.0f, rotation.m[5] = 0.0f;
        rotation.m[13] = w;
        break;
    case DXGI_MODE_ROTATION_ROTATE180:      // (w - x, h - y)
        rotation.m[0] = -1.0f, rotation.m[5] = -1.0f;
        rotation.m[12] = w, rotation.m[13] = h;
        break;
    case DXGI_MODE_ROTATION_ROTATE270:      // (h - y, x)
        rotation.m[0] = 0.0f, rotation.m[1] = 1.0f, rotation.m[4] = -1.0f, rotation.m[5] = 0.0f;
        rotation.m[12] = h;
        break;
    }
    pBufferToSurface->Multiply(rotation);
    CMILMatrix matrix;
    matrix.SetToIdentity();
    matrix.m[0] = a.rgMatrix[0], matrix.m[1] = a.rgMatrix[1];
    matrix.m[4] = a.rgMatrix[2], matrix.m[5] = a.rgMatrix[3];
    matrix.m[12] = a.rgMatrix[4], matrix.m[13] = a.rgMatrix[5];
    if (!(a.rgMatrix[0] == 0.0f && a.rgMatrix[1] == 0.0f && a.rgMatrix[2] == 0.0f && a.rgMatrix[3] == 0.0f))
        pBufferToSurface->Multiply(matrix);
}

bool DCompSurfaces::IsSwapChain(Surface *pSurface)
{
    return pSurface->binding && pSurface->fSwapChain;
}

bool DCompSurfaces::IsOpaque(Surface *pSurface)
{
    return GetBitmapNoRef(pSurface) && (!pSurface->attributes.alphaMode || pSurface->attributes.alphaMode == c_alphaIgnore);
}

HRESULT DCompSurfaces::AddListener(Surface *pSurface, CMilCompositionSurfaceBitmapDuce *pListener)
{
    if (pSurface->cListeners == pSurface->cListenerSlots)
    {
        UINT cSlots = pSurface->cListenerSlots ? pSurface->cListenerSlots * 2 : 4;
        void *pv = WPF::g_pProcessHeap->AllocClear(sizeof(CMilCompositionSurfaceBitmapDuce *) * cSlots);
        if (!pv)
            return E_OUTOFMEMORY;
        if (pSurface->rgpListeners)
        {
            memcpy(pv, pSurface->rgpListeners, sizeof(CMilCompositionSurfaceBitmapDuce *) * pSurface->cListeners);
            WPF::g_pProcessHeap->Free(pSurface->rgpListeners);
        }
        pSurface->rgpListeners = static_cast<CMilCompositionSurfaceBitmapDuce **>(pv);
        pSurface->cListenerSlots = cSlots;
    }
    *(pSurface->rgpListeners + pSurface->cListeners) = pListener;
    ++pSurface->cListeners;
    return S_OK;
}

void DCompSurfaces::RemoveListener(Surface *pSurface, CMilCompositionSurfaceBitmapDuce *pListener)
{
    for (UINT i = 0; i < pSurface->cListeners; ++i)
    {
        if (*(pSurface->rgpListeners + i) == pListener)
        {
            *(pSurface->rgpListeners + i) = *(pSurface->rgpListeners + pSurface->cListeners - 1);
            --pSurface->cListeners;
            return;
        }
    }
}

namespace
{
// One update record on its surface, as 10240's CCompositionSurfaceInfo::ProcessSurfaceUpdate (0x180070748) takes it:
// - a binding other than the surface's drops the surface's buffers, and shows nothing until a realization is found; a
//   binding of 0 leaves it so;
// - the realization is the buffer of its index and adapter; one that no buffer has binds again and looks again
//   (FindRealization 0x180070618), and one still not found shows nothing;
// - the shown buffer gets the dirty region's box (the whole buffer without one), and the listeners are told: of that box
//   and the rectangle a scroll filled when the buffer and its attributes are the ones shown before (CCompositionSurfaceBitmap::
//   NotifyUpdate 0x180070C60), else of a new picture.
// A realization of a type this layer does not open (system memory, YUV) shows nothing and binds nothing. Buffers are opened
// for one alpha mode: an update with another binds again. Returns whether the update shows a buffer.
bool ApplyUpdate(Surface *p, CComposition *pComposition, const DCompStream::SurfaceFormat &f, const BYTE *pRecord,
                 bool fQueried)
{
    const UINT previous = p->current < p->cBuffers && p->rgpBuffers[p->current] ? p->current : c_cMaxBuffers;
    const UINT64 previousBinding = p->binding;
    const UINT alphaMode = U32(pRecord + f.ibAttributes);
    UINT64 binding = U64(pRecord + f.ibBinding);
    bool fRebound = false;
    if (binding != p->binding || alphaMode != p->alphaMode || BuffersLost(p))
    {
        ReleaseBuffers(p);
        fRebound = true;
    }

    UINT shown = c_cMaxBuffers;
    if (binding && f.ibRealization != DCompStream::c_ibNone && U32(pRecord + f.ibRealization) != f.typeDxHandle)
    {
        ++s_counts.unsupported;
    }
    else if (binding && !p->fUnsupported)
    {
        shown = p->binding ? FindBuffer(p, f, pRecord) : c_cMaxBuffers;
        if (shown == c_cMaxBuffers && SUCCEEDED(Bind(p, pComposition, f, binding, alphaMode)) && !p->fUnsupported)
        {
            fRebound = true;
            shown = FindBuffer(p, f, pRecord);
        }
    }

    // Read after Bind: on 19041 (ibSourceMode == c_ibNone) the source rectangle, rotation and matrix hold for a swap
    // chain of more than one buffer only (DComp19041.inl).
    const Attributes attributes = ReadAttributes(f, pRecord, p->fSwapChain && p->cBuffers > 1);
    CMilRectF rcDirty;
    bool fDirtyRect = false;
    if (shown < c_cMaxBuffers)
    {
        CBitmapOfDeviceBitmaps *pBitmap = p->rgpBuffers[shown];
        UINT width = 0, height = 0;
        pBitmap->GetSize(&width, &height);
        fDirtyRect = GetDirtyRect(f, pRecord, width, height, &rcDirty);
        CMilRectU rcUpdate(0, 0, width, height);
        if (fDirtyRect && !rcDirty.IsEmpty())
            rcUpdate = CMilRectU(static_cast<UINT>(rcDirty.left), static_cast<UINT>(rcDirty.top),
                                 static_cast<UINT>(rcDirty.right), static_cast<UINT>(rcDirty.bottom));
        pBitmap->AddUpdateRect(nullptr, rcUpdate);
    }
    const bool fSamePicture =
        !fRebound && shown == previous && memcmp(&attributes, &p->attributes, sizeof(attributes)) == 0;
    p->current = shown;
    p->attributes = attributes;
    if (previous < c_cMaxBuffers || shown < c_cMaxBuffers)
        Notify(p, fSamePicture && fDirtyRect ? &rcDirty : nullptr);
    const UINT realizationType = f.ibRealization != DCompStream::c_ibNone ? U32(pRecord + f.ibRealization) : 0;
    const UINT realizationIndex = f.ibRealization != DCompStream::c_ibNone
                                      ? U32(pRecord + f.ibRealization + f.ibRealizationIndex)
                                      : U32(pRecord + f.ibUpdateIndex);
    const UINT64 realizationAdapter =
        f.ibRealization != DCompStream::c_ibNone ? U64(pRecord + f.ibRealization + f.ibRealizationAdapter) : 0;
    DCompDump::TraceLine(L"surface %08X:%08X %s: binding %llX (had %llX), realization %u index %u adapter %llX, alpha %u "
                         L"source %u %d,%d,%d,%d rotation %u; %u buffers, shown %u (was %u)%s%s, %u listeners",
                         p->luid.HighPart, p->luid.LowPart, fQueried ? L"queried" : L"update", binding, previousBinding,
                         realizationType, realizationIndex, realizationAdapter, attributes.alphaMode,
                         attributes.sourceMode, attributes.rgSourceRect[0], attributes.rgSourceRect[1],
                         attributes.rgSourceRect[2], attributes.rgSourceRect[3], attributes.rotation, p->cBuffers,
                         shown, previous, fRebound ? L" rebound" : L"", fDirtyRect ? L" dirty" : L"", p->cListeners);
    return shown < c_cMaxBuffers;
}

// An update's GPU fence goes back to its client (CSM_SURFACE_UPDATE +256). A taken update's goes on the GPU timeline
// (ReleaseFenceOnGpu); 10240's dwmcore asks the kernel to signal it when the update fails (its loop over the frame's
// updates, CCrossThreadComposition 0x1800A9D4D: SignalGpuFenceInFrame), and so does ours, and when the binding has no fence
// open on its device. Unreleased, a client that waits for its buffer would wait for ever.
void ReleaseFence(UINT64 frameId, LUID luid, UINT64 binding, UINT64 fence)
{
    PFN_SignalGpuFenceInFrame pfn = PLATFORM_CALL(SignalGpuFenceInFrame, PFN_SignalGpuFenceInFrame);
    HRESULT hr = pfn ? pfn(frameId, luid, binding, fence) : E_NOTIMPL;
    if (FAILED(hr))
        LogFailure(L"SignalGpuFenceInFrame", hr);
    else
        ++s_counts.fencesReleased;
}
}

// 10240 dwmcore's loop over the frame's updates (CCrossThreadComposition, before CCompositionSurfaceInfo::
// ProcessSurfaceUpdate 0x180070748): each record on the surface of its LUID (ApplyUpdate), its fence released (an
// unknown surface is a failed update, whose fence 10240 releases through the kernel too). The region is deleted for every
// record, as 10240's does.
void DCompSurfaces::ProcessUpdates(CComposition *pComposition, const DCompStream::SurfaceFormat &f,
                                   const BYTE *pRecords, UINT cUpdates, UINT64 frameId)
{
    for (UINT i = 0; i < cUpdates; ++i)
    {
        const BYTE *pRecord = pRecords + static_cast<SIZE_T>(f.cbUpdate) * i;
        ++s_counts.updates;
        HRGN hrgnDirty = reinterpret_cast<HRGN>(U64(pRecord + f.ibDirtyRegion));

        LUID luid;
        memcpy(&luid, pRecord + f.ibLuid, sizeof(luid));
        Surface *p = pComposition ? Find(luid) : nullptr;
        bool fTaken = false;
        if (!p)
            ++s_counts.unknownSurface;
        else
            fTaken = ApplyUpdate(p, pComposition, f, pRecord, false);
        if ((UINT_PTR)hrgnDirty >= 2)
            DeleteObject(hrgnDirty);
        if (f.ibFence != DCompStream::c_ibNone)
        {
            if (UINT64 fence = U64(pRecord + f.ibFence))
            {
                ++s_counts.fences;
                if (fTaken && ReleaseFenceOnGpu(p, fence))
                    ++s_counts.fencesReleased;
                else
                    ReleaseFence(frameId, luid, U64(pRecord + f.ibBinding), fence);
            }
        }
    }
}

// 10240's CCompositionSurfaceInfo::QueryRenderingRealization (0x1800705A4), 19041's CGlobalCompositionSurfaceInfo::
// QueryRenderingRealization (0x1800BF390), when its bitmap finds no rendering realization: the kernel's record of the
// buffer the surface shows now, applied as an update when it names one (a realization type on 10240, a binding != 0 on
// 19041). 19041's query may open a dirty region in this process, deleted here.
void DCompSurfaces::EnsureShown(Surface *p, CComposition *pComposition)
{
    if (!p || !pComposition || (p->current < p->cBuffers && p->rgpBuffers[p->current]))
        return;
    PFN_QueryRenderingRealization pfn =
        PLATFORM_CALL(QueryCompositionSurfaceRenderingRealization, PFN_QueryRenderingRealization);
    const DCompStream::SurfaceFormat *pFormat = DCompStream::SurfacesForBuild(Platform::GetOsBuild());
    BYTE rgbRecord[512] = {};
    if (!pfn || !pFormat || pFormat->cbUpdate > sizeof(rgbRecord))
        return;
    const DCompStream::SurfaceFormat &f = *pFormat;
    HRESULT hr = pfn(p->hSurface, rgbRecord);
    if (FAILED(hr))
    {
        LogFailure(L"QueryCompositionSurfaceRenderingRealization", hr);
        return;
    }
    ++s_counts.queried;
    HRGN hrgnDirty = reinterpret_cast<HRGN>(U64(rgbRecord + f.ibDirtyRegion));
    bool fHasBuffer = f.ibRealization != DCompStream::c_ibNone ? (U32(rgbRecord + f.ibRealization) != 0)
                                                               : (U64(rgbRecord + f.ibBinding) != 0);
    if (fHasBuffer)
        ApplyUpdate(p, pComposition, f, rgbRecord, true);
    else
        DCompDump::TraceLine(L"surface %08X:%08X queried: no realization", p->luid.HighPart, p->luid.LowPart);
    if ((UINT_PTR)hrgnDirty >= 2)
        DeleteObject(hrgnDirty);
}

// PORT10: buffers whose device became unusable are opened again on the composition's device now, from the kernel's
// record of what each surface shows (EnsureShown), and their listeners redraw. 10240's surface info drops its binding
// when a device resource becomes invalid and tells its listeners (CCompositionSurfaceInfo::NotifyInvalidResource
// 0x18008A340: CBindInfo::Reset), and its bitmap asks the kernel again when drawn (CCompositionSurfaceBitmap::
// EnsureBitmapRealization 0x180070E58). Without this, a surface with no update since would show nothing, and keep the
// lost device alive through pBufferDevice.
void DCompSurfaces::RecoverLostBuffers(CComposition *pComposition)
{
    for (UINT i = 0; i < s_cSurfaces; ++i)
    {
        Surface *p = *(s_rgpSurfaces + i);
        if (!BuffersLost(p))
            continue;
        ++s_counts.recovered;
        DCompDump::TraceLine(L"surface %08X:%08X: its buffers' device is lost", p->luid.HighPart, p->luid.LowPart);
        ReleaseBuffers(p);
        EnsureShown(p, pComposition);
        if (p->current >= p->cBuffers)
            Notify(p, nullptr);         // nothing to show now: what it showed goes
    }
}

// PORT10: a device only buffers use, one of an adapter without outputs (WARP's, the Basic Render Driver), ends a frame here,
// as a render target ends one on the device it renders with (CHwDisplayRenderTarget::AdvanceFrame): what was released on it
// is destroyed (CD3DResourceManager::DestroyResources). Among it are the textures of the buffers a binding dropped
// (ReleaseBuffers), which would otherwise stay, with the client's buffers open, for as long as the device lives.
void DCompSurfaces::AdvanceBufferDevices()
{
    static UINT s_frame;
    ++s_frame;
    for (UINT i = 0; i < s_cSurfaces; ++i)
    {
        CD3DDeviceLevel1 *pDevice = (*(s_rgpSurfaces + i))->pBufferDevice;
        if (pDevice && !pDevice->GetAdapterNoRef()->GetOutputCount())
        {
            pDevice->Enter();
            pDevice->AdvanceFrame(s_frame);     // once a frame, however many surfaces share the device
            pDevice->Leave();
        }
    }
}

const DCompSurfaces::Counts &DCompSurfaces::GetCounts()
{
    return s_counts;
}

void DCompSurfaces::LogCounts()
{
    PlatformLog::Write(L"surfaces: %u live, %llu resolved; %llu updates (%llu of unknown surfaces), %llu bindings, %llu "
                       L"buffers opened, %llu failures, %llu with a fence (%llu released, %llu on the GPU), %llu "
                       L"unsupported, %llu queried, %llu opened again after a lost device",
                       s_cSurfaces, s_counts.resolved, s_counts.updates, s_counts.unknownSurface, s_counts.bindings,
                       s_counts.buffersOpened, s_counts.failed, s_counts.fences, s_counts.fencesReleased,
                       s_counts.fencesOnGpu, s_counts.unsupported, s_counts.queried, s_counts.recovered);
}

void DCompSurfaces::Reset()
{
    while (s_cSurfaces)
        Destroy(*s_rgpSurfaces);
    if (s_rgpSurfaces)
        WPF::g_pProcessHeap->Free(s_rgpSurfaces);
    s_rgpSurfaces = nullptr;
    s_cSurfaceSlots = 0;
    memset(&s_counts, 0, sizeof(s_counts));
    s_cLogged = 0;
}
