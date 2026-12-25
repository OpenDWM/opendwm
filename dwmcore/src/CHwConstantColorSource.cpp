// docs/CHwConstantColorSource.md, docs/CHwConstantAlphaColorSource.md, docs/CHwConstantAlphaScalableColorSource.md,
// docs/CHwConstantMilColorFColorSource.md

#include "CHwConstantColorSource.h"
#include "CBufferDispenser.h"
#include "CD3DDeviceLevel1.h"
#include "CHwPipelineShader.h"
#include "CHwSolidColorTextureSource.h"
#include "CHwSurfaceRenderTarget.h"
#include "Instrumentation.h"
#include "PixelConvert.h"

// 0x7FF4E0D76D0 CHwConstantColorSource::CHwConstantColorSource
CHwConstantColorSource::CHwConstantColorSource(CD3DDeviceLevel1 *pDevice)
    : m_pDevice(pDevice), m_pColorTexture(nullptr), m_hParameter(0xFFFFFFFF)
{
}

// 0x7FF4E0D7690 CHwConstantColorSource::~CHwConstantColorSource
CHwConstantColorSource::~CHwConstantColorSource()
{
    if (m_pColorTexture)
        m_pColorTexture->Release();
}

// 0x7FF4E0D7700 CHwConstantColorSource::GetSourceType
TMILFlagsEnum<CHwColorSource::TypeFlagsEnum> CHwConstantColorSource::GetSourceType() const
{
    return (m_pColorTexture ? Texture : 0) | Constant;
}

// 0x7FF4E0D86B0 CHwConstantColorSource::IsOpaque
bool CHwConstantColorSource::IsOpaque() const
{
    D3DCOLORVALUE color;
    GetColor(color);
    return color.a >= 1.0f;
}

// 0x7FF4E0D80C8 CHwConstantColorSource::SendVertexMapping
// A texture-coordinate location gets the colour through a 1x1 texture (kept for the next primitives); any other
// location is the vertex builder's constant mapping.
HRESULT CHwConstantColorSource::SendVertexMapping(CHwVertexBuffer::Builder *pBuilder,
                                                  MilVertexFormatAttribute mvfaLocation)
{
    HRESULT hr;

    if (mvfaLocation & MILVFAttrUV8)
    {
        D3DCOLORVALUE color;
        GetColor(color);
        if (m_pColorTexture)
        {
            m_pColorTexture->SetColor(color);
        }
        else
        {
            hr = m_pDevice->m_solidColorTextureSourcePool.RetrieveTexture(color, &m_pColorTexture);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 153);
                return hr;
            }
        }
        hr = m_pColorTexture->SendVertexMapping(pBuilder, mvfaLocation);
        if (FAILED(hr))
            DoStackCapture(hr, 161);
        return hr;
    }

    if (m_pColorTexture)
    {
        m_pColorTexture->Release();
        m_pColorTexture = nullptr;
    }
    hr = pBuilder->SetConstantMapping(mvfaLocation, this);
    if (FAILED(hr))
        DoStackCapture(hr, 169);
    return hr;
}

// 0x7FF4E15FB10 CHwConstantColorSource::Realize
HRESULT CHwConstantColorSource::Realize()
{
    if (m_pColorTexture)
        return m_pColorTexture->Realize();
    return S_OK;
}

// 0x7FF4E0D771C CHwConstantColorSource::SendDeviceStates
HRESULT CHwConstantColorSource::SendDeviceStates(DWORD dwStage, DWORD dwSampler)
{
    if (dwSampler != 0xFFFFFFFF)
        return m_pColorTexture->SendDeviceStates(dwStage, dwSampler);
    return S_OK;
}

// 0x7FF4E0EC03C CHwConstantColorSource::ResetForPipelineReuse
void CHwConstantColorSource::ResetForPipelineReuse()
{
    m_hParameter = 0xFFFFFFFF;
}

// The colour in the target's colour space, premultiplied (CHwConstantColorSource::SendShaderData and
// CHwConstantAlphaScalableColorSource::SendShaderData).
static void PrepareShaderColor(D3DCOLORVALUE &color, CHwSurfaceRenderTarget *pTarget)
{
    switch (pTarget->GetColorSpace())
    {
    case ColorSpace_sRGB:
        color = Convert_MilColorF_scRGB_To_MilColorF_sRGB(&color);
        break;
    case ColorSpace_scRGB:
        break;
    default:
        // The original premultiplies an uninitialized pointer here (no other colour space reaches it); keep the colour.
        break;
    }
    Premultiply(&color);
}

// 0x7FF4E0EC060 CHwConstantColorSource::SendShaderData
HRESULT CHwConstantColorSource::SendShaderData(CHwPipelineShader *pShader, CHwSurfaceRenderTarget *pTarget)
{
    if (m_hParameter != 0xFFFFFFFF)
    {
        D3DCOLORVALUE color;
        GetColor(color);
        PrepareShaderColor(color, pTarget);
        pShader->SetFloat4(m_hParameter, &color.r);
    }
    return S_OK;
}

// 0x7FF4E0EC09C CHwConstantMilColorFColorSource::GetColor
void CHwConstantMilColorFColorSource::GetColor(D3DCOLORVALUE &color) const
{
    color = m_color;
}

