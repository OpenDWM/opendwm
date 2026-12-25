// docs/CMilServerConnectionManager.md

#include "CMilServerConnectionManager.h"
#include "CConnectionContext.h"
#include "CPartitionManager.h"
#include "CWindowManager.h"
#include "IMilRedirectedGDISurfaceManager.h"
#include "Instrumentation.h"

// 0x7FF4E180E38 IID_IMilRedirectedGDISurfaceManager
const IID IID_IMilRedirectedGDISurfaceManager =
    { 0xD28AC838, 0x2A23, 0x4908, { 0x80, 0xFD, 0xDC, 0x18, 0x57, 0xA3, 0xAE, 0x65 } };

// 0x7FF4E0FFF38 CMilServerConnectionManager::CMilServerConnectionManager
CMilServerConnectionManager::CMilServerConnectionManager()
{
    m_pSurfaceManager = nullptr;
    m_cRef = 1;
}

// 0x7FF4E119F0C CMilServerConnectionManager::~CMilServerConnectionManager
CMilServerConnectionManager::~CMilServerConnectionManager()
{
    if (m_pSurfaceManager)
    {
        m_pSurfaceManager->Release();
        m_pSurfaceManager = nullptr;
    }
}

// 0x7FF4E1003F0 CMilServerConnectionManager::InitializeConnectionManager
HRESULT CMilServerConnectionManager::InitializeConnectionManager(IMilRedirectedGDISurfaceManager *pSurfaceManager)
{
    if (m_pSurfaceManager)
        m_pSurfaceManager->Release();
    m_pSurfaceManager = pSurfaceManager;
    if (pSurfaceManager)
        pSurfaceManager->AddRef();
    return S_OK;
}

// 0x7FF4E100AB8 CMilServerConnectionManager::OpenConnection
// The server end of a new connection whose notifications go to pTransport.
HRESULT CMilServerConnectionManager::OpenConnection(MilMarshalType::Enum marshalType,
                                                    IMilNotificationTransport *pTransport,
                                                    CConnectionContext **ppConnection)
{
    HRESULT hr;
    CConnectionContext *pConnection =
        HeapNewClear<CConnectionContext>(marshalType, pTransport, m_pSurfaceManager, this);
    if (!pConnection)
    {
        hr = E_OUTOFMEMORY;
        DoStackCapture(hr, 68);
        return hr;
    }

    hr = pConnection->Initialize();
    if (FAILED(hr))
    {
        DoStackCapture(hr, 70);
        delete static_cast<CMILCOMBase *>(pConnection);
    }
    else
    {
        *ppConnection = pConnection;
    }
    return hr;
}

// 0x7FF4E0FFF80 CMilServerConnectionManager::FindConnectionIndex
HRESULT CMilServerConnectionManager::FindConnectionIndex(DWORD generation, UINT *pIndex)
{
    for (UINT i = 0; i < m_connections.GetCount(); i++)
    {
        if (m_connections[i]->GetGeneration() == generation)
        {
            *pIndex = i;
            return S_OK;
        }
    }
    return E_FAIL;
}

// 0x7FF4E100E34 CMilServerConnectionManager::GetWindowManagerForGeneration
// The connections of one session generation share a window manager: the first one creates it. Every caller is added
// to the list (also when an earlier connection of the generation is found).
HRESULT CMilServerConnectionManager::GetWindowManagerForGeneration(DWORD generation, CConnectionContext *pConnection,
                                                                   CWindowManager **ppWindowManager)
{
    HRESULT hr = S_OK;
    UINT index = 0;

    if (SUCCEEDED(FindConnectionIndex(generation, &index)))
    {
        *ppWindowManager = m_connections[index]->GetWindowManager();
    }
    else
    {
        hr = CWindowManager::Create(g_pPartitionManager, ppWindowManager);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 171);
            return hr;
        }
    }

    UINT cNew = m_connections.GetCount() + 1;
    if (cNew < m_connections.GetCount())
    {
        DoStackCapture(HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW), 176);
        return hr;
    }
    if (cNew <= m_connections.GetCapacity())
    {
        m_connections[m_connections.GetCount()] = pConnection;
        m_connections.SetCount(cNew);
        return hr;
    }
    HRESULT hrAdd = m_connections.AddMultipleAndSet(&pConnection, 1);
    if (FAILED(hrAdd))
        DoStackCapture(hrAdd, 187);
    return hr;
}

// Inlined in ~CConnectionContext (0x7FF4E119890).
void CMilServerConnectionManager::RemoveConnection(CConnectionContext *pConnection)
{
    m_connections.Remove(pConnection);
}

// 0x7FF4E141E48 CMilServerConnectionManager::FindDwmConnection
// The connection whose hello said it is the DWM's (dwmredir).
HRESULT CMilServerConnectionManager::FindDwmConnection(CConnectionContext **ppConnection)
{
    for (UINT i = 0; i < m_connections.GetCount(); i++)
    {
        if (m_connections[i]->IsDwmConnection())
        {
            *ppConnection = m_connections[i];
            return S_OK;
        }
    }
    return E_FAIL;
}

// 0x7FF4E141DF0 CMilServerConnectionManager::NotifyHostedDwmOfHostEvent
HRESULT CMilServerConnectionManager::NotifyHostedDwmOfHostEvent(const UCE_RDP_HEADER *pPacket)
{
    HRESULT hr = S_OK;
    CConnectionContext *pConnection = nullptr;
    if (SUCCEEDED(FindDwmConnection(&pConnection)))
        hr = TraceHR(pConnection->PostMessageToClient(pPacket), 98);
    return hr;
}

// 0x7FF4E0FE518 CMilServerConnectionManager::GetHostConnection
// AddRef'd.
CConnectionContext *CMilServerConnectionManager::GetHostConnection()
{
    if (m_pHostConnection)
        m_pHostConnection->AddRef();
    return m_pHostConnection;
}

// 0x7FF4E141EA0 CMilServerConnectionManager::SetHostConnection
void CMilServerConnectionManager::SetHostConnection(CConnectionContext *pConnection)
{
    m_pHostConnection = pConnection;
}
