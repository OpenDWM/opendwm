// docs/CD3DDeviceLevel1.md

#include "CD3DDeviceLevel1.h"
#include "CDWMSwapChain.h"
#include "CDWMOffScreenSwapChain.h"
#include "CDisplay.h"
#include "CDisplaySet.h"
#include "CStandardSwapChain.h"
#include "CD3DDeviceTable.h"
#include "CD3DRegistryDatabase.h"
#include "CDXGIEnumeration.h"
#include "CDXGIAdapterLimited.h"
#include "CD3DSurface.h"
#include "CD3DTexture.h"
#include "CD3DLockableTexture.h"
#include "CHwD3DVertexBuffer.h"
#include "CHwD3DIndexBuffer.h"
#include "CHwFilterEffectShaders.h"
#include "CHwDestinationTexturePool.h"
#include "CHwBlurShader.h"
#include "CBlurEffect.h"
#include "CSwapChainBase.h"
#include "CMediaControl.h"
#include "D3DHelpers.h"
#include "HwCaps.h"
#include "MilMath.h"
#include "PixelFormat.h"
#include "Instrumentation.h"
#include "EtwEvents.h"
#include <dxgi1_3.h>

int g_LockAndReadCopyOfTexture;
int g_LockAndReadCopyOfSwapChainBuffers;
int g_LockAndReadLayer;
int g_LockAndReadFillPathSurface;
volatile LONG g_lPixelsFilledPerFrame;
volatile LONG g_dwTextureUpdatesPerFrame;

// The expected failures of WaitForVBlank's instrumentation (MILINSTRUMENTATIONHRESULTLIST 0x7FF4E17F9D8).
static const HRESULT s_rgWaitForVBlankIgnore[] = { MILERR_NO_HARDWARE_DEVICE };

// A device whose first vblank wait took this long or longer is not trusted for vblank timing.
static const ULONGLONG c_msMaxFirstVBlankWait = 75;

// Adds to one of the frame counters of the media control block: {last, maximum, total} (sub_7FF4E156670).
static void UpdateMediaCounter(volatile LONG *pLast, volatile LONG *pTotal, volatile LONG *pMax, LONG value)
{
    InterlockedExchange(pLast, value);
    InterlockedExchangeAdd(pTotal, value);
    LONG max = *pMax;
    if ((DWORD)max > (DWORD)value)
        value = max;
    InterlockedExchange(pMax, value);
}

// 0x7FF4E104640 CD3DDeviceLevel1::CD3DDeviceLevel1
// Create allocates with AllocClear.
CD3DDeviceLevel1::CD3DDeviceLevel1(const GUID &guidKey, IMILPoolManager *pPoolManager)
    : CMILPoolResource(pPoolManager), m_vbScratch20(0x20), m_vbScratch40(0x40)
{
    m_tier = 0;
    m_cMediaVertices = 0;
    m_cMediaPrimitives = 0;
    m_uFrameNumber = 0;
    m_fVBlankTimingChecked = false;
    m_fVBlankTimingOk = true;
    m_cEntered = 0;
    m_dwOwnerThread = 0;
    m_pD3DDevice = nullptr;
    m_pAdapter = nullptr;
    m_pEnumeration = nullptr;
    m_guidKey = guidKey;
    m_pCurrentRenderTargetView = nullptr;
    m_fmtR8 = DXGI_FORMAT_UNKNOWN;
    m_fmtRGBA8 = DXGI_FORMAT_UNKNOWN;
    m_fmtReserved1224 = DXGI_FORMAT_UNKNOWN;
    m_fmtBGRA8 = DXGI_FORMAT_UNKNOWN;
    m_fmtBGRX8 = DXGI_FORMAT_UNKNOWN;
    m_fmtRGB10A2 = DXGI_FORMAT_UNKNOWN;
    m_fmtRGBA16F = DXGI_FORMAT_UNKNOWN;
    m_fmtRGBA16 = DXGI_FORMAT_UNKNOWN;
    m_fmtRGBA32F = DXGI_FORMAT_UNKNOWN;
    for (UINT i = 0; i < ARRAYSIZE(m_rgTargetFormatStatus); i++)
        m_rgTargetFormatStatus[i].hrStatus = WINCODEC_ERR_NOTINITIALIZED;
    m_pCurrentRenderTarget = nullptr;
    m_fInScene = false;
    m_fUnusable = false;
    m_fAdapterErrorReported = false;
    m_hrDeviceState = S_OK;
    memset(&m_descRenderTarget, 0, sizeof(m_descRenderTarget));
    m_index = 0xFFFFFFFF;
    D2DMatrixIdentity(&m_matSurfaceToClip);
    m_pDynamicIndexBuffer = nullptr;
    m_pDynamicVertexBuffer = nullptr;
    m_fTriedReleaseNonResident = false;
}

// 0x7FF4E118084 CD3DDeviceLevel1::~CD3DDeviceLevel1
// 0x7FF4E118044 CD3DDeviceLevel1::`scalar deleting destructor'
CD3DDeviceLevel1::~CD3DDeviceLevel1()
{
    Enter();
    if (m_pCurrentRenderTargetView)
    {
        m_pCurrentRenderTargetView->Release();
        m_pCurrentRenderTargetView = nullptr;
    }
    m_pCurrentRenderTarget = nullptr;
    if (m_pD3DDevice)
    {
        ID3D10RenderTargetView *pNoView = nullptr;
        m_pD3DDevice->OMSetRenderTargets(1, &pNoView, nullptr);
    }
    if (m_pDynamicIndexBuffer)
    {
        m_pDynamicIndexBuffer->Release();
        m_pDynamicIndexBuffer = nullptr;
    }
    if (m_pDynamicVertexBuffer)
    {
        m_pDynamicVertexBuffer->Release();
        m_pDynamicVertexBuffer = nullptr;
    }
    m_resourceManager.DestroyAllResources();
    for (ID3D10SamplerState *&pSampler : m_rgpOpenDwmSamplerStates)     // PORT10: OpenDWM's samplers (D7c)
    {
        if (pSampler)
            pSampler->Release();
        pSampler = nullptr;
    }
    if (m_pFilterEffectShaders)                                         // PORT10: OpenDWM's filter effects (D7d)
    {
        m_pFilterEffectShaders->Release();
        m_pFilterEffectShaders = nullptr;
    }
    if (m_pTrimQuery)
    {
        m_pTrimQuery->Release();
        m_pTrimQuery = nullptr;
    }
    if (m_pD3DDevice)
    {
        m_pD3DDevice->Release();
        m_pD3DDevice = nullptr;
    }
    if (m_pEnumeration)
    {
        m_pEnumeration->Release();
        m_pEnumeration = nullptr;
    }
    if (m_pAdapter)
    {
        m_pAdapter->Release();
        m_pAdapter = nullptr;
    }
}

// The layout the device's users depend on (offsets from the original).
void CD3DDeviceLevel1::AssertLayout()
{
    static_assert(offsetof(CD3DDeviceLevel1, m_cEntered) == 0x1188, "CD3DDeviceLevel1 layout");
    static_assert(offsetof(CD3DDeviceLevel1, m_pD3DDevice) == 0x1190, "CD3DDeviceLevel1 layout");
    static_assert(offsetof(CD3DDeviceLevel1, m_luidAdapter) == 0x11B8, "CD3DDeviceLevel1 layout");
    static_assert(offsetof(CD3DDeviceLevel1, m_caps) == 0x11C0, "CD3DDeviceLevel1 layout");
    static_assert(offsetof(CD3DDeviceLevel1, m_tier) == 0x1218, "CD3DDeviceLevel1 layout");
    static_assert(offsetof(CD3DDeviceLevel1, m_rgTargetFormatStatus) == 0x1240, "CD3DDeviceLevel1 layout");
    static_assert(offsetof(CD3DDeviceLevel1, m_hrDeviceState) == 0x1284, "CD3DDeviceLevel1 layout");
    static_assert(offsetof(CD3DDeviceLevel1, m_descRenderTarget) == 0x1288, "CD3DDeviceLevel1 layout");
    static_assert(offsetof(CD3DDeviceLevel1, m_vbScratch20) == 0x12B8, "CD3DDeviceLevel1 layout");
    static_assert(offsetof(CD3DDeviceLevel1, m_vbScratch40) == 0x1308, "CD3DDeviceLevel1 layout");
    static_assert(offsetof(CD3DDeviceLevel1, m_matSurfaceToClip) == 0x1328, "CD3DDeviceLevel1 layout");
    static_assert(offsetof(CD3DDeviceLevel1, m_vbXYZDUV2) == 0x1368, "CD3DDeviceLevel1 layout");
    static_assert(offsetof(CD3DDeviceLevel1, m_vbXYZDUV8) == 0x1408, "CD3DDeviceLevel1 layout");
    static_assert(offsetof(CD3DDeviceLevel1, m_pDynamicIndexBuffer) == 0x14A8, "CD3DDeviceLevel1 layout");
    static_assert(offsetof(CD3DDeviceLevel1, m_resourceManager) == 0x14C0, "CD3DDeviceLevel1 layout");
    static_assert(offsetof(CD3DDeviceLevel1, m_glyphBank) == 0x1540, "CD3DDeviceLevel1 layout");
    static_assert(offsetof(CD3DDeviceLevel1, m_cMediaVertices) == 0x15C0, "CD3DDeviceLevel1 layout");
    static_assert(offsetof(CD3DDeviceLevel1, m_guidKey) == 0x15D0, "CD3DDeviceLevel1 layout");
    static_assert(offsetof(CD3DDeviceLevel1, m_rgpOpenDwmSamplerStates) == 0x15E0, "CD3DDeviceLevel1 layout");
    static_assert(offsetof(CD3DDeviceLevel1, m_pFilterEffectShaders) == 0x1670, "CD3DDeviceLevel1 layout");
    static_assert(sizeof(CD3DDeviceLevel1) == 0x1690, "CD3DDeviceLevel1 layout");     // the original's is 0x15E0
}

