#pragma once

// docs/CHwShader.md: the base of the multi-pass HW "shaders" of the render target (the diffuse 3-D shader and the
// Gaussian blur): a list of passes, each set up by SetupPassVirtual and drawn from a vertex buffer
// (DrawHwVertexBuffer) or a 3-D mesh (DrawMesh3D).

#include "CHwSurfaceRenderTargetSharedData.h"
#include "CHwVertexBuffer.h"
#include "DynArray.h"
#include "TMilRect.h"

class CD3DDeviceLevel1;
class CHwSurfaceRenderTarget;
class CHwPipeline;
class CBufferDispenser;
class CMILMesh3D;
struct CContextState;
class IGeometryGenerator;

// One pass (8 bytes; the diffuse shader's pass is {1, 1}, the blur's {0, 0}; nothing reads them).
struct HwShaderPassInfo
{
    UINT uReserved0;
    UINT uReserved4;
};

class CHwShader
{
public:
    // Vtable 0x7FF4E17EE80 (all pure).
    virtual ULONG AddRef() = 0;                                                                 // +0x00
    virtual ULONG Release() = 0;                                                                // +0x08
    virtual HRESULT CreateCompatibleVertexBufferBuilder(MilVertexFormat mvfIn,
                                                        MilVertexFormatAttribute mvfaAntiAliasScaleLocation,
                                                        CBufferDispenser *pBufferDispenser,
                                                        CHwVertexBuffer::Builder **ppBuilder) = 0;  // +0x10
    virtual HRESULT Begin(CHwSurfaceRenderTarget *pRenderTarget, const CMilRectL &rcRenderBounds,
                          bool fZBufferEnabled) = 0;                                            // +0x18
    virtual HRESULT End() = 0;                                                                  // +0x20

protected:
    virtual HRESULT SetupPassVirtual(IGeometryGenerator *pGeometryGenerator, CHwPipeline *pPipeline,
                                     VertexType::Enum *pVertexType, UINT uPass) = 0;          // +0x28

public:
    // True for the diffuse shader, false for the blur; no caller in the binary (name (guess)).
    virtual bool IsDiffuse() = 0;                                                               // +0x30

    HRESULT DrawHwVertexBuffer(CD3DDeviceLevel1 *pDevice, CHwSurfaceRenderTarget *pRenderTarget,
                               IGeometryGenerator *pGeometryGenerator, CBufferDispenser *pBufferDispenser,
                               const CMilRectL &rcRenderBounds, int mvfIn, bool fZBufferEnabled);
    HRESULT DrawMesh3D(CD3DDeviceLevel1 *pDevice, CHwSurfaceRenderTarget *pRenderTarget, CMILMesh3D *pMesh,
                       const CMilRectL &rcRenderBounds, CContextState *pContextState, bool fZBufferEnabled);
    UINT GetNumPasses();

protected:
    CHwShader(CD3DDeviceLevel1 *pDevice);
    ~CHwShader() {}

    HRESULT AddPass(const HwShaderPassInfo &pass) { return m_rgPasses.Add(pass); }

private:
    HRESULT ShaderDrawMesh3D(CD3DDeviceLevel1 *pDevice, CHwSurfaceRenderTarget *pRenderTarget, const CMILMesh3D *pMesh,
                             CContextState *pContextState);

public:
    CD3DDeviceLevel1 *m_pDevice;                    // +0x08
    UINT m_cPasses;                                 // +0x10 1 (the pass list is not counted)
    DynArray<HwShaderPassInfo, 0> m_rgPasses;       // +0x18
    HwShaderPassInfo m_rgPassesInline[1];           // +0x38
};
static_assert(offsetof(CHwShader, m_pDevice) == 0x08, "CHwShader layout");
static_assert(offsetof(CHwShader, m_cPasses) == 0x10, "CHwShader layout");
static_assert(offsetof(CHwShader, m_rgPasses) == 0x18, "CHwShader layout");
static_assert(sizeof(CHwShader) == 0x40, "CHwShader layout");
