#pragma once

// docs/CHwRenderStateManager.md: the cache of the device's D3D10 pipeline state. The Force* setters call D3D10 and
// remember the new state (AddRef'd); callers compare with the cached state first and call them only on a change.
// It also keeps the vertex and pixel shader constants (uploaded by UpdateConstantBuffers) and the 2-D and 3-D
// transforms.

#include "CMILRefCountBase.h"
#include "D2DMatrix.h"
#include <d3d10_1.h>

class CMILMatrix;

template <UINT cMax, typename T>
struct D3D10ArrayState
{
    UINT count;                 // +0x00
    T *const *ppEntries;        // +0x08

    template <typename U>
    bool IsSameAs(const U &other) const
    {
        if (count != other.count)
            return false;
        for (UINT i = 0; i < count; i++)
        {
            if (ppEntries[i] != other.ppEntries[i])
                return false;
        }
        return true;
    }
};

// The states as the callers pass them (a count and an array of views or samplers).
typedef D3D10ArrayState<4, ID3D10ShaderResourceView> D3D10ShaderResourcesState;
typedef D3D10ArrayState<4, ID3D10SamplerState> D3D10ShaderSamplersState;
typedef D3D10ArrayState<1, ID3D10RenderTargetView> D3D10RenderTargetsState;

struct D3D10VertexBufferState
{
    ID3D10Buffer *pBuffer;      // +0x00
    UINT stride;                // +0x08
    UINT offset;                // +0x0C

    bool operator==(const D3D10VertexBufferState &o) const
    {
        return pBuffer == o.pBuffer && stride == o.stride && offset == o.offset;
    }
};

struct D3D10IndexBufferState
{
    ID3D10Buffer *pBuffer;      // +0x00
    DXGI_FORMAT format;         // +0x08
    UINT offset;                // +0x0C

    bool operator==(const D3D10IndexBufferState &o) const
    {
        return pBuffer == o.pBuffer && format == o.format && offset == o.offset;
    }
};

class CHwRenderStateManager : public CMILRefCountBase
{
    friend class CD3DRenderState;
    friend class CD3DDeviceLevel1;

public:
    // Vtable 0x7FF4E176330.
    static HRESULT Create(ID3D10Device *pDevice, DWORD cMaxStages, int iUnused, CHwRenderStateManager **ppManager);

    void SetDefaultState();
    void UpdateConstantBuffers();
    void SetViewport(const MilPointAndSizeL *pViewport);
    void SetVertexShaderConstantF(UINT index, const float *pValues, UINT cRegisters);
    void SetPixelShaderConstantF(UINT index, const float *pValues, UINT cRegisters);
    void Define2DTransforms(const D2DMatrix *pSurfaceToClip);
    void Define3DTransforms(const CMILMatrix *pWorld, const CMILMatrix *pView, const D2DMatrix *pProjection,
                            const D2DMatrix &homogeneousToDevice, const D2DMatrix *pDeviceToClip);
    void Set2DTransformForVertexShader(UINT uRegister);
    void Set3DTransformForVertexShader(UINT uRegister);

    // The cached state, for the callers' comparisons.
    ID3D10RasterizerState *GetRasterizerState() const { return m_pRasterizerState; }
    ID3D10InputLayout *GetInputLayout() const { return m_pInputLayout; }
    ID3D10VertexShader *GetVertexShader() const { return m_pVertexShader; }
    ID3D10PixelShader *GetPixelShader() const { return m_pPixelShader; }
    const D3D10VertexBufferState &GetStreamSource() const { return m_streamSource; }
    const D3D10IndexBufferState &GetIndices() const { return m_indices; }
    const MilPointAndSizeL &GetScissorRect() const { return m_rcScissor; }
    const MilPointAndSizeL &GetViewport() const { return m_rcViewport; }
    const D3D10ShaderResourcesState &GetShaderResources() const { return m_shaderResources; }
    const D3D10ShaderSamplersState &GetSamplers() const { return m_samplers; }
    const D3D10RenderTargetsState &GetRenderTargets() const { return m_renderTargets; }

    void ForceSetScissorRect(const MilPointAndSizeL *prc);
    void ForceSetPixelShader(ID3D10PixelShader *pShader);
    void ForceSetVertexShader(ID3D10VertexShader *pShader);
    void ForceSetBlendState(ID3D10BlendState *pState, const D3DCOLORVALUE *pBlendFactor);
    void ForceSetStreamSource(const D3D10VertexBufferState *pState);
    void ForceSetIndices(const D3D10IndexBufferState *pState);
    void ForceSetPSSamplers(const D3D10ShaderSamplersState *pState);
    void ForceSetRenderTargets(const D3D10RenderTargetsState *pState);
    void ForceSetInputLayout(ID3D10InputLayout *pLayout);
    void ForceSetRasterizerState(ID3D10RasterizerState *pState);
    void PSSetShaderResources(const D3D10ShaderResourcesState *pState);

