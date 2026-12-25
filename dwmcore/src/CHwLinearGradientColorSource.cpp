// docs/CHwLinearGradientColorSource.md

#include "CHwLinearGradientColorSource.h"
#include "CD3DDeviceLevel1.h"
#include "CD3DSurface.h"
#include "CD3DVidMemOnlyTexture.h"
#include "CMILBrushGradient.h"
#include "Instrumentation.h"

// 0x7FF4E15E838 CHwLinearGradientColorSource::Create
HRESULT CHwLinearGradientColorSource::Create(CD3DDeviceLevel1 *pDevice, CHwLinearGradientColorSource **ppSource)
{
    HRESULT hr = S_OK;
    *ppSource = HeapNew<CHwLinearGradientColorSource>(pDevice);
    if (*ppSource)
    {
        (*ppSource)->AddRef();
    }
    else
    {
        hr = E_OUTOFMEMORY;
        DoStackCapture(hr, 39);
    }
    return hr;
}

// 0x7FF4E15E8B4 CHwLinearGradientColorSource::CHwLinearGradientColorSource
CHwLinearGradientColorSource::CHwLinearGradientColorSource(CD3DDeviceLevel1 *pDevice)
    : CHwTexturedColorSource(pDevice)
{
    m_spanInfo.m_spanStart = 0.0f;
    m_spanInfo.m_spanEnd = 0.0f;
    m_spanInfo.m_gradientLength = 0.0f;
    m_spanInfo.m_texelCount = 1;
    m_pGradient = nullptr;
    m_uRealizationWidth = 0xFFFFFFFF;
    m_uRealizedWidth = 0xFFFFFFFF;
    m_fRealizationIsStale = true;
}

// 0x7FF4E15E954 CHwLinearGradientColorSource::~CHwLinearGradientColorSource
CHwLinearGradientColorSource::~CHwLinearGradientColorSource()
{
}

// 0x7FF4E15E984 CHwLinearGradientColorSource::SetBrushAndContext
// The texture size and the gradient's texel mapping for the sample space; the UV transform is the mapping from
// sample space (or from world space, when the context draws in world space) onto the texels.
HRESULT CHwLinearGradientColorSource::SetBrushAndContext(CMILBrushGradient *pGradient,
                                                         const CBaseMatrix *pmatWorldToSample,
                                                         const CContextState *pContextState)
{
    m_pGradient = pGradient;
    MilPoint2F ptStart, ptEnd, ptDirection;
    pGradient->GetEndPoints(&ptStart, &ptEnd, &ptDirection);

    CMILMatrix matTextureMapping;
    HRESULT hr = CGradientTextureGenerator::CalculateTextureSizeAndMapping(
        &ptStart, &ptEnd, &ptDirection,
        static_cast<const CMatrix<CoordinateSpace::BaseSampling, CoordinateSpace::DeviceHPC> *>(pmatWorldToSample),
        pGradient->m_wrapMode, TRUE, &m_spanInfo, &matTextureMapping);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 129);
        return hr;
    }

    m_uRealizationWidth = m_spanInfo.m_texelCount;
    CBaseMatrix matWorldToSample;
    memcpy(&matWorldToSample, pmatWorldToSample, sizeof(matWorldToSample));
    m_matWorldToTexture.SetToMultiplyResult(matWorldToSample,
                                            reinterpret_cast<const CBaseMatrix &>(matTextureMapping));

    // The context state (layer 9): the world-space flags (docs/CHwBrushContext.md).
    const BYTE *pbState = reinterpret_cast<const BYTE *>(pContextState);
    const CBaseMatrix *pSource = reinterpret_cast<const CBaseMatrix *>(&matTextureMapping);
    if (pbState[0x141] || pbState[0x140])
        pSource = &m_matWorldToTexture;
    CBaseMatrix m;
    memcpy(&m, pSource, sizeof(m));

    m_matXSpaceToTextureUV.m_12 = 0.0f;
    m_matXSpaceToTextureUV.m_22 = 0.0f;
    m_matXSpaceToTextureUV.m_11 = m.m[0];
    m_matXSpaceToTextureUV.m_21 = m.m[4];
    m_matXSpaceToTextureUV.m_dy = 0.0f;
    m_hTextureTransform = 0xFFFFFFFF;
    m_matXSpaceToTextureUV.m_dx = m.m[12];
    SetFilterAndWrapModes(MilBitmapInterpolationMode::Linear,
                          pGradient->m_wrapMode != MilGradientWrapMode::Extend ? D3D10_TEXTURE_ADDRESS_WRAP
                                                                               : D3D10_TEXTURE_ADDRESS_CLAMP,
                          D3D10_TEXTURE_ADDRESS_CLAMP, nullptr);
    m_fPremultiplied = true;
    m_colorSpace = ColorSpace_sRGB;
    return hr;
}