// 0x7FF4E10359C CD3DDeviceLevel1::Create
HRESULT CD3DDeviceLevel1::Create(const GUID &guidKey, ID3D10Device1 *pD3DDevice, CDXGIEnumeration *pEnumeration,
                                 CDXGIAdapterLimited *pAdapter, IMILPoolManager *pPoolManager,
                                 CD3DDeviceLevel1 **ppDevice)
{
    HRESULT hr;
    *ppDevice = HeapNewClear<CD3DDeviceLevel1>(guidKey, pPoolManager);
    if (!*ppDevice)
    {
        hr = E_OUTOFMEMORY;
        DoStackCapture(hr, 194);
    }
    else
    {
        hr = (*ppDevice)->Init(pD3DDevice, pEnumeration, pAdapter);
        if (SUCCEEDED(hr))
        {
            (*ppDevice)->AddRef();
            return hr;
        }
        DoStackCapture(hr, 199);
    }
    if (*ppDevice)
        delete *ppDevice;
    *ppDevice = nullptr;
    return hr;
}

// 0x7FF4E10364C CD3DDeviceLevel1::Init
HRESULT CD3DDeviceLevel1::Init(ID3D10Device1 *pD3DDevice, CDXGIEnumeration *pEnumeration, CDXGIAdapterLimited *pAdapter)
{
    m_pEnumeration = pEnumeration;
    m_luidAdapter = pAdapter->GetLuid();
    pEnumeration->AddRef();
    m_pAdapter = pAdapter;
    pAdapter->AddRef();

    HRESULT hr = m_caps.Initialize(pAdapter->GetLuid(), pD3DDevice);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 345);
        goto Failed;
    }

    if (m_caps.m_fCap4C && m_caps.m_fCap50)
        m_tier = 4;
    else if (!m_caps.m_fCap4C && m_caps.m_fCap50)
        m_tier = 5;
    else
        m_tier = 2;

    {
        Enter();
        m_resourceManager.Init(this);
        m_pD3DDevice = pD3DDevice;
        pD3DDevice->AddRef();

        UINT line;
        if (!CD3DRegistryDatabase::ShouldSkipDriverCheck())
        {
            hr = CheckBadDeviceDrivers(m_luidAdapter);
            if (FAILED(hr))
            {
                line = 421;
                goto Error;
            }
        }

        GatherSupportedTextureFormats(m_pD3DDevice);
        AcquireIndex();
        hr = CD3DRenderState::Init(this, m_pD3DDevice);
        if (FAILED(hr))
        {
            line = 437;
            goto Error;
        }
        hr = InitSharedData(this);
        if (FAILED(hr))
        {
            line = 442;
            goto Error;
        }
        hr = InitOpenDwmSamplerStates();     // PORT10: OpenDWM's samplers (D7c)
        if (FAILED(hr))
        {
            line = 41991;
            goto Error;
        }
        hr = m_glyphBank.Init(this, &m_resourceManager);
        if (FAILED(hr))
        {
            line = 447;
            goto Error;
        }
        hr = CHwD3DIndexBuffer::Create(&m_resourceManager, this, c_cbDynamicIndexBuffer, &m_pDynamicIndexBuffer);
        if (FAILED(hr))
        {
            line = 495;
            goto Error;
        }
        hr = CHwD3DVertexBuffer::Create(&m_resourceManager, this, c_cbDynamicVertexBuffer, &m_pDynamicVertexBuffer);
        if (FAILED(hr))
        {
            line = 500;
            goto Error;
        }
        hr = TestLevel1Device();
        if (FAILED(hr))
        {
            line = 503;
            goto Error;
        }
        Leave();
        goto Done;

    Error:
        DoStackCapture(hr, line);
        Leave();
    }

Failed:
    if (m_pD3DDevice)
    {
        m_pD3DDevice->Release();
        m_pD3DDevice = nullptr;
    }
Done:
    return HandleDriverInternalError(hr);
}

// 0x7FF4E103B64 CD3DDeviceLevel1::TestLevel1Device
// A device that fails the minimum caps disables its adapter.
HRESULT CD3DDeviceLevel1::TestLevel1Device()
{
    HRESULT hr = HwCaps::CheckDeviceLevel1(m_caps);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 974);
        CD3DRegistryDatabase::DisableAdapter(m_caps.m_luid);
    }
    return hr;
}

// 0x7FF4E104240 CD3DDeviceLevel1::CheckBadDeviceDrivers
// Intel 82845G (vendor 0x8086, device 0x2562) is refused. The LUID argument is not used.
HRESULT CD3DDeviceLevel1::CheckBadDeviceDrivers(LUID luidAdapter)
{
    UNREFERENCED_PARAMETER(luidAdapter);

    const DXGI_ADAPTER_DESC &desc = m_pAdapter->GetDesc();
    if (desc.VendorId == 0x8086 && desc.DeviceId == 0x2562)
    {
        DoStackCapture(E_FAIL, 1250);
        return E_FAIL;
    }
    return S_OK;
}

// 0x7FF4E104068 CD3DDeviceLevel1::GatherSupportedTextureFormats
// The texture formats the device can sample, and the fallbacks of the optional ones. RGBA8, BGRA8 and BGRX8 are
// required (WINCODEC_ERR_UNSUPPORTEDPIXELFORMAT; Init does not look at the result).
HRESULT CD3DDeviceLevel1::GatherSupportedTextureFormats(ID3D10Device *pD3DDevice)
{
    UINT uSupport = 0;
    UINT line;

    if (SUCCEEDED(pD3DDevice->CheckFormatSupport(DXGI_FORMAT_R8_UNORM, &uSupport)) &&
        (uSupport & D3D10_FORMAT_SUPPORT_TEXTURE2D))
    {
        m_fmtR8 = DXGI_FORMAT_R8_UNORM;
    }
    if (FAILED(pD3DDevice->CheckFormatSupport(DXGI_FORMAT_R8G8B8A8_UNORM, &uSupport)) ||
        !(uSupport & D3D10_FORMAT_SUPPORT_TEXTURE2D))
    {
        line = 562;
        goto Error;
    }
    m_fmtRGBA8 = DXGI_FORMAT_R8G8B8A8_UNORM;
    if (FAILED(pD3DDevice->CheckFormatSupport(DXGI_FORMAT_B8G8R8A8_UNORM, &uSupport)) ||
        !(uSupport & D3D10_FORMAT_SUPPORT_TEXTURE2D))
    {
        line = 574;
        goto Error;
    }
    m_fmtBGRA8 = DXGI_FORMAT_B8G8R8A8_UNORM;
    if (FAILED(pD3DDevice->CheckFormatSupport(DXGI_FORMAT_B8G8R8X8_UNORM, &uSupport)) ||
        !(uSupport & D3D10_FORMAT_SUPPORT_TEXTURE2D))
    {
        line = 595;
        goto Error;
    }
    m_fmtBGRX8 = DXGI_FORMAT_B8G8R8X8_UNORM;

    if (SUCCEEDED(pD3DDevice->CheckFormatSupport(DXGI_FORMAT_R32G32B32A32_FLOAT, &uSupport)) &&
        (uSupport & D3D10_FORMAT_SUPPORT_TEXTURE2D))
    {
        m_fmtRGBA32F = DXGI_FORMAT_R32G32B32A32_FLOAT;
    }
    if (SUCCEEDED(pD3DDevice->CheckFormatSupport(DXGI_FORMAT_R16G16B16A16_FLOAT, &uSupport)) &&
        (uSupport & D3D10_FORMAT_SUPPORT_TEXTURE2D))
    {
        m_fmtRGBA16F = DXGI_FORMAT_R16G16B16A16_FLOAT;
        if (!m_fmtRGBA32F)
            m_fmtRGBA32F = DXGI_FORMAT_R16G16B16A16_FLOAT;
    }
    else if (m_fmtRGBA32F)
    {
        m_fmtRGBA16F = m_fmtRGBA32F;
    }
    else
    {
        m_fmtRGBA32F = DXGI_FORMAT_B8G8R8A8_UNORM;
        m_fmtRGBA16F = DXGI_FORMAT_B8G8R8A8_UNORM;
    }
    if (SUCCEEDED(pD3DDevice->CheckFormatSupport(DXGI_FORMAT_R16G16B16A16_UNORM, &uSupport)) &&
        (uSupport & D3D10_FORMAT_SUPPORT_TEXTURE2D))
    {
        m_fmtRGBA16 = DXGI_FORMAT_R16G16B16A16_UNORM;
    }
    else
    {
        m_fmtRGBA16 = m_fmtRGBA32F;
    }
    if (SUCCEEDED(pD3DDevice->CheckFormatSupport(DXGI_FORMAT_R10G10B10A2_UNORM, &uSupport)) &&
        (uSupport & D3D10_FORMAT_SUPPORT_TEXTURE2D))
    {
        m_fmtRGB10A2 = DXGI_FORMAT_R10G10B10A2_UNORM;
    }
    else
    {
        m_fmtRGB10A2 = m_fmtRGBA16F;
    }
    return S_OK;

Error:
    DoStackCapture(WINCODEC_ERR_UNSUPPORTEDPIXELFORMAT, line);
    return WINCODEC_ERR_UNSUPPORTEDPIXELFORMAT;
}

