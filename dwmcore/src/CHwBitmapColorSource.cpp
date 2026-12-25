// docs/CHwBitmapColorSource.md

#include "CHwBitmapColorSource.h"
#include "CBitmapColorKey.h"
#include "CBitmapOfDeviceBitmaps.h"
#include "CD3DDeviceLevel1.h"
#include "CD3DSurface.h"
#include "CD3DVidMemOnlyTexture.h"
#include "CFormatConverter.h"
#include "CHwBitmapCache.h"
#include "CHwBrushContext.h"
#include "CHwSolidColorTextureSource.h"
#include "CMILBrushBitmap.h"
#include "CMediaControl.h"
#include "CSystemMemoryBitmap.h"
#include "Instrumentation.h"
#include "MilMath.h"
#include "PixelFormat.h"
#include "EtwEvents.h"
#include <math.h>
#include <wincodec.h>

extern "C" HRESULT WINAPI WICCreateImagingFactory_Proxy(UINT SDKVersion, IWICImagingFactory **ppFactory);

// 0x7FF4E0BB34C DoesUseMipMapping
bool DoesUseMipMapping(MilBitmapInterpolationMode::Enum interpolationMode)
{
    return interpolationMode == MilBitmapInterpolationMode::TriLinear ||
           interpolationMode == MilBitmapInterpolationMode::Anisotropic;
}

// Saturating float-to-int roundings (ComputeMinimumRealizationBounds): below -2^31 or NaN gives INT_MIN, from 2^31
// INT_MAX.
static int CeilingToIntSaturated(float x)
{
    if (!(x >= -2147483648.0f))
        return INT_MIN;
    if (x >= 2147483648.0f)
        return INT_MAX;
    return (int)ceilf(x);
}

static int FloorToIntSaturated(float x)
{
    if (!(x >= -2147483648.0f))
        return INT_MIN;
    if (x >= 2147483648.0f)
        return INT_MAX;
    return (int)floorf(x);
}

static bool IsRectEmpty(const CMilRectU &rc)
{
    return rc.right <= rc.left || rc.bottom <= rc.top;
}

// rcInner lies inside rcOuter (an empty rcInner always does).
static bool DoesContain(const CMilRectU &rcOuter, const CMilRectU &rcInner)
{
    return IsRectEmpty(rcInner) || (rcInner.left >= rcOuter.left && rcInner.top >= rcOuter.top &&
                                    rcInner.right <= rcOuter.right && rcInner.bottom <= rcOuter.bottom);
}

// The intersection (all zero when empty).
static void IntersectRect(CMilRectU &rc, const CMilRectU &rcOther)
{
    if (rcOther.left > rc.left)
        rc.left = rcOther.left;
    if (rcOther.top > rc.top)
        rc.top = rcOther.top;
    if (rcOther.right < rc.right)
        rc.right = rcOther.right;
    if (rcOther.bottom < rc.bottom)
        rc.bottom = rcOther.bottom;
    if (IsRectEmpty(rc))
    {
        rc.bottom = 0;
        rc.right = 0;
        rc.top = 0;
        rc.left = 0;
    }
}

// ---- CacheContextParameters ------------------------------------------------------------------------------------------

// 0x7FF4E0DDC94 CHwBitmapColorSource::CacheContextParameters::CacheContextParameters
// Only the colour key is constructed (CHwBitmapCache's last-used context, filled by a copy).
CHwBitmapColorSource::CacheContextParameters::CacheContextParameters(bool fUnused)
{
    UNREFERENCED_PARAMETER(fUnused);
}

// 0x7FF4E0BB3BC CHwBitmapColorSource::CacheContextParameters::CacheContextParameters
// From a bitmap brush and the context it is drawn in. Prefiltering is off while the media control asks for it.
CHwBitmapColorSource::CacheContextParameters::CacheContextParameters(
    const CD3DDeviceLevel1 *pDevice, const CContextState *pContextState, CMILBrushBitmap *pBrush,
    DXGI_FORMAT fmtTarget_, bool fTargetHasAlpha_, ColorSpace targetColorSpace_, DisplayId idTargetDisplay_)
{
    UNREFERENCED_PARAMETER(pDevice);
    const BYTE *pbRenderOptions = *reinterpret_cast<const BYTE *const *>(
        reinterpret_cast<const BYTE *>(pContextState) + 0x160);     // CContextState (layer 9): CHwBrushContext.h

    this->pBrush = pBrush;
    fPrefilterEnable = pbRenderOptions[0x58] != 0;
    interpolationMode = *reinterpret_cast<const MilBitmapInterpolationMode::Enum *>(pbRenderOptions + 0x54);
    fmtTarget = fmtTarget_;
    fTargetHasAlpha = fTargetHasAlpha_;
    targetColorSpace = targetColorSpace_;
    idTargetDisplay = idTargetDisplay_;
    sourceModifications = pBrush->m_sourceModifications;
    uBrushUniqueness = pBrush->m_uniqueness;
    wrapMode = pBrush->m_wrapMode;
    if (pBrush->m_sourceModifications & MilSourceModification::ColorKey)
    {
        memcpy(&colorKey, &pBrush->m_colorKey, sizeof(colorKey));
        fColorKey = true;
    }
    else
    {
        fColorKey = false;
    }
    if (fPrefilterEnable && g_pMediaControl && g_pMediaControl->GetDataPtr()->fDisablePrefiltering)
        fPrefilterEnable = false;
}

// 0x7FF4E156FEC CHwBitmapColorSource::CacheContextParameters::CacheContextParameters
// Without a brush (the alpha-mask effect). Every caller asks for linear sampling and Extend, which the binary relies
// on (it stores 1 and 0).
CHwBitmapColorSource::CacheContextParameters::CacheContextParameters(
    MilBitmapInterpolationMode::Enum interpolationMode_, bool fPrefilterEnable_, DXGI_FORMAT fmtTarget_,
    bool fTargetHasAlpha_, ColorSpace targetColorSpace_, DisplayId idTargetDisplay_, MilBitmapWrapMode::Enum wrapMode_)
{
    fTargetHasAlpha = fTargetHasAlpha_;
    pBrush = nullptr;
    targetColorSpace = targetColorSpace_;
    interpolationMode = interpolationMode_;
    fPrefilterEnable = fPrefilterEnable_;
    fmtTarget = fmtTarget_;
    idTargetDisplay = idTargetDisplay_;
    sourceModifications = MilSourceModification::None;
    uBrushUniqueness = 0;
    wrapMode = wrapMode_;
    fColorKey = false;
}

// ---- Creation --------------------------------------------------------------------------------------------------------

// 0x7FF4E0DDA1C CHwBitmapColorSource::CHwBitmapColorSource
CHwBitmapColorSource::CHwBitmapColorSource(CD3DDeviceLevel1 *pDevice, CBitmap *pBitmap,
                                           const D3D10_TEXTURE2D_DESC &desc, bool fPremultiplied,
                                           ColorSpace colorSpace, UINT cbTextureSize, DisplayId idDisplay)
    : CHwTexturedColorSource(pDevice)
{
    m_idAssociatedDisplay = idDisplay;
    m_pBitmap = pBitmap;
    memcpy(&m_desc, &desc, sizeof(m_desc));
    m_cbTextureSize = cbTextureSize;
    m_pSysMemCopy = nullptr;
    m_pVidMemOnlyTexture = nullptr;
    m_colorSpace = colorSpace;
    m_fPremultiplied = fPremultiplied;
    m_pBitmapSource = nullptr;
    m_uCachedUniquenessToken = 0;
    m_rcCachedRealizationBounds.SetEmpty();
    m_rcRequiredRealizationBounds.SetEmpty();
    m_pNextReusable = nullptr;
    m_fColorKey = false;
}

// 0x7FF4E0DE3A4 CHwBitmapColorSource::~CHwBitmapColorSource
CHwBitmapColorSource::~CHwBitmapColorSource()
{
    if (m_pVidMemOnlyTexture)
        m_pVidMemOnlyTexture->Release();
    if (m_pNextReusable)
        m_pNextReusable->Release();
    if (m_pSysMemCopy)
        m_pSysMemCopy->Release();
}

// 0x7FF4E0E1330 CHwBitmapColorSource::GetD3DSDRequired
// A shader-resource texture of the realization's size and format. The size output is not written.
void CHwBitmapColorSource::GetD3DSDRequired(const CD3DDeviceLevel1 *pDevice, const CacheParameters &oCacheParams,
                                            D3D10_TEXTURE2D_DESC *pDesc, UINT *pcbSize)
{
    UNREFERENCED_PARAMETER(pDevice);
    UNREFERENCED_PARAMETER(pcbSize);
    pDesc->BindFlags = D3D10_BIND_SHADER_RESOURCE;
    pDesc->Width = oCacheParams.sizeLayout.dlU.uLength;
    pDesc->MipLevels = 1;
    pDesc->Height = oCacheParams.sizeLayout.dlV.uLength;
    pDesc->ArraySize = 1;
    pDesc->Format = oCacheParams.fmtTexture;
    pDesc->SampleDesc.Count = 1;
    pDesc->SampleDesc.Quality = 0;
    pDesc->Usage = D3D10_USAGE_DEFAULT;
    pDesc->CPUAccessFlags = 0;
    pDesc->MiscFlags = 0;
}

