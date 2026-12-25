// docs/CHwTexturedColorSource.md

#include "CHwTexturedColorSource.h"
#include "CD3DDeviceLevel1.h"
#include "CHwPipelineShader.h"
#include "CHwRenderStateManager.h"
#include "Instrumentation.h"

// 0x7FF4E0DD9CC CHwTexturedColorSource::CHwTexturedColorSource
CHwTexturedColorSource::CHwTexturedColorSource(CD3DDeviceLevel1 *pDevice) : m_pDevice(pDevice)
{
    m_filterMode = TextureFilterMode::None;
    m_hTextureTransform = 0xFFFFFFFF;
    m_hSuperSampleStep = 0xFFFFFFFF;
    m_addressV = (D3D10_TEXTURE_ADDRESS_MODE)0;
    m_addressU = (D3D10_TEXTURE_ADDRESS_MODE)0;
    m_fNoVertexMapping = false;
    m_sourceModifications = MilSourceModification::None;
    m_fPremultiplied = true;
    m_colorSpace = ColorSpace_sRGB;
    m_vecSuperSampleStep.x = 0.0f;
    m_vecSuperSampleStep.y = 0.0f;
}

// 0x7FF4E0DE400 CHwTexturedColorSource::~CHwTexturedColorSource
CHwTexturedColorSource::~CHwTexturedColorSource()
{
}

// 0x7FF4E0BB80C CHwSolidColorTextureSource::GetSourceType (shared by every textured source)
TMILFlagsEnum<CHwColorSource::TypeFlagsEnum> CHwTexturedColorSource::GetSourceType() const
{
    return Texture;
}

// 0x7FF4E0BB3A8 CHwTexturedColorSource::ResetForPipelineReuse
void CHwTexturedColorSource::ResetForPipelineReuse()
{
    m_fNoVertexMapping = false;
    m_hTextureTransform = 0xFFFFFFFF;
    m_hSuperSampleStep = 0xFFFFFFFF;
}

// 0x7FF4E0BB81C CHwTexturedColorSource::SetFilterMode
void CHwTexturedColorSource::SetFilterMode(MilBitmapInterpolationMode::Enum interpolationMode,
                                           const D2DVector2 *pvecSuperSampleStep)
{
    switch (interpolationMode)
    {
    case MilBitmapInterpolationMode::NearestNeighbor:
        m_filterMode = TextureFilterMode::Point;
        break;
    case MilBitmapInterpolationMode::TriLinear:
        m_filterMode = TextureFilterMode::TriLinear;
        break;
    case MilBitmapInterpolationMode::Anisotropic:
        m_filterMode = m_pDevice->GetTier();       // (the device's +0x1218: the tier number, 2)
        break;
    default:
        m_filterMode = TextureFilterMode::Linear;
        break;
    }
    m_hSuperSampleStep = 0xFFFFFFFF;
    if (pvecSuperSampleStep)
    {
        m_vecSuperSampleStep = *pvecSuperSampleStep;
    }
    else
    {
        m_vecSuperSampleStep.x = 0.0f;
        m_vecSuperSampleStep.y = 0.0f;
    }
}

// 0x7FF4E0C470C CHwTexturedColorSource::SetWrapModes
void CHwTexturedColorSource::SetWrapModes(D3D10_TEXTURE_ADDRESS_MODE addressU, D3D10_TEXTURE_ADDRESS_MODE addressV)
{
    m_addressU = addressU;
    m_addressV = addressV;
}

// 0x7FF4E0FA064 CHwTexturedColorSource::SetFilterAndWrapModes
// Every caller passes V = CLAMP and no super-sample step, which the binary relies on.
void CHwTexturedColorSource::SetFilterAndWrapModes(MilBitmapInterpolationMode::Enum interpolationMode,
                                                   D3D10_TEXTURE_ADDRESS_MODE addressU,
                                                   D3D10_TEXTURE_ADDRESS_MODE addressV,
                                                   const D2DVector2 *pvecSuperSampleStep)
{
    SetFilterMode(interpolationMode, pvecSuperSampleStep);
    SetWrapModes(addressU, addressV);
}