// 0x7FF4E0B30F8 CD3DDeviceLevel1::Enter
void CD3DDeviceLevel1::Enter()
{
    m_cEntered++;
    m_dwOwnerThread = GetCurrentThreadId();
}

// 0x7FF4E0B3CE4 CD3DDeviceLevel1::Leave
void CD3DDeviceLevel1::Leave()
{
    if (m_cEntered-- == 1)
        m_dwOwnerThread = 0;
}

// 0x7FF4E11B2A8 CD3DDeviceLevel1::IsProtected
bool CD3DDeviceLevel1::IsProtected(bool fForceEntryConfirmation) const
{
    return !fForceEntryConfirmation || m_dwOwnerThread == GetCurrentThreadId();
}

// 0x7FF4E0BAC74 CD3DDeviceLevel1::BeginScene
void CD3DDeviceLevel1::BeginScene()
{
    m_fInScene = true;
}

// 0x7FF4E0BA498 CD3DDeviceLevel1::EndScene
void CD3DDeviceLevel1::EndScene()
{
    m_fInScene = false;
}

HRESULT CD3DDeviceLevel1::HandleDriverInternalError(HRESULT hr)
{
    if (hr == DXGI_ERROR_DRIVER_INTERNAL_ERROR)
    {
        hr = MILERR_NO_HARDWARE_DEVICE;
        m_hrDeviceState = MILERR_NO_HARDWARE_DEVICE;
        if (!m_fAdapterErrorReported)
        {
            CD3DRegistryDatabase::HandleAdapterUnexpectedError(m_caps.m_luid);
            m_fAdapterErrorReported = true;
        }
    }
    return hr;
}

// The g_pMediaControl counters of a draw (inlined in each draw).
void CD3DDeviceLevel1::CountPrimitives(D3D10_PRIMITIVE_TOPOLOGY topology, UINT cVertices, UINT cPrimitivesVertices)
{
    if (g_pMediaControl)
    {
        m_cMediaVertices += cVertices;
        m_cMediaPrimitives += CalcNumPrimitives(topology, cPrimitivesVertices);
    }
}

// 0x7FF4E0B3B24 CD3DDeviceLevel1::CheckDeviceState
// Occlusion is not an error for a windowed swap chain. A lost device is marked unusable.
HRESULT CD3DDeviceLevel1::CheckDeviceState(CSwapChainBase *pSwapChain)
{
    HRESULT hr = m_hrDeviceState;
    if (SUCCEEDED(hr))
    {
        hr = pSwapChain->CheckPresentState();
        if (FAILED(hr))
            DoStackCapture(hr, 3667);
    }

    if (hr == DXGI_STATUS_OCCLUDED || hr == DXGI_STATUS_UNOCCLUDED)
    {
        if (pSwapChain->GetOutputWindow())
            hr = S_OK;
    }
    else
    {
        TranslateDXGIorD3DErrorInContext(hr, (DXGIFunctionContext::Enum)1, &hr);
        if (hr == MILERR_NO_HARDWARE_DEVICE)
            MarkUnusable(false);
    }
    ETW_EVENT(Template_xq, EVTDESC_MILEVENT_MEDIA_UCE_CHECKDEVICESTATE, 0, hr);
    return hr;
}

// 0x7FF4E11B3AC CD3DDeviceLevel1::MarkUnusable
// Once, on the device's thread: the pool is told, the device leaves the device table and every resource is destroyed.
void CD3DDeviceLevel1::MarkUnusable(bool fMayBeMultithreadedCall)
{
    m_hrDeviceState = MILERR_NO_HARDWARE_DEVICE;
    if (!m_fUnusable && IsProtected(fMayBeMultithreadedCall))
    {
        m_fUnusable = true;
        if (m_pManager)
            m_pManager->UnusableNotification(this);
        CD3DDeviceTable::GetD3DDeviceTable()->RemoveDeviceFromTable(m_pD3DDevice);
        m_resourceManager.DestroyAllResources();
    }
}

// 0x7FF4E0BA4A8 CD3DDeviceLevel1::SetRenderTarget
// Binds the target (or none), sets the viewport and the 2-D clip transform to its size.
void CD3DDeviceLevel1::SetRenderTarget(CD3DSurface *pRenderTarget)
{
    if (pRenderTarget == m_pCurrentRenderTarget)
        return;
    if (m_fInScene)
        EndScene();

    CHwRenderStateManager *pManager = GetRenderStateManager();
    ID3D10RenderTargetView *pView = nullptr;
    D3D10RenderTargetsState state = { 1, &pView };

    if (pRenderTarget)
    {
        memcpy(&m_descRenderTarget, &pRenderTarget->GetDesc(), sizeof(m_descRenderTarget));
        ID3D10RenderTargetView *pNewView = pRenderTarget->GetRenderTargetViewNoRef();
        if (m_pCurrentRenderTargetView)
            m_pCurrentRenderTargetView->Release();
        m_pCurrentRenderTargetView = pNewView;
        if (pNewView)
            pNewView->AddRef();
        pView = m_pCurrentRenderTargetView;
        if (!pManager->GetRenderTargets().IsSameAs(state))
            pManager->ForceSetRenderTargets(&state);

        MilPointAndSizeL rcViewport = { 0, 0, (int)m_descRenderTarget.Width, (int)m_descRenderTarget.Height };
        m_pCurrentRenderTarget = pRenderTarget;
        GetRenderStateManager()->SetViewport(&rcViewport);
        SetSurfaceToClippingMatrix(&rcViewport);
        BeginScene();
    }
    else
    {
        if (!pManager->GetRenderTargets().IsSameAs(state))
            pManager->ForceSetRenderTargets(&state);
        m_pCurrentRenderTarget = nullptr;
        if (m_pCurrentRenderTargetView)
        {
            m_pCurrentRenderTargetView->Release();
            m_pCurrentRenderTargetView = nullptr;
        }
    }
}

// 0x7FF4E0FDC3C CD3DDeviceLevel1::ReleaseUseOfRenderTarget
void CD3DDeviceLevel1::ReleaseUseOfRenderTarget(CD3DSurface *pRenderTarget)
{
    if (pRenderTarget == m_pCurrentRenderTarget)
        SetRenderTarget(nullptr);
}

// 0x7FF4E0CA038 CD3DDeviceLevel1::SetSurfaceToClippingMatrix
// Device pixels to clip space, with the pixel centres on the sample points: x' = (x - 0.5 - X) * 2/W - 1 - 1/W and
// y' = 1 - (y - 0.5 - Y) * 2/H + 1/H, in the order of operations of the binary.
void CD3DDeviceLevel1::SetSurfaceToClippingMatrix(const MilPointAndSizeL *prcViewport)
{
    D2DMatrixIdentity(&m_matSurfaceToClip);
    float rInvWidth = 1.0f / (float)prcViewport->Width;
    float rScaleX = rInvWidth * 2.0f;
    m_matSurfaceToClip.m[0] = rScaleX;
    m_matSurfaceToClip.m[12] = -((((float)prcViewport->X - g_fTranslucent_Draw_Scale) * rScaleX + 1.0f) + rInvWidth);
    float rInvHeight = 1.0f / (float)prcViewport->Height;
    float rScaleY = rInvHeight * -2.0f;
    m_matSurfaceToClip.m[5] = rScaleY;
    m_matSurfaceToClip.m[13] = (1.0f - ((float)prcViewport->Y - g_fTranslucent_Draw_Scale) * rScaleY) + rInvHeight;
    GetRenderStateManager()->Define2DTransforms(&m_matSurfaceToClip);
}

// 0x7FF4E0BF030 CD3DDeviceLevel1::SetTexture
// Binds level 0 of the texture (or nothing) to the pixel-shader stage; the texture counts as used.
HRESULT CD3DDeviceLevel1::SetTexture(DWORD dwStage, CD3DTexture *pTexture)
{
    HRESULT hr = S_OK;
    CD3DSurface *pLevel = nullptr;
    ID3D10ShaderResourceView *pView = nullptr;

    if (pTexture)
    {
        m_resourceManager.Use(*pTexture);
        hr = pTexture->GetD3DSurfaceLevel(0, &pLevel);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 2629);
            goto Cleanup;
        }
        pView = pLevel->GetShaderResourceViewNoRef();
        if (g_LockAndReadCopyOfTexture)
            ReadTexture(pTexture->GetTextureNoRef());
    }
    m_pD3DDevice->PSSetShaderResources(dwStage, 1, &pView);

