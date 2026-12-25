#pragma once

// docs/CHwColorComponentSource.md: the colour source of the anti-aliasing blend: the vertex diffuse colour (the
// coverage) multiplies the pipeline's colour (CHwPipelineBuilder::Set_AAColorSource). One per device
// (CHwSurfaceRenderTargetSharedData +0xA80); it has no state and every method but GetSourceType is a no-op.

#include "CHwColorSource.h"

class CHwColorComponentSource : public CHwColorSource
{
public:
    static HRESULT Create(CHwColorComponentSource **const ppSource);

    // Vtable 0x7FF4E175C40 (the folded no-op slots return false, S_OK or nothing).
    TMILFlagsEnum<TypeFlagsEnum> GetSourceType() const override;
    bool IsOpaque() const override { return false; }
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
    void ResetForPipelineReuse() override {}
    HRESULT SendShaderData(CHwPipelineShader *pShader, CHwSurfaceRenderTarget *pTarget) override
    {
        UNREFERENCED_PARAMETER(pShader);
        UNREFERENCED_PARAMETER(pTarget);
        return S_OK;
    }

    CHwColorComponentSource() {}    // use Create
};
static_assert(sizeof(CHwColorComponentSource) == 0x10, "CHwColorComponentSource layout");
