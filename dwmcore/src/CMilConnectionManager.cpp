// docs/CMilConnectionManager.md

#include "CMilConnectionManager.h"
#include "CMilServerConnectionManager.h"
#include "IMilRedirectedGDISurfaceManager.h"
#include "Instrumentation.h"

// 0x7FF4E0FFDAC CMilConnectionManager::CMilConnectionManager
CMilConnectionManager::CMilConnectionManager(IMilRedirectedGDISurfaceManager *pSurfaceManager)
{
    m_pSurfaceManager = pSurfaceManager;
    if (pSurfaceManager)
        pSurfaceManager->AddRef();
    m_cRef = 1;
}

// 0x7FF4E11A7AC CMilConnectionManager::~CMilConnectionManager
// The two unused pointers are released through their second slot, like the original.
CMilConnectionManager::~CMilConnectionManager()
{
    if (m_pReserved08)
    {
        m_pReserved08->AddRef();
        m_pReserved08 = nullptr;
    }
    if (m_pReserved10)
    {
        m_pReserved10->AddRef();
        m_pReserved10 = nullptr;
    }
    if (m_pSurfaceManager)
    {
        m_pSurfaceManager->Release();
        m_pSurfaceManager = nullptr;
    }
    if (m_pServerManager)
    {
        m_pServerManager->Release();
        m_pServerManager = nullptr;
    }
}

// 0x7FF4E100304 CMilConnectionManager::CreateConnectionManager
HRESULT CMilConnectionManager::CreateConnectionManager(IMilRedirectedGDISurfaceManager *pSurfaceManager,
                                                       CMilConnectionManager **ppManager)
{
    HRESULT hr;
    CMilConnectionManager *pManager = HeapNewClear<CMilConnectionManager>(pSurfaceManager);
    if (!pManager)
    {
        hr = E_OUTOFMEMORY;
        DoStackCapture(hr, 42);
        return hr;
    }

    hr = pManager->InitializeTransportManager();
    if (FAILED(hr))
    {
        DoStackCapture(hr, 44);
        delete pManager;
    }
    else
    {
        *ppManager = pManager;
    }
    return hr;
}

// 0x7FF4E100388 CMilConnectionManager::InitializeTransportManager
HRESULT CMilConnectionManager::InitializeTransportManager()
{
    HRESULT hr;
    m_pServerManager = HeapNewClear<CMilServerConnectionManager>();
    if (!m_pServerManager)
        IFCFAIL(E_OUTOFMEMORY, 105);
    IFC(m_pServerManager->InitializeConnectionManager(m_pSurfaceManager), 106);
Cleanup:
    return hr;
}

// 0x7FF4E14141C CMilConnectionManager::NotifyHostedDwmOfHostEvent
HRESULT CMilConnectionManager::NotifyHostedDwmOfHostEvent(const UCE_RDP_HEADER *pPacket)
{
    HRESULT hr = S_OK;
    if (m_pServerManager)
        hr = TraceHR(m_pServerManager->NotifyHostedDwmOfHostEvent(pPacket), 121);
    return hr;
}