// 0x7FF4E0E15B4 CHwBitmapColorSource::Create
// fCreateAsRenderTarget: the texture can be a copy target of other realizations (CheckAndSetReusableSource).
HRESULT CHwBitmapColorSource::Create(CD3DDeviceLevel1 *pDevice, CBitmap *pBitmap, const CacheParameters &oCacheParams,
                                     bool fCreateAsRenderTarget, CHwBitmapColorSource **ppSource)
{
    HRESULT hr = S_OK;
    D3D10_TEXTURE2D_DESC desc;
    UINT cbSize;
    GetD3DSDRequired(pDevice, oCacheParams, &desc, &cbSize);
    if (fCreateAsRenderTarget)
        desc.BindFlags |= D3D10_BIND_RENDER_TARGET;

    *ppSource = HeapNew<CHwBitmapColorSource>(pDevice, pBitmap, desc, oCacheParams.fPremultiplied,
                                              oCacheParams.colorSpace, cbSize, oCacheParams.sizeLayout.idDisplay);
    if (*ppSource)
    {
        (*ppSource)->AddRef();
    }
    else
    {
        hr = E_OUTOFMEMORY;
        DoStackCapture(hr, 1711);
    }
    return hr;
}

// 0x7FF4E0E1378 CHwBitmapColorSource::CreateTexture
HRESULT CHwBitmapColorSource::CreateTexture(void **phSharedHandle)
{
    HRESULT hr = CD3DVidMemOnlyTexture::Create(&m_desc, phSharedHandle == nullptr, m_pDevice, &m_pVidMemOnlyTexture,
                                               phSharedHandle);
    if (FAILED(hr))
        DoStackCapture(hr, 2656);
    return hr;
}

// ---- Deriving a source for a brush -----------------------------------------------------------------------------------

// 0x7FF4E0BF820 CHwBitmapColorSource::DeriveFromBrushAndContext
// The bitmap cache's device-bitmap or last-used source when it still serves, else a source from the realization
// parameters. Device bitmaps are never mip-mapped.
HRESULT CHwBitmapColorSource::DeriveFromBrushAndContext(CD3DDeviceLevel1 *pDevice, CMILBrushBitmap *pBrush,
                                                        const CHwBrushContext &context,
                                                        CHwTexturedColorSource **ppSource)
{
    HRESULT hr;
    CBitmap *pCBitmap = nullptr;
    CHwBitmapCache *pCache = nullptr;
    CHwBitmapColorSource *pSource = nullptr;
    CHwBitmapColorSource *pReusableList = nullptr;

    CMultiOutSpaceMatrix<CoordinateSpace::RealizationSampling> matBitmapToSample;
    BitmapToXSpaceTransform matBitmapToXSpace;
    CDelayComputedBounds<CoordinateSpace::RealizationSampling> rcRealizationBounds;
    context.GetRealizationBoundsAndTransforms(pBrush, matBitmapToSample, matBitmapToXSpace, rcRealizationBounds);

    CacheContextParameters oContextCacheParameters(pDevice, context.GetContextState(), pBrush, context.GetFormat(),
                                                   context.GetRenderTargetHasAlpha(), context.GetColorSpace(),
                                                   context.GetDisplayId());

    IMILBitmapSource *pBitmap = pBrush->m_pBitmap;
    if (!pBitmap)
    {
        hr = E_INVALIDARG;
        DoStackCapture(hr, 237);
        return hr;
    }

    hr = CHwBitmapCache::RetrieveFromBitmapSource(pBitmap, pDevice, &pCBitmap, &pCache);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 246);
    }
    else
    {
        if (pCBitmap && pCBitmap->SourceState() == CBitmap::SourceState_DeviceBitmaps &&
            DoesUseMipMapping(oContextCacheParameters.interpolationMode))
            oContextCacheParameters.interpolationMode = MilBitmapInterpolationMode::Linear;

        if (pCache)
        {
            pCache->TryForDeviceBitmapOrLastUsedBitmapColorSource(oContextCacheParameters, rcRealizationBounds, pBrush,
                                                                  pSource, pReusableList);
            if (pSource)
            {
                pSource->m_sourceModifications = oContextCacheParameters.sourceModifications;
                pSource->SetFilterMode(oContextCacheParameters.interpolationMode, context.GetSuperSampleStep());
                pSource->CheckAndSetReusableSources(pReusableList);
                hr = pSource->CalcTextureTransform(&matBitmapToXSpace);
                if (FAILED(hr))
                {
                    DoStackCapture(hr, 333);
                }
                else
                {
                    *ppSource = pSource;
                    pSource = nullptr;
                }
                goto Cleanup;
            }
        }
    }

    hr = DeriveFromBitmapAndContext(pDevice, pBitmap, pCBitmap, pCache, rcRealizationBounds, &matBitmapToSample,
                                    &matBitmapToXSpace, context.GetPrefilterThreshold(), context.GetCanFallback(),
                                    context.GetSuperSampleStep(), static_cast<IMILResourceCache *>(pBrush),
                                    oContextCacheParameters, ppSource);
    if (FAILED(hr))
        DoStackCapture(hr, 313);

Cleanup:
    if (pCache)
        pCache->Release();
    if (pReusableList)
        pReusableList->Release();
    if (pSource)
        pSource->Release();
    return hr;
}

// 0x7FF4E0C4828 CHwBitmapColorSource::DeriveFromBitmapAndContext
// A device bitmap with no content for the display draws as transparent (opaque black without alpha) through a solid
// colour texture. Otherwise the realization parameters choose (or make) a source in the bitmap's cache.
HRESULT CHwBitmapColorSource::DeriveFromBitmapAndContext(
    CD3DDeviceLevel1 *pDevice, IMILBitmapSource *pBitmap, CBitmap *pCBitmap, CHwBitmapCache *pCache,
    const CDelayComputedBounds<CoordinateSpace::RealizationSampling> &rcRealizationBounds,
    const CMultiOutSpaceMatrix<CoordinateSpace::RealizationSampling> *pmatBitmapToSampleSpace,
    const BitmapToXSpaceTransform *pmatBitmapToXSpace, float flPrefilterThreshold, int fCanFallback,
    const D2DVector2 *pvecSuperSampleStep, IMILResourceCache *pResourceCache,
    CacheContextParameters &oContextCacheParameters, CHwTexturedColorSource **ppSource)
{
    HRESULT hr = S_OK;
    UINT line;
    CHwBitmapColorSource *pSource = nullptr;
    CHwBitmapColorSource *pReusableList = nullptr;
    DisplayId idDisplay = DisplayId::None;

    // The realization parameters (the binary leaves the address modes of the non-Extend wrap modes uninitialized).
    RealizationParameters oRealizationParams;
    memset(&oRealizationParams, 0, sizeof(oRealizationParams));

    *ppSource = nullptr;
    if (pCache)
        pCache->AddRef();
    else
        hr = CHwBitmapCache::RetrieveFromBitmapSource(pBitmap, pDevice, &pCBitmap, &pCache);

    if (pCBitmap && pCBitmap->SourceState() == CBitmap::SourceState_DeviceBitmaps)
    {
        CBitmapOfDeviceBitmaps *pDeviceBitmap = static_cast<CBitmapOfDeviceBitmaps *>(pCBitmap);
        CBitmapOfDeviceBitmaps::ValidContentState state =
            pDeviceBitmap->GetValidContentStateForTargetedDisplay(oContextCacheParameters.idTargetDisplay);
        if (state == CBitmapOfDeviceBitmaps::ValidContentForDisplay)
        {
            idDisplay = oContextCacheParameters.idTargetDisplay;
        }
        else if (state == CBitmapOfDeviceBitmaps::NoValidContent)
        {
            DXGI_FORMAT format;
            hr = static_cast<IDWMPixelFormat *>(pDeviceBitmap)->GetPixelFormat(&format);
            if (FAILED(hr))
            {
                line = 447;
                goto Error;
            }
            D3DCOLORVALUE color;
            color.r = 0.0f;
            color.g = 0.0f;
            color.b = 0.0f;
            color.a = HasAlphaChannel(format) ? 0.0f : 1.0f;
            CHwSolidColorTextureSource *pSolid = nullptr;
            hr = pDevice->m_solidColorTextureSourcePool.RetrieveTexture(color, &pSolid);
            if (FAILED(hr))
            {
                line = 468;
                goto Error;
            }
            pSolid->m_sourceModifications = oContextCacheParameters.sourceModifications;
            *ppSource = pSolid;
        }
    }

    if (*ppSource)
        goto Cleanup;

    hr = ComputeRealizationParameters(pDevice, pBitmap, rcRealizationBounds, pmatBitmapToSampleSpace,
                                      oContextCacheParameters.fmtTarget, oContextCacheParameters.wrapMode,
                                      oContextCacheParameters.interpolationMode,
                                      oContextCacheParameters.fPrefilterEnable, flPrefilterThreshold,
                                      oContextCacheParameters.fColorKey ? &oContextCacheParameters.colorKey : nullptr,
                                      fCanFallback, oRealizationParams);
    if (FAILED(hr))
    {
        line = 497;
        goto Error;
    }

    oRealizationParams.sizeLayout.idDisplay = idDisplay;
    hr = CHwBitmapCache::GetBitmapColorSource(pDevice, pBitmap, pCBitmap, oRealizationParams, oContextCacheParameters,
                                              pCache, pSource, pReusableList, pResourceCache);
    if (FAILED(hr))
    {
        line = 515;
        goto Error;
    }

    hr = pSource->SetBitmapAndContext(pBitmap, rcRealizationBounds, oContextCacheParameters.sourceModifications,
                                      oContextCacheParameters.fColorKey ? &oContextCacheParameters.colorKey : nullptr,
                                      pvecSuperSampleStep, pmatBitmapToXSpace, oRealizationParams, pReusableList);
    if (FAILED(hr))
    {
        line = 528;
        goto Error;
    }
    *ppSource = pSource;
    pSource = nullptr;
    goto Cleanup;

Error:
    DoStackCapture(hr, line);

Cleanup:
    if (pCache)
        pCache->Release();
    if (pReusableList)
        pReusableList->Release();
    if (pSource)
        pSource->Release();
    return hr;
}

