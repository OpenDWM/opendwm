#pragma once

// docs/CHwConstantColorSource.md: a colour source of one constant colour. The colour is a pixel-shader constant
// (SetColorValue) or, where the builder asks for it, a vertex attribute (the vertex builder's constant mapping) or a
// texture coordinate (a 1x1 CHwSolidColorTextureSource from the device's pool).
//
// Subclasses: CHwConstantMilColorFColorSource (a D3DCOLORVALUE), CHwConstantAlphaColorSource (white with an alpha,
// the effect list's alpha scale) and CHwConstantAlphaScalableColorSource (an alpha over another constant source).

#include "CHwColorSource.h"
#include "dwmcore.h"

class CD3DDeviceLevel1;
class CHwSolidColorTextureSource;

class CHwConstantColorSource : public CHwColorSource
{
    friend class CHwShaderPipelineBuilder;

public:
    // Vtable 0x7FF4E175E30.
    TMILFlagsEnum<TypeFlagsEnum> GetSourceType() const override;
    bool IsOpaque() const override;
    HRESULT SendVertexMapping(CHwVertexBuffer::Builder *pBuilder, MilVertexFormatAttribute mvfaLocation) override;
    HRESULT Realize() override;
    HRESULT SendDeviceStates(DWORD dwStage, DWORD dwSampler) override;
    void ResetForPipelineReuse() override;
    HRESULT SendShaderData(CHwPipelineShader *pShader, CHwSurfaceRenderTarget *pTarget) override;
    virtual void GetColor(D3DCOLORVALUE &color) const = 0;                                  // +0x60

protected:
    CHwConstantColorSource(CD3DDeviceLevel1 *pDevice);
    ~CHwConstantColorSource() override;

public:
    CD3DDeviceLevel1 *m_pDevice;                        // +0x10
    CHwSolidColorTextureSource *m_pColorTexture;        // +0x18 the 1x1 texture when mapped to texture coordinates
    DWORD m_hParameter;                                 // +0x20 the colour's PS register (0xFFFFFFFF = none)
};
static_assert(sizeof(CHwConstantColorSource) == 0x28, "CHwConstantColorSource layout");

// docs/CHwConstantMilColorFColorSource.md: a constant colour given as a D3DCOLORVALUE (CHwSolidBrush's base).
class CHwConstantMilColorFColorSource : public CHwConstantColorSource
{
public:
    void GetColor(D3DCOLORVALUE &color) const override;

    void SetColor(const D3DCOLORVALUE &color) { m_color = color; }

protected:
    CHwConstantMilColorFColorSource(CD3DDeviceLevel1 *pDevice) : CHwConstantColorSource(pDevice) {}

public:
    D3DCOLORVALUE m_color;                              // +0x28 (scRGB, not premultiplied)
};
static_assert(sizeof(CHwConstantMilColorFColorSource) == 0x38, "CHwConstantMilColorFColorSource layout");

// docs/CHwConstantAlphaColorSource.md: white with a constant alpha (the alpha-scale effect, the opacity of a primitive).
class CHwConstantAlphaColorSource : public CHwConstantColorSource
{
    friend class CHwPipelineBuilder;
    friend class CHwShaderPipelineBuilder;

public:
    // Vtable 0x7FF4E175EA0.
    void ResetForPipelineReuse() override;
    HRESULT SendShaderData(CHwPipelineShader *pShader, CHwSurfaceRenderTarget *pTarget) override;
    void GetColor(D3DCOLORVALUE &color) const override;

    float GetAlpha() const { return m_flAlpha; }

protected:
    CHwConstantAlphaColorSource(CD3DDeviceLevel1 *pDevice, float flAlpha);
    ~CHwConstantAlphaColorSource() override;

public:
    float m_flAlpha;                                    // +0x28
    DWORD m_hAlphaScaleRegister;                        // +0x2C the alpha's PS register (Mul_ConstAlpha)
};
static_assert(sizeof(CHwConstantAlphaColorSource) == 0x30, "CHwConstantAlphaColorSource layout");

// docs/CHwConstantAlphaScalableColorSource.md: an alpha (scalable by later alpha effects) over an optional constant
// source. Allocated from the pipeline's dispenser.
class CHwConstantAlphaScalableColorSource : public CHwConstantAlphaColorSource
{
public:
    static HRESULT Create(CD3DDeviceLevel1 *pDevice, float flAlpha, CHwConstantColorSource *pConstant,
                          CBufferDispenser *pBufferDispenser, CHwConstantAlphaScalableColorSource **const ppSource);

    // Vtable 0x7FF4E175F10.
    bool IsAlphaScalable() const override;
    void AlphaScale(float alpha) override;
    HRESULT SendShaderData(CHwPipelineShader *pShader, CHwSurfaceRenderTarget *pTarget) override;
    void GetColor(D3DCOLORVALUE &color) const override;

    // The deleting destructor gives the memory back to the dispenser (0x7FF4E0D7A90).
    static void __cdecl operator delete(void *pv);

private:
    CHwConstantAlphaScalableColorSource(CD3DDeviceLevel1 *pDevice, float flAlpha, CHwConstantColorSource *pConstant);
    ~CHwConstantAlphaScalableColorSource() override;

public:
    CHwConstantColorSource *m_pConstant;                // +0x30 AddRef'd (NULL: white)
};
static_assert(sizeof(CHwConstantAlphaScalableColorSource) == 0x38, "CHwConstantAlphaScalableColorSource layout");