// 0x7FF4E15EB20 CHwLinearGradientColorSource::FillGradientTexture
HRESULT CHwLinearGradientColorSource::FillGradientTexture(const CGradientColorData &colorData,
                                                          MilGradientWrapMode::Enum wrapMode,
                                                          MilColorInterpolationMode::Enum interpolationMode)
{
    LOCKED_RECT locked;
    HRESULT hr = m_vidMemManager.ReCreateAndLockSysMemSurface(&locked);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 256);
        return hr;
    }

    if (locked.Pitch >= (INT)(4 * m_uRealizedWidth))
    {
        hr = CGradientTextureGenerator::GenerateGradientTexture<UINT>(
            colorData.GetColorsPtr(), colorData.GetPositionsPtr(), colorData.GetCount(), wrapMode, interpolationMode,
            &m_spanInfo, m_uRealizedWidth, reinterpret_cast<UINT *>(locked.pBits));
        if (FAILED(hr))
            DoStackCapture(hr, 274);
    }
    else
    {
        hr = MILERR_INSUFFICIENTBUFFER;
        DoStackCapture(hr, 262);
    }
    m_vidMemManager.UnlockSysMemSurface();
    return hr;
}

// 0x7FF4E15EBF0 CHwLinearGradientColorSource::IsOpaque
bool CHwLinearGradientColorSource::IsOpaque() const
{
    const CGradientColorData &colorData = m_pGradient->m_colorData;
    UINT c = colorData.GetCount();
    const D3DCOLORVALUE *pColor = colorData.GetColorsPtr();
    for (; c; c--, pColor++)
    {
        if (!(pColor->a >= 1.0f))
            return false;
    }
    return true;
}

// 0x7FF4E15EC34 CHwLinearGradientColorSource::InvalidateRealization
void CHwLinearGradientColorSource::InvalidateRealization()
{
    m_fRealizationIsStale = true;
}

// 0x7FF4E15EC44 CHwLinearGradientColorSource::Realize
// A new width makes a new texture; the texels are regenerated when stale or when the system-memory surface was lost,
// and copied to video memory unless the texture is still valid.
HRESULT CHwLinearGradientColorSource::Realize()
{
    HRESULT hr = S_OK;
    if (m_vidMemManager.HasRealizationParameters() && m_uRealizationWidth != m_uRealizedWidth)
        m_vidMemManager.PrepareForNewRealization();
    if (!m_vidMemManager.HasRealizationParameters())
    {
        m_vidMemManager.SetRealizationParameters(m_pDevice, DXGI_FORMAT_B8G8R8A8_UNORM, m_uRealizationWidth, 1,
                                                 (TextureMipMapLevel)0);
        m_uRealizedWidth = m_uRealizationWidth;
    }

    if (!m_fRealizationIsStale && m_vidMemManager.m_pSysMemSurface && m_vidMemManager.m_pSysMemSurface->IsValid())
    {
        CD3DVidMemOnlyTexture *pTexture = m_vidMemManager.m_pVidMemTexture;
        if (pTexture && pTexture->IsValid() && pTexture)
            return hr;
    }
    else
    {
        CMILBrushGradient *pGradient = m_pGradient;
        hr = FillGradientTexture(pGradient->m_colorData, pGradient->m_wrapMode,
                                 pGradient->GetColorInterpolationMode());
        if (FAILED(hr))
        {
            DoStackCapture(hr, 407);
            return hr;
        }
        m_fRealizationIsStale = false;
    }

    hr = m_vidMemManager.PushBitsToVidMemTexture();
    if (FAILED(hr))
        DoStackCapture(hr, 425);
    return hr;
}

// 0x7FF4E15ED7C CHwLinearGradientColorSource::SendDeviceStates
HRESULT CHwLinearGradientColorSource::SendDeviceStates(DWORD dwStage, DWORD dwSampler)
{
    HRESULT hr = CHwTexturedColorSource::SendDeviceStates(dwStage, dwSampler);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 455);
        return hr;
    }
    CD3DVidMemOnlyTexture *pTexture = m_vidMemManager.m_pVidMemTexture;
    hr = m_pDevice->SetTexture(dwSampler, pTexture && pTexture->IsValid() ? pTexture : nullptr);
    if (FAILED(hr))
        DoStackCapture(hr, 457);
    return hr;
}
