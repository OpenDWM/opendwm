// The remote display's output (docs/CDWMOffScreenSwapChain.md): the off-screen chain on a WARP device with a fake
// rdsdwmdr surface, and each build's remote display driver.

#include "CDWMOffScreenSwapChain.h"
#include "CD3DSurface.h"
#include "FakeWin7Imports.h"
#include "DeviceTestCommon.h"
#include "RemoteOutput.h"
#include "platform/Platform.h"
#include "platform/RemoteDisplay.h"

#include <string.h>
#include <winternl.h>
#include <d3dkmthk.h>

namespace
{
const UINT c_cx = 64;
const UINT c_cy = 48;
const DWORD c_old = 0xFF112233;
const DWORD c_new = 0xFF00FF00;
const DWORD c_unannounced = 0xFF0000FF;

// rdsdwmdr's surface, as the chain sees it: what it was given, and every call.
struct FakeIndirect : IDWMRemotingIndirect
{
    LONG cRef = 1;
    DWMIndirectCreateContext context = {};
    WCHAR szDevice[32] = {};
    const DWORD *pdwSection = nullptr;      // the section, as rdsdwmdr would map it
    int cUpdates = 0;
    bool fLastNull = false;
    RECT rcLastBox = {};
    DWORD cLastRects = 0;
    int cWaits = 0;

