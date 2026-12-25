// docs/CHwRenderStateManager.md

#include "CHwRenderStateManager.h"
#include "MilMath.h"
#include "Etw.h"
#include "Instrumentation.h"
#include "EtwEvents.h"

// 0x7FF4E104498 CHwRenderStateManager::CHwRenderStateManager
// Create allocates with AllocClear: the constructor only points the array states at their storage.
CHwRenderStateManager::CHwRenderStateManager()
{
    m_shaderResources.ppEntries = m_rgpShaderResources;
    m_renderTargets.ppEntries = m_rgpRenderTargets;
    m_samplers.ppEntries = m_rgpSamplers;
}

// 0x7FF4E1183C0 CHwRenderStateManager::~CHwRenderStateManager
// 0x7FF4E118380 CHwRenderStateManager::`vector deleting destructor'
CHwRenderStateManager::~CHwRenderStateManager()
{
    SetDefaultState();
    ReleaseD3DResources(TRUE, TRUE);
}

// 0x7FF4E104C30 CHwRenderStateManager::Create
HRESULT CHwRenderStateManager::Create(ID3D10Device *pDevice, DWORD cMaxStages, int iUnused,
                                      CHwRenderStateManager **ppManager)
{
    HRESULT hr;
    CHwRenderStateManager *pManager = HeapNewClear<CHwRenderStateManager>();
    if (!pManager)
    {
        hr = E_OUTOFMEMORY;
        DoStackCapture(hr, 61);
        return hr;
    }

    hr = pManager->Init(pDevice, cMaxStages, iUnused);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 67);
    }
    else
    {
        pManager->AddRef();
        *ppManager = pManager;
        pManager = nullptr;
    }
    if (pManager)
        pManager->Release();
    return hr;
}

// 0x7FF4E104CDC CHwRenderStateManager::Init
// The third argument is not used.
HRESULT CHwRenderStateManager::Init(ID3D10Device *pDevice, DWORD cMaxStages, int iUnused)
{
    UNREFERENCED_PARAMETER(iUnused);

    m_pDevice = pDevice;
    pDevice->AddRef();
    m_cMaxStages = cMaxStages;

    D3D10_BUFFER_DESC desc;
    desc.ByteWidth = sizeof(m_rgVertexConstants);
    desc.Usage = D3D10_USAGE_DEFAULT;
    desc.BindFlags = D3D10_BIND_CONSTANT_BUFFER;
    desc.CPUAccessFlags = 0;
    desc.MiscFlags = 0;
    HRESULT hr = m_pDevice->CreateBuffer(&desc, nullptr, &m_pVertexConstantBuffer);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 119);
        return hr;
    }

    desc.ByteWidth = sizeof(m_rgPixelConstants);
    desc.Usage = D3D10_USAGE_DEFAULT;
    desc.BindFlags = D3D10_BIND_CONSTANT_BUFFER;
    desc.CPUAccessFlags = 0;
    desc.MiscFlags = 0;
    hr = m_pDevice->CreateBuffer(&desc, nullptr, &m_pPixelConstantBuffer);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 130);
        return hr;
    }

    SetDefaultState();
    return hr;
}

