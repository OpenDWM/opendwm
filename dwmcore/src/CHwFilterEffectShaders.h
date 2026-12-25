#pragma once

// docs/CHwFilterEffectShaders.md: OpenDWM's filter-effect shaders on one device (docs/FilterEffects.md; not in the
// original): the quad vertex shader and its input layout, a pixel shader per FilterEffectShader, a blend state per
// composite mode, the nearest and bilinear samplers and the two constant buffers. CD3DDeviceLevel1 makes it on first use
// (GetFilterEffectShaders); CHwSurfaceRenderTarget::DrawFilterEffectPass draws with it.

#include "CMILRefCountBase.h"
#include "FilterEffectPass.h"
#include <d3d10_1.h>

class CD3DDeviceLevel1;

class CHwFilterEffectShaders : public CMILRefCountBase
{
public:
    static HRESULT Create(CD3DDeviceLevel1 *pDevice, CHwFilterEffectShaders **ppShaders);

    // Draws a pass into the device's current render target (cxTarget x cyTarget): rcTarget's pixels, with the shader
    // and constants given, its inputs' views at t0 and t1 (nullptr: none), and the pass's table. The caller holds the
    // device and has made the target current (CHwSurfaceRenderTarget::SetAsRenderTarget).
    HRESULT Draw(const FilterEffectPass &pass, const FilterEffectConstants &constants,
                 ID3D10ShaderResourceView *const (&rgpInputs)[2], UINT cxTarget, UINT cyTarget);

    explicit CHwFilterEffectShaders(CD3DDeviceLevel1 *pDevice);     // use Create

private:
    ~CHwFilterEffectShaders() override;
    HRESULT Init();

    CD3DDeviceLevel1 *m_pDevice;                                // not referenced: the device owns this
    ID3D10VertexShader *m_pVertexShader;
    ID3D10InputLayout *m_pInputLayout;
    ID3D10PixelShader *m_rgpPixelShaders[FilterEffectShader::Count];
    ID3D10BlendState *m_rgpBlendStates[c_cFilterEffectCompositeModes];
    ID3D10SamplerState *m_rgpSamplers[2];                       // nearest, bilinear; both clamp
    ID3D10Buffer *m_pConstants;                                 // b1: FilterEffectConstants
    ID3D10Buffer *m_pTable;                                     // b2: c_cFilterEffectTableEntries float4s
};
