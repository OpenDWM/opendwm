#pragma once

// docs/CHwColorTransformColorSource.md: the colour-transform effect as a pipeline item: a 4x4 colour matrix and an
// offset row (the first four columns of the effect's 5x5 MilColorTransform), uploaded as shader constants. One per
// device (CHwSurfaceRenderTargetSharedData +0xF70, CHwSurfaceRenderTargetSharedData::GetHwColorTransform), its
// context replaced for each primitive.

#include "CHwColorSource.h"
#include "D2DMatrix.h"
#include "milcore.h"

class CHwColorTransformColorSource : public CHwColorSource
{
public:
    static HRESULT Create(CHwColorTransformColorSource **ppSource);

    // Vtable 0x7FF4E175CF0.
    TMILFlagsEnum<TypeFlagsEnum> GetSourceType() const override;
    bool IsOpaque() const override;
    bool IsAlphaScalable() const override { return true; }     // 0x7FF4E0BA48C (folded)
    void AlphaScale(float alpha) override;
    HRESULT SendVertexMapping(CHwVertexBuffer::Builder *pBuilder, MilVertexFormatAttribute mvfaLocation) override
    {
        UNREFERENCED_PARAMETER(pBuilder);
        UNREFERENCED_PARAMETER(mvfaLocation);
        return S_OK;
    }
    HRESULT Realize() override { return S_OK; }
    HRESULT SendDeviceStates(DWORD dwStage, DWORD dwSampler) override
    {
        UNREFERENCED_PARAMETER(dwStage);
        UNREFERENCED_PARAMETER(dwSampler);
        return S_OK;
    }
    void ResetForPipelineReuse() override;
    HRESULT SendShaderData(CHwPipelineShader *pShader, CHwSurfaceRenderTarget *pTarget) override;

    void SetContext(const MilColorTransform &transform);
    void SetTransformHandles(UINT hMatrix, UINT hOffset);

    CHwColorTransformColorSource();     // use Create

private:
    ~CHwColorTransformColorSource() override;

public:
    DWORD m_hMatrix;            // +0x10 the matrix's PS registers (4)
    DWORD m_hOffset;            // +0x14 the offset row's PS register
    D2DMatrix m_matColor;       // +0x18 rows 0-3, columns 0-3 of the MilColorTransform
    float m_rgOffset[4];        // +0x58 row 4, columns 0-3
};
static_assert(offsetof(CHwColorTransformColorSource, m_matColor) == 0x18, "CHwColorTransformColorSource layout");
static_assert(sizeof(CHwColorTransformColorSource) == 0x68, "CHwColorTransformColorSource layout");
