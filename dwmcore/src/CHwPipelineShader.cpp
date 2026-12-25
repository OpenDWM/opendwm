// docs/CHwPipelineShader.md

#include "CHwPipelineShader.h"
#include "CD3DDeviceLevel1.h"
#include "CHwPipeline.h"
#include "CHwRenderStateManager.h"
#include "Instrumentation.h"
#include "MILMatrix3x2.h"

// 0x7FF4E0FAC38 CHwPipelineShader::CHwPipelineShader
CHwPipelineShader::CHwPipelineShader(CD3DDeviceLevel1 *pDevice)
    : m_pDevice(pDevice), m_pVertexShader(nullptr), m_pPixelShader(nullptr)
{
}

// 0x7FF4E11843C CHwPipelineShader::~CHwPipelineShader
CHwPipelineShader::~CHwPipelineShader()
{
    if (m_pVertexShader)
        m_pVertexShader->Release();
    if (m_pPixelShader)
        m_pPixelShader->Release();
}

// 0x7FF4E0FAFD0 CHwPipelineShader::Create
HRESULT CHwPipelineShader::Create(const HwPipelineItem *rgItems, UINT cItems, CD3DDeviceLevel1 *pDevice,
                                  ID3D10VertexShader *pVertexShader, ID3D10PixelShader *pPixelShader,
                                  CHwPipelineShader **ppShader)
{
    HRESULT hr;
    CHwPipelineShader *pShader = HeapNew<CHwPipelineShader>(pDevice);
    if (!pShader)
    {
        hr = E_OUTOFMEMORY;
        DoStackCapture(hr, 68);
        return hr;
    }
    pShader->AddRef();
    hr = pShader->Init(rgItems, cItems, pVertexShader, pPixelShader);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 79);
    }
    else
    {
        *ppShader = pShader;
        pShader = nullptr;
    }
    if (pShader)
        pShader->Release();
    return hr;
}

// 0x7FF4E0FB080 CHwPipelineShader::Init
HRESULT CHwPipelineShader::Init(const HwPipelineItem *rgItems, UINT cItems, ID3D10VertexShader *pVertexShader,
                                ID3D10PixelShader *pPixelShader)
{
    m_pVertexShader = pVertexShader;
    m_pPixelShader = pPixelShader;
    if (pVertexShader)
        pVertexShader->AddRef();
    if (m_pPixelShader)
        m_pPixelShader->AddRef();
    HRESULT hr = InitParameterTable(rgItems, cItems);
    if (FAILED(hr))
        DoStackCapture(hr, 519);
    return hr;
}

// 0x7FF4E0FB100 CHwPipelineShader::InitParameterTable
// Lists the constant types of every fragment of every item, vertex and pixel side apart, in register order.
HRESULT CHwPipelineShader::InitParameterTable(const HwPipelineItem *rgItems, UINT cItems)
{
    HRESULT hr = S_OK;
    for (UINT uItem = 0; uItem < cItems; uItem++)
    {
        const ShaderFunctionDefinition &def = rgItems[uItem].oShaderDef;

        for (UINT uStage = 0; uStage < 4; uStage++)
        {
            const VertexShaderFunction *pFunction = GetVertexShaderFunction(uStage, def.rgVertex[uStage]);
            for (UINT i = 0; i < pFunction->cConstants; i++)
            {
                hr = m_rgVertexConstantTypes.Add(pFunction->rgConstants[i].uType);
                if (FAILED(hr))
                {
                    DoStackCapture(hr, 565);
                    return hr;
                }
            }
        }

        for (UINT uStage = 0; uStage < 4; uStage++)
        {
            const PixelShaderFunction *pFunction = GetPixelShaderFunction(uStage, def.rgPixel[uStage]);
            for (UINT i = 0; i < pFunction->cConstants; i++)
            {
                hr = m_rgPixelConstantTypes.Add(pFunction->rgConstants[i].uType);
                if (FAILED(hr))
                {
                    DoStackCapture(hr, 583);
                    return hr;
                }
            }
        }
    }
    return hr;
}

// 0x7FF4E0C05BC CHwPipelineShader::SetState
// The transform (2-D, or the 3-D world-view-projection) to vertex register 0, the constant buffers, the shaders.
void CHwPipelineShader::SetState(bool f2D)
{
    CHwRenderStateManager *pRSM = m_pDevice->GetRenderStateManager();
    if (f2D)
        pRSM->Set2DTransformForVertexShader(0);
    else
        pRSM->Set3DTransformForVertexShader(0);
    m_pDevice->GetRenderStateManager()->UpdateConstantBuffers();

    pRSM = m_pDevice->GetRenderStateManager();
    if (pRSM->GetVertexShader() != m_pVertexShader)
        pRSM->ForceSetVertexShader(m_pVertexShader);
    pRSM = m_pDevice->GetRenderStateManager();
    if (pRSM->GetPixelShader() != m_pPixelShader)
        pRSM->ForceSetPixelShader(m_pPixelShader);
}

// 0x7FF4E0D404C CHwPipelineShader::SetMatrix3x2
// Two vertex registers: (m11, m21, dx, 0) and (m12, m22, dy, 0).
void CHwPipelineShader::SetMatrix3x2(UINT uRegister, const MILMatrix3x2 *pMatrix)
{
    float rgValues[8];
    rgValues[0] = pMatrix->m_11;
    rgValues[1] = pMatrix->m_21;
    rgValues[2] = pMatrix->m_dx;
    rgValues[3] = 0.0f;
    rgValues[4] = pMatrix->m_12;
    rgValues[5] = pMatrix->m_22;
    rgValues[6] = pMatrix->m_dy;
    rgValues[7] = 0.0f;
    m_pDevice->GetRenderStateManager()->SetVertexShaderConstantF(uRegister, rgValues, 2);
}

// 0x7FF4E15CC84 CHwPipelineShader::SetMatrix4x4
void CHwPipelineShader::SetMatrix4x4(UINT uRegister, const D2DMatrix *pMatrix)
{
    CHwRenderStateManager *pRSM = m_pDevice->GetRenderStateManager();
    if (uRegister < c_uPixelShaderRegisterFlag)
        pRSM->SetVertexShaderConstantF(uRegister, pMatrix->m, 4);
    else
        pRSM->SetPixelShaderConstantF(uRegister + c_uPixelShaderRegisterFlag, pMatrix->m, 4);
}

// 0x7FF4E0E9A68 CHwPipelineShader::SetFloat4
void CHwPipelineShader::SetFloat4(UINT uRegister, const float *pValues)
{
    SetFloat4Internal(uRegister, pValues);
}

// 0x7FF4E0E9A70 CHwPipelineShader::SetFloat4Internal
void CHwPipelineShader::SetFloat4Internal(UINT uRegister, const float *pValues)
{
    CHwRenderStateManager *pRSM = m_pDevice->GetRenderStateManager();
    if (uRegister < c_uPixelShaderRegisterFlag)
        pRSM->SetVertexShaderConstantF(uRegister, pValues, 1);
    else
        pRSM->SetPixelShaderConstantF(uRegister + c_uPixelShaderRegisterFlag, pValues, 1);
}