Cleanup:
    if (pLevel)
        pLevel->Release();
    return HandleDriverInternalError(hr);
}

// 0x7FF4E0CA7AC CD3DDeviceLevel1::SetD3DTexture
// The binary always binds stage 0 (its callers' only stage); the stage is honored here.
void CD3DDeviceLevel1::SetD3DTexture(DWORD dwStage, ID3D10ShaderResourceView *pShaderResourceView)
{
    m_pD3DDevice->PSSetShaderResources(dwStage, 1, &pShaderResourceView);
}

// 0x7FF4E0D5290 CD3DDeviceLevel1::SetD3DTexture
// The binary always binds stage 0; the stage is honored here.
void CD3DDeviceLevel1::SetD3DTexture(DWORD dwStage, CD3DSurface *pSurface)
{
    ID3D10ShaderResourceView *pView = pSurface ? pSurface->GetShaderResourceViewNoRef() : nullptr;
    m_pD3DDevice->PSSetShaderResources(dwStage, 1, &pView);
}

// 0x7FF4E0BF1E0 CD3DDeviceLevel1::SetClipRect
// The scissor is the clip within the current target; an empty one is WGXHR_CLIPPEDTOEMPTY (nothing to draw).
HRESULT CD3DDeviceLevel1::SetClipRect(const CMILSurfaceRect *prcClip)
{
    MilPointAndSizeL rcClip = { prcClip->left, prcClip->top, prcClip->right - prcClip->left,
                                prcClip->bottom - prcClip->top };
    MilPointAndSizeL rcTarget = { 0, 0, (int)m_descRenderTarget.Width, (int)m_descRenderTarget.Height };
    MilPointAndSizeL rcScissor;
    if (!IntersectRectT(&rcScissor, &rcTarget, &rcClip))
        return WGXHR_CLIPPEDTOEMPTY;

    CHwRenderStateManager *pManager = GetRenderStateManager();
    if (memcmp(&rcScissor, &pManager->GetScissorRect(), sizeof(rcScissor)) != 0)
        pManager->ForceSetScissorRect(&rcScissor);
    return S_OK;
}

// 0x7FF4E0D5320 CD3DDeviceLevel1::GetClipRect
MilPointAndSizeL CD3DDeviceLevel1::GetClipRect() const
{
    return GetRenderStateManager()->GetScissorRect();
}

// 0x7FF4E0EB510 CD3DDeviceLevel1::Set3DTransforms
void CD3DDeviceLevel1::Set3DTransforms(const CMILMatrix *pWorld, const CMILMatrix *pView, const CMILMatrix *pProjection,
                                       const D2DMatrix &homogeneousToDevice)
{
    GetRenderStateManager()->Define3DTransforms(pWorld, pView, (const D2DMatrix *)pProjection, homogeneousToDevice,
                                                &m_matSurfaceToClip);
}

// 0x7FF4E0EFEA8 CD3DDeviceLevel1::Clear
HRESULT CD3DDeviceLevel1::Clear(const D3DCOLORVALUE *pColor)
{
    m_pD3DDevice->ClearRenderTargetView(m_pCurrentRenderTargetView, (const FLOAT *)pColor);
    return S_OK;
}

// 0x7FF4E0BF3B4 CD3DDeviceLevel1::DrawPrimitiveUP
// In chunks the dynamic vertex buffer can hold: whole lines or triangles, and strips overlapping by two vertices.
HRESULT CD3DDeviceLevel1::DrawPrimitiveUP(D3D10_PRIMITIVE_TOPOLOGY topology, const void *pvVertices, UINT cVertices,
                                          UINT cbVertex)
{
    HRESULT hr = S_OK;
    const BYTE *pbVertices = (const BYTE *)pvVertices;
    UINT cMaxVertices = m_pDynamicVertexBuffer->GetBufferSize() / cbVertex;

    if (!CalcNumPrimitives(topology, cVertices) || !cVertices)
        return hr;

    for (;;)
    {
        UINT cChunk = cVertices > cMaxVertices ? cMaxVertices : cVertices;
        UINT cAdvance = 0;
        switch (topology)
        {
        case D3D10_PRIMITIVE_TOPOLOGY_LINELIST:
            cChunk -= cChunk & 1;
            cAdvance = cChunk;
            break;
        case D3D10_PRIMITIVE_TOPOLOGY_TRIANGLELIST:
            cChunk = 3 * (cChunk / 3);
            cAdvance = cChunk;
            break;
        case D3D10_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP:
            cAdvance = cChunk >= cVertices ? cChunk : cChunk - 2;
            break;
        default:
            break;
        }

        hr = DrawPrimitiveUPInternal(topology, pbVertices, cChunk, cbVertex);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 3506);
            return hr;
        }
        pbVertices += cbVertex * cAdvance;
        cVertices -= cAdvance;
        if (!cVertices)
            return hr;
    }
}

// 0x7FF4E0BF490 CD3DDeviceLevel1::DrawPrimitiveUPInternal
HRESULT CD3DDeviceLevel1::DrawPrimitiveUPInternal(D3D10_PRIMITIVE_TOPOLOGY topology, const void *pvVertices,
                                                  UINT cVertices, UINT cbVertex)
{
    void *pvDest = nullptr;
    UINT uFirstVertex = 0;
    HRESULT hr = m_pDynamicVertexBuffer->Lock(cVertices, cbVertex, &pvDest, &uFirstVertex);
    if (FAILED(hr))
    {
        hr = DXGI_ERROR_DRIVER_INTERNAL_ERROR;
        DoStackCapture(hr, 3569);
    }
    else
    {
        memcpy(pvDest, pvVertices, (size_t)cbVertex * cVertices);
        m_pDynamicVertexBuffer->Unlock(cVertices);

        CHwRenderStateManager *pManager = GetRenderStateManager();
        const D3D10VertexBufferState &stream = m_pDynamicVertexBuffer->GetStreamSourceState();
        if (!(pManager->GetStreamSource() == stream))
            pManager->ForceSetStreamSource(&stream);
        m_pD3DDevice->IASetPrimitiveTopology(topology);
        m_pD3DDevice->Draw(cVertices, uFirstVertex);
        CountPrimitives(topology, cVertices, cVertices);
    }
    return HandleDriverInternalError(hr);
}