// 0x7FF4E0C506C CHwTexturedColorSource::ConvertWrapModeToTextureAddressModes
// The binary converts Extend only (to CLAMP; Windows 7's bitmap brushes have no other mode, CMILBrushBitmap::SetWrapMode).
// PORT10: OpenDWM's modes but Border, DirectComposition's extend modes among them (D7c): Tile wraps, Flip mirrors (WPF's
// FlipX: mirrored across, tiled down), each axis on its own. Border is left alone, as in the binary.
void CHwTexturedColorSource::ConvertWrapModeToTextureAddressModes(MilBitmapWrapMode::Enum wrapMode,
                                                                  D3D10_TEXTURE_ADDRESS_MODE *pAddressU,
                                                                  D3D10_TEXTURE_ADDRESS_MODE *pAddressV)
{
    D3D10_TEXTURE_ADDRESS_MODE u, v;
    switch (wrapMode)
    {
    case MilBitmapWrapMode::Extend:
        u = D3D10_TEXTURE_ADDRESS_CLAMP, v = D3D10_TEXTURE_ADDRESS_CLAMP;
        break;
    case MilBitmapWrapMode::FlipX:
        u = D3D10_TEXTURE_ADDRESS_MIRROR, v = D3D10_TEXTURE_ADDRESS_WRAP;
        break;
    case MilBitmapWrapMode::FlipY:
        u = D3D10_TEXTURE_ADDRESS_WRAP, v = D3D10_TEXTURE_ADDRESS_MIRROR;
        break;
    case MilBitmapWrapMode::FlipXY:
        u = D3D10_TEXTURE_ADDRESS_MIRROR, v = D3D10_TEXTURE_ADDRESS_MIRROR;
        break;
    case MilBitmapWrapMode::Tile:
        u = D3D10_TEXTURE_ADDRESS_WRAP, v = D3D10_TEXTURE_ADDRESS_WRAP;
        break;
    case MilBitmapWrapMode::ExtendXTileY:
        u = D3D10_TEXTURE_ADDRESS_CLAMP, v = D3D10_TEXTURE_ADDRESS_WRAP;
        break;
    case MilBitmapWrapMode::ExtendXFlipY:
        u = D3D10_TEXTURE_ADDRESS_CLAMP, v = D3D10_TEXTURE_ADDRESS_MIRROR;
        break;
    case MilBitmapWrapMode::TileXExtendY:
        u = D3D10_TEXTURE_ADDRESS_WRAP, v = D3D10_TEXTURE_ADDRESS_CLAMP;
        break;
    case MilBitmapWrapMode::FlipXExtendY:
        u = D3D10_TEXTURE_ADDRESS_MIRROR, v = D3D10_TEXTURE_ADDRESS_CLAMP;
        break;
    default:
        return;     // as the binary: the outputs left alone
    }
    *pAddressU = u;
    *pAddressV = v;
}

// 0x7FF4E0C848C CHwTexturedColorSource::CalcTextureTransform
// The X-space-to-UV matrix: the inverse of the bitmap-to-X-space transform scaled by the texture size.
HRESULT CHwTexturedColorSource::CalcTextureTransform(const BitmapToXSpaceTransform *pBitmapToXSpace,
                                                     UINT uTextureWidth, UINT uTextureHeight)
{
    const CBaseMatrix &m = pBitmapToXSpace->matBitmapSpaceToXSpace;
    if (!m_matXSpaceToTextureUV.SetInverse((float)uTextureWidth * m.m[0], (float)uTextureWidth * m.m[1],
                                           (float)uTextureHeight * m.m[4], (float)uTextureHeight * m.m[5], m.m[12],
                                           m.m[13]))
    {
        DoStackCapture(MILERR_NONINVERTIBLEMATRIX, 313);
        return MILERR_NONINVERTIBLEMATRIX;
    }
    m_hTextureTransform = 0xFFFFFFFF;
    return S_OK;
}