// 0x7FF4E0FDF28 CHwRenderStateManager::ReleaseD3DResources
void CHwRenderStateManager::ReleaseD3DResources(BOOL fReleaseDevice, BOOL fReleaseConstantBuffers)
{
    if (fReleaseDevice && m_pDevice)
    {
        m_pDevice->Release();
        m_pDevice = nullptr;
    }
    if (fReleaseConstantBuffers)
    {
        if (m_pVertexConstantBuffer)
        {
            m_pVertexConstantBuffer->Release();
            m_pVertexConstantBuffer = nullptr;
        }
        if (m_pPixelConstantBuffer)
        {
            m_pPixelConstantBuffer->Release();
            m_pPixelConstantBuffer = nullptr;
        }
    }
    if (m_pRasterizerState)
    {
        m_pRasterizerState->Release();
        m_pRasterizerState = nullptr;
    }
    if (m_pInputLayout)
    {
        m_pInputLayout->Release();
        m_pInputLayout = nullptr;
    }
    if (m_pVertexShader)
    {
        m_pVertexShader->Release();
        m_pVertexShader = nullptr;
    }
    if (m_pPixelShader)
    {
        m_pPixelShader->Release();
        m_pPixelShader = nullptr;
    }
    if (m_pBlendState)
    {
        m_pBlendState->Release();
        m_pBlendState = nullptr;
    }

    m_shaderResources.count = 0;
    for (UINT i = 0; i < ARRAYSIZE(m_rgpShaderResources); i++)
    {
        if (m_rgpShaderResources[i])
        {
            m_rgpShaderResources[i]->Release();
            m_rgpShaderResources[i] = nullptr;
        }
    }
    m_renderTargets.count = 0;
    if (m_rgpRenderTargets[0])
    {
        m_rgpRenderTargets[0]->Release();
        m_rgpRenderTargets[0] = nullptr;
    }
    m_samplers.count = 0;
    for (UINT i = 0; i < ARRAYSIZE(m_rgpSamplers); i++)
    {
        if (m_rgpSamplers[i])
        {
            m_rgpSamplers[i]->Release();
            m_rgpSamplers[i] = nullptr;
        }
    }
    if (m_streamSource.pBuffer)
    {
        m_streamSource.pBuffer->Release();
        m_streamSource.pBuffer = nullptr;
    }
    if (m_indices.pBuffer)
    {
        m_indices.pBuffer->Release();
        m_indices.pBuffer = nullptr;
    }
}

// 0x7FF4E0FE090 CHwRenderStateManager::SetDefaultState
// Forgets every cached object and unbinds everything. The scissor and viewport are set to an impossible rectangle so
// that the next set is never skipped.
void CHwRenderStateManager::SetDefaultState()
{
    ReleaseD3DResources(FALSE, FALSE);
    m_fBlendFactor = FALSE;
    m_streamSource.offset = 0;
    m_streamSource.stride = 0;
    m_indices.format = DXGI_FORMAT_UNKNOWN;
    m_indices.offset = 0;
    m_rcScissor.X = 0x7FFFFFFF;
    m_rcScissor.Y = 0x7FFFFFFF;
    m_rcViewport.X = 0x7FFFFFFF;
    m_rcViewport.Y = 0x7FFFFFFF;
    m_rcScissor.Width = (int)0x80000000;
    m_rcScissor.Height = (int)0x80000000;
    m_rcViewport.Width = (int)0x80000000;
    m_rcViewport.Height = (int)0x80000000;
    m_cMaxStages = 4;
    m_dwReserved124 = 4;
    memset(m_rgVertexConstants, 0, sizeof(m_rgVertexConstants));
    memset(m_rgPixelConstants, 0, sizeof(m_rgPixelConstants));
    m_u2DTransformRegister = 0;
    m_f2DTransformSet = FALSE;
    m_fVertexConstantsDirty = c_constantsUnknown;
    m_fPixelConstantsDirty = c_constantsUnknown;

    ForceSetRasterizerState(nullptr);
    ForceSetInputLayout(nullptr);
    ForceSetVertexShader(nullptr);
    ForceSetPixelShader(nullptr);
    ForceSetBlendState(nullptr, nullptr);
    PSSetShaderResources(&m_shaderResources);
    ForceSetRenderTargets(&m_renderTargets);
    ForceSetPSSamplers(&m_samplers);
    m_pDevice->IASetVertexBuffers(0, 0, nullptr, nullptr, nullptr);
    ForceSetIndices(&m_indices);
    UpdateConstantBuffers();
}