// 0x7FF4E0C4EB4 CHwBitmapColorSource::ComputeRealizationParameters
// The texture format (a colour key forces alpha), the realization size and sub-rectangle, and the layout of each
// dimension: mip-mapped realizations are padded to powers of two; without full non-power-of-two support a wrapped or
// mirrored power-of-two-less dimension is emulated in the shader (with border texels) or rounded up.
HRESULT CHwBitmapColorSource::ComputeRealizationParameters(
    const CD3DDeviceLevel1 *pDevice, IMILBitmapSource *pBitmap,
    const CDelayComputedBounds<CoordinateSpace::RealizationSampling> &rcRealizationBounds,
    const CMultiOutSpaceMatrix<CoordinateSpace::RealizationSampling> *pmatBitmapToSampleSpace, DXGI_FORMAT fmtTarget,
    MilBitmapWrapMode::Enum wrapMode, MilBitmapInterpolationMode::Enum interpolationMode, int fPrefilterEnable,
    float flPrefilterThreshold, const CColorKey *pColorKey, int fCanFallback, RealizationParameters &oParams)
{
    HRESULT hr;
    UINT line;

    oParams.interpolationMode = interpolationMode;
    oParams.sizeLayout.uReserved0C = 0;
    oParams.wrapMode = wrapMode;
    oParams.fMinimalRealizationOnly = false;

    DXGI_FORMAT fmtBitmap;
    bool fPremultiplied;
    ColorSpace colorSpace;
    hr = DXGIFormatFromIBitmapSource(pBitmap, &fmtBitmap, &fPremultiplied, &colorSpace);
    if (FAILED(hr))
    {
        line = 1213;
        goto Error;
    }

    hr = pDevice->GetSupportedTextureFormat(fmtBitmap, fmtTarget, pColorKey != nullptr, false, &oParams.fmtTexture);
    if (FAILED(hr))
        DoStackCapture(hr, 1219);
    oParams.colorSpace = colorSpace;
    oParams.fPremultiplied = HasAlphaChannel(oParams.fmtTexture) ? fPremultiplied : false;
    if (FAILED(hr))
    {
        if (!fCanFallback)
            return hr;
        hr = E_NOTIMPL;
        line = 1240;
        goto Error;
    }

    hr = pBitmap->GetSize(&oParams.uBitmapWidth, &oParams.uBitmapHeight);
    if (FAILED(hr))
    {
        line = 1249;
        goto Error;
    }

    {
        UINT uMaxWidth = pDevice->GetCaps().m_uMaxTextureWidth;
        UINT uMaxHeight = pDevice->GetCaps().m_uMaxTextureHeight;
        hr = ComputeRealizationSize(uMaxWidth, uMaxHeight, rcRealizationBounds, pmatBitmapToSampleSpace, wrapMode,
                                    fPrefilterEnable, flPrefilterThreshold, fCanFallback, oParams);
        if (FAILED(hr))
        {
            line = 1262;
            goto Error;
        }

        CacheSizeLayoutParameters &sl = oParams.sizeLayout;
        sl.dlU.eLayout = Natural;
        sl.dlU.uLength = sl.rcSourceContained.right - sl.rcSourceContained.left;
        sl.dlV.eLayout = Natural;
        sl.dlV.uLength = sl.rcSourceContained.bottom - sl.rcSourceContained.top;
        CHwTexturedColorSource::ConvertWrapModeToTextureAddressModes(wrapMode, &sl.dlU.d3dta, &sl.dlV.d3dta);

        if (DoesUseMipMapping(oParams.interpolationMode))
        {
            if (sl.dlU.uLength & (sl.dlU.uLength - 1))
            {
                sl.dlU.uLength = RoundToPow2(sl.dlU.uLength);
                sl.dlU.eLayout = RoundedUpToPow2;
            }
            if (sl.dlV.uLength & (sl.dlV.uLength - 1))
            {
                sl.dlV.uLength = RoundToPow2(sl.dlV.uLength);
                sl.dlV.eLayout = RoundedUpToPow2;
            }
            return hr;
        }

        if (pDevice->GetCaps().m_fCap40 == 0)
            return hr;

        if (sl.dlU.uLength & (sl.dlU.uLength - 1))
        {
            if (sl.rcSourceContained.right - sl.rcSourceContained.left != sl.uWidth)
            {
                sl.dlU.d3dta = D3D10_TEXTURE_ADDRESS_CLAMP;
            }
            else
            {
                D3D10_TEXTURE_ADDRESS_MODE d3dtaSaved = sl.dlU.d3dta;
                hr = AdjustLayoutForConditionalNonPowerOfTwo(sl.dlU, uMaxWidth);
                if (FAILED(hr))
                {
                    line = 1335;
                    goto Error;
                }
                if (!fCanFallback && sl.dlU.eLayout != Natural)
                {
                    UINT uLength = RoundToPow2(sl.uWidth);
                    sl.dlU.eLayout = Natural;
                    sl.dlU.d3dta = d3dtaSaved;
                    sl.uWidth = uLength;
                    sl.dlU.uLength = uLength;
                    sl.rcSourceContained.right = uLength;
                }
            }
        }

        if (sl.dlV.uLength & (sl.dlV.uLength - 1))
        {
            if (sl.rcSourceContained.bottom - sl.rcSourceContained.top != sl.uHeight)
            {
                sl.dlV.d3dta = D3D10_TEXTURE_ADDRESS_CLAMP;
            }
            else
            {
                D3D10_TEXTURE_ADDRESS_MODE d3dtaSaved = sl.dlV.d3dta;
                hr = AdjustLayoutForConditionalNonPowerOfTwo(sl.dlV, uMaxHeight);
                if (FAILED(hr))
                {
                    line = 1377;
                    goto Error;
                }
                if (!fCanFallback && sl.dlV.eLayout != Natural)
                {
                    UINT uLength = RoundToPow2(sl.uHeight);
                    sl.dlV.eLayout = Natural;
                    sl.dlV.d3dta = d3dtaSaved;
                    sl.uHeight = uLength;
                    sl.dlV.uLength = uLength;
                    sl.rcSourceContained.bottom = uLength;
                }
            }
        }

        hr = ReconcileLayouts(oParams, uMaxWidth, uMaxHeight);
        if (SUCCEEDED(hr))
            return hr;
        line = 1397;
    }

Error:
    DoStackCapture(hr, line);
    return hr;
}

// 0x7FF4E0C5080 CHwBitmapColorSource::ComputeRealizationSize
// The texture size: the (prefiltered) bitmap, mip-mapped ones as powers of two up to the maximum. Too large a
// bitmap is limited to the part the primitive samples, or to the maximum texture size.
HRESULT CHwBitmapColorSource::ComputeRealizationSize(
    UINT uMaxWidth, UINT uMaxHeight, const CDelayComputedBounds<CoordinateSpace::RealizationSampling> &rcRealizationBounds,
    const CMultiOutSpaceMatrix<CoordinateSpace::RealizationSampling> *pmatBitmapToSampleSpace,
    MilBitmapWrapMode::Enum wrapMode, int fPrefilterEnable, float flPrefilterThreshold, int fCanFallback,
    RealizationParameters &oParams)
{
    HRESULT hr = S_OK;
    CacheSizeLayoutParameters &sl = oParams.sizeLayout;

    if (DoesUseMipMapping(oParams.interpolationMode))
    {
        if (oParams.uBitmapWidth >= uMaxWidth)
            sl.uWidth = uMaxWidth;
        else if (!fPrefilterEnable && !wrapMode)
            sl.uWidth = oParams.uBitmapWidth;
        else
            sl.uWidth = RoundToPow2(oParams.uBitmapWidth);

        if (oParams.uBitmapHeight >= uMaxHeight)
            sl.uHeight = uMaxHeight;
        else if (!fPrefilterEnable && !wrapMode)
            sl.uHeight = oParams.uBitmapHeight;
        else
            sl.uHeight = RoundToPow2(oParams.uBitmapHeight);

        oParams.fMinimalRealizationOnly = true;
    }
    else if (fPrefilterEnable)
    {
        pmatBitmapToSampleSpace->ComputePrefilteringDimensions(oParams.uBitmapWidth, oParams.uBitmapHeight,
                                                               flPrefilterThreshold, sl.uWidth, sl.uHeight);
    }
    else
    {
        sl.uWidth = oParams.uBitmapWidth;
        sl.uHeight = oParams.uBitmapHeight;
    }

    InitializeSubRectParameters(oParams);

    if (sl.uWidth > uMaxWidth || sl.uHeight > uMaxHeight)
    {
        oParams.fMinimalRealizationOnly = true;
        if (ComputeMinimumRealizationBounds(rcRealizationBounds, oParams, &sl.rcSourceContained) &&
            sl.rcSourceContained.right - sl.rcSourceContained.left <= uMaxWidth &&
            sl.rcSourceContained.bottom - sl.rcSourceContained.top <= uMaxHeight)
        {
            sl.fOnlyContainsSubRectOfSource = true;
            return hr;
        }

        if (fCanFallback && fPrefilterEnable)
        {
            hr = E_NOTIMPL;
            DoStackCapture(hr, 1111);
            return hr;
        }

        if (sl.rcSourceContained.right - sl.rcSourceContained.left > uMaxWidth)
        {
            sl.uWidth = uMaxWidth;
            sl.rcSourceContained.left = 0;
            sl.rcSourceContained.right = uMaxWidth;
        }
        else if (sl.rcSourceContained.left > 0 || sl.rcSourceContained.right < sl.uWidth)
        {
            sl.fOnlyContainsSubRectOfSource = true;
        }

        if (sl.rcSourceContained.bottom - sl.rcSourceContained.top > uMaxHeight)
        {
            sl.uHeight = uMaxHeight;
            sl.rcSourceContained.top = 0;
            sl.rcSourceContained.bottom = uMaxHeight;
        }
        else if (sl.rcSourceContained.top > 0 || sl.rcSourceContained.bottom < sl.uHeight)
        {
            sl.fOnlyContainsSubRectOfSource = true;
        }
    }
    return hr;
}

