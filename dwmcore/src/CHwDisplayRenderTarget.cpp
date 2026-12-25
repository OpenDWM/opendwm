// docs/CHwDisplayRenderTarget.md, docs/CHwHWNDRenderTarget.md, docs/CHwFullScreenRenderTarget.md

#include "CHwDisplayRenderTarget.h"
#include "CBitmapOfDeviceBitmaps.h"
#include "CD3DDeviceLevel1.h"
#include "CD3DDeviceManager.h"
#include "CD3DSurface.h"
#include "CD3DUseContextGuard.h"
#include "CDisplay.h"
#include "CHwBitmapCache.h"
#include "CHwDeviceBitmapColorSource.h"
#include "CMediaControl.h"
#include "CSwapChainBase.h"
#include "Instrumentation.h"
#include "PixelFormat.h"
#include "platform/Duplication.h"

// The expected failures of WaitForVBlank's instrumentation (0x7FF4E17F9D8).
static const HRESULT s_rgWaitForVBlankIgnore[] = { MILERR_NO_HARDWARE_DEVICE };

// 0x7FF4E0FC5AC CHwDisplayRenderTarget::CHwDisplayRenderTarget
CHwDisplayRenderTarget::CHwDisplayRenderTarget(CD3DDeviceLevel1 *pDevice, const DXGI_SWAP_CHAIN_DESC *pDesc, bool fAlpha,
                                               ColorSpace colorSpace, UINT uSyncInterval, DisplayId id)
    : CHwSurfaceRenderTarget(pDevice, pDesc->BufferDesc.Format, id),
      m_fEnabled(TRUE),
      m_pSwapChain(nullptr),
      m_desc(*pDesc),
      m_fAlpha(fAlpha),
      m_colorSpace(colorSpace),
      m_uSyncInterval(uSyncInterval),
      m_hrLastError(S_OK),
      m_pDuplication(nullptr)
{
    if (g_pMediaControl)
        InterlockedIncrement(reinterpret_cast<volatile LONG *>(g_pMediaControl->GetDataPtr()) + 20);
}

// 0x7FF4E0FDDD8 CHwDisplayRenderTarget::~CHwDisplayRenderTarget
// 0x7FF4E0FDD98 CHwDisplayRenderTarget::`vector deleting destructor'
CHwDisplayRenderTarget::~CHwDisplayRenderTarget()
{
    delete m_pDuplication;      // PORT10
    if (m_pSwapChain)
    {
        m_pSwapChain->Release();
        m_pSwapChain = nullptr;
    }
    if (g_pMediaControl)
        InterlockedDecrement(reinterpret_cast<volatile LONG *>(g_pMediaControl->GetDataPtr()) + 20);
}

// 0x7FF4E14B340 (folded) The target of a display has no extra interface in its CMILCOMBase slot.
HRESULT CHwDisplayRenderTarget::HrFindInterface(REFIID riid, void **ppv)
{
    UNREFERENCED_PARAMETER(riid);
    UNREFERENCED_PARAMETER(ppv);
    return E_NOINTERFACE;
}

