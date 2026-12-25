// The D3D device layer on this machine: the DXGI enumeration, the device table and
// manager (hardware, when the machine has an adapter dwmcore accepts), a CD3DDeviceLevel1 on WARP, the resource
// manager's lists and eviction, render targets with clear, draw and read-back, and the vertex builder drawing.

#include "DeviceTestCommon.h"
#include "CD3DModuleLoader.h"
#include "CD3DDeviceManager.h"
#include "CD3DDeviceTable.h"
#include "CD3DSurface.h"
#include "CD3DTexture.h"
#include "CD3DLockableTexture.h"
#include "CD3DVidMemOnlyTexture.h"
#include "CHwVidMemTextureManager.h"
#include "CHwD3DVertexBuffer.h"
#include "CHwD3DIndexBuffer.h"
#include "CHwTVertexBuffer.h"
#include "CBufferDispenser.h"
#include "CDisplayManager.h"
#include "MilImaging.h"
#include "PixelConvert.h"
#include "Instrumentation.h"
#include "D3DHelpers.h"
#include "FakeWin7Imports.h"
#include "platform/Platform.h"

const GUID c_guidDeviceTestKey = { 0x8c1e2a3b, 0x51d7, 0x4f6a, { 0x9e, 0x10, 0x2b, 0x33, 0x44, 0x55, 0x66, 0x77 } };


bool LoadTestShaders()
{
    static int s_state;     // 0 not tried, 1 loaded, 2 failed
    if (!s_state)
    {
        HMODULE hModule = LoadLibraryExA(DWMCORE_BUILT_DLL_PATH, nullptr,
                                         LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE);
        if (!hModule)
        {
            printf("  (no built dwmcore.dll for the shader blobs: %s)\n", DWMCORE_BUILT_DLL_PATH);
            s_state = 2;
            return false;
        }
        g_DllInstance = hModule;
        Load_g_rgVertexShaders();
        Load_g_rgPixelShaders();
        s_state = g_rgVertexShaders[0].pBytecode && g_rgPixelShaders[0].pBytecode ? 1 : 2;
    }
    return s_state == 1;
}

bool WarpTestDevice::Create(D3D10_FEATURE_LEVEL1 featureLevel)
{
    if (!LoadTestShaders())
        return false;

    HRESULT hr = D3D10CreateDevice1(nullptr, D3D10_DRIVER_TYPE_WARP, nullptr, 0x99, featureLevel, D3D10_1_SDK_VERSION,
                                    &pD3DDevice);
    if (FAILED(hr))
    {
        printf("  (no WARP device: 0x%08X)\n", (unsigned)hr);
        return false;
    }

    IDXGIDevice *pDXGIDevice = nullptr;
    IDXGIAdapter *pDXGIAdapter = nullptr;
    pD3DDevice->QueryInterface(__uuidof(IDXGIDevice), (void **)&pDXGIDevice);
    pDXGIDevice->GetAdapter(&pDXGIAdapter);
    pDXGIDevice->Release();
    hr = CDXGIAdapterLimited::Create(pDXGIAdapter, 0, &pAdapter);
    pDXGIAdapter->Release();
    CHECK_EQ(hr, S_OK);
    if (FAILED(hr))
        return false;

    pEnumeration = HeapNewClear<CDXGIEnumeration>();
    pEnumeration->AddRef();
    pAdapter->AddRef();
    pEnumeration->m_rgpAdapters.Add(pAdapter);
    CD3DRegistryDatabase::InitializeFromRegistry(pEnumeration);

    hr = CD3DDeviceLevel1::Create(c_guidDeviceTestKey, pD3DDevice, pEnumeration, pAdapter, nullptr, &pDevice);
    CHECK_EQ(hr, S_OK);
    return SUCCEEDED(hr);
}

void WarpTestDevice::Destroy()
{
    if (pDevice)
    {
        pDevice->Release();     // no pool: the last Release deletes it
        pDevice = nullptr;
    }
    if (pAdapter)
    {
        pAdapter->Release();
        pAdapter = nullptr;
    }
    if (pEnumeration)
    {
        pEnumeration->Release();
        pEnumeration = nullptr;
    }
    if (pD3DDevice)
    {
        pD3DDevice->Release();
        pD3DDevice = nullptr;
    }
    CD3DRegistryDatabase::Cleanup();
}

namespace
{
    // A render target surface (BGRA8, render target and shader resource).
    CD3DSurface *CreateTarget(CD3DDeviceLevel1 *pDevice, UINT width, UINT height)
    {
        D3D10_TEXTURE2D_DESC desc = {};
        desc.Width = width;
        desc.Height = height;
        desc.MipLevels = 1;
        desc.ArraySize = 1;
        desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        desc.SampleDesc.Count = 1;
        desc.Usage = D3D10_USAGE_DEFAULT;
        desc.BindFlags = D3D10_BIND_RENDER_TARGET | D3D10_BIND_SHADER_RESOURCE;
        CD3DSurface *pSurface = nullptr;
        HRESULT hr = CD3DSurface::Create(pDevice->GetResourceManager(), desc, nullptr, &pSurface);
        CHECK_EQ(hr, S_OK);
        return pSurface;
    }