// 0x7FF4E0C5130 CHwBitmapColorSource::InitializeSubRectParameters
void CHwBitmapColorSource::InitializeSubRectParameters(RealizationParameters &oParams)
{
    oParams.sizeLayout.fOnlyContainsSubRectOfSource = false;
    oParams.sizeLayout.rcSourceContained.left = 0;
    oParams.sizeLayout.rcSourceContained.top = 0;
    oParams.sizeLayout.rcSourceContained.right = oParams.sizeLayout.uWidth;
    oParams.sizeLayout.rcSourceContained.bottom = oParams.sizeLayout.uHeight;
}

// 0x7FF4E0F4CD8 CHwBitmapColorSource::ComputeMinimumRealizationBounds
// The texels the primitive samples: its bounds in bitmap space (computed once from the X-space bounds), scaled to the
// prefiltered size in *prcMinimum and widened by the filter (1 texel, 1.5 for the filtering modes). With a wrap mode
// the bounds must lie inside the bitmap; with Extend they are clamped to it. Returns whether the bounds are known.
// PORT10: each axis by its own address mode (OpenDWM's per-axis modes, D7c); the binary's modes wrap both or neither.
bool CHwBitmapColorSource::ComputeMinimumRealizationBounds(
    const CDelayComputedBounds<CoordinateSpace::RealizationSampling> &rcBounds, const CacheParameters &oParams,
    CMilRectU *prcMinimum)
{
    // The binary passes the parameters' tail (InternalRealizationParameters: interpolation, bitmap size, wrap mode).
    const RealizationParameters &oInternal = static_cast<const RealizationParameters &>(oParams);
    CDelayComputedBounds<CoordinateSpace::RealizationSampling> &rcDelay =
        const_cast<CDelayComputedBounds<CoordinateSpace::RealizationSampling> &>(rcBounds);

    if (!rcDelay.m_fComputed)
    {
        const CBaseMatrix &m = rcDelay.m_pmatBitmapToXSpace->matBitmapSpaceToXSpace;
        MILMatrix3x2 matInverse;
        if (matInverse.SetInverse(m.m[0], m.m[1], m.m[4], m.m[5], m.m[12], m.m[13]))
        {
            matInverse.Transform2DBounds(rcDelay.m_rcXSpaceBounds, rcDelay.m_rcBounds);
            rcDelay.m_fComputed = true;
        }
    }

    bool fComputed = rcDelay.m_fComputed;
    if (!fComputed)
        return false;

    int iWidth = (int)prcMinimum->right;
    int iHeight = (int)prcMinimum->bottom;
    MilRectF rc = rcDelay.m_rcBounds;
    float left = rc.left;
    float right = rc.right;
    if ((UINT)iWidth != oInternal.uBitmapWidth)
    {
        float scale = (float)iWidth / (float)(int)oInternal.uBitmapWidth;
        left = rc.left * scale;
        right = rc.right * scale;
    }
    float top = rc.top;
    float bottom = rc.bottom;
    if ((UINT)iHeight != oInternal.uBitmapHeight)
    {
        float scale = (float)iHeight / (float)(int)oInternal.uBitmapHeight;
        top = rc.top * scale;
        bottom = rc.bottom * scale;
    }

    float margin = oInternal.interpolationMode != MilBitmapInterpolationMode::NearestNeighbor ? 1.5f : 1.0f;
    D3D10_TEXTURE_ADDRESS_MODE addressU = D3D10_TEXTURE_ADDRESS_WRAP, addressV = D3D10_TEXTURE_ADDRESS_WRAP;
    ConvertWrapModeToTextureAddressModes(oInternal.wrapMode, &addressU, &addressV);

    int iLeft = CeilingToIntSaturated(left - margin);
    int iRight = FloorToIntSaturated(margin + right);
    if (iLeft < iRight)
    {
        if (addressU != D3D10_TEXTURE_ADDRESS_CLAMP)
        {
            if (iLeft >= 0 && iRight <= iWidth)
            {
                prcMinimum->left = iLeft;
                prcMinimum->right = iRight;
            }
        }
        else
        {
            if (iLeft > 0)
                prcMinimum->left = iLeft >= iWidth ? iWidth - 1 : iLeft;
            if (iRight < iWidth)
                prcMinimum->right = iRight > 0 ? iRight : 1;
        }
    }

    int iTop = CeilingToIntSaturated(top - margin);
    int iBottom = FloorToIntSaturated(margin + bottom);
    if (iTop < iBottom)
    {
        if (addressV != D3D10_TEXTURE_ADDRESS_CLAMP)
        {
            if (iTop >= 0 && iBottom <= iHeight)
            {
                prcMinimum->top = iTop;
                prcMinimum->bottom = iBottom;
            }
        }
        else
        {
            if (iTop > 0)
                prcMinimum->top = iTop >= iHeight ? iHeight - 1 : iTop;
            if (iBottom < iHeight)
                prcMinimum->bottom = iBottom > 0 ? iBottom : 1;
        }
    }
    return fComputed;
}

// 0x7FF4E0F4C50 CHwBitmapColorSource::ComputeMinimumRealizationBounds
// The same for a whole (not prefiltered) bitmap.
bool CHwBitmapColorSource::ComputeMinimumRealizationBounds(
    IMILBitmapSource *pBitmap, const CDelayComputedBounds<CoordinateSpace::RealizationSampling> &rcBounds,
    const CacheContextParameters &oContext, CMilRectU *prcMinimum)
{
    UINT uWidth, uHeight;
    HRESULT hr = pBitmap->GetSize(&uWidth, &uHeight);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 574);
        return false;
    }

    RealizationParameters oInternal;
    oInternal.interpolationMode = oContext.interpolationMode;
    oInternal.uBitmapWidth = uWidth;
    oInternal.uBitmapHeight = uHeight;
    oInternal.wrapMode = oContext.wrapMode;
    prcMinimum->left = 0;
    prcMinimum->right = uWidth;
    prcMinimum->top = 0;
    prcMinimum->bottom = uHeight;
    return ComputeMinimumRealizationBounds(rcBounds, oInternal, prcMinimum);
}

// 0x7FF4E157040 CHwBitmapColorSource::AdjustLayoutForConditionalNonPowerOfTwo
// A wrapped or mirrored non-power-of-two dimension gets a border texel on each side and is wrapped by the shader.
HRESULT CHwBitmapColorSource::AdjustLayoutForConditionalNonPowerOfTwo(DimensionLayout &dl, UINT uMaxLength)
{
    switch (dl.d3dta)
    {
    case D3D10_TEXTURE_ADDRESS_WRAP:
        if (dl.uLength + 2 > uMaxLength)
            return E_NOTIMPL;
        dl.eLayout = EdgeWrapped;
        break;
    case D3D10_TEXTURE_ADDRESS_MIRROR:
        if (dl.uLength + 2 > uMaxLength)
            return E_NOTIMPL;
        dl.eLayout = EdgeMirrored;
        break;
    case D3D10_TEXTURE_ADDRESS_CLAMP:
        dl.eLayout = Natural;
        return S_OK;
    default:
        return S_OK;
    }
    dl.d3dta = D3D10_TEXTURE_ADDRESS_CLAMP;
    dl.uLength += 2;
    return S_OK;
}

// 0x7FF4E15709C CHwBitmapColorSource::ReconcileLayouts
// When only one dimension is shader-wrapped, the other one is too.
HRESULT CHwBitmapColorSource::ReconcileLayouts(RealizationParameters &oParams, UINT uMaxWidth, UINT uMaxHeight)
{
    HRESULT hr = S_OK;
    CacheSizeLayoutParameters &sl = oParams.sizeLayout;
    if (sl.dlU.eLayout != Natural)
    {
        if (sl.dlV.eLayout != Natural)
            return hr;
    }
    else if (sl.dlV.eLayout != Natural)
    {
        hr = AdjustLayoutForConditionalNonPowerOfTwo(sl.dlU, uMaxWidth);
        if (FAILED(hr))
            DoStackCapture(hr, 1638);
        return hr;
    }
    if (sl.dlU.eLayout != Natural)
    {
        hr = AdjustLayoutForConditionalNonPowerOfTwo(sl.dlV, uMaxHeight);
        if (FAILED(hr))
            DoStackCapture(hr, 1647);
    }
    return hr;
}

