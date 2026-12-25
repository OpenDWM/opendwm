// docs/CMILLightAmbient.md, docs/CMILLightData.md

#include "CMILLight.h"
#include "CHwPipelineShader.h"
#include "PixelConvert.h"

// 0x7FF4E0E9034 CMILLightAmbient::Set
// Stores the colour converted to sRGB.
void CMILLightAmbient::Set(const D3DCOLORVALUE *pColor)
{
    m_color = Convert_MilColorF_scRGB_To_MilColorF_sRGB(pColor);
}

// 0x7FF4E171A9C CMILLightAmbient::SendShaderData
// The light times the material colour (the material's alpha unchanged) into the next float4 register.
HRESULT CMILLightAmbient::SendShaderData(CHwPipelineShader *pShader, const D3DCOLORVALUE &material, UINT &reg) const
{
    float value[4];
    value[0] = m_color.r * material.r;
    value[1] = material.g * m_color.g;
    value[2] = material.b * m_color.b;
    value[3] = material.a;
    pShader->SetFloat4(reg, value);
    ++reg;
    return S_OK;
}

// 0x7FF4E0C8DA8 CMILLightData::Reset
// The argument is not read in the binary.
void CMILLightData::Reset(bool fUnused)
{
    UNREFERENCED_PARAMETER(fUnused);
    m_ambient.a = 1.0f;
    m_reserved4 = 40.0f;
    m_reserved48[0] = 0.0f;
    m_reserved48[1] = 0.0f;
    m_reserved48[2] = 0.0f;
    m_ambient.r = 0.0f;
    m_ambient.g = 0.0f;
    m_ambient.b = 0.0f;
    m_fReserved1 = false;
    m_fReserved0 = false;
    m_reserved88 = 0;
    m_reservedA8 = 0;
    m_reservedB8 = -1;
    m_reserved54 = -FLT_MAX;
    m_reservedB0 = 0;
    m_reservedB4 = 0;
}

// 0x7FF4E0E8FB0 CMILLightData::AddAmbientLight
void CMILLightData::AddAmbientLight(const CMILLightAmbient *pLight)
{
    m_ambient.r = pLight->m_color.r + m_ambient.r;
    m_ambient.g = pLight->m_color.g + m_ambient.g;
    m_ambient.b = pLight->m_color.b + m_ambient.b;
}