// 0x7FF4E0BFF9C CHwTexturedColorSource::MVFAttrToCoordIndex
HRESULT CHwTexturedColorSource::MVFAttrToCoordIndex(MilVertexFormatAttribute mvfa, DWORD *pdwCoordIndex)
{
    switch ((DWORD)mvfa)
    {
    case 0x100:
        *pdwCoordIndex = 0;
        break;
    case 0x200:
    case 0x300:
        *pdwCoordIndex = 1;
        break;
    case 0x400:
    case 0x700:
        *pdwCoordIndex = 2;
        break;
    case 0x800:
    case 0xF00:
        *pdwCoordIndex = 3;
        break;
    default:
        DoStackCapture(E_NOTIMPL, 116);
        return E_NOTIMPL;
    }
    return S_OK;
}

// 0x7FF4E0BFF28 CHwTexturedColorSource::SendVertexMapping
// The builder generates the texture coordinates from the X-space-to-UV matrix (no source coordinates).
HRESULT CHwTexturedColorSource::SendVertexMapping(CHwVertexBuffer::Builder *pBuilder,
                                                  MilVertexFormatAttribute mvfaLocation)
{
    HRESULT hr = S_OK;
    m_fNoVertexMapping = pBuilder == nullptr;
    if (pBuilder)
    {
        DWORD dwCoordIndex;
        hr = MVFAttrToCoordIndex(mvfaLocation, &dwCoordIndex);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 155);
            return hr;
        }
        hr = pBuilder->SetTextureMapping(dwCoordIndex, 0xFFFFFFFF, &m_matXSpaceToTextureUV);
        if (FAILED(hr))
            DoStackCapture(hr, 162);
    }
    return hr;
}

// 0x7FF4E0BD4F4 CHwTexturedColorSource::SendDeviceStates
HRESULT CHwTexturedColorSource::SendDeviceStates(DWORD dwStage, DWORD dwSampler)
{
    return SendDeviceStates(dwStage, dwSampler, dwStage);
}

// 0x7FF4E0BD500 CHwTexturedColorSource::SendDeviceStates
// Binds the shared sampler state of the filter and address modes. The D3D10 port keeps one sampler: it always goes to
// slot 0 (the stage and sampler arguments are not used).
HRESULT CHwTexturedColorSource::SendDeviceStates(DWORD dwStage, DWORD dwSampler, DWORD dwSamplerState)
{
    UNREFERENCED_PARAMETER(dwStage);
    UNREFERENCED_PARAMETER(dwSampler);
    UNREFERENCED_PARAMETER(dwSamplerState);

    SamplerModeType::Enum mode = GetSamplerModeType(
        m_filterMode != TextureFilterMode::Point ? D3D10_FILTER_MIN_MAG_MIP_LINEAR : D3D10_FILTER_MIN_MAG_MIP_POINT,
        m_addressU, m_addressV);
    ID3D10SamplerState *pSampler = m_pDevice->GetSamplerState(mode);

    D3D10ShaderSamplersState state;
    state.count = 1;
    state.ppEntries = &pSampler;

    CHwRenderStateManager *pRSM = m_pDevice->GetRenderStateManager();
    if (!pRSM->GetSamplers().IsSameAs(state))
        pRSM->ForceSetPSSamplers(&state);
    return S_OK;
}

// 0x7FF4E0BB850 CHwTexturedColorSource::SendShaderData
HRESULT CHwTexturedColorSource::SendShaderData(CHwPipelineShader *pShader, CHwSurfaceRenderTarget *pTarget)
{
    UNREFERENCED_PARAMETER(pTarget);
    if (m_hTextureTransform != 0xFFFFFFFF)
        pShader->SetMatrix3x2(m_hTextureTransform, &m_matXSpaceToTextureUV);
    if (m_hSuperSampleStep != 0xFFFFFFFF)
    {
        float rgStep[4] = { m_vecSuperSampleStep.x, m_vecSuperSampleStep.y, 0.0f, 0.0f };
        pShader->SetFloat4(m_hSuperSampleStep, rgStep);
    }
    return S_OK;
}
