// docs/CDWMOffScreenSwapChain.md

#include "CDWMOffScreenSwapChain.h"

#include "CD3DDeviceLevel1.h"
#include "Instrumentation.h"
#include "RemoteOutput.h"
#include "platform/Log.h"

#include <string.h>

namespace
{
// The formats whose pixels are what a 32 bpp DIB section holds.
bool IsFourByteFormat(DXGI_FORMAT format)
{
    return format == DXGI_FORMAT_B8G8R8A8_UNORM || format == DXGI_FORMAT_B8G8R8X8_UNORM;
}
}

// 10240 dwmcore 0x18008A494 CDWMOffScreenSwapChain::Create
HRESULT CDWMOffScreenSwapChain::Create(CD3DResourceManager *pManager, CD3DDeviceLevel1 *pDevice,
                                       const DXGI_SWAP_CHAIN_DESC &descIn, PCWSTR pszDevice,
                                       CDWMOffScreenSwapChain **ppSwapChain)
{
    *ppSwapChain = nullptr;
    DXGI_SWAP_CHAIN_DESC desc = descIn;
    if (desc.BufferCount < 1 || desc.BufferCount > ARRAYSIZE(m_rgpTextures) || !IsFourByteFormat(desc.BufferDesc.Format))
    {
        DoStackCapture(E_INVALIDARG, __LINE__);
        return E_INVALIDARG;
    }

    void *pv = WPF::g_pProcessHeap->Alloc(sizeof(CDWMOffScreenSwapChain));
    CDWMOffScreenSwapChain *pChain = pv ? new (pv) CDWMOffScreenSwapChain(desc, pDevice->GetD3DDeviceNoRef()) : nullptr;
    if (!pChain)
    {
        DoStackCapture(E_OUTOFMEMORY, __LINE__);
        return E_OUTOFMEMORY;
    }
    pChain->AddRef();
    HRESULT hr = pChain->InitBuffers(pszDevice);
    if (SUCCEEDED(hr))
        hr = pChain->Init(pManager);
    if (FAILED(hr))
    {
        DoStackCapture(hr, __LINE__);
        pChain->Release();
        return hr;
    }
    *ppSwapChain = pChain;
    return S_OK;
}

// 10240 dwmcore 0x18008B048 CDWMOffScreenSwapChain::CDWMOffScreenSwapChain
CDWMOffScreenSwapChain::CDWMOffScreenSwapChain(DXGI_SWAP_CHAIN_DESC &desc, ID3D10Device1 *pD3DDevice)
    : CSwapChainBase(desc), m_pD3DDevice(pD3DDevice), m_pStaging(nullptr), m_hSection(nullptr), m_pbSection(nullptr),
      m_fWholeFrame(true)
{
    m_pD3DDevice->AddRef();
    m_rgpTextures[0] = nullptr;
    m_rgpTextures[1] = nullptr;
}

// 10240 dwmcore 0x18008AEE4 CDWMOffScreenSwapChain::~CDWMOffScreenSwapChain
CDWMOffScreenSwapChain::~CDWMOffScreenSwapChain()
{
    ReleaseAll();
    m_pD3DDevice->Release();
}

// 10240 dwmcore 0x18008B2FC CDWMOffScreenSwapChain::InitForGdiBlt, with the textures 10240's Create makes
// The buffers are render targets (and shader inputs when the description asks for it) the device draws into; the
// staging texture is read on the CPU. The section is made here and rdsdwmdr gets a duplicate of its handle, with the
// display's device name and the size; a negative height makes it top-down, as the textures are.
HRESULT CDWMOffScreenSwapChain::InitBuffers(PCWSTR pszDevice)
{
    const UINT cx = m_desc.BufferDesc.Width;
    const UINT cy = m_desc.BufferDesc.Height;
    if (!cx || !cy || cx > 0x4000 || cy > 0x4000)
    {
        DoStackCapture(E_INVALIDARG, __LINE__);
        return E_INVALIDARG;
    }

    D3D10_TEXTURE2D_DESC td = {};
    td.Width = cx;
    td.Height = cy;
    td.MipLevels = 1;
    td.ArraySize = 1;
    td.Format = m_desc.BufferDesc.Format;
    td.SampleDesc.Count = 1;
    td.Usage = D3D10_USAGE_DEFAULT;
    td.BindFlags = D3D10_BIND_RENDER_TARGET;
    if (m_desc.BufferUsage & DXGI_USAGE_SHADER_INPUT)
        td.BindFlags |= D3D10_BIND_SHADER_RESOURCE;
    HRESULT hr = S_OK;
    for (UINT i = 0; i < m_desc.BufferCount && SUCCEEDED(hr); i++)
        hr = m_pD3DDevice->CreateTexture2D(&td, nullptr, &m_rgpTextures[i]);
    if (SUCCEEDED(hr))
    {
        td.Usage = D3D10_USAGE_STAGING;
        td.BindFlags = 0;
        td.CPUAccessFlags = D3D10_CPU_ACCESS_READ;
        hr = m_pD3DDevice->CreateTexture2D(&td, nullptr, &m_pStaging);
    }
    if (FAILED(hr))
    {
        DoStackCapture(hr, __LINE__);
        return hr;
    }

    const DWORD cbSection = 4 * cx * cy;
    m_hSection = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, cbSection, nullptr);
    if (m_hSection)
        m_pbSection = static_cast<BYTE *>(MapViewOfFile(m_hSection, FILE_MAP_ALL_ACCESS, 0, 0, cbSection));
    HANDLE hDuplicate = nullptr;
    if (!m_pbSection || !DuplicateHandle(GetCurrentProcess(), m_hSection, GetCurrentProcess(), &hDuplicate, 0, FALSE,
                                         DUPLICATE_SAME_ACCESS))
    {
        hr = HrFromLastError();
        DoStackCapture(hr, __LINE__);
        return hr;
    }

    DWMIndirectCreateContext context = {};
    context.hSection = hDuplicate;
    context.pszDevice = pszDevice;
    context.cx = static_cast<INT>(cx);
    context.cy = -static_cast<INT>(cy);
    IDWMRemotingIndirect *pIndirect = nullptr;
    hr = RemoteOutput::CreateIndirect(context, &pIndirect);
    if (FAILED(hr))
    {
        DoStackCapture(hr, __LINE__);
        return hr;
    }
    m_pSwapChainObject = pIndirect;
    PlatformLog::Write(L"remote: off-screen chain %ux%u, %u buffers, for %s", cx, cy, m_desc.BufferCount, pszDevice);
    return S_OK;
}

