#pragma once

// docs/CHwPipelineShader.md: the compiled shader pair of a pipeline (one of the precompiled vertex/pixel shader
// entries, chosen by CHwSurfaceRenderTargetSharedData::DerivePipelineShader) with the constant types of its items'
// fragments. Cached per item list in the device's CHwShaderCache. The colour sources upload their constants through
// SetFloat4 / SetMatrix3x2 / SetMatrix4x4; a register index with the high bit set is a pixel-shader register.

#include "CMILRefCountBase.h"
#include "DynArray.h"
#include <d3d10_1.h>

class CD3DDeviceLevel1;
class MILMatrix3x2;
struct D2DMatrix;
struct HwPipelineItem;

const UINT c_uPixelShaderRegisterFlag = 0x80000000;

class CHwPipelineShader : public CMILRefCountBase
{
public:
    static HRESULT Create(const HwPipelineItem *rgItems, UINT cItems, CD3DDeviceLevel1 *pDevice,
                          ID3D10VertexShader *pVertexShader, ID3D10PixelShader *pPixelShader,
                          CHwPipelineShader **ppShader);

    void SetState(bool f2D);
    void SetFloat4(UINT uRegister, const float *pValues);
    void SetMatrix3x2(UINT uRegister, const MILMatrix3x2 *pMatrix);
    void SetMatrix4x4(UINT uRegister, const D2DMatrix *pMatrix);

    CHwPipelineShader(CD3DDeviceLevel1 *pDevice);   // use Create

private:
    ~CHwPipelineShader() override;

    HRESULT Init(const HwPipelineItem *rgItems, UINT cItems, ID3D10VertexShader *pVertexShader,
                 ID3D10PixelShader *pPixelShader);
    HRESULT InitParameterTable(const HwPipelineItem *rgItems, UINT cItems);
    void SetFloat4Internal(UINT uRegister, const float *pValues);

public:
    CD3DDeviceLevel1 *m_pDevice;                    // +0x10
    ID3D10VertexShader *m_pVertexShader;            // +0x18
    ID3D10PixelShader *m_pPixelShader;              // +0x20
    DynArray<UINT> m_rgVertexConstantTypes;         // +0x28 the items' vertex fragments' constant types, in order
    DynArray<UINT> m_rgPixelConstantTypes;          // +0x48 the same for the pixel fragments
};
static_assert(sizeof(CHwPipelineShader) == 0x68, "CHwPipelineShader layout");