// 0x7FF4E0FC18C CHwDisplayRenderTarget::Create
HRESULT CHwDisplayRenderTarget::Create(const GUID &guidKey, HWND hwnd, MilWindowLayerType::Enum windowLayerType,
                                       const CDisplay *pDisplay, DWORD dwFlags, CHwDisplayRenderTarget **ppTarget)
{
    CD3DDeviceLevel1 *pDevice = nullptr;
    *ppTarget = nullptr;

    CD3DDeviceManager *pManager = CD3DDeviceManager::Get();
    HRESULT hr = pManager->GetD3DDeviceCreationParams(guidKey, hwnd, dwFlags, pDisplay->GetLuid(), &pDevice);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 59);
        goto Failed;
    }

    {
        DXGI_SWAP_CHAIN_DESC desc;
        UINT uSyncInterval;
        pDisplay->CalcSwapChainParameters(dwFlags, hwnd, &desc, &uSyncInterval);

        DXGI_FORMAT format = desc.BufferDesc.Format;
        hr = pDevice->CheckRenderTargetFormat(format);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 68);
            goto Failed;
        }

        ColorSpace colorSpace;
        if (format == DXGI_FORMAT_R32G32B32A32_FLOAT || format == DXGI_FORMAT_R16G16B16A16_FLOAT)
        {
            colorSpace = ColorSpace_scRGB;
        }
        else if (format == DXGI_FORMAT_R16G16B16A16_UNORM || format == DXGI_FORMAT_R10G10B10A2_UNORM ||
                 format == DXGI_FORMAT_R8G8B8A8_UNORM || format == DXGI_FORMAT_R8_UNORM ||
                 format == DXGI_FORMAT_B8G8R8A8_UNORM || format == DXGI_FORMAT_B8G8R8X8_UNORM)
        {
            colorSpace = ColorSpace_sRGB;
        }
        else
        {
            hr = WINCODEC_ERR_INTERNALERROR;
            DoStackCapture(hr, 74);
            goto Failed;
        }

        DisplayId id = { pDisplay->GetIndex() };
        if (dwFlags & 0x10)
        {
            void *pv = WPF::g_pProcessHeap->Alloc(sizeof(CHwFullScreenRenderTarget));
            *ppTarget = pv ? new (pv) CHwFullScreenRenderTarget(pDevice, &desc, false, colorSpace, uSyncInterval, id) : nullptr;
        }
        else
        {
            bool fAlpha = HasAlphaChannel(format);
            void *pv = WPF::g_pProcessHeap->Alloc(sizeof(CHwHWNDRenderTarget));
            *ppTarget = pv ? new (pv) CHwHWNDRenderTarget(pDevice, &desc, fAlpha, colorSpace, uSyncInterval, id, windowLayerType)
                           : nullptr;
        }

        if (!*ppTarget)
        {
            hr = E_OUTOFMEMORY;
            DoStackCapture(hr, 109);
            goto Failed;
        }
        (*ppTarget)->AddRef();
        hr = (*ppTarget)->Init(guidKey, hwnd, pDisplay, dwFlags);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 115);
            goto Failed;
        }
    }
    goto Done;

Failed:
    if (*ppTarget)
    {
        (*ppTarget)->Release();
        *ppTarget = nullptr;
    }

Done:
    if (pDevice)
        pDevice->Release();
    CD3DDeviceManager::Release();
    return hr;
}

// 0x7FF4E0FC590 CHwDisplayRenderTarget::Init
HRESULT CHwDisplayRenderTarget::Init(const GUID &guidKey, HWND hwnd, const CDisplay *pDisplay, DWORD dwFlags)
{
    UNREFERENCED_PARAMETER(guidKey);
    UNREFERENCED_PARAMETER(pDisplay);
    m_hwnd = hwnd;
    m_dwFlags = dwFlags;
    return S_OK;
}

// 0x7FF4E0B44CC (folded no-op)
void CHwDisplayRenderTarget::UpdatePresentProperties(DWORD transparencyFlags, BYTE constantAlpha, COLORREF colorKey)
{
    UNREFERENCED_PARAMETER(transparencyFlags);
    UNREFERENCED_PARAMETER(constantAlpha);
    UNREFERENCED_PARAMETER(colorKey);
}

// 0x7FF4E0B5C58 CHwDisplayRenderTarget::GetPixelFormat
HRESULT CHwDisplayRenderTarget::GetPixelFormat(DXGI_FORMAT *pFormat)
{
    *pFormat = m_desc.BufferDesc.Format;
    return S_OK;
}

// 0x7FF4E0BBFBC CHwDisplayRenderTarget::HasPremultipliedAlpha
BOOL CHwDisplayRenderTarget::HasPremultipliedAlpha()
{
    return m_fAlpha;
}

// 0x7FF4E0BA9D0 CHwDisplayRenderTarget::GetColorSpace
ColorSpace CHwDisplayRenderTarget::GetColorSpace()
{
    return m_colorSpace;
}

// 0x7FF4E0BBFA8 CHwDisplayRenderTarget::IsValid
bool CHwDisplayRenderTarget::IsValid() const
{
    return m_pSwapChain->IsValid();
}

// 0x7FF4E15FCD0 CHwTextureRenderTarget::ReadTexture (folded)
// 0x7FF4E1742E0 [thunk] CHwDisplayRenderTarget::ReadTexture`adjustor{1392}'
HRESULT CHwDisplayRenderTarget::ReadTexture()
{
    return m_pD3DDevice->ReadTexture(m_pD3DTargetSurface->GetTextureNoRef());
}