// 10240 dwmcore 0x18008AE80 CDWMOffScreenSwapChain::GetBuffer
HRESULT CDWMOffScreenSwapChain::GetBuffer(UINT uBuffer, UINT *pUsage, ID3D10Texture2D **ppTexture)
{
    if (uBuffer >= m_desc.BufferCount || !m_rgpTextures[uBuffer])
    {
        DoStackCapture(E_INVALIDARG, __LINE__);
        return E_INVALIDARG;
    }
    *ppTexture = m_rgpTextures[uBuffer];
    (*ppTexture)->AddRef();
    *pUsage = m_desc.BufferUsage;
    return S_OK;
}

// The rectangles are kept until the present that follows.
void CDWMOffScreenSwapChain::SetDirtyRects(const RECT *prgDirty, UINT cDirty)
{
    m_rgDirty.Reset(false);
    if (cDirty && FAILED(m_rgDirty.AddMultipleAndSet(prgDirty, cDirty)))
        m_fWholeFrame = true;       // no room to remember them: the next present sends everything
}

// 10240 dwmcore 0x18008AA10 CDWMOffScreenSwapChain::PresentInternal, 0x18008ACB4 PresentInternalExport
// A test only asks whether the chain still works. Otherwise the changed rectangles (all of the buffer the first time;
// none for DXGI_PRESENT_DO_NOT_SEQUENCE, which CHwDisplayRenderTarget::Present asks for when nothing changed) go to the
// front buffer of a two-buffer chain and to the section, and rdsdwmdr takes them, with the same rectangles as the
// region: every present is an update, so its counts are the presents'. There is no vertical blank to wait for.
HRESULT CDWMOffScreenSwapChain::PresentInternal(UINT uSyncInterval, UINT uFlags)
{
    UNREFERENCED_PARAMETER(uSyncInterval);
    if (!Indirect() || !m_rgpTextures[0])
        return DXGI_ERROR_DEVICE_REMOVED;
    if (uFlags & DXGI_PRESENT_TEST)
        return S_OK;

    RECT rcWhole = {0, 0, static_cast<LONG>(m_desc.BufferDesc.Width), static_cast<LONG>(m_desc.BufferDesc.Height)};
    const RECT *prgRects = m_rgDirty.GetDataBuffer();
    UINT cRects = m_rgDirty.GetCount();
    if (m_fWholeFrame)
    {
        prgRects = &rcWhole;
        cRects = 1;
    }
    else if (uFlags & DXGI_PRESENT_DO_NOT_SEQUENCE)
    {
        cRects = 0;
    }

    HRGN hrgn = nullptr;
    HRESULT hr = S_OK;
    if (cRects)
    {
        hr = CopyToSection(prgRects, cRects);
        if (SUCCEEDED(hr))
        {
            hrgn = CreateRectRgn(0, 0, 0, 0);
            for (UINT i = 0; hrgn && i < cRects; i++)
            {
                RECT rc;
                if (!IntersectRect(&rc, &prgRects[i], &rcWhole))
                    continue;
                HRGN hrgnRect = CreateRectRgnIndirect(&rc);
                if (hrgnRect)
                {
                    CombineRgn(hrgn, hrgn, hrgnRect, RGN_OR);
                    DeleteObject(hrgnRect);
                }
            }
            if (!hrgn)
                hr = E_OUTOFMEMORY;
        }
    }
    if (SUCCEEDED(hr))
    {
        hr = Indirect()->UpdateSurface(hrgn, nullptr, 0);
        m_fWholeFrame = false;
    }
    if (hrgn)
        DeleteObject(hrgn);
    m_rgDirty.Reset(false);
    if (FAILED(hr))
        DoStackCapture(hr, __LINE__);
    return hr;
}