    // Reads the whole surface back through CD3DSurface::CopyPixelsToBitmap into a client-memory bitmap.
    bool ReadBack(CD3DSurface *pSurface, UINT width, UINT height, DWORD *pPixels)
    {
        IMILBitmap *pBitmap = nullptr;
        HRESULT hr = MILHrCreateBitmapFromMemory(width, height, DXGI_FORMAT_B8G8R8A8_UNORM, true, ColorSpace_sRGB,
                                                 4 * width, 4 * width * height, (BYTE *)pPixels, &pBitmap);
        CHECK_EQ(hr, S_OK);
        if (FAILED(hr))
            return false;
        CMilRectU rc;
        rc.left = 0;
        rc.top = 0;
        rc.right = width;
        rc.bottom = height;
        hr = pSurface->CopyPixelsToBitmap(rc, 0, nullptr, pBitmap, 0, 0);
        CHECK_EQ(hr, S_OK);
        pBitmap->Release();
        return SUCCEEDED(hr);
    }

    // The states the vertex-colour draws use: VS 1 (position, TEXCOORD0 colour) and PS 0 (the colour), no blending,
    // the XYZDUV2 layout.
    void SetColorDrawState(CD3DDeviceLevel1 *pDevice)
    {
        CHwRenderStateManager *pManager = pDevice->GetRenderStateManager();
        ID3D10VertexShader *pVertexShader = nullptr;
        ID3D10PixelShader *pPixelShader = nullptr;
        CHECK_EQ(pDevice->LoadVertexShaderFromPrecompiledEntry(1, &pVertexShader), S_OK);
        CHECK_EQ(pDevice->LoadPixelShaderFromPrecompiledEntry(0, &pPixelShader), S_OK);
        pManager->ForceSetVertexShader(pVertexShader);
        pManager->ForceSetPixelShader(pPixelShader);
        pVertexShader->Release();
        pPixelShader->Release();
        pManager->ForceSetBlendState(pDevice->GetBlendState(BlendModeType::Copy), nullptr);
        pManager->ForceSetRasterizerState(pDevice->GetRasterizerState(1));
        pManager->Set2DTransformForVertexShader(0);
        pManager->UpdateConstantBuffers();
    }

    // What PS 0 writes for a vertex diffuse: the diffuse's bytes are read as R8G8B8A8 and output swizzled .zyxw, so
    // a BGRA8 target gets the vertex's byte 0 in its blue channel... i.e. the DWORD comes back unchanged.
    DWORD ExpectedPixel(DWORD dwVertexDiffuse)
    {
        return dwVertexDiffuse;
    }
}

TEST(Device_RegistryDatabase)
{
    CDXGIEnumeration *pEnumeration = HeapNewClear<CDXGIEnumeration>();
    pEnumeration->AddRef();
    CHECK_EQ(CD3DRegistryDatabase::InitializeFromRegistry(pEnumeration), S_OK);     // no adapters: nothing added
    LUID luid = { 0x1234, 0x5678 };
    bool fEnabled = true;
    CHECK_EQ(CD3DRegistryDatabase::IsAdapterEnabled(luid, &fEnabled), E_INVALIDARG);
    CHECK(!fEnabled);
    pEnumeration->Release();

    WarpTestDevice warp;
    if (!warp.Create())
        return;
    LUID luidWarp = warp.pAdapter->GetLuid();
    CHECK_EQ(CD3DRegistryDatabase::IsAdapterEnabled(luidWarp, &fEnabled), S_OK);
    CHECK(fEnabled);
    for (UINT i = 0; i < 4; i++)
        CHECK_EQ(CD3DRegistryDatabase::HandleAdapterUnexpectedError(luidWarp), S_OK);
    CHECK_EQ(CD3DRegistryDatabase::IsAdapterEnabled(luidWarp, &fEnabled), S_OK);
    CHECK(fEnabled);
    CHECK_EQ(CD3DRegistryDatabase::HandleAdapterUnexpectedError(luidWarp), S_OK);
    CHECK_EQ(CD3DRegistryDatabase::IsAdapterEnabled(luidWarp, &fEnabled), S_OK);
    CHECK(!fEnabled);
    CHECK_EQ(CD3DRegistryDatabase::DisableAdapter(luid), E_INVALIDARG);
}

