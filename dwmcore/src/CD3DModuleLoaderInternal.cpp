// docs/CD3DModuleLoaderInternal.md

#include "CD3DModuleLoaderInternal.h"
#include "CDXGIEnumeration.h"
#include "Instrumentation.h"

// The load status before the first load (WINCODEC_ERR_NOTINITIALIZED).
static const HRESULT c_hrNotLoaded = WINCODEC_ERR_NOTINITIALIZED;

static HMODULE s_hD3D10_1;      // hLibModule

CD3DModuleLoaderInternal g_D3DModuleLoader;

// 0x7FF4E10B38C CD3DModuleLoaderInternal::CD3DModuleLoaderInternal
CD3DModuleLoaderInternal::CD3DModuleLoaderInternal()
{
    s_hD3D10_1 = nullptr;
    m_cs.m_fInitialized = false;
    m_hrLoad = c_hrNotLoaded;
}

// 0x7FF4E15497C CD3DModuleLoaderInternal::~CD3DModuleLoaderInternal
CD3DModuleLoaderInternal::~CD3DModuleLoaderInternal()
{
    CleanupD3DReferences();
    m_cs.DeInit();
}

// 0x7FF4E1072C0 CD3DModuleLoaderInternal::Init
HRESULT CD3DModuleLoaderInternal::Init()
{
    return m_cs.Init();
}

// 0x7FF4E10608C CD3DModuleLoaderInternal::LoadD3DModule
HRESULT CD3DModuleLoaderInternal::LoadD3DModule()
{
    HRESULT hr = S_OK;
    s_hD3D10_1 = LoadLibraryW(L"d3d10_1.dll");
    if (!s_hD3D10_1)
    {
        hr = HrFromLastError();
        DoStackCapture(hr, 230);
        OutputDebugStringW(L"WARNING: DWMCore: Direct3D 10.1 is not installed or load failed.\n");
    }

    m_hrLoad = hr;
    if (FAILED(hr) && s_hD3D10_1)
    {
        FreeLibrary(s_hD3D10_1);
        s_hD3D10_1 = nullptr;
    }
    return hr;
}

// 0x7FF4E0FF968 CD3DModuleLoaderInternal::CreateD3DObjects
// Loads d3d10_1.dll the first time (a failed load is remembered), then creates the enumeration outside the lock.
HRESULT CD3DModuleLoaderInternal::CreateD3DObjects(CDXGIEnumeration **ppEnumeration)
{
    CDXGIEnumeration *pEnumeration = nullptr;

    m_cs.Enter();
    HRESULT hr = m_hrLoad;
    if (hr == c_hrNotLoaded)
    {
        hr = LoadD3DModule();
        if (FAILED(hr))
        {
            DoStackCapture(hr, 307);
            m_cs.Leave();
            return hr;
        }
    }
    else if (FAILED(hr))
    {
        DoStackCapture(hr, 311);
        m_cs.Leave();
        return hr;
    }
    m_cs.Leave();

    hr = CDXGIEnumeration::Create(&pEnumeration);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 317);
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

// 0x7FF4E1549C0 CD3DModuleLoaderInternal::CleanupD3DReferences
void CD3DModuleLoaderInternal::CleanupD3DReferences()
{
    if (SUCCEEDED(m_hrLoad))
    {
        FreeLibrary(s_hD3D10_1);
        s_hD3D10_1 = nullptr;
        m_hrLoad = c_hrNotLoaded;
    }
}