// 10240 dwmcore 0x18008B0EC CDWMOffScreenSwapChain::CopyFromTexture
// Each rectangle, clipped to the buffer: to the front buffer of a two-buffer chain, and through the staging texture to
// the section's rows.
HRESULT CDWMOffScreenSwapChain::CopyToSection(const RECT *prgRects, UINT cRects)
{
    const UINT cx = m_desc.BufferDesc.Width;
    const RECT rcWhole = {0, 0, static_cast<LONG>(cx), static_cast<LONG>(m_desc.BufferDesc.Height)};
    for (UINT i = 0; i < cRects; i++)
    {
        RECT rc;
        if (!IntersectRect(&rc, &prgRects[i], &rcWhole))
            continue;
        D3D10_BOX box = {(UINT)rc.left, (UINT)rc.top, 0, (UINT)rc.right, (UINT)rc.bottom, 1};
        if (m_desc.BufferCount > 1)
            m_pD3DDevice->CopySubresourceRegion(m_rgpTextures[m_desc.BufferCount - 1], 0, box.left, box.top, 0,
                                                m_rgpTextures[0], 0, &box);
        m_pD3DDevice->CopySubresourceRegion(m_pStaging, 0, box.left, box.top, 0, m_rgpTextures[0], 0, &box);
    }

    D3D10_MAPPED_TEXTURE2D mapped;
    HRESULT hr = m_pStaging->Map(0, D3D10_MAP_READ, 0, &mapped);
    if (FAILED(hr))
    {
        DoStackCapture(hr, __LINE__);
        return hr;
    }
    const BYTE *pbFrom = static_cast<const BYTE *>(mapped.pData);
    for (UINT i = 0; i < cRects; i++)
    {
        RECT rc;
        if (!IntersectRect(&rc, &prgRects[i], &rcWhole))
            continue;
        const size_t cbRow = 4 * static_cast<size_t>(rc.right - rc.left);
        for (LONG y = rc.top; y < rc.bottom; y++)
            memcpy(m_pbSection + (static_cast<size_t>(y) * cx + rc.left) * 4,
                   pbFrom + static_cast<size_t>(y) * mapped.RowPitch + 4 * static_cast<size_t>(rc.left), cbRow);
    }
    m_pStaging->Unmap(0);
    return S_OK;
}

// 10240 dwmcore 0x18008AB30 CDWMOffScreenSwapChain::WaitForVBlank
// rdsdwmdr's next sync tick.
HRESULT CDWMOffScreenSwapChain::WaitForVBlank()
{
    return Indirect() ? Indirect()->WaitForUpdateSync() : MILERR_NO_HARDWARE_DEVICE;
}

// 10240 dwmcore 0x18008ABC0 CDWMOffScreenSwapChain::GetFrameStatisticsInternal
// rdsdwmdr's counts; its tick's time stands for the GPU's too, as in 10240.
HRESULT CDWMOffScreenSwapChain::GetFrameStatisticsInternal(DXGI_FRAME_STATISTICS *pStats)
{
    if (!Indirect())
        return DXGI_ERROR_DEVICE_REMOVED;
    DWMIndirectUpdateStatistics statistics = {};
    HRESULT hr = Indirect()->GetUpdateStatistics(&statistics);
    if (SUCCEEDED(hr))
    {
        pStats->PresentCount = statistics.PresentCount;
        pStats->PresentRefreshCount = statistics.PresentRefreshCount;
        pStats->SyncRefreshCount = statistics.SyncRefreshCount;
        pStats->SyncQPCTime = statistics.SyncQPCTime;
        pStats->SyncGPUTime = statistics.SyncQPCTime;
    }
    return hr;
}

// 10240 dwmcore 0x18008AB70 CDWMOffScreenSwapChain::GetLastPresentCountInternal
HRESULT CDWMOffScreenSwapChain::GetLastPresentCountInternal(UINT *pCount)
{
    return Indirect() ? Indirect()->GetLastUpdateCount(pCount) : DXGI_ERROR_DEVICE_REMOVED;
}

// 10240 dwmcore 0x18008AC60 CDWMOffScreenSwapChain::ReleaseD3DResourcesInternal
// The device is gone: so is everything the chain made for it, rdsdwmdr's surface included (a new chain makes another).
void CDWMOffScreenSwapChain::ReleaseD3DResourcesInternal()
{
    ReleaseAll();
}

void CDWMOffScreenSwapChain::ReleaseAll()
{
    if (m_pSwapChainObject)
    {
        m_pSwapChainObject->Release();
        m_pSwapChainObject = nullptr;
    }
    for (ID3D10Texture2D *&pTexture : m_rgpTextures)
    {
        if (pTexture)
        {
            pTexture->Release();
            pTexture = nullptr;
        }
    }
    if (m_pStaging)
    {
        m_pStaging->Release();
        m_pStaging = nullptr;
    }
    if (m_pbSection)
    {
        UnmapViewOfFile(m_pbSection);
        m_pbSection = nullptr;
    }
    if (m_hSection)
    {
        CloseHandle(m_hSection);
        m_hSection = nullptr;
    }
}
