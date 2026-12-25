// docs/CMilSurfaceManager.md.

#include "CMilSurfaceManager.h"
#include "CMilRedirectedGDISurface.h"
#include "CPartitionManager.h"
#include "PrivateImports.h"
#include "EtwEvents.h"
#include "RemoteOutput.h"
#include "platform/KernelFrame.h"
#include "platform/RemoteDisplay.h"

#include <winternl.h>
#include <d3dkmthk.h>

static const HRESULT s_rgIgnored[] = {(HRESULT)0x90000005};     // 0x7FF4E177E50

// Each token of the GDI notification list is this long.
static const UINT c_cbNotificationToken = 32;

// 0x7FF4E100060 CMilSurfaceManager::Create
HRESULT CMilSurfaceManager::Create(IMilRedirectedGDISurfaceManager **ppManager)
{
    HRESULT hr = S_OK;
    CMilSurfaceManager *pManager = HeapNewClear<CMilSurfaceManager>();
    *ppManager = pManager;
    if (pManager)
        pManager->AddRef();
    else
    {
        hr = E_OUTOFMEMORY;
        DoStackCapture(hr, 62);
    }
    return hr;
}

// 0x7FF4E1000C0 CMilSurfaceManager::CMilSurfaceManager
CMilSurfaceManager::CMilSurfaceManager()
{
    CGenericTableMap<UINT64, SurfaceEntry>::Initialize(&m_surfaces);
}

// 0x7FF4E1197D0 CMilSurfaceManager::~CMilSurfaceManager
CMilSurfaceManager::~CMilSurfaceManager()
{
    ResetPresentHistory();
    for (;;)
    {
        void *pRestart = nullptr;
        void *pEntry = RtlEnumerateGenericTableWithoutSplaying(&m_surfaces, &pRestart);
        if (!pEntry)
            break;
        RtlDeleteElementGenericTable(&m_surfaces, pEntry);
    }
}

// 0x7FF4E141038 CMilSurfaceManager::HrFindInterface
HRESULT CMilSurfaceManager::HrFindInterface(REFIID riid, void **ppv)
{
    if (!ppv)
        return E_INVALIDARG;
    if (riid != IID_IMilRedirectedGDISurfaceManager)
        return E_NOINTERFACE;
    *ppv = static_cast<IMilRedirectedGDISurfaceManager *>(this);
    return S_OK;
}

// 0x7FF4E0B2CDC CMilSurfaceManager::UsingPresentHistory
HRESULT CMilSurfaceManager::UsingPresentHistory(int *pfUsing)
{
    *pfUsing = m_fUsePresentHistory;
    return S_OK;
}

// 0x7FF4E0B2D60 CMilSurfaceManager::GetPresentHistory
// Fills the buffer from every source in turn; the sources' events wake the partition manager's wait.
HRESULT CMilSurfaceManager::GetPresentHistory(UINT cbBuffer, BYTE *pBuffer, UINT *pcTokens)
{
    HRESULT hr = S_OK;
    UINT cTokens = 0;
    UINT cbLeft = cbBuffer;
    BYTE *pb = pBuffer;
    if (m_fUsePresentHistory)
    {
        if (m_sources.GetCount() == 0)
        {
            hr = InitializePresentHistory();
            if (FAILED(hr))
            {
                MilInstrumentationCheckHR(4, s_rgIgnored, 1, hr, 280);
                goto Done;
            }
        }

        for (UINT i = 0; cbLeft && i < m_sources.GetCount(); i++)
        {
            if (m_sources[i].hAdapter)
            {
                D3DKMT_GETPRESENTHISTORY history = {};
                history.hAdapter = m_sources[i].hAdapter;
                history.ProvidedSize = cbLeft;
                history.pTokens = reinterpret_cast<D3DKMT_PRESENTHISTORYTOKEN *>(pb);
                NTSTATUS status = D3DKMTGetPresentHistory(&history);
                if (status != (NTSTATUS)0xC0000023)
                {
                    HRESULT hrStatus = status | 0x10000000;
                    if (FAILED(hrStatus))
                        MilInstrumentationCheckHR(4, s_rgIgnored, 1, hrStatus, 344);
                    if (SUCCEEDED(hr) && FAILED(hrStatus))
                        hr = hrStatus;
                    if (FAILED(hr))
                        continue;
                }
                else
                {
                    hr = S_OK;
                }
                cTokens += history.NumTokens;
                cbLeft -= history.WrittenSize;
                pb += history.WrittenSize;
            }
            else
            {
                UINT cWritten = 0;
                if (!DwmGetNotificationTokens(cbLeft, &cWritten, pb))
                    hr = HRESULT_FROM_WIN32(GetLastError());
                if (hr == HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER))
                {
                    hr = S_OK;
                }
                else if (FAILED(hr))
                {
                    MilInstrumentationCheckHR(4, s_rgIgnored, 1, hr, 313);
                    goto Done;
                }
                cTokens += cWritten;
                cbLeft -= cWritten * c_cbNotificationToken;
                pb += cWritten * c_cbNotificationToken;
            }
        }
        ETW_EVENT(Template_qq, EVTDESC_MILEVENT_MEDIA_UCE_PROCESSPRESENTHISTORY_GetPresentHistory, hr, cTokens);
    }
Done:
    *pcTokens = cTokens;
    return hr;
}

// 0x7FF4E0B3120 CMilSurfaceManager::UsePresentHistory
HRESULT CMilSurfaceManager::UsePresentHistory(bool fUse)
{
    m_fUsePresentHistory = fUse;
    if (!fUse)
        ResetPresentHistory();
    return S_OK;
}

