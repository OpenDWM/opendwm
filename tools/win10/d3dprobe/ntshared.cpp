// ntshared.exe (docs/dcomp-plan.md, Qd1): can dwmcore's D3D10.1 device open a DirectComposition buffer, an NT-handle
// shared texture, through its D3D11 interfaces?
//
// For hardware (the default adapter) and WARP: makes the D3D10.1 device as our dwmcore does (D3D10CreateDevice1, flags
// 0x99, the first of feature levels 10.1, 10.0, 9.3, 9.2, 9.1 that works; CD3DDeviceTable.cpp), and a D3D11 device on
// the same adapter that creates a 64x64 BGRA texture shared by NT handle (D3D11_RESOURCE_MISC_SHARED_NTHANDLE | SHARED,
// IDXGIResource1::CreateSharedHandle) and clears it to red. Then on the D3D10.1 device:
//   1. ID3D10Device1::OpenSharedResource(NT handle): Windows 7's way; expected to fail;
//   2. QueryInterface for ID3D11Device and ID3D11Device1 (and whether they are the same object);
//   3. ID3D11Device1::OpenSharedResource1(NT handle), then QueryInterface of the texture for ID3D10Texture2D;
//   4. ID3D10Device::CreateShaderResourceView on it;
//   5. CopyResource into a D3D10 staging texture and Map: the first pixel must be the red the D3D11 device wrote.
// Prints one line per step and "Qd1: yes" or "Qd1: no" per driver type. `ntshared cross`: a WARP client's buffer opened
// on every adapter's device (Cross, below). Standalone tool (static CRT), not a module.
//
// Build (from the repo root, in a VS x64 prompt):
//   cl /nologo /O2 /MT /EHsc tools\win10\d3dprobe\ntshared.cpp /Fe:build\d3dprobe\ntshared.exe /Fo:build\d3dprobe\
//      d3d10_1.lib d3d11.lib dxgi.lib

#include <windows.h>
#include <d3d10_1.h>
#include <d3d11_1.h>
#include <dxgi1_2.h>
#include <stdio.h>
#include <string.h>

static const UINT c_uFlags10 = 0x99;    // dwmcore's c_uCreateDeviceFlags

static void Line(const char *step, HRESULT hr)
{
    printf("  %-58s %s 0x%08lX\n", step, SUCCEEDED(hr) ? "ok  " : "FAIL", (unsigned long)hr);
}

template <typename T>
static void Release(T *&p)
{
    if (p)
        p->Release();
    p = nullptr;
}

