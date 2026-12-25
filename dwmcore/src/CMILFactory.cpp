// docs/CMILFactory.md

#include "CMILFactory.h"
#include "CD3DDeviceManager.h"
#include "CDesktopRenderTarget.h"
#include "CDisplayManager.h"
#include "CDisplaySet.h"
#include "Instrumentation.h"
#include <wincodec.h>

// windowscodecs.dll (the SDK headers do not declare it).
extern "C" HRESULT WINAPI WICCreateImagingFactory_Proxy(UINT SDKVersion, IWICImagingFactory **ppFactory);

const IID IID_IMILCoreFactory = { 0x1D52198E, 0xA19C, 0x467A, { 0x8F, 0x96, 0xC1, 0x45, 0xEA, 0x15, 0xEC, 0x1D } };

// 0x7FF4E0FFD28 CMILFactory::CMILFactory
CMILFactory::CMILFactory()
{
    m_lock.m_fInitialized = false;
    CD3DDeviceManager::Get();
    m_pWICFactory = nullptr;
}

// 0x7FF4E11971C CMILFactory::~CMILFactory
// 0x7FF4E1196D0 [thunk]:CMILFactory::`vector deleting destructor'`adjustor{8}'
CMILFactory::~CMILFactory()
{
    CD3DDeviceManager::Release();
    if (m_pWICFactory)
    {
        m_pWICFactory->Release();
        m_pWICFactory = nullptr;
    }
    if (m_lock.m_fInitialized)
    {
        DeleteCriticalSection(&m_lock.m_cs);
        m_lock.m_fInitialized = false;
    }
}

// 0x7FF4E1001F0 CMILFactory::Create
HRESULT CMILFactory::Create(CMILFactory **ppFactory)
{
    CMILFactory *pFactory = HeapNew<CMILFactory>();
    if (!pFactory)
    {
        DoStackCapture(E_OUTOFMEMORY, 84);
        return E_OUTOFMEMORY;
    }
    pFactory->AddRef();
    HRESULT hr = pFactory->Init();
    if (FAILED(hr))
    {
        DoStackCapture(hr, 87);
    }
    else
    {
        *ppFactory = pFactory;
        pFactory = nullptr;
    }
    if (pFactory)
        pFactory->Release();
    return hr;
}

// 0x7FF4E100274 CMILFactory::Init
HRESULT CMILFactory::Init()
{
    HRESULT hr = m_lock.Init();
    if (FAILED(hr))
    {
        DoStackCapture(hr, 144);
        return hr;
    }
    hr = WICCreateImagingFactory_Proxy(WINCODEC_SDK_VERSION1, &m_pWICFactory);
    if (FAILED(hr))
        DoStackCapture(hr, 146);
    return hr;
}

// 0x7FF4E140930 CMILFactory::QueryInterface
HRESULT CMILFactory::QueryInterface(REFIID riid, void **ppv)
{
    return InternalQueryInterface(riid, ppv);
}

// 0x7FF4E0B1274 CMILFactory::AddRef
ULONG CMILFactory::AddRef()
{
    return InternalAddRef();
}

// 0x7FF4E0B1284 CMILGroupNotificationTransport::Release (folded)
ULONG CMILFactory::Release()
{
    return InternalRelease();
}

// 0x7FF4E1408C8 CMILFactory::HrFindInterface
HRESULT CMILFactory::HrFindInterface(REFIID riid, void **ppv)
{
    if (!ppv)
        return E_INVALIDARG;
    if (riid != IID_IMILCoreFactory)
        return E_NOINTERFACE;
    *ppv = static_cast<IMILCoreFactory *>(this);
    return S_OK;
}

// 0x7FF4E0FBD5C HrValidateInitializeCall
static HRESULT HrValidateInitializeCall(HWND hwnd, MilWindowLayerType::Enum windowLayerType, DWORD dwFlags)
{
    if (!(dwFlags & 0x10) || hwnd)
    {
        if (!IsWindow(hwnd))
        {
            HRESULT hr = HRESULT_FROM_WIN32(ERROR_INVALID_WINDOW_HANDLE);
            DoStackCapture(hr, 49);
            return hr;
        }
    }
    if (dwFlags & 0xFFFFE103)
    {
        DoStackCapture(E_INVALIDARG, 66);
        return E_INVALIDARG;
    }
    if ((dwFlags & 0x800) && !(dwFlags & 0x10))
    {
        DoStackCapture(E_INVALIDARG, 74);
        return E_INVALIDARG;
    }
    if (hwnd && windowLayerType != MilWindowLayerType::NotLayered && (dwFlags & 0x10))
    {
        DoStackCapture(E_INVALIDARG, 87);
        return E_INVALIDARG;
    }
    return S_OK;
}

// 0x7FF4E0F7BA8 CMILFactory::QueryCurrentGraphicsAccelerationCaps
void CMILFactory::QueryCurrentGraphicsAccelerationCaps(bool fReturnCommonMinimum, ULONG *pTier,
                                                       MilGraphicsAccelerationCaps *pCaps)
{
    const CDisplaySet *pDisplaySet = nullptr;
    HRESULT hr = g_DisplayManager.GetCurrentDisplaySet(&pDisplaySet);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 211);
        *pTier = 0;
        *pCaps = CDisplaySet::sc_NoAccelerationCaps;
    }
    else
    {
        pDisplaySet->GetGraphicsAccelerationCaps(fReturnCommonMinimum, pTier, pCaps);
    }
    if (pDisplaySet)
        pDisplaySet->Release();
}

// 0x7FF4E0FBB4C CMILFactory::CreateDesktopRenderTarget
HRESULT CMILFactory::CreateDesktopRenderTarget(const GUID &guidKey, HWND hwnd, MilWindowLayerType::Enum windowLayerType,
                                               DWORD dwFlags, IMILRenderTargetHWND **ppRenderTarget)
{
    const CDisplaySet *pDisplaySet = nullptr;
    HRESULT hr;
    if (!ppRenderTarget)
    {
        hr = E_INVALIDARG;
        DoStackCapture(hr, 260);
    }
    else
    {
        hr = g_DisplayManager.GetCurrentDisplaySet(&pDisplaySet);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 263);
        }
        else
        {
            hr = HrValidateInitializeCall(hwnd, windowLayerType, dwFlags);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 267);
            }
            else
            {
                hr = CDesktopRenderTarget::Create(guidKey, hwnd, pDisplaySet, windowLayerType, dwFlags, ppRenderTarget);
                if (FAILED(hr))
                    DoStackCapture(hr, 274);
            }
        }
        if (pDisplaySet)
            pDisplaySet->Release();
    }
    if (FAILED(hr))
        DoStackCapture(hr, 279);
    return hr;
}
