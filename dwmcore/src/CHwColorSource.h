#pragma once

// docs/CHwColorSource.md: the base of the HW colour sources, the inputs of a pipeline item (constant colours,
// textures, the colour transform and the component source). Each item's source maps itself into the vertex builder
// (SendVertexMapping), realizes its device resources (Realize), binds them (SendDeviceStates) and uploads its shader
// constants (SendShaderData).

#include "CMILRefCountBase.h"
#include "CHwVertexBuffer.h"
#include "PixelFormat.h"

class CHwPipelineShader;
class CHwSurfaceRenderTarget;

class CHwColorSource : public CMILRefCountBase
{
public:
    // GetSourceType's flags (WPF names but the last).
    enum TypeFlagsEnum
    {
        Constant = 0x1,         // a constant colour (CHwConstantColorSource; | Texture when it maps through a texture)
        Texture = 0x2,          // a texture (CHwTexturedColorSource)
        Programmatic = 0x4,     // CHwColorComponentSource
        ColorTransform = 0x8,   // CHwColorTransformColorSource (guess: name)
    };

    // Vtable slots after CMILRefCountBase's (the subclasses' tables, e.g. CHwConstantColorSource 0x7FF4E175E30).
    virtual TMILFlagsEnum<TypeFlagsEnum> GetSourceType() const = 0;                         // +0x18
    virtual bool IsOpaque() const = 0;                                                      // +0x20
    virtual bool IsAlphaScalable() const { return false; }                                  // +0x28
    virtual void AlphaScale(float alpha) { UNREFERENCED_PARAMETER(alpha); }                 // +0x30
    virtual HRESULT SendVertexMapping(CHwVertexBuffer::Builder *pBuilder,
                                      MilVertexFormatAttribute mvfaLocation) = 0;           // +0x38
    virtual HRESULT Realize() = 0;                                                          // +0x40
    virtual HRESULT SendDeviceStates(DWORD dwStage, DWORD dwSampler) = 0;                   // +0x48
    virtual void ResetForPipelineReuse() = 0;                                               // +0x50
    virtual HRESULT SendShaderData(CHwPipelineShader *pShader, CHwSurfaceRenderTarget *pTarget) = 0;  // +0x58
};
static_assert(sizeof(CHwColorSource) == 0x10, "CHwColorSource layout");