// 0x7FF4E0BA374 CHwRenderStateManager::UpdateConstantBuffers
void CHwRenderStateManager::UpdateConstantBuffers()
{
    if (m_fVertexConstantsDirty == TRUE)
    {
        m_pDevice->UpdateSubresource(m_pVertexConstantBuffer, 0, nullptr, m_rgVertexConstants,
                                     sizeof(m_rgVertexConstants), sizeof(m_rgVertexConstants));
        ID3D10Buffer *pBuffer = m_pVertexConstantBuffer;
        m_pDevice->VSSetConstantBuffers(0, 1, &pBuffer);
        m_fVertexConstantsDirty = FALSE;
    }
    if (m_fPixelConstantsDirty == TRUE)
    {
        m_pDevice->UpdateSubresource(m_pPixelConstantBuffer, 0, nullptr, m_rgPixelConstants,
                                     sizeof(m_rgPixelConstants), sizeof(m_rgPixelConstants));
        ID3D10Buffer *pBuffer = m_pPixelConstantBuffer;
        m_pDevice->PSSetConstantBuffers(0, 1, &pBuffer);
        m_fPixelConstantsDirty = FALSE;
    }
}

// 0x7FF4E0C1360 CHwRenderStateManager::ForceSetScissorRect
void CHwRenderStateManager::ForceSetScissorRect(const MilPointAndSizeL *prc)
{
    D3D10_RECT rc;
    rc.left = prc->X;
    rc.top = prc->Y;
    rc.right = prc->Width + prc->X;
    rc.bottom = prc->Y + prc->Height;
    m_pDevice->RSSetScissorRects(1, &rc);
    m_rcScissor = *prc;
    ETW_EVENT(Template_dddd, EVTDESC_ETWGUID_CLIPEVENT, prc->X, prc->Y, prc->Width, prc->Height);
}

// 0x7FF4E0C75C4 CHwRenderStateManager::ForceSetPixelShader
void CHwRenderStateManager::ForceSetPixelShader(ID3D10PixelShader *pShader)
{
    m_pDevice->PSSetShader(pShader);
    if (m_pPixelShader)
        m_pPixelShader->Release();
    m_pPixelShader = pShader;
    if (pShader)
        pShader->AddRef();
}

// 0x7FF4E0C7968 CHwRenderStateManager::ForceSetVertexShader
void CHwRenderStateManager::ForceSetVertexShader(ID3D10VertexShader *pShader)
{
    m_pDevice->VSSetShader(pShader);
    if (m_pVertexShader)
        m_pVertexShader->Release();
    m_pVertexShader = pShader;
    if (pShader)
        pShader->AddRef();
}

// 0x7FF4E0C78D8 CHwRenderStateManager::ForceSetBlendState
void CHwRenderStateManager::ForceSetBlendState(ID3D10BlendState *pState, const D3DCOLORVALUE *pBlendFactor)
{
    m_pDevice->OMSetBlendState(pState, (const FLOAT *)pBlendFactor, 0xFFFFFFFF);
    if (m_pBlendState)
        m_pBlendState->Release();
    m_pBlendState = pState;
    if (pState)
        pState->AddRef();
    if (pBlendFactor)
    {
        m_fBlendFactor = TRUE;
        m_blendFactor = *pBlendFactor;
    }
    else
    {
        m_fBlendFactor = FALSE;
    }
}

// 0x7FF4E0C9914 CHwRenderStateManager::SetViewport
void CHwRenderStateManager::SetViewport(const MilPointAndSizeL *pViewport)
{
    D3D10_VIEWPORT vp;
    vp.TopLeftX = pViewport->X;
    vp.TopLeftY = pViewport->Y;
    vp.Width = pViewport->Width;
    vp.Height = pViewport->Height;
    vp.MinDepth = 0.0f;
    vp.MaxDepth = 1.0f;
    m_pDevice->RSSetViewports(1, &vp);
    m_rcViewport = *pViewport;
}

// 0x7FF4E0CA0FC CHwRenderStateManager::Define2DTransforms
void CHwRenderStateManager::Define2DTransforms(const D2DMatrix *pSurfaceToClip)
{
    memcpy(&m_matSurfaceToClip, pSurfaceToClip, sizeof(m_matSurfaceToClip));
    m_f2DTransformSet = FALSE;
}