// ---- Binding a realization to a primitive ----------------------------------------------------------------------------

// 0x7FF4E0C46C0 CHwBitmapColorSource::SetBitmapAndContextCacheParameters
void CHwBitmapColorSource::SetBitmapAndContextCacheParameters(IMILBitmapSource *pBitmap,
                                                              const CacheParameters &oCacheParams)
{
    m_pBitmapSource = pBitmap;
    m_uPrefilterWidth = oCacheParams.sizeLayout.uWidth;
    m_uPrefilterHeight = oCacheParams.sizeLayout.uHeight;
    m_rcPrefilteredBitmap = oCacheParams.sizeLayout.rcSourceContained;
    m_tlU = oCacheParams.sizeLayout.dlU.eLayout;
    m_tlV = oCacheParams.sizeLayout.dlV.eLayout;
    SetWrapModes(oCacheParams.sizeLayout.dlU.d3dta, oCacheParams.sizeLayout.dlV.d3dta);
}

// 0x7FF4E0C4A60 CHwBitmapColorSource::SetBitmapAndContext
// For a minimal realization of a device bitmap the required texels are limited to what the primitive samples (device
// bitmaps of another adapter only).
HRESULT CHwBitmapColorSource::SetBitmapAndContext(
    IMILBitmapSource *pBitmap, const CDelayComputedBounds<CoordinateSpace::RealizationSampling> &rcRealizationBounds,
    TMILFlagsEnum<MilSourceModification::FlagsEnum> sourceModifications, const CColorKey *pColorKey,
    const D2DVector2 *pvecSuperSampleStep, const BitmapToXSpaceTransform *pmatBitmapToXSpace,
    const RealizationParameters &oRealizationParams, CHwBitmapColorSource *pReusableList)
{
    SetBitmapAndContextCacheParameters(pBitmap, oRealizationParams);
    m_rcRequiredRealizationBounds = m_rcPrefilteredBitmap;
    if (!oRealizationParams.fMinimalRealizationOnly && m_pBitmap &&
        m_pBitmap->SourceState() == CBitmap::SourceState_DeviceBitmaps &&
        (!pReusableList || static_cast<CBitmapOfDeviceBitmaps *>(m_pBitmap)->HasContributorFromDifferentAdapter(
                               m_pDevice->GetAdapterLuid())))
    {
        ComputeMinimumRealizationBounds(rcRealizationBounds, oRealizationParams, &m_rcRequiredRealizationBounds);
    }

    m_sourceModifications = sourceModifications;
    CheckAndSetReusableSources(pReusableList);

    bool fColorKey = pColorKey != nullptr;
    if (fColorKey != m_fColorKey || (fColorKey && !(m_colorKey == *pColorKey)))
        m_rcCachedRealizationBounds.SetEmpty();
    if (pColorKey)
    {
        memcpy(&m_colorKey, pColorKey, sizeof(m_colorKey));
        m_fColorKey = true;
    }
    else
    {
        m_fColorKey = false;
    }

    m_uBitmapWidth = oRealizationParams.uBitmapWidth;
    m_uBitmapHeight = oRealizationParams.uBitmapHeight;
    SetFilterMode(oRealizationParams.interpolationMode, pvecSuperSampleStep);
    HRESULT hr = CalcTextureTransform(pmatBitmapToXSpace);
    if (FAILED(hr))
        DoStackCapture(hr, 2347);
    return hr;
}

// 0x7FF4E0BFBE8 CHwBitmapColorSource::CalcTextureTransform
// The X-space-to-UV matrix: the inverse of (texel to texture UV over the realized sub-rectangle, bitmap to
// prefiltered texels, bitmap to X space). Shader-wrapped dimensions span the sub-rectangle without the border texels.
HRESULT CHwBitmapColorSource::CalcTextureTransform(const BitmapToXSpaceTransform *pmatBitmapToXSpace)
{
    int iWidth = (int)m_desc.Width;
    int iHeight = (int)m_desc.Height;
    if (m_tlU == EdgeWrapped || m_tlU == EdgeMirrored)
        iWidth = m_rcPrefilteredBitmap.right - m_rcPrefilteredBitmap.left;
    if (m_tlV == EdgeWrapped || m_tlV == EdgeMirrored)
        iHeight = m_rcPrefilteredBitmap.bottom - m_rcPrefilteredBitmap.top;

    MILMatrix3x2 matTextureToPrefiltered;
    matTextureToPrefiltered.m_11 = (float)iWidth;
    matTextureToPrefiltered.m_12 = 0.0f;
    matTextureToPrefiltered.m_21 = 0.0f;
    matTextureToPrefiltered.m_22 = (float)iHeight;
    matTextureToPrefiltered.m_dx = (float)(int)m_rcPrefilteredBitmap.left;
    matTextureToPrefiltered.m_dy = (float)(int)m_rcPrefilteredBitmap.top;

    const CBaseMatrix &m = pmatBitmapToXSpace->matBitmapSpaceToXSpace;
    float scaleX = (float)(int)m_uBitmapWidth / (float)(int)m_uPrefilterWidth;
    float scaleY = (float)(int)m_uBitmapHeight / (float)(int)m_uPrefilterHeight;
    MILMatrix3x2 matPrefilteredToXSpace;
    matPrefilteredToXSpace.m_11 = scaleX * m.m[0];
    matPrefilteredToXSpace.m_12 = scaleX * m.m[1];
    matPrefilteredToXSpace.m_21 = scaleY * m.m[4];
    matPrefilteredToXSpace.m_22 = scaleY * m.m[5];
    matPrefilteredToXSpace.m_dx = m.m[12];
    matPrefilteredToXSpace.m_dy = m.m[13];

    MILMatrix3x2 matTextureToXSpace;
    matTextureToXSpace.SetProduct(matTextureToPrefiltered, matPrefilteredToXSpace);
    if (!m_matXSpaceToTextureUV.SetInverse(matTextureToXSpace.m_11, matTextureToXSpace.m_12, matTextureToXSpace.m_21,
                                           matTextureToXSpace.m_22, matTextureToXSpace.m_dx, matTextureToXSpace.m_dy))
    {
        DoStackCapture(MILERR_NONINVERTIBLEMATRIX, 2056);
        return MILERR_NONINVERTIBLEMATRIX;
    }
    m_hTextureTransform = 0xFFFFFFFF;
    return S_OK;
}

// 0x7FF4E0BFED0 CHwBitmapColorSource::SendVertexMapping
// A shader-wrapped dimension waffles the texture coordinates inside the border texels (mirrored ones flip).
HRESULT CHwBitmapColorSource::SendVertexMapping(CHwVertexBuffer::Builder *pBuilder,
                                                MilVertexFormatAttribute mvfaLocation)
{
    HRESULT hr = CHwTexturedColorSource::SendVertexMapping(pBuilder, mvfaLocation);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 3950);
        return hr;
    }
    if (m_tlU != Natural && m_tlU != RoundedUpToPow2)
    {
        DWORD dwCoordIndex;
        hr = MVFAttrToCoordIndex(mvfaLocation, &dwCoordIndex);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 3975);
            return hr;
        }
        float width = (float)m_desc.Width;
        float height = (float)m_desc.Height;
        UINT mode = WaffleModeEnabled;
        if (m_tlU == EdgeMirrored)
            mode = WaffleModeEnabled | WaffleModeFlipXOnOdd;
        CMilPointAndSizeF rcSubrect;
        rcSubrect.X = 1.0f / width;
        rcSubrect.Y = 1.0f / height;
        rcSubrect.Width = (width - 2.0f) / width;
        rcSubrect.Height = (height - 2.0f) / height;
        if (m_tlV == EdgeMirrored)
            mode |= WaffleModeFlipYOnOdd;
        hr = pBuilder->SetWaffling(dwCoordIndex, &rcSubrect, (WaffleModeFlags)mode);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 4000);
            return hr;
        }
    }
    return hr;
}

// 0x7FF4E0BEFD8 CHwBitmapColorSource::SendDeviceStates
HRESULT CHwBitmapColorSource::SendDeviceStates(DWORD dwStage, DWORD dwSampler)
{
    HRESULT hr = CHwTexturedColorSource::SendDeviceStates(dwStage, dwSampler);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 3925);
        return hr;
    }
    hr = m_pDevice->SetTexture(dwSampler, m_pVidMemOnlyTexture);
    if (FAILED(hr))
        DoStackCapture(hr, 3927);
    return hr;
}

// 0x7FF4E0C7660 CHwBitmapColorSource::IsOpaque
bool CHwBitmapColorSource::IsOpaque() const
{
    if (m_sourceModifications == MilSourceModification::RemoveAlpha)
        return true;
    return !HasAlphaChannel(m_desc.Format);
}

// 0x7FF4E157100 CHwBitmapColorSource::GetPointerToValidSourceRects
// The valid texels of a realization are the required ones.
HRESULT CHwBitmapColorSource::GetPointerToValidSourceRects(CBitmap *pBitmap, DisplayId idDisplay, UINT &cRects,
                                                           const CMilRectU *&rgRects) const
{
    UNREFERENCED_PARAMETER(pBitmap);
    UNREFERENCED_PARAMETER(idDisplay);
    cRects = 1;
    rgRects = &m_rcRequiredRealizationBounds;
    return S_OK;
}

// ---- Realization ----------------------------------------------------------------------------------------------------