// 0x7FF4E0E2970 CMilSurfaceManager::GetRedirSurface
HRESULT CMilSurfaceManager::GetRedirSurface(UINT64 hSurface, IMilRedirectedGDISurface **ppSurface)
{
    UINT64 key = hSurface;
    SurfaceEntry *pEntry = static_cast<SurfaceEntry *>(RtlLookupElementGenericTable(&m_surfaces, &key));
    if (pEntry)
    {
        *ppSurface = pEntry->pSurface;
        pEntry->pSurface->AddRef();
        return S_OK;
    }

    SurfaceEntry entry = {hSurface, nullptr};
    pEntry = static_cast<SurfaceEntry *>(RtlInsertElementGenericTable(&m_surfaces, &entry, sizeof(entry), nullptr));
    if (!pEntry)
    {
        DoStackCapture(E_OUTOFMEMORY, 118);
        return E_OUTOFMEMORY;
    }

    CMilRedirectedGDISurface *pSurface = HeapNewClear<CMilRedirectedGDISurface>(hSurface, this);
    if (!pSurface)
    {
        DoStackCapture(E_OUTOFMEMORY, 122);
        RtlDeleteElementGenericTable(&m_surfaces, pEntry);
        return E_OUTOFMEMORY;
    }
    pEntry->pSurface = pSurface;
    pSurface->AddRef();
    *ppSurface = pSurface;
    return S_OK;
}

// Inlined in ~CMilRedirectedGDISurface (the surface leaves the table when its last reference goes).
void CMilSurfaceManager::RemoveRedirSurface(UINT64 hSurface)
{
    UINT64 key[2] = {hSurface, 0};
    RtlDeleteElementGenericTable(&m_surfaces, key);
}

// 0x7FF4E0FB7CC CMilSurfaceManager::ResetPresentHistory
HRESULT CMilSurfaceManager::ResetPresentHistory()
{
    for (int i = (int)m_sources.GetCount() - 1; i >= 0; i--)
    {
        if (m_sources[i].hAdapter)
        {
            D3DKMT_CLOSEADAPTER close = {};
            close.hAdapter = m_sources[i].hAdapter;
            D3DKMTCloseAdapter(&close);
            CloseHandle(m_sources[i].hEvent);
        }
    }
    g_pPartitionManager->ResetDxgEventArray();
    m_sources.Reset();
    return S_OK;
}

// 0x7FF4E0FB8C0 CMilSurfaceManager::InitializePresentHistory
// One source for GDI's tokens, then one per attached display device.
HRESULT CMilSurfaceManager::InitializePresentHistory()
{
    HRESULT hr;
    HDC hdc = nullptr;
    PresentHistorySource source = {};
    DISPLAY_DEVICEW device = {};
    device.cb = sizeof(device);

    hr = m_sources.Add(source);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 175);
        return hr;
    }

    g_pPartitionManager->ResetDxgEventArray();
    // PORT10: a DirectComposition commit wakes the partition manager as the adapters' present queues do (10240's
    // scheduler waits on the connection's event first; docs/dcomp-plan.md Qd5; platform/KernelFrame.h). Nothing on
    // Windows 7.
    if (HANDLE hConnectionEvent = KernelFrame::ConnectionEvent())
        g_pPartitionManager->AttachDxgEvent(hConnectionEvent);
    if (!EnumDisplayDevicesW(nullptr, 0, &device, 0))
        return hr;

    for (DWORD iDevice = 0;;)
    {
        if ((device.StateFlags & DISPLAY_DEVICE_ATTACHED_TO_DESKTOP) && !(device.StateFlags & DISPLAY_DEVICE_MIRRORING_DRIVER))
        {
            // OpenDWM: the session's remote display has no adapter behind its DC, and an indirect display's (PORT10)
            // renders nothing; the one that renders them takes their place (RemoteOutput.h,
            // docs/CDWMOffScreenSwapChain.md).
            bool fRemote = Platform::IsRemoteDisplayDriver(device.DeviceString);
            hdc = fRemote ? nullptr : CreateDCW(nullptr, device.DeviceName, nullptr, nullptr);
            if (hdc || fRemote)
            {
                D3DKMT_OPENADAPTERFROMHDC open = {};
                NTSTATUS status = RemoteOutput::OpenRenderAdapter(device.DeviceName, hdc, &open.hAdapter, &open.AdapterLuid);
                if (status < 0)
                {
                    hr = status | 0x10000000;
                    DoStackCapture(hr, 196);
                    goto Cleanup;
                }
                HANDLE hEvent = nullptr;
                status = D3DKMTGetPresentQueueEvent(open.hAdapter, &hEvent);
                if (status < 0)
                {
                    hr = status | 0x10000000;
                    DoStackCapture(hr, 197);
                    D3DKMT_CLOSEADAPTER close = {};
                    close.hAdapter = open.hAdapter;
                    D3DKMTCloseAdapter(&close);
                    goto Cleanup;
                }
                source.hAdapter = open.hAdapter;
                source.luidAdapter = open.AdapterLuid;
                source.hEvent = hEvent;
                hr = m_sources.Add(source);
                if (FAILED(hr))
                {
                    DoStackCapture(hr, 200);
                    D3DKMT_CLOSEADAPTER close = {};
                    close.hAdapter = open.hAdapter;
                    D3DKMTCloseAdapter(&close);
                    goto Cleanup;
                }
                g_pPartitionManager->AttachDxgEvent(hEvent);
                if (hdc)
                    DeleteDC(hdc);
                hdc = nullptr;
            }
        }
        iDevice++;
        memset(&device, 0, sizeof(device));
        device.cb = sizeof(device);
        if (!EnumDisplayDevicesW(nullptr, iDevice, &device, 0))
            break;
    }

Cleanup:
    if (hdc)
        DeleteDC(hdc);
    return hr;
}