// OpenDWM: the original uploads a buffer again when its constants are set to what they are.
static void SetConstants(float *pConstants, const float *pValues, size_t cb, BOOL *pfDirty)
{
    if (*pfDirty == FALSE && memcmp(pConstants, pValues, cb) == 0)
        return;
    memcpy(pConstants, pValues, cb);
    *pfDirty = TRUE;
}

// 0x7FF4E0CA2F0 CHwRenderStateManager::SetPixelShaderConstantF
void CHwRenderStateManager::SetPixelShaderConstantF(UINT index, const float *pValues, UINT cRegisters)
{
    SetConstants(m_rgPixelConstants[index], pValues, 16 * (size_t)cRegisters, &m_fPixelConstantsDirty);
}

// 0x7FF4E0CA7F0 CHwRenderStateManager::ForceSetStreamSource
void CHwRenderStateManager::ForceSetStreamSource(const D3D10VertexBufferState *pState)
{
    m_pDevice->IASetVertexBuffers(0, 1, &pState->pBuffer, &pState->stride, &pState->offset);
    if (m_streamSource.pBuffer)
        m_streamSource.pBuffer->Release();
    m_streamSource = *pState;
    m_streamSource.pBuffer->AddRef();
}

// 0x7FF4E0CC290 CHwRenderStateManager::ForceSetPSSamplers
void CHwRenderStateManager::ForceSetPSSamplers(const D3D10ShaderSamplersState *pState)
{
    m_pDevice->PSSetSamplers(0, pState->count, pState->ppEntries);
    for (UINT i = 0; i < m_samplers.count; i++)
    {
        if (m_rgpSamplers[i])
        {
            m_rgpSamplers[i]->Release();
            m_rgpSamplers[i] = nullptr;
        }
    }
    m_samplers.count = pState->count;
    for (UINT i = 0; i < m_samplers.count; i++)
    {
        m_rgpSamplers[i] = pState->ppEntries[i];
        m_rgpSamplers[i]->AddRef();
    }
}

// 0x7FF4E0CC3E0 CHwRenderStateManager::SetVertexShaderConstantF
void CHwRenderStateManager::SetVertexShaderConstantF(UINT index, const float *pValues, UINT cRegisters)
{
    Check2DTransformInVertexShader(index, cRegisters);
    SetConstants(m_rgVertexConstants[index], pValues, 16 * (size_t)cRegisters, &m_fVertexConstantsDirty);
}

// 0x7FF4E0CC42C CHwRenderStateManager::Check2DTransformInVertexShader
// Writing over the four registers of the 2-D transform invalidates them.
void CHwRenderStateManager::Check2DTransformInVertexShader(UINT index, UINT cRegisters)
{
    if (index + cRegisters > m_u2DTransformRegister && index < m_u2DTransformRegister + 4)
        m_f2DTransformSet = FALSE;
}

// 0x7FF4E0C0630 CHwRenderStateManager::Set2DTransformForVertexShader
// The binary is specialized for register 0 (its only argument); the register is honored here.
void CHwRenderStateManager::Set2DTransformForVertexShader(UINT uRegister)
{
    if (!m_f2DTransformSet || m_u2DTransformRegister != uRegister)
    {
        D2DMatrix transposed;
        D2DMatrixTranspose(&transposed, &m_matSurfaceToClip);
        SetVertexShaderConstantF(uRegister, transposed.m, 4);
        m_u2DTransformRegister = uRegister;
        m_f2DTransformSet = TRUE;
    }
}

// 0x7FF4E0CC454 CHwRenderStateManager::ForceSetRenderTargets
// No depth-stencil view.
void CHwRenderStateManager::ForceSetRenderTargets(const D3D10RenderTargetsState *pState)
{
    m_pDevice->OMSetRenderTargets(pState->count, pState->ppEntries, nullptr);
    for (UINT i = 0; i < m_renderTargets.count; i++)
    {
        if (m_rgpRenderTargets[i])
        {
            m_rgpRenderTargets[i]->Release();
            m_rgpRenderTargets[i] = nullptr;
        }
    }
    m_renderTargets.count = pState->count;
    for (UINT i = 0; i < m_renderTargets.count; i++)
    {
        m_rgpRenderTargets[i] = pState->ppEntries[i];
        if (pState->ppEntries[i])
            m_rgpRenderTargets[i]->AddRef();
    }
}

