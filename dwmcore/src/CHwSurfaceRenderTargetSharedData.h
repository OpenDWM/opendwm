#pragma once

// docs/CHwSurfaceRenderTargetSharedData.md: what all HW render targets of a device share: the precompiled shaders,
// the blend, sampler and rasterizer states, the input layouts, the brush pools and the pipeline caches. A base of
// CD3DDeviceLevel1 (at device +0x18).
//
// Layer 7a: the layout, the state objects and the common shaders. The brush, colour-source, pipeline-shader and
// destination-texture parts come with layer 7b.

#include "CMILResourceIndex.h"
#include "CHwBrushPool.h"
#include "CHwSolidColorTextureSourcePool.h"
#include "CShape.h"
#include "Startup.h"
#include <d3d10_1.h>

class CD3DDeviceLevel1;
class CHwDestinationTexturePool;
class CHwShaderCache;
class CHwBlurShader;
class CHwColorComponentSource;
class CHwColorTransformColorSource;
class CMILBrushBitmap;
class CHwPipelineShader;
class CHwShader;
class CHwBrush;
class CHwBrushContext;
class CHwDestinationTexture;
class CHwSurfaceRenderTarget;
class CBrushRealizer;
class CMILBrush;
struct HwPipelineItem;
struct MilColorTransform;

// An input layout of g_rgVertexTypeInputLayouts (StateTables.inc).
struct D3D10InputLayoutData
{
    const D3D10_INPUT_ELEMENT_DESC *pElements;      // +0x00
    UINT cElements;                                 // +0x08
};

// The vertex types with an input layout (the index into g_rgVertexTypeInputLayouts and the device's layouts).
namespace VertexType
{
    enum Enum
    {
        XYZDUV2 = 0,        // CD3DVertexXYZDUV2, 32 bytes
        XYZDUV6 = 1,        // 64 bytes
        XYZDUV8 = 2,        // CD3DVertexXYZDUV8, 80 bytes
        XYZWDUV8 = 3,       // 84 bytes (3-D)
        Count = 4,
    };
}

// The shared blend states (g_pBlendModes). Names (guess) from the descriptions: colour source, destination factors.
namespace BlendModeType
{
    enum Enum
    {
        Copy = 0,                   // blending off (ONE, ZERO)
        SourceOver = 1,             // ONE, INV_SRC_ALPHA (premultiplied)
        Text = 2,                   // BLEND_FACTOR, INV_SRC_COLOR (CD3DRenderState's text presets)
        CopyAdd = 3,                // ONE, ONE (blending off in the original; InitStateObjects turns it on)
        AlphaMask = 4,              // ZERO, SRC_ALPHA
        DestinationOver = 5,        // INV_DEST_ALPHA, ONE
        Erase = 6,                  // ZERO, INV_SRC_ALPHA
        SourceOverNonPremultiplied = 7, // SRC_ALPHA, INV_SRC_ALPHA
        InverseAlphaMask = 8,       // INV_SRC_ALPHA, SRC_ALPHA
        Invert = 9,                 // INV_DEST_COLOR, SRC_ALPHA (alpha: INV_SRC_ALPHA, SRC_ALPHA)
        // OpenDWM: DirectComposition's composite modes, 10240's blend states 21 and 22 (g_rgBlendModes, chosen by
        // MilCompositingModeToBlendMode 0x1800FF504).
        DCompDestinationInvert = 10,    // INV_DEST_COLOR, INV_SRC_ALPHA (alpha: ZERO, ONE)
        DCompMinBlend = 11,         // MIN of the colours, alpha not written
        // OpenDWM: SourceOverNonPremultiplied without writing alpha (CHwSurfaceRenderTarget::EndLayerInternal).
        SourceOverNonPremultipliedColor = 12,   // SRC_ALPHA, INV_SRC_ALPHA, alpha not written
    };
}