// 0x7FF4E0D7E08 CHwConstantAlphaColorSource::CHwConstantAlphaColorSource
CHwConstantAlphaColorSource::CHwConstantAlphaColorSource(CD3DDeviceLevel1 *pDevice, float flAlpha)
    : CHwConstantColorSource(pDevice), m_flAlpha(flAlpha), m_hAlphaScaleRegister(0xFFFFFFFF)
{
}

// 0x7FF4E0D7B00 CHwConstantAlphaColorSource::~CHwConstantAlphaColorSource
CHwConstantAlphaColorSource::~CHwConstantAlphaColorSource()
{
}

// 0x7FF4E0D77E0 CHwConstantAlphaColorSource::ResetForPipelineReuse
void CHwConstantAlphaColorSource::ResetForPipelineReuse()
{
    m_hAlphaScaleRegister = 0xFFFFFFFF;
}

// 0x7FF4E0D7E74 CHwConstantAlphaColorSource::GetColor
void CHwConstantAlphaColorSource::GetColor(D3DCOLORVALUE &color) const
{
    color.r = 1.0f;
    color.g = 1.0f;
    color.b = 1.0f;
    color.a = m_flAlpha;
}

// 0x7FF4E15FB80 CHwConstantAlphaColorSource::SendShaderData
// The alpha register gets the colour as it is (white and alpha: no colour-space conversion is needed).
HRESULT CHwConstantAlphaColorSource::SendShaderData(CHwPipelineShader *pShader, CHwSurfaceRenderTarget *pTarget)
{
    UNREFERENCED_PARAMETER(pTarget);
    if (m_hAlphaScaleRegister != 0xFFFFFFFF)
    {
        D3DCOLORVALUE color;
        GetColor(color);
        pShader->SetFloat4(m_hAlphaScaleRegister, &color.r);
    }
    return S_OK;
}

// 0x7FF4E0D7D48 CHwConstantAlphaScalableColorSource::Create
HRESULT CHwConstantAlphaScalableColorSource::Create(CD3DDeviceLevel1 *pDevice, float flAlpha,
                                                    CHwConstantColorSource *pConstant,
                                                    CBufferDispenser *pBufferDispenser,
                                                    CHwConstantAlphaScalableColorSource **const ppSource)
{
    HRESULT hr = S_OK;
    void *pv = pBufferDispenser->Allocate(sizeof(CHwConstantAlphaScalableColorSource), 8, 0);
    *ppSource = pv ? new (pv) CHwConstantAlphaScalableColorSource(pDevice, flAlpha, pConstant) : nullptr;
    if (*ppSource)
    {
        (*ppSource)->AddRef();
    }
    else
    {
        hr = E_OUTOFMEMORY;
        DoStackCapture(hr, 526);
        if (*ppSource)
        {
            (*ppSource)->Release();
            *ppSource = nullptr;
        }
    }
    return hr;
}

// 0x7FF4E0D7DD0 CHwConstantAlphaScalableColorSource::CHwConstantAlphaScalableColorSource
CHwConstantAlphaScalableColorSource::CHwConstantAlphaScalableColorSource(CD3DDeviceLevel1 *pDevice, float flAlpha,
                                                                         CHwConstantColorSource *pConstant)
    : CHwConstantAlphaColorSource(pDevice, flAlpha), m_pConstant(pConstant)
{
    m_hAlphaScaleRegister = 0xFFFFFFFF;
    if (pConstant)
        pConstant->AddRef();
}

// 0x7FF4E0D7ACC CHwConstantAlphaScalableColorSource::~CHwConstantAlphaScalableColorSource
CHwConstantAlphaScalableColorSource::~CHwConstantAlphaScalableColorSource()
{
    if (m_pConstant)
        m_pConstant->Release();
}

// 0x7FF4E0D7A90 CHwConstantAlphaScalableColorSource::`vector deleting destructor'
void __cdecl CHwConstantAlphaScalableColorSource::operator delete(void *pv)
{
    CBufferDispenser::FreeInternal(pv);
}

// 0x7FF4E0BA48C CHwConstantAlphaScalableColorSource::IsAlphaScalable
bool CHwConstantAlphaScalableColorSource::IsAlphaScalable() const
{
    return true;
}

// 0x7FF4E15FBC4 CHwConstantAlphaScalableColorSource::AlphaScale
void CHwConstantAlphaScalableColorSource::AlphaScale(float alpha)
{
    m_flAlpha = alpha * m_flAlpha;
}

// 0x7FF4E0D7E40 CHwConstantAlphaScalableColorSource::GetColor
void CHwConstantAlphaScalableColorSource::GetColor(D3DCOLORVALUE &color) const
{
    if (m_pConstant)
    {
        m_pConstant->GetColor(color);
        color.a = m_flAlpha * color.a;
    }
    else
    {
        CHwConstantAlphaColorSource::GetColor(color);
    }
}

// 0x7FF4E0D7750 CHwConstantAlphaScalableColorSource::SendShaderData
// Over a constant source the colour goes to the constant's register (the alpha was folded into its stage).
HRESULT CHwConstantAlphaScalableColorSource::SendShaderData(CHwPipelineShader *pShader,
                                                            CHwSurfaceRenderTarget *pTarget)
{
    DWORD hRegister = m_pConstant ? m_pConstant->m_hParameter : m_hAlphaScaleRegister;
    if (hRegister != 0xFFFFFFFF)
    {
        D3DCOLORVALUE color;
        GetColor(color);
        PrepareShaderColor(color, pTarget);
        pShader->SetFloat4(hRegister, &color.r);
    }
    return S_OK;
}
