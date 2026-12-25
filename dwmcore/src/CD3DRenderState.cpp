// docs/CD3DRenderState.md

#include "CD3DRenderState.h"
#include "CD3DDeviceLevel1.h"
#include "CHwRenderStateManager.h"
#include "CGammaHandler.h"
#include "DisplaySettings.h"
#include "Instrumentation.h"

// The shared states of the text presets (CHwSurfaceRenderTargetSharedData's tables).
static const UINT c_uTextVertexShader = 2;
static const UINT c_uTextPixelShader = 4;
static const UINT c_uClearTypeTextPixelShader = 1;
static const UINT c_uTextSampler = 4;          // linear, clamp, clamp

// 0x7FF4E104410 CD3DRenderState::CD3DRenderState
CD3DRenderState::CD3DRenderState() : m_pRenderStateManager(nullptr)
{
}

// 0x7FF4E117870 CD3DRenderState::~CD3DRenderState
CD3DRenderState::~CD3DRenderState()
{
    if (m_pRenderStateManager)
    {
        m_pRenderStateManager->Release();
        m_pRenderStateManager = nullptr;
    }
}

// 0x7FF4E104BE4 CD3DRenderState::Init
HRESULT CD3DRenderState::Init(CD3DDeviceLevel1 *pDevice, ID3D10Device *pD3DDevice)
{
    m_pDevice = pDevice;
    UINT cStages = pDevice->GetCaps().m_cMaxTextureStages;
    if (cStages > 8)
        cStages = 8;
    HRESULT hr = CHwRenderStateManager::Create(pD3DDevice, cStages, pDevice->GetCaps().m_fCap20, &m_pRenderStateManager);
    if (FAILED(hr))
        DoStackCapture(hr, 546);
    return hr;
}

// 0x7FF4E0BB568 CD3DRenderState::SetAlphaBlendMode
void CD3DRenderState::SetAlphaBlendMode(int blendMode, const D3DCOLORVALUE *pBlendFactor)
{
    CHwRenderStateManager *pManager = m_pRenderStateManager;
    ID3D10BlendState *pState = m_pDevice->GetBlendState(blendMode);
    if (pManager->m_pBlendState != pState || (pManager->m_fBlendFactor == 0) != (pBlendFactor == nullptr) ||
        (pManager->m_fBlendFactor &&
         (pManager->m_blendFactor.a != pBlendFactor->a || pManager->m_blendFactor.r != pBlendFactor->r ||
          pManager->m_blendFactor.g != pBlendFactor->g || pManager->m_blendFactor.b != pBlendFactor->b)))
    {
        pManager->ForceSetBlendState(pState, pBlendFactor);
    }
}

// 0x7FF4E0D53DC CD3DRenderState::SetConstantRegisters
// Pixel shader c0: the text colour's alpha, 1, and the display's gamma ratios applied to the colour's luminance
// (r + 2g + b) / 4.
void CD3DRenderState::SetConstantRegisters(D3DCOLORVALUE *pColor, const DisplaySettings *pSettings)
{
    const GammaRatios &ratios = CGammaHandler::sc_gammaRatios[pSettings->uGammaIndex];
    float rLuminance = (pColor->g + pColor->r + pColor->g + pColor->b) * 0.25f;
    float rgConstants[4];
    rgConstants[0] = pColor->a;
    rgConstants[1] = 1.0f;
    rgConstants[2] = rLuminance * ratios.f[0] + ratios.f[1];
    rgConstants[3] = rLuminance * ratios.f[2] + ratios.f[3];
    m_pRenderStateManager->SetPixelShaderConstantF(0, rgConstants, 1);
}

// The common part of the two text presets (inlined in both): the text shaders, c0, the text blend and the sampler.
void CD3DRenderState::SetTextShaders(UINT uPixelShader)
{
    ID3D10VertexShader *pVertexShader = m_pDevice->GetCachedVertexShader(c_uTextVertexShader);
    ID3D10PixelShader *pPixelShader = m_pDevice->GetCachedPixelShader(uPixelShader);
    if (m_pRenderStateManager->GetPixelShader() != pPixelShader)
        m_pRenderStateManager->ForceSetPixelShader(pPixelShader);
    if (m_pRenderStateManager->GetVertexShader() != pVertexShader)
        m_pRenderStateManager->ForceSetVertexShader(pVertexShader);
}

// 0x7FF4E0D61D8 CD3DRenderState::SetRenderState_ClearTypeText
void CD3DRenderState::SetRenderState_ClearTypeText(D3DCOLORVALUE *pColor, const DisplaySettings *pSettings)
{
    SetTextShaders(c_uClearTypeTextPixelShader);
    SetConstantRegisters(pColor, pSettings);
    SetAlphaBlendMode(BlendModeType::Text, pColor);

    ID3D10SamplerState *pSampler = m_pDevice->GetSamplerState(c_uTextSampler);
    D3D10ShaderSamplersState samplers = { 1, &pSampler };
    if (!m_pRenderStateManager->GetSamplers().IsSameAs(samplers))
        m_pRenderStateManager->ForceSetPSSamplers(&samplers);
}

// 0x7FF4E0D65B8 CD3DRenderState::SetClearTypeOffsets
// Pixel shader c1: the sub-pixel offsets of the ClearType taps.
void CD3DRenderState::SetClearTypeOffsets(float rOffsetX, float rOffsetY)
{
    float rgConstants[4] = { rOffsetX, rOffsetY, 0.0f, 0.0f };
    m_pRenderStateManager->SetPixelShaderConstantF(1, rgConstants, 1);
}

// 0x7FF4E11BAF4 CD3DRenderState::SetRenderState_Text
void CD3DRenderState::SetRenderState_Text(D3DCOLORVALUE *pColor, const DisplaySettings *pSettings)
{
    SetTextShaders(c_uTextPixelShader);
    SetConstantRegisters(pColor, pSettings);
    SetAlphaBlendMode(BlendModeType::Text, pColor);

    ID3D10SamplerState *pSampler = m_pDevice->GetSamplerState(c_uTextSampler);
    D3D10ShaderSamplersState samplers = { 1, &pSampler };
    if (!m_pRenderStateManager->GetSamplers().IsSameAs(samplers))
        m_pRenderStateManager->ForceSetPSSamplers(&samplers);
}