TEST(Device_WarpInit)
{
    WarpTestDevice warp;
    if (!warp.Create())
        return;
    CD3DDeviceLevel1 *pDevice = warp.pDevice;

    const CDirect3DCaps &caps = pDevice->GetCaps();
    CHECK_EQ(caps.m_featureLevel, D3D10_FEATURE_LEVEL_10_1);
    CHECK_EQ(caps.m_uMaxTextureWidth, 8192);
    CHECK_EQ(caps.m_cMaxPrimitives, 0x55555555);
    CHECK_EQ(caps.m_uPixelShaderVersion, 4);
    CHECK_EQ(caps.m_cMaxTextureStages, 8);
    CHECK_EQ(pDevice->GetTier(), 2);
    CHECK_EQ(pDevice->GetDeviceState(), S_OK);

    // The shared state objects, the input layouts and the common shaders.
    for (UINT i = 0; i < c_cBlendModes; i++)
        CHECK(pDevice->GetBlendState(i) != nullptr);
    for (UINT i = 0; i < c_cSamplerModes; i++)
        CHECK(pDevice->GetSamplerState(i) != nullptr);
    for (UINT i = 0; i < c_cRasterizerModes; i++)
        CHECK(pDevice->GetRasterizerState(i) != nullptr);
    for (UINT i = 0; i < VertexType::Count; i++)
        CHECK(pDevice->GetInputLayout(i) != nullptr);
    for (UINT i = 0; i < 4; i++)
        CHECK(pDevice->GetCachedVertexShader(i) != nullptr);
    for (UINT i = 0; i < 6; i++)
        CHECK(pDevice->GetCachedPixelShader(i) != nullptr);
    CHECK(pDevice->GetCachedPixelShader(6) == nullptr);
    CHECK(pDevice->GetDynamicVertexBuffer() != nullptr);
    CHECK(pDevice->GetDynamicIndexBuffer() != nullptr);
    CHECK_EQ(pDevice->GetResourceManager()->GetVideoMemoryUsage(), c_cbDynamicVertexBuffer + c_cbDynamicIndexBuffer);

    // Formats.
    DXGI_FORMAT format;
    CHECK_EQ(pDevice->GetSupportedTextureFormat(DXGI_FORMAT_B8G8R8X8_UNORM, DXGI_FORMAT_B8G8R8A8_UNORM, false, false,
                                                &format), S_OK);
    CHECK_EQ(format, DXGI_FORMAT_B8G8R8X8_UNORM);
    CHECK_EQ(pDevice->GetSupportedTextureFormat(DXGI_FORMAT_R16G16B16A16_FLOAT, DXGI_FORMAT_R32G32B32A32_FLOAT, false,
                                                false, &format), S_OK);
    CHECK_EQ(format, DXGI_FORMAT_R16G16B16A16_FLOAT);
    CHECK_EQ(pDevice->CheckRenderTargetFormat(DXGI_FORMAT_B8G8R8A8_UNORM), S_OK);
    CHECK_EQ(pDevice->CheckRenderTargetFormat(DXGI_FORMAT_R8_UNORM), E_INVALIDARG);

    // The device lock.
    CHECK(pDevice->IsProtected(false));
    CHECK(!pDevice->IsProtected(true));
    pDevice->Enter();
    CHECK(pDevice->IsProtected(true));
    pDevice->Enter();
    pDevice->Leave();
    CHECK(pDevice->IsProtected(true));
    pDevice->Leave();
    CHECK(!pDevice->IsProtected(true));

    // A 9.1 device: smaller limits.
    WarpTestDevice warp91;
    if (warp91.Create(D3D10_FEATURE_LEVEL_9_1))
    {
        const CDirect3DCaps &caps91 = warp91.pDevice->GetCaps();
        CHECK_EQ(caps91.m_featureLevel, D3D10_FEATURE_LEVEL_9_1);
        CHECK_EQ(caps91.m_uPixelShaderVersion, 2);
        CHECK_EQ(caps91.m_cMaxPrimitives, 0xFFFF);
        CHECK(caps91.m_uMaxTextureWidth == 2048 || caps91.m_uMaxTextureWidth == 4096);
    }
}

TEST(Device_ResourceManagerLifetime)
{
    WarpTestDevice warp;
    if (!warp.Create())
        return;
    CD3DDeviceLevel1 *pDevice = warp.pDevice;
    CD3DResourceManager *pManager = pDevice->GetResourceManager();
    UINT cbBase = pManager->GetVideoMemoryUsage();

    D3D10_TEXTURE2D_DESC desc = {};
    desc.Width = 64;
    desc.Height = 32;
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D10_USAGE_DEFAULT;
    desc.BindFlags = D3D10_BIND_SHADER_RESOURCE;

    // Two evictable textures used in two frames: the first one becomes the LRU of the previous frames.
    CD3DVidMemOnlyTexture *pOld = nullptr, *pNew = nullptr;
    CHECK_EQ(CD3DVidMemOnlyTexture::Create(&desc, true, pDevice, &pOld, nullptr), S_OK);
    CHECK_EQ(pManager->GetVideoMemoryUsage(), cbBase + 64 * 32 * 4);
    pDevice->AdvanceFrame(1);
    CHECK(DeviceTestAccess::FindLRU(pManager) == pOld);
    CHECK_EQ(CD3DVidMemOnlyTexture::Create(&desc, true, pDevice, &pNew, nullptr), S_OK);
    pDevice->AdvanceFrame(2);
    CHECK(DeviceTestAccess::FindLRU(pManager) == pOld);
    CHECK(DeviceTestAccess::FindMRU(pManager) == nullptr);

    // Out of memory: the least recently used texture is destroyed (the wrapper stays, invalid).
    CHECK(pManager->FreeSomeVideoMemory(E_OUTOFMEMORY));
    CHECK(!pOld->IsValid());
    CHECK(pNew->IsValid());
    CHECK(!pManager->FreeSomeVideoMemory(E_FAIL));
    CHECK_EQ(pManager->GetVideoMemoryUsage(), cbBase + 64 * 32 * 4);
    pOld->Release();        // detached: deleted at once

    // A texture's last reference: it waits on the unused list, then for the next frame (delayed release).
    CD3DSurface *pLevel = nullptr;
    CHECK_EQ(pNew->GetD3DSurfaceLevel(0, &pLevel), S_OK);
    CHECK(pLevel->GetShaderResourceViewNoRef() != nullptr);
    pLevel->Release();
    pNew->Release();
    CHECK_EQ(pManager->GetVideoMemoryUsage(), cbBase + 64 * 32 * 4);
    CHECK_EQ(pManager->DestroyResources(CD3DResourceManager::DestroyResourcesStyle_HonorDelayedRelease), 0u);    // moved, not counted
    CHECK_EQ(pManager->GetVideoMemoryUsage(), cbBase + 64 * 32 * 4);
    pDevice->AdvanceFrame(3);
    CHECK_EQ(pManager->GetVideoMemoryUsage(), cbBase);

    // A surface is destroyed with the next DestroyResources (no delayed release).
    CD3DSurface *pSurface = CreateTarget(pDevice, 16, 16);
    CHECK_EQ(pManager->GetVideoMemoryUsage(), cbBase + 16 * 16 * 4);
    pSurface->Release();
    CHECK_EQ(pManager->DestroyResources(CD3DResourceManager::DestroyResourcesStyle_HonorDelayedRelease), 1u);
    CHECK_EQ(pManager->GetVideoMemoryUsage(), cbBase);

    // A lockable texture and the system-memory path of CHwVidMemTextureManager.
    D3D10_TEXTURE2D_DESC descDynamic = desc;
    descDynamic.Usage = D3D10_USAGE_DYNAMIC;
    descDynamic.CPUAccessFlags = D3D10_CPU_ACCESS_WRITE;
    CD3DLockableTexture *pLockable = nullptr;
    CHECK_EQ(pDevice->CreateLockableTexture(&descDynamic, &pLockable), S_OK);
    D3DLOCKED_RECT locked = {};
    RECT rcAll = { 0, 0, 64, 32 };
    CHECK_EQ(pLockable->LockRect(&locked, &rcAll, D3D10_MAP_WRITE_DISCARD), S_OK);
    CHECK(locked.pBits != nullptr);
    pLockable->UnlockRect();
    pLockable->Release();

    CHwVidMemTextureManager manager;
    CHECK(!manager.HasRealizationParameters());
    manager.SetRealizationParameters(pDevice, DXGI_FORMAT_B8G8R8A8_UNORM, 8, 8, TMML_One);
    CHECK(manager.HasRealizationParameters());
    LOCKED_RECT lockedSys = {};
    CHECK_EQ(manager.ReCreateAndLockSysMemSurface(&lockedSys), S_OK);
    for (UINT y = 0; y < 8; y++)
    {
        for (UINT x = 0; x < 8; x++)
            ((DWORD *)(lockedSys.pBits + y * lockedSys.Pitch))[x] = 0xFF102030;
    }
    manager.UnlockSysMemSurface();
    CHECK_EQ(manager.PushBitsToVidMemTexture(), S_OK);
    CHECK(manager.GetVidMemTextureNoRef() != nullptr);
    manager.PrepareForNewRealization();
    CHECK(!manager.HasRealizationParameters());

    pDevice->AdvanceFrame(4);
    pDevice->AdvanceFrame(5);
    CHECK_EQ(pManager->GetVideoMemoryUsage(), cbBase);
}