// 0x7FF4E0C10D4 CHwDisplayRenderTarget::Clear
HRESULT CHwDisplayRenderTarget::Clear(const D3DCOLORVALUE *pColor, const CAliasedClip *pClip)
{
    if (!m_fEnabled)
        return S_OK;
    HRESULT hr = CHwSurfaceRenderTarget::Clear(pColor, pClip);
    if (FAILED(hr))
        DoStackCapture(hr, 277);
    return hr;
}

// 0x7FF4E0EBC9C CHwDisplayRenderTarget::Begin3D
HRESULT CHwDisplayRenderTarget::Begin3D(const MilRectF &rcBounds, bool fUseZBuffer, float rZ)
{
    if (!m_fEnabled)
        return S_OK;
    return CHwSurfaceRenderTarget::Begin3D(rcBounds, fUseZBuffer, rZ);
}

// 0x7FF4E0EBDE0 CHwDisplayRenderTarget::End3D
HRESULT CHwDisplayRenderTarget::End3D()
{
    if (!m_fEnabled)
        return S_OK;
    return CHwSurfaceRenderTarget::End3D();
}

// 0x7FF4E17421C CHwDisplayRenderTarget::DrawBitmap
HRESULT CHwDisplayRenderTarget::DrawBitmap(CContextState *pContextState, IMILBitmapSource *pBitmap, IMILEffectList *pEffects)
{
    if (!m_fEnabled)
        return S_OK;
    HRESULT hr = CHwSurfaceRenderTarget::DrawBitmap(pContextState, pBitmap, pEffects);
    if (FAILED(hr))
        DoStackCapture(hr, 1192);
    return hr;
}

// 0x7FF4E0EA520 CHwDisplayRenderTarget::DrawMesh3D
HRESULT CHwDisplayRenderTarget::DrawMesh3D(CContextState *pContextState, BrushContext *pBrushContext, CMILMesh3D *pMesh,
                                           CBrushRealizer *pBrush, IMILEffectList *pEffects)
{
    if (!m_fEnabled)
        return S_OK;
    HRESULT hr = CHwSurfaceRenderTarget::DrawMesh3D(pContextState, pBrushContext, pMesh, pBrush, pEffects);
    if (FAILED(hr))
        DoStackCapture(hr, 1227);
    return hr;
}

// 0x7FF4E0BC2E0 CHwDisplayRenderTarget::DrawPath
HRESULT CHwDisplayRenderTarget::DrawPath(CContextState *pContextState, BrushContext *pBrushContext, CShapeBase *pShape,
                                         CBrushRealizer *pStroke, CBrushRealizer *pFill)
{
    if (!m_fEnabled)
        return S_OK;
    HRESULT hr = CHwSurfaceRenderTarget::DrawPath(pContextState, pBrushContext, pShape, pStroke, pFill);
    if (FAILED(hr))
        DoStackCapture(hr, 1262);
    return hr;
}

// 0x7FF4E174254 CHwDisplayRenderTarget::DrawInfinitePath
HRESULT CHwDisplayRenderTarget::DrawInfinitePath(CContextState *pContextState, BrushContext *pBrushContext,
                                                 CBrushRealizer *pFill)
{
    if (!m_fEnabled)
        return S_OK;
    HRESULT hr = CHwSurfaceRenderTarget::DrawInfinitePath(pContextState, pBrushContext, pFill);
    if (FAILED(hr))
        DoStackCapture(hr, 1293);
    return hr;
}

// 0x7FF4E0CB210 CHwDisplayRenderTarget::BlurShapes
HRESULT CHwDisplayRenderTarget::BlurShapes(CContextState *pContextState, CShapeBase *pShape1, CShapeBase *pShape2,
                                           CShapeBase *pShape3, CShapeBase *pShape4,
                                           const CCapturedGlassColorizationParameters *pColorization)
{
    if (!m_fEnabled)
        return S_OK;
    HRESULT hr = CHwSurfaceRenderTarget::BlurShapes(pContextState, pShape1, pShape2, pShape3, pShape4, pColorization);
    if (FAILED(hr))
        DoStackCapture(hr, 1323);
    return hr;
}

// 0x7FF4E0D65F8 CHwDisplayRenderTarget::DrawGlyphs
HRESULT CHwDisplayRenderTarget::DrawGlyphs(DrawGlyphsParameters &parameters)
{
    if (!m_fEnabled)
        return S_OK;
    HRESULT hr = CHwSurfaceRenderTarget::DrawGlyphs(parameters);
    if (FAILED(hr))
        DoStackCapture(hr, 1350);
    return hr;
}