    explicit FakeIndirect(const DWMIndirectCreateContext &c) : context(c)
    {
        wcscpy_s(szDevice, c.pszDevice);
        pdwSection = static_cast<const DWORD *>(MapViewOfFile(c.hSection, FILE_MAP_READ, 0, 0, 0));
    }

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void **ppv) override
    {
        *ppv = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++cRef; }
    ULONG STDMETHODCALLTYPE Release() override
    {
        if (--cRef == 0)
        {
            UnmapViewOfFile(pdwSection);
            CloseHandle(context.hSection);
            pdwSection = nullptr;
        }
        return cRef;
    }
    HRESULT STDMETHODCALLTYPE UpdateSurface(HRGN hrgn, const DWMIndirectMoveMetaData *, UINT cMoves) override
    {
        ++cUpdates;
        fLastNull = hrgn == nullptr;
        cLastRects = 0;
        SetRectEmpty(&rcLastBox);
        if (hrgn)
        {
            GetRgnBox(hrgn, &rcLastBox);
            if (DWORD cb = GetRegionData(hrgn, 0, nullptr))
            {
                RGNDATA *pData = static_cast<RGNDATA *>(malloc(cb));
                if (GetRegionData(hrgn, cb, pData))
                    cLastRects = pData->rdh.nCount;
                free(pData);
            }
        }
        return cMoves ? E_INVALIDARG : S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetLastUpdateCount(UINT *pc) override
    {
        *pc = cUpdates;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetUpdateStatistics(DWMIndirectUpdateStatistics *p) override
    {
        p->PresentCount = cUpdates;
        p->PresentRefreshCount = 7;
        p->SyncRefreshCount = 9;
        p->SyncQPCTime.QuadPart = 12345;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE WaitForUpdateSync() override
    {
        ++cWaits;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE UpdateSurfaceEx(const void *, UINT) override { return E_NOTIMPL; }

    DWORD Pixel(UINT x, UINT y) const { return pdwSection[y * c_cx + x]; }
};

FakeIndirect *s_pFake;

HRESULT WINAPI FakeCreate(DWMIndirectCreateContext context, IDWMRemotingIndirect **ppIndirect)
{
    s_pFake = new FakeIndirect(context);
    *ppIndirect = s_pFake;
    return S_OK;
}

DXGI_SWAP_CHAIN_DESC Desc(UINT cBuffers, DXGI_FORMAT format = DXGI_FORMAT_B8G8R8A8_UNORM)
{
    DXGI_SWAP_CHAIN_DESC desc = {};
    desc.BufferDesc.Width = c_cx;
    desc.BufferDesc.Height = c_cy;
    desc.BufferDesc.Format = format;
    desc.SampleDesc.Count = 1;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT | DXGI_USAGE_BACK_BUFFER | DXGI_USAGE_SHADER_INPUT;
    desc.BufferCount = cBuffers;
    desc.SwapEffect = cBuffers > 1 ? DXGI_SWAP_EFFECT_SEQUENTIAL : DXGI_SWAP_EFFECT_DISCARD;
    return desc;
}

void Fill(ID3D10Device1 *pDevice, ID3D10Texture2D *pTexture, const RECT &rc, DWORD dwColor)
{
    static DWORD s_rgdw[c_cx * c_cy];
    for (DWORD &dw : s_rgdw)
        dw = dwColor;
    D3D10_BOX box = {(UINT)rc.left, (UINT)rc.top, 0, (UINT)rc.right, (UINT)rc.bottom, 1};
    pDevice->UpdateSubresource(pTexture, 0, &box, s_rgdw, 4 * (rc.right - rc.left), 0);
}

DWORD ReadPixel(ID3D10Device1 *pDevice, ID3D10Texture2D *pTexture, UINT x, UINT y)
{
    D3D10_TEXTURE2D_DESC desc;
    pTexture->GetDesc(&desc);
    desc.Usage = D3D10_USAGE_STAGING;
    desc.BindFlags = 0;
    desc.CPUAccessFlags = D3D10_CPU_ACCESS_READ;
    ID3D10Texture2D *pStaging = nullptr;
    if (FAILED(pDevice->CreateTexture2D(&desc, nullptr, &pStaging)))
        return 0;
    pDevice->CopyResource(pStaging, pTexture);
    D3D10_MAPPED_TEXTURE2D mapped;
    DWORD dw = 0;
    if (SUCCEEDED(pStaging->Map(0, D3D10_MAP_READ, 0, &mapped)))
    {
        dw = *reinterpret_cast<const DWORD *>(static_cast<const BYTE *>(mapped.pData) + y * mapped.RowPitch + 4 * x);
        pStaging->Unmap(0);
    }
    pStaging->Release();
    return dw;
}

struct ChainScope
{
    WarpTestDevice warp;
    CDWMOffScreenSwapChain *pChain = nullptr;
    ID3D10Texture2D *pBack = nullptr;

    ~ChainScope()
    {
        if (pBack)
            pBack->Release();
        if (pChain)
            pChain->Release();
        RemoteOutput::SetForTests(nullptr, nullptr);
        delete s_pFake;
        s_pFake = nullptr;
    }

    bool Create(UINT cBuffers)
    {
        if (!warp.Create())
            return false;
        RemoteOutput::SetForTests(FakeCreate, nullptr);
        HRESULT hr = CDWMOffScreenSwapChain::Create(warp.pDevice->GetResourceManager(), warp.pDevice, Desc(cBuffers),
                                                    L"\\\\.\\DISPLAY1", &pChain);
        CHECK_EQ(hr, S_OK);
        if (FAILED(hr) || !s_pFake)
            return false;
        CD3DSurface *pSurface = nullptr;
        CHECK_EQ(pChain->GetBackBuffer(0, &pSurface), S_OK);
        if (!pSurface)
            return false;
        pBack = pSurface->GetTextureNoRef();
        pBack->AddRef();
        pSurface->Release();
        return true;
    }

    ID3D10Device1 *Device() const { return warp.pDevice->GetD3DDeviceNoRef(); }
};
}

// The surface rdsdwmdr gets: the section (32 bpp, top-down), the display's name; then the first present sends the whole
// buffer, later ones the announced rectangles only, and a present that changed nothing an empty update.
TEST(Remote_OffScreenChainPresents)
{
    ChainScope scope;
    if (!scope.Create(1))
        return;
    FakeIndirect &fake = *s_pFake;
    CHECK_EQ(fake.context.cx, (INT)c_cx);
    CHECK_EQ(fake.context.cy, -(INT)c_cy);
    CHECK(wcscmp(fake.szDevice, L"\\\\.\\DISPLAY1") == 0);
    CHECK(fake.pdwSection != nullptr);
    if (!fake.pdwSection)
        return;

    RECT rcAll = {0, 0, (LONG)c_cx, (LONG)c_cy};
    Fill(scope.Device(), scope.pBack, rcAll, c_old);
    scope.pChain->SetDirtyRects(nullptr, 0);
    CHECK_EQ(scope.pChain->Present(1, DXGI_PRESENT_DO_NOT_SEQUENCE), S_OK);
    CHECK_EQ(fake.cUpdates, 1);
    CHECK(EqualRect(&fake.rcLastBox, &rcAll));
    CHECK_EQ(fake.Pixel(10, 10), c_old);
    CHECK_EQ(fake.Pixel(c_cx - 1, c_cy - 1), c_old);

    // A changed rectangle goes; a change nobody announced does not.
    RECT rcDirty = {8, 8, 24, 20};
    RECT rcUnannounced = {40, 30, 44, 34};
    Fill(scope.Device(), scope.pBack, rcDirty, c_new);
    Fill(scope.Device(), scope.pBack, rcUnannounced, c_unannounced);
    scope.pChain->SetDirtyRects(&rcDirty, 1);
    CHECK_EQ(scope.pChain->Present(1, 0), S_OK);
    CHECK_EQ(fake.cUpdates, 2);
    CHECK(EqualRect(&fake.rcLastBox, &rcDirty));
    CHECK_EQ(fake.cLastRects, 1);
    CHECK_EQ(fake.Pixel(8, 8), c_new);
    CHECK_EQ(fake.Pixel(23, 19), c_new);
    CHECK_EQ(fake.Pixel(24, 20), c_old);
    CHECK_EQ(fake.Pixel(41, 31), c_old);

    // Two rectangles, one partly outside the buffer.
    RECT rgrc[2] = {{0, 0, 4, 4}, {60, 44, 80, 60}};
    Fill(scope.Device(), scope.pBack, rcAll, c_new);
    scope.pChain->SetDirtyRects(rgrc, 2);
    CHECK_EQ(scope.pChain->Present(1, 0), S_OK);
    CHECK_EQ(fake.cLastRects, 2);
    RECT rcBox = {0, 0, (LONG)c_cx, (LONG)c_cy};
    CHECK(EqualRect(&fake.rcLastBox, &rcBox));
    CHECK_EQ(fake.Pixel(63, 47), c_new);
    CHECK_EQ(fake.Pixel(30, 30), c_old);

    // Nothing changed: an update with no region (rdsdwmdr's counts are the presents').
    scope.pChain->SetDirtyRects(nullptr, 0);
    CHECK_EQ(scope.pChain->Present(1, DXGI_PRESENT_DO_NOT_SEQUENCE), S_OK);
    CHECK_EQ(fake.cUpdates, 4);
    CHECK(fake.fLastNull);

    // A test present touches nothing.
    CHECK_EQ(scope.pChain->CheckPresentState(), S_OK);
    CHECK_EQ(fake.cUpdates, 4);
}

// A two-buffer chain (the full-screen flip): the front buffer gets every presented rectangle, so the renderer's
// front-to-back copies find the frame there.
TEST(Remote_OffScreenChainFrontBuffer)
{
    ChainScope scope;
    if (!scope.Create(2))
        return;
    CD3DSurface *pFront = nullptr;
    CHECK_EQ(scope.pChain->GetFrontBuffer(&pFront), S_OK);
    if (!pFront)
        return;
    ID3D10Texture2D *pFrontTexture = pFront->GetTextureNoRef();
    CHECK(pFrontTexture != scope.pBack);

    RECT rcAll = {0, 0, (LONG)c_cx, (LONG)c_cy};
    Fill(scope.Device(), scope.pBack, rcAll, c_old);
    CHECK_EQ(scope.pChain->Present(1, DXGI_PRESENT_DO_NOT_SEQUENCE), S_OK);
    CHECK_EQ(ReadPixel(scope.Device(), pFrontTexture, 5, 5), c_old);

    RECT rcDirty = {8, 8, 24, 20};
    Fill(scope.Device(), scope.pBack, rcDirty, c_new);
    scope.pChain->SetDirtyRects(&rcDirty, 1);
    CHECK_EQ(scope.pChain->Present(1, 0), S_OK);
    CHECK_EQ(ReadPixel(scope.Device(), pFrontTexture, 10, 10), c_new);
    CHECK_EQ(ReadPixel(scope.Device(), pFrontTexture, 30, 30), c_old);
    pFront->Release();
}

// rdsdwmdr's sync and counts stand in for the output's; once the device's resources go, so does the surface.
TEST(Remote_OffScreenChainSyncAndRelease)
{
    ChainScope scope;
    if (!scope.Create(1))
        return;
    FakeIndirect &fake = *s_pFake;
    CHECK_EQ(scope.pChain->WaitForVBlank(), S_OK);
    CHECK_EQ(fake.cWaits, 1);

    CHECK_EQ(scope.pChain->Present(1, DXGI_PRESENT_DO_NOT_SEQUENCE), S_OK);
    DXGI_FRAME_STATISTICS stats = {};
    CHECK_EQ(scope.pChain->GetFrameStatistics(&stats), S_OK);
    CHECK_EQ(stats.PresentCount, 1);
    CHECK_EQ(stats.PresentRefreshCount, 7);
    CHECK_EQ(stats.SyncRefreshCount, 9);
    CHECK_EQ(stats.SyncQPCTime.QuadPart, 12345);
    CHECK_EQ(stats.SyncGPUTime.QuadPart, 12345);
    UINT cPresents = 0;
    CHECK_EQ(scope.pChain->GetLastPresentCount(&cPresents), S_OK);
    CHECK_EQ(cPresents, 1);

    scope.pChain->ReleaseD3DResourcesInternal();     // (the base's ReleaseD3DResources also repaints every window)
    CHECK_EQ(fake.cRef, 0);
    CHECK_EQ(scope.pChain->Present(1, 0), DXGI_ERROR_DEVICE_REMOVED);
    CHECK_EQ(scope.pChain->WaitForVBlank(), MILERR_NO_HARDWARE_DEVICE);
}

// Only what a 32 bpp DIB section holds, one or two buffers.
TEST(Remote_OffScreenChainRefusesOtherFormats)
{
    WarpTestDevice warp;
    if (!warp.Create())
        return;
    RemoteOutput::SetForTests(FakeCreate, nullptr);
    CDWMOffScreenSwapChain *pChain = nullptr;
    CHECK_EQ(CDWMOffScreenSwapChain::Create(warp.pDevice->GetResourceManager(), warp.pDevice,
                                            Desc(1, DXGI_FORMAT_R16G16B16A16_FLOAT), L"\\\\.\\DISPLAY1", &pChain),
             E_INVALIDARG);
    CHECK_EQ(CDWMOffScreenSwapChain::Create(warp.pDevice->GetResourceManager(), warp.pDevice, Desc(3),
                                            L"\\\\.\\DISPLAY1", &pChain),
             E_INVALIDARG);
    CHECK(pChain == nullptr);
    CHECK(s_pFake == nullptr);
    RemoteOutput::SetForTests(nullptr, nullptr);
}

// Each build's remote display driver (../../docs/rdp-plan.md step 1).
TEST(Remote_DisplayDriverByBuild)
{
    Platform::SetOsBuildForTests(Platform::c_build10240);
    CHECK(Platform::IsRemoteDisplayDriver(L"RDPUDD Chained DD"));
    CHECK(!Platform::IsRemoteDisplayDriver(L"VMware SVGA 3D"));
    CHECK(!Platform::IsRemoteDisplayDriver(L"RDPDD Chained DD"));
    Platform::SetOsBuildForTests(Platform::c_buildWin7Sp1);
    CHECK(Platform::IsRemoteDisplayDriver(L"RDPDD Chained DD"));
    CHECK(!Platform::IsRemoteDisplayDriver(L"RDPUDD Chained DD"));
    CHECK(!Platform::IsRemoteDisplayDriver(L"RDP Encoder Mirror Driver"));
    Platform::SetOsBuildForTests(Platform::c_buildWin7Rtm);
    CHECK(Platform::IsRemoteDisplayDriver(L"RDPDD Chained DD"));
    // 19041-19045: RDPUDD under the policy fEnableWddmDriver = 0; the default WDDM remote display is not ours (step 7).
    Platform::SetOsBuildForTests(Platform::c_build19041);
    CHECK(Platform::IsRemoteDisplayDriver(L"RDPUDD Chained DD"));
    CHECK(!Platform::IsRemoteDisplayDriver(L"Microsoft Remote Display Adapter"));
    Platform::SetOsBuildForTests(Platform::c_build19045);
    CHECK(Platform::IsRemoteDisplayDriver(L"RDPUDD Chained DD"));
    // A build with no audit keeps Windows 7's rule.
    Platform::SetOsBuildForTests(Platform::c_build15063);
    CHECK(!Platform::IsRemoteDisplayDriver(L"RDPUDD Chained DD"));
    BindPlatformFakes();
}

// The remote display's adapter is the one whose DXGI output has its name, opened through its device interface (the same
// on every build). Checked on this machine's displays, whose DC does have an adapter: both ways must open the same one.
TEST(Remote_OpenAdapterOfTheOutput)
{
    DISPLAY_DEVICEW device = {};
    device.cb = sizeof(device);
    DWORD iDevice = 0;
    while (EnumDisplayDevicesW(nullptr, iDevice, &device, 0) && !(device.StateFlags & DISPLAY_DEVICE_ATTACHED_TO_DESKTOP))
    {
        memset(&device, 0, sizeof(device));
        device.cb = sizeof(device);
        ++iDevice;
    }
    if (!(device.StateFlags & DISPLAY_DEVICE_ATTACHED_TO_DESKTOP))
    {
        printf("  no attached display, skipped\n");
        return;
    }
    D3DKMT_OPENADAPTERFROMHDC fromDc = {};
    fromDc.hDc = CreateDCW(nullptr, device.DeviceName, nullptr, nullptr);
    NTSTATUS status = fromDc.hDc ? D3DKMTOpenAdapterFromHdc(&fromDc) : -1;
    if (fromDc.hDc)
        DeleteDC(fromDc.hDc);
    if (status < 0)
    {
        printf("  %ls has no adapter behind its DC (0x%08X), skipped\n", device.DeviceName, (UINT)status);
        return;
    }

    UINT hAdapter = 0;
    LUID luid = {};
    CHECK_EQ(RemoteOutput::OpenRenderAdapter(device.DeviceName, nullptr, &hAdapter, &luid), 0);
    CHECK_EQ(luid.LowPart, fromDc.AdapterLuid.LowPart);
    CHECK_EQ(luid.HighPart, fromDc.AdapterLuid.HighPart);
    CHECK(hAdapter != 0);
    D3DKMT_CLOSEADAPTER close = {};
    close.hAdapter = hAdapter;
    if (hAdapter)
        D3DKMTCloseAdapter(&close);
    CHECK_EQ((UINT)RemoteOutput::OpenRenderAdapter(L"\\\\.\\DISPLAY99", nullptr, &hAdapter, &luid), 0xC0000225u);
    close.hAdapter = fromDc.hAdapter;
    D3DKMTCloseAdapter(&close);
}
