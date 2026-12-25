// docs/CHwFilterEffectShaders.md (OpenDWM; docs/FilterEffects.md)

#include "CHwFilterEffectShaders.h"
#include "CD3DDeviceLevel1.h"
#include "CHwRenderStateManager.h"
#include "Instrumentation.h"
#include "WPF.h"

#include <string.h>

// The bytecode the build compiles from shaders/FilterEffects.hlsl (src/CMakeLists.txt).
#include "VSQuad.h"
#include "PSSample.h"
#include "PSColorMatrix.h"
#include "PSBrightness.h"
#include "PSTableTransfer.h"
#include "PSBlur.h"
#include "PSFlood.h"
#include "PSTurbulence.h"
#include "PSArithmetic.h"
#include "PSBlend.h"
#include "PSGradient.h"
#include "PSBorder.h"
#include "PSContrast.h"
#include "PSGammaTransfer.h"
#include "PSWhiteNoise.h"
#include "PSLighting.h"
#include "PSSceneLight.h"

namespace
{
struct Bytecode
{
    const BYTE *pb;
    SIZE_T cb;
};

// In FilterEffectShader's order.
const Bytecode c_rgPixelShaders[FilterEffectShader::Count] = {
    {g_rgbPSSample, sizeof(g_rgbPSSample)},
    {g_rgbPSColorMatrix, sizeof(g_rgbPSColorMatrix)},
    {g_rgbPSBrightness, sizeof(g_rgbPSBrightness)},
    {g_rgbPSTableTransfer, sizeof(g_rgbPSTableTransfer)},
    {g_rgbPSBlur, sizeof(g_rgbPSBlur)},
    {g_rgbPSFlood, sizeof(g_rgbPSFlood)},
    {g_rgbPSTurbulence, sizeof(g_rgbPSTurbulence)},
    {g_rgbPSArithmetic, sizeof(g_rgbPSArithmetic)},
    {g_rgbPSBlend, sizeof(g_rgbPSBlend)},
    {g_rgbPSGradient, sizeof(g_rgbPSGradient)},
    {g_rgbPSBorder, sizeof(g_rgbPSBorder)},
    {g_rgbPSContrast, sizeof(g_rgbPSContrast)},
    {g_rgbPSGammaTransfer, sizeof(g_rgbPSGammaTransfer)},
    {g_rgbPSWhiteNoise, sizeof(g_rgbPSWhiteNoise)},
    {g_rgbPSLighting, sizeof(g_rgbPSLighting)},
    {g_rgbPSSceneLight, sizeof(g_rgbPSSceneLight)},
};

// D2D's composite modes as blend states (the shader's output is the source, the target's pixel the destination): the
// equations of D2D1_COMPOSITE_MODE's documentation. Source copy and bounded source copy are a copy (the bounded one
// draws its input's bounds only); mask invert keeps the destination's alpha.
struct CompositeBlend
{
    D3D10_BLEND source, destination, sourceAlpha, destinationAlpha;
};

const CompositeBlend c_rgCompositeBlends[c_cFilterEffectCompositeModes] = {
    {D3D10_BLEND_ONE, D3D10_BLEND_INV_SRC_ALPHA, D3D10_BLEND_ONE, D3D10_BLEND_INV_SRC_ALPHA},                 // source over
    {D3D10_BLEND_INV_DEST_ALPHA, D3D10_BLEND_ONE, D3D10_BLEND_INV_DEST_ALPHA, D3D10_BLEND_ONE},               // dest over
    {D3D10_BLEND_DEST_ALPHA, D3D10_BLEND_ZERO, D3D10_BLEND_DEST_ALPHA, D3D10_BLEND_ZERO},                     // source in
    {D3D10_BLEND_ZERO, D3D10_BLEND_SRC_ALPHA, D3D10_BLEND_ZERO, D3D10_BLEND_SRC_ALPHA},                       // dest in
    {D3D10_BLEND_INV_DEST_ALPHA, D3D10_BLEND_ZERO, D3D10_BLEND_INV_DEST_ALPHA, D3D10_BLEND_ZERO},             // source out
    {D3D10_BLEND_ZERO, D3D10_BLEND_INV_SRC_ALPHA, D3D10_BLEND_ZERO, D3D10_BLEND_INV_SRC_ALPHA},               // dest out
    {D3D10_BLEND_DEST_ALPHA, D3D10_BLEND_INV_SRC_ALPHA, D3D10_BLEND_DEST_ALPHA, D3D10_BLEND_INV_SRC_ALPHA},   // source atop
    {D3D10_BLEND_INV_DEST_ALPHA, D3D10_BLEND_SRC_ALPHA, D3D10_BLEND_INV_DEST_ALPHA, D3D10_BLEND_SRC_ALPHA},   // dest atop
    {D3D10_BLEND_INV_DEST_ALPHA, D3D10_BLEND_INV_SRC_ALPHA, D3D10_BLEND_INV_DEST_ALPHA, D3D10_BLEND_INV_SRC_ALPHA},  // xor
    {D3D10_BLEND_ONE, D3D10_BLEND_ONE, D3D10_BLEND_ONE, D3D10_BLEND_ONE},                                     // plus
    {D3D10_BLEND_ONE, D3D10_BLEND_ZERO, D3D10_BLEND_ONE, D3D10_BLEND_ZERO},                                   // source copy
    {D3D10_BLEND_ONE, D3D10_BLEND_ZERO, D3D10_BLEND_ONE, D3D10_BLEND_ZERO},                                   // bounded copy
    {D3D10_BLEND_INV_DEST_COLOR, D3D10_BLEND_INV_SRC_ALPHA, D3D10_BLEND_ZERO, D3D10_BLEND_ONE},               // mask invert
};

template <typename T>
void ReleaseInterface(T *&p)
{
    if (p)
        p->Release();
    p = nullptr;
}
}