// 0x7FF4E17428C CHwDisplayRenderTarget::DrawVideo
HRESULT CHwDisplayRenderTarget::DrawVideo(CContextState *pContextState, IAVSurfaceRenderer *pRenderer,
                                          IMILBitmapSource *pBitmap, IMILEffectList *pEffects)
{
    if (!m_fEnabled)
        return S_OK;
    HRESULT hr = CHwSurfaceRenderTarget::DrawVideo(pContextState, pRenderer, pBitmap, pEffects);
    if (FAILED(hr))
        DoStackCapture(hr, 1384);
    return hr;
}

// 0x7FF4E0B3C94 CHwDisplayRenderTarget::CheckPresentationState
HRESULT CHwDisplayRenderTarget::CheckPresentationState() const
{
    CD3DDeviceLevel1 *pDevice = m_pD3DDevice;
    pDevice->Enter();
    HRESULT hr = pDevice->CheckDeviceState(m_pSwapChain);
    if (FAILED(hr))
        DoStackCapture(hr, 611);
    pDevice->Leave();
    return hr;
}

// 0x7FF4E0C1A90 CHwDisplayRenderTarget::WaitForVBlank
// A chain with a vertical blank of its own (a remote display's, docs/CDWMOffScreenSwapChain.md) waits on that instead
// of the device's output.
HRESULT CHwDisplayRenderTarget::WaitForVBlank()
{
    HRESULT hr = MILERR_NO_HARDWARE_DEVICE;
    if (m_hrLastError >= 0 && m_pD3DDevice)
    {
        CD3DDeviceLevel1 *pDevice = m_pD3DDevice;
        pDevice->Enter();
        hr = m_pSwapChain ? m_pSwapChain->WaitForVBlank() : S_FALSE;
        if (hr == S_FALSE)
            hr = pDevice->WaitForVBlank(0);
        if (FAILED(hr))
            MilInstrumentationCheckHR(MILINSTRUMENTATION_STACKCAPTURE, s_rgWaitForVBlankIgnore,
                                      ARRAYSIZE(s_rgWaitForVBlankIgnore), hr, 1603);
        pDevice->Leave();
    }
    return hr;
}

// 0x7FF4E0C2BF4 CHwDisplayRenderTarget::Present
// Presents the invalid rectangles when there are some (the RGNDATA goes as it is), or the whole chain.
HRESULT CHwDisplayRenderTarget::Present(const RECT *prcSource, const POINT *pptOffset, bool fForce)
{
    CD3DDeviceLevel1 *pDevice = m_pD3DDevice;
    HRESULT hr = S_OK;
    pDevice->Enter();

    if (!m_fEnabled)
    {
        hr = m_hrLastError;
        if (FAILED(hr))
            DoStackCapture(hr, 372);
    }
    else
    {
        CMILSurfaceRect rcDest, rcSource;
        if (ShouldPresent(pptOffset, prcSource, nullptr, fForce, &rcDest, &rcSource))
        {
            if (!m_pSwapChain)
            {
                hr = E_FAIL;
                DoStackCapture(hr, 393);
            }
            else
            {
                const RGNDATA *pRegion = nullptr;
                if (m_desc.SwapEffect == DXGI_SWAP_EFFECT_SEQUENTIAL && m_desc.BufferCount == 1 && m_pInvalid->nCount)
                {
                    m_pInvalid->nRgnSize = 16 * m_pInvalid->nCount;
                    pRegion = reinterpret_cast<const RGNDATA *>(m_pInvalid);
                }
                UINT uFlags = m_pInvalid->nCount ? 0 : DXGI_PRESENT_DO_NOT_SEQUENCE;
                // PORT10: the frame to Desktop Duplication too, from the back buffer before the present.
                if (m_pDuplication)
                    m_pDuplication->Present(m_pD3DDevice, m_pD3DTargetSurface, m_pInvalid->rgRects, m_pInvalid->nCount);
                // The changed rectangles, for a chain that copies only those (a remote display's,
                // docs/CDWMOffScreenSwapChain.md).
                m_pSwapChain->SetDirtyRects(m_pInvalid->rgRects, m_pInvalid->nCount);
                hr = PresentInternal(&rcDest, &rcSource, pRegion, uFlags);
                if (FAILED(hr))
                    DoStackCapture(hr, 446);
            }
        }
    }

    ClearInvalidatedRects();
    if (FAILED(hr))
    {
        if (hr == MILERR_DISPLAYSTATEINVALID || hr == MILERR_NO_HARDWARE_DEVICE)
            m_hrLastError = hr;
        m_fEnabled = FALSE;
    }
    pDevice->Leave();
    return hr;
}