    CHwRenderStateManager();       // use Create
    ~CHwRenderStateManager() override;

private:
    HRESULT Init(ID3D10Device *pDevice, DWORD cMaxStages, int iUnused);
    void ReleaseD3DResources(BOOL fReleaseDevice, BOOL fReleaseConstantBuffers);
    void Check2DTransformInVertexShader(UINT index, UINT cRegisters);

public:
    ID3D10Device *m_pDevice;                                // +0x10
    ID3D10RasterizerState *m_pRasterizerState;              // +0x18
    ID3D10InputLayout *m_pInputLayout;                      // +0x20
    ID3D10VertexShader *m_pVertexShader;                    // +0x28
    ID3D10PixelShader *m_pPixelShader;                      // +0x30
    D3D10ShaderResourcesState m_shaderResources;            // +0x38 (entries: m_rgpShaderResources)
    ID3D10ShaderResourceView *m_rgpShaderResources[4];      // +0x48
    D3D10ShaderSamplersState m_samplers;                    // +0x68 (entries: m_rgpSamplers)
    ID3D10SamplerState *m_rgpSamplers[4];                   // +0x78
    D3D10RenderTargetsState m_renderTargets;                // +0x98 (entries: m_rgpRenderTargets)
    ID3D10RenderTargetView *m_rgpRenderTargets[1];          // +0xA8
    ID3D10BlendState *m_pBlendState;                        // +0xB0
    BOOL m_fBlendFactor;                                    // +0xB8
    D3DCOLORVALUE m_blendFactor;                            // +0xBC
    D3D10VertexBufferState m_streamSource;                  // +0xD0 (the buffer is AddRef'd)
    D3D10IndexBufferState m_indices;                        // +0xE0 (the buffer is AddRef'd)
    ID3D10Buffer *m_pVertexConstantBuffer;                  // +0xF0 208 bytes
    ID3D10Buffer *m_pPixelConstantBuffer;                   // +0xF8 176 bytes
    MilPointAndSizeL m_rcScissor;                           // +0x100
    MilPointAndSizeL m_rcViewport;                          // +0x110
    DWORD m_cMaxStages;                                     // +0x120 Init's argument, then 4 (SetDefaultState)
    DWORD m_dwReserved124;                                  // +0x124 4 (SetDefaultState), not read
    D2DMatrix m_matSurfaceToClip;                           // +0x128 Define2DTransforms
    UINT m_u2DTransformRegister;                            // +0x168 where Set2DTransformForVertexShader put it
    BOOL m_f2DTransformSet;                                 // +0x16C the vertex constants hold m_matSurfaceToClip
    float m_rgVertexConstants[13][4];                       // +0x170
    float m_rgPixelConstants[11][4];                        // +0x240
    D2DMatrix m_matWorld;                                   // +0x2F0 Define3DTransforms
    D2DMatrix m_matView;                                    // +0x330
    D2DMatrix m_matProjectionToClip;                        // +0x370 projection x homogeneous-to-device x device-to-clip
    // TRUE, FALSE, or c_constantsUnknown after SetDefaultState: the buffer is not bound, and has other values.
    static const BOOL c_constantsUnknown = 2;
    BOOL m_fVertexConstantsDirty;                           // +0x3B0
    BOOL m_fPixelConstantsDirty;                            // +0x3B4
};
static_assert(offsetof(CHwRenderStateManager, m_shaderResources) == 0x38, "CHwRenderStateManager layout");
static_assert(offsetof(CHwRenderStateManager, m_samplers) == 0x68, "CHwRenderStateManager layout");
static_assert(offsetof(CHwRenderStateManager, m_renderTargets) == 0x98, "CHwRenderStateManager layout");
static_assert(offsetof(CHwRenderStateManager, m_pBlendState) == 0xB0, "CHwRenderStateManager layout");
static_assert(offsetof(CHwRenderStateManager, m_blendFactor) == 0xBC, "CHwRenderStateManager layout");
static_assert(offsetof(CHwRenderStateManager, m_streamSource) == 0xD0, "CHwRenderStateManager layout");
static_assert(offsetof(CHwRenderStateManager, m_pVertexConstantBuffer) == 0xF0, "CHwRenderStateManager layout");
static_assert(offsetof(CHwRenderStateManager, m_rcScissor) == 0x100, "CHwRenderStateManager layout");
static_assert(offsetof(CHwRenderStateManager, m_matSurfaceToClip) == 0x128, "CHwRenderStateManager layout");
static_assert(offsetof(CHwRenderStateManager, m_rgVertexConstants) == 0x170, "CHwRenderStateManager layout");
static_assert(offsetof(CHwRenderStateManager, m_rgPixelConstants) == 0x240, "CHwRenderStateManager layout");
static_assert(offsetof(CHwRenderStateManager, m_matWorld) == 0x2F0, "CHwRenderStateManager layout");
static_assert(offsetof(CHwRenderStateManager, m_fVertexConstantsDirty) == 0x3B0, "CHwRenderStateManager layout");
static_assert(sizeof(CHwRenderStateManager) == 0x3B8, "CHwRenderStateManager layout");