// 0x7FF4E0CC540 CHwRenderStateManager::ForceSetInputLayout
void CHwRenderStateManager::ForceSetInputLayout(ID3D10InputLayout *pLayout)
{
    m_pDevice->IASetInputLayout(pLayout);
    if (m_pInputLayout)
        m_pInputLayout->Release();
    m_pInputLayout = pLayout;
    if (pLayout)
        pLayout->AddRef();
}

// 0x7FF4E0D3A0C CHwRenderStateManager::ForceSetIndices
void CHwRenderStateManager::ForceSetIndices(const D3D10IndexBufferState *pState)
{
    m_pDevice->IASetIndexBuffer(pState->pBuffer, pState->format, pState->offset);
    if (m_indices.pBuffer)
        m_indices.pBuffer->Release();
    m_indices = *pState;
    if (m_indices.pBuffer)
        m_indices.pBuffer->AddRef();
}

// 0x7FF4E0EB544 CHwRenderStateManager::Define3DTransforms
void CHwRenderStateManager::Define3DTransforms(const CMILMatrix *pWorld, const CMILMatrix *pView,
                                               const D2DMatrix *pProjection, const D2DMatrix &homogeneousToDevice,
                                               const D2DMatrix *pDeviceToClip)
{
    D2DMatrix toClip, projectionToClip;
    memcpy(&m_matWorld, pWorld, sizeof(m_matWorld));
    memcpy(&m_matView, pView, sizeof(m_matView));
    D2DMatrixMultiply(&toClip, &homogeneousToDevice, pDeviceToClip);
    D2DMatrixMultiply(&projectionToClip, pProjection, &toClip);
    memcpy(&m_matProjectionToClip, &projectionToClip, sizeof(m_matProjectionToClip));
    m_f2DTransformSet = FALSE;
}

// 0x7FF4E0EB818 CHwRenderStateManager::Set3DTransformForVertexShader
// Registers 0..3 get world x view, 4..7 the whole transform to clip space (transposed for the shader). The binary is
// specialized for register 0; the register is honored here.
void CHwRenderStateManager::Set3DTransformForVertexShader(UINT uRegister)
{
    D2DMatrix worldView, transposed;
    D2DMatrixMultiply(&worldView, &m_matWorld, &m_matView);
    D2DMatrixTranspose(&transposed, &worldView);
    SetVertexShaderConstantF(uRegister, transposed.m, 4);
    D2DMatrixMultiplyTranspose(&transposed, &worldView, &m_matProjectionToClip);
    SetVertexShaderConstantF(uRegister + 4, transposed.m, 4);
}

// 0x7FF4E0EFAE0 CHwRenderStateManager::ForceSetRasterizerState
void CHwRenderStateManager::ForceSetRasterizerState(ID3D10RasterizerState *pState)
{
    m_pDevice->RSSetState(pState);
    if (m_pRasterizerState)
        m_pRasterizerState->Release();
    m_pRasterizerState = pState;
    if (pState)
        pState->AddRef();
}

// 0x7FF4E0FE200 CHwRenderStateManager::PSSetShaderResources
void CHwRenderStateManager::PSSetShaderResources(const D3D10ShaderResourcesState *pState)
{
    m_pDevice->PSSetShaderResources(0, pState->count, pState->ppEntries);
    for (UINT i = 0; i < m_shaderResources.count; i++)
    {
        if (m_rgpShaderResources[i])
        {
            m_rgpShaderResources[i]->Release();
            m_rgpShaderResources[i] = nullptr;
        }
    }
    m_shaderResources.count = pState->count;
    for (UINT i = 0; i < m_shaderResources.count; i++)
    {
        m_rgpShaderResources[i] = pState->ppEntries[i];
        m_rgpShaderResources[i]->AddRef();
    }
}