// OpenDWM: the intermediates' textures are used again (CD3DResourceManager::TakeRecycledTexture).
TEST(Device_RecycledTextures)
{
    WarpTestDevice warp;
    if (!warp.Create())
        return;
    CD3DDeviceLevel1 *pDevice = warp.pDevice;
    CD3DResourceManager *pManager = pDevice->GetResourceManager();
    const UINT cbBase = pManager->GetVideoMemoryUsage();

    D3D10_TEXTURE2D_DESC desc = {};
    desc.Width = 64;
    desc.Height = 32;
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D10_USAGE_DEFAULT;
    desc.BindFlags = D3D10_BIND_SHADER_RESOURCE | D3D10_BIND_RENDER_TARGET;
    D3D10_TEXTURE2D_DESC descOther = desc;
    descOther.Width = 65;

    // Released: taken again in the same frame, once, and only for its own description.
    CD3DVidMemOnlyTexture *pTexture = nullptr;
    CHECK_EQ(CD3DVidMemOnlyTexture::Create(&desc, false, pDevice, &pTexture, nullptr), S_OK);
    pTexture->m_fRecyclable = true;
    CHECK(pManager->TakeRecycledTexture(desc) == nullptr);      // in use
    pTexture->SetAsEvictable();
    pTexture->Release();
    CHECK(pManager->TakeRecycledTexture(descOther) == nullptr);
    CHECK(pManager->TakeRecycledTexture(desc) == pTexture);
    CHECK(pManager->TakeRecycledTexture(desc) == nullptr);
    CHECK(pTexture->IsValid());
    CHECK_EQ(pManager->GetVideoMemoryUsage(), cbBase + 64 * 32 * 4);

    // It waits 60 frames for the next user, then goes.
    pTexture->Release();
    UINT uFrame = 1;
    for (; uFrame <= 60; uFrame++)
        pDevice->AdvanceFrame(uFrame);
    CHECK(pManager->TakeRecycledTexture(desc) == pTexture);
    pTexture->Release();
    for (; uFrame <= 125; uFrame++)
        pDevice->AdvanceFrame(uFrame);
    CHECK_EQ(pManager->GetVideoMemoryUsage(), cbBase);
    CHECK(pManager->TakeRecycledTexture(desc) == nullptr);

    // One whose surface is still held is not used again.
    CD3DSurface *pLevel = nullptr;
    CHECK_EQ(CD3DVidMemOnlyTexture::Create(&desc, false, pDevice, &pTexture, nullptr), S_OK);
    pTexture->m_fRecyclable = true;
    CHECK_EQ(pTexture->GetD3DSurfaceLevel(0, &pLevel), S_OK);
    pTexture->Release();
    CHECK(pManager->TakeRecycledTexture(desc) == nullptr);
    pLevel->Release();
    for (; uFrame <= 190; uFrame++)
        pDevice->AdvanceFrame(uFrame);
    CHECK_EQ(pManager->GetVideoMemoryUsage(), cbBase);

    // Out of memory: the waiting ones go first.
    CHECK_EQ(CD3DVidMemOnlyTexture::Create(&desc, false, pDevice, &pTexture, nullptr), S_OK);
    pTexture->m_fRecyclable = true;
    pTexture->Release();
    pManager->DestroyResources(CD3DResourceManager::DestroyResourcesStyle_HonorDelayedRelease);
    CHECK(pManager->FreeSomeVideoMemory(E_OUTOFMEMORY));
    CHECK(pManager->TakeRecycledTexture(desc) == nullptr);
    while (pManager->FreeSomeVideoMemory(E_OUTOFMEMORY))
        ;
    CHECK_EQ(pManager->GetVideoMemoryUsage(), cbBase);

    // Left waiting: the device's end destroys it.
    CHECK_EQ(CD3DVidMemOnlyTexture::Create(&desc, false, pDevice, &pTexture, nullptr), S_OK);
    pTexture->m_fRecyclable = true;
    pTexture->Release();
    pDevice->AdvanceFrame(uFrame);
}