// 0x7FF4E0C5260 CHwBitmapColorSource::IsValid
bool CHwBitmapColorSource::IsValid() const
{
    if (m_pVidMemOnlyTexture)
        return m_pVidMemOnlyTexture->IsValid();
    return false;
}

// 0x7FF4E0C4740 CHwBitmapColorSource::IsRealizationCurrent
// The texture was filled from the bitmap's current content (CBitmaps only).
bool CHwBitmapColorSource::IsRealizationCurrent() const
{
    if (m_pBitmap)
    {
        UINT uUniqueness;
        if (FAILED(static_cast<IMILResourceCache *>(m_pBitmap)->GetUniquenessToken(&uUniqueness)) ||
            m_uCachedUniquenessToken != uUniqueness)
            return false;
    }
    return true;
}

// 0x7FF4E0C51EC CHwBitmapColorSource::IsRealizationValid
// The required texels are valid and current.
bool CHwBitmapColorSource::IsRealizationValid() const
{
    if (DoesContain(m_rcCachedRealizationBounds, m_rcRequiredRealizationBounds) && IsRealizationCurrent())
        return true;
    return false;
}

// 0x7FF4E0C5150 CHwBitmapColorSource::Realize
// Makes the texture (when there is none or it was lost) and fills the required texels. A bitmap without pixels
// (SourceState_NoPixels) is only marked as filled.
HRESULT CHwBitmapColorSource::Realize()
{
    HRESULT hr = S_OK;

    if (m_pVidMemOnlyTexture && !m_pVidMemOnlyTexture->IsValid())
    {
        if (m_pVidMemOnlyTexture)
        {
            m_pVidMemOnlyTexture->Release();
            m_pVidMemOnlyTexture = nullptr;
        }
    }

    if (m_pVidMemOnlyTexture)
    {
        if (IsRealizationValid())
            goto Done;
    }
    else
    {
        hr = CreateTexture(nullptr);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 3854);
            goto Done;
        }
        m_rcCachedRealizationBounds.SetEmpty();
    }

    if (!m_pBitmap || m_pBitmap->SourceState() != CBitmap::SourceState_NoPixels)
    {
        hr = FillTexture();
        if (FAILED(hr))
            DoStackCapture(hr, 3873);
    }
    else
    {
        m_rcCachedRealizationBounds = m_rcRequiredRealizationBounds;
        if (m_pBitmap)
            static_cast<IMILResourceCache *>(m_pBitmap)->GetUniquenessToken(&m_uCachedUniquenessToken);
    }

Done:
    ReleaseRealizationSources();
    return hr;
}

// 0x7FF4E0C51C0 CHwBitmapColorSource::ReleaseRealizationSources
// Drops the reusable list (it only serves one realization).
void CHwBitmapColorSource::ReleaseRealizationSources()
{
    CHwBitmapColorSource *pSource = m_pNextReusable;
    m_pNextReusable = nullptr;
    while (pSource)
    {
        CHwBitmapColorSource *pNext = pSource->m_pNextReusable;
        pSource->m_pNextReusable = nullptr;
        pSource->Release();
        pSource = pNext;
    }
}

// 0x7FF4E0BB460 CHwBitmapColorSource::CheckAndSetReusableSources
// Rebuilds the reusable list from pReusableList: the realizations whose texels can be copied.
void CHwBitmapColorSource::CheckAndSetReusableSources(CHwBitmapColorSource *pReusableList)
{
    CHwBitmapColorSource *pSource = pReusableList;
    if (pSource)
        pSource->AddRef();
    if (m_pNextReusable)
    {
        m_pNextReusable->Release();
        m_pNextReusable = nullptr;
    }
    while (pSource)
    {
        CHwBitmapColorSource *pNext = pSource->m_pNextReusable;
        pSource->m_pNextReusable = nullptr;
        CheckAndSetReusableSource(pSource);
        pSource->Release();
        pSource = pNext;
    }
}

// 0x7FF4E157140 CHwBitmapColorSource::CheckAndSetReusableSource
// Both textures can be copy targets, have the same prefiltered size and overlapping required texels, and the
// candidate's texels are current (or the bitmap's changes do not cover the whole bitmap).
void CHwBitmapColorSource::CheckAndSetReusableSource(CHwBitmapColorSource *pReusable)
{
    if (!pReusable->IsValid() || !(m_desc.BindFlags & D3D10_BIND_RENDER_TARGET) ||
        !(pReusable->m_desc.BindFlags & D3D10_BIND_RENDER_TARGET) ||
        !pReusable->DoPrefilterDimensionsMatch(m_uPrefilterWidth, m_uPrefilterHeight))
        return;

    const CMilRectU &rcThis = m_rcRequiredRealizationBounds;
    const CMilRectU &rcOther = pReusable->m_rcRequiredRealizationBounds;
    if (rcThis.right <= rcThis.left || rcThis.bottom <= rcThis.top || rcOther.right <= rcOther.left ||
        rcOther.bottom <= rcOther.top)
        return;
    if (!(rcThis.right > rcOther.left && rcOther.right > rcThis.left && rcThis.bottom > rcOther.top &&
          rcOther.bottom > rcThis.top))
        return;

    // A CBitmap's realization only serves when its content is older than this one's and the bitmap did not change
    // as a whole since.
    if (pReusable->m_pBitmap)
    {
        if (m_uCachedUniquenessToken == pReusable->m_uCachedUniquenessToken)
            return;
        const CMilRectU *rgDirty;
        UINT cDirty = 0;
        UINT uUniqueness;
        if (!pReusable->GetDirtyRects(&rgDirty, &cDirty, &uUniqueness))
            return;
        if (cDirty == 1 && rgDirty[0].left == 0 && rgDirty[0].top == 0 && rgDirty[0].right >= m_uBitmapWidth &&
            rgDirty[0].bottom >= m_uBitmapHeight)
            return;
    }

    pReusable->m_pNextReusable = m_pNextReusable;
    m_pNextReusable = pReusable;
    pReusable->AddRef();
}

// 0x7FF4E157120 CHwBitmapColorSource::DoPrefilterDimensionsMatch
bool CHwBitmapColorSource::DoPrefilterDimensionsMatch(UINT uWidth, UINT uHeight) const
{
    return uWidth == m_uPrefilterWidth && uHeight == m_uPrefilterHeight;
}

// 0x7FF4E15771C CHwBitmapColorSource::AddToReusableRealizationSourceList
void CHwBitmapColorSource::AddToReusableRealizationSourceList(CHwBitmapColorSource *&pList)
{
    if (m_pNextReusable)
        m_pNextReusable->Release();
    m_pNextReusable = pList;
    pList = this;
    AddRef();
}

// 0x7FF4E1166E0 CHwBitmapColorSource::ReleaseReferencesToBits
// Lets go of the reusable list and the texture (or only makes it evictable).
void CHwBitmapColorSource::ReleaseReferencesToBits(bool fReleaseTexture)
{
    if (m_pNextReusable)
    {
        m_pNextReusable->Release();
        m_pNextReusable = nullptr;
    }
    if (fReleaseTexture)
    {
        if (m_pVidMemOnlyTexture)
        {
            m_pVidMemOnlyTexture->Release();
            m_pVidMemOnlyTexture = nullptr;
        }
    }
    else
    {
        m_pVidMemOnlyTexture->SetAsNotEvictable();
    }
}

// 0x7FF4E0D6730 CHwBitmapColorSource::CheckRequiredRealizationBounds
// Whether this realization covers what the primitive samples: without a check, a full-size required area always
// does; else the minimum bounds must lie inside the required bounds, the cached bounds or the realized
// sub-rectangle (and the required bounds then become the minimum).
bool CHwBitmapColorSource::CheckRequiredRealizationBounds(
    CDelayComputedBounds<CoordinateSpace::RealizationSampling> &rcBounds,
    MilBitmapInterpolationMode::Enum interpolationMode, MilBitmapWrapMode::Enum wrapMode, RequiredBoundsCheck eCheck)
{
    if (eCheck == CheckRequired &&
        m_uPrefilterWidth == m_rcRequiredRealizationBounds.right - m_rcRequiredRealizationBounds.left &&
        m_uPrefilterHeight == m_rcRequiredRealizationBounds.bottom - m_rcRequiredRealizationBounds.top)
        return true;

    CMilRectU rcMinimum;
    rcMinimum.left = 0;
    rcMinimum.top = 0;
    rcMinimum.right = m_uPrefilterWidth;
    rcMinimum.bottom = m_uPrefilterHeight;
    RealizationParameters oInternal;
    oInternal.interpolationMode = interpolationMode;
    oInternal.uBitmapWidth = m_uBitmapWidth;
    oInternal.uBitmapHeight = m_uBitmapHeight;
    oInternal.wrapMode = wrapMode;
    if (!ComputeMinimumRealizationBounds(rcBounds, oInternal, &rcMinimum))
        return false;

    const CMilRectU *prc;
    if (eCheck == CheckRequired)
        prc = &m_rcRequiredRealizationBounds;
    else if (eCheck == CheckPossibleRealization)
        prc = &m_rcCachedRealizationBounds;
    else
        prc = &m_rcPrefilteredBitmap;

    if (!DoesContain(*prc, rcMinimum))
        return false;
    if (eCheck == CheckCachedAndUpdate)
        m_rcRequiredRealizationBounds = rcMinimum;
    return true;
}

// ---- Filling the texture ---------------------------------------------------------------------------------------------