static bool Probe(bool fWarp)
{
    printf("%s:\n", fWarp ? "WARP" : "hardware");
    const D3D10_FEATURE_LEVEL1 levels[] = {D3D10_FEATURE_LEVEL_10_1, D3D10_FEATURE_LEVEL_10_0, D3D10_FEATURE_LEVEL_9_3,
                                           D3D10_FEATURE_LEVEL_9_2, D3D10_FEATURE_LEVEL_9_1};
    ID3D10Device1 *p10 = nullptr;
    HRESULT hr = E_FAIL;
    for (D3D10_FEATURE_LEVEL1 level : levels)
    {
        hr = D3D10CreateDevice1(nullptr, fWarp ? D3D10_DRIVER_TYPE_WARP : D3D10_DRIVER_TYPE_HARDWARE, nullptr,
                                c_uFlags10, level, D3D10_1_SDK_VERSION, &p10);
        if (SUCCEEDED(hr))
        {
            printf("  D3D10CreateDevice1 feature level 0x%X\n", (unsigned)level);
            break;
        }
    }
    Line("D3D10CreateDevice1", hr);
    if (FAILED(hr))
        return false;

    // The D3D11 device on the D3D10.1 device's adapter (a DComp client's device stands in for it).
    IDXGIDevice *pDxgi = nullptr;
    IDXGIAdapter *pAdapter = nullptr;
    p10->QueryInterface(__uuidof(IDXGIDevice), (void **)&pDxgi);
    if (pDxgi)
        pDxgi->GetAdapter(&pAdapter);
    ID3D11Device *p11 = nullptr;
    ID3D11DeviceContext *pCtx = nullptr;
    hr = D3D11CreateDevice(pAdapter, pAdapter ? D3D_DRIVER_TYPE_UNKNOWN : (fWarp ? D3D_DRIVER_TYPE_WARP
                                                                                 : D3D_DRIVER_TYPE_HARDWARE),
                           nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0, D3D11_SDK_VERSION, &p11, nullptr,
                           &pCtx);
    Line("D3D11CreateDevice (client)", hr);
    D3D11_TEXTURE2D_DESC d = {};
    d.Width = d.Height = 64;
    d.MipLevels = d.ArraySize = 1;
    d.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    d.SampleDesc.Count = 1;
    d.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
    d.MiscFlags = D3D11_RESOURCE_MISC_SHARED_NTHANDLE | D3D11_RESOURCE_MISC_SHARED;
    ID3D11Texture2D *pTex11 = nullptr;
    if (SUCCEEDED(hr))
        hr = p11->CreateTexture2D(&d, nullptr, &pTex11);
    Line("client CreateTexture2D (SHARED_NTHANDLE | SHARED)", hr);
    HANDLE hShared = nullptr;
    if (SUCCEEDED(hr))
    {
        IDXGIResource1 *pRes = nullptr;
        hr = pTex11->QueryInterface(__uuidof(IDXGIResource1), (void **)&pRes);
        if (SUCCEEDED(hr))
            hr = pRes->CreateSharedHandle(nullptr, DXGI_SHARED_RESOURCE_READ | DXGI_SHARED_RESOURCE_WRITE, nullptr,
                                          &hShared);
        Release(pRes);
        Line("client CreateSharedHandle (NT handle)", hr);
        ID3D11RenderTargetView *pRtv = nullptr;
        if (SUCCEEDED(hr) && SUCCEEDED(p11->CreateRenderTargetView(pTex11, nullptr, &pRtv)))
        {
            const float red[4] = {1, 0, 0, 1};
            pCtx->ClearRenderTargetView(pRtv, red);
            // The clear must be done before the other device reads: nothing else orders the two devices here (a
            // DComp surface has its GPU fence for that, docs/dcomp-plan.md §5.5).
            D3D11_QUERY_DESC qd = {D3D11_QUERY_EVENT, 0};
            ID3D11Query *pQuery = nullptr;
            if (SUCCEEDED(p11->CreateQuery(&qd, &pQuery)))
            {
                pCtx->End(pQuery);
                BOOL fDone = FALSE;
                for (int i = 0; i < 5000 && pCtx->GetData(pQuery, &fDone, sizeof(fDone), 0) != S_OK; ++i)
                    Sleep(1);
                printf("  client clear done: %s\n", fDone ? "yes" : "no");
            }
            Release(pQuery);
            pCtx->Flush();
        }
        Release(pRtv);
    }

    bool fYes = false;
    if (hShared)
    {
        ID3D10Texture2D *pOld = nullptr;
        Line("1. ID3D10Device1::OpenSharedResource (expected to fail)",
             p10->OpenSharedResource(hShared, __uuidof(ID3D10Texture2D), (void **)&pOld));
        Release(pOld);

        ID3D11Device *pAs11 = nullptr;
        ID3D11Device1 *pAs11_1 = nullptr;
        Line("2. QueryInterface(ID3D11Device)", p10->QueryInterface(__uuidof(ID3D11Device), (void **)&pAs11));
        Line("2. QueryInterface(ID3D11Device1)", p10->QueryInterface(__uuidof(ID3D11Device1), (void **)&pAs11_1));
        if (pAs11)
        {
            IUnknown *pu10 = nullptr, *pu11 = nullptr;
            p10->QueryInterface(__uuidof(IUnknown), (void **)&pu10);
            pAs11->QueryInterface(__uuidof(IUnknown), (void **)&pu11);
            printf("  2. same object (IUnknown): %s\n", pu10 == pu11 ? "yes" : "no");
            Release(pu10);
            Release(pu11);
        }
        ID3D11Texture2D *pOpened = nullptr;
        ID3D10Texture2D *pAs10 = nullptr;
        ID3D10ShaderResourceView *pSrv = nullptr;
        if (pAs11_1)
        {
            hr = pAs11_1->OpenSharedResource1(hShared, __uuidof(ID3D11Texture2D), (void **)&pOpened);
            Line("3. ID3D11Device1::OpenSharedResource1", hr);
            if (SUCCEEDED(hr))
            {
                hr = pOpened->QueryInterface(__uuidof(ID3D10Texture2D), (void **)&pAs10);
                Line("3. texture QueryInterface(ID3D10Texture2D)", hr);
            }
            if (pAs10)
            {
                hr = p10->CreateShaderResourceView(pAs10, nullptr, &pSrv);
                Line("4. ID3D10Device::CreateShaderResourceView", hr);
                D3D10_TEXTURE2D_DESC sd;
                pAs10->GetDesc(&sd);
                sd.Usage = D3D10_USAGE_STAGING;
                sd.BindFlags = 0;
                sd.MiscFlags = 0;
                sd.CPUAccessFlags = D3D10_CPU_ACCESS_READ;
                ID3D10Texture2D *pStaging = nullptr;
                hr = p10->CreateTexture2D(&sd, nullptr, &pStaging);
                DWORD pixel = 0;
                if (SUCCEEDED(hr))
                {
                    p10->CopyResource(pStaging, pAs10);
                    D3D10_MAPPED_TEXTURE2D m;
                    hr = pStaging->Map(0, D3D10_MAP_READ, 0, &m);
                    if (SUCCEEDED(hr))
                    {
                        pixel = *(const DWORD *)m.pData;
                        pStaging->Unmap(0);
                    }
                }
                Line("5. CopyResource + Map", hr);
                printf("  5. first pixel 0x%08lX (red is 0xFFFF0000)\n", (unsigned long)pixel);
                fYes = SUCCEEDED(hr) && pSrv && pixel == 0xFFFF0000;
                Release(pStaging);
            }
        }
        Release(pSrv);
        Release(pAs10);
        Release(pOpened);
        Release(pAs11_1);
        Release(pAs11);
        CloseHandle(hShared);
    }
    Release(pTex11);
    Release(pCtx);
    Release(p11);
    Release(pAdapter);
    Release(pDxgi);
    Release(p10);
    printf("  Qd1: %s\n", fYes ? "yes" : "no");
    return fYes;
}