const UINT c_cBlendModes = 10;              // the original's (g_pBlendModes)
const UINT c_cOpenDwmBlendModes = 3;        // OpenDWM's, after them
const UINT c_cSamplerModes = 8;
const UINT c_cRasterizerModes = 4;

extern const D3D10_SAMPLER_DESC g_pSamplerModes[c_cSamplerModes];          // 0x7FF4E18F4B0
extern const D3D10_BLEND_DESC g_pBlendModes[c_cBlendModes];                // 0x7FF4E18F650
extern const D3D10_RASTERIZER_DESC g_pRasterizerModes[c_cRasterizerModes];  // 0x7FF4E18F900
extern const D3D10InputLayoutData g_rgVertexTypeInputLayouts[VertexType::Count];       // 0x7FF4E18F470
extern const UINT g_rgVertexTypeInputLayoutShaderEntries[VertexType::Count];           // 0x7FF4E18F9A0

class CHwSurfaceRenderTargetSharedData : public CMILResourceIndex
{
public:
    void ResetPerPrimitiveResourceUsage();

    ID3D10BlendState *GetBlendState(UINT mode) const
    {
        return mode < c_cBlendModes ? m_rgpBlendStates[mode] : m_rgpOpenDwmBlendStates[mode - c_cBlendModes];
    }
    ID3D10SamplerState *GetSamplerState(UINT mode) const { return m_rgpSamplerStates[mode]; }
    ID3D10RasterizerState *GetRasterizerState(UINT mode) const { return m_rgpRasterizerStates[mode]; }
    ID3D10InputLayout *GetInputLayout(UINT type) const { return m_rgpInputLayouts[type]; }
    // The cached precompiled shaders (NULL until loaded).
    ID3D10VertexShader *GetCachedVertexShader(UINT index) const { return m_rgpVertexShaders[index]; }
    ID3D10PixelShader *GetCachedPixelShader(UINT index) const { return m_rgpPixelShaders[index]; }

    HRESULT LoadVertexShaderFromPrecompiledEntry(DWORD index, ID3D10VertexShader **ppShader);
    HRESULT LoadPixelShaderFromPrecompiledEntry(DWORD index, ID3D10PixelShader **ppShader);

    HRESULT GetHwShaderCache(CHwShaderCache **ppCache);
    HRESULT DerivePipelineShader(const HwPipelineItem *rgItems, UINT cItems, VertexType::Enum vertexType,
                                 CHwPipelineShader **ppShader);
    HRESULT GetHwColorTransform(const MilColorTransform &transform, CHwColorTransformColorSource **ppSource);
    void GetColorComponentSource(CHwColorComponentSource **ppSource);
    HRESULT DeriveHWBrush(CMILBrush *pBrush, const CHwBrushContext &context, CHwBrush **ppHwBrush);
    HRESULT DeriveHWShader(CBrushRealizer *pRealizer, const CHwBrushContext &context, CHwShader **ppShader);
    HRESULT GetHwDestinationTexture(CHwSurfaceRenderTarget *pRenderTarget, const CMILSurfaceRect &rcDestRect,
                                    const CMILSurfaceRect *prgSubDestRects, UINT cSubDestRects, UINT uInflateX,
                                    UINT uInflateY, UINT uAlignment, CHwDestinationTexture **ppTexture);
    HRESULT GetHwGaussianBlurShader(CHwBlurShader **ppShader);
    HRESULT GetScratchDrawBitmapBrushNoAddRef(CMILBrushBitmap **ppBrush);

protected:
    CHwSurfaceRenderTargetSharedData();
    ~CHwSurfaceRenderTargetSharedData();