// 0x7FF4E0C5DDC CHwBitmapColorSource::FillTexture
// The source as the texture needs it: colour-keyed, scaled to the prefiltered size (Fant), converted to the texture
// format. Only an unmodified CBitmap can be read directly (fBitmapIsSource).
HRESULT CHwBitmapColorSource::FillTexture()
{
    HRESULT hr;
    IMILBitmapSource *pSource = m_pBitmapSource;
    CBitmapColorKey *pColorKeyBitmap = nullptr;
    IMILBitmapSource *pConverted = nullptr;
    IMILBitmapScaler *pScaler = nullptr;
    IWICImagingFactory *pWICFactory = nullptr;
    IWICBitmapScaler *pWICScaler = nullptr;
    BOOL fBitmapIsSource = m_pBitmap != nullptr;
    DXGI_FORMAT fmtSource;
    bool fPremultiplied;

    if (m_fColorKey)
    {
        hr = CBitmapColorKey::Create(pSource, &m_colorKey, &pColorKeyBitmap);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 2768);
            goto Cleanup;
        }
        pSource = pColorKeyBitmap ? static_cast<IMILBitmapSource *>(pColorKeyBitmap) : nullptr;
        fBitmapIsSource = FALSE;
    }

    if (m_uBitmapWidth != m_uPrefilterWidth || m_uBitmapHeight != m_uPrefilterHeight)
    {
        hr = WICCreateImagingFactory_Proxy(WINCODEC_SDK_VERSION1, &pWICFactory);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 2798);
            goto Cleanup;
        }
        hr = pWICFactory->CreateBitmapScaler(&pWICScaler);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 2799);
            goto Cleanup;
        }
        hr = pWICScaler->QueryInterface(IID_IMILBitmapScaler, (void **)&pScaler);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 2801);
            goto Cleanup;
        }
        hr = pScaler->Initialize(pSource, m_uPrefilterWidth, m_uPrefilterHeight, WICBitmapInterpolationModeFant);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 2806);
            goto Cleanup;
        }
        pSource = pScaler;
        fBitmapIsSource = FALSE;
    }

    hr = DXGIFormatFromIBitmapSource(pSource, &fmtSource, &fPremultiplied, nullptr);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 2819);
        goto Cleanup;
    }
    if (m_desc.Format != fmtSource && !IsNoAlphaFormOf(fmtSource, m_desc.Format))
    {
        hr = CFormatConverter::HrConvertBitmapNoHalftone(m_desc.Format, fPremultiplied, pSource, &pConverted);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 2852);
            goto Cleanup;
        }
        fBitmapIsSource = FALSE;
        pSource = pConverted;
    }

    if (m_desc.Width < m_rcPrefilteredBitmap.right - m_rcPrefilteredBitmap.left ||
        m_desc.Height < m_rcPrefilteredBitmap.bottom - m_rcPrefilteredBitmap.top)
    {
        hr = MILERR_INTERNALERROR;
        DoStackCapture(hr, 2876);
    }
    else
    {
        hr = FillTextureWithTransformedSource(pSource, fBitmapIsSource);
        if (FAILED(hr))
            DoStackCapture(hr, 2880);
    }

Cleanup:
    if (pConverted)
        pConverted->Release();
    if (pScaler)
        pScaler->Release();
    if (pColorKeyBitmap)
        pColorKeyBitmap->Release();
    if (pWICFactory)
        pWICFactory->Release();
    if (pWICScaler)
        pWICScaler->Release();
    return hr;
}

// 0x7FF4E0C65A0 CHwBitmapColorSource::GetDirtyRects
// The bitmap's dirty rectangles since the realization was filled (*pUniqueness: the current content's).
bool CHwBitmapColorSource::GetDirtyRects(const CMilRectU **const prgDirtyRects, UINT *const pcDirtyRects,
                                         UINT *pUniqueness) const
{
    *pUniqueness = m_uCachedUniquenessToken;
    if (m_pBitmap)
        return m_pBitmap->GetDirtyRects(prgDirtyRects, pcDirtyRects, pUniqueness);
    return false;
}

// 0x7FF4E0C6690 CHwBitmapColorSource::ComputePrefilteredDirtyRects
// The dirty rectangles in prefiltered texels, limited to the valid texels; the empty ones are dropped.
UINT CHwBitmapColorSource::ComputePrefilteredDirtyRects(const CMilRectU *rgDirtyRects, UINT cDirtyRects,
                                                        CMilRectU *rgPrefiltered)
{
    UINT c = 0;
    for (UINT i = 0; i < cDirtyRects; i++)
    {
        CMilRectU &rc = rgPrefiltered[c];
        rc = rgDirtyRects[i];
        if (m_uBitmapWidth != m_uPrefilterWidth)
            ScaleIntervalToPrefiltered(rc.left, rc.right, m_uBitmapWidth, m_uPrefilterWidth);
        if (m_uBitmapHeight != m_uPrefilterHeight)
            ScaleIntervalToPrefiltered(rc.top, rc.bottom, m_uBitmapHeight, m_uPrefilterHeight);
        ETW_EVENT(Template_qq, EVTDESC_ETWGUID_BITMAPCOPYEVENT, rc.right - rc.left, rc.bottom - rc.top);
        IntersectRect(rc, m_rcCachedRealizationBounds);
        if (!IsRectEmpty(rc))
            c++;
    }
    return c;
}

// 0x7FF4E0C5F10 CHwBitmapColorSource::FillTextureWithTransformedSource
// Updates the required texels: the parts not yet valid plus the dirty parts of the valid ones (or everything),
// copied from reusable realizations where they can be, uploaded from the bitmap for the rest.
HRESULT CHwBitmapColorSource::FillTextureWithTransformedSource(IMILBitmapSource *pBitmap, int fBitmapIsSource)
{
    HRESULT hr = S_OK;
    IMILBitmapLock *pLock = nullptr;

    if (IsRealizationCurrent())
        ExtendBaseByAdjacentSectionsOfRect(m_rcRequiredRealizationBounds, m_rcCachedRealizationBounds,
                                           m_rcRequiredRealizationBounds);
    IntersectRect(m_rcCachedRealizationBounds, m_rcRequiredRealizationBounds);
    bool fCachedEmpty = IsRectEmpty(m_rcCachedRealizationBounds);

    const CMilRectU *rgDirty = nullptr;
    UINT cDirty = 0;
    UINT uUniqueness;
    bool fHaveDirtyRects = GetDirtyRects(&rgDirty, &cDirty, &uUniqueness);

    CMilRectU rgRects[9];
    UINT cRects;
    UINT cPrefiltered = 0;
    if (fCachedEmpty || !fHaveDirtyRects ||
        ((cPrefiltered = ComputePrefilteredDirtyRects(rgDirty, cDirty, rgRects)) != 0 &&
         DoesContain(rgRects[0], m_rcCachedRealizationBounds)))
    {
        rgRects[0] = m_rcRequiredRealizationBounds;
        cRects = 1;
    }
    else
    {
        cRects = cPrefiltered + m_rcRequiredRealizationBounds.CalculateSubtractionRectangles(
                                    m_rcCachedRealizationBounds, &rgRects[cPrefiltered], 4);
        if (cRects == 0)
            goto Done;
    }

    {
        CMilRectU rgInline0[9];
        CMilRectU rgInline1[9];
        DynArray<CMilRectU> rgBuffer0(rgInline0, ARRAYSIZE(rgInline0));
        DynArray<CMilRectU> rgBuffer1(rgInline1, ARRAYSIZE(rgInline1));
        DynArray<CMilRectU> *const rgpBuffers[2] = { &rgBuffer0, &rgBuffer1 };
        CMilRectU *pRects = rgRects;
        UINT iBuffer = 0;

        for (CHwBitmapColorSource *pReusable = m_pNextReusable; pReusable; pReusable = pReusable->m_pNextReusable)
        {
            hr = UpdateFromReusableSource(pBitmap, fBitmapIsSource, pReusable, cRects, pRects, &cRects, &pRects, 2,
                                          rgpBuffers, &iBuffer);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 3070);
                return hr;
            }
        }

        if (cRects)
        {
            hr = PrepareToPushSourceBitsToVidMem(fBitmapIsSource, pBitmap, cRects, pRects, &pLock);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 3092);
                goto Cleanup;
            }
            hr = PushTheSourceBitsToVideoMemory(cRects, pRects, pLock);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 3098);
                goto Cleanup;
            }
        }
    }

Done:
    m_uCachedUniquenessToken = uUniqueness;
    m_rcCachedRealizationBounds = m_rcRequiredRealizationBounds;

Cleanup:
    if (pLock)
        pLock->Release();
    return hr;
}