// 0x7FF4E0D3ED0 CD3DDeviceLevel1::DrawIndexedTriangleList
// The media counters get the triangle count as vertices (as in the original).
HRESULT CD3DDeviceLevel1::DrawIndexedTriangleList(UINT uBaseVertex, UINT uStartIndex, UINT cTriangles)
{
    m_pD3DDevice->IASetPrimitiveTopology(D3D10_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    m_pD3DDevice->DrawIndexed(3 * cTriangles, uStartIndex, uBaseVertex);
    CountPrimitives(D3D10_PRIMITIVE_TOPOLOGY_TRIANGLELIST, cTriangles, cTriangles);
    return S_OK;
}

// 0x7FF4E1567A4 CD3DDeviceLevel1::DrawTriangleList
void CD3DDeviceLevel1::DrawTriangleList(UINT uStartVertex, UINT cTriangles)
{
    m_pD3DDevice->IASetPrimitiveTopology(D3D10_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    UINT cVertices = 3 * cTriangles;
    m_pD3DDevice->Draw(cVertices, uStartVertex);
    CountPrimitives(D3D10_PRIMITIVE_TOPOLOGY_TRIANGLELIST, cVertices, cVertices);
}

// 0x7FF4E0D52D0 CD3DDeviceLevel1::FlushBufferStrip
HRESULT CD3DDeviceLevel1::FlushBufferStrip(CD3DVertexBuffer *pBuffer)
{
    HRESULT hr = DrawPrimitiveUP(D3D10_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP, pBuffer->GetVertices(), pBuffer->GetCount(),
                                 pBuffer->GetStride());
    if (FAILED(hr))
        DoStackCapture(hr, 2741);
    return HandleDriverInternalError(hr);
}

// 0x7FF4E0C13E0 CD3DDeviceLevel1::CopySurfaceRect
// Copies prcSource of pSource (all of it when NULL) to pptDestination of pDestination.
void CD3DDeviceLevel1::CopySurfaceRect(CD3DSurface *pSource, const RECT *prcSource, CD3DSurface *pDestination,
                                       const POINT *pptDestination)
{
    D3D10_BOX box;
    D3D10_BOX *pBox = nullptr;
    if (prcSource)
    {
        box.left = prcSource->left;
        box.top = prcSource->top;
        box.front = 0;
        box.right = prcSource->right;
        box.bottom = prcSource->bottom;
        box.back = 1;
        pBox = &box;
    }
    UINT x = 0, y = 0;
    if (pptDestination)
    {
        x = pptDestination->x;
        y = pptDestination->y;
    }
    m_pD3DDevice->CopySubresourceRegion(pDestination->GetTextureNoRef(), pDestination->GetSubresource(), x, y, 0,
                                        pSource->GetTextureNoRef(), pSource->GetSubresource(), pBox);
    if (g_LockAndReadCopyOfTexture)
    {
        ReadTexture(pDestination->GetTextureNoRef());
        ReadTexture(pSource->GetTextureNoRef());
    }
}

// 0x7FF4E0C637C CD3DDeviceLevel1::UpdateSubresource
// The binary passes the constant 0x50415257 as the depth pitch (not used for a 2-D resource); the argument is passed
// here.
void CD3DDeviceLevel1::UpdateSubresource(ID3D10Resource *pResource, const RECT *prc, const void *pvData,
                                         UINT cbRowPitch, int cbDepthPitch)
{
    D3D10_BOX box;
    box.left = prc->left;
    box.top = prc->top;
    box.front = 0;
    box.right = prc->right;
    box.bottom = prc->bottom;
    box.back = 1;
    m_pD3DDevice->UpdateSubresource(pResource, 0, &box, pvData, cbRowPitch, (UINT)cbDepthPitch);
}

// 0x7FF4E0C1AF8 CD3DDeviceLevel1::WaitForVBlank
// Waits on the first output of the first adapter. The first wait is timed: when it takes 75 ms or more (or fails)
// the device's vblank is not trusted and every later call fails at once.
HRESULT CD3DDeviceLevel1::WaitForVBlank(UINT uOutput)
{
    UNREFERENCED_PARAMETER(uOutput);

    HRESULT hr;
    IDXGIOutput *pOutput = m_pEnumeration->GetAdapterNoRef(0)->GetOutputNoRef(0);

    if (m_fVBlankTimingChecked)
    {
        if (!m_fVBlankTimingOk)
        {
            hr = MILERR_NO_HARDWARE_DEVICE;
        }
        else
        {
            hr = pOutput->WaitForVBlank();
            if (FAILED(hr))
            {
                MilInstrumentationCheckHR(MILINSTRUMENTATION_STACKCAPTURE, s_rgWaitForVBlankIgnore,
                                          ARRAYSIZE(s_rgWaitForVBlankIgnore), hr, 3779);
                hr = MILERR_NO_HARDWARE_DEVICE;
            }
        }
    }
    else
    {
        m_fVBlankTimingChecked = true;
        LARGE_INTEGER frequency, start, end;
        SetLastError(0);
        if (!QueryPerformanceFrequency(&frequency))
        {
            hr = HrFromLastError();
            MilInstrumentationCheckHR(MILINSTRUMENTATION_STACKCAPTURE, s_rgWaitForVBlankIgnore,
                                      ARRAYSIZE(s_rgWaitForVBlankIgnore), hr, 3745);
            return HandleDriverInternalError(hr);
        }
        SetLastError(0);
        if (!QueryPerformanceCounter(&start))
        {
            hr = HrFromLastError();
            MilInstrumentationCheckHR(MILINSTRUMENTATION_STACKCAPTURE, s_rgWaitForVBlankIgnore,
                                      ARRAYSIZE(s_rgWaitForVBlankIgnore), hr, 3746);
            return HandleDriverInternalError(hr);
        }
        hr = pOutput->WaitForVBlank();
        if (FAILED(hr))
        {
            MilInstrumentationCheckHR(MILINSTRUMENTATION_STACKCAPTURE, s_rgWaitForVBlankIgnore,
                                      ARRAYSIZE(s_rgWaitForVBlankIgnore), hr, 3754);
        }
        SetLastError(0);
        if (!QueryPerformanceCounter(&end))
        {
            hr = HrFromLastError();
            MilInstrumentationCheckHR(MILINSTRUMENTATION_STACKCAPTURE, s_rgWaitForVBlankIgnore,
                                      ARRAYSIZE(s_rgWaitForVBlankIgnore), hr, 3757);
            return HandleDriverInternalError(hr);
        }
        m_fVBlankTimingOk = SUCCEEDED(hr) &&
                            (ULONGLONG)(1000 * (end.QuadPart - start.QuadPart)) / (ULONGLONG)frequency.QuadPart <
                                c_msMaxFirstVBlankWait;
        if (!m_fVBlankTimingOk)
            hr = MILERR_NO_HARDWARE_DEVICE;
        else if (FAILED(hr))
            hr = MILERR_NO_HARDWARE_DEVICE;
    }
    return HandleDriverInternalError(hr);
}

// 0x7FF4E0C2D74 CD3DDeviceLevel1::Present
HRESULT CD3DDeviceLevel1::Present(CSwapChainBase *pSwapChain, const CMILSurfaceRect *prcSource,
                                  const CMILSurfaceRect *prcDest, HWND hwnd, const RGNDATA *pDirtyRegion,
                                  DWORD dwPresentFlags, UINT uSyncInterval)
{
    HRESULT hr;
    if (FAILED(m_hrDeviceState))
    {
        MarkUnusable(false);
        hr = m_hrDeviceState;
        if (FAILED(hr))
            DoStackCapture(hr, 2289);
        return hr;
    }

    m_glyphBank.CollectGarbage();
    if (g_pMediaControl)
    {
        CMediaControlFile *pData = g_pMediaControl->GetDataPtr();
        if (m_cMediaPrimitives)
        {
            UpdateMediaCounter((volatile LONG *)&pData->dwTrianglesLast, (volatile LONG *)&pData->dwTrianglesTotal,
                               (volatile LONG *)&pData->dwTrianglesMax, m_cMediaPrimitives);
        }
        UpdateMediaCounter((volatile LONG *)&pData->dwTextureUpdatesLast,
                           (volatile LONG *)&pData->dwTextureUpdatesTotal, (volatile LONG *)&pData->dwTextureUpdatesMax,
                           g_dwTextureUpdatesPerFrame);
        UpdateMediaCounter((volatile LONG *)&pData->dwPixelsFilledLast, (volatile LONG *)&pData->dwPixelsFilledTotal,
                           (volatile LONG *)&pData->dwPixelsFilledMax, g_lPixelsFilledPerFrame);
        InterlockedExchange(&g_dwTextureUpdatesPerFrame, 0);
        InterlockedExchange(&g_lPixelsFilledPerFrame, 0);
        m_cMediaVertices = 0;
        m_cMediaPrimitives = 0;
    }

    bool fInScene = m_fInScene;
    bool fPresented = false;
    if (fInScene)
        EndScene();
    hr = PresentWithD3D(pSwapChain, prcSource, prcDest, hwnd, pDirtyRegion, dwPresentFlags, uSyncInterval,
                        &fPresented);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 2378);
        return hr;
    }
    if (fInScene)
        BeginScene();
    return hr;
}

// 0x7FF4E0C2E54 CD3DDeviceLevel1::PresentWithD3D
// A driver failure counts against the adapter and becomes DXGI_ERROR_DEVICE_REMOVED (or ERROR_INVALID_WINDOW_HANDLE
// when the window is gone); E_INVALIDARG asks for the target to be recreated. The rectangles and the region are not
// used.
HRESULT CD3DDeviceLevel1::PresentWithD3D(CSwapChainBase *pSwapChain, const CMILSurfaceRect *prcSource,
                                         const CMILSurfaceRect *prcDest, HWND hwnd, const RGNDATA *pDirtyRegion,
                                         DWORD dwPresentFlags, UINT uSyncInterval, bool *pfPresented)
{
    UNREFERENCED_PARAMETER(prcSource);
    UNREFERENCED_PARAMETER(prcDest);
    UNREFERENCED_PARAMETER(pDirtyRegion);

    HRESULT hr;
    *pfPresented = false;
    do
    {
        hr = pSwapChain->Present(uSyncInterval, dwPresentFlags);
    } while (m_resourceManager.FreeSomeVideoMemory(hr));

    if (hr == E_FAIL || hr == DXGI_ERROR_DRIVER_INTERNAL_ERROR)
    {
        DoStackCapture(hr, 2472);
        if (!hwnd || IsWindow(hwnd))
        {
            hr = DXGI_ERROR_DEVICE_REMOVED;
            CD3DRegistryDatabase::HandleAdapterUnexpectedError(m_caps.m_luid);
        }
        else
        {
            hr = HRESULT_FROM_WIN32(ERROR_INVALID_WINDOW_HANDLE);
        }
    }
    else if (hr == E_INVALIDARG)
    {
        hr = MILERR_NEED_RECREATE_AND_PRESENT;
        DoStackCapture(hr, 2492);
    }
    else if (hr == S_OK)
    {
        *pfPresented = true;
    }
    else if (hr == DXGI_STATUS_OCCLUDED)
    {
        if (pSwapChain->GetOutputWindow())
            hr = S_OK;
    }
    else if (FAILED(hr))
    {
        DoStackCapture(hr, 2496);
    }

    TranslateDXGIorD3DErrorInContext(hr, (DXGIFunctionContext::Enum)1, &hr);
    if (FAILED(hr) && m_pCurrentRenderTarget)
        SetRenderTarget(nullptr);
    if (hr == MILERR_NO_HARDWARE_DEVICE)
        MarkUnusable(false);
    return hr;
}

