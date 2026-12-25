// docs/CDirect3DCaps.md

#include "CDirect3DCaps.h"
#include "D3DHelpers.h"

// 0x7FF4E0F894C CDirect3DCaps::CDirect3DCaps
CDirect3DCaps::CDirect3DCaps()
{
    m_cMaxPrimitives = 0xFFFF;
    m_luid.HighPart = 0;
    m_luid.LowPart = 0;
    m_uVertexShaderVersion = 0;
    m_uPixelShaderVersion = 0;
    m_uReserved10 = 0;
    m_featureLevel = 0;
    m_fCap18 = 0;
    m_fCap1C = 0;
    m_fCap20 = 0;
    m_cMaxTextureStages = 0;
    m_cMaxSimultaneousTextures = 0;
    m_uMaxTextureWidth = 0;
    m_uMaxTextureHeight = 0;
    m_fCap40 = 0;
    m_fCap44 = 0;
    m_fCap48 = 0;
    m_fCap4C = 0;
    m_fCap50 = 0;
}

// 0x7FF4E0F8C10 CDirect3DCaps::Initialize
// Feature level 9.1 and 9.2 devices whose limit is below 4096 get 4096 when a 2100-texel-wide texture can be created
// (the limit of 9.1/9.2 hardware that does more).
HRESULT CDirect3DCaps::Initialize(LUID luid, ID3D10Device1 *pDevice)
{
    UINT featureLevel = pDevice->GetFeatureLevel();
    m_luid = luid;

    if (featureLevel >= D3D10_FEATURE_LEVEL_9_1)
    {
        m_cMaxPrimitives = 0xFFFF;
        m_cMaxTextureStages = 8;
        m_uVertexShaderVersion = 2;
        m_uPixelShaderVersion = 2;
        m_uMaxTextureWidth = 2048;
        m_uMaxTextureHeight = 2048;
        m_cMaxSimultaneousTextures = 8;
    }
    if (featureLevel >= D3D10_FEATURE_LEVEL_9_3)
    {
        m_uMaxTextureWidth = 4096;
        m_uMaxTextureHeight = 4096;
        m_cMaxPrimitives = 0xFFFFF;
    }
    if (featureLevel >= D3D10_FEATURE_LEVEL_10_0)
    {
        m_cMaxPrimitives = 0x55555555;
        m_uVertexShaderVersion = 4;
        m_uPixelShaderVersion = 4;
        m_uMaxTextureWidth = 0x2000;
        m_uMaxTextureHeight = 0x2000;
    }

    if (m_uMaxTextureWidth < 0x1000)
    {
        ID3D10Texture2D *pTexture = nullptr;
        D3D10_TEXTURE2D_DESC desc;
        PopulateSurfaceDesc(2100, 1, DXGI_FORMAT_R8_UNORM, D3D10_USAGE_DEFAULT, D3D10_BIND_SHADER_RESOURCE, 0, &desc);
        if (SUCCEEDED(pDevice->CreateTexture2D(&desc, nullptr, &pTexture)))
        {
            m_uMaxTextureWidth = 4096;
            m_uMaxTextureHeight = 4096;
        }
        if (pTexture)
            pTexture->Release();
    }

    m_uReserved10 = 0;
    m_fCap40 = 0;
    m_fCap44 = 0;
    m_fCap48 = 0;
    m_fCap4C = 0;
    m_fCap50 = 0;
    m_featureLevel = featureLevel;
    m_fCap18 = 1;
    m_fCap1C = 1;
    m_fCap20 = 1;
    return S_OK;
}