CHwFilterEffectShaders::CHwFilterEffectShaders(CD3DDeviceLevel1 *pDevice) : m_pDevice(pDevice)
{
}

CHwFilterEffectShaders::~CHwFilterEffectShaders()
{
    ReleaseInterface(m_pVertexShader);
    ReleaseInterface(m_pInputLayout);
    for (ID3D10PixelShader *&pShader : m_rgpPixelShaders)
        ReleaseInterface(pShader);
    for (ID3D10BlendState *&pState : m_rgpBlendStates)
        ReleaseInterface(pState);
    for (ID3D10SamplerState *&pSampler : m_rgpSamplers)
        ReleaseInterface(pSampler);
    ReleaseInterface(m_pConstants);
    ReleaseInterface(m_pTable);
}

HRESULT CHwFilterEffectShaders::Create(CD3DDeviceLevel1 *pDevice, CHwFilterEffectShaders **ppShaders)
{
    *ppShaders = nullptr;
    CHwFilterEffectShaders *pShaders = HeapNewClear<CHwFilterEffectShaders>(pDevice);
    if (!pShaders)
        return TraceHR(E_OUTOFMEMORY, 42201);
    pShaders->AddRef();
    HRESULT hr = pShaders->Init();
    if (FAILED(hr))
    {
        pShaders->Release();
        return TraceHR(hr, 42202);
    }
    *ppShaders = pShaders;
    return S_OK;
}

// Fails on a device below feature level 10 (the shaders are shader model 4): its filter effects draw nothing.
HRESULT CHwFilterEffectShaders::Init()
{
    HRESULT hr = S_OK;
    ID3D10Device1 *pDevice = m_pDevice->GetD3DDeviceNoRef();
    const D3D10_INPUT_ELEMENT_DESC position = {"POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 0,
                                               D3D10_INPUT_PER_VERTEX_DATA, 0};
    D3D10_SAMPLER_DESC sampler = {};
    D3D10_BUFFER_DESC buffer = {};

    IFC(pDevice->CreateVertexShader(g_rgbVSQuad, sizeof(g_rgbVSQuad), &m_pVertexShader), 42211);
    IFC(pDevice->CreateInputLayout(&position, 1, g_rgbVSQuad, sizeof(g_rgbVSQuad), &m_pInputLayout), 42212);
    for (UINT i = 0; i < FilterEffectShader::Count; ++i)
        IFC(pDevice->CreatePixelShader(c_rgPixelShaders[i].pb, c_rgPixelShaders[i].cb, &m_rgpPixelShaders[i]), 42213);

    for (UINT i = 0; i < c_cFilterEffectCompositeModes; ++i)
    {
        D3D10_BLEND_DESC desc = {};
        desc.BlendEnable[0] = TRUE;
        desc.SrcBlend = c_rgCompositeBlends[i].source;
        desc.DestBlend = c_rgCompositeBlends[i].destination;
        desc.BlendOp = D3D10_BLEND_OP_ADD;
        desc.SrcBlendAlpha = c_rgCompositeBlends[i].sourceAlpha;
        desc.DestBlendAlpha = c_rgCompositeBlends[i].destinationAlpha;
        desc.BlendOpAlpha = D3D10_BLEND_OP_ADD;
        desc.RenderTargetWriteMask[0] = D3D10_COLOR_WRITE_ENABLE_ALL;
        IFC(pDevice->CreateBlendState(&desc, &m_rgpBlendStates[i]), 42214);
    }

    sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D10_TEXTURE_ADDRESS_CLAMP;
    sampler.MaxLOD = D3D10_FLOAT32_MAX;
    sampler.ComparisonFunc = D3D10_COMPARISON_NEVER;
    sampler.Filter = D3D10_FILTER_MIN_MAG_MIP_POINT;
    IFC(pDevice->CreateSamplerState(&sampler, &m_rgpSamplers[0]), 42215);
    sampler.Filter = D3D10_FILTER_MIN_MAG_MIP_LINEAR;
    IFC(pDevice->CreateSamplerState(&sampler, &m_rgpSamplers[1]), 42216);

    buffer.Usage = D3D10_USAGE_DEFAULT;
    buffer.BindFlags = D3D10_BIND_CONSTANT_BUFFER;
    buffer.ByteWidth = sizeof(FilterEffectConstants);
    IFC(pDevice->CreateBuffer(&buffer, nullptr, &m_pConstants), 42217);
    buffer.ByteWidth = c_cFilterEffectTableEntries * 4 * sizeof(float);
    IFC(pDevice->CreateBuffer(&buffer, nullptr, &m_pTable), 42218);

Cleanup:
    return hr;
}