// 0x7FF4E0C3658 CD3DDeviceLevel1::AdvanceFrame
void CD3DDeviceLevel1::AdvanceFrame(UINT uFrameNumber)
{
    if (m_uFrameNumber != uFrameNumber)
    {
        m_uFrameNumber = uFrameNumber;
        m_fTriedReleaseNonResident = false;
        m_dwLastFrame = GetTickCount();
        ReleaseUnusedTextures();
        m_resourceManager.EndFrame();
        m_resourceManager.DestroyReleasedResourcesFromLastFrame();
        m_resourceManager.DestroyResources(CD3DResourceManager::DestroyResourcesStyle_HonorDelayedRelease);
    }
}

// OpenDWM: how long a texture kept for its next user waits for one.
static const DWORD c_msUnusedTexture = 4000;

// OpenDWM: frees the layers' and the blur's textures nobody used for a while. True while some are kept.
bool CD3DDeviceLevel1::ReleaseUnusedTextures()
{
    bool fKept = m_pDestinationTexturePool && m_pDestinationTexturePool->ReleaseUnused(c_msUnusedTexture);
    if (m_pBlurShader && m_pBlurShader->GetBlurEffect()->ReleaseUnused(c_msUnusedTexture))
        fKept = true;
    return fKept;
}

// OpenDWM: AdvanceFrame destroys what the last frames released, so at rest it stayed until something was drawn, and the
// driver keeps the memory of destroyed textures. The runtime and the drivers give memory back as their fences pass, a
// step each time, so the caller repeats this (measured 2026-12-24: four passes return everything; without the query,
// VMware's adapter stops after the first).
bool CD3DDeviceLevel1::TrimMemory()
{
    if (!m_pD3DDevice || m_fUnusable)
        return false;

    ID3D10ShaderResourceView *rgpNoViews[4] = {};       // the last draw's textures
    m_pD3DDevice->PSSetShaderResources(0, ARRAYSIZE(rgpNoViews), rgpNoViews);
    bool fKept = ReleaseUnusedTextures();
    if (GetTickCount() - m_dwLastFrame >= c_msUnusedTexture)
        m_resourceManager.ReleaseAllRecycled();
    DestroyReleasedVideoMemoryResources();
    m_resourceManager.DestroyReleasedResourcesFromLastFrame();
    fKept = fKept || m_resourceManager.HasRecycled();

    if (!m_pTrimQuery)
    {
        D3D10_QUERY_DESC desc = { D3D10_QUERY_EVENT, 0 };
        m_pD3DDevice->CreateQuery(&desc, &m_pTrimQuery);
    }
    if (m_pTrimQuery)
        m_pTrimQuery->End();
    m_pD3DDevice->Flush();
    IDXGIDevice3 *pDxgiDevice;
    if (SUCCEEDED(m_pD3DDevice->QueryInterface(__uuidof(IDXGIDevice3), reinterpret_cast<void **>(&pDxgiDevice))))
    {
        pDxgiDevice->Trim();        // Windows 8.1 and later
        pDxgiDevice->Release();
    }
    return fKept;
}

// 0x7FF4E0F6DF0 CD3DDeviceLevel1::DestroyReleasedVideoMemoryResources
void CD3DDeviceLevel1::DestroyReleasedVideoMemoryResources()
{
    if (m_pD3DDevice)
    {
        m_resourceManager.DestroyReleasedResourcesFromLastFrame();
        m_resourceManager.DestroyResources(CD3DResourceManager::DestroyResourcesStyle_HonorDelayedRelease);
    }
}

// 0x7FF4E1171C4 CD3DDeviceLevel1::TryReleaseNonResidentVideoMemoryResources
// Once per frame.
void CD3DDeviceLevel1::TryReleaseNonResidentVideoMemoryResources()
{
    if (!m_fTriedReleaseNonResident)
    {
        m_resourceManager.TryReleaseNonResidentVideoMemoryResources();
        m_fTriedReleaseNonResident = true;
    }
}

// 0x7FF4E11739C CD3DDeviceLevel1::QueryResourceResidency
HRESULT CD3DDeviceLevel1::QueryResourceResidency(ID3D10Resource *pResource, DXGI_RESIDENCY *pResidency)
{
    IDXGIDevice *pDXGIDevice = nullptr;
    IDXGIResource *pDXGIResource = nullptr;
    UINT line;

    HRESULT hr = m_pD3DDevice->QueryInterface(__uuidof(IDXGIDevice), (void **)&pDXGIDevice);
    if (FAILED(hr))
    {
        line = 3910;
        goto Error;
    }
    hr = pResource->QueryInterface(__uuidof(IDXGIResource), (void **)&pDXGIResource);
    if (FAILED(hr))
    {
        line = 3916;
        goto Error;
    }
    {
        IUnknown *pUnknown = pDXGIResource;
        hr = pDXGIDevice->QueryResourceResidency(&pUnknown, pResidency, 1);
        if (FAILED(hr))
        {
            line = 3922;
            goto Error;
        }
    }
    goto Cleanup;

Error:
    DoStackCapture(hr, line);
Cleanup:
    if (pDXGIDevice)
        pDXGIDevice->Release();
    if (pDXGIResource)
        pDXGIResource->Release();
    return hr;
}

// 0x7FF4E0DD3FC CD3DDeviceLevel1::CreateTexture
// With *ppSharedHandle set, opens that shared texture (and reads its description); with ppSharedHandle and no handle,
// creates a texture and returns its shared handle.
HRESULT CD3DDeviceLevel1::CreateTexture(D3D10_TEXTURE2D_DESC *pDesc, D3D10_SUBRESOURCE_DATA *pInitialData,
                                        ID3D10Texture2D **ppTexture, void **ppSharedHandle)
{
    IDXGIResource *pDXGIResource = nullptr;
    HRESULT hr;
    UINT line;

    if (ppSharedHandle && *ppSharedHandle)
    {
        hr = m_pD3DDevice->OpenSharedResource(*ppSharedHandle, __uuidof(ID3D10Texture2D), (void **)ppTexture);
        TranslateDXGIorD3DErrorInContext(hr, (DXGIFunctionContext::Enum)6, &hr);
        if (FAILED(hr))
        {
            line = 1724;
            goto Error;
        }
        (*ppTexture)->GetDesc(pDesc);
        goto Cleanup;
    }

    do
    {
        hr = m_pD3DDevice->CreateTexture2D(pDesc, pInitialData, ppTexture);
    } while (m_resourceManager.FreeSomeVideoMemory(hr));
    if (FAILED(hr))
    {
        line = 1693;
        goto Error;
    }
    if (!ppSharedHandle)
        goto Cleanup;

    hr = (*ppTexture)->QueryInterface(__uuidof(IDXGIResource), (void **)&pDXGIResource);
    if (FAILED(hr))
    {
        line = 1700;
        goto Error;
    }
    hr = pDXGIResource->GetSharedHandle(ppSharedHandle);
    if (FAILED(hr))
    {
        line = 1702;
        goto Error;
    }
    if (*ppSharedHandle)
        goto Cleanup;
    hr = MILERR_NO_HARDWARE_DEVICE;
    line = 1712;

Error:
    DoStackCapture(hr, line);
Cleanup:
    if (pDXGIResource)
        pDXGIResource->Release();
    return HandleDriverInternalError(hr);
}

// 0x7FF4E1564CC CD3DDeviceLevel1::CreateLockableTexture
HRESULT CD3DDeviceLevel1::CreateLockableTexture(const D3D10_TEXTURE2D_DESC *pDesc, CD3DLockableTexture **ppTexture)
{
    ID3D10Texture2D *pTexture = nullptr;
    HRESULT hr;
    *ppTexture = nullptr;

    do
    {
        hr = m_pD3DDevice->CreateTexture2D(pDesc, nullptr, &pTexture);
    } while (m_resourceManager.FreeSomeVideoMemory(hr));
    if (FAILED(hr))
    {
        DoStackCapture(hr, 1776);
    }
    else
    {
        hr = CD3DLockableTexture::Create(&m_resourceManager, pTexture, ppTexture);
        if (FAILED(hr))
            DoStackCapture(hr, 1784);
    }
    if (pTexture)
        pTexture->Release();
    return HandleDriverInternalError(hr);
}

// 0x7FF4E1565C0 CD3DDeviceLevel1::CreateSysMemSurface
// A CPU-writable (dynamic) shader-resource surface. pvUnused is not used.
HRESULT CD3DDeviceLevel1::CreateSysMemSurface(UINT uWidth, UINT uHeight, DXGI_FORMAT format, void *pvUnused,
                                              CD3DSurface **ppSurface)
{
    UNREFERENCED_PARAMETER(pvUnused);

    D3D10_TEXTURE2D_DESC desc;
    desc.Width = uWidth;
    desc.Height = uHeight;
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = format;
    desc.SampleDesc.Count = 1;
    desc.SampleDesc.Quality = 0;
    desc.Usage = D3D10_USAGE_DYNAMIC;
    desc.BindFlags = D3D10_BIND_SHADER_RESOURCE;
    desc.CPUAccessFlags = D3D10_CPU_ACCESS_WRITE;
    desc.MiscFlags = 0;
    *ppSurface = nullptr;
    HRESULT hr = CD3DSurface::Create(&m_resourceManager, desc, nullptr, ppSurface);
    if (FAILED(hr))
        DoStackCapture(hr, 1857);
    return hr;
}

