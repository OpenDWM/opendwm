#pragma once

// docs/CBlurEffect.md: the separable Gaussian blur of glass on the GPU (owned by CHwBlurShader). The first pass blurs
// horizontally from the source (a destination texture) into an accumulation texture a quarter as wide (m_uWidthDivisor),
// drawing up to 4 rectangles whose 8 texture coordinates are offset by the bilinear sample positions; the second pass
// draws the shape from the accumulation texture with the coordinates offset vertically (SetupVertexBuffer). The pixel shaders
// weight the 8 samples and blend in the glass colours. Pulled forward from layer 9 for the blur of layer 7b.

#include "CMILRefCountBase.h"
#include "CHw1DConvolutionFilterSampleCalculator.h"
#include "CHwTVertexBuffer.h"
#include "MilImaging.h"
#include "D2DVector3.h"
#include "TMilRect.h"
#include <d3d10_1.h>

class CD3DDeviceLevel1;
class CD3DSurface;
class CD3DVidMemOnlyTexture;
class CCapturedGlassColorizationParameters;
class MILMatrix3x2;

// The pass a call is for; only the horizontal first pass (0) is passed in the binary.
enum BlurDirection
{
    BlurDirection_Horizontal = 0,
    BlurDirection_Vertical = 1,     // (guess) never passed
};

class CBlurEffect : public CMILRefCountBase
{
public:
    static const UINT c_cMaxRects = 4;
    static const UINT c_cVerticesPerRect = 6;
    static const UINT c_cSamples = 8;
    static const UINT c_cBlurBufferCache = 4;

    struct BlurBufferSlot
    {
        CD3DVidMemOnlyTexture *pTexture;
        CD3DSurface *pSurface;
        UINT uWidth;
        UINT uHeight;
        DXGI_FORMAT fmt;
        ColorSpace colorSpace;
        DWORD dwLastUsed;       // GetTickCount
    };

    static HRESULT Create(CD3DDeviceLevel1 *pDevice, CBlurEffect **ppEffect);

    HRESULT SetupBlurBuffer(DXGI_FORMAT fmt, ColorSpace colorSpace, UINT uWidth, UINT uHeight);
    HRESULT SetupInitialState(float flSigma, const CCapturedGlassColorizationParameters *pColorization,
                              ID3D10ShaderResourceView *pSource);
    void AddRectForBlur(const CMilRectL &rcBuffer, const CMilRectF &rcTextureCoordinates);
    HRESULT BlurRectsIntoBuffer(BlurDirection direction, const CMILSurfaceRect *prgPieces, UINT cPieces);
    void GetBlurredResult(CD3DVidMemOnlyTexture **ppTexture);
    void SetupToBlurFromBuffer();
    // OpenDWM: frees the accumulation textures unused for ms milliseconds; false when none is left.
    bool ReleaseUnused(DWORD ms);
    HRESULT SetupVertexBuffer(const MILMatrix3x2 *pmatTransform, CHwVertexBuffer::Builder *pBuilder);

    CBlurEffect();      // use Create
    ~CBlurEffect() override;

private:
    void Init(CD3DDeviceLevel1 *pDevice);
    HRESULT GenerateGaussianSampleOffsetsAndWeights(float flSigma);
    void SetInitalAccumulationBufferDeviceState(ID3D10ShaderResourceView *pSource, CD3DSurface *pTarget);
    void SetCommonDeviceState();
    void SendSampleWeightsAndBlendColorToDevice(int cSamples, const CCapturedGlassColorizationParameters *pColorization);
    void CalculateAccumulationBufferMesh(const CMilRectL &rc, UINT uRect);
    void CalculateAccumulationBufferTextureCoordinates(const CMilRectF &rc, UINT uRect);
    void CalculateAccumulationBufferSampleCoordinates(BlurDirection direction, UINT cSamples);
    void SetAccumulationBufferMeshToOffsetedTextureCoordinates(int iSample, float flOffsetU, float flOffsetV);

public:
    CD3DVidMemOnlyTexture *m_pBufferTexture;        // +0x10 the accumulation texture (render target and resource)
    CD3DSurface *m_pBufferSurface;                  // +0x18 its level 0
    ID3D10VertexShader *m_pVertexShader;            // +0x20 the device's vertex shader 0 (AddRef'd)
    ID3D10PixelShader *m_pFirstPassPixelShader;     // +0x28 pixel shader 3
    ID3D10PixelShader *m_pSecondPassPixelShader;    // +0x30 pixel shader 5
    CD3DDeviceLevel1 *m_pDevice;                    // +0x38
    CD3DVertexXYZDUV8 m_rgVertices[c_cMaxRects * c_cVerticesPerRect];   // +0x40 the first pass's triangles
    BlurDirection m_direction;                      // +0x7C0 set to the first pass by BlurRectsIntoBuffer
    D2DVector2 m_rgBaseUV[c_cMaxRects * c_cVerticesPerRect];    // +0x7C4 the vertices' unoffset coordinates
    UINT m_uBufferWidth;                            // +0x884
    UINT m_uBufferHeight;                           // +0x888
    DXGI_FORMAT m_fmtBuffer;                        // +0x88C
    ColorSpace m_bufferColorSpace;                  // +0x890 also picks the glass colours (sRGB or scRGB)
    CHw1DConvolutionFilterSampleCalculator m_samples;   // +0x894
    BOOL m_fSamplesValid;                           // +0xBC4
    float m_flSigma;                                // +0xBC8 the samples' sigma
    UINT m_cRects;                                  // +0xBCC rectangles added since SetupInitialState
    // OpenDWM: small LRU cache of accumulation textures so alternating between desktop glass and window-backdrop
    // capture layers (e.g. UWP acrylic) reuses textures instead of calling CreateTexture2D every frame.
    // m_pBufferTexture / m_pBufferSurface mirror the active slot (non-owning; slots own the references).
    BlurBufferSlot m_rgBufferCache[c_cBlurBufferCache];
    // OpenDWM: how many times narrower than the source the accumulation texture is. 4 is Windows 7's look; 1 blurs at
    // full width. Nothing else knows the number.
    UINT m_uWidthDivisor;
    UINT m_uSourceWidth;        // OpenDWM: SetupBlurBuffer's
};
static_assert(offsetof(CBlurEffect, m_rgVertices) == 0x40, "CBlurEffect layout");
static_assert(offsetof(CBlurEffect, m_direction) == 0x7C0, "CBlurEffect layout");
static_assert(offsetof(CBlurEffect, m_uBufferWidth) == 0x884, "CBlurEffect layout");
static_assert(offsetof(CBlurEffect, m_samples) == 0x894, "CBlurEffect layout");
static_assert(offsetof(CBlurEffect, m_fSamplesValid) == 0xBC4, "CBlurEffect layout");