// 0x7FF4E0C2D00 CHwDisplayRenderTarget::PresentInternal
// Rectangles only mean something to a one-buffer sequential chain.
HRESULT CHwDisplayRenderTarget::PresentInternal(const CMILSurfaceRect *prcSource, const CMILSurfaceRect *prcDest,
                                                const RGNDATA *pDirtyRegion, UINT uFlags) const
{
    HRESULT hr;
    if (m_desc.SwapEffect == DXGI_SWAP_EFFECT_SEQUENTIAL && m_desc.BufferCount == 1)
    {
        hr = m_pD3DDevice->Present(m_pSwapChain, prcSource, prcDest, m_hwnd, pDirtyRegion, uFlags, m_uSyncInterval);
        if (FAILED(hr))
            DoStackCapture(hr, 569);
    }
    else
    {
        hr = m_pD3DDevice->Present(m_pSwapChain, nullptr, nullptr, m_hwnd, nullptr, uFlags, m_uSyncInterval);
        if (FAILED(hr))
            DoStackCapture(hr, 583);
    }
    return hr;
}

// 0x7FF4E0C2F40 CHwDisplayRenderTarget::InvalidateRect
HRESULT CHwDisplayRenderTarget::InvalidateRect(const CMILSurfaceRect *prc)
{
    if (!m_fEnabled)
        return S_OK;
    HRESULT hr = CBaseRenderTarget::InvalidateRect(prc);
    if (FAILED(hr))
        DoStackCapture(hr, 524);
    return hr;
}

// 0x7FF4E0C3420 CHwDisplayRenderTarget::ClearInvalidatedRects
void CHwDisplayRenderTarget::ClearInvalidatedRects()
{
    CBaseRenderTarget::ClearInvalidatedRects();
}

// 0x7FF4E0C35FC CHwDisplayRenderTarget::AdvanceFrame
void CHwDisplayRenderTarget::AdvanceFrame(UINT uFrame)
{
    if (m_hrLastError >= 0 && m_pD3DDevice)
    {
        CD3DDeviceLevel1 *pDevice = m_pD3DDevice;
        pDevice->Enter();
        pDevice->AdvanceFrame(uFrame);
        pDevice->Leave();
    }
}

// 0x7FF4E0F724C CHwDisplayRenderTarget::DestroyReleasedVideoMemoryResources
void CHwDisplayRenderTarget::DestroyReleasedVideoMemoryResources()
{
    m_pD3DDevice->DestroyReleasedVideoMemoryResources();
}

// 0x7FF4E1171B4 CHwDisplayRenderTarget::TryReleaseNonResidentVideoMemoryResources
void CHwDisplayRenderTarget::TryReleaseNonResidentVideoMemoryResources()
{
    m_pD3DDevice->TryReleaseNonResidentVideoMemoryResources();
}

// 0x7FF4E0FDCB0 CHwDisplayRenderTarget::ReleaseResourcesForDisplayChange
// The second call takes what the first left delayed.
void CHwDisplayRenderTarget::ReleaseResourcesForDisplayChange()
{
    delete m_pDuplication;      // PORT10: its chain is on the device too
    m_pDuplication = nullptr;
    if (m_pD3DTargetSurface)
    {
        m_pD3DTargetSurface->Release();
        m_pD3DTargetSurface = nullptr;
    }
    if (m_pSwapChain)
    {
        m_pSwapChain->Release();
        m_pSwapChain = nullptr;
    }
    m_pD3DDevice->DestroyReleasedVideoMemoryResources();
    m_pD3DDevice->DestroyReleasedVideoMemoryResources();
}