// PORT10: OpenDWM (docs/dcomp-plan.md D7c): the samplers of a mirrored axis, which DirectComposition's extend modes
// need and Windows 7's table lacks (SamplerModeType::OpenDwmFirst on), as Windows 7's point and linear samplers are but
// for their addresses. (D2D has no bordered extend mode; WARP refuses a bordered sampler of this description.)
HRESULT CD3DDeviceLevel1::InitOpenDwmSamplerStates()
{
    static const D3D10_TEXTURE_ADDRESS_MODE c_rgAddresses[3] = {D3D10_TEXTURE_ADDRESS_CLAMP, D3D10_TEXTURE_ADDRESS_WRAP,
                                                                D3D10_TEXTURE_ADDRESS_MIRROR};
    for (UINT i = 0; i < c_cOpenDwmSamplerModes; ++i)
    {
        D3D10_SAMPLER_DESC desc =
            g_pSamplerModes[i < 9 ? SamplerModeType::PointClampClamp : SamplerModeType::LinearClampClamp];
        desc.AddressU = c_rgAddresses[(i / 3) % 3];
        desc.AddressV = c_rgAddresses[i % 3];
        HRESULT hr = m_pD3DDevice->CreateSamplerState(&desc, &m_rgpOpenDwmSamplerStates[i]);
        if (FAILED(hr))
            return TraceHR(hr, 41992);
    }
    return S_OK;
}

// PORT10: OpenDWM (docs/FilterEffects.md): the filter-effect shaders, made on the first effect drawn on the device.
HRESULT CD3DDeviceLevel1::GetFilterEffectShaders(CHwFilterEffectShaders **ppShaders)
{
    if (!m_pFilterEffectShaders)
    {
        HRESULT hr = CHwFilterEffectShaders::Create(this, &m_pFilterEffectShaders);
        if (FAILED(hr))
            return TraceHR(hr, 42231);
    }
    *ppShaders = m_pFilterEffectShaders;
    return S_OK;
}

// 0x7FF4E0FAB00 CD3DDeviceLevel1::CreatePixelShader
HRESULT CD3DDeviceLevel1::CreatePixelShader(const DWORD *pdwBytecode, SIZE_T cbBytecode, ID3D10PixelShader **ppShader)
{
    HRESULT hr;
    do
    {
        hr = m_pD3DDevice->CreatePixelShader(pdwBytecode, cbBytecode, ppShader);
    } while (m_resourceManager.FreeSomeVideoMemory(hr));
    if (FAILED(hr))
        DoStackCapture(hr, 3010);
    return HandleDriverInternalError(hr);
}

// 0x7FF4E0FAB98 CD3DDeviceLevel1::CreateVertexShader
HRESULT CD3DDeviceLevel1::CreateVertexShader(const DWORD *pdwBytecode, SIZE_T cbBytecode,
                                             ID3D10VertexShader **ppShader)
{
    HRESULT hr;
    do
    {
        hr = m_pD3DDevice->CreateVertexShader(pdwBytecode, cbBytecode, ppShader);
    } while (m_resourceManager.FreeSomeVideoMemory(hr));
    if (FAILED(hr))
        DoStackCapture(hr, 2974);
    return HandleDriverInternalError(hr);
}

// 0x7FF4E0FC780 CD3DDeviceLevel1::CreateSwapChain
// A window gets a CStandardSwapChain; without one, a CDWMSwapChain over the output of pDisplay, which owns the mode: it
// is asked for with a zero size and rate, and answers with the ones it uses.
HRESULT CD3DDeviceLevel1::CreateSwapChain(DXGI_SWAP_CHAIN_DESC *pDesc, const CDisplay *pDisplay,
                                          CSwapChainBase **ppSwapChain)
{
    const UINT uWidth = pDesc->BufferDesc.Width;
    const UINT uHeight = pDesc->BufferDesc.Height;
    const DXGI_RATIONAL rate = pDesc->BufferDesc.RefreshRate;
    IDXGISwapChain *pChain = nullptr;
    IDXGISwapChainDWM *pChainDWM = nullptr;
    IDXGIDevice *pDxgiDevice = nullptr;
    IDXGIAdapter *pAdapter = nullptr;
    IDXGIOutput *pOutput = nullptr;
    CStandardSwapChain *pStandard = nullptr;
    CDWMSwapChain *pDWM = nullptr;
    CDWMOffScreenSwapChain *pOffScreen = nullptr;
    HRESULT hr = m_hrDeviceState;
    UINT line;
    HRESULT hrResult;

    *ppSwapChain = nullptr;
    if (FAILED(hr))
    {
        line = 1438;
        goto Failed;
    }
    if (pDesc->BufferDesc.Width > m_caps.m_uMaxTextureWidth || pDesc->BufferDesc.Height > m_caps.m_uMaxTextureHeight)
    {
        hr = E_OUTOFMEMORY;
        line = 1451;
        goto Failed;
    }

    // A remote session's display has no output of ours to present to: its chain renders off screen and rdsdwmdr shows
    // it (docs/CDWMOffScreenSwapChain.md).
    if (!pDesc->OutputWindow && pDisplay->IsRemoteOutput())
    {
        hr = CDWMOffScreenSwapChain::Create(&m_resourceManager, this, *pDesc, pDisplay->GetDeviceName(), &pOffScreen);
        if (FAILED(hr))
        {
            line = __LINE__;
            goto Failed;
        }
        *ppSwapChain = pOffScreen;
        goto Done;
    }

    if (pDesc->OutputWindow)
    {
        do
        {
            hr = m_pEnumeration->GetFactoryNoRef()->CreateSwapChain(m_pD3DDevice, pDesc, &pChain);
        } while (m_resourceManager.FreeSomeVideoMemory(hr));
        if (FAILED(hr))
        {
            line = 1544;
            goto Failed;
        }
    }
    else
    {
        hr = m_pD3DDevice->QueryInterface(__uuidof(IDXGIDevice), reinterpret_cast<void **>(&pDxgiDevice));
        if (FAILED(hr))
        {
            line = 1470;
            goto Failed;
        }
        hr = pDxgiDevice->GetAdapter(&pAdapter);
        if (FAILED(hr))
        {
            line = 1472;
            goto Failed;
        }

        HRESULT hrEnum;
        for (UINT i = 0;; i++)
        {
            hrEnum = pAdapter->EnumOutputs(i, &pOutput);
            if (SUCCEEDED(hrEnum))
            {
                DXGI_OUTPUT_DESC desc;
                hr = pOutput->GetDesc(&desc);
                if (FAILED(hr))
                {
                    line = 1492;
                    goto Failed;
                }
                if (desc.Monitor == pDisplay->GetMonitor())
                    break;
                pOutput->Release();
                pOutput = nullptr;
            }
            if (hrEnum != S_OK)
                break;
        }
        hr = hrEnum;
        if (FAILED(hr))
        {
            line = 1507;
            goto Failed;
        }

        do
        {
            pDesc->BufferDesc.Width = 0;
            pDesc->BufferDesc.Height = 0;
            pDesc->BufferDesc.RefreshRate.Numerator = 0;
            pDesc->BufferDesc.RefreshRate.Denominator = 1;
            hr = m_pEnumeration->GetFactoryDWMNoRef()->CreateSwapChain(m_pD3DDevice, pDesc, pOutput, &pChainDWM);
            pDesc->BufferDesc.Width = uWidth;
            pDesc->BufferDesc.Height = uHeight;
            pDesc->BufferDesc.RefreshRate = rate;
        } while (m_resourceManager.FreeSomeVideoMemory(hr));
        if (FAILED(hr))
        {
            line = 1530;
            goto Failed;
        }
    }

    if (!pChainDWM)
    {
        hr = CStandardSwapChain::Create(&m_resourceManager, pChain, pDesc->BufferCount, &pStandard);
        if (FAILED(hr))
        {
            line = 1594;
            goto Failed;
        }
        *ppSwapChain = pStandard;
        pStandard = nullptr;
    }
    else
    {
        DXGI_SWAP_CHAIN_DESC descActual;
        hr = pChainDWM->GetDesc(&descActual);
        if (FAILED(hr))
        {
            line = 1549;
            goto Failed;
        }
        const DXGI_RATIONAL &rateActual = descActual.BufferDesc.RefreshRate;
        if ((rateActual.Numerator != rate.Numerator || rateActual.Denominator != rate.Denominator) &&
            (rateActual.Numerator != 0 || rateActual.Denominator != 1))
        {
            // The display's mode, though the display is const.
            const_cast<DXGI_MODE_DESC &>(pDisplay->GetMode()).RefreshRate = rateActual;
        }

        if ((descActual.BufferDesc.Width == uWidth && descActual.BufferDesc.Height == uHeight) ||
            (!descActual.BufferDesc.Width && !descActual.BufferDesc.Height))
        {
            const CDisplaySet *pSet = pDisplay->GetDisplaySet();
            hr = CDWMSwapChain::Create(&m_resourceManager, pChainDWM, pDesc->BufferCount, &pDWM, pDisplay->GetLuid(),
                                       pDisplay->GetVidPnSourceId(), pSet->m_displayUniqueness, pSet->m_adaptersUniqueness);
            if (FAILED(hr))
            {
                line = 1584;
                goto Failed;
            }
            // PORT10: an indirect display's chain presents with rectangles (platform/IndirectPresent.h).
            pDWM->UseIndirectPresent(pDisplay->IsIndirect());
            *ppSwapChain = pDWM;
            pDWM = nullptr;
        }
        else
        {
            hr = DXGI_STATUS_MODE_CHANGED;
        }
    }
    goto Done;

Failed:
    DoStackCapture(hr, line);
Done:
    hrResult = hr;
    TranslateDXGIorD3DErrorInContext(hr, static_cast<DXGIFunctionContext::Enum>(3), &hrResult);
    if (hrResult == MILERR_NO_HARDWARE_DEVICE)
        MarkUnusable(false);

    if (pChain)
        pChain->Release();
    if (pChainDWM)
        pChainDWM->Release();
    if (pDWM)
        pDWM->Release();
    if (pStandard)
        pStandard->Release();
    if (pDxgiDevice)
        pDxgiDevice->Release();
    if (pAdapter)
        pAdapter->Release();
    if (pOutput)
        pOutput->Release();
    return hrResult;
}