// 0x7FF4E1572DC CHwBitmapColorSource::UpdateFromReusableSource
// Copies what a reusable realization has valid (texture to texture) and leaves the rest of the rectangles (in one of
// the two buffers, alternately) for the next source or the upload.
HRESULT CHwBitmapColorSource::UpdateFromReusableSource(IMILBitmapSource *pBitmap, int fBitmapIsSource,
                                                       CHwBitmapColorSource *pReusable, UINT cRects,
                                                       CMilRectU *rgRects, UINT *pcRemaining,
                                                       CMilRectU **prgRemaining, UINT cBuffers,
                                                       DynArray<CMilRectU> *const *rgpBuffers, UINT *piBuffer)
{
    UNREFERENCED_PARAMETER(cBuffers);

    HRESULT hr;
    UINT line;
    UINT iBuffer = *piBuffer;
    CD3DSurface *pSourceSurface = nullptr;
    CD3DSurface *pDestinationSurface = nullptr;
    UINT cValid;
    const CMilRectU *rgValid;

    hr = pReusable->GetPointerToValidSourceRects(m_pBitmap, m_idAssociatedDisplay, cValid, rgValid);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 3514);
        return hr;
    }

    while (cValid != 0)
    {
        cValid--;
        DynArray<CMilRectU> *pRemaining = rgpBuffers[iBuffer];
        pRemaining->SetCount(0);
        UINT cRemaining = 0;

        for (UINT i = 0; i < cRects; i++)
        {
            CMilRectU rcCopy = rgRects[i];
            IntersectRect(rcCopy, *rgValid);
            if (IsRectEmpty(rcCopy))
            {
                hr = pRemaining->Add(rgRects[i]);
                if (FAILED(hr))
                {
                    line = 3534;
                    goto Error;
                }
                cRemaining++;
                continue;
            }

            CMilRectU *pNew;
            hr = pRemaining->AddMultiple(4, &pNew);
            if (FAILED(hr))
            {
                line = 3544;
                goto Error;
            }
            cRemaining += rgRects[i].CalculateSubtractionRectangles(rcCopy, pNew, 4);
            pRemaining->SetCount(cRemaining);

            if (!pDestinationSurface)
            {
                if (!pReusable->IsRealizationValid())
                {
                    hr = pReusable->FillTextureWithTransformedSource(pBitmap, fBitmapIsSource);
                    if (FAILED(hr))
                    {
                        line = 3568;
                        goto Error;
                    }
                }
                hr = pReusable->m_pVidMemOnlyTexture->GetD3DSurfaceLevel(0, &pSourceSurface);
                if (FAILED(hr))
                {
                    DoStackCapture(hr, 3572);
                    goto Cleanup;
                }
                hr = m_pVidMemOnlyTexture->GetD3DSurfaceLevel(0, &pDestinationSurface);
                if (FAILED(hr))
                {
                    DoStackCapture(hr, 3575);
                    goto Cleanup;
                }
            }

            RECT rcSource;
            rcSource.left = rcCopy.left - pReusable->m_rcPrefilteredBitmap.left;
            rcSource.right = rcCopy.right - pReusable->m_rcPrefilteredBitmap.left;
            rcSource.top = rcCopy.top - pReusable->m_rcPrefilteredBitmap.top;
            rcSource.bottom = rcCopy.bottom - pReusable->m_rcPrefilteredBitmap.top;
            POINT ptDestination;
            ptDestination.y = rcCopy.top - m_rcPrefilteredBitmap.top;
            ptDestination.x = rcCopy.left - m_rcPrefilteredBitmap.left;
            m_pDevice->CopySurfaceRect(pSourceSurface, &rcSource, pDestinationSurface, &ptDestination);
        }

        rgRects = pRemaining->GetDataBuffer();
        cRects = cRemaining;
        iBuffer = (iBuffer - 1) & 1;
        if (cRemaining == 0)
            break;
        rgValid++;
    }

    *pcRemaining = cRects;
    *prgRemaining = rgRects;
    *piBuffer = iBuffer;
    goto Cleanup;

Error:
    DoStackCapture(hr, line);

Cleanup:
    if (pSourceSurface)
        pSourceSurface->Release();
    if (pDestinationSurface)
        pDestinationSurface->Release();
    return hr;
}

// 0x7FF4E0C63E8 CHwBitmapColorSource::PrepareToPushSourceBitsToVidMem
// Locks the bits to upload: the CBitmap's own (fBitmapIsSource), else a system-memory copy of the changed rectangles.
// The copy is remade for every upload: its size check compares with zero (the binary's GetSize overwrites the
// bitmap's size), so it keeps the size it was first made with.
HRESULT CHwBitmapColorSource::PrepareToPushSourceBitsToVidMem(int fBitmapIsSource, IMILBitmapSource *pBitmap,
                                                              UINT cRects, CMilRectU *rgRects, IMILBitmapLock **ppLock)
{
    HRESULT hr;
    CSystemMemoryBitmap *pNewCopy = nullptr;
    IMILBitmapLock *pLock = nullptr;
    IMILBitmap *pLockable;

    *ppLock = nullptr;
    if (fBitmapIsSource)
    {
        pLockable = m_pBitmap->GetIMILBitmap();
    }
    else
    {
        UINT uWidth, uHeight;
        hr = pBitmap->GetSize(&uWidth, &uHeight);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 3229);
            goto Cleanup;
        }

        bool fReuseCopy = false;
        if (m_pSysMemCopy)
        {
            hr = m_pSysMemCopy->GetIMILBitmap()->GetSize(&uWidth, &uHeight);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 3236);
                goto Cleanup;
            }
            fReuseCopy = uWidth == 0 && uHeight == 0;
        }

        if (!fReuseCopy)
        {
            if (m_pSysMemCopy)
            {
                m_pSysMemCopy->Release();
                m_pSysMemCopy = nullptr;
            }
            DXGI_FORMAT format;
            bool fPremultiplied;
            ColorSpace colorSpace;
            hr = DXGIFormatFromIBitmapSource(pBitmap, &format, &fPremultiplied, &colorSpace);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 3255);
                goto Cleanup;
            }
            pNewCopy = HeapNew<CSystemMemoryBitmap>();
            if (!pNewCopy)
            {
                hr = E_OUTOFMEMORY;
                DoStackCapture(hr, 3261);
                goto Cleanup;
            }
            pNewCopy->AddRef();
            hr = pNewCopy->HrInit(uWidth, uHeight, format, fPremultiplied, colorSpace, FALSE);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 3270);
                goto Cleanup;
            }
            m_pSysMemCopy = pNewCopy;
            pNewCopy = nullptr;
        }

        for (UINT i = 0; i < cRects; i++)
        {
            hr = m_pSysMemCopy->UnsafeUpdateFromSource(pBitmap, rgRects[i], rgRects[i].left, rgRects[i].top);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 3285);
                goto Cleanup;
            }
        }
        pLockable = m_pSysMemCopy->GetIMILBitmap();
    }

    {
        WICRect rcLock = { 0, 0, (INT)m_uPrefilterWidth, (INT)m_uPrefilterHeight };
        hr = pLockable->Lock(&rcLock, 1, &pLock);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 3307);
            goto Cleanup;
        }
        UINT cbBuffer;
        BYTE *pbData;
        hr = pLock->GetDataPointer(&cbBuffer, &pbData);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 3313);
            goto Cleanup;
        }
        UINT cbStride;
        hr = pLock->GetStride(&cbStride);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 3316);
            goto Cleanup;
        }
        DXGI_FORMAT format;
        hr = DXGIFormatFromIBitmapLock(pLock, &format, nullptr, nullptr);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 3319);
            goto Cleanup;
        }
        *ppLock = pLock;
        pLock = nullptr;
    }

Cleanup:
    if (pNewCopy)
        pNewCopy->Release();
    if (pLock)
        pLock->Release();
    return hr;
}

// 0x7FF4E0C61B0 CHwBitmapColorSource::PushTheSourceBitsToVideoMemory
// Uploads each rectangle (in prefiltered texels) to the texture (which holds the realized sub-rectangle), and counts
// the bytes for the media control.
HRESULT CHwBitmapColorSource::PushTheSourceBitsToVideoMemory(UINT cRects, CMilRectU *rgRects, IMILBitmapLock *pLock)
{
    CD3DSurface *pSurface = nullptr;
    HRESULT hr = m_pVidMemOnlyTexture->GetD3DSurfaceLevel(0, &pSurface);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 3691);
        goto Cleanup;
    }

    for (UINT i = 0; i < cRects; i++)
    {
        const CMilRectU &rc = rgRects[i];
        RECT rcDestination;
        rcDestination.left = rc.left - m_rcPrefilteredBitmap.left;
        rcDestination.right = rc.right - m_rcPrefilteredBitmap.left;
        rcDestination.top = rc.top - m_rcPrefilteredBitmap.top;
        rcDestination.bottom = rc.bottom - m_rcPrefilteredBitmap.top;

        UINT cbBuffer;
        BYTE *pbData = nullptr;
        hr = pLock->GetDataPointer(&cbBuffer, &pbData);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 3723);
            goto Cleanup;
        }
        UINT cbStride;
        hr = pLock->GetStride(&cbStride);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 3725);
            goto Cleanup;
        }
        DXGI_FORMAT format;
        hr = DXGIFormatFromIBitmapLock(pLock, &format, nullptr, nullptr);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 3727);
            goto Cleanup;
        }
        UINT cbPixel = D3DFormatBitsPerPixel(format) / 8;
        m_pDevice->UpdateSubresource(pSurface->GetTextureNoRef(), &rcDestination,
                                     pbData + rc.left * cbPixel + cbStride * rc.top, cbStride, 1);
    }

    if (g_pMediaControl)
    {
        UINT cbPixel = D3DFormatBitsPerPixel(m_desc.Format) / 8;
        UINT cbUploaded = 0;
        for (UINT i = 0; i < cRects; i++)
            cbUploaded += cbPixel * (rgRects[i].bottom - rgRects[i].top) * (rgRects[i].right - rgRects[i].left);
        InterlockedExchangeAdd((volatile LONG *)&g_dwTextureUpdatesPerFrame, cbUploaded);
    }

Cleanup:
    if (pSurface)
        pSurface->Release();
    return hr;
}
