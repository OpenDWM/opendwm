#pragma once

// docs/CHwTexturedColorSource.md: the base of the texture colour sources (bitmaps, gradients, solid-colour textures,
// destination textures): the sampler (filter and address modes), the texture-coordinate transform and its shader
// registers.

#include "CBaseMatrix.h"
#include "CHwColorSource.h"
#include "D3DHelpers.h"
#include "D2DVector3.h"
#include "MILMatrix3x2.h"
#include "MilImaging.h"
#include "milcore.h"
#include <d3d10_1.h>

class CD3DDeviceLevel1;

// The transform from a bitmap's texels to the space its brush is defined in (64 bytes; CHwBrushContext,
// CMILBrushBitmap).
struct BitmapToXSpaceTransform
{
    CBaseMatrix matBitmapSpaceToXSpace;     // +0x00
};
static_assert(sizeof(BitmapToXSpaceTransform) == 0x40, "BitmapToXSpaceTransform layout");

// The sampler filter (the m_filterMode values): 1 point, 2 linear, 3 trilinear; anisotropic takes the device's value
// (CD3DDeviceLevel1 +0x1218). Only point sampling picks the point sampler states (GetSamplerModeType).
namespace TextureFilterMode
{
    enum Enum
    {
        None = 0,
        Point = 1,
        Linear = 2,
        TriLinear = 3,
    };
}

class CHwTexturedColorSource : public CHwColorSource
{
    friend class CHwShaderPipelineBuilder;

public:
    // Vtable 0x7FF4E175BE0 (IsOpaque and Realize are pure).
    TMILFlagsEnum<TypeFlagsEnum> GetSourceType() const override;
    HRESULT SendVertexMapping(CHwVertexBuffer::Builder *pBuilder, MilVertexFormatAttribute mvfaLocation) override;
    HRESULT SendDeviceStates(DWORD dwStage, DWORD dwSampler) override;
    void ResetForPipelineReuse() override;
    HRESULT SendShaderData(CHwPipelineShader *pShader, CHwSurfaceRenderTarget *pTarget) override;

    HRESULT SendDeviceStates(DWORD dwStage, DWORD dwSampler, DWORD dwSamplerState);

    static HRESULT MVFAttrToCoordIndex(MilVertexFormatAttribute mvfa, DWORD *pdwCoordIndex);

    const MILMatrix3x2 &GetXSpaceToTextureUV() const { return m_matXSpaceToTextureUV; }

protected:
    CHwTexturedColorSource(CD3DDeviceLevel1 *pDevice);
    ~CHwTexturedColorSource() override;

    void SetFilterMode(MilBitmapInterpolationMode::Enum interpolationMode, const D2DVector2 *pvecSuperSampleStep);
    void SetWrapModes(D3D10_TEXTURE_ADDRESS_MODE addressU, D3D10_TEXTURE_ADDRESS_MODE addressV);
    void SetFilterAndWrapModes(MilBitmapInterpolationMode::Enum interpolationMode, D3D10_TEXTURE_ADDRESS_MODE addressU,
                               D3D10_TEXTURE_ADDRESS_MODE addressV, const D2DVector2 *pvecSuperSampleStep);
    static void ConvertWrapModeToTextureAddressModes(MilBitmapWrapMode::Enum wrapMode,
                                                     D3D10_TEXTURE_ADDRESS_MODE *pAddressU,
                                                     D3D10_TEXTURE_ADDRESS_MODE *pAddressV);
    HRESULT CalcTextureTransform(const BitmapToXSpaceTransform *pBitmapToXSpace, UINT uTextureWidth,
                                 UINT uTextureHeight);

public:
    CD3DDeviceLevel1 *m_pDevice;                            // +0x10
    DWORD m_filterMode;                                     // +0x18 TextureFilterMode (or the device's anisotropic mode)
    D3D10_TEXTURE_ADDRESS_MODE m_addressU;                  // +0x1C
    D3D10_TEXTURE_ADDRESS_MODE m_addressV;                  // +0x20
    bool m_fNoVertexMapping;                                // +0x24 SendVertexMapping had no builder (guess: name)
    DWORD m_hTextureTransform;                              // +0x28 the UV transform's VS registers (TransformStageUV)
    DWORD m_hSuperSampleStep;                               // +0x2C the super-sample step's VS register
    D2DVector2 m_vecSuperSampleStep;                        // +0x30 (0, 0): no super-sampling
    MILMatrix3x2 m_matXSpaceToTextureUV;                    // +0x38
    TMILFlagsEnum<MilSourceModification::FlagsEnum> m_sourceModifications;     // +0x50 RemoveAlpha: drawn opaque
    bool m_fPremultiplied;                                  // +0x54 (guess: name) true
    ColorSpace m_colorSpace;                                // +0x58 the texels' colour space (sRGB)
};
static_assert(offsetof(CHwTexturedColorSource, m_hTextureTransform) == 0x28, "CHwTexturedColorSource layout");
static_assert(offsetof(CHwTexturedColorSource, m_matXSpaceToTextureUV) == 0x38, "CHwTexturedColorSource layout");
static_assert(offsetof(CHwTexturedColorSource, m_colorSpace) == 0x58, "CHwTexturedColorSource layout");
static_assert(sizeof(CHwTexturedColorSource) == 0x60, "CHwTexturedColorSource layout");