// `ntshared cross`: a buffer of a WARP client (explorer's DirectUI dialogs render on WARP), opened on each adapter's
// D3D10.1 device as dwmcore makes them (IDXGIFactory::EnumAdapters, D3D10CreateDevice1 with the adapter and
// D3D10_DRIVER_TYPE_HARDWARE). Prints the client's adapter LUID and, per adapter, its LUID and whether
// OpenSharedResource1 opens the buffer and reads its red. Returns 0 when exactly the adapter of the client's LUID opens it.
static bool Cross()
{
    printf("cross-adapter: a WARP client's buffer\n");
    ID3D11Device *p11 = nullptr;
    ID3D11DeviceContext *pCtx = nullptr;
    HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0,
                                   D3D11_SDK_VERSION, &p11, nullptr, &pCtx);
    Line("D3D11CreateDevice (client, WARP)", hr);
    if (FAILED(hr))
        return false;
    LUID luidClient = {};
    IDXGIDevice *pDxgi = nullptr;
    IDXGIAdapter *pClientAdapter = nullptr;
    if (SUCCEEDED(p11->QueryInterface(__uuidof(IDXGIDevice), (void **)&pDxgi)) &&
        SUCCEEDED(pDxgi->GetAdapter(&pClientAdapter)))
    {
        DXGI_ADAPTER_DESC ad;
        if (SUCCEEDED(pClientAdapter->GetDesc(&ad)))
        {
            luidClient = ad.AdapterLuid;
            printf("  client adapter \"%ls\" LUID %08lX:%08lX\n", ad.Description, (unsigned long)ad.AdapterLuid.HighPart,
                   (unsigned long)ad.AdapterLuid.LowPart);
        }
    }
    Release(pClientAdapter);
    Release(pDxgi);

    D3D11_TEXTURE2D_DESC d = {};
    d.Width = d.Height = 64;
    d.MipLevels = d.ArraySize = 1;
    d.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    d.SampleDesc.Count = 1;
    d.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
    d.MiscFlags = D3D11_RESOURCE_MISC_SHARED_NTHANDLE | D3D11_RESOURCE_MISC_SHARED;
    ID3D11Texture2D *pTex11 = nullptr;
    HANDLE hShared = nullptr;
    hr = p11->CreateTexture2D(&d, nullptr, &pTex11);
    if (SUCCEEDED(hr))
    {
        IDXGIResource1 *pRes = nullptr;
        hr = pTex11->QueryInterface(__uuidof(IDXGIResource1), (void **)&pRes);
        if (SUCCEEDED(hr))
            hr = pRes->CreateSharedHandle(nullptr, DXGI_SHARED_RESOURCE_READ | DXGI_SHARED_RESOURCE_WRITE, nullptr,
                                          &hShared);
        Release(pRes);
        ID3D11RenderTargetView *pRtv = nullptr;
        if (SUCCEEDED(hr) && SUCCEEDED(p11->CreateRenderTargetView(pTex11, nullptr, &pRtv)))
        {
            const float red[4] = {1, 0, 0, 1};
            pCtx->ClearRenderTargetView(pRtv, red);
            pCtx->Flush();
        }
        Release(pRtv);
    }
    Line("client shared texture (NT handle), cleared to red", hr);
    if (FAILED(hr))
    {
        Release(pTex11);
        Release(pCtx);
        Release(p11);
        return false;
    }

    const D3D10_FEATURE_LEVEL1 levels[] = {D3D10_FEATURE_LEVEL_10_1, D3D10_FEATURE_LEVEL_10_0, D3D10_FEATURE_LEVEL_9_3,
                                           D3D10_FEATURE_LEVEL_9_2, D3D10_FEATURE_LEVEL_9_1};
    IDXGIFactory *pFactory = nullptr;
    hr = CreateDXGIFactory(__uuidof(IDXGIFactory), (void **)&pFactory);
    Line("CreateDXGIFactory", hr);
    bool fExpected = SUCCEEDED(hr);
    IDXGIAdapter *pAdapter = nullptr;
    for (UINT i = 0; pFactory && pFactory->EnumAdapters(i, &pAdapter) != DXGI_ERROR_NOT_FOUND; ++i)
    {
        DXGI_ADAPTER_DESC ad = {};
        pAdapter->GetDesc(&ad);
        const bool fClients = ad.AdapterLuid.LowPart == luidClient.LowPart &&
                              ad.AdapterLuid.HighPart == luidClient.HighPart;
        printf(" adapter %u \"%ls\" LUID %08lX:%08lX%s\n", i, ad.Description, (unsigned long)ad.AdapterLuid.HighPart,
               (unsigned long)ad.AdapterLuid.LowPart, fClients ? " (the client's)" : "");
        // dwmcore's CD3DDeviceTable::CreateD3DDevice caps an adapter whose WDDM version is below 1.1 at 9.3, and
        // CDXGIAdapterLimited reads the version through the adapter's first output: one without outputs (the Basic
        // Render Driver's) gets 0, so 9.3.
        IDXGIOutput *pOutput = nullptr;
        const bool fOutputs = SUCCEEDED(pAdapter->EnumOutputs(0, &pOutput));
        Release(pOutput);
        ID3D10Device1 *p10 = nullptr;
        hr = E_FAIL;
        for (D3D10_FEATURE_LEVEL1 level : levels)
        {
            if (!fOutputs && level > D3D10_FEATURE_LEVEL_9_3)
                continue;
            hr = D3D10CreateDevice1(pAdapter, D3D10_DRIVER_TYPE_HARDWARE, nullptr, c_uFlags10, level,
                                    D3D10_1_SDK_VERSION, &p10);
            if (SUCCEEDED(hr))
            {
                printf("  feature level 0x%X%s\n", (unsigned)level, fOutputs ? "" : " (no outputs: 9.3 at most)");
                break;
            }
        }
        Line("D3D10CreateDevice1 (the adapter, HARDWARE)", hr);
        bool fOpened = false;
        if (p10)
        {
            ID3D11Device1 *pAs11_1 = nullptr;
            ID3D11Texture2D *pOpened = nullptr;
            ID3D10Texture2D *pAs10 = nullptr;
            hr = p10->QueryInterface(__uuidof(ID3D11Device1), (void **)&pAs11_1);
            if (SUCCEEDED(hr))
                hr = pAs11_1->OpenSharedResource1(hShared, __uuidof(ID3D11Texture2D), (void **)&pOpened);
            Line("ID3D11Device1::OpenSharedResource1", hr);
            if (SUCCEEDED(hr))
                hr = pOpened->QueryInterface(__uuidof(ID3D10Texture2D), (void **)&pAs10);
            if (pAs10)
            {
                D3D10_TEXTURE2D_DESC sd;
                pAs10->GetDesc(&sd);
                sd.Usage = D3D10_USAGE_STAGING;
                sd.BindFlags = 0;
                sd.MiscFlags = 0;
                sd.CPUAccessFlags = D3D10_CPU_ACCESS_READ;
                ID3D10Texture2D *pStaging = nullptr;
                DWORD pixel = 0;
                hr = p10->CreateTexture2D(&sd, nullptr, &pStaging);
                if (SUCCEEDED(hr))
                {
                    p10->CopyResource(pStaging, pAs10);
                    D3D10_MAPPED_TEXTURE2D m;
                    hr = pStaging->Map(0, D3D10_MAP_READ, 0, &m);
                    if (SUCCEEDED(hr))
                    {
                        pixel = *(const DWORD *)m.pData;
                        pStaging->Unmap(0);
                    }
                }
                Line("CopyResource + Map", hr);
                printf("  first pixel 0x%08lX (red is 0xFFFF0000)\n", (unsigned long)pixel);
                fOpened = SUCCEEDED(hr) && pixel == 0xFFFF0000;
                Release(pStaging);
            }
            Release(pAs10);
            Release(pOpened);
            Release(pAs11_1);
        }
        printf("  opens the client's buffer: %s\n", fOpened ? "yes" : "no");
        fExpected = fExpected && fOpened == fClients;
        Release(p10);
        Release(pAdapter);
    }
    Release(pFactory);
    CloseHandle(hShared);
    Release(pTex11);
    Release(pCtx);
    Release(p11);
    printf("  only the client's adapter opens it: %s\n", fExpected ? "yes" : "no");
    return fExpected;
}

int main(int argc, char **argv)
{
    OSVERSIONINFOW v = {sizeof(v)};
#pragma warning(suppress : 4996)
    GetVersionExW(&v);
    printf("build %lu (as the manifest-less process sees it; KUSER_SHARED_DATA: %lu)\n", v.dwBuildNumber,
           *(volatile ULONG *)0x7FFE0260 & 0xFFFF);
    if (argc > 1 && !strcmp(argv[1], "cross"))
        return Cross() ? 0 : 1;
    bool hw = Probe(false);
    bool warp = Probe(true);
    return hw && warp ? 0 : 1;
}