TEST(Device_WarpClearDrawReadBack)
{
    WarpTestDevice warp;
    if (!warp.Create())
        return;
    CD3DDeviceLevel1 *pDevice = warp.pDevice;
    const UINT c_size = 32;
    CD3DSurface *pTarget = CreateTarget(pDevice, c_size, c_size);
    if (!pTarget)
        return;

    pDevice->Enter();
    pDevice->SetRenderTarget(pTarget);
    CHECK(pDevice->GetCurrentRenderTargetNoRef() == pTarget);
    MilPointAndSizeL rcViewport = pDevice->GetRenderStateManager()->GetViewport();
    CHECK_EQ(rcViewport.Width, (int)c_size);
    CHECK_EQ(rcViewport.Height, (int)c_size);

    CMILSurfaceRect rcClip(0, 0, c_size, c_size);
    CHECK_EQ(pDevice->SetClipRect(&rcClip), S_OK);
    CMILSurfaceRect rcOutside(c_size + 4, 0, c_size + 8, 4);
    CHECK_EQ(pDevice->SetClipRect(&rcOutside), WGXHR_CLIPPEDTOEMPTY);

    D3DCOLORVALUE clear = { 0.0f, 0.0f, 1.0f, 1.0f };     // blue
    CHECK_EQ(pDevice->Clear(&clear), S_OK);
    DWORD rgPixels[c_size * c_size] = {};
    CHECK(ReadBack(pTarget, c_size, c_size, rgPixels));
    CHECK_EQ(rgPixels[0], 0xFF0000FF);
    CHECK_EQ(rgPixels[c_size * c_size - 1], 0xFF0000FF);

    // One triangle over the top-left half, in device pixels (the surface-to-clip transform maps them).
    SetColorDrawState(pDevice);
    pDevice->GetVertexBufferXYZDUV2()->SendVertexFormat(pDevice);
    const DWORD c_dwDiffuse = 0xFF336699;
    CD3DVertexXYZDUV2 rgVertices[3] = {};
    float rgPos[3][2] = { { 0.0f, 0.0f }, { (float)c_size, 0.0f }, { 0.0f, (float)c_size } };
    for (UINT i = 0; i < 3; i++)
    {
        rgVertices[i].X = rgPos[i][0];
        rgVertices[i].Y = rgPos[i][1];
        rgVertices[i].Z = 0.5f;
        rgVertices[i].Diffuse = c_dwDiffuse;
    }
    CHECK_EQ(pDevice->DrawPrimitiveUP(D3D10_PRIMITIVE_TOPOLOGY_TRIANGLELIST, rgVertices, 3, sizeof(CD3DVertexXYZDUV2)),
             S_OK);
    CHECK(ReadBack(pTarget, c_size, c_size, rgPixels));
    CHECK_EQ(rgPixels[2 * c_size + 2], ExpectedPixel(c_dwDiffuse));
    CHECK_EQ(rgPixels[(c_size - 2) * c_size + (c_size - 2)], 0xFF0000FF);

    pDevice->SetRenderTarget(nullptr);
    CHECK(pDevice->GetCurrentRenderTargetNoRef() == nullptr);
    pDevice->Leave();
    pTarget->Release();
}

