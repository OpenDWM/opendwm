// docs/CDXGIEnumeration.md

#include "CDXGIEnumeration.h"
#include "CDXGIAdapterLimited.h"
#include "Instrumentation.h"

// 0x7FF4E100004 CDXGIEnumeration::CDXGIEnumeration
// The constructor leaves the two factory pointers to the allocation (AllocClear in Create).
CDXGIEnumeration::CDXGIEnumeration()
{
}

// 0x7FF4E11A188 CDXGIEnumeration::~CDXGIEnumeration
// 0x7FF4E11A148 CDXGIEnumeration::`vector deleting destructor'
CDXGIEnumeration::~CDXGIEnumeration()
{
    for (UINT i = 0; i < m_rgpAdapters.GetCount(); i++)
    {
        if (m_rgpAdapters[i])
            m_rgpAdapters[i]->Release();
    }
    if (m_pFactory)
        m_pFactory->Release();
    if (m_pFactoryDWM)
        m_pFactoryDWM->Release();
}

// 0x7FF4E0FF9F8 CDXGIEnumeration::Create
HRESULT CDXGIEnumeration::Create(CDXGIEnumeration **ppEnumeration)
{
    HRESULT hr;
    CDXGIEnumeration *pEnumeration = HeapNewClear<CDXGIEnumeration>();
    if (!pEnumeration)
    {
        hr = E_OUTOFMEMORY;
        DoStackCapture(hr, 48);
        return hr;
    }

    pEnumeration->AddRef();
    hr = pEnumeration->InitDXGI();
    if (FAILED(hr))
    {
        DoStackCapture(hr, 52);
    }
    else
    {
        *ppEnumeration = pEnumeration;
        pEnumeration = nullptr;
    }
    if (pEnumeration)
        pEnumeration->Release();
    return hr;
}

// 0x7FF4E0FFA7C CDXGIEnumeration::InitDXGI
// Wraps every adapter EnumAdapters returns until DXGI_ERROR_NOT_FOUND (other failures are not tested: the adapter
// pointer goes to CDXGIAdapterLimited::Create as it is, as in the original).
HRESULT CDXGIEnumeration::InitDXGI()
{
    IDXGIFactory *pFactory = nullptr;
    IDXGIFactoryDWM *pFactoryDWM = nullptr;
    IDXGIAdapter *pAdapter = nullptr;
    CDXGIAdapterLimited *pLimited = nullptr;
    UINT line;

    HRESULT hr = CreateDXGIFactory(__uuidof(IDXGIFactory), (void **)&pFactory);
    if (hr == E_NOINTERFACE)
        hr = MILERR_NO_HARDWARE_DEVICE;
    if (FAILED(hr))
    {
        line = 263;
        goto Error;
    }

    hr = pFactory->QueryInterface(__uuidof(IDXGIFactoryDWM), (void **)&pFactoryDWM);
    if (FAILED(hr))
    {
        line = 269;
        goto Error;
    }

    for (UINT i = 0;; i++)
    {
        if (pFactory->EnumAdapters(i, &pAdapter) == DXGI_ERROR_NOT_FOUND)
        {
            m_pFactoryDWM = pFactoryDWM;
            pFactoryDWM->AddRef();
            m_pFactory = pFactory;
            pFactory->AddRef();
            goto Cleanup;
        }

        hr = CDXGIAdapterLimited::Create(pAdapter, i, &pLimited);
        if (FAILED(hr))
        {
            line = 288;
            goto Error;
        }
        hr = m_rgpAdapters.Add(pLimited);
        if (FAILED(hr))
        {
            line = 290;
            goto Error;
        }
        if (pAdapter)
        {
            pAdapter->Release();
            pAdapter = nullptr;
        }
        pLimited = nullptr;
    }

Error:
    DoStackCapture(hr, line);
Cleanup:
    if (pFactory)
        pFactory->Release();
    if (pFactoryDWM)
        pFactoryDWM->Release();
    if (pAdapter)
        pAdapter->Release();
    return hr;
}

// 0x7FF4E0F8998 CDXGIEnumeration::GetAdapterNoRefFromLuid
HRESULT CDXGIEnumeration::GetAdapterNoRefFromLuid(LUID luid, CDXGIAdapterLimited **ppAdapter) const
{
    UINT line;
    if (m_rgpAdapters.GetCount() == 0)
    {
        line = 158;
    }
    else
    {
        for (UINT i = 0; i < m_rgpAdapters.GetCount(); i++)
        {
            CDXGIAdapterLimited *pAdapter = m_rgpAdapters[i];
            if (pAdapter->GetLuid().LowPart == luid.LowPart && pAdapter->GetLuid().HighPart == luid.HighPart)
            {
                *ppAdapter = pAdapter;
                return S_OK;
            }
        }
        line = 171;
    }
    DoStackCapture(MILERR_NO_HARDWARE_DEVICE, line);
    return MILERR_NO_HARDWARE_DEVICE;
}
