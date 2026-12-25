#pragma once

// docs/CHwTVertexMappings.md: how a builder generates the vertex attributes the geometry does not supply: a constant
// colour, the position transform of precomputed vertices, one texture matrix per stage and the waffling per stage.

#include "CHwVertexBuffer.h"
#include "MILMatrix3x2.h"

template <class TVertex>
class CHwTVertexMappings
{
public:
    static const UINT c_cStages = TVertex::c_cUV;

    CHwTVertexMappings();

    HRESULT SetTextureMapping(DWORD dwStage, DWORD dwSourceCoordIndex, const MILMatrix3x2 *pmatDevicePointToTextureUV);
    HRESULT SetConstantMapping(MilVertexFormatAttribute mvfaDestination, const CHwConstantColorSource *pSource);
    void SetPositionTransform(const MILMatrix3x2 &matPositionTransform);
    HRESULT SetWaffling(DWORD dwStage, const CMilPointAndSizeF *pSubrect, WaffleModeFlags mode);

    MilVertexFormat m_mvfMapped;                        // +0x00 the attributes given here (MILVFAttrZ, Diffuse, UVn)
    D3DCOLORVALUE m_colorStatic;                        // +0x04 the constant colour (not initialized)
    MILMatrix3x2 m_matPos2DTransform;                   // +0x14 identity by default
    MILMatrix3x2 m_rgmatPointToUV[c_cStages];           // +0x2C device point to texture UV, per stage
    CMilPointAndSizeF m_rgSubrect[c_cStages];           // V2 +0x5C, V8 +0xEC the waffled stage's subrectangle
    DWORD m_rgWaffleMode[c_cStages];                    // V2 +0x7C, V8 +0x16C WaffleModeFlags
    bool m_fAnyWaffling;                                // V2 +0x84, V8 +0x18C
};