TEST(Device_VertexBuilderDraws)
{
    WarpTestDevice warp;
    if (!warp.Create())
        return;
    CD3DDeviceLevel1 *pDevice = warp.pDevice;
    const UINT c_size = 32;
    CD3DSurface *pTarget = CreateTarget(pDevice, c_size, c_size);
    if (!pTarget)
        return;

    pDevice->Enter();
    pDevice->SetRenderTarget(pTarget);
    D3DCOLORVALUE clear = { 0.0f, 0.0f, 0.0f, 0.0f };
    pDevice->Clear(&clear);
    SetColorDrawState(pDevice);

    // XY geometry, Z and a constant diffuse generated (the fast <10,0> expansion).
    CHwVertexBuffer::Builder *pBuilder = nullptr;
    CHECK_EQ(CHwVertexBuffer::Builder::Create(MILVFAttrXY, MILVFAttrXYZ | MILVFAttrDiffuse, MILVFAttrNone, nullptr,
                                              pDevice, nullptr, &pBuilder), S_OK);
    if (!pBuilder)
        return;
    CHECK_EQ(pBuilder->GetVertexType(), (int)VertexType::XYZDUV2);
    auto *pTyped = static_cast<CHwTVertexBuffer<CD3DVertexXYZDUV2>::Builder *>(pBuilder);
    CHwTVertexMappings<CD3DVertexXYZDUV2> &map = DeviceTestAccess::Map<CD3DVertexXYZDUV2>(pTyped);
    D3DCOLORVALUE red = { 1.0f, 0.0f, 0.0f, 1.0f };
    map.m_colorStatic = red;
    map.m_mvfMapped |= MILVFAttrDiffuse;
    CHECK_EQ(pBuilder->FinalizeMappings(), S_OK);
    CHECK_EQ(pBuilder->BeginBuilding(), S_OK);
    CHECK(pBuilder->IsEmpty());

    MilPoint2F rgQuad[4] = { { 4.0f, 4.0f }, { 20.0f, 4.0f }, { 20.0f, 12.0f }, { 4.0f, 12.0f } };
    CHECK_EQ(pBuilder->AddParallelogram(rgQuad), S_OK);
    CHECK(!pBuilder->IsEmpty());
    CHECK_EQ(DeviceTestAccess::StripCount(pDevice->GetVertexBufferXYZDUV2()), 6u);
    MilPoint2F rgTriangle[3] = { { 24.0f, 20.0f }, { 30.0f, 20.0f }, { 24.0f, 30.0f } };
    CHECK_EQ(pBuilder->AddTriangle(rgTriangle), S_OK);

    pDevice->GetVertexBufferXYZDUV2()->SendVertexFormat(pDevice);
    CHwVertexBuffer *pVertexBuffer = nullptr;
    CHECK_EQ(pBuilder->EndBuilding(&pVertexBuffer), S_OK);
    CHECK(pVertexBuffer == pDevice->GetVertexBufferXYZDUV2());
    CHECK_EQ(pBuilder->DrawPrimitive(pDevice), S_OK);

    DWORD rgPixels[c_size * c_size] = {};
    CHECK(ReadBack(pTarget, c_size, c_size, rgPixels));
    D3DCOLORVALUE redColor = red;
    DWORD dwRed = Convert_MilColorF_scRGB_To_Premultiplied_MilColorB_sRGB(&redColor);
    DWORD dwVertex = (dwRed & 0xFF00FF00) | ((dwRed >> 16) & 0xFF) | ((dwRed & 0xFF) << 16);
    CHECK_EQ(rgPixels[8 * c_size + 10], ExpectedPixel(dwVertex));      // inside the quad
    CHECK_EQ(rgPixels[22 * c_size + 25], ExpectedPixel(dwVertex));     // inside the triangle
    CHECK_EQ(rgPixels[1 * c_size + 1], 0u);                           // outside

    // The flush without an out pointer starts over on an empty buffer.
    CHECK_EQ(pBuilder->FlushInternal(nullptr), S_OK);
    CHECK(pBuilder->IsEmpty());
    delete pBuilder;

    pDevice->SetRenderTarget(nullptr);
    pDevice->Leave();
    pTarget->Release();
}

TEST(Device_HardwareManager)
{
    if (!LoadTestShaders())
        return;

    CDXGIEnumeration *pEnumeration = nullptr;
    HRESULT hr = CD3DModuleLoader::CreateD3DObjects(&pEnumeration);
    if (FAILED(hr))
    {
        // IDXGIFactoryDWM or the Windows 7 display device states may be missing on this OS.
        printf("  (no DXGI enumeration here: 0x%08X)\n", (unsigned)hr);
        return;
    }
    CHECK(pEnumeration->GetAdapterCount() > 0);

    // The device table keeps one ID3D10Device1 per adapter.
    CDXGIAdapterLimited *pAdapter = pEnumeration->GetAdapterNoRef(0);
    ID3D10Device1 *pD3D1 = nullptr, *pD3D2 = nullptr;
    hr = CD3DDeviceTable::GetD3DDeviceTable()->GetD3DDeviceForAdapter(pAdapter, &pD3D1);
    if (FAILED(hr))
    {
        printf("  (no hardware device on adapter 0: 0x%08X)\n", (unsigned)hr);
        pEnumeration->Release();
        return;
    }
    CHECK_EQ(CD3DDeviceTable::GetD3DDeviceTable()->GetD3DDeviceForAdapter(pAdapter, &pD3D2), S_OK);
    CHECK(pD3D1 == pD3D2);
    printf("    adapter 0: feature level 0x%X, WDDM version %u\n", pD3D1->GetFeatureLevel(),
           pAdapter->GetDriverVersion());
    pD3D1->Release();
    pD3D2->Release();

    // The device manager: one CD3DDeviceLevel1 per (adapter, key).
    g_DisplayManager.m_pEnumeration = pEnumeration;
    CD3DDeviceManager *pManager = CD3DDeviceManager::Get();
    CD3DDeviceLevel1 *pDevice1 = nullptr, *pDevice2 = nullptr, *pDevice3 = nullptr;
    hr = pManager->GetD3DDeviceCreationParams(c_guidDeviceTestKey, nullptr, 0x10, pAdapter->GetLuid(), &pDevice1);
    CHECK_EQ(hr, S_OK);
    if (SUCCEEDED(hr))
    {
        CHECK_EQ(pManager->GetD3DDeviceCreationParams(c_guidDeviceTestKey, nullptr, 0x10, pAdapter->GetLuid(),
                                                      &pDevice2), S_OK);
        CHECK(pDevice1 == pDevice2);
        GUID guidOther = c_guidDeviceTestKey;
        guidOther.Data1++;
        CHECK_EQ(pManager->GetD3DDeviceCreationParams(guidOther, nullptr, 0x10, pAdapter->GetLuid(), &pDevice3), S_OK);
        CHECK(pDevice3 != pDevice1);
        CHECK_EQ(pManager->GetD3DDeviceCreationParams(c_guidDeviceTestKey, (HWND)(UINT_PTR)0x1234, 0x10,
                                                      pAdapter->GetLuid(), &pDevice2),
                 HRESULT_FROM_WIN32(ERROR_INVALID_WINDOW_HANDLE));

        // An enumeration change makes the devices unusable; a new request makes a new device.
        CD3DDeviceManager::NotifyDXGIEnumerationChange();
        CHECK_EQ(pDevice1->GetDeviceState(), MILERR_NO_HARDWARE_DEVICE);
        pDevice1->Release();
        pDevice1->Release();
        pDevice3->Release();
    }
    CD3DDeviceManager::Release();
    g_DisplayManager.m_pEnumeration = nullptr;
    CD3DDeviceTable::GetD3DDeviceTable()->DestroyResources();
    pEnumeration->Release();
}