// 0x7FF4E0C4664 CD3DDeviceLevel1::GetSupportedTextureFormat
// The texture format for a bitmap of fmtBitmap drawn into a target of fmtTarget: the high-precision formats only
// for high-precision targets, else the 8-bit formats (BGRA when the bitmap has alpha or alpha is forced).
// PORT10: an A8 bitmap keeps its format. XAML's glyph masks are A8 on some GPUs; Windows 7's texture classes refused the
// format, so XAML's text and rounded shapes were not drawn.
HRESULT CD3DDeviceLevel1::GetSupportedTextureFormat(DXGI_FORMAT fmtBitmap, DXGI_FORMAT fmtTarget, bool fForceAlpha,
                                                    bool fPreferAlpha, DXGI_FORMAT *pfmtTexture) const
{
    switch (fmtBitmap)
    {
    case DXGI_FORMAT_R32G32B32A32_FLOAT:
        if (fmtTarget == DXGI_FORMAT_R32G32B32A32_FLOAT)
        {
            *pfmtTexture = m_fmtRGBA32F;
            return S_OK;
        }
        if (fmtTarget == DXGI_FORMAT_R16G16B16A16_FLOAT || fmtTarget == DXGI_FORMAT_R10G10B10A2_UNORM)
        {
            *pfmtTexture = m_fmtRGBA16F;
            return S_OK;
        }
        break;
    case DXGI_FORMAT_R16G16B16A16_FLOAT:
        if (fmtTarget == DXGI_FORMAT_R32G32B32A32_FLOAT || fmtTarget == DXGI_FORMAT_R16G16B16A16_FLOAT ||
            fmtTarget == DXGI_FORMAT_R10G10B10A2_UNORM)
        {
            *pfmtTexture = m_fmtRGBA16F;
            return S_OK;
        }
        break;
    case DXGI_FORMAT_R10G10B10A2_UNORM:
        if (fmtTarget == DXGI_FORMAT_R32G32B32A32_FLOAT || fmtTarget == DXGI_FORMAT_R16G16B16A16_FLOAT ||
            fmtTarget == DXGI_FORMAT_R10G10B10A2_UNORM)
        {
            *pfmtTexture = m_fmtRGB10A2;
            return S_OK;
        }
        break;
    case DXGI_FORMAT_R8G8B8A8_UNORM:
        break;
    case DXGI_FORMAT_A8_UNORM:
        *pfmtTexture = DXGI_FORMAT_A8_UNORM;
        return S_OK;
    case DXGI_FORMAT_B8G8R8A8_UNORM:
        *pfmtTexture = m_fmtBGRA8;
        return S_OK;
    case DXGI_FORMAT_B8G8R8X8_UNORM:
        *pfmtTexture = fForceAlpha ? m_fmtBGRA8 : m_fmtBGRX8;
        return S_OK;
    default:
        *pfmtTexture = (!fForceAlpha && !HasAlphaChannel(fmtBitmap)) ? m_fmtBGRX8 : m_fmtBGRA8;
        return S_OK;
    }

    // The 8-bit RGBA case and the high-precision bitmaps on an 8-bit target.
    *pfmtTexture = fPreferAlpha ? m_fmtBGRA8 : m_fmtRGBA8;
    return S_OK;
}

// 0x7FF4E0EF600 CD3DDeviceLevel1::CheckRenderTargetFormat
// Whether the format can be a render target, tested once per format.
HRESULT CD3DDeviceLevel1::CheckRenderTargetFormat(DXGI_FORMAT format)
{
    TargetFormatTestStatus *pStatus = nullptr;
    Enter();
    HRESULT hr = GetRenderTargetFormatTestEntry(format, &pStatus);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 1162);
    }
    else
    {
        hr = pStatus->hrStatus;
        if (hr == WINCODEC_ERR_NOTINITIALIZED)
        {
            hr = TestRenderTargetFormat(format, pStatus);
            if (FAILED(hr))
                DoStackCapture(hr, 1170);
        }
        else if (FAILED(hr))
        {
            DoStackCapture(hr, 1166);
        }
    }
    Leave();
    return hr;
}

// 0x7FF4E0EF67C CD3DDeviceLevel1::GetRenderTargetFormatTestEntry
HRESULT CD3DDeviceLevel1::GetRenderTargetFormatTestEntry(DXGI_FORMAT format, TargetFormatTestStatus **ppStatus)
{
    switch (format)
    {
    case DXGI_FORMAT_R32G32B32A32_FLOAT:
        *ppStatus = &m_rgTargetFormatStatus[7];
        return S_OK;
    case DXGI_FORMAT_R16G16B16A16_FLOAT:
        *ppStatus = &m_rgTargetFormatStatus[6];
        return S_OK;
    case DXGI_FORMAT_R16G16B16A16_UNORM:
        *ppStatus = &m_rgTargetFormatStatus[5];
        return S_OK;
    case DXGI_FORMAT_R10G10B10A2_UNORM:
        *ppStatus = &m_rgTargetFormatStatus[4];
        return S_OK;
    case DXGI_FORMAT_R8G8B8A8_UNORM:
        *ppStatus = &m_rgTargetFormatStatus[0];
        return S_OK;
    case DXGI_FORMAT_B8G8R8A8_UNORM:
        *ppStatus = &m_rgTargetFormatStatus[2];
        return S_OK;
    case DXGI_FORMAT_B8G8R8X8_UNORM:
        *ppStatus = &m_rgTargetFormatStatus[1];
        return S_OK;
    default:
        *ppStatus = nullptr;
        DoStackCapture(E_INVALIDARG, 1128);
        return E_INVALIDARG;
    }
}

// 0x7FF4E103C84 CD3DDeviceLevel1::TestRenderTargetFormat
// BUG FIX: the original tests (support | D3D10_FORMAT_SUPPORT_RENDER_TARGET), which is never 0, so every format the device
// knows passes, and a format that cannot be a render target fails only when its target is made.
HRESULT CD3DDeviceLevel1::TestRenderTargetFormat(DXGI_FORMAT format, TargetFormatTestStatus *pStatus)
{
    HRESULT hr = m_pD3DDevice->CheckFormatSupport(format, &pStatus->uSupport);
    if (FAILED(hr))
    {
        pStatus->hrStatus = WINCODEC_ERR_NOTINITIALIZED;
        return hr;
    }
    pStatus->hrStatus =
        (pStatus->uSupport & D3D10_FORMAT_SUPPORT_RENDER_TARGET) ? S_OK : WINCODEC_ERR_UNSUPPORTEDPIXELFORMAT;
    return pStatus->hrStatus;
}

// 0x7FF4E156690 CD3DDeviceLevel1::ReadTexture
// Debug aid (g_LockAndReadCopyOfTexture): copies the texture to a staging texture and maps it so that a debugger can
// look at it. Feature level 9 textures that are only shader resources cannot be copied and are skipped.
HRESULT CD3DDeviceLevel1::ReadTexture(ID3D10Texture2D *pTexture)
{
    HRESULT hr = S_OK;
    ID3D10Texture2D *pStaging = nullptr;
    D3D10_TEXTURE2D_DESC desc;
    pTexture->GetDesc(&desc);

    if ((int)m_caps.m_featureLevel >= D3D10_FEATURE_LEVEL_10_0 || desc.BindFlags != D3D10_BIND_SHADER_RESOURCE)
    {
        desc.BindFlags = 0;
        desc.MiscFlags = 0;
        desc.Usage = D3D10_USAGE_STAGING;
        desc.CPUAccessFlags = D3D10_CPU_ACCESS_READ;
        hr = m_pD3DDevice->CreateTexture2D(&desc, nullptr, &pStaging);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 2584);
        }
        else
        {
            m_pD3DDevice->CopyResource(pStaging, pTexture);
            D3D10_MAPPED_TEXTURE2D mapped;
            hr = pStaging->Map(0, D3D10_MAP_READ, 0, &mapped);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 2588);
            }
            else
            {
                // BUG FIX (_notes answer 6-1): the original breaks into the debugger (int 3) here.
                pStaging->Unmap(0);
            }
        }
    }
    if (pStaging)
        pStaging->Release();
    return hr;
}