// 0x7FF4E10F308 CHwDisplayRenderTarget::GetBitmapSharedHandleInternal
// A handle a client can open for the bitmap's copy on this device; a surface is shared on first use. A bitmap with
// pixels must be directly usable as a texture of its own format.
HRESULT CHwDisplayRenderTarget::GetBitmapSharedHandleInternal(CBitmap *pBitmap, UINT uDisplay, DisplayId id,
                                                              const TMilRect<UINT, MilRectU, RectUniqueness::NotNeeded> &rc,
                                                              bool fReuse, DXGI_FORMAT *pFormat, void **phShared)
{
    CD3DDeviceLevel1 *pDevice = m_pD3DDevice;
    CHwBitmapCache *pCache = nullptr;
    CHwDeviceBitmapColorSource *pSource = nullptr;
    DXGI_FORMAT format = DXGI_FORMAT_UNKNOWN;
    HRESULT hr;
    pDevice->Enter();

    if (m_fEnabled)
    {
        if (!IsValid())
        {
            hr = MILERR_DISPLAYSTATEINVALID;
            DoStackCapture(hr, 1459);
            pDevice->Leave();
            return hr;
        }
    }
    else
    {
        hr = m_hrLastError;
        if (FAILED(hr))
        {
            DoStackCapture(hr, 1450);
            pDevice->Leave();
            return hr;
        }
    }

    hr = CHwBitmapCache::GetCache(pDevice, pBitmap, nullptr, true, &pCache);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 1473);
    }
    else
    {
        void *hShared = pCache->GetSharedHandle(uDisplay, id, rc, &format);
        if (hShared)
        {
            *phShared = hShared;
            *pFormat = format;
        }
        else
        {
            DXGI_FORMAT fmtTarget;
            hr = GetPixelFormat(&fmtTarget);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 1491);
                goto Done;
            }

            hShared = *phShared;
            CBitmap::SourceStateEnum state = pBitmap->SourceState();
            if (state != CBitmap::SourceState_Valid)
            {
                if (hShared || !fReuse)
                {
                    format = *pFormat;
                }
                else
                {
                    hr = pDevice->GetSupportedTextureFormat(*pFormat, fmtTarget, false, true, &format);
                    if (FAILED(hr))
                    {
                        DoStackCapture(hr, 1541);
                        goto Done;
                    }
                }
            }
            else
            {
                DXGI_FORMAT fmtBitmap;
                hr = static_cast<IDWMPixelFormat *>(pBitmap)->GetPixelFormat(&fmtBitmap);
                if (FAILED(hr))
                {
                    DoStackCapture(hr, 1511);
                    goto Done;
                }
                format = fmtBitmap;
                DXGI_FORMAT fmtSupported;
                hr = pDevice->GetSupportedTextureFormat(fmtBitmap, fmtTarget, false, true, &fmtSupported);
                if (FAILED(hr))
                {
                    DoStackCapture(hr, 1517);
                    goto Done;
                }
                if (fmtBitmap != fmtSupported)
                {
                    hr = E_INVALIDARG;
                    DoStackCapture(hr, 1526);
                    goto Done;
                }
            }

            hr = pCache->CreateSharedColorSource(format, uDisplay, id, rc, pSource, &hShared);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 1554);
                goto Done;
            }
            if (state == CBitmap::SourceState_DeviceBitmaps)
            {
                hr = static_cast<CBitmapOfDeviceBitmaps *>(pBitmap)->SetDeviceBitmapColorSource(uDisplay, id, hShared, pSource);
                if (FAILED(hr))
                {
                    DoStackCapture(hr, 1565);
                    goto Done;
                }
            }
            *phShared = hShared;
            *pFormat = format;
        }
    }

Done:
    if (pSource)
        pSource->Release();
    if (pCache)
        pCache->Release();
    pDevice->Leave();
    return hr;
}

// 0x7FF4E116524 CHwDisplayRenderTarget::KeepOnlyFullValidRealizations
bool CHwDisplayRenderTarget::KeepOnlyFullValidRealizations(CBitmap *pBitmap)
{
    CD3DDeviceLevel1 *pDevice = m_pD3DDevice;
    bool fResult = false;
    pDevice->Enter();
    {
        CD3DUseContextGuard guard(*m_pD3DDevice);
        UINT uIndex = GetRealizationCacheIndex();
        IMILCacheableResource *pResource = nullptr;
        if (SUCCEEDED(pBitmap->GetResource(uIndex, &pResource)) && pResource)
        {
            fResult = static_cast<CHwBitmapCache *>(pResource)->KeepOnlyFullValidRealizations();
            pResource->Release();
        }
    }
    pDevice->Leave();
    return fResult;
}

// ---- CHwHWNDRenderTarget -------------------------------------------------------------------------------------------