// PORT10: WARP's adapter (the Basic Render Driver) has no outputs. Windows 7 leaves its driver version 0, which holds its
// device at feature level 9.3, whose textures stop at 4096; from 10240 on the version is read by the adapter's LUID
// (platform/Adapters.h), so that a WARP client's wider buffers open (docs/dcomp-plan.md §10).
TEST(Device_AdapterWithoutOutputs)
{
    ID3D10Device1 *pWarp = nullptr;
    HRESULT hr = D3D10CreateDevice1(nullptr, D3D10_DRIVER_TYPE_WARP, nullptr, 0, D3D10_FEATURE_LEVEL_10_1,
                                    D3D10_1_SDK_VERSION, &pWarp);
    if (FAILED(hr))
    {
        printf("  (no WARP device: 0x%08X)\n", (unsigned)hr);
        return;
    }
    IDXGIDevice *pDXGIDevice = nullptr;
    IDXGIAdapter *pDXGIAdapter = nullptr;
    pWarp->QueryInterface(__uuidof(IDXGIDevice), (void **)&pDXGIDevice);
    pDXGIDevice->GetAdapter(&pDXGIAdapter);
    pDXGIDevice->Release();
    pWarp->Release();

    const DWORD rgBuilds[] = {Platform::c_buildWin7Sp1, Platform::c_build10240};
    for (DWORD build : rgBuilds)
    {
        Platform::SetOsBuildForTests(build);
        CD3DDeviceTable::GetD3DDeviceTable()->DestroyResources();     // no device of an earlier adapter object
        CDXGIAdapterLimited *pAdapter = nullptr;
        ID3D10Device1 *pDevice = nullptr;
        CHECK_EQ(CDXGIAdapterLimited::Create(pDXGIAdapter, 0, &pAdapter), S_OK);
        if (pAdapter && pAdapter->GetOutputCount())
            printf("  (WARP's adapter has outputs here: skipped)\n");
        else if (pAdapter)
        {
            CHECK_EQ(CD3DDeviceTable::GetD3DDeviceTable()->GetD3DDeviceForAdapter(pAdapter, &pDevice), S_OK);
            if (build == Platform::c_build10240)
            {
                CHECK(pAdapter->GetDriverVersion() >= 1105u);     // KMT_DRIVERVERSION_WDDM_1_1
                CHECK(pDevice && pDevice->GetFeatureLevel() >= D3D10_FEATURE_LEVEL_10_0);
            }
            else
            {
                CHECK_EQ(pAdapter->GetDriverVersion(), 0u);
                CHECK(pDevice && pDevice->GetFeatureLevel() == D3D10_FEATURE_LEVEL_9_3);
            }
        }
        if (pDevice)
            pDevice->Release();
        if (pAdapter)
            pAdapter->Release();
    }
    CD3DDeviceTable::GetD3DDeviceTable()->DestroyResources();
    pDXGIAdapter->Release();
    BindPlatformFakes();
}

namespace
{
    // Fills the stack below the caller with the rectangle {1, 0, 0xFFFFFFF0, 0xFFFF} (fRotate: its second half first),
    // so that the next call at the same depth finds it in its uninitialized locals. One of the two phases lines up
    // with any 8-byte aligned 16-byte local. No /GS cookie: the array reaches up to the return address, where the
    // next call keeps its locals.
    __declspec(noinline) __declspec(safebuffers) void PoisonStackWithRect(bool fRotate)
    {
        volatile UINT rgPattern[4096];
        static const UINT c_rgRect[4] = { 1, 0, 0xFFFFFFF0, 0xFFFF };
        for (UINT i = 0; i < ARRAYSIZE(rgPattern); i++)
            rgPattern[i] = c_rgRect[(i + (fRotate ? 2 : 0)) % 4];
    }

