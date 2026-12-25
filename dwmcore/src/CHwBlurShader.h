#pragma once

// docs/CHwBlurShader.md: the device's Gaussian blur shader (CHwSurfaceRenderTargetSharedData::GetHwGaussianBlurShader).
// BlurFirstStageIntoIntermediate runs the horizontal pass of up to 4 rectangles from a destination texture into the
// CBlurEffect's accumulation texture; the shape is then drawn through DrawHwVertexBuffer, whose one pass reads the
// accumulation texture with vertically offset coordinates (CreateCompatibleVertexBufferBuilder, SetupPassVirtual).

#include "CHwShader.h"
#include "CMILRefCountBase.h"
#include "MILMatrix3x2.h"
#include "MilImaging.h"
#include "D2DVector3.h"

class CBlurEffect;
class CCapturedGlassColorizationParameters;
class CD3DSurface;

// What the render target passes to the blur (0x30 bytes): the destination texture's surface and its mapping.
struct BlurParameters
{
    CD3DSurface *pSource;           // +0x00 the copy of the target (its shader-resource view is sampled)
    D2DVector2 vecOrigin;           // +0x08 the device position of the source's texel (0, 0)
    D2DVector2 vecTexelSize;        // +0x10 1 / the source's size
    MILMatrix3x2 matDeviceToBuffer; // +0x18 device to accumulation-texture coordinates, for the second pass
};
static_assert(sizeof(BlurParameters) == 0x30, "BlurParameters layout");

class CHwBlurShader : public CMILRefCountBase, public CHwShader
{
public:
    static HRESULT Create(CD3DDeviceLevel1 *pDevice, CHwBlurShader **ppShader);

    // CMILRefCountBase (vtable 0x7FF4E1763B8) and CHwShader (0x7FF4E1763D0, AddRef and Release adjusted).
    ULONG AddRef() override { return CMILRefCountBase::AddRef(); }
    // 0x7FF4E0B11AC CHwBlurShader::Release (a thunk to CMILRefCountBase::Release)
    ULONG Release() override { return CMILRefCountBase::Release(); }
    HRESULT CreateCompatibleVertexBufferBuilder(MilVertexFormat mvfIn, MilVertexFormatAttribute mvfaAntiAliasScaleLocation,
                                                CBufferDispenser *pBufferDispenser,
                                                CHwVertexBuffer::Builder **ppBuilder) override;
    HRESULT Begin(CHwSurfaceRenderTarget *pRenderTarget, const CMilRectL &rcRenderBounds, bool fZBufferEnabled) override;
    HRESULT End() override { return S_OK; }         // (folded: 0x7FF4E0B44A8)
    bool IsDiffuse() override { return false; }     // (folded: 0x7FF4E0B44A8)

    HRESULT BlurFirstStageIntoIntermediate(DXGI_FORMAT fmt, ColorSpace colorSpace, const CMILSurfaceRect *prgRects,
                                           const CCapturedGlassColorizationParameters *pColorization,
                                           const BlurParameters &parameters, CHwSurfaceRenderTarget *pRenderTarget,
                                           const CMILSurfaceRect *prgPieces, UINT cPieces);

    static const UINT c_uRadius = 7;        // ceil(6.9): how far a pixel's samples reach
    static const UINT c_cMaxPieces = 8;     // of BlurFirstStageIntoIntermediate

    CBlurEffect *GetBlurEffect() const { return m_pBlurEffect; }

    explicit CHwBlurShader(CD3DDeviceLevel1 *pDevice);  // use Create

protected:
    HRESULT SetupPassVirtual(IGeometryGenerator *pGeometryGenerator, CHwPipeline *pPipeline,
                             VertexType::Enum *pVertexType, UINT uPass) override;

private:
    ~CHwBlurShader() override;

    HRESULT Init();
    HRESULT SetupBuffers(DXGI_FORMAT fmt, ColorSpace colorSpace, UINT uWidth, UINT uHeight);

public:
    CBlurEffect *m_pBlurEffect;                 // +0x50
    CMilRectL m_rcRenderBounds;                 // +0x58 from Begin (not read)
    MILMatrix3x2 m_matDeviceToBuffer;           // +0x68 from the parameters
};
static_assert(offsetof(CHwBlurShader, m_pBlurEffect) == 0x50, "CHwBlurShader layout");
static_assert(offsetof(CHwBlurShader, m_matDeviceToBuffer) == 0x68, "CHwBlurShader layout");
static_assert(sizeof(CHwBlurShader) == 0x80, "CHwBlurShader layout");