// 0x7FF4E174300 CHwHWNDRenderTarget::CHwHWNDRenderTarget
CHwHWNDRenderTarget::CHwHWNDRenderTarget(CD3DDeviceLevel1 *pDevice, const DXGI_SWAP_CHAIN_DESC *pDesc, bool fAlpha,
                                         ColorSpace colorSpace, UINT uSyncInterval, DisplayId id,
                                         MilWindowLayerType::Enum windowLayerType)
    : CHwDisplayRenderTarget(pDevice, pDesc, fAlpha, colorSpace, uSyncInterval, id), m_windowLayerType(windowLayerType)
{
}

// 0x7FF4E174374 CHwHWNDRenderTarget::Init
HRESULT CHwHWNDRenderTarget::Init(const GUID &guidKey, HWND hwnd, const CDisplay *pDisplay, DWORD dwFlags)
{
    HRESULT hr = CHwDisplayRenderTarget::Init(guidKey, hwnd, pDisplay, dwFlags);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 91);
        return hr;
    }
    hr = UpdateFlippingChain(0, 0);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 97);
        return hr;
    }
    hr = CBaseRenderTarget::Init();
    if (FAILED(hr))
        DoStackCapture(hr, 100);
    return hr;
}

// 0x7FF4E1743E0 CHwHWNDRenderTarget::Resize
HRESULT CHwHWNDRenderTarget::Resize(UINT uWidth, UINT uHeight)
{
    CD3DDeviceLevel1 *pDevice = m_pD3DDevice;
    pDevice->Enter();
    HRESULT hr = UpdateFlippingChain(uWidth, uHeight);
    if (FAILED(hr))
        DoStackCapture(hr, 213);
    pDevice->Leave();
    return hr;
}

// 0x7FF4E174458 CHwHWNDRenderTarget::UpdateFlippingChain
// A new chain of the size; none (the target disabled) for an empty one.
HRESULT CHwHWNDRenderTarget::UpdateFlippingChain(UINT uWidth, UINT uHeight)
{
    HRESULT hr = S_OK;
    if (m_pD3DTargetSurface)
    {
        m_pD3DTargetSurface->Release();
        m_pD3DTargetSurface = nullptr;
    }
    if (m_pSwapChain)
    {
        m_pSwapChain->Release();
        m_pSwapChain = nullptr;
    }
    if (!uWidth || !uHeight)
    {
        m_fEnabled = FALSE;
        return hr;
    }

    m_desc.BufferDesc.Height = uHeight;
    m_desc.BufferDesc.Width = uWidth;
    hr = m_pD3DDevice->CreateSwapChain(&m_desc, nullptr, &m_pSwapChain);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 274);
    }
    else
    {
        m_rcSurface.left = 0;
        m_rcSurface.top = 0;
        m_rcSurface.right = uWidth;
        m_rcSurface.bottom = uHeight;
        m_uWidth = uWidth;
        m_uHeight = uHeight;
        hr = m_pSwapChain->GetFrontBuffer(&m_pD3DTargetSurface);
        if (FAILED(hr))
            DoStackCapture(hr, 288);
        else
            ClearInvalidatedRects();
    }

    if (SUCCEEDED(hr))
    {
        m_fEnabled = TRUE;
    }
    else
    {
        if (hr == MILERR_DISPLAYSTATEINVALID || hr == MILERR_NO_HARDWARE_DEVICE)
            m_hrLastError = hr;
        m_fEnabled = FALSE;
    }
    return hr;
}

// ---- CHwFullScreenRenderTarget -------------------------------------------------------------------------------------

// (inlined in CHwDisplayRenderTarget::Create)
CHwFullScreenRenderTarget::CHwFullScreenRenderTarget(CD3DDeviceLevel1 *pDevice, const DXGI_SWAP_CHAIN_DESC *pDesc,
                                                     bool fAlpha, ColorSpace colorSpace, UINT uSyncInterval, DisplayId id)
    : CHwDisplayRenderTarget(pDevice, pDesc, fAlpha, colorSpace, uSyncInterval, id), m_fPrimary(false)
{
}