    HRESULT InitSharedData(CD3DDeviceLevel1 *pDevice);

private:
    HRESULT GetCachedBrush(CMILBrush *pBrush, const CHwBrushContext &context, CHwBrush **ppHwBrush);
    HRESULT InitColorComponentSource();
    HRESULT InitStateObjects();
    HRESULT InitCommonShaders();

public:
    CHwBrushPool m_brushPool;                                       // +0x08
    CHwDestinationTexturePool *m_pDestinationTexturePool;           // +0x20
    CHwShaderCache *m_pShaderCache;                                 // +0x28 GetHwShaderCache (layer 7b)
    ID3D10VertexShader *m_rgpVertexShaders[c_cVertexShaders];       // +0x30 g_rgVertexShaders, loaded on demand
    ID3D10PixelShader *m_rgpPixelShaders[c_cPixelShaders];          // +0x1A0 g_rgPixelShaders, loaded on demand
    CHwBlurShader *m_pBlurShader;                                   // +0xA70 GetHwGaussianBlurShader (layer 7b)
    void *m_pReservedA78;                                           // +0xA78 only zeroed and released
    CHwColorComponentSource *m_pColorComponentSource;               // +0xA80
    // OpenDWM: BlendModeType's states past the original's, in bytes the original does not use.
    ID3D10BlendState *m_rgpOpenDwmBlendStates[c_cOpenDwmBlendModes];  // +0xA88
    BYTE m_reservedAA0[0x8];                                        // +0xAA0 not used
    ID3D10BlendState *m_rgpBlendStates[c_cBlendModes];              // +0xAA8
    ID3D10SamplerState *m_rgpSamplerStates[c_cSamplerModes];        // +0xAF8
    ID3D10RasterizerState *m_rgpRasterizerStates[c_cRasterizerModes];   // +0xB38
    ID3D10InputLayout *m_rgpInputLayouts[VertexType::Count];        // +0xB58
    CShape m_rgScratchShapes[3];                                    // +0xB78 (layer 7b)
    CMILBrushBitmap *m_pScratchDrawBitmapBrush;                     // +0xEF0 (layer 7b)
    DynArrayImpl<0> m_reservedArray0;                               // +0xEF8 (layer 7b)
    DynArrayImpl<0> m_reservedArray1;                               // +0xF18 (layer 7b)
    CHwSolidColorTextureSourcePool m_solidColorTextureSourcePool;   // +0xF38
    void *m_pReservedF68;                                           // +0xF68 only zeroed and released
    CHwColorTransformColorSource *m_pColorTransformSource;          // +0xF70 (layer 7b)
    CD3DDeviceLevel1 *m_pDevice;                                    // +0xF78
};
static_assert(offsetof(CHwSurfaceRenderTargetSharedData, m_brushPool) == 0x08, "CHwSurfaceRenderTargetSharedData layout");
static_assert(offsetof(CHwSurfaceRenderTargetSharedData, m_rgpVertexShaders) == 0x30, "CHwSurfaceRenderTargetSharedData layout");
static_assert(offsetof(CHwSurfaceRenderTargetSharedData, m_rgpPixelShaders) == 0x1A0, "CHwSurfaceRenderTargetSharedData layout");
static_assert(offsetof(CHwSurfaceRenderTargetSharedData, m_pBlurShader) == 0xA70, "CHwSurfaceRenderTargetSharedData layout");
static_assert(offsetof(CHwSurfaceRenderTargetSharedData, m_rgpBlendStates) == 0xAA8, "CHwSurfaceRenderTargetSharedData layout");
static_assert(offsetof(CHwSurfaceRenderTargetSharedData, m_rgpInputLayouts) == 0xB58, "CHwSurfaceRenderTargetSharedData layout");
static_assert(offsetof(CHwSurfaceRenderTargetSharedData, m_rgScratchShapes) == 0xB78, "CHwSurfaceRenderTargetSharedData layout");
static_assert(offsetof(CHwSurfaceRenderTargetSharedData, m_solidColorTextureSourcePool) == 0xF38, "CHwSurfaceRenderTargetSharedData layout");
static_assert(offsetof(CHwSurfaceRenderTargetSharedData, m_pDevice) == 0xF78, "CHwSurfaceRenderTargetSharedData layout");
static_assert(sizeof(CHwSurfaceRenderTargetSharedData) == 0xF80, "CHwSurfaceRenderTargetSharedData layout");
