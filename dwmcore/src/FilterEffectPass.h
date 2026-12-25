#pragma once

// docs/FilterEffects.md: OpenDWM's filter effects (docs/dcomp-plan.md D7d). A pass is one draw of an effect's pixel
// shader (shaders/FilterEffects.hlsl) into part of an intermediate, its inputs sampled from other bitmaps through maps
// from effect space (device pixels). CFilterEffectRenderer builds the passes of an effect graph; DrawFilterEffectPass
// has the render targets draw them, on the hardware through CHwFilterEffectShaders.

#include "dwmcore.h"

struct IMILBitmapSource;
struct IRenderTargetInternal;

// The pixel shaders, in the order CHwFilterEffectShaders makes them.
namespace FilterEffectShader
{
enum Enum
{
    Sample,             // input 0 as it is (composite, affine transform)
    ColorMatrix,        // colour matrix, hue rotation, saturation, linear transfer
    Brightness,
    TableTransfer,
    Blur,               // one direction of a Gaussian blur or a shadow
    Flood,
    Turbulence,
    Arithmetic,
    Blend,
    Gradient,           // a linear or radial gradient (CMilCompositionGradientDuce)
    Border,             // from here on 19041's effect graphs' (EffectGraph.cpp)
    Contrast,
    GammaTransfer,
    WhiteNoise,
    Lighting,
    SceneLight,         // a composition light on what a visual draws (Lighting.cpp)
    Count
};
}

// How a pass samples an input (the shaders' InputDesc flags).
namespace FilterEffectInputFlags
{
enum Enum : UINT
{
    Linear = 1,         // bilinear, else nearest
    Hard = 2,           // the input's edge is aliased, else bilinear blends it with the transparent outside
    Mirror = 4,         // the input mirrors at its edges
};
}

const UINT c_cFilterEffectParameters = 16;          // float4s of a shader's parameters
const UINT c_cFilterEffectTableEntries = 4096;      // float4s of its table: a constant buffer's most (64 KB)
const UINT c_filterEffectSourceCopy = 10;           // D2D1_COMPOSITE_MODE_SOURCE_COPY
const UINT c_cFilterEffectCompositeModes = 13;      // D2D1_COMPOSITE_MODE: SOURCE_OVER .. MASK_INVERT

// The shaders' constant buffer b1 (FilterEffects.hlsl's PassConstants).
struct FilterEffectInputConstants
{
    float mapU[4];      // the input's texel x at effect-space (x, y): dot(mapU.xyz, (x, y, 1))
    float mapV[4];
    float valid[4];     // the texels that hold the input: left, top, right, bottom
    float texelSize[4]; // 1 / the texture's width and height
    UINT flags[4];      // FilterEffectInputFlags
};

struct FilterEffectConstants
{
    float origin[4];    // the effect-space position of the target's pixel (0, 0)
    FilterEffectInputConstants inputs[2];
    float params[c_cFilterEffectParameters][4];
};
static_assert(sizeof(FilterEffectConstants) == 432, "FilterEffects.hlsl's PassConstants");

struct FilterEffectInput
{
    IMILBitmapSource *pBitmap;      // no reference; nullptr: transparent everywhere
    float rgMap[2][3];              // effect space to the bitmap's texels: u = m[0][0] x + m[0][1] y + m[0][2], v = m[1]...
    RECT rcValid;                   // the bitmap's texels that hold the input
    UINT flags;                     // FilterEffectInputFlags
};

struct FilterEffectPass
{
    FilterEffectShader::Enum shader;
    UINT compositeMode;             // how the shader's output combines with the target: a D2D1_COMPOSITE_MODE
    RECT rcTarget;                  // the target's pixels drawn
    POINT ptOrigin;                 // the effect-space position of the target's pixel (0, 0)
    UINT cInputs;
    FilterEffectInput rgInputs[2];
    float params[c_cFilterEffectParameters][4];
    const float (*pTable)[4];       // the shader's table, c_cFilterEffectTableEntries entries; nullptr: none
};

// The pass on every device target pTarget stands for: a meta target's sub-targets (CMetaRenderTarget), or a hardware
// target itself (CHwSurfaceRenderTarget). A target that draws nothing (the bounds pass, a dummy) ignores it.
HRESULT DrawFilterEffectPass(IRenderTargetInternal *pTarget, const FilterEffectPass &pass);

// pTarget's pixels rc, as far as it has them, into the corner of pCopy, an intermediate made on it: device target by device
// target.
HRESULT CopyTargetPixels(IRenderTargetInternal *pTarget, const RECT &rc, IRenderTargetInternal *pCopy);