    // Copies a BGRA texture to a staging one and reads its pixels.
    bool ReadBackTexture(ID3D10Device1 *pD3DDevice, ID3D10Texture2D *pTexture, UINT width, UINT height,
                         DWORD *pPixels)
    {
        D3D10_TEXTURE2D_DESC desc = {};
        desc.Width = width;
        desc.Height = height;
        desc.MipLevels = 1;
        desc.ArraySize = 1;
        desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        desc.SampleDesc.Count = 1;
        desc.Usage = D3D10_USAGE_STAGING;
        desc.CPUAccessFlags = D3D10_CPU_ACCESS_READ;
        ID3D10Texture2D *pStaging = nullptr;
        HRESULT hr = pD3DDevice->CreateTexture2D(&desc, nullptr, &pStaging);
        CHECK_EQ(hr, S_OK);
        if (FAILED(hr))
            return false;
        pD3DDevice->CopyResource(pStaging, pTexture);
        D3D10_MAPPED_TEXTURE2D mapped = {};
        hr = pStaging->Map(0, D3D10_MAP_READ, 0, &mapped);
        CHECK_EQ(hr, S_OK);
        if (SUCCEEDED(hr))
        {
            for (UINT y = 0; y < height; y++)
                memcpy(pPixels + y * width, (BYTE *)mapped.pData + y * mapped.RowPitch, 4 * width);
            pStaging->Unmap(0);
        }
        pStaging->Release();
        return SUCCEEDED(hr);
    }
}

// A bitmap realization whose texture was destroyed (CCrossThreadComposition::TryReleaseNonResidentVideoMemoryResources
// drops the non-resident ones every 900 s) fills its new texture whole: Realize empties the cached bounds as the
// original does (0x7FF4E0C5D86), whatever the stack holds. With an uninitialized rectangle there, a caption icon's new
// texture got its first column only on the 10240 VM, and its cached bounds claimed the rest.
TEST(Device_BitmapRealizationRefillsNewTexture)
{
    WarpTestDevice warp;
    if (!warp.Create())
        return;
    CD3DDeviceLevel1 *pDevice = warp.pDevice;

    const UINT c = 16;
    DWORD rgSource[c * c];
    for (UINT i = 0; i < c * c; i++)
        rgSource[i] = 0xFF000000 | (i * 0x00010307);
    IMILBitmap *pBitmap = nullptr;
    CHECK_EQ(MILHrCreateBitmapFromMemory(c, c, DXGI_FORMAT_B8G8R8A8_UNORM, true, ColorSpace_sRGB, 4 * c,
                                         sizeof(rgSource), (BYTE *)rgSource, &pBitmap), S_OK);
    if (!pBitmap)
        return;
    CBitmap *pCBitmap = nullptr;
    IDWMCBitmapThis *pThis = nullptr;
    CHECK_EQ(pBitmap->QueryInterface(IID_IDWMCBitmapThis, (void **)&pThis), S_OK);
    if (pThis)
    {
        CHECK_EQ(pThis->GetDWMCBitmapNoRef(&pCBitmap), S_OK);
        pThis->Release();
    }
    CHECK(pCBitmap != nullptr);

    CHwBitmapColorSource::RealizationParameters params;
    memset(&params, 0, sizeof(params));
    params.fmtTexture = DXGI_FORMAT_B8G8R8A8_UNORM;
    params.fPremultiplied = true;
    params.colorSpace = ColorSpace_sRGB;
    params.sizeLayout.uWidth = c;
    params.sizeLayout.uHeight = c;
    params.sizeLayout.rcSourceContained = CMilRectU(0, 0, c, c);
    params.sizeLayout.dlU = { c, CHwBitmapColorSource::Natural, D3D10_TEXTURE_ADDRESS_CLAMP };
    params.sizeLayout.dlV = { c, CHwBitmapColorSource::Natural, D3D10_TEXTURE_ADDRESS_CLAMP };
    params.sizeLayout.idDisplay = DisplayId::None;
    params.interpolationMode = MilBitmapInterpolationMode::Linear;
    params.uBitmapWidth = c;
    params.uBitmapHeight = c;
    params.wrapMode = MilBitmapWrapMode::Extend;
    BitmapToXSpaceTransform mat;
    mat.matBitmapSpaceToXSpace.SetToIdentity();

    pDevice->Enter();
    CHwBitmapColorSource *pSource = nullptr;
    CHECK_EQ(CHwBitmapColorSource::Create(pDevice, pCBitmap, params, false, &pSource), S_OK);
    // Pass 0 realizes the bitmap; passes 1 and 2 lose the texture and realize it again, with each phase of the poison.
    for (int pass = 0; pass < 3 && pSource; pass++)
    {
        if (pass > 0)
        {
            pSource->ReleaseReferencesToBits(true);
            CHECK(DeviceTestAccess::Texture(pSource) == nullptr);
        }
        CHECK_EQ(DeviceTestAccess::SetBitmapAndContext(pSource, pBitmap, params, &mat), S_OK);
        if (pass > 0)
            PoisonStackWithRect(pass == 2);
        CHECK_EQ(pSource->Realize(), S_OK);

        const CMilRectU &rc = DeviceTestAccess::CachedBounds(pSource);
        CHECK_EQ(rc.left, 0u);
        CHECK_EQ(rc.top, 0u);
        CHECK_EQ(rc.right, c);
        CHECK_EQ(rc.bottom, c);
        DWORD rgPixels[c * c] = {};
        CD3DVidMemOnlyTexture *pTexture = DeviceTestAccess::Texture(pSource);
        CHECK(pTexture != nullptr);
        if (pTexture && ReadBackTexture(warp.pD3DDevice, pTexture->GetTextureNoRef(), c, c, rgPixels))
        {
            UINT cWrong = 0;
            for (UINT i = 0; i < c * c; i++)
                cWrong += rgPixels[i] != rgSource[i];
            CHECK_EQ(cWrong, 0u);
        }
    }
    if (pSource)
        pSource->Release();
    pDevice->Leave();
    pBitmap->Release();
}