// The quad covers rcTarget in clip space; the scissor keeps the pixels to it. The pipeline's cached state is set through
// the state manager, so that the Windows 7 pipeline's next draw sets what it needs again; the constant buffers are at
// slots 1 and 2, which the pipeline does not use, and the inputs are unbound after (an input may be the next pass's
// target).
HRESULT CHwFilterEffectShaders::Draw(const FilterEffectPass &pass, const FilterEffectConstants &constants,
                                     ID3D10ShaderResourceView *const (&rgpInputs)[2], UINT cxTarget, UINT cyTarget)
{
    ID3D10Device1 *pDevice = m_pDevice->GetD3DDeviceNoRef();
    CHwRenderStateManager *pManager = m_pDevice->GetRenderStateManager();
    const CMILSurfaceRect rcClip(pass.rcTarget.left, pass.rcTarget.top, pass.rcTarget.right, pass.rcTarget.bottom);
    HRESULT hr = m_pDevice->SetClipRect(&rcClip);
    if (hr == WGXHR_CLIPPEDTOEMPTY)
        return S_OK;
    if (FAILED(hr))
        return TraceHR(hr, 42221);

    pDevice->UpdateSubresource(m_pConstants, 0, nullptr, &constants, 0, 0);
    if (pass.pTable)
        pDevice->UpdateSubresource(m_pTable, 0, nullptr, pass.pTable, 0, 0);
    ID3D10Buffer *rgpBuffers[2] = {m_pConstants, m_pTable};
    pDevice->PSSetConstantBuffers(1, 2, rgpBuffers);

    if (pManager->GetInputLayout() != m_pInputLayout)
        pManager->ForceSetInputLayout(m_pInputLayout);
    if (pManager->GetVertexShader() != m_pVertexShader)
        pManager->ForceSetVertexShader(m_pVertexShader);
    if (pManager->GetPixelShader() != m_rgpPixelShaders[pass.shader])
        pManager->ForceSetPixelShader(m_rgpPixelShaders[pass.shader]);
    D3D10ShaderSamplersState samplers = {2, m_rgpSamplers};
    if (!pManager->GetSamplers().IsSameAs(samplers))
        pManager->ForceSetPSSamplers(&samplers);
    ID3D10BlendState *pBlend = m_rgpBlendStates[pass.compositeMode < c_cFilterEffectCompositeModes
                                                    ? pass.compositeMode
                                                    : c_filterEffectSourceCopy];
    if (pManager->m_pBlendState != pBlend || pManager->m_fBlendFactor)
        pManager->ForceSetBlendState(pBlend, nullptr);
    m_pDevice->SetD3DTexture(0, rgpInputs[0]);
    m_pDevice->SetD3DTexture(1, rgpInputs[1]);

    float left = 2.0f * pass.rcTarget.left / cxTarget - 1.0f;
    float right = 2.0f * pass.rcTarget.right / cxTarget - 1.0f;
    float top = 1.0f - 2.0f * pass.rcTarget.top / cyTarget;
    float bottom = 1.0f - 2.0f * pass.rcTarget.bottom / cyTarget;
    const float rgVertices[4][2] = {{left, top}, {right, top}, {left, bottom}, {right, bottom}};
    hr = m_pDevice->DrawPrimitiveUP(D3D10_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP, rgVertices, 4, sizeof(rgVertices[0]));

    m_pDevice->SetD3DTexture(0, static_cast<ID3D10ShaderResourceView *>(nullptr));
    m_pDevice->SetD3DTexture(1, static_cast<ID3D10ShaderResourceView *>(nullptr));
    if (FAILED(hr))
        return TraceHR(hr, 42222);
    return S_OK;
}