// 0x7FF4E0FC678 CHwFullScreenRenderTarget::Init
HRESULT CHwFullScreenRenderTarget::Init(const GUID &guidKey, HWND hwnd, const CDisplay *pDisplay, DWORD dwFlags)
{
    m_fPrimary = (pDisplay->GetStateFlags() & DISPLAY_DEVICE_PRIMARY_DEVICE) != 0;
    HRESULT hr = CHwDisplayRenderTarget::Init(guidKey, hwnd, pDisplay, dwFlags);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 43);
        return hr;
    }

    CD3DDeviceLevel1 *pDevice = m_pD3DDevice;
    pDevice->Enter();
    hr = m_pD3DDevice->CreateSwapChain(&m_desc, pDisplay, &m_pSwapChain);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 55);
    }
    else
    {
        hr = m_pSwapChain->GetBackBuffer(0, &m_pD3DTargetSurface);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 57);
        }
        else
        {
            m_pD3DTargetSurface->GetSurfaceSize(&m_uWidth, &m_uHeight);
            m_rcSurface.left = 0;
            m_rcSurface.top = 0;
            m_rcSurface.right = m_uWidth;
            m_rcSurface.bottom = m_uHeight;
            hr = CBaseRenderTarget::Init();
            if (FAILED(hr))
                DoStackCapture(hr, 68);
            else
                m_pDuplication = DesktopDuplication::Create(pDisplay->GetOutputNoRef());     // PORT10
        }
    }
    pDevice->Leave();
    return hr;
}

// 0x7FF4E0B3FA8 CHwFullScreenRenderTarget::GetPresentStatistics
HRESULT CHwFullScreenRenderTarget::GetPresentStatistics(DXGI_FRAME_STATISTICS *pStats)
{
    HRESULT hr = m_hrLastError;
    if (FAILED(hr))
    {
        DoStackCapture(hr, 213);
        return hr;
    }
    if (!m_fEnabled || !m_pSwapChain)
    {
        DoStackCapture(MILERR_INVALIDCALL, 216);
        return MILERR_INVALIDCALL;
    }
    hr = m_pSwapChain->GetFrameStatistics(pStats);
    if (FAILED(hr))
        DoStackCapture(hr, 219);
    return hr;
}

// 0x7FF4E0C36E4 CHwFullScreenRenderTarget::GetLastPresentCount
// A lost display or device disables the target here too.
HRESULT CHwFullScreenRenderTarget::GetLastPresentCount(UINT *pCount)
{
    HRESULT hr = m_hrLastError;
    if (FAILED(hr))
    {
        DoStackCapture(hr, 239);
    }
    else if (!m_fEnabled || !m_pSwapChain)
    {
        hr = MILERR_INVALIDCALL;
        DoStackCapture(hr, 243);
    }
    else
    {
        hr = m_pSwapChain->GetLastPresentCount(pCount);
        if (FAILED(hr))
            DoStackCapture(hr, 246);
    }

    TranslateDXGIorD3DErrorInContext(hr, (DXGIFunctionContext::Enum)0, &hr);
    if (hr == MILERR_DISPLAYSTATEINVALID || hr == MILERR_NO_HARDWARE_DEVICE)
    {
        m_fEnabled = FALSE;
        m_hrLastError = hr;
    }
    return hr;
}

// 0x7FF4E0C7318 CHwFullScreenRenderTarget::CopyFrontToBackBuffer
// After a flip the back buffer is one frame old: the rectangles not redrawn are copied from the front.
HRESULT CHwFullScreenRenderTarget::CopyFrontToBackBuffer(UINT cRects, const RECT *prgRects)
{
    CD3DSurface *pFront = nullptr;
    HRESULT hr = m_pSwapChain->GetFrontBuffer(&pFront);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 109);
    }
    else
    {
        if (g_LockAndReadCopyOfSwapChainBuffers)
            m_pD3DDevice->ReadTexture(pFront->GetTextureNoRef());
        for (UINT i = 0; i < cRects; i++)
        {
            POINT ptDest = { prgRects[i].left, prgRects[i].top };
            m_pD3DDevice->CopySurfaceRect(pFront, &prgRects[i], m_pD3DTargetSurface, &ptDest);
        }
        if (g_LockAndReadCopyOfSwapChainBuffers)
            m_pD3DDevice->ReadTexture(m_pD3DTargetSurface->GetTextureNoRef());
    }
    if (pFront)
        pFront->Release();
    return hr;
}

// 0x7FF4E110010 CHwFullScreenRenderTarget::IsPrimary
BOOL CHwFullScreenRenderTarget::IsPrimary()
{
    return m_fPrimary;
}

// Defined inline in the header:
// 0x7FF4E0EF5E8 CHwDisplayRenderTarget::AddRef
// 0x7FF4E0EF960 CHwDisplayRenderTarget::Release
